#include "EmulatorView.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMediaDevices>
#include <QMouseEvent>
#include <QPainter>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <cstdarg>
#include <cstdio>

#include <cstring>

EmulatorView *EmulatorView::s_instance = nullptr;

// First bytes of every state file, to recognize our own format ("LEST")
static const quint32 stateMagic = 0x4C455354;

// settings.ini, next to the rest of the app's data
static QString settingsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/settings.ini";
}

// Where the user puts BIOS files
static QString systemFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/system";
}

static bool isPlayStationDisc(const QString &suffix)
{
    return QStringList{"cue", "chd", "pbp", "m3u", "iso", "img", "bin"}.contains(suffix);
}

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
    if (isPlayStationDisc(suffix))
        return "PlayStation";
    return "Other";
}

EmulatorView::EmulatorView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    s_instance = this;
    QDir().mkpath(systemFolder() + "/pcsx2/bios");   // ready from the first run, before any game
    const QSettings settings(settingsFile(), QSettings::IniFormat);
    m_fastForwardSpeed = qBound(1.0, settings.value("fastForward/speed", 2.0).toDouble(), 4.0);
    m_fastForwardLabel = settings.value("fastForward/showLabel", true).toBool();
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
    void (*setDevice)(unsigned, unsigned) = nullptr;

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
    resolve(setDevice, "retro_set_controller_port_device");
    resolve(m_run, "retro_run");
    resolve(m_unloadGame, "retro_unload_game");
    resolve(m_deinit, "retro_deinit");
    resolve(m_memoryData, "retro_get_memory_data");
    resolve(m_memorySize, "retro_get_memory_size");
    resolve(m_serializeSize, "retro_serialize_size");
    resolve(m_serialize, "retro_serialize");
    resolve(m_unserialize, "retro_unserialize");
    if (!ok)
        return fail("That file is not a libretro core");

    m_coreId = QFileInfo(m_core.fileName()).completeBaseName().remove("_libretro");
    m_input.activate(m_coreId);
    emit coreIdChanged();

    m_directory = QDir::toNativeSeparators(QCoreApplication::applicationDirPath()).toUtf8();
    m_format = QImage::Format_RGB555;   // libretro's default format
    m_system = QDir::toNativeSeparators(systemFolder()).toUtf8();

    // LRPS2 writes its memory cards itself, into the save folder we give it
    const QString saves = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/saves";
    const bool ps2 = m_coreId == "pcsx2";
    m_coreSaves = m_directory;
    if (ps2) {
        const QString cards = saves + "/PlayStation 2";
        QDir().mkpath(cards);
        m_coreSaves = QDir::toNativeSeparators(cards).toUtf8();
    }

    m_ps2Bios.clear();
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
        return fail(ps2 ? "The core could not load that game. Is there a BIOS in system/pcsx2/bios?"
                        : "The core could not load that game");
    m_gameLoaded = true;

    // PS1: plug in a DualShock. Both PlayStations are shown as on a 4:3 TV
    const bool ps1 = m_coreId == "pcsx_rearmed";
    if (ps1)
        setDevice(0, RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_ANALOG, 1));
    m_aspect = ps1 || ps2 ? 4.0 / 3.0 : 0;

    const QFileInfo info(file);
    // One folder per console, chosen by the game's extension (not by the core,
    // because Gambatte runs both Game Boy and Game Boy Color)
    const QString folder = saves + "/" + (ps2 ? QString("PlayStation 2") : consoleFolder(info.suffix()));
    if (!QDir().mkpath(folder))
        return fail("Could not create the saves folder");
    const QString name = info.completeBaseName() + ".srm";
    m_savePath = folder + "/" + name;
    // Bring over saves made by older versions of the app
    if (!QFile::exists(m_savePath) && !QFile::rename(saves + "/" + name, m_savePath))
        QFile::copy(info.path() + "/" + name, m_savePath);
    m_statePath = folder + "/" + info.completeBaseName() + ".state";
    m_saveBackedUp = false;
    loadSave();
    m_saveTimer.start(5000);

    retro_system_av_info av = {};
    avInfo(&av);
    if (m_hwRequested && !startHardwareRender(av))
        return fail("Could not start drawing with the graphics card");
    m_fps = av.timing.fps > 0 ? av.timing.fps : 60.0;
    startAudio(av.timing.sample_rate);
    // With sound we check often and let the audio set the pace.
    // Without it, one frame per tick is the best we can do.
    m_timer.start(frameInterval());

    setStatus(QString());
    emit gameLoadedChanged();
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
    m_hw.makeCurrent();   // the core frees its OpenGL objects below
    if (m_gameLoaded) {
        writeSave();   // before the core frees its memory
        if (m_hwStarted && m_hwCallback.context_destroy)
            m_hwCallback.context_destroy();
        m_unloadGame();
    }
    if (m_initialized)
        m_deinit();
    m_hw.destroy();
    m_hwCallback = {};
    m_hwRequested = m_hwStarted = false;
    m_gameLoaded = false;
    m_initialized = false;
    if (m_core.isLoaded())
        m_core.unload();
    m_rom.clear();
    m_keys.clear();
    m_touching = false;
    m_frame = QImage();
    setFastForward(false);   // every game starts at normal speed
    update();
    emit gameLoadedChanged();
}

