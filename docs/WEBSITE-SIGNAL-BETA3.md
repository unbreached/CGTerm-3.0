# cgterm.se · Signal Beta 3 preview

Suggested commit title — **Show the Scene Library, Disk Studio batch copying and terminal search in Signal Beta 3**

Use this copy for the Signal preview page. Keep the public download button on [Beta 2](https://github.com/unbreached/CGTerm-3.0/releases/tag/v3.1.0-beta.2) while Beta 3 is in local testing. Keep stable 3.0.9 separate. The [testing guide](BETA3.md) explains the shortcuts and build differences.

## News copy

### From the BBS to your next party disk

A few nights after a call, you remember the demo but forget its filename. Open **Files → Scene Library**, type a word from your notes and pick the right disk. You can favorite a download, read its NFO, listen to the tune or open a program in VICE. For recent downloads, Signal can show the board you called during this run.

![Scene Library with a favorite MOD and a file note](signal-library.png)

### Build a compilation in two panes

Open two disks in Disk Studio. Mark the files you want and press **Space**. Signal copies them as one batch. If a name clashes or the disk fills up, the whole batch stays out. Use **F2** to name your copy and **Enter** to save. Both originals stay intact.

![Two source files ready to copy between Commodore disk images](signal-batch.png)

### Find the line you missed

That file number scrolled past while you were reading the menu. Use **Cmd+F** on Mac or **Ctrl+F** on Windows and Linux to search the current terminal tab. Jump back to the line or copy it to the clipboard.

![Searching for a word in the current BBS call](signal-find.png)

### Put on a tune

Open a local module in Radio. Pause it, choose a random tune or step through the folder while browsing a board. The Mac preview also plays supported SID files in the same player, complete with title, artist and visualizer. Standard builds use VSID for SID playback.

![The Mac preview playing a SID tune in BBS Radio](signal-native-sid.png)

## Publishing checklist

- Keep the screenshots at their native aspect ratio of 10 to 7. The file names, test tune and terminal output are examples rendered by the app.
- Confirm the actual release packages and system requirements before changing download links. Label native SID playback only on builds that include it.
- Preserve the existing station credits and links. The Local tab reads files on the listener's computer.
