#pragma once

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <array>

class Gamepad;

// Which key and which gamepad input press each console button.
// There are two copies: the "draft" being edited in the settings window
// and the "active" one used by the running game.
class InputSettings : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(int capturingRow READ capturingRow NOTIFY changed)
    Q_PROPERTY(bool capturingGamepad READ capturingGamepad NOTIFY changed)

public:
    explicit InputSettings(Gamepad &gamepad, QObject *parent = nullptr);

    // Used by the settings window
    Q_INVOKABLE QVariantList cores(const QString &currentCore) const;
    Q_INVOKABLE void edit(const QString &core);
    Q_INVOKABLE void startCapture(int row, bool gamepad);
    Q_INVOKABLE void cancelCapture();
    Q_INVOKABLE void captureKey(int key);
    Q_INVOKABLE void restoreDefaults();
    Q_INVOKABLE bool save();
    Q_INVOKABLE QStringList profiles() const;
    Q_INVOKABLE bool saveProfile(const QString &name);
    Q_INVOKABLE bool loadProfile(const QString &name);
    Q_INVOKABLE bool deleteProfiles(const QStringList &names);

    QVariantList rows() const;
    int capturingRow() const { return m_capturingRow; }
    bool capturingGamepad() const { return m_capturingGamepad; }

    // Used by the game
    void activate(const QString &core);
    bool usesKey(int key) const;
    bool isPressed(unsigned id, const QSet<int> &keys) const;

signals:
    void changed();

private:
    struct Binding {
        int key = 0;          // 0 means unassigned
        QStringList pad;      // a button can have several (d-pad and stick)
    };
    using Bindings = std::array<Binding, 16>;   // indexed by RETRO_DEVICE_ID_JOYPAD_*

    static Bindings defaults(const QString &core);
    static Bindings fromJson(const QJsonObject &object, const QString &core);
    static QJsonObject toJson(const Bindings &bindings);
    QString profileDirectory() const;
    void pollCapture();

    Gamepad &m_gamepad;
    QString m_editCore;
    QString m_activeCore;
    Bindings m_draft = defaults(QString());
    Bindings m_active = defaults(QString());

    int m_capturingRow = -1;
    bool m_capturingGamepad = false;
    bool m_waitingRelease = false;
    QTimer m_captureTimer;
};
