import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How fast "Fast Forward" goes, and whether it says so on screen
Popup {
    id: dialog
    required property var emulator   // it stores the choices

    anchors.centerIn: Overlay.overlay
    width: 360
    modal: true
    focus: true

    // Writes the stored speed in the box: 2, 2.5, 1.01...
    function showSpeed() {
        speedField.text = String(Number(dialog.emulator.fastForwardSpeed.toFixed(2)))
    }

    onAboutToShow: {
        slider.value = dialog.emulator.fastForwardSpeed
        showSpeed()
    }

    contentItem: ColumnLayout {
        focus: true
        spacing: 10

        Label { text: "Fast Forward speed"; font.bold: true }
        RowLayout {
            Slider {
                id: slider
                from: 1.01
                to: 4
                stepSize: 0.01
                Layout.fillWidth: true
                onMoved: {
                    dialog.emulator.fastForwardSpeed = value
                    dialog.showSpeed()
                }
            }
            Label { text: "x" }
            TextField {
                id: speedField
                Layout.preferredWidth: 60
                // Only 1 to 4 with up to two decimals can be typed at all
                validator: RegularExpressionValidator {
                    regularExpression: /[1-3]([.,]\d{0,2})?|4([.,]0{0,2})?/
                }
                onTextEdited: {
                    if (!acceptableInput)
                        return
                    dialog.emulator.fastForwardSpeed = Number(text.replace(",", "."))
                    slider.value = dialog.emulator.fastForwardSpeed
                }
                onAccepted: dialog.showSpeed()
                onActiveFocusChanged: if (!activeFocus) dialog.showSpeed()
            }
        }

        ToggleSwitch {
            text: "Show \"Fast Forward\" on screen"
            Layout.fillWidth: true
            checked: dialog.emulator.fastForwardLabel
            onToggled: dialog.emulator.fastForwardLabel = checked
        }

        Button { text: "Close"; Layout.alignment: Qt.AlignRight; onClicked: dialog.close() }
    }
}
