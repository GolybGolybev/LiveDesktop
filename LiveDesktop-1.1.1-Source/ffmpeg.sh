#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ver=7.1.6
src=vendor/ffmpeg-$ver.tar.xz
if [[ ! -f $src ]]; then
  mkdir -p vendor
  curl -fsSL "https://ffmpeg.org/releases/ffmpeg-$ver.tar.xz" -o "$src"
fi
echo "d1406dea139dba8b99409d78222272fe25fe30cc5dad7e11c70874f45e4ed17f  $src" | sha256sum -c -
mkdir -p build
if [[ ! -f build/ffmpeg-$ver/configure ]]; then tar -xf "$src" -C build; fi
cd build/ffmpeg-$ver
if [[ ! -f ffbuild/config.mak || ../../ffmpeg.sh -nt ffbuild/config.mak ]]; then
  # The FFmpeg 7.x pixel-format lists require both D3D11VA and D3D11VA2.
  ./configure --arch=x86_64 --target-os=mingw32 --cross-prefix=x86_64-w64-mingw32- \
    --enable-cross-compile --disable-autodetect --disable-network --disable-programs \
    --disable-doc --disable-debug --disable-avdevice --disable-avfilter --disable-everything \
    --enable-static --disable-shared --enable-w32threads --enable-d3d11va --enable-protocol=file \
    --enable-demuxer=mov,avi,matroska --enable-parser=h264,hevc,vp8,vp9,mpeg4video,mpegaudio,aac,opus,av1,mpegvideo,ac3 \
    --enable-decoder=h264,hevc,av1,vp9,vp8,mpeg4,mpeg2video,mpeg1video,msmpeg4v2,msmpeg4v3,h263,mjpeg,prores,rawvideo,ffv1,wmv2,wmv3,vc1,cinepak \
    --enable-decoder=aac,aac_latm,mp3,mp3float,mp2,vorbis,opus,flac,alac,ac3,eac3,wmav2,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_f32le,pcm_u8 \
    --enable-hwaccel=h264_d3d11va,hevc_d3d11va,av1_d3d11va,vp9_d3d11va,mpeg2_d3d11va,h264_d3d11va2,hevc_d3d11va2,av1_d3d11va2,vp9_d3d11va2,mpeg2_d3d11va2
fi
make -j"${JOBS:-3}"
