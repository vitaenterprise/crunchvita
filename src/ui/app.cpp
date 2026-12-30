#include "api/textos.h"
#include "app.h"

#include <qrcodegen.h>

#include <utility>
#include <psp2/net/netctl.h>
#include <psp2/system_param.h>
#include <psp2/apputil.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <vita2d.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/http.h"
#include "core/util.h"

namespace cv {

App* g_app = nullptr;

namespace {
const char* const kSecciones[] = {N_("Inicio"), N_("Buscar"), N_("Mi lista"), N_("Ajustes")};
constexpr double kAdelantoMaximo = 240;  // un stream abierto sin verse ocupa uno de los de la cuenta
// La ventana de opciones, tan alta como sus filas; si no caben, se desplazan.
Rect marcoPanel(size_t filas) {
    const float h = std::min(424.0f, 72 + filas * Lista::H);
    return {250, 272 - h / 2, 460, h};
}
}  // namespace

// El de la consola, si lo tenemos.
static std::string idiomaConsola() {
    int l = -1;
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &l);
    return l == SCE_SYSTEM_PARAM_LANG_SPANISH ? "es" : l == SCE_SYSTEM_PARAM_LANG_PORTUGUESE_PT || l == SCE_SYSTEM_PARAM_LANG_PORTUGUESE_BR ? "pt" : "en";
}

void Ajustes::lee(const std::string& ruta) {
    ponIdioma(idiomaConsola());
    subtitulos = idiomaCatalogo();
    std::string t;
    vt::JDocPtr j = vt::read_file(ruta, t) ? vt::jparse(t, nullptr) : nullptr;
    if (!j || !j->IsObject()) return;
    if (!(idioma = vt::jstr(*j, "idioma")).empty()) ponIdioma(idioma);
    if (vt::jget(*j, "audio")) audio = vt::jstr(*j, "audio");
    if (vt::jget(*j, "subtitulos")) subtitulos = vt::jstr(*j, "subtitulos");
    seguido = vt::jbool(*j, "seguido", true), adelanta = vt::jbool(*j, "adelanta", true);
    perfil = vt::jstr(*j, "perfil"), nombrePerfil = vt::jstr(*j, "nombrePerfil"), fotoPerfil = vt::jstr(*j, "fotoPerfil"), pregunta = vt::jbool(*j, "pregunta"), salta = vt::jbool(*j, "salta");
    if (const vt::JVal* b = vt::jget(*j, "busquedas"))
        if (b->IsArray()) for (auto& x : b->GetArray()) busquedas.push_back(vt::jstr(&x));
}
std::string Ajustes::texto() const {
    std::string b;
    for (const std::string& s : busquedas) b += (b.empty() ? "" : ",") + vt::json_string(s);
    return "{\"idioma\":" + vt::json_string(idioma) + ",\"audio\":" + vt::json_string(audio) + ",\"subtitulos\":" + vt::json_string(subtitulos) + ",\"seguido\":" + (seguido ? "true" : "false") +
           ",\"adelanta\":" + (adelanta ? "true" : "false") + ",\"perfil\":" + vt::json_string(perfil) + ",\"nombrePerfil\":" + vt::json_string(nombrePerfil) + ",\"fotoPerfil\":" + vt::json_string(fotoPerfil) + ",\"pregunta\":" + (pregunta ? "true" : "false") + ",\"salta\":" + (salta ? "true" : "false") + ",\"busquedas\":[" + b + "]}";
}

void App::guardaAjustes() {
    const bool idioma = catalogo.audio() != ajustes.audio;
    catalogo.audio(ajustes.audio);
    olvidaAdelanto();
    if (idioma) secciones_[0].reset(), secciones_[1].reset(), secciones_[2].reset();  // sus identificadores son de otro audio
    escribeAjustes();
}

void App::cambiaIdioma() {
    ponIdioma(ajustes.idioma.empty() ? idiomaConsola() : ajustes.idioma);
    for (int i = 0; i < 3; i++) secciones_[i].reset();  // los títulos y sinopsis también cambian
}

void App::escribeAjustes() {
    trabajos.post([this, r = dir_ + "/ajustes.json", t = ajustes.texto()] {
        if (!vt::write_file_atomic(r, t)) sinGuardar_ = true, VT_LOG("ajustes: no se pudieron guardar");
    });
}

// ---------------------------------------------------------------- fallos

