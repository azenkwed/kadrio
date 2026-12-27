import QtCore
import QtQuick
import QtQuick.Dialogs

FileDialog {
    id: picker
    required property PlayerController player
    property url suggestion
    property int request: 0
    property var reserved: []
    property string filename
    fileMode: FileDialog.SaveFile

    function choose(file, fallbackName = "") {
        suggestion = file
        const library = player.library
        filename = library.localPath(file).split(/[\\/]/).pop() || fallbackName
        const directory = library.sourceFolder(library.localPath(file))
        const serial = ++request
        if (!directory) {
            chooseElsewhere()
            return
        }
        library.checkLocation(library.fileUrl(directory), (ok, name) => {
            if (serial !== request) return
            if (ok) {
                currentFolder = library.fileUrl(directory)
                selectedFile = library.fileUrl(directory, name)
                open()
            } else {
                unavailable.text = qsTr("This folder is unavailable or read-only:\n%1").arg(directory)
                unavailable.open()
            }
        }, filename, reserved)
    }

    function chooseElsewhere() {
        const library = player.library
        currentFolder = StandardPaths.writableLocation(StandardPaths.HomeLocation)
        selectedFile = library.fileUrl(library.localPath(currentFolder), filename)
        open()
    }

    property MessageDialog unavailable: MessageDialog {
        title: qsTr("Save location unavailable")
        informativeText: qsTr("Retry the folder or choose Ignore to browse elsewhere.")
        buttons: MessageDialog.Retry | MessageDialog.Ignore | MessageDialog.Cancel
        onButtonClicked: (button, role) => {
            if (button === MessageDialog.Retry) picker.choose(picker.suggestion)
            if (button === MessageDialog.Ignore) picker.chooseElsewhere()
        }
    }
}
