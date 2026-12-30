#include "anfitrion.h"

#include <pthread.h>
#include <sys/time.h>

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <vector>

#include "api/content_decryption_module.h"
#include "glibc.h"
#include "svc.h"

namespace cdm {

namespace {
using Reloj = std::chrono::steady_clock;
using std::chrono::milliseconds;
static_assert(sizeof(Trozo) == sizeof(SubsampleEntry), "trozos");

constexpr size_t kPila = 2 * 1024 * 1024;  // la licencia usa mucha
constexpr int kEspera = 60000;             // ms para una respuesta del módulo
const char kSistema[] = "com.widevine.alpha";

void di(const std::string& s) { if (g_registro) g_registro(s.c_str()); }
bool falla(std::string* e, const std::string& s) { if (e) *e = s; return false; }

// Los búferes se reutilizan: se pide uno por muestra y pasan 25-60 por segundo. Solo los toca el hilo del CDM.
struct Bufer : Buffer {
    Bufer(uint32_t n, std::vector<Bufer*>& l) : d((uint8_t*)malloc(n)), cabe(d ? n : 0), libres(l) {}
    ~Bufer() { free(d); }
    void Destroy() override {
        if (libres.size() < 4) libres.push_back(this);
        else delete this;
    }
    uint32_t Capacity() const override { return cabe; }
    uint8_t* Data() override { return d; }
    void SetSize(uint32_t n) override { tam = n; }
    uint32_t Size() const override { return tam; }
    uint8_t* d;
    uint32_t cabe, tam = 0;
    std::vector<Bufer*>& libres;
};

struct Salida : DecryptedBlock {
    ~Salida() { if (b) b->Destroy(); }
    void SetDecryptedBuffer(Buffer* x) override { b = x; }
    Buffer* DecryptedBuffer() override { return b; }
    void SetTimestamp(int64_t x) override { t = x; }
    int64_t Timestamp() const override { return t; }
    Buffer* b = nullptr;
    int64_t t = 0;
};

struct Cuadro : VideoFrame {
    ~Cuadro() { if (b) b->Destroy(); }
    void SetFormat(VideoFormat x) override { formato = x; }
    VideoFormat Format() const override { return formato; }
    void SetSize(cdm::Size x) override { tam = x; }
    cdm::Size Size() const override { return tam; }
    void SetFrameBuffer(Buffer* x) override { b = x; }
    Buffer* FrameBuffer() override { return b; }
    void SetPlaneOffset(VideoPlane p, uint32_t x) override { desde[p] = x; }
    uint32_t PlaneOffset(VideoPlane p) override { return desde[p]; }
    void SetStride(VideoPlane p, uint32_t x) override { paso[p] = x; }
    uint32_t Stride(VideoPlane p) override { return paso[p]; }
    void SetTimestamp(int64_t x) override { t = x; }
    int64_t Timestamp() const override { return t; }
    VideoFormat formato = kUnknownVideoFormat;
    cdm::Size tam{};
    Buffer* b = nullptr;
    uint32_t desde[3] = {}, paso[3] = {};
    int64_t t = 0;
};

// entera: sitio para el trozo único de una muestra que no trae trozos.
InputBuffer_2 entrada(const Muestra& x, SubsampleEntry& entera) {
    InputBuffer_2 e{};
    e.data = x.datos, e.data_size = x.tam;
    e.timestamp = x.us;
    if (!x.clave) return e;
    e.encryption_scheme = EncryptionScheme::kCenc;
    e.key_id = x.clave, e.key_id_size = 16;
    e.iv = x.iv, e.iv_size = 16;
    entera = {0, x.tam};
    e.subsamples = x.numTrozos ? (const SubsampleEntry*)x.trozos : &entera;
    e.num_subsamples = x.numTrozos ? x.numTrozos : 1;
    return e;
}

struct Promesa { bool lista = false, bien = false; std::string texto; };
}  // namespace

struct Cdm::Dentro final : Host_10 {
    Modulo modulo;
    ContentDecryptionModule_10* cdm = nullptr;
    std::string version;

