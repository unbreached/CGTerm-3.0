# Signal 3.1.0-beta.2 test guide

Local preview built 20 December 2026 on the `develop/signal-next` branch. The public beta.1 release and the stable 3.0.9 packages are separate.

## A ten-minute tour

1. Start **CGTerm Signal**. Press **Cmd+G** on Mac or **Ctrl+G** elsewhere. Search for a board. Try Shift+Right and the arrow keys, then switch to the list again. Check that the selected board is still visible.
2. Open **Cmd+K** or **Ctrl+K**. Search for “theme” in English or “tema” in Swedish. Try Workbench and Amber CRT. Restore Signal with the arrow keys.
3. Go to **Settings → Devices & sessions → Back up library**. Pick a new filename in an existing folder. In **Restore library**, choose Review. Existing addresses should show zero new entries for a fresh backup. Esc cancels before merging.
4. Highlight a test D64 and press **F6**. Pick a D71 or D81 in another folder on the right. Scroll each pane, then press **F7** twice to test swapping. Drag a PRG onto the right disk title. Start another drag and press Esc before releasing. Add a SEQ with Space. Undo once. Save and open the new copy. Confirm that only the PRG was added and both originals are unchanged.
5. Choose **Radio → Open music file** or press **O**. Play an XM or MOD, reopen the picker and cancel. Check mute and volume. Switch to a station with **1–4** and Enter. Test **5 Local** with a SID if VSID is installed.
6. Call a board you trust. Choose **New tab** when opening a second one. Check each tab’s terminal mode and scrollback. Close a tab with × and first cancel, then confirm. Make sure the other connection remains usable.
7. With no private text on screen, try **Tools → Sessions & macros → Session replay**. Record a public menu, press Esc and play it back. Seek with the arrows and clear the clip.
8. Enable **Remember open tabs** in Settings if you want to test recovery. Quit with a bookmarked tab open. On the next launch, review **Resume saved tabs**. Reconnect manually and disable the preference to remove the snapshot.
9. Press **F11** on the desktop. Compare the installed, stable and beta versions. Press **A** to disable the startup check, close the app and reopen it. The comparison should be empty until you choose **Check now**. Re-enable the check with **A**.

The normal macOS and Linux app uses the current Signal profile at `~/.cgterm-signal`. Windows uses `%APPDATA%\CGTerm Signal`. A separate source checkout does not isolate a profile. Avoid running two versions against the same profile at once. The Flatpak profile is separate. A library backup is unencrypted and deliberately excludes notes, credentials and macros. Preserve the profile separately before a migration.

## Split view build

The `beta2-split` build adds independent disk browsing to the previous fixes. The automated test selects a D64 in the folder view, opens a D71 in a subfolder, scrolls the right pane, swaps sides and copies a USR file into a new D64. It reopens the copy and the original to verify that the change appears only in the copy. A second test covers D64 to D81 drag and drop. A pending edit blocks swapping, and the discard dialog lets you return to editing. The macOS regression, stress and sanitizer runs passed. The Mac app launched with a fresh test profile and the Windows installer passed the 69-file extraction check. A native Windows test and a new Linux build remain pending for this revision.

## Follow-up build

The `beta2-fix` build adds the Updates shortcut, launch check, music picker and extended Disk Studio drop target. The Mac app and Windows installer were rebuilt separately. The Linux package checks below refer to the earlier beta.2 build.

The SDL tests replayed pointer and keyboard events on temporary D64 and D81 images. They checked drops on the header and body, cancellation, focus loss, undo, duplicates and the saved image. The music test decoded a bundled XM on a dummy device and verified the path handed to a stand-in VSID executable. Test with a physical mouse and real SID audio on the target machine. The macOS Signal suite passed with AddressSanitizer and UndefinedBehaviorSanitizer, including 100 view cycles. The Windows build was cross-compiled and its installer contents verified. A Windows desktop run is pending.

## Checks performed locally

