// «¿Quién está viendo?»: elegir perfil y, si lo tiene, su PIN. El PIN lo comprueba el servicio; aquí ni se guarda ni se anota.
#include <algorithm>
#include <cmath>

#include "api/textos.h"
#include "app.h"
#include "core/util.h"

namespace cv {

namespace {

constexpr uint32_t COLORES[] = {rgba(196, 42, 92), rgba(48, 84, 142), rgba(44, 110, 92), rgba(104, 78, 164), rgba(168, 92, 40), rgba(56, 112, 128)};
constexpr float TW = 142, TH = 96, TX0 = 494, TY0 = 108;  // teclado de 3x4, en la mitad derecha
constexpr float MITAD = 430, GRANDE = 224, GY = 200;      // la columna junto al teclado y su foto
constexpr float ELEGIDA = 348;                            // ancho de la columna elegida
constexpr Rect SIEMPRE{600, 20, 336, 48};

void candado(float cx, float cy, uint32_t c) {
    g_gfx.ring(cx, cy - 5, 6, 2.5f, c);
    g_gfx.roundRect(cx - 8, cy - 3, 16, 12, 3, c);
}

class Perfiles : public Vista {
public:
    Perfiles(std::vector<Perfil> p, bool obligatorio) : p_(std::move(p)), obligatorio_(obligatorio), siempre_(!g_app->ajustes.pregunta) {
        for (int i = 0; i < (int)p_.size(); i++) if (p_[i].elegido) sel_ = i;
        peso_[sel_] = 1;
    }

    void mueve(Input& in) override {
        if (in.touching && dedoEn_ >= 0) pulsadaEn_ = g_gfx.time;  // encendida mientras siga el dedo
        else dedoEn_ = -1;
        if (espera_) return;
        if (pin_) return muevePin(in);
        const int n = (int)p_.size();
        if (in.tapIn(SIEMPRE.x, SIEMPRE.y, SIEMPRE.w, SIEMPRE.h)) return in.consumeTap(), void(siempre_ = !siempre_);
        if (in.repeat(vt::BTN_LEFT)) sel_ = std::max(0, sel_ - 1);
        if (in.repeat(vt::BTN_RIGHT)) sel_ = std::min(n - 1, sel_ + 1);
        for (int i = 0; i < n; i++)
            if (in.tapIn(columna(i).x, 0, columna(i).w, PIE - 8)) return sel_ = i, elige();

    }

    // Una columna por perfil; la elegida se ensancha. Con PIN, se queda con la mitad izquierda y el teclado entra por la derecha.
    void dibuja() override {
        const double t = g_gfx.time;
        const float paso = (float)std::min(0.05, t - antes_) / 0.38f;
        antes_ = t;
        viaje_ = pin_ ? std::min(1.0f, viaje_ + paso) : std::max(0.0f, viaje_ - paso);
        for (int i = 0; i < (int)p_.size(); i++) peso_[i] += ((i == sel_) - peso_[i]) * 0.2f;
        const float f = viaje_ * viaje_ * (3 - 2 * viaje_);
        g_gfx.rect(0, 0, 960, 544, c::fondo);
        for (int i = 0; i < (int)p_.size(); i++) if (i != sel_ && f < 1) dibujaColumna(i, columna(i), f);
        if (f > 0) dibujaTeclado(f);
        Rect r = columna(sel_);
        r.x *= 1 - f, r.w = mezcla(r.w, MITAD, f);
        dibujaColumna(sel_, r, f);
        if (f >= 1) return;
        const float a = 1 - f;
        g_gfx.vgradient(0, 0, 960, 110, tenue(c::fondo, 0.8f * a), tenue(c::fondo, 0));
        titular(30, 28, 25, tenue(c::texto, a), T("¿Quién está viendo?"));
        g_gfx.roundRect(SIEMPRE.x, SIEMPRE.y, SIEMPRE.w, SIEMPRE.h, 9, tenue(rgba(0, 0, 0, 110), a));
        letra(SIEMPRE.x + 16, SIEMPRE.y + 14, 16, tenue(c::texto, a), T("Usar siempre este perfil"), true);
        const float ix = SIEMPRE.x + SIEMPRE.w - 56, iy = SIEMPRE.y + 12;
        g_gfx.roundRect(ix, iy, 40, 24, 12, tenue(siempre_ ? c::acento : c::alto, a));
        g_gfx.circle(ix + (siempre_ ? 28 : 12), iy + 12, 9, tenue(c::texto, a));
        if (!error_.empty() && !pin_) centro(480, 84, 16, c::mal, g_gfx.ellipsize(error_, 860, 16 / 18.0f));
    }