// The core asked for OpenGL while loading the game. Now that we know how big
// its pictures can be, we create the framebuffer and tell it to get ready
bool EmulatorView::startHardwareRender(const retro_system_av_info &av)
{
    const QSize size(static_cast<int>(av.geometry.max_width),
                     static_cast<int>(av.geometry.max_height));
    if (!m_hw.resize(size))
        return false;
    m_hwStarted = true;
    if (m_hwCallback.context_reset)
        m_hwCallback.context_reset();
    return true;
}

uintptr_t EmulatorView::currentFramebuffer()
{
    return s_instance->m_hw.framebuffer();
}

retro_proc_address_t EmulatorView::procAddress(const char *name)
{
    return reinterpret_cast<retro_proc_address_t>(s_instance->m_hw.procAddress(name));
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

bool EmulatorView::saveToFile() const
{
    return QSettings(settingsFile(), QSettings::IniFormat).value("states/saveToFile", false).toBool();
}

bool EmulatorView::loadFromFile() const
{
    return QSettings(settingsFile(), QSettings::IniFormat).value("states/loadFromFile", false).toBool();
}

void EmulatorView::setSaveToFile(bool enabled)
{
    QSettings(settingsFile(), QSettings::IniFormat).setValue("states/saveToFile", enabled);
    emit stateSettingsChanged();
}

void EmulatorView::setLoadFromFile(bool enabled)
{
    QSettings(settingsFile(), QSettings::IniFormat).setValue("states/loadFromFile", enabled);
    emit stateSettingsChanged();
}

int EmulatorView::ps2Resolution() const
{
    return QSettings(settingsFile(), QSettings::IniFormat).value("video/ps2Resolution", 1).toInt();
}

void EmulatorView::setPs2Resolution(int multiplier)
{
    QSettings(settingsFile(), QSettings::IniFormat).setValue("video/ps2Resolution", multiplier);
    emit ps2ResolutionChanged();
}

void EmulatorView::setFastForward(bool enabled)
{
    if (enabled == m_fastForward || (enabled && !m_gameLoaded))
        return;
    m_fastForward = enabled;
    m_resamplePosition = 0;
    m_timer.setInterval(frameInterval());
    update();   // shows or hides the label, even while paused
    emit fastForwardChanged();
}

void EmulatorView::setFastForwardSpeed(double speed)
{
    if (!(speed >= 1.0 && speed <= 4.0))
        return;
    m_fastForwardSpeed = qRound(speed * 100) / 100.0;   // two decimals at most
    QSettings(settingsFile(), QSettings::IniFormat).setValue("fastForward/speed", m_fastForwardSpeed);
    m_timer.setInterval(frameInterval());
    emit fastForwardSettingsChanged();
}

void EmulatorView::setFastForwardLabel(bool visible)
{
    m_fastForwardLabel = visible;
    QSettings(settingsFile(), QSettings::IniFormat).setValue("fastForward/showLabel", visible);
    update();
    emit fastForwardSettingsChanged();
}

bool EmulatorView::darkMode() const
{
    return QSettings(settingsFile(), QSettings::IniFormat).value("ui/darkMode", false).toBool();
}

void EmulatorView::setDarkMode(bool enabled)
{
    QSettings(settingsFile(), QSettings::IniFormat).setValue("ui/darkMode", enabled);
    emit darkModeChanged();
}

// With sound we check every millisecond and let the audio set the pace.
// Without it, one frame per tick is the best we can do
int EmulatorView::frameInterval() const
{
    if (m_audio)
        return 1;
    const double speed = m_fastForward ? m_fastForwardSpeed : 1.0;
    return qMax(1, qRound(1000.0 / (m_fps * speed)));
}

QUrl EmulatorView::downloadsFolder() const
{
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
}

QString EmulatorView::stateFileName() const
{
    return QFileInfo(m_statePath).fileName();
}

// A state file holds a small header (which core and game) and then the snapshot
QString EmulatorView::saveState(const QUrl &file)
{
    if (!m_gameLoaded)
        return "No game is running";

    m_hw.makeCurrent();   // the core may read from the graphics card
    const size_t size = m_serializeSize();
    QByteArray state(static_cast<qsizetype>(size), 0);
    if (size == 0 || !m_serialize(state.data(), size))
        return "This core could not create a save state";

    // QSaveFile replaces the old state only once the new one is complete
    QSaveFile output(file.isEmpty() ? m_statePath : file.toLocalFile());
    if (!output.open(QIODevice::WriteOnly))
        return "Could not write the state file";
    QDataStream stream(&output);
    stream.setVersion(QDataStream::Qt_6_0);
    stream << stateMagic << m_coreId << stateFileName() << state;
    if (stream.status() != QDataStream::Ok || !output.commit())
        return "Could not write the state file";
    return QString();
}

QString EmulatorView::loadState(const QUrl &file)
{
    if (!m_gameLoaded)
        return "No game is running";

    QFile input(file.isEmpty() ? m_statePath : file.toLocalFile());
    if (!input.exists())
        return "There is no saved state for this game yet";
    if (!input.open(QIODevice::ReadOnly))
        return "Could not read the state file";

    QDataStream stream(&input);
    stream.setVersion(QDataStream::Qt_6_0);
    quint32 magic = 0;
    stream >> magic;
    if (magic != stateMagic)
        return "That file is not a LocalEmu save state";
    QString core, game;
    QByteArray state;
    stream >> core >> game >> state;
    if (stream.status() != QDataStream::Ok || state.isEmpty())
        return "The state file is damaged";
    // Loading another game's state could crash the core or ruin the save
    if (core != m_coreId || game != stateFileName())
        return "That state belongs to another game or core";

    // Loading also rewinds the cartridge memory, so keep a copy of the save
    // as it was before the first load of this session
    writeSave();
    if (!m_saveBackedUp && QFile::exists(m_savePath)) {
        QFile::remove(m_savePath + ".bak");
        m_saveBackedUp = QFile::copy(m_savePath, m_savePath + ".bak");
    }

    m_hw.makeCurrent();
    if (!m_unserialize(state.constData(), static_cast<size_t>(state.size())))
        return "The core could not load that state";
    m_pending.clear();   // sound from before the jump
    return QString();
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
    m_hw.makeCurrent();   // does nothing for cores that draw with the CPU
    if (!m_audio) {
        m_run();
        return;
    }

    // The device stopped (headphones unplugged, for example): carry on muted
    if (m_audio->state() == QAudio::StoppedState) {
        m_audio.reset();
        m_audioDevice = nullptr;
        m_pending.clear();
        m_timer.start(frameInterval());
        return;
    }

    // Run a frame only while the sound queue is low. One per tick: running
    // several in a row would hide all pictures but the last one
    if (m_audio->bufferSize() - m_audio->bytesFree() + m_pending.size() < m_audioTarget) {
        m_run();
    }
    // Hand over the sound, including what did not fit last time
    const qint64 written = m_audioDevice->write(m_pending);
    if (written > 0)
        m_pending.remove(0, written);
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

    const QRectF target = frameRect();
    // Sharp pixels when enlarging. When the picture is bigger than the window
    // (higher resolutions), smoothing keeps the extra detail from flickering
    painter->setRenderHint(QPainter::SmoothPixmapTransform, m_frame.width() > target.width());
    painter->drawImage(target, m_frame);

    if (!m_fastForward || !m_fastForwardLabel)
        return;
    const QString text = "Fast Forward";
    QFont font = painter->font();
    font.setPixelSize(16);
    font.setBold(true);
    painter->setFont(font);
    const QSizeF size = QFontMetricsF(font).size(Qt::TextSingleLine, text) + QSizeF(20, 10);
    const QRectF box(target.topLeft() + QPointF(10, 10), size);
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, 225));   // almost opaque black
    painter->drawRoundedRect(box, 5, 5);
    painter->setPen(Qt::white);
    painter->drawText(box, Qt::AlignCenter, text);
}