Fallo App::falla(const char* donde, const std::string& e) {
    VT_LOG("%s: %s", donde, e.c_str());
    return explica(e.empty() ? "sin detalle" : e, red_);
}

std::vector<Accion> App::remedio(const Fallo& f, std::function<void()> otra) {
    if (f.entrar) return {{vt::BTN_CONFIRM, T("Entrar de nuevo"), [this] { entraDeNuevo(); }}};
    if (f.reintentar && !f.empty()) return {{vt::BTN_CONFIRM, T("Reintentar"), std::move(otra)}};
    return {};
}

// Una vez por segundo. La Vita no se reconecta sola con una app delante: el usuario pasa por Inicio y vuelve.
void App::miraRed() {
    int estado = 0;
    bool r = sceNetCtlInetGetState(&estado) < 0 || estado == SCE_NETCTL_STATE_CONNECTED;
    if (r && vt::http_fault() == "red") r = false;
    if (r != red_) {
        red_ = r;
        VT_LOG("red: %s", r ? "conectada" : "desconectada");
        if (r) repiteLoFallado();
    } else if (vueltasRed_ != vt::http_recoveries()) {  // con el wifi puesto también se corta: router, fecha, servicio caído
        vueltasRed_ = vt::http_recoveries();
        // Con tope: algo que falle siempre junto a algo que va bien lo repetiría sin fin.
        if (g_gfx.time - repetidoEn_ > 30) VT_LOG("red: vuelve a responder"), repiteLoFallado();
    }
    if (!llena_ && (sinGuardar_ || api.sinGuardar)) llena_ = true, aviso(T("No se pudo guardar. ¿Está llena la tarjeta?"), 6);
}

void App::repiteLoFallado() {
    repetidoEn_ = g_gfx.time;
    if (fase_ == Fallo_ && !prepara_) {
        std::string e;
        { std::lock_guard<std::mutex> l(m_); e = mensaje_; }
        if (explica(e, true).reintentar) conecta();
        return;
    }
    for (auto& s : secciones_) if (s) s->repite();
    if (ficha_) ficha_->repite();
    if (ver_ && ver_->fallo() && explicaVideo(ver_->mensaje(), true).reintentar) ve(Obra(viendo_), ver_->sitio());
}

// ---------------------------------------------------------------- entrada

void App::conecta() {
    hilo_.join();
    fase_ = Conectando, hiloHecho_ = false;
    { std::lock_guard<std::mutex> l(m_); mensaje_.clear(), codigo_.clear(); }
    hilo_.start([this, mio = ajustes.pregunta ? std::string() : ajustes.perfil] {
        std::string e;
        std::vector<Perfil> p;
        auto entra = [&] {
            // Si caduca sin usarse se pide otro; al cuarto se para, por si nadie está mirando.
            bool caducado = true, dentro = false;
            for (int i = 0; i < 4 && caducado && !dentro; i++)
                dentro = api.entra([this](const std::string& c, int s) {
                    std::lock_guard<std::mutex> l(m_);
                    codigo_ = c, caducaCodigo_ = vt::monotonic_seconds() + s;
                }, nullptr, &caducado, &e);
            return dentro;
        };
        const bool ok = api.prepara(&e) && (api.haySesion() || entra()) && !api.cuenta(&e).empty() && api.perfiles(p, &e);
        // El que se dejó por defecto solo vale si la sesión sigue en él. Con un único perfil sin PIN no hay nada que elegir.
        const bool sabido = ok && ((!mio.empty() && api.perfil() == mio) || (p.size() == 1 && !p[0].pin));
        if (ok) api.liberaPendiente();
        if (sabido) api.confirmaPerfil(api.perfil());
        {
            std::lock_guard<std::mutex> l(m_);
            codigo_.clear(), mensaje_ = e, listaPerfiles_ = p;
        }
        if (!ok) VT_LOG("entrada: %s", e.c_str());
        fase_ = !ok ? Fallo_ : sabido ? Dentro : Eligiendo;
        if (!ok) return;
        if (!abreCdm(cdm_, dir_, &e)) VT_LOG("cdm: %s", e.c_str());  // al ver un episodio se explica
    }, 1024 * 1024);
}

