#!/bin/sh
# Salto dentro de un vídeo en claro hecho aquí con la forma de los de Crunchyroll (854x480, High, dos tercios de imágenes que
# nadie usa como referencia). Sin internet ni cuenta. Uso: sh tests/cdm/salto.sh video.mp4 (lo crea si no existe)
set -e
cd "$(dirname "$0")/../.."
v=${1:?falta la ruta del vídeo}
[ -f "$v" ] || env -u LD_LIBRARY_PATH ffmpeg -v error -f lavfi -i "mandelbrot=s=854x480:r=24000/1001" -t 16 -vf "noise=alls=12:allf=t,format=yuv420p" \
    -c:v libx264 -profile:v high -b:v 735k -g 96 -keyint_min 96 -sc_threshold 0 -bf 8 -x264-params "b-pyramid=strict:open-gop=0:ref=4" \
    -movflags +frag_keyframe+empty_moov+default_base_moof "$v"
. "$HOME/.local/opt/arm-linux/entorno.sh"
b=$(mktemp -d); trap 'rm -rf "$b"' EXIT
arm-linux-gnueabihf-g++ -std=c++17 -O2 -Wall -Wextra -Wno-cast-function-type -U_TIME_BITS -D_TIME_BITS=32 tests/cdm/salto.cpp motor/src/core/fmp4.cpp \
    cdm/anfitrion.cpp cdm/glibc.cpp cdm/svc.cpp cdm/elf.cpp cdm/zona_linux.cpp -o "$b/salto" -lpthread
timeout 100 qemu-arm -L "$QEMU_LD_PREFIX" "$b/salto" cdm-local/libwidevinecdm.so "$v"
