// Ficha de una serie: de qué va, por dónde vas, temporadas y episodios.
#include <algorithm>
#include <cmath>

#include "api/textos.h"
#include "app.h"
#include "core/util.h"

namespace cv {

namespace {

class FichaV : public Vista {
public:
    explicit FichaV(const Obra& o) {
        if (o.episodio) f_.serie.id = o.serie, f_.serie.titulo = o.tituloSerie;
        else f_.serie = o;
        pide();
    }
    ~FichaV() override { g_app->olvidaAdelanto(); }

    // Dos zonas: a la izquierda los botones; a la derecha los episodios, con el elegido más grande.
    void mueve(Input& in) override {
        const int n = (int)eps_.size(), antes = sel_;
        const bool arriba = in.repeat(vt::BTN_UP), abajo = in.repeat(vt::BTN_DOWN), der = in.repeat(vt::BTN_RIGHT);
        if (sel_ < 0) {
            const int b = bot_, m = (int)botones().size();
            if (in.repeat(vt::BTN_LEFT)) bot_ = std::max(0, bot_ - 1);
            if (n && (abajo || (der && bot_ == m - 1))) sel_ = cual_;
            else if (der) bot_ = std::min(m - 1, bot_ + 1);
            if (b != bot_) quieto_ = g_gfx.time;
        } else {
            if (abajo) sel_ = std::min(sel_ + 1, n - 1);
            if (in.repeat(vt::BTN_L)) sel_ = std::max(sel_ - 10, 0);
            if (in.repeat(vt::BTN_R)) sel_ = std::min(sel_ + 10, n - 1);
            if (in.repeat(vt::BTN_LEFT) || (arriba && sel_ == 0)) sel_ = -1;
            else if (arriba) sel_--;
        }
        if (sel_ != antes) {
            quieto_ = g_gfx.time;
            if (sel_ >= 0) cual_ = sel_, y_.a(sel_ * FILA);
        }
        const bool tira = in.dragging && in.startX > LX - 20;
        if (tira) y_.arrastra(-in.dy);
        y_.paso((n - 1) * FILA, in.touching);
        if (n && !in.touching && y_.quieto()) y_.a(cual_ * FILA);
        else if (n && g_dedo && !y_.quieto() && (tira || !in.touching) && sel_ == antes && in.dragging) cual_ = std::max(0, std::min(n - 1, (int)std::lround(y_.v() / FILA)));
        if (n && g_dedo && !in.touching && !in.tapped) cual_ = std::max(0, std::min(n - 1, (int)std::lround(y_.v() / FILA)));
        if (in.tapped && in.tapY < PIE - 8) {
            for (const Boton& b : botones())
                if (b.r.contains(in.tapX, in.tapY)) { sel_ = -1; auto f = b.hacer; if (f) f(); return; }
            if (f_.temporadas.size() > 1 && in.tapX > LX - 20 && in.tapY < 58) return temporadas();
            if (in.tapX > LX - 20 && in.tapY >= 58)
                for (int i = 0; i < n; i++) {
                    const float y = alto(i);
                    if (in.tapY >= y && in.tapY < y + FILA - 10) { cual_ = i, y_.a(i * FILA); return g_app->ve(Obra(eps_[i])); }
                }
        }
        // Quien se para en «Ver» seguramente va a verlo: abrir el episodio y pedir la licencia tarda unos 15 s.
        // En la lista de episodios no se hace: una licencia a medias no se puede cortar y retrasaría la del que se elija.
        if (lista_ && !refresca_ && sel_ < 0 && bot_ == 0 && !f_.sigue.id.empty() && !in.touching && g_gfx.time - quieto_ > 1.2) g_app->adelanta(f_.sigue);
    }

