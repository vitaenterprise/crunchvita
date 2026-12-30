// Memoria del módulo: un tramo de código que solo se ejecuta y, justo detrás, uno de datos.
#pragma once
#include <cstddef>
#include <cstdint>

namespace cdm {

struct Zona {
    uintptr_t base = 0;
    size_t rx = 0, rw = 0;       // bytes de cada tramo, múltiplos de 64 KB
    int bloqueRx = -1, bloqueRw = -1;  // solo en la Vita
};

bool zona_pide(Zona& z, size_t rx, size_t rw);  // a cero
void zona_escribe(void* destino, const void* origen, size_t n);  // vale también para el código
bool zona_lista(Zona& z);  // deja el código ejecutable; después ya no se escribe en él
void zona_suelta(Zona& z);

}  // namespace cdm
