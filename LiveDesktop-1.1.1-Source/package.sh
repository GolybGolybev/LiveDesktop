#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
./build.sh
src=LiveDesktop-Source.zip
bin=LiveDesktop-Portable-x64.zip
stage=$(mktemp -d "$PWD/build/release.XXXXXXXX")
mkdir -p "$stage/LiveDesktop"
zip -q -r "$stage/$src" README.md UPDATE-RU.txt LICENSE licenses docs src tests .github vendor/ffmpeg-7.1.6.tar.xz Makefile build.sh ffmpeg.sh package.sh .gitignore
cp "$stage/$src" dist/LiveDesktop.exe README.md LICENSE "$stage/LiveDesktop/"
cp -r docs licenses "$stage/LiveDesktop/"
(
  cd "$stage"
  zip -q -r "$bin" LiveDesktop
  unzip -tq "$bin"
  unzip -tq "$src"
)
cp "$stage/$bin" "$stage/$src" dist/
(
  cd dist
  sha256sum LiveDesktop.exe "$bin" "$src" > SHA256SUMS.txt
  sha256sum -c SHA256SUMS.txt
)
