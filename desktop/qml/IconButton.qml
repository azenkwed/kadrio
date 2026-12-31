import QtQuick
import QtQuick.Controls.Basic

ToolButton {
    id: control

    required property string path
    property bool primary: false
    property bool filled: false
    property color ink: primary ? Theme.colors.onAccent : checked ? Theme.colors.accent : Theme.colors.text

    implicitWidth: primary ? 48 : 36
    implicitHeight: implicitWidth
    opacity: enabled ? 1 : 0.35
    Accessible.name: text
    ToolTip.visible: hovered && text.length > 0
    ToolTip.delay: 600
    ToolTip.text: text
    background: Rectangle {
        radius: width / 2
        color: control.primary ? (control.down ? Theme.colors.accentPressed : control.hovered ? Theme.colors.accentHover : Theme.colors.accent)
                               : control.down ? Theme.colors.pressed : control.hovered ? Theme.colors.hover : "transparent"
        border.width: control.visualFocus ? 2 : 0
        border.color: Theme.colors.text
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
