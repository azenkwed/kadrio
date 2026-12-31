# Preferences, export folders and themes

Basic and Pro share eleven interface languages, six theme options and customisable keyboard shortcuts.

Someone watching a film on a network drive should be able to save GIFs to a local folder, send audio to Music and keep video exports beside the film. They should set these choices once and still be able to change the destination for a single export.

## Finding settings

Expand **View → Preferences…** (`Ctrl+,`) into one resizable dialog. Keep playback running. Use a section list on the left and a scrollable panel on the right. Remember the last section opened. If it is unavailable in this edition, open **General**.

| Section | Controls |
|---|---|
| General | Resume unfinished files, remember the last 10 files, clear history |
| Appearance | Language, theme, interface scale and a preview of the player controls |
| Playback | Preferred audio and subtitle languages, hardware decoding, current decoder and links to the audio, picture and subtitle controls |
| Save locations | Screenshot folder in both editions, plus export folders in Pro |
| Meme clips (Pro) | Starting format, crop shape, duration, quality and MP4 audio |
| Shortcuts | Assign, clear or restore shortcuts for player commands |

Use **Apply**, **OK** and **Cancel**. Apply saves and stays open. OK saves and closes. Cancel, Escape and closing the window discard changes since the last Apply. **Restore section defaults** resets the visible section in the draft. Confirm history deletion separately, including when disabling history would erase entries. Resetting preferences must never delete exported files.

## Language

Use the **Language** dropdown in **Preferences → Appearance**. Include **System default** and each language Kadrio ships with. On first launch, detect the operating system's preferred UI language and use the best available translation. Fall back to English when that language is unavailable. Do not select a language from the media filename or content.

Choosing a language explicitly overrides the system setting and persists across launches. Selecting **System default** tracks the operating system's current preferred language on the next launch. Apply updates translated labels and messages without restarting where Qt supports safe translator replacement. If a restart is required for a translation pack, say so before Apply and offer **Restart now** and **Later**. Never interrupt playback or an export to change language.

Translate the app UI, menus, dialogs, settings, validation errors, export status and accessibility labels. Keep paths, filenames, codec names, technical values and user-authored captions unchanged. Format dates, numbers and durations with the chosen locale where that improves readability. Preserve keyboard shortcuts and make translated shortcuts conflict-free.

Both editions support English (International), Spanish, French, German, Mandarin (Simplified Chinese), Cantonese (Hong Kong Traditional Chinese), Japanese, Portuguese (Portugal), Italian, Russian and Dutch. Maintain shared strings in `desktop/i18n/player.tsv` and Pro additions in `features/convert/i18n/convert.tsv`. Each row contains an English source string followed by its translations in header order. Missing translation strings fall back to English. Test right-to-left layout before listing a right-to-left language as supported. Changing language must not change the theme, export paths, playback state, queue or job snapshots.

## Save locations

In Pro, offer **Default export folder** with **Beside source** (initial) or **Choose folder…**. This preserves current behavior on upgrade. Show each category's effective folder or “Beside source” even when inherited. For example, choosing a single local export folder immediately updates every row that follows it.

| Category | Applies to | Initial choice |
|---|---|---|
| Screenshots | Save screenshot in Basic and Pro | System Pictures folder |
| Video | WebM, MP4 conversions, MKV remuxes and batch video jobs | Default export folder |
| Audio | MP3 and future audio extraction profiles | Default export folder |
| Animated GIFs | GIF meme clips | Default export folder |
| MP4 meme clips | MP4 from the meme editor | Video folder |
| Subtitles | SRT and SUP extraction | Default export folder |

Each Pro export row offers its initial choice, **Beside source** and **Choose folder…**. Screenshots offer **Pictures**, **Beside source** and **Choose folder…**. Show the full path on focus or hover and provide **Open folder** and **Reset**. Cancelling the folder picker leaves the previous choice intact. Support keyboard navigation, accessible labels and long Unicode paths.

**Example** — Set the default to `D:\Exports`, Audio to Music and Animated GIFs to `C:\Users\Abdel\Videos\GIFs`. A film on `V:\Movies` now suggests the local GIF folder for a GIF and `D:\Exports` for an MP4 clip. Changing Video to another folder also moves the MP4 suggestion unless the clip row has its own override.

### Choosing a destination

