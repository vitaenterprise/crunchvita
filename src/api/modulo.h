// Lo que hace falta para reproducir y no va en el paquete: el permiso para plugins, kubridge y el módulo de Widevine.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>

namespace cv {

struct Requisitos {
    bool permiso = false, kubridge = false, modulo = false;
    std::string detalle;  // códigos, para poder contarlo si algo falla
    bool todo() const { return permiso && kubridge && modulo; }
};
// Tarda: en un hilo de trabajo, y antes de abrir el CDM.
Requisitos compruebaRequisitos(const std::string& carpeta);
bool hayModulo(const std::string& carpeta);

// Baja el módulo de los servidores de Google: solo los trozos que hacen falta de una imagen oficial de ChromeOS.
struct Descarga { std::atomic<int64_t> antes{0}, ahora{0}; };  // trozos acabados y el que está en marcha, en bytes
extern const int64_t kModuloDescarga;  // bytes en total
bool bajaModulo(const std::string& carpeta, Descarga& avance, const std::atomic<bool>& cancela, std::string* error);

}  // namespace cv