// El QR en una tarjeta blanca de 287: a la cámara le hace falta el margen claro.
static void dibujaQr(const std::string& texto, float x, float y) {
    static std::string hecho;
    static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
    static bool bien = false;
    if (texto != hecho) {
        uint8_t tmp[sizeof qr];
        hecho = texto;
        bien = qrcodegen_encodeText(texto.c_str(), tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 6, qrcodegen_Mask_AUTO, true);
    }
    g_gfx.roundRect(x, y, 287, 287, 18, rgba(255, 255, 255));
    if (!bien) return;
    const int n = qrcodegen_getSize(qr), m = 231 / n;
    const float x0 = x + (287 - n * m) / 2, y0 = y + (287 - n * m) / 2;
    for (int f = 0; f < n; f++)
        for (int i = 0; i < n;) {
            int j = i;
            while (j < n && qrcodegen_getModule(qr, j, f)) j++;
            if (j > i) g_gfx.rect(x0 + i * m, y0 + f * m, (float)((j - i) * m), (float)m, c::oscuro);
            i = j + 1;
        }
}

void App::entradaCodigo(const std::string& cod, double caduca) {
    constexpr float M = 430, X = 490, W = 410;
    g_gfx.rect(M, 0, 960 - M, 544, c::fondo);
    ondas(230, tenue(c::acento, 0.45f));
    g_gfx.vgradient(0, 0, M, 544, c::acento, rgba(168, 28, 78));
    g_gfx.clip({0, 0, M, 544});
    ondas(230, rgba(255, 255, 255, 150));
    g_gfx.unclip();
    dibujaQr("https://www.crunchyroll.com/activate?code=" + cod, (M - 287) / 2, 84);
    titular((M - 287) / 2, 390, 24, rgba(255, 255, 255), T("Escanéalo"));
    titular((M - 287) / 2, 418, 24, rgba(255, 255, 255), T("con el móvil"));

    marca(X - 4, 34, 52);
    titular(X + 58, 46, 22, c::texto, "CrunchVita");
    letra(X, 126, 17, c::suave, T("O entra desde un navegador en"));
    letra(X, 150, 24, c::texto, "crunchyroll.com/activate", true);
    letra(X, 214, 17, c::suave, T("y escribe este código"));
    std::string alto = cod;
    for (char& l : alto) l = (char)toupper((unsigned char)l);  // llega en minúscula; así se lee mejor
    const float px = std::min(74.0f, 74 * W / std::max(1.0f, anchoTitular(alto, 74)));
    titular(X - 3, 236, px, c::texto, alto);
    const double q = caduca - vt::monotonic_seconds();
    const int s = (int)std::ceil(q);
    g_gfx.rect(X, 352, W, 3, c::carril);
    if (s > 0) {
        const std::string t = vt::str_printf("%d:%02d", s / 60, s % 60);
        g_gfx.rect(X, 352, W * (float)std::min(1.0, q / 300), 3, c::acento);
        letra(X, 370, 17, c::suave, T("Caduca en"));
        titular(X + W - anchoTitular(t, 26), 363, 26, s <= 30 ? c::acento : c::texto, t);
    } else {
        letra(X, 370, 17, c::suave, T("Pidiendo un código nuevo..."));
    }
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
}

void App::entrada() {
    std::string msj, cod;
    double caduca;
    { std::lock_guard<std::mutex> l(m_); msj = mensaje_, cod = codigo_, caduca = caducaCodigo_; }
    if (fase_ != Fallo_ && !cod.empty()) return entradaCodigo(cod, caduca);
    marca(425, 52, 110);
    centroTitular(480, 168, 32, c::texto, "CrunchVita");
    if (fase_ == Fallo_) {
        const Fallo f = explica(msj.empty() ? "sin detalle" : msj, red_);
        centroTitular(480, 250, 26, c::texto, f.titulo);
        centroParrafo(480, 296, 720, 18, c::suave, f.consejo, 3);
        const std::vector<Accion> a = remedio(f, [this] { conecta(); });
        dibujaPie(a), ejecutaPie(a, in_);
    } else {
        g_gfx.spinner(480, 290, 26, c::acento);
        centro(480, 340, 18, c::suave, T("Conectando..."));
    }
}

void App::preparado() { viejaPrepara_ = std::move(prepara_), conecta(); }

