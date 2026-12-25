import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import LocalEmu

ApplicationWindow {
    id: window
    width: 640
    height: 620
    visible: true
    title: "LocalEmu"
    color: "#111111"

    property url core
    property url rom

    function start() {
        if (core.toString() !== "" && rom.toString() !== "")
            emulator.load(core, rom)
    }

    header: ToolBar {
        Row {
            ToolButton { text: "Choose core"; focusPolicy: Qt.NoFocus; onClicked: coreDialog.open() }
            ToolButton { text: "Open game"; focusPolicy: Qt.NoFocus; onClicked: romDialog.open() }
        }
    }

    EmulatorView {
        id: emulator
        anchors.fill: parent
        focus: true
    }

    Label {
        anchors.centerIn: parent
        text: emulator.status
        color: "white"
    }

    FileDialog {
        id: coreDialog
        title: "Libretro core"
        nameFilters: ["Cores (*.dll *.so)"]
        onAccepted: { window.core = selectedFile; window.start() }
    }

    FileDialog {
        id: romDialog
        title: "Game"
        nameFilters: ["Game Boy (*.gb *.gbc)", "All files (*)"]
        onAccepted: { window.rom = selectedFile; window.start() }
    }
}
