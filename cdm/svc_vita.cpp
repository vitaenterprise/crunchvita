#include <psp2/kernel/modulemgr.h>
#include <taihen.h>

#include <cstdio>

#include "../kernel/puente.h"
#include "svc.h"

namespace cdm {

namespace {
std::string g_dir;
int manda(const PuentePeticion& p) {
    int resultado = -1, estado = 0;
    const struct { const PuentePeticion* p; int* r; } orden = {&p, &resultado};
    const int m = sceKernelLoadStartModule((g_dir + "/orden.suprx").c_str(), sizeof orden, (void*)&orden, 0, nullptr, &estado);
    return m < 0 ? m : resultado;
}
}  // namespace

static bool pide(const std::string& dir, const PuentePeticion& p, std::string* error) {
    g_dir = dir;
    int r = manda(p);  // si el puente ya está cargado de otra vez, basta
    if (r < 0) {
        const int m = taiLoadStartKernelModule((dir + "/puente.skprx").c_str(), 0, nullptr, 0);
        r = manda(p);
        if (r < 0) {
            char b[80];
            snprintf(b, sizeof b, "puente de kernel: carga %08x, orden %08x", (unsigned)m, (unsigned)r);
            if (error) *error = b;
            return false;
        }
    }
    return true;
}

bool puente_activa(const std::string& dir, uintptr_t inicio, size_t tamano, std::string* error) {
    return pide(dir, {(uint32_t)inicio, (uint32_t)tamano, (uint32_t)(uintptr_t)&cdm_puerta}, error);
}
bool puente_carga(const std::string& dir, std::string* error) { return pide(dir, {0, 0, 0}, error); }

void puente_apaga() { manda(PuentePeticion{0, 0, 0}); }

}  // namespace cdm
