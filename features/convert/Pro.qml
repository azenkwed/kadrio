import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs as Dialogs

Main {
    id: window

    extraMediaActions: [
        Action {
            objectName: "convertAction"
            text: converter.busy ? qsTr("Conversion progress…") : qsTr("Convert…")
            enabled: !!window.playback.fileDetails.name || converter.state !== WebmConverter.Idle
            onTriggered: {
                if (converter.state === WebmConverter.Idle)
                    panel.prepare()
                panel.open()
            }
        },
        Action {
            text: qsTr("Queue current video…")
            enabled: window.playback.fileDetails.tracks?.some(t => t.video && t.selected && !t.hdr) ?? false
            onTriggered: {
                queuePicker.source = window.playback.fileDetails
                queuePicker.open()
            }
        }
    ]

    Dialogs.FileDialog {
        id: queuePicker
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
        objectName: "converter"
        onChanged: {
            if (window.quitting && !busy)
                Qt.callLater(() => window.close())
        }
    }
    ConvertDialog {
        id: panel
        objectName: "convertDialog"
        job: converter
        player: window.playback
    }

    property bool quitting: false
    onClosing: event => {
        if (converter.busy || converter.pendingJobs.length || converter.state === WebmConverter.AwaitingDestination) {
            event.accepted = false
            if (!quitting)
                confirmQuit.open()
        }
    }
    Dialog {
        id: confirmQuit
        width: 440
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Conversion in progress")
        contentItem: Label {
            wrapMode: Text.Wrap
            text: qsTr("Closing Kadrio Pro will discard the unfinished conversion.")
        }
        footer: DialogButtonBox {
            Button {
                text: qsTr("Keep open")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
            Button {
                text: qsTr("Cancel and quit")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
        onAccepted: {
            window.quitting = true
            while (converter.pendingJobs.length)
                converter.removePending(0)
            if (converter.busy)
                converter.cancel()
            else {
                converter.discard()
                window.close()
            }
        }
    }
}