// Un rechazo suelto no basta para borrar la sesión: recuperarla exige el móvil o un navegador.
void App::entraDeNuevo() {
    if (renovando_) return;
    renovando_ = true;
    aviso(T("Comprobando..."), 20);
    auto e = std::make_shared<std::string>();
    trabajos.post([this, e] { if (!api.acceso(e.get()) && e->empty()) *e = "sin detalle"; }, [this, e] {
        renovando_ = false;
        aviso("");
        if (!e->empty()) {
            const Fallo f = falla("entrar de nuevo", *e);
            if (f.entrar) sal(false);
            else aviso(f.titulo, 5);
            return;
        }
        if (fase_ != Dentro) return conecta();
        for (int i = 0; i < 3; i++) secciones_[i].reset();
        if (ficha_) ficha_->refresca();
    });
}

void App::sal(bool olvida) {
    olvidaAdelanto();
    viejaFicha_ = std::move(ficha_);
    for (auto& s : secciones_) s.reset();
    sec_ = 0;
    if (olvida) ajustes.busquedas.clear(), ajustes.perfil.clear(), ajustes.nombrePerfil.clear(), ajustes.fotoPerfil.clear(), escribeAjustes();
    vistos_.clear();
    if (!api.cierraSesion()) VT_LOG("entrada: no se pudo borrar la sesión guardada");
    conecta();
}

// ---------------------------------------------------------------- perfiles

void App::pidePerfiles() {
    struct R { std::vector<Perfil> p; std::string e; };
    auto r = std::make_shared<R>();
    aviso(T("Cargando los perfiles..."));
    trabajos.post([this, r] { api.perfiles(r->p, &r->e); }, [this, r] {
        if (r->p.empty()) aviso(falla("perfiles", r->e).titulo);
        else if (!ver_) aviso(""), perfiles_ = creaPerfiles(std::move(r->p), false);
    });
}
void App::cierraPerfiles() { viejosPerfiles_ = std::move(perfiles_); }

void App::perfilElegido(const Perfil& p, bool siempre) {
    if (ajustes.perfil != p.id) ajustes.busquedas.clear();
    ajustes.perfil = p.id, ajustes.nombrePerfil = p.nombre, ajustes.fotoPerfil = p.foto, ajustes.pregunta = !siempre;
    escribeAjustes();
    vistos_.clear();
    cierraPerfiles(), cierraFicha();
    for (auto& s : secciones_) s.reset();
    sec_ = 0, fase_ = Dentro;
}

void App::sueltaVideo() {
    olvidaAdelanto();
    if (ver_) cierraVer();
    abiertos_ = (int)cerrando_.size();
}
void App::esperaSuelto() { while (abiertos_ > 0) sceKernelDelayThread(50 * 1000); }

// ---------------------------------------------------------------- navegación

void App::seccion(int i) {
    sec_ = (i + 4) % 4;
    if (!secciones_[sec_]) secciones_[sec_] = sec_ == 0 ? creaInicio() : sec_ == 1 ? creaBuscar() : sec_ == 2 ? creaLista() : creaAjustes();
}
void App::ficha(const Obra& o) {
    olvidaAdelanto();
    viejaFicha_ = std::move(ficha_);  // se borra al acabar el fotograma: puede ser la que llama
    ficha_ = creaFicha(o);
}
void App::cierraFicha() { viejaFicha_ = std::move(ficha_); }

void App::panel(const std::string& t, std::vector<Opcion> f, int sel) { tituloPanel_ = t, panel_.pon(std::move(f), sel), panelAbierto_ = true; }

namespace {
constexpr Rect VENTANA{190, 142, 580, 236};
constexpr Rect NO{VENTANA.x + 24, VENTANA.y + 142, 258, 70}, SI{VENTANA.x + 298, VENTANA.y + 142, 258, 70};
}  // namespace

void App::confirma(const std::string& t, const std::string& d, const std::string& si, std::function<void()> f) {
    confirma_ = {t, d, si, std::move(f), false}, confirmando_ = true;
}

void App::mueveConfirma() {
    if (in_.pressed(vt::BTN_LEFT)) confirma_.enSi = false;
    if (in_.pressed(vt::BTN_RIGHT)) confirma_.enSi = true;
    const bool si = in_.tapIn(SI.x, SI.y, SI.w, SI.h) || (in_.pressed(vt::BTN_CONFIRM) && confirma_.enSi);
    const bool no = in_.pressed(vt::BTN_CANCEL) || in_.pressed(vt::BTN_CONFIRM) || in_.tapIn(NO.x, NO.y, NO.w, NO.h) ||
                    (in_.tapped && !VENTANA.contains(in_.tapX, in_.tapY));
    if (!si && !no) return;
    confirmando_ = false;
    in_.consumeTap();
    if (si) std::exchange(confirma_.hacer, nullptr)();
}

