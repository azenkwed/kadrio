pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T
import QtQuick.Layouts
import QtQuick.Dialogs as Dialogs
import QtMultimedia

Dialog {
    scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
    id: editor
    required property PlayerController player
    required property WebmConverter job
    signal submitted()
    property var source: ({})
    property var editing: null
    readonly property int selectedAudio: source.tracks?.find(t => t.audio && t.selected)?.index ?? -1
    property bool resume: false
    property string originalPath: ""
    property bool looping: false
    property bool initializing: false
    property int initialPreviewMs: -1
    property int startMs: 0
    property int endMs: 0
    property rect crop: Qt.rect(0, 0, 1, 1)
    property string problem: ""
    readonly property var track: source.tracks?.find(t => t.video && t.selected)
    readonly property int lengthMs: track?.endMs || source.durationMs || 0
    readonly property bool gif: format.currentIndex === 0
    readonly property int limit: !gif && longer.checked ? lengthMs : Math.min(lengthMs, 10000)
    readonly property int span: endMs - startMs
    property int sw: 0
    property int sh: 0
    Connections {
        target: picture.videoSink
        function onVideoSizeChanged() {
            if (picture.videoSink.videoSize.width > 0) {
                editor.sw = picture.videoSink.videoSize.width
                editor.sh = picture.videoSink.videoSize.height
            }
        }
    }
    readonly property real ratio: [0, 9/16, 1, 16/9, 0][shape.currentIndex] || 0
    readonly property real aspect: sw / Math.max(1, sh)
    readonly property int edge: [320, 480, 640, 960, 1280][resolution.currentIndex] || 640
    readonly property real scaleFactor: Math.min(1, edge / Math.max(1, sw * crop.width, sh * crop.height))
    readonly property int unit: gif ? 1 : 2
    readonly property int rw: [0, 9, 1, 16, 0][shape.currentIndex] || 0
    readonly property int rh: [0, 16, 1, 9, 0][shape.currentIndex] || 0
    readonly property int multiple: rw ? Math.floor((sw * crop.width * scaleFactor + 0.0001) / rw / unit) * unit : 0
    readonly property int outW: rw ? rw * multiple : Math.floor(sw * crop.width * scaleFactor / unit) * unit
    readonly property int outH: rh ? rh * multiple : Math.floor(sh * crop.height * scaleFactor / unit) * unit
    readonly property int audioIndex: gif || !sound.checked ? -1 : selectedAudio
    readonly property real estimate: span / 1000 * (gif ? outW * outH * 15 * [0.2,0.4,0.65][quality.currentIndex] / 1000000
                                                     : ((600 << quality.currentIndex) + (audioIndex >= 0 ? 128 : 0)) / 8000)
    readonly property var settings: ({
        start: startMs, end: endMs, longer: longer.checked, shape: shape.currentIndex,
        x: crop.x, y: crop.y, w: crop.width, h: crop.height, width: outW, height: outH,
        resolution: resolution.currentIndex, quality: quality.currentIndex, preset: preset.currentIndex, caption: caption.text,
        font: family.currentText, size: fontSize.value, margin: marginBox.value,
        color: ink.currentText, outline: borderColor.currentText, stroke: stroke.value, top: top.checked
    })
    readonly property string captionLayer: caption.text.trim().length ? job.captionImage(settings) : ""
    readonly property string reason: !track || track.hdr ? qsTr("Choose a local SDR video track.")
        : lengthMs < 1000 ? qsTr("At least one second of video is required.")
        : !job.profileAvailable(gif ? WebmConverter.MemeGif : WebmConverter.MemeMp4)
          ? qsTr("This format is unavailable in the bundled encoder.")
        : startMs < 0 || endMs > lengthMs || span < 1000 || span > limit
          ? qsTr("Select between 1 and %1 seconds.").arg(limit / 1000)
        : outW < 2 || outH < 2 ? qsTr("Waiting for a usable picture…")
        : caption.text.trim().length && !captionLayer
          ? qsTr("Caption does not fit. Shorten the text or reduce the font size.")
        : preview.error
    title: qsTr("Export meme clip")
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(960, parent.width - 24)
    height: Math.min(720, parent.height - 24)
    modal: true
    focus: true

    function begin(row = null, bookmarkMs = null) {
        editing = row
        source = row ? row.clipSource : player.fileDetails
        const dimensions = track?.dimensions?.split("x") ?? []
        sw = Number(dimensions[0]) || 0
        sh = Number(dimensions[1]) || 0
        originalPath = player.fileDetails.path || ""
        resume = player.playing
        if (resume) player.togglePlayback()
        const defaults = player.library.options
        const duration = (defaults.clipSeconds ?? 5) * 1000
        if (bookmarkMs !== null) {
            // Keep the bookmark at the in-point unless the minimum clip needs more room.
            startMs = Math.max(0, Math.min(bookmarkMs, lengthMs - 1000))
            endMs = Math.min(lengthMs, startMs + duration)
        } else {
            endMs = Math.min(lengthMs, player.positionMs + duration)
            startMs = Math.max(0, endMs - duration)
        }
        problem = ""
        looping = false
        initializing = true
        initialPreviewMs = -1
        if (!row) {
            const choice = defaults.clipFormat ?? 0
            const available = job.profileAvailable(choice ? WebmConverter.MemeMp4 : WebmConverter.MemeGif)
            format.currentIndex = available ? choice : 1 - choice
            if (!available) problem = qsTr("Your preferred format is unavailable. Check the selected format before exporting.")
            longer.checked = false
            sound.checked = defaults.clipAudio ?? true
            caption.clear()
            preset.currentIndex = 0
            shape.currentIndex = defaults.clipShape ?? 0
            quality.currentIndex = defaults.clipQuality ?? 1
            resolution.currentIndex = gif ? 2 : 4
            resetCrop()
        }
        if (row) {
            const c = source.clip
            startMs = c.start
            endMs = c.end
            format.currentIndex = row.profile === WebmConverter.MemeGif ? 0 : 1
            shape.currentIndex = c.shape
            preset.currentIndex = c.preset
            resolution.currentIndex = c.resolution ?? 2
            longer.checked = c.longer
            sound.checked = row.audioIndex >= 0
            quality.currentIndex = c.quality
            caption.text = c.caption
            fontSize.value = c.size
            top.checked = c.top
            family.currentIndex = family.find(c.font)
            ink.currentIndex = ink.find(c.color)
            borderColor.currentIndex = borderColor.find(c.outline)
            stroke.value = c.stroke
            marginBox.value = c.margin
        }
        range.syncSelection(true)
        open()
        if (track && !track.hdr && lengthMs >= 1000)
            preview.openFiles([job.localUrl(source.path)])
    }
    onClosed: {
        initializing = false
        looping = false
        preview.clearPlaylist()
        if (resume && player.paused && player.fileDetails.path === originalPath)
            player.togglePlayback()
    }
    function resetCrop() {
        const w = ratio && aspect ? Math.min(1, ratio / aspect) : 1
        const h = ratio && aspect ? Math.min(1, aspect / ratio) : 1
        crop = Qt.rect((1-w)/2, (1-h)/2, w, h)
    }
    function clamp(v, max) { return Math.max(0, Math.min(v, max)) }
    function move(x, y) {
        crop = Qt.rect(clamp(x, 1-crop.width), clamp(y, 1-crop.height), crop.width, crop.height)
    }
    function resizeCrop(factor, vertical) {
        const c = crop
        const fixed = shape.currentIndex !== 4
        const multiplier = Math.min(factor, (fixed || !vertical) ? 1/c.width : 100,
                                     (fixed || vertical) ? 1/c.height : 100)
        const w = c.width * (fixed || !vertical ? multiplier : 1)
        const h = c.height * (fixed || vertical ? multiplier : 1)
        if (w*sw < 2 || h*sh < 2) return
        crop = Qt.rect(clamp(c.x+(c.width-w)/2,1-w), clamp(c.y+(c.height-h)/2,1-h),w,h)
    }
    function scrub(ms) {
        looping = false
        const target = clamp(ms, Math.max(0, lengthMs - 1))
        if (initializing) initialPreviewMs = target
        else preview.previewFrame(target)
    }
    function adjust(first, value) {
        if (lengthMs < 1000) return
        if (first)
            startMs = Math.max(0, endMs-limit, Math.min(endMs-1000, Math.round(value)))
        else
            endMs = Math.min(lengthMs, startMs+limit, Math.max(startMs+1000, Math.round(value)))
        scrub(first ? startMs : endMs-1)
    }
    PlayerController {
        id: preview
        videoSink: picture.videoSink
        nativeVideo: false
        muted: editor.audioIndex < 0
        onMediaChanged: {
            if (!editor.visible || !loaded) return
            if (audioUnavailable) { playSilently(); return }
            if (!editor.initializing) return
            editor.initializing = false
            if (playing) togglePlayback()
            selectVideo(editor.track.index)
            if (editor.selectedAudio >= 0) selectAudio(editor.selectedAudio)
            previewFrame(editor.initialPreviewMs >= 0 ? editor.initialPreviewMs : editor.startMs)
            editor.restoreCrop()
        }
        onPlaybackChanged: {
            if (editor.looping && (ended || positionMs >= editor.endMs)) {
                seek(editor.startMs)
                if (!playing) togglePlayback()
            }
        }
    }
    function restoreCrop() {
        if (editing) {
            const c = source.clip
            crop = Qt.rect(c.x, c.y, c.w, c.h)
        } else resetCrop()
    }
    onAspectChanged: if (aspect > 0) restoreCrop()
    DestinationPicker {
        id: save
        reserved: editor.job.pendingJobs.map(row => row.destination)
        player: editor.player
        title: qsTr("Save meme clip")
        fileMode: Dialogs.FileDialog.SaveFile
        defaultSuffix: editor.gif ? "gif" : "mp4"
        nameFilters: [editor.gif ? "GIF (*.gif)" : "MP4 (*.mp4)"]
        onAccepted: editor.submit(selectedFile)
    }
    function submit(url) {
        const data = Object.assign({}, source, {clip: settings})
        const profile = gif ? WebmConverter.MemeGif : WebmConverter.MemeMp4
        problem = editing ? job.reviseClip(url, settings, audioIndex)
                          : job.enqueueProfile(data, profile, track.index, audioIndex, -1, url)
        if (!problem) {
            close()
            submitted()
        }
    }
    component TimelineMarker: Item {
        id: marker
        required property T.Control slider
        required property real fraction
        required property bool dragging
        property bool trim: true
        // Keep the grab area wider than the line indicating the exact frame.
        implicitWidth: 22
        implicitHeight: trim ? 30 : 22
        x: slider.leftPadding + fraction * (slider.availableWidth - width)
        y: (slider.height - height) / 2
        HoverHandler { cursorShape: Qt.SizeHorCursor }
        Rectangle {
            anchors.centerIn: parent
            width: 4
            height: parent.height
            color: marker.dragging || marker.activeFocus || !marker.trim ? "white" : Theme.colors.accent
            border.color: "#101016"
            radius: 1
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 10
                height: 5
                radius: 1
                color: parent.color
            }
        }
    }
    contentItem: ColumnLayout {
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 16
            Rectangle {
                id: stage
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 140
                color: "#101016"
                clip: true
                Item {
                    id: canvas
                    anchors.centerIn: parent
                    width: Math.min(stage.width, stage.height * editor.aspect)
                    height: width / Math.max(0.001, editor.aspect)
                    SoftwareVideo { id: picture; anchors.fill: parent }
                    Rectangle { width: box.x; height: parent.height; color: "#99000000" }
                    Rectangle { x: box.x+box.width; width: parent.width-x; height: parent.height; color: "#99000000" }
                    Rectangle { x: box.x; width: box.width; height: box.y; color: "#99000000" }
                    Rectangle { x: box.x; width: box.width; y: box.y+box.height; height: parent.height-y; color: "#99000000" }
                    Rectangle {
                        id: box
                        objectName: "clipCrop"
                        x: editor.crop.x * canvas.width
                        y: editor.crop.y * canvas.height
                        width: editor.crop.width * canvas.width
                        height: editor.crop.height * canvas.height
                        color: "transparent"
                        border.color: Theme.colors.accent
                        border.width: 2
                        activeFocusOnTab: true
                        Keys.onPressed: event => {
                            const step = event.modifiers & Qt.ShiftModifier ? 10 : 1
                            const dx = (event.key === Qt.Key_Right) - (event.key === Qt.Key_Left)
                            const dy = (event.key === Qt.Key_Down) - (event.key === Qt.Key_Up)
                            if (dx || dy) {
                                if (event.modifiers & Qt.ControlModifier) {
                                    if (shape.currentIndex !== 0)
                                        editor.resizeCrop(1 + .02*(dx-dy), dy !== 0)
                                } else {
                                    editor.move(editor.crop.x + dx*step/editor.sw, editor.crop.y + dy*step/editor.sh)
                                }
                                event.accepted = true
                            }
                        }
                        Image {
                            anchors.fill: parent
                            source: editor.captionLayer
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: shape.currentIndex !== 0
                            cursorShape: Qt.SizeAllCursor
                            property point offset
                            onPressed: mouse => { offset = Qt.point(mouse.x, mouse.y); box.forceActiveFocus() }
                            onPositionChanged: mouse => {
                                if (pressed) editor.move((box.x+mouse.x-offset.x)/canvas.width,
                                                       (box.y+mouse.y-offset.y)/canvas.height)
                            }
                        }
                        Repeater {
                            model: shape.currentIndex === 0 ? 0 : 4
                            delegate: Rectangle {
                                id: grip
                                required property int index
                                readonly property bool rightSide: index % 2 === 1
                                readonly property bool bottomSide: index >= 2
                                width: 14; height: 14; radius: 4
                                color: Theme.colors.accent
                                x: rightSide ? box.width-width : 0
                                y: bottomSide ? box.height-height : 0
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: grip.rightSide === grip.bottomSide ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                                    property rect original
                                    property point origin
                                    onPressed: mouse => {
                                        original = editor.crop
                                        origin = mapToItem(canvas, mouse.x, mouse.y)
                                    }
                                    onPositionChanged: mouse => {
                                        if (!pressed) return
                                        const p = mapToItem(canvas, mouse.x, mouse.y)
                                        const ax = original.x + (grip.rightSide ? 0 : original.width)
                                        const ay = original.y + (grip.bottomSide ? 0 : original.height)
                                        const maxW = grip.rightSide ? 1-ax : ax
                                        const maxH = grip.bottomSide ? 1-ay : ay
                                        let w = Math.min(maxW, Math.max(.03, original.width + (p.x-origin.x)*(grip.rightSide?1:-1)/canvas.width))
                                        let h = Math.min(maxH, Math.max(.03, original.height + (p.y-origin.y)*(grip.bottomSide?1:-1)/canvas.height))
                                        if (editor.ratio) {
                                            w = Math.min(w, maxH*editor.ratio/editor.aspect)
                                            h = w*editor.aspect/editor.ratio
                                        }
                                        editor.crop = Qt.rect(grip.rightSide?ax:ax-w, grip.bottomSide?ay:ay-h, w, h)
                                    }
                                }
                            }
                        }
                    }
                }
            }
            ScrollView {
                id: options
                Layout.preferredWidth: 284
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: options.availableWidth - 12
                    spacing: 7
                    Label { text: qsTr("Format and framing"); font.bold: true }
                    ComboBox {
                        id: format
                        objectName: "clipFormat"
                        enabled: !editor.editing
                        Layout.fillWidth: true
                        model: ["GIF · 15 fps", "MP4 · 30 fps"]
                        onActivated: resolution.currentIndex = editor.gif ? 2 : 4
                    }
                    ComboBox {
                        id: preset
                        Layout.fillWidth: true
                        model: ["Custom", "Reels / Shorts · 9:16", "Square post · 1:1", "Landscape post · 16:9"]
                        onActivated: {
                            if (currentIndex) {
                                shape.currentIndex = currentIndex
                                resolution.currentIndex = editor.gif ? 2 : 4
                                editor.resetCrop()
                            }
                        }
                    }
                    ComboBox {
                        id: shape
                        objectName: "clipShape"
                        Layout.fillWidth: true
                        model: [qsTr("Full frame"), "9:16", "1:1", "16:9", qsTr("Freeform")]
                        onActivated: { preset.currentIndex = 0; editor.resetCrop() }
                    }
                    RowLayout {
                        ComboBox {
                            id: resolution
                            Layout.fillWidth: true
                            model: editor.gif ? ["320 px", "480 px", "640 px"]
                                              : ["320 px", "480 px", "640 px", "960 px", "1280 px"]
                            currentIndex: 2
                            onActivated: preset.currentIndex = 0
                        }
                        Button { text: qsTr("Reset crop"); onClicked: editor.resetCrop() }
                    }
                    ComboBox {
                        id: quality
                        Layout.fillWidth: true
                        model: [qsTr("Smaller file"), qsTr("Balanced"), qsTr("Higher quality")]
                        currentIndex: 1
                    }
                    CheckBox { id: longer; visible: !editor.gif; text: qsTr("Allow longer MP4 clips") }
                    CheckBox {
                        id: sound
                        objectName: "clipAudio"
                        visible: !editor.gif
                        enabled: editor.selectedAudio >= 0
                        text: qsTr("Include selected audio in MP4")
                        Accessible.name: qsTr("Include selected audio in MP4")
                    }
                    Label { text: qsTr("Caption"); font.bold: true }
                    TextField {
                        id: caption
                        objectName: "clipCaption"
                        Layout.fillWidth: true
                        maximumLength: 180
                        placeholderText: qsTr("Add text…")
                    }
                    CheckBox { id: top; text: qsTr("Place at top"); visible: caption.length > 0 }
                    GridLayout {
                        columns: 2
                        visible: caption.length > 0
                        Label { text: qsTr("Font") }
                        ComboBox { id: family; model: ["Arial", "Impact", "Georgia", "Verdana"] }
                        Label { text: qsTr("Size %") }
                        SpinBox { id: fontSize; from: 5; to: 25; value: 12 }
                        Label { text: qsTr("Color") }
                        ComboBox { id: ink; model: ["white", "yellow", "black", "red"] }
                        Label { text: qsTr("Outline") }
                        ComboBox { id: borderColor; model: ["black", "white", "red"] }
                        Label { text: qsTr("Stroke %") }
                        SpinBox { id: stroke; from: 1; to: 30; value: 12 }
                        Label { text: qsTr("Margin %") }
                        SpinBox { id: marginBox; from: 3; to: 25; value: 7 }
                    }
                }
            }
        }
        Slider {
            id: scrubber
            Layout.fillWidth: true
            Accessible.name: qsTr("Scrub video")
            handle: TimelineMarker {
                slider: scrubber
                fraction: scrubber.visualPosition
                dragging: scrubber.pressed
                trim: false
            }
            from: 0
            to: Math.max(editor.lengthMs, 1)
            value: preview.positionMs
            onMoved: editor.scrub(Math.round(value))
        }
        RangeSlider {
            id: range
            objectName: "clipRange"
            Layout.fillWidth: true
            first.handle: TimelineMarker {
                slider: range
                fraction: range.first.visualPosition
                dragging: range.first.pressed
                Accessible.name: qsTr("Clip start")
            }
            second.handle: TimelineMarker {
                slider: range
                fraction: range.second.visualPosition
                dragging: range.second.pressed
                Accessible.name: qsTr("Clip end")
            }
            // Keep short clips easy to grab even in a feature-length file.
            function syncSelection(reset = false) {
                const length = Math.max(1, editor.lengthMs)
                const start = editor.clamp(editor.startMs, length)
                const end = Math.max(start, editor.clamp(editor.endMs, length))
                const windowMs = end - start <= 10000 ? Math.min(30000, length) : length
                if (reset || to - from !== windowMs || start < from || end > to || to > length) {
                    const left = editor.clamp(Math.round((start + end - windowMs) / 2), length - windowMs)
                    from = left
                    to = left + windowMs
                }
                // Independent value bindings can clamp one handle against the
                // previous selection when the window jumps across the movie.
                setValues(start, end)
            }
            Connections {
                target: editor
                function onStartMsChanged() { Qt.callLater(range.syncSelection) }
                function onEndMsChanged() { Qt.callLater(range.syncSelection) }
                function onLengthMsChanged() { Qt.callLater(range.syncSelection) }
            }
            stepSize: 1
            first.onMoved: {
                editor.adjust(true, first.value)
                syncSelection()
            }
            second.onMoved: {
                editor.adjust(false, second.value)
                syncSelection()
            }
            background: Rectangle {
                x: range.leftPadding + range.first.handle.width / 2
                y: (range.height-height)/2
                width: Math.max(1, range.availableWidth - range.first.handle.width)
                height: 18
                radius: 4
                color: Theme.colors.track
                Rectangle {
                    x: range.first.visualPosition * parent.width
                    width: (range.second.visualPosition-range.first.visualPosition)*parent.width
                    height: parent.height
                    color: Theme.colors.accent
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.SizeHorCursor
                        property int offset
                        property int duration
                        onPressed: mouse => {
                            duration = editor.span
                            offset = range.valueAt(mapToItem(range.background, mouse.x, 0).x/range.background.width)-editor.startMs
                        }
                        onPositionChanged: mouse => {
                            if (!pressed) return
                            const at = range.valueAt(mapToItem(range.background, mouse.x, 0).x/range.background.width)
                            editor.startMs = editor.clamp(Math.round(at-offset), editor.lengthMs-duration)
                            editor.endMs = editor.startMs + duration
                            editor.scrub(editor.startMs)
                        }
                    }
                }
                Rectangle {
                    width: 2; height: parent.height
                    color: "white"
                    x: (preview.positionMs-range.from) / (range.to-range.from) * parent.width
                    visible: x >= 0 && x <= parent.width
                }
            }
        }
        RowLayout {
            Button {
                text: editor.looping ? qsTr("Pause") : qsTr("Play loop")
                enabled: !editor.reason
                onClicked: {
                    if (editor.looping) editor.scrub(preview.positionMs)
                    else {
                        preview.seek(editor.startMs)
                        editor.looping = true
                        if (!preview.playing) preview.togglePlayback()
                    }
                }
            }
            Button {
                text: qsTr("Set start")
                enabled: preview.loaded
                onClicked: {
                    const length = Math.min(editor.limit, Math.max(1000, editor.span))
                    editor.startMs = Math.min(editor.lengthMs-length, preview.positionMs)
                    editor.endMs = editor.startMs + length
                    editor.scrub(editor.startMs)
                }
            }
            Label { text: qsTr("Start (s)") }
            TextField {
                id: fromField
                Layout.preferredWidth: 88
                text: (editor.startMs/1000).toFixed(3)
                onEditingFinished: {
                    editor.startMs = Number.isFinite(Number(text)) ? Math.round(Number(text)*1000) : -1
                    editor.scrub(editor.startMs)
                }
            }
            Label { text: qsTr("End (s)") }
            TextField {
                Layout.preferredWidth: 88
                text: (editor.endMs/1000).toFixed(3)
                onEditingFinished: {
                    editor.endMs = Number.isFinite(Number(text)) ? Math.round(Number(text)*1000) : -1
                    editor.scrub(editor.endMs-1)
                }
            }
            Label { text: (editor.span/1000).toFixed(3) + " s" }
        }
        Label {
            Layout.fillWidth: true
            color: Theme.colors.error
            wrapMode: Text.Wrap
            text: editor.problem || editor.reason || (editor.outW + " × " + editor.outH
                + "   ·   ≈ " + editor.estimate.toFixed(2) + " MB"
                + (editor.gif ? qsTr("   ·   Silent loop, limited colors") : ""))
        }
        RowLayout {
            Button { text: qsTr("Cancel"); onClicked: editor.close() }
            Item { Layout.fillWidth: true }
            Button {
                objectName: "clipExport"
                enabled: !editor.reason && !editor.initializing
                text: editor.editing ? qsTr("Save changes") : editor.job.busy ? qsTr("Queue export…") : qsTr("Export…")
                onClicked: {
                    if (editor.editing) {
                        editor.submit(editor.job.localUrl(editor.editing.destination))
                        return
                    }
                    save.choose(editor.job.clipDestination(editor.source.path, editor.startMs, editor.gif))
                }
            }
        }
    }
}
