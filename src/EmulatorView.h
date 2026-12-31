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
#include "InputSettings.h"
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

public:
    explicit EmulatorView(QQuickItem *parent = nullptr);
    ~EmulatorView() override;

    Q_INVOKABLE bool load(const QUrl &corePath, const QUrl &romPath);
    Q_INVOKABLE void unload();
    Q_INVOKABLE void setPaused(bool paused);

    QString status() const { return m_status; }
    QString coreId() const { return m_coreId; }
    InputSettings *input() { return &m_input; }
    void paint(QPainter *painter) override;

signals:
    void statusChanged();
    void coreIdChanged();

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

    bool fail(const QString &message);
    QRectF frameRect() const;              // where the game is drawn inside the item
    void movePointer(const QPointF &position);
    void loadSave();
    void writeSave();
    void startAudio(double sampleRate);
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

    QByteArray m_rom;       // the core may keep reading it while you play
    QByteArray m_romPath;
    QByteArray m_directory;
    QString m_savePath;     // .srm file in the app's data folder
    QByteArray m_lastSave;  // what is already on disk
    QTimer m_saveTimer;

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
};
