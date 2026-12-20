#!/usr/bin/env bash
# Package the already tested Debian binary. No root privileges or uploads.
# Run on Debian 12 with the target architecture's runtime libraries installed.
set -euo pipefail
cd "$(dirname "$0")/.."
format=${1:?Choose appimage or flatpak}
arch=${ARCH:-$(dpkg --print-architecture)}
case "$arch" in
  amd64)
    cpu=x86_64
    asset=657374641
    digest=617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46
    ;;
  arm64)
    cpu=aarch64
    asset=657373827
    digest=9a72a744d221576c9347ec074243acc5c3c7568896b12714e0e82e9f0bf47900
    ;;
  *) echo "Unsupported architecture $arch" >&2; exit 2 ;;
esac
out="$PWD/dist/CGTerm-Signal-$cpu"
pkg="$PWD/dist/CGTerm-Signal-$arch.deb"
test "$(dpkg-deb -f "$pkg" Architecture)" = "$arch"
test "$(dpkg-deb -f "$pkg" Package)" = cgterm-signal
mkdir -p build
work=$(mktemp -d "$PWD/build/linux.XXXXXX")
trap 'rm -rf "$work"' EXIT
dpkg-deb -x "$pkg" "$work/unpack"
base="$work/unpack/usr"
app="$base/lib/cgterm-signal"
mkdir -p "$app/lib"
docs="$base/share/doc/cgterm-signal"
bundle_lib() {
  local lib="$1" package="$2"
  install -m644 "/usr/lib/$cpu-linux-gnu/$lib" "$app/lib/$lib"
  install -m644 "/usr/share/doc/$package/copyright" "$docs/$package-copyright"
  patchelf --set-rpath '$ORIGIN' "$app/lib/$lib"
}
bundle_lib libSDL-1.2.so.0 libsdl1.2debian
bundle_lib libopenmpt.so.0 libopenmpt0
bundle_lib libcaca.so.0 libcaca0
patchelf --set-rpath '$ORIGIN/../lib' "$app/bin/cgterm-signal"
case "$format" in
  flatpak)
    # Freedesktop provides curl, codecs, libsecret, X11 and PulseAudio.
    id=se.cgterm.Signal
    branch=25.08
    platform=org.freedesktop.Platform
    flatpak info --user --arch="$cpu" "$platform//$branch" >/dev/null
    # Package prebuilt files only. No compiler or writable SDK is needed.
    flatpak build-init --arch="$cpu" "$work/app" "$id" "$platform" "$platform" "$branch"
    mv "$base"/{bin,lib,share} "$work/app/files/"
    share="$work/app/files/share"
    icon="$share/icons/hicolor/scalable/apps"
    mv "$icon/cgterm-signal.svg" "$icon/$id.svg"
    mv "$share/applications/cgterm-signal.desktop" "$share/applications/$id.desktop"
    sed -i "s/^Icon=.*/Icon=$id/" "$share/applications/$id.desktop"
    desktop-file-validate "$share/applications/$id.desktop"
    flatpak build-finish --command=cgterm-signal --share=network --socket=x11 \
      --share=ipc --socket=pulseaudio --talk-name=org.freedesktop.secrets \
      --persist=.cgterm-signal --filesystem=xdg-download "$work/app"
    flatpak build-export --arch="$cpu" "$work/repo" "$work/app" beta
    flatpak build-bundle --arch="$cpu" "$work/repo" "$work/Signal.flatpak" "$id" beta
    mv "$work/Signal.flatpak" "$out.flatpak"
    ;;
  appimage)
    bundle_lib libslang.so.2 libslang2
    bundle_lib libmpg123.so.0 libmpg123-0
    bundle_lib libvorbis.so.0 libvorbis0a
    bundle_lib libvorbisfile.so.3 libvorbisfile3
    bundle_lib libogg.so.0 libogg0
    # AppImage/type2-runtime fedfad51acc2860b2916a1eef32ba4a500ff31ef.
    # An offline cache may contain runtime-aarch64, runtime-x86_64 and runtime-LICENSE.
    cache="${APPIMAGE_CACHE:-$PWD/build/runtimes}"
    mkdir -p "$cache"
    fetch_checked() {
      local dest="$cache/$1" hash="$2" src="$3"
      if [ ! -f "$dest" ]; then
        curl -fsSL --max-time 60 --proto '=https' --proto-redir '=https' \
          -H 'Accept: application/octet-stream' "$src" -o "$work/download"
        echo "$hash  $work/download" | sha256sum -c -
        mv "$work/download" "$dest"
      fi
      echo "$hash  $dest" | sha256sum -c -
    }
    fetch_checked "runtime-$cpu" "$digest" "https://api.github.com/repos/AppImage/type2-runtime/releases/assets/$asset"
    fetch_checked runtime-LICENSE aa154fc9070614bbe7921f89db11efd1dba7a1f3a41685958110e2230f9c0ca1 \
      https://raw.githubusercontent.com/AppImage/type2-runtime/fedfad51acc2860b2916a1eef32ba4a500ff31ef/LICENSE
    install -m644 "$cache/runtime-LICENSE" "$docs/appimage-copyright"
    dir="$work/Signal.AppDir"
    mkdir "$dir"
    mv "$base" "$dir/usr"
    ln -s usr/bin/cgterm-signal "$dir/AppRun"
    ln -s usr/share/icons/hicolor/scalable/apps/cgterm-signal.svg "$dir/cgterm-signal.svg"
    ln -s usr/share/applications/cgterm-signal.desktop "$dir/cgterm-signal.desktop"
    ln -s cgterm-signal.svg "$dir/.DirIcon"
    mksquashfs "$dir" "$work/fs" -quiet -no-progress -noappend -all-root -comp gzip
    cat "$cache/runtime-$cpu" "$work/fs" >"$work/Signal.AppImage"
    chmod 755 "$work/Signal.AppImage"
    mv "$work/Signal.AppImage" "$out.AppImage"
    ;;
  *) echo "Choose appimage or flatpak" >&2; exit 2 ;;
esac
