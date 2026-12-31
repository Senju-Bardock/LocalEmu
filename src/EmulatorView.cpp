#include "EmulatorView.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMediaDevices>
#include <QMouseEvent>
#include <QPainter>
#include <QSaveFile>
#include <QStandardPaths>
#include <cstdarg>
#include <cstdio>

#include <cstring>

EmulatorView *EmulatorView::s_instance = nullptr;

static QString consoleFolder(const QString &extension)
{
    const QString suffix = extension.toLower();
    if (suffix == "gb")
        return "GameBoy";
    if (suffix == "gbc")
        return "GameBoy Color";
    if (suffix == "gba")
        return "GameBoy Advance";
    if (suffix == "nds")
        return "Nintendo DS";
    return "Other";
}

EmulatorView::EmulatorView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    s_instance = this;
    setAcceptedMouseButtons(Qt::LeftButton);   // the DS touch screen
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &EmulatorView::tick);
    // Autosave, in case the app is killed before closing normally
    connect(&m_saveTimer, &QTimer::timeout, this, &EmulatorView::writeSave);
    setStatus("Open a core and a game");
}

EmulatorView::~EmulatorView()
{
    unload();
    s_instance = nullptr;
}

bool EmulatorView::load(const QUrl &corePath, const QUrl &romPath)
{
    unload();

    m_core.setFileName(corePath.toLocalFile());
    if (!m_core.load())
        return fail("Could not load the core: " + m_core.errorString());

    // Look up each API function inside the library
    bool ok = true;
    auto resolve = [&](auto &function, const char *name) {
        function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(m_core.resolve(name));
        ok = ok && function;
    };

    void (*setEnvironment)(retro_environment_t) = nullptr;
    void (*setVideo)(retro_video_refresh_t) = nullptr;
    void (*setAudio)(retro_audio_sample_t) = nullptr;
    void (*setAudioBatch)(retro_audio_sample_batch_t) = nullptr;
    void (*setInputPoll)(retro_input_poll_t) = nullptr;
    void (*setInputState)(retro_input_state_t) = nullptr;
    void (*init)() = nullptr;
    void (*systemInfo)(retro_system_info *) = nullptr;
    void (*avInfo)(retro_system_av_info *) = nullptr;
    bool (*loadGame)(const retro_game_info *) = nullptr;

    resolve(setEnvironment, "retro_set_environment");
    resolve(setVideo, "retro_set_video_refresh");
    resolve(setAudio, "retro_set_audio_sample");
    resolve(setAudioBatch, "retro_set_audio_sample_batch");
    resolve(setInputPoll, "retro_set_input_poll");
    resolve(setInputState, "retro_set_input_state");
    resolve(init, "retro_init");
    resolve(systemInfo, "retro_get_system_info");
    resolve(avInfo, "retro_get_system_av_info");
    resolve(loadGame, "retro_load_game");
    resolve(m_run, "retro_run");
    resolve(m_unloadGame, "retro_unload_game");
    resolve(m_deinit, "retro_deinit");
    resolve(m_memoryData, "retro_get_memory_data");
    resolve(m_memorySize, "retro_get_memory_size");
    if (!ok)
        return fail("That file is not a libretro core");

    m_coreId = QFileInfo(m_core.fileName()).completeBaseName().remove("_libretro");
    m_input.activate(m_coreId);
    emit coreIdChanged();

    m_directory = QDir::toNativeSeparators(QCoreApplication::applicationDirPath()).toUtf8();
    m_format = QImage::Format_RGB555;   // libretro's default format

    setEnvironment(environment);
    init();
    m_initialized = true;
    setVideo(videoRefresh);
    setAudio(audioSample);
    setAudioBatch(audioBatch);
    setInputPoll(inputPoll);
    setInputState(inputState);

    retro_system_info system = {};
    systemInfo(&system);

    const QString file = romPath.toLocalFile();
    m_romPath = QDir::toNativeSeparators(file).toUtf8();
    retro_game_info game = {};
    game.path = m_romPath.constData();

    // Cartridge games are passed in memory; disc images by path
    if (!system.need_fullpath) {
        QFile rom(file);
        if (!rom.open(QIODevice::ReadOnly))
            return fail("Could not open the game");
        m_rom = rom.readAll();
        game.data = m_rom.constData();
        game.size = static_cast<size_t>(m_rom.size());
    }

    if (!loadGame(&game))
        return fail("The core could not load that game");
    m_gameLoaded = true;

    const QFileInfo info(file);
    // One folder per console, chosen by the game's extension (not by the core,
    // because Gambatte runs both Game Boy and Game Boy Color)
    const QString saves = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/saves";
    const QString folder = saves + "/" + consoleFolder(info.suffix());
    if (!QDir().mkpath(folder))
        return fail("Could not create the saves folder");
    const QString name = info.completeBaseName() + ".srm";
    m_savePath = folder + "/" + name;
    // Bring over saves made by older versions of the app
    if (!QFile::exists(m_savePath) && !QFile::rename(saves + "/" + name, m_savePath))
        QFile::copy(info.path() + "/" + name, m_savePath);
    loadSave();
    m_saveTimer.start(5000);

    retro_system_av_info av = {};
    avInfo(&av);
    const double fps = av.timing.fps > 0 ? av.timing.fps : 60.0;
    startAudio(av.timing.sample_rate);
    // With sound we check often and let the audio set the pace.
    // Without it, one frame per tick is the best we can do.
    m_timer.start(m_audio ? 4 : qRound(1000.0 / fps));

    setStatus(QString());
    forceActiveFocus();
    return true;
}

