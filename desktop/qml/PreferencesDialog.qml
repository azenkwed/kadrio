pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs as Dialogs

Dialog {
    scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
    id: prefs
    required property PlayerController player
    required property var exportRows
    required property Component clipPage
    signal audioRequested()
    signal pictureRequested()
    signal subtitlesRequested()
    readonly property var library: player.library
    readonly property var sections: [qsTr("General"), qsTr("Appearance"), qsTr("Playback"),
                                     qsTr("Save locations")].concat(clipPage ? [qsTr("Meme clips")] : [], [qsTr("Shortcuts")])
    readonly property int shortcutSection: sections.length - 1
    property int section: 0
    property var draft: ({})
    property bool closeAfterApply: false
    property bool clearing: false
    property string folderKey
    property string folderError
    property real preferredWidth: 820
    property real preferredHeight: 575
    title: qsTr("Preferences")
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(preferredWidth, parent.width - 24)
    height: Math.min(preferredHeight, parent.height - 24)
    modal: true
    focus: true
    padding: 14
    onAboutToShow: {
        draft = Object.assign({}, library.options, { resume: library.resumeEnabled,
            recent: library.recentEnabled, hardware: player.hardwareDecoding })
        section = draft.section >= 0 && draft.section < sections.length ? draft.section : 0
        folderError = ""
    }
    onClosed: {
        Theme.selected = library.options.theme || "kadrio-dark"
        Theme.scalePercent = library.options.interfaceScale ?? 100
        library.options = Object.assign({}, library.options, {section: section})
    }
    function change(key, value) {
        const copy = Object.assign({}, draft)
        copy[key] = value
        draft = copy
    }
    function resetFolder(key) {
        change(key + "Mode", "")
        change(key + "Path", "")
    }
    function resetSection() {
        if (section === shortcutSection) {
            change("shortcuts", {})
            shortcutEditor.item?.cancelCapture()
            return
        }
        switch (section) {
        case 0: change("recent", true); change("resume", true); break
        case 1:
            change("language", "system")
            change("theme", Theme.themes[0].id)
            Theme.selected = draft.theme
            change("interfaceScale", 100)
            Theme.scalePercent = 100
            break
        case 2:
            change("hardware", true)
            change("autoEpisodes", false)
            change("wheelSeek", false)
            change("audioLanguage", "")
            change("subtitleLanguage", "")
            break
        case 3:
            resetFolder("screenshot")
            for (const row of exportRows) resetFolder(row.key)
            folderError = ""
            break
        case 4: clipLoader.item.resetDefaults(); break
        }
    }
    component TrackLanguagePicker: ComboBox {
        required property string option
        required property string fallback
        objectName: option + "Picker"
        Layout.fillWidth: true
        textRole: "name"
        valueRole: "code"
        model: prefs.visible && prefs.section === 2
               ? [{name: fallback, code: ""}].concat(Array.from(prefs.library.trackLanguages)) : []
        currentIndex: Math.max(0, model.findIndex(item => item.code === prefs.draft[option]))
        onActivated: prefs.change(option, currentValue)
    }

    function requestApply(done) {
        closeAfterApply = done
        clearing = false
        if ((library.resumeEnabled && !draft.resume) || (library.recentEnabled && !draft.recent))
            confirmHistory.open()
        else commitDraft()
    }
    function commitDraft() {
        if (library.resumeEnabled !== draft.resume) library.resumeEnabled = draft.resume
        if (library.recentEnabled !== draft.recent) library.recentEnabled = draft.recent
        player.hardwareDecoding = draft.hardware
        const options = Object.assign({}, draft, { section: section })
        delete options.resume
        delete options.recent
        delete options.hardware
        library.options = options
        if (closeAfterApply) close()
    }
    function effectiveFolder(key) {
        if (key === "screenshot" && !draft.screenshotMode) return library.picturesFolder
        if (draft[key + "Mode"] === "custom") return draft[key + "Path"]
        if (draft[key + "Mode"] === "source" || key === "screenshot") return ""
        const row = exportRows.find(r => r.key === key)
        return row?.inherits ? effectiveFolder(row.inherits) : ""
    }

    Dialogs.FolderDialog {
        id: folderPicker
        title: qsTr("Choose a save folder")
        onAccepted: {
            prefs.change(prefs.folderKey + "Path", prefs.library.localPath(selectedFolder))
            prefs.change(prefs.folderKey + "Mode", "custom")
            prefs.folderError = ""
        }
    }
    Dialog {
        scale: Theme.fitScale(Overlay.overlay, width + 16, height + 16)
        id: confirmHistory
        objectName: "confirmHistory"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        focus: true
        width: 400
        title: qsTr("Delete history?")
        standardButtons: Dialog.Yes | Dialog.No
        contentItem: Label {
            wrapMode: Text.Wrap
            text: prefs.clearing ? qsTr("Delete all recent files and resume positions from history?")
                                 : qsTr("Turning off history or resume deletes the corresponding records. Apply these settings?")
        }
        onAccepted: {
            if (prefs.clearing) prefs.library.clearHistory()
            else prefs.commitDraft()
        }
    }

    contentItem: RowLayout {
        spacing: 16
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: 162
            spacing: 4
            Repeater {
                model: prefs.sections
                delegate: Button {
                    required property int index
                    required property string modelData
                    objectName: "preferencesSection" + index
                    Layout.fillWidth: true
                    text: modelData
                    highlighted: prefs.section === index
                    onClicked: prefs.section = index
                }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Theme.colors.midlight }
        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            Connections {
                target: prefs
                function onSectionChanged() { scroll.contentItem.contentY = 0 }
            }
            ColumnLayout {
                width: scroll.availableWidth - 14
                spacing: 10
                Label { text: prefs.sections[prefs.section]; font.pixelSize: 20; font.bold: true }
                ColumnLayout {
                    visible: prefs.section === 0
                    CheckBox {
                        objectName: "resumeEnabled"
                        text: qsTr("Resume unfinished files")
                        checked: prefs.draft.resume ?? true
                        onToggled: prefs.change("resume", checked)
                    }
                    CheckBox {
                        objectName: "recentEnabled"
                        text: qsTr("Remember the last 10 files")
                        checked: prefs.draft.recent ?? true
                        onToggled: prefs.change("recent", checked)
                    }
                    Button {
                        objectName: "clearHistory"
                        text: qsTr("Clear recent files and resume positions")
                        onClicked: { prefs.clearing = true; confirmHistory.open() }
                    }
                }
                ColumnLayout {
                    visible: prefs.section === 1
                    spacing: 10
                    Label { text: qsTr("Language") }
                    ComboBox {
                        objectName: "languagePicker"
                        Accessible.name: qsTr("Language")
                        Layout.fillWidth: true
                        id: languagePicker
                        model: prefs.library.languages
                        function label(code) {
                            return code === "system" ? qsTr("System default") : prefs.library.languageName(code)
                        }
                        displayText: label(currentText)
                        delegate: ItemDelegate {
                            required property string modelData
                            required property int index
                            width: languagePicker.width
                            text: languagePicker.label(modelData)
                            highlighted: languagePicker.highlightedIndex === index
                        }
                        currentIndex: Math.max(0, model.indexOf(prefs.draft.language))
                        onActivated: index => prefs.change("language", model[index])
                    }
                    Label { text: qsTr("Theme") }
                    ComboBox {
                        objectName: "themePicker"
                        Accessible.name: qsTr("Theme")
                        Layout.fillWidth: true
                        model: Theme.themes
                        textRole: "name"
                        valueRole: "id"
                        currentIndex: Math.max(0, model.findIndex(t => t.id === prefs.draft.theme))
                        onActivated: index => {
                            prefs.change("theme", model[index].id)
                            Theme.selected = model[index].id
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("Interface scale"); Layout.fillWidth: true; wrapMode: Text.Wrap }
                        SpinBox {
                            objectName: "interfaceScale"
                            Accessible.name: qsTr("Interface scale")
                            from: 75
                            to: 200
                            stepSize: 5
                            value: prefs.draft.interfaceScale ?? 100
                            textFromValue: value => value + "%"
                            onValueModified: {
                                prefs.change("interfaceScale", value)
                                Theme.scalePercent = value
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        visible: Theme.scalePercent > Math.round(prefs.ApplicationWindow.window?.interfaceScale * 100)
                        text: qsTr("Enlarge the window to use the full scale.")
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 80
                        radius: 6
                        color: Theme.colors.base
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 16
                            Label { text: "▶"; color: Theme.colors.accent; font.pixelSize: 21 }
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 5
                                color: Theme.colors.midlight
                                Rectangle { width: parent.width * 0.4; height: parent.height; color: Theme.colors.accent }
                            }
                            Label { text: "02:00 / 05:00" }
                        }
                    }
                }
                ColumnLayout {
                    visible: prefs.section === 2
                    Layout.fillWidth: true
                    GridLayout {
                        columns: 2
                        Layout.fillWidth: true
                        Label { text: qsTr("Preferred audio language") }
                        TrackLanguagePicker {
                            option: "audioLanguage"
                            fallback: qsTr("File default")
                            Accessible.name: qsTr("Preferred audio language")
                        }
                        Label { text: qsTr("Preferred subtitle language") }
                        TrackLanguagePicker {
                            option: "subtitleLanguage"
                            fallback: qsTr("Automatic")
                            Accessible.name: qsTr("Preferred subtitle language")
                        }
                    }
                    Label { text: qsTr("Language choices apply when you open a file.") }
                    CheckBox {
                        objectName: "wheelSeek"
                        text: qsTr("Use mouse wheel to seek by 5 seconds")
                        checked: prefs.draft.wheelSeek ?? false
                        onToggled: prefs.change("wheelSeek", checked)
                    }
                    CheckBox {
                        objectName: "autoEpisodes"
                        text: qsTr("Queue following episodes from the same folder")
                        checked: prefs.draft.autoEpisodes ?? false
                        onToggled: prefs.change("autoEpisodes", checked)
                    }
                    CheckBox {
                        objectName: "hardwareDecoding"
                        text: qsTr("Use hardware decoding for HD video")
                        checked: prefs.draft.hardware ?? true
                        onToggled: prefs.change("hardware", checked)
                    }
                    Label {
                        visible: prefs.player.hasVideo && prefs.player.videoDecoder.length > 0
                        text: qsTr("Current decoder: %1").arg(prefs.player.videoDecoder)
                    }
                    Button { text: qsTr("Audio output and sync…"); onClicked: prefs.audioRequested() }
                    Button { text: qsTr("Picture controls…"); onClicked: prefs.pictureRequested() }
                    Button { text: qsTr("Subtitles…"); onClicked: prefs.subtitlesRequested() }
                }
                ColumnLayout {
                    visible: prefs.section === 3
                    Layout.fillWidth: true
                    spacing: 12
                    Repeater {
                        model: prefs.exportRows.concat([{key: "screenshot", title: qsTr("Screenshots")}])
                        delegate: ColumnLayout {
                            id: row
                            required property var modelData
                            readonly property string key: modelData.key
                            readonly property string path: prefs.effectiveFolder(key) || ""
                            readonly property string mode: prefs.draft[key + "Mode"] || ""
                            readonly property string initial: key === "screenshot" ? qsTr("Pictures")
                                : modelData.inherits === "video" ? qsTr("Video folder")
                                : modelData.inherits ? qsTr("Default export folder") : qsTr("Beside source")
                            Layout.fillWidth: true
                            Label { text: row.modelData.title; font.bold: true }
                            RowLayout {
                                Layout.fillWidth: true
                                ComboBox {
                                    id: modePicker
                                    objectName: row.key + "FolderMode"
                                    Accessible.name: row.modelData.title
                                    Layout.fillWidth: true
                                    model: [row.initial].concat(row.key === "default" ? [] : [qsTr("Beside source")],
                                                              [qsTr("Choose folder…")])
                                    currentIndex: row.mode === "custom" ? count - 1 : row.mode === "source" ? 1 : 0
                                    onActivated: index => {
                                        if (index === count - 1) {
                                            prefs.folderKey = row.key
                                            folderPicker.open()
                                        } else prefs.change(row.key + "Mode", index === 1 ? "source" : "")
                                        currentIndex = Qt.binding(() => row.mode === "custom" ? count - 1 : row.mode === "source" ? 1 : 0)
                                    }
                                }
                                Button {
                                    text: qsTr("Browse…")
                                    Accessible.name: qsTr("Choose folder for %1").arg(row.modelData.title)
                                    onClicked: { prefs.folderKey = row.key; folderPicker.open() }
                                }
                                Button {
                                    text: qsTr("Open folder")
                                    enabled: !!row.path || !!prefs.library.sourceFolder(prefs.player.fileDetails.path || "")
                                    onClicked: {
                                        const folder = row.path || prefs.library.sourceFolder(prefs.player.fileDetails.path)
                                        const url = prefs.library.fileUrl(folder)
                                        prefs.library.checkLocation(url, ok => {
                                            if (ok) Qt.openUrlExternally(url)
                                            prefs.folderError = ok ? "" : qsTr("Folder unavailable or read-only: %1").arg(folder)
                                        })
                                    }
                                }
                                Button { text: qsTr("Reset"); onClicked: prefs.resetFolder(row.key) }
                            }
                            Label {
                                Layout.fillWidth: true
                                activeFocusOnTab: true
                                textFormat: Text.PlainText
                                text: row.path || qsTr("Beside source")
                                elide: Text.ElideMiddle
                                color: Theme.colors.muted
                                ToolTip.visible: activeFocus || hover.hovered
                                ToolTip.text: text
                                HoverHandler { id: hover }
                            }
                        }
                    }
                    Label {
                        visible: !!prefs.folderError
                        text: prefs.folderError
                        color: Theme.colors.error
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                }
                Loader {
                    id: shortcutEditor
                    Layout.fillWidth: true
                    visible: prefs.section === prefs.shortcutSection
                    active: visible && prefs.visible
                    sourceComponent: ShortcutEditor {
                        overrides: prefs.draft.shortcuts ?? ({})
                        onEdited: values => prefs.change("shortcuts", values)
                        onReveal: row => {
                            const view = scroll.contentItem
                            const y = row.mapToItem(view.contentItem, 0, 0).y
                            if (y < view.contentY)
                                view.contentY = y
                            else if (y + row.height > view.contentY + view.height)
                                view.contentY = y + row.height - view.height
                        }
                    }
                }
                Loader {
                    id: clipLoader
                    Layout.fillWidth: true
                    visible: !!prefs.clipPage && prefs.section === 4
                    sourceComponent: prefs.clipPage
                    onLoaded: item.dialog = prefs
                }
            }
        }
    }
    footer: RowLayout {
        Button {
            Layout.leftMargin: 12
            Layout.bottomMargin: 10
            text: qsTr("Restore section defaults")
            onClicked: prefs.resetSection()
        }
        Item { Layout.fillWidth: true }
        Button { text: qsTr("Cancel"); onClicked: prefs.close() }
        Button { objectName: "applyPreferences"; text: qsTr("Apply"); onClicked: prefs.requestApply(false) }
        Button { Layout.rightMargin: 14; text: qsTr("OK"); highlighted: true; onClicked: prefs.requestApply(true) }
        Item {
            implicitWidth: 16
            implicitHeight: 16
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.SizeFDiagCursor
                property point origin
                property size initial
                onPressed: mouse => {
                    origin = mapToGlobal(mouse.x, mouse.y)
                    initial = Qt.size(prefs.width, prefs.height)
                }
                onPositionChanged: mouse => {
                    if (!pressed) return
                    const p = mapToGlobal(mouse.x, mouse.y)
                    prefs.preferredWidth = Math.max(690, initial.width + 2 * (p.x - origin.x) / prefs.scale)
                    prefs.preferredHeight = Math.max(390, initial.height + 2 * (p.y - origin.y) / prefs.scale)
                }
            }
        }
    }
}
