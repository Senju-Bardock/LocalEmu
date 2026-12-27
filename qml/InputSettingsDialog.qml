import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

// Buttons use Qt.NoFocus so that Enter, Space or the arrows can be assigned
Popup {
    id: dialog
    required property var input     // the InputSettings object
    property string currentCore
    property bool gamepadTab: false
    property string message

    // A two-state button: filled when selected, plain when not
    component TabChoice: Basic.Button {
        id: choice
        property bool selected: false
        focusPolicy: Qt.NoFocus
        background: Rectangle {
            implicitWidth: 90
            implicitHeight: 30
            radius: 4
            color: choice.selected ? choice.palette.highlight
                 : choice.hovered ? choice.palette.midlight : choice.palette.button
            border.color: choice.selected ? choice.palette.highlight : choice.palette.mid
        }
        contentItem: Label {
            text: choice.text
            color: choice.selected ? choice.palette.highlightedText : choice.palette.buttonText
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // Puts the ticked profiles in an array
    function tickedProfiles() {
        const names = []
        for (let i = 0; i < deleteModel.count; ++i) {
            if (deleteModel.get(i).ticked)
                names.push(deleteModel.get(i).name)
        }
        return names
    }

    function tickAll(ticked) {
        for (let i = 0; i < deleteModel.count; ++i)
            deleteModel.setProperty(i, "ticked", ticked)
    }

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
            TabChoice {
                text: "Keyboard"; selected: !dialog.gamepadTab
                onClicked: { dialog.input.cancelCapture(); dialog.gamepadTab = false }
            }
            TabChoice {
                text: "Gamepad"; selected: dialog.gamepadTab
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
            Button {
                text: "Delete inputs"; focusPolicy: Qt.NoFocus
                onClicked: {
                    dialog.input.cancelCapture()
                    deleteModel.clear()
                    for (const name of dialog.input.profiles())
                        deleteModel.append({ name: name, ticked: false })
                    deleteDialog.open()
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
        footer: DialogButtonBox {
            Button { text: "Accept"; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
            Button { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
        }
        onOpened: profileName.forceActiveFocus()
        onAccepted: dialog.message = dialog.input.saveProfile(profileName.text)
                    ? "Profile saved: " + profileName.text.trim()
                    : "Could not save it. Use a name without \\ / : * ? \" < > | or dots."
        onClosed: dialog.contentItem.forceActiveFocus()
        // As the content item, the field always fits inside the box
        // The Windows style draws this field with loose corners, so we use
        // the Basic one and draw our own closed box
        contentItem: Basic.TextField {
            id: profileName
            color: palette.text
            onAccepted: nameDialog.accept()
            background: Rectangle {
                implicitHeight: 30
                color: profileName.palette.base
                border.color: profileName.activeFocus ? profileName.palette.highlight
                                                      : profileName.palette.mid
            }
        }
    }

    ListModel { id: deleteModel }

    Dialog {
        id: deleteDialog
        anchors.centerIn: parent
        modal: true
        width: 360
        onClosed: dialog.contentItem.forceActiveFocus()

        contentItem: ColumnLayout {
            RowLayout {
                Label { text: "Delete inputs"; font.bold: true; Layout.fillWidth: true }
                Button { text: "Select all"; focusPolicy: Qt.NoFocus; onClicked: dialog.tickAll(true) }
                Button { text: "Remove all"; focusPolicy: Qt.NoFocus; onClicked: dialog.tickAll(false) }
            }

            Label { visible: deleteModel.count === 0; text: "No saved profiles yet" }

            ListView {
                id: deleteList
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 220)   // scrolls if longer
                clip: true
                model: deleteModel
                ScrollBar.vertical: ScrollBar {}
                delegate: CheckBox {
                    required property int index
                    required property string name
                    required property bool ticked
                    text: name
                    checked: ticked
                    focusPolicy: Qt.NoFocus
                    onToggled: deleteModel.setProperty(index, "ticked", checked)
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                Button {
                    text: "Accept"; focusPolicy: Qt.NoFocus
                    onClicked: {
                        const names = dialog.tickedProfiles()
                        if (names.length > 0)
                            dialog.message = dialog.input.deleteProfiles(names)
                                    ? "Profiles deleted: " + names.length
                                    : "Some profiles could not be deleted"
                        deleteDialog.close()
                    }
                }
                Button { text: "Cancel"; focusPolicy: Qt.NoFocus; onClicked: deleteDialog.close() }
            }
        }
    }

    Dialog {
        id: loadDialog
        anchors.centerIn: parent
        modal: true
        title: "Load inputs"
        footer: DialogButtonBox {
            Button { text: "Cancel"; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
        }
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
