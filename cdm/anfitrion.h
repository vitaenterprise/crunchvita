// Anfitrión del CDM: un hilo propio habla con el módulo y el resto de la app usa esta clase desde cualquier hilo.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace cdm {

struct Trozo { uint32_t claro, cifrado; };  // igual que cdm::SubsampleEntry

struct Muestra {
    const uint8_t* datos = nullptr;
    uint32_t tam = 0;
    const uint8_t* clave = nullptr;  // identificador, 16 bytes
    const uint8_t* iv = nullptr;     // 16 bytes
    const Trozo* trozos = nullptr;
    uint32_t numTrozos = 0;
    int64_t us = 0;
};

enum class Descifrado { Bien, SinClave, Error, FaltanDatos };

// Imagen I420. Los punteros valen solo dentro de la función que la recibe.
struct Imagen {
    const uint8_t* plano[3] = {};
    uint32_t paso[3] = {};
    int ancho = 0, alto = 0;
    int64_t us = 0;
};

class Cdm {
public:
    // Lleva el mensaje al servidor de licencias y trae su respuesta. Se llama en el hilo de quien llamó a sesion/atiende.
    using Pide = std::function<bool(const std::string& mensaje, std::string& respuesta, std::string* error)>;

    Cdm();
    ~Cdm();
    // dirPuente: carpeta de los módulos de kernel/; no se usa en Linux. Solo se puede abrir una vez por proceso.
    bool abre(const std::string& archivo, const std::string& dirPuente, std::string* error);
    // Pide la licencia de ese pssh y espera a tener claves. Bloquea; no llamar desde el hilo que dibuja.
    bool sesion(const std::string& pssh, const Pide& pide, std::string* id, std::string* error);
    // Renovaciones pendientes. Llamar de vez en cuando con el vídeo en marcha. false: falló una.
    bool atiende(const Pide& pide, std::string* error);
    void cierra(const std::string& id);
    bool tieneClave(const uint8_t kid[16]) const;
    // destino tiene que tener sitio para m.tam bytes; puede ser el mismo m.datos.
    // Solo descifra. Con las claves de vídeo el CDM puede negarse (SinClave) si la licencia exige decodificar dentro.
    Descifrado descifra(const Muestra& m, uint8_t* destino);
    // Varias de una vez, cada una sobre sus propios datos (se escribe en m.datos). Evita un viaje entre hilos por muestra.
    Descifrado descifra(const Muestra* m, size_t n);
    // Decodificador de vídeo del propio CDM. Las muestras, en Annex B y con SPS y PPS delante de cada imagen clave.
    bool abreVideo(int ancho, int alto, int perfil, std::string* error);  // perfil: profile_idc de H.264
    void vaciaVideo();                                                    // al saltar a otro punto
    void cierraVideo();
    // Sin clave en m, va en claro. Sin datos, saca las imágenes que queden. recibe se llama en el hilo del CDM.
    Descifrado decodifica(const Muestra& m, const std::function<void(const Imagen&)>& recibe);
    const std::string& version() const;

private:
    struct Dentro;
    std::unique_ptr<Dentro> d_;
};

}  // namespace cdm
