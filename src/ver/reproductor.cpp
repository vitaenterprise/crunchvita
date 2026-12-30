#include "reproductor.h"

#include <psp2/gxm.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <vita2d.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "core/frame_pick.h"
#include "core/util.h"
#include "vita/media.h"
#ifdef CV_HUELLA
#include <zlib.h>  // -DHUELLA=ON: anota la suma de cada imagen, para comparar dos pasadas por el mismo sitio
#endif

namespace cv {

using vt::monotonic_seconds;
using vt::Sample;
using std::chrono::milliseconds;
using Cerrojo = std::unique_lock<std::mutex>;
using Guarda = std::lock_guard<std::mutex>;

namespace {
const int kHuecos = 14;             // medio segundo: absorbe las imágenes que tardan más de lo que duran
const double kDelante = 60;         // segundos bajados por delante
const size_t kMaxBytes = 16u << 20;  // por pista
const double kReserva = 2;          // segundos para arrancar o seguir tras un parón
const double kSonidoDelante = 12;   // segundos de sonido descifrado por delante
const size_t kLote = 8;             // muestras de sonido por visita al CDM: unos 170 ms de sonido y pocos ms de trabajo
const long kTope = 9;               // segundos para el primer intento de cada trozo

void duerme(int ms) { sceKernelDelayThread((SceUInt)ms * 1000); }
uint32_t us(double desde) { return (uint32_t)((monotonic_seconds() - desde) * 1e6); }
void sube(std::atomic<uint32_t>& a, uint32_t v) { if (v > a) a = v; }  // un solo hilo escribe
}  // namespace

void Reproductor::empieza(const Pista& video, const Pista& audio, double desde) {
    video_.pista = video, audio_.pista = audio;
    desde_ = relojPts_ = desde;
    {
        Guarda l(mi_);
        ancho_ = video.ancho, alto_ = video.alto;
        texW_ = (ancho_ + 1 + 31) & ~31, texH_ = (alto_ + 1 + 15) & ~15;  // una columna y una fila de más, repetidas
    }
    tCarga_.start([this] { hiloCarga(); }, 256 * 1024);
    tClave_.start([this] { hiloClave(); }, 128 * 1024);
    tVideo_.start([this] { hiloVideo(); }, 256 * 1024);
    tSonido_.start([this] { hiloSonido(); }, 128 * 1024);
    tPuerto_.start([this] { hiloPuerto(); }, 32 * 1024);
}

void Reproductor::clave() {
    { Guarda l(m_); clave_ = true; }
    cv_.notify_all();
}

void Reproductor::para() {
    { Guarda l(m_); fuera_ = corta_ = true; }
    cv_.notify_all();
    { Guarda l(mi_); }
    cvi_.notify_all();
    tVideo_.join();
    tSonido_.join();
    tClave_.join();
    tCarga_.join();
    tPuerto_.join();
    puerto_.reset();
}

bool Reproductor::sueltaImagenes() {
    if (huecos_.empty()) return true;
    if (vista_ >= 0) vita2d_wait_rendering_done(), vista_ = -1;
    if (huecos_.back().tex) vita2d_free_texture(huecos_.back().tex);
    huecos_.pop_back();
    return huecos_.empty();
}

void Reproductor::falla(const std::string& s) {
    VT_LOG("ver: error: %s", s.c_str());
    { Guarda l(m_); if (error_.empty()) error_ = s; }
    cv_.notify_all();
}

std::string Reproductor::error() const { Guarda l(m_); return error_; }

double Reproductor::pos() const {
    if (!relojAnda_) return relojPts_;
    const double dt = monotonic_seconds() - relojReal_;
    return relojPts_ + (sinSonido_ ? dt : std::min(dt, durBloque_ * 3));
}

double Reproductor::posicion() const { Guarda l(m_); return pos(); }
double Reproductor::duracion() const { Guarda l(m_); return duracion_; }
double Reproductor::bajado() const { Guarda l(m_); return std::max(video_.hasta, pos()); }

Reproductor::Estado Reproductor::estado() const {
    Guarda l(m_);
    if (!error_.empty()) return Estado::Error;
    if (acabado_) return Estado::Fin;
    if (!preparado_ || !clave_) return Estado::Cargando;
    if (pausa_) return Estado::Pausa;
    return faltaDatos_ ? Estado::Esperando : Estado::En_marcha;
}

void Reproductor::pausa(bool p) {
    {
        Guarda l(m_);
        if (p == pausa_) return;
        if (p) relojPts_ = pos(), relojAnda_ = false;
        else if (sinSonido_) relojReal_ = monotonic_seconds(), relojAnda_ = true;
        pausa_ = p;
    }
    cv_.notify_all();
}

// Si ese instante ya está en memoria, recoloca la cola ahí y conserva lo bajado. Si no, la vacía.
bool Reproductor::aprovecha(Via& v, double t) {
    std::deque<TrozoP> todo;
    todo.swap(v.pasados);
    todo.insert(todo.end(), v.cola.begin(), v.cola.end());
    v.cola.clear();
    v.bytes = 0;
    size_t i = 0;
    while (i < todo.size() && !(todo[i]->inicio <= t + 0.001 && t < todo[i]->fin - 0.001)) i++;
    if (i == todo.size()) return v.fin = false;
    v.pasados.assign(todo.begin(), todo.begin() + i);
    v.cola.assign(todo.begin() + i, todo.end());
    for (auto& s : v.cola) s->gen = gen_ + 1, v.bytes += s->datos.size();  // la generación que fija aplicaSalto después
    return true;
}

void Reproductor::aplicaSalto(double t) {
    t = std::max(0.0, std::min(t, duracion_ - 1));
    const size_t vi = video_.indice.find(t);
    inicioGen_ = video_.indice.startSeconds(vi);
    meta_ = t;
    bool falta = false;
    if (!aprovecha(video_, t)) falta = true, video_.siguiente = vi, video_.hasta = inicioGen_;
    if (!aprovecha(audio_, t)) {
        falta = true;
        audio_.siguiente = audio_.indice.find(t);
        audio_.hasta = audio_.indice.startSeconds(audio_.siguiente);
    }
    VT_LOG("ver: salto a %.1f s%s", t, falta ? "" : ", ya en memoria");
    momentoSalto_ = monotonic_seconds();
    gen_++;
    if (falta) genBaja_++, corta_ = true;
    relojPts_ = t, relojReal_ = momentoSalto_;
    relojAnda_ = false, faltaDatos_ = true;
    finVideo_ = finAudio_ = acabado_ = false;
}

void Reproductor::salta(double t) {
    {
        Guarda l(m_);
        if (!preparado_) { desde_ = relojPts_ = std::max(0.0, t); return; }
        aplicaSalto(t);
    }
    cv_.notify_all();
    cvi_.notify_all();
}

// ---------------------------------------------------------------- descarga

bool Reproductor::cabecera(Via& v) {
    std::string e;
    for (int k = 0; k < 4 && !fuera_; k++) {
        if (k) duerme(500 << k);
        vt::HttpRequest r;
        r.url = v.pista.url, r.rangeStart = 0, r.rangeEnd = v.pista.finIndice, r.cancel = &fuera_;
        const vt::HttpResponse x = vt::http_request(r);
        if (!x.ok()) {
            e = x.describe();
            if (x.status == 403 || x.status == 404) break;
            continue;
        }
        if (vt::fmp4_parse_init((const uint8_t*)x.body.data(), x.body.size(), v.ini, &v.indice, &e) && !v.indice.refs.empty()) return true;
        falla("formato desconocido: " + e);
        return false;
    }
    if (!fuera_) falla("no se pudo abrir el vídeo: " + e);
    return false;
}

Reproductor::Via* Reproductor::eligeVia() {
    const double p = pos();
    Via* mejor = nullptr;
    for (Via* v : {&video_, &audio_}) {
        if (v->fin || v->hasta - p >= kDelante || v->bytes >= kMaxBytes) continue;
        if (!mejor || v->hasta < mejor->hasta) mejor = v;
    }
    return mejor;
}

// Con reintentos. false si falla, se cancela o un salto la deja sin sentido.
bool Reproductor::baja(vt::HttpRequest& r, size_t exacto, uint32_t gen, std::string& cuerpo, std::string& err) {
    r.cancel = &corta_, r.media = true, r.connectTimeout = 7;
    for (int k = 0; k < 6 && !fuera_ && genBaja_ == gen; k++) {
        if (k) duerme(std::min(4000, 400 << k));
        // Una conexión que gotea no da error y vaciaría la reserva: el primer intento tiene tope y los demás van por una nueva.
        r.maxSeconds = k ? 0 : kTope, r.fresh = k > 0;
        const double t = monotonic_seconds();
        vt::HttpResponse x = vt::http_request(r);
        bajadoMs_ += us(t) / 1000;
        if (x.ok() && x.body.size() == exacto) {
            bajadoB_ += exacto;
            cuerpo.swap(x.body);
            return true;
        }
        err = x.error == "cancelled" ? x.error : x.describe();
        if (x.error == "cancelled") return false;
        VT_LOG("ver: descarga, intento %d: %s", k, err.c_str());
        if (x.status == 403) return false;
    }
    return false;
}

void Reproductor::hiloCarga() {
    if (!cabecera(video_) || !cabecera(audio_)) return;
    if (!video_.ini.isVideo || video_.ini.sps.empty() || !audio_.ini.isAudio) return falla("El episodio no trae lo que esperaba");
    double total = 0;
    for (size_t i = 0; i < video_.indice.refs.size(); i++) total += video_.indice.durationSeconds(i);
    {
        Guarda l(m_);
        duracion_ = total;
        preparado_ = true;
        aplicaSalto(desde_);
    }
    VT_LOG("ver: %.0f s, %d trozos de vídeo y %d de sonido, %dx%d", total, (int)video_.indice.refs.size(),
           (int)audio_.indice.refs.size(), video_.ini.width, video_.ini.height);
    cv_.notify_all();

    while (!fuera_) {
        Via* v;
        vt::SegmentRef ref;
        uint32_t gen;
        size_t n;
        {
            Cerrojo l(m_);
            cv_.wait_for(l, milliseconds(250), [&] { return fuera_ || eligeVia(); });
            if (fuera_) break;
            if (!(v = eligeVia())) continue;
            n = v->siguiente;
            ref = v->indice.refs[n];
            gen = genBaja_;
            corta_ = false;
        }
        auto s = std::make_shared<Trozo>();
        s->inicio = v->indice.startSeconds(n);
        s->fin = s->inicio + v->indice.durationSeconds(n);
        vt::HttpRequest r;
        r.url = v->pista.url, r.rangeStart = ref.offset, r.rangeEnd = ref.offset + ref.size - 1, r.maxBytes = ref.size + 1024;
        std::string err;
        const bool ok = baja(r, ref.size, gen, s->datos, err);
        if (fuera_) break;
        if (genBaja_ != gen) continue;
        if (!ok) {
            // Un corte de red no para lo que ya está bajado: se sigue intentando mientras quede.
            if (err.compare(0, 6, "HTTP 4") != 0) {
                double queda;
                { Guarda l(m_); queda = v->hasta - pos(); }
                if (queda > 1) { duerme(300); continue; }
            }
            return falla("se cortó la descarga: " + err);
        }
        if (!vt::fmp4_parse_fragments((const uint8_t*)s->datos.data(), s->datos.size(), v->ini, s->muestras, &err) || s->muestras.empty())
            return falla("datos del episodio: " + err);
        if (v == &video_)
            for (Sample& x : s->muestras)
                if (!vt::avcc_to_annexb_in_place(v->ini, (uint8_t*)&s->datos[x.offset], x.size)) return falla("Vídeo dañado");
        {
            Guarda l(m_);
            if (genBaja_ != gen) continue;
            v->bytes += s->datos.size();
            s->gen = gen_;
            v->cola.push_back(s);
            v->hasta = s->fin;
            v->siguiente = n + 1;
            v->fin = v->siguiente >= v->indice.refs.size();
        }
        cv_.notify_all();
    }
}

// ---------------------------------------------------------------- sonido: descifrar

void Reproductor::hiloClave() {
    std::vector<cdm::Muestra> lote;
    while (!fuera_) {
        TrozoP s;
        {
            Cerrojo l(m_);
            auto busca = [&]() -> TrozoP {
                if (!clave_) return nullptr;
                for (auto& t : audio_.cola)
                    if (!t->listo) return t->inicio - pos() < kSonidoDelante ? t : nullptr;
                return nullptr;
            };
            cv_.wait_for(l, milliseconds(250), [&] { return fuera_ || (s = busca()); });
            if (fuera_) return;
            if (!s) continue;
        }
        // Solo este hilo cambia un trozo que no está listo. Se acaba aunque haya un salto: puede volver a servir.
        for (size_t i = 0; i < s->muestras.size() && !fuera_;) {
            lote.clear();
            for (; i < s->muestras.size() && lote.size() < kLote; i++) {
                const Sample& x = s->muestras[i];
                if (!x.encrypted) continue;
                cdm::Muestra q;
                q.datos = (const uint8_t*)s->datos.data() + x.offset, q.tam = x.size;
                q.clave = audio_.ini.kid, q.iv = x.iv;
                q.trozos = (const cdm::Trozo*)x.subs.data(), q.numTrozos = x.subs.size();
                lote.push_back(q);
            }
            if (lote.empty()) continue;
            const auto r = cdm_.descifra(lote.data(), lote.size());
            if (r != cdm::Descifrado::Bien)
                return falla(r == cdm::Descifrado::SinClave ? "La licencia no incluye el sonido" : "No se pudo descifrar el sonido");
        }
        { Guarda l(m_); s->listo = true; }
        cv_.notify_all();
    }
}

// ---------------------------------------------------------------- vídeo

// Reservar y borrar memoria de vídeo tarda: no va en el hilo que dibuja.
bool Reproductor::reservaHuecos() {
    for (int i = 0; i < kHuecos && !fuera_; i++) {
        Hueco h;
        h.tex = vita2d_create_empty_texture_format(texW_, texH_, SCE_GXM_TEXTURE_FORMAT_YUV420P3_CSC1);
        if (!h.tex) {
            if (i >= 5) return true;
            falla("No hay memoria de vídeo para esta calidad");
            return false;
        }
        vita2d_texture_set_filters(h.tex, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
        h.datos = (uint8_t*)vita2d_texture_get_datap(h.tex);
        Guarda l(mi_);
        huecos_.push_back(h);
    }
    return true;
}

int Reproductor::tomaHueco(uint32_t gen) {
    Cerrojo l(mi_);
    while (!fuera_ && gen_ == gen) {
        for (size_t i = 0; i < huecos_.size(); i++)
            if (huecos_[i].uso == LIBRE) return huecos_[i].uso = HACIENDO, (int)i;
        cvi_.wait_for(l, milliseconds(100));
    }
    return -1;
}

void Reproductor::dejaHueco(int i, bool vale, double pts, uint32_t gen) {
    {
        Guarda l(mi_);
        Hueco& h = huecos_[i];
        if (vale && gen_ == gen) h.uso = LISTA, h.pts = pts, h.gen = gen, genImagen_ = gen;
        else h.uso = LIBRE;
    }
    cvi_.notify_all();
    cv_.notify_all();  // el sonido puede estar esperando la primera imagen
}

// Tres planos seguidos, como los quiere la textura. Se repiten la última columna y la última fila: el filtro las mezcla.
void Reproductor::copia(const cdm::Imagen& im, uint8_t* d) {
    for (int p = 0; p < 3; p++) {
        const int paso = p ? texW_ / 2 : texW_, filas = p ? texH_ / 2 : texH_;
        const int w = std::min(p ? (im.ancho + 1) / 2 : im.ancho, paso), h = std::min(p ? (im.alto + 1) / 2 : im.alto, filas);
        const uint8_t* o = im.plano[p];
        for (int y = 0; y < h; y++, d += paso, o += im.paso[p]) {
            memcpy(d, o, w);
            if (w < paso) d[w] = o[w - 1];
        }
        if (h < filas) memcpy(d, o - im.paso[p], w);
        d += (size_t)paso * (filas - h);
    }
}

void Reproductor::hiloVideo() {
    if (!reservaHuecos()) return;
    {
        Cerrojo l(m_);
        cv_.wait(l, [&] { return fuera_ || (preparado_ && clave_) || !error_.empty(); });
        if (fuera_ || !error_.empty()) return;
    }
    std::string e;
    if (!cdm_.tieneClave(video_.ini.kid)) return falla("La licencia no permite esta calidad");
    if (!cdm_.abreVideo(video_.ini.width, video_.ini.height, video_.ini.sps[0][1], &e)) return falla(e);
    struct Cierra { cdm::Cdm& c; ~Cierra() { c.cierraVideo(); } } cierra{cdm_};

    std::vector<uint8_t> params, au;
    for (auto* ps : {&video_.ini.sps, &video_.ini.pps})
        for (auto& n : *ps) params.insert(params.end(), {0, 0, 0, 1}), params.insert(params.end(), n.begin(), n.end());

    const double ts = video_.ini.timescale;
    uint32_t mia = 0;
    bool faltaClave = true;
    int fallos = 0;
    // Una visita al CDM: como mucho sale una imagen, casi siempre de una muestra anterior.
    auto pasa = [&](const cdm::Muestra& q, uint32_t g, double desde) {
        const int h = tomaHueco(g);
        if (h < 0) return cdm::Descifrado::FaltanDatos;
        double pts = 0, copiando = 0;
        const double t = monotonic_seconds();
        const auto r = cdm_.decodifica(q, [&](const cdm::Imagen& im) {
            const double c = monotonic_seconds();
            pts = im.us / 1e6;
            if (pts >= desde - 0.02) copia(im, huecos_[h].datos);
            copiando = us(c);
#ifdef CV_HUELLA
            const int n = (int)(pts / durImagen_ + 0.5);
            {
                uLong h = 0;
                for (int p = 0; p < 3; p++)
                    for (int y = 0; y < (p ? im.alto / 2 : im.alto); y++) h = crc32(h, im.plano[p] + y * im.paso[p], p ? im.ancho / 2 : im.ancho);
                VT_LOG("huella %d %08lx", n, h);
            }
#endif
        });
        const uint32_t u = us(t);
        usHechas_ += u, usCopia_ += (uint32_t)copiando;
        sube(usPeor_, u);
        if (r == cdm::Descifrado::Bien) {
            hechas_++;
            if (pts < desde - 0.02 && desde > meta_) saltadas_++;
        }
        dejaHueco(h, r == cdm::Descifrado::Bien && pts >= desde - 0.02, pts, g);
        return r;
    };
    while (!fuera_) {
        TrozoP s;
        uint32_t g;
        double meta;
        bool vacia = false;
        {
            Cerrojo l(m_);
            cv_.wait_for(l, milliseconds(250), [&] { return fuera_ || !video_.cola.empty() || (video_.fin && !finVideo_); });
            if (fuera_) break;
            g = gen_, meta = meta_;
            if (video_.cola.empty()) {
                if (!video_.fin || finVideo_) continue;
                vacia = true;
            } else {
                s = video_.cola.front();
                video_.cola.pop_front();
                video_.pasados.push_back(s);
                if (video_.pasados.size() > 3) video_.pasados.pop_front();
                video_.bytes -= s->datos.size();
            }
        }
        if (vacia) {  // final: sacar las imágenes que el decodificador aún guarda
            if (mia == g)
                while (!fuera_ && gen_ == g && pasa(cdm::Muestra(), g, meta) == cdm::Descifrado::Bien) {}
            Guarda l(m_);
            if (gen_ == g) finVideo_ = true;
            faltaClave = true;
            continue;
        }
        cv_.notify_all();
        if (s->gen != g) continue;
        if (mia != g) {
            if (mia) cdm_.vaciaVideo();
            mia = g;
            faltaClave = true;
        }
        for (const Sample& x : s->muestras) {
            if (fuera_ || gen_ != g) break;
            if (faltaClave && !x.key) continue;
            const double t = x.pts / ts;
            // Se decodifica todo, también lo que nadie usa como referencia: las que llegan tarde solo no se copian.
            const double ahora = posicion(), tarde = ahora - t;
            if (tarde > 1 && t >= meta) {  // muy atrás: al trozo siguiente, que empieza en imagen clave
                Guarda l(m_);
                if (!video_.cola.empty() && video_.cola.front()->inicio <= pos()) { faltaClave = true; break; }
            }
            if (x.duration) durImagen_ = (float)(x.duration / ts);
            const uint8_t* b = (const uint8_t*)s->datos.data() + x.offset;
            auto trozos = x.subs;
            au.clear();
            if (x.key) {
                au = params;
                if (!trozos.empty()) trozos[0].clear += params.size();
                else if (x.encrypted) trozos.push_back({(uint32_t)params.size(), x.size});
            }
            au.insert(au.end(), b, b + x.size);
            cdm::Muestra q;
            q.datos = au.data(), q.tam = au.size();
            q.clave = x.encrypted ? video_.ini.kid : nullptr, q.iv = x.iv;
            q.trozos = (const cdm::Trozo*)trozos.data(), q.numTrozos = trozos.size();
            q.us = (int64_t)(t * 1e6 + 0.5);
            faltaClave = false;
            const auto r = pasa(q, g, std::max(meta, ahora - 0.1));
            if (r == cdm::Descifrado::SinClave) return falla("La licencia no permite este vídeo");
            if (r == cdm::Descifrado::Error) {
                if (++fallos > 20) return falla("El vídeo no se puede decodificar");
                cdm_.vaciaVideo();
                faltaClave = true;
            } else if (x.key) {
                fallos = 0;
            }
        }
    }
}

// ---------------------------------------------------------------- sonido

void Reproductor::hiloSonido() {
    {
        Cerrojo l(m_);
        cv_.wait(l, [&] { return fuera_ || preparado_ || !error_.empty(); });
        if (fuera_ || !preparado_) return;
    }
    vt::AacDecoder dec;
    puerto_.reset(new vt::AudioPort);
    const bool ok = dec.open(audio_.ini) && puerto_->open(dec.sampleRate(), dec.samplesPerFrame());
    {
        Guarda l(m_);
        durBloque_ = (double)dec.samplesPerFrame() / std::max(dec.sampleRate(), 8000);
        if (!ok) VT_LOG("ver: sin sonido, manda el reloj"), sinSonido_ = true;
    }
    std::vector<int16_t> pcm((size_t)dec.samplesPerFrame() * 4);
    for (Bloque& b : bloques_) b.pcm.assign(pcm.size(), 0);
    puertoListo_ = ok;
    const auto quedan = [&] { return puestos_ != tocados_; };
    const double ts = audio_.ini.timescale;
    while (!fuera_) {
        TrozoP s;
        uint32_t g;
        double meta;
        {
            Cerrojo l(m_);
            auto hay = [&] { return !audio_.cola.empty() && audio_.cola.front()->listo; };
            auto listo = [&] {
                if (fuera_) return true;
                if (pausa_) return false;
                if (audio_.cola.empty()) return audio_.fin && !finAudio_;
                if (!hay()) return false;
                if (!faltaDatos_) return true;
                // Que no arranque sin imagen; con un tope por si el vídeo no llega.
                const bool imagen = genImagen_ == gen_ || finVideo_ || (momentoSalto_ > 0 && clave_ && monotonic_seconds() - momentoSalto_ > 20);
                return (video_.fin || video_.hasta - relojPts_ >= kReserva) && (audio_.fin || audio_.hasta - relojPts_ >= kReserva) && imagen;
            };
            const bool vacia = !hay() && !(audio_.cola.empty() && audio_.fin) && !faltaDatos_ && !pausa_;
            if (vacia && !quedan()) {  // con sonido aún en el colchón puede llegar a tiempo
                relojPts_ = pos();
                relojAnda_ = false, faltaDatos_ = true;
                parones_++;
                VT_LOG("ver: parón en %.1f s, %s", relojPts_, audio_.cola.empty() ? "falta red" : "falta descifrar");
            }
            cv_.wait_for(l, milliseconds(vacia ? 10 : 200), listo);
            if (fuera_) break;
            if (!listo()) continue;
            if (audio_.cola.empty()) {
                if (!quedan()) finAudio_ = true;
                else l.unlock(), duerme(10);
                continue;
            }
            if (faltaDatos_) {
                faltaDatos_ = false;
                reanuda_ = true;
                VT_LOG("ver: en marcha en %.1f s, %.2f s después del salto", relojPts_, monotonic_seconds() - momentoSalto_);
                if (sinSonido_) relojReal_ = monotonic_seconds(), relojAnda_ = true;
            }
            s = audio_.cola.front();
            audio_.cola.pop_front();
            audio_.pasados.push_back(s);
            if (audio_.pasados.size() > 3) audio_.pasados.pop_front();
            audio_.bytes -= s->datos.size();
            g = gen_, meta = meta_;
        }
        cv_.notify_all();
        if (s->gen != g) continue;
        for (const Sample& x : s->muestras) {
            if (fuera_ || gen_ != g) break;
            const double t = x.pts / ts;
            if (t + x.duration / ts <= meta) continue;
            if (sinSonido_) {  // sin puerto que marque el paso, se espera al reloj
                while (!fuera_ && gen_ == g && posicion() < t) duerme(10);
                continue;
            }
            const int n = dec.decode((const uint8_t*)s->datos.data() + x.offset, x.size, pcm.data());
            if (n <= 0) continue;
            while (!fuera_ && gen_ == g && puestos_ - tocados_ >= kBloques) duerme(5);
            if (fuera_ || gen_ != g) break;
            Bloque& b = bloques_[puestos_ % kBloques];
            const size_t valen = std::min<size_t>(n, puerto_->grain()) * 2, caben = (size_t)puerto_->grain() * 2;
            memcpy(b.pcm.data(), pcm.data(), valen * 2);
            memset(b.pcm.data() + valen, 0, (caben - valen) * 2);
            b.t = t, b.gen = g;
            puestos_++;
        }
    }
}

// Entrega el sonido a la consola. Por delante de todos los demás y sin esperar a nadie: si llega 21 ms tarde, se oye un corte.
void Reproductor::hiloPuerto() {
    sceKernelChangeThreadPriority(0, 100);
    double ultima = 0;  // cuándo se entregó el bloque anterior; 0, venimos de un silencio querido
    uint32_t anterior = 0;
    while (!fuera_) {
        if (!puertoListo_ || pausa_) { ultima = 0; duerme(5); continue; }
        const uint32_t i = tocados_, hay = puestos_ - i;
        if (!hay) { duerme(1); continue; }
        const Bloque& b = bloques_[i % kBloques];
        const uint32_t g = b.gen;
        if (g != gen_) { tocados_++; continue; }  // de antes de un salto
        if (g != anterior || reanuda_.exchange(false)) ultima = 0, anterior = g;
        if (ultima > 0) {
            if (hay < colchon_) colchon_ = hay;
            if (monotonic_seconds() - ultima > durBloque_) huecosSonido_++;  // el puerto se quedó sin nada que tocar
        }
        puerto_->output(b.pcm.data());
        ultima = monotonic_seconds();
        const double t = b.t;
        tocados_++;
        // El reloj, solo si está libre: el siguiente bloque lo pondrá en hora.
        Cerrojo l(m_, std::try_to_lock);
        if (l && gen_ == g && !faltaDatos_) relojPts_ = t, relojReal_ = ultima, relojAnda_ = !pausa_;
    }
}

// ---------------------------------------------------------------- hilo principal

// Avanza por refrescos de pantalla y corrige despacio hacia el sonido, que va a saltos de un bloque (21-23 ms).
double Reproductor::relojVideo(double sonido) {
    constexpr double kRefresco = 1 / 59.94;
    const double ahora = monotonic_seconds(), dt = ahora - vrelojEn_;
    bool anda;
    { Guarda l(m_); anda = relojAnda_; }
    const uint32_t g = gen_;
    double x = vreloj_ + std::max(1.0, std::floor(dt / kRefresco + 0.5)) * kRefresco;
    if (!anda || vrelojEn_ == 0 || vrelojGen_ != g || dt > 0.25 || std::fabs(x - sonido) > 0.08) x = sonido;
    else x += (sonido - x) * 0.03;
    vreloj_ = x, vrelojEn_ = ahora, vrelojGen_ = g;
    return x;
}

void Reproductor::medidas(double p) {
    const double ahora = monotonic_seconds();
    if (ultimaVuelta_ > 0) peorVuelta_ = std::max(peorVuelta_, ahora - ultimaVuelta_);
    ultimaVuelta_ = ahora;
    vueltas_++;
    if (medidoEn_ == 0) medidoEn_ = ahora;
    const double dt = ahora - medidoEn_;
    if (dt < 10) return;
    const uint32_t n = std::max<uint32_t>(hechas_.exchange(0), 1), kb = bajadoB_.exchange(0), ms = bajadoMs_.exchange(0);
    VT_LOG("ver: %.0f s, %.0f por delante | pantalla %.1f/s, peor %.0f ms | vídeo %.1f/s, media %.1f, copia %.1f, peor %.0f ms | "
           "vistas %.1f/s, perdidas %u, tardías %u, retraso %.0f ms | parones %u, huecos de sonido %u, colchón %u de %u | red %.1f Mb/s",
           p, bajado() - p, vueltas_ / dt, peorVuelta_ * 1000, n / dt, usHechas_.exchange(0) / 1000.0 / n, usCopia_.exchange(0) / 1000.0 / n,
           usPeor_.exchange(0) / 1000.0, dibujadas_ / dt, (unsigned)perdidas_, (unsigned)saltadas_.exchange(0), retraso_ * 1000,
           (unsigned)parones_, (unsigned)huecosSonido_, (unsigned)colchon_.exchange(kBloques), (unsigned)kBloques, ms ? kb * 8.0 / 1000 / ms : 0.0);
    VT_LOG("ver: batería %d %%, %d grados%s", scePowerGetBatteryLifePercent(), scePowerGetBatteryTemp() / 100, scePowerIsPowerOnline() ? "" : ", sin enchufar");
    vueltas_ = dibujadas_ = perdidas_ = 0;
    retraso_ = peorVuelta_ = 0;
    medidoEn_ = ahora;
}

void Reproductor::dibuja(float x, float y, float w, float h) {
    const double p = relojVideo(posicion());
    if (estado() == Estado::En_marcha) medidas(p);
    else ultimaVuelta_ = medidoEn_ = 0, vueltas_ = dibujadas_ = 0;
    vita2d_texture* tex = nullptr;
    bool quedan;
    {
        Guarda l(mi_);
        fotograma_++;
        const uint32_t g = gen_;
        double pts[kHuecos];
        int cual[kHuecos], n = 0;
        for (int i = 0; i < (int)huecos_.size(); i++) {
            Hueco& s = huecos_[i];
            if (s.uso == RETIRADA && fotograma_ >= s.retirada + 2) s.uso = LIBRE;  // la GPU ya no la lee
            if (s.uso == LISTA && s.gen != g) s.uso = LIBRE;
            if (s.uso == LISTA) pts[n] = s.pts, cual[n++] = i;
        }
        quedan = n > 0;
        const int k = vt::pick_frame(pts, n, p, durImagen_);
        int mejor = k < 0 ? -1 : cual[k];
        if (mejor < 0 && (vista_ < 0 || huecos_[vista_].gen != g))  // recién empezado o tras un salto: la primera que haya
            for (int i = 0; i < n; i++)
                if (mejor < 0 || pts[i] < huecos_[mejor].pts) mejor = cual[i];
        if (mejor >= 0) {
            for (Hueco& s : huecos_)
                if (s.uso == LISTA && s.pts < huecos_[mejor].pts) s.uso = LIBRE, perdidas_++;
            dibujadas_++;
            if (k >= 0) retraso_ = std::max(retraso_, p - huecos_[mejor].pts);
            if (vista_ >= 0) huecos_[vista_].uso = RETIRADA, huecos_[vista_].retirada = fotograma_;
            huecos_[mejor].uso = VISTA;
            vista_ = mejor;
        }
        if (vista_ >= 0) tex = huecos_[vista_].tex;
    }
    cvi_.notify_all();
    {
        Guarda l(m_);
        if (finAudio_ && finVideo_ && !quedan) acabado_ = true;
    }
    if (!tex) return;
    const float e = std::min(w / ancho_, h / alto_);
    vita2d_draw_texture_part_scale(tex, x + (w - ancho_ * e) / 2, y + (h - alto_ * e) / 2, 0, 0, ancho_, alto_, e, e);
}

}  // namespace cv
