// Inicio, Buscar, Mi lista y Ajustes.
#include <algorithm>
#include <cmath>

#include "api/textos.h"
#include "app.h"
#include "core/util.h"

namespace cv {

namespace {

struct Resultado {
    bool ok = false;
    std::string error;
    std::vector<Obra> obras;
};

constexpr Rect ZONA{0, CABECERA, 960, PIE - CABECERA};

void abre(const Obra& o) {
    if (o.episodio && !o.completo) g_app->ve(o);  // uno ya visto lleva a la ficha, que sabe cuál toca
    else g_app->ficha(o);
}

class Inicio : public Vista {
public:
    Inicio() { pide(); }

    void mueve(Input& in) override {
        if (filas_.empty()) return;
        carga();
        if (in.touchBegan) eje_ = 0;
        if (in.dragging && !eje_) eje_ = std::fabs(in.tx - in.startX) > std::fabs(in.ty - in.startY) ? 1 : 2, tirada_ = -1;
        if (in.repeat(vt::BTN_DOWN)) salta(1);
        if (in.repeat(vt::BTN_UP)) salta(-1);
        if (in.dragging && eje_ == 2 && in.startY > CABECERA) y_.arrastra(-in.dy);
        for (int i = 0; i < (int)filas_.size(); i++) filas_[i].g += ((i == sel_) - filas_[i].g) * 0.22f;
        float y = ZONA.y + 1 - y_.v(), total = 1;
        int tocada = -1;
        for (int i = 0; i < (int)filas_.size(); i++) {
            Fila& f = filas_[i];
            const float h = alto(f);
            if (h > 0) {
                if (in.dragging && eje_ == 1 && tirada_ < 0 && in.startY >= std::max(y, CABECERA) && in.startY < y + h) tirada_ = i;
                // Fuera de la vista no se toca: así un toque en la cabecera no abre lo que hay detrás.
                if (y < 544 && y + h > CABECERA && in.tapY >= (in.tapped ? CABECERA : 0) && f.est.mueve(in, f.col.obras, y + TITULO, f.g, i == sel_, in.dragging && tirada_ == i)) tocada = i;
            }
            y += h, total += h;
        }
        y_.paso(std::max(total - ZONA.h, antesDe(sel_)), in.touching);
        if (tocada >= 0) sel_ = tocada, abre(filas_[tocada].col.obras[filas_[tocada].est.sel]);
    }

    void dibuja() override {
        if (filas_.empty()) {
            if (error_.empty()) g_gfx.spinner(480, 280, 26, c::acento);
            else vacio(error_.titulo, error_.consejo);
            return;
        }
        if (const Obra* o = elegida()) ambiente(o->ancha);
        g_gfx.clip(ZONA);
        float y = ZONA.y + 1 - y_.v();
        for (int i = 0; i < (int)filas_.size(); i++) {
            Fila& f = filas_[i];
            const float h = alto(f);
            if (h > 0 && y < PIE && y + h > ZONA.y) {
                corta(40, y, 880, 16, i == sel_ && !g_dedo ? c::texto : c::suave, f.col.titulo, true);
                if (f.col.obras.empty())
                    for (int k = 0; k < 8; k++) g_gfx.roundRect(40 + k * 112, y + TITULO, 102, 153, 6, c::vidrio);
                else f.est.dibuja(f.col.obras, y + TITULO, f.g, i == sel_);
            }
            y += h;
        }
        g_gfx.unclip();
    }

    std::vector<Accion> pie() override {
        if (filas_.empty()) {
            if (error_.empty()) return {};
            return g_app->remedio(error_, [this] { pide(); });
        }
        const Obra* o = elegida();
        if (!o) return {};
        const Obra q = *o;
        const Accion act{vt::BTN_START, T("Actualizar"), [this] { filas_.clear(), sel_ = 0, y_.cero(), pide(); }};
        if (!q.episodio || q.completo) return {act, {vt::BTN_CONFIRM, T("Abrir"), [q] { g_app->ficha(q); }}};
        return {act, {vt::BTN_SQUARE, T("Ficha"), [q] { g_app->ficha(q); }}, {vt::BTN_CONFIRM, T("Ver"), [q] { g_app->ve(q); }}};
    }

    void refresca() override {
        for (Fila& f : filas_)
            if (f.col.clase != Coleccion::Normal && f.col.estado == Coleccion::Lista_) pideFila(f);
    }
    void repite() override {
        if (filas_.empty() && !error_.empty() && error_.reintentar) pide();
        for (Fila& f : filas_) if (f.col.estado == Coleccion::Fallo) pideFila(f);
    }

private:
    struct Fila { Coleccion col; Estante est; float g = 0; };  // g: cuánto ha crecido por tener el foco
    static constexpr float TITULO = 28;
    std::vector<Fila> filas_;
    Fallo error_;
    int sel_ = 0, eje_ = 0, tirada_ = -1;
    Rollo y_;

