#include "crunchyroll.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <thread>

#include "core/util.h"
#include "errores.h"
#include "textos.h"

namespace cv {

using namespace vt;

namespace {
const char* const kBase = "https://www.crunchyroll.com";
const char* const kLicencia = "https://cr-license-proxy.prd.crunchyrollsvc.com/v1/license/widevine";
// Credenciales vigentes de la app de Android TV, publicadas por crunchy-labs. Cambian: se piden una vez al día.
const char* const kCliente = "https://raw.githubusercontent.com/crunchy-labs/artifacts/refs/heads/main/credentials.json";

bool falla(std::string* e, const std::string& s) { if (e) *e = s; return false; }

// Estado y código de error, sin volcar la respuesta entera.
std::string motivo(const HttpResponse& r) {
    if (!r.error.empty()) return r.error;
    std::string t;
    if (JDocPtr j = jparse(r.body, nullptr))
        for (const char* k : {"code", "error", "message"})
            if (t.empty()) t = jstr(*j, k);
    if (t.empty() && contains(r.body, "loudflare")) t = "bloqueo de Cloudflare";
    return "HTTP " + std::to_string(r.status) + " " + t.substr(0, 160);
}

std::string uuid() {
    std::random_device d;  // en la Vita sale de getentropy
    uint32_t v[4] = {d(), d(), d(), d()};
    return str_printf("%08x-%04x-4%03x-%04x-%04x%08x", (unsigned)v[0], (unsigned)(v[1] >> 16), (unsigned)(v[1] & 0xFFF),
                      (unsigned)(0x8000 | ((v[2] >> 16) & 0x3FFF)), (unsigned)(v[2] & 0xFFFF), (unsigned)v[3]);
}

std::string foto_de(const std::string& avatar) {
    return avatar.empty() ? "" : "https://static.crunchyroll.com/assets/avatar/170x170/" + url_encode(avatar);
}

std::string perfil_del_token(const std::string& t) {
    const size_t a = t.find('.'), b = a == std::string::npos ? a : t.find('.', a + 1);
    if (b == std::string::npos) return "";
    std::string s = replace_all(replace_all(t.substr(a + 1, b - a - 1), "-", "+"), "_", "/"), claro;
    while (s.size() % 4) s += '=';
    JDocPtr j = base64(s, claro) ? jparse(claro, nullptr) : nullptr;
    return j ? jstr(*j, "profile_id") : "";
}
}  // namespace

bool Crunchyroll::guarda() {
    return write_file_atomic(dir_ + "/sesion.json", "{\"aparato\":" + json_string(aparato_) + ",\"refresh\":" + json_string(renueva_) + "}");
}

bool Crunchyroll::prepara(std::string* error) {
    std::lock_guard<std::recursive_mutex> l(m_);
    std::string t;
    if (aparato_.empty()) {
        if (read_file(dir_ + "/sesion.json", t))
            if (JDocPtr j = jparse(t, nullptr)) aparato_ = jstr(*j, "aparato"), renueva_ = jstr(*j, "refresh");
        if (aparato_.empty()) {
            aparato_ = uuid();
            if (!guarda()) return falla(error, "no se pudo guardar la sesión en la tarjeta");
        }
    }
    if (!basic_.empty()) return true;
    JDocPtr j = read_file(dir_ + "/cliente.json", t) ? jparse(t, nullptr) : nullptr;
    if (j) basic_ = jstr(*j, "basic"), agente_ = jstr(*j, "ua");
    const int64_t edad = j ? unix_now() - jint(*j, "fecha") : -1;
    if (!basic_.empty() && edad >= 0 && edad < 86400) return true;
    HttpResponse r = http_get(kCliente);
    JDocPtr c = r.ok() ? jparse(r.body, nullptr) : nullptr;
    const std::string b = c ? jstr(*c, "android_tv.basic_auth_token") : "";
    if (b.empty()) return !basic_.empty() || falla(error, std::string("credenciales de cliente: ") + motivo(r));  // las de ayer suelen valer
    basic_ = b;
    agente_ = "Crunchyroll/ANDROIDTV/" + jstr(*c, "android_tv.version") + "_" + jstr(*c, "android_tv.version_code") + " (Android 13.0; en-US)";
    write_file_atomic(dir_ + "/cliente.json", "{\"fecha\":" + std::to_string((long long)unix_now()) + ",\"basic\":" + json_string(basic_) +
                                                  ",\"ua\":" + json_string(agente_) + "}");
    return true;
}

bool Crunchyroll::haySesion() {
    std::lock_guard<std::recursive_mutex> l(m_);
    return !renueva_.empty();
}

bool Crunchyroll::entra(const std::function<void(const std::string&, int)>& muestra, const std::atomic<bool>* cancela, bool* caducado, std::string* error) {
    *caducado = false;
    if (!prepara(error)) return false;
    HttpRequest r;
    r.method = "POST", r.userAgent = agente_, r.cancel = cancela;
    r.url = std::string(kBase) + "/auth/v1/device/code";
    r.headers = {"Authorization: Basic " + basic_, "Content-Type: application/x-www-form-urlencoded"};
    r.body = "grant_type=client_id";
    HttpResponse x = http_request(r);
    JDocPtr j = x.ok() ? jparse(x.body, nullptr) : nullptr;
    const std::string codigo = j ? jstr(*j, "user_code") : "", aparato = j ? jstr(*j, "device_code") : "";
    if (codigo.empty() || aparato.empty()) return falla(error, std::string("pedir el código: ") + motivo(x));
    const long long dura = jint(*j, "expires_in", 300);
    const int pausa = (int)std::max<long long>(jint(*j, "interval", 5000), 2000);
    muestra(codigo, (int)dura);

    r.url = std::string(kBase) + "/auth/v1/device/token";
    r.headers[1] = "Content-Type: application/json";
    r.body = "{\"device_id\":" + json_string(aparato_) + ",\"device_name\":\"CrunchVita\",\"device_type\":\"ANDROIDTV\",\"device_code\":" +
             json_string(aparato) + "}";
    for (const double fin = monotonic_seconds() + dura; monotonic_seconds() < fin;) {
        for (int ms = 0; ms < pausa; ms += 100) {
            if (cancela && *cancela) return falla(error, "cancelado");
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        x = http_request(r);
        j = x.ok() ? jparse(x.body, nullptr) : nullptr;
        const std::string t = j ? jstr(*j, "refresh_token") : "";
        if (!t.empty()) {
            std::lock_guard<std::recursive_mutex> l(m_);
            renueva_ = t, token_.clear();
            return guarda() || falla(error, "no se pudo guardar la sesión en la tarjeta");
        }
        if (x.status == 410 || contains(x.body, "expired")) break;
        if (x.status == 403 || x.status >= 500) return falla(error, std::string("esperar el código: ") + motivo(x));
    }
    *caducado = true;
    return falla(error, "el código caducó sin usarse");
}

bool Crunchyroll::acceso(std::string* error) {
    std::lock_guard<std::recursive_mutex> l(m_);
    if (!token_.empty() && monotonic_seconds() < caduca_) return true;
    if (!prepara(error)) return false;
    if (renueva_.empty()) return falla(error, "no hay sesión");
    HttpRequest r;
    r.method = "POST", r.userAgent = agente_;
    r.url = std::string(kBase) + "/auth/v1/token";
    r.headers = {"Authorization: Basic " + basic_, "Content-Type: application/x-www-form-urlencoded"};
    r.body = "grant_type=refresh_token&scope=offline_access&device_name=CrunchVita&device_type=ANDROIDTV&device_id=" + url_encode(aparato_) +
             "&refresh_token=" + url_encode(renueva_);
    HttpResponse x = http_request(r);
    JDocPtr j = x.ok() ? jparse(x.body, nullptr) : nullptr;
    const std::string t = j ? jstr(*j, "access_token") : "";
    if (t.empty()) {
        const std::string m = motivo(x);
        VT_LOG("api: renovar la sesión: %s", m.c_str());
        if (contains(m, "invalid_client")) {  // las credenciales de cliente, que cambian: a la próxima se piden otra vez
            basic_.clear(), remove((dir_ + "/cliente.json").c_str());
            return falla(error, "credenciales de cliente: " + m);
        }
        return falla(error, (x.status == 400 || x.status == 401 ? kSesionRechazada : "renovar la sesión") + (": " + m));
    }
    adopta(*j);
    return true;
}

void Crunchyroll::adopta(const JVal& j) {
    token_ = jstr(j, "access_token");
    cuenta_ = jstr(j, "account_id");
    caduca_ = monotonic_seconds() + std::max<long long>(jint(j, "expires_in", 300) - 60, 30);
    perfil_ = perfil_del_token(token_);
    const std::string nuevo = jstr(j, "refresh_token");
    if (!nuevo.empty() && nuevo != renueva_) {  // cambia en cada uso: si no se guarda, la sesión se pierde
        renueva_ = nuevo;
        if (!guarda()) sinGuardar = true, VT_LOG("api: no se pudo guardar la sesión");
    }
}

std::string Crunchyroll::perfil() { std::lock_guard<std::recursive_mutex> l(m_); return perfil_; }
void Crunchyroll::confirmaPerfil(const std::string& id) { std::lock_guard<std::recursive_mutex> l(m_); confirmado_ = id; }

std::vector<Tramo> Crunchyroll::tramos(const std::string& episodio) {
    // Archivo público, sin sesión. Lo que no existe da 403.
    HttpRequest r;
    r.userAgent = agente_, r.url = "https://static.crunchyroll.com/skip-events/production/" + url_encode(episodio) + ".json";
    const HttpResponse x = http_request(r);
    JDocPtr j = x.ok() ? jparse(x.body, nullptr) : nullptr;
    std::vector<Tramo> v;
    if (!j) return VT_LOG("api: sin tramos que saltar: %s", motivo(x).c_str()), v;
    const std::pair<const char*, Tramo::Clase> clases[] = {{"recap", Tramo::Resumen}, {"intro", Tramo::Opening}, {"credits", Tramo::Ending}, {"preview", Tramo::Adelanto}};
    for (auto& c : clases) {
        const JVal* t = jget(*j, c.first);
        if (!t || !t->IsObject() || !jget(*t, "start") || !jget(*t, "end")) continue;
        const JVal &de = *jget(*t, "start"), &a = *jget(*t, "end");
        if (de.IsNumber() && a.IsNumber() && a.GetDouble() - de.GetDouble() > 5) v.push_back({c.second, de.GetDouble(), a.GetDouble()});
    }
    return v;
}

bool Crunchyroll::perfiles(std::vector<Perfil>& p, std::string* error) {
    JDocPtr j = datos("/accounts/v1/me/multiprofile", error);
    const JVal* d = j ? jget(*j, "profiles") : nullptr;
    if (!d || !d->IsArray()) return false;
    const std::string mio = perfil();
    for (auto& x : d->GetArray()) p.push_back({jstr(x, "profile_id"), jstr(x, "profile_name"), foto_de(jstr(x, "avatar")), jbool(x, "is_pin_protected"), jstr(x, "profile_id") == mio});
    return !p.empty() || falla(error, "la cuenta no tiene perfiles");
}

bool Crunchyroll::cambiaPerfil(const Perfil& p, const std::string& pin, bool* malPin, std::string* error) {
    std::lock_guard<std::recursive_mutex> l(m_);
    if (!acceso(error)) return false;
    HttpRequest r;
    r.method = "POST", r.userAgent = agente_;
    std::string pase;
    if (p.pin) {
        // Sin pide(): repetiría la petición tras un 401 y gastaría dos intentos del PIN.
        r.url = std::string(kBase) + "/auth/v1/" + cuenta_ + "/passtoken";
        r.headers = {"Authorization: Bearer " + token_, "Content-Type: application/json"};
        r.body = "{\"credential_type\":\"profile_pin\",\"profile_id\":" + json_string(p.id) + ",\"value\":" + json_string(pin) + "}";
        const HttpResponse x = http_request(r);
        JDocPtr j = x.ok() ? jparse(x.body, nullptr) : nullptr;
        pase = j ? jstr(*j, "code") : "";
        if (pase.empty()) {
            VT_LOG("api: comprobar el PIN: %s", motivo(x).c_str());
            if (x.status == 429) return falla(error, "demasiados intentos; espera un momento");
            *malPin = x.status == 400 || x.status == 401 || x.status == 403;
            return falla(error, motivo(x));
        }
    }
    r.url = std::string(kBase) + "/auth/v1/token";
    r.headers = {"Authorization: Basic " + basic_, "Content-Type: application/x-www-form-urlencoded"};
    if (!pase.empty()) r.headers.push_back("CrPassToken: " + pase);
    r.body = "grant_type=refresh_token_profile_id&scope=offline_access&device_name=CrunchVita&device_type=ANDROIDTV&device_id=" + url_encode(aparato_) +
             "&profile_id=" + url_encode(p.id) + "&refresh_token=" + url_encode(renueva_);
    const HttpResponse x = http_request(r);
    JDocPtr j = x.ok() ? jparse(x.body, nullptr) : nullptr;
    if (!j || jstr(*j, "access_token").empty()) {
        VT_LOG("api: cambiar de perfil: %s", motivo(x).c_str());
        return falla(error, motivo(x));
    }
    confirmado_.clear();
    adopta(*j);
    if (perfil_ != p.id) return falla(error, "el servicio no ha cambiado de perfil");
    confirmado_ = p.id;
    VT_LOG("api: perfil cambiado");
    return true;
}

HttpResponse Crunchyroll::pide(HttpRequest r, std::string* error) {
    HttpResponse x;
    for (int vez = 0; vez < 2; vez++) {
        std::string e;
        if (!acceso(&e)) {
            x = HttpResponse(), x.error = e;
            break;
        }
        HttpRequest q = r;
        {
            std::lock_guard<std::recursive_mutex> l(m_);
            q.userAgent = agente_;
            q.headers.push_back("Authorization: Bearer " + token_);
        }
        x = http_request(q);
        if (x.status != 401) break;
        std::lock_guard<std::recursive_mutex> l(m_);
        token_.clear();
    }
    if (!x.ok() && error) *error = motivo(x);
    return x;
}

JDocPtr Crunchyroll::datos(const std::string& ruta, std::string* error) {
    HttpRequest r;
    r.url = kBase + ruta + (contains(ruta, "?") ? "&" : "?") + "locale=" + idiomaCatalogo();
    HttpResponse x = pide(r, error);
    return x.ok() ? jparse(x.body, error) : nullptr;
}

std::string Crunchyroll::cuenta(std::string* error) {
    std::lock_guard<std::recursive_mutex> l(m_);
    if (cuenta_.empty()) acceso(error);
    return cuenta_;
}

bool Crunchyroll::cierraSesion() {
    std::lock_guard<std::recursive_mutex> l(m_);
    renueva_.clear(), token_.clear(), cuenta_.clear(), perfil_.clear(), confirmado_.clear();
    return guarda();
}

bool Crunchyroll::manda(const std::string& metodo, const std::string& ruta, const std::string& json, std::string* error) {
    {
        std::lock_guard<std::recursive_mutex> l(m_);
        if (!acceso(error)) return false;
        if (confirmado_.empty() || confirmado_ != perfil_) return falla(error, "la sesión no está en el perfil elegido");
    }
    HttpRequest r;
    r.method = metodo, r.url = kBase + ruta + "?locale=" + idiomaCatalogo(), r.body = json;
    if (!json.empty()) r.headers = {"Content-Type: application/json"};
    return pide(r, error).ok();
}

bool Crunchyroll::guardaAvance(const std::string& ep, int s, std::string* error) {
    const std::string yo = cuenta(error);
    return !yo.empty() && manda("POST", "/content/v2/" + yo + "/playheads", "{\"content_id\":" + json_string(ep) + ",\"playhead\":" + std::to_string(s) + "}", error);
}

bool Crunchyroll::abre(const std::string& ep, const std::string& sub, bool siempre, Stream& s, std::string* error) {
    s = Stream();
    HttpRequest r;
    r.url = std::string(kBase) + "/playback/v3/" + url_encode(ep) + "/tv/android_tv/play";
    std::string e;
    HttpResponse x = pide(r, &e);
    if (!x.ok()) return falla(error, std::string("pedir el episodio: ") + e);
    JDocPtr j = jparse(x.body, &e);
    if (!j) return falla(error, "pedir el episodio: respuesta no válida");
    s.episodio = ep, s.token = jstr(*j, "token"), s.audio = jstr(*j, "audioLocale");
    s.renueva = (int)std::max<long long>(jint(*j, "session.renewSeconds", 270), 30);
    write_file_atomic(dir_ + "/pendiente.json", "{\"episodio\":" + json_string(ep) + ",\"token\":" + json_string(s.token) + "}");
    r.url = jstr(*j, "url");
    const JVal* h = jget(*j, "hardSubs");
    const JVal* v = jget(*j, "versions");
    if (h && h->IsObject()) for (auto& x : h->GetObject()) if (std::string(x.name.GetString()) != "none") s.subs.push_back(x.name.GetString());
    if (v && v->IsArray()) for (auto& x : v->GetArray()) s.audios.push_back({jstr(x, "audio_locale"), jstr(x, "guid")});
    if (s.audios.empty()) s.audios.push_back({s.audio, ep});
    // Si el audio ya está en ese idioma (es-419 y es-ES valen lo mismo aquí), no hacen falta.
    if (!sub.empty() && (siempre || s.audio.substr(0, 2) != sub.substr(0, 2))) {
        const auto hay = [&](const std::string& i) { return std::find(s.subs.begin(), s.subs.end(), i) != s.subs.end(); };
        const std::string otro = sub == "es-419" ? "es-ES" : sub == "es-ES" ? "es-419" : sub == "pt-BR" ? "pt-PT" : sub == "pt-PT" ? "pt-BR" : "";
        const std::string cual = hay(sub) ? sub : hay(otro) ? otro : "";
        const std::string u = cual.empty() ? "" : jstr(jget(jget(h, cual.c_str()), "url"));
        if (!u.empty()) r.url = u, s.subtitulos = cual;
        else s.faltan = true;
    }
    x = r.url.empty() ? HttpResponse() : pide(r, &e);
    if (!x.ok() || !lee_mpd(x.body, s.manifiesto, &e)) {
        libera(s);
        return falla(error, std::string("leer el manifiesto: ") + e);
    }
    return true;
}

bool Crunchyroll::libera(Stream& s) {
    if (s.token.empty()) return true;
    HttpRequest r;
    r.method = "DELETE";
    r.url = std::string(kBase) + "/playback/v1/token/" + s.episodio + "/" + s.token;
    std::string e;
    for (int vez = 0; vez < 3; vez++) {
        const HttpResponse x = pide(r, &e);
        if (x.ok() || x.status == 403 || x.status == 404) {  // 403: ya no existe
            remove((dir_ + "/pendiente.json").c_str());
            return s.token.clear(), true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    VT_LOG("api: no se pudo liberar el stream: %s", e.c_str());
    return false;
}

void Crunchyroll::liberaPendiente() {
    std::string t;
    if (!read_file(dir_ + "/pendiente.json", t)) return;
    Stream s;
    if (JDocPtr j = jparse(t, nullptr)) s.episodio = jstr(*j, "episodio"), s.token = jstr(*j, "token");
    VT_LOG("api: había un stream sin liberar: %s", libera(s) ? "liberado" : "sigue abierto");
}

bool Crunchyroll::mantiene(const Stream& s, int segundo, std::string* error) {
    HttpRequest r;
    r.method = "PATCH";
    r.url = std::string(kBase) + "/playback/v1/token/" + s.episodio + "/" + s.token + "/keepAlive?playhead=" + std::to_string(segundo);
    return pide(r, error).ok();
}

bool Crunchyroll::licencia(const Stream& s, const std::string& peticion, std::string& respuesta, std::string* error) {
    HttpRequest r;
    r.method = "POST", r.url = kLicencia, r.body = peticion;
    r.headers = {"Content-Type: application/octet-stream", "X-Cr-Content-Id: " + s.episodio, "X-Cr-Video-Token: " + s.token};
    std::string e;
    const HttpResponse x = pide(r, &e);
    if (!x.ok()) return falla(error, std::string("servidor de licencias: ") + e);
    // Viene en JSON con la licencia en base64.
    JDocPtr j = !x.body.empty() && x.body[0] == '{' ? jparse(x.body, nullptr) : nullptr;
    if (!j) return respuesta = x.body, true;
    return base64(jstr(*j, "license"), respuesta) || falla(error, "servidor de licencias: respuesta sin licencia");
}

}  // namespace cv
