import QtQuick
import QtQuick.Controls.Basic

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
        }
    ]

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
        if (converter.busy || converter.state === WebmConverter.AwaitingDestination) {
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
            if (converter.busy)
                converter.cancel()
            else {
                converter.discard()
                window.close()
            }
        }
    }
}
