#include "elf.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace cdm {

void (*g_falta)(const char*) = nullptr;

namespace {

// Lo justo de la especificación ELF: <elf.h> no existe en la Vita.
struct Ehdr {
    uint8_t id[16];
    uint16_t tipo, maquina;
    uint32_t version, entrada, phoff, shoff, flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};
struct Phdr { uint32_t tipo, off, vaddr, paddr, filesz, memsz, flags, align; };
struct Sym { uint32_t nombre, valor, tam; uint8_t info, otro; uint16_t seccion; };
struct Rel { uint32_t off, info; };
static_assert(sizeof(Ehdr) == 52 && sizeof(Phdr) == 32 && sizeof(Sym) == 16, "estructuras ELF");

enum { PT_LOAD = 1, PT_DYNAMIC = 2, PT_TLS = 7, PF_X = 1, PF_W = 2 };
enum { DT_PLTRELSZ = 2, DT_HASH = 4, DT_STRTAB = 5, DT_SYMTAB = 6, DT_STRSZ = 10, DT_INIT = 12, DT_REL = 17, DT_RELSZ = 18,
       DT_JMPREL = 23, DT_INIT_ARRAY = 25, DT_INIT_ARRAYSZ = 27, DT_RELRSZ = 35, DT_RELR = 36 };
enum { R_ABS32 = 2, R_DTPMOD32 = 17, R_DTPOFF32 = 18, R_GLOB_DAT = 21, R_JUMP_SLOT = 22, R_RELATIVE = 23 };

constexpr uint32_t kPagina = 0x10000;
constexpr size_t kMaximo = 48u << 20;  // más que esto no es el módulo que se espera
uint32_t arriba(uint32_t x) { return (x + kPagina - 1) & ~(kPagina - 1); }

bool falla(std::string* e, const char* txt) {
    if (e) *e = txt;
    return false;
}

// Una función distinta por cada importación que falta, para poder decir su nombre sin fabricar código.
constexpr int kHuecos = 64;
const char* g_huecos[kHuecos];
int g_numHuecos = 0;
template <int N> void hueco() {
    if (g_falta) g_falta(g_huecos[N]);
    abort();
}
template <int... N> void* huecoNumero(int i, std::integer_sequence<int, N...>) {
    static void (*const tabla[])() = {hueco<N>...};
    return (void*)tabla[i];
}

}  // namespace

