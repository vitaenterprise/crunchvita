// «Preparar la consola»: lo que hace falta para reproducir y no puede ir en el paquete. Si no falta nada, no llega a verse.
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include <algorithm>
#include <cmath>

#include "api/textos.h"
#include "api/modulo.h"
#include "app.h"
#include "core/util.h"

namespace cv {

namespace {

constexpr float COL = 316, X = COL + 28, W = 960 - X - 28;  // la columna de color y lo de la derecha
constexpr float FILA = 58, ABIERTA = 320, Y0 = 26, HUECO_F = 10;
const char* const TITULOS[] = {N_("Permiso para plugins"), N_("Plugin kubridge"), N_("Módulo de Widevine")};

std::string megas(double b) {
    std::string s = vt::str_printf("%.1f", b / 1e6);
    std::replace(s.begin(), s.end(), '.', *T(","));
    return s;
}

class Preparar : public Vista {
public:
    explicit Preparar(std::string carpeta) : dir_(std::move(carpeta)) { comprueba(false); }

    void mueve(Input& in) override {
        if (paso() != 2 || pc_ || baja_) return;
        if (in.pressed(vt::BTN_LEFT)) sel_ = 0;
        if (in.pressed(vt::BTN_RIGHT)) sel_ = 1;
        for (int i = 0; i < 2; i++) {
            const Rect r = opcion(i);
            if (in.tapIn(r.x, r.y, r.w, r.h)) return in.consumeTap(), sel_ = i, elige();
        }
    }

    void dibuja() override {
        if (!visto_) {  // lo normal: en un momento se sabe que está todo
            marca(425, 52, 110);
            centroTitular(480, 168, 32, c::texto, "CrunchVita");
            g_gfx.spinner(480, 290, 26, c::acento);
            return;
        }
        g_gfx.vgradient(0, 0, COL, 544, c::acento, rgba(168, 28, 78));
        g_gfx.clip({0, 0, COL, 544});
        ondas(230, rgba(255, 255, 255, 150));
        g_gfx.unclip();
        marca(30, 40, 72);
        titular(34, 136, 34, c::texto, T("Preparar"));
        titular(34, 174, 34, c::texto, T("la consola"));
        const char* const t[] = {T("Solo se hace una vez."), T("Sin esto se puede mirar el"), T("catálogo, pero no ver vídeos.")};
        for (int i = 0; i < 3; i++) letra(34, 230 + i * 24, 17, c::texto, t[i]);
        const int listos = r_.permiso + r_.kubridge + r_.modulo;
        titular(34, 424, 44, c::texto, vt::str_printf(T("%d de 3"), listos));

        const int p = paso();
        float y = Y0;
        for (int i = 0; i < 3; i++) {
            const bool ok = i == 0 ? r_.permiso : i == 1 ? r_.kubridge : r_.modulo;
            const Rect r{X, y, W, i == p ? ABIERTA : FILA};
            caja(r, 12, i == p ? c::panel : c::vidrio, i == p ? 18 : 0);
            if (ok) icono(I_HECHO, X + 18, y + 17, 24, c::acento);
            else g_gfx.ring(X + 30, y + 29, 10, 2.5f, i == p ? c::acento : c::suave);
            letra(X + 58, y + 18, 19, ok || i == p ? c::texto : c::suave, T(TITULOS[i]), true);
            if (ok || i != p) letra(X + W - 20 - ancho(ok ? T("Listo") : T("Después"), 16), y + 20, 16, c::suave, ok ? T("Listo") : T("Después"));
            if (i == p) detalle(p, y + FILA + 6);
            y += r.h + HUECO_F;
        }
        if (baja_) sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
    }

    std::vector<Accion> pie() override {
        if (!visto_ || mirando_) return {};
        if (baja_) return {{vt::BTN_CANCEL, T("Cancelar"), [this] { cancela_->store(true); }}};
        std::vector<Accion> a{{vt::BTN_START, T("Comprobar"), [this] { comprueba(true); }}};
        if (paso() == 2 && !pc_) a.push_back({vt::BTN_CONFIRM, T("Elegir"), [this] { elige(); }});
        if (pc_) a.push_back({vt::BTN_CANCEL, T("Volver"), [this] { pc_ = false; }});
        else a.push_back({vt::BTN_CANCEL, T("Más tarde"), [] { g_app->preparado(); }});
        return a;
    }

private:
    std::string dir_, error_;
    Requisitos r_;
    bool visto_ = false, mirando_ = false, pc_ = false, baja_ = false;
    int sel_ = 0;
    double desde_ = 0;
    std::shared_ptr<Descarga> d_;
    std::shared_ptr<std::atomic<bool>> cancela_;

    int paso() const { return !r_.permiso ? 0 : !r_.kubridge ? 1 : 2; }  // el primero que falta
    Rect opcion(int i) const {
        const float w = (W - 20 * 2 - 14) / 2;
        return {X + 20 + i * (w + 14), Y0 + 2 * (FILA + HUECO_F) + 158, w, 92};
    }

    void pasos(float y, const std::vector<std::string>& t, int primero = 1) const {
        for (size_t i = 0; i < t.size(); i++, y += 36) {
            titular(X + 24, y - 1, 18, c::acento, std::to_string(primero + i));
            corta(X + 58, y, W - 78, 17, c::texto, t[i]);
        }
    }

