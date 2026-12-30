#!/bin/sh
# Prueba completa del CDM con internet: vídeo público «Angel One» de Shaka y servidor de licencias de pruebas de Widevine.
# No usa ninguna cuenta. Aparte de tests/run.sh porque descarga 7 MB. Uso: sh tests/cdm/red.sh [carpeta para los MP4]
set -e
cd "$(dirname "$0")/../.."
. "$HOME/.local/opt/arm-linux/entorno.sh"
[ -f cdm-local/libwidevinecdm.so ] || { echo "falta cdm-local/libwidevinecdm.so"; exit 1; }
b=$(mktemp -d); trap 'rm -rf "$b"' EXIT
v=${1:-$b}; mkdir -p "$v"
for f in v-0360p-0750k-libx264.mp4 a-eng-0128k-aac-2c.mp4; do
    [ -f "$v/$f" ] || curl -sSfm 60 "https://storage.googleapis.com/shaka-demo-assets/angel-one-widevine/$f" -o "$v/$f"
done
arm-linux-gnueabihf-g++ -std=c++17 -O2 -Wall -Wextra -Wno-cast-function-type -U_TIME_BITS -D_TIME_BITS=32 tests/cdm/descifra.cpp \
    motor/src/core/fmp4.cpp cdm/anfitrion.cpp cdm/glibc.cpp cdm/svc.cpp cdm/elf.cpp cdm/zona_linux.cpp -o "$b/descifra" -lpthread
prueba() {
    timeout 100 qemu-arm -L "$QEMU_LD_PREFIX" "$b/descifra" cdm-local/libwidevinecdm.so "$v/$1" https://cwip-shaka-proxy.appspot.com/no_auth \
        2>"$b/$1.txt" >/dev/null || { cat "$b/$1.txt"; return 1; }
    grep -q "$2" "$b/$1.txt" && echo "$1: bien" || { echo "$1: MAL"; cat "$b/$1.txt"; return 1; }
}
prueba v-0360p-0750k-libx264.mp4 "^1500 imágenes" & p1=$!
prueba a-eng-0128k-aac-2c.mp4 "2438 cifradas.*suma a7d0472f" & p2=$!
wait $p1; wait $p2
