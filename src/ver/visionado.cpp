#include "visionado.h"

#include <psp2/kernel/threadmgr.h>

#include <cmath>

#include "api/textos.h"
#include "core/util.h"

namespace cv {

using vt::monotonic_seconds;

namespace {
const char* const kPuente = "ux0:app/CRVT00001/module";
const int kAltoMaximo = 480;  // decodifica el CDM, por software: 720p va justo
}  // namespace

void Visionado::di(const std::string& s, const std::string& c) {
    std::lock_guard<std::mutex> l(m_);
    mensaje_ = s, codigo_ = c;
}
std::string Visionado::mensaje() const { std::lock_guard<std::mutex> l(m_); return mensaje_; }
std::string Visionado::codigo() const { std::lock_guard<std::mutex> l(m_); return codigo_; }

bool abreCdm(cdm::Cdm& c, const std::string& dir, std::string* e) {
    static std::mutex m;
    std::lock_guard<std::mutex> l(m);
    if (!c.version().empty()) return true;
    std::string f;
    if (!vt::read_file(dir + "/libwidevinecdm.so", f)) return *e = "falta el módulo de Widevine", false;
    const double t = monotonic_seconds();
    if (!c.abre(f, kPuente, e)) return false;
    VT_LOG("ver: CDM %s en %.1f s", c.version().c_str(), monotonic_seconds() - t);
    return true;
}

void Visionado::muestra() {
    std::lock_guard<std::mutex> l(m_);
    escondido_ = false;
    if (hayVideo_) rep_->pausa(false);
}

// Guarda por dónde va, para seguir aquí o en otro aparato.
void Visionado::avance(bool ultimo) {
    if (!salio_ || !rep_) return;
    const bool fin = rep_->estado() == Reproductor::Estado::Fin;
    const double p = fin ? rep_->duracion() : rep_->posicion(), ahora = monotonic_seconds();
    donde_ = fin ? -1 : p;
    if (p < 10 || std::fabs(p - guardado_) < 3 || (!ultimo && !fin && ahora - guardadoEn_ < 60)) return;
    std::string e;
#ifdef CV_SIN_AVANCE  // pruebas: no tocar por dónde va el usuario
    const bool ok = true;
#else
    const bool ok = api_.guardaAvance(episodio_, (int)p, &e);
#endif
    if (!ok) VT_LOG("ver: guardar por dónde va: %s", e.c_str());
    if (ok) guardado_ = p;
    guardadoEn_ = ahora;
}

void Visionado::empieza() {
    if (empezado_ || fuera_) return;
    empezado_ = true;
    hilo_.start([this] { trabaja(); hecho_ = true; }, 512 * 1024);
}

bool Visionado::acabado() {
    if (!empezado_) return true;
    if (!hecho_) return false;
    hayVideo_ = false;
    if (rep_ && !rep_->sueltaImagenes()) return false;
    hilo_.join();
    return true;
}

bool Visionado::prepara(std::string* e) {
    di(T("Conectando..."));
    if (!api_.prepara(e)) return false;
    api_.liberaPendiente();
    return abreCdm(cdm_, dir_, e);
}

void Visionado::trabaja() {
    std::string e, sesion;
    const double t0 = monotonic_seconds();
    auto falla = [&] {
        if (fuera_) return;
        VT_LOG("ver: %s", e.c_str());
        fallo_ = true;
        di(e);
    };
    if (!prepara(&e)) return falla();
    if (fuera_) return;
    di(T("Abriendo el episodio..."));
    if (!api_.abre(episodio_, subtitulos_, siempre_, stream_, &e)) return falla();
    {
        std::lock_guard<std::mutex> l(m_);
        idiomas_ = {stream_.audio, stream_.subtitulos, stream_.audios, stream_.subs, stream_.faltan};
        idiomas_.subs.push_back("");
    }
    VT_LOG("ver: episodio abierto en %.1f s, audio %s, subtítulos %s", monotonic_seconds() - t0, stream_.audio.c_str(), stream_.subtitulos.empty() ? "no" : stream_.subtitulos.c_str());

    const Pista *v = stream_.manifiesto.video(kAltoMaximo), *a = stream_.manifiesto.audio();
    const auto pide = [this](const std::string& q, std::string& r, std::string* err) { return api_.licencia(stream_, q, r, err); };
    e = "el episodio no trae un formato conocido";
    if (v && a && !stream_.manifiesto.pssh.empty()) {
        rep_.reset(new Reproductor(cdm_));
        rep_->empieza(*v, *a, desde_);
        {
            std::lock_guard<std::mutex> l(m_);
            rep_->pausa(escondido_);
            hayVideo_ = true;
        }
        di(T("Pidiendo permiso para reproducir..."));
        const double t = monotonic_seconds();
        if (!fuera_ && cdm_.sesion(stream_.manifiesto.pssh, pide, &sesion, &e)) {
            VT_LOG("ver: licencia en %.1f s", monotonic_seconds() - t);
            di("");
            rep_->clave();
            {
                std::vector<Tramo> t = api_.tramos(episodio_);
                std::lock_guard<std::mutex> l(m_);
                tramos_ = std::move(t);
            }
            double aviso = monotonic_seconds();
            while (!fuera_) {
                sceKernelDelayThread(200 * 1000);
                if (!escondido_ && !fuera_) salio_ = true, avance(false);
                if (!rep_->error().empty()) { e = rep_->error(); falla(); break; }
                if (!cdm_.atiende(pide, &e)) VT_LOG("ver: renovar la licencia: %s", e.c_str());
                // Antes de lo que pide el servicio, para que un fallo de red deje tiempo a repetir.
                if (monotonic_seconds() - aviso > stream_.renueva * 0.7) {
                    const bool ok = api_.mantiene(stream_, (int)rep_->posicion(), &e);
                    VT_LOG("ver: aviso de que sigo aquí: %s", ok ? "bien" : e.c_str());
                    aviso = monotonic_seconds() - (ok ? 0 : stream_.renueva * 0.7 - 20);  // si falla, otra vez en 20 s
                }
            }
        } else {
            falla();
        }
        const double t2 = monotonic_seconds();
        avance(true);
        rep_->para();
        VT_LOG("ver: cerrado en %.1f s", monotonic_seconds() - t2);
        if (!sesion.empty()) cdm_.cierra(sesion);
    } else {
        falla();
    }
    const bool ok = api_.libera(stream_);
    VT_LOG("ver: stream %s", ok ? "liberado" : "SIN liberar");
}

}  // namespace cv