    void detalle(int p, float y) const {
        if (p == 0) {
            pasos(y, {T("Abre los ajustes de HENkaku"), T("Activa «Enable Unsafe Homebrew»"), T("Vuelve a abrir CrunchVita")});
            letra(X + 24, y + 130, 15, c::suave, T("Si ya estaba activado, reinicia la consola."));
            if (!r_.detalle.empty()) corta(X + 24, y + 222, W - 48, 13, c::suave, r_.detalle);
        } else if (p == 1) {
            pasos(y, {T("Baja kubridge.skprx de github.com/bythos14/kubridge"), T("Cópialo a ur0:tai/"), T("Abre ur0:tai/config.txt y, debajo de *KERNEL, añade:")});
            pasos(y + 160, {T("Reinicia la consola")}, 4);
            g_gfx.roundRect(X + 58, y + 106, W - 82, 40, 8, c::alto);
            letra(X + 74, y + 116, 17, c::texto, "ur0:tai/kubridge.skprx", true);
            letra(X + 24, y + 206, 15, c::suave, T("Es el mismo que usan muchos ports de Android."));
        } else if (baja_) {
            const double b = (double)(d_->antes + d_->ahora), n = (double)kModuloDescarga, t = g_gfx.time - desde_;
            const float f = (float)std::min(1.0, b / n);
            letra(X + 24, y + 20, 17, c::suave, f >= 1 ? T("Comprobando y guardando...") : T("Descargando de Google..."));
            titular(X + 24, y + 50, 40, c::texto, std::to_string((int)(f * 100)) + " %");
            g_gfx.roundRect(X + 24, y + 116, W - 48, 8, 4, c::carril);
            if (f > 0.02f) g_gfx.roundRect(X + 24, y + 116, (W - 48) * f, 8, 4, c::acento);
            letra(X + 24, y + 138, 16, c::texto, vt::str_printf(T("%s de %s MB"), megas(b).c_str(), megas(n).c_str()));
            if (t > 2 && b > 200e3 && f < 1) {
                const int s = std::max(1, (int)std::ceil((n - b) * t / b));
                const std::string q = s < 60 ? vt::str_printf(T("Quedan unos %d s"), s) : vt::str_printf(T("Quedan unos %d min"), (s + 59) / 60);
                letra(X + W - 24 - ancho(q, 16), y + 138, 16, c::suave, q);
            }
        } else if (pc_) {
            pasos(y, {T("En el PC, con Python 3, ejecuta tools/cdm.py de CrunchVita"), T("Copia libwidevinecdm.so, por FTP o USB, a esta carpeta:"), T("Pulsa START para comprobarlo")});
            g_gfx.roundRect(X + 58, y + 116, W - 82, 40, 8, c::alto);
            letra(X + 74, y + 126, 17, c::texto, dir_ + "/", true);
            letra(X + 24, y + 178, 15, c::suave, std::string("github.com/vitaenterprise/crunchvita  ·  Windows, Mac, Linux"));
        } else {
            const char* const t[] = {T("Es la pieza de Google que permite ver vídeo protegido."), T("CrunchVita no puede incluirla: se baja de los servidores"), T("de Google y se usa tal cual.")};
            for (int i = 0; i < 3; i++) letra(X + 24, y + i * 24, 16, c::suave, t[i]);
            const char *const a[] = {T("Descargar aquí"), T("Con un PC")}, *const b[] = {T("8 MB, menos de un minuto"), T("Con Python, y copiarlo")};
            for (int i = 0; i < 2; i++) {
                const Rect r = opcion(i);
                const bool aqui = i == sel_ && !g_dedo;
                caja(r, 10, aqui ? c::acento : c::vidrioFuerte, aqui ? 18 : 0);
                centro(r.x + r.w / 2, r.y + 20, 21, c::texto, a[i], true);
                centro(r.x + r.w / 2, r.y + 53, 15, c::texto, b[i]);
            }
            if (!error_.empty()) corta(X + 24, y + 192, W - 48, 15, c::mal, error_);
        }
    }

    void comprueba(bool avisa) {
        mirando_ = true, error_.clear();
        aparte<Requisitos>([d = dir_] { return compruebaRequisitos(d); }, [this, avisa](Requisitos& r) {
            r_ = r, mirando_ = false;
            if (r.todo()) return g_app->preparado();
            if (visto_ && avisa) aviso(std::string(T("Aún falta: ")) + T(TITULOS[paso()]));
            visto_ = true;
        });
    }

    void elige() {
        if (sel_ == 1) return void(pc_ = true);
        struct R { bool ok = false; std::string e; };
        baja_ = true, error_.clear(), desde_ = g_gfx.time;
        d_ = std::make_shared<Descarga>(), cancela_ = std::make_shared<std::atomic<bool>>(false);
        aparte<R>([d = dir_, p = d_, x = cancela_] {
            R r;
            r.ok = bajaModulo(d, *p, *x, &r.e);
            return r;
        }, [this](R& r) {
            baja_ = false;
            if (r.ok) aviso(T("Módulo descargado y comprobado")), comprueba(false);
            else error_ = r.e, VT_LOG("módulo: %s", r.e.c_str());
        });
    }
};

}  // namespace

std::unique_ptr<Vista> creaPreparar(const std::string& carpeta) { return std::make_unique<Preparar>(carpeta); }

}  // namespace cv