void EmulatorView::unload()
{
    m_timer.stop();
    m_saveTimer.stop();
    m_audio.reset();
    m_audioDevice = nullptr;
    m_pending.clear();
    if (m_gameLoaded) {
        writeSave();   // before the core frees its memory
        m_unloadGame();
    }
    if (m_initialized)
        m_deinit();
    m_gameLoaded = false;
    m_initialized = false;
    if (m_core.isLoaded())
        m_core.unload();
    m_rom.clear();
    m_keys.clear();
    m_touching = false;
    m_frame = QImage();
    update();
}

// Stops the game while the settings window is open
void EmulatorView::setPaused(bool paused)
{
    m_keys.clear();
    m_touching = false;
    if (!m_gameLoaded)
        return;
    if (paused)
        m_timer.stop();
    else
        m_timer.start();   // keeps the previous interval
}

// The cartridge's battery-backed RAM lives inside the core:
// we copy it from the file when starting and back to the file when saving
void EmulatorView::loadSave()
{
    void *memory = m_memoryData(RETRO_MEMORY_SAVE_RAM);
    const size_t size = m_memorySize(RETRO_MEMORY_SAVE_RAM);
    if (!memory || size == 0)   // this game cannot save
        return;

    QFile save(m_savePath);
    if (save.open(QIODevice::ReadOnly)) {
        const QByteArray data = save.readAll();
        std::memcpy(memory, data.constData(), qMin(size, static_cast<size_t>(data.size())));
    }
    m_lastSave = QByteArray(static_cast<const char *>(memory), size);
}

void EmulatorView::writeSave()
{
    void *memory = m_memoryData(RETRO_MEMORY_SAVE_RAM);
    const size_t size = m_memorySize(RETRO_MEMORY_SAVE_RAM);
    if (!memory || size == 0)
        return;

    const QByteArray current(static_cast<const char *>(memory), size);
    if (current == m_lastSave)   // nothing new to write
        return;

    // QSaveFile never leaves a half-written file behind
    QSaveFile save(m_savePath);
    if (save.open(QIODevice::WriteOnly) && save.write(current) == current.size() && save.commit())
        m_lastSave = current;
    else
        qWarning() << "Could not write the save file:" << m_savePath;
}

void EmulatorView::startAudio(double sampleRate)
{
    QAudioFormat format;   // libretro always gives 16-bit stereo
    format.setSampleRate(qRound(sampleRate));
    format.setChannelCount(2);
    format.setSampleFormat(QAudioFormat::Int16);

    auto audio = std::make_unique<QAudioSink>(QMediaDevices::defaultAudioOutput(), format);
    audio->setBufferSize(format.bytesForDuration(120000));   // microseconds
    QIODevice *device = audio->start();
    if (!device || audio->error() != QAudio::NoError) {
        qWarning() << "No sound: could not open the audio device at" << format.sampleRate() << "Hz";
        return;
    }
    m_audio = std::move(audio);
    m_audioDevice = device;
    m_audioTarget = format.bytesForDuration(60000);          // about 60 ms of delay
}

void EmulatorView::tick()
{
    if (!m_audio) {
        m_run();
        return;
    }

    // The device stopped (headphones unplugged, for example): carry on muted
    if (m_audio->state() == QAudio::StoppedState) {
        m_audio.reset();
        m_audioDevice = nullptr;
        m_pending.clear();
        m_timer.start(17);
        return;
    }

    // Run frames only while the sound queue is low
    for (int frame = 0; frame < 4; ++frame) {
        if (m_audio->bufferSize() - m_audio->bytesFree() + m_pending.size() >= m_audioTarget)
            break;
        m_run();
        const qint64 written = m_audioDevice->write(m_pending);
        if (written > 0)
            m_pending.remove(0, written);
    }
}

bool EmulatorView::fail(const QString &message)
{
    unload();
    setStatus(message);
    return false;
}

void EmulatorView::setStatus(const QString &status)
{
    m_status = status;
    emit statusChanged();
}

void EmulatorView::paint(QPainter *painter)
{
    if (m_frame.isNull())
        return;

    painter->setRenderHint(QPainter::SmoothPixmapTransform, false);   // sharp pixels
    painter->drawImage(frameRect(), m_frame);
}

