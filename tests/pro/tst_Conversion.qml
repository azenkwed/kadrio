import QtQuick
import QtTest
import Kadrio

TestCase {
    name: "Conversion"
    when: windowShown

    function test_memeClip() {
        const component = Qt.createComponent("Kadrio", entryPoint)
        compare(component.status, Component.Ready, component.errorString())
        const window = createTemporaryObject(component, null)
        const player = window.playback
        player.muted = true
        player.openFiles([Qt.resolvedUrl("../fixtures/angles.mp4")])
        tryCompare(player, "loaded", true)
        if (player.playing) player.togglePlayback()
        findChild(window, "memeAction").trigger()
        const editor = findChild(window, "memeDialog")
        tryCompare(editor, "opened", true)
        tryVerify(() => editor.outW > 0, 5000, editor.reason)
        const shape = findChild(editor, "clipShape")
        shape.currentIndex = 2
        shape.activated(2)
        editor.move(0, 0)
        editor.adjust(false, 2000)
        compare(editor.span, 2000)
        compare(editor.outW, editor.outH)
        findChild(editor, "clipCaption").text = "Hi!"
        const job = findChild(window, "converter")
        editor.submit(testOutput.toString().replace("result.webm", "caption.gif"))
        tryCompare(job, "busy", false, 15000)
        compare(job.state, WebmConverter.Finished, job.message)
        player.openFiles([job.destination])
        tryCompare(player, "loaded", true)
        compare(player.fileDetails.tracks[0].dimensions, "54x54")
        window.close()
    }

    function test_convertWhileChangingPlaylistItem() {
        const component = Qt.createComponent("Kadrio", entryPoint)
        compare(component.status, Component.Ready, component.errorString())
        const window = createTemporaryObject(component, null)
        verify(window)
        window.requestActivate()
        tryCompare(window, "active", true)
        const player = window.playback
        const action = window.extraMediaActions[0]
        const job = findChild(window, "converter")
        const panel = findChild(window, "convertDialog")
        verify(!action.enabled)
        player.muted = true
        player.openFiles([Qt.resolvedUrl("../fixtures/tracks.mp4")])
        tryCompare(player, "loaded", true)
        player.stop()
        player.selectAudio(2)
        action.trigger()
        tryCompare(panel, "opened", true)
        verify(panel.profileOptions.some(p => p.value === WebmConverter.MP4))
        verify(panel.profileOptions.some(p => p.value === WebmConverter.MkvCopy))
        verify(panel.profileOptions.some(p => p.value === WebmConverter.Mp3Audio))
        panel.prepare(WebmConverter.MP4)
        compare(job.profile, WebmConverter.MP4)
        verify(panel.output.toString().endsWith(".mp4"))
        panel.prepare(WebmConverter.WebM)
        const audio = findChild(panel, "convertAudio")
        compare(audio.currentValue, 2)
        compare(panel.omitted.length, 1)
        compare(panel.omitted[0].index, 1)
        panel.output = testOutput
        waitForRendering(window.contentItem)
        mouseClick(findChild(panel, "startConversion"))
        verify(job.busy)
        panel.close()
        player.playDemo()
        compare(job.source.name, "tracks.mp4")
        tryCompare(job, "busy", false, 15000)
        compare(job.state, WebmConverter.Finished, job.message)
        compare(player.currentIndex, 1)
        verify(player.playing)
        action.trigger()
        tryCompare(panel, "opened", true)
        waitForRendering(window.contentItem)
        mouseClick(findChild(panel, "playResult"))
        tryCompare(player, "loaded", true)
        compare(player.currentIndex, 2)
        compare(player.fileDetails.name, "result.webm")
        compare(player.audioTracks.length, 1)
        verify(player.audioTracks[0].label.includes("DEU"))
        window.close()
    }
}
