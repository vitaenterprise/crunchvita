// Lo que el módulo espera de Linux (glibc de ARM de 32 bits, con flotantes en registros), hecho con lo que haya debajo:
// newlib y pthread en la Vita, glibc en las pruebas del PC. Escrito desde la documentación y las estructuras públicas.
#pragma once
#include "elf.h"

namespace cdm {

void glibc_modulo(const Modulo* m);             // el que está cargado: para su TLS, sus excepciones y /proc/self/maps
void* glibc_busca(const char* nombre, void*);   // para Modulo::carga
long linux_llama(long n, long a, long b, long c, long d, long e, long f);  // llamada al sistema directa: -error si falla
void glibc_fin();                               // ejecuta lo que el módulo registró para la salida; antes de soltarlo
extern void (*g_registro)(const char* linea);   // avisos y lo que el módulo escriba; puede llegar de cualquier hilo

}  // namespace cdm
