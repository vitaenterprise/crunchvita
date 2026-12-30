// Solo para las pruebas en el PC.
#include <sys/mman.h>

#include <cstring>

#include "zona.h"

namespace cdm {

bool zona_pide(Zona& z, size_t rx, size_t rw) {
    void* p = mmap(nullptr, rx + rw, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return false;
    z.base = (uintptr_t)p, z.rx = rx, z.rw = rw;
    return true;
}

void zona_escribe(void* d, const void* o, size_t n) { memcpy(d, o, n); }

bool zona_lista(Zona& z) {
    __builtin___clear_cache((char*)z.base, (char*)z.base + z.rx);
    return mprotect((void*)z.base, z.rx, PROT_READ | PROT_EXEC) == 0;
}

void zona_suelta(Zona& z) {
    if (z.base) munmap((void*)z.base, z.rx + z.rw);
    z = Zona();
}

}  // namespace cdm