    std::vector<Accion> pie() override {
        if (espera_) return {};
        if (pin_) return {{vt::BTN_SQUARE, T("Borrar"), [this] { borra(); }, true}, {vt::BTN_CONFIRM, T("Pulsar"), [this] { pulsa(tecla_); }},
                          {vt::BTN_CANCEL, T("Volver"), [this] { pin_ = false, cifras_.clear(), error_.clear(); }}};
        std::vector<Accion> a{{vt::BTN_SQUARE, siempre_ ? T("Preguntar cada vez") : T("Usar siempre"), [this] { siempre_ = !siempre_; }},
                              {vt::BTN_CONFIRM, T("Elegir"), [this] { elige(); }}};
        if (!obligatorio_) a.push_back({vt::BTN_CANCEL, T("Volver"), [] { g_app->cierraPerfiles(); }});
        return a;
    }

private:
    std::vector<Perfil> p_;
    bool obligatorio_, siempre_, pin_ = false, espera_ = false;
    int sel_ = 0, tecla_ = 4, pulsada_ = -1, dedoEn_ = -1;  // pulsada_: la última tecla; dedoEn_: la que tiene el dedo encima
    double pulsadaEn_ = -9, cifraEn_ = -9;
    std::string cifras_, error_;
    double tiemblaHasta_ = 0, antes_ = 0;
    float viaje_ = 0;  // 0: la fila; 1: el PIN

    std::vector<float> peso_ = std::vector<float>(p_.size(), 0.0f);  // 1: la columna elegida

    Rect columna(int i) const {
        const int n = (int)p_.size();
        const float suma = std::max(0.01f, sumaPesos()), otra = n > 1 ? (960 - ELEGIDA) / (n - 1) : 0, ancha = n > 1 ? ELEGIDA : 960;
        auto w = [&](int k) { return otra + (ancha - otra) * peso_[k] / suma; };
        float x = 0;
        for (int k = 0; k < i; k++) x += w(k);
        return {x, 0, w(i), 544};
    }
    float sumaPesos() const { float s = 0; for (float p : peso_) s += p; return s; }
    static std::string rotulo(int i) { return i < 9 ? std::to_string(i + 1) : i == 9 ? T("Volver") : i == 10 ? "0" : T("Borrar"); }

    void dibujaColumna(int i, const Rect& r, float f) const {
        const float g = std::min(1.0f, peso_[i] / std::max(0.01f, sumaPesos())), a = i == sel_ ? 1 : 1 - f;
        const Perfil& q = p_[i];
        g_gfx.clip(r);
        g_gfx.vgradient(r.x, 0, r.w + 1, 544, tenue(COLORES[i % 6], a * mezcla(0.34f, 1, g)), tenue(COLORES[i % 6], a * mezcla(0.10f, 0.45f, g)));
        ondas(250, rgba(255, 255, 255, (uint8_t)(a * mezcla(30, 120, g))));
        // La foto llega en 170x170: más grande de unos 220 se vería borrosa.
        const double t = g_gfx.time;
        const float sacude = i == sel_ && t < tiemblaHasta_ ? 9 * std::sin((float)t * 50) * f : 0;
        const float d = mezcla(mezcla(124, 200, g), GRANDE, i == sel_ ? f : 0), px = r.x + r.w / 2 + sacude, py = mezcla(mezcla(250, 236, g), GY, i == sel_ ? f : 0);
        if (i == sel_) {
            const float late = 0.5f + 0.5f * std::sin((float)std::fmod(t, 628.0) * 2);
            const uint32_t borde = pin_ && !error_.empty() ? c::mal : c::texto;
            g_gfx.circle(px, py, d / 2 + 12 + 6 * late, tenue(borde, 0.12f * g));
            if (espera_) g_gfx.spinner(px, py, d / 2 + 9, c::texto);
            else g_gfx.ring(px, py, d / 2 + 7, 4, tenue(borde, g));
        }
        fotoPerfil(q.foto, q.nombre, px - d / 2, py - d / 2, d, COLORES[(i + 1) % 6], a * mezcla(0.6f, 1, g));
        const float px2 = mezcla(20, 34, g), y = mezcla(mezcla(330, 368, g), 350, i == sel_ ? f : 0);
        centroTitular(r.x + r.w / 2, y, px2, tenue(c::texto, a * mezcla(0.75f, 1, g)), g_gfx.ellipsize(q.nombre, r.w - 24, px2 / 18, vt::W_BOLD));
        if (f < 1 && q.pin) candado(r.x + r.w / 2, y + px2 * 1.17f + 22, tenue(c::texto, 0.7f * (1 - f)));
        if (i == sel_ && f > 0) {
            const bool mal = !error_.empty();
            centro(r.x + r.w / 2, y + 48, 17, tenue(c::texto, f), espera_ ? T("Comprobando...") : mal ? g_gfx.ellipsize(error_, 400, 17 / 18.0f) : T("Escribe tu PIN"), mal);
            centro(r.x + r.w / 2, y + 76, 14, tenue(c::texto, f * 0.7f), T("Lo comprueba Crunchyroll y no se guarda"));
        }
        g_gfx.unclip();
    }

