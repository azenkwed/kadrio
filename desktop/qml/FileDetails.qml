pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Dialog {
    scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
    id: dialog

    required property var media
    required property string duration

    title: qsTr("File details")
    modal: true
    focus: true
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(540, parent.width - 40)
    height: Math.min(implicitHeight, parent.height - 40)
    padding: 16
    standardButtons: Dialog.Close
    onMediaChanged: if (visible && !media.name) close()

    contentItem: ScrollView {
        id: scroll
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        ColumnLayout {
            width: scroll.availableWidth - 12
            spacing: 8

            Label {
                Layout.fillWidth: true
                text: dialog.media.name ?? ""
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                text: dialog.media.path ?? ""
                textFormat: Text.PlainText
                wrapMode: Text.WrapAnywhere
                color: Theme.colors.muted
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 6
                text: [dialog.media.format, dialog.media.size, dialog.duration].join("   ·   ")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
            Label {
                Layout.topMargin: 14
                text: qsTr("Tracks")
                color: Theme.colors.error
                font.weight: Font.DemiBold
            }
            Repeater {
                model: dialog.media.tracks ?? []
                delegate: ColumnLayout {
                    id: track
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 5
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: Theme.colors.midlight
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: track.modelData.title
                            textFormat: Text.PlainText
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Label {
                            visible: track.modelData.selected
                            text: qsTr("Selected")
                            color: Theme.colors.error
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: track.modelData.description
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        visible: text.length > 0
                        color: Theme.colors.muted
                    }
                }
            }
        }
    }
}
