#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"/..
mkdir -p build/fixtures
cd build/fixtures
synthetic() {
 ffmpeg -y -loglevel error -f lavfi -i "testsrc2=size=1280x720:rate=60" \
   -f lavfi -i "sine=frequency=440:sample_rate=48000" -t 1.6 "$@"
}
synthetic -c:v libx264 -preset ultrafast -g 24 -bf 2 -c:a aac "Тест 60.mp4"
synthetic -c:v libvpx-vp9 -deadline realtime -cpu-used 8 -c:a libopus check.webm
synthetic -c:v mpeg4 -q:v 5 -c:a pcm_s16le check.avi
ffmpeg -loglevel error -y -i 'Тест 60.mp4' -c copy check.mkv
ffmpeg -loglevel error -y -i 'Тест 60.mp4' -c copy check.mov
printf 'CORRUPTED' > bad.mp4
ffmpeg -y -loglevel error -f lavfi -i "color=c=0x5C3299:s=3840x2160:r=60:d=2" \
 -vf "drawbox=x=326:y=882:w=1200:h=800:c=0xCE4C94:t=fill" -c:v libx264 -preset ultrafast -threads 2 -g 60 uhd.mp4