bool Modulo::carga(const uint8_t* f, size_t n, Busca busca, void* dato, std::string* error) {
    suelta();
    Ehdr eh;
    if (n < sizeof eh) return falla(error, "archivo demasiado corto");
    memcpy(&eh, f, sizeof eh);
    if (memcmp(eh.id, "\177ELF\1\1", 6) != 0 || eh.tipo != 3 || eh.maquina != 40) return falla(error, "no es una biblioteca ARM de 32 bits");
    if (eh.phentsize != sizeof(Phdr) || !eh.phnum || (uint64_t)eh.phoff + eh.phnum * sizeof(Phdr) > n) return falla(error, "cabeceras fuera del archivo");
    cabeceras_.assign(f + eh.phoff, f + eh.phoff + eh.phnum * sizeof(Phdr));

    std::vector<Phdr> ph(eh.phnum);
    memcpy(ph.data(), cabeceras_.data(), cabeceras_.size());
    uint32_t finCodigo = 0, iniDatos = UINT32_MAX, fin = 0;
    const Phdr *din = nullptr, *tls = nullptr;
    for (const Phdr& p : ph) {
        if (p.tipo == PT_DYNAMIC) din = &p;
        if (p.tipo == PT_TLS) tls = &p;
        if (p.tipo != PT_LOAD) continue;
        if (p.filesz > p.memsz || (uint64_t)p.off + p.filesz > n || (uint64_t)p.vaddr + p.memsz > kMaximo)
            return falla(error, "segmento fuera de sitio");
        if ((p.flags & PF_X) && (p.flags & PF_W)) return falla(error, "segmento de código escribible");
        if (p.flags & PF_W) iniDatos = p.vaddr < iniDatos ? p.vaddr : iniDatos;
        else finCodigo = p.vaddr + p.memsz > finCodigo ? p.vaddr + p.memsz : finCodigo;
        fin = p.vaddr + p.memsz > fin ? p.vaddr + p.memsz : fin;
    }
    const uint32_t rx = arriba(finCodigo);
    if (!finCodigo || !din || iniDatos == UINT32_MAX || iniDatos < rx) return falla(error, "reparto de segmentos no previsto");
    if (!zona_pide(zona_, rx, arriba(fin) - rx)) return falla(error, "sin memoria para el módulo");
    for (const Phdr& p : ph)
        if (p.tipo == PT_LOAD) zona_escribe((void*)(base() + p.vaddr), f + p.off, p.filesz);

    if (tls) {
        const uint32_t a = tls->align ? tls->align : 1;
        if (!rango(tls->vaddr, tls->filesz) || tls->filesz > tls->memsz || tls->memsz > kPagina || (a & (a - 1)) || a > 4096)
            return falla(error, "TLS no válida");
        tls_ = base() + tls->vaddr, tlsInicial_ = tls->filesz, tlsTamano_ = tls->memsz, tlsAlin_ = a;
    }

    uint32_t d[40] = {};
    if (!rango(din->vaddr, din->memsz)) return falla(error, "tabla dinámica fuera del módulo");
    for (uint32_t i = 0; i + 8 <= din->memsz; i += 8) {
        uint32_t par[2];
        memcpy(par, (void*)(base() + din->vaddr + i), 8);
        if (!par[0]) break;
        if (par[0] < 40) d[par[0]] = par[1];
    }
    uint32_t hash[2];
    if (!d[DT_HASH] || !rango(d[DT_HASH], 8)) return falla(error, "falta DT_HASH");
    memcpy(hash, (void*)(base() + d[DT_HASH]), 8);
    simbolos_ = d[DT_SYMTAB], numSimbolos_ = hash[1], textos_ = d[DT_STRTAB], tamTextos_ = d[DT_STRSZ];
    if (!simbolos_ || !rango(simbolos_, (uint64_t)numSimbolos_ * sizeof(Sym)) || !tamTextos_ || !rango(textos_, tamTextos_) ||
        *(char*)(base() + textos_ + tamTextos_ - 1))
        return falla(error, "tabla de símbolos no válida");
    init_ = d[DT_INIT], initArray_ = d[DT_INIT_ARRAY], numInit_ = d[DT_INIT_ARRAYSZ] / 4;
    if (init_ >= rx || !rango(initArray_, (uint64_t)numInit_ * 4)) return falla(error, "inicializadores no válidos");

    if (!reubicaRelr(d[DT_RELR], d[DT_RELRSZ], error) || !reubica(d[DT_REL], d[DT_RELSZ], busca, dato, error) ||
        !reubica(d[DT_JMPREL], d[DT_PLTRELSZ], busca, dato, error))
        return false;
    return zona_lista(zona_) || falla(error, "no se pudo hacer ejecutable");
}