void App::dibujaConfirma() {
    g_gfx.rect(0, 0, 960, 544, c::velo);
    caja(VENTANA, 14, c::panel);
    centroTitular(480, VENTANA.y + 26, 27, c::texto, confirma_.titulo);
    centroParrafo(480, VENTANA.y + 72, VENTANA.w - 60, 16, c::suave, confirma_.detalle, 2);
    pulsador(NO, T("Cancelar"), !g_dedo && !confirma_.enSi, I_NADA, 21);
    pulsador(SI, confirma_.si, !g_dedo && confirma_.enSi, I_NADA, 21);
    dibujaPie({{vt::BTN_CONFIRM, T("Elegir"), nullptr}, {vt::BTN_CANCEL, T("Cancelar"), nullptr}});
}

void App::teclado(const std::string& texto, std::function<void(const std::string&)> f) { teclado_ = creaTeclado(texto, std::move(f)); }
void App::cierraTeclado() { viejoTeclado_ = std::move(teclado_); }

void App::busca() {
    teclado("", [this](const std::string& t) {
        if (ficha_) cierraFicha();
        secciones_[1] = creaBuscar(t);
        seccion(1);
    });
}

// Un botón, un significado, como en YouVita: triángulo busca, cuadrado es la acción secundaria y START actualiza.
std::vector<Accion> App::pie(Vista& v) {
    std::vector<Accion> p = v.pie();
    if (teclado_) return p;
    if (ficha_ || sec_ != 1) p.insert(p.begin(), Accion{vt::BTN_TRIANGLE, T("Buscar"), [this] { busca(); }});
    if (!ficha_) p.insert(p.begin(), Accion{vt::BTN_L | vt::BTN_R, T("Sección"), [this] { seccion(sec_ + (in_.pressed(vt::BTN_L) ? 3 : 1)); }});
    return p;
}

// Los accesos de la LiveArea (sce_sys/livearea/contents/template.xml), con la app cerrada o ya abierta.
void App::accesos() {
    SceAppUtilAppEventParam ev{};
    if (g_gfx.frameNo % 15 == 0 && sceAppUtilReceiveAppEvent(&ev) >= 0 && ev.type == 5) {  // 5: LiveArea
        static char t[2048];
        t[0] = 0;
        if (sceAppUtilAppEventParseLiveArea(&ev, t) >= 0) acceso_.assign(t, strnlen(t, sizeof t));
        VT_LOG("livearea: %s", acceso_.c_str());
    }
    if (acceso_.empty() || fase_ != Dentro) return;
    const std::string a = std::move(acceso_);
    acceso_.clear();
    const bool seguir = vt::contains(a, "-seguir"), lista = vt::contains(a, "-lista"), buscar = vt::contains(a, "-buscar");
    if (!(seguir || lista || buscar) || (seguir && ver_)) return;  // ya se está viendo algo
    panelAbierto_ = confirmando_ = false;
    teclado_.reset();
    if (ver_) cierraVer();
    if (buscar) return busca();
    if (lista) return cierraFicha(), seccion(2);
    struct R { bool ok = false; Obra o; std::string e; };
    auto r = std::make_shared<R>();
    aviso(T("Buscando por dónde ibas..."));
    trabajos.post([this, r] { r->ok = catalogo.aMedias(r->o, &r->e); }, [this, r] {
        if (ver_) return;
        if (!r->ok) aviso(falla("seguir viendo", r->e).titulo);
        else if (r->o.id.empty()) aviso(T("No hay ningún episodio a medias"));
        else ve(r->o);
    });
}

void App::recuerda(const std::string& s) {
    auto& b = ajustes.busquedas;
    b.erase(std::remove(b.begin(), b.end(), s), b.end());
    b.insert(b.begin(), s);
    if (b.size() > 4) b.resize(4);
    escribeAjustes();
}

void App::refrescaListas() {
    for (int i : {0, 2}) if (secciones_[i]) secciones_[i]->refresca();
}

