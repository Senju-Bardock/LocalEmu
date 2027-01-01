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

enum class Disc { Ps1, Ps2, Other };

// A CD holds less than this, so anything bigger is a DVD: a PS2 game
constexpr qint64 largestCd = 900'000'000;

// Discs use the ISO 9660 file system. PlayStation ones are signed "PLAYSTATION",
// and their SYSTEM.CNF file says "BOOT2" on PS2 and "BOOT" on PS1.
Disc readDisc(const QString &path)
{
    QFile disc(path);
    const bool opened = disc.open(QIODevice::ReadOnly);
    const Disc bySize = opened && disc.size() > largestCd ? Disc::Ps2 : Disc::Ps1;
    if (!opened)
        return bySize;

    // Bytes per sector and where the data starts: .iso, then the two raw .bin kinds
    const struct { int size, offset; } layouts[] = {{2048, 0}, {2352, 24}, {2352, 16}};
    for (const auto &layout : layouts) {
        auto sector = [&](qint64 number) {
            if (!disc.seek(number * layout.size + layout.offset))
                return QByteArray();
            return disc.read(2048);
        };
        // Sector 16 describes the disc and says where the root folder is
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
                if (!folder.mid(at + 33, uchar(folder[at + 32])).toUpper().startsWith("SYSTEM.CNF"))
                    continue;
                const QByteArray boot = sector(qFromLittleEndian<quint32>(folder.constData() + at + 2));
                return boot.toUpper().contains("BOOT2") ? Disc::Ps2 : bySize;
            }
        }
        // Some early PS1 games have no SYSTEM.CNF, but they are still signed
        return volume.mid(8, 11) == "PLAYSTATION" ? bySize : Disc::Other;
    }
    return bySize;   // a format we cannot read
}

// A .chd is compressed, but its header tells how big the disc inside is
Disc readChd(const QFileInfo &game)
{
    QFile file(game.filePath());
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray header = file.read(40);
        if (header.size() == 40 && header.startsWith("MComprHD")
            && qFromBigEndian<quint32>(header.constData() + 12) == 5   // CHD version
            && qFromBigEndian<quint64>(header.constData() + 32) > quint64(largestCd))
            return Disc::Ps2;
    }
    // A PS2 game on a CD is as small as a PS1 one: go by the folder's name
    const QString folder = game.path().toLower();
    return folder.contains("ps2") || folder.contains("playstation 2") ? Disc::Ps2 : Disc::Ps1;
}

Disc discKind(const QFileInfo &game)
{
    const QString suffix = game.suffix().toLower();
    if (suffix == "iso" || suffix == "img" || suffix == "bin")
        return readDisc(game.filePath());
    if (suffix == "chd")
        return readChd(game);

    // A .cue or .m3u is a text file that names the real disc files
    QFile list(game.filePath());
    if ((suffix == "cue" || suffix == "m3u") && list.open(QIODevice::ReadOnly | QIODevice::Text)) {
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
            if (disc.suffix().toLower() != suffix)
                return discKind(disc);
            break;
        }
    }
    return Disc::Ps1;
}

// Null when the file is not a game of any console we know
const Console *consoleForGame(const QFileInfo &game)
{
    const Console *console = consoleFor(game.suffix());
    if (!console || QString(console->core) != "pcsx_rearmed")
        return console;
    switch (discKind(game)) {
    case Disc::Ps1: return console;
    case Disc::Ps2: return &playStation2;
    case Disc::Other: break;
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
            const Console *console = consoleForGame(file);
            if (!console)   // an .iso of something else, such as a Linux installer
                continue;
            m_games.append(QVariantMap{
                {"title", file.completeBaseName().replace('_', ' ')},
                {"console", console->name},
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