    std::mutex m;
    std::condition_variable trabajo, aviso;
    std::deque<std::function<void()>> cola;
    std::multimap<Reloj::time_point, void*> alarmas;
    bool fin = false, hayHilo = false;
    pthread_t hilo;
    std::vector<Bufer*> libres;

    // Con m tomado:
    int iniciado = -1;
    uint32_t siguiente = 1;
    std::map<uint32_t, Promesa> promesas;
    struct Mensaje { std::string sesion, cuerpo; };
    std::deque<Mensaje> mensajes;
    struct Clave { std::string sesion; KeyStatus estado; };
    std::map<std::string, Clave> claves;

    ~Dentro() {
        if (hayHilo) {
            encarga([this] { if (cdm) cdm->Destroy(); cdm = nullptr; });
            { std::lock_guard<std::mutex> l(m); fin = true; }
            trabajo.notify_all();
            pthread_join(hilo, nullptr);
        }
        for (Bufer* b : libres) delete b;
#ifdef __vita__
        if (modulo.base()) puente_apaga();
#endif
    }

    void encarga(std::function<void()> f) {
        { std::lock_guard<std::mutex> l(m); cola.push_back(std::move(f)); }
        trabajo.notify_one();
    }
    // En el hilo del CDM, y espera a que acabe.
    void haz(const std::function<void()>& f) {
        bool hecho = false;
        encarga([&] {
            f();
            std::lock_guard<std::mutex> l(m);
            hecho = true;
            aviso.notify_all();
        });
        std::unique_lock<std::mutex> l(m);
        aviso.wait(l, [&] { return hecho; });
    }
    static void* corre(void* yo) { ((Dentro*)yo)->bucle(); return nullptr; }
    void bucle() {
        std::unique_lock<std::mutex> l(m);
        for (;;) {
            if (!cola.empty()) {
                auto f = std::move(cola.front());
                cola.pop_front();
                l.unlock();
                f();
                l.lock();
            } else if (!alarmas.empty() && alarmas.begin()->first <= Reloj::now()) {
                void* dato = alarmas.begin()->second;
                alarmas.erase(alarmas.begin());
                l.unlock();
                if (cdm) cdm->TimerExpired(dato);
                l.lock();
            } else if (fin) {
                return;
            } else if (alarmas.empty()) {
                trabajo.wait(l);
            } else {
                const auto falta = std::chrono::duration_cast<milliseconds>(alarmas.begin()->first - Reloj::now());
                trabajo.wait_for(l, std::max(falta, milliseconds(1)));
            }
        }
    }

    uint32_t nueva() {
        std::lock_guard<std::mutex> l(m);
        promesas[siguiente];
        return siguiente++;
    }
    bool espera(uint32_t id, std::string* texto) {
        std::unique_lock<std::mutex> l(m);
        aviso.wait_for(l, milliseconds(kEspera), [&] { return promesas[id].lista; });
        const Promesa p = promesas[id];
        promesas.erase(id);
        if (texto) *texto = p.lista ? p.texto : "el CDM no responde";
        return p.bien;
    }
    void resuelve(uint32_t id, bool bien, std::string texto) {
        std::lock_guard<std::mutex> l(m);
        auto p = promesas.find(id);
        if (p != promesas.end()) p->second = {true, bien, std::move(texto)};
        aviso.notify_all();
    }
    // Una vuelta al servidor: mensaje, respuesta y licencia entregada.
    bool entrega(const Mensaje& x, const Pide& pide, std::string* error) {
        std::string r;
        if (!pide(x.cuerpo, r, error)) return false;
        const uint32_t p = nueva();
        haz([&] { cdm->UpdateSession(p, x.sesion.data(), x.sesion.size(), (const uint8_t*)r.data(), r.size()); });
        return espera(p, error);
    }

