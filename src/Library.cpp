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
#include <QtEndian>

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
    {"cso", "PlayStation 2", "pcsx2"},
    {"zso", "PlayStation 2", "pcsx2"},
    {"elf", "PlayStation 2", "pcsx2", false},
    // A .bin is usually one track of a disc: the .cue is what you open
    {"cue", "PlayStation", "pcsx_rearmed"},
    {"chd", "PlayStation", "pcsx_rearmed"},
    {"pbp", "PlayStation", "pcsx_rearmed"},
    {"m3u", "PlayStation", "pcsx_rearmed"},
    {"iso", "PlayStation", "pcsx_rearmed"},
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

// Used instead of the table entry when a disc turns out to be a PS2 game
const Console playStation2 = {"", "PlayStation 2", "pcsx2"};

// A PS2 disc has a SYSTEM.CNF file with a "BOOT2" line; a PS1 disc says "BOOT".
// Discs use the ISO 9660 file system: sector 16 says where the root folder is.
bool isPs2Image(const QString &path)
{
    QFile disc(path);
    if (!disc.open(QIODevice::ReadOnly))
        return false;

    // Bytes per sector and where the data starts: .iso, then the two raw .bin kinds
    const struct { int size, offset; } layouts[] = {{2048, 0}, {2352, 24}, {2352, 16}};
    for (const auto &layout : layouts) {
        auto sector = [&](qint64 number) {
            if (!disc.seek(number * layout.size + layout.offset))
                return QByteArray();
            return disc.read(2048);
        };
        const QByteArray volume = sector(16);
        if (volume.size() < 2048 || volume.mid(1, 5) != "CD001")
            continue;

        // A folder record keeps its first sector at byte 2 and its size at byte 10
        const quint32 root = qFromLittleEndian<quint32>(volume.constData() + 156 + 2);
        const quint32 length = qFromLittleEndian<quint32>(volume.constData() + 156 + 10);
        for (quint32 i = 0; i < qMin(length / 2048, 32u); ++i) {
            const QByteArray folder = sector(root + i);
            // Each entry starts with its own length; 0 means no more in this sector
            for (int at = 0; at + 33 < folder.size() && folder[at] != 0; at += uchar(folder[at])) {
                if (folder.mid(at + 33, uchar(folder[at + 32])).startsWith("SYSTEM.CNF"))
                    return sector(qFromLittleEndian<quint32>(folder.constData() + at + 2)).contains("BOOT2");
            }
        }
        return false;
    }
    return false;
}

bool isPs2Game(const QFileInfo &game)
{
    const QString suffix = game.suffix().toLower();
    if (suffix == "iso" || suffix == "img" || suffix == "bin")
        return isPs2Image(game.filePath());

    // A .cue or .m3u is a text file that names the real disc files
    if (suffix == "cue" || suffix == "m3u") {
        QFile list(game.filePath());
        if (!list.open(QIODevice::ReadOnly | QIODevice::Text))
            return false;
        while (!list.atEnd()) {
            QString line = QString::fromUtf8(list.readLine()).trimmed();
            if (suffix == "cue") {
                if (!line.startsWith("FILE ", Qt::CaseInsensitive))
                    continue;
                line = line.section('"', 1, 1);
            } else if (line.isEmpty() || line.startsWith('#')) {
                continue;
            }
            const QFileInfo disc(game.dir(), line);
            // Only follow to another kind of file, so a list cannot loop
            return disc.suffix().toLower() != suffix && isPs2Game(disc);
        }
        return false;
    }

    // A .chd is compressed and cannot be read here: go by the folder's name
    const QString folder = game.path().toLower();
    return suffix == "chd" && (folder.contains("ps2") || folder.contains("playstation 2"));
}

const Console *consoleForGame(const QFileInfo &game)
{
    const Console *console = consoleFor(game.suffix());
    if (console && QString(console->core) == "pcsx_rearmed" && isPs2Game(game))
        return &playStation2;
    return console;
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
                {"console", consoleForGame(file)->name},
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
    const Console *console = consoleForGame(QFileInfo(game.toLocalFile()));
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
