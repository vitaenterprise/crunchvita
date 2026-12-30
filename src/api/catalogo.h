// Lo que se enseña: colecciones del inicio, búsqueda, lista, series y episodios. Todo bloquea: llamar desde un hilo de trabajo.
#pragma once
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "core/json_util.h"

namespace cv {

class Crunchyroll;

struct Obra {
    std::string id, titulo, sinopsis, detalle;
    bool episodio = false;
    std::string alta, ancha;  // dónde está la imagen, para imagen(); la alta falta en los episodios
    // Solo series:
    int temporadas = 0, episodios = 0;
    // Solo episodios:
    std::string serie, tituloSerie, numero, temporada;
    int dura = 0, visto = 0;  // segundos
    bool completo = false, premium = false;
    std::vector<std::pair<std::string, std::string>> versiones;  // idioma del audio, identificador

    std::string version(const std::string& audio) const;  // identificador en ese idioma; el propio si no lo hay
    double avance() const { return completo ? 1 : dura > 0 ? (double)visto / dura : 0; }
};

struct Coleccion {
    enum Clase { Normal, Seguir, Lista };
    std::string titulo, ruta;
    Clase clase = Normal;
    std::vector<Obra> obras;
    enum { Vacia, Pidiendo, Lista_, Fallo } estado = Vacia;
};

struct Temporada { std::string id, titulo; };

struct Ficha {
    Obra serie;
    std::vector<Temporada> temporadas;
    Obra sigue;  // por dónde va el usuario; id vacío si no se sabe
    bool enLista = false;
};

// Dirección de una imagen en JPEG y a su medida: las que da la API son PNG, ocho veces más pesadas.
std::string imagen(const std::string& origen, int ancho, int alto);
bool lee_obra(const vt::JVal& v, Obra& o);  // tarjeta suelta, con «panel» dentro o episodio de una temporada

class Catalogo {
public:
    explicit Catalogo(Crunchyroll& api) : api_(api) {}
    void audio(const std::string& idioma) { std::lock_guard<std::mutex> l(m_); audio_ = idioma; }
    std::string audio() const { std::lock_guard<std::mutex> l(m_); return audio_; }

    bool inicio(std::vector<Coleccion>& c, std::string* error);  // sin las obras: carga() una a una
    bool carga(const std::string& ruta, std::vector<Obra>& o, std::string* error);
    bool busca(const std::string& texto, std::vector<Obra>& o, std::string* error, int cuantas = 24);
    bool lista(std::vector<Obra>& o, std::string* error);
    bool aMedias(Obra& o, std::string* error);  // el último episodio sin acabar; id vacío si no hay
    bool ficha(const std::string& serie, Ficha& f, std::string* error);
    bool episodios(const std::string& temporada, std::vector<Obra>& o, std::string* error);
    bool ponEnLista(const std::string& serie, bool si, std::string* error);

private:
    vt::JDocPtr pide(const std::string& ruta, std::string* error);
    void avances(std::vector<Obra>& o);
    Crunchyroll& api_;
    mutable std::mutex m_;
    std::string audio_ = "ja-JP";
};

}  // namespace cv
