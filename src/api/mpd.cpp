#include "mpd.h"

#include <cstdlib>
#include <cstring>

#include "core/util.h"
#include "textos.h"

namespace cv {

namespace {

struct Etiqueta {
    std::string nombre, atributos;  // nombre sin prefijo
    bool cierra = false, vacia = false;
};

// Recorre el XML etiqueta a etiqueta. texto: lo que había entre la anterior y esta.
struct Lector {
    const std::string& s;
    size_t p = 0;
    bool sigue(Etiqueta& e, std::string& texto) {
        for (;;) {
            const size_t a = s.find('<', p);
            if (a == std::string::npos) return false;
            texto = s.substr(p, a - p);
            if (s.compare(a, 4, "<!--") == 0) {
                const size_t f = s.find("-->", a);
                if (f == std::string::npos) return false;
                p = f + 3;
                continue;
            }
            const size_t f = s.find('>', a);
            if (f == std::string::npos) return false;
            p = f + 1;
            if (s[a + 1] == '?' || s[a + 1] == '!') continue;
            size_t i = a + 1;
            e.cierra = s[i] == '/';
            if (e.cierra) i++;
            const size_t n = s.find_first_of(" \t\r\n/>", i);
            e.nombre = s.substr(i, n - i);
            e.vacia = !e.cierra && s[f - 1] == '/';
            e.atributos = s.substr(n, f - n);
            const size_t d = e.nombre.find(':');
            if (d != std::string::npos) e.nombre.erase(0, d + 1);
            return true;
        }
    }
};

std::string limpia(std::string t) {
    const struct { const char *de, *a; } c[] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&#38;", "&"}, {"&amp;", "&"}};
    for (auto& x : c) t = vt::replace_all(t, x.de, x.a);
    return vt::trim(t);
}

std::string atributo(const std::string& a, const char* n) {
    const size_t k = strlen(n);
    for (size_t p = 0; (p = a.find(n, p)) != std::string::npos; p += k) {
        if (p == 0 || !strchr(" \t\r\n", a[p - 1]) || p + k + 1 >= a.size() || a[p + k] != '=') continue;
        const char q = a[p + k + 1];
        const size_t f = a.find(q, p + k + 2);
        if ((q == '"' || q == '\'') && f != std::string::npos) return limpia(a.substr(p + k + 2, f - p - k - 2));
    }
    return "";
}

}  // namespace

bool base64(const std::string& t, std::string& o) {
    o.clear();
    uint32_t v = 0;
    int bits = 0;
    bool fin = false;
    for (char c : t) {
        int x;
        if (c >= 'A' && c <= 'Z') x = c - 'A';
        else if (c >= 'a' && c <= 'z') x = c - 'a' + 26;
        else if (c >= '0' && c <= '9') x = c - '0' + 52;
        else if (c == '+' || c == '-') x = 62;
        else if (c == '/' || c == '_') x = 63;
        else if (c == '=') { fin = true; continue; }
        else if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        else return false;
        if (fin) return false;
        v = (v << 6) | x;
        if ((bits += 6) >= 8) o += (char)(v >> (bits -= 8));
    }
    return !o.empty();
}

const Pista* Manifiesto::video(int maximo) const {
    const Pista *mejor = nullptr, *baja = nullptr;
    for (const Pista& p : pistas) {
        if (!p.video || !vt::starts_with(p.codec, "avc")) continue;
        if (!baja || p.alto < baja->alto || (p.alto == baja->alto && p.bps < baja->bps)) baja = &p;
        // A igual altura, la que menos pesa: hay tres 1080p y la diferencia no se ve en esta pantalla.
        if (p.alto <= maximo && (!mejor || p.alto > mejor->alto || (p.alto == mejor->alto && p.bps < mejor->bps))) mejor = &p;
    }
    return mejor ? mejor : baja;
}

const Pista* Manifiesto::audio() const {
    const Pista* m = nullptr;
    for (const Pista& p : pistas)
        if (!p.video && vt::starts_with(p.codec, "mp4a.40.") && (!m || p.bps > m->bps)) m = &p;
    return m;
}

bool lee_mpd(const std::string& xml, Manifiesto& m, std::string* error) {
    m = Manifiesto();
    Lector l{xml};
    Etiqueta e;
    std::string texto, tipo, codec;
    Pista p;
    bool enRep = false, widevine = false;
    while (l.sigue(e, texto)) {
        if (e.cierra) {
            if (e.nombre == "Representation") {
                if (enRep && !p.url.empty() && p.finIndice > 0) m.pistas.push_back(p);
                enRep = false;
            } else if (e.nombre == "ContentProtection") {
                widevine = false;
            } else if (e.nombre == "pssh" && widevine && m.pssh.empty()) {
                if (!base64(texto, m.pssh)) m.pssh.clear();
            } else if (e.nombre == "BaseURL" && enRep) {
                p.url = limpia(texto);
            }
            continue;
        }
        if (e.nombre == "AdaptationSet") {
            tipo = atributo(e.atributos, "contentType");
            if (tipo.empty()) tipo = atributo(e.atributos, "mimeType");
            codec = atributo(e.atributos, "codecs");
        } else if (e.nombre == "ContentProtection") {
            std::string s = atributo(e.atributos, "schemeIdUri");
            for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32;
            widevine = !e.vacia && s == "urn:uuid:edef8ba9-79d6-4ace-a3c8-27dcd51d21ed";
        } else if (e.nombre == "Representation") {
            p = Pista();
            const std::string mime = atributo(e.atributos, "mimeType"), propio = atributo(e.atributos, "codecs");
            p.video = vt::starts_with(mime.empty() ? tipo : mime, "video");
            p.codec = propio.empty() ? codec : propio;
            p.ancho = atoi(atributo(e.atributos, "width").c_str());
            p.alto = atoi(atributo(e.atributos, "height").c_str());
            p.bps = atoi(atributo(e.atributos, "bandwidth").c_str());
            enRep = !e.vacia;
        } else if (e.nombre == "SegmentBase" && enRep) {
            const std::string r = atributo(e.atributos, "indexRange");
            const size_t g = r.find('-');
            if (g != std::string::npos) p.finIndice = atoll(r.c_str() + g + 1);
        }
    }
    if (m.pistas.empty()) {
        if (error) *error = "manifiesto sin pistas reconocibles";
        return false;
    }
    return true;
}

}  // namespace cv
