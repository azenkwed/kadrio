import QtQuick
import QtTest
import Kadrio

TestCase {
    name: "Player"
    when: windowShown

    function launch() {
        const component = Qt.createComponent("Kadrio", entryPoint)
        compare(component.status, Component.Ready, component.errorString())
        const window = createTemporaryObject(component, null)
        verify(window)
        tryCompare(window, "visible", true)
        window.requestActivate()
        tryCompare(window, "active", true)
        return window
    }

    function test_editionAndLocalFiles() {
        const window = launch()
        compare(window.extraMediaActions.length, entryPoint === "Pro" ? 1 : 0)
        compare(findChild(window, "mediaMenu").count, entryPoint === "Pro" ? 3 : 2)
        const player = findChild(window, "player")
        mouseClick(findChild(window, "muteButton"))
        verify(player.muted)
        player.openFiles([Qt.resolvedUrl("../fixtures/av.mp4")])
        tryCompare(player, "opening", false)
        if (player.audioUnavailable)
            player.playSilently()
        compare(player.playlist[0], "av.mp4")
        verify(player.hasVideo)
        const video = findChild(window, "softwareVideo")
        verify(video.visible)
        compare(player.durationMs, 1280)
        verify(player.playing)
        tryVerify(() => player.positionMs > 0)
        keyClick(Qt.Key_Space)
        verify(!player.playing)
        player.seek(535)
        // Check a red bar in the decoded test pattern, including when
        // Qt Quick has no GPU and VideoOutput cannot render textures.
        tryVerify(() => {
            const image = grabImage(video)
            const x = Math.floor(image.width * 0.13)
            const y = Math.floor(image.height * 0.75)
            return image.red(x, y) > 160 && image.green(x, y) < 70
        })
        compare(player.positionMs, 535)
        const volume = findChild(window, "volume")
        mouseClick(volume, volume.width * 0.3, volume.height / 2)
        verify(!player.muted)
        verify(player.volume < 0.4)
        player.openFiles(["https://example.org/remote.mp4"])
        verify(player.error.length > 0)
        compare(player.playlist.length, 1)
        window.close()
    }

    function test_audioTrackMenu() {
        const window = launch()
        const player = findChild(window, "player")
        player.muted = true
        player.openFiles([Qt.resolvedUrl("../fixtures/tracks.mp4")])
        tryCompare(player, "opening", false)
        if (player.audioUnavailable)
            player.playSilently()
        player.togglePlayback()
        const menu = findChild(window, "audioTracksMenu")
        tryCompare(menu, "count", 2)
        verify(menu.itemAt(0).checked)
        verify(menu.itemAt(1).text.includes("DEU"))
        menu.itemAt(1).click()
        tryCompare(player, "audioIndex", 2)
        verify(menu.itemAt(1).checked)
        verify(!menu.itemAt(0).checked)
        verify(player.paused)
        window.close()
    }

    function test_transportAndPlaylist() {
        const window = launch()
        const player = findChild(window, "player")
        const timeline = findChild(window, "timeline")
        verify(!timeline.enabled)
        mouseClick(findChild(window, "demoButton"))
        verify(player.playing)
        verify(timeline.enabled)
        mouseClick(findChild(window, "playButton"))
        verify(!player.playing)
        mousePress(timeline, 8, timeline.height / 2)
        mouseMove(timeline, timeline.width * 0.6, timeline.height / 2)
        verify(player.positionMs < 5000)
        mouseRelease(timeline, timeline.width * 0.6, timeline.height / 2)
        verify(Math.abs(player.positionMs - 54000) < 1500)
        verify(!player.playing)
        const pausedPosition = player.positionMs
        keyClick(Qt.Key_Right)
        compare(player.positionMs, pausedPosition + 5000)
        keyClick(Qt.Key_Space)
        verify(player.playing)

        // Playback updates must leave the drag preview alone until release.
        mousePress(timeline, timeline.width * timeline.position, timeline.height / 2)
        mouseMove(timeline, timeline.width * 0.3, timeline.height / 2)
        tryVerify(() => player.positionMs > pausedPosition + 5000)
        verify(Math.abs(timeline.position - 0.3) < 0.02)
        mouseRelease(timeline, timeline.width * 0.3, timeline.height / 2)
        verify(Math.abs(player.positionMs - 27000) < 1500)
        verify(player.playing)
        mouseClick(findChild(window, "playlistButton"))
        const list = findChild(window, "playlist")
        verify(list.visible)
        compare(list.count, 1)
        window.close()
    }
}
