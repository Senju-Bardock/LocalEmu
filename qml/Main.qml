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

    property url core            // last core picked by hand
    property bool playing: false // is there a game loaded?
    property bool showLibrary: true
    property string message

    // Picks the core from the game's extension and starts it
    function play(game) {
        let gameCore = library.coreFor(game)
        const known = /\.(gb|gbc|gba|nds)$/i.test(game.toString())
        if (gameCore.toString() === "" && !known)
            gameCore = core
        if (gameCore.toString() === "") {
            message = "Pick the core for this console once with \"Choose core\" "
                    + "(Gambatte for GB and GBC, mGBA for GBA, melonDS DS for DS)."
            showLibrary = true
            return
        }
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
            ToolButton { text: "Input settings"; focusPolicy: Qt.NoFocus; onClicked: inputDialog.open() }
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

    InputSettingsDialog {
        id: inputDialog
        input: emulator.input
        currentCore: emulator.coreId
        onAboutToShow: emulator.setPaused(true)
        onClosed: {
            emulator.setPaused(window.showLibrary)
            emulator.forceActiveFocus()
        }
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
        nameFilters: ["Games (*.gb *.gbc *.gba *.nds)", "All files (*)"]
        onAccepted: window.play(selectedFile)
    }
}