// The frame scaled to fit the item, keeping its aspect ratio, and centered
QRectF EmulatorView::frameRect() const
{
    const QSizeF shape = m_aspect > 0 ? QSizeF(m_aspect, 1) : QSizeF(m_frame.size());
    const QSizeF size = shape.scaled(boundingRect().size(), Qt::KeepAspectRatio);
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
    // Also show which PS2 game was detected and which database is used
    const bool gameDatabase = std::strstr(format, "GameDB") || std::strstr(format, "GameIndex");
    if (level < RETRO_LOG_WARN && !gameDatabase)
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
        *static_cast<const char **>(data) = s_instance->m_system.constData();
        return true;
    case RETRO_ENVIRONMENT_SET_VARIABLES: {
        // The core lists its options as "Description; default|other|other".
        // For the PS2 BIOS the values are the valid files it found
        for (auto *option = static_cast<const retro_variable *>(data); option->key; ++option) {
            if (std::strcmp(option->key, "pcsx2_bios") != 0)
                continue;
            const QByteArray text(option->value);
            const int start = text.indexOf("; ") + 2;
            const int end = text.indexOf('|', start);
            s_instance->m_ps2Bios = text.mid(start, end < 0 ? -1 : end - start);
        }
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        // Core options: we set a few, every other keeps the core's default
        auto *variable = static_cast<retro_variable *>(data);
        // LRPS2 does not pick a BIOS by itself: we answer with the first one
        if (std::strcmp(variable->key, "pcsx2_bios") == 0 && !s_instance->m_ps2Bios.isEmpty()) {
            variable->value = s_instance->m_ps2Bios.constData();
            return true;
        }
        // Runs the PS2's vector unit (heavy 3D maths) on another processor core
        if (std::strcmp(variable->key, "pcsx2_mtvu") == 0) {
            variable->value = "enabled";
            return true;
        }
        // More drawing threads than the default 2, for menus full of effects
        if (std::strcmp(variable->key, "pcsx2_sw_renderer_threads") == 0) {
            variable->value = "8";
            return true;
        }
        // Lets system/pcsx2/resources/GameIndex.yaml replace the per-game fixes
        // built into the core. Without that file, the built-in ones are used
        if (std::strcmp(variable->key, "pcsx2_use_external_gameindex") == 0) {
            variable->value = "enabled";
            return true;
        }
        if (std::strcmp(variable->key, "pcsx2_upscale_multiplier") == 0) {
            const int multiplier = s_instance->ps2Resolution();
            variable->value = multiplier == 4 ? "4x" : multiplier == 2 ? "2x" : "1x (Native)";
            return true;
        }
        // PS2 draws with the graphics card, or with the CPU if OpenGL 3.3 is
        // missing. Set LOCALEMU_PS2_SOFTWARE=1 to force the CPU and compare
        if (std::strcmp(variable->key, "pcsx2_renderer") == 0) {
            const bool gpu = !qEnvironmentVariableIsSet("LOCALEMU_PS2_SOFTWARE")
                             && s_instance->m_hw.create(3, 3);
            variable->value = gpu ? "OpenGL" : "Software (SW)";
            return true;
        }
        if (std::strcmp(variable->key, "pcsx_rearmed_analog_combo") == 0) {
            variable->value = "l1+r1+select";   // the DualShock's "Analog" button
            return true;
        }
        if (std::strcmp(variable->key, "pcsx_rearmed_memcard1") == 0) {
            variable->value = "libretro";   // we write the memory card to the .srm
            return true;
        }
        if (std::strcmp(variable->key, "pcsx_rearmed_memcard2") == 0) {
            variable->value = "disabled";
            return true;
        }
        variable->value = nullptr;
        return false;
    }
    case RETRO_ENVIRONMENT_SET_HW_RENDER: {
        // Only for PS2: other cores keep drawing with the CPU, as before
        auto *callback = static_cast<retro_hw_render_callback *>(data);
        if (s_instance->m_coreId != "pcsx2"
            || callback->context_type != RETRO_HW_CONTEXT_OPENGL_CORE
            || !s_instance->m_hw.create(callback->version_major, callback->version_minor))
            return false;
        callback->get_current_framebuffer = currentFramebuffer;
        callback->get_proc_address = procAddress;
        s_instance->m_hwCallback = *callback;
        s_instance->m_hwRequested = true;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *static_cast<const char **>(data) = s_instance->m_coreSaves.constData();
        return true;
    default:
        return false;
    }
}

