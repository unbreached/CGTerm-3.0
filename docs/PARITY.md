# CGTerm 3.0 controls in Signal

This is a guide to the classic controls and the additional Signal commands. The table covers the CGTerm terminal. CGChat and CGEdit are separate applications.

From the terminal, **Esc** opens Signal and the next letter runs a command. Press **/** to search, or click the search field. **Tab** changes views. Use Page Up and Page Down to switch Settings sections and left or right to change a value. **F8** still opens the original menu and **F8 → O** opens its Options panel. On Macs with media keys, hold Fn for function keys.

## All 27 classic commands

| Key | Classic command | Where to find it in Signal |
| --- | --- | --- |
| B | Bookmarks | Boards → All, [+] to add, F3 to edit and Delete to remove. Inside Edit, F6 opens notes. F9 opens Auto-login with Script, Forget or Restore. |
| D | Connect or disconnect | Boards, F10 Quick dial, F2, Tools or the terminal Disconnect button. Ctrl+Tab switches calls. |
| R | Reconnect | Tools → Connection → Reconnect |
| Y | History and redial | Boards → Recent, or F8 → Y for the original picker |
| T | Transfer | F4, Tools → Connection → Transfer or the terminal toolbar |
| J | Set paths | Settings → Transfers & folders |
| U | Unjoin disk image | Files → Unmount disk |
| N | New disk image | Files → New disk image. Press 1, 2 or 3 for D64, D71 or D81. |
| L | Load SEQ | Files → Load SEQ file for local display |
| P | Post SEQ | Files → Post SEQ to BBS while connected |
| S | Save screen | Files → Save screen as SEQ |
| I | Screenshot | Tools → Connection → Save screenshot writes a PNG |
| Z | Font settings | Settings → Menu and intro fonts |
| W | Upper or lowercase | Settings → Language & input → C64 letter case |
| G | Terminal mode | Settings → Terminal → Terminal mode. Each bookmark can also select a mode. |
| X | Copy screen text | Tools → Connection → Copy text or the terminal toolbar |
| E | Local echo | Settings → Local echo |
| F | Fullscreen | Settings → Display → Fullscreen, the toolbar or Alt+Enter |
| K | Keyboard layout | Settings → Language & input → Keyboard. Test keyboard is under Tools → Connection. |
| H | Charset | Settings → C64 character set |
| M | Oldskool mode | Settings → Simulate dial-up |
| C | Record keys | Tools → Macros → Record macro in PETSCII. Choose again to stop. |
| V | Play recording | Tools → Macros → Play macro |
| A | Abort playback | Tools → Macros → Stop macro or SEQ |
| ? | Help | Tools → Help & app → Help |
| O | Options | F5 for Settings. F8 → O opens the original panel. |
| Q | Quit | Tools → Help & app → Quit CGTerm. A live call requires confirmation. |

Signal has dedicated controls for board editing, file selection, disk images, transfers, macros and help. The optional F8 menu keeps the classic workflows available. F4 retains XMODEM, XMODEM CRC, XMODEM 1K, Punter, Rainbow, Multi Punter and ZMODEM. The file selector retains navigation, tagging, create folder, rename, delete, F2 to save the current path for uploads and downloads, V to validate a disk, L to lock or unlock a disk entry, X to extract or insert, and I for disk info and rename. Validate can modify a disk. Keep a backup of important images.

## All 13 Options controls

| F8 → O key | Signal control | Saved setting |
| --- | --- | --- |
| S | Settings → Audio & terminal bell | `sound` |
| + / − | Settings → Intro music volume | `musicvolume` |
| D | Settings → Send delay | `senddelay` |
| R | Settings → Receive speed | `receivedelay` |
| Z | Settings → Zoom | `zoom` |
| L | Settings → Status line & toolbar | `statusline` |
| A | Settings → Auto-start ZMODEM | `autozmodem` |
| T | Settings → Transfer log | `transferlog` |
| C | Tools → Session log or the terminal toolbar | `logfile` can set a startup capture path. The current recording is a session action. |
| E | Settings → Local echo | `localecho` |
| 8 or 4 | Settings → Columns | `columns` |
| W | Settings → Window scaling | `smoothscale` |
| M | Settings → Text macros | `macro0` through `macro9` |

ANSI always uses 80 columns. PETSCII supports 40 and 80. The display can limit zoom. Changes to scaling filters and enabling audio after starting with sound off may require a restart. The terminal toolbar and first-screen offer are hidden with the status line. The thumbnail shortcut still works.

## Configuration and launch options

The Options table and the following groups cover the 33 named keys and all 10 numbered text macro slots. A few defaults are file or command-line settings. Signal adds `language` with `en`, `sv` and `de`. The C64 ROM and keyboard are independent.

| Keys | Use |
| --- | --- |
| `host`, `port`, `reconnect` | Optional startup destination and retry delay in seconds. A configured host can cause a call at launch. Settings → Auto-reconnect includes an off choice. |
| `bookmarkfile`, `bookmark` | Alternative bookmark path and legacy entries. Inline entries migrate to the bookmark file. |
| `keyboard`, `charset`, `case`, `termmode` | Keyboard profile, C64 ROM, initial case and PETSCII or ANSI |
| `xferdir`, `dldir`, `seqdir`, `screendir` | Upload, download, SEQ save and PNG directories under Settings → Transfers & folders |
| `lastprotocol`, `lastdirection` | Remembered transfer choices |
| `titlefont` | Signal uses JetBrains Mono for interface labels by default (`mono`). An explicit `inter` retains proportional labels. The terminal profile still selects its own bitmap font. |
| `fullscreen`, `splash`, `splashfont`, `menufont`, `modem` | Fullscreen, startup intro, classic fonts and modem simulation |
| `debug` | Diagnostic logging, also available with `-b` |

The terminal accepts all 12 original flags, followed by optional `host [port]`.

| Flags | Function |
| --- | --- |
| `-4`, `-8`, `-z zoom`, `-f` | 40 columns, 80 columns, zoom, fullscreen |
| `-k path`, `-l`, `-s` | Keyboard profile, local echo, sound off |
| `-r seconds`, `-d milliseconds`, `-o path` | Reconnect delay, send delay, session log |
| `-b`, `-V` | Debug mode and version |

## Intentional differences

- Signal opens Boards offline by default. Choose **Tools → Scene & radio → Classic startup screen** to see the offline artwork, or enable **Settings → Startup intro** for the opening sequence.
- On macOS and Linux, Signal uses `~/.cgterm-signal/.cgtermrc` and a custom keyboard folder at `~/.cgterm-signal/.cgterm-kbd/`. Windows uses `%APPDATA%\CGTerm Signal\cgterm.cfg` and `cgterm-kbd` in the same profile, with a user-profile fallback.
- Classic settings, credentials, notes, history and bookmarks stay in the original profile. To carry over chosen settings, copy only the desired lines into the Signal configuration with the application closed. An explicit `bookmarkfile` can point at shared data, so use a separate copy when experimenting. `CGTERM_SIGNAL_SYSTEM_CONFIG=1` opts into reading the installation's shared `cgterm.cfg` before the Signal user file. Check for automatic dialing or logging before opting in.
- Live thumbnail capture works through the shared SDL terminal. The external image picker is macOS-only. The desktop and toolbar have English, Swedish and German text. Some controls still open the classic dialogs.
- Opening the desktop pauses terminal input and cancels pending automatic input. The first-screen prompt alone leaves the session running. Quick dial skips saved login scripts. Address edits never move a saved login. Removing the last bookmark for a host, transport and port also forgets the login.

## How the comparison is checked

`make test-parity` checks the classic menu and input handlers, file selector, transfer and bookmark shortcuts, Options controls, configuration names and command-line flags against a fixed inventory. `make test` exercises the config reader including all named keys and a write/read pass for every macro slot. `make test-signal` adds SDL interactions and local socket tests. The checks include disk creation and reopening, declining overwrite, mounting, saving a screen, loading a SEQ from a folder and a disk, cancelling and posting to a local receiver, thumbnail controls, status visibility, and changing the same preference from both interfaces.

The inventory checks availability in source. It does not certify every shortcut on physical keyboards, every setting combination, live BBS compatibility or a native Windows installation.

## Signal beta.3 preview

| Where | Keys | Action |
|---|---|---|
| Desktop | F7, then G | Open Scene Library |
| Scene Library | Tab, F2, F3, F5, F6 | Filter, favorite, edit note, refresh or change folder |
| Disk Studio with two images | M, Ctrl/Cmd+A, Space | Mark a file, toggle all eligible files or copy the batch |
| Disk Studio after copying | Ctrl/Cmd+Z, F2, Enter | Undo an edit, change output name or save a separate disk |
| Terminal | Ctrl/Cmd+F | Search the screen and retained history for the active tab |
| Terminal search | Ctrl/Cmd+C, Enter, Esc | Copy a line, jump or cancel |
| Radio with a local track | PgUp, PgDn, P, R | Previous, next, pause/resume or random track |

See the [Beta 3 preview guide](BETA3.md) for platform differences and limits.

## Signal beta.2 additions

| Context | Command | Result |
| --- | --- | --- |
| Signal terminal and desktop | Ctrl+K or Cmd+K | Command search. This key is reserved by Signal. |
| Boards | Ctrl+G or Cmd+G | List or six-card gallery |
| Gallery | Shift+Left or Right | Change directory tab |
| Files or Radio | F5 in Files, O in Radio | Play a local module or launch external VSID |
| Disk browser, folder or image | F6 | Toggle split view. Tab switches panes. F7 swaps disks. Drag right or press Space to copy. Backspace undoes, Enter saves a new image. |
| Tools → Sessions & macros | Transfer history, Resume saved tabs, Session replay | Local history, manual reconnect and opt-in replay |
| Desktop footer or Tools → Help & app | F11 or Updates | Compare stable and beta tags, check now or disable the launch check |
| Settings → Devices & sessions | Back up library or Restore library | Review an unencrypted .cgtb file and merge new boards without login data |

Signal stores `boardview` as `list` or `gallery`, `uitheme` as 0 through 4, and `tabrecovery` as 0 or 1. Tab recovery defaults to off. The gallery, themes and replay controls are documented in the [Signal guide](SIGNAL.md#new-in-beta-2).

## Signal additions

The Signal desktop adds per-board profiles and favorites, four live tabs, notes, thumbnail management, the radio, the device browser, direct TLS and OS-backed login storage. See [the operating guide](SIGNAL.md). Esc backs out of the current function. F12 explicitly enters the terminal. The file browser assigns F8 to VICE and F9 to the Ultimate link. Those keys retain their separate meanings on Boards and in a live terminal.

Signal saves the directory tab in `boardtab` using one of `all`, `favorites`, `c64`, `amiga`, `atari`, `pc`, `recent`. Removing this key while the app is closed restores the automatic choice of Favorites or All. An unknown value uses the same fallback.

The Signal profile also stores the VICE path in `vice`, the device address in `ultimate` and the optional display effects in `crt`. The latter combines scanlines (1), glow (2) and curvature (4). The device password is never a setting. Existing PETSCII and ANSI bookmark tokens remain supported. A Signal bookmark can store one of the additional [profile tokens](../src/config.c) and an optional favorite marker. The Signal directory holds up to 512 entries. Classic keeps its original 40-entry limit.
