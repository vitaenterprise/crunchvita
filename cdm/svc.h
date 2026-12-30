// Llamadas svc de Linux que el módulo hace directamente, sin pasar por la glibc. Solo hace falta en la Vita.
#pragma once
#include <cstdint>
#include <string>

namespace cdm {

// Adonde el puente de kernel devuelve al hilo: guarda todos los registros, atiende la llamada y vuelve detrás del svc.
// Se entra con los registros tal como estaban y la dirección de vuelta en [sp - 8].
extern "C" void cdm_puerta();

// Carga el puente si hace falta (dir: carpeta con puente.skprx y orden.suprx) y lo activa para ese tramo de código.
bool puente_activa(const std::string& dir, uintptr_t inicio, size_t tamano, std::string* error);
void puente_apaga();
// Solo lo carga, para saber si la consola lo permite. Con el CDM abierto, no: lo apagaría.
bool puente_carga(const std::string& dir, std::string* error);

}  // namespace cdm
