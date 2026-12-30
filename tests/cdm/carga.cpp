// Prueba el cargador en Linux ARM (con QEMU). Uso: carga ensayo.so [libwidevinecdm.so]
#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#include <setjmp.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#include "../../cdm/elf.h"

static cdm::Modulo* g_mod;
static pthread_key_t g_clave;
static int fallos = 0;
static jmp_buf vuelta;
static std::string ultimaFalta;
#define COMPRUEBA(c) \
    do { if (!(c)) { fallos++; fprintf(stderr, "FALLO %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

extern "C" {
void __aeabi_uidiv(); void __aeabi_uidivmod(); void __aeabi_idivmod(); void __aeabi_uldivmod(); void __aeabi_ldivmod();
void __udivsi3();

static void* tls(uint32_t* i) {
    char* p = (char*)pthread_getspecific(g_clave);
    if (!p) {
        void* m = nullptr;
        size_t a = g_mod->tlsAlineacion() < 8 ? 8 : g_mod->tlsAlineacion();
        if (posix_memalign(&m, a, g_mod->tlsTamano())) abort();
        memset(m, 0, g_mod->tlsTamano());
        memcpy(m, g_mod->tlsImagen(), g_mod->tlsInicial());
        pthread_setspecific(g_clave, p = (char*)m);
    }
    return p + i[1];
}
static int recorre(int (*f)(dl_phdr_info*, size_t, void*), void* d) {
    dl_phdr_info i{};
    i.dlpi_addr = g_mod->base(), i.dlpi_name = "modulo";
    i.dlpi_phdr = (const ElfW(Phdr)*)g_mod->cabeceras(), i.dlpi_phnum = g_mod->numCabeceras();
    int r = f(&i, sizeof i, d);
    return r ? r : dl_iterate_phdr(f, d);
}
// El libgcc del ensayo busca aquí su tabla de excepciones; el CDM usa dl_iterate_phdr.
static const void* exidx(uintptr_t pc, int* n) {
    if (!g_mod->contiene(pc)) return nullptr;
    const ElfW(Phdr)* p = (const ElfW(Phdr)*)g_mod->cabeceras();
    for (int i = 0; i < g_mod->numCabeceras(); i++)
        if (p[i].p_type == PT_ARM_EXIDX) return *n = p[i].p_memsz / 8, (const void*)(g_mod->base() + p[i].p_vaddr);
    return nullptr;
}
}

static void* busca(const char* n, void*) {
    static const struct { const char* n; void* f; } propias[] = {
        {"__tls_get_addr", (void*)tls}, {"dl_iterate_phdr", (void*)recorre},
        {"__gnu_Unwind_Find_exidx", (void*)exidx},
        {"__aeabi_uidiv", (void*)__aeabi_uidiv}, {"__aeabi_uidivmod", (void*)__aeabi_uidivmod},
        {"__aeabi_idivmod", (void*)__aeabi_idivmod}, {"__aeabi_uldivmod", (void*)__aeabi_uldivmod},
        {"__aeabi_ldivmod", (void*)__aeabi_ldivmod}, {"__udivsi3", (void*)__udivsi3}};
    for (auto& p : propias) if (!strcmp(p.n, n)) return p.f;
    return dlsym(RTLD_DEFAULT, n);
}

static std::string lee(const char* p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

int main(int c, char** v) {
    if (c < 2) return 2;
    pthread_key_create(&g_clave, nullptr);
    cdm::g_falta = [](const char* n) { ultimaFalta = n; longjmp(vuelta, 1); };
    std::string f = lee(v[1]), e;
    {
        cdm::Modulo m;
        g_mod = &m;
        COMPRUEBA(!m.carga((const uint8_t*)f.data(), 40, busca, nullptr, &e));
        COMPRUEBA(!m.carga((const uint8_t*)f.data(), f.size() / 2, busca, nullptr, &e));
        if (!m.carga((const uint8_t*)f.data(), f.size(), busca, nullptr, &e)) return fprintf(stderr, "ensayo: %s\n", e.c_str()), 1;
        COMPRUEBA(m.faltan().size() == 1 && m.faltan()[0] == "no_existe_a_proposito");
        m.inicia();
        auto llama = [&](const char* n) { return ((int (*)(int))m.simbolo(n))(9); };
        COMPRUEBA(llama("inicio") == 1);
        COMPRUEBA(llama("hilo") == 42 && llama("hilo") == 43);
        pthread_t h;
        void* r = nullptr;
        pthread_create(&h, nullptr, [](void*) -> void* { return (void*)(intptr_t)((int (*)())g_mod->simbolo("hilo"))(); }, nullptr);
        pthread_join(h, &r);
        COMPRUEBA((intptr_t)r == 42);  // cada hilo, la suya
        COMPRUEBA(llama("virtuales") == 21);
        COMPRUEBA(llama("ceros") == 1);
        COMPRUEBA(llama("excepcion") == -7);
        if (!setjmp(vuelta)) {
            llama("falta");
            COMPRUEBA(!"debía avisar");
        }
        COMPRUEBA(ultimaFalta == "no_existe_a_proposito");
        COMPRUEBA(!m.simbolo("nada"));
        pthread_setspecific(g_clave, nullptr);
    }
    printf(fallos ? "cargador: %d fallos\n" : "cargador: bien\n", fallos);
    if (c > 2) {
        cdm::g_falta = [](const char* n) { fprintf(stderr, "el CDM pide %s\n", n); };
        cdm::Modulo m;
        g_mod = &m;
        f = lee(v[2]);
        if (!m.carga((const uint8_t*)f.data(), f.size(), busca, nullptr, &e)) return fprintf(stderr, "CDM: %s\n", e.c_str()), 1;
        printf("CDM: %u KB de código, %u KB en total, faltan:", (unsigned)(m.codigo() >> 10), (unsigned)(m.total() >> 10));
        for (auto& n : m.faltan()) printf(" %s", n.c_str());
        puts("");
        fflush(stdout);
        m.inicia();
        printf("CDM: inicializado, versión %s\n", ((const char* (*)())m.simbolo("GetCdmVersion"))());
    }
    fflush(stdout);
    _exit(fallos != 0);  // los módulos dejaron registrada su limpieza y ya no están
}
