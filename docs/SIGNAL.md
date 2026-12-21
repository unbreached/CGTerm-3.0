# CGTerm Signal

For the local Beta 3 preview, see the [new features and test steps](BETA3.md) and the [website draft](WEBSITE-SIGNAL-BETA3.md).

This guide covers [Beta 2](https://github.com/unbreached/CGTerm-3.0/releases/tag/v3.1.0-beta.2), including the gallery, command search and Disk Studio. See the [package and verification notes](BETA-TESTING.md) for what has been tested.

Signal is a desktop BBS client for Commodore, Amiga, Atari and PC boards. Search and setup happen in a separate desktop view with readable text, persistent keyboard hints, and a detail panel that shows exactly where you are about to connect. Until you save a thumbnail, the card shows a pixel-art desk with a CRT, modem and computer matched to the board’s platform. Signal never calls a board to fetch artwork. The board directory is a set of bookmarks, with no promise that a board is online.

![Signal on first launch](signal.png)

## New in Beta 2

![Board gallery with the offline sample directory](signal-gallery.png)

**Cmd+K** on Mac or **Ctrl+K** on Windows and Linux opens command search from the desktop or Signal terminal. Type part of a translated command, select with the arrow keys and press Enter. Picking a setting highlights it so you can review it before changing it. The terminal shortcut takes precedence over sending Ctrl+K to a board.

**Cmd+G** or **Ctrl+G** in Boards switches between list and gallery. Click the view icon beside Search for the same action. Six cards show saved BBS screens or local pixel art. Use arrows to move, Shift+Left or Right to switch directory tabs and Page Up or Down to turn pages. Press Enter to connect. Esc clears the current search first, then switches the gallery to the list. The chosen view and directory tab are saved separately.

**Settings → Display → Desktop theme** offers Signal, C64 Blue, Workbench, Amber CRT and Green Phosphor. Terminal character sets and board palettes remain independent.

### Sessions and privacy

Open **Tools → Sessions & macros** to find these actions.

- **Transfer history** searches the last 32 transfer results during this run. A disk log is a separate preference. Transfers still run in the foreground.
- **Resume saved tabs** is opt-in. Enable **Settings → Devices & sessions → Remember open tabs**. The local `last-tabs` file contains host and port for bookmarked tabs. On the next launch, choose a previous tab to reconnect without auto-login. Repeat for each desired tab. Quick dials without a matching bookmark are skipped. Disabling recovery removes the snapshot.
- **Session replay** records the terminal picture in memory, at up to ten frames per second. Finish logging in, stop text logging and enable the status bar before recording. Esc or a change of active session ends recording. Recording stops after three minutes or 16 MiB of frame data, whichever comes first. The last clip stays available for playback until you clear it, start another recording or quit. Space pauses or resumes. Left and Right seek five seconds. Anyone viewing the replay can see messages and any credentials echoed by the board. The recorder saves no audio or separate keystroke stream.

**Settings → Devices & sessions → Back up library** creates a new `.cgtb` in the downloads folder by default. Give each backup a different filename. The file includes board names, hosts, ports, display profiles, favorites, thumbnails, language, theme, interface font, list or gallery preference and CRT settings. It omits passwords, notes, login scripts, macros, paths and history. **Backups are unencrypted.** Pictures can contain private text.

**Restore library** reads the file and shows a summary. Use Space to include appearance and language, then choose Merge. Existing host and port combinations keep their records. Only the first new record per exact host and port is added. Missing pictures can be restored. The directory limit is 512 bookmarks. A damaged file may be rejected by the checksum. Only open backups from sources you trust.

### Updates

Click **Updates** in the footer or press **F11** on the Signal desktop. **Tools → Help & app → Check for updates** opens the same window. It shows the installed version and the newest stable and beta tags in the public GitHub release feed. The footer highlights **Update available** when a newer build appears. In a terminal, F11 retains its board mapping.

Signal checks once in the background on launch by default. Click **Check GitHub at startup** or press **A** to turn that off for future launches. To disable it before first launch, set `checkupdates = 0` in the Signal configuration file. **Check now** or Enter runs a manual check, including on builds without asynchronous DNS. Esc closes the window while the check finishes. An unreachable feed leaves the rest of the app available.

The check makes an HTTPS request to GitHub. GitHub sees the connection IP address and the generic CGTerm release-check identifier. Signal sends no board list, login details or installed version. Press **C** to copy the [releases page](https://github.com/unbreached/CGTerm-3.0/releases). You choose, download and install any update yourself.

![Installed version, startup check and link to GitHub](signal-updates.png)

## Try the beta

Download the appropriate package from [GitHub Releases](https://github.com/unbreached/CGTerm-3.0/releases/tag/v3.1.0-beta.2). On macOS open the disk image and drag **CGTerm Signal** into Applications. For a development build, run `make` and `./bin/cgterm-signal` from the project root or use **Launch CGTerm Signal.command**. The first launch opens a sample directory without dialing a board.

| Beta package | Installation and scope |
| --- | --- |
| `CGTerm-Signal.dmg` or `CGTerm-Signal-macos.zip` | Apple silicon, macOS 26.0 or later for this bundle. Ad hoc signature, no notarization. |
| `CGTerm-Signal-Setup.exe` | Windows x86 beta. Choose English, Swedish or German. Installs for the current user with a Start menu entry and optional desktop shortcut. Unsigned. The installer has been tested on a Windows runner. |
| `CGTerm-3.0-win32.zip` | Extract the whole directory and start `win32/cgterm-signal.exe`. The archive also includes classic CGTerm. |
| `CGTerm-Signal-amd64.deb` or `CGTerm-Signal-arm64.deb` | Debian 12 builds for x86-64 or ARM64. Open with a package manager, or run `sudo apt install ./CGTerm-Signal-amd64.deb` from your download folder, choosing the matching file. Launch **CGTerm Signal** or run `cgterm-signal`. |

Signal keeps settings, bookmarks, notes and history in `~/.cgterm-signal/` on macOS and Linux, or `%APPDATA%\CGTerm Signal\` on Windows with a user-profile fallback. It does not import classic login scripts or startup settings. The download folder can still be shared with other apps. Use **Settings → Transfers & folders** to check the destination for downloads and captures. Uninstalling Signal leaves your profile in place.

## Desktop menu

The five controls stay in the same positions across languages and connection states. Click the icon or the label. The underline marks the current view. The radio indicator lights when a station is buffering or playing, or a local module is playing. Click the CGTerm Signal logo to read **CGTERM.NFO**.

The **Terminal** button shows the active call, even when you highlight a different board in the directory. Amber **Plain TCP** means the connection is unencrypted. A TLS connection has a mint **TLS** label. Click the button or press **F12** to return to the session. Long board names are shortened to fit.

![ANSI Station is connected while the directory highlights Frozen Floppy](signal-connected.png)

**Settings → Display → Interface font** uses the bundled JetBrains Mono by default. Choose Inter for proportional labels. Terminal readouts, shortcuts and the remote board keep their own fonts. **Zoom** changes the window size independently of the board profile. With the toolbar on, 3× gives a 960 × 672 window and 2× gives 640 × 448, excluding the title bar. A resize in Crisp mode can save a new zoom level. Restore the preferred size with the left or right arrow on Zoom.

## First session

1. Type part of a name or address in **Boards**. Press ↑ or ↓ to select, then **Enter** to dial. Ctrl+U or Cmd+U clears the search. Double-clicking a row also dials.
2. For a one-off call choose **Tools → Connection → Quick dial** or press **F2** offline or **F10** while connected. Type or paste a host such as `example.test:6400`, `telnet://example.test:23/` or `[2001:db8::1]:6400`. These are examples. A bare host uses port 23. **Tab** switches PETSCII and ANSI here. Quick dial skips stored scripts.
3. In the terminal, switch the toolbar to **C64 keys** for STOP, DEL, INST, HOME, CLR and function keys, or **ANSI keys** for F1 through F12 and ESC. The toolbar sits below the terminal grid. **Esc** on the physical keyboard reopens the desktop.
4. Click **[+] Add board** beside Board directory or use **Ctrl+N** (**Cmd+N** on Mac). Enter the name, address and port. Select C64, Amiga, Atari or PC/DOS. Tab to the profile field, use Space for platform and Left or Right for the font. Enter saves. **F3** edits or saves a board from Recent. In Edit, **F6** opens notes.
5. Click the floppy beside a board or press **Ctrl+D** (**Cmd+D** on Mac). The shutter slides on hover. A favorite has a mint shell and a striped paper label. An unmarked disk is an outline with an empty label recess. Left and Right move between All, Favorites, the four platforms and Recent. Editing retains the current view and search. Moving a board to another platform can remove it from the visible list.
6. **Tools** has Connection, Sessions & macros, Scene & radio and Help & app. The six **Settings** categories cover language and input, terminal, display, audio and startup, transfers and folders, and devices and sessions. Use the category panel or Page Up and Page Down. **F7** opens Files. **?** in Boards or Tools opens Help. The logo opens About.

### Reading the board card

In list view each board takes one row. At 3× zoom the preview has 448 × 280 pixels, even with the radio open. Each screenshot fits the frame without cropping or stretching. Select a name to see the thumbnail, host, port, platform, transport and last call if available. The list omits the platform name in the C64, Amiga and PC/DOS filters. Atari ST and Atari 800 remain distinct. Search still matches addresses.

Click **Details** or use **Ctrl+I** (**Cmd+I** on Mac) to replace the last-call line with the terminal font, grid and BPS limit. **Esc** folds the details away first. Notes, auto-login, Edit and Connect remain available on saved boards. The three shortcuts at the bottom change with the connection. Press **?** for the full guide.

![Board details with terminal settings expanded](signal-details.png)

### Returning to Boards

Click a directory tab or use Left and Right in list view to select it. Signal remembers the last choice, including **All** and **Recent**, when you switch views, return from the terminal or restart. Esc clears a search and leaves the selected tab in place. If that tab becomes empty, choose another tab to see more boards. On the first run with no saved choice, the directory opens on Favorites if any exist, otherwise All.

Signal saves the tab name and the chosen layout for the next launch. Search text and scroll position stay in memory while you use other desktop views. A live call can select its matching row if that board is visible in the current filter.

![Amiga restored on launch with favorites present](signal-amiga.png)

![Saved and unsaved floppies side by side in All](signal-floppies.png)

![Favorites with a live SID stream](signal-player.png)

## Display profiles

The desktop and terminal share one window. Switching boards preserves the window size and zoom. PETSCII commonly uses 40 columns while DOS ANSI often uses 80. The second grid fits twice as many characters across the same space, so individual characters are narrower. Profiles control the grid and glyph shape separately from the desktop font.

| Platform | Profiles | Grid |
| --- | --- | --- |
| C64 | C64 ROM and Commodore 64 with C64 Pro Mono | 40 × 25 PETSCII by default |
| Amiga | Topaz Plus, MicroKnight Plus, Topaz 8, MicroKnight and Mo’Soul | 80 × 25, 8 × 8 |
| Atari ST | Compatible ST 8 × 16 and 8 × 8 | 80 × 25 |
| Atari 800 | Compatible 8-bit with ATASCII | 40 × 24 |
| DOS | VGA 8 × 16, VGA 9 × 16, EGA 8 × 14 and CGA 8 × 8 | 80 × 25 CP437 |
| DOS High Resolution | VGA mode with the EGA 8 × 8 strike | 80 × 50 CP437 |

![Selecting an Amiga profile](signal-profiles.png)

The public beta uses [compatible Atari glyphs](../assets/fonts/Board-fonts.txt). Some extended characters and graphics differ from original hardware.

Bitmap cells are fitted to the terminal with nearest-neighbor sampling. Standard VGA 8 × 16 fits at whole-pixel scales with 2× and 4× zoom. At 3×, some source pixels cover an extra screen pixel. The 9-pixel VGA and other grids may also require fractional scaling. **Settings → Terminal → CRT effects** cycles through combinations of scanlines, glow and curvature. Choose Off for the cleanest bitmap text. Platform palettes and control sequences are approximations. Individual boards can use extensions.

The local BPS limit can simulate 300, 1200, 2400, 9600, 14400, 28800 or 57600, or run unlimited. The selected display profile is saved with each bookmark. Font sources and conversions are in [Board-fonts.txt](../assets/fonts/Board-fonts.txt).

![Terminal with an ANSI test screen on loopback](signal-terminal.png)

## Board tabs

In any directory tab, select another board and press **Enter** or click **Connect**. **Open in new tab** keeps the current connection. **Disconnect and switch** ends it before dialing, even if the new call fails. Select an already open board to return to its existing terminal. Up to four tabs can be open at once.

![Choosing a second connection on loopback](signal-choose.png)

Click a tab above the terminal or use **Ctrl+Tab** and **Ctrl+Shift+Tab**. The **+** button opens Boards. The active tab has a bright upper edge. Each computer icon identifies a platform. A mint dot and underline on a background tab mean data has arrived. Red marks a lost connection. Each tab keeps its own socket, terminal mode, screen, cursor, scrollback and unread data. Switching tabs stops any pending paste, login, macro, SEQ playback or session recording. Restart the session log if you need it.

![Two local board sessions](signal-tabs.png)

A long name pauses for 1.2 seconds, slides to show the ending, then holds for 1.4 seconds before repeating. The active tab scrolls automatically. Hover over another tab to read it instead. Only one name moves at a time. Dragging or pointing at a close button pauses the effect. The close targets stay fixed.

![Four local sessions and the MOD Station player](signal-tabs-radio.png)

Drag a tab left or right, or use **Ctrl+Shift+Left/Right** (**Cmd+Shift+Left/Right** on Mac). The **×** on each tab asks before disconnecting that board. Enter cancels. Closing a background tab preserves the active call.

Click **Disconnect** or press **Ctrl+Shift+D** (**Cmd+Shift+D** on Mac) and confirm. **Esc** cancels. Closing the last connected tab returns to Boards. A deliberate disconnect suppresses automatic redial. Terminal function keys still go to the board.

## Shortcuts during a call

Press **Esc** and then a letter. To search from the Esc menu, press **/** or click the search field before typing. Direct shortcuts use **Ctrl+Shift** or **Cmd+Shift** on Mac. Ordinary terminal function keys still go to the board.

| Action | After Esc | Direct shortcut |
| --- | --- | --- |
| Transfer | T or F4 | Ctrl+Shift+X |
| New disk image | N | Ctrl+Shift+N |
| Display a SEQ locally | L | Ctrl+Shift+L |
| Post a SEQ | P | Ctrl+Shift+P |
| Fullscreen | F | Ctrl+Shift+F or Alt+Enter |
| Disconnect | D or F2 | Ctrl+Shift+D |
| Thumbnail | F6 on the selected board | Ctrl+Shift+T |

The square-corners button at the right of the toolbar toggles fullscreen. The transfer control lights up while connected. **BPS** shows the local receive limit. A TCP or TLS connection gives Signal no reliable way to infer the remote modem speed.

Each tab retains up to 20,000 scrolled lines. Use the wheel or **Shift+Page Up/Down**. PETSCII also accepts plain Page Up/Down. **Ctrl+Shift+Home** goes to the oldest retained line. **Ctrl+Shift+End** or **Live** returns to the current screen. Changing column count resets scrollback for that tab.

**Tools → Connection → Session log** saves a timestamped text file. It can contain private text echoed by a board. Check that logging is off before entering sensitive information. **Save screenshot** creates a PNG. **Thumbnail** saves just the terminal area, without the tab bar or controls.

## Sound and scene features

Open **Radio** in the header or terminal, or press **B** in Tools. Select a station with **1–4**. To play a local file, press **O** or choose **5 Local**. See [local music](#local-music). Check the URL, then press **Play radio** or Enter. Selecting another preset lets you switch without closing the player. Esc keeps it playing. The bottom strip shows the station, title when provided, live spectrum, mute, volume and Stop. Click the station to reopen the player. Inside the player use M to mute and Left or Right to adjust volume. Temporary terminal prompts and the soft keyboard may take priority over the strip.

| Preset | Operator | HTTPS audio |
| --- | --- | --- |
| 1 | [Zelerk Chiptune](https://radio.zelerk.com/public/chiptune) | [Stream](https://radio.zelerk.com/listen/chiptune/stream.mp3) |
| 2 | [The SID Station](https://c64radio.com/) | [Stream](https://c64radio.com/listen/the_sid_station/radio.mp3) |
| 3 | [The MOD Station](https://amiga-radio.com/) | [Stream](https://amiga-radio.com/listen/the_mod_station/radio.mp3) |
| 4 | [The DOS Station](https://dosradio.com/) | [Stream](https://dosradio.com/listen/the-dos-station/radio.mp3) |

These are independent third-party stations. Playback shares your IP address and CGTerm’s player identifier with the selected station. It sends no BBS traffic or logins. Signal decodes a short audio buffer locally. Disabling app audio stops an active stream. Pressing Play again starts the radio even after a muted launch and leaves terminal effects muted.

![BBS Radio player](signal-radio.png)

The **ATDT** panel under **Tools → Connection** is a virtual dial-up modem. ATDT was the command for tone dialing. The lights reflect the current session and sound settings. **Hear the handshake** plays a local preview.

**F5 → Audio & startup → Preview dial-up** plays a local 13.5-second simulation. Space starts or stops the preview. Turn on **Simulate dial-up** to hear it before manual calls. **Esc** during typing cancels the call. During the soundtrack it skips ahead to the actual network connection. The number after ATDT is fictional and matches the tones. The real address appears separately. Radio volume drops automatically during dialing.

The soundtrack uses North American call tones and a shortened handshake modelled on [ITU-T V.8](https://www.itu.int/rec/T-REC-V.8-200011-I/en) and [ITU-T V.34](https://www.itu.int/rec/T-REC-V.34-199802-I/en). No modem hardware is required. The simulation has no effect on the board’s transfer rate.

![Modem preview and waveform](signal-modem.png)

**Tools → Scene & radio → War Dialer** or **W** in Tools opens eight fictional 555 lines. Space starts and stops the sequence. Use the arrow keys and Enter or click a line to replay its sound. All responses are synthesized locally. The demonstration makes no calls, opens no network connection and never adds entries to Recent.

### CGTERM.NFO

To open **CGTERM.NFO**, click the CGTerm logo or choose **Tools → Help & app → About CGTerm**. This short disk magazine has English, Swedish and German editions. Click a tab, use the arrows or type a page number. **Space** pauses or resumes the animation. **Esc** returns to the previous view.

| Page | Inside the magazine |
| --- | --- |
| 1 · CGTerm | Original and Scene Edition credits with copper bars and a scrolling greeting. |
| 2 · [Modem](signal-handshake.png) | Why two modems made that sound. **M** plays the local handshake demo. Esc returns to the article. |
| 3 · [BBS](signal-bbs.png) | Handles, PETSCII welcome screens and sysop chat. |
| 4 · [Warez](signal-warez.png) | Crackers, modem traders, the race to upload a release, FILE_ID.DIZ and .NFO files. |
| 5 · [Demoscene](signal-demoscene.png) | Cracktros, tracker musicians and demo competitions, with a rotating cube and animated tracker rows. |

The modem in **Tools** lights CD and OH during an active call. TLS shows the actual transport and SND reflects the sound setting. Offline, **Hear the handshake** opens a simulation without making a call.

The cover story and Night Shift artwork are original illustrations. For more history see [York University Computer Museum on warez boards](https://museum.eecs.yorku.ca/warez_bbs), [Oona Räisänen’s illustrated modem handshake](https://www.windytan.com/2012/11/the-sound-of-dialup-pictured.html), [Art of Coding on cracktros](https://demoscene-the-art-of-coding.net/) and [Assembly’s demoscene retrospective](https://demoscene.assembly.org/).

The logo and platform icons use pixel art. Lists have a plain dark background, with the perspective grid reserved for dialogs. The player, tabs and terminal controls share a palette. The classic menus retain their original style.

![CGTerm scene credits](signal-about.png)

## Desktop shortcuts

| While the desktop is open | Action |
| --- | --- |
| Ctrl+K or Cmd+K | Command search |
| Ctrl+G or Cmd+G | List or gallery in Boards |
| Tab or Shift+Tab | Next or previous view |
| Arrows, Home, End, Page Up, Page Down | Navigate the list |
| F2 | Quick dial when offline, disconnect when connected |
| F10 | Quick dial even during a call |
| F3 | Edit the selected saved board or save a recent call. Inside Edit, F6 opens notes. Ctrl+Enter saves notes. |
| F4 | File transfers |
| F5 | Settings |
| F6 | Manage the selected board’s thumbnail |
| F7 | Files, disk images and SEQ |
| F8 | Classic menu. Press O for the original Options panel. |
| F9 | Manage the selected bookmark’s auto-login |
| F12 | Go directly to the terminal from the desktop |
| Esc | Back out of the current function or clear the search. From Boards, return to a live terminal. Offline, stay in Boards. |
| ? | Open the eight-page guide in Boards or Tools. From a terminal press Esc then ?. |
| Ctrl+I or Cmd+I | Expand or collapse the selected board’s details. |
| Ctrl+N, Ctrl+D, Ctrl+E | Add a board, toggle its favorite or edit its notes. Cmd also works on Mac. |

The desktop is modal. Opening it cancels pending automatic input and pauses the terminal receive loop. While the terminal runs, inactive tabs buffer up to 64 KiB each and then rely on TCP flow control. Telnet negotiation continues in the background. Rendering, transfers and redial wait until you return to the tab. Stay on the active tab during transfers and time-sensitive prompts. An idle board may time out.

## Saved logins and TLS

![Signal auto-login with example values](signal-login.png)

1. Check the board address. If the operator offers **direct TLS**, enter `tls://board.example` in the bookmark host field and set its TLS port separately. In **F2 Quick dial** use `tls://board.example:992`. A TLS address without a port in Quick dial defaults to 992. Signal verifies the certificate and hostname and stops on failure. It does not negotiate STARTTLS or SSH. A normal host or `telnet://` in Quick dial uses plain TCP.
2. On the board card choose **Auto-login → Manage** or press **F9**. Enter the handle, password and two prompt phrases that actually appear on the board. The defaults are examples. Signal waits for the first phrase, sends the handle and Return, then waits for the second before sending the password and Return. Matching ignores case and PETSCII color codes. An unmatched prompt times out after 30 seconds. Boards requiring an initial key, challenge or other sequence may need manual interaction.
3. Use **Tab** to move, **Ctrl/Cmd+U** to clear and **Ctrl/Cmd+V** to paste one value. Each field takes up to 95 printable ASCII characters. A field cannot end in a backslash. **Enter** saves. Replacing a login requires confirmation. Opening F9 again shows blank fields so the existing script stays private. **Forget** removes the login. **Esc** cancels.
4. A bookmarked TLS call can run the saved login after verification. On plain TCP you must answer **Y** each time. **N**, **Enter** and **Esc** leave the session open for manual use. Plain TCP exposes manual and automatic input alike. Opening the desktop cancels any remaining script. Signal stops session capture during auto-login. Restart capture yourself when appropriate.

**Custom scripts** are available under **F9 → Script** (F7 inside Auto-login). Enter the script without a prefix, for example `w:Handle;s:USER;cr;w:Password;s:PASS;cr`. The masked editor also accepts `login=`. Use `w:` to wait for text, `s:` to send, `cr` for Return and `p:500` for a 500 ms pause. Escape a literal semicolon with `\;`. **F9 → Forget** forgets a login while preserving ordinary notes.

The entire login script is held by [macOS Keychain](https://developer.apple.com/documentation/security/keychain-services), [Windows Credential Manager](https://learn.microsoft.com/en-us/windows/win32/api/wincred/nf-wincred-credwritew) or a [Linux Secret Service](https://gnome.pages.gitlab.gnome.org/libsecret/func.password_store_sync.html) provider such as GNOME Keyring. The login reference in the notes file is specific to the profile, transport, host and port. Bookmarks for the same endpoint share one login. Deleting the last bookmark forgets it. Editing its address prompts before removal. Use a separate bookmark to try TLS while retaining a plain TCP entry.

Signal tries to migrate recognized legacy login lines in its own notes at launch. It verifies the new vault entry before rewriting the notes. When migration fails, the old text may remain on disk and that login stays disabled. Unlock the keyring and restart or use **F9 → Restore**. Older entries without bookmarks are protected and held for explicit reactivation. Re-adding a bookmark alone does not enable them. The original CGTerm profile and old backups are untouched. For a failed migration, inspect the affected file locally and avoid sharing it. New logins cannot be saved without a working keyring.

Choose a protected OS account and a locked keyring. The OS or provider determines at-rest protection. Uninstalling Signal retains both the profile and vault entries. Ordinary notes, text macros, captures, thumbnails, screenshots, clipboard history and backups can contain readable text. Never store a password in a macro. Use a different password for each board.

## Board thumbnails

On the first eligible call to a board without a picture, Signal waits for the opening text or artwork to settle and asks in the status bar. **Preview** shows the screen at the time you click. **Ask next time** defers the prompt to another call. **No thanks** dismisses it for this host and port. The prompt records a small local marker and leaves keyboard input and network traffic running. The picture only gets saved after confirmation. The marker is also retained if you leave the prompt or cancel the preview. Use F6 to change your mind.

The prompt uses timing, so a slow or animated board may still be drawing. It requires the status line and is suppressed if automatic input is detected while waiting. The manual controls let you capture a later frame.

![First-screen offer on a local test board](signal-prompt.png)

**From a live session on any platform** — when the welcome screen looks right, click **Thumbnail** on the terminal toolbar or press **Ctrl+Shift+T** (**Cmd+Shift+T** also works on Mac). Check the preview and choose **Save thumbnail** or press Enter. Esc cancels. The image includes the terminal area, excluding tabs and the toolbar. **Session log** records text separately.

**From the directory** — select a board on any directory tab and click its picture or the camera icon. **F6** opens the same controls. **Use screen** is available while connected to that board. On macOS **Choose image** or **O** opens a file picker for PNG, JPEG or BMP images. Signal recognizes its own toolbar in many window screenshots and frames the terminal automatically. Other images fit within the preview. Check the framing before saving.

Each host and port gets one 320 × 200 thumbnail, shared by its bookmark and history entry. Changing the board name preserves it. To restore the computer artwork, open the picture and choose **Remove**, then **Remove thumbnail**. Removing a bookmark leaves its picture in your profile.

Signal only writes a thumbnail when you save it. A thumbnail can show private text from the screen, so check it before saving. Pictures are unencrypted PPM files inside the Signal profile. They stay on your machine and are separate from program updates.

## Disk Studio

![Disk browser with the F6 Split view button beside Back](signal-split-browser.png)

1. Open **Files → Browse or mount disk**. Highlight a D64, D71 or D81 and click **F6 Split view**. This works from a folder or inside an image. If no disk is selected, choose one in each pane.
2. **Copy from** is the source on the left. **Copy to** is the template on the right. Each pane can browse a different folder. Type to filter, click a disk or press **Enter** to open it. Click **Change** to choose another disk. **Tab** or Left and Right changes focus. The mouse wheel scrolls the pane under the pointer.
3. Press **F7 Swap sides** to reverse the direction before adding files. The copy direction always runs left to right, even when you scroll the right pane.

![Two disk directories with different scroll positions and the Swap sides control](signal-split.png)

4. Select a closed PRG, SEQ or USR on the left and press **Space**, click **Copy** or drag the file onto the right pane. The filename follows the pointer. Esc during a drag or releasing outside the pane cancels it. Duplicate names are rejected.
5. Check the right pane and remaining free blocks. **Backspace**, **Ctrl+Z** or **Cmd+Z** undoes up to eight additions. Disk choices stay locked while changes are pending.
6. **Enter** writes a new disk beside the right-hand image, such as `games-copy.d81`. The header shows the intended filename. Existing files are never overwritten. Both originals stay unchanged. When the copy is saved in the folder you started in, the browser selects the new disk. On Unix the destination filesystem must support hard links.
7. **F6** returns to the single-pane browser. **Esc** first clears an active filter. When leaving with unsaved changes, **D** discards the copy and **Esc** keeps editing.

![Dragging a SEQ onto a new D81 after adding a PRG](signal-studio.png)

### Local music

In **Radio**, click **Open music file** or press **O**. You can also choose **5 Local** and press Enter. Search by filename, select a folder or open a MOD, XM, S3M, IT or SID file. The picker starts in Downloads when available and remembers its own folder until you quit. Esc in the picker cancels selection. The disk browser still supports **F5** on a music file.

A tracker module replaces the stream after it loads. The dock displays the filename, volume and visualizer. **M** mutes, arrows change volume and **Esc** leaves playback running. Pick **5 Local** and press Enter to stop a playing file, or choose **1–4** and press Enter to switch to a station.

![A local XM file playing in the Radio panel](signal-local.png)

A local SID opens in the separate VSID player installed beside the configured VICE executable. VSID runs outside the player dock. Files are limited to 16 MiB. VICE and VSID are external applications and are unavailable from the restricted Flatpak package by default.

## Disk images and SEQ files

![Signal Files tab](signal-files.png)

Open **Files** with **F7** from the desktop. Click a row to select, double-click to open, or navigate with the arrow keys and Enter. The wheel moves the selection. Page Up and Page Down switch pages. Backspace goes to the parent folder. In a batch upload, Space toggles a file tag.

Use Home, Downloads, Uploads or SEQ to jump to a configured location. Changing folders clears any batch tags. Inside a disk the inspector reads the allocation map. Each column represents one track, with one square per sector. Cyan marks allocated blocks and orange marks the selected entry’s first sector. This is a snapshot from when the directory was read. Validation can modify the disk. Keep a backup.

![Signal browser showing a local D81 image](signal-browser.png)

![Transfer direction and protocol selection](signal-transfer.png)

- **N** creates a disk. Pick D64, D71 or D81, or press **1**, **2** or **3** in Files. Enter a filename, choose a folder with **Use this folder**, then enter the disk label. The extension follows the selected format. The new image becomes the download target for this session.
- **B** browses and mounts an existing image. Open the image and choose **Use this disk**. **U** returns downloads to the containing folder. **Esc then J** opens the folder settings. Inside an image, **V** validates, **L** changes a file lock, **X** extracts and **I** opens disk information.
- **L** in Files displays a PETSCII SEQ locally. You can choose a local file or open a disk image and select an entry. **P** posts bytes to the connected board after you choose a file and confirm a speed. Check that the BBS is ready first. Esc cancels further sending.
- **S** saves the visible screen as a PETSCII SEQ in a local folder. To add it to a disk, mount that image and use **X** on the saved file in the folder. For an exact visual of an ANSI screen, use **Tools → Save screenshot**.

Use Page Up and Page Down to move between categories in Settings and Tools. **Settings → Audio & startup** controls the terminal bell, optional startup music and simulated dialing. Intro volume applies while the startup intro is playing. Turning audio on after a muted launch opens the audio device immediately.

![Signal preferences in Swedish](signal-settings.png)

The [classic controls checklist](PARITY.md) maps every original command, Options row, configuration setting and launch flag.

## VICE and C64 Ultimate

Press **F7 → B**. [Disk images appear first](signal-images.png) in local folders. **Backspace** or the arrow in the path bar goes up a level. Save dialogs keep **Use this folder** first. The list recognizes additional disk formats for sorting, including Amiga ADF and Atari ATR. CGTerm can browse the contents of D64, D71 and D81. Names inside these images use the C64 bitmap font and the original PETSCII bytes.

### Local media and VICE

**F8** asks before opening D64, D71, D81, G64, T64, TAP, PRG or P00 in [VICE](https://vice-emu.sourceforge.io/vice_2.html) with the emulator’s `-autostart` option. Set the full path to x64sc or x64 under **Settings → Devices & sessions → VICE emulator**. Clear it with Ctrl+U and save to try the standard paths. Only open trusted software.

**Try a program inside a disk.** Open a D64, highlight a closed PRG and choose **F8 VICE** or **F9 C64**. You can also use those keys on the image itself from the parent folder. Downloads never launch or transfer automatically.

![A selected program inside a D64 with VICE and C64 actions](signal-member.png)

- **F8 inside a disk** confirms the selected PRG and starts VICE with the disk attached read-only so other files are still available. VICE needs an unambiguous program name. If it contains wildcard characters, special PETSCII graphics or unsupported punctuation, extract the file with **X** and open the resulting PRG.
- **F9 inside a disk** reads only the selected entry for transfer. It checks the raw name, file type, first track and sector, block count and end of the chain. CGTerm prepares the upload in memory without writing out the original disk or extracting to a local folder. A regular PRG offers **Load only** and **Load and run**. Use the full disk for programs that load other files.
- SID and MOD playback uses the file suffix or a recognized music header, including PSID and RSID. A native C64 music program stored as an ordinary PRG remains a program. SEQ and USR data and PRGs outside the direct load size range are sent on a newly built one-file disk. Pick drive A or B and read the file from that disk on the C64. To use relative files or other special entries, mount the original image instead.

### Finding a device and sending files

- **Files → Check C64 link** or **Settings → Devices & sessions → C64 Ultimate** checks the REST version. Compatible Ultimate firmware exposes the [HTTP API](https://1541u-documentation.readthedocs.io/en/latest/api/api_calls.html) from 3.11. The network password option arrived in 3.12. Enter the device’s private IPv4 address, with a port if needed. The password is masked and only the address is saved after a successful check. Use a trusted LAN. HTTP sends passwords and files in clear text. A stock C64 needs compatible hardware.
- **F5 Find C64s** in the Ultimate dialog sends one local [Ultimate Ident request](https://1541u-documentation.readthedocs.io/en/master/howto/discovery.html) and listens for two seconds. It sends neither a password nor a file. Choose among up to 32 replies by hostname, model and IPv4 address. Use the arrows and Enter or click a row. A selection fills in the address, clears any typed password and returns to the check. **Esc** cancels. Selecting a result does not authenticate it.
- Allow local network access if your OS asks. Use the same LAN, check that Ultimate Ident Service is enabled under Network Settings and check firmware compatibility. If broadcasts cannot reach the device, enter its private IPv4 address directly. The last successfully checked address is remembered. The list is temporary.
- **F9** in the browser opens the device check. After a successful check, review the target and file. Choose with Left or Right, then press **F9** again or click **Send to C64**. Esc backs out before sending. Cancellation after sending cannot undo a delivered request. If the device times out, check it before retrying.
- D64, D71, D81, G64 and G71 replace the disk in drive A or B in read-only mode. PRG resets the machine and defaults to loading only. **Load and run** also executes the program. SID and MOD start playback on the Ultimate. Save work beforehand. The file cap is 8 MiB, or 65,538 bytes for PRG.

![Ultimate device check](signal-ultimate.png)

![Two simulated Ultimates in the device picker](signal-discovery.png)

## Language and keyboard

Choose **Settings** and use left and right to change a value. These settings are independent.

- **Interface language** changes the desktop and toolbar between English, Swedish and German. Signal Help uses the selected language. Some status messages, technical terms and the classic F8 menus remain in English. Board text comes from the remote computer.
- **Keyboard** offers the default and platform-specific US and Swedish C64 profiles, plus other bundled and user-installed .kbd files. Normal typing follows the host layout. Left Alt works as Commodore. See the [keyboard guide](../assets/KEYBOARD-PROFILES.md) for the mapping format. Its user-folder examples refer to classic CGTerm.
- **C64 character set** selects US/UK, Swedish or German glyphs. PETSCII is a limited character set. Localized characters depend on the remote system and some mappings are approximations.
- **Tools → Connection → Test keyboard** shows the generated PETSCII byte in hexadecimal and decimal locally. Try Tab for RUN/STOP (`$03`) or Shift+Home for CLR (`$93`). Esc exits the test. The test never transmits keystrokes.

![The Tools categories](signal-tools.png)

![Signal keyboard guide](signal-help.png)

## Build and verification

Build with SDL 1.2 or sdl12-compat, libopenmpt and libcurl. Linux also needs libsecret development files, pkg-config, CA certificates and a Secret Service provider for saving credentials. macOS uses the system Security framework. The inventory and TLS tests use Python 3. The TLS fixture also needs the OpenSSL command-line tool. Font and icon assets are included. Run these commands from the root of the Signal copy.

```sh
make
make test test-tls
CGTERM_STRESS=1 make test-signal
```

The optional `make test-radio-live` contacts all four radio streams. `CGTERM_LIVE_RADIO=1 make test-orbit` also tests Play with a muted launch and two loopback calls. Both use a dummy audio device. The default `make test-ultimate` uses loopback HTTP and UDP fixtures for media, errors, password handling and discovery. It does not broadcast to your LAN. Physical Ultimate hardware and a real audio output need a separate check.

The standard suites use a fake credential store, disposable profiles and local sockets. To exercise your OS credential service, `make test-vault` writes, reads and deletes temporary test items with random identifiers. On macOS and Linux it also checks migration and replacement in an isolated profile. The OS may ask you to unlock the keyring.

On Linux the additional sanitizer checks are reproducible with the following commands.

```sh
make test-asan
san="-fsanitize=address,undefined -fno-omit-frame-pointer"
CGTERM_STRESS=1 make test-signal OBJDIR=build/sansignal \
  CFLAGS="-O1 -g -Wall $san" SAN="$san" HARDEN_CFLAGS="-fPIE -U_FORTIFY_SOURCE"
```

| Target | Packaging command |
| --- | --- |
| macOS with Homebrew dependencies | `bash scripts/package-macos.sh --signal` |
| Windows from a Unix build host with i686 MinGW-w64, CMake, NSIS, Python 3 and 7-Zip | `bash scripts/cross-compile-win.sh && python3 scripts/package-signal-windows.py` |
| Debian with dpkg-dev and desktop-file-utils | `bash scripts/package-signal-linux.sh` |

See the [beta release notes](https://github.com/unbreached/CGTerm-3.0/releases/tag/v3.1.0-beta.2) for the tested platforms and known limitations.
