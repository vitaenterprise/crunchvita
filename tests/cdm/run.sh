#!/bin/sh
# Cargador del CDM en Linux ARM con QEMU. Hacen falta arm-linux-gnueabihf-g++ y qemu-arm.
# GNU ld no genera RELR para ARM: esa parte solo la prueba el módulo real.
# Si está cdm-local/libwidevinecdm.so, también carga el módulo real.
set -e
cd "$(dirname "$0")/../.."
[ -f "$HOME/.local/opt/arm-linux/entorno.sh" ] && . "$HOME/.local/opt/arm-linux/entorno.sh"
command -v qemu-arm >/dev/null && command -v arm-linux-gnueabihf-g++ >/dev/null || { echo "cargador: SALTADO, falta el compilador ARM o QEMU"; exit 0; }
b=$(mktemp -d); trap 'rm -rf "$b"' EXIT
G="arm-linux-gnueabihf-g++ -std=c++17 -O1 -Wall -Wextra -Wno-cast-function-type"
$G -shared -fPIC -static-libstdc++ -static-libgcc -Wl,--hash-style=sysv -Wl,-z,noseparate-code tests/cdm/ensayo.cpp -o "$b/ensayo.so" & p1=$!
$G -rdynamic tests/cdm/carga.cpp cdm/elf.cpp cdm/zona_linux.cpp -o "$b/carga" -ldl -lpthread & p2=$!
# El módulo usa time_t de 32 bits; Ubuntu compila con 64 si no se le dice.
$G -U_TIME_BITS -D_TIME_BITS=32 tests/cdm/capa.cpp cdm/glibc.cpp cdm/svc.cpp cdm/elf.cpp cdm/zona_linux.cpp -o "$b/capa" -lpthread & p3=$!
wait $p1; wait $p2; wait $p3
real=cdm-local/libwidevinecdm.so; [ -f $real ] || real=
timeout 60 qemu-arm -L "$QEMU_LD_PREFIX" "$b/carga" "$b/ensayo.so" $real
timeout 60 qemu-arm -L "$QEMU_LD_PREFIX" "$b/capa"
