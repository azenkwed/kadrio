import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs as Dialogs

Main {
    id: window
    exportRows: [
        {key: "default", title: qsTr("Default export folder")},
        {key: "video", title: qsTr("Video"), inherits: "default"},
        {key: "audio", title: qsTr("Audio"), inherits: "default"},
        {key: "gif", title: qsTr("Animated GIFs"), inherits: "default"},
        {key: "clip", title: qsTr("MP4 meme clips"), inherits: "video"},
        {key: "subtitle", title: qsTr("Subtitles"), inherits: "default"}
    ]
    clipPreferences: Component { ClipDefaults {} }
    canCreateClip: {
        const media = window.playback.fileDetails
        const track = media.tracks?.find(t => t.video && t.selected)
        return window.playback.currentSourceLocal && !!track && !track.hdr
               && (track.endMs || media.durationMs) >= 1000
    }
    onCreateClipRequested: positionMs => meme.begin(null, positionMs)

    extraMediaActions: [
        Action {
            readonly property string glyph: "M3 7H21L17 3 M21 17H3L7 21 M21 7L17 11 M3 17L7 13"
            objectName: "convertAction"
            text: converter.busy ? qsTr("Conversion progress…") : qsTr("Convert…")
            enabled: (window.playback.currentSourceLocal && !!window.playback.fileDetails.name)
                     || converter.pendingJobs.length > 0
                     || converter.state !== WebmConverter.Idle
            onTriggered: {
                if (converter.state === WebmConverter.Idle && window.playback.currentSourceLocal)
                    panel.prepare()
                panel.open()
            }
        },
        Action {
            readonly property string glyph: "M3 5H17V15H3Z M8 8L12 10L8 12Z M18 13V21 M14 17H22"
            text: qsTr("Queue current video…")
            enabled: window.playback.currentSourceLocal
                     && (window.playback.fileDetails.tracks?.some(t => t.video && t.selected) ?? false)
            onTriggered: {
                queuePicker.source = window.playback.fileDetails
                queuePicker.choose(converter.suggestedDestination(queuePicker.source.path, WebmConverter.WebM))
            }
        },
        Action {
            readonly property string glyph: "M3 19V5H10L12 8H21V19Z M9 13H15 M12 10V16"
            objectName: "queueFolderAction"
            text: qsTr("Queue folder for WebM conversion…")
            onTriggered: folderPicker.open()
        },
        Action {
            readonly property string glyph: window.clipGlyph
            objectName: "memeAction"
            text: qsTr("Export meme clip…")
            enabled: window.playback.currentSourceLocal && window.playback.hasVideo
            onTriggered: meme.begin()
        }
    ]

    Dialogs.FolderDialog {
        id: folderPicker
        title: qsTr("Choose a folder of videos")
        onAccepted: {
            const result = converter.enqueueFolder(selectedFolder)
            queueError.title = qsTr("Folder batch queued")
            queueError.text = result.error
                ? result.error
                : qsTr("Added %1 videos; skipped %2 files.").arg(result.added).arg(result.skipped)
            queueError.open()
        }
    }

    DestinationPicker {
        id: queuePicker
        reserved: converter.pendingJobs.map(row => row.destination)
        player: window.playback
        property var source
        title: qsTr("Choose an unused WebM filename")
        fileMode: Dialogs.FileDialog.SaveFile
        defaultSuffix: "webm"
        nameFilters: [qsTr("WebM video (*.webm)")]
        options: Dialogs.FileDialog.DontConfirmOverwrite
        onAccepted: {
            const video = source.tracks.find(t => t.video && t.selected)
            const audio = source.tracks.find(t => t.audio && t.selected)
            const error = converter.enqueue(source, video.index, audio?.index ?? -1, selectedFile)
            if (error) {
                queueError.text = error
                queueError.open()
            }
        }
    }
    Dialogs.MessageDialog {
        id: queueError
        title: qsTr("Could not queue conversion")
    }

    WebmConverter {
        id: converter
        folders: {
            const options = window.playback.library.options
            const result = {}
            for (const row of window.exportRows) {
                const mode = options[row.key + "Mode"]
                result[row.key] = mode === "custom" ? options[row.key + "Path"]
                                : mode === "source" ? "" : result[row.inherits] || ""
            }
            return result
        }
        objectName: "converter"
        onChanged: {
            if (window.quitting && !busy)
                Qt.callLater(() => window.close())
        }
    }
    MemeDialog {
        id: meme
        objectName: "memeDialog"
        player: window.playback
        job: converter
        onSubmitted: panel.open()
    }
    ConvertDialog {
        id: panel
        objectName: "convertDialog"
        job: converter
        player: window.playback
        onEditClip: { panel.close(); meme.begin() }
        onReviseClip: row => { panel.close(); meme.begin(row) }
    }

    property bool quitting: false
    onClosing: event => {
        if (quitting)
            return
        if (converter.busy || converter.pendingJobs.length || converter.state === WebmConverter.AwaitingDestination) {
            event.accepted = false
            if (!quitting)
                confirmQuit.open()
        }
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: confirmQuit
        width: 440
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Conversion in progress")
        contentItem: Label {
            wrapMode: Text.Wrap
            text: qsTr("The active conversion will restart from the beginning next time. Queued jobs will be saved.")
        }
        footer: DialogButtonBox {
            Button {
                text: qsTr("Keep open")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
            Button {
                text: qsTr("Save queue and quit")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
        onAccepted: {
            window.quitting = true
            window.close()
        }
    }
}
