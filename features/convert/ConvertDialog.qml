pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts

Dialog {
    scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
    id: panel

    required property WebmConverter job
    required property PlayerController player
    signal editClip()
    signal reviseClip(var row)
    readonly property bool clipJob: job.profile === WebmConverter.MemeGif || job.profile === WebmConverter.MemeMp4
    property url output
    property bool manualFolder: false
    property int suggestionRequest: 0
    property string queueMessage
    Connections {
        target: panel.job
        function onSourceChanged() {
            panel.queueMessage = ""
            panel.output = panel.job.destination
            profile.currentIndex = Math.max(0, profile.model.findIndex(p => p.value === panel.job.profile))
            video.currentIndex = Math.max(0, video.model.findIndex(t => t.selected))
            audio.currentIndex = Math.max(0, audio.model.findIndex(t => t.selected))
            subtitle.currentIndex = Math.max(0, subtitle.model.findIndex(t => t.selected))
        }
        function onChanged() {
            if (panel.job.busy)
                panel.output = panel.job.destination
        }
    }
    readonly property bool pending: job.state === WebmConverter.AwaitingDestination
    readonly property bool finished: job.state === WebmConverter.Finished
    readonly property bool editable: !job.busy && !pending && !finished
    readonly property var tracks: job.source.tracks ?? []
    readonly property string extension: ["webm", "mp4", "mkv", "mp3", "srt", "sup", "gif", "mp4"][job.profile]
    readonly property var profileOptions: {
        const hasVideo = tracks.some(t => t.video)
        const hasAudio = tracks.some(t => t.audio && t.available)
        const hasText = tracks.some(t => t.textSubtitle)
        const hasBitmap = tracks.some(t => t.bitmapSubtitle)
        let options = []
        if (tracks.some(t => t.video && t.available)
            && job.profileAvailable(WebmConverter.WebM))
            options.push({ label: qsTr("WebM · VP9"), value: WebmConverter.WebM })
        if (tracks.some(t => t.video && t.available && !t.hdr)
            && job.profileAvailable(WebmConverter.MP4))
            options.push({ label: qsTr("MP4 · H.264"), value: WebmConverter.MP4 })
        if (hasVideo && job.profileAvailable(WebmConverter.MkvCopy))
            options.push({ label: qsTr("MKV · Copy streams"), value: WebmConverter.MkvCopy })
        if (hasAudio && job.profileAvailable(WebmConverter.Mp3Audio))
            options.push({ label: qsTr("MP3 · Extract audio"), value: WebmConverter.Mp3Audio })
        if (hasText && job.profileAvailable(WebmConverter.SrtSubtitle))
            options.push({ label: qsTr("SRT · Export subtitles"), value: WebmConverter.SrtSubtitle })
        if (hasBitmap && job.profileAvailable(WebmConverter.SupSubtitle))
            options.push({ label: qsTr("SUP · Export bitmap subtitles"), value: WebmConverter.SupSubtitle })
        return options
    }
    readonly property bool videoProfile: job.profile === WebmConverter.WebM
                                         || job.profile === WebmConverter.MP4
                                         || job.profile === WebmConverter.MkvCopy
    readonly property var omitted: tracks.filter(t => t.index !== video.currentValue
                                                && t.index !== audio.currentValue)

    function prepare(selectedProfile = WebmConverter.WebM, switching = false) {
        const previous = output
        manualFolder = switching && manualFolder
        const preferred = profileOptions.some(p => p.value === selectedProfile)
                           ? selectedProfile : (profileOptions[0]?.value ?? selectedProfile)
        job.prepareProfile(player.fileDetails, preferred)
        output = manualFolder ? job.withExtension(previous, preferred) : job.destination
        const serial = ++suggestionRequest
        if (!manualFolder && output.toString()) {
            const library = player.library
            const path = library.localPath(output)
            const directory = library.sourceFolder(path)
            const original = output.toString()
            library.checkLocation(library.fileUrl(directory), (ok, name) => {
                if (serial !== suggestionRequest || manualFolder || job.busy || output.toString() !== original) return
                if (ok) output = library.fileUrl(directory, name)
                else queueMessage = qsTr("Folder unavailable or read-only: %1. Use Browse to choose another folder or retry.").arg(directory)
            }, path.split(/[\\/]/).pop(), picker.reserved)
        }
        profile.currentIndex = Math.max(0, profile.model.findIndex(p => p.value === preferred))
        video.currentIndex = Math.max(0, video.model.findIndex(t => t.selected))
        audio.currentIndex = Math.max(0, audio.model.findIndex(t => t.selected))
        subtitle.currentIndex = Math.max(0, subtitle.model.findIndex(t => t.selected))
    }

    function trackLabel(track): string {
        return qsTr("Track %1 · %2").arg(track.index + 1).arg(track.title)
               + (track.description ? " · " + track.description : "")
    }

    title: qsTr("Export media")
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(640, parent.width - 36)
    height: Math.min(implicitHeight, parent.height - 36)
    padding: 18
    modal: true
    focus: true

    DestinationPicker {
        id: picker
        reserved: panel.job.pendingJobs.map(row => row.destination)
        player: panel.player
        title: qsTr("Choose an export file")
        fileMode: Dialogs.FileDialog.SaveFile
        defaultSuffix: panel.extension
        nameFilters: [qsTr("Export file (*.%1)").arg(panel.extension)]
        options: Dialogs.FileDialog.DontConfirmOverwrite
        onAccepted: {
            panel.output = selectedFile
            panel.queueMessage = ""
            panel.manualFolder = true
            if (panel.pending)
                panel.job.saveAs(selectedFile)
        }
    }

    contentItem: ScrollView {
        id: scroll
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        ColumnLayout {
            width: scroll.availableWidth - 12
            spacing: 9
            Label {
                Layout.fillWidth: true
                text: panel.job.source.name ?? ""
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font.pixelSize: 19
                font.weight: Font.DemiBold
            }
            Label {
                text: panel.clipJob ? (panel.job.profile === WebmConverter.MemeGif ? "GIF" : "MP4")
                        + " · " + qsTr("Meme clip")
                      : !panel.profileOptions.length
                        ? qsTr("No export profile is available for this file in the bundled FFmpeg.")
                      : panel.videoProfile && !video.count ? qsTr("Choose a file with a supported video track.")
                      : panel.job.profile === WebmConverter.WebM
                        ? (audio.currentValue >= 0 ? qsTr("WebM · VP9 video · Opus stereo at 128 kb/s")
                                                   : qsTr("WebM · VP9 video · No audio"))
                      : panel.job.profile === WebmConverter.MP4
                        ? (audio.currentValue >= 0 ? qsTr("MP4 · H.264 video · AAC stereo at 160 kb/s")
                                                   : qsTr("MP4 · H.264 video · No audio"))
                      : panel.job.profile === WebmConverter.MkvCopy
                        ? qsTr("MKV · Selected streams copied without re-encoding")
                      : panel.job.profile === WebmConverter.Mp3Audio ? qsTr("MP3 · Stereo audio at 192 kb/s")
                      : panel.job.profile === WebmConverter.SrtSubtitle ? qsTr("SRT · Text subtitles")
                                                                         : qsTr("SUP · Bitmap subtitles")
                color: Theme.colors.error
            }
            Button {
                visible: panel.player.currentSourceLocal && panel.player.hasVideo
                text: panel.clipJob ? qsTr("New meme clip…") : qsTr("Export meme clip…")
                onClicked: panel.editClip()
            }
            Button {
                visible: panel.finished
                text: qsTr("Reveal file")
                onClicked: panel.job.revealResult()
            }
            Button {
                visible: panel.clipJob && panel.editable
                text: qsTr("Retry clip")
                onClicked: panel.job.retryClip()
            }
            GridLayout {
                visible: !panel.clipJob
                columns: 2
                Layout.topMargin: 6
                Layout.fillWidth: true
                columnSpacing: 12
                rowSpacing: 8

                Label { text: qsTr("Export profile") }
                ComboBox {
                    id: profile
                    objectName: "exportProfile"
                    Layout.fillWidth: true
                    model: panel.profileOptions
                    textRole: "label"
                    valueRole: "value"
                    onActivated: panel.prepare(currentValue, true)
                }
                Label { text: qsTr("Video"); visible: panel.videoProfile }
                ComboBox {
                    id: video
                    objectName: "convertVideo"
                    Layout.fillWidth: true
                    visible: panel.videoProfile
                    Accessible.name: qsTr("Video track")
                    enabled: panel.editable && count > 1
                    palette.dark: Theme.colors.muted
                    model: panel.tracks.filter(t => t.video
                                                    && (panel.job.profile === WebmConverter.MkvCopy
                                                        || (t.available && (panel.job.profile === WebmConverter.WebM || !t.hdr))))
                           .map(t => ({ label: panel.trackLabel(t), index: t.index, selected: t.selected }))
                    textRole: "label"
                    valueRole: "index"
                    displayText: count ? currentText : qsTr("No supported video")
                }
                Label { text: qsTr("Audio"); visible: panel.videoProfile || panel.job.profile === WebmConverter.Mp3Audio }
                ComboBox {
                    id: audio
                    objectName: "convertAudio"
                    Layout.fillWidth: true
                    visible: panel.videoProfile || panel.job.profile === WebmConverter.Mp3Audio
                    Accessible.name: qsTr("Audio track")
                    enabled: panel.editable && count > 1
                    palette.dark: Theme.colors.muted
                    model: [{ label: qsTr("No audio"), index: -1 }].concat(
                        panel.tracks.filter(t => t.audio
                                                && (panel.job.profile === WebmConverter.MkvCopy || t.available))
                        .map(t => ({ label: panel.trackLabel(t), index: t.index, selected: t.selected })))
                    textRole: "label"
                    valueRole: "index"
                }
                Label { text: qsTr("Subtitle"); visible: !panel.videoProfile && panel.job.profile !== WebmConverter.Mp3Audio }
                ComboBox {
                    id: subtitle
                    objectName: "exportSubtitle"
                    Layout.fillWidth: true
                    visible: !panel.videoProfile && panel.job.profile !== WebmConverter.Mp3Audio
                    model: panel.tracks.filter(t => panel.job.profile === WebmConverter.SrtSubtitle
                                                    ? t.textSubtitle : t.bitmapSubtitle)
                           .map(t => ({ label: panel.trackLabel(t), index: t.index, selected: t.selected }))
                    textRole: "label"
                    valueRole: "index"
                }
            }
            Label {
                Layout.fillWidth: true
                visible: panel.videoProfile && panel.omitted.length > 0
                text: qsTr("Omitted tracks") + "\n" + panel.omitted.map(t => panel.trackLabel(t)).join("\n")
                textFormat: Text.PlainText
                color: Theme.colors.muted
                wrapMode: Text.Wrap
            }
            Label {
                Layout.topMargin: 6
                text: qsTr("Destination")
                font.weight: Font.DemiBold
            }
            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: panel.player.library.localPath(panel.output)
                    textFormat: Text.PlainText
                    wrapMode: Text.WrapAnywhere
                }
                Button {
                    visible: (panel.editable && !panel.clipJob) || panel.pending
                    text: panel.pending ? qsTr("Save as…") : qsTr("Browse…")
                    onClicked: {
                        picker.choose(panel.output)
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                visible: panel.queueMessage.length > 0
                text: panel.queueMessage
                color: Theme.colors.error
                wrapMode: Text.Wrap
            }
            Label {
                visible: panel.job.pendingJobs.length > 0
                text: qsTr("Queued conversions")
                font.weight: Font.DemiBold
            }
            Repeater {
                model: panel.job.pendingJobs
                delegate: RowLayout {
                    id: pendingRow
                    required property int index
                    required property var modelData
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: pendingRow.modelData.profileName + " · " + pendingRow.modelData.destination
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                    }
                    Button {
                        visible: !!pendingRow.modelData.clipSource?.clip
                        text: qsTr("Edit")
                        onClicked: panel.reviseClip(pendingRow.modelData)
                    }
                    Button {
                        text: qsTr("Remove")
                        onClicked: panel.job.removePending(pendingRow.index)
                    }
                }
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: panel.job.busy || panel.finished
                indeterminate: panel.job.busy && !panel.job.source.durationMs
                value: panel.job.progress / 100
            }
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                visible: text.length > 0
                color: panel.job.message.length ? Theme.colors.error : Theme.colors.text
                text: {
                    switch (panel.job.state) {
                    case WebmConverter.Checking: return qsTr("Checking source…")
                    case WebmConverter.Encoding:
                        return panel.job.source.durationMs ? qsTr("Converting · %1%").arg(panel.job.progress)
                            : qsTr("Converted %1 seconds").arg(Math.floor(panel.job.elapsedMs / 1000))
                    case WebmConverter.Verifying: return qsTr("Checking the converted file…")
                    case WebmConverter.Saving: return qsTr("Saving the verified file…")
                    case WebmConverter.Cancelling: return qsTr("Cancelling…")
                    case WebmConverter.Cancelled: return qsTr("Conversion cancelled")
                    case WebmConverter.Finished: return qsTr("Conversion complete")
                    default: return panel.job.message
                    }
                }
            }
        }
    }

    component PrimaryButton: Button {
        palette.button: Theme.colors.accent
        palette.buttonText: Theme.colors.onAccent
        font.weight: Font.DemiBold
        opacity: enabled ? 1 : 0.45
    }

    footer: RowLayout {
        spacing: 8
        Button {
            Layout.leftMargin: 18
            Layout.bottomMargin: 16
            text: panel.job.busy ? qsTr("Hide") : qsTr("Close")
            onClicked: panel.close()
        }
        Item { Layout.fillWidth: true }
        Button {
            Layout.bottomMargin: 16
            visible: !panel.job.busy && !panel.pending && panel.job.pendingJobs.length > 0
            text: qsTr("Start next")
            onClicked: {
                panel.job.next()
                panel.output = panel.job.destination
            }
        }
        Button {
            Layout.bottomMargin: 16
            visible: !panel.job.busy && !panel.pending && panel.job.state !== WebmConverter.Idle
            text: qsTr("New conversion")
            enabled: !!panel.player.fileDetails.name
            onClicked: panel.prepare()
        }
        Button {
            Layout.bottomMargin: 16
            Layout.rightMargin: 18
            visible: panel.editable && !panel.clipJob
            enabled: panel.profileOptions.length > 0 && panel.output.toString().length > 0
                     && (panel.videoProfile ? video.count > 0
                         : panel.job.profile === WebmConverter.Mp3Audio ? audio.currentValue >= 0
                                                                        : subtitle.currentValue >= 0)
            text: qsTr("Queue export")
            onClicked: {
                panel.queueMessage = panel.job.enqueueProfile(
                    panel.job.source, panel.job.profile,
                    panel.videoProfile ? video.currentValue : -1,
                    panel.videoProfile || panel.job.profile === WebmConverter.Mp3Audio
                        ? audio.currentValue : -1,
                    panel.videoProfile || panel.job.profile === WebmConverter.Mp3Audio
                        ? -1 : subtitle.currentValue,
                    panel.output)
                if (!panel.queueMessage.length)
                    panel.queueMessage = qsTr("Added to the conversion queue.")
            }
        }
        Button {
            Layout.bottomMargin: 16
            Layout.rightMargin: 18
            visible: panel.job.busy || panel.pending
            enabled: panel.job.state !== WebmConverter.Cancelling
            text: panel.pending ? qsTr("Discard") : qsTr("Cancel conversion")
            onClicked: panel.pending ? panel.job.discard() : panel.job.cancel()
        }
        PrimaryButton {
            Layout.bottomMargin: 16
            Layout.rightMargin: 18
            objectName: "startConversion"
            visible: panel.editable && !panel.clipJob
            enabled: panel.profileOptions.length > 0 && panel.output.toString().length > 0
                     && (panel.videoProfile ? video.count > 0
                         : panel.job.profile === WebmConverter.Mp3Audio ? audio.currentValue >= 0
                                                                        : subtitle.currentValue >= 0)
            text: panel.job.state === WebmConverter.Failed ? qsTr("Retry") : qsTr("Export")
            onClicked: panel.job.startProfile(panel.job.profile, panel.videoProfile ? video.currentValue : -1,
                                               panel.videoProfile || panel.job.profile === WebmConverter.Mp3Audio
                                               ? audio.currentValue : -1,
                                               panel.videoProfile || panel.job.profile === WebmConverter.Mp3Audio
                                               ? -1 : subtitle.currentValue, panel.output)
        }
        PrimaryButton {
            Layout.bottomMargin: 16
            Layout.rightMargin: 18
            objectName: "playResult"
            visible: panel.finished
            text: qsTr("Play result")
            onClicked: {
                panel.player.openFiles([panel.job.destination])
                panel.close()
            }
        }
    }
}
