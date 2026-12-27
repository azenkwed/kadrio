import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: page
    property var dialog
    readonly property var draft: dialog?.draft ?? ({})
    spacing: 8
    function resetDefaults() {
        dialog.change("clipFormat", 0)
        dialog.change("clipShape", 0)
        dialog.change("clipQuality", 1)
        dialog.change("clipSeconds", 5)
        dialog.change("clipAudio", false)
    }
    Label { text: qsTr("Default format") }
    ComboBox {
        Layout.fillWidth: true
        objectName: "defaultClipFormat"
        Accessible.name: qsTr("Default format")
        model: ["GIF", "MP4"]
        currentIndex: page.draft.clipFormat ?? 0
        onActivated: page.dialog.change("clipFormat", currentIndex)
    }
    Label { text: qsTr("Crop shape") }
    ComboBox {
        Layout.fillWidth: true
        Accessible.name: qsTr("Crop shape")
        model: [qsTr("Full frame"), "9:16", "1:1", "16:9", qsTr("Freeform")]
        currentIndex: page.draft.clipShape ?? 0
        onActivated: page.dialog.change("clipShape", currentIndex)
    }
    Label { text: qsTr("Quality") }
    ComboBox {
        Layout.fillWidth: true
        Accessible.name: qsTr("Quality")
        model: [qsTr("Smaller file"), qsTr("Balanced"), qsTr("Higher quality")]
        currentIndex: page.draft.clipQuality ?? 1
        onActivated: page.dialog.change("clipQuality", currentIndex)
    }
    Label { text: qsTr("Duration in seconds") }
    SpinBox {
        objectName: "defaultClipDuration"
        Accessible.name: qsTr("Duration in seconds")
        from: 2
        to: 10
        value: page.draft.clipSeconds ?? 5
        onValueModified: page.dialog.change("clipSeconds", value)
    }
    CheckBox {
        text: qsTr("Include selected audio in MP4")
        checked: page.draft.clipAudio ?? false
        onToggled: page.dialog.change("clipAudio", checked)
    }
}
