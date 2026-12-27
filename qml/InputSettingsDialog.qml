import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Buttons use Qt.NoFocus so that Enter, Space or the arrows can be assigned
Popup {
    id: dialog
    required property var input     // the InputSettings object
    property string currentCore
    property bool gamepadTab: false
    property string message

    anchors.centerIn: Overlay.overlay
    width: 520
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose

    onAboutToShow: {
        message = ""
        coreBox.model = input.cores(currentCore)
        coreBox.currentIndex = -1
        for (let i = 0; i < coreBox.model.length; ++i) {
            if (coreBox.model[i].id === currentCore)
                coreBox.currentIndex = i
        }
        input.edit(currentCore)
    }
    onClosed: input.cancelCapture()

    contentItem: ColumnLayout {
        focus: true
        Keys.onPressed: (event) => {
            if (dialog.input.capturingRow >= 0)
                dialog.input.captureKey(event.key)
            else if (event.key === Qt.Key_Escape)
                dialog.close()
            event.accepted = true
        }

        ComboBox {
            id: coreBox
            Layout.fillWidth: true
            focusPolicy: Qt.NoFocus
            textRole: "name"
            displayText: currentIndex < 0 ? "Choose a core" : currentText
            onActivated: (index) => dialog.input.edit(model[index].id)
        }

        RowLayout {
            visible: coreBox.currentIndex >= 0
            Button {
                text: "Keyboard"; focusPolicy: Qt.NoFocus; highlighted: !dialog.gamepadTab
                onClicked: { dialog.input.cancelCapture(); dialog.gamepadTab = false }
            }
            Button {
                text: "Gamepad"; focusPolicy: Qt.NoFocus; highlighted: dialog.gamepadTab
                onClicked: { dialog.input.cancelCapture(); dialog.gamepadTab = true }
            }
        }

        Repeater {
            model: dialog.input.rows
            RowLayout {
                required property var modelData
                required property int index
                Label { text: modelData.name; Layout.preferredWidth: 80 }
                Button {
                    Layout.fillWidth: true
                    focusPolicy: Qt.NoFocus
                    text: dialog.input.capturingRow === index
                          ? (dialog.gamepadTab ? "Press a gamepad button... (Esc cancels)"
                                               : "Press a key... (Esc cancels)")
                          : (dialog.gamepadTab ? modelData.gamepad : modelData.keyboard)
                    onClicked: dialog.input.startCapture(index, dialog.gamepadTab)
                }
            }
        }

        Label { visible: text !== ""; text: dialog.message; Layout.fillWidth: true; wrapMode: Text.Wrap }

        RowLayout {
            enabled: coreBox.currentIndex >= 0
            Button {
                text: "Save inputs file"; focusPolicy: Qt.NoFocus
                onClicked: { dialog.input.cancelCapture(); profileName.clear(); nameDialog.open() }
            }
            Button {
                text: "Load inputs"; focusPolicy: Qt.NoFocus
                onClicked: {
                    dialog.input.cancelCapture()
                    profileList.model = dialog.input.profiles()
                    loadDialog.open()
                }
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            Button {
                text: "Save"; focusPolicy: Qt.NoFocus; enabled: coreBox.currentIndex >= 0
                onClicked: {
                    if (dialog.input.save())
                        dialog.close()
                    else
                        dialog.message = "Could not save the settings"
                }
            }
            Button { text: "Cancel"; focusPolicy: Qt.NoFocus; onClicked: dialog.close() }
            Button {
                text: "Restore"; focusPolicy: Qt.NoFocus; enabled: coreBox.currentIndex >= 0
                onClicked: {
                    dialog.input.restoreDefaults()
                    dialog.message = "Default controls restored. Press Save to keep them."
                }
            }
        }
    }

    Dialog {
        id: nameDialog
        anchors.centerIn: parent
        modal: true
        title: "Profile name"
        width: 320
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: profileName.forceActiveFocus()
        onAccepted: dialog.message = dialog.input.saveProfile(profileName.text)
                    ? "Profile saved: " + profileName.text.trim()
                    : "Could not save it. Use a name without \\ / : * ? \" < > | or dots."
        onClosed: dialog.contentItem.forceActiveFocus()
        // As the content item, the field always fits inside the box
        contentItem: TextField { id: profileName; onAccepted: nameDialog.accept() }
    }

    Dialog {
        id: loadDialog
        anchors.centerIn: parent
        modal: true
        title: "Load inputs"
        standardButtons: Dialog.Cancel
        onClosed: dialog.contentItem.forceActiveFocus()
        ColumnLayout {
            Label { visible: profileList.count === 0; text: "No saved profiles yet" }
            Repeater {
                id: profileList
                Button {
                    required property string modelData
                    text: modelData
                    Layout.preferredWidth: 260
                    onClicked: {
                        if (dialog.input.loadProfile(modelData))
                            dialog.message = "Loaded: " + modelData + ". Press Save to use it."
                        loadDialog.close()
                    }
                }
            }
        }
    }
}