    void dibujaTeclado(float a) const {
        const float dx = (1 - a) * 90, cx0 = TX0 + TW * 1.5f + dx + (g_gfx.time < tiemblaHasta_ ? 9 * std::sin((float)g_gfx.time * 50) : 0);
        for (int i = 0; i < 4; i++) {
            const float cx = cx0 + (i - 1.5f) * 48;
            if (i < (int)cifras_.size()) {
                // La última cifra se ve un momento: así se sabe si uno se ha equivocado.
                const float edad = (float)(g_gfx.time - cifraEn_);
                if (i + 1 == (int)cifras_.size() && edad < 0.6f) centroTitular(cx, 40, 36, tenue(c::texto, a), cifras_.substr(i, 1));
                else g_gfx.circle(cx, 62, 12, tenue(c::acento, a));
            }
            else g_gfx.ring(cx, 62, 12, 2.5f, tenue(c::suave, a));
        }
        for (int i = 0; i < 12; i++) {
            const Rect r{TX0 + (i % 3) * TW + 5 + dx, TY0 + (i / 3) * TH + 5, TW - 10, TH - 10};
            const bool aqui = i == tecla_ && !g_dedo;
            caja(r, 9, tenue(aqui ? c::acento : c::vidrio, a), aqui ? 18 : 0);
            // Al pulsarla se enciende, y se apaga poco a poco.
            const float luz = i == pulsada_ ? std::max(0.0f, 1 - std::max(0.0f, (float)(g_gfx.time - pulsadaEn_) - 0.08f) / 0.35f) : 0;
            if (luz > 0) caja(r, 9, tenue(aqui ? c::texto : c::acento, a * luz * (aqui ? 0.45f : 1)), aqui ? 18 : 0);
            if (i > 8 && i != 10) centro(r.x + r.w / 2, r.y + r.h / 2 - 12, 19, tenue(c::texto, a), rotulo(i), true);
            else centroTitular(r.x + r.w / 2, r.y + r.h / 2 - 22, 35, tenue(c::texto, a), rotulo(i));
        }
    }

    void muevePin(Input& in) {
        if (in.repeat(vt::BTN_LEFT) && tecla_ % 3) tecla_--;
        if (in.repeat(vt::BTN_RIGHT) && tecla_ % 3 < 2) tecla_++;
        if (in.repeat(vt::BTN_UP) && tecla_ > 2) tecla_ -= 3;
        if (in.repeat(vt::BTN_DOWN) && tecla_ < 9) tecla_ += 3;
        if (in.touchBegan) {  // al apoyar, como en el teclado
            const int k = (int)std::floor((in.tx - TX0) / TW), f = (int)std::floor((in.ty - TY0) / TH);
            if (k >= 0 && k < 3 && f >= 0 && f < 4) dedoEn_ = f * 3 + k, pulsa(tecla_ = dedoEn_);
        }
    }
    void borra() { if (!cifras_.empty()) cifras_.pop_back(); }
    void pulsa(int t) {
        pulsada_ = t, pulsadaEn_ = g_gfx.time;
        if (t == 9) { pin_ = false, cifras_.clear(), error_.clear(); return; }
        if (t == 11) return borra();
        error_.clear();
        if (cifras_.size() < 4) cifraEn_ = g_gfx.time, cifras_ += t == 10 ? '0' : (char)('1' + t);
        if (cifras_.size() == 4) entra();
    }
    void elige() {
        error_.clear();
        if (p_[sel_].pin) pin_ = true, cifras_.clear(), tecla_ = 4;
        else entra();
    }
    void entra() {
        espera_ = true;
        struct R { bool ok = false, pin = false; std::string e; };
        g_app->sueltaVideo();  // el stream abierto es del perfil de antes
        aparte<R>([p = p_[sel_], c = cifras_] {
            R r;
            g_app->esperaSuelto();
            r.ok = g_app->api.cambiaPerfil(p, c, &r.pin, &r.e);
            return r;
        }, [this](R& r) {
            espera_ = false, cifras_.clear();
            if (!r.ok) {
                error_ = r.pin ? std::string(T("PIN incorrecto")) : g_app->falla("cambiar de perfil", r.e).titulo, tiemblaHasta_ = g_gfx.time + 0.35;
                if (!pin_) aviso(error_, 5);  // sin PIN no hay dónde escribirlo
                return;
            }
            g_app->perfilElegido(p_[sel_], siempre_);
        });
    }
};

}  // namespace

std::unique_ptr<Vista> creaPerfiles(std::vector<Perfil> p, bool obligatorio) { return std::make_unique<Perfiles>(std::move(p), obligatorio); }

}  // namespace cv
