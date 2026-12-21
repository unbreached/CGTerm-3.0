# CGTerm Signal 3.1.0-beta.3 preview

This is a local development build. [Beta 2](https://github.com/unbreached/CGTerm-3.0/releases/tag/v3.1.0-beta.2) is the published beta. Both versions use your Signal profile, so quit one before opening the other. The classic CGTerm profile remains separate.

## Find a download in the Scene Library

From the desktop, choose **Files → Scene Library** or press **F7**, then **G**. The library starts in the downloads folder and shows one directory at a time, newest files first. It reads filenames and metadata without running the contents.

![Scene Library showing a selection of disks, C64 programs, music and text](signal-library.png)

- Type part of a filename or note. Use **Tab** and **Shift+Tab** to change categories, **F6** to choose a folder and **F5** to refresh. **Esc** clears a search before closing the library.
- Use the floppy or **F2** to favorite a file. **F3** edits a note. Favorites apply to files in the chosen folder. Board favorites remain separate.
- **Enter** opens D64, D71 and D81 images in Disk Studio, offers to launch PRG and P00 programs in VICE, plays supported music or previews text. **F8** and **F9** appear for files supported by VICE and Ultimate hardware respectively. Review the confirmation before launching a program or sending it to a C64.
- Preview SEQ with C64 glyphs in 40 columns and NFO or TXT with PC glyphs in 80 columns. The plain preview skips control effects and reads up to 256 KiB or 4,096 rows. Nothing is posted to the BBS. Use the existing **Post SEQ** command to send a file.

The library keeps up to 512 annotated or favorited paths in the Signal profile file `.scene-library-v1` (`scene-library-v1` on Windows). Notes are plain text. Keep passwords out of them. Moving or renaming a file breaks the association. The board directory export does not include these records.

A download may show its source board while it remains among the 32 recent transfers in this run. The label matches the saved path, size and modification time. Treat this label as a hint about the source. The label disappears after a restart.

## Assemble a disk

![Disk Studio with two source files marked for a single copy](signal-batch.png)

1. Open a disk in the library or press **F6** in the disk browser. Pick the source disk on the left and another disk on the right. **Tab** changes panes. **F7** swaps them before any edits.
2. Click the checkboxes or press **M** on each source entry. **Cmd+A** on Mac or **Ctrl+A** elsewhere toggles all eligible files. Closed, nonempty PRG, SEQ and USR entries are supported.
3. Press **Space**, click **Copy** or drag inside Disk Studio onto the right pane. Without marks, only the selected entry is copied. A duplicate, unreadable entry or full destination cancels the entire batch.
4. **Backspace**, **Cmd+Z** or **Ctrl+Z** undoes a batch. Up to eight edits can be undone. **F2** sets the output name without its extension. Press **Enter** to save alongside the destination disk. The default name ends in `-copy`. Saving refuses to overwrite an existing file.
5. Reopen the copy and check its contents. Both original images stay unchanged. Leaving with unsaved edits asks whether to discard the work.

Dragging works between the two panes. Dragging files from Finder or Explorer is outside this preview.

## Search a call

![Terminal search showing a matching line in scrollback](signal-find.png)

Press **Cmd+F** or **Ctrl+F** in the terminal. Type a word and use the arrows or Page Up and Page Down to select a result. **Enter** jumps to that part of the call. **Cmd+C** or **Ctrl+C** copies the selected line to the system clipboard. **Esc** cancels.

Results show the current tab's screen and up to 20,000 retained rows, newest first. The search uses a snapshot and matches individual text rows. Reopen it for new output. Graphics and accented characters can differ from their rendered form. Opening search cancels pending scripted or pasted input. Clipboard contents may include private messages.

## Play a folder of tunes

![Local SID playback with title, artist, controls and a live spectrum](signal-native-sid.png)

Choose **Radio → Local** and press **O** to open a MOD, XM, S3M, IT or SID file. You can also use **F5** on a local music file in the disk browser. **P** pauses or resumes. **Page Up** and **Page Down** step through the folder in filename order. **R** picks another track at random. Controls apply to the in-app player. Songs loop until you choose another track or stop playback.

This Mac preview plays supported SID files directly with libsidplayfp and SIDLite. It uses the default subtune and does not include system ROMs. Some tunes require unsupported features. The standard builds, including the Windows and Debian previews, launch SID files in VSID from VICE. Track navigation skips external players. The four live radio sources and their on-screen attribution remain available.

## Build and verification

Follow the [Signal build instructions](SIGNAL.md) for a standard build. For optional native SID playback on macOS or Linux, install libsidplayfp with the SIDLite headers and a C++17 compiler. The local Mac build used libsidplayfp 3.2.0. With the library available to pkg-config, run

```sh
make -j4 SID_ENABLED=1 OBJDIR=build/native all test-signal
```

Use a dedicated object directory when changing this option. For the Mac packaging script, set `SID_ENABLED=1` and set `SID_LICENSE` to the library's COPYING file if it is outside the Homebrew prefix. Review the library's GPL terms and source distribution obligations before shipping a linked build.

The automated tests use temporary profiles, generated disk images, a synthetic SID and local servers. They cover batch rollback, undo, saving and reopening a new image, library filtering and persistence, wrapped scrollback search, audio switching and pause. The illustrated screens use test data.

For a hands-on check, try a real SID and an XM in the same folder, copy two files to a disk with an existing filename, then retry with a different selection. During a call, search for a word that has already scrolled off the screen. Check your preferred keyboard layout and report the operating system, terminal profile and steps if anything looks wrong. Remove personal information from screenshots before sharing them.

### Local verification on 21 December 2026

| Build | Checks completed | Still to check |
|---|---|---|
| macOS 26, Apple silicon | Bundle signature, first launch, synthetic SID audio samples, XM/SID switching, loopback and 100 UI cycles under AddressSanitizer and UndefinedBehaviorSanitizer | Real speakers, a selection of real SID tunes and physical Ultimate hardware |
| Debian ARM64 | Installed the package, rendered the first screen, ran the Signal and TLS suites, exercised 100 UI cycles under the sanitizers, then checked that uninstall kept the test profile | A graphical desktop with real keyboard and audio devices |
| Debian AMD64 | Cross-built and extracted the package. The first screen under QEMU matched the ARM64 render | Native installation and interactive use |
| Windows | Cross-compiled the portable archive and installer. Verified the content of 69 installed paths | Native install, playback and uninstall on Windows |

The local Mac bundle is ad hoc signed, requires macOS 26 and has not been notarized. The public release remains Beta 2.
