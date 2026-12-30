// Memoria del módulo en la Vita, con kubridge: una app no puede pedir por su cuenta código ejecutable de más de 16 MB ni
// elegir la dirección. El reparto sigue a so_util de Andy Nguyen (MIT, ver NOTICE). Probado en la consola.
#include <kubridge.h>
#include <psp2/kernel/sysmem.h>

#include <algorithm>
#include <cstring>

#include "zona.h"

namespace cdm {

namespace {
constexpr SceKernelMemBlockType kCodigo = (SceKernelMemBlockType)0x0C20D050;  // USER_RX, no está en las cabeceras
constexpr uintptr_t kBase = 0x98000000;  // la que usan los ports de Android

int bloque(const char* nombre, SceKernelMemBlockType tipo, uintptr_t dir, size_t n) {
    SceKernelAllocMemBlockKernelOpt o;
    memset(&o, 0, sizeof o);
    o.size = sizeof o;
    o.attr = 1;  // hace caso de field_C, la dirección pedida
    o.field_C = dir;
    return kuKernelAllocMemBlock(nombre, tipo, n, &o);
}
}  // namespace

bool zona_pide(Zona& z, size_t rx, size_t rw) {
    z.bloqueRx = bloque("cdm_codigo", kCodigo, kBase, rx);
    if (z.bloqueRx < 0) return z = Zona(), false;
    z.bloqueRw = bloque("cdm_datos", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, kBase + rx, rw);
    void *a = nullptr, *b = nullptr;
    sceKernelGetMemBlockBase(z.bloqueRx, &a);
    if (z.bloqueRw >= 0) sceKernelGetMemBlockBase(z.bloqueRw, &b);
    if (!a || b != (char*)a + rx) return zona_suelta(z), false;  // el código llega a sus datos por distancias fijas
    z.base = (uintptr_t)a, z.rx = rx, z.rw = rw;
    static const char ceros[4096] = {};
    for (size_t i = 0; i < rx; i += sizeof ceros) zona_escribe((char*)a + i, ceros, std::min(sizeof ceros, rx - i));
    memset(b, 0, rw);
    return true;
}

void zona_escribe(void* d, const void* o, size_t n) { kuKernelCpuUnrestrictedMemcpy(d, o, n); }

bool zona_lista(Zona& z) {
    kuKernelFlushCaches((void*)z.base, z.rx);
    return true;
}

void zona_suelta(Zona& z) {
    if (z.bloqueRw >= 0) sceKernelFreeMemBlock(z.bloqueRw);
    if (z.bloqueRx >= 0) sceKernelFreeMemBlock(z.bloqueRx);
    z = Zona();
}

}  // namespace cdm