    // Lo que llega vacío no ocupa sitio.
    static float alto(const Fila& f) {
        if (f.col.obras.empty() && (f.col.estado == Coleccion::Lista_ || f.col.estado == Coleccion::Fallo)) return 0;
        return TITULO + Estante::alto(sonAnchas(f.col.obras), f.g);
    }
    const Obra* elegida() const {
        if (sel_ >= (int)filas_.size()) return nullptr;
        const Fila& f = filas_[sel_];
        return f.est.sel < (int)f.col.obras.size() ? &f.col.obras[f.est.sel] : nullptr;
    }
    void salta(int d) {
        int i = sel_ + d;
        while (i >= 0 && i < (int)filas_.size() && alto(filas_[i]) == 0) i += d;
        if (i >= 0 && i < (int)filas_.size()) sel_ = i;
        centra();
    }
    // Lo que ocuparán las filas de encima cuando hayan encogido.
    float antesDe(int n) const {
        float y = 0;
        for (int i = 0; i < n && i < (int)filas_.size(); i++) if (alto(filas_[i]) > 0) y += TITULO + Estante::alto(sonAnchas(filas_[i].col.obras), 0);
        return y;
    }
    void centra() { y_.a(antesDe(sel_)); }
    void pide() {
        error_.clear();
        struct R { bool ok = false; std::string error; std::vector<Coleccion> c; };
        aparte<R>([] { R r; r.ok = g_app->catalogo.inicio(r.c, &r.error); return r; }, [this](R& r) {
            if (!r.ok) { error_ = g_app->falla("inicio", r.error); return; }
            for (Coleccion& k : r.c) filas_.push_back({std::move(k), {}, 0});
        });
    }
    void pideFila(Fila& f) {
        f.col.estado = Coleccion::Pidiendo;
        const std::string ruta = f.col.ruta;
        aparte<Resultado>([ruta] { Resultado r; r.ok = g_app->catalogo.carga(ruta, r.obras, &r.error); return r; }, [this, ruta](Resultado& r) {
            for (Fila& f : filas_) {
                if (f.col.ruta != ruta) continue;
                f.col.estado = r.ok ? Coleccion::Lista_ : Coleccion::Fallo;
                if (!r.ok) VT_LOG("inicio: %s no cargó: %s", ruta.substr(std::min(ruta.rfind('/'), ruta.size())).c_str(), r.error.c_str());  // sin el id de la cuenta
                if (r.ok) f.col.obras = std::move(r.obras), f.est.sel = std::max(0, std::min(f.est.sel, (int)f.col.obras.size() - 1));
                break;
            }
            if (sel_ < (int)filas_.size() && alto(filas_[sel_]) == 0) salta(1);
            if (!g_dedo) centra();
        });
    }
    // Solo lo que se ve y las dos filas siguientes.
    void carga() {
        float y = -y_.v();
        int extra = 0;
        for (Fila& f : filas_) {
            if (y > ZONA.h && extra++ >= 2) break;
            if (f.col.estado == Coleccion::Vacia) pideFila(f);
            y += alto(f);
        }
    }
};

class Buscar : public Vista {
public:
    explicit Buscar(const std::string& t) { pide(t); }

    void mueve(Input& in) override {
        if (in.tapIn(CAMPO.x, CAMPO.y, CAMPO.w, CAMPO.h)) return escribe();
        if (campo_) {
            if (in.repeat(vt::BTN_DOWN) && !obras_.empty()) campo_ = false, in.consume(vt::BTN_DOWN);
        }
        bool sale = false;
        const int t = rej_.mueve(in, obras_, zona(), !campo_, &sale);
        if (sale) campo_ = true;
        if (t >= 0) campo_ = false, abre(obras_[t]);
    }

    void dibuja() override {
        if (rej_.sel < (int)obras_.size()) ambiente(obras_[rej_.sel].ancha);
        g_gfx.roundRect(CAMPO.x, CAMPO.y, CAMPO.w, CAMPO.h, 9, c::vidrio);
        if (campo_ && !g_dedo) foco(CAMPO, 10);
        g_gfx.ring(CAMPO.x + 26, CAMPO.y + 22, 8, 2.5f, c::suave);
        g_gfx.line(CAMPO.x + 32, CAMPO.y + 28, CAMPO.x + 38, CAMPO.y + 34, 3, c::suave);
        corta(CAMPO.x + 54, CAMPO.y + 12, CAMPO.w - 70, 19, texto_.empty() ? c::suave : c::texto, texto_.empty() ? T("Busca una serie") : texto_);
        letra(24, 142, 16, c::suave, texto_.empty() ? T("Lo más visto") : T("Resultados"), true);
        if (pidiendo_) g_gfx.spinner(480, 320, 26, c::acento);
        else if (!error_.empty()) vacio(error_.titulo, error_.consejo);
        else if (obras_.empty()) vacio(T("Sin resultados"), T("Prueba con otro título, también en inglés o en japonés."));
        else rej_.dibuja(obras_, zona(), !campo_);
    }

