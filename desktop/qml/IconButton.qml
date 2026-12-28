import QtQuick
import QtQuick.Controls.Basic

ToolButton {
    id: control

    required property string path
    property bool primary: false
    property bool filled: false
    property color ink: primary ? "#13151d" : checked ? "#ffae85" : "#f1f1f6"

    implicitWidth: primary ? 48 : 36
    implicitHeight: implicitWidth
    opacity: enabled ? 1 : 0.35
    Accessible.name: text
    ToolTip.visible: hovered && text.length > 0
    ToolTip.delay: 600
    ToolTip.text: text
    background: Rectangle {
        radius: width / 2
        color: control.primary ? (control.down ? "#ec936a" : control.hovered ? "#ffc3a0" : Theme.colors.accent)
                               : control.down ? "#464755" : control.hovered ? "#30323e" : "transparent"
        border.width: control.visualFocus ? 2 : 0
        border.color: "white"
    }
    contentItem: Item {
        VectorIcon {
            anchors.centerIn: parent
            glyph: control.path
            ink: control.ink
            filled: control.filled
        }
    }
}
