# Reorder playlist items manually

**Proposed interaction for Basic and Pro.** Move one playlist entry to any position by dragging with the mouse or one row at a time with the keyboard. The current video or audio keeps playing.

## Existing behavior

The [playlist pane](../desktop/qml/PlaylistPane.qml) already supports **Alt+↑**, **Alt+↓** and the **Move up** and **Move down** row menu commands. Plain arrows browse the list. The proposed addition is direct dragging, with identical ordering and focus behavior across all three methods.

## Mouse interaction

1. Give each row a visible grip at the leading edge, separate from the filename and options button. Hover shows a grab cursor and a **Drag to reorder** tooltip with the keyboard shortcuts. The grip has an accessible name that includes the item title.
2. Pressing the grip focuses the row without playing it. Start dragging only after the platform drag threshold. Show a floating copy and a clear insertion line. Keep the original slot visible until drop.
3. Above a row's midpoint, insert before it. Below the midpoint, insert after it. Allow drops before the first and after the last row. Scroll automatically near either edge, faster closer to the edge, stopping at the list boundary.
4. Release inside the list to move once. Keep the moved entry focused and visible. Dropping back into the original slot leaves the order unchanged.
5. Escape, release outside the list, lost pointer capture, closing the pane or removing the dragged entry cancels the gesture. Remove the preview and stop scrolling. Never treat an internal drag as an external file drop.

Clicking the filename continues to play it. Clicking the grip without dragging only focuses the row. Dragging must never start playback, remove a file or change its location on disk.

## Keyboard and menu

| With the playlist focused | Result |
| --- | --- |
| ↑ / ↓ | Browse without changing playback or order. |
| Alt+↑ / Alt+↓ (Option on macOS) | Move the focused entry one position. Repeated presses follow the same entry. |
| Enter | Play the focused entry. |
| Escape during drag | Cancel and return focus to the dragged entry. |
| Row options → Move up / Move down | Move the row whose menu was opened. Show the shortcut beside each command. |

At the first or last position, disable the unavailable direction and ignore the corresponding shortcut. Never wrap. Hide or disable dragging for lists with fewer than two entries. Outside the playlist, leave existing player and text-editing shortcuts unchanged. Announce the result to assistive technology, for example “Interview moved to position 2 of 8.”

## Ordering and playback rules

- Preserve the identity of the playing item and the focused item independently, including duplicate paths. Keep current time, play/pause state, selected tracks, volume and repeat mode. Moving an entry must not reopen the file or restart a decoder.
- Use the final visible order for Previous and Next in normal playback. With shuffle enabled, retain the current shuffled sequence and history. Turning shuffle off uses the edited order.
- Save the edited order when the user saves a playlist. Reordering the queue does not overwrite a previously saved playlist automatically.
- Route mouse, menu and keyboard operations through [PlayerController::moveItem](../desktop/qt/PlayerController.cpp). For a zero-based insertion gap, subtract one from the gap if it lies after the source row. Pass the resulting final row index to the controller. Skip no-op moves.
- Do not mutate the model while hovering. If another operation changes the list during a drag, cancel the drag rather than applying stale row indices. A playback change alone must not redirect a move to a different entry.

## Acceptance tests

Start with **A, B, C, D** and play B. Exercise the following in Qt Quick Test and verify identity and navigation independently in Qt Test.

1. Drag D before B. The order becomes **A, D, B, C**. D has focus and B continues playing at its new row. Next plays C.
2. Drag A below the last row. The order becomes **B, C, D, A** from the original list. Drag the playing B to the end and verify uninterrupted audio and video.
3. Press Alt+↑ twice on D. The order becomes **A, D, B, C**. Alt+↓ reverses one step. Plain arrows only move focus. Repeat using the row menu.
4. Cancel a drag with Escape and by dropping outside the pane. Check an unchanged order, no new playback and no lingering insertion line or scrolling.
5. Move one of two identical paths while the other plays. Repeat while paused, with shuffle enabled and across a long list requiring automatic scrolling. Save and reopen to verify visible order.
6. Check empty and single-item lists, both boundaries, a drop next to the original slot, and a queue change during a drag. Confirm external file drops still add files.