void App::cabecera() {
    marca(34, 14, 50);
    const bool libre = !panelAbierto_ && !confirmando_;
    for (int i = 0; i < 4; i++) {
        // La elegida crece y enseña su nombre.
        float& g = crece_[i];
        g += ((i == sec_) - g) * 0.2f;
        const float x = 138 + i * 100.0f, lado = mezcla(25, 32, g), y = mezcla(40, 34, g);
        if (in_.tapIn(x - 50, 0, 100, CABECERA) && libre) in_.consumeTap(), seccion(i);
        icono((Icono)(I_CASA + i), x - lado / 2, y - lado / 2, lado, i == sec_ ? c::texto : c::suave);
        if (g < 0.05f) continue;
        centro(x, 54, 13, tenue(c::texto, g), T(kSecciones[i]), true);
        g_gfx.rect(x - 12 * g, 75, 24 * g, 3, c::acento);
    }
    SceDateTime d{};
    sceRtcGetCurrentClockLocalTime(&d);
    const std::string t = vt::str_printf("%d:%02d   %d %%", (int)d.hour, (int)d.minute, scePowerGetBatteryLifePercent());
    letra(874 - ancho(t, 15), 24, 15, c::suave, t);
    cv::fotoPerfil(ajustes.fotoPerfil, ajustes.nombrePerfil, 886, 14, 38, c::acento);
    if (in_.tapIn(874, 0, 86, CABECERA) && libre) in_.consumeTap(), pidePerfiles();
}

void App::navega() {
    if (!secciones_[sec_]) seccion(sec_);
    Vista* v = teclado_ ? teclado_.get() : ficha_ ? ficha_.get() : secciones_[sec_].get();
    const bool entera = ficha_ || teclado_;  // sin cabecera
    const Rect marco = marcoPanel(panel_.filas.size());
    if (confirmando_) {
        mueveConfirma();
        if (fase_ != Dentro) return;  // se ha cerrado la sesión
    } else if (panelAbierto_) {
        if (in_.pressed(vt::BTN_CANCEL) || (in_.tapped && !marco.contains(in_.tapX, in_.tapY))) panelAbierto_ = false;
        else if (in_.pressed(vt::BTN_CONFIRM)) panelAbierto_ = false, panel_.acepta();
        else {
            const bool toque = in_.tapped && in_.tapY > marco.y + 60;
            if (toque) panelAbierto_ = false;  // antes de aceptar: la opción puede abrir otro panel
            panel_.mueve(in_, {marco.x + 12, marco.y + 60, marco.w - 24, marco.h - 72});
        }
    } else if (!ejecutaPie(pie(*v), in_)) {
        {
            if (in_.tapped && (in_.tapY >= PIE - 8 || (!entera && in_.tapY < CABECERA))) {
                if (in_.tapY >= PIE - 8) in_.consumeTap();  // entre dos rótulos
            } else {
                v->mueve(in_);
            }
        }
    }
    if (ver_) return;
    if (!ficha_ && !teclado_) cabecera();
    if (!secciones_[sec_]) seccion(sec_);
    v = teclado_ ? teclado_.get() : ficha_ ? ficha_.get() : secciones_[sec_].get();  // ha podido cambiar
    v->dibuja();
    if (confirmando_) dibujaConfirma();
    else dibujaPie(pie(*v));
    if (panelAbierto_) {
        const Rect marco = marcoPanel(panel_.filas.size());  // puede haberse abierto en este mismo fotograma
        g_gfx.rect(0, 0, 960, 544, c::velo);
        g_gfx.roundRect(marco.x, marco.y, marco.w, marco.h, 14, c::panel);
        corta(marco.x + 30, marco.y + 20, marco.w - 60, 22, c::texto, tituloPanel_, true);
        panel_.dibuja({marco.x + 12, marco.y + 60, marco.w - 24, marco.h - 72}, true);
    }
    dibujaAviso();
}

// ---------------------------------------------------------------- ver

std::unique_ptr<Visionado> App::nuevo(const Obra& ep, double sitio) {
    // El último minuto son los créditos: volver a empezar es lo que se espera.
    double desde = ep.completo || ep.visto > ep.dura - 60 ? 0 : ep.visto;
    const std::string id = ep.version(ajustes.audio);
    const auto v = vistos_.find(id);
    if (v != vistos_.end()) desde = v->second < 0 || v->second > ep.dura - 60 ? 0 : v->second;
    if (sitio >= 0) desde = sitio;
    return std::make_unique<Visionado>(api, cdm_, dir_, id, desde, ajustes.subtitulos, siempreSubs_);
}

