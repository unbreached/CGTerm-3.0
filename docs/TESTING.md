# Signal 3.1.0 test notes

[Download 3.1.0](https://github.com/unbreached/CGTerm-3.0/releases/latest). It is the Beta 2 code with the final version number and shares the Signal profile with both betas, so close a beta before starting it. [3.0.9](https://github.com/unbreached/CGTerm-3.0/releases/tag/v3.0.9) remains available as the last classic-only release.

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

## What the tests cover

The automated Disk Studio tests open a D64 and a D71 in different folders, scroll the right pane, swap sides and copy a USR file. They reopen the saved copy and the original to verify that only the copy changed. Simulated mouse and keyboard events cover D64 to D81 drag and drop, cancellation, focus loss, undo and duplicates. Try these with a physical mouse too.

The music test decodes a bundled XM on a dummy device and checks the path passed to a stand-in VSID executable. Real SID playback needs testing with VSID installed.

The [build workflow](https://github.com/unbreached/CGTerm-3.0/actions/workflows/build.yml) also checks the Windows installer and builds Debian 12 packages on x86-64 and ARM64. Each Debian job installs its package, renders a preview, removes the package and checks that the profile remains.

## Local and CI checks

The table describes the checks made on the Beta 2 build. 3.1.0 is the same code with the final version number. For 3.1.0 the macOS suites were rerun and the macOS and Windows packages rebuilt on the same machine, and the build workflow repeats the Debian, Windows installer and sanitizer checks on every push to `main`.

| Area | Evidence and limits |
| --- | --- |
| macOS | Apple silicon. Classic, Signal, TLS and stress tests passed. The ZIP was extracted outside the source tree. App signature and original icon checked. It rendered a 960 × 672 preview with a fresh profile. DMG passed image verification. This local build requires macOS 26.0 or newer because of its bundled libraries. Ad hoc signature only. |
| Windows | Cross-compiled 32-bit portable ZIP and per-user NSIS installer. Verified all 69 packaged files after extraction. Unsigned. Silent setup, launch, reinstall, uninstall and profile preservation passed on a GitHub-hosted Windows runner. Interactive testing is still welcome. |
| Debian 12 | ARM64 installation, launch and uninstall passed. The profile remained. ASan and UBSan suites ran on ARM64. The earlier x86-64 preview was extracted and launched with QEMU. The rendered previews matched. |
| AppImage | Experimental, separate from the release downloads. ARM64 extract-and-run and the x86-64 extracted payload under QEMU matched Debian previews. Normal FUSE mounting and other distributions need testing. The bundles rely on host glibc, libcurl, libsecret, X11 and audio runtimes. |
| Flatpak | Experimental, separate from the release downloads. Uses Freedesktop 25.08. ARM64 installed, launched in Flatpak and uninstalled. x86-64 payload tested under QEMU with its runtime libraries. Both matched Debian previews. The loader printed symbol version warnings for curl and ncurses libraries. Test networking, keyring access, display and sound before distribution. External VICE and VSID are outside the sandbox. |
| Radio and updates | Four streams decoded. Starting radio with two loopback connections and startup sound disabled produced audio samples on a dummy device. A background GitHub check recognized beta and stable tags. A fresh launch with the preference disabled stayed idle. No speaker or headphone listening test. |
| Terminal and files | Tests include 15 profiles, 20,000 scrollback rows, 100 desktop view cycles, background Telnet, thumbnails, disk copy and undo, damaged backups, session replay and transfer history. Hardware checks use fixtures. Real C64 Ultimate, physical keyboards and a full human BBS session still need testing. |

The final two-minute test passed 480 tab checks and verified 61,440 incoming bytes. The separate 24-hour loopback run on the transport revision `5a70eba` completed on 21 December 2026: 345,600 tab checks and 44,236,800 bytes verified, no failed check. It checks four tabs with distinct payloads and replies, without real boards, radio or file transfers. A repeat run stopped after 16 hours when the test saw a key, mouse or quit event it had not sent. No traffic check had failed at that point and the cause has not been established.

## Reproduce the checks

```sh
CGTERM_STRESS=1 make test test-signal test-tls
make test-soak
CGTERM_SOAK_SECONDS=86400 make test-soak
```

The two soak commands run the same check for two minutes and one day respectively. Default regression tests use temporary profiles. Use `make test-radio-live` to contact the four stations, or `CGTERM_LIVE_RADIO=1 CGTERM_TEST_RELEASE_FEED=1 make test-orbit` to exercise live radio during two local sessions and read the GitHub release feed.

### Packaging

- macOS uses `bash scripts/package-macos.sh` for the classic `CGTerm-3.0-macos.zip`, then `bash scripts/package-macos.sh --signal` and `bash tests/macos-bundle.sh`. With a Developer ID installed, set `CGTERM_SIGN_IDENTITY` to its signing identity. Setting `CGTERM_NOTARY_PROFILE` to a configured Keychain profile additionally submits the app and DMG to Apple and staples tickets. These optional paths have not been tested with production credentials.
- Windows uses `bash scripts/cross-compile-win.sh`, then `python3 scripts/package-signal-windows.py`. Optional signing on a Windows build machine requires the Windows SDK signtool, an installed certificate, its thumbprint in `CGTERM_WINDOWS_CERT_SHA1` and an HTTPS timestamp service in `CGTERM_TIMESTAMP_URL`. This signs the Signal executable and installer. Verify the signed package on Windows before distribution.
- Debian uses `bash scripts/package-signal-linux.sh`. Build the extras from that exact .deb on Debian 12 with the target libraries installed. Install patchelf and desktop-file-utils. For AppImage add squashfs-tools and curl. For Flatpak add flatpak and librsvg2-common and install the matching Freedesktop Platform 25.08 user runtime.
- Run `bash scripts/package-linux-extras.sh appimage` or `bash scripts/package-linux-extras.sh flatpak`. Set `ARCH` to amd64 or arm64 for a cross-package. The AppImage script checks the pinned [Type 2 runtime](https://github.com/AppImage/type2-runtime) and license before assembly. The Flatpak export needs a host that allows normal sandboxed icon validation. The app requests X11, shared memory, audio, network access, the Secret Service, Downloads and a persistent profile. See [Flatpak manifest guidance](https://docs.flatpak.org/en/latest/manifests.html).
- For a local Flatpak test, install the matching runtime, then run `flatpak install --user ./CGTerm-Signal-aarch64.flatpak` or choose the x86_64 file. Start with `flatpak run se.cgterm.Signal`.

After packaging, run `make signal-dist` in the Git checkout to prepare the source archive, website kit and SHA-256 manifest. The command packages committed sources and hashes the desktop files in dist. Use a fresh build directory for each candidate.

The pictures in `docs/` come from the same test program. Build it with `make test-orbit`, then run `build/obj/test_orbit` with `CGTERM_SHOT_DIR` set to an existing folder and the environment `make test-orbit` uses. Three pictures need a live radio stream or an Ultimate on the network and are not produced: `signal-player.png`, `signal-tabs-radio.png` and `signal-discovery.png`.

Use [GitHub Issues](https://github.com/unbreached/CGTerm-3.0/issues) for public feedback. Remove account data from screenshots. Keep session logs, screen recordings and backup files private.
