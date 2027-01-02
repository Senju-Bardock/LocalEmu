#pragma once

#include <QAudioSink>
#include <QByteArray>
#include <QImage>
#include <QLibrary>
#include <QPoint>
#include <QQuickPaintedItem>
#include <QSet>
#include <QTimer>
#include <QUrl>

#include <memory>

#include "Gamepad.h"
#include "HwContext.h"
#include "InputSettings.h"
#include "TimeStretcher.h"
#include "libretro.h"

// QML item that loads a libretro core, runs the game and draws it.
// The libretro API uses global functions, so there can only be one view.
class EmulatorView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString coreId READ coreId NOTIFY coreIdChanged)
    Q_PROPERTY(InputSettings *input READ input CONSTANT)
    Q_PROPERTY(bool gameLoaded READ gameLoaded NOTIFY gameLoadedChanged)
    Q_PROPERTY(bool saveToFile READ saveToFile WRITE setSaveToFile NOTIFY stateSettingsChanged)
    Q_PROPERTY(bool loadFromFile READ loadFromFile WRITE setLoadFromFile NOTIFY stateSettingsChanged)
    Q_PROPERTY(int ps2Resolution READ ps2Resolution WRITE setPs2Resolution NOTIFY ps2ResolutionChanged)
    Q_PROPERTY(QUrl downloadsFolder READ downloadsFolder CONSTANT)
    Q_PROPERTY(bool fastForward READ fastForward WRITE setFastForward NOTIFY fastForwardChanged)
    Q_PROPERTY(double fastForwardSpeed READ fastForwardSpeed WRITE setFastForwardSpeed NOTIFY fastForwardSettingsChanged)
    Q_PROPERTY(bool fastForwardLabel READ fastForwardLabel WRITE setFastForwardLabel NOTIFY fastForwardSettingsChanged)
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY darkModeChanged)

public:
    explicit EmulatorView(QQuickItem *parent = nullptr);
    ~EmulatorView() override;

    Q_INVOKABLE bool load(const QUrl &corePath, const QUrl &romPath);
    Q_INVOKABLE void unload();
    Q_INVOKABLE void setPaused(bool paused);
    // Save states. An empty url means the slot inside the emulator.
    // Both return an error message, or an empty string if all went well
    Q_INVOKABLE QString saveState(const QUrl &file = QUrl());
    Q_INVOKABLE QString loadState(const QUrl &file = QUrl());
    Q_INVOKABLE QString stateFileName() const;   // suggested name for a new file

    QString status() const { return m_status; }
    QString coreId() const { return m_coreId; }
    InputSettings *input() { return &m_input; }
    bool gameLoaded() const { return m_gameLoaded; }
    void paint(QPainter *painter) override;

    // State settings, remembered between runs
    bool saveToFile() const;
    bool loadFromFile() const;
    void setSaveToFile(bool enabled);
    void setLoadFromFile(bool enabled);
    QUrl downloadsFolder() const;

    // 1, 2 or 4 times the PS2's own resolution, read when a game loads
    int ps2Resolution() const;
    void setPs2Resolution(int multiplier);

    // Fast forward: on or off is not remembered, its settings are
    bool fastForward() const { return m_fastForward; }
    double fastForwardSpeed() const { return m_fastForwardSpeed; }
    bool fastForwardLabel() const { return m_fastForwardLabel; }
    void setFastForward(bool enabled);
    void setFastForwardSpeed(double speed);   // ignored outside 1 to 4
    void setFastForwardLabel(bool visible);

    bool darkMode() const;
    void setDarkMode(bool enabled);

signals:
    void statusChanged();
    void coreIdChanged();
    void gameLoadedChanged();
    void stateSettingsChanged();
    void ps2ResolutionChanged();
    void fastForwardChanged();
    void fastForwardSettingsChanged();
    void darkModeChanged();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;

private:
    // Callbacks invoked by the core
    static bool environment(unsigned cmd, void *data);
    static void videoRefresh(const void *data, unsigned width, unsigned height, size_t pitch);
    static void audioSample(int16_t left, int16_t right);
    static size_t audioBatch(const int16_t *data, size_t frames);
    static void inputPoll();
    static int16_t inputState(unsigned port, unsigned device, unsigned index, unsigned id);

    // Given to cores that draw with the graphics card
    static uintptr_t currentFramebuffer();
    static retro_proc_address_t procAddress(const char *name);

    bool startHardwareRender(const retro_system_av_info &av);

    bool fail(const QString &message);
    QRectF frameRect() const;              // where the game is drawn inside the item
    void movePointer(const QPointF &position);
    void loadSave();
    void writeSave();
    void startAudio(double sampleRate);
    int frameInterval() const;            // timer interval in milliseconds
    void tick();
    void setStatus(const QString &status);

    static EmulatorView *s_instance;

    QLibrary m_core;
    bool m_initialized = false;
    bool m_gameLoaded = false;
    void (*m_run)() = nullptr;
    void (*m_unloadGame)() = nullptr;
    void (*m_deinit)() = nullptr;
    void *(*m_memoryData)(unsigned) = nullptr;
    size_t (*m_memorySize)(unsigned) = nullptr;
    size_t (*m_serializeSize)() = nullptr;
    bool (*m_serialize)(void *, size_t) = nullptr;
    bool (*m_unserialize)(const void *, size_t) = nullptr;

    QByteArray m_rom;       // the core may keep reading it while you play
    QByteArray m_romPath;
    QByteArray m_directory;
    QByteArray m_system;    // where cores look for BIOS files
    QByteArray m_coreSaves; // folder for cores that write their own saves
    QByteArray m_ps2Bios;   // file name of the BIOS that LRPS2 found
    double m_aspect = 0;    // forced picture shape, 0 means square pixels
    QString m_savePath;     // .srm file in the app's data folder
    QByteArray m_lastSave;  // what is already on disk
    QString m_statePath;    // the one save state slot of this game
    bool m_saveBackedUp = false;
    QTimer m_saveTimer;

    HwContext m_hw;
    retro_hw_render_callback m_hwCallback = {};   // filled in by the core
    bool m_hwRequested = false;  // the core asked to draw with OpenGL
    bool m_hwStarted = false;    // context_reset has been called

    QImage m_frame;
    QImage::Format m_format = QImage::Format_RGB555;
    QSet<int> m_keys;           // keys being held
    QPoint m_pointer;           // touch position, in libretro units
    bool m_touching = false;    // left mouse button held on the game
    Gamepad m_gamepad;
    InputSettings m_input{m_gamepad};
    QString m_coreId;           // "gambatte" for gambatte_libretro.dll
    QTimer m_timer;

    std::unique_ptr<QAudioSink> m_audio;
    QIODevice *m_audioDevice = nullptr;  // where the samples are written
    QByteArray m_pending;                // sound not yet accepted by the device
    qsizetype m_audioTarget = 0;         // bytes we try to keep queued
    QString m_status;

    bool m_fastForward = false;
    double m_fastForwardSpeed = 2.0;
    bool m_fastForwardLabel = true;
    TimeStretcher m_stretcher;           // keeps the pitch while fast forwarding
    double m_fps = 60.0;                 // the game's own frame rate
};