    // ---- Host_10: todo llega en el hilo del CDM ----
    Buffer* Allocate(uint32_t n) override {
        for (size_t i = 0; i < libres.size(); i++)
            if (libres[i]->cabe >= n) {
                Bufer* b = libres[i];
                libres.erase(libres.begin() + i);
                b->tam = 0;
                return b;
            }
        if (!libres.empty()) delete libres.back(), libres.pop_back();
        Bufer* b = new Bufer(std::max<uint32_t>((n + 65535) & ~65535u, 65536), libres);
        if (b->cabe) return b;
        delete b;
        return nullptr;
    }
    void SetTimer(int64_t ms, void* dato) override {
        std::lock_guard<std::mutex> l(m);
        alarmas.emplace(Reloj::now() + milliseconds(ms), dato);
    }
    Time GetCurrentWallTime() override {
        timeval t;
        gettimeofday(&t, nullptr);
        return (Time)t.tv_sec + t.tv_usec / 1e6;
    }
    void OnInitialized(bool bien) override {
        std::lock_guard<std::mutex> l(m);
        iniciado = bien;
        aviso.notify_all();
    }
    void OnResolveKeyStatusPromise(uint32_t p, KeyStatus) override { resuelve(p, true, ""); }
    void OnResolveNewSessionPromise(uint32_t p, const char* s, uint32_t n) override { resuelve(p, true, std::string(s, n)); }
    void OnResolvePromise(uint32_t p) override { resuelve(p, true, ""); }
    void OnRejectPromise(uint32_t p, Exception, uint32_t codigo, const char* s, uint32_t n) override {
        resuelve(p, false, "CDM: " + std::string(s, n) + " (" + std::to_string(codigo) + ")");
    }
    void OnSessionMessage(const char* s, uint32_t n, MessageType, const char* c, uint32_t k) override {
        std::lock_guard<std::mutex> l(m);
        mensajes.push_back({std::string(s, n), std::string(c, k)});
        aviso.notify_all();
    }
    void OnSessionKeysChange(const char* s, uint32_t n, bool, const KeyInformation* c, uint32_t k) override {
        std::lock_guard<std::mutex> l(m);
        for (uint32_t i = 0; i < k; i++) claves[std::string((const char*)c[i].key_id, c[i].key_id_size)] = {std::string(s, n), c[i].status};
        aviso.notify_all();
    }
    void OnExpirationChange(const char*, uint32_t, Time) override {}
    void OnSessionClosed(const char* s, uint32_t n) override {
        std::lock_guard<std::mutex> l(m);
        for (auto i = claves.begin(); i != claves.end();) i = i->second.sesion == std::string(s, n) ? claves.erase(i) : std::next(i);
    }
    // Lo que pide aquí se contesta después: no se puede volver a entrar en el módulo desde su propia llamada.
    void SendPlatformChallenge(const char*, uint32_t, const char*, uint32_t) override {
        encarga([this] { if (cdm) cdm->OnPlatformChallengeResponse(PlatformChallengeResponse{}); });  // no la tenemos
    }
    void EnableOutputProtection(uint32_t) override {}
    void QueryOutputProtectionStatus() override {
        encarga([this] { if (cdm) cdm->OnQueryOutputProtectionStatus(kQuerySucceeded, kLinkTypeInternal, kProtectionNone); });
    }
    void OnDeferredInitializationDone(StreamType, Status) override {}
    FileIO* CreateFileIO(FileIOClient*) override { return nullptr; }
    void RequestStorageId(uint32_t v) override {
        encarga([this, v] { if (cdm) cdm->OnStorageId(v, nullptr, 0); });
    }
};

Cdm::Cdm() : d_(new Dentro) {}
Cdm::~Cdm() = default;
const std::string& Cdm::version() const { return d_->version; }

bool Cdm::abre(const std::string& archivo, const std::string& dirPuente, std::string* error) {
    Dentro& d = *d_;
    if (!d.modulo.carga((const uint8_t*)archivo.data(), archivo.size(), glibc_busca, nullptr, error)) return false;
    if (!d.modulo.faltan().empty()) return falla(error, "el módulo pide " + d.modulo.faltan()[0]);
    using Fabrica = void* (*)(int, const char*, uint32_t, GetCdmHostFunc, void*);
    auto version = (const char* (*)())d.modulo.simbolo("GetCdmVersion");
    auto inicia = (void (*)())d.modulo.simbolo("InitializeCdmModule_4");
    auto crea = (Fabrica)d.modulo.simbolo("CreateCdmInstance");
    if (!version || !inicia || !crea) return falla(error, "el módulo no es el esperado");
#ifdef __vita__
    if (!puente_activa(dirPuente, d.modulo.base(), d.modulo.codigo(), error)) return false;
#else
    (void)dirPuente;
#endif
    glibc_modulo(&d.modulo);

    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, kPila);
    d.hayHilo = pthread_create(&d.hilo, &a, Dentro::corre, &d) == 0;
    pthread_attr_destroy(&a);
    if (!d.hayHilo) return falla(error, "no se pudo crear el hilo del CDM");
    d.haz([&] {
        d.modulo.inicia();
        d.version = version();
        inicia();
        d.cdm = (ContentDecryptionModule_10*)crea(
            ContentDecryptionModule_10::kVersion, kSistema, sizeof kSistema - 1,
            [](int v, void* yo) -> void* { return v == Host_10::kVersion ? yo : nullptr; }, static_cast<Host_10*>(&d));
        if (d.cdm) d.cdm->Initialize(false, false, false);  // sin identificador, sin guardar nada y sin decodificador
    });
    if (!d.cdm) return falla(error, "el módulo no dio instancia");
    std::unique_lock<std::mutex> l(d.m);
    d.aviso.wait_for(l, milliseconds(kEspera), [&] { return d.iniciado >= 0; });
    return d.iniciado == 1 || falla(error, "el CDM no se inició");
}