    std::vector<Accion> pie() override {
        std::vector<Accion> a{{vt::BTN_TRIANGLE, T("Buscar"), [this] { escribe(); }}};
        if (!error_.empty()) {  // el campo sigue a mano con triángulo
            for (Accion& x : g_app->remedio(error_, [this] { pide(std::string(texto_)); })) a.push_back(std::move(x));
            return a;
        }
        if (campo_) a.push_back({vt::BTN_CONFIRM, T("Buscar"), [this] { escribe(); }});
        else if (rej_.sel < (int)obras_.size()) a.push_back({vt::BTN_CONFIRM, T("Abrir"), [this] { abre(Obra(obras_[rej_.sel])); }});
        return a;
    }
    void repite() override { if (!error_.empty() && error_.reintentar) pide(std::string(texto_)); }

private:
    static constexpr Rect CAMPO{24, CABECERA + 4, 912, 46};
    static Rect zona() { return {0, 162, 960, PIE - 162}; }
    std::string texto_;
    Fallo error_;
    std::vector<Obra> obras_;
    Rejilla rej_;
    bool campo_ = true, pidiendo_ = false;
    int vez_ = 0;

    void escribe() {
        g_app->teclado(texto_, [this, viva = std::weak_ptr<bool>(viva_)](const std::string& t) {
            if (!viva.expired()) pide(vt::trim(t));
        });
    }
    void pide(const std::string& t) {
        texto_ = t, error_.clear(), obras_.clear(), rej_.cero(), pidiendo_ = true;
        aparte<Resultado>([t] {
            Resultado r;
            r.ok = t.empty() ? g_app->catalogo.carga("/content/v2/discover/browse?n=24&sort_by=popularity&type=series", r.obras, &r.error)
                             : g_app->catalogo.busca(t, r.obras, &r.error);
            return r;
        }, [this, v = ++vez_, t](Resultado& r) {
            if (v != vez_) return;
            pidiendo_ = false, error_ = r.ok ? Fallo() : g_app->falla("buscar", r.error), obras_ = std::move(r.obras);
            campo_ = obras_.empty() || t.empty();
        });
    }
};

class MiLista : public Vista {
public:
    MiLista() { refresca(); }

    void mueve(Input& in) override {
        const int t = rej_.mueve(in, obras_, ZONA, true);
        if (t >= 0) g_app->ficha(Obra(obras_[t]));
    }
    void dibuja() override {
        if (rej_.sel < (int)obras_.size()) ambiente(obras_[rej_.sel].ancha);
        if (pidiendo_ && obras_.empty()) g_gfx.spinner(480, 280, 26, c::acento);
        else if (!error_.empty()) vacio(error_.titulo, error_.consejo);
        else if (obras_.empty()) vacio(T("Tu lista está vacía"), T("Añade series desde su ficha y las tendrás aquí."));
        else rej_.dibuja(obras_, ZONA, true);
    }
    std::vector<Accion> pie() override {
        if (!error_.empty()) return g_app->remedio(error_, [this] { refresca(); });
        if (rej_.sel >= (int)obras_.size()) return {};
        const Obra o = obras_[rej_.sel];
        std::vector<Accion> a{{vt::BTN_CONFIRM, T("Ficha"), [o] { g_app->ficha(o); }}};
        if (o.episodio) a.insert(a.begin(), {vt::BTN_SQUARE, T("Ver ") + o.detalle, [o] { g_app->ve(o); }});
        return a;
    }
    void repite() override { if (vieja_ && (error_.empty() || error_.reintentar)) refresca(); }
    void refresca() override {
        error_.clear(), pidiendo_ = true;
        aparte<Resultado>([] { Resultado r; r.ok = g_app->catalogo.lista(r.obras, &r.error); return r; }, [this](Resultado& r) {
            pidiendo_ = false;
            if (!r.ok) {
                const Fallo f = g_app->falla("mi lista", r.error);
                vieja_ = true;
                if (obras_.empty()) error_ = f;
                else aviso(f.titulo);  // lo que ya había se queda
                return;
            }
            vieja_ = false;
            obras_ = std::move(r.obras), rej_.sel = std::max(0, std::min(rej_.sel, (int)obras_.size() - 1));
        });
    }

private:
    std::vector<Obra> obras_;
    Fallo error_;
    bool pidiendo_ = false, vieja_ = false;  // vieja_: lo último que se pidió falló
    Rejilla rej_;
};

const std::vector<std::string> kAudios = {"ja-JP", "es-419", "es-ES", "en-US", "pt-BR", "fr-FR", "de-DE", "it-IT"};
const std::vector<std::string> kSubs = {"es-419", "es-ES", "en-US", "pt-BR", "fr-FR", "de-DE", "it-IT", ""};
const char* const kApp[][2] = {{"", N_("Automático")}, {"es", "Español"}, {"en", "English"}, {"pt", "Português"}};  // cada uno, en el suyo

class AjustesV : public Vista {
public:
    AjustesV() { rehace(0); }
    void mueve(Input& in) override { l_.mueve(in, R); }
    void dibuja() override {
        l_.dibuja(R, true);
        letra(R.x + 18, PIE - 34, 14, c::suave, std::string("CrunchVita " CV_VERSION "  ·  ") + T("app no oficial, sin relación con Crunchyroll"));
    }
    std::vector<Accion> pie() override { return {{vt::BTN_CONFIRM, T("Cambiar"), [this] { l_.acepta(); }}}; }

private:
    static constexpr Rect R{120, CABECERA + 8, 720, 372};
    Lista l_;

