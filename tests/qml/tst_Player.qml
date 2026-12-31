import QtQuick
import QtQuick.Shapes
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

    function verifyMenuIcons(menu) {
        for (let i = 0; i < menu.count; ++i) {
            const item = menu.itemAt(i)
            if (!item || !item.text)
                continue
            verify(item instanceof CommandItem, item.text)
            verify(item.glyph.length > 0, item.text)
            const icon = item.contentItem.children[0]
            compare(icon.preferredRendererType, Shape.CurveRenderer)
            compare(icon.scale, 1)
            if (item.subMenu)
                verifyMenuIcons(item.subMenu)
        }
    }

    function test_shortcutsCaptureConflictApplyAndReset() {
        const window = launch()
        const player = window.playback
        player.library.options = {language: "en"}
        const prefs = findChild(window, "preferences")
        prefs.open()
        tryCompare(prefs, "opened", true)
        prefs.section = prefs.shortcutSection
        const play = findChild(prefs.contentItem, "shortcut_play")
        const stop = findChild(prefs.contentItem, "shortcut_stop")
        const error = findChild(prefs.contentItem, "shortcutError_play")
        verify(play && stop && error)
        compare(Object.keys(window.bindings).length, 34)
        waitForRendering(play)
        mouseClick(play)
        verify(play.highlighted, play.text)
        keyClick(Qt.Key_M)
        verify(error.visible && error.text.includes("Mute"), error.text + " / " + play.text)
        verify(!player.muted)
        keyClick(Qt.Key_Escape)
        verify(prefs.visible && !error.visible)
        mouseClick(play)
        keyClick(Qt.Key_K, Qt.ControlModifier)
        compare(prefs.draft.shortcuts.play, "Ctrl+K")
        compare(window.bindings.play, "Space")
        mouseClick(stop)
        keyClick(Qt.Key_Space)
        compare(prefs.draft.shortcuts.stop, "Space")
        findChild(window, "applyPreferences").click()
        compare(window.bindings.play, "Ctrl+K")
        prefs.close()
        tryCompare(prefs, "visible", false)
        keyClick(Qt.Key_K, Qt.ControlModifier)
        tryCompare(player, "playing", true)
        keyClick(Qt.Key_Space)
        tryCompare(player, "playing", false)
        prefs.open()
        tryCompare(prefs, "opened", true)
        const stopAgain = findChild(prefs.contentItem, "shortcut_stop")
        waitForRendering(stopAgain)
        mouseClick(stopAgain)
        keyClick(Qt.Key_Backspace)
        compare(prefs.draft.shortcuts.stop ?? "", "")
        mouseClick(findChild(prefs.contentItem, "resetShortcut_play"))
        compare(findChild(prefs.contentItem, "shortcut_play").text, ShortcutKeys.display("Space"))
        prefs.close()
        tryCompare(prefs, "visible", false)
        compare(window.bindings.play, "Ctrl+K")
        prefs.open()
        tryCompare(prefs, "opened", true)
        prefs.resetSection()
        findChild(window, "applyPreferences").click()
        compare(window.bindings.play, "Space")
        compare(window.bindings.stop, "")
        waitForRendering(prefs.contentItem)
        const last = findChild(prefs.contentItem, "shortcut_preferences")
        last.forceActiveFocus()
        tryVerify(() => last.mapToItem(prefs.contentItem, 0, last.height).y <= prefs.contentItem.height + 1)
        keyClick(Qt.Key_Space)
        verify(last.highlighted)
        keyClick(Qt.Key_Up, Qt.AltModifier)
        verify(findChild(prefs.contentItem, "shortcutError_preferences").visible)
        keyClick(Qt.Key_Escape)
        prefs.close()
    }

    function test_interfaceScalePreviewsFitsAndRestores() {
        const window = launch()
        const player = window.playback
        const prefs = findChild(window, "preferences")
        const spin = findChild(window, "interfaceScale")
        const workspace = findChild(window, "playerWorkspace")
        player.library.options = {theme: "kadrio-dark", language: "en"}
        player.playDemo()
        prefs.open()
        tryCompare(prefs, "opened", true)
        prefs.section = 1
        compare(spin.value, 100)
        const barHeight = window.menuBar.height
        spin.forceActiveFocus()
        for (let i = 0; i < 6; ++i)
            keyClick(Qt.Key_Down)
        compare(spin.value, 75)
        compare(workspace.scale, 0.75)
        verify(window.menuBar.height < barHeight)
        compare(prefs.scale, 0.75)
        keyClick(Qt.Key_Escape)
        tryCompare(prefs, "visible", false)
        tryCompare(workspace, "scale", 1)

        prefs.open()
        tryCompare(prefs, "opened", true)
        spin.forceActiveFocus()
        for (let i = 0; i < 21; ++i)
            keyClick(Qt.Key_Up)
        compare(spin.value, 200)
        findChild(window, "applyPreferences").click()
        compare(player.library.options.interfaceScale, 200)
        window.width = window.minimumWidth
        window.height = window.minimumHeight
        tryCompare(workspace, "scale", 1)
        verify(prefs.width * prefs.scale <= window.width)
        verify(prefs.height * prefs.scale <= window.height)
        window.width = 1440
        window.height = 900
        tryCompare(workspace, "scale", 2)
        fuzzyCompare(workspace.width * workspace.scale, window.contentItem.width, 1)
        prefs.resetSection()
        compare(spin.value, 100)
        compare(workspace.scale, 1)
        prefs.close()
        tryCompare(prefs, "visible", false)
        tryCompare(workspace, "scale", 2)
        verify(player.playing)
        player.library.options = {theme: "kadrio-dark", language: "system"}
    }

    function test_themePreviewCancelApplyAndSystemChanges() {
        const window = launch()
        const player = window.playback
        const prefs = findChild(window, "preferences")
        const picker = findChild(window, "themePicker")
        const panel = findChild(window, "sidePanel")
        player.library.options = {theme: "kadrio-dark", language: "en"}
        player.playDemo()
        prefs.open()
        tryCompare(prefs, "opened", true)
        prefs.section = 1
        compare(picker.count, 6)
        compare(picker.currentText, "Kadrio Dark")
        const dark = Qt.color(Theme.darkPalette.background)
        compare(window.color, dark)
        for (const [id, name, background, accent] of [
            ["midnight-black", "Midnight Black", "#000000", "#ffae77"],
            ["ocean-blue", "Ocean Blue", "#06182c", "#65f0ed"],
            ["high-contrast", "High Contrast", "#000000", "#ffff00"]
        ]) {
            const index = picker.indexOfValue(id)
            verify(index >= 0)
            picker.activated(index)
            compare(picker.currentText, name)
            compare(window.color, Qt.color(background))
            compare(window.palette.link, Qt.color(accent))
            verify(window.palette.brightText.r < 0.2 && window.palette.dark.r > 0.7)
            compare(player.library.options.theme, "kadrio-dark")
        }
        compare(window.palette.text, Qt.color("#ffffff"))
        compare(panel.color, Qt.color("#000000"))
        picker.activated(1)
        compare(picker.currentText, "Kadrio Light")
        const light = Qt.color(Theme.lightPalette.background)
        compare(window.color, light)
        verify(light.r > 0.9 && dark.r < 0.2)
        verify(window.palette.text.r < 0.2 && panel.color.r > 0.9)
        compare(player.library.options.theme, "kadrio-dark")
        keyClick(Qt.Key_Escape)
        tryCompare(prefs, "visible", false)
        tryCompare(window, "color", dark)

        prefs.open()
        tryCompare(prefs, "opened", true)
        picker.activated(1)
        findChild(window, "applyPreferences").click()
        compare(player.library.options.theme, "kadrio-light")
        try {
            Theme.systemScheme = Qt.ColorScheme.Dark
            compare(window.color, light)
            picker.activated(2)
            compare(window.color, dark)
            findChild(window, "applyPreferences").click()
            compare(player.library.options.theme, "system")
            Theme.systemScheme = Qt.ColorScheme.Light
            compare(window.color, light)
            Theme.systemScheme = Qt.ColorScheme.Unknown
            compare(window.color, dark)
            Theme.systemScheme = Qt.ColorScheme.Light
            prefs.resetSection()
            compare(window.color, dark)
            prefs.close()
            tryCompare(prefs, "visible", false)
            tryCompare(window, "color", light)
            verify(player.playing)
        } finally {
            Theme.systemScheme = Qt.binding(() => Qt.styleHints.colorScheme)
            player.library.options = {theme: "kadrio-dark", language: "system"}
        }
    }

    function test_languagePreferencesRetranslateWithoutStoppingPlayback() {
        const window = launch()
        const player = window.playback
        player.playDemo()
        const prefs = findChild(window, "preferences")
        prefs.open()
        tryCompare(prefs, "opened", true)
        prefs.section = 1
        const picker = findChild(window, "languagePicker")
        const apply = findChild(window, "applyPreferences")
        const labels = {en: "Language", es: "Idioma", zh_CN: "语言", zh_HK: "語言", ja: "言語",
                        pt: "Idioma", it: "Lingua", ru: "Язык", nl: "Taal", de: "Sprache", fr: "Langue"}
        compare(picker.count, Object.keys(labels).length + 1)
        compare(picker.textAt(0), "system")
        let previous = ""
        for (let i = 1; i < picker.count; ++i) {
            const name = picker.label(picker.textAt(i))
            compare(name[0], name[0].toUpperCase())
            verify(previous < name.toLowerCase())
            previous = name.toLowerCase()
        }
        compare(picker.label("en"), "English (International)")
        compare(picker.label("es"), "Español")
        compare(picker.label("fr"), "Français")
        for (let i = picker.count - 1; i >= 0; --i) {
            picker.activated(i)
            apply.click()
            compare(player.library.options.language, player.library.languages[i])
            if (i > 0) compare(picker.Accessible.name, labels[picker.textAt(i)])
            compare(picker.currentIndex, i)
            compare(picker.displayText, picker.label(picker.textAt(i)))
            verify(player.playing)
        }
        window.close()
    }

    function test_menuCommandsHaveVectorIcons() {
        const window = launch()
        for (let i = 0; i < window.menuBar.count; ++i)
            verifyMenuIcons(window.menuBar.menuAt(i))
        verifyMenuIcons(findChild(window, "playlistFilters"))
        verifyMenuIcons(findChild(window, "playlistSortMenu"))
        window.close()
    }

    function test_playbackMenuAndFrameShortcuts() {
        const window = launch()
        const player = window.playback
        const speeds = findChild(window, "speedMenu")
        const repeat = findChild(window, "repeatMenu")
        compare(speeds.count, 7)
        speeds.itemAt(4).click()
        compare(player.speed, 1.5)
        keyClick(Qt.Key_BracketLeft)
        compare(player.speed, 1.25)
        keyClick(Qt.Key_BracketRight)
        compare(player.speed, 1.5)
        keyClick(Qt.Key_Equal)
        compare(player.speed, 1)
        verify(speeds.itemAt(2).checked)
        repeat.itemAt(1).click()
        compare(player.repeatMode, PlayerController.RepeatOne)
        verify(!repeat.itemAt(0).checked)
        keyClick(Qt.Key_S)
        verify(player.shuffle)
        player.openFiles([Qt.resolvedUrl("../fixtures/rotated-vfr.mp4")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        player.seek(100)
        tryCompare(player, "canStep", true)
        keyClick(Qt.Key_Period)
        tryCompare(player, "canStep", true)
        compare(player.positionMs, 400)
        keyClick(Qt.Key_Comma)
        tryCompare(player, "canStep", true)
        compare(player.positionMs, 100)
        verify(player.paused)
    }

    function test_recentMenuRestartsFinishedFile() {
        const window = launch()
        const player = window.playback
        const menu = findChild(window, "recentMenu")
        player.openFiles([Qt.resolvedUrl("../fixtures/av.mp4")])
        tryCompare(player, "opening", false)
        if (player.audioUnavailable)
            player.playSilently()
        tryCompare(menu, "count", 1)
        verify(menu.itemAt(0).text.endsWith("av.mp4"))
        player.seek(500)
        player.togglePlayback()
        verify(player.paused)
        player.togglePlayback()
        player.seek(player.durationMs)
        verify(player.ended)
        menu.itemAt(0).click()
        tryCompare(player, "opening", false)
        compare(player.currentIndex, 1)
        verify(player.positionMs < 500)
        compare(menu.count, 1)
        player.library.clearHistory()
        tryCompare(menu, "count", 0)
    }

    function test_saveLocationChecksAvoidReservedNames() {
        const window = launch()
        const library = window.playback.library
        const directory = library.sourceFolder(library.localPath(testOutput))
        let name = ""
        library.checkLocation(library.fileUrl(directory), (ok, unused) => {
            if (ok) name = unused
        }, "result.webm", [directory + "/result.webm"])
        tryVerify(() => name.length > 0)
        compare(name, "result-2.webm")
        let unavailable = false
        library.checkLocation(library.fileUrl(directory + "/missing"), ok => unavailable = !ok)
        tryVerify(() => unavailable)
    }

    function test_saveAndAppendPlaylistAndChangePreferences() {
        failOnWarning(/Binding loop detected for property "implicitWidth"/)
        const window = launch()
        const player = window.playback
        player.enqueueFiles([Qt.resolvedUrl("../fixtures/tone.wav")])
        keyClick(Qt.Key_L, Qt.ControlModifier | Qt.ShiftModifier)
        const dialog = findChild(window, "savedLists")
        tryCompare(dialog, "opened", true)
        findChild(window, "listName").text = "My songs"
        mouseClick(findChild(window, "saveList"))
        tryCompare(findChild(window, "savedPicker"), "currentText", "My songs")
        mouseClick(findChild(window, "addList"))
        tryCompare(dialog, "visible", false)
        compare(player.playlist.length, 2)
        keyClick(Qt.Key_Comma, Qt.ControlModifier)
        const prefs = findChild(window, "preferences")
        tryCompare(prefs, "opened", true)
        waitForRendering(window.contentItem)
        if (entryPoint === "Main") compare(prefs.sections.length, 5)
        mouseClick(findChild(prefs.contentItem, "preferencesSection1"))
        compare(findChild(window, "themePicker").currentText, "Kadrio Dark")
        compare(findChild(window, "languagePicker").currentIndex, 0)
        mouseClick(findChild(prefs.contentItem, "preferencesSection3"))
        compare(findChild(prefs.contentItem, "screenshotFolderMode").currentIndex, 0)
        prefs.change("screenshotMode", "source")
        keyClick(Qt.Key_Escape)
        tryCompare(prefs, "visible", false)
        verify(!player.library.options.screenshotMode)
        prefs.open()
        tryCompare(prefs, "opened", true)
        compare(prefs.section, 3)
        mouseClick(findChild(prefs.contentItem, "preferencesSection2"))
        const audio = findChild(window, "audioLanguagePicker")
        const subtitles = findChild(window, "subtitleLanguagePicker")
        compare(audio.currentValue, "")
        compare(subtitles.currentValue, "")
        audio.currentIndex = audio.indexOfValue("de")
        audio.activated(audio.currentIndex)
        subtitles.currentIndex = subtitles.indexOfValue("en")
        subtitles.activated(subtitles.currentIndex)
        verify(!player.library.options.audioLanguage)
        verify(player.hardwareDecoding)
        const episodes = findChild(window, "autoEpisodes")
        verify(!episodes.checked)
        mouseClick(episodes)
        verify(!player.library.options.autoEpisodes)
        mouseClick(findChild(window, "hardwareDecoding"))
        verify(player.hardwareDecoding)
        mouseClick(findChild(prefs.contentItem, "preferencesSection0"))
        mouseClick(findChild(window, "resumeEnabled"))
        mouseClick(findChild(window, "recentEnabled"))
        mouseClick(findChild(window, "applyPreferences"))
        const confirmation = findChild(window, "confirmHistory")
        tryCompare(confirmation, "opened", true)
        verify(player.library.recentEnabled)
        confirmation.accept()
        verify(player.library.options.autoEpisodes)
        verify(!player.hardwareDecoding)
        compare(player.library.options.audioLanguage, "de")
        compare(player.library.options.subtitleLanguage, "en")
        verify(!player.library.resumeEnabled)
        verify(!player.library.recentEnabled)
    }

    function test_audioSettingsAdjustAndResetDelay() {
        const window = launch()
        keyClick(Qt.Key_A, Qt.ControlModifier | Qt.ShiftModifier)
        const settings = findChild(window, "audioSettings")
        tryCompare(settings, "opened", true)
        const picker = findChild(window, "devicePicker")
        compare(picker.currentIndex, 0)
        verify(picker.count >= 1)
        const delay = findChild(window, "audioDelay")
        delay.forceActiveFocus()
        keyClick(Qt.Key_Up)
        compare(window.playback.audioDelayMs, 50)
        mouseClick(findChild(window, "resetDelay"))
        compare(window.playback.audioDelayMs, 0)
        compare(delay.value, 0)
        keyClick(Qt.Key_Escape)
        tryCompare(settings, "visible", false)
    }

    function test_pendingClickDoesNotPauseNextItem() {
        const window = launch()
        const player = window.playback
        const surface = findChild(window, "playerSurface")
        player.playDemo()
        player.playDemo()
        player.previous()
        mouseClick(surface, 120, 120)
        player.seek(player.durationMs)
        tryCompare(player, "currentIndex", 1)
        wait(Qt.styleHints.mouseDoubleClickInterval + 100)
        verify(player.playing)
        mouseClick(surface, 120, 120)
        tryCompare(player, "paused", true)
    }

    function test_sleepTimerPausesOnceAcrossItemsAndCanBeCancelled() {
        const window = launch()
        const player = window.playback
        const menu = findChild(window, "sleepMenu")
        const timer = findChild(window, "sleepTimer")
        player.playDemo()
        menu.itemAt(2).click()
        compare(timer.minutes, 30)
        verify(timer.running)
        const expiry = timer.deadline
        player.playDemo()
        timer.check(expiry - 60000)
        compare(timer.remaining, 1)
        verify(player.playing)
        timer.check(expiry)
        verify(player.paused)
        verify(!timer.running)
        menu.itemAt(1).click()
        timer.check(timer.deadline)
        verify(player.paused)
        player.togglePlayback()
        menu.itemAt(3).click()
        menu.itemAt(0).click()
        timer.check(timer.deadline + 1)
        verify(menu.itemAt(0).checked)
        verify(player.playing)
    }

    function test_aspectRatioChoicesPreservePauseAndResetForNewFile() {
        const window = launch()
        const player = window.playback
        const menu = findChild(window, "aspectMenu")
        const surface = findChild(window, "playerSurface")
        verify(!menu.enabled)
        player.openFiles([Qt.resolvedUrl("../fixtures/long-seek.mp4")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        tryVerify(() => surface.fittedWidth > 0)
        for (let i = 1; i <= 4; ++i) {
            menu.itemAt(i).click()
            verify(menu.itemAt(i).checked)
            verify(!menu.itemAt(i - 1).checked)
            if (i < 3)
                fuzzyCompare(surface.displayWidth / surface.displayHeight, i === 1 ? 16/9 : 4/3, 0.001)
            if (i === 3) {
                verify(surface.displayWidth >= surface.width && surface.displayHeight >= surface.height)
                fuzzyCompare(surface.displayWidth / surface.displayHeight, 4/3, 0.001)
            }
            verify(player.paused)
        }
        compare(surface.displayWidth, surface.width)
        compare(surface.displayHeight, surface.height)
        player.playDemo()
        compare(surface.aspectMode, 0)
    }

    function test_zoomAndPanPreservePauseAndResetOnFileChange() {
        const window = launch()
        const player = window.playback
        const surface = findChild(window, "playerSurface")
        const picture = findChild(window, "videoPicture")
        const zoomIn = findChild(window, "zoomIn")
        verify(!zoomIn.enabled)
        player.openFiles([Qt.resolvedUrl("../fixtures/av.mp4")])
        tryCompare(player, "opening", false)
        if (player.audioUnavailable)
            player.playSilently()
        tryCompare(player, "playing", true)
        player.togglePlayback()
        tryVerify(() => player.videoSink.videoSize.width > 0)
        zoomIn.trigger()
        compare(picture.scale, 1.25)
        const saved = Object.assign({}, player.library.options)
        player.library.options = Object.assign({}, saved, {interfaceScale: 125})
        tryCompare(surface, "scale", 0.8)
        fuzzyCompare(surface.width, surface.parent.width * 1.25, 1)
        compare(picture.scale, 1.25)
        verify(player.paused)
        player.library.options = saved
        tryCompare(surface, "scale", 1)
        findChild(window, "zoomOut").trigger()
        compare(picture.scale, 1)
        for (let i = 0; i < 12; ++i) zoomIn.trigger()
        compare(picture.scale, 4)
        verify(!zoomIn.enabled)
        mouseDrag(surface, 120, 120, 180, 90, Qt.LeftButton)
        verify(picture.x > 0 && picture.x <= picture.limitX)
        verify(picture.y > 0 && picture.y <= picture.limitY)
        verify(player.paused)
        keyClick(Qt.Key_0, Qt.ControlModifier)
        tryCompare(picture, "scale", 1)
        compare(picture.x, 0)
        compare(picture.y, 0)
        zoomIn.trigger()
        player.playDemo()
        compare(picture.scale, 1)
    }

    function test_doubleTapVideoKeepsPauseAndClosesPlaylist() {
        const window = launch()
        const player = window.playback
        player.openFiles([Qt.resolvedUrl("../fixtures/rotated-vfr.mp4")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        mouseClick(findChild(window, "playlistButton"))
        const list = findChild(window, "playlist")
        verify(list.visible)
        const surface = findChild(window, "playerSurface")
        waitForRendering(surface)
        const taps = touchEvent(surface)
        taps.press(0, surface, 120, 120).commit()
        taps.release(0, surface, 120, 120).commit()
        wait(40)
        taps.press(0, surface, 120, 120).commit()
        taps.release(0, surface, 120, 120).commit()
        tryCompare(window, "fullScreen", true)
        verify(!list.visible)
        verify(player.paused)
    }

    function test_panelDividerResizesWithoutSeeking() {
        const window = launch()
        const player = window.playback
        player.playDemo()
        player.togglePlayback()
        mouseClick(findChild(window, "playlistButton"))
        const panel = findChild(window, "sidePanel")
        const divider = findChild(window, "panelDivider")
        tryCompare(panel, "width", 320)
        const position = player.positionMs
        findChild(window, "fullscreenButton").forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Tab)
        tryCompare(divider, "activeFocus", true)
        keyClick(Qt.Key_Left)
        tryCompare(panel, "width", 340)
        verify(divider.Accessible.name.includes("340"))
        keyClick(Qt.Key_Right)
        tryCompare(panel, "width", 320)
        window.width = window.minimumWidth
        tryCompare(panel, "maxWidth", 320)
        keyClick(Qt.Key_Left)
        compare(panel.requestedWidth, 320)
        keyClick(Qt.Key_Return)
        compare(panel.requestedWidth, 0)
        tryVerify(() => Math.abs(panel.width - panel.defaultWidth) < 1)
        compare(player.positionMs, position)
        verify(player.paused)
    }

    function test_playlistDividerDoublesWidthAndFitsSmallWindows() {
        const window = launch()
        window.playback.playDemo()
        mouseClick(findChild(window, "playlistButton"))
        const panel = findChild(window, "sidePanel")
        const divider = findChild(window, "panelDivider")
        tryCompare(panel, "width", 320)
        // Qt Test interpolates drag points relative to its target. Use a fixed
        // coordinate system because the divider moves during the drag.
        function dragBy(distance) {
            const start = divider.mapToItem(window.contentItem, 4, 140)
            mouseDrag(window.contentItem, start.x, start.y, distance, 0, Qt.LeftButton)
        }
        dragBy(-350)
        tryCompare(panel, "width", 640)
        mouseClick(findChild(window, "bookmarksTab"))
        compare(window.sideTab, 1)
        compare(panel.width, 640)
        window.width = window.minimumWidth
        tryCompare(panel, "width", window.minimumWidth - 400)
        const next = findChild(window, "nextItemButton")
        const mute = findChild(window, "muteButton")
        verify(next.mapToItem(mute, next.width, 0).x <= 0)
        window.width = 1040
        tryCompare(panel, "width", 640)
        dragBy(120)
        tryCompare(panel, "width", 520)
        mouseDoubleClickSequence(divider, 4, 140, Qt.LeftButton)
        tryCompare(panel, "width", 320)
        verify(window.playback.playing)
    }

    function test_playlistControlsFitAndNavigate() {
        const window = launch()
        const player = window.playback
        player.playDemo()
        player.playDemo()
        mouseClick(findChild(window, "playlistButton"))
        const previous = findChild(window, "previousItemButton")
        const next = findChild(window, "nextItemButton")
        const stop = findChild(window, "stopButton")
        const mute = findChild(window, "muteButton")
        for (const width of [885, window.minimumWidth]) {
            window.width = width
            waitForRendering(previous)
            verify(stop.mapToItem(previous, stop.width, 0).x <= 0)
            verify(next.mapToItem(mute, next.width, 0).x <= 0)
        }
        mouseClick(previous)
        compare(player.currentIndex, 0)
        mouseClick(next)
        compare(player.currentIndex, 1)
        mouseClick(findChild(window, "clearPlaylistButton"))
        compare(player.playlist.length, 0)
        verify(!player.playing)
        verify(!previous.enabled && !next.enabled)
    }

    function test_macQuitFromPictureInPicture() {
        const window = launch()
        const quit = findChild(window, "macQuitShortcut")
        if (Qt.platform.os !== "osx") {
            compare(quit.sequence, "")
            quit.sequence = "Ctrl+Q"
        }
        window.playback.playDemo()
        const pip = findChild(window, "pictureInPicture")
        pip.show()
        pip.requestActivate()
        tryCompare(pip, "active", true)
        // A pending Pro queue can veto the close until the user confirms.
        function vetoClose(event) { event.accepted = false }
        window.closing.connect(vetoClose)
        keyClick(Qt.Key_Q, Qt.ControlModifier)
        verify(window.visible && pip.visible)
        window.closing.disconnect(vetoClose)
        keyClick(Qt.Key_Q, Qt.ControlModifier)
        tryCompare(window, "visible", false)
        tryCompare(pip, "visible", false)
    }

    function test_fullscreenKeepsKeyboardFocusVisible() {
        const window = launch()
        window.playback.playDemo()
        const timeline = findChild(window, "timeline")
        tryCompare(timeline, "enabled", true)
        keyClick(Qt.Key_F)
        tryCompare(timeline, "visible", false)
        keyClick(Qt.Key_Tab)
        tryCompare(timeline, "visualFocus", true)
        wait(1200)
        verify(timeline.visible)
        keyClick(Qt.Key_Tab)
        verify(!timeline.activeFocus)
        verify(window.activeFocusControl.visualFocus)
        verify(timeline.visible)
        keyClick(Qt.Key_Escape)
        tryCompare(window, "fullScreen", false)
    }

    function test_fullscreenBacktabReachesExitButton() {
        const window = launch()
        window.playback.playDemo()
        const fullscreen = findChild(window, "fullscreenButton")
        keyClick(Qt.Key_F)
        tryCompare(fullscreen, "visible", false)
        keyClick(Qt.Key_Backtab, Qt.ShiftModifier)
        tryCompare(fullscreen, "visualFocus", true)
    }

    function test_fullscreenControlsFollowMouseMovement() {
        const window = launch()
        const timeline = findChild(window, "timeline")
        const surface = findChild(window, "playerSurface")
        verify(timeline.visible)
        mouseMove(surface, 120, 120)
        keyClick(Qt.Key_F)
        tryCompare(window, "fullScreen", true)
        waitForRendering(surface)
        verify(!timeline.visible, "Entering fullscreen must not count as mouse movement")
        const height = surface.height
        mouseMove(surface, 160, 120)
        tryCompare(timeline, "visible", true)
        compare(surface.height, height)
        wait(650)
        mouseMove(timeline, 20, 10)
        wait(500)
        verify(timeline.visible)
        tryCompare(timeline, "visible", false, 800)
        compare(surface.height, height)
        keyClick(Qt.Key_Escape)
        tryCompare(window, "fullScreen", false)
        verify(timeline.visible)
    }

    function test_wheelSeekKeepsVolumeMuteAndPause() {
        const window = launch()
        const player = window.playback
        const prefs = findChild(window, "preferences")
        prefs.open()
        tryCompare(prefs, "opened", true)
        prefs.section = 2
        findChild(window, "wheelSeek").click()
        verify(!player.library.options.wheelSeek)
        findChild(window, "applyPreferences").click()
        verify(player.library.options.wheelSeek)
        prefs.close()
        tryCompare(prefs, "visible", false)
        player.playDemo()
        player.togglePlayback()
        player.muted = true
        const volume = player.volume
        const surface = findChild(window, "playerSurface")
        const start = player.positionMs
        mouseWheel(surface, 100, 100, 0, 60, Qt.NoButton)
        compare(player.positionMs, start)
        mouseWheel(surface, 100, 100, 0, 60, Qt.NoButton)
        compare(player.positionMs, start + 5000)
        mouseWheel(surface, 100, 100, 0, -240, Qt.NoButton)
        compare(player.positionMs, 0)
        verify(player.paused && player.muted)
        compare(player.volume, volume)
    }

    function test_wheelAdjustsVolumeOnlyOverPlayer() {
        const window = launch()
        const player = window.playback
        player.playDemo()
        player.volume = 1
        player.muted = true
        const surface = findChild(window, "playerSurface")
        const feedback = findChild(window, "volumeFeedback")
        function scroll(delta) {
            mouseWheel(surface, 100, 100, 0, delta, Qt.NoButton)
        }
        scroll(120)
        compare(player.volume, 1.05)
        verify(!player.muted)
        verify(feedback.visible)
        compare(feedback.text, "Volume 105%")
        scroll(-240)
        compare(player.volume, 0.95)
        scroll(60)
        compare(player.volume, 0.95)
        scroll(60)
        compare(player.volume, 1)
        player.volume = 1.99
        scroll(120)
        compare(player.volume, 2)
        player.volume = 0.02
        scroll(-120)
        compare(player.volume, 0)
        mouseClick(findChild(window, "playlistButton"))
        const list = findChild(window, "playlist")
        tryCompare(list, "visible", true)
        waitForRendering(list)
        mouseWheel(list, 50, 50, 0, 120, Qt.NoButton)
        compare(player.volume, 0)
        tryCompare(feedback, "visible", false)
        window.close()
    }

    function test_bookmarkListAndSubtitleFolder() {
        const window = launch()
        const player = window.playback
        const clip = Qt.resolvedUrl("../fixtures/long-seek.mp4")
        player.openFiles([clip])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        const picker = findChild(window, "subtitlePicker")
        picker.prepareFolder()
        compare(picker.currentFolder.toString().replace(/\/$/, ""), Qt.resolvedUrl("../fixtures").toString())
        player.seek(4000)
        tryCompare(player, "seeking", false)
        keyClick(Qt.Key_B, Qt.ControlModifier)
        compare(player.library.bookmarks.length, 1)
        player.seek(8000)
        keyClick(Qt.Key_B, Qt.ControlModifier | Qt.ShiftModifier)
        const list = findChild(window, "bookmarkList")
        tryCompare(list, "visible", true)
        tryVerify(() => !!list.itemAtIndex(0))
        function verifyBookmarkActions() {
            const mark = list.itemAtIndex(0)
            for (const action of ["renameBookmark", "deleteBookmark", "clipBookmark"]) {
                const button = findChild(mark, action)
                const label = button.Accessible.name
                verify(label.includes(button.text), action)
                verify(label.includes(mark.text), action)
                verify(label.includes(mark.timestamp), action)
            }
        }
        verifyBookmarkActions()
        compare(findChild(list.itemAtIndex(0), "clipBookmark").visible, !!findChild(window, "memeAction"))
        findChild(list.itemAtIndex(0), "renameBookmark").click()
        const rename = findChild(window, "bookmarkNameDialog")
        tryCompare(rename, "opened", true)
        findChild(window, "bookmarkName").text = "Scene"
        rename.accept()
        tryVerify(() => list.itemAtIndex(0)?.text.includes("Scene") === true)
        verifyBookmarkActions()
        list.itemAtIndex(0).click()
        tryCompare(player, "positionMs", 4000)
        verify(player.paused)
        player.playDemo()
        tryCompare(list, "count", 0)
        verify(!player.canBookmark)
        player.select(0)
        tryCompare(list, "count", 1)
        verify(list.visible)
        findChild(list.itemAtIndex(0), "deleteBookmark").click()
        tryCompare(list, "count", 0)
        window.close()
    }

    function test_rightClickBookmarksOriginalTimeAndTabsSwitch() {
        const window = launch()
        const player = window.playback
        player.openFiles([Qt.resolvedUrl("../fixtures/long-seek.mp4")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        player.seek(4000)
        tryCompare(player, "seeking", false)
        const surface = findChild(window, "playerSurface")
        mouseClick(surface, 120, 120, Qt.RightButton)
        const menu = findChild(window, "videoMenu")
        tryCompare(menu, "opened", true)
        verifyMenuIcons(menu)
        compare(menu.itemAt(0).text, "Play")
        compare(!!findChild(menu, "contextClip"), !!findChild(window, "memeAction"))
        compare(findChild(menu, "contextSpeed").count, findChild(window, "speedMenu").count)
        compare(findChild(menu, "contextAudio").count, player.audioTracks.length)
        compare(findChild(menu, "contextSubtitles").count, findChild(window, "subtitleMenu").count)
        player.seek(8000)
        tryCompare(player, "seeking", false)
        findChild(menu, "contextBookmark").click()
        compare(player.library.bookmarks[0].position, 4000)
        compare(player.positionMs, 8000)
        verify(player.paused)
        const marks = findChild(window, "bookmarkList")
        const queue = findChild(window, "playlist")
        mouseClick(findChild(window, "bookmarksButton"))
        tryCompare(marks, "visible", true)
        verify(!queue.visible)
        waitForRendering(marks)
        mouseClick(findChild(window, "playlistTab"))
        tryCompare(queue, "visible", true)
        mouseClick(findChild(window, "bookmarksTab"))
        tryCompare(marks, "visible", true)
        mouseClick(findChild(window, "playlistButton"))
        tryCompare(queue, "visible", true)
        verify(!marks.visible)
        window.close()
    }

    function test_editionAndLocalFiles() {
        const window = launch()
        compare(window.extraMediaActions.length, entryPoint === "Pro" ? 4 : 0)
        const mediaMenu = findChild(window, "mediaMenu")
        compare(mediaMenu.count, 10 + window.extraMediaActions.length)
        verify(findChild(window, "networkStreamAction").enabled)
        verify(findChild(window, "addFolderAction").enabled)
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
        // Force letterboxing and then pillarboxing around the paused 16:9 frame.
        window.width = 800
        window.height = 800
        tryVerify(() => video.height > video.width * 9 / 16 + 20)
        function blackMargin(horizontal) {
            const image = grabImage(video.parent)
            // The window grab includes the menu bar. Sample clear of the title too.
            const x = horizontal ? image.width - 15 : 5
            const y = Math.floor(image.height * (horizontal ? 0.15 : 0.5))
            return image.red(x, y) === 0 && image.green(x, y) === 0 && image.blue(x, y) === 0
        }
        tryVerify(() => blackMargin(true))
        window.width = 1280
        window.height = 540
        tryVerify(() => video.width > video.height * 16 / 9 + 20)
        tryVerify(() => blackMargin(false))
        const volume = findChild(window, "volume")
        mouseClick(volume, volume.width * 0.25, volume.height / 2)
        verify(!player.muted)
        verify(player.volume < 0.4)
        mouseClick(volume, volume.width - 1, volume.height / 2)
        compare(player.volume, 2)
        compare(findChild(window, "volumePercent").text, "200%")
        mouseClick(volume, volume.width / 2, volume.height / 2)
        compare(player.volume, 1)
        mousePress(volume, volume.width / 2, volume.height / 2)
        mouseMove(volume, volume.width - 16, volume.height / 2, 20, Qt.LeftButton)
        verify(player.volume > 1.5 && volume.handle.x > volume.width / 2)
        mouseMove(volume, 16, volume.height / 2, 20, Qt.LeftButton)
        verify(player.volume < 0.5 && volume.handle.x < volume.width / 2)
        mouseRelease(volume, 16, volume.height / 2)
        player.openFiles(["https://example.org/remote.mp4"])
        verify(player.error.length > 0)
        compare(player.playlist.length, 1)
        window.close()
    }

    function test_embeddedSubtitleOverlay() {
        const window = launch()
        const player = window.playback
        player.openFiles([Qt.resolvedUrl("../fixtures/timed.mp4")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        player.seek(750)
        const menu = findChild(window, "subtitleMenu")
        tryCompare(menu, "count", 5)
        menu.itemAt(4).click()
        const overlay = findChild(window, "subtitleOverlay")
        tryCompare(overlay, "text", "Second cue")
        verify(overlay.visible)
        const height = overlay.font.pixelSize
        keyClick(Qt.Key_T, Qt.ControlModifier | Qt.ShiftModifier)
        tryCompare(findChild(window, "subtitleSettings"), "opened", true)
        findChild(window, "subtitleSize").forceActiveFocus()
        keyClick(Qt.Key_Up)
        verify(overlay.font.pixelSize > height)
        findChild(window, "subtitleDelay").forceActiveFocus()
        keyClick(Qt.Key_Up)
        compare(player.subtitles.delayMs, 100)
        mouseClick(findChild(window, "resetSubtitles"))
        compare(player.subtitles.delayMs, 0)
        compare(overlay.font.pixelSize, height)
        keyClick(Qt.Key_Escape)
        tryCompare(findChild(window, "subtitleSettings"), "visible", false)
        keyClick(Qt.Key_V)
        verify(!overlay.visible)
        keyClick(Qt.Key_V)
        verify(overlay.visible)
        player.playDemo()
        verify(!overlay.visible)
        window.close()
    }

    function test_bitmapLayerShowsAndClears() {
        const window = launch()
        const player = window.playback
        player.openFiles([Qt.resolvedUrl("../fixtures/graphics.mkv")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        player.seek(300)
        player.subtitles.select(1)
        const layer = findChild(window, "subtitleLayer")
        tryCompare(layer, "visible", true)
        tryVerify(() => layer.width > 0 && layer.height > 0)
        tryVerify(() => {
            const image = grabImage(layer)
            return image.red(Math.floor(image.width / 2), Math.floor(image.height * 155 / 180)) > 200
        })
        keyClick(Qt.Key_V)
        verify(!layer.visible)
        player.playDemo()
        verify(!layer.visible)
    }

    function test_addFolderRevealsPlaylist() {
        const window = launch()
        window.addFolder(Qt.resolvedUrl("../fixtures"))
        const player = window.playback
        const progress = findChild(window, "folderProgress")
        verify(progress.visible)
        const cancel = findChild(window, "cancelFolderScan")
        verify(cancel.enabled)
        cancel.click()
        verify(!player.addingFolder)
        verify(!progress.visible)
        window.addFolder(Qt.resolvedUrl("../fixtures"))
        tryCompare(player, "addingFolder", false)
        verify(!progress.visible)
        compare(player.folderCount, player.playlist.length)
        verify(findChild(window, "playlist").visible)
        verify(player.playlist.includes("av.mp4"), player.error)
        verify(player.playlist.includes("tone.wav"))
        verify(!player.playlist.includes("README.md"))
        verify(!player.playing)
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

    function test_abRepeatReturnsToStartAndClears() {
        const window = launch()
        const player = findChild(window, "player")
        const menu = findChild(window, "loopMenu")
        player.openFiles([Qt.resolvedUrl("../fixtures/chapters.mkv")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        player.seek(200)
        tryCompare(player, "seeking", false)
        menu.itemAt(0).click()
        compare(player.loopStartMs, 200)
        verify(!menu.itemAt(1).enabled)
        player.seek(800)
        tryCompare(player, "seeking", false)
        menu.itemAt(1).click()
        tryCompare(player, "seeking", false)
        verify(player.paused)
        compare(player.positionMs, 200)
        compare(player.loopEndMs, 800)
        player.togglePlayback()
        for (let i = 0; i < 2; ++i) {
            tryVerify(() => player.positionMs >= 500)
            tryVerify(() => player.positionMs >= 200 && player.positionMs < 500)
            verify(player.playing)
        }
        player.togglePlayback()
        menu.itemAt(2).click()
        compare(player.loopEndMs, -1)
        menu.itemAt(0).click()
        player.openFiles([Qt.resolvedUrl("../fixtures/chapters.mp4")])
        compare(player.loopStartMs, -1)
        window.close()
    }

    function test_chapterJumpStaysPaused() {
        const window = launch()
        const player = findChild(window, "player")
        const menu = findChild(window, "chaptersMenu")
        for (const file of ["chapters.mp4", "chapters.mkv"]) {
            player.openFiles([Qt.resolvedUrl("../fixtures/" + file)])
            tryCompare(player, "playing", true)
            player.togglePlayback()
            tryCompare(menu, "count", 2)
            verify(menu.itemAt(1).text.includes("Part two"))
            menu.itemAt(1).click()
            tryCompare(player, "seeking", false)
            compare(player.positionMs, 640)
            verify(player.paused)
        }
        player.openFiles([Qt.resolvedUrl("../fixtures/rotated-vfr.mp4")])
        tryCompare(menu, "count", 0)
        window.close()
    }

    function test_videoTrackMenu() {
        const window = launch()
        const player = findChild(window, "player")
        player.muted = true
        player.openFiles([Qt.resolvedUrl("../fixtures/angles.mp4")])
        tryCompare(player, "opening", false)
        if (player.audioUnavailable)
            player.playSilently()
        tryCompare(player, "playing", true)
        player.togglePlayback()
        const menu = findChild(window, "videoTracksMenu")
        tryCompare(menu, "count", 2)
        verify(menu.itemAt(1).checked)
        verify(menu.itemAt(0).text.includes("ENG"))
        menu.itemAt(0).click()
        tryCompare(player, "videoIndex", 0)
        verify(menu.itemAt(0).checked)
        verify(player.paused)
        window.close()
    }

    function test_sharpenChangesEdgesAndRestoresPicture_data() {
        return [{tag: "enlarged", file: "long-seek.mp4"}, {tag: "solid", file: "hd.mp4"}]
    }

    function test_sharpenChangesEdgesAndRestoresPicture(data) {
        const window = launch()
        const surface = findChild(window, "playerSurface")
        const action = findChild(window, "sharpenAction")
        const picture = findChild(window, "videoPicture")
        verify(!action.enabled)
        const player = window.playback
        player.openFiles([Qt.resolvedUrl("../fixtures/" + data.file)])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        if (surface.softwareRendering) {
            verify(!action.enabled)
            verify(!surface.enhancing)
            return
        }
        tryCompare(action, "enabled", true)
        waitForRendering(picture)
        const original = grabImage(picture)
        action.trigger()
        tryCompare(surface, "enhancing", true)
        verify(action.checked)
        waitForRendering(picture)
        const sharpened = grabImage(picture)
        let visibleChanges = 0
        for (let y = 100; y < original.height - 100; y += 3) {
            for (let x = 100; x < original.width - 100; x += 3) {
                if (Math.abs(original.red(x, y) - sharpened.red(x, y)) >= 8)
                    ++visibleChanges
            }
        }
        if (data.tag === "solid")
            compare(visibleChanges, 0)
        else
            verify(visibleChanges > 100, data.tag + ": changed samples " + visibleChanges)
        action.trigger()
        verify(!surface.enhancing && !action.checked)
        tryVerify(() => original.equals(grabImage(picture)))
        window.close()
    }

    function test_playbackStatisticsShortcut() {
        const window = launch()
        const player = findChild(window, "player")
        // A missing audio device can leave an A/V file loaded without queues.
        player.openFiles([Qt.resolvedUrl("../fixtures/long-seek.mp4")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        tryCompare(player, "paused", true)
        keyClick(Qt.Key_J, Qt.ControlModifier)
        const surface = findChild(window, "playerSurface")
        if (surface.softwareRendering) {
            verify(!findChild(window, "sharpenAction").enabled)
            verify(!surface.enhancing)
        }
        const stats = findChild(window, "playbackStatistics")
        tryCompare(stats, "opened", true)
        const report = findChild(stats, "statisticsReport").text
        verify(report.includes("Queued video frames"))
        verify(report.includes("Source average: 1.000 fps"))
        verify(report.includes("Skipped video frames: 0"))
        verify(report.includes("Renderer:"))
        verify(!report.includes("long-seek.mp4"))
        player.togglePlayback()
        const display = findChild(stats, "statisticsReport")
        tryVerify(() => display.text.includes("Video delivered:"))
        verify(display.text.includes("Combined file reads:"))
        keyClick(Qt.Key_Escape)
        tryCompare(stats, "visible", false)
        window.close()
    }

    function test_fileDetailsShortcut() {
        const window = launch()
        const player = findChild(window, "player")
        const inspector = findChild(window, "fileDetails")
        player.playDemo()
        keyClick(Qt.Key_I, Qt.ControlModifier)
        verify(!inspector.visible)
        player.muted = true
        player.openFiles([Qt.resolvedUrl("../fixtures/tracks.mp4")])
        tryCompare(player, "loaded", true)
        player.stop()
        keyClick(Qt.Key_I, Qt.ControlModifier)
        tryCompare(inspector, "opened", true)
        compare(inspector.media.name, "tracks.mp4")
        compare(inspector.media.tracks.length, 3)
        compare(inspector.duration, "0:01.280")
        keyClick(Qt.Key_Escape)
        tryCompare(inspector, "visible", false)
        keyClick(Qt.Key_I, Qt.ControlModifier)
        tryCompare(inspector, "opened", true)
        player.playDemo()
        tryCompare(inspector, "visible", false)
        window.close()
    }

    function test_retryAndSkip() {
        const window = launch()
        const player = findChild(window, "player")
        player.muted = true
        player.openFiles([Qt.resolvedUrl("../fixtures/corrupt.mp4")])
        tryCompare(player, "failed", true)
        const skip = findChild(window, "skipButton")
        verify(!skip.visible)
        player.enqueueFiles([Qt.resolvedUrl("../fixtures/av.mp4")])
        verify(skip.visible)
        // Showing Skip moves Retry. Deliver the click after the row is laid out.
        verify(waitForPolish(window))
        let retried = false
        player.mediaChanged.connect(() => {
            if (player.opening && player.currentIndex === 0)
                retried = true
        })
        mouseClick(findChild(window, "retryButton"))
        tryVerify(() => retried)
        tryCompare(player, "failed", true)
        compare(player.currentIndex, 0)
        verify(waitForPolish(window))
        mouseClick(skip)
        tryCompare(player, "loaded", true)
        compare(player.currentIndex, 1)
        verify(!skip.visible)
        keyClick(Qt.Key_Left, Qt.ControlModifier)
        tryCompare(player, "failed", true)
        compare(player.currentIndex, 0)
        keyClick(Qt.Key_Right, Qt.ControlModifier)
        compare(player.currentIndex, 1)
        window.close()
    }

    function test_playlistMenuEditsWithoutPlayingTheTarget() {
        const window = launch()
        const player = findChild(window, "player")
        player.playDemo()
        player.enqueueFiles([Qt.resolvedUrl("../fixtures/tone.wav")])
        mouseClick(findChild(window, "playlistButton"))
        const list = findChild(window, "playlist")
        tryVerify(() => !!list.itemAtIndex(1))
        const entry = list.itemAtIndex(1)
        const menu = findChild(entry, "itemMenu")
        mouseClick(findChild(entry, "itemOptions"))
        tryCompare(menu, "opened", true)
        verify(!menu.itemAt(1).enabled)
        menu.itemAt(0).click()
        compare(player.playlist[0], "tone.wav")
        compare(player.currentIndex, 1)
        verify(player.playing)
        window.close()
    }

    function test_playlistSearchFilterAndSort() {
        const window = launch()
        const player = window.playback
        player.playDemo()
        player.enqueueFiles([Qt.resolvedUrl("../fixtures/tone.wav"),
                             Qt.resolvedUrl("../fixtures/av.mp4"),
                             Qt.resolvedUrl("../fixtures/long-seek.mp4")])
        mouseClick(findChild(window, "playlistButton"))
        const list = findChild(window, "playlist")
        const search = findChild(window, "playlistSearch")
        const sort = findChild(window, "playlistSort")
        tryVerify(() => search.visible && search.width > 0 && !!list.itemAtIndex(3))
        waitForRendering(search)
        mouseClick(search)
        tryCompare(search, "activeFocus", true)
        keyClick("m")
        keyClick("p")
        keyClick("4")
        compare(search.text, "mp4")
        tryCompare(list, "count", 2)
        verify(!sort.enabled)
        compare(list.gripWidth, 0)
        compare(player.currentIndex, 0)
        verify(player.playing)
        keyClick(Qt.Key_Escape)
        tryCompare(list, "count", 4)
        mouseClick(findChild(window, "playlistFilter"))
        const filters = findChild(window, "playlistFilters")
        tryCompare(filters, "opened", true)
        filters.itemAt(2).click()
        tryCompare(list, "count", 2)
        tryVerify(() => !!list.itemAtIndex(1))
        mouseClick(list.itemAtIndex(1))
        tryCompare(player, "currentIndex", 3)
        // The selection changes before the clip opens and the player lays out its controls.
        tryCompare(player, "loaded", true)
        list.forceActiveFocus()
        keyClick(Qt.Key_Up)
        keyClick(Qt.Key_Delete)
        tryCompare(list, "count", 1)
        compare(player.currentIndex, 2)
        compare(player.playlist[1], "tone.wav")
        compare(player.playlist[2], "long-seek.mp4")
        const clearFilter = findChild(window, "clearPlaylistFilter")
        tryCompare(clearFilter, "visible", true)
        waitForRendering(clearFilter)
        mouseClick(clearFilter)
        tryCompare(list, "count", 3)
        tryCompare(sort, "enabled", true)
        waitForRendering(sort)
        mouseClick(sort)
        const menu = findChild(window, "playlistSortMenu")
        tryCompare(menu, "opened", true)
        menu.itemAt(1).click()
        compare(player.playlist[0], "tone.wav")
        compare(player.currentIndex, 1)
        window.close()
    }

    function test_playlistDrag() {
        const window = launch()
        const player = window.playback
        const tone = Qt.resolvedUrl("../fixtures/tone.wav")
        player.enqueueFiles([tone])
        player.playDemo()
        player.enqueueFiles([Qt.resolvedUrl("../fixtures/av.mp4"),
                             Qt.resolvedUrl("../fixtures/long-seek.mp4")])
        mouseClick(findChild(window, "playlistButton"))
        const list = findChild(window, "playlist")
        const grip = findChild(list, "playlistGrip")
        const line = findChild(list, "insertionLine")
        tryVerify(() => !!list.itemAtIndex(3))
        const pitch = list.pitch
        function drag(row, y) {
            mousePress(grip, 12, row * pitch + 20)
            mouseMove(grip, 18, y, 20, Qt.LeftButton)
            verify(line.visible)
        }
        mouseClick(grip, 12, 20)
        compare(list.currentIndex, 0)
        compare(player.currentIndex, 1)
        drag(3, pitch + 4)
        compare(player.currentIndex, 1)
        mouseRelease(grip, 18, pitch + 4)
        compare(player.playlist[1], "long-seek.mp4")
        compare(list.currentIndex, 1)
        compare(player.currentIndex, 2)
        verify(player.playing)
        const before = player.playlist.slice()
        drag(0, 2 * pitch)
        keyClick(Qt.Key_Escape)
        verify(!line.visible)
        mouseRelease(grip, 18, 2 * pitch)
        drag(0, 2 * pitch)
        mouseRelease(grip, -15, 2 * pitch)
        compare(player.playlist.slice(), before)
        drag(0, pitch - 10)
        mouseRelease(grip, 18, pitch - 10)
        compare(player.playlist.slice(), before)
        drag(0, 3 * pitch + 40)
        mouseRelease(grip, 18, 3 * pitch + 40)
        compare(player.playlist[3], "tone.wav")
        compare(list.currentIndex, 3)
        compare(player.currentIndex, 1)
        drag(1, 3 * pitch + 40)
        mouseRelease(grip, 18, 3 * pitch + 40)
        compare(player.currentIndex, 3)
        verify(player.playing)
        drag(0, 2 * pitch)
        player.enqueueFiles([tone])
        verify(!line.visible)
        mouseRelease(grip, 18, 2 * pitch)
        compare(player.playlist[0], "long-seek.mp4")
        player.togglePlayback()
        verify(player.paused)
        drag(3, 2)
        mouseRelease(grip, 18, 2)
        compare(player.currentIndex, 0)
        verify(player.paused)
        window.close()
    }

    function test_playlistDragScrollsPastSourceDelegate() {
        const window = launch()
        const player = window.playback
        player.playDemo()
        player.enqueueFiles(Array(40).fill(Qt.resolvedUrl("../fixtures/tone.wav")))
        mouseClick(findChild(window, "playlistButton"))
        const list = findChild(window, "playlist")
        const grip = findChild(list, "playlistGrip")
        tryVerify(() => !!list.itemAtIndex(0))
        mousePress(grip, 12, 20)
        mouseMove(grip, 18, grip.height - 2, 20, Qt.LeftButton)
        tryVerify(() => list.atYEnd)
        mouseRelease(grip, 18, grip.height - 2)
        compare(player.currentIndex, 40)
        compare(list.currentIndex, 40)
        verify(player.playing)
        window.close()
    }

    function test_playlistKeyboardEditing() {
        const window = launch()
        const player = findChild(window, "player")
        player.playDemo()
        player.enqueueFiles([Qt.resolvedUrl("../fixtures/tone.wav"),
                             Qt.resolvedUrl("../fixtures/av.mp4")])
        keyClick(Qt.Key_L, Qt.ControlModifier)
        const list = findChild(window, "playlist")
        tryCompare(list, "visible", true)
        tryVerify(() => !!list.itemAtIndex(2) && list.itemAtIndex(2).summary.includes("128 × 72"))
        verify(list.itemAtIndex(2).summary.includes("H264"))
        verify(list.itemAtIndex(2).summary.includes("0:00:01"))
        list.forceActiveFocus()
        keyClick(Qt.Key_Down)
        compare(list.currentIndex, 1)
        compare(player.currentIndex, 0)
        keyClick(Qt.Key_Up, Qt.AltModifier)
        compare(player.playlist[0], "tone.wav")
        compare(list.currentIndex, 0)
        compare(player.currentIndex, 1)
        keyClick(Qt.Key_Delete)
        compare(player.playlist.length, 2)
        compare(player.currentIndex, 0)
        verify(player.playing)
        player.muted = true
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Return)
        compare(player.currentIndex, 1)
        window.close()
    }

    function test_timelineHoverPreviewsWithoutSeeking() {
        const window = launch()
        const player = window.playback
        const timeline = findChild(window, "timeline")
        const preview = findChild(window, "timelinePreview")
        const bubble = findChild(window, "previewBubble")
        player.openFiles([Qt.resolvedUrl("../fixtures/long-seek.mp4")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        const position = player.positionMs
        for (const fraction of [0.85, 0.03, 0.42, 0.97]) {
            const x = Math.round(timeline.background.x + timeline.background.width * fraction)
            mouseMove(timeline, x, timeline.height / 2)
            if (fraction === 0.03 || fraction === 0.42)
                continue
            tryCompare(bubble, "visible", true)
            const target = Math.round((x - timeline.background.x) / timeline.background.width * timeline.to)
            tryCompare(preview, "frameTimeMs", Math.floor(target / 1000) * 1000)
            verify(bubble.x >= 0 && bubble.x + bubble.width <= timeline.width)
            compare(player.positionMs, position)
            verify(player.paused)
        }
        mouseMove(window.contentItem, 40, 60)
        tryCompare(preview, "frameTimeMs", -1)
        verify(!bubble.visible)
        window.close()
    }

    function test_jumpAcrossLongMovie() {
        const window = launch()
        const player = window.playback
        const timeline = findChild(window, "timeline")
        player.openFiles([Qt.resolvedUrl("../fixtures/long-seek.mp4")])
        tryCompare(player, "playing", true)
        player.togglePlayback()
        keyClick(Qt.Key_G, Qt.ControlModifier)
        const dialog = findChild(window, "jumpDialog")
        tryCompare(dialog, "opened", true)
        const input = findChild(dialog, "jumpTime")
        input.text = "2:00:00.001"
        keyClick(Qt.Key_Return)
        verify(dialog.opened)
        input.text = "1:51:52.535"
        keyClick(Qt.Key_Return)
        tryCompare(dialog, "visible", false)
        tryCompare(player, "seeking", false)
        compare(player.positionMs, 6712535)
        verify(player.paused)
        for (const fraction of [0.91, 0.12, 0.78]) {
            const x = Math.round(timeline.background.x + timeline.background.width * fraction)
            mouseClick(timeline, x, timeline.height / 2)
            const target = Math.round((x - timeline.background.x) / timeline.background.width * timeline.to)
            verify(Math.abs(player.positionMs - target) <= 1,
                   "expected " + target + ", got " + player.positionMs + " at " + x
                   + " on " + timeline.background.x + " + " + timeline.background.width)
            tryCompare(player, "seeking", false)
            verify(player.paused)
        }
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
