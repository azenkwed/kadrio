pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: editor
    required property var overrides
    signal edited(var values)
    signal reveal(Item row)
    readonly property var bindings: Object.assign({}, ShortcutKeys.defaults, overrides)
    readonly property var commands: [
        { command: "play", label: qsTr("Play / Pause") },
        { command: "stop", label: qsTr("Stop") },
        { command: "previous", label: qsTr("Previous item") },
        { command: "next", label: qsTr("Next item") },
        { command: "back", label: qsTr("Back 5 seconds") },
        { command: "forward", label: qsTr("Forward 5 seconds") },
        { command: "jump", label: qsTr("Go to time…") },
        { command: "slower", label: qsTr("Slow down") },
        { command: "faster", label: qsTr("Speed up") },
        { command: "normal", label: qsTr("Normal (1×)") },
        { command: "stepBack", label: qsTr("Previous frame") },
        { command: "stepForward", label: qsTr("Next frame") },
        { command: "shuffle", label: qsTr("Shuffle") },
        { command: "mute", label: qsTr("Mute") },
        { command: "audio", label: qsTr("Output device and sync…") },
        { command: "fullscreen", label: qsTr("Fullscreen") },
        { command: "pip", label: qsTr("Picture-in-picture") },
        { command: "zoomIn", label: qsTr("Zoom in") },
        { command: "zoomOut", label: qsTr("Zoom out") },
        { command: "resetZoom", label: qsTr("Reset zoom (%1%)").arg(100) },
        { command: "screenshot", label: qsTr("Save screenshot…") },
        { command: "openSubs", label: qsTr("Open subtitles…") },
        { command: "subtitles", label: qsTr("Show subtitles") },
        { command: "subtitleSettings", label: qsTr("Subtitle timing and style…") },
        { command: "open", label: qsTr("Open files…") },
        { command: "enqueue", label: qsTr("Add files…") },
        { command: "folder", label: qsTr("Add folder…") },
        { command: "playlist", label: qsTr("Playlist") },
        { command: "savedLists", label: qsTr("Saved playlists…") },
        { command: "bookmark", label: qsTr("Bookmark this moment") },
        { command: "bookmarks", label: qsTr("Show bookmarks") },
        { command: "details", label: qsTr("File details…") },
        { command: "statistics", label: qsTr("Playback statistics…") },
        { command: "preferences", label: qsTr("Preferences…") }
    ]
    property string recording: ""
    property string problem: ""
    property string message: ""

    function cancelCapture() {
        recording = ""
        problem = ""
        message = ""
    }

    function assign(command, sequence) {
        const conflict = commands.find(item => item.command !== command
                                       && sequence && bindings[item.command] === sequence)
        if (conflict) {
            problem = command
            message = qsTr("Already assigned to %1.").arg(conflict.label)
            return
        }
        const updated = Object.assign({}, overrides)
        if (sequence === ShortcutKeys.defaults[command])
            delete updated[command]
        else
            updated[command] = sequence
        cancelCapture()
        edited(updated)
    }

    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.colors.muted
        text: qsTr("Select a shortcut and press the new keys. Backspace clears it. Esc cancels.")
    }

    Repeater {
        model: editor.commands
        delegate: ColumnLayout {
            id: row
            required property var modelData
            readonly property string command: modelData.command
            readonly property string binding: editor.bindings[command]
            Layout.fillWidth: true
            onHeightChanged: if (capture.activeFocus || reset.activeFocus) editor.reveal(row)
            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: row.modelData.label
                    wrapMode: Text.Wrap
                }
                Button {
                    id: capture
                    objectName: "shortcut_" + row.command
                    readonly property bool listening: editor.recording === row.command
                    Layout.preferredWidth: 162
                    highlighted: listening
                    text: listening ? qsTr("Press keys…")
                          : row.binding ? ShortcutKeys.display(row.binding) : qsTr("Unassigned")
                    Accessible.name: row.modelData.label + " " + text
                    onClicked: {
                        editor.cancelCapture()
                        forceActiveFocus()
                        editor.recording = row.command
                    }
                    onActiveFocusChanged: {
                        if (activeFocus) editor.reveal(row)
                        else if (listening) editor.cancelCapture()
                    }
                    Keys.onShortcutOverride: event => {
                        if (listening || (!event.modifiers && event.key === Qt.Key_Space))
                            event.accepted = true
                    }
                    Keys.onPressed: event => {
                        if (!listening) return
                        if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
                            editor.cancelCapture()
                            return
                        }
                        event.accepted = true
                        if (event.isAutoRepeat || [Qt.Key_Control, Qt.Key_Shift, Qt.Key_Alt,
                                                  Qt.Key_Meta, Qt.Key_AltGr].includes(event.key))
                            return
                        if (event.key === Qt.Key_Escape) {
                            editor.cancelCapture()
                        } else if (event.key === Qt.Key_Backspace && !event.modifiers) {
                            editor.assign(row.command, "")
                        } else {
                            const sequence = ShortcutKeys.capture(event.key, event.modifiers)
                            if (sequence) {
                                editor.assign(row.command, sequence)
                            } else {
                                editor.problem = row.command
                                editor.message = qsTr("This key is reserved.")
                            }
                        }
                    }
                }
                Button {
                    id: reset
                    objectName: "resetShortcut_" + row.command
                    opacity: enabled ? 1 : 0.45
                    onActiveFocusChanged: if (activeFocus) editor.reveal(row)
                    text: qsTr("Reset")
                    Accessible.name: text + " " + row.modelData.label
                    enabled: row.binding !== ShortcutKeys.defaults[row.command]
                    onClicked: editor.assign(row.command, ShortcutKeys.defaults[row.command])
                }
            }
            Label {
                objectName: "shortcutError_" + row.command
                visible: editor.problem === row.command
                text: visible ? editor.message : ""
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.colors.error
            }
        }
    }
}
