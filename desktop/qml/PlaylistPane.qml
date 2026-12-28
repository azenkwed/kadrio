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
            model: pane.controller.playlistModel
            spacing: 4
            readonly property int rowHeight: 48
            readonly property int pitch: rowHeight + spacing
            readonly property int gripWidth: count > 1 ? 28 : 0
            readonly property string modifier: Qt.platform.os === "osx" ? "Option" : "Alt"
            onVisibleChanged: {
                grip.cancelMove()
                if (visible) currentIndex = pane.controller.currentIndex
            }
            Keys.onShortcutOverride: event => {
                if (grip.sourceRow >= 0 && event.key === Qt.Key_Escape)
                    event.accepted = true
            }
            activeFocusOnTab: true
            ScrollBar.vertical: ScrollBar {}

            // Browsing the list with the arrow keys leaves playback untouched.
            Connections {
                target: pane.controller
                function onCurrentIndexChanged() {
                    if (grip.sourceRow < 0)
                        playlist.currentIndex = pane.controller.currentIndex
                }
                function onPlaylistChanged() { grip.cancelMove() }
            }
            function moveRow(row, offset, name) {
                if (offset && row >= 0 && row + offset >= 0 && row + offset < count) {
                    const title = name || itemAtIndex(row)?.fileName || ""
                    pane.controller.moveItem(row, row + offset)
                    currentIndex = row + offset
                    positionViewAtIndex(currentIndex, ListView.Contain)
                    forceActiveFocus()
                    Accessible.announce(qsTr("%1 moved to position %2 of %3.")
                                        .arg(title).arg(currentIndex + 1).arg(count))
                }
            }
            function removeRow(row: int) {
                pane.controller.removeItem(row)
                currentIndex = Math.min(row, count - 1)
            }
            Keys.onPressed: event => {
                if (grip.sourceRow >= 0 && event.key === Qt.Key_Escape) {
                    currentIndex = grip.sourceRow
                    positionViewAtIndex(currentIndex, ListView.Contain)
                    grip.cancelMove()
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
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
            // Keep the grab on the viewport so scrolling can recycle the source delegate.
            MouseArea {
                id: grip
                objectName: "playlistGrip"
                parent: playlist
                z: 3
                width: playlist.gripWidth
                height: playlist.height
                preventStealing: true
                hoverEnabled: true
                property int sourceRow: -1
                property point start
                property string title
                property bool movingRow: false
                readonly property bool inside: mouseX >= 0 && mouseX < playlist.width
                                               && mouseY >= 0 && mouseY < height
                readonly property real scrollOffset: playlist.contentY - playlist.originY
                function gapAt(pos: real): int {
                    return Math.max(0, Math.min(playlist.count,
                        Math.floor((scrollOffset + pos + playlist.pitch - playlist.rowHeight / 2) / playlist.pitch)))
                }
                readonly property int hoverRow: playlist.indexAt(1, mouseY + playlist.contentY)
                cursorShape: movingRow ? Qt.ClosedHandCursor
                                       : hoverRow >= 0 ? Qt.OpenHandCursor : Qt.ArrowCursor
                ToolTip.visible: containsMouse && !pressed && hoverRow >= 0
                ToolTip.delay: 600
                ToolTip.text: qsTr("Drag to reorder (%1+↑ / %1+↓)").arg(playlist.modifier)
                function cancelMove() {
                    movingRow = false
                    sourceRow = -1
                }
                onPressed: mouse => {
                    const row = playlist.indexAt(1, mouse.y + playlist.contentY)
                    if (row < 0) {
                        mouse.accepted = false
                        return
                    }
                    playlist.cancelFlick()
                    start = Qt.point(mouse.x, mouse.y)
                    sourceRow = row
                    title = playlist.itemAtIndex(row).fileName
                    playlist.currentIndex = row
                    playlist.forceActiveFocus()
                }
                onPositionChanged: mouse => {
                    if (sourceRow >= 0 && Math.abs(mouse.x - start.x) + Math.abs(mouse.y - start.y)
                            >= Qt.styleHints.startDragDistance)
                        movingRow = true
                }
                onCanceled: cancelMove()
                onReleased: mouse => {
                    const from = sourceRow
                    const gap = gapAt(mouse.y)
                    const to = gap > from ? gap - 1 : gap
                    const commit = movingRow && mouse.x >= 0 && mouse.x < playlist.width
                                   && mouse.y >= 0 && mouse.y < height
                    cancelMove()
                    if (commit)
                        playlist.moveRow(from, to - from, title)
                }
                Timer {
                    interval: 16
                    repeat: true
                    running: grip.movingRow && grip.inside
                             && ((grip.mouseY < 40 && !playlist.atYBeginning)
                                 || (grip.mouseY > grip.height - 40 && !playlist.atYEnd))
                    onTriggered: {
                        const speed = Math.max(0, grip.mouseY - grip.height + 40) - Math.max(0, 40 - grip.mouseY)
                        playlist.contentY = playlist.originY + Math.max(0, Math.min(
                            playlist.contentHeight - playlist.height, grip.scrollOffset + speed / 2))
                    }
                }
            }
            Rectangle {
                parent: playlist
                objectName: "insertionLine"
                z: 5
                visible: grip.movingRow && grip.inside
                width: playlist.width
                height: 3
                y: Math.max(0, Math.min(playlist.height - height,
                            grip.gapAt(grip.mouseY) * playlist.pitch - grip.scrollOffset - playlist.spacing))
                color: Theme.colors.accent
            }
            Label {
                parent: playlist
                z: 4
                visible: grip.movingRow
                y: grip.mouseY - height / 2
                x: 6
                width: playlist.width - 12
                padding: 8
                text: grip.title
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: "white"
                background: Rectangle { color: "#dd464755"; radius: 6 }
            }
            Label {
                visible: playlist.count === 0 && !pane.controller.addingFolder && !folderError.visible
                text: qsTr("No files yet")
                color: "#b9bac7"
            }
            delegate: ItemDelegate {
                id: entry
                required property int index
                required property string fileName
                required property string summary
                required property bool inspected
                width: ListView.view.width
                height: playlist.rowHeight
                leftPadding: playlist.gripWidth + 6
                Item {
                    width: playlist.gripWidth
                    visible: width > 0
                    anchors.verticalCenter: parent.verticalCenter
                    height: parent.height
                    Accessible.role: Accessible.Grip
                    Accessible.name: qsTr("Drag to reorder %1").arg(entry.fileName)
                    Grid {
                        anchors.centerIn: parent
                        columns: 2
                        spacing: 3
                        Repeater {
                            model: 6
                            Rectangle { width: 3; height: 3; radius: 1.5; color: "#b9bac7" }
                        }
                    }
                }
                Timer {
                    interval: 250
                    repeat: true
                    running: playlist.visible && !playlist.moving && !entry.inspected
                             && entry.y + entry.height > playlist.contentY
                             && entry.y < playlist.contentY + playlist.height
                    onTriggered: pane.controller.requestPlaylistDetails(entry.index)
                }
                rightPadding: 42
                highlighted: index === pane.controller.currentIndex
                text: fileName
                Accessible.name: fileName
                background: Rectangle {
                    radius: 6
                    color: entry.highlighted ? "#3d3034" : entry.hovered ? "#292b39" : "transparent"
                    border.width: entry.ListView.isCurrentItem && playlist.activeFocus ? 1 : 0
                    border.color: Theme.colors.accent
                }
                contentItem: ColumnLayout {
                    spacing: 1
                    Label {
                        Layout.fillWidth: true
                        text: entry.text
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        color: entry.highlighted ? "#ffb78f" : "#eeeef5"
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: entry.summary.length > 0
                        text: entry.summary
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: "#b9bac7"
                        elide: Text.ElideRight
                    }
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
                            text: qsTr("Move up    %1+↑").arg(playlist.modifier)
                            enabled: entry.index > 0
                            onTriggered: playlist.moveRow(entry.index, -1)
                        }
                        MenuItem {
                            text: qsTr("Move down    %1+↓").arg(playlist.modifier)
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
        RowLayout {
            objectName: "folderProgress"
            Layout.fillWidth: true
            visible: pane.controller.addingFolder
            BusyIndicator {
                running: pane.controller.addingFolder
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Label {
                    text: qsTr("Scanning folder…")
                    color: "white"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                }
                Label {
                    objectName: "folderCount"
                    text: qsTr("Files found: %1").arg(pane.controller.folderCount)
                    color: "#b9bac7"
                }
            }
            IconButton {
                objectName: "cancelFolderScan"
                text: qsTr("Cancel folder scan")
                path: "M6 6L18 18 M6 18L18 6"
                onClicked: pane.controller.cancelFolderScan()
            }
        }
        Label {
            id: folderError
            Layout.fillWidth: true
            visible: text.length > 0
            text: pane.controller.folderError
            color: "#ffcab7"
            wrapMode: Text.Wrap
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
