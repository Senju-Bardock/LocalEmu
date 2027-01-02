import QtQuick
import QtQuick.Controls

// A label on the left and a pill-shaped switch on the right
Switch {
    id: control
    focusPolicy: Qt.TabFocus
    padding: 2

    indicator: Rectangle {
        x: control.width - width - control.rightPadding
        anchors.verticalCenter: parent.verticalCenter
        implicitWidth: 44
        implicitHeight: 24
        radius: height / 2
        color: control.checked ? "#3498db" : "#95a5a6"
        border.width: control.visualFocus ? 2 : 0
        border.color: control.palette.windowText

        Rectangle {
            x: control.checked ? parent.width - width - 4 : 4
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            radius: 8
            color: "#ecf0f1"
            Behavior on x { NumberAnimation { duration: 120 } }
        }
    }

    contentItem: Label {
        text: control.text
        rightPadding: control.indicator.width + 8
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
