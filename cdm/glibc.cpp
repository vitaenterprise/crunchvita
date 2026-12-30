#include "glibc.h"

#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <malloc.h>
#include <memory>
#include <mutex>
#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#endif
#include <vector>

#ifdef __vita__
#include <psp2/kernel/rng.h>
#else
#include <sys/random.h>
#endif

extern "C" {
void __aeabi_uidiv(); void __aeabi_uidivmod(); void __aeabi_idivmod(); void __aeabi_uldivmod(); void __aeabi_ldivmod();
void __udivsi3();
}

namespace cdm {

void (*g_registro)(const char*) = nullptr;

namespace {

const Modulo* g_modulo = nullptr;

void avisa(const char* f, ...) __attribute__((format(printf, 1, 2)));
void avisa(const char* f, ...) {
    if (!g_registro) return;
    char b[512];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_registro(b);
}

// ---- errores: los números de Linux ----
enum { L_ENOENT = 2, L_EBADF = 9, L_EAGAIN = 11, L_ENOMEM = 12, L_EACCES = 13, L_EINVAL = 22, L_ENOSYS = 38, L_EILSEQ = 84, L_ETIMEDOUT = 110 };
thread_local int t_error = 0;

int traduce(int e) {
    switch (e) {  // hasta 34 coinciden en los dos
        case EDEADLK: return 35;
        case ENOSYS: return L_ENOSYS;
        case EOVERFLOW: return 75;
        case EILSEQ: return L_EILSEQ;
        case ETIMEDOUT: return L_ETIMEDOUT;
        default: return e;
    }
}
int mal(int e) { return t_error = e, -1; }
int* c_errno() { return &t_error; }
// Llama a la función de debajo y pasa su errno al del módulo solo si lo tocó.
template <class F> auto con_errno(F f) {
    errno = 0;
    auto r = f();
    if (errno) t_error = traduce(errno);
    return r;
}
char* c_strerror_r(int e, char* b, size_t n) {  // la variante de GNU: devuelve el texto
    snprintf(b, n, "error %d", e);
    return b;
}
void c_perror(const char* s) { avisa("cdm: %s: error %d", s ? s : "", t_error); }

// ---- azar ----
bool azar(void* d, size_t n) {
    for (uint8_t* p = (uint8_t*)d; n;) {
        const size_t k = n > 64 ? 64 : n;
#ifdef __vita__
        if (sceKernelGetRandomNumber(p, k) < 0) return false;
#else
        if (getentropy(p, k) < 0) return false;
#endif
        p += k, n -= k;
    }
    return true;
}

// ---- memoria ----
struct Mapa { uintptr_t dir; size_t tam, queda; };
std::mutex g_mapasCerrojo;
std::vector<Mapa> g_mapas;
constexpr size_t kPag = 4096;

void* c_mmap(void* dir, size_t n, int prot, int modo, int fd, int64_t) {
    void* const error = (void*)-1;
    n = (n + kPag - 1) & ~(kPag - 1);
    if (!n || !(modo & 0x20) || fd >= 0) return t_error = L_EINVAL, avisa("cdm: mmap de un archivo, no previsto"), error;
    if (prot & 4) return t_error = L_EACCES, avisa("cdm: mmap ejecutable, no previsto"), error;
    std::lock_guard<std::mutex> l(g_mapasCerrojo);
    if (modo & 0x10) {  // MAP_FIXED: solo dentro de lo ya entregado
        for (Mapa& m : g_mapas)
            if ((uintptr_t)dir >= m.dir && n <= m.tam && (uintptr_t)dir - m.dir <= m.tam - n) return memset(dir, 0, n);
        return t_error = L_ENOMEM, error;
    }
    void* p = memalign(kPag, n);
    if (!p) return t_error = L_ENOMEM, error;
    g_mapas.push_back({(uintptr_t)p, n, n});
    return memset(p, 0, n);
}
int c_munmap(void* dir, size_t n) {
    n = (n + kPag - 1) & ~(kPag - 1);
    std::lock_guard<std::mutex> l(g_mapasCerrojo);
    for (size_t i = 0; i < g_mapas.size(); i++) {
        Mapa& m = g_mapas[i];
        if ((uintptr_t)dir < m.dir || (uintptr_t)dir >= m.dir + m.tam) continue;
        m.queda -= n < m.queda ? n : m.queda;  // se puede soltar por trozos; se devuelve al soltar el último
        if (!m.queda) free((void*)m.dir), g_mapas.erase(g_mapas.begin() + i);
        return 0;
    }
    return mal(L_EINVAL);
}
int c_madvise(void* p, size_t n, int que) {
    if (que == 4) return memset(p, 0, n), 0;  // DONTNEED: vuelve a cero
    if (que == 18 || que == 16 || que == 10) return 0;  // WIPEONFORK, DONTDUMP, DONTFORK: aquí no hay fork
    return mal(L_EINVAL);  // BoringSSL prueba con -1 y espera que falle
}
void* c_malloc(size_t n) { void* p = malloc(n ? n : 1); if (!p) t_error = L_ENOMEM; return p; }
void* c_calloc(size_t a, size_t b) { void* p = calloc(a ? a : 1, b ? b : 1); if (!p) t_error = L_ENOMEM; return p; }
void* c_realloc(void* q, size_t n) {
    if (q && !n) return free(q), nullptr;
    void* p = realloc(q, n ? n : 1);
    if (!p) t_error = L_ENOMEM;
    return p;
}
void* c_memalign(size_t a, size_t n) { void* p = memalign(a < 8 ? 8 : a, n ? n : 1); if (!p) t_error = L_ENOMEM; return p; }

[[noreturn]] void c_abort() { avisa("cdm: el módulo ha llamado a abort"); abort(); }
[[noreturn]] void c_pila_rota() { avisa("cdm: pila dañada"); abort(); }
void* c_memcpy_chk(void* d, const void* o, size_t n, size_t cabe) { if (n > cabe) c_pila_rota(); return memcpy(d, o, n); }
void* c_memmove_chk(void* d, const void* o, size_t n, size_t cabe) { if (n > cabe) c_pila_rota(); return memmove(d, o, n); }
void* c_memset_chk(void* d, int v, size_t n, size_t cabe) { if (n > cabe) c_pila_rota(); return memset(d, v, n); }

// ---- hilos: en el sitio de cada objeto de glibc va un puntero al de verdad; todo a cero es «sin estrenar» ----
template <class T> struct Crea;
template <> struct Crea<pthread_mutex_t> {
    static void pon(pthread_mutex_t* m, const uint32_t* w) {
        pthread_mutexattr_t a;
        pthread_mutexattr_init(&a);
        if (w[3] == 1) pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);  // el tipo va en la cuarta palabra
        pthread_mutex_init(m, &a);
        pthread_mutexattr_destroy(&a);
    }
    static void quita(pthread_mutex_t* m) { pthread_mutex_destroy(m); }
};
template <> struct Crea<pthread_cond_t> {
    static void pon(pthread_cond_t* c, const uint32_t*) { pthread_cond_init(c, nullptr); }
    static void quita(pthread_cond_t* c) { pthread_cond_destroy(c); }
};
template <> struct Crea<pthread_rwlock_t> {
    static void pon(pthread_rwlock_t* c, const uint32_t*) { pthread_rwlock_init(c, nullptr); }
    static void quita(pthread_rwlock_t* c) { pthread_rwlock_destroy(c); }
};
template <class T> T* real(uint32_t* w) {
    uint32_t v = __atomic_load_n(w, __ATOMIC_ACQUIRE);
    if (v) return (T*)v;
    T* nuevo = new T;
    Crea<T>::pon(nuevo, w);
    if (__atomic_compare_exchange_n(w, &v, (uint32_t)(uintptr_t)nuevo, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return nuevo;
    Crea<T>::quita(nuevo);
    delete nuevo;
    return (T*)v;
}
template <class T> int destruye(uint32_t* w) {
    T* p = (T*)__atomic_exchange_n(w, 0, __ATOMIC_ACQ_REL);
    if (p) Crea<T>::quita(p), delete p;
    return 0;
}

int c_mutex_init(uint32_t* m, const uint32_t* a) { memset(m, 0, 24); if (a) m[3] = *a & 3; return 0; }
int c_mutex_lock(uint32_t* m) { return traduce(pthread_mutex_lock(real<pthread_mutex_t>(m))); }
int c_mutex_trylock(uint32_t* m) { return traduce(pthread_mutex_trylock(real<pthread_mutex_t>(m))); }
int c_mutex_unlock(uint32_t* m) { return traduce(pthread_mutex_unlock(real<pthread_mutex_t>(m))); }
int c_mutexattr_init(uint32_t* a) { return *a = 0; }
int c_nada(void*) { return 0; }

int c_cond_init(uint32_t* c, const void*) { memset(c, 0, 48); return 0; }
int c_cond_wait(uint32_t* c, uint32_t* m) { return traduce(pthread_cond_wait(real<pthread_cond_t>(c), real<pthread_mutex_t>(m))); }
int c_cond_signal(uint32_t* c) { return traduce(pthread_cond_signal(real<pthread_cond_t>(c))); }
int c_cond_broadcast(uint32_t* c) { return traduce(pthread_cond_broadcast(real<pthread_cond_t>(c))); }

int c_rw_init(uint32_t* c, const void*) { memset(c, 0, 32); return 0; }
int c_rw_rd(uint32_t* c) { return traduce(pthread_rwlock_rdlock(real<pthread_rwlock_t>(c))); }
int c_rw_wr(uint32_t* c) { return traduce(pthread_rwlock_wrlock(real<pthread_rwlock_t>(c))); }
int c_rw_un(uint32_t* c) { return traduce(pthread_rwlock_unlock(real<pthread_rwlock_t>(c))); }

#ifdef __vita__
// Semáforos del sistema, no los de pthread: allí sem_wait vuelve bien sin que nadie haya avisado (medido: 158 esperas con 8
// avisos), y el hilo ayudante del decodificador de H.264 leía datos a medio escribir.
int c_sem_init(uint32_t* s, int, unsigned v) {
    const SceUID id = sceKernelCreateSema("cdm", 0, v, 0x7FFFFFFF, nullptr);
    return id < 0 ? mal(L_EINVAL) : (*s = id, 0);
}
int c_sem_destroy(uint32_t* s) { sceKernelDeleteSema(*s); return 0; }
int c_sem_post(uint32_t* s) { return sceKernelSignalSema(*s, 1) < 0 ? mal(L_EINVAL) : 0; }
int c_sem_wait(uint32_t* s) { return sceKernelWaitSema(*s, 1, nullptr) < 0 ? mal(L_EINVAL) : 0; }
int c_sem_trywait(uint32_t* s) { return sceKernelPollSema(*s, 1) < 0 ? mal(L_EAGAIN) : 0; }
#else
int c_sem_init(uint32_t* s, int, unsigned v) {
    sem_t* r = new sem_t;
    if (sem_init(r, 0, v) < 0) return delete r, mal(L_EINVAL);
    *s = (uint32_t)(uintptr_t)r;
    return 0;
}
int c_sem_destroy(uint32_t* s) {
    sem_t* r = (sem_t*)*s;
    *s = 0;
    if (r) sem_destroy(r), delete r;
    return 0;
}
int c_sem_post(uint32_t* s) { return con_errno([&] { return sem_post((sem_t*)*s); }); }
int c_sem_wait(uint32_t* s) { return con_errno([&] { return sem_wait((sem_t*)*s); }); }
int c_sem_trywait(uint32_t* s) { return con_errno([&] { return sem_trywait((sem_t*)*s); }); }
#endif

int c_once(int* o, void (*f)()) {
    int v = 0;
    if (__atomic_compare_exchange_n(o, &v, 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        f();
        __atomic_store_n(o, 2, __ATOMIC_RELEASE);
        return 0;
    }
    while (__atomic_load_n(o, __ATOMIC_ACQUIRE) != 2) usleep(100);
    return 0;
}

int c_attr_init(uint32_t* a) { memset(a, 0, 36); return 0; }
int c_attr_pila(uint32_t* a, size_t n) { if (n < 16384) return L_EINVAL; a[1] = n; return 0; }
struct Hilo { pthread_t h; void* (*f)(void*); void* dato; };
int c_create(uint32_t* id, const uint32_t* attr, void* (*f)(void*), void* dato) {
    constexpr size_t kMinima = 512 * 1024;  // el módulo está hecho para los 8 MB de Linux; la Vita da mucho menos
    Hilo* h = new Hilo{{}, f, dato};
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, attr && attr[1] > kMinima ? attr[1] : kMinima);
    const int r = pthread_create(&h->h, &a, [](void* p) { Hilo* q = (Hilo*)p; return q->f(q->dato); }, h);
    pthread_attr_destroy(&a);
    if (r) return delete h, avisa("cdm: no se pudo crear un hilo (%d)", r), L_EAGAIN;
    *id = (uint32_t)(uintptr_t)h;
    return 0;
}
int c_join(uint32_t id, void** r) {
    Hilo* h = (Hilo*)id;
    const int e = pthread_join(h->h, r);
    delete h;
    return traduce(e);
}

constexpr unsigned kClaves = 128;
pthread_key_t g_claves[kClaves];
unsigned g_numClaves = 0;
int c_key_create(uint32_t* k, void (*f)(void*)) {
    static std::mutex m;
    std::lock_guard<std::mutex> l(m);
    if (g_numClaves == kClaves || pthread_key_create(&g_claves[g_numClaves], f)) return L_EAGAIN;
    *k = g_numClaves++;
    return 0;
}
void* c_getspecific(uint32_t k) { return k < g_numClaves ? pthread_getspecific(g_claves[k]) : nullptr; }
int c_setspecific(uint32_t k, const void* v) { return k < g_numClaves ? traduce(pthread_setspecific(g_claves[k], v)) : L_EINVAL; }

pthread_key_t clave_tls() {
    static const pthread_key_t k = [] { pthread_key_t c; pthread_key_create(&c, free); return c; }();
    return k;
}
void* c_tls(const uint32_t* i) {
    char* p = (char*)pthread_getspecific(clave_tls());
    if (!p) {
        const size_t a = g_modulo->tlsAlineacion(), n = g_modulo->tlsTamano();
        if (!(p = (char*)memalign(a < 8 ? 8 : a, n))) c_abort();
        memcpy(p, g_modulo->tlsImagen(), g_modulo->tlsInicial());
        memset(p + g_modulo->tlsInicial(), 0, n - g_modulo->tlsInicial());
        pthread_setspecific(clave_tls(), p);
    }
    return p + i[1];
}

int c_gettid() {
    static int siguiente = 1000;  // el primero coincide con getpid, como en Linux
    static thread_local int yo = 0;
    if (!yo) yo = __atomic_fetch_add(&siguiente, 1, __ATOMIC_RELAXED);
    return yo;
}
int c_getpid() { return 1000; }

// ---- relojes: time_t de 32 bits ----
struct Tiempo { int32_t s, resto; };
int64_t micros(int reloj) {
    timespec t{};
    clock_gettime(reloj ? CLOCK_MONOTONIC : CLOCK_REALTIME, &t);
    return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
int c_clock(int id, Tiempo* t) {
    int64_t u;
    if (id == 0 || id == 5) u = micros(0);
    else if (id == 1 || id == 4 || id == 6 || id == 7) u = micros(1);
    else if (id == 2 || id == 3) u = micros(1);  // tiempo de CPU: no se tiene, y el que pasa solo crece
    else return mal(L_EINVAL);
    *t = {(int32_t)(u / 1000000), (int32_t)(u % 1000000 * 1000)};
    return 0;
}
int c_gettimeofday(Tiempo* t, int32_t* zona) {
    const int64_t u = micros(0);
    if (t) *t = {(int32_t)(u / 1000000), (int32_t)(u % 1000000)};
    if (zona) zona[0] = zona[1] = 0;
    return 0;
}
void duerme(int64_t us) {
    for (; us > 0; us -= 500000) usleep(us > 500000 ? 500000 : us);
}
int c_nanosleep(const Tiempo* t, Tiempo* queda) {
    if (t->s < 0 || t->resto < 0 || t->resto > 999999999) return mal(L_EINVAL);
    duerme((int64_t)t->s * 1000000 + (t->resto + 999) / 1000);
    if (queda) *queda = {0, 0};
    return 0;
}
int c_usleep(unsigned us) { duerme(us); return 0; }

struct Fecha { int32_t campo[9]; int32_t desfase; const char* zona; };
static_assert(sizeof(Fecha) == 44, "struct tm de glibc");
Fecha* c_fecha(const int32_t* s, Fecha* f) {  // siempre UTC
    const time_t t = *s;
    tm r{};
    gmtime_r(&t, &r);
    *f = {{r.tm_sec, r.tm_min, r.tm_hour, r.tm_mday, r.tm_mon, r.tm_year, r.tm_wday, r.tm_yday, 0}, 0, "UTC"};
    return f;
}
size_t c_strftime(char* b, size_t n, const char* f, const Fecha* t, void*) {
    tm r{};
    const int32_t* c = t->campo;
    r.tm_sec = c[0], r.tm_min = c[1], r.tm_hour = c[2], r.tm_mday = c[3], r.tm_mon = c[4], r.tm_year = c[5];
    r.tm_wday = c[6], r.tm_yday = c[7], r.tm_isdst = c[8];
    return strftime(b, n, f, &r);
}

// ---- futex: un solo cerrojo para todos; al despertar se avisa a todos y cada uno vuelve a mirar ----
std::mutex g_futexCerrojo;
pthread_cond_t g_futexAviso = PTHREAD_COND_INITIALIZER;
int c_futex(uint32_t* dir, int op, uint32_t valor, const Tiempo* t) {
    const int que = op & 127;
    if (que == 1 || que == 10) {  // WAKE
        std::lock_guard<std::mutex> l(g_futexCerrojo);
        pthread_cond_broadcast(&g_futexAviso);
        return 0;
    }
    if (que != 0 && que != 9) return avisa("cdm: futex %d, no previsto", op), mal(L_ENOSYS);
    int64_t hasta = 0;
    if (t) {
        const int64_t u = (int64_t)t->s * 1000000 + t->resto / 1000;
        if (que == 0) hasta = micros(0) + u;                            // WAIT: lo que falta
        else hasta = op & 256 ? u : u - micros(1) + micros(0);          // WAIT_BITSET: un instante
    }
    std::unique_lock<std::mutex> l(g_futexCerrojo);
    if (__atomic_load_n(dir, __ATOMIC_ACQUIRE) != valor) return mal(L_EAGAIN);
    if (!t) return pthread_cond_wait(&g_futexAviso, l.mutex()->native_handle()), 0;
    timespec fin{};
    fin.tv_sec = hasta / 1000000, fin.tv_nsec = hasta % 1000000 * 1000;
    return pthread_cond_timedwait(&g_futexAviso, l.mutex()->native_handle(), &fin) == ETIMEDOUT ? mal(L_ETIMEDOUT) : 0;
}

// ---- archivos: ninguno de verdad, solo los de sistema que el módulo consulta ----
struct Archivo {
    std::string texto;
    size_t pos = 0;
    bool azar = false, salida = false;
    int devuelto = -1;
    size_t lee(void* d, size_t n) {
        if (azar) return cdm::azar(d, n) ? n : 0;
        n = pos < texto.size() ? (n < texto.size() - pos ? n : texto.size() - pos) : 0;
        memcpy(d, texto.data() + pos, n);
        pos += n;
        return n;
    }
};

bool contenido(const char* n, Archivo& a) {
    char b[160];
    if (!strcmp(n, "/dev/urandom") || !strcmp(n, "/dev/random")) return a.azar = true;
    if (!strcmp(n, "/proc/cpuinfo")) {  // el procesador de la Vita
        for (int i = 0; i < 4; i++) {
            snprintf(b, sizeof b, "processor\t: %d\n", i);
            a.texto += b;
            a.texto += "model name\t: ARMv7 Processor rev 10 (v7l)\nFeatures\t: half thumb fastmult vfp edsp neon vfpv3 tls\n"
                       "CPU implementer\t: 0x41\nCPU architecture: 7\nCPU variant\t: 0x2\nCPU part\t: 0xc09\nCPU revision\t: 10\n\n";
        }
        return true;
    }
    if (!strcmp(n, "/proc/self/maps") && g_modulo) {  // dónde está el módulo de verdad
        const unsigned x = g_modulo->base(), y = x + g_modulo->codigo(), z = x + g_modulo->total();
        snprintf(b, sizeof b, "%08x-%08x r-xp 00000000 00:00 1 /libwidevinecdm.so\n", x, y);
        a.texto = b;
        snprintf(b, sizeof b, "%08x-%08x rw-p %08x 00:00 1 /libwidevinecdm.so\n", y, z, y - x);
        a.texto += b;
        return true;
    }
    if (!strcmp(n, "/proc/net/unix")) {  // la Vita no tiene sockets de este tipo
        a.texto = "Num       RefCount Protocol Flags    Type St Inode Path\n";
        return true;
    }
    return false;
}

constexpr int kPrimerFd = 100, kFds = 16;
std::mutex g_fdCerrojo;
std::shared_ptr<Archivo> g_fd[kFds];
int c_open(const char* n, int modo) {
    auto a = std::make_shared<Archivo>();
    if ((modo & 3) || !contenido(n, *a)) return avisa("cdm: pide abrir %s", n), mal(L_ENOENT);
    std::lock_guard<std::mutex> l(g_fdCerrojo);
    for (int i = 0; i < kFds; i++)
        if (!g_fd[i]) return g_fd[i] = a, kPrimerFd + i;
    return mal(24);  // EMFILE
}
std::shared_ptr<Archivo> de_fd(int fd) {
    std::lock_guard<std::mutex> l(g_fdCerrojo);
    fd -= kPrimerFd;
    return fd >= 0 && fd < kFds ? g_fd[fd] : nullptr;
}
int c_close(int fd) {
    if (!de_fd(fd)) return mal(L_EBADF);
    std::lock_guard<std::mutex> l(g_fdCerrojo);
    g_fd[fd - kPrimerFd].reset();
    return 0;
}
int c_read(int fd, void* d, size_t n) {
    auto a = de_fd(fd);
    return a ? (int)a->lee(d, n) : mal(L_EBADF);
}
int c_pread(int fd, void* d, size_t n, int64_t desde) {
    auto a = de_fd(fd);
    if (!a) return mal(L_EBADF);
    Archivo copia = *a;
    copia.pos = desde < 0 || desde > (int64_t)copia.texto.size() ? copia.texto.size() : (size_t)desde;
    return (int)copia.lee(d, n);
}
int c_write(int fd, const void* d, size_t n) {
    if (fd != 1 && fd != 2) return mal(L_EBADF);
    avisa("cdm: %.*s", (int)(n > 400 ? 400 : n), (const char*)d);
    return (int)n;
}
int c_fcntl(int fd, int que, int) { return !de_fd(fd) ? mal(L_EBADF) : que <= 4 ? 0 : mal(L_EINVAL); }

Archivo g_entrada, g_consola = [] { Archivo a; a.salida = true; return a; }();
Archivo *g_stdin = &g_entrada, *g_stdout = &g_consola, *g_stderr = &g_consola;
Archivo* c_fopen(const char* n, const char* modo) {
    std::unique_ptr<Archivo> a(new Archivo);
    if (*modo != 'r' || strchr(modo, '+') || !contenido(n, *a)) return avisa("cdm: pide abrir %s", n), t_error = L_ENOENT, nullptr;
    return a.release();
}
int c_fclose(Archivo* a) { if (a != &g_entrada && a != &g_consola) delete a; return 0; }
int c_getc(Archivo* a) {
    if (a->devuelto >= 0) { const int c = a->devuelto; a->devuelto = -1; return c; }
    uint8_t c;
    return a->lee(&c, 1) == 1 ? c : -1;
}
int c_ungetc(int c, Archivo* a) { return c < 0 ? -1 : a->devuelto = (uint8_t)c; }
char* c_fgets(char* s, size_t cabe, int n, Archivo* a) {
    if (n <= 0) return nullptr;
    if ((size_t)n > cabe) c_pila_rota();
    int i = 0, c = 0;
    while (i < n - 1 && c != '\n' && (c = c_getc(a)) >= 0) s[i++] = (char)c;
    s[i] = 0;
    return i ? s : nullptr;
}
size_t c_fwrite(const void* d, size_t t, size_t n, Archivo* a) {
    if (!a->salida || !t || !n) return 0;
    avisa("cdm: %.*s", (int)(t * n > 400 ? 400 : t * n), (const char*)d);
    return n;
}
int c_vfprintf(Archivo* a, int, const char* f, va_list v) {
    char b[400];
    const int n = vsnprintf(b, sizeof b, f, v);
    if (a->salida && n > 0) avisa("cdm: %s", b);
    return n;
}
int c_vsnprintf(char* s, size_t n, int, size_t cabe, const char* f, va_list v) {
    if (n > cabe) c_pila_rota();
    return vsnprintf(s, n, f, v);
}
int c_vasprintf(char** s, int, const char* f, va_list v) {
    va_list w;
    va_copy(w, v);
    const int n = vsnprintf(nullptr, 0, f, w);
    va_end(w);
    if (n < 0 || !(*s = (char*)malloc(n + 1))) return -1;
    return vsnprintf(*s, n + 1, f, v);
}
int c_vsscanf(const char* s, const char* f, va_list v) { return vsscanf(s, f, v); }
int c_sscanf(const char* s, const char* f, ...) {
    va_list v;
    va_start(v, f);
    const int n = vsscanf(s, f, v);
    va_end(v);
    return n;
}

// ---- idioma: solo el «C» ----
const uint16_t* const* c_ctype() {
    static const uint16_t* const tabla = [] {
        static uint16_t t[384];  // de -128 a 255
        for (int c = 0; c < 128; c++) {
            const bool may = c >= 'A' && c <= 'Z', min = c >= 'a' && c <= 'z', num = c >= '0' && c <= '9';
            const bool hex = num || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'), vis = c > 32 && c < 127;
            uint16_t b = 0;
            if (may) b |= 0x100;
            if (min) b |= 0x200;
            if (may || min) b |= 0x400;
            if (num) b |= 0x800;
            if (hex) b |= 0x1000;
            if (c == ' ' || (c >= 9 && c <= 13)) b |= 0x2000;
            if (c >= 32 && c < 127) b |= 0x4000;
            if (vis) b |= 0x8000;
            if (c == ' ' || c == '\t') b |= 1;
            if (c < 32 || c == 127) b |= 2;
            if (vis && !may && !min && !num) b |= 4;
            if (may || min || num) b |= 8;
            t[128 + c] = b;
        }
        return t + 128;
    }();
    return &tabla;
}
size_t c_mb_max() { return 1; }
char g_idioma[4];
void* c_newlocale(int, const char* n, void*) {
    if (n && *n && strcmp(n, "C") && strcmp(n, "POSIX")) return t_error = L_ENOENT, nullptr;
    return g_idioma;
}
void* c_uselocale(void*) { return g_idioma; }
void c_freelocale(void*) {}

size_t mal_texto() { return t_error = L_EILSEQ, (size_t)-1; }
size_t c_mbrtowc(uint32_t* w, const char* s, size_t n, void*) {
    if (!s) return 0;
    if (!n) return (size_t)-2;
    const uint8_t c = *s;
    if (c > 127) return mal_texto();
    if (w) *w = c;
    return c != 0;
}
size_t c_mbrlen(const char* s, size_t n, void* e) { return c_mbrtowc(nullptr, s, n, e); }
int c_mbtowc(uint32_t* w, const char* s, size_t n) { return s && !n ? -1 : (int)c_mbrtowc(w, s, n, nullptr); }
size_t c_mbsnrtowcs(uint32_t* d, const char** o, size_t hay, size_t cabe, void*) {
    const char* s = *o;
    size_t i = 0;
    for (; i < hay && (!d || i < cabe); i++) {
        if ((uint8_t)s[i] > 127) { if (d) *o = s + i; return mal_texto(); }
        if (d) d[i] = s[i];
        if (!s[i]) { if (d) *o = nullptr; return i; }
    }
    if (d) *o = s + i;
    return i;
}
size_t c_mbsrtowcs(uint32_t* d, const char** o, size_t cabe, void* e) { return c_mbsnrtowcs(d, o, SIZE_MAX, cabe, e); }
size_t c_wcrtomb(char* s, uint32_t w, void*) {
    if (!s) return 1;
    if (w > 127) return mal_texto();
    *s = (char)w;
    return 1;
}
size_t c_wcsnrtombs(char* d, const uint32_t** o, size_t hay, size_t cabe, void*) {
    const uint32_t* s = *o;
    size_t i = 0;
    for (; i < hay && (!d || i < cabe); i++) {
        if (s[i] > 127) { if (d) *o = s + i; return mal_texto(); }
        if (d) d[i] = (char)s[i];
        if (!s[i]) { if (d) *o = nullptr; return i; }
    }
    if (d) *o = s + i;
    return i;
}
size_t c_wcslen(const uint32_t* s) { size_t n = 0; while (s[n]) n++; return n; }

static_assert(sizeof(long double) == 8, "en ARM, long double es double");
double c_strtod(const char* s, char** f, void*) { return con_errno([&] { return strtod(s, f); }); }
float c_strtof(const char* s, char** f, void*) { return con_errno([&] { return strtof(s, f); }); }
long c_strtol(const char* s, char** f, int b) { return con_errno([&] { return strtol(s, f, b); }); }
long long c_strtoll(const char* s, char** f, int b, void*) { return con_errno([&] { return strtoll(s, f, b); }); }
unsigned long long c_strtoull(const char* s, char** f, int b, void*) { return con_errno([&] { return strtoull(s, f, b); }); }
int c_rand() { return rand() & 0x7FFFFFFF; }
double c_exp(double x) { return exp(x); }
const char* c_strchr(const char* s, int c) { return strchr(s, c); }
const char* c_strstr(const char* s, const char* t) { return strstr(s, t); }
const void* c_memchr(const void* s, int c, size_t n) { return memchr(s, c, n); }

// ---- sistema ----
char* c_getenv(const char*) { return nullptr; }
unsigned long c_getauxval(unsigned long t) {
    if (t == 16) return 0x2 | 0x4 | 0x10 | 0x40 | 0x80 | 0x1000 | 0x2000 | 0x8000;  // HWCAP: lo mismo que cpuinfo
    if (t == 6) return kPag;
    if (t != 26) t_error = L_ENOENT;  // HWCAP2: el Cortex-A9 no tiene instrucciones de cifrado
    return 0;
}
long c_sysconf(int q) {
    if (q == 30) return kPag;
    if (q == 83 || q == 84) return 3;    // núcleos para las apps
    if (q == 85) return (512u << 20) / kPag;
    avisa("cdm: sysconf %d, no previsto", q);
    return mal(L_EINVAL);
}
int c_uname(char* u) {
    memset(u, 0, 6 * 65);
    const char* v[] = {"Linux", "vita", "4.4.0", "#1", "armv7l"};
    for (int i = 0; i < 5; i++) strcpy(u + i * 65, v[i]);
    return 0;
}
int c_prctl(int q, unsigned long, unsigned long, unsigned long, unsigned long) {
    if (q == 15) return 0;  // nombre del hilo
    avisa("cdm: prctl %d, no previsto", q);
    return mal(L_EINVAL);
}
long c_syscall(long n, long a, long b, long c, long d, long, long) {
    switch (n) {
        case 3: return c_read(a, (void*)b, c);
        case 4: return c_write(a, (const void*)b, c);
        case 5: return c_open((const char*)a, b);
        case 6: return c_close(a);
        case 20: return c_getpid();
        case 224: return c_gettid();
        case 240: return c_futex((uint32_t*)a, b, c, (const Tiempo*)d);
        case 263: return c_clock(a, (Tiempo*)b);
        case 322: return c_open((const char*)b, c);
        case 384: return azar((void*)a, b) ? b : mal(L_EAGAIN);
    }
    avisa("cdm: llamada al sistema %ld, no prevista", n);
    return mal(L_ENOSYS);
}

struct InfoModulo { uint32_t base; const char* nombre; const void* cab; uint16_t num; uint64_t altas, bajas; uint32_t tlsId; void* tls; };
static_assert(sizeof(InfoModulo) == 40, "dl_phdr_info");
int c_dl_iterate(int (*f)(InfoModulo*, size_t, void*), void* d) {  // solo el módulo: las excepciones no salen de él
    InfoModulo i{(uint32_t)g_modulo->base(), "/libwidevinecdm.so", g_modulo->cabeceras(), (uint16_t)g_modulo->numCabeceras(), 1, 0, 1, nullptr};
    return f(&i, sizeof i, d);
}
void* c_dlsym(void*, const char* n) { avisa("cdm: dlsym %s", n); return nullptr; }
int c_dlclose(void*) { return 0; }
int c_backtrace(void**, int) { return 0; }
void* c_catopen(const char*, int) { return t_error = L_ENOENT, (void*)-1; }
char* c_catgets(void*, int, int, char* s) { return s; }
int c_atfork(void*, void*, void*, void*) { return 0; }

struct Salida { void (*f)(void*); void* dato; };
std::mutex g_salidasCerrojo;
std::vector<Salida> g_salidas;
int c_atexit(void (*f)(void*), void* d, void*) {
    std::lock_guard<std::mutex> l(g_salidasCerrojo);
    g_salidas.push_back({f, d});
    return 0;
}
void c_finalize(void*) {
    for (;;) {
        Salida s;
        {
            std::lock_guard<std::mutex> l(g_salidasCerrojo);
            if (g_salidas.empty()) return;
            s = g_salidas.back();
            g_salidas.pop_back();
        }
        s.f(s.dato);
    }
}

// Aquí sí se guardan d8-d15: el jmp_buf de glibc ocupa 392 bytes y el módulo no tiene el problema de motor/setjmp.cpp.
__attribute__((naked, target("arm"))) int c_setjmp(void*) {
    asm volatile("mov ip, sp\n\tstmia r0!, {r4-r11, ip, lr}\n\tvstmia r0!, {d8-d15}\n\tmov r0, #0\n\tbx lr\n\t");
}
__attribute__((naked, target("arm"))) void c_longjmp(void*, int) {
    asm volatile("ldmia r0!, {r4-r11, ip, lr}\n\tvldmia r0!, {d8-d15}\n\tmov sp, ip\n\tmovs r0, r1\n\tmoveq r0, #1\n\tbx lr\n\t");
}

uint32_t g_guardia = 0x5AFE00A5;
char g_nombre[] = "crunchvita", *g_nombreCorto = g_nombre;

}  // namespace

void glibc_modulo(const Modulo* m) { g_modulo = m; }
void glibc_fin() { c_finalize(nullptr); }
long linux_llama(long n, long a, long b, long c, long d, long e, long f) {
    const int antes = t_error;  // no pasa por errno
    const long r = c_syscall(n, a, b, c, d, e, f);
    const int error = t_error;
    t_error = antes;
    return r == -1 ? -error : r;
}

void* glibc_busca(const char* n, void*) {
#define F(nombre, f) {nombre, (void*)(f)}
    static const struct { const char* n; void* f; } tabla[] = {
        F("abort", c_abort), F("__stack_chk_fail", c_pila_rota), F("__stack_chk_guard", &g_guardia),
        F("__aeabi_idivmod", __aeabi_idivmod), F("__aeabi_ldivmod", __aeabi_ldivmod), F("__aeabi_uidiv", __aeabi_uidiv),
        F("__aeabi_uidivmod", __aeabi_uidivmod), F("__aeabi_uldivmod", __aeabi_uldivmod), F("__udivsi3", __udivsi3),
        F("__errno_location", c_errno), F("strerror_r", c_strerror_r), F("perror", c_perror),
        F("__libc_malloc", c_malloc), F("__libc_calloc", c_calloc), F("__libc_realloc", c_realloc), F("__libc_free", free),
        F("__libc_memalign", c_memalign), F("mmap64", c_mmap), F("munmap", c_munmap), F("madvise", c_madvise),
        F("memcpy", memcpy), F("memmove", memmove), F("memset", memset), F("memcmp", memcmp), F("bcmp", memcmp), F("memchr", c_memchr),
        F("__memcpy_chk", c_memcpy_chk), F("__memmove_chk", c_memmove_chk), F("__memset_chk", c_memset_chk),
        F("strchr", c_strchr), F("strcmp", strcmp), F("strlen", strlen), F("strncpy", strncpy), F("strstr", c_strstr),
        F("pthread_attr_init", c_attr_init), F("pthread_attr_destroy", c_nada), F("pthread_attr_setstacksize", c_attr_pila),
        F("pthread_create", c_create), F("pthread_join", c_join), F("pthread_once", c_once),
        F("pthread_key_create", c_key_create), F("pthread_getspecific", c_getspecific), F("pthread_setspecific", c_setspecific),
        F("pthread_mutexattr_init", c_mutexattr_init), F("pthread_mutexattr_destroy", c_nada), F("pthread_mutex_init", c_mutex_init),
        F("pthread_mutex_destroy", destruye<pthread_mutex_t>), F("pthread_mutex_lock", c_mutex_lock),
        F("pthread_mutex_trylock", c_mutex_trylock), F("pthread_mutex_unlock", c_mutex_unlock),
        F("pthread_cond_init", c_cond_init), F("pthread_cond_destroy", destruye<pthread_cond_t>), F("pthread_cond_wait", c_cond_wait),
        F("pthread_cond_signal", c_cond_signal), F("pthread_cond_broadcast", c_cond_broadcast),
        F("pthread_rwlock_init", c_rw_init), F("pthread_rwlock_destroy", destruye<pthread_rwlock_t>),
        F("pthread_rwlock_rdlock", c_rw_rd), F("pthread_rwlock_wrlock", c_rw_wr), F("pthread_rwlock_unlock", c_rw_un),
        F("sem_init", c_sem_init), F("sem_destroy", c_sem_destroy), F("sem_post", c_sem_post), F("sem_wait", c_sem_wait),
        F("sem_trywait", c_sem_trywait), F("sched_yield", sched_yield), F("__tls_get_addr", c_tls), F("__register_atfork", c_atfork),
        F("clock_gettime", c_clock), F("gettimeofday", c_gettimeofday), F("nanosleep", c_nanosleep), F("usleep", c_usleep),
        F("gmtime_r", c_fecha), F("localtime_r", c_fecha), F("strftime_l", c_strftime),
        F("__open64_2", c_open), F("__close", c_close), F("read", c_read), F("pread64", c_pread), F("write", c_write), F("fcntl64", c_fcntl),
        F("stdin", &g_stdin), F("stdout", &g_stdout), F("stderr", &g_stderr), F("fopen64", c_fopen), F("fclose", c_fclose),
        F("fflush", c_nada), F("getc", c_getc), F("ungetc", c_ungetc), F("__fgets_chk", c_fgets), F("fwrite", c_fwrite),
        F("__vfprintf_chk", c_vfprintf), F("__vsnprintf_chk", c_vsnprintf), F("__vasprintf_chk", c_vasprintf),
        F("__isoc99_sscanf", c_sscanf), F("__isoc99_vsscanf", c_vsscanf),
        F("__ctype_b_loc", c_ctype), F("__ctype_get_mb_cur_max", c_mb_max), F("newlocale", c_newlocale), F("uselocale", c_uselocale),
        F("freelocale", c_freelocale), F("mbrlen", c_mbrlen), F("mbrtowc", c_mbrtowc), F("mbtowc", c_mbtowc),
        F("mbsnrtowcs", c_mbsnrtowcs), F("mbsrtowcs", c_mbsrtowcs), F("wcrtomb", c_wcrtomb), F("wcsnrtombs", c_wcsnrtombs), F("wcslen", c_wcslen),
        F("strtod_l", c_strtod), F("strtold_l", c_strtod), F("strtof_l", c_strtof), F("strtol", c_strtol),
        F("strtoll_l", c_strtoll), F("strtoull_l", c_strtoull), F("qsort", qsort), F("rand", c_rand), F("exp", c_exp),
        F("getenv", c_getenv), F("getauxval", c_getauxval), F("getpid", c_getpid), F("sysconf", c_sysconf), F("uname", c_uname),
        F("prctl", c_prctl), F("syscall", c_syscall), F("dl_iterate_phdr", c_dl_iterate), F("dlsym", c_dlsym), F("dlclose", c_dlclose),
        F("backtrace", c_backtrace), F("catopen", c_catopen), F("catgets", c_catgets), F("catclose", c_nada),
        F("__cxa_atexit", c_atexit), F("__cxa_finalize", c_finalize), F("_setjmp", c_setjmp), F("__longjmp_chk", c_longjmp),
        F("program_invocation_short_name", &g_nombreCorto)};
#undef F
    for (auto& t : tabla) if (!strcmp(t.n, n)) return t.f;
    return nullptr;
}

}  // namespace cdm
