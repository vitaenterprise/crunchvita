#include "pantalla.h"

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/touch.h>

#include <algorithm>
#include <cmath>

#include <vita2d.h>

#include "api/errores.h"
#include "api/textos.h"
#include "core/util.h"
#include "ui/piezas.h"

namespace cv {

namespace {
constexpr unsigned kAcento = c::acento, kTexto = c::texto, kSuave = c::suave, kVelo = c::velo, kCarril = c::carril;
constexpr unsigned kBajado = RGBA8(255, 255, 255, 110);
constexpr float kBarraX = 130, kBarraW = 700, kBarraY = 492;

constexpr Rect SALTAR{706, 384, 226, 52};
constexpr Rect VOLVER{212, 330, 258, 70}, OTRA{490, 330, 258, 70}, SOLO{351, 330, 258, 70};  // ante un fallo
constexpr const char *kTramos[] = {N_("Opening"), N_("Resumen"), N_("Ending"), N_("Adelanto")};
constexpr const char *kSaltar[] = {N_("Saltar opening"), N_("Saltar resumen"), N_("Saltar ending"), N_("Saltar adelanto")};

void centradoParrafo(float y, unsigned c, float px, const std::string& t) { centroParrafo(480, y, 800, px, c, t, 5); }
void gira(float x, float y) {  // espera: ocho puntos que se encienden por turno
    const double t = vt::monotonic_seconds() * 10;
    for (int i = 0; i < 8; i++) {
        const int edad = ((int)t - i) & 7;
        vita2d_draw_fill_circle(x + 26 * cosf(i * 0.785398f), y + 26 * sinf(i * 0.785398f), 5, RGBA8(242, 58, 107, 255 - edad * 30));
    }
}
}  // namespace

void Mando::lee() {
    antes_ = ahora_ | (antes_ == ~0u ? ~0u : 0);
    SceCtrlData d{};
    sceCtrlPeekBufferPositive(0, &d, 1);
    if (antes_ == ~0u) antes_ = d.buttons;
    if (invertido_) {
        const unsigned b = d.buttons & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE);
        if (b == SCE_CTRL_CROSS || b == SCE_CTRL_CIRCLE) d.buttons ^= SCE_CTRL_CROSS | SCE_CTRL_CIRCLE;
    }
    ahora_ = d.buttons;
    fotogramas_ = ahora_ && ahora_ == antes_ ? fotogramas_ + 1 : 0;
    dedoAntes_ = dedo_;
    SceTouchData t{};
    sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1);
    dedo_ = t.reportNum > 0;
    if (dedo_) x_ = t.report[0].x / 2.0f, y_ = t.report[0].y / 2.0f;  // el panel tiene el doble de resolución
    if (dedo_ && !dedoAntes_) x0_ = x_, y0_ = y_;
}

bool Mando::repite(unsigned b) const { return pulsa(b) || ((ahora_ & b) && fotogramas_ > 24 && fotogramas_ % 9 == 0); }

bool Mando::toque(float x, float y, float w, float h) const {
    auto dentro = [&](float a, float b) { return a >= x && a < x + w && b >= y && b < y + h; };
    return suelta() && dentro(x_, y_) && dentro(x0_, y0_);
}

// Los primeros segundos del tramo, y después solo con los mandos a la vista.
bool Pantalla::saleTramo(double ahora, bool mandos) const { return tramo_ >= 0 && (mandos || ahora - tramoDesde_ < 10); }

