import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

MenuItem {
    id: command

    property string glyph: subMenu?.glyph ?? action?.glyph ?? ""
    property string hint: ShortcutKeys.display(action?.shortcut || "")

    implicitHeight: 32
    horizontalPadding: 10
    verticalPadding: 4
    indicator: null
    arrow: null
    contentItem: RowLayout {
        spacing: 9
        opacity: command.enabled ? 1 : 0.45
        VectorIcon {
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            glyph: command.glyph
            ink: command.highlighted ? Theme.colors.accent : Theme.colors.text
        }
        Label {
            Layout.fillWidth: true
            text: command.text
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: Theme.colors.text
        }
        VectorIcon {
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            visible: command.checked || !!command.subMenu
            glyph: command.subMenu ? "M9 6L15 12L9 18" : "M5 12L10 17L19 7"
            ink: command.checked ? Theme.colors.accent : Theme.colors.text
        }
        Label {
            visible: text.length > 0
            text: command.hint
            color: Theme.colors.muted
            font.pixelSize: 12
        }
    }
}
