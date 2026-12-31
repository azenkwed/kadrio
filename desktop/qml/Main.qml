pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: window

    width: 1040
    height: 660
    minimumWidth: 720
    minimumHeight: 450
    readonly property real interfaceScale: Theme.fitScale(window, minimumWidth, minimumHeight)
    visible: true
    title: hasItem ? player.currentName + " — " + Qt.application.name
                   : Qt.application.name
    property var exportRows: []
    property Component clipPreferences: null
    property bool canCreateClip: false
    signal createClipRequested(real positionMs)
    color: Theme.colors.background
    palette.window: Theme.colors.window
    palette.windowText: Theme.colors.text
    palette.button: Theme.colors.button
    palette.buttonText: Theme.colors.text
    palette.light: Theme.colors.light
    palette.midlight: Theme.colors.midlight
    palette.base: Theme.colors.base
    palette.text: Theme.colors.text
    palette.highlight: Theme.colors.highlight
    palette.highlightedText: Theme.colors.text
    palette.dark: Theme.colors.muted
    palette.brightText: Theme.colors.onAccent
    palette.mid: Theme.colors.midlight
    palette.link: Theme.colors.accent
    palette.placeholderText: Theme.colors.muted

    Connections {
        target: player.library
        function onOptionsChanged() {
            player.library.applyLanguage(window)
            Qt.uiLanguage = player.library.uiLanguage
            Theme.selected = player.library.options.theme
            Theme.scalePercent = player.library.options.interfaceScale ?? 100
        }
    }

    readonly property string clipGlyph: "M9 6A3 3 0 1 1 3 6A3 3 0 1 1 9 6 M9 18A3 3 0 1 1 3 18A3 3 0 1 1 9 18 M8 8L21 20 M8 16L21 4"
    property list<Action> extraMediaActions
    readonly property alias playback: player
    readonly property var bindings: Object.assign({}, ShortcutKeys.defaults, player.library.options.shortcuts)
    readonly property bool hasItem: player.currentIndex >= 0
    readonly property bool fullScreen: visibility === Window.FullScreen
    readonly property bool showControls: !fullScreen || reveal.running || volume.pressed || timeline.pressed
                                         || (controls.activeFocus && activeFocusControl?.visualFocus === true)
    property string updateStatus: ""
    property string latestVersion: ""
    property string screenshotStatus: ""

    function checkForUpdates() {
        updateStatus = qsTr("Checking GitHub Releases…")
        latestVersion = ""
        const request = new XMLHttpRequest()
        request.open("GET", "https://api.github.com/repos/azenkwed/kadrio/releases/latest")
        request.setRequestHeader("Accept", "application/vnd.github+json")
        request.onreadystatechange = function() {
            if (request.readyState !== XMLHttpRequest.DONE)
                return
            if (request.status !== 200) {
                updateStatus = qsTr("Could not check for updates. Open the releases page to check manually.")
                return
            }
            try {
                const release = JSON.parse(request.responseText)
                const current = Qt.application.version.replace(/^v/, "").split(".").map(Number)
                const latest = String(release.tag_name || "").replace(/^v/, "").split(".").map(Number)
                if (latest.length !== 3 || latest.some(part => !Number.isInteger(part)))
                    throw new Error("Invalid release version")
                let newer = false
                for (let i = 0; i < 3; ++i) {
                    if ((latest[i] || 0) > (current[i] || 0)) { newer = true; break }
                    if ((latest[i] || 0) < (current[i] || 0)) break
                }
                latestVersion = release.tag_name
                updateStatus = newer ? qsTr("Update available: %1").arg(release.tag_name)
                                     : qsTr("You have the latest release (%1).").arg(Qt.application.version)
            } catch (error) {
                updateStatus = qsTr("Could not read the latest release information.")
            }
        }
        request.send()
    }

    function timeLabel(ms: real): string {
        const seconds = Math.floor(ms / 1000)
        const hours = Math.floor(seconds / 3600)
        const minutes = Math.floor(seconds / 60) % 60
        const prefix = hours ? hours + ":" + String(minutes).padStart(2, "0") : String(minutes)
        return prefix + ":" + String(seconds % 60).padStart(2, "0")
    }

    PlayerController {
        id: player
        objectName: "player"
    }
    FileDialog {
        id: picker
        property bool enqueue: false
        title: enqueue ? qsTr("Add to playlist") : qsTr("Open files")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Media files (*.mp4 *.m4v *.mov *.mkv *.mka *.webm *.m4a *.3gp *.3g2 *.avi *.ts *.mts *.m2ts *.mpg *.mpeg *.mp3 *.wav *.flac *.ogg *.oga *.opus *.aac *.asf *.wmv *.wma *.ogv *.flv *.aiff *.aif *.caf *.wv *.ac3 *.eac3 *.nut *.gif)"), qsTr("All files (*)")]
        onAccepted: enqueue ? player.enqueueFiles(selectedFiles) : player.openFiles(selectedFiles)
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: networkPicker
        objectName: "networkStreamDialog"
        title: qsTr("Open network stream")
        width: Math.min(560, parent.width - 40)
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        focus: true
        standardButtons: Dialog.Open | Dialog.Cancel
        onAccepted: player.openNetworkUrl(streamAddress.text)
        contentItem: ColumnLayout {
            spacing: 8
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Enter an HTTP or HTTPS URL for a media file, HLS playlist or DASH manifest.")
            }
            TextField {
                id: streamAddress
                objectName: "networkStreamUrl"
                Layout.fillWidth: true
                placeholderText: "https://example.com/video.mp4"
                selectByMouse: true
                onAccepted: networkPicker.accept()
            }
        }
    }

    FileDialog {
        id: subtitlePicker
        title: qsTr("Open subtitles")
        nameFilters: [qsTr("Subtitle files (*.srt *.vtt *.ass *.sup)")]
        objectName: "subtitlePicker"
        function prepareFolder() {
            const path = player.currentSourceLocal ? player.fileDetails.path || "" : ""
            if (path)
                currentFolder = player.library.fileUrl(player.library.sourceFolder(path))
        }
        onAccepted: {
            player.dismissError()
            player.subtitles.openFile(selectedFile)
        }
    }
    Action {
        id: bookmarkAction
        readonly property string glyph: "M6 3H18V21L12 17L6 21Z"
        objectName: "bookmarkAction"
        text: qsTr("Bookmark this moment")
        enabled: player.canBookmark
        shortcut: window.bindings.bookmark
        onTriggered: window.saveMoment(player.positionMs)
    }
    function saveMoment(position: real) {
        const saved = player.addBookmarkAt(position)
        bookmarkNotice.show(saved ? qsTr("Bookmark saved at %1").arg(window.timeLabel(position))
                                  : qsTr("Already bookmarked"), 1600)
    }
    ToolTip {
        id: bookmarkNotice
        parent: window.contentItem
        x: (parent.width - width) / 2
        y: 24
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: bookmarkName
        objectName: "bookmarkNameDialog"
        property string bookmarkId
        title: qsTr("Rename bookmark")
        width: Math.min(400, parent.width - 40)
        focus: true
        onOpened: { bookmarkTitle.forceActiveFocus(); bookmarkTitle.selectAll() }
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Save | Dialog.Cancel
        contentItem: TextField {
            id: bookmarkTitle
            objectName: "bookmarkName"
            placeholderText: qsTr("Name (optional)")
            maximumLength: 100
            onAccepted: bookmarkName.accept()
        }
        onAccepted: {
            player.library.renameBookmark(bookmarkId, bookmarkTitle.text)
        }
    }
    Connections {
        target: player
        function onMediaChanged() {
            if (!player.loaded) {
                bookmarkName.close()
                videoMenu.close()
            }
        }
    }
    component BookmarkPane: ColumnLayout {
        spacing: 10
        onVisibleChanged: if (visible) bookmarkList.forceActiveFocus()
        Label {
            Layout.fillWidth: true
            text: player.currentName
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
        }
        ListView {
            id: bookmarkList
            objectName: "bookmarkList"
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Bookmarks")
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: player.library.bookmarks
            clip: true
            ScrollBar.vertical: ScrollBar {}
            Keys.onReturnPressed: if (currentItem) currentItem.click()
            delegate: ItemDelegate {
                id: mark
                required property int index
                required property var modelData
                width: ListView.view.width
                height: 56
                rightPadding: bookmarkTools.width + 18
                highlighted: ListView.isCurrentItem && bookmarkList.activeFocus
                text: modelData.name || qsTr("Bookmark %1").arg(index + 1)
                readonly property string timestamp: window.timeLabel(modelData.position) + "." + String(modelData.position % 1000).padStart(3, "0")
                Accessible.name: text + " " + timestamp
                contentItem: ColumnLayout {
                    spacing: 2
                    Label {
                        Layout.fillWidth: true
                        text: mark.text
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    Label { text: mark.timestamp; color: Theme.colors.muted; font.pixelSize: 12 }
                }
                onClicked: player.jumpToBookmark(index)
                Row {
                    id: bookmarkTools
                    anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    IconButton {
                        objectName: "clipBookmark"
                        visible: window.canCreateClip
                        text: qsTr("Create meme clip from this bookmark")
                        Accessible.name: text + ", " + mark.Accessible.name
                        path: window.clipGlyph
                        onClicked: window.createClipRequested(mark.modelData.position)
                    }
                    IconButton {
                        objectName: "renameBookmark"
                        text: qsTr("Rename bookmark")
                        Accessible.name: text + ", " + mark.Accessible.name
                        path: "M4 20L5 15L17 3L21 7L9 19Z M14 6L18 10"
                        onClicked: {
                            bookmarkName.bookmarkId = mark.modelData.id
                            bookmarkTitle.text = mark.modelData.name
                            bookmarkName.open()
                        }
                    }
                    IconButton {
                        objectName: "deleteBookmark"
                        text: qsTr("Delete bookmark")
                        Accessible.name: text + ", " + mark.Accessible.name
                        path: "M4 7H20 M9 7V4H15V7 M7 7L8 20H16L17 7 M10 11V17 M14 11V17"
                        onClicked: player.removeBookmark(mark.index)
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                visible: bookmarkList.count === 0
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: !player.canBookmark ? qsTr("Open a local file to see its bookmarks.")
                    : !window.bindings.bookmark ? qsTr("No bookmarks yet.")
                    : qsTr("No bookmarks yet. Press %1 to save a moment.")
                        .arg(ShortcutKeys.display(window.bindings.bookmark))
            }
        }
        Button {
            Layout.fillWidth: true
            action: bookmarkAction
        }
    }
    DestinationPicker {
        id: screenshotPicker
        player: window.playback
        title: qsTr("Save screenshot")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: [qsTr("PNG image (*.png)")]
        onAccepted: {
            screenshotStatus = player.saveScreenshot(player.library.localPath(selectedFile))
                    ? qsTr("Screenshot saved.") : qsTr("Could not save the current video frame.")
            screenshotResult.open()
        }
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: screenshotResult
        title: qsTr("Screenshot")
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok
        contentItem: Label { text: window.screenshotStatus; wrapMode: Text.Wrap }
    }
    Action {
        id: openSubtitles
        readonly property string glyph: "M3 5H16V10 M3 5V19H21V14 M6 13H10 M6 16H15 M16 7H22 M19 4V10"
        text: qsTr("Open subtitles…")
        enabled: player.loaded && player.hasVideo
        shortcut: window.bindings.openSubs
        onTriggered: {
            subtitlePicker.prepareFolder()
            subtitlePicker.open()
        }
    }
    Action {
        id: toggleSubtitles
        readonly property string glyph: "M3 5H21V19H3Z M6 12H10 M13 12H18 M6 15H18"
        objectName: "toggleSubtitles"
        text: player.subtitles.enabled ? qsTr("Hide subtitles") : qsTr("Show subtitles")
        enabled: player.subtitles.name.length > 0
        shortcut: window.bindings.subtitles
        onTriggered: player.subtitles.enabled = !player.subtitles.enabled
    }
    Action {
        id: screenshotAction
        readonly property string glyph: "M3 7H8L10 4H14L16 7H21V20H3Z M16 13A4 4 0 1 1 8 13A4 4 0 1 1 16 13"
        objectName: "screenshotAction"
        text: qsTr("Save screenshot…")
        enabled: player.hasVideo && !player.opening
        shortcut: window.bindings.screenshot
        onTriggered: {
            const library = player.library
            const options = library.options
            const folder = options.screenshotMode === "custom" ? options.screenshotPath
                         : options.screenshotMode === "source" ? library.sourceFolder(player.fileDetails.path || "")
                         : library.picturesFolder
            const filename = "Kadrio-" + player.positionMs + "ms.png"
            screenshotPicker.choose(library.fileUrl(folder, filename), filename)
        }
    }
    Action {
        id: pictureSettingsAction
        readonly property string glyph: "M4 5H20V19H4Z M4 16L9 11L13 15L16 12L20 16 M15 9H16"
        objectName: "pictureSettingsAction"
        text: qsTr("Picture controls…")
        enabled: player.hasVideo
        onTriggered: pictureSettings.open()
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: pictureSettings
        objectName: "pictureSettings"
        title: qsTr("Picture controls")
        width: Math.min(430, parent.width - 40)
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        focus: true
        padding: 20
        standardButtons: Dialog.Close
        contentItem: ColumnLayout {
            spacing: 10
            Label { text: qsTr("Brightness") }
            SpinBox {
                objectName: "pictureBrightness"
                from: 0; to: 200; stepSize: 5; editable: true
                value: player.brightness
                textFromValue: value => value + "%"
                onValueModified: player.brightness = value
            }
            Label { text: qsTr("Contrast") }
            SpinBox {
                objectName: "pictureContrast"
                from: 0; to: 200; stepSize: 5; editable: true
                value: player.contrast
                textFromValue: value => value + "%"
                onValueModified: player.contrast = value
            }
            Label { text: qsTr("Saturation") }
            SpinBox {
                objectName: "pictureSaturation"
                from: 0; to: 200; stepSize: 5; editable: true
                value: player.saturation
                textFromValue: value => value + "%"
                onValueModified: player.saturation = value
            }
            Button {
                objectName: "resetPictureControls"
                text: qsTr("Reset picture controls")
                onClicked: {
                    player.brightness = 100
                    player.contrast = 100
                    player.saturation = 100
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.colors.muted
                text: qsTr("Picture adjustments use software processing and may increase CPU use.")
            }
        }
    }
    Action {
        id: subtitleSettingsAction
        readonly property string glyph: "M3 5H15 M9 5V19 M6 19H12 M16 11H22 M19 8V14 M15 18H21"
        text: qsTr("Subtitle timing and style…")
        shortcut: window.bindings.subtitleSettings
        onTriggered: subtitleSettings.open()
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: subtitleSettings
        objectName: "subtitleSettings"
        title: qsTr("Subtitle timing and style")
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(440, parent.width - 40)
        modal: true
        focus: true
        padding: 18
        standardButtons: Dialog.Close
        contentItem: ColumnLayout {
            spacing: 10
            Label { text: qsTr("Delay for this video (ms)") }
            RowLayout {
                SpinBox {
                    objectName: "subtitleDelay"
                    Accessible.name: qsTr("Subtitle delay in milliseconds")
                    from: -60000
                    to: 60000
                    stepSize: 100
                    editable: true
                    value: player.subtitles.delayMs
                    onValueModified: player.subtitles.delayMs = value
                }
                Label { text: qsTr("− earlier / + later"); color: Theme.colors.muted }
            }
            Label { Layout.topMargin: 6; text: qsTr("Plain text size and style") }
            RowLayout {
                SpinBox {
                    objectName: "subtitleSize"
                    Accessible.name: qsTr("Subtitle size in percent")
                    from: 50
                    to: 200
                    stepSize: 10
                    value: player.subtitles.sizePercent
                    textFromValue: value => value + "%"
                    onValueModified: player.subtitles.sizePercent = value
                }
                ComboBox {
                    objectName: "subtitleStyle"
                    Accessible.name: qsTr("Subtitle style")
                    Layout.fillWidth: true
                    model: [qsTr("White on dark"), qsTr("White outline"), qsTr("Yellow outline")]
                    currentIndex: player.subtitles.style
                    onActivated: index => player.subtitles.style = index
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("ASS and bitmap subtitles keep their original appearance.")
                color: Theme.colors.muted
            }
            Button {
                objectName: "resetSubtitles"
                text: qsTr("Reset timing and style")
                onClicked: {
                    player.subtitles.delayMs = 0
                    player.subtitles.sizePercent = 100
                    player.subtitles.style = 0
                }
            }
        }
    }

    function addFolder(folder: url) {
        window.sideTab = 0
        player.enqueueFolder(folder)
    }
    FolderDialog {
        id: discPicker
        title: qsTr("Open DVD or Blu-ray folder")
        onAccepted: player.enqueueFolder(selectedFolder, true)
    }
    FolderDialog {
        id: folderPicker
        title: qsTr("Add folder and subfolders to playlist")
        onAccepted: window.addFolder(selectedFolder)
    }
    Action {
        id: folderAction
        readonly property string glyph: "M3 19V5H10L12 8H21V19Z M9 13H15 M12 10V16"
        objectName: "addFolderAction"
        text: player.addingFolder ? qsTr("Adding folder…") : qsTr("Add folder…")
        enabled: !player.addingFolder
        shortcut: window.bindings.folder
        onTriggered: folderPicker.open()
    }
    Action {
        id: openAction
        readonly property string glyph: "M3 19V5H10L12 8H21V10 M3 19L6 11H22L19 19Z"
        text: qsTr("Open files…")
        shortcut: window.bindings.open
        onTriggered: {
            picker.enqueue = false
            picker.open()
        }
    }
    Action {
        id: enqueueAction
        readonly property string glyph: "M5 21V3H14L19 8V21Z M14 3V8H19 M9 14H15 M12 11V17"
        text: qsTr("Add files…")
        shortcut: window.bindings.enqueue
        onTriggered: {
            picker.enqueue = true
            picker.open()
        }
    }
    Action {
        id: networkStreamAction
        readonly property string glyph: "M3 12A9 9 0 1 0 21 12A9 9 0 1 0 3 12 M3 12H21 M12 3Q4 12 12 21Q20 12 12 3"
        objectName: "networkStreamAction"
        text: qsTr("Open network stream…")
        onTriggered: networkPicker.open()
    }
    Action {
        id: demoAction
        readonly property string glyph: "M3 5H21V19H3Z M10 9L15 12L10 15Z"
        text: qsTr("Play demo")
        onTriggered: player.playDemo()
    }
    Action {
        id: playAction
        readonly property string glyph: player.playing ? "M8 5V19 M16 5V19" : "M6 4L20 12L6 20Z"
        text: !window.hasItem ? demoAction.text : player.failed ? qsTr("Retry")
              : player.playing ? qsTr("Pause") : qsTr("Play")
        enabled: !player.opening
        shortcut: window.bindings.play
        onTriggered: player.togglePlayback()
    }
    Action {
        id: stopAction
        shortcut: window.bindings.stop
        readonly property string glyph: "M6 6H18V18H6Z"
        text: qsTr("Stop")
        enabled: window.hasItem
        onTriggered: player.stop()
    }
    Action {
        id: previousAction
        readonly property string glyph: "M5 5V19 M19 5L8 12L19 19Z"
        text: qsTr("Previous item")
        shortcut: window.bindings.previous
        enabled: player.hasPrevious
        onTriggered: player.previous()
    }
    Action {
        id: nextAction
        readonly property string glyph: "M5 5L16 12L5 19Z M19 5V19"
        text: qsTr("Next item")
        shortcut: window.bindings.next
        enabled: player.hasNext
        onTriggered: player.next()
    }
    Action {
        id: clearPlaylistAction
        readonly property string glyph: "M3 6H21 M3 12H11 M3 18H11 M15 13L21 19 M15 19L21 13"
        objectName: "clearPlaylistAction"
        text: qsTr("Clear playlist")
        enabled: player.playlistCount > 0 || player.addingFolder
        onTriggered: player.clearPlaylist()
    }
    readonly property var speeds: [0.5, 0.75, 1, 1.25, 1.5, 1.75, 2]
    Shortcut {
        // Keep Quit available even when the picture-in-picture window has focus.
        objectName: "macQuitShortcut"
        context: Qt.ApplicationShortcut
        sequence: Qt.platform.os === "osx" ? StandardKey.Quit : ""
        onActivated: {
            if (window.close() && pipWindow.visible)
                pipWindow.close()
        }
    }
    Shortcut {
        sequence: window.bindings.slower
        enabled: player.speed > 0.5
        onActivated: player.speed -= 0.25
    }
    Shortcut {
        sequence: window.bindings.faster
        enabled: player.speed < 2
        onActivated: player.speed += 0.25
    }
    Shortcut {
        sequence: window.bindings.normal
        onActivated: player.speed = 1
    }
    Action {
        id: stepBack
        readonly property string glyph: "M4 4V20 M17 6L11 12L17 18"
        text: qsTr("Previous frame")
        shortcut: window.bindings.stepBack
        enabled: player.canStep
        onTriggered: player.stepFrame(-1)
    }
    Action {
        id: stepForward
        readonly property string glyph: "M20 4V20 M7 6L13 12L7 18"
        text: qsTr("Next frame")
        shortcut: window.bindings.stepForward
        enabled: player.canStep
        onTriggered: player.stepFrame(1)
    }
    Action {
        id: shuffleAction
        readonly property string glyph: "M3 6H6C12 6 12 18 18 18H21 M18 15L21 18L18 21 M3 18H6Q8 18 10 15 M14 9Q16 6 18 6H21 M18 3L21 6L18 9"
        text: qsTr("Shuffle")
        shortcut: window.bindings.shuffle
        checkable: true
        checked: player.shuffle
        onTriggered: player.shuffle = checked
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: jumpDialog
        objectName: "jumpDialog"
        title: qsTr("Go to time")
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Cancel
        function jump() {
            if (!jumpButton.enabled) return
            player.seek(timeInput.targetMs)
            close()
        }
        onOpened: {
            timeInput.text = window.timeLabel(player.positionMs) + "."
                    + String(player.positionMs % 1000).padStart(3, "0")
            timeInput.forceActiveFocus()
            timeInput.selectAll()
        }
        Connections {
            target: player
            function onCurrentIndexChanged() { jumpDialog.close() }
        }
        contentItem: ColumnLayout {
            Label { text: qsTr("Minutes:seconds or hours:minutes:seconds") }
            TextField {
                id: timeInput
                objectName: "jumpTime"
                Accessible.name: qsTr("Target time")
                Layout.fillWidth: true
                placeholderText: "1:23:45.678"
                readonly property real targetMs: {
                    const parts = /^(?:(\d+):)?([0-5]?\d):([0-5]\d)(?:[.](\d{1,3}))?$/.exec(text.trim())
                    if (!parts) return -1
                    return ((Number(parts[1] || 0) * 60 + Number(parts[2])) * 60
                            + Number(parts[3])) * 1000 + Number((parts[4] || "").padEnd(3, "0"))
                }
                onAccepted: jumpDialog.jump()
            }
            Label {
                text: qsTr("Optional milliseconds, e.g. 1:23:45.678")
                opacity: 0.8
            }
            Button {
                id: jumpButton
                text: qsTr("Go")
                enabled: player.loaded && timeInput.targetMs >= 0 && timeInput.targetMs <= player.durationMs
                onClicked: jumpDialog.jump()
            }
        }
    }
    Action {
        id: backAction
        readonly property string glyph: "M12 5L3 12L12 19Z M21 5L12 12L21 19Z"
        text: qsTr("Back 5 seconds")
        shortcut: window.bindings.back
        enabled: player.durationMs > 0
        onTriggered: player.seek(player.positionMs - 5000)
    }
    Action {
        id: forwardAction
        readonly property string glyph: "M3 5L12 12L3 19Z M12 5L21 12L12 19Z"
        text: qsTr("Forward 5 seconds")
        shortcut: window.bindings.forward
        enabled: player.durationMs > 0
        onTriggered: player.seek(player.positionMs + 5000)
    }
    Action {
        id: muteAction
        readonly property string glyph: "M3 9H7L12 5V19L7 15H3Z M16 10L21 15 M16 15L21 10"
        text: checked ? qsTr("Unmute") : qsTr("Mute")
        shortcut: window.bindings.mute
        checkable: true
        checked: player.muted
        onTriggered: player.muted = checked
    }
    Action {
        id: fullScreenAction
        readonly property string glyph: window.fullScreen ? "M4 9H9V4 M15 4V9H20 M4 15H9V20 M15 20V15H20"
                                                          : "M4 9V4H9 M15 4H20V9 M4 15V20H9 M15 20H20V15"
        text: window.fullScreen ? qsTr("Exit fullscreen") : qsTr("Fullscreen")
        shortcut: window.bindings.fullscreen
        onTriggered: window.fullScreen ? window.showNormal() : window.showFullScreen()
    }
    Action {
        id: pictureInPictureAction
        shortcut: window.bindings.pip
        readonly property string glyph: "M2 4H22V20H2Z M12 11H19V17H12Z"
        objectName: "pictureInPictureAction"
        text: pipWindow.visible ? qsTr("Close picture-in-picture") : qsTr("Picture-in-picture")
        enabled: player.hasVideo
        onTriggered: pipWindow.visible = !pipWindow.visible
    }
    Window {
        id: pipWindow
        objectName: "pictureInPicture"
        title: qsTr("%1 — Picture-in-picture").arg(Qt.application.name)
        width: 480
        height: 270
        minimumWidth: 240
        minimumHeight: 135
        color: "black"
        flags: Qt.Window | Qt.WindowStaysOnTopHint
        SoftwareVideo {
            anchors.fill: parent
            readonly property var sourceSink: pipWindow.visible ? player.videoSink : null
            onSourceSinkChanged: mirror(sourceSink)
        }
    }
    Shortcut {
        sequence: "Escape"
        enabled: window.fullScreen && !inspector.visible && !audioSettings.visible
                 && !preferences.visible && !savedLists.visible && !subtitleSettings.visible
                 && !pictureSettings.visible && !bookmarkName.visible
        onActivated: window.showNormal()
    }
    Action {
        id: audioSettingsAction
        readonly property string glyph: "M3 17V12A9 9 0 0 1 21 12V17 M3 13H7V20H5Q3 20 3 17 M21 13H17V20H19Q21 20 21 17"
        text: qsTr("Output device and sync…")
        shortcut: window.bindings.audio
        onTriggered: audioSettings.open()
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: audioSettings
        objectName: "audioSettings"
        title: qsTr("Audio output and sync")
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(460, parent.width - 40)
        modal: true
        focus: true
        padding: 20
        standardButtons: Dialog.Close
        contentItem: ColumnLayout {
            spacing: 10
            CheckBox {
                objectName: "surroundOutput"
                text: qsTr("Use surround output when available")
                checked: player.surroundEnabled
                onToggled: player.surroundEnabled = checked
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.colors.muted
                text: qsTr("Uses a supported 5.1 or 7.1 format on the selected device; otherwise playback falls back to stereo or mono.")
            }
            Label { text: qsTr("Output device") }
            ComboBox {
                objectName: "devicePicker"
                Layout.fillWidth: true
                Accessible.name: qsTr("Output device")
                model: player.audioDevices
                currentIndex: player.audioDeviceIndex
                onActivated: index => player.selectAudioDevice(index)
            }
            Label {
                Layout.topMargin: 8
                text: qsTr("Equalizer (dB)")
            }
            GridLayout {
                columns: 3
                Label { text: qsTr("Bass") }
                SpinBox {
                    objectName: "equalizerBass"
                    from: -12; to: 12; value: player.equalizerBass
                    onValueModified: player.equalizerBass = value
                }
                Label { text: player.equalizerBass > 0 ? "+%1 dB".arg(player.equalizerBass) : "%1 dB".arg(player.equalizerBass) }
                Label { text: qsTr("Mid") }
                SpinBox {
                    objectName: "equalizerMid"
                    from: -12; to: 12; value: player.equalizerMid
                    onValueModified: player.equalizerMid = value
                }
                Label { text: player.equalizerMid > 0 ? "+%1 dB".arg(player.equalizerMid) : "%1 dB".arg(player.equalizerMid) }
                Label { text: qsTr("Treble") }
                SpinBox {
                    objectName: "equalizerTreble"
                    from: -12; to: 12; value: player.equalizerTreble
                    onValueModified: player.equalizerTreble = value
                }
                Label { text: player.equalizerTreble > 0 ? "+%1 dB".arg(player.equalizerTreble) : "%1 dB".arg(player.equalizerTreble) }
            }
            Button {
                objectName: "resetEqualizer"
                text: qsTr("Reset equalizer")
                enabled: player.equalizerBass !== 0 || player.equalizerMid !== 0
                         || player.equalizerTreble !== 0
                onClicked: {
                    player.equalizerBass = 0
                    player.equalizerMid = 0
                    player.equalizerTreble = 0
                }
            }
            Label {
                Layout.topMargin: 8
                text: qsTr("Audio delay (ms)")
            }
            RowLayout {
                SpinBox {
                    objectName: "audioDelay"
                    Accessible.name: qsTr("Audio delay in milliseconds")
                    editable: true
                    from: -5000
                    to: 5000
                    stepSize: 50
                    value: player.audioDelayMs
                    onValueModified: player.audioDelayMs = value
                }
                Button {
                    objectName: "resetDelay"
                    text: qsTr("Reset")
                    enabled: player.audioDelayMs !== 0
                    onClicked: player.audioDelayMs = 0
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.colors.muted
                text: qsTr("If sound comes too early, increase the delay. If it comes too late, use a negative value.")
            }
        }
    }
    Action {
        id: detailsAction
        readonly property string glyph: "M21 12A9 9 0 1 1 3 12A9 9 0 1 1 21 12 M12 11V16 M12 7V8"
        text: qsTr("File details…")
        shortcut: window.bindings.details
        enabled: !!inspector.media.name
        onTriggered: inspector.open()
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: statistics
        objectName: "playbackStatistics"
        title: qsTr("Playback statistics")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Close
        function refresh() {
            const api = window.contentItem.GraphicsInfo.api
            const renderer = api === GraphicsInfo.Direct3D11 ? "Direct3D 11"
                : api === GraphicsInfo.Direct3D12 ? "Direct3D 12"
                : api === GraphicsInfo.Metal ? "Metal"
                : api === GraphicsInfo.Vulkan ? "Vulkan"
                : api === GraphicsInfo.OpenGL ? "OpenGL"
                : api === GraphicsInfo.Software ? qsTr("Software") : qsTr("Unknown")
            report.text = player.playbackStatistics() + "\n" + qsTr("Renderer: %1").arg(renderer)
        }
        onOpened: refresh()
        Timer {
            interval: 500
            repeat: true
            running: statistics.visible
            onTriggered: statistics.refresh()
        }
        contentItem: ColumnLayout {
            TextArea {
                id: report
                objectName: "statisticsReport"
                readOnly: true
                Layout.fillWidth: true
                Layout.preferredWidth: 400
                wrapMode: TextEdit.Wrap
            }
            Button {
                text: qsTr("Copy diagnostics")
                onClicked: {
                    report.selectAll()
                    report.copy()
                    report.deselect()
                }
            }
        }
    }
    Action {
        id: aboutAction
        readonly property string glyph: "M21 12A9 9 0 1 1 3 12A9 9 0 1 1 21 12 M12 11V16 M12 7V8"
        text: qsTr("About Kadrio…")
        onTriggered: aboutDialog.open()
    }
    Action {
        id: updatesAction
        readonly property string glyph: "M4 10A8 8 0 0 1 18 6L20 9 M20 4V9H15 M20 14A8 8 0 0 1 6 18L4 15 M4 20V15H9"
        text: qsTr("Check for updates…")
        onTriggered: {
            aboutDialog.open()
            window.checkForUpdates()
        }
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: aboutDialog
        objectName: "aboutDialog"
        title: qsTr("About %1").arg(Qt.application.name)
        width: Math.min(460, parent.width - 40)
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        focus: true
        padding: 20
        standardButtons: Dialog.Close
        contentItem: ColumnLayout {
            spacing: 10
            Label {
                text: Qt.application.name
                font.pixelSize: 22
                font.bold: true
            }
            Label { text: qsTr("Version %1").arg(Qt.application.version) }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.colors.muted
                text: qsTr("A desktop audio and video player for Windows, macOS and Linux.")
            }
            Label {
                objectName: "updateStatus"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                visible: text.length > 0
                text: window.updateStatus
            }
            RowLayout {
                Button {
                    text: qsTr("Check for updates")
                    onClicked: window.checkForUpdates()
                }
                Button {
                    text: qsTr("Open releases page")
                    onClicked: Qt.openUrlExternally("https://github.com/azenkwed/kadrio/releases/latest")
                }
            }
        }
    }
    FileDetails {
        id: inspector
        objectName: "fileDetails"
        media: player.fileDetails
        duration: media.durationMs ? window.timeLabel(media.durationMs) + "."
                  + String(media.durationMs % 1000).padStart(3, "0") : qsTr("Unknown duration")
    }
    property int sideTab: -1
    Action {
        id: playlistAction
        readonly property string glyph: "M3 6H21 M3 12H12 M3 18H12 M16 11L22 15L16 19Z"
        text: qsTr("Playlist")
        shortcut: window.bindings.playlist
        onTriggered: window.sideTab = window.sideTab === 0 ? -1 : 0
    }
    Action {
        id: bookmarksAction
        readonly property string glyph: "M3 4H11V17L7 14L3 17Z M15 6H21 M15 11H21 M15 16H21"
        text: qsTr("Show bookmarks")
        shortcut: window.bindings.bookmarks
        onTriggered: window.sideTab = 1
    }
    PreferencesDialog {
        id: preferences
        objectName: "preferences"
        player: window.playback
        exportRows: window.exportRows
        clipPage: window.clipPreferences
        onAudioRequested: audioSettings.open()
        onPictureRequested: pictureSettings.open()
        onSubtitlesRequested: subtitleSettings.open()
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: savedLists
        objectName: "savedLists"
        title: qsTr("Saved playlists")
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(460, parent.width - 40)
        modal: true
        focus: true
        padding: 20
        standardButtons: Dialog.Close
        onClosed: listName.clear()
        contentItem: ColumnLayout {
            spacing: 10
            Label { text: qsTr("Save the files in the current queue") }
            RowLayout {
                TextField {
                    id: listName
                    objectName: "listName"
                    Layout.fillWidth: true
                    placeholderText: qsTr("Playlist name")
                    maximumLength: 100
                    onAccepted: if (saveList.enabled) saveList.click()
                }
                Button {
                    id: saveList
                    objectName: "saveList"
                    text: qsTr("Save")
                    enabled: player.canSavePlaylist && listName.text.trim().length > 0
                             && !player.library.names.includes(listName.text.trim())
                    onClicked: {
                        const name = listName.text.trim()
                        if (player.savePlaylist(name)) {
                            listName.clear()
                            savedPicker.currentIndex = player.library.names.indexOf(name)
                        }
                    }
                }
            }
            Label {
                visible: !player.canSavePlaylist || player.library.names.includes(listName.text.trim())
                text: player.canSavePlaylist ? qsTr("Choose a new name.") : qsTr("Add files or network streams to save a playlist.")
                color: Theme.colors.muted
            }
            Label { Layout.topMargin: 8; text: qsTr("Saved playlists") }
            ComboBox {
                id: savedPicker
                objectName: "savedPicker"
                Layout.fillWidth: true
                model: player.library.names
                enabled: count > 0
                displayText: count ? currentText : qsTr("No saved playlists")
            }
            RowLayout {
                Button {
                    objectName: "addList"
                    text: qsTr("Add to queue")
                    enabled: savedPicker.currentIndex >= 0
                    onClicked: {
                        player.addPlaylist(savedPicker.currentText)
                        window.sideTab = 0
                        savedLists.close()
                    }
                }
                Button {
                    text: qsTr("Delete…")
                    enabled: savedPicker.currentIndex >= 0
                    onClicked: deleteList.open()
                }
            }
        }
        Dialog {
            scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
            id: deleteList
            implicitWidth: Math.min(window.width - 40, 440)
            parent: Overlay.overlay
            anchors.centerIn: parent
            title: qsTr("Delete saved playlist?")
            modal: true
            focus: true
            standardButtons: Dialog.Yes | Dialog.No
            Label { text: qsTr("Your media files will stay on disk."); wrapMode: Text.Wrap }
            onAccepted: player.library.remove(savedPicker.currentText)
        }
    }
    component CommandMenu: Menu {
        transformOrigin: Popup.TopLeft
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        width: 304
        delegate: CommandItem {}
    }

    component SpeedMenu: Menu {
        transformOrigin: Popup.TopLeft
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: speedMenu
        readonly property string glyph: "M3 18A10 10 0 1 1 21 18 M12 14L18 8 M5 18H19"
        title: qsTr("Speed (%1×)").arg(player.speed)
        Instantiator {
            model: window.speeds
            delegate: CommandItem {
                glyph: speedMenu.glyph
                required property real modelData
                text: modelData === 1 ? qsTr("Normal (1×)") : modelData + "×"
                checkable: true
                checked: player.speed === modelData
                onToggled: checked = Qt.binding(() => player.speed === modelData)
                onTriggered: player.speed = modelData
            }
            onObjectAdded: (index, item) => speedMenu.insertItem(index, item)
            onObjectRemoved: (index, item) => speedMenu.removeItem(item)
        }
    }

    component AudioTrackMenu: CommandMenu {
        id: tracksMenu
        readonly property string glyph: "M3 9H7L12 5V19L7 15H3Z M16 9Q19 12 16 15 M19 6Q25 12 19 18"
        title: qsTr("Audio track")
        enabled: count > 0
        Instantiator {
            model: player.audioTracks
            delegate: CommandItem {
                glyph: tracksMenu.glyph
                required property var modelData
                text: modelData.label
                enabled: modelData.available
                checkable: true
                checked: player.audioIndex === modelData.streamIndex
                onToggled: checked = Qt.binding(() => player.audioIndex === modelData.streamIndex)
                onTriggered: player.selectAudio(modelData.streamIndex)
            }
            onObjectAdded: (index, item) => tracksMenu.insertItem(index, item)
            onObjectRemoved: (index, item) => tracksMenu.removeItem(item)
        }
    }

    component SubtitleMenu: CommandMenu {
        id: subtitleMenu
        readonly property string glyph: "M3 5H21V19H3Z M6 12H10 M13 12H18 M6 15H18"
        title: qsTr("Subtitles")
        enabled: player.loaded && player.hasVideo
        CommandItem { action: openSubtitles }
        CommandItem { action: toggleSubtitles }
        CommandItem { action: subtitleSettingsAction }
        CommandItem {
            glyph: subtitleMenu.glyph
            enabled: false
            visible: player.subtitles.loading || player.subtitles.index < 0 && player.subtitles.name.length > 0
            text: player.subtitles.loading ? qsTr("Loading…") : player.subtitles.name
        }
        Instantiator {
            model: player.subtitles.tracks
            delegate: CommandItem {
                glyph: subtitleMenu.glyph
                required property var modelData
                text: modelData.label
                checkable: true
                checked: player.subtitles.enabled && player.subtitles.index === modelData.index
                onToggled: checked = Qt.binding(() => player.subtitles.enabled
                                               && player.subtitles.index === modelData.index)
                onTriggered: player.subtitles.select(modelData.index)
            }
            onObjectAdded: (index, item) => subtitleMenu.addItem(item)
            onObjectRemoved: (index, item) => subtitleMenu.removeItem(item)
        }
    }

    menuBar: MenuBar {
        id: mainBar
        height: implicitHeight * menuItems.scale
        contentItem: Row {
            id: menuItems
            transformOrigin: Item.TopLeft
            scale: Math.min(window.interfaceScale, mainBar.width / Math.max(1, implicitWidth))
            spacing: mainBar.spacing
            Repeater { model: mainBar.contentModel }
        }
        visible: !window.fullScreen
        CommandMenu {
            id: mediaMenu
            objectName: "mediaMenu"
            title: qsTr("Media")
            CommandItem { action: openAction }
            CommandItem { action: networkStreamAction }
            CommandMenu {
                id: recentMenu
                readonly property string glyph: "M4 9A9 9 0 1 1 4 16 M4 4V9H9 M12 7V12L16 14"
                objectName: "recentMenu"
                title: qsTr("Open recent")
                enabled: count > 0
                Instantiator {
                    model: player.library.recentFiles
                    delegate: CommandItem {
                        glyph: demoAction.glyph
                        required property string modelData
                        text: modelData
                        onTriggered: player.openRecent(modelData)
                    }
                    onObjectAdded: (index, item) => recentMenu.insertItem(index, item)
                    onObjectRemoved: (index, item) => recentMenu.removeItem(item)
                }
            }
            CommandItem { action: enqueueAction }
            CommandItem { action: folderAction }
            CommandItem {
                glyph: "M3 12A9 9 0 1 1 21 12A9 9 0 1 1 3 12 M10 12A2 2 0 1 1 14 12A2 2 0 1 1 10 12"
                text: qsTr("Open disc folder…")
                enabled: !player.addingFolder
                onTriggered: discPicker.open()
            }
            CommandItem {
                glyph: playlistAction.glyph
                action: Action {
                    text: qsTr("Saved playlists…")
                    shortcut: window.bindings.savedLists
                    onTriggered: savedLists.open()
                }
            }
            CommandItem { action: demoAction }
            CommandItem { action: bookmarkAction }
            CommandItem { action: bookmarksAction }
            Component.onCompleted: {
                for (const action of window.extraMediaActions)
                    mediaMenu.addAction(action)
            }
        }
        CommandMenu {
            title: qsTr("Playback")
            CommandMenu {
                id: sleepMenu
                objectName: "sleepMenu"
                readonly property string glyph: "M12 2A10 10 0 1 0 22 12A8 8 0 0 1 12 2Z"
                title: sleepTimer.minutes ? qsTr("Sleep timer (%1 min)").arg(sleepTimer.remaining)
                                          : qsTr("Sleep timer")
                Instantiator {
                    model: [0, 15, 30, 45, 60, 90, 120]
                    delegate: CommandItem {
                        required property int modelData
                        glyph: sleepMenu.glyph
                        text: modelData ? qsTr("%1 min").arg(modelData) : qsTr("Off")
                        checkable: true
                        checked: sleepTimer.minutes === modelData
                        onToggled: checked = Qt.binding(() => sleepTimer.minutes === modelData)
                        onTriggered: sleepTimer.schedule(modelData)
                    }
                    onObjectAdded: (index, item) => sleepMenu.insertItem(index, item)
                    onObjectRemoved: (index, item) => sleepMenu.removeItem(item)
                }
            }
            CommandItem { action: playAction }
            CommandItem { action: stopAction }
            CommandItem { action: previousAction }
            CommandItem { action: nextAction }
            CommandItem { action: clearPlaylistAction }
            MenuSeparator {}
            CommandItem { action: backAction }
            CommandItem { action: forwardAction }
            CommandMenu {
                id: chaptersMenu
                objectName: "chaptersMenu"
                title: qsTr("Chapters")
                readonly property string glyph: "M4 5H6 M10 5H20 M4 12H6 M10 12H20 M4 19H6 M10 19H20"
                enabled: count > 0 && player.durationMs > 0
                Instantiator {
                    model: player.chapters
                    delegate: CommandItem {
                        required property int index
                        required property var modelData
                        glyph: chaptersMenu.glyph
                        text: window.timeLabel(modelData.position) + "  "
                              + (modelData.title.replace(/&/g, "&&") || qsTr("Chapter %1").arg(index + 1))
                        onTriggered: player.seek(modelData.position)
                    }
                    onObjectAdded: (index, item) => chaptersMenu.insertItem(index, item)
                    onObjectRemoved: (index, item) => chaptersMenu.removeItem(item)
                }
            }
            CommandItem {
                glyph: "M21 12A9 9 0 1 1 3 12A9 9 0 1 1 21 12 M12 6V12L16 14"
                action: Action {
                    text: qsTr("Go to time…")
                    shortcut: window.bindings.jump
                    enabled: player.loaded && player.durationMs > 0
                    onTriggered: jumpDialog.open()
                }
            }
            CommandItem { action: stepBack }
            CommandItem { action: stepForward }
            MenuSeparator {}
            SpeedMenu { objectName: "speedMenu" }
            CommandMenu {
                id: loopMenu
                objectName: "loopMenu"
                readonly property string glyph: repeatMenu.glyph
                enabled: player.loaded && player.durationMs > 0
                title: player.loopEndMs >= 0 ? qsTr("A–B repeat (on)") : qsTr("A–B repeat")
                function stamp(ms: real): string {
                    return window.timeLabel(ms) + "." + String(ms % 1000).padStart(3, "0")
                }
                CommandItem {
                    glyph: loopMenu.glyph
                    text: player.loopStartMs < 0 ? qsTr("Set start A")
                          : qsTr("Set start A (%1)").arg(loopMenu.stamp(player.loopStartMs))
                    enabled: player.positionMs < player.durationMs
                    onTriggered: player.setLoopStart()
                }
                CommandItem {
                    glyph: loopMenu.glyph
                    text: player.loopEndMs < 0 ? qsTr("Set end B")
                          : qsTr("Set end B (%1)").arg(loopMenu.stamp(player.loopEndMs))
                    enabled: player.loopStartMs >= 0 && player.positionMs > player.loopStartMs
                    onTriggered: player.setLoopEnd()
                }
                CommandItem {
                    glyph: loopMenu.glyph
                    text: qsTr("Clear A–B repeat")
                    enabled: player.loopStartMs >= 0
                    onTriggered: player.clearLoop()
                }
            }
            Menu {
                transformOrigin: Popup.TopLeft
                scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
                id: repeatMenu
                readonly property string glyph: "M4 11V8Q4 6 6 6H20L17 3 M20 13V16Q20 18 18 18H4L7 21 M20 6L17 9 M4 18L7 15"
                objectName: "repeatMenu"
                title: qsTr("Repeat")
                Instantiator {
                    model: [qsTr("Off"), qsTr("Current item"), qsTr("All items")]
                    delegate: CommandItem {
                        glyph: repeatMenu.glyph
                        required property int index
                        required property string modelData
                        text: modelData
                        checkable: true
                        checked: player.repeatMode === index
                        onToggled: checked = Qt.binding(() => player.repeatMode === index)
                        onTriggered: player.repeatMode = index
                    }
                    onObjectAdded: (index, item) => repeatMenu.insertItem(index, item)
                    onObjectRemoved: (index, item) => repeatMenu.removeItem(item)
                }
            }
            CommandItem { action: shuffleAction }
        }
        CommandMenu {
            title: qsTr("Audio")
            CommandItem { action: audioSettingsAction }
            AudioTrackMenu { objectName: "audioTracksMenu" }
            CommandItem { action: muteAction }
        }
        CommandMenu {
            title: qsTr("Video")
            CommandMenu {
                id: aspectMenu
                objectName: "aspectMenu"
                readonly property string glyph: "M2 5H22V19H2Z M6 5V19 M18 5V19"
                title: qsTr("Aspect ratio")
                enabled: player.hasVideo
                Instantiator {
                    model: [qsTr("Original"), "16:9", "4:3", qsTr("Fill"), qsTr("Stretch")]
                    delegate: CommandItem {
                        required property string modelData
                        required property int index
                        glyph: aspectMenu.glyph
                        text: modelData
                        checkable: true
                        checked: surface.aspectMode === index
                        onToggled: checked = Qt.binding(() => surface.aspectMode === index)
                        onTriggered: surface.aspectMode = index
                    }
                    onObjectAdded: (index, item) => aspectMenu.insertItem(index, item)
                    onObjectRemoved: (index, item) => aspectMenu.removeItem(item)
                }
            }
            CommandItem { action: screenshotAction }
            CommandItem {
                glyph: "M16 16L22 22 M10 2A8 8 0 1 0 10 18A8 8 0 1 0 10 2 M6 10H14 M10 6V14"
                action: Action {
                    objectName: "zoomIn"
                    text: qsTr("Zoom in")
                    shortcut: window.bindings.zoomIn
                    enabled: player.hasVideo && surface.zoom < 4
                    onTriggered: surface.zoom += 0.25
                }
            }
            CommandItem {
                glyph: "M16 16L22 22 M10 2A8 8 0 1 0 10 18A8 8 0 1 0 10 2 M6 10H14"
                action: Action {
                    objectName: "zoomOut"
                    text: qsTr("Zoom out")
                    shortcut: window.bindings.zoomOut
                    enabled: player.hasVideo && surface.zoom > 1
                    onTriggered: surface.zoom -= 0.25
                }
            }
            CommandItem {
                glyph: "M3 9V3H9 M15 3H21V9 M21 15V21H15 M9 21H3V15 M7 9H17V15H7Z"
                action: Action {
                    objectName: "resetZoom"
                    text: qsTr("Reset zoom (%1%)").arg(Math.round(100 * surface.zoom))
                    shortcut: window.bindings.resetZoom
                    enabled: player.hasVideo && surface.zoom > 1
                    onTriggered: surface.resetZoom()
                }
            }
            CommandItem { action: pictureSettingsAction }
            CommandItem {
                glyph: "M3 9V3H9 M15 3H21V9 M21 15V21H15 M9 21H3V15 M8 12H16 M12 8V16"
                action: Action {
                    id: sharpenAction
                    objectName: "sharpenAction"
                    text: qsTr("Sharpen video")
                    checkable: true
                    enabled: surface.canSharpen
                    checked: surface.enhancing
                    onTriggered: {
                        surface.sharpen = !surface.enhancing
                        surface.bypassSharpen = false
                        checked = Qt.binding(() => surface.enhancing)
                    }
                }
            }
            CommandMenu {
                id: videoMenuTracks
                readonly property string glyph: "M3 6H15V18H3Z M15 10L21 7V17L15 14"
                objectName: "videoTracksMenu"
                title: qsTr("Video track")
                enabled: count > 0
                Instantiator {
                    model: player.videoTracks
                    delegate: CommandItem {
                        glyph: videoMenuTracks.glyph
                        required property var modelData
                        text: modelData.label
                        enabled: modelData.available
                        checkable: true
                        checked: player.videoIndex === modelData.streamIndex
                        onToggled: checked = Qt.binding(() => player.videoIndex === modelData.streamIndex)
                        onTriggered: player.selectVideo(modelData.streamIndex)
                    }
                    onObjectAdded: (index, item) => videoMenuTracks.insertItem(index, item)
                    onObjectRemoved: (index, item) => videoMenuTracks.removeItem(item)
                }
            }
            SubtitleMenu { objectName: "subtitleMenu" }
            CommandItem { action: fullScreenAction }
        }
        CommandMenu {
            title: qsTr("View")
            CommandItem { action: pictureInPictureAction }
            CommandItem { action: playlistAction }
            CommandItem { action: detailsAction }
            CommandItem {
                glyph: "M5 19V12 M12 19V5 M19 19V9"
                action: Action {
                    text: qsTr("Playback statistics…")
                    shortcut: window.bindings.statistics
                    enabled: player.loaded
                    onTriggered: statistics.open()
                }
            }
            CommandItem {
                glyph: "M3 6H8 M12 6H21 M8 4H12V8H8Z M3 17H13 M17 17H21 M13 15H17V19H13Z"
                action: Action {
                    text: qsTr("Preferences…")
                    shortcut: window.bindings.preferences
                    onTriggered: preferences.open()
                }
            }
        }
        CommandMenu {
            title: qsTr("Help")
            CommandItem { action: aboutAction }
            CommandItem { action: updatesAction }
        }
    }

    Timer { id: reveal; interval: 1000 }
    Timer {
        id: sleepTimer
        objectName: "sleepTimer"
        property int minutes: 0
        property double deadline: 0
        property int remaining: 0
        interval: 1000
        repeat: true
        running: minutes > 0
        function schedule(duration) {
            deadline = Date.now() + duration * 60000
            remaining = duration
            minutes = duration
        }
        function check(now) {
            if (!minutes) return
            remaining = Math.max(0, Math.ceil((deadline - now) / 60000))
            if (remaining > 0) return
            minutes = 0
            if (player.opening) player.stop()
            else if (player.playing) player.togglePlayback()
        }
        onTriggered: check(Date.now())
    }
    onFullScreenChanged: {
        reveal.stop()
        if (fullScreen)
            sideTab = -1
    }
    RowLayout {
        id: workspace
        objectName: "playerWorkspace"
        transformOrigin: Item.TopLeft
        scale: window.interfaceScale
        width: parent.width / scale
        height: parent.height / scale
        spacing: 0

        PlayerViewport {
            Layout.fillWidth: true
            Layout.fillHeight: true
            onMouseMoved: if (window.fullScreen) reveal.restart()

            WheelHandler {
                target: null
                acceptedModifiers: Qt.NoModifier
                property int remainder: 0
                readonly property bool wheelSeek: player.library.options.wheelSeek ?? false
                onWheelSeekChanged: remainder = 0
                onActiveChanged: if (!active) remainder = 0
                onWheel: event => {
                    // A wheel notch is 120 angle units. Some mice send it in smaller parts.
                    remainder += event.angleDelta.y
                    const steps = Math.trunc(remainder / 120)
                    if (!steps)
                        return
                    remainder -= steps * 120
                    if (wheelSeek) {
                        if (player.loaded && player.durationMs > 0)
                            player.seek(Math.max(0, Math.min(player.durationMs, player.positionMs + steps * 5000)))
                        return
                    }
                    const percent = Math.round(player.volume * 100) + steps * 5
                    player.volume = Math.max(0, Math.min(200, percent)) / 100
                    player.muted = false
                    volumeTimeout.restart()
                }
            }

            PlayerSurface {
                id: surface
                objectName: "playerSurface"
                TapHandler {
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    acceptedButtons: Qt.RightButton
                    enabled: player.loaded && player.hasVideo
                    onPressedChanged: if (pressed) videoMenu.positionMs = player.positionMs
                    onTapped: point => videoMenu.popup(point.position.x, point.position.y)
                }
                CommandMenu {
                    id: videoMenu
                    objectName: "videoMenu"
                    property real positionMs
                    margins: 6
                    padding: 5
                    background: Rectangle {
                        color: Theme.colors.window
                        border.color: Theme.colors.midlight
                        radius: 8
                    }
                    CommandItem { action: playAction }
                    MenuSeparator { implicitHeight: 7 }
                    CommandItem {
                        objectName: "contextBookmark"
                        text: bookmarkAction.text
                        hint: ShortcutKeys.display(window.bindings.bookmark)
                        glyph: bookmarkAction.glyph
                        enabled: player.canBookmark
                        onTriggered: window.saveMoment(videoMenu.positionMs)
                    }
                    CommandItem { action: bookmarksAction }
                    Instantiator {
                        model: window.canCreateClip ? 1 : 0
                        delegate: CommandItem {
                            objectName: "contextClip"
                            text: qsTr("Create meme clip…")
                            glyph: window.clipGlyph
                            onTriggered: window.createClipRequested(videoMenu.positionMs)
                        }
                        onObjectAdded: (index, item) => videoMenu.insertItem(4, item)
                        onObjectRemoved: (index, item) => videoMenu.removeItem(item)
                    }
                    CommandItem { action: screenshotAction }
                    MenuSeparator { implicitHeight: 7 }
                    SpeedMenu { objectName: "contextSpeed" }
                    AudioTrackMenu { objectName: "contextAudio" }
                    SubtitleMenu { objectName: "contextSubtitles" }
                    MenuSeparator { implicitHeight: 7 }
                    CommandItem { action: playlistAction }
                    CommandItem { action: pictureInPictureAction }
                    CommandItem { action: fullScreenAction }
                    MenuSeparator { implicitHeight: 7 }
                    CommandItem { action: detailsAction }
                }
                // Keep the video, sharpening texture and subtitles at viewport resolution.
                transformOrigin: Item.TopLeft
                scale: player.hasVideo ? 1 / workspace.scale : 1
                width: parent.width / scale
                height: (parent.height - (window.fullScreen ? 0 : controls.height)) / scale
                overlayHeight: window.fullScreen && window.showControls ? controls.height / scale : 0
                controller: player
                openFilesAction: openAction
                playDemoAction: demoAction
                toggleAction: playAction
                fullscreenAction: fullScreenAction
                skipAction: nextAction
                progress: timeline.position
                showTitle: window.showControls && (!player.hasVideo || !player.playing)
                Timer { id: volumeTimeout; interval: 1200 }
                Label {
                    objectName: "volumeFeedback"
                    anchors { top: parent.top; right: parent.right; margins: 20 }
                    visible: volumeTimeout.running && !player.muted
                    text: qsTr("Volume %1%").arg(Math.round(player.volume * 100))
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    color: player.volume > 1 ? Theme.darkPalette.accent : "white"
                    padding: 12
                    background: Rectangle { color: "#dc101118"; radius: 8 }
                }
                Timer {
                    id: seekDelay
                    interval: 150
                    running: player.seeking
                    onTriggered: seekFeedback.visible = true
                }
                Label {
                    id: bufferFeedback
                    property int percent: -1
                    anchors.centerIn: parent
                    visible: player.playing && !player.seeking && percent >= 0
                    padding: 12
                    color: "white"
                    text: qsTr("Buffering… %1%").arg(percent)
                    background: Rectangle { radius: 6; color: "#cc000000" }
                    Timer {
                        interval: 200
                        running: player.playing
                        repeat: true
                        triggeredOnStart: true
                        onTriggered: bufferFeedback.percent = player.bufferProgress()
                    }
                }
                Label {
                    id: seekFeedback
                    objectName: "seekFeedback"
                    anchors.centerIn: parent
                    visible: false
                    padding: 12
                    color: "white"
                    text: qsTr("Seeking to %1…").arg(window.timeLabel(player.positionMs))
                    background: Rectangle { radius: 6; color: "#cc000000" }
                    Connections {
                        target: player
                        function onPlaybackChanged() {
                            if (!player.seeking)
                                seekFeedback.visible = false
                        }
                    }
                }
            }

            // Keep a place in the tab order while the transport is hidden.
            Control {
                visible: !window.showControls || activeFocus
                focusPolicy: Qt.TabFocus
                Accessible.ignored: true
                onVisualFocusChanged: {
                    if (!visualFocus) return
                    const reason = focusReason
                    reveal.restart()
                    const first = timeline.enabled ? timeline : openButton
                    const target = reason === Qt.BacktabFocusReason ? fullscreenButton : first
                    target.forceActiveFocus(reason)
                }
            }
            FocusScope {
                id: controls
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                implicitHeight: 108
                visible: window.showControls
                Rectangle {
                    anchors.fill: parent
                    visible: window.fullScreen
                    color: Theme.colors.overlay
                }
                ColumnLayout {
                    anchors { fill: parent; leftMargin: 24; rightMargin: 24; topMargin: 8; bottomMargin: 16 }
                    spacing: 4
                    RowLayout {
                        spacing: 10
                        Label {
                            text: window.timeLabel(timeline.pressed ? timeline.position * timeline.to : player.positionMs)
                            color: Theme.colors.text
                        }
                        TrackSlider {
                            id: timeline
                            objectName: "timeline"
                            Layout.fillWidth: true
                            enabled: player.durationMs > 0
                            Accessible.name: qsTr("Playback position")
                            to: Math.max(1, player.durationMs)
                            live: false
                            onPressedChanged: if (!pressed) player.seek(value)
                            HoverHandler {
                                id: timelineHover
                                enabled: timeline.visible && timeline.enabled
                            }
                            Rectangle {
                                id: previewBubble
                                objectName: "previewBubble"
                                readonly property real pointerX: timelineHover.point.position.x
                                readonly property real fraction: Math.max(0, Math.min(1,
                                    (pointerX - timeline.background.x) / Math.max(1, timeline.background.width)))
                                readonly property real targetMs: Math.min(timeline.to - 1,
                                    Math.round((timeline.mirrored ? 1 - fraction : fraction) * timeline.to))
                                visible: timelineHover.hovered && timeline.enabled && player.loaded
                                         && player.hasVideo && player.currentSourceLocal
                                width: Math.min(192, timeline.width)
                                height: preview.height + 35
                                x: Math.max(0, Math.min(timeline.width - width, pointerX - width / 2))
                                y: -height - 6
                                radius: 7
                                color: "#f2191922"
                                border.color: "#505260"
                                z: 2
                                TimelinePreview {
                                    id: preview
                                    objectName: "timelinePreview"
                                    x: 6
                                    y: 6
                                    width: parent.width - 12
                                    height: frameTimeMs >= 0 ? width * 9 / 16 : 0
                                    readonly property string sourcePath: previewBubble.visible
                                        ? player.fileDetails.path || "" : ""
                                    readonly property real target: previewBubble.visible ? previewBubble.targetMs : -1
                                    readonly property int track: player.videoIndex
                                    function refresh() { request(sourcePath, track, target) }
                                    onTargetChanged: refresh()
                                    onTrackChanged: refresh()
                                    onSourcePathChanged: refresh()
                                }
                                Label {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 8
                                    color: "white"
                                    text: window.timeLabel(previewBubble.targetMs)
                                }
                            }
                            Repeater {
                                model: player.library.bookmarks
                                delegate: Rectangle {
                                    required property var modelData
                                    width: 3
                                    height: 7
                                    radius: 1
                                    color: "#ffd08b"
                                    x: timeline.background.x + timeline.background.width * modelData.position / timeline.to - width / 2
                                    y: timeline.background.y - height - 2
                                }
                            }
                            Connections {
                                target: player
                                function onPlaybackChanged() {
                                    if (!timeline.pressed)
                                        timeline.value = player.positionMs
                                }
                            }
                        }
                        Label {
                            visible: player.durationMs > 0
                            text: window.timeLabel(player.durationMs)
                            color: Theme.colors.muted
                        }
                    }
                    Item {
                        id: transport
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Row {
                            id: fileButtons
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 4
                            IconButton {
                                id: openButton
                                visible: transport.width >= 440
                                action: openAction
                                path: openAction.glyph
                            }
                            IconButton {
                                action: playlistAction
                                objectName: "playlistButton"
                                checked: window.sideTab === 0
                                path: playlistAction.glyph
                            }
                            IconButton {
                                objectName: "bookmarksButton"
                                action: bookmarksAction
                                checked: window.sideTab === 1
                                path: bookmarkAction.glyph
                            }
                            IconButton {
                                objectName: "stopButton"
                                action: stopAction
                                path: stopAction.glyph
                                filled: true
                            }
                        }
                        Row {
                            id: playbackButtons
                            anchors.verticalCenter: parent.verticalCenter
                            x: Math.max(fileButtons.width + 6,
                                        Math.min((parent.width - width) / 2, audioButtons.x - width - 6))
                            spacing: transport.width < 500 ? 2 : 12
                            IconButton {
                                objectName: "previousItemButton"
                                action: previousAction
                                path: previousAction.glyph
                            }
                            IconButton {
                                visible: transport.width >= 440
                                action: backAction
                                anchors.verticalCenter: parent.verticalCenter
                                path: backAction.glyph
                                filled: true
                            }
                            IconButton {
                                objectName: "playButton"
                                action: playAction
                                primary: true
                                path: player.playing ? "M6 5H10V19H6Z M14 5H18V19H14Z" : "M7 4L20 12L7 20Z"
                                filled: true
                            }
                            IconButton {
                                visible: transport.width >= 440
                                action: forwardAction
                                anchors.verticalCenter: parent.verticalCenter
                                path: forwardAction.glyph
                                filled: true
                            }
                            IconButton {
                                objectName: "nextItemButton"
                                action: nextAction
                                path: nextAction.glyph
                            }
                        }
                        Row {
                            id: audioButtons
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 4
                            IconButton {
                                id: muteButton
                                objectName: "muteButton"
                                action: muteAction
                                path: "M3 9H7L12 5V19L7 15H3Z " + (muteAction.checked || volume.value === 0
                                      ? "M16 10L21 15 M21 10L16 15" : "M16 9Q19 12 16 15 M19 6Q25 12 19 18")
                            }
                            TrackSlider {
                                id: volume
                                objectName: "volume"
                                visible: transport.width >= fileButtons.width + playbackButtons.width
                                         + muteButton.width + width + fullscreenButton.width
                                         + volumePercent.width + 3 * audioButtons.spacing + 12
                                width: 90
                                to: 2
                                stepSize: 0.01
                                snapMode: Slider.NoSnap
                                live: true
                                anchors.verticalCenter: parent.verticalCenter
                                Accessible.name: qsTr("Volume")
                                Accessible.description: volumePercent.text
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 2
                                    height: 10
                                    radius: 1
                                    color: Theme.colors.text
                                    visible: Math.abs(volume.visualPosition - 0.5) > 0.1
                                }
                                Binding on value {
                                    when: !volume.pressed
                                    value: player.volume
                                    restoreMode: Binding.RestoreNone
                                }
                                opacity: muteAction.checked ? 0.45 : 1
                                onMoved: {
                                    player.volume = value
                                    player.muted = false
                                }
                            }
                            Label {
                                id: volumePercent
                                objectName: "volumePercent"
                                visible: volume.visible
                                anchors.verticalCenter: parent.verticalCenter
                                width: 40
                                horizontalAlignment: Text.AlignHCenter
                                font.pixelSize: 12
                                color: volume.value > 1 ? Theme.colors.accent : Theme.colors.text
                                text: qsTr("%1%").arg(Math.round(volume.value * 100))
                            }
                            IconButton {
                                id: fullscreenButton
                                objectName: "fullscreenButton"
                                action: fullScreenAction
                                path: fullScreenAction.glyph
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            id: sidePanel
            objectName: "sidePanel"
            visible: window.sideTab >= 0
            color: Theme.colors.window
            readonly property real defaultWidth: Math.min(320, workspace.width * 0.32)
            readonly property real maxWidth: Math.min(640, workspace.width - 400)
            property real requestedWidth: 0
            Layout.preferredWidth: Math.min(maxWidth, requestedWidth || defaultWidth)
            Layout.fillHeight: true
            MouseArea {
                id: divider
                objectName: "panelDivider"
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 9
                z: 2
                hoverEnabled: true
                cursorShape: Qt.SizeHorCursor
                activeFocusOnTab: true
                Accessible.role: Accessible.Grip
                Accessible.focusable: true
                Accessible.name: qsTr("Panel width: %1 px").arg(Math.round(sidePanel.width))
                Accessible.description: qsTr("Use Left or Right to resize. Enter resets the width.")
                Accessible.onIncreaseAction: resizePanel(sidePanel.width + 20)
                Accessible.onDecreaseAction: resizePanel(sidePanel.width - 20)
                function resizePanel(value) {
                    sidePanel.requestedWidth = Math.max(230, Math.min(sidePanel.maxWidth, value))
                }
                Keys.onShortcutOverride: event => {
                    if (!event.modifiers && [Qt.Key_Left, Qt.Key_Right, Qt.Key_Return, Qt.Key_Enter].includes(event.key))
                        event.accepted = true
                }
                Keys.onPressed: event => {
                    if (event.modifiers) return
                    if (event.key === Qt.Key_Left) resizePanel(sidePanel.width + 20)
                    else if (event.key === Qt.Key_Right) resizePanel(sidePanel.width - 20)
                    else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) sidePanel.requestedWidth = 0
                    else return
                    event.accepted = true
                }
                property real startX
                property real startWidth
                onPressed: mouse => {
                    startX = mapToItem(workspace, mouse.x, mouse.y).x
                    startWidth = sidePanel.width
                }
                onPositionChanged: mouse => {
                    if (!pressed) return
                    const x = mapToItem(workspace, mouse.x, mouse.y).x
                    resizePanel(startWidth + startX - x)
                }
                onDoubleClicked: sidePanel.requestedWidth = 0
                Rectangle {
                    anchors.centerIn: parent
                    width: divider.activeFocus ? 5 : 3
                    height: divider.activeFocus ? 72 : 44
                    radius: 1.5
                    color: divider.activeFocus ? Theme.colors.text
                          : divider.containsMouse || divider.pressed ? Theme.colors.accent : Theme.colors.divider
                }
            }
            RowLayout {
                id: paneHeader
                anchors { top: parent.top; left: parent.left; right: parent.right; margins: 8 }
                TabBar {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    currentIndex: Math.max(0, window.sideTab)
                    onCurrentIndexChanged: if (window.sideTab >= 0 && currentIndex >= 0) window.sideTab = currentIndex
                    TabButton {
                        objectName: "playlistTab"
                        text: qsTr("Playlist")
                        background: Rectangle {
                            radius: 5
                            color: parent.checked ? Theme.colors.highlight
                                                  : parent.hovered ? Theme.colors.hover : Theme.colors.base
                            border.width: parent.checked ? 1 : 0
                            border.color: Theme.colors.accent
                        }
                        contentItem: Label {
                            text: parent.text
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: parent.checked ? Theme.colors.accent : Theme.colors.muted
                        }
                    }
                    TabButton {
                        objectName: "bookmarksTab"
                        text: qsTr("Bookmarks")
                        background: Rectangle {
                            radius: 5
                            color: parent.checked ? Theme.colors.highlight
                                                  : parent.hovered ? Theme.colors.hover : Theme.colors.base
                            border.width: parent.checked ? 1 : 0
                            border.color: Theme.colors.accent
                        }
                        contentItem: Label {
                            text: parent.text
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: parent.checked ? Theme.colors.accent : Theme.colors.muted
                        }
                    }
                }
                IconButton {
                    text: qsTr("Close panel")
                    path: "M6 6L18 18 M6 18L18 6"
                    onClicked: window.sideTab = -1
                }
            }
            PlaylistPane {
                anchors { top: paneHeader.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
                visible: window.sideTab === 0
                controller: player
                addFilesAction: enqueueAction
                addFolderAction: folderAction
                clearPlaylistAction: clearPlaylistAction
            }
            BookmarkPane {
                anchors { top: paneHeader.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; margins: 12 }
                visible: window.sideTab === 1
            }
        }
    }
}