    void dibuja() override {
        const Obra& s = f_.serie;
        const uint32_t n = c::fondo;
        ambiente(s.ancha);
        if (vita2d_texture* t = s.ancha.empty() ? nullptr : g_minis.get(imagen(s.ancha, 640, 360))) {
            g_gfx.image(t, 0, 0, 960, 544);
            g_gfx.hgradient(0, 0, 420, 544, tenue(n, 0.94f), tenue(n, 0.74f));
            g_gfx.hgradient(420, 0, 160, 544, tenue(n, 0.74f), tenue(n, 0.92f));
            g_gfx.rect(580, 0, 380, 544, tenue(n, 0.92f));
            g_gfx.vgradient(0, 440, 960, 104, tenue(n, 0), tenue(n, 0.85f));
        }
        // Izquierda. El título baja de tamaño si no cabe en dos líneas.
        const float px = g_gfx.wrap(s.titulo, 390, 34 / 18.0f, 3, vt::W_BOLD).size() > 2 ? 25 : 34;
        float y = 36 + g_gfx.paragraph(40, 36, 390, c::texto, px / 18, s.titulo, 3, 0.94f, vt::W_BOLD);
        corta(40, y + 6, 380, 15, c::suave, s.detalle);
        y += 38;
        g_gfx.paragraph(40, y, 372, rgba(218, 215, 210), 15 / 18.0f, s.sinopsis, std::max(1, (int)((BOTONES - 16 - y) / (15 * 1.17f * 1.22f))), 1.22f);
        const auto bs = botones();
        for (int i = 0; i < (int)bs.size(); i++) pulsador(bs[i].r, bs[i].texto, g_dedo ? i == 0 : sel_ < 0 && i == bot_, bs[i].icono);

        // Derecha.
        if (!f_.temporadas.empty()) {
            const std::string e = eps_.empty() ? "" : eps_.size() == 1 ? T("1 episodio") : vt::str_printf(T("%d episodios"), (int)eps_.size());
            corta(LX, 24, 320, 16, c::texto, f_.temporadas[temp_].titulo, true);
            letra(926 - ancho(e, 14), 26, 14, c::suave, e);
        }
        if (!error_.empty()) {
            centroTitular(LX + 232, 190, 23, c::texto, error_.titulo);
            centroParrafo(LX + 232, 232, 420, 17, c::suave, error_.consejo, 4);
        }
        else if (pidiendo_) g_gfx.spinner(LX + 232, 240, 24, c::acento);
        g_gfx.clip({LX - 20, 54, 960 - LX + 20, PIE - 54});
        for (int i = 0; i < (int)eps_.size(); i++) {
            const float y = alto(i);
            if (y > PIE || y + 140 < 54) continue;
            const Obra& e = eps_[i];
            const float g = std::max(0.0f, 1 - std::fabs(i - y_.v() / FILA));
            const Rect m{mezcla(LX + 88, LX, g), y, mezcla(132, 220, g), mezcla(74, 124, g)};
            imagenEn(e.ancha, m, 320, 180, i == sel_ && !g_dedo && g > 0.7f ? (g - 0.7f) / 0.3f * 25 : 0, mezcla(0.72f, 1, g));
            barraAvance(e, m);
            const std::string num = e.numero.empty() ? "" : e.numero + ". ", dur = e.completo ? T("Visto") : std::to_string(std::max(1, e.dura / 60)) + " min";
            if (g < 0.5f) {
                const float a = 1 - 2 * g;
                corta(TXT, y + 16, 226, 16, tenue(c::texto, a * 0.85f), num + e.titulo, true);
                letra(TXT, y + 40, 14, tenue(e.completo ? c::acento : c::suave, a), dur);
            } else {
                const float a = 2 * g - 1;
                letra(TXT, y, 13, tenue(e.completo ? c::acento : c::suave, a), (e.numero.empty() ? "" : T("EPISODIO ") + e.numero + "  ·  ") + (e.completo ? T("VISTO") : std::to_string(std::max(1, e.dura / 60)) + " MIN"));
                const float h = g_gfx.paragraph(TXT, y + 20, 230, tenue(c::texto, a), 18 / 18.0f, e.titulo, 2, 1.0f, vt::W_MEDIUM);
                g_gfx.paragraph(TXT, y + 26 + h, 230, tenue(c::suave, a), 14 / 18.0f, e.sinopsis, h > 30 ? 3 : 4, 1.1f);
            }
        }
        g_gfx.unclip();
    }

    std::vector<Accion> pie() override {
        std::vector<Accion> a;
        if (!error_.empty() && error_.reintentar) a.push_back({vt::BTN_START, T("Reintentar"), [this] { pide(); }});
        if (f_.temporadas.size() > 1) a.push_back({vt::BTN_SQUARE, T("Temporadas"), [this] { temporadas(); }});
        a.push_back({vt::BTN_CONFIRM, sel_ >= 0 ? T("Ver") : T("Elegir"), [this] {
                         if (sel_ >= 0 && sel_ < (int)eps_.size()) return g_app->ve(Obra(eps_[sel_]));
                         auto b = botones();
                         if (bot_ < (int)b.size() && b[bot_].hacer) b[bot_].hacer();
                     }});
        a.push_back({vt::BTN_CANCEL, T("Volver"), [] { g_app->cierraFicha(); }});
        return a;
    }

    void refresca() override { pide(); }
    void repite() override { if (vieja_ && (error_.empty() || error_.reintentar)) pide(); }

private:
    static constexpr float BOTONES = 346, FILA = 92, LX = 462, TXT = 700;
    struct Boton { std::string texto; Rect r; Icono icono; std::function<void()> hacer; };
    struct Eps { bool ok = false; std::string error; std::vector<Obra> v; };
    Ficha f_;
    std::vector<Obra> eps_;
    Fallo error_;
    bool vieja_ = false;  // lo último que se pidió falló
    int temp_ = 0, sel_ = -1, bot_ = 0, vez_ = 0, cual_ = 0;  // sel_: -1 en los botones; cual_: el episodio que se ve grande
    bool lista_ = false, pidiendo_ = false, refresca_ = false;
    double quieto_ = g_gfx.time;
    Rollo y_;