void EmulatorView::videoRefresh(const void *data, unsigned width, unsigned height, size_t pitch)
{
    if (!data)   // duplicated frame
        return;
    if (data == RETRO_HW_FRAME_BUFFER_VALID) {   // drawn by the graphics card
        const QImage picture = s_instance->m_hw.readFrame(width, height);
        if (!picture.isNull())   // nothing to collect on the first one
            s_instance->m_frame = picture;
    } else {
        // copy() because the buffer belongs to the core
        s_instance->m_frame = QImage(static_cast<const uchar *>(data), width, height,
                                     pitch, s_instance->m_format).copy();
    }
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
    EmulatorView *view = s_instance;
    if (!view->m_audioDevice)
        return frames;

    const qsizetype frameBytes = 2 * sizeof(int16_t);
    if (!view->m_fastForward) {
        view->m_pending.append(reinterpret_cast<const char *>(data), frames * frameBytes);
        return frames;
    }
    // Fast forward: keep one of every "speed" sound frames. Each video frame then
    // fills less of the audio queue, so tick() runs the game that many times faster
    double position = view->m_resamplePosition;
    for (; position < frames; position += view->m_fastForwardSpeed) {
        const int16_t *frame = data + 2 * static_cast<size_t>(position);
        view->m_pending.append(reinterpret_cast<const char *>(frame), frameBytes);
    }
    view->m_resamplePosition = position - frames;
    return frames;
}

