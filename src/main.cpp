// Entrada de CrunchVita: arranca red, gráficos y letras, y pasa el mando a cv::App.
#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/rng.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/power.h>
#include <psp2/sysmodule.h>
#include <psp2/touch.h>
#include <vita2d.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "../cdm/glibc.h"
#include "core/http.h"
#include "core/util.h"
#include "ui/app.h"

extern "C" {
int _newlib_heap_size_user = 96 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;

// mbedTLS pide números al azar por aquí; el kernel da 64 bytes como máximo por llamada.
struct _reent;
int _getentropy_r(struct _reent*, void* buf, size_t len) {
    uint8_t* p = static_cast<uint8_t*>(buf);
    while (len > 0) {
        size_t n = len > 64 ? 64 : len;
        if (sceKernelGetRandomNumber(p, n) < 0) {
            errno = EIO;
            return -1;
        }
        p += n;
        len -= n;
    }
    return 0;
}
}

#ifdef CV_PRUEBA
#include <mutex>
#include "vita/threads.h"
void CV_PRUEBA(const std::string& datos);
static std::mutex g_cerrojo;
static std::string g_pantalla = "Prueba en marcha...";
void pantalla(const std::string& t) {
    std::lock_guard<std::mutex> l(g_cerrojo);
    g_pantalla = t;
}
#endif

namespace {
const char* const kDatos = "ux0:data/crunchvita";

void red() {
    int r = sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    if (r < 0) VT_LOG("módulo de red: 0x%08X", (unsigned)r);
    constexpr int kMemoria = 4 * 1024 * 1024;
    SceNetInitParam p{malloc(kMemoria), kMemoria, 0};
    if ((r = sceNetInit(&p)) < 0) VT_LOG("sceNetInit: 0x%08X", (unsigned)r);
    if ((r = sceNetCtlInit()) < 0) VT_LOG("sceNetCtlInit: 0x%08X", (unsigned)r);
}

// vita2d vuelve al principio de su bloque de vértices en cada fotograma, pero deja hasta dos pendientes: la GPU puede estar
// leyendo lo que se reescribe y, si ha cambiado lo dibujado, se cae con toda la consola. Cada fotograma usa aquí su propia parte.
constexpr unsigned kFotogramas = 4, kVertices = 512 * 1024;
void empieza_fotograma() {
    static unsigned n = 0;
    vita2d_start_drawing();
    if (n) vita2d_pool_malloc(n * kVertices);
    n = (n + 1) % kFotogramas;
}

}  // namespace

int main() {
    vt::make_dirs(kDatos);
    vt::log_open(std::string(kDatos) + "/log.txt");
    VT_LOG("CrunchVita %s", CV_VERSION);
    SceAppUtilInitParam ini{};
    SceAppUtilBootParam arranque{};
    sceAppUtilInit(&ini, &arranque);
    red();
    scePowerSetArmClockFrequency(444);
    VT_LOG("batería %d %%, %d,%d grados, %s", scePowerGetBatteryLifePercent(), scePowerGetBatteryTemp() / 100, scePowerGetBatteryTemp() / 10 % 10,
           scePowerIsPowerOnline() ? "enchufada" : "sin enchufar");
    cdm::g_registro = [](const char* l) { VT_LOG("%s", l); };
    cdm::g_falta = [](const char* n) { VT_LOG("el CDM pide %s", n); };

#ifdef CV_PRUEBA
    vt::Thread prueba;
    prueba.start([] { CV_PRUEBA(kDatos); }, 1024 * 1024);
#else
    if (!vt::http_init("app0:assets/cacert.pem")) VT_LOG("no se pudo iniciar la red");
    // Pruebas: con este archivo al arrancar, fingir los fallos que diga.
    if (FILE* f = fopen((std::string(kDatos) + "/fallo.txt").c_str(), "rb")) fclose(f), vt::http_set_fault(std::string(kDatos) + "/fallo.txt");
#endif

    vita2d_init_advanced(kFotogramas * kVertices);
    vita2d_set_clear_color(cv::c::fondo);
    // Archivo va en el paquete; lo que le falta (japonés, símbolos) se lee de las letras de la consola.
    vt::g_fontPaths[0] = "app0:assets/letras/normal.ttf";
    vt::g_fontPaths[1] = "app0:assets/letras/media.ttf", vt::g_fontPaths[2] = "app0:assets/letras/titulo.ttf";
    if (!cv::g_gfx.init()) VT_LOG("no se pudo abrir la letra del sistema");
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

#ifndef CV_PRUEBA
    cv::g_gfx.preloadFonts();
    static cv::App app(kDatos);
    app.corre(empieza_fotograma);  // no vuelve
#else
    cv::Mando mando;
    while (true) {
        mando.lee();
        cv::g_gfx.time = vt::monotonic_seconds();
        empieza_fotograma();
        vita2d_clear_screen();
        cv::g_gfx.beginFrame();
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);  // que no se suspenda a mitad
        std::string t;
        { std::lock_guard<std::mutex> l(g_cerrojo); t = g_pantalla; }
        cv::letra(80, 80, 18, cv::c::suave, "START: salir");
        for (float y = 200; !t.empty(); y += 40) {
            const size_t n = t.find('\n');
            cv::letra(80, y, 24, cv::c::acento, t.substr(0, n));
            t = n == std::string::npos ? "" : t.substr(n + 1);
        }
        vita2d_end_drawing();
        vita2d_swap_buffers();
        if (mando.pulsa(SCE_CTRL_START)) break;
    }
    prueba.join();  // para no dejar un stream abierto
#endif
    sceKernelExitProcess(0);
    return 0;
}
