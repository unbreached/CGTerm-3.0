#!/usr/bin/env bash
# Build the Windows TLS transport from a pinned libcurl release using Schannel.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
deps="$root/build/win32-deps"
mkdir -p "$deps"
cd "$deps"
version=8.24.0
archive="curl-$version.tar.xz"
if [ ! -f "$archive" ]; then
  curl -fsSL --proto '=https' --proto-redir '=https' -o "$archive" "https://curl.se/download/$archive"
fi
echo "fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174  $archive" | shasum -a 256 -c -
if [ ! -d "curl-$version" ]; then tar -xf "$archive"; fi
cmake -S "curl-$version" -B curl-win32 \
  -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=i686-w64-mingw32-gcc \
  -DCMAKE_RC_COMPILER=i686-w64-mingw32-windres -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$deps/curl-static" -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON \
  -DBUILD_CURL_EXE=OFF -DBUILD_TESTING=OFF -DBUILD_EXAMPLES=OFF -DBUILD_LIBCURL_DOCS=OFF \
  -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF -DCURL_USE_SCHANNEL=ON -DCURL_USE_OPENSSL=OFF \
  -DCURL_DISABLE_DICT=ON -DCURL_DISABLE_DOH=ON -DCURL_DISABLE_FILE=ON -DCURL_DISABLE_FTP=ON \
  -DCURL_DISABLE_GOPHER=ON -DCURL_DISABLE_IMAP=ON -DCURL_DISABLE_LDAP=ON -DCURL_DISABLE_LDAPS=ON \
  -DCURL_DISABLE_IPFS=ON -DCURL_DISABLE_MQTT=ON -DCURL_DISABLE_POP3=ON -DCURL_DISABLE_RTSP=ON \
  -DCURL_DISABLE_SMTP=ON -DCURL_DISABLE_WEBSOCKETS=ON -DCURL_DISABLE_TELNET=ON -DCURL_DISABLE_TFTP=ON \
  -DCURL_DISABLE_NETRC=ON -DCURL_DISABLE_HSTS=ON -DCURL_DISABLE_HTTP_AUTH=ON \
  -DCURL_DISABLE_PROXY=ON -DCURL_DISABLE_COOKIES=ON -DCURL_DISABLE_ALTSVC=ON \
  -DCURL_USE_LIBPSL=OFF -DCURL_ZLIB=OFF -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF \
  -DUSE_NGHTTP2=OFF -DUSE_LIBIDN2=OFF -DCURL_USE_LIBSSH2=OFF -DCURL_USE_PKGCONFIG=OFF
cmake --build curl-win32 --parallel 4
cmake --install curl-win32
cp "curl-$version/COPYING" curl-static/COPYING
