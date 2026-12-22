pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts

Dialog {
    id: panel

    required property WebmConverter job
    required property PlayerController player
    property url output
    Connections {
        target: panel.job
        function onSourceChanged() {
            panel.output = panel.job.destination
            video.currentIndex = Math.max(0, video.model.findIndex(t => t.selected))
            audio.currentIndex = Math.max(0, audio.model.findIndex(t => t.selected))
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
    readonly property var omitted: tracks.filter(t => t.index !== video.currentValue
                                                && t.index !== audio.currentValue)

    function prepare() {
        job.prepare(player.fileDetails)
        output = job.destination
        video.currentIndex = Math.max(0, video.model.findIndex(t => t.selected))
        audio.currentIndex = Math.max(0, audio.model.findIndex(t => t.selected))
    }

    function trackLabel(track): string {
        return qsTr("Track %1 · %2").arg(track.index + 1).arg(track.title)
               + (track.description ? " · " + track.description : "")
    }

    title: qsTr("Convert to WebM")
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(570, parent.width - 36)
    height: Math.min(implicitHeight, parent.height - 36)
    padding: 18
    modal: true
    focus: true

    Dialogs.FileDialog {
        id: picker
        title: qsTr("Choose a new WebM file")
        fileMode: Dialogs.FileDialog.SaveFile
        defaultSuffix: "webm"
        nameFilters: [qsTr("WebM video (*.webm)")]
        options: Dialogs.FileDialog.DontConfirmOverwrite
        onAccepted: {
            panel.output = selectedFile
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
                text: !video.count ? qsTr("Choose a file with a supported SDR video track.")
                      : audio.currentValue >= 0 ? qsTr("WebM · VP9 video · Opus stereo at 128 kb/s")
                                               : qsTr("WebM · VP9 video · No audio")
                color: "#ffb78f"
            }
            GridLayout {
                columns: 2
                Layout.topMargin: 6
                Layout.fillWidth: true
                columnSpacing: 12
                rowSpacing: 8

                Label { text: qsTr("Video") }
                ComboBox {
                    id: video
                    objectName: "convertVideo"
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Video track")
                    enabled: panel.editable && count > 1
                    palette.dark: "#b9bac7"
                    model: panel.tracks.filter(t => t.video && t.available && !t.hdr)
                           .map(t => ({ label: panel.trackLabel(t), index: t.index, selected: t.selected }))
                    textRole: "label"
                    valueRole: "index"
                    displayText: count ? currentText : qsTr("No supported SDR video")
                }
                Label { text: qsTr("Audio") }
                ComboBox {
                    id: audio
                    objectName: "convertAudio"
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Audio track")
                    enabled: panel.editable && count > 1
                    palette.dark: "#b9bac7"
                    model: [{ label: qsTr("No audio"), index: -1 }].concat(
                        panel.tracks.filter(t => t.audio && t.available)
                        .map(t => ({ label: panel.trackLabel(t), index: t.index, selected: t.selected })))
                    textRole: "label"
                    valueRole: "index"
                }
            }
            Label {
                Layout.fillWidth: true
                visible: panel.omitted.length > 0
                text: qsTr("Omitted tracks") + "\n" + panel.omitted.map(t => panel.trackLabel(t)).join("\n")
                textFormat: Text.PlainText
                color: "#b9bac7"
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
                    text: decodeURIComponent(panel.output.toString().replace(/^file:\/\//, ""))
                    textFormat: Text.PlainText
                    wrapMode: Text.WrapAnywhere
                }
                Button {
                    visible: panel.editable || panel.pending
                    text: panel.pending ? qsTr("Save as…") : qsTr("Browse…")
                    onClicked: {
                        picker.selectedFile = panel.output
                        picker.open()
                    }
                }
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
                        text: pendingRow.modelData.destination
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                    }
                    Button {
                        text: qsTr("Remove")
                        onClicked: panel.job.removePending(pendingRow.index)
                    }
                }
            }
            Label {
                visible: panel.job.completedJobs.length > 1 || (panel.job.busy && panel.job.completedJobs.length > 0)
                text: qsTr("Completed conversions")
                font.weight: Font.DemiBold
            }
            Repeater {
                model: panel.job.completedJobs
                delegate: RowLayout {
                    id: completedRow
                    required property var modelData
                    visible: panel.job.completedJobs.length > 1 || panel.job.busy
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: completedRow.modelData.name
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                    }
                    Button {
                        text: qsTr("Play")
                        onClicked: {
                            panel.player.openFiles([completedRow.modelData.destination])
                            panel.close()
                        }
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
                color: panel.job.message.length ? "#ffb78f" : "#eeedf3"
                text: {
                    switch (panel.job.state) {
                    case WebmConverter.Checking: return qsTr("Checking source…")
                    case WebmConverter.Encoding:
                        return panel.job.source.durationMs ? qsTr("Converting · %1%").arg(panel.job.progress)
                            : qsTr("Converted %1 seconds").arg(Math.floor(panel.job.elapsedMs / 1000))
                    case WebmConverter.Verifying: return qsTr("Checking the converted file…")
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
        palette.button: "#ffad83"
        palette.buttonText: "#201d28"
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
            visible: panel.job.busy || panel.pending
            enabled: panel.job.state !== WebmConverter.Cancelling
            text: panel.pending ? qsTr("Discard") : qsTr("Cancel conversion")
            onClicked: panel.pending ? panel.job.discard() : panel.job.cancel()
        }
        PrimaryButton {
            Layout.bottomMargin: 16
            Layout.rightMargin: 18
            objectName: "startConversion"
            visible: panel.editable
            enabled: video.count > 0 && panel.output.toString().length > 0
            text: panel.job.state === WebmConverter.Failed ? qsTr("Retry") : qsTr("Start")
            onClicked: panel.job.start(video.currentValue, audio.currentValue, panel.output)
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