bool Modulo::reubica(uint32_t tabla, uint32_t bytes, Busca busca, void* dato, std::string* error) {
    if (!rango(tabla, bytes)) return falla(error, "reubicaciones fuera del módulo");
    for (uint32_t i = 0; i + sizeof(Rel) <= bytes; i += sizeof(Rel)) {
        Rel r;
        memcpy(&r, (void*)(base() + tabla + i), sizeof r);
        const uint32_t tipo = r.info & 0xFF, num = r.info >> 8;
        if (!tipo) continue;
        if (!rango(r.off, 4) || num >= numSimbolos_) return falla(error, "reubicación no válida");
        uint32_t valor;
        memcpy(&valor, (void*)(base() + r.off), 4);
        uint32_t s = 0;
        if (num && tipo != R_DTPMOD32 && tipo != R_DTPOFF32) {
            Sym y;
            memcpy(&y, (void*)(base() + simbolos_ + num * sizeof(Sym)), sizeof y);
            if (y.nombre >= tamTextos_) return falla(error, "nombre de símbolo no válido");
            const char* nombre = (const char*)(base() + textos_ + y.nombre);
            if (y.seccion) {
                s = (uint32_t)base() + y.valor;
            } else if (!(s = (uint32_t)(uintptr_t)busca(nombre, dato)) && (y.info >> 4) != 2) {  // las débiles pueden faltar
                if ((y.info & 15) == 1 || g_numHuecos == kHuecos) {
                    if (error) *error = std::string("no hay ") + nombre;
                    return false;
                }
                faltan_.push_back(nombre);
                g_huecos[g_numHuecos] = nombre;
                s = (uint32_t)(uintptr_t)huecoNumero(g_numHuecos++, std::make_integer_sequence<int, kHuecos>());
            }
        }
        switch (tipo) {
            case R_ABS32: valor += s; break;
            case R_GLOB_DAT:
            case R_JUMP_SLOT: valor = s; break;
            case R_RELATIVE: valor += (uint32_t)base(); break;
            case R_DTPMOD32: valor = 1; break;  // un solo módulo: ver __tls_get_addr
            case R_DTPOFF32: break;             // símbolo local: el desplazamiento ya está escrito
            default:
                if (error) *error = "reubicación desconocida " + std::to_string(tipo);
                return false;
        }
        zona_escribe((void*)(base() + r.off), &valor, 4);
    }
    return true;
}

// DT_RELR: una entrada par es una dirección; las impares que la siguen son mapas de 31 bits de las palabras siguientes.
bool Modulo::reubicaRelr(uint32_t tabla, uint32_t bytes, std::string* error) {
    if (!rango(tabla, bytes)) return falla(error, "RELR fuera del módulo");
    uint32_t sitio = 0;
    auto suma = [&](uint32_t off) {
        uint32_t v;
        if (!rango(off, 4)) return false;
        memcpy(&v, (void*)(base() + off), 4);
        v += (uint32_t)base();
        zona_escribe((void*)(base() + off), &v, 4);
        return true;
    };
    for (uint32_t i = 0; i + 4 <= bytes; i += 4) {
        uint32_t e;
        memcpy(&e, (void*)(base() + tabla + i), 4);
        if (!(e & 1)) {
            if (!suma(e)) return falla(error, "RELR no válida");
            sitio = e + 4;
            continue;
        }
        for (int k = 0; k < 31; k++)
            if ((e >> (k + 1)) & 1 && !suma(sitio + 4 * k)) return falla(error, "RELR no válida");
        sitio += 31 * 4;
    }
    return true;
}

void Modulo::inicia() {
    if (init_) ((void (*)())(base() + init_))();
    for (uint32_t i = 0; i < numInit_; i++) {
        uint32_t f = ((uint32_t*)(base() + initArray_))[i];
        if (f && f != UINT32_MAX) ((void (*)(int, char**, char**))(uintptr_t)f)(0, nullptr, nullptr);
    }
}

void* Modulo::simbolo(const char* nombre) const {
    for (uint32_t i = 1; i < numSimbolos_; i++) {
        const Sym* y = (const Sym*)(base() + simbolos_) + i;
        if (y->seccion && y->nombre < tamTextos_ && !strcmp((const char*)(base() + textos_ + y->nombre), nombre))
            return (void*)(base() + y->valor);
    }
    return nullptr;
}

void Modulo::suelta() {
    zona_suelta(zona_);
    cabeceras_.clear();
    faltan_.clear();
    g_numHuecos = 0;
    simbolos_ = numSimbolos_ = textos_ = tamTextos_ = init_ = initArray_ = numInit_ = 0;
    tls_ = 0, tlsInicial_ = tlsTamano_ = 0, tlsAlin_ = 1;
}

}  // namespace cdm
