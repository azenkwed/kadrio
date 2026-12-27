pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: pane

    required property PlayerController controller
    required property Action addFilesAction
    required property Action addFolderAction
    required property Action clearPlaylistAction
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
                action: pane.clearPlaylistAction
                objectName: "clearPlaylistButton"
                text: qsTr("Clear playlist")
                path: "M4 7H20 M9 7V4H15V7 M7 7L8 20H16L17 7 M10 11V17 M14 11V17"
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
            spacing: 4
            activeFocusOnTab: true
            ScrollBar.vertical: ScrollBar {}

            // Browsing the list with the arrow keys leaves playback untouched.
            Connections {
                target: pane.controller
                function onCurrentIndexChanged() {
                    playlist.currentIndex = pane.controller.currentIndex
                }
            }
            onVisibleChanged: if (visible) currentIndex = pane.controller.currentIndex
            function moveRow(row: int, offset: int) {
                if (row + offset >= 0 && row + offset < count) {
                    pane.controller.moveItem(row, row + offset)
                    currentIndex = row + offset
                }
            }
            function removeRow(row: int) {
                pane.controller.removeItem(row)
                currentIndex = Math.min(row, count - 1)
            }
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                    pane.controller.select(currentIndex)
                else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace)
                    removeRow(currentIndex)
                else if (event.modifiers & Qt.AltModifier && event.key === Qt.Key_Up)
                    moveRow(currentIndex, -1)
                else if (event.modifiers & Qt.AltModifier && event.key === Qt.Key_Down)
                    moveRow(currentIndex, 1)
                else
                    return
                event.accepted = true
            }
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
                height: 42
                rightPadding: 42
                highlighted: index === pane.controller.currentIndex
                text: modelData
                Accessible.name: modelData
                background: Rectangle {
                    radius: 6
                    color: entry.highlighted ? "#3d3034" : entry.hovered ? "#292b39" : "transparent"
                    border.width: entry.ListView.isCurrentItem && playlist.activeFocus ? 1 : 0
                    border.color: Theme.colors.accent
                }
                contentItem: Label {
                    text: entry.text
                    textFormat: Text.PlainText
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideMiddle
                    color: entry.highlighted ? "#ffb78f" : "#eeeef5"
                }
                onClicked: pane.controller.select(index)
                IconButton {
                    objectName: "itemOptions"
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    text: qsTr("Options for %1").arg(entry.text)
                    path: "M5 12H6 M11.5 12H12.5 M18 12H19"
                    onClicked: options.popup()
                    Menu {
                        id: options
                        objectName: "itemMenu"
                        MenuItem {
                            text: qsTr("Move up")
                            enabled: entry.index > 0
                            onTriggered: playlist.moveRow(entry.index, -1)
                        }
                        MenuItem {
                            text: qsTr("Move down")
                            enabled: entry.index + 1 < playlist.count
                            onTriggered: playlist.moveRow(entry.index, 1)
                        }
                        MenuSeparator {}
                        MenuItem {
                            text: qsTr("Remove from playlist")
                            onTriggered: playlist.removeRow(entry.index)
                        }
                    }
                }
            }
        }
        Button {
            Layout.fillWidth: true
            action: pane.addFilesAction
        }
        Button {
            Layout.fillWidth: true
            action: pane.addFolderAction
        }
    }
}
