#include "Library.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace {

struct Console {
    const char *extension;
    const char *name;
    const char *core;
    bool listed = true;   // false: can be opened, but is not shown in the library
};

const Console consoles[] = {
    {"gb", "GameBoy", "gambatte"},
    {"gbc", "GameBoy Color", "gambatte"},
    {"gba", "GameBoy Advance", "mgba"},
    {"nds", "Nintendo DS", "melondsds"},
    // A .bin is usually one track of a disc: the .cue is what you open
    {"cue", "PlayStation", "pcsx_rearmed"},
    {"chd", "PlayStation", "pcsx_rearmed"},
    {"pbp", "PlayStation", "pcsx_rearmed"},
    {"m3u", "PlayStation", "pcsx_rearmed"},
    {"iso", "PlayStation", "pcsx_rearmed", false},
    {"img", "PlayStation", "pcsx_rearmed", false},
    {"bin", "PlayStation", "pcsx_rearmed", false},
};

const Console *consoleFor(const QString &extension)
{
    for (const Console &console : consoles) {
        if (extension.compare(console.extension, Qt::CaseInsensitive) == 0)
            return &console;
    }
    return nullptr;
}

QString settingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/library.json";
}

// A picture with the same name as the game is used as its cover
QUrl coverFor(const QFileInfo &game)
{
    for (const char *extension : {".png", ".jpg", ".jpeg"}) {
        const QString path = game.path() + "/" + game.completeBaseName() + extension;
        if (QFile::exists(path))
            return QUrl::fromLocalFile(path);
    }
    return {};
}

} // namespace

Library::Library(QObject *parent) : QObject(parent)
{
    QFile file(settingsPath());
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonObject settings = QJsonDocument::fromJson(file.readAll()).object();
        for (const auto &folder : settings["folders"].toArray())
            m_folders.append(folder.toString());
        m_cores = settings["cores"].toObject().toVariantMap();
    }
    refresh();
}

void Library::addFolder(const QUrl &folder)
{
    const QString path = folder.toLocalFile();
    if (path.isEmpty() || m_folders.contains(path))
        return;
    m_folders.append(path);
    save();
    refresh();
}

// Only removes it from the library: nothing is deleted from disk
void Library::removeFolder(const QString &folder)
{
    m_folders.removeAll(folder);
    save();
    refresh();
}

void Library::refresh()
{
    m_games.clear();
    QStringList filters;
    for (const Console &console : consoles) {
        if (console.listed)
            filters.append(QString("*.") + console.extension);
    }

    QSet<QString> seen;   // one folder may be inside another
    for (const QString &folder : m_folders) {
        QDirIterator files(folder, filters, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            const QFileInfo file(files.next());
            if (seen.contains(file.canonicalFilePath()))
                continue;
            seen.insert(file.canonicalFilePath());
            m_games.append(QVariantMap{
                {"title", file.completeBaseName().replace('_', ' ')},
                {"console", consoleFor(file.suffix())->name},
                {"path", QUrl::fromLocalFile(file.filePath())},
                {"cover", coverFor(file)},
            });
        }
    }

    std::sort(m_games.begin(), m_games.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["title"].toString().compare(b.toMap()["title"].toString(),
                                                     Qt::CaseInsensitive) < 0;
    });
    emit changed();
}

void Library::rememberCore(const QUrl &core)
{
    // "gambatte" for gambatte_libretro.dll
    const QString id = QFileInfo(core.toLocalFile()).completeBaseName().remove("_libretro");
    m_cores[id] = core.toLocalFile();
    save();
}

QUrl Library::coreFor(const QUrl &game) const
{
    const Console *console = consoleFor(QFileInfo(game.toLocalFile()).suffix());
    if (!console)
        return {};
    const QString path = m_cores.value(console->core).toString();
    return QFile::exists(path) ? QUrl::fromLocalFile(path) : QUrl();
}

void Library::save() const
{
    const QJsonObject settings{{"folders", QJsonArray::fromStringList(m_folders)},
                               {"cores", QJsonObject::fromVariantMap(m_cores)}};
    QSaveFile file(settingsPath());
    if (!QDir().mkpath(QFileInfo(settingsPath()).path()) || !file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(settings).toJson()) < 0 || !file.commit())
        qWarning("Could not save the library settings");
}
