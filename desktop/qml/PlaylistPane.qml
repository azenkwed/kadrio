pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: pane

    required property PlayerController controller
    required property Action openFilesAction
    signal closeRequested()

    color: "#1d1e29"

    ColumnLayout {
        anchors { fill: parent; margins: 14 }
        spacing: 12
        RowLayout {
            Label {
                Layout.fillWidth: true
                text: qsTr("Playlist")
                font.pixelSize: 18
                font.weight: Font.DemiBold
            }
            IconButton {
                text: qsTr("Close playlist")
                path: "M6 6L18 18 M6 18L18 6"
                onClicked: pane.closeRequested()
            }
        }
        ListView {
            id: playlist
            objectName: "playlist"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: pane.controller.playlist
            currentIndex: pane.controller.currentIndex
            spacing: 4
            ScrollBar.vertical: ScrollBar {}
            Label {
                visible: playlist.count === 0
                text: qsTr("No files yet")
                color: "#b9bac7"
            }
            delegate: ItemDelegate {
                id: entry
                required property int index
                required property string modelData
                width: ListView.view.width
                highlighted: ListView.isCurrentItem
                text: modelData
                Accessible.name: modelData
                background: Rectangle {
                    radius: 6
                    color: entry.highlighted ? "#3d3034" : entry.hovered ? "#292b39" : "transparent"
                    border.width: entry.visualFocus ? 1 : 0
                    border.color: "#ffad83"
                }
                contentItem: Label {
                    text: entry.text
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    color: entry.highlighted ? "#ffb78f" : "#eeeef5"
                }
                onClicked: pane.controller.select(index)
            }
        }
        Button {
            Layout.fillWidth: true
            action: pane.openFilesAction
        }
    }
}
