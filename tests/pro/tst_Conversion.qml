import QtQuick
import QtTest
import Kadrio

TestCase {
    name: "Conversion"
    when: windowShown

    function test_exportFoldersFollowPreferences() {
        const component = Qt.createComponent("Kadrio", entryPoint)
        compare(component.status, Component.Ready, component.errorString())
        const window = createTemporaryObject(component, null)
        const prefs = findChild(window, "preferences")
        const job = findChild(window, "converter")
        prefs.open()
        tryCompare(prefs, "opened", true)
        waitForRendering(window.contentItem)
        mouseClick(findChild(prefs.contentItem, "preferencesSection3"))
        compare(prefs.section, 3)
        const folder = window.playback.library.localPath(Qt.resolvedUrl("../fixtures"))
        prefs.change("defaultPath", folder)
        prefs.change("defaultMode", "custom")
        compare(prefs.effectiveFolder("clip"), folder)
        prefs.change("videoMode", "source")
        compare(prefs.effectiveFolder("clip"), "")
        compare(job.folders.gif, "")
        mouseClick(findChild(prefs.contentItem, "preferencesSection4"))
        compare(prefs.section, 4)
        compare(findChild(window, "defaultClipDuration").value, 5)
        prefs.change("clipSeconds", 3)
        mouseClick(findChild(window, "applyPreferences"))
        compare(window.playback.library.options.clipSeconds, 3)
        compare(job.folders.gif, folder)
        compare(job.folders.clip, "")
        compare(job.folders.audio, folder)
        prefs.resetSection()
        compare(prefs.draft.clipSeconds, 5)
        prefs.close()
        window.close()
    }

    function test_clipFromBookmarkKeepsPlaybackPosition() {
        const component = Qt.createComponent("Kadrio", entryPoint)
        compare(component.status, Component.Ready, component.errorString())
        const window = createTemporaryObject(component, null)
        const player = window.playback
        player.openFiles([Qt.resolvedUrl("../fixtures/long-seek.mp4")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        player.seek(4000)
        tryCompare(player, "seeking", false)
        verify(player.addBookmark("Scene"))
        player.seek(12000)
        tryCompare(player, "seeking", false)
        const original = player.positionMs
        keyClick(Qt.Key_B, Qt.ControlModifier | Qt.ShiftModifier)
        const list = findChild(window, "bookmarkList")
        tryCompare(list, "visible", true)
        tryVerify(() => !!list.itemAtIndex(0))
        const clip = findChild(list.itemAtIndex(0), "clipBookmark")
        tryCompare(clip, "visible", true)
        waitForRendering(clip)
        mouseClick(clip)
        const editor = findChild(window, "memeDialog")
        tryCompare(editor, "opened", true)
        compare(editor.startMs, 4000)
        compare(editor.endMs, 9000)
        editor.close()
        tryCompare(editor, "visible", false)
        verify(player.paused)
        compare(player.positionMs, original)
        player.seek(player.durationMs - 500)
        tryCompare(player, "seeking", false)
        mouseClick(findChild(window, "playerSurface"), 120, 120, Qt.RightButton)
        const menu = findChild(window, "videoMenu")
        tryCompare(menu, "opened", true)
        player.seek(original)
        tryCompare(player, "seeking", false)
        findChild(menu, "contextClip").click()
        tryCompare(editor, "opened", true)
        compare(editor.endMs, editor.lengthMs)
        compare(editor.span, 1000)
        editor.close()
        window.close()
    }

    function test_trimRangeOnLongTimeline() {
        const component = Qt.createComponent("Kadrio", entryPoint)
        compare(component.status, Component.Ready, component.errorString())
        const window = createTemporaryObject(component, null)
        const editor = findChild(window, "memeDialog")
        const range = findChild(editor, "clipRange")
        // Reopen a saved selection without needing a feature-length fixture.
        const clip = Object.assign({}, editor.settings, {start: 4374946, end: 4379946})
        editor.begin({clipSource: {durationMs: 6000000, tracks: [], clip: clip},
                      profile: WebmConverter.MemeGif, audioIndex: -1})
        tryCompare(editor, "opened", true)
        compare(range.to - range.from, 30000)
        compare(range.first.value, clip.start)
        compare(range.second.value, clip.end)
        fuzzyCompare(range.first.visualPosition, 12500 / 30000, 0.0001)
        fuzzyCompare(range.second.visualPosition, 17500 / 30000, 0.0001)
        const left = range.from
        const handle = range.first.handle
        mouseDrag(handle, handle.width / 2, handle.height / 2, -40, 0)
        verify(editor.startMs < clip.start)
        compare(editor.endMs, clip.end)
        compare(range.from, left)
        compare(range.first.value, editor.startMs)
        const start = editor.startMs
        const endHandle = range.second.handle
        mouseDrag(endHandle, endHandle.width / 2 + 5, endHandle.height / 2, 30, 0)
        verify(editor.endMs > clip.end)
        compare(editor.startMs, start)
        compare(range.second.value, editor.endMs)
        editor.startMs = 5995000
        editor.endMs = 6000000
        tryCompare(range, "to", 6000000)
        compare(range.second.visualPosition, 1)
        compare(range.first.value, 5995000)
        editor.startMs = 0
        editor.endMs = 2000
        tryCompare(range, "from", 0)
        compare(range.first.visualPosition, 0)
        compare(range.second.value, 2000)
        editor.adjust(false, 500)
        compare(editor.span, 1000)
        editor.close()
        window.close()
    }

    Component {
        id: captionPreview
        Window {
            width: 240
            height: 240
            visible: true
            color: "black"
            property alias layerImage: picture
            Image { id: picture; anchors.fill: parent }
        }
    }

    function test_captionWrapKeepsGlyphHeight() {
        const component = Qt.createComponent("Kadrio", entryPoint)
        const window = createTemporaryObject(component, null)
        const job = findChild(window, "converter")
        const preview = createTemporaryObject(captionPreview, null)
        function lines(text, top) {
            preview.layerImage.source = job.captionImage({
                width: 240, height: 240, caption: text, font: "Arial", size: 15,
                color: "white", outline: "black", stroke: 10, top: top, margin: 7
            })
            tryCompare(preview.layerImage, "status", Image.Ready)
            waitForRendering(preview.layerImage, 500)
            const image = grabImage(preview.layerImage)
            const rows = []
            let previous = -2
            for (let y = 0; y < image.height; ++y) {
                for (let x = 0; x < image.width; x += 3) {
                    if (image.red(x, y) < 128) continue
                    if (previous + 1 !== y) rows.push({start: y, height: 0})
                    rows[rows.length - 1].height++
                    previous = y
                    break
                }
            }
            return rows
        }
        const single = lines("HHHH", true)
        compare(single.length, 1)
        const wrapped = lines("HHHH HHHH HHHH", true)
        verify(wrapped.length >= 2)
        for (const row of wrapped)
            verify(Math.abs(row.height - single[0].height) <= 1)
        const bottom = lines("HHHHHHHHHHHH", false)
        verify(bottom.length >= 2)
        verify(bottom[0].start > wrapped[0].start)
        preview.close()
        window.close()
    }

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
        const range = findChild(editor, "clipRange")
        compare(range.first.value, editor.startMs)
        compare(range.second.value, editor.endMs)
        verify(range.first.visualPosition < range.second.visualPosition)
        const shape = findChild(editor, "clipShape")
        shape.currentIndex = 2
        shape.activated(2)
        editor.move(0, 0)
        editor.adjust(false, 2000)
        compare(editor.span, 2000)
        compare(editor.outW, editor.outH)
        const caption = findChild(editor, "clipCaption")
        caption.text = "W".repeat(180)
        compare(editor.captionLayer, "")
        verify(editor.reason.length > 0)
        caption.text = "Hello from the other side!"
        tryVerify(() => editor.captionLayer.length > 0)
        compare(editor.settings.size, 12)
        const job = findChild(window, "converter")
        editor.submit(testOutput.toString().replace("result.webm", "caption.gif"))
        tryCompare(job, "busy", false, 15000)
        compare(job.state, WebmConverter.Finished, job.message)
        player.openFiles([job.destination])
        tryVerify(() => player.loaded && player.fileDetails.name === "caption.gif")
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