1. Resolve the folder from the output profile and workflow. Keep the existing suggested filename and extension. Show the destination before submission. For a batch, resolve **Beside source** separately for each input.
2. A manually chosen folder wins for the current export only. Changing format updates the extension and recalculates inherited folders. Preserve a manually chosen folder and filename stem. Browsing once never changes Preferences.
3. If a folder is missing, offline or read-only, show the affected path and offer **Choose another folder…** or **Retry**. For a source with no local directory, prompt for a folder. Never silently redirect, create missing folders or overwrite an existing file. Resolve conflicts with a suggested numbered name, including duplicates in a batch.
4. Opening Preferences must not wait for a disconnected drive. Check folders asynchronously when needed. A saved network location can remain configured while offline. A successful check does not guarantee a later transfer will succeed.
5. Snapshot each destination when queued. Changing preferences cannot move active, queued or recovered jobs. Keep local encoding and verification independent of the final folder. If transfer fails, keep the verified result for **Save as…** or **Discard**.

## Appearance

The **Theme** dropdown offers **Kadrio Dark** (`kadrio-dark`), **Kadrio Light** (`kadrio-light`), **Follow system appearance** (`system`), **Midnight Black** (`midnight-black`), **Ocean Blue** (`ocean-blue`) and **High Contrast** (`high-contrast`). System mode follows Qt’s colour scheme changes. Dark is the default and the fallback for unknown schemes or saved IDs.

**Interface scale** stores a percentage from 75 to 200 in `interfaceScale`. Missing or invalid settings use 100%. The player previews the size immediately and fits its controls to a minimum logical workspace of 720 × 450. Menus and dialogs can limit enlargement independently. Resizing the window leaves the saved percentage intact. Native dialogs use the operating system’s scale.

Populate the dropdown from a shared theme list. Define colors for backgrounds, text, controls, selection, focus, accents and errors in one palette used by the player and Pro dialogs. Selections preview immediately and revert on Cancel. Themes affect the interface only. Video color, subtitles, exported captions and native system dialogs keep their own appearance.

## Shortcuts

Use one key combination per command. The editor checks the draft for duplicate bindings, including commands that are currently disabled. Escape cancels capture and Backspace removes the current binding. Apply updates menu hints and active commands together. Restoring section defaults clears the overrides when applied.

Store differences from the defaults by command ID in `shortcuts` using Qt portable key names. An empty string disables a binding. Ignore unknown command IDs. Fall back to the default set if a saved assignment is invalid or conflicts with another command.

## Meme clip defaults

Offer GIF or MP4, the editor's existing crop shapes, a duration of 2–10 seconds, quality and **Include selected audio in MP4**. Start with GIF, full frame, five seconds, balanced quality and audio off. GIF is always silent. If the preferred encoder is unavailable, explain why and offer a supported format without changing the saved preference.

Use defaults for new clips only. Fit the initial selection within the source and reject videos shorter than two seconds. Keep longer MP4 clips opt-in per edit. Never reuse caption text, crop coordinates or source timestamps from a previous clip. Editing or retrying a job restores its saved choices.

## Implementation and acceptance

Persist validated values per user through the existing Qt settings store. Store folder modes separately from paths so inherited rows follow future changes. Keep the shared dialog and theme list in the desktop layer. Register Pro sections and profile mappings from the conversion module. Basic must build with that module absent.

- Restart each edition and verify saved values, Cancel, section reset and fallback from an unknown theme. Confirm Basic exposes screenshots and appearance without Pro controls.
- Start with a non-English system language. Verify the best shipped translation loads, English is used when no translation exists, an explicit override persists, and **System default** follows a changed operating system language on next launch.
- Switch language during playback and during an active export. Verify text changes safely and playback, queued job destinations, captions, paths and filenames remain intact.
- From one network source, export a GIF, an MP4 meme, a regular MP4, audio and subtitles. Verify each suggested path, then override one and confirm the next export uses its configured default.
- Switch between GIF and MP4, change the Video default and test a separate MP4 clip override. Confirm inherited paths update and explicit choices survive.
- Test duplicate batch names, a disconnected share, a read-only folder and a destination taken during transfer. Playback stays responsive, existing files survive and Save As reuses the verified result.
- Change preferences with a job running and another queued. Restart with the queue journal and verify both original destinations and clip settings are preserved.
- Navigate by keyboard at high display scaling. Switch between all six theme options. Verify that controls remain readable and exported media is visually unchanged.
