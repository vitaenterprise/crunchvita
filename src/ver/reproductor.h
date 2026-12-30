// Reproductor DASH de un vídeo H.264 y un audio AAC cifrados. Adaptado del de VivoTube y YouVita (MIT, ver NOTICE).
//
// Hilos:
//   carga  - baja cabecera e índice de las dos pistas y después trozos, con un minuto por delante
//   clave  - descifra el sonido por adelantado: el CDM es de un solo hilo y una imagen puede tenerlo ocupado 60 ms
//   vídeo  - el CDM descifra y decodifica; las imágenes van a un anillo de texturas
//   sonido - decodifica AAC con la consola, un cuarto de segundo por delante
//   puerto - lo entrega bloque a bloque, con prioridad; su tiempo es el reloj de todo
// El hilo principal llama a dibuja() en cada fotograma. Se empieza a bajar sin esperar a la licencia, que tarda unos 9 s.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../../cdm/anfitrion.h"
#include "api/mpd.h"
#include "core/fmp4.h"
#include "core/http.h"
#include "vita/media.h"
#include "vita/threads.h"

struct vita2d_texture;

namespace cv {

class Reproductor {
public:
    enum class Estado { Cargando, Esperando, En_marcha, Pausa, Fin, Error };

    explicit Reproductor(cdm::Cdm& c) : cdm_(c) {}
    Reproductor(const Reproductor&) = delete;
    Reproductor& operator=(const Reproductor&) = delete;

    void empieza(const Pista& video, const Pista& audio, double desde);  // una vez por objeto
    void clave();  // la licencia ya está
    // Para sus hilos y espera: no llamar desde el hilo que dibuja. Después, sueltaImagenes() en el que dibuja.
    void para();
    bool sueltaImagenes();  // una por llamada; true cuando no quedan

    void pausa(bool si);
    bool enPausa() const { return pausa_; }
    void salta(double segundo);
    double posicion() const;
    double duracion() const;
    double bajado() const;  // hasta qué segundo hay vídeo en memoria
    Estado estado() const;
    std::string error() const;

    void dibuja(float x, float y, float w, float h);

private:
    struct Trozo {
        uint32_t gen = 0;
        double inicio = 0, fin = 0;
        std::string datos;
        std::vector<vt::Sample> muestras;
        std::atomic<bool> listo{false};  // sonido: ya descifrado
    };
    using TrozoP = std::shared_ptr<Trozo>;
    struct Via {
        Pista pista;
        vt::Fmp4Init ini;
        vt::SegmentIndex indice;
        std::deque<TrozoP> cola, pasados;  // pasados: los últimos usados, para saltos cortos hacia atrás
        size_t bytes = 0, siguiente = 0;
        bool fin = false;
        double hasta = 0;
    };
    enum Uso { LIBRE, HACIENDO, LISTA, VISTA, RETIRADA };
    struct Hueco {
        vita2d_texture* tex = nullptr;
        uint8_t* datos = nullptr;
        Uso uso = LIBRE;
        double pts = 0;
        uint32_t gen = 0, retirada = 0;
    };

    void hiloCarga();
    void hiloClave();
    void hiloVideo();
    void hiloSonido();
    void hiloPuerto();
    bool cabecera(Via& v);
    bool baja(vt::HttpRequest& r, size_t exacto, uint32_t gen, std::string& cuerpo, std::string& err);
    Via* eligeVia();
    bool aprovecha(Via& v, double t);
    void aplicaSalto(double t);
    double pos() const;
    void falla(const std::string& s);
    bool reservaHuecos();
    int tomaHueco(uint32_t gen);
    void dejaHueco(int i, bool vale, double pts, uint32_t gen);
    void copia(const cdm::Imagen& im, uint8_t* destino);
    double relojVideo(double sonido);
    void medidas(double p);

    cdm::Cdm& cdm_;
    mutable std::mutex m_;
    std::condition_variable cv_;
    Via video_, audio_;
    std::atomic<uint32_t> gen_{1}, genImagen_{0}, genBaja_{1};
    double inicioGen_ = 0, meta_ = 0, momentoSalto_ = 0;
    double desde_ = 0, duracion_ = 0;
    std::atomic<bool> fuera_{false}, corta_{false}, pausa_{false}, clave_{false};
    bool preparado_ = false, acabado_ = false;
    std::string error_;

    // Reloj, con m_ tomado.
    double relojPts_ = 0, relojReal_ = 0, durBloque_ = 1024.0 / 44100;
    bool relojAnda_ = false, faltaDatos_ = true, sinSonido_ = false;
    bool finVideo_ = false, finAudio_ = false;

    std::mutex mi_;
    std::condition_variable cvi_;
    std::vector<Hueco> huecos_;
    uint32_t fotograma_ = 0;
    int vista_ = -1;
    int texW_ = 0, texH_ = 0, ancho_ = 0, alto_ = 0;
    std::atomic<float> durImagen_{1 / 24.0f};
    double vreloj_ = 0, vrelojEn_ = 0;  // reloj suavizado para elegir imágenes (hilo principal)
    uint32_t vrelojGen_ = 0;

    // Sonido ya decodificado: lo escribe hiloSonido y lo entrega hiloPuerto, sin cerrojos ni memoria nueva.
    struct Bloque { std::vector<int16_t> pcm; double t = 0; uint32_t gen = 0; };
    static constexpr uint32_t kBloques = 12;  // un cuarto de segundo
    Bloque bloques_[kBloques];
    std::atomic<uint32_t> puestos_{0}, tocados_{0};
    std::atomic<bool> puertoListo_{false}, reanuda_{true};  // reanuda_: el próximo bloque viene de un silencio querido
    std::unique_ptr<vt::AudioPort> puerto_;

    vt::Thread tCarga_, tClave_, tVideo_, tSonido_, tPuerto_;

    // Medidas para el registro, cada 10 s.
    std::atomic<uint32_t> hechas_{0}, usHechas_{0}, usPeor_{0}, usCopia_{0}, saltadas_{0}, parones_{0}, huecosSonido_{0}, colchon_{kBloques};
    std::atomic<uint32_t> bajadoB_{0}, bajadoMs_{0};
    uint32_t vueltas_ = 0, dibujadas_ = 0, perdidas_ = 0;
    double medidoEn_ = 0, retraso_ = 0, ultimaVuelta_ = 0, peorVuelta_ = 0;
};

}  // namespace cv