// The frame scaled to fit the item, keeping its aspect ratio, and centered
QRectF EmulatorView::frameRect() const
{
    const QSizeF size = QSizeF(m_frame.size()).scaled(boundingRect().size(), Qt::KeepAspectRatio);
    return QRectF((width() - size.width()) / 2, (height() - size.height()) / 2,
                  size.width(), size.height());
}

// libretro measures the pointer over the whole frame, from -0x7fff to 0x7fff,
// so the window size does not matter to the core
void EmulatorView::movePointer(const QPointF &position)
{
    const QRectF frame = frameRect();
    const double x = (position.x() - frame.x()) / frame.width();    // 0 to 1
    const double y = (position.y() - frame.y()) / frame.height();
    m_pointer = QPoint(qRound((qBound(0.0, x, 1.0) * 2 - 1) * 0x7fff),
                       qRound((qBound(0.0, y, 1.0) * 2 - 1) * 0x7fff));
}

void EmulatorView::mousePressEvent(QMouseEvent *event)
{
    forceActiveFocus();
    // A click on the black borders is not a touch
    if (m_frame.isNull() || !frameRect().contains(event->position()))
        return event->ignore();
    movePointer(event->position());
    m_touching = true;
}

// Only called while the button is held; dragging outside stays on the edge
void EmulatorView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_touching)
        movePointer(event->position());
}

void EmulatorView::mouseReleaseEvent(QMouseEvent *)
{
    m_touching = false;
}

// Something else took the mouse, so the release will never arrive
void EmulatorView::mouseUngrabEvent()
{
    m_touching = false;
}

// cores send their messages here: only warnings and errors are printed

static void coreLog(retro_log_level level, const char *format, ...)
{
    if (level < RETRO_LOG_WARN)
        return;
    va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
}

bool EmulatorView::environment(unsigned cmd, void *data)
{
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *static_cast<bool *>(data) = true;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        switch (*static_cast<const retro_pixel_format *>(data)) {
        case RETRO_PIXEL_FORMAT_0RGB1555: s_instance->m_format = QImage::Format_RGB555; return true;
        case RETRO_PIXEL_FORMAT_XRGB8888: s_instance->m_format = QImage::Format_RGB32; return true;
        case RETRO_PIXEL_FORMAT_RGB565: s_instance->m_format = QImage::Format_RGB16; return true;
        default: return false;
        }
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        static_cast<retro_log_callback *>(data)->log = coreLog;
        return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *static_cast<const char **>(data) = s_instance->m_directory.constData();
        return true;
    default:
        return false;
    }
}

void EmulatorView::videoRefresh(const void *data, unsigned width, unsigned height, size_t pitch)
{
    if (!data)   // duplicated frame
        return;
    // copy() because the buffer belongs to the core
    s_instance->m_frame = QImage(static_cast<const uchar *>(data), width, height,
                                 pitch, s_instance->m_format).copy();
    s_instance->update();
}

void EmulatorView::audioSample(int16_t left, int16_t right)
{
    const int16_t samples[] = {left, right};
    audioBatch(samples, 1);
}

size_t EmulatorView::audioBatch(const int16_t *data, size_t frames)
{
    // One audio frame = left + right sample
    if (s_instance->m_audioDevice)
        s_instance->m_pending.append(reinterpret_cast<const char *>(data),
                                     frames * 2 * sizeof(int16_t));
    return frames;
}

// The core calls this once per frame, before asking for the buttons
void EmulatorView::inputPoll()
{
    s_instance->m_gamepad.poll();
}

int16_t EmulatorView::inputState(unsigned port, unsigned device, unsigned, unsigned id)
{
    if (port != 0)
        return 0;
    // The mouse plays the part of the stylus
    if (device == RETRO_DEVICE_POINTER) {
        switch (id) {
        case RETRO_DEVICE_ID_POINTER_X: return s_instance->m_pointer.x();
        case RETRO_DEVICE_ID_POINTER_Y: return s_instance->m_pointer.y();
        case RETRO_DEVICE_ID_POINTER_PRESSED: return s_instance->m_touching ? 1 : 0;
        default: return 0;
        }
    }
    if (device != RETRO_DEVICE_JOYPAD)
        return 0;
    // Keyboard and gamepad work at the same time
    return s_instance->m_input.isPressed(id, s_instance->m_keys) ? 1 : 0;
}

void EmulatorView::keyPressEvent(QKeyEvent *event)
{
    if (!m_input.usesKey(event->key()))
        return QQuickPaintedItem::keyPressEvent(event);
    m_keys.insert(event->key());
}

void EmulatorView::keyReleaseEvent(QKeyEvent *event)
{
    if (!m_input.usesKey(event->key()))
        return QQuickPaintedItem::keyReleaseEvent(event);
    if (!event->isAutoRepeat())
        m_keys.remove(event->key());
}

void EmulatorView::focusOutEvent(QFocusEvent *)
{
    m_keys.clear();
    m_touching = false;
}