    void elige(const char* titulo, const std::vector<std::string>& v, std::string* donde) {
        std::vector<Opcion> f;
        int s = 0;
        for (const std::string& i : v) {
            if (*donde == i) s = (int)f.size();
            f.push_back({nombreIdioma(i), "", [this, donde, i] { *donde = i, cambia(); }, *donde == i});
        }
        g_app->panel(titulo, std::move(f), s);
    }
    void eligeApp() {
        std::vector<Opcion> f;
        int s = 0;
        for (auto& i : kApp) {
            const std::string c = i[0];
            if (g_app->ajustes.idioma == c) s = (int)f.size();
            f.push_back({T(i[1]), "", [this, c] { g_app->ajustes.idioma = c, g_app->cambiaIdioma(), cambia(); }, g_app->ajustes.idioma == c});
        }
        g_app->panel(T("Idioma"), std::move(f), s);
    }
    static std::string nombreApp() {
        for (auto& i : kApp) if (g_app->ajustes.idioma == i[0]) return T(i[1]);
        return "";
    }
    void cambia() { g_app->guardaAjustes(), rehace(l_.sel); }
    void rehace(int s) {
        Ajustes& a = g_app->ajustes;
        l_.pon({{T("Perfil"), a.nombrePerfil, [] { g_app->pidePerfiles(); }},
                {T("Preguntar el perfil al abrir"), a.pregunta ? T("Sí") : T("No"), [this, &a] { a.pregunta = !a.pregunta, cambia(); }},
                {T("Idioma"), nombreApp(), [this] { eligeApp(); }},
                {T("Audio"), nombreIdioma(a.audio), [this, &a] { elige(T("Audio"), kAudios, &a.audio); }},
                {T("Subtítulos"), nombreIdioma(a.subtitulos), [this, &a] { elige(T("Subtítulos"), kSubs, &a.subtitulos); }},
                {T("Seguir con el episodio siguiente"), a.seguido ? T("Sí") : T("No"), [this, &a] { a.seguido = !a.seguido, cambia(); }},
                {T("Saltar solos los openings y endings"), a.salta ? T("Sí") : T("No"), [this, &a] { a.salta = !a.salta, cambia(); }},
                {T("Preparar el vídeo desde la ficha"), a.adelanta ? T("Sí") : T("No"), [this, &a] { a.adelanta = !a.adelanta, cambia(); }},
                {T("Cerrar la sesión de esta consola"), "", [] {
                     g_app->confirma(T("¿Cerrar la sesión?"), T("Para volver a entrar harán falta un código nuevo y elegir perfil."), T("Cerrar sesión"), [] { g_app->sal(); });
                 }}}, s);
    }
};

}  // namespace

std::unique_ptr<Vista> creaInicio() { return std::make_unique<Inicio>(); }
std::unique_ptr<Vista> creaBuscar(const std::string& t) { return std::make_unique<Buscar>(t); }
std::unique_ptr<Vista> creaLista() { return std::make_unique<MiLista>(); }
std::unique_ptr<Vista> creaAjustes() { return std::make_unique<AjustesV>(); }

}  // namespace cv