| Area | Evidence and limits |
| --- | --- |
| macOS | Apple silicon. Classic, Signal, TLS and stress tests passed. The ZIP was extracted outside the source tree. App signature and original icon checked. It rendered a 960 × 672 preview with a fresh profile. DMG passed image verification. This local build requires macOS 26.0 or newer because of its bundled libraries. Ad hoc signature only. |
| Windows | Cross-compiled 32-bit portable ZIP and per-user NSIS installer. Verified all 69 packaged files after extraction. Unsigned. A new Windows-hosted CI test covers silent setup, launching, reinstalling and uninstalling. A native run is pending. |
| Debian 12 | ARM64 installation, launch and uninstall passed. The profile remained. ASan and UBSan suites ran on ARM64. The x86-64 package was extracted and its binary launched with QEMU. The rendered previews matched. |
| AppImage | Experimental. ARM64 extract-and-run and the x86-64 extracted payload under QEMU matched Debian previews. Normal FUSE mounting and other distributions need testing. The bundles rely on host glibc, libcurl, libsecret, X11 and audio runtimes. |
| Flatpak | Experimental beta branch using Freedesktop 25.08. ARM64 installed, launched in Flatpak and uninstalled. x86-64 payload tested under QEMU with its runtime libraries. Both matched Debian previews. The loader printed symbol version warnings for curl and ncurses libraries. Test networking, keyring access, display and sound before distribution. External VICE and VSID are outside the sandbox. |
| Radio and updates | Four streams decoded. Starting radio with two loopback connections and startup sound disabled produced audio samples on a dummy device. A background GitHub check recognized beta and stable tags. A fresh launch with the preference disabled stayed idle. No speaker or headphone listening test. |
| Terminal and files | Tests include 15 profiles, 20,000 scrollback rows, 100 desktop view cycles, background Telnet, thumbnails, disk copy and undo, damaged backups, session replay and transfer history. Hardware checks use fixtures. Real C64 Ultimate, physical keyboards and a full human BBS session still need testing. |

The final two-minute test passed 480 tab checks and verified 61,440 incoming bytes. The separate 24-hour loopback run started on the transport revision `5a70eba`. It checks four tabs with distinct payloads and replies, without real boards, radio or file transfers. Its result is pending. Running time and a clean short test do not establish that the full duration passed.

## Reproduce the checks

```sh
CGTERM_STRESS=1 make test test-signal test-tls
make test-soak
CGTERM_SOAK_SECONDS=86400 make test-soak
```

The two soak commands run the same check for two minutes and one day respectively. Default regression tests use temporary profiles. Use `make test-radio-live` to contact the four stations, or `CGTERM_LIVE_RADIO=1 CGTERM_TEST_RELEASE_FEED=1 make test-orbit` to exercise live radio during two local sessions and read the GitHub release feed.

### Packaging

- macOS uses `bash scripts/package-macos.sh --signal` and `bash tests/macos-bundle.sh`. With a Developer ID installed, set `CGTERM_SIGN_IDENTITY` to its signing identity. Setting `CGTERM_NOTARY_PROFILE` to a configured Keychain profile additionally submits the app and DMG to Apple and staples tickets. These optional paths have not been tested with production credentials.
- Windows uses `bash scripts/cross-compile-win.sh`, then `python3 scripts/package-signal-windows.py`. Optional signing on a Windows build machine requires the Windows SDK signtool, an installed certificate, its thumbprint in `CGTERM_WINDOWS_CERT_SHA1` and an HTTPS timestamp service in `CGTERM_TIMESTAMP_URL`. This signs the Signal executable and installer. Verify the signed package on Windows before distribution.
- Debian uses `bash scripts/package-signal-linux.sh`. Build the extras from that exact .deb on Debian 12 with the target libraries installed. Install patchelf and desktop-file-utils. For AppImage add squashfs-tools and curl. For Flatpak add flatpak and librsvg2-common and install the matching Freedesktop Platform 25.08 user runtime.
- Run `bash scripts/package-linux-extras.sh appimage` or `bash scripts/package-linux-extras.sh flatpak`. Set `ARCH` to amd64 or arm64 for a cross-package. The AppImage script checks the pinned [Type 2 runtime](https://github.com/AppImage/type2-runtime) and license before assembly. The Flatpak export needs a host that allows normal sandboxed icon validation. The app requests X11, shared memory, audio, network access, the Secret Service, Downloads and a persistent profile. See [Flatpak manifest guidance](https://docs.flatpak.org/en/latest/manifests.html).
- For a local Flatpak test, install the matching runtime, then run `flatpak install --user ./CGTerm-Signal-aarch64.flatpak` or choose the x86_64 file. Start with `flatpak run se.cgterm.Signal`.

After packaging, run `make signal-dist` in the Git checkout to prepare the source archive, website kit and SHA-256 manifest. The command packages committed sources and hashes the desktop files in dist. Use a fresh build directory for each candidate.

Use the [Signal issue form](https://github.com/unbreached/CGTerm-3.0/issues/new?template=signal-beta.yml) for public feedback once this branch is published. Remove account data from screenshots. Keep session logs, screen recordings and backup files private.
