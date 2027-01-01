import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Where "Save state" writes and "Load state" reads: the emulator or a file
Popup {
    id: dialog
    required property var emulator   // it stores the choices

    anchors.centerIn: Overlay.overlay
    width: 360
    modal: true
    focus: true

    // The buttons show the stored choice; nothing changes until "Save"
    onAboutToShow: {
        saveFile.checked = dialog.emulator.saveToFile
        saveSlot.checked = !dialog.emulator.saveToFile
        loadFile.checked = dialog.emulator.loadFromFile
        loadSlot.checked = !dialog.emulator.loadFromFile
    }

    contentItem: ColumnLayout {
        focus: true

        Label { text: "Save state settings"; font.bold: true }
        ColumnLayout {   // each group of radio buttons needs its own parent
            RadioButton { id: saveSlot; text: "Save in the emulator" }
            RadioButton { id: saveFile; text: "Save to a file (Downloads by default)" }
        }

        Label { text: "Load state settings"; font.bold: true }
        ColumnLayout {
            RadioButton { id: loadSlot; text: "Load from the emulator" }
            RadioButton { id: loadFile; text: "Load from a file I choose" }
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            Button {
                text: "Save"
                onClicked: {
                    dialog.emulator.saveToFile = saveFile.checked
                    dialog.emulator.loadFromFile = loadFile.checked
                    dialog.close()
                }
            }
            Button { text: "Cancel"; onClicked: dialog.close() }
        }
    }
}