    // Dónde va cada episodio: el grande queda tercero, salvo al principio de la lista.
    float alto(int i) const {
        const float pos = y_.v() / FILA, d = i - pos;
        return 62 + i * FILA + (d > 0 ? 50 * std::min(1.0f, d) : 0) - std::max(0.0f, y_.v() - FILA);
    }
    // Siempre en el mismo orden; el primero es ver.
    std::vector<Boton> botones() {
        std::vector<Boton> b;
        float x = 40, y = BOTONES;
        auto pon = [&](const std::string& t, Icono i, std::function<void()> f) {
            const float w = anchoPulsador(t, i);
            if (x > 40 && x + w > 440) x = 40, y += 60;
            b.push_back({t, {x, y, w, 50}, i, std::move(f)}), x += w + 12;
        };
        const Obra& s = f_.sigue;
        if (!lista_ && !error_.empty()) {
            for (const Accion& a : g_app->remedio(error_, [this] { pide(); })) pon(a.texto, I_NADA, a.hacer);
            return b;
        }
        if (!lista_) pon(T("Cargando..."), I_NADA, nullptr);
        else if (!s.id.empty()) pon((s.visto > 0 && !s.completo ? std::string(T("Continuar ")) : T("Ver ")) + s.detalle, I_VER, [this] { g_app->ve(Obra(f_.sigue)); });
        else pon(T("Ver"), I_VER, [this] { if (!eps_.empty()) g_app->ve(Obra(eps_[0])); });
        if (lista_) pon(T("Mi lista"), f_.enLista ? I_HECHO : I_MAS, [this] { enLista(); });
        return b;
    }
    // Al llegar una lista, al episodio por el que va: en una serie larga puede ser el 900.
    void situa() {
        cual_ = std::max(0, std::min(cual_, (int)eps_.size() - 1));
        for (int i = 0; i < (int)eps_.size(); i++) if (eps_[i].id == f_.sigue.id) cual_ = i;
        y_.cero(), y_.arrastra(cual_ * FILA), y_.a(cual_ * FILA);
    }

    void pide() {
        error_.clear(), pidiendo_ = eps_.empty(), refresca_ = true;
        struct R { bool ok = false; std::string error; Ficha f; };
        Ficha f;
        f.serie = f_.serie;
        aparte<R>([f] { R r; r.f = f, r.ok = g_app->catalogo.ficha(f.serie.id, r.f, &r.error); return r; }, [this](R& r) {
            refresca_ = false;
            if (!r.ok) return fallo(r.error);
            const bool primera = !lista_;
            f_ = std::move(r.f), lista_ = true, quieto_ = g_gfx.time;
            if (primera)
                for (int i = 0; i < (int)f_.temporadas.size(); i++) if (f_.temporadas[i].id == f_.sigue.temporada) temp_ = i;
            temp_ = std::max(0, std::min(temp_, (int)f_.temporadas.size() - 1));
            episodios();
        });
    }
    // Con los episodios ya a la vista se quedan, y solo sale un aviso.
    void fallo(const std::string& e) {
        const Fallo f = g_app->falla("ficha", e);
        pidiendo_ = false, vieja_ = true;
        if (eps_.empty()) error_ = f;
        else aviso(f.titulo);
    }
    void episodios() {
        if (f_.temporadas.empty()) return fallo("la serie no tiene episodios en esta región");
        const std::string id = f_.temporadas[temp_].id;
        pidiendo_ = eps_.empty();
        aparte<Eps>([id] { Eps r; r.ok = g_app->catalogo.episodios(id, r.v, &r.error); return r; }, [this, v = ++vez_](Eps& r) {
            if (v != vez_) return;
            if (!r.ok) return fallo(r.error);
            pidiendo_ = vieja_ = false, error_.clear();
            const bool nueva = eps_.empty();
            eps_ = std::move(r.v), sel_ = std::min(sel_, (int)eps_.size() - 1);
            if (nueva) situa();
        });
    }
    void temporadas() {
        std::vector<Opcion> o;
        for (int i = 0; i < (int)f_.temporadas.size(); i++)
            o.push_back({f_.temporadas[i].titulo, "", [this, i, viva = std::weak_ptr<bool>(viva_)] {
                             if (viva.expired() || i == temp_) return;
                             temp_ = i, eps_.clear(), sel_ = -1, cual_ = 0;
                             episodios();
                         }, i == temp_});
        g_app->panel(T("Temporadas"), std::move(o), temp_);
    }
    void enLista() {
        const bool si = !f_.enLista;
        f_.enLista = si;  // se ve al momento; si falla, se deshace
        const std::string id = f_.serie.id;
        aparte<std::string>([id, si] { std::string e; return g_app->catalogo.ponEnLista(id, si, &e) ? std::string() : e.empty() ? std::string("error") : e; },
                            [this, si](std::string& e) {
                                if (!e.empty()) f_.enLista = !si, aviso(std::string(T("Mi lista no ha cambiado: ")) + g_app->falla("cambiar mi lista", e).titulo, 5);
                                else aviso(si ? T("Añadida a tu lista") : T("Quitada de tu lista")), g_app->refrescaListas();
                            });
    }
};

}  // namespace

std::unique_ptr<Vista> creaFicha(const Obra& o) { return std::make_unique<FichaV>(o); }

}  // namespace cv
