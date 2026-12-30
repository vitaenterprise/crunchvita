#!/bin/sh
# Pruebas en el PC. Uso: sh tests/run.sh
set -e
cd "$(dirname "$0")/.."
b=$(mktemp -d); trap 'rm -rf "$b"' EXIT
g++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Imotor/src/core -isystem motor/third_party/rapidjson \
    tests/motor.cpp motor/src/core/fmp4.cpp motor/src/core/json_util.cpp motor/src/core/util.cpp -o "$b/motor"
g++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Imotor/src -Isrc/api -isystem motor/third_party/rapidjson tests/catalogo.cpp src/api/catalogo.cpp src/api/textos.cpp tests/sin_red.cpp \
    motor/src/core/json_util.cpp motor/src/core/util.cpp -o "$b/catalogo"
"$b/catalogo"
g++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Imotor/src tests/mpd.cpp src/api/mpd.cpp src/api/textos.cpp motor/src/core/util.cpp -o "$b/mpd"
"$b/mpd"
"$b/motor"
g++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Isrc/api tests/errores.cpp src/api/errores.cpp src/api/textos.cpp -o "$b/errores"
"$b/errores"
[ ! -f tests/api.py ] || python3 tests/api.py
python3 tests/trozos.py
python3 tests/textos.py
sh tests/cdm/run.sh