// The core calls this once per frame, before asking for the buttons
void EmulatorView::inputPoll()
{
    s_instance->m_gamepad.poll();
}

int16_t EmulatorView::inputState(unsigned port, unsigned device, unsigned index, unsigned id)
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
    if (device == RETRO_DEVICE_ANALOG && index <= RETRO_DEVICE_INDEX_ANALOG_RIGHT) {
        const bool right = index == RETRO_DEVICE_INDEX_ANALOG_RIGHT;
        const bool vertical = id == RETRO_DEVICE_ID_ANALOG_Y;
        const SDL_GamepadAxis axis = right ? (vertical ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_RIGHTX)
                                           : (vertical ? SDL_GAMEPAD_AXIS_LEFTY : SDL_GAMEPAD_AXIS_LEFTX);
        return s_instance->m_gamepad.stick(axis);
    }
    if (device != RETRO_DEVICE_JOYPAD)
        return 0;
    // Some cores (LRPS2) ask for all the buttons at once, one bit each
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK) {
        uint16_t mask = 0;
        for (unsigned button = 0; button <= RETRO_DEVICE_ID_JOYPAD_R3; ++button) {
            if (s_instance->m_input.isPressed(button, s_instance->m_keys))
                mask |= 1u << button;
        }
        return static_cast<int16_t>(mask);
    }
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
