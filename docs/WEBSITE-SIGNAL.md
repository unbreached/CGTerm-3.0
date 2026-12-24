# cgterm.se · Signal 3.1.0

Link the Signal download to [the latest release](https://github.com/unbreached/CGTerm-3.0/releases/latest) once 3.1.0 is published and its assets have been verified. The copy below was written for Beta 2 and describes the same features. Use the screenshots below for the Signal page.

## News copy

### A wall of BBS welcome screens

Remember a board by its opening screen? Switch to the new gallery and flip through six boards at a time. Save the artwork you see on a call and it will appear the next time you open the directory. Until you save a screenshot, Signal fills the space with a pixel landscape.

Press **Cmd+K** on Mac or **Ctrl+K** on Windows and Linux to find a command. Type a few letters to jump to a transfer, a display setting or a disk tool.

### Build a disk for the next demo night

Press **F6 Split view** in the disk browser. Pick a D64, D71 or D81 on each side, even in different folders. Press **F7** to swap sides, then drag programs or text files from the left disk to the right. Disk Studio shows the remaining blocks as you go. Undo the last eight additions and save a new copy. Both originals stay intact.

Choose **Radio → Open music file** or press **O** in Radio. Play local MOD, XM, S3M and IT files with the same volume controls and spectrum display as a stream. **F5** still works in Files. SID files open in VSID when it is installed beside VICE. The four radio stations are still available, with the station operator shown in the player.

### See when a new build is available

The Signal desktop checks GitHub once at launch and highlights **Updates** when a new build appears. Press **F11** to compare the installed, stable and beta versions. You can turn the startup check off here. Downloads and installations are manual.

### Pick up where you left off

Turn on tab recovery to choose which bookmarked boards to call again. Review the most recent transfers or replay a short clip of your terminal screen. Replay is optional, stays in memory and stops at three minutes or 16 MiB. Check the screen for private information before recording.

Use the new library backup to take your bookmarks, favorites, thumbnails and display settings to another computer. Keep this unencrypted file private. Passwords, scripts, notes, macros and history stay out of the backup.

## Screenshots and alt text

| Image | Alt text |
| --- | --- |
| [Gallery](signal-gallery.png) | Six boards with illustrated placeholders, platform icons and favorite floppies. |
| [Command search](signal-commands.png) | Search field and keyboard-selectable list of directory and connection commands. |
| [Split view](signal-split.png) | Two independently scrollable disk directories with Copy from, Copy to and Swap sides. |
| [Disk Studio](signal-studio.png) | Dragging READ ME from a D64 onto a highlighted D81 copy with INTRO already added. |
| [Local music](signal-local.png) | The Radio panel playing an XM module with a live spectrum. |
| [Updates](signal-updates.png) | The installed version, startup check preference and GitHub release link. |
| [Amber theme](signal-amber.png) | Swedish directory in the Amber CRT desktop theme. |
| [Shortcut help](signal-shortcuts-beta2.png) | Keyboard guide for search, local playback, disk copying and backups. |

## Publication checklist

- 3.1.0 is a full release and becomes "latest" on GitHub. The classic download buttons keep working because the release still carries `CGTerm-3.0-win32.zip`, `CGTerm-3.0-macos.zip` and `CGTerm-3.0-source.tar.gz`. The Mac ZIP with that name holds classic CGTerm; Signal for Mac is `CGTerm-Signal.dmg`.
- Link the correct architecture and display the checksums, minimum OS and signing status of the files actually uploaded. Keep experimental Linux builds out of the main download button.
- Mention that plain TCP exposes data in transit. Direct TLS needs a compatible board. Remind readers to redact screenshots and use private channels for sensitive reports.
- Link the [Signal guide](SIGNAL.md), [classic shortcut comparison](PARITY.md) and [test notes](TESTING.md). Check each link from a signed-out browser.
- Suggested website commit title is `Introduce Signal 3.1.0: gallery, Disk Studio and session controls`.