Pantalla::Orden Pantalla::dibuja(Visionado& v, const Mando& m, const std::string& titulo, const std::string& siguiente, bool seguido, bool salta, bool hayRed) {
    const double ahora = vt::monotonic_seconds();
    Reproductor* r = v.reproductor();
    const auto e = r ? r->estado() : Reproductor::Estado::Cargando;
    using E = Reproductor::Estado;
    if (e != E::Fin) fin_ = 0;
    else if (fin_ == 0) fin_ = ahora;
    const double faltan = e == E::Fin && !siguiente.empty() && seguido ? fin_ + 8 - ahora : 1;
    const std::string msj = v.mensaje(), cod = v.codigo();
    const Fallo f = v.fallo() ? explicaVideo(msj, hayRed) : Fallo();
    const bool remedio = f.reintentar || f.entrar;
    if (f.empty() && e != E::Error && e != E::Pausa && (e != E::Fin || (seguido && !siguiente.empty()))) sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);

    const bool seVeian = ahora < visible_;
    if (episodio_ != v.episodio()) episodio_ = v.episodio(), saltados_ = 0, tramo_ = -1, destino_ = -1;
    const std::vector<Tramo> tramos = v.tramos();
    bool sale = m.pulsa(SCE_CTRL_CIRCLE) || (seVeian && m.toque(0, 0, 200, 90));
    bool otra = false;
    if (!f.empty()) {
        const Rect& q = remedio ? VOLVER : SOLO;
        sale = sale || m.toque(q.x, q.y, q.w, q.h) || (!remedio && m.pulsa(SCE_CTRL_CROSS));
        otra = !sale && remedio && (m.pulsa(SCE_CTRL_CROSS) || m.toque(OTRA.x, OTRA.y, OTRA.w, OTRA.h));
    }
    const bool controla = r && (e == E::En_marcha || e == E::Pausa || e == E::Esperando || e == E::Fin);
    const bool sigue = !siguiente.empty() && (m.pulsa(SCE_CTRL_SQUARE) || (seVeian && m.toque(740, 0, 220, 80)) || faltan <= 0 ||
                                              (e == E::Fin && m.toque(200, 330, 560, 90)));
    const bool idiomas = controla && e != E::Fin && !sale && !sigue &&
                         (m.pulsa(SCE_CTRL_SELECT) || (seVeian && m.toque(idiomasX_ - 8, 0, (siguiente.empty() ? 960 : 740) - idiomasX_ + 8, 80)));
    if (m.alguno() || !controla) visible_ = ahora + 4;

    if (controla) {
        const double dur = r->duracion();
        auto mueve = [&](double s) {
            destino_ = std::max(0.0, std::min(dur - 1, (destino_ >= 0 ? destino_ : r->posicion()) + s));
            aplicaEn_ = ahora + 0.4;  // varias pulsaciones seguidas, un solo salto
        };
        if (m.repite(SCE_CTRL_LEFT)) mueve(-10);
        if (m.repite(SCE_CTRL_RIGHT)) mueve(10);
        if (m.repite(SCE_CTRL_LTRIGGER)) mueve(-85);
        if (m.repite(SCE_CTRL_RTRIGGER)) mueve(85);  // lo que dura una cabecera
        // Opening, ending...: triángulo o tocar el rótulo; con el ajuste puesto, solo.
        const double pos = r->posicion();
        int t = -1;
        for (int i = 0; i < (int)tramos.size(); i++) if (pos >= tramos[i].de && pos < std::min(tramos[i].a, dur) - 2) t = i;
        if (e == E::Fin || e == E::Esperando) t = e == E::Fin ? -1 : tramo_;
        if (t != tramo_) tramo_ = t, tramoDesde_ = ahora;
        const bool toca = saleTramo(ahora, seVeian) && m.toque(SALTAR.x, SALTAR.y, SALTAR.w, SALTAR.h);
        if (t >= 0 && t < (int)tramos.size() && destino_ < 0) {
            const bool solo = salta && !(saltados_ & 1 << t) && pos < tramos[t].de + 3 && e == E::En_marcha;
            if (solo || toca || m.pulsa(SCE_CTRL_TRIANGLE)) {
                saltados_ |= 1 << t;
                if (solo) aviso(vt::str_printf(T("%s: saltado"), T(kTramos[tramos[t].clase])));
                else visible_ = 0;
                r->salta(std::min(tramos[t].a, dur - 1));
            }
        }
        bool alterna = !toca && m.pulsa(SCE_CTRL_CROSS | SCE_CTRL_START);
        // Con el dedo: la barra se arrastra; con los mandos a la vista, el centro pausa y los lados saltan.
        if (m.dedo() && seVeian && m.y0() > kBarraY - 32 && m.x0() > kBarraX - 30 && m.x0() < kBarraX + kBarraW + 30) {
            arrastra_ = true;
            destino_ = std::max(0.0, std::min(1.0, (double)(m.x() - kBarraX) / kBarraW)) * (dur - 1);
            aplicaEn_ = ahora + 1000, visible_ = ahora + 4;
        } else if (m.suelta()) {
            if (arrastra_) aplicaEn_ = ahora;
            else if (seVeian && !toca) {
                if (m.toque(380, 172, 200, 200)) alterna = true;
                else if (m.toque(180, 172, 180, 200)) mueve(-10);
                else if (m.toque(600, 172, 180, 200)) mueve(10);
            }
            arrastra_ = false;
        }
        if (alterna) {
            if (e == E::Fin) r->salta(0), r->pausa(false);
            else r->pausa(!r->enPausa());
        }
        if (destino_ >= 0 && ahora >= aplicaEn_) r->salta(destino_), destino_ = -1;
    }

    if (r) vita2d_draw_rectangle(0, 0, 960, 544, RGBA8(0, 0, 0, 255)), r->dibuja(0, 0, 960, 544);

    if (!f.empty()) {
        vita2d_draw_rectangle(0, 0, 960, 544, kVelo);
        centroTitular(480, 170, 30, kTexto, f.titulo);
        centroParrafo(480, 222, 680, 18, kSuave, f.consejo, 3);
        pulsador(remedio ? VOLVER : SOLO, T("Volver"), !remedio && !g_dedo, I_NADA, 21);
        if (remedio) pulsador(OTRA, f.entrar ? T("Entrar de nuevo") : T("Reintentar"), !g_dedo, I_NADA, 21);
    } else if (!cod.empty()) {
        centradoParrafo(170, kTexto, 20, msj);
        centro(480, 290, 46, kAcento, cod, true);
    } else if (!msj.empty() || e == E::Cargando || e == E::Esperando) {
        gira(480, 272);
        if (!msj.empty()) centro(480, 334, 18, kTexto, msj);
    }

    if (ahora < visible_ || e == E::Pausa || e == E::Fin || destino_ >= 0) {
        vita2d_draw_rectangle(0, 0, 960, 70, kVelo);
        letra(28, 24, 18, kTexto, std::string(g_circuloAcepta ? "X  " : "O  ") + T("Volver"));
        const float fin = siguiente.empty() ? 932 : 744;
        const std::string idiomas = T("Audio y subtítulos");
        idiomasX_ = controla ? fin - ancho(idiomas, 18) - 78 : fin;
        corta(150, 24, idiomasX_ - 170, 18, kSuave, titulo);
        if (controla) {
            g_gfx.roundFrame(idiomasX_, 24, 66, 22, 5, 1.5f, kTexto);
            centro(idiomasX_ + 33, 28, 12, kTexto, "SELECT", true);
            letra(idiomasX_ + 76, 24, 18, kTexto, idiomas);
        }
        if (!siguiente.empty()) {  // cuadrado
            g_gfx.roundFrame(766, 26, 16, 16, 1, 2, kTexto);
            letra(794, 24, 18, kTexto, T("Siguiente"));
        }
        if (controla) {
            vita2d_draw_rectangle(0, 450, 960, 94, kVelo);
            const double dur = std::max(1.0, r->duracion()), p = destino_ >= 0 ? destino_ : r->posicion();
            const float x = kBarraX + kBarraW * (float)(p / dur), b = kBarraX + kBarraW * (float)std::min(1.0, r->bajado() / dur);
            vita2d_draw_rectangle(kBarraX, kBarraY - 3, kBarraW, 6, kCarril);
            for (const Tramo& t : tramos) {  // dónde están los que se pueden saltar
                const float a = kBarraX + kBarraW * (float)(t.de / dur), f = kBarraX + kBarraW * (float)std::min(1.0, t.a / dur);
                if (f > a) vita2d_draw_rectangle(a, kBarraY + 7, f - a, 2, kSuave);
            }
            if (b > x) vita2d_draw_rectangle(x, kBarraY - 3, b - x, 6, kBajado);
            vita2d_draw_rectangle(kBarraX, kBarraY - 3, x - kBarraX, 6, kAcento);
            vita2d_draw_fill_circle(x, kBarraY, arrastra_ ? 13 : 9, kAcento);
            letra(28, kBarraY - 11, 18, kTexto, vt::format_duration((int)p));
            letra(850, kBarraY - 11, 18, kSuave, vt::format_duration((int)dur));
            if (e == E::Pausa || e == E::Fin) {  // triángulo: se puede seguir
                vita2d_draw_fill_circle(480, 272, 46, kVelo);
                for (int i = 0; i < 34; i++) vita2d_draw_rectangle(466 + i, 272 - (34 - i) * 0.6f, 1, (34 - i) * 1.2f, kTexto);
            } else if (e == E::En_marcha) {
                vita2d_draw_fill_circle(480, 272, 46, kVelo);
                vita2d_draw_rectangle(464, 252, 11, 40, kTexto);
                vita2d_draw_rectangle(485, 252, 11, 40, kTexto);
            }
            if (e != E::Esperando) {
                letra(256, 260, 20, kTexto, "-10");
                letra(668, 260, 20, kTexto, "+10");
            }
        }
    }
    if (tramo_ >= 0 && tramo_ < (int)tramos.size() && controla && saleTramo(ahora, ahora < visible_ || e == E::Pausa)) {
        caja(SALTAR, 9, rgba(30, 31, 36, 235), 14);
        const std::string t = T(kSaltar[tramos[tramo_].clase]);
        const float w = ancho(t, 18, true) + 30, x = SALTAR.x + (SALTAR.w - w) / 2, cy = SALTAR.y + SALTAR.h / 2;
        g_gfx.line(x + 8, cy - 8, x, cy + 6, 2, kTexto), g_gfx.line(x + 8, cy - 8, x + 16, cy + 6, 2, kTexto), g_gfx.line(x, cy + 6, x + 16, cy + 6, 2, kTexto);
        letra(x + 30, cy - 11, 18, kTexto, t, true);
    }
    if (e == E::Fin && !siguiente.empty()) {
        g_gfx.roundRect(200, 340, 560, 80, 14, c::panel);
        centro(480, 350, 16, kAcento, seguido ? vt::str_printf(T("Siguiente en %d"), (int)std::ceil(std::max(0.0, faltan))) : std::string(T("Siguiente episodio")), true);
        centro(480, 378, 19, kTexto, g_gfx.ellipsize(siguiente, 520, 19 / 18.0f));
    }
    return sale ? Volver : otra ? (f.entrar ? Entrar : Reintentar) : sigue ? Siguiente : idiomas ? Idiomas : Sigue;
}

}  // namespace cv
