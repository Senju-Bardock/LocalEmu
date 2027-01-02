import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import LocalEmu

ApplicationWindow {
    id: window
    width: 640
    height: 620
    visible: true
    title: "LocalEmu"
    color: "#111111"

    property url core            // last core picked by hand
    property bool playing: false // is there a game loaded?
    property bool showLibrary: true
    property string message
    property url game            // last game started
    readonly property var view: emulator

    // Picks the core from the game's extension and starts it
    function play(game) {
        let gameCore = library.coreFor(game)
        const known = /\.(gb|gbc|gba|nds|cue|chd|pbp|m3u|iso|img|bin|cso|zso|elf)$/i.test(game.toString())
        if (gameCore.toString() === "" && !known)
            gameCore = core
        if (gameCore.toString() === "") {
            message = "Pick the core for this console once with \"Choose core\" "
                    + "(Gambatte for GB and GBC, mGBA for GBA, melonDS DS for DS, PCSX ReARMed for PS1, LRPS2 for PS2)."
            showLibrary = true
            return
        }
        window.game = game
        playing = emulator.load(gameCore, game)
        message = playing ? "" : emulator.status
        showLibrary = !playing
        if (playing)
            emulator.forceActiveFocus()
    }

    // The game waits while the library is on screen
    function toggleLibrary() {
        showLibrary = !showLibrary
        emulator.setPaused(showLibrary)
        if (showLibrary)
            library.refresh()
        else
            emulator.forceActiveFocus()
    }

    // Shows a short notice over the game
    function notify(text) {
        notice.text = text
        noticeTimer.restart()
    }

    function report(error, success) {
        notify(error === "" ? success : error)
    }

    // Lets the game run again after a window or dialog closes
    function resume() {
        emulator.setPaused(showLibrary)
        emulator.forceActiveFocus()
    }

    function saveState() {
        if (!emulator.saveToFile)
            return report(emulator.saveState(), "State saved")
        emulator.setPaused(true)   // the game waits at this exact moment
        const folder = emulator.downloadsFolder
        stateSaveDialog.currentFolder = folder
        stateSaveDialog.selectedFile = folder + "/" + encodeURIComponent(emulator.stateFileName())
        stateSaveDialog.open()
    }

    function loadState() {
        if (!emulator.loadFromFile)
            return report(emulator.loadState(), "State loaded")
        emulator.setPaused(true)
        stateLoadDialog.currentFolder = emulator.downloadsFolder
        stateLoadDialog.open()
    }

    header: ToolBar {
        Row {
            ToolButton {
                text: window.showLibrary && window.playing ? "Back to game" : "Library"
                enabled: window.playing
                focusPolicy: Qt.NoFocus
                onClicked: window.toggleLibrary()
            }
            ToolButton { text: "Choose core"; focusPolicy: Qt.NoFocus; onClicked: coreDialog.open() }
            ToolButton { text: "Open game"; focusPolicy: Qt.NoFocus; onClicked: romDialog.open() }
            ToolButton { text: "Settings"; focusPolicy: Qt.NoFocus; onClicked: settingsMenu.open() }
            ToolButton {
                text: "Save state"; focusPolicy: Qt.NoFocus
                enabled: emulator.gameLoaded && !window.showLibrary
                onClicked: window.saveState()
            }
            ToolButton {
                text: "Load state"; focusPolicy: Qt.NoFocus
                enabled: emulator.gameLoaded && !window.showLibrary
                onClicked: window.loadState()
            }
        }
    }

    EmulatorView {
        id: emulator
        anchors.fill: parent
        visible: !window.showLibrary
        focus: true
    }

    Library { id: library }

    LibraryView {
        anchors.fill: parent
        visible: window.showLibrary
        library: library
        message: window.message
        onPlay: (game) => window.play(game)
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        width: notice.implicitWidth + 24
        height: notice.implicitHeight + 12
        radius: 4
        color: "#cc000000"
        visible: noticeTimer.running
        Label { id: notice; anchors.centerIn: parent; color: "white" }
        Timer { id: noticeTimer; interval: 2500 }
    }

    // The other settings windows open on top of this one,
    // so closing them brings you back here
    Popup {
        id: settingsMenu
        anchors.centerIn: Overlay.overlay
        width: 260
        modal: true
        focus: true
        onAboutToShow: emulator.setPaused(true)
        onClosed: window.resume()

        contentItem: ColumnLayout {
            focus: true
            Label { text: "Settings"; font.bold: true }
            Button { text: "Input settings"; Layout.fillWidth: true; onClicked: inputDialog.open() }
            Button { text: "State settings"; Layout.fillWidth: true; onClicked: stateDialog.open() }
            RowLayout {
                Label { text: "PS2 resolution"; Layout.fillWidth: true }
                ComboBox {
                    textRole: "text"
                    valueRole: "value"
                    model: [
                        { text: "1x (original)", value: 1 },
                        { text: "2x", value: 2 },
                        { text: "4x", value: 4 }
                    ]
                    Component.onCompleted: currentIndex = indexOfValue(emulator.ps2Resolution)
                    onActivated: emulator.ps2Resolution = currentValue
                }
            }
            Label {
                text: "Applies when the game starts. Save your state before restarting."
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Button {
                text: "Restart game"
                visible: window.playing && emulator.coreId === "pcsx2"
                Layout.fillWidth: true
                onClicked: {
                    window.play(window.game)
                    settingsMenu.close()
                }
            }
            Button { text: "Close"; Layout.alignment: Qt.AlignRight; onClicked: settingsMenu.close() }
        }
    }

    StateSettingsDialog {
        id: stateDialog
        emulator: window.view
        onClosed: settingsMenu.contentItem.forceActiveFocus()
    }

    InputSettingsDialog {
        id: inputDialog
        input: emulator.input
        currentCore: emulator.coreId
        onClosed: settingsMenu.contentItem.forceActiveFocus()
    }

    FileDialog {
        id: stateSaveDialog
        title: "Save state"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "state"
        nameFilters: ["Save states (*.state)"]
        onAccepted: {
            window.report(emulator.saveState(selectedFile), "State saved")
            window.resume()
        }
        onRejected: window.resume()
    }

    FileDialog {
        id: stateLoadDialog
        title: "Load state"
        nameFilters: ["Save states (*.state)", "All files (*)"]
        onAccepted: {
            window.report(emulator.loadState(selectedFile), "State loaded")
            window.resume()
        }
        onRejected: window.resume()
    }

    FileDialog {
        id: coreDialog
        title: "Libretro core"
        nameFilters: ["Cores (*.dll *.so)"]
        onAccepted: {
            window.core = selectedFile
            library.rememberCore(selectedFile)
            window.message = ""
        }
    }

    FileDialog {
        id: romDialog
        title: "Game"
        nameFilters: ["Games (*.gb *.gbc *.gba *.nds *.cue *.chd *.pbp *.m3u *.iso *.img *.bin *.cso *.zso *.elf)", "All files (*)"]
        onAccepted: window.play(selectedFile)
    }
}
