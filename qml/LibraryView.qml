import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Grid with every game found. It only asks to play; Main.qml does the rest.
Rectangle {
    id: view
    required property var library
    property string message
    signal play(url game)

    color: "#111111"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12

        RowLayout {
            Label {
                text: "Library (" + view.library.games.length + ")"
                color: "white"; font.bold: true; font.pixelSize: 18
                Layout.fillWidth: true
            }
            Button { text: "Add folder"; focusPolicy: Qt.NoFocus; onClicked: folderDialog.open() }
            Button { text: "Folders"; focusPolicy: Qt.NoFocus; onClicked: foldersPopup.open() }
            Button { text: "Refresh"; focusPolicy: Qt.NoFocus; onClicked: view.library.refresh() }
        }

        GridView {
            id: grid
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            cellWidth: width / Math.max(1, Math.floor(width / 150))
            cellHeight: 190
            model: view.library.games
            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: card
                required property var modelData
                width: grid.cellWidth
                height: grid.cellHeight

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 6
                    radius: 8
                    color: mouse.containsMouse ? "#333333" : "#222222"

                    Column {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 6

                        Rectangle {
                            width: parent.width
                            height: 100
                            radius: 4
                            color: card.modelData.console === "GameBoy" ? "#4d6b3c"
                                 : card.modelData.console === "GameBoy Color" ? "#6b3c66"
                                 : card.modelData.console === "Nintendo DS" ? "#5a5a5a"
                                 : card.modelData.console === "PlayStation" ? "#6b5a3c"
                                 : card.modelData.console === "PlayStation 2" ? "#2f4f6b" : "#3c456b"
                            Image {
                                id: cover
                                anchors.fill: parent
                                source: card.modelData.cover
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                            }
                            Label {
                                anchors.centerIn: parent
                                visible: cover.status !== Image.Ready
                                text: card.modelData.console.replace("GameBoy ", "GameBoy\n")
                                horizontalAlignment: Text.AlignHCenter
                                color: "white"
                            }
                        }
                        Label {
                            width: parent.width
                            text: card.modelData.title
                            color: "white"
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                    }

                    MouseArea {
                        id: mouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: view.play(card.modelData.path)
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                visible: grid.count === 0
                text: "No games yet. Press \"Add folder\" and pick where you keep them."
                color: "#aaaaaa"
            }
        }

        Label {
            visible: text !== ""
            text: view.message
            color: "#ffcc66"
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }

    FolderDialog {
        id: folderDialog
        title: "Games folder"
        onAccepted: view.library.addFolder(selectedFolder)
    }

    Popup {
        id: foldersPopup
        anchors.centerIn: parent
        width: 480
        modal: true

        contentItem: ColumnLayout {
            Label { text: "Game folders"; font.bold: true }
            Label { visible: view.library.folders.length === 0; text: "No folders added" }
            Repeater {
                model: view.library.folders
                RowLayout {
                    required property string modelData
                    Label { text: modelData; elide: Text.ElideMiddle; Layout.fillWidth: true }
                    Button {
                        text: "Remove"; focusPolicy: Qt.NoFocus
                        onClicked: view.library.removeFolder(modelData)
                    }
                }
            }
            Label { text: "Removing a folder does not delete any file."; opacity: 0.7 }
        }
    }
}
