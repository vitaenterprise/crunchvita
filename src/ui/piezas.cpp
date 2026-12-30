#include "piezas.h"

#include <vita2d.h>

#include <algorithm>
#include <cmath>

#include "api/textos.h"
#include "core/util.h"

namespace cv {

vt::ThumbCache g_minis;
bool g_dedo = false;
bool g_circuloAcepta = false;

namespace {
std::string s_aviso;
double s_avisoHasta = 0;
float escala(float px) { return px / 18.0f; }
int peso(bool f) { return f ? vt::W_MEDIUM : vt::W_REGULAR; }

const char* rotulo(uint32_t b) {
    switch (b) {
        case vt::BTN_L: return "L";
        case vt::BTN_R: return "R";
        case vt::BTN_START: return "START";
        default: return "";
    }
}
constexpr uint32_t LR = vt::BTN_L | vt::BTN_R;  // los dos juntos: cambiar de sección
float anchoBoton(uint32_t b) {
    if (b == LR) return anchoBoton(vt::BTN_L) + 4 + anchoBoton(vt::BTN_R);
    return *rotulo(b) ? ancho(rotulo(b), 14, true) + 16 : 24;
}

// Las formas de los botones se dibujan: así no hacen falta imágenes.
void boton(uint32_t b, float x, float y) {
    if (b == LR) return boton(vt::BTN_L, x, y), boton(vt::BTN_R, x + anchoBoton(vt::BTN_L) + 4, y);
    const uint32_t t = c::texto, borde = rgba(120, 118, 114);
    if (*rotulo(b)) {
        g_gfx.roundFrame(x, y + 1, anchoBoton(b), 22, 6, 1.5f, borde);
        letra(x + 8, y + 3, 14, t, rotulo(b), true);
        return;
    }
    const float cx = x + 12, cy = y + 12;
    g_gfx.ring(cx, cy, 12, 1.5f, borde);

    if (b == vt::BTN_CONFIRM) b = g_circuloAcepta ? vt::BTN_CIRCLE : vt::BTN_CROSS;
    else if (b == vt::BTN_CANCEL) b = g_circuloAcepta ? vt::BTN_CROSS : vt::BTN_CIRCLE;
    if (b == vt::BTN_CROSS) g_gfx.line(cx - 4, cy - 4, cx + 4, cy + 4, 2, t), g_gfx.line(cx - 4, cy + 4, cx + 4, cy - 4, 2, t);
    else if (b == vt::BTN_CIRCLE) g_gfx.ring(cx, cy, 5.5f, 2, t);
    else if (b == vt::BTN_SQUARE) g_gfx.roundFrame(cx - 5, cy - 5, 10, 10, 1, 2, t);
    else if (b == vt::BTN_TRIANGLE) {
        g_gfx.line(cx, cy - 6, cx - 6, cy + 4, 2, t), g_gfx.line(cx, cy - 6, cx + 6, cy + 4, 2, t);
        g_gfx.line(cx - 6, cy + 4, cx + 6, cy + 4, 2, t);
    }
}

// Reparte los rótulos: a la derecha, en el mismo orden.
template <class F>
void sitios(const std::vector<Accion>& a, F f) {
    float w = 0;
    for (const Accion& x : a) w += anchoBoton(x.boton) + 8 + ancho(x.texto, 16) + 24;
    float x = 960 - 8 - w;
    for (const Accion& y : a) {
        const float q = anchoBoton(y.boton) + 8 + ancho(y.texto, 16) + 24;
        f(y, x + 12, q);
        x += q;
    }
}

vita2d_texture* png(const char* ruta) {
    vita2d_texture* q = vita2d_load_PNG_file(ruta);
    if (q) vita2d_texture_set_filters(q, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    else VT_LOG("interfaz: falta %s", ruta);
    return q;
}

// Contorno de un rectángulo redondeado; con boca, tres mordiscos en la esquina (ex, ey).
struct Contorno {
    static constexpr int N = 10, MAXIMO = 4 * (N + 1) + 24;
    float x[MAXIMO], y[MAXIMO];
    int n = 0;

    Contorno(const Rect& r, float radio, float boca, float ex, float ey) {
        static float co[4 * (N + 1)], se[4 * (N + 1)];
        static bool hecho = false;
        if (!hecho) {
            for (int i = 0; i < 4 * (N + 1); i++) {
                const float a = (i / (N + 1) + (float)(i % (N + 1)) / N) * 1.5707963f;
                co[i] = std::cos(a), se[i] = std::sin(a);
            }
            hecho = true;
        }
        radio = std::min(radio, std::min(r.w, r.h) / 2);
        for (int q = 0; q < (boca > 1 ? 3 : 4); q++)  // abajo a la derecha, abajo a la izquierda, arriba a la izquierda, arriba a la derecha
            for (int i = 0; i <= N; i++) {
                const int k = q * (N + 1) + i;
                pon((q == 0 || q == 3 ? r.x + r.w - radio : r.x + radio) + radio * co[k], (q < 2 ? r.y + r.h - radio : r.y + radio) + radio * se[k]);
            }
        if (boca <= 1) return;
        const float m = boca * 0.62f, lejos = boca * 1.1f;
        const float arriba = std::asin(std::min(1.0f, (r.y - ey) / m)), lado = std::asin(std::min(1.0f, (ex - r.x - r.w) / m));
        arco(ex - lejos, ey, m, 3.1415927f - arriba, 1.1205f, 9);
        arco(ex, ey, boca, 2.5499f, 2.1625f, 4);
        arco(ex, ey + lejos, m, 3.5919f, 1.5707963f + lado, 9);
    }
    void pon(float a, float b) { if (n < MAXIMO) x[n] = a, y[n++] = b; }
    void arco(float cx, float cy, float r, float de, float a, int pasos) {
        for (int i = 0; i <= pasos; i++) {
            const float t = de + (a - de) * i / pasos;
            pon(cx + r * std::cos(t), cy + r * std::sin(t));
        }
    }
};
}  // namespace

void letra(float x, float y, float px, uint32_t c, const std::string& s, bool f) { g_gfx.text(x, y, c, escala(px), s, peso(f)); }
void corta(float x, float y, float w, float px, uint32_t c, const std::string& s, bool f) {
    letra(x, y, px, c, g_gfx.ellipsize(s, w, escala(px), peso(f)), f);
}
void centro(float cx, float y, float px, uint32_t c, const std::string& s, bool f) { g_gfx.textCentered(cx, y, c, escala(px), s, peso(f)); }
float ancho(const std::string& s, float px, bool f) { return (float)g_gfx.width(s, escala(px), peso(f)); }
void centroParrafo(float cx, float y, float w, float px, uint32_t c, const std::string& s, int n) {
    for (const std::string& l : g_gfx.wrap(s, w, escala(px), n)) centro(cx, y, px, c, l), y += px * 1.4f;
}
void titular(float x, float y, float px, uint32_t c, const std::string& s) { g_gfx.text(x, y, c, escala(px), s, vt::W_BOLD); }
void centroTitular(float cx, float y, float px, uint32_t c, const std::string& s) { g_gfx.textCentered(cx, y, c, escala(px), s, vt::W_BOLD); }
float anchoTitular(const std::string& s, float px) { return (float)g_gfx.width(s, escala(px), vt::W_BOLD); }

void caja(const Rect& r, float radio, uint32_t color, float boca) {
    if (boca <= 1) return g_gfx.roundRect(r.x, r.y, r.w, r.h, radio, color);
    const Contorno k(r, radio, boca, r.x + r.w, r.y);
    auto* v = (vita2d_color_vertex*)vita2d_pool_memalign(k.n * 3 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    for (int i = 0; i < k.n; i++) {
        const int j = (i + 1) % k.n;
        v[i * 3] = {r.x + r.w * 0.4f, r.y + r.h * 0.6f, 0.5f, color}, v[i * 3 + 1] = {k.x[i], k.y[i], 0.5f, color}, v[i * 3 + 2] = {k.x[j], k.y[j], 0.5f, color};
    }
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, v, k.n * 3);
}

void icono(Icono i, float x, float y, float lado, uint32_t color) {
    static vita2d_texture* t = png("app0:assets/iconos.png");
    if (t && i >= 0) vita2d_draw_texture_tint_part_scale(t, x, y, i * 48.0f, 0, 48, 48, lado / 48, lado / 48, color);
}
float anchoPulsador(const std::string& s, Icono i, float px) { return ancho(s, px, true) + 48 + (i >= 0 ? px + 10 : 0); }
void pulsador(const Rect& r, const std::string& s, bool elegido, Icono i, float px) {
    caja(r, 9, elegido ? c::acento : c::vidrioFuerte, elegido ? 14 : 0);
    const float w = ancho(s, px, true) + (i >= 0 ? px + 10 : 0), x = r.x + (r.w - w) / 2;
    icono(i, x - 2, r.y + (r.h - px - 4) / 2, px + 4, c::texto);
    letra(x + (i >= 0 ? px + 10 : 0), r.y + (r.h - px * 1.17f) / 2, px, c::texto, s, true);
}
void ondas(float y, uint32_t color, float w) {
    static vita2d_texture* t = png("app0:assets/ondas.png");
    const float e = w / 960 * 1.14f;
    if (t) vita2d_draw_texture_tint_scale(t, -w * 0.07f + w * 0.06f * std::sin((float)std::fmod(g_gfx.time * 0.16, 6.2831853)), y, e, 1, color);
}
void foco(const Rect& r, float radio) { g_gfx.roundFrame(r.x - 5, r.y - 5, r.w + 10, r.h + 10, radio + 4, 3, c::acento); }

void marca(float x, float y, float lado) {
    static vita2d_texture* t = png("app0:assets/marca.png");
    g_gfx.image(t, x, y, lado, lado);
}

namespace {
std::string s_pide, s_quiere, s_ahora, s_antes;
double s_desde = 0, s_cambio = 0;

// La misma imagen que usan las tarjetas anchas: casi siempre está ya en memoria.
vita2d_texture* luz(const std::string& o) { return o.empty() ? nullptr : g_minis.get(imagen(o, 320, 180)); }
void tinte(const std::string& o, float alfa) {
    vita2d_texture* t = alfa > 0 ? luz(o) : nullptr;
    if (t) vita2d_draw_texture_tint_scale(t, 0, 0, 960.0f / vita2d_texture_get_width(t), 544.0f / vita2d_texture_get_height(t), rgba(255, 255, 255, (uint8_t)(alfa * 255)));
}
}  // namespace

void ambiente(const std::string& o) { s_pide = o; }

void dibujaFondo() {
    const double t = g_gfx.time;
    if (s_pide != s_quiere) s_quiere = s_pide, s_desde = t;
    s_pide.clear();
    // Un momento quieto antes de pedirla: al recorrer una fila deprisa no hace falta una por carátula.
    if (s_quiere != s_ahora && t - s_desde > 0.25 && (s_quiere.empty() || luz(s_quiere))) s_antes = s_ahora, s_ahora = s_quiere, s_cambio = t;
    const float f = (float)std::min(1.0, (t - s_cambio) / 0.6);
    const uint32_t n = c::fondo;
    g_gfx.vgradient(0, 0, 960, 544, n, rgba(44, 17, 28));
    tinte(s_antes, 1 - f), tinte(s_ahora, f);
    const float con = s_ahora.empty() ? 1 - f : s_antes.empty() ? f : 1;  // cuánta imagen hay detrás
    if (con > 0) {
        g_gfx.hgradient(0, 0, 580, 544, tenue(n, 0.90f * con), tenue(n, 0.74f * con));
        g_gfx.hgradient(580, 0, 380, 544, tenue(n, 0.74f * con), tenue(n, 0.86f * con));
        g_gfx.vgradient(0, 240, 960, 304, tenue(n, 0), tenue(n, 0.95f * con));
    }
    ondas(200, rgba(255, 170 + (int)(85 * con), 195 + (int)(60 * con), 95));
}

void aviso(const std::string& s, float segundos) { s_aviso = s, s_avisoHasta = g_gfx.time + segundos; }
void dibujaAviso(float y) {
    if (g_gfx.time > s_avisoHasta || s_aviso.empty()) return;
    const std::string t = g_gfx.ellipsize(s_aviso, 820, escala(18));
    const float w = ancho(t, 18) + 48;
    g_gfx.roundRect(480 - w / 2, y, w, 48, 12, c::alto);
    centro(480, y + 13, 18, c::texto, t);
}
void vacio(const std::string& t, const std::string& d) {
    centroTitular(480, 214, 28, c::texto, t);
    centroParrafo(480, 266, 720, 18, c::suave, d, 4);
}

void dibujaPie(const std::vector<Accion>& a) {
    sitios(a, [](const Accion& y, float x, float) {
        boton(y.boton, x, PIE + 6);
        letra(x + anchoBoton(y.boton) + 8, PIE + 8, 16, c::suave, y.texto);
    });
}

bool ejecutaPie(const std::vector<Accion>& a, Input& in) {
    std::function<void()> f;  // copia: la acción puede destruir la pantalla que creó la lista
    for (const Accion& x : a)
        if (!f && (x.repite ? in.repeat(x.boton) : in.pressed(x.boton))) f = x.hacer;
    if (!f && in.tapped && in.tapY >= PIE - 8)
        sitios(a, [&](const Accion& y, float x, float w) {
            if (in.tapX >= x - 12 && in.tapX < x - 12 + w) f = y.hacer;
        });
    if (!f) return false;
    f();
    return true;
}

void Rollo::paso(float maximo, bool tocando) {
    maximo = std::max(0.0f, maximo);
    if (sigue_) {
        destino_ = std::max(0.0f, std::min(maximo, destino_));
        pos_ += (destino_ - pos_) * 0.24f;
        if (std::fabs(destino_ - pos_) < 0.5f) pos_ = destino_;
    } else {
        if (!tocando) pos_ += vel_, vel_ *= 0.94f;
        if (std::fabs(vel_) < 0.2f) vel_ = 0;
        pos_ = std::max(0.0f, std::min(maximo, pos_));
    }
}

void imagenEn(const std::string& origen, const Rect& r, int pw, int ph, float boca, float alfa) {
    constexpr float M = 4;
    vita2d_texture* t = g_minis.get(imagen(origen, pw, ph));
    if (boca > 1) caja({r.x - M, r.y - M, r.w + 2 * M, r.h + 2 * M}, 10, tenue(c::acento, alfa), boca);
    if (t) recorta(t, r, 6, alfa, boca, boca > 1 ? M : 0);
    else if (boca <= 1) g_gfx.roundRect(r.x, r.y, r.w, r.h, 6, tenue(c::vidrio, alfa));
}

void barraAvance(const Obra& o, const Rect& r) {
    if (!o.episodio || o.avance() <= 0) return;
    g_gfx.rect(r.x + 10, r.y + r.h - 12, r.w - 20, 4, rgba(0, 0, 0, 170));
    g_gfx.rect(r.x + 10, r.y + r.h - 12, (r.w - 20) * (float)std::min(1.0, o.avance()), 4, c::acento);
}

void fotoPerfil(const std::string& foto, const std::string& n, float x, float y, float d, uint32_t color, float alfa) {
    if (vita2d_texture* t = g_minis.get(foto)) return recorta(t, {x, y, d, d}, d / 2, alfa);
    g_gfx.circle(x + d / 2, y + d / 2, d / 2, tenue(color, alfa));
    std::string l = n.substr(0, n.empty() ? 0 : vt::utf8_next(n, 0));
    if (l.size() == 1) l[0] = (char)toupper((unsigned char)l[0]);
    centro(x + d / 2, y + d / 2 - d * 0.26f, d * 0.44f, tenue(c::oscuro, alfa), l, true);
}

void recorta(vita2d_texture* t, const Rect& r, float radio, float alfa, float boca, float marco) {
    const Contorno k(r, radio, boca, r.x + r.w + marco, r.y - marco);
    auto* v = (vita2d_texture_vertex*)vita2d_pool_memalign(k.n * 3 * sizeof(vita2d_texture_vertex), sizeof(vita2d_texture_vertex));
    if (!v) return;
    const float tw = (float)vita2d_texture_get_width(t), th = (float)vita2d_texture_get_height(t), e = std::max(r.w / tw, r.h / th);
    const float du = r.w / e / tw, dv = r.h / e / th;
    auto punto = [&](float x, float y) {
        return vita2d_texture_vertex{x, y, 0.5f, 0.5f + ((x - r.x) / r.w - 0.5f) * du, 0.5f + ((y - r.y) / r.h - 0.5f) * dv};
    };
    const vita2d_texture_vertex medio = punto(r.x + r.w * 0.4f, r.y + r.h * 0.6f);
    for (int i = 0; i < k.n; i++) {
        const int j = (i + 1) % k.n;
        v[i * 3] = medio, v[i * 3 + 1] = punto(k.x[i], k.y[i]), v[i * 3 + 2] = punto(k.x[j], k.y[j]);
    }
    vita2d_draw_array_textured(t, SCE_GXM_PRIMITIVE_TRIANGLES, v, k.n * 3, tenue(0xFFFFFFFFu, alfa));
}

void tarjeta(const Obra& o, float x, float y, bool ancha, bool elegida) {
    const Rect r{x, y, ancha ? ANCHA_W : ALTA_W, ancha ? ANCHA_H : ALTA_H};
    if (ancha) imagenEn(o.ancha, r, 320, 180, elegida ? 24 : 0);
    else imagenEn(o.alta, r, 180, 270, elegida ? 24 : 0);
    barraAvance(o, r);
    corta(x, y + r.h + 8, r.w, 15, c::texto, o.episodio ? o.tituloSerie : o.titulo, true);
    const std::string d = o.episodio ? o.detalle + (o.detalle.empty() ? "" : "  ·  ") + o.titulo : vt::replace_all(o.detalle, "temporadas", "temp.");
    corta(x, y + r.h + 27, r.w, 13, c::suave, d);
}

namespace { constexpr float PASO = 172, IZQ = 40; }

Rect Estante::sitio(int i, float y, bool an, float g) const {
    const float w0 = an ? 162 : mezcla(102, 88, g), h0 = an ? 91 : mezcla(153, 132, g), d = i - x_.v() / PASO;
    const float grande = g * std::max(0.0f, 1 - std::fabs(d));
    return {IZQ + d * (w0 + 10) + (d > 0 ? g * std::min(1.0f, d) * (364 - w0) : 0), y, mezcla(w0, 356, grande), mezcla(h0, 200, grande)};
}

bool Estante::mueve(Input& in, const std::vector<Obra>& v, float y, float g, bool foco, bool arrastra) {
    const bool an = sonAnchas(v);
    const int n = (int)v.size();
    bool tocada = false;
    if (in.tapped)
        for (int i = 0; i < n && !tocada; i++) {
            const Rect r = sitio(i, y, an, g);
            if (r.contains(in.tapX, in.tapY)) sel = i, tocada = true, in.consumeTap(), x_.a(sel * PASO);
        }
    const float antesX = x_.v();
    if (arrastra) x_.arrastra(-in.dx);
    const int antes = sel;
    if (foco) {
        if (in.repeat(vt::BTN_LEFT)) sel--;
        if (in.repeat(vt::BTN_RIGHT)) sel++;
        sel = std::max(0, std::min(sel, n - 1));
        if (sel != antes) x_.a(sel * PASO);
    }
    x_.paso((n - 1) * PASO, in.touching);
    // Con el dedo, la elegida es la que va quedando a la izquierda; al parar, encaja.
    if (sel == antes && !tocada && (arrastra || antesX != x_.v()) && g_dedo) sel = std::max(0, std::min(n - 1, (int)std::lround(x_.v() / PASO)));
    if (!in.touching && x_.quieto()) x_.a(sel * PASO);
    return tocada;
}

void Estante::dibuja(const std::vector<Obra>& v, float y, float g, bool foco) {
    const bool an = sonAnchas(v);
    int mayor = -1;
    float cuanto = 0;
    auto pinta = [&](int i) {
        const Rect r = sitio(i, y, an, g);
        if (r.x > 960 || r.x + r.w < 0) return;
        const float grande = g * std::max(0.0f, 1 - std::fabs(i - x_.v() / PASO));
        const float boca = foco && i == sel && !g_dedo && grande > 0.7f ? (grande - 0.7f) / 0.3f * 36 : 0;
        if (!an) imagenEn(v[i].alta, r, 180, 270, boca);
        else imagenEn(v[i].ancha, r, 320, 180, boca);
        if (grande > 0.05f) {  // a lo grande, la imagen ancha y con más detalle
            if (!an && g_minis.get(imagen(v[i].ancha, 320, 180))) recorta(g_minis.get(imagen(v[i].ancha, 320, 180)), r, 6, grande, boca, boca > 1 ? 4 : 0);
            if (i == sel && grande > 0.95f)
                if (vita2d_texture* t = g_minis.get(imagen(v[i].ancha, 480, 270))) recorta(t, r, 6, 1, boca, boca > 1 ? 4 : 0);
        }
        barraAvance(v[i], r);
        if (an && g < 1) corta(r.x, y + 97, r.w, 14, tenue(c::suave, 1 - g), v[i].tituloSerie, true);
        if (grande > cuanto) mayor = i, cuanto = grande;
    };
    for (int i = 0; i < (int)v.size(); i++) if (i != sel) pinta(i);
    if (sel < (int)v.size()) pinta(sel);
    if (mayor < 0 || cuanto < 0.5f) return;
    const Obra& o = v[mayor];
    const float a = (cuanto - 0.5f) * 2, x = 414, y0 = y + (an ? 102 : 141);
    const std::string t = o.episodio ? o.tituloSerie : o.titulo;
    titular(x, y0, 25, tenue(c::texto, a), g_gfx.ellipsize(t, 512, escala(25), vt::W_BOLD));
    corta(x, y0 + 36, 512, 15, tenue(c::suave, a), o.episodio ? o.detalle + "  ·  " + o.titulo : o.detalle);
    if (an && o.dura > 0 && !o.completo) {
        const int faltan = std::max(1, (o.dura - o.visto) / 60);
        letra(x, y0 + 61, 15, tenue(c::texto, a), o.visto > 0 ? (faltan == 1 ? std::string(T("Queda 1 minuto")) : vt::str_printf(T("Quedan %d minutos"), faltan)) : vt::str_printf(T("%d minutos"), faltan), true);
    }
}

void Rejilla::medidas(const std::vector<Obra>& v, const Rect& r, int& col, float& w, float& h, float& x0) const {
    const bool an = sonAnchas(v);
    w = (an ? ANCHA_W : ALTA_W) + HUECO, h = (an ? ANCHA_H : ALTA_H) + ROTULO + 14;
    col = std::max(1, (int)((r.w + HUECO) / w));
    x0 = r.x + (r.w - (col * w - HUECO)) / 2;
}

int Rejilla::mueve(Input& in, const std::vector<Obra>& v, const Rect& r, bool foco, bool* sale) {
    int col;
    float w, h, x0;
    medidas(v, r, col, w, h, x0);
    const int n = (int)v.size(), filas = (n + col - 1) / col;
    int tocada = -1;
    if (in.tapped && r.contains(in.tapX, in.tapY)) {
        const int i = (int)std::floor((in.tapX - x0) / w), f = (int)std::floor((in.tapY - r.y - 10 + y_.v()) / h);
        if (i >= 0 && i < col && f >= 0 && f * col + i < n) sel = tocada = f * col + i;
    }
    if (in.dragging && in.touchStartedIn(r.x, r.y, r.w, r.h)) y_.arrastra(-in.dy);
    if (foco && n) {
        const int antes = sel;
        if (in.repeat(vt::BTN_LEFT) && sel % col) sel--;
        if (in.repeat(vt::BTN_RIGHT) && sel % col < col - 1 && sel + 1 < n) sel++;
        if (in.repeat(vt::BTN_DOWN) && sel / col < filas - 1) sel = std::min(n - 1, sel + col);
        if (in.repeat(vt::BTN_UP)) {
            if (sel >= col) sel -= col;
            else if (sale) *sale = true;
        }
        if (sel != antes) y_.a((sel / col) * h - (r.h - h) / 2);
    }
    y_.paso(filas * h + 10 - r.h, in.touching);
    return tocada;
}

void Rejilla::dibuja(const std::vector<Obra>& v, const Rect& r, bool foco) {
    int col;
    float w, h, x0;
    medidas(v, r, col, w, h, x0);
    const bool an = sonAnchas(v);
    g_gfx.clip(r);
    for (int i = 0; i < (int)v.size(); i++) {
        const float y = r.y + 10 + (i / col) * h - y_.v();
        if (y > r.y + r.h || y + h < r.y) continue;
        tarjeta(v[i], x0 + (i % col) * w, y, an, foco && i == sel && !g_dedo);
    }
    g_gfx.unclip();
}

void Lista::acepta() {
    if (sel < 0 || sel >= (int)filas.size() || !filas[sel].hacer) return;
    auto f = filas[sel].hacer;  // copia: puede cambiar las filas
    f();
}

void Lista::mueve(Input& in, const Rect& r) {
    const int n = (int)filas.size(), antes = sel;
    if (in.repeat(vt::BTN_UP)) sel--;
    if (in.repeat(vt::BTN_DOWN)) sel++;
    sel = std::max(0, std::min(sel, n - 1));
    if (sel != antes) y_.a(sel * H - (r.h - H) / 2);
    if (in.dragging && in.touchStartedIn(r.x, r.y, r.w, r.h)) y_.arrastra(-in.dy);
    y_.paso(n * H - r.h, in.touching);
    if (in.tapped && r.contains(in.tapX, in.tapY)) {
        const int i = (int)((in.tapY - r.y + y_.v()) / H);
        if (i >= 0 && i < n) sel = i, in.consumeTap(), acepta();
    }
}

void Lista::dibuja(const Rect& r, bool con) {
    g_gfx.clip(r);
    for (int i = 0; i < (int)filas.size(); i++) {
        const float y = r.y + i * H - y_.v();
        if (y > r.y + r.h || y + H < r.y) continue;
        const Opcion& f = filas[i];
        if (con && i == sel && !g_dedo) g_gfx.roundRect(r.x, y + 2, r.w, H - 4, 8, c::vidrioFuerte), g_gfx.rect(r.x, y + 14, 4, H - 28, c::acento);
        const float w = f.valor.empty() ? 0 : ancho(f.valor, 17);
        corta(r.x + 18, y + 18, r.w - 48 - w, 18, c::texto, f.texto, f.marcada);
        if (f.marcada) icono(I_HECHO, r.x + r.w - 42, y + 17, 24, c::acento);
        if (w) letra(r.x + r.w - 18 - w, y + 19, 17, con && i == sel && !g_dedo ? c::texto : c::suave, f.valor);
    }
    g_gfx.unclip();
}

}  // namespace cv