bool Cdm::sesion(const std::string& pssh, const Pide& pide, std::string* id, std::string* error) {
    Dentro& d = *d_;
    if (!d.cdm) return falla(error, "CDM sin abrir");
    const uint32_t p = d.nueva();
    d.haz([&] { d.cdm->CreateSessionAndGenerateRequest(p, kTemporary, InitDataType::kCenc, (const uint8_t*)pssh.data(), pssh.size()); });
    std::string sesion;
    if (!d.espera(p, &sesion)) return falla(error, sesion);
    if (id) *id = sesion;
    // El primer mensaje puede ser para pedir el certificado del servidor; la licencia va en el siguiente.
    for (int vuelta = 0; vuelta < 4; vuelta++) {
        Dentro::Mensaje x;
        {
            std::unique_lock<std::mutex> l(d.m);
            auto tiene = [&] {
                for (auto& c : d.claves) if (c.second.sesion == sesion) return true;
                return false;
            };
            auto mio = d.mensajes.end();
            d.aviso.wait_for(l, milliseconds(kEspera), [&] {
                for (mio = d.mensajes.begin(); mio != d.mensajes.end() && mio->sesion != sesion;) ++mio;
                return tiene() || mio != d.mensajes.end();
            });
            if (tiene()) {
                for (auto& c : d.claves) if (c.second.sesion == sesion && c.second.estado == kUsable) return true;
                return falla(error, "la licencia no trae claves utilizables");
            }
            if (mio == d.mensajes.end()) return falla(error, "el CDM no pidió licencia");
            x = *mio;
            d.mensajes.erase(mio);
        }
        if (!d.entrega(x, pide, error)) return false;
    }
    return falla(error, "el servidor no da la licencia");
}

bool Cdm::atiende(const Pide& pide, std::string* error) {
    for (;;) {
        Dentro::Mensaje x;
        {
            std::lock_guard<std::mutex> l(d_->m);
            if (d_->mensajes.empty()) return true;
            x = d_->mensajes.front();
            d_->mensajes.pop_front();
        }
        if (!d_->entrega(x, pide, error)) return false;
    }
}

void Cdm::cierra(const std::string& id) {
    if (!d_->cdm) return;
    const uint32_t p = d_->nueva();
    d_->haz([&] { d_->cdm->CloseSession(p, id.data(), id.size()); });
    std::string e;
    if (!d_->espera(p, &e)) di(e);
}

