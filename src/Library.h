#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

// The list of games found in the user's folders, and which core runs each one
class Library : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList games READ games NOTIFY changed)
    Q_PROPERTY(QStringList folders READ folders NOTIFY changed)

public:
    explicit Library(QObject *parent = nullptr);

    QVariantList games() const { return m_games; }
    QStringList folders() const { return m_folders; }

    Q_INVOKABLE void addFolder(const QUrl &folder);
    Q_INVOKABLE void removeFolder(const QString &folder);
    Q_INVOKABLE void refresh();                        // scans the folders again
    Q_INVOKABLE void rememberCore(const QUrl &core);
    Q_INVOKABLE QUrl coreFor(const QUrl &game) const;  // empty if not known yet

signals:
    void changed();

private:
    void save() const;

    QStringList m_folders;
    QVariantMap m_cores;   // "gambatte" -> path of the library file
    QVariantList m_games;
};