void App::ve(const Obra& ep, double desde) {
    if (ver_) cierraVer();
    avisado_ = false;
    viendo_ = ep, siguiente_ = Obra(), pantalla_ = Pantalla();
    if (adelanto_ && !adelanto_->fallo() && !adelanto_->cerrado() && adelanto_->episodio() == ep.version(ajustes.audio)) {
        ver_ = std::move(adelanto_);
        ver_->muestra();
    } else {
        olvidaAdelanto();
        ver_ = nuevo(ep, desde);
        ver_->muestra();
    }
    // Cuál va después, para ofrecerlo al acabar.
    turno_ = std::make_shared<bool>(true);
    auto r = std::make_shared<Obra>();
    std::weak_ptr<bool> vivo = turno_;
    trabajos.post([this, ep, r] {
        std::vector<Obra> v;
        if (ep.temporada.empty() || !catalogo.episodios(ep.temporada, v, nullptr)) return;
        const std::string id = ep.version(ajustes.audio);
        for (size_t i = 0; i + 1 < v.size(); i++)
            if (v[i].id == ep.id || v[i].id == id) *r = v[i + 1];
    }, [this, r, vivo] { if (!vivo.expired()) siguiente_ = *r; });
}

void App::adelanta(const Obra& ep) {
    if (!ajustes.adelanta || ver_ || !cerrando_.empty()) return;
    const std::string id = ep.version(ajustes.audio);
    if (adelanto_ && adelanto_->episodio() == id) {
        if (g_gfx.time - adelantoDesde_ > kAdelantoMaximo && !adelanto_->cerrado()) adelanto_->cierra();
        return;
    }
    olvidaAdelanto();
    if (!cerrando_.empty()) return;  // el CDM es uno: cuando acabe el anterior
    adelanto_ = nuevo(ep), adelantoDesde_ = g_gfx.time;
}

void App::olvidaAdelanto() {
    if (!adelanto_) return;
    adelanto_->cierra();
    cerrando_.push_back(std::move(adelanto_));
}

void App::cierraVer() {
    ver_->cierra();
    cerrando_.push_back(std::move(ver_));
    turno_.reset();
}

// Los que se cierran terminan solos (avance, licencia y stream); hasta entonces no empieza otro.
void App::recoge() {
    for (size_t i = 0; i < cerrando_.size();) {
        if (!cerrando_[i]->acabado()) { i++; continue; }
        const bool visto = cerrando_[i]->visto();
        if (visto && cerrando_[i]->donde() != 0) vistos_[cerrando_[i]->episodio()] = cerrando_[i]->donde();
        cerrando_.erase(cerrando_.begin() + i);
        if (!visto || ver_) continue;
        for (auto& s : secciones_) if (s) s->refresca();
        if (ficha_) ficha_->refresca();
    }
    abiertos_ = (int)cerrando_.size();
    if (!cerrando_.empty()) return;
    if (ver_) ver_->empieza();
    else if (adelanto_) adelanto_->empieza();
}

void App::reproductor() {
    const std::string sig = siguiente_.id.empty() ? "" : siguiente_.detalle + "  " + siguiente_.titulo;
    const std::string t = viendo_.tituloSerie + (viendo_.detalle.empty() ? "" : "  ·  " + viendo_.detalle) + "  ·  " + viendo_.titulo;
    Reproductor* const rep = ver_->reproductor();
    if (!avisado_ && rep && rep->estado() == Reproductor::Estado::En_marcha) {
        const IdiomasEpisodio i = ver_->idiomas();
        if (!i.audio.empty()) {
            avisado_ = true;
            if (i.faltan) aviso(vt::str_printf(T("Sin subtítulos en %s. Con SELECT puedes elegir otros"), nombreIdioma(ajustes.subtitulos)), 6);
            else if (i.audio != ajustes.audio) aviso(vt::str_printf(T("Este episodio no está en %s"), nombreIdioma(ajustes.audio)), 6);
        }
    }
    if (idiomas_.abierto()) {
        pantalla_.dibuja(*ver_, Mando(), t, sig, false, false, red_);  // sin mandos: los botones son de la ventana
        if (idiomas_.mueve(in_)) return aplicaIdiomas();
        idiomas_.dibuja();
        return;
    }
    switch (pantalla_.dibuja(*ver_, mando_, t, sig, ajustes.seguido, ajustes.salta, red_)) {
        case Pantalla::Volver: cierraVer(), siempreSubs_ = false; break;
        case Pantalla::Idiomas:
            seguia_ = !ver_->reproductor()->enPausa();
            ver_->reproductor()->pausa(true);
            idiomas_.abre(ver_->idiomas());
            break;
        case Pantalla::Reintentar: ve(Obra(viendo_), ver_->sitio()); break;
        case Pantalla::Entrar: cierraVer(), entraDeNuevo(); break;
        case Pantalla::Siguiente: { Obra o = siguiente_; o.visto = 0; ve(o); break; }
        default: break;
    }
    dibujaAviso(84);  // arriba, para no tapar la barra ni los subtítulos
}

