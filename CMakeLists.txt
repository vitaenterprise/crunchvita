cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(NOT DEFINED ENV{VITASDK})
    message(FATAL_ERROR "Define VITASDK, por ejemplo ~/.local/opt/vitasdk")
  endif()
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "")
endif()
project(CrunchVita C CXX ASM)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -Wall -Wno-psabi -fno-strict-aliasing")

file(GLOB MOTOR motor/src/core/*.cpp motor/src/vita/*.cpp)
file(GLOB CDM cdm/*.cpp)
list(FILTER CDM EXCLUDE REGEX "_linux\\.cpp$")
file(GLOB API src/api/*.cpp src/ver/*.cpp src/ui/*.cpp motor/src/ui/*.cpp)
# Sin la ruta de quien compila dentro del programa.
add_compile_options(-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.)
add_executable(crunchvita src/main.cpp motor/third_party/qrcodegen/qrcodegen.c ${API} ${MOTOR} ${CDM})
target_include_directories(crunchvita PRIVATE src motor/src motor/src/core motor/third_party/rapidjson motor/third_party/qrcodegen
  $ENV{VITASDK}/arm-vita-eabi/include/freetype2 $ENV{VITASDK}/arm-vita-eabi/include/harfbuzz
  $ENV{VITASDK}/arm-vita-eabi/include/fribidi)
target_compile_definitions(crunchvita PRIVATE VT_VITA=1 FRIBIDI_LIB_STATIC)
set_property(SOURCE src/main.cpp src/ui/secciones.cpp APPEND PROPERTY COMPILE_DEFINITIONS CV_VERSION="0.9.0")
option(HUELLA "Anota la suma de algunas imágenes en el registro" OFF)
if(HUELLA)
  target_compile_definitions(crunchvita PRIVATE CV_HUELLA)
endif()
option(SIN_AVANCE "No guarda por dónde va el usuario, para probar con sus series" OFF)
if(SIN_AVANCE)
  target_compile_definitions(crunchvita PRIVATE CV_SIN_AVANCE)
endif()
set(FINGE "" CACHE STRING "Prueba de «Preparar la consola»: da por ausente 1 permiso, 2 kubridge, 4 módulo")
if(FINGE)
  target_compile_definitions(crunchvita PRIVATE CV_FINGE=${FINGE})
endif()
include(tools/pruebas.cmake OPTIONAL)

target_link_libraries(crunchvita
  vita2d jpeg harfbuzz fribidi freetype png16 curl mbedtls mbedx509 mbedcrypto zstd z bz2
  SceAudiodec_stub SceAudio_stub SceGxm_stub SceDisplay_stub SceCtrl_stub SceTouch_stub SceNet_stub SceNetCtl_stub SceSysmodule_stub
  taihen_stub_weak kubridge_stub_weak  # débil: sin el plugin la app abre igual
  SceVshBridge_stub SceAppMgr_stub SceAppUtil_stub SceCommonDialog_stub ScePgf_stub ScePvf_stub SceRtc_stub ScePower_stub SceSysmem_stub SceKernelModulemgr_stub SceIofilemgr_stub
  # Entero: libstdc++ solo bloquea de verdad los std::mutex si estas funciones están enlazadas.
  -Wl,--whole-archive pthread -Wl,--no-whole-archive
  SceKernelThreadMgr_stub SceLibKernel_stub SceProcessmgr_stub
  stdc++ m c gcc)

# vita-elf-create escribe su tabla (unos 4 KB) tras el código y antes de los datos. Según el tamaño del código puede no quedar hueco, y
# entonces se cae con «segment 1 overlaps». Aquí se le reservan siempre 8 KB, en una copia del guion del propio enlazador.
execute_process(COMMAND ${CMAKE_CXX_COMPILER} -Wl,-q -Wl,--verbose -nostdlib OUTPUT_VARIABLE GUION ERROR_QUIET)
string(REGEX REPLACE "^.*==================================================\n(.*)\n==================================================.*$" "\\1" GUION "${GUION}")
string(REPLACE ". = DATA_SEGMENT_ALIGN" ". = . + 0x2000; . = DATA_SEGMENT_ALIGN" GUION "${GUION}")
if(NOT GUION MATCHES "0x2000; . = DATA_SEGMENT_ALIGN")
  message(FATAL_ERROR "El guion del enlazador no es como se esperaba")
endif()
file(WRITE ${CMAKE_BINARY_DIR}/enlaza.ld "${GUION}")
target_link_options(crunchvita PRIVATE -Wl,-T,${CMAKE_BINARY_DIR}/enlaza.ld)

add_subdirectory(kernel)

# UNSAFE: kubridge y el puente de kernel.
vita_create_self(eboot.bin crunchvita UNSAFE)
vita_create_vpk(crunchvita.vpk CRVT00001 eboot.bin VERSION 00.90 NAME CrunchVita
  FILE ${CMAKE_BINARY_DIR}/kernel/puente.skprx module/puente.skprx
  FILE ${CMAKE_BINARY_DIR}/kernel/orden.suprx module/orden.suprx
  FILE sce_sys/icon0.png sce_sys/icon0.png
  FILE sce_sys/livearea/contents/bg0.png sce_sys/livearea/contents/bg0.png
  FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
  FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
  FILE sce_sys/livearea/contents/seguir_es.png sce_sys/livearea/contents/seguir_es.png
  FILE sce_sys/livearea/contents/seguir_en.png sce_sys/livearea/contents/seguir_en.png
  FILE sce_sys/livearea/contents/seguir_pt.png sce_sys/livearea/contents/seguir_pt.png
  FILE sce_sys/livearea/contents/lista_es.png sce_sys/livearea/contents/lista_es.png
  FILE sce_sys/livearea/contents/lista_en.png sce_sys/livearea/contents/lista_en.png
  FILE sce_sys/livearea/contents/lista_pt.png sce_sys/livearea/contents/lista_pt.png
  FILE sce_sys/livearea/contents/buscar_es.png sce_sys/livearea/contents/buscar_es.png
  FILE sce_sys/livearea/contents/buscar_en.png sce_sys/livearea/contents/buscar_en.png
  FILE sce_sys/livearea/contents/buscar_pt.png sce_sys/livearea/contents/buscar_pt.png
  FILE assets/marca.png assets/marca.png
  FILE assets/ondas.png assets/ondas.png
  FILE assets/iconos.png assets/iconos.png
  FILE assets/letras/normal.ttf assets/letras/normal.ttf
  FILE assets/letras/media.ttf assets/letras/media.ttf
  FILE assets/letras/titulo.ttf assets/letras/titulo.ttf
  FILE assets/letras/OFL.txt assets/letras/OFL.txt
  FILE motor/assets/cacert.pem assets/cacert.pem
  FILE LICENSE assets/LICENSE.txt
  FILE motor/LICENSE assets/LICENSE-VivoTube.txt
  FILE motor/third_party/rapidjson/LICENSE.txt assets/LICENSE-RapidJSON.txt
  FILE NOTICE assets/NOTICE.txt
  FILE cdm/api/LICENSE assets/licencias/Chromium-CDM.txt
  FILE assets/licencias/linked-libraries.txt assets/licencias/linked-libraries.txt
  FILE assets/licencias/LGPL-2.1.txt assets/licencias/LGPL-2.1.txt
  FILE assets/licencias/Apache-2.0.txt assets/licencias/Apache-2.0.txt)
