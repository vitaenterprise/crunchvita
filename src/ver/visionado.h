// Ver un episodio de principio a fin: sesión, stream, licencia, reproductor, avisos de «sigo aquí» y liberar al acabar.
#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

#include "api/crunchyroll.h"
#include "reproductor.h"

namespace cv {

struct IdiomasEpisodio {
    std::string audio, subtitulos;  // los que se ven; audio vacío: aún no se sabe
    std::vector<std::pair<std::string, std::string>> audios;
    std::vector<std::string> subs;  // acaba con «», sin subtítulos
    bool faltan = false;            // no hay subtítulos en el idioma pedido
};

class Visionado {
public:
    // subtitulos: idioma, o vacío. Nace escondido: abre el episodio y pide la licencia, pero espera en pausa a muestra().
    Visionado(Crunchyroll& api, cdm::Cdm& c, std::string carpeta, std::string episodio, double desde, std::string subtitulos, bool siempre)
        : siempre_(siempre), api_(api), cdm_(c), dir_(std::move(carpeta)), episodio_(std::move(episodio)), subtitulos_(std::move(subtitulos)), desde_(desde) {}

    void empieza();  // solo cuando el anterior haya acabado: el CDM es uno. Repetirla no hace nada
    void muestra();
    void cierra() { fuera_ = true; }  // avisa y vuelve al momento; después, llamar a acabado() en cada fotograma
    bool cerrado() const { return fuera_; }
    const std::string& episodio() const { return episodio_; }
    double donde() const { return donde_; }  // hasta dónde se vio, en segundos; vale tras acabado(). -1 si se acabó
    bool visto() const { return salio_; }  // ha podido cambiar por dónde va el usuario
    bool acabado();                   // true cuando ya se puede borrar el objeto

    std::string mensaje() const;      // qué está haciendo o, si fallo(), el error técnico; vacío con el vídeo en marcha
    std::string codigo() const;       // para crunchyroll.com/activate; vacío si no hace falta
    std::vector<Tramo> tramos() const { std::lock_guard<std::mutex> l(m_); return tramos_; }
    IdiomasEpisodio idiomas() const { std::lock_guard<std::mutex> l(m_); return idiomas_; }
    bool fallo() const { return fallo_; }
    double sitio() { return hayVideo_ ? rep_->posicion() : desde_; }  // para volver a abrirlo en el mismo segundo
    Reproductor* reproductor() { return hayVideo_ ? rep_.get() : nullptr; }

private:
    bool siempre_;  // subtítulos aunque el audio esté en el mismo idioma
    IdiomasEpisodio idiomas_;
    void trabaja();
    void avance(bool ultimo);
    bool prepara(std::string* e);
    void di(const std::string& s, const std::string& codigo = "");

    Crunchyroll& api_;
    cdm::Cdm& cdm_;
    std::string dir_, episodio_, subtitulos_;
    double desde_ = 0, guardado_ = -1, guardadoEn_ = 0;
    std::atomic<double> donde_{0};
    bool empezado_ = false;
    std::atomic<bool> salio_{false};
    Stream stream_;
    std::unique_ptr<Reproductor> rep_;
    std::atomic<bool> fuera_{false}, escondido_{true}, fallo_{false}, hayVideo_{false}, hecho_{false};
    mutable std::mutex m_;
    std::string mensaje_, codigo_;
    std::vector<Tramo> tramos_;
    vt::Thread hilo_;
};

// Abre el CDM si aún no lo está. Se puede llamar desde varios hilos.
bool abreCdm(cdm::Cdm& c, const std::string& carpeta, std::string* error);

}  // namespace cv
