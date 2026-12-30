// Teclado propio, adaptado del de YouVita: mientras se escribe salen las series que coinciden. Con botones o con los dos pulgares.
#include <psp2/touch.h>

#include <algorithm>
#include <cmath>

#include "api/textos.h"
#include "app.h"
#include "core/util.h"

namespace cv {

namespace {

constexpr int COLS = 10, FILAS = 5;  // la última fila son teclas anchas
constexpr float TX = 96, TY = 52, Y0 = 232;
constexpr Rect CAMPO{12, 8, 936, 52};
constexpr size_t MAXIMO = 80, SUGERENCIAS = 4;

const char* const LETRAS[4][COLS] = {{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
                                     {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"},
                                     {"a", "s", "d", "f", "g", "h", "j", "k", "l", "ñ"},
                                     {"z", "x", "c", "v", "b", "n", "m", ",", ".", "-"}};
const char* const SIGNOS[4][COLS] = {{"á", "é", "í", "ó", "ú", "ü", "ç", "¿", "?", "!"},
                                     {"@", "#", "&", "%", "+", "=", "*", "/", "\\", "|"},
                                     {"(", ")", "[", "]", "\"", "'", ":", ";", "_", "~"},
                                     {"$", "€", "<", ">", "^", "¡", "·", ",", ".", "-"}};
// La ñ y las tildes que cambian según el idioma de la app.
const char* signo(bool signos, int f, int k) {
    const char i = *idioma();
    if (!signos && f == 2 && k == 9) return i == 'p' ? "ç" : i == 'e' && idioma()[1] == 'n' ? "'" : "ñ";
    if (signos && f == 0 && i == 'p') { static const char* const pt[] = {"á", "é", "í", "ó", "ú", "ã", "õ", "ê", "?", "!"}; return pt[k]; }
    return (signos ? SIGNOS : LETRAS)[f][k];
}
enum { ABC, ESPACIO, BORRAR, BUSCAR };
struct Ancha { int col, n; };
constexpr Ancha ANCHAS[] = {{0, 2}, {2, 4}, {6, 2}, {8, 2}};
int cual(int col) { return col < 2 ? ABC : col < 6 ? ESPACIO : col < 8 ? BORRAR : BUSCAR; }

class Teclado : public Vista {
public:
    Teclado(const std::string& texto, std::function<void(const std::string&)> listo) : texto_(texto), listo_(std::move(listo)) {
        cambio_ = texto_.empty() ? 0 : g_gfx.time;
        // Los dedos que ya estaban puestos al abrir no escriben.
        SceTouchData t{};
        sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1);
        for (unsigned i = 0; i < t.reportNum && i < 8; i++) dedos_.push_back(t.report[i].id);
    }

    std::vector<Accion> pie() override {
        return {{vt::BTN_SQUARE, T("Borrar"), [this] { borra(); }, true},
                {vt::BTN_R, T("Espacio"), [this] { escribe(" "); }},
                {vt::BTN_TRIANGLE, signos_ ? T("Letras") : T("Signos"), [this] { signos_ = !signos_; }},
                {vt::BTN_START, T("Buscar"), [this] { termina(texto_); }},
                {vt::BTN_CONFIRM, enSug_ ? T("Abrir") : T("Escribir"), [this] { if (enSug_) elige(sug_); else pulsa(fila_, col_); }},
                {vt::BTN_CANCEL, T("Cerrar"), [] { g_app->cierraTeclado(); }}};
    }

    void mueve(Input& in) override {
        pide();
        if (dedos()) return;  // ha terminado
        const int n = cuantas();
        if (in.tapped)
            for (int i = 0; i < n; i++) {
                const Rect r = sitio(i);
                if (in.tapIn(r.x - 4, r.y - 4, r.w + 8, r.h + 8)) return elige(i);
            }
        const bool izq = in.repeat(vt::BTN_LEFT), der = in.repeat(vt::BTN_RIGHT), sube = in.repeat(vt::BTN_UP), baja = in.repeat(vt::BTN_DOWN);
        if (enSug_) {
            if (izq && sug_ % 2) sug_--;
            if (der && sug_ % 2 == 0 && sug_ + 1 < n) sug_++;
            if (sube && sug_ >= 2) sug_ -= 2;
            if (baja) {
                if (sug_ + 2 < n) sug_ += 2;
                else enSug_ = false;
            }
            return;
        }
        if (izq || der) {
            if (fila_ == FILAS - 1) {
                const int k = (cual(col_) + (der ? 1 : 3)) % 4;
                col_ = ANCHAS[k].col;
            } else {
                col_ = (col_ + (der ? 1 : COLS - 1)) % COLS;
            }
        }
        if (baja) fila_ = std::min(fila_ + 1, FILAS - 1);
        if (sube) {
            if (fila_ > 0) fila_--;
            else if (n) enSug_ = true, sug_ = std::min(n - 1, (n > 2 ? 2 : 0) + (col_ >= COLS / 2));
        }
    }

    void dibuja() override {
        g_gfx.roundRect(CAMPO.x, CAMPO.y, CAMPO.w, CAMPO.h, 10, c::vidrio);
        g_gfx.ring(CAMPO.x + 26, CAMPO.y + 24, 8, 2.5f, c::suave);
        g_gfx.line(CAMPO.x + 32, CAMPO.y + 30, CAMPO.x + 38, CAMPO.y + 36, 3, c::suave);
        // Si no cabe, se ve el final, que es donde se escribe.
        const float w = ancho(texto_, 22), hueco = CAMPO.w - 80, x = CAMPO.x + 56 - std::max(0.0f, w - hueco);
        g_gfx.clip({CAMPO.x + 54, CAMPO.y, hueco + 8, CAMPO.h});
        if (texto_.empty()) letra(CAMPO.x + 64, CAMPO.y + 15, 19, c::suave, T("Busca una serie"));
        letra(x, CAMPO.y + 13, 22, c::texto, texto_);
        if (std::fmod(g_gfx.time - tecleo_, 1.0) < 0.6) g_gfx.rect(x + w + 2, CAMPO.y + 12, 2, 28, c::acento);
        g_gfx.unclip();

        const int n = cuantas();
        for (int i = 0; i < n; i++) {
            const Rect r = sitio(i);
            const bool aqui = enSug_ && i == sug_ && !g_dedo;
            const uint32_t f = aqui ? c::vidrioFuerte : c::vidrio;
            g_gfx.roundRect(r.x, r.y, r.w, r.h, 8, f);
            if (aqui) foco(r);
            if (texto_.empty()) {
                g_gfx.ring(r.x + 28, r.y + r.h / 2, 10, 2, c::suave);  // un reloj: lo ya buscado
                g_gfx.line(r.x + 28, r.y + r.h / 2, r.x + 28, r.y + r.h / 2 - 6, 2, c::suave);
                g_gfx.line(r.x + 28, r.y + r.h / 2, r.x + 33, r.y + r.h / 2, 2, c::suave);
                corta(r.x + 54, r.y + 22, r.w - 68, 18, c::texto, g_app->ajustes.busquedas[i]);
            } else {
                imagenEn(series_[i].alta, {r.x + 6, r.y + 4, 40, 60}, 180, 270);
                corta(r.x + 58, r.y + 13, r.w - 70, 18, c::texto, series_[i].titulo, true);
                corta(r.x + 58, r.y + 38, r.w - 70, 14, c::suave, series_[i].detalle);
            }
        }
        if (!n) {
            const bool espera = !texto_.empty() && (cambio_ > 0 || pidiendo_);
            if (espera) g_gfx.spinner(480, 142, 20, c::acento);
            else centro(480, 130, 17, c::suave, texto_.empty() ? T("Escribe y aquí saldrán las series que coincidan") : !fallo_.empty() ? fallo_.titulo.c_str() : T("Ninguna serie coincide"));
        }

        for (int f = 0; f < FILAS - 1; f++)
            for (int k = 0; k < COLS; k++) tecla({k * TX, Y0 + f * TY, TX, TY}, f, k, k, signo(signos_, f, k), 22);
        const char* const t[] = {signos_ ? "abc" : "á ? #", T("Espacio"), T("Borrar"), T("Buscar")};
        for (int i = 0; i < 4; i++) tecla({ANCHAS[i].col * TX, Y0 + 4 * TY, ANCHAS[i].n * TX, TY}, 4, ANCHAS[i].col, ANCHAS[i].col + ANCHAS[i].n - 1, t[i], 17);
    }

private:
    std::string texto_;
    std::function<void(const std::string&)> listo_;
    int fila_ = 1, col_ = 4, sug_ = 0, ultF_ = -1, ultK_ = -1, vez_ = 0;
    bool enSug_ = false, signos_ = false, pidiendo_ = false;
    Fallo fallo_;
    double tecleo_ = 0, cambio_ = 0;  // última pulsación; último cambio aún sin buscar (0: nada pendiente)
    double borraEn_ = 0;              // con el dedo puesto en «Borrar», cuándo toca la siguiente letra
    int dedoBorra_ = -1;
    std::vector<Obra> series_;
    std::vector<int> dedos_;

    static Rect sitio(int i) { return {12 + (i % 2) * 472.0f, 70 + (i / 2) * 78.0f, 464, 68}; }
    int cuantas() const { return (int)std::min(SUGERENCIAS, texto_.empty() ? g_app->ajustes.busquedas.size() : series_.size()); }

    void tecla(const Rect& s, int f, int k0, int k1, const std::string& t, float px) {
        const bool aqui = !g_dedo && !enSug_ && f == fila_ && col_ >= k0 && col_ <= k1;
        const bool recien = f == ultF_ && ultK_ >= k0 && ultK_ <= k1 && g_gfx.time - tecleo_ < 0.12;
        const bool lleno = aqui || recien || (f == 4 && k0 == 8);
        g_gfx.roundRect(s.x + 3, s.y + 3, s.w - 6, s.h - 6, 7, aqui || recien ? c::acento : lleno ? c::texto : c::vidrio);
        centro(s.x + s.w / 2, s.y + (s.h - px * 1.17f) / 2, px, lleno && !aqui && !recien ? c::oscuro : c::texto, t, true);
    }

    bool pulsa(int f, int k) {  // true: esta pantalla ha terminado
        fila_ = ultF_ = f, col_ = ultK_ = k, enSug_ = false, tecleo_ = g_gfx.time;
        if (f < FILAS - 1) return escribe(signo(signos_, f, k)), false;
        switch (cual(k)) {
            case ABC: signos_ = !signos_; break;
            case ESPACIO: escribe(" "); break;
            case BORRAR: borra(); break;
            default: termina(texto_); return !vt::trim(texto_).empty();
        }
        return false;
    }
    void escribe(const std::string& s) {
        tecleo_ = g_gfx.time;
        if (texto_.size() + s.size() > MAXIMO || (s == " " && (texto_.empty() || texto_.back() == ' '))) return;
        texto_ += s;
        cambia();
    }
    void borra() {
        tecleo_ = g_gfx.time;
        if (texto_.empty()) return;
        size_t n = texto_.size() - 1;
        while (n > 0 && ((unsigned char)texto_[n] & 0xC0) == 0x80) n--;  // una letra puede ser de varios bytes
        texto_.resize(n);
        cambia();
    }
    void cambia() {
        cambio_ = g_gfx.time, vez_++;
        if (texto_.empty()) series_.clear(), cambio_ = 0, pidiendo_ = false;
    }

    // Un cuarto de segundo sin teclear. Hasta que llega la respuesta se quedan las series anteriores.
    void pide() {
        if (cambio_ == 0 || g_gfx.time - cambio_ < 0.25) return;
        cambio_ = 0;
        const std::string q = vt::trim(texto_);
        if (q.empty()) return;
        struct R { bool ok = false; std::string e; std::vector<Obra> v; };
        pidiendo_ = true;
        aparte<R>([q] { R r; r.ok = g_app->catalogo.busca(q, r.v, &r.e, SUGERENCIAS); return r; }, [this, v = vez_](R& r) {
            if (v != vez_) return;
            pidiendo_ = false, fallo_ = r.ok ? Fallo() : g_app->falla("sugerencias", r.e), series_ = std::move(r.v);
            if (series_.empty()) enSug_ = false;
            sug_ = std::max(0, std::min(sug_, cuantas() - 1));
        });
    }

    void elige(int i) {
        if (i < 0 || i >= cuantas()) return;
        if (texto_.empty()) return termina(std::string(g_app->ajustes.busquedas[i]));
        const Obra o = series_[i];
        g_app->recuerda(o.titulo);
        g_app->cierraTeclado();
        g_app->ficha(o);
    }
    void termina(const std::string& s) {
        const std::string t = vt::trim(s);
        if (t.empty()) return aviso(T("Escribe algo para buscar"));
        g_app->recuerda(t);
        auto f = listo_;
        g_app->cierraTeclado();
        if (f) f(t);
    }

    // Cada dedo escribe al apoyarse, aunque el otro aún no se haya levantado.
    bool dedos() {
        SceTouchData t{};
        sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1);
        std::vector<int> ahora;
        bool sigueBorrando = false;
        for (unsigned i = 0; i < t.reportNum && i < 8; i++) {
            const int id = t.report[i].id;
            ahora.push_back(id);
            sigueBorrando |= id == dedoBorra_;
            if (std::find(dedos_.begin(), dedos_.end(), id) != dedos_.end()) continue;
            const float x = t.report[i].x / 2.0f, y = t.report[i].y / 2.0f;
            const int f = (int)std::floor((y - Y0) / TY), k = (int)(x / TX);
            if (y < Y0 || f >= FILAS || k < 0 || k >= COLS) continue;
            if (pulsa(f, k)) return true;
            if (f == FILAS - 1 && cual(k) == BORRAR) dedoBorra_ = id, borraEn_ = g_gfx.time + 0.4, sigueBorrando = true;
        }
        if (!sigueBorrando) dedoBorra_ = -1;
        else if (g_gfx.time >= borraEn_) borra(), borraEn_ = g_gfx.time + 0.075;
        dedos_ = ahora;
        return false;
    }
};

}  // namespace

std::unique_ptr<Vista> creaTeclado(const std::string& texto, std::function<void(const std::string&)> listo) {
    return std::make_unique<Teclado>(texto, std::move(listo));
}

}  // namespace cv
