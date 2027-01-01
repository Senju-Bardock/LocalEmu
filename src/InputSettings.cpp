#include "InputSettings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeySequence>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <vector>

#include "Gamepad.h"
#include "libretro.h"

namespace {

struct Button {
    const char *name;
    unsigned id;
    int key;                       // default key
    std::vector<const char *> pad; // default gamepad inputs
};

// In libretro's layout (SNES style) A is the right button and B the bottom one
const std::vector<Button> &allButtons()
{
    static const std::vector<Button> buttons = {
        {"Up", RETRO_DEVICE_ID_JOYPAD_UP, Qt::Key_Up, {"b:dpup", "a:lefty:-"}},
        {"Down", RETRO_DEVICE_ID_JOYPAD_DOWN, Qt::Key_Down, {"b:dpdown", "a:lefty:+"}},
        {"Left", RETRO_DEVICE_ID_JOYPAD_LEFT, Qt::Key_Left, {"b:dpleft", "a:leftx:-"}},
        {"Right", RETRO_DEVICE_ID_JOYPAD_RIGHT, Qt::Key_Right, {"b:dpright", "a:leftx:+"}},
        {"A", RETRO_DEVICE_ID_JOYPAD_A, Qt::Key_X, {"b:b"}},
        {"B", RETRO_DEVICE_ID_JOYPAD_B, Qt::Key_Z, {"b:a"}},
        {"X", RETRO_DEVICE_ID_JOYPAD_X, Qt::Key_S, {"b:y"}},
        {"Y", RETRO_DEVICE_ID_JOYPAD_Y, Qt::Key_A, {"b:x"}},
        {"L", RETRO_DEVICE_ID_JOYPAD_L, Qt::Key_Q, {"b:leftshoulder"}},
        {"R", RETRO_DEVICE_ID_JOYPAD_R, Qt::Key_W, {"b:rightshoulder"}},
        {"L2", RETRO_DEVICE_ID_JOYPAD_L2, Qt::Key_E, {"a:lefttrigger:+"}},
        {"R2", RETRO_DEVICE_ID_JOYPAD_R2, Qt::Key_R, {"a:righttrigger:+"}},
        {"L3", RETRO_DEVICE_ID_JOYPAD_L3, Qt::Key_D, {"b:leftstick"}},
        {"R3", RETRO_DEVICE_ID_JOYPAD_R3, Qt::Key_F, {"b:rightstick"}},
        {"Select", RETRO_DEVICE_ID_JOYPAD_SELECT, Qt::Key_Backspace, {"b:back"}},
        {"Start", RETRO_DEVICE_ID_JOYPAD_START, Qt::Key_Return, {"b:start"}},
    };
    return buttons;
}

// Both PlayStations share the same pad layout
bool isPlayStation(const QString &core)
{
    return core == "pcsx_rearmed" || core == "pcsx2";
}

// Consoles only show the buttons they really have
std::vector<Button> buttonsFor(const QString &core)
{
    std::vector<Button> result;
    for (const Button &button : allButtons()) {
        const bool xy = button.id == RETRO_DEVICE_ID_JOYPAD_X || button.id == RETRO_DEVICE_ID_JOYPAD_Y;
        const bool lr = button.id == RETRO_DEVICE_ID_JOYPAD_L || button.id == RETRO_DEVICE_ID_JOYPAD_R;
        const bool extra = button.id == RETRO_DEVICE_ID_JOYPAD_L2 || button.id == RETRO_DEVICE_ID_JOYPAD_R2
                        || button.id == RETRO_DEVICE_ID_JOYPAD_L3 || button.id == RETRO_DEVICE_ID_JOYPAD_R3;
        // Only the PlayStation pad has a second pair of triggers and clickable sticks.
        // melonDS DS uses R2 to tap the screen with the right stick cursor
        const bool dsTap = core == "melondsds" && button.id == RETRO_DEVICE_ID_JOYPAD_R2;
        if (!isPlayStation(core) && extra && !dsTap)
            continue;
        // Game Boy has neither, Game Boy Advance only has L and R
        if (core == "gambatte" && (xy || lr))
            continue;
        if (core == "mgba" && xy)
            continue;
        result.push_back(button);
    }
    return result;
}

QString dataDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

QJsonObject readJson(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool writeJson(const QString &path, const QJsonObject &object)
{
    QSaveFile file(path);
    return QDir().mkpath(QFileInfo(path).path())
        && file.open(QIODevice::WriteOnly)
        && file.write(QJsonDocument(object).toJson()) > 0
        && file.commit();
}

QString keyName(int key)
{
    switch (key) {
    case 0: return "-";
    case Qt::Key_Shift: return "Shift";
    case Qt::Key_Control: return "Ctrl";
    case Qt::Key_Alt: return "Alt";
    default: return QKeySequence(key).toString();
    }
}

// SDL names the face buttons after the Xbox pad; show their position instead
QString padName(const QString &input)
{
    static const QHash<QString, QString> names = {
        {"b:a", "Bottom (Cross / B)"},      {"b:b", "Right (Circle / A)"},
        {"b:x", "Left (Square / Y)"},       {"b:y", "Top (Triangle / X)"},
        {"b:back", "Select (Create / -)"},  {"b:start", "Start (Options / +)"},
        {"b:leftshoulder", "L1 / L"},       {"b:rightshoulder", "R1 / R"},
        {"a:lefttrigger:+", "L2 / ZL"},     {"a:righttrigger:+", "R2 / ZR"},
        {"b:dpup", "D-pad up"},             {"b:dpdown", "D-pad down"},
        {"b:dpleft", "D-pad left"},         {"b:dpright", "D-pad right"},
        {"a:lefty:-", "L-stick up"},        {"a:lefty:+", "L-stick down"},
        {"a:leftx:-", "L-stick left"},      {"a:leftx:+", "L-stick right"},
        {"a:righty:-", "R-stick up"},       {"a:righty:+", "R-stick down"},
        {"a:rightx:-", "R-stick left"},     {"a:rightx:+", "R-stick right"},
    };
    return names.value(input, input.mid(2));
}

} // namespace

InputSettings::InputSettings(Gamepad &gamepad, QObject *parent) : QObject(parent), m_gamepad(gamepad)
{
    connect(&m_captureTimer, &QTimer::timeout, this, &InputSettings::pollCapture);
}

QVariantList InputSettings::cores(const QString &currentCore) const
{
    auto entry = [](const QString &id, const QString &name) {
        return QVariantMap{{"id", id}, {"name", name}};
    };
    QVariantList list{entry("gambatte", "Game Boy / Color (Gambatte)"),
                      entry("mgba", "Game Boy Advance (mGBA)"),
                      entry("melondsds", "Nintendo DS (melonDS DS)"),
                      entry("pcsx_rearmed", "PlayStation (PCSX ReARMed)"),
                      entry("pcsx2", "PlayStation 2 (LRPS2)")};
    const bool listed = std::any_of(list.cbegin(), list.cend(), [&](const QVariant &item) {
        return item.toMap()["id"] == currentCore;
    });
    if (!currentCore.isEmpty() && !listed)
        list.append(entry(currentCore, currentCore));
    return list;
}

// A console's buttons that it does not have stay unassigned
InputSettings::Bindings InputSettings::defaults(const QString &core)
{
    Bindings bindings;
    for (const Button &button : buttonsFor(core)) {
        bindings[button.id].key = button.key;
        for (const char *input : button.pad) {
            // On PlayStation the left stick is analog, not a second d-pad
            if (isPlayStation(core) && QString(input).startsWith("a:left")
                && !QString(input).startsWith("a:lefttrigger"))
                continue;
            bindings[button.id].pad.append(input);
        }
    }
    return bindings;
}

// Anything missing in the file keeps its default value
InputSettings::Bindings InputSettings::fromJson(const QJsonObject &object, const QString &core)
{
    Bindings bindings = defaults(core);
    const QJsonObject keys = object["keyboard"].toObject();
    const QJsonObject pads = object["gamepad"].toObject();
    for (const Button &button : buttonsFor(core)) {
        if (keys.contains(button.name))
            bindings[button.id].key = keys[button.name].toInt();
        if (pads.contains(button.name)) {
            bindings[button.id].pad.clear();
            for (const auto &input : pads[button.name].toArray())
                bindings[button.id].pad.append(input.toString());
        }
    }
    return bindings;
}

QJsonObject InputSettings::toJson(const Bindings &bindings)
{
    QJsonObject keys, pads;
    for (const Button &button : allButtons()) {
        keys[button.name] = bindings[button.id].key;
        pads[button.name] = QJsonArray::fromStringList(bindings[button.id].pad);
    }
    return {{"keyboard", keys}, {"gamepad", pads}};
}

void InputSettings::edit(const QString &core)
{
    cancelCapture();
    m_editCore = core;
    m_draft = fromJson(readJson(dataDirectory() + "/inputs.json")[core].toObject(), core);
    emit changed();
}

void InputSettings::activate(const QString &core)
{
    m_activeCore = core;
    m_active = fromJson(readJson(dataDirectory() + "/inputs.json")[core].toObject(), core);
}

QVariantList InputSettings::rows() const
{
    QVariantList rows;
    if (m_editCore.isEmpty())
        return rows;
    for (const Button &button : buttonsFor(m_editCore)) {
        QStringList pad;
        for (const QString &input : m_draft[button.id].pad)
            pad.append(padName(input));
        rows.append(QVariantMap{{"name", button.name},
                                {"keyboard", keyName(m_draft[button.id].key)},
                                {"gamepad", pad.isEmpty() ? QString("-") : pad.join(", ")}});
    }
    return rows;
}

void InputSettings::startCapture(int row, bool gamepad)
{
    m_capturingRow = row;
    m_capturingGamepad = gamepad;
    if (gamepad) {
        m_waitingRelease = true;
        m_captureTimer.start(16);
    } else {
        m_captureTimer.stop();
    }
    emit changed();
}

void InputSettings::cancelCapture()
{
    m_captureTimer.stop();
    m_capturingRow = -1;
    emit changed();
}

void InputSettings::captureKey(int key)
{
    if (m_capturingRow < 0)
        return;
    if (key == Qt::Key_Escape)
        return cancelCapture();
    if (m_capturingGamepad || key == 0 || key == Qt::Key_unknown)
        return;

    // One key can only press one button
    for (Binding &binding : m_draft) {
        if (binding.key == key)
            binding.key = 0;
    }
    m_draft[buttonsFor(m_editCore).at(m_capturingRow).id].key = key;
    cancelCapture();
}

void InputSettings::pollCapture()
{
    m_gamepad.poll();
    const QString input = m_gamepad.firstDown();
    if (m_waitingRelease) {          // ignore whatever was already held
        m_waitingRelease = !input.isEmpty();
        return;
    }
    if (input.isEmpty())
        return;

    for (Binding &binding : m_draft)
        binding.pad.removeAll(input);
    m_draft[buttonsFor(m_editCore).at(m_capturingRow).id].pad = QStringList{input};
    cancelCapture();
}

void InputSettings::restoreDefaults()
{
    cancelCapture();
    m_draft = defaults(m_editCore);
    emit changed();
}

// A single file holds the settings of every core
bool InputSettings::save()
{
    const QString path = dataDirectory() + "/inputs.json";
    QJsonObject all = readJson(path);
    all[m_editCore] = toJson(m_draft);
    if (!writeJson(path, all))
        return false;
    if (m_editCore == m_activeCore)
        m_active = m_draft;
    return true;
}

QString InputSettings::profileDirectory() const
{
    return dataDirectory() + "/profiles/" + m_editCore;
}

QStringList InputSettings::profiles() const
{
    QStringList names;
    const auto files = QDir(profileDirectory()).entryInfoList({"*.json"}, QDir::Files, QDir::Name);
    for (const QFileInfo &file : files)
        names.append(file.completeBaseName());
    return names;
}

bool InputSettings::saveProfile(const QString &name)
{
    // Characters Windows does not allow in file names
    static const QRegularExpression forbidden(R"([\\/:*?"<>|.])");
    const QString clean = name.trimmed();
    if (clean.isEmpty() || clean.contains(forbidden))
        return false;
    return writeJson(profileDirectory() + "/" + clean + ".json", toJson(m_draft));
}

bool InputSettings::loadProfile(const QString &name)
{
    const QJsonObject object = readJson(profileDirectory() + "/" + name + ".json");
    if (object.isEmpty())
        return false;
    cancelCapture();
    m_draft = fromJson(object, m_editCore);
    emit changed();
    return true;
}

bool InputSettings::deleteProfiles(const QStringList &names)
{
    const QStringList existing = profiles();
    bool ok = true;
    for (const QString &name : names) {
        // Only delete names we listed ourselves, never an arbitrary path
        if (!existing.contains(name) || !QFile::remove(profileDirectory() + "/" + name + ".json"))
            ok = false;
    }
    return ok;
}

bool InputSettings::usesKey(int key) const
{
    for (const Binding &binding : m_active) {
        if (binding.key == key)
            return true;
    }
    return false;
}

bool InputSettings::isPressed(unsigned id, const QSet<int> &keys) const
{
    if (id >= m_active.size())
        return false;
    const Binding &binding = m_active[id];
    if (keys.contains(binding.key))
        return true;
    for (const QString &input : binding.pad) {
        if (m_gamepad.isDown(input))
            return true;
    }
    return false;
}
