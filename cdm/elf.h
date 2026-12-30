// Carga una biblioteca de Linux ARM de 32 bits (ELF) sin el enlazador del sistema.
//
// Escrito desde la especificación ELF, el suplemento de ARM (IHI0044) y la propuesta DT_RELR. El reparto de la memoria
// en un bloque de código y otro de datos sigue a so_util de Andy Nguyen (MIT, ver NOTICE).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "zona.h"

namespace cdm {

class Modulo {
public:
    // Dirección de un símbolo importado, o nullptr si no se tiene.
    using Busca = void* (*)(const char* nombre, void* dato);

    ~Modulo() { suelta(); }
    // El contenido del archivo ya no hace falta al volver. No ejecuta nada del módulo.
    bool carga(const uint8_t* archivo, size_t n, Busca busca, void* dato, std::string* error);
    void inicia();   // DT_INIT y DT_INIT_ARRAY: aquí empieza a correr código del módulo
    void suelta();
    void* simbolo(const char* nombre) const;

    uintptr_t base() const { return zona_.base; }
    size_t codigo() const { return zona_.rx; }
    size_t total() const { return zona_.rx + zona_.rw; }
    bool contiene(uintptr_t p) const { return p - zona_.base < total(); }

    // Para dl_iterate_phdr y el desenrollado de excepciones.
    const void* cabeceras() const { return cabeceras_.data(); }
    int numCabeceras() const { return (int)(cabeceras_.size() / 32); }

    // Memoria propia de cada hilo: imagen inicial, tamaño y alineación.
    const void* tlsImagen() const { return (const void*)tls_; }
    size_t tlsInicial() const { return tlsInicial_; }
    size_t tlsTamano() const { return tlsTamano_; }
    size_t tlsAlineacion() const { return tlsAlin_; }

    const std::vector<std::string>& faltan() const { return faltan_; }

private:
    bool rango(uint64_t desde, uint64_t n) const { return desde + n <= total(); }
    bool reubica(uint32_t tabla, uint32_t bytes, Busca busca, void* dato, std::string* error);
    bool reubicaRelr(uint32_t tabla, uint32_t bytes, std::string* error);

    Zona zona_;
    std::vector<uint8_t> cabeceras_;
    std::vector<std::string> faltan_;
    uint32_t simbolos_ = 0, numSimbolos_ = 0, textos_ = 0, tamTextos_ = 0;
    uint32_t init_ = 0, initArray_ = 0, numInit_ = 0;
    uintptr_t tls_ = 0;
    size_t tlsInicial_ = 0, tlsTamano_ = 0, tlsAlin_ = 1;
};

// Se llama si el módulo usa una función importada que no se tiene. No debe volver.
extern void (*g_falta)(const char* nombre);

}  // namespace cdm