bool Cdm::tieneClave(const uint8_t kid[16]) const {
    std::lock_guard<std::mutex> l(d_->m);
    auto c = d_->claves.find(std::string((const char*)kid, 16));
    return c != d_->claves.end() && c->second.estado == kUsable;
}

namespace {
Descifrado una(ContentDecryptionModule_10* cdm, const Muestra& x, uint8_t* destino) {
    SubsampleEntry entera;
    const InputBuffer_2 e = entrada(x, entera);
    Salida s;
    const Status t = cdm->Decrypt(e, &s);
    if (t == kSuccess && s.b && s.b->Size() == x.tam) return memcpy(destino, s.b->Data(), x.tam), Descifrado::Bien;
    if (t == kNoKey) return Descifrado::SinClave;
    di("CDM: descifrado " + std::to_string(t) + ", " + std::to_string(s.b ? s.b->Size() : 0) + " de " + std::to_string(x.tam) + " bytes");
    return Descifrado::Error;
}
}  // namespace

Descifrado Cdm::descifra(const Muestra& x, uint8_t* destino) {
    Descifrado r = Descifrado::Error;
    if (d_->cdm) d_->haz([&] { r = una(d_->cdm, x, destino); });
    return r;
}

Descifrado Cdm::descifra(const Muestra* x, size_t n) {
    Descifrado r = Descifrado::Error;
    if (d_->cdm) d_->haz([&] {
        r = Descifrado::Bien;
        for (size_t i = 0; i < n && r == Descifrado::Bien; i++) r = una(d_->cdm, x[i], const_cast<uint8_t*>(x[i].datos));
    });
    return r;
}

bool Cdm::abreVideo(int ancho, int alto, int perfil, std::string* error) {
    if (!d_->cdm) return falla(error, "CDM sin abrir");
    VideoDecoderConfig_2 c{};
    c.codec = kCodecH264;
    c.profile = perfil == 66 ? kH264ProfileBaseline : perfil == 77 ? kH264ProfileMain : kH264ProfileHigh;
    c.format = kI420;
    c.coded_size = {ancho, alto};
    c.encryption_scheme = EncryptionScheme::kCenc;
    Status s = kInitializationError;
    d_->haz([&] { s = d_->cdm->InitializeVideoDecoder(c); });
    return s == kSuccess || falla(error, "decodificador del CDM: " + std::to_string(s));
}

void Cdm::vaciaVideo() { d_->haz([&] { d_->cdm->ResetDecoder(kStreamTypeVideo); }); }
void Cdm::cierraVideo() { d_->haz([&] { d_->cdm->DeinitializeDecoder(kStreamTypeVideo); }); }

Descifrado Cdm::decodifica(const Muestra& x, const std::function<void(const Imagen&)>& recibe) {
    if (!d_->cdm) return Descifrado::Error;
    SubsampleEntry entera;
    const InputBuffer_2 e = entrada(x, entera);
    Descifrado r = Descifrado::Error;
    d_->haz([&] {
        Cuadro c;
        const Status t = d_->cdm->DecryptAndDecodeFrame(e, &c);
        if (t == kNeedMoreData) r = Descifrado::FaltanDatos;
        else if (t == kNoKey) r = Descifrado::SinClave;
        if (t != kSuccess || !c.b) {
            if (t != kSuccess && t != kNeedMoreData && t != kNoKey) di("CDM: decodificar " + std::to_string(t));
            return;
        }
        if (c.formato != kI420 && c.formato != kYv12) return di("CDM: formato de imagen " + std::to_string(c.formato));
        Imagen i;
        for (int p = 0; p < 3; p++) i.plano[p] = c.b->Data() + c.desde[p], i.paso[p] = c.paso[p];
        i.ancho = c.tam.width, i.alto = c.tam.height, i.us = c.t;
        recibe(i);
        r = Descifrado::Bien;
    });
    return r;
}

}  // namespace cdm
