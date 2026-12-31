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

    color: Theme.colors.window
    property string kind: ""
    readonly property bool filtered: search.text.trim().length > 0 || kind !== ""
    function applyFilter() {
        grip.cancelMove()
        controller.filterPlaylist(search.text, kind)
        const row = controller.visiblePlaylistRow(controller.currentIndex)
        playlist.currentIndex = row >= 0 ? row : Math.min(0, playlist.count - 1)
        playlist.positionViewAtBeginning()
    }
    onKindChanged: applyFilter()

    ColumnLayout {
        anchors { fill: parent; margins: 14 }
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            spacing: 2
            TextField {
                id: search
                objectName: "playlistSearch"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                placeholderText: qsTr("Search")
                Accessible.name: qsTr("Search playlist")
                selectByMouse: true
                onTextChanged: pane.applyFilter()
                Keys.onShortcutOverride: event => {
                    if (event.key === Qt.Key_Escape || !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)))
                        event.accepted = true
                }
                Keys.onEscapePressed: {
                    clear()
                    pane.kind = ""
                    playlist.forceActiveFocus()
                }
                Keys.onDownPressed: playlist.forceActiveFocus()
                onAccepted: {
                    if (playlist.currentItem)
                        pane.controller.select(playlist.currentItem.queueRow)
                    playlist.forceActiveFocus()
                }
            }
            IconButton {
                objectName: "playlistFilter"
                text: qsTr("Filter by file extension")
                path: "M3 5H21L14 13V19L10 21V13Z"
                checked: pane.kind !== ""
                onClicked: filters.popup()
                Menu {
                    transformOrigin: Popup.TopLeft
                    scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
                    id: filters
                    objectName: "playlistFilters"
                    CommandItem {
                        glyph: "M4 4H20V20H4Z M8 9H16 M8 14H16"
                        text: qsTr("All files")
                        checked: pane.kind === ""
                        onTriggered: pane.kind = ""
                    }
                    CommandItem {
                        glyph: "M9 17V6L20 4V15 M9 17A3 3 0 1 1 3 17A3 3 0 1 1 9 17 M20 15A3 3 0 1 1 14 15A3 3 0 1 1 20 15"
                        text: qsTr("Audio")
                        checked: pane.kind === "audio"
                        onTriggered: pane.kind = "audio"
                    }
                    CommandItem {
                        glyph: "M3 6H15V18H3Z M15 10L21 7V17L15 14"
                        text: qsTr("Video")
                        checked: pane.kind === "video"
                        onTriggered: pane.kind = "video"
                    }
                }
            }
            IconButton {
                objectName: "playlistSort"
                text: qsTr("Sort playlist by name")
                path: "M3 5H15 M3 11H12 M3 17H9 M18 6V20 M14 16L18 20L22 16"
                enabled: !pane.filtered && !pane.controller.addingFolder && playlist.count > 1
                onClicked: sorting.popup()
                Menu {
                    transformOrigin: Popup.TopLeft
                    scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
                    id: sorting
                    objectName: "playlistSortMenu"
                    CommandItem {
                        glyph: "M3 5H15 M3 11H12 M3 17H9 M18 6V20 M14 16L18 20L22 16"
                        text: qsTr("Name A–Z")
                        onTriggered: pane.controller.sortPlaylist(false)
                    }
                    CommandItem {
                        glyph: "M3 5H9 M3 11H12 M3 17H15 M18 4V18 M14 8L18 4L22 8"
                        text: qsTr("Name Z–A")
                        onTriggered: pane.controller.sortPlaylist(true)
                    }
                }
            }
        }
        RowLayout {
            visible: pane.filtered
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                color: Theme.colors.muted
                elide: Text.ElideRight
                text: qsTr("%1 · %2 of %3").arg(pane.kind === "audio" ? qsTr("Audio")
                    : pane.kind === "video" ? qsTr("Video") : qsTr("All files"))
                    .arg(playlist.count).arg(pane.controller.playlistCount)
            }
            IconButton {
                objectName: "clearPlaylistFilter"
                text: qsTr("Show all files")
                path: "M6 6L18 18 M6 18L18 6"
                onClicked: {
                    search.clear()
                    pane.kind = ""
                    playlist.forceActiveFocus()
                }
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
            readonly property int gripWidth: count > 1 && !pane.filtered ? 28 : 0
            readonly property string modifier: Qt.platform.os === "osx" ? "Option" : "Alt"
            onVisibleChanged: {
                grip.cancelMove()
                if (visible) currentIndex = pane.controller.visiblePlaylistRow(pane.controller.currentIndex)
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
                        playlist.currentIndex = pane.controller.visiblePlaylistRow(pane.controller.currentIndex)
                }
                function onPlaylistChanged() {
                    grip.cancelMove()
                    if (!pane.controller.playlistCount) {
                        search.clear()
                        pane.kind = ""
                    }
                }
            }
            function moveRow(row, offset, name) {
                if (!pane.filtered && offset && row >= 0 && row + offset >= 0 && row + offset < count) {
                    const title = name || itemAtIndex(row)?.fileName || ""
                    pane.controller.moveItem(row, row + offset)
                    currentIndex = row + offset
                    positionViewAtIndex(currentIndex, ListView.Contain)
                    forceActiveFocus()
                    Accessible.announce(qsTr("%1 moved to position %2 of %3.")
                                        .arg(title).arg(currentIndex + 1).arg(count))
                }
            }
            function removeRow(row: int, queueRow: int) {
                pane.controller.removeItem(queueRow)
                currentIndex = Math.min(row, count - 1)
            }
            Keys.onPressed: event => {
                if (grip.sourceRow >= 0 && event.key === Qt.Key_Escape) {
                    currentIndex = grip.sourceRow
                    positionViewAtIndex(currentIndex, ListView.Contain)
                    grip.cancelMove()
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                    pane.controller.select(currentItem?.queueRow ?? -1)
                else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace)
                    removeRow(currentIndex, currentItem?.queueRow ?? -1)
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
                text: pane.filtered ? qsTr("No matches") : qsTr("No files yet")
                color: Theme.colors.muted
            }
            delegate: ItemDelegate {
                id: entry
                required property int index
                required property int queueRow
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
                            Rectangle { width: 3; height: 3; radius: 1.5; color: Theme.colors.muted }
                        }
                    }
                }
                Timer {
                    interval: 250
                    repeat: true
                    running: playlist.visible && !playlist.moving && !entry.inspected
                             && entry.y + entry.height > playlist.contentY
                             && entry.y < playlist.contentY + playlist.height
                    onTriggered: pane.controller.requestPlaylistDetails(entry.queueRow)
                }
                rightPadding: 42
                highlighted: queueRow === pane.controller.currentIndex
                text: fileName
                Accessible.name: fileName
                background: Rectangle {
                    radius: 6
                    color: entry.highlighted ? Theme.colors.selection : entry.hovered ? Theme.colors.hover : "transparent"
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
                        color: entry.highlighted ? Theme.colors.accent : Theme.colors.text
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: entry.summary.length > 0
                        text: entry.summary
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: Theme.colors.muted
                        elide: Text.ElideRight
                    }
                }
                onClicked: pane.controller.select(queueRow)
                IconButton {
                    objectName: "itemOptions"
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    text: qsTr("Options for %1").arg(entry.text)
                    path: "M5 12H6 M11.5 12H12.5 M18 12H19"
                    onClicked: options.popup()
                    Menu {
                        transformOrigin: Popup.TopLeft
                        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
                        id: options
                        width: 240
                        objectName: "itemMenu"
                        CommandItem {
                            glyph: "M12 20V4 M5 11L12 4L19 11"
                            text: qsTr("Move up    %1+↑").arg(playlist.modifier)
                            enabled: !pane.filtered && entry.index > 0
                            onTriggered: playlist.moveRow(entry.index, -1)
                        }
                        CommandItem {
                            glyph: "M12 4V20 M5 13L12 20L19 13"
                            text: qsTr("Move down    %1+↓").arg(playlist.modifier)
                            enabled: !pane.filtered && entry.index + 1 < playlist.count
                            onTriggered: playlist.moveRow(entry.index, 1)
                        }
                        MenuSeparator {}
                        CommandItem {
                            glyph: "M3 12H21"
                            text: qsTr("Remove from playlist")
                            onTriggered: playlist.removeRow(entry.index, entry.queueRow)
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
                    color: Theme.colors.text
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                }
                Label {
                    objectName: "folderCount"
                    text: qsTr("Files found: %1").arg(pane.controller.folderCount)
                    color: Theme.colors.muted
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
            color: Theme.colors.error
            wrapMode: Text.Wrap
        }
        RowLayout {
            Button {
                Layout.fillWidth: true
                action: pane.addFilesAction
            }
            IconButton {
                action: pane.clearPlaylistAction
                objectName: "clearPlaylistButton"
                text: qsTr("Clear playlist")
                path: "M4 7H20 M9 7V4H15V7 M7 7L8 20H16L17 7 M10 11V17 M14 11V17"
            }
        }
        Button {
            Layout.fillWidth: true
            action: pane.addFolderAction
        }
    }
}