// El audio y los subtítulos van en el propio stream: cambiarlos es abrir otro, en el mismo segundo.
void App::aplicaIdiomas() {
    Reproductor* r = ver_->reproductor();
    if (!idiomas_.cambiado() || !r) {
        if (r && seguia_) r->pausa(false);
        return;
    }
    const double p = r->posicion();
    const bool subs = idiomas_.subtitulos != ver_->idiomas().subtitulos, audio = idiomas_.audio != ver_->idiomas().audio;
    if (subs) ajustes.subtitulos = idiomas_.subtitulos, siempreSubs_ = !idiomas_.subtitulos.empty();
    if (audio) ajustes.audio = idiomas_.audio;
    Obra o = viendo_;
    o.versiones = ver_->idiomas().audios;
    guardaAjustes();
    ve(o, p);
}

void App::corre(void (*empieza)()) {
    g_app = this;
    ajustes.lee(dir_ + "/ajustes.json");
    catalogo.audio(ajustes.audio);
    // Por delante de los hilos de vídeo (160): al llegar la licencia el CDM decodifica sin pausa y los menús perdían imágenes.
    sceKernelChangeThreadPriority(0, 144);
    in_.init();
    g_circuloAcepta = in_.confirmIsCircle;
    mando_.invierte(in_.confirmIsCircle);
    trabajos.start(3, 512 * 1024);
    g_minis.start();
#ifdef CV_FINGE
    vt::make_dirs(dir_ + "/finge");
    prepara_ = creaPreparar(CV_FINGE & 4 ? dir_ + "/finge" : dir_);
#else
    prepara_ = creaPreparar(dir_);
#endif
    double antes = vt::monotonic_seconds(), medido = antes, peor = 0;
    int vueltas = 0, lentas = 0;
    while (true) {
        in_.poll(), mando_.lee();
        if (in_.touchBegan) g_dedo = true;
        if (in_.pressed(0xFFFF)) g_dedo = false;
        g_gfx.time = vt::monotonic_seconds(), g_gfx.frameNo++;
        trabajos.poll();
        if (g_gfx.frameNo % 60 == 1) miraRed();
        g_minis.update();
        recoge();
        accesos();
        const bool enVideo = ver_ != nullptr;

        empieza();
        vita2d_clear_screen();
        g_gfx.beginFrame();
        if (ver_) reproductor();
        else {
            dibujaFondo();
            if (fase_ == Eligiendo && !perfiles_) {
                std::lock_guard<std::mutex> l(m_);
                perfiles_ = creaPerfiles(listaPerfiles_, true);
            }
            if (prepara_) {
                if (!ejecutaPie(prepara_->pie(), in_) && prepara_) prepara_->mueve(in_);
                if (prepara_) prepara_->dibuja(), dibujaPie(prepara_->pie());
                dibujaAviso();
            } else if (perfiles_) {
                if (!ejecutaPie(perfiles_->pie(), in_) && perfiles_) perfiles_->mueve(in_);
                if (perfiles_) perfiles_->dibuja(), dibujaPie(perfiles_->pie());
                dibujaAviso();
            } else if (fase_ != Dentro) {
                entrada();
            } else {
                navega();
            }
        }
        vita2d_end_drawing();
        vita2d_swap_buffers();
        viejaFicha_.reset(), viejoTeclado_.reset(), viejosPerfiles_.reset(), viejaPrepara_.reset();

        // Fluidez de los menús, sin contar el vídeo, que lleva sus propias medidas.
        const double t = vt::monotonic_seconds(), d = t - antes;
        antes = t;
        if (!enVideo && !ver_) vueltas++, lentas += d > 0.020, peor = std::max(peor, d);
        if (t - medido > 10) {
            if (vueltas > 100) VT_LOG("menús: %.1f/s, %d de %d lentas, la peor %.0f ms", vueltas / (t - medido), lentas, vueltas, peor * 1000);
            medido = t, vueltas = lentas = 0, peor = 0;
        }
    }
}

}  // namespace cv
