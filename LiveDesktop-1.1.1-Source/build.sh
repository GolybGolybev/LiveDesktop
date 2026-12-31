#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build dist
F=build/ffmpeg-7.1.6
if [[ ! -f $F/libavcodec/libavcodec.a || ! -f $F/libswscale/libswscale.a || ffmpeg.sh -nt $F/libavcodec/libavcodec.a || ! -f $F/libavformat/libavformat.a || ! -f $F/libavutil/libavutil.a || ! -f $F/libswresample/libswresample.a ]]; then ./ffmpeg.sh; fi
exec make -j"${JOBS:-2}" "$@"
