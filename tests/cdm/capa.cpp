// Prueba la capa glibc en Linux ARM (con QEMU), comparándola con la glibc de verdad.
#include <ctype.h>
#include <fcntl.h>
#include <langinfo.h>
#include <pthread.h>
#include <semaphore.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../../cdm/glibc.h"
#include "../../cdm/svc.h"

static int fallos = 0;
#define COMPRUEBA(c) \
    do { if (!(c)) { fallos++; fprintf(stderr, "FALLO %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

template <class T> static T f(const char* n) {
    void* p = cdm::glibc_busca(n, nullptr);
    if (!p) { fprintf(stderr, "no hay %s\n", n); exit(1); }
    return (T)p;
}
// La misma función, con el tipo de la de glibc: así las estructuras son las de verdad.
#define C(nombre) f<decltype(&nombre)>(#nombre)
static int& err() { return *f<int* (*)()>("__errno_location")(); }

static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_c = PTHREAD_COND_INITIALIZER;
static pthread_once_t g_o = PTHREAD_ONCE_INIT;
static pthread_rwlock_t g_rw = PTHREAD_RWLOCK_INITIALIZER;
static sem_t g_s;
static int g_cuenta = 0, g_veces = 0, g_turno = 0;
static pthread_key_t g_k;
static int g_borrados = 0;
static uint32_t g_futex = 0;

static void* suma(void*) {
    C(pthread_once)(&g_o, [] { usleep(20000); g_veces++; });
    if (g_veces != 1) __atomic_add_fetch(&fallos, 1, __ATOMIC_RELAXED);
    err() = 7;
    for (int i = 0; i < 2000; i++) {
        C(pthread_mutex_lock)(&g_m);
        g_cuenta++;
        C(pthread_mutex_unlock)(&g_m);
    }
    C(pthread_setspecific)(g_k, &g_cuenta);
    C(sem_post)(&g_s);
    return (void*)(uintptr_t)(C(pthread_getspecific)(g_k) == &g_cuenta ? 5 : 0);
}

static void hilos() {
    COMPRUEBA(C(sem_init)(&g_s, 0, 0) == 0);
    COMPRUEBA(C(sem_trywait)(&g_s) == -1 && err() == EAGAIN);
    COMPRUEBA(C(pthread_key_create)(&g_k, [](void*) { __atomic_add_fetch(&g_borrados, 1, __ATOMIC_RELAXED); }) == 0);
    COMPRUEBA(!C(pthread_getspecific)(g_k));
    pthread_attr_t a;
    C(pthread_attr_init)(&a);
    COMPRUEBA(C(pthread_attr_setstacksize)(&a, 2 << 20) == 0 && C(pthread_attr_setstacksize)(&a, 100) == EINVAL);
    pthread_t h[4];
    err() = 3;
    for (auto& x : h) COMPRUEBA(C(pthread_create)(&x, &a, suma, nullptr) == 0);
    for (int i = 0; i < 4; i++) COMPRUEBA(C(sem_wait)(&g_s) == 0);
    for (auto& x : h) {
        void* r = nullptr;
        COMPRUEBA(C(pthread_join)(x, &r) == 0 && r == (void*)5);
    }
    COMPRUEBA(g_cuenta == 8000 && g_veces == 1 && g_borrados == 4 && err() == 3);

    pthread_t t;
    C(pthread_create)(&t, nullptr, [](void*) -> void* {
        C(pthread_mutex_lock)(&g_m);
        g_turno = 1;
        C(pthread_cond_broadcast)(&g_c);
        while (g_turno != 2) C(pthread_cond_wait)(&g_c, &g_m);
        C(pthread_mutex_unlock)(&g_m);
        return nullptr;
    }, nullptr);
    C(pthread_mutex_lock)(&g_m);
    while (g_turno != 1) C(pthread_cond_wait)(&g_c, &g_m);
    g_turno = 2;
    C(pthread_cond_signal)(&g_c);
    C(pthread_mutex_unlock)(&g_m);
    C(pthread_join)(t, nullptr);

    COMPRUEBA(C(pthread_mutex_trylock)(&g_m) == 0 && C(pthread_mutex_trylock)(&g_m) == EBUSY);
    C(pthread_mutex_unlock)(&g_m);
    pthread_mutex_t r = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
    COMPRUEBA(C(pthread_mutex_trylock)(&r) == 0 && C(pthread_mutex_trylock)(&r) == 0);
    C(pthread_mutex_unlock)(&r), C(pthread_mutex_unlock)(&r), C(pthread_mutex_destroy)(&r);
    COMPRUEBA(C(pthread_rwlock_rdlock)(&g_rw) == 0 && C(pthread_rwlock_rdlock)(&g_rw) == 0);
    C(pthread_rwlock_unlock)(&g_rw), C(pthread_rwlock_unlock)(&g_rw);
    COMPRUEBA(C(pthread_rwlock_wrlock)(&g_rw) == 0 && C(pthread_rwlock_unlock)(&g_rw) == 0);

    auto sys = C(syscall);
    timespec corto{0, 30000000};
    COMPRUEBA(sys(SYS_futex, &g_futex, 128, 1, nullptr) == -1 && err() == EAGAIN);
    COMPRUEBA(sys(SYS_futex, &g_futex, 128, 0, &corto) == -1 && err() == ETIMEDOUT);
    C(pthread_create)(&t, nullptr, [](void*) -> void* {
        usleep(30000);
        __atomic_store_n(&g_futex, 1, __ATOMIC_RELEASE);
        C(syscall)(SYS_futex, &g_futex, 129, 1);
        return nullptr;
    }, nullptr);
    while (!__atomic_load_n(&g_futex, __ATOMIC_ACQUIRE)) sys(SYS_futex, &g_futex, 128, 0, nullptr);
    C(pthread_join)(t, nullptr);
    COMPRUEBA(sys(SYS_gettid) == C(getpid)());
}

static void memoria() {
    char* p = (char*)f<void* (*)(void*, size_t, int, int, int, int64_t)>("mmap64")(nullptr, 10000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    COMPRUEBA(p != MAP_FAILED && (uintptr_t)p % 4096 == 0 && !p[9999]);
    p[5000] = 1;
    COMPRUEBA(C(madvise)(p, 4096, -1) == -1 && err() == EINVAL);
    COMPRUEBA(C(madvise)(p + 4096, 4096, MADV_DONTNEED) == 0 && !p[5000]);
    COMPRUEBA(C(munmap)(p, 4096) == 0 && C(munmap)(p + 4096, 8192) == 0 && C(munmap)(p, 4096) == -1);
    void* q = f<void* (*)(size_t, size_t)>("__libc_memalign")(64, 100);
    COMPRUEBA((uintptr_t)q % 64 == 0);
    f<void (*)(void*)>("__libc_free")(q);
    uint8_t a[100] = {}, b[100] = {};
    COMPRUEBA(C(syscall)(SYS_getrandom, a, 100, 0) == 100 && memcmp(a, b, 100));
}

static void relojes() {
    timespec a, b;
    const struct { int id; } ids[] = {{CLOCK_REALTIME}, {CLOCK_MONOTONIC}};
    for (auto& i : ids) {
        clock_gettime(i.id, &a);
        COMPRUEBA(C(clock_gettime)(i.id, &b) == 0 && b.tv_sec - a.tv_sec <= 1 && b.tv_nsec < 1000000000);
    }
    COMPRUEBA(C(clock_gettime)(99, &b) == -1 && err() == EINVAL);
    timeval v;
    COMPRUEBA(C(gettimeofday)(&v, nullptr) == 0 && labs(v.tv_sec - time(nullptr)) <= 1);
    time_t t = 1767052800 + 3661;
    tm x, y;
    gmtime_r(&t, &x), C(gmtime_r)(&t, &y);
    COMPRUEBA(!memcmp(&x, &y, 36) && !strcmp(y.tm_zone, "UTC"));
    char s[64], r[64];
    strftime(s, 64, "%Y-%m-%d %H:%M:%S %a %j", &x);
    C(strftime_l)(r, 64, "%Y-%m-%d %H:%M:%S %a %j", &y, nullptr);
    COMPRUEBA(!strcmp(s, r));
    timespec z{0, 20000000};
    clock_gettime(CLOCK_MONOTONIC, &a);
    C(nanosleep)(&z, nullptr);
    clock_gettime(CLOCK_MONOTONIC, &b);
    COMPRUEBA((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000 >= 19);
}

static int imprime(const char* fmt, char** s, ...) {
    va_list v;
    va_start(v, s);
    int n = f<int (*)(char**, int, const char*, va_list)>("__vasprintf_chk")(s, 1, fmt, v);
    va_end(v);
    return n;
}

static void textos() {
    const unsigned short *a = *__ctype_b_loc(), *b = *f<const unsigned short** (*)()>("__ctype_b_loc")();
    for (int c = -128; c < 256; c++)
        if (a[c] != b[c]) { COMPRUEBA(!"ctype"); fprintf(stderr, "  %d: %04x %04x\n", c, a[c], b[c]); break; }
    char* s = nullptr;
    COMPRUEBA(imprime("%s %lld %zu %.3f %08x", &s, "hola", 1234567890123LL, (size_t)9, 1.5, 255) == 35 && !strcmp(s, "hola 1234567890123 9 1.500 000000ff"));
    free(s);
    int n = 0;
    double d = 0;
    COMPRUEBA(f<int (*)(const char*, const char*, ...)>("__isoc99_sscanf")("12 3.25", "%d %lf", &n, &d) == 2 && n == 12 && d == 3.25);
    char* fin;
    COMPRUEBA(C(strtod_l)("2.5x", &fin, nullptr) == 2.5 && *fin == 'x' && C(strtof_l)("0.25", nullptr, nullptr) == 0.25f);
    err() = 0;
    COMPRUEBA(C(strtoull_l)("99999999999999999999", nullptr, 10, nullptr) == UINT64_MAX && err() == ERANGE);
    COMPRUEBA(C(strtoll_l)("-5000000000", nullptr, 10, nullptr) == -5000000000LL);
    // Contra la glibc: mismo resultado, mismo puntero y mismo destino.
    for (size_t cabe : {2u, 3u, 9u}) {
        wchar_t w[2][10] = {};
        const char *p = "abc", *q = p;
        mbstate_t e{};
        COMPRUEBA(mbsrtowcs(w[0], &p, cabe, &e) == C(mbsrtowcs)(w[1], &q, cabe, &e) && p == q && !wmemcmp(w[0], w[1], 10));
        const wchar_t *u = L"abc", *v = u;
        char c[2][10] = {};
        COMPRUEBA(wcsnrtombs(c[0], &u, 4, cabe, &e) == C(wcsnrtombs)(c[1], &v, 4, cabe, &e) && u == v && !memcmp(c[0], c[1], 10));
        q = p = "abc";
        COMPRUEBA(mbsnrtowcs(w[0], &p, 2, cabe, &e) == C(mbsnrtowcs)(w[1], &q, 2, cabe, &e) && p == q);
    }
    wchar_t w = 0;
    COMPRUEBA(C(mbrtowc)(&w, "z", 1, nullptr) == 1 && w == 'z' && C(mbrtowc)(&w, "", 1, nullptr) == 0 && C(mbrtowc)(&w, "a", 0, nullptr) == (size_t)-2);
    COMPRUEBA(C(newlocale)(LC_ALL_MASK, "C", nullptr) && !C(newlocale)(LC_ALL_MASK, "xx_XX", nullptr));
}

static void archivos() {
    auto abre = C(fopen64);
    FILE* a = abre("/proc/cpuinfo", "r");
    COMPRUEBA(a != nullptr);
    char l[64];
    auto gets = f<char* (*)(char*, size_t, int, FILE*)>("__fgets_chk");
    COMPRUEBA(gets(l, 64, 64, a) && !strcmp(l, "processor\t: 0\n"));
    int c = C(getc)(a);
    COMPRUEBA(c == 'm' && C(ungetc)(c, a) == 'm' && C(getc)(a) == 'm');
    C(fclose)(a);
    COMPRUEBA(!abre("/etc/passwd", "r") && err() == ENOENT && !abre("/proc/cpuinfo", "w"));
    auto open2 = f<int (*)(const char*, int)>("__open64_2");
    int d = open2("/dev/urandom", O_RDONLY | O_CLOEXEC);
    COMPRUEBA(d >= 0 && C(read)(d, l, 64) == 64 && f<int (*)(int)>("__close")(d) == 0 && C(read)(d, l, 1) == -1 && err() == EBADF);
    d = open2("/proc/cpuinfo", O_RDONLY);
    COMPRUEBA(f<ssize_t (*)(int, void*, size_t, off64_t)>("pread64")(d, l, 5, 4) == 5 && !memcmp(l, "essor", 5) && C(read)(d, l, 4) == 4 && !memcmp(l, "proc", 4));
    f<int (*)(int)>("__close")(d);
    utsname u;
    COMPRUEBA(C(uname)(&u) == 0 && !strcmp(u.machine, "armv7l") && C(sysconf)(_SC_PAGESIZE) == 4096);
}

static jmp_buf g_j;
static void saltos() {
    register double d asm("d8") = 1.25;
    asm volatile("" : "+w"(d));
    volatile int paso = 0;
    int r = f<int (*)(void*)>("_setjmp")(g_j);
    if (!r) {
        paso = 1;
        asm volatile("vmov d8, %0, %0" :: "r"(0) : "d8");
        f<void (*)(void*, int)>("__longjmp_chk")(g_j, 6);
    }
    asm volatile("" : "+w"(d));
    COMPRUEBA(r == 6 && paso == 1 && d == 1.25);
    static int orden = 0;
    f<int (*)(void (*)(void*), void*, void*)>("__cxa_atexit")([](void*) { orden = orden * 10 + 1; }, nullptr, nullptr);
    f<int (*)(void (*)(void*), void*, void*)>("__cxa_atexit")([](void*) { orden = orden * 10 + 2; }, nullptr, nullptr);
    cdm::glibc_fin();
    COMPRUEBA(orden == 21);
}

// Hace lo que hará el puente de kernel (volver a la puerta con la dirección en [sp - 8]) y comprueba que solo cambia r0.
// Deja la pila a 4 bytes, como el módulo. Devuelve r0; en dif, los bits de r1-r12 y las banderas que hayan cambiado.
extern "C" __attribute__((naked, target("arm"))) long svc_fingido(long, long, long, long, uint32_t*) {
    asm volatile(
        ".fpu neon\n\t"
        "push {r4-r11, lr}\n\t"          // 36 bytes; dif está en [sp, #36]
        "mov r7, r0\n\tmov r0, r1\n\tmov r1, r2\n\tmov r2, r3\n\t"
        "mov r3, #3\n\tmov r4, #4\n\tmov r5, #5\n\tmov r6, #6\n\tmov r8, #8\n\tmov r9, #9\n\tmov r10, #10\n\tmov r11, #11\n\t"
        "vmov d7, r9, r10\n\tvmov d31, r10, r11\n\t"
        "push {r1, r2, r7}\n\t"
        "adr r12, 1f\n\tstr r12, [sp, #-8]\n\tmov r12, #12\n\t"
        "cmp r12, #12\n\t"               // Z puesta
        "b cdm_puerta\n\t"
        "1: mrs lr, apsr\n\t"
        "tst lr, #0x40000000\n\tmoveq r12, #0\n\t"
        "eor r3, r3, #3\n\teor r4, r4, #4\n\teor r5, r5, #5\n\teor r6, r6, #6\n\teor r8, r8, #8\n\teor r9, r9, #9\n\t"
        "eor r10, r10, #10\n\teor r11, r11, #11\n\teor r12, r12, #12\n\t"
        "orr r3, r3, r4\n\torr r3, r3, r5\n\torr r3, r3, r6\n\torr r3, r3, r8\n\torr r3, r3, r9\n\torr r3, r3, r10\n\t"
        "orr r3, r3, r11\n\torr r3, r3, r12\n\t"
        "pop {r4, r5, r6}\n\t"
        "eor r4, r4, r1\n\teor r5, r5, r2\n\teor r6, r6, r7\n\torr r3, r3, r4\n\torr r3, r3, r5\n\torr r3, r3, r6\n\t"
        "vmov r4, r5, d7\n\teor r4, r4, #9\n\teor r5, r5, #10\n\torr r3, r3, r4\n\torr r3, r3, r5\n\t"
        "vmov r4, r5, d31\n\teor r4, r4, #10\n\teor r5, r5, #11\n\torr r3, r3, r4\n\torr r3, r3, r5\n\t"
        "ldr r4, [sp, #36]\n\tstr r3, [r4]\n\t"
        "pop {r4-r11, pc}\n\t");
}
static void puerta() {
    uint32_t dif = 1;
    err() = 7;
    COMPRUEBA(svc_fingido(SYS_getpid, 0, 0, 0, &dif) == C(getpid)() && !dif);
    COMPRUEBA(svc_fingido(SYS_openat, AT_FDCWD, (long)"/no/existe", O_RDONLY, &dif) == -ENOENT && !dif && err() == 7);
    long d = svc_fingido(SYS_openat, 12345, (long)"/proc/cpuinfo", O_RDONLY, &dif);
    char b[9];
    COMPRUEBA(d > 0 && svc_fingido(SYS_read, d, (long)b, 9, &dif) == 9 && !memcmp(b, "processor", 9));
    COMPRUEBA(svc_fingido(SYS_close, d, 0, 0, &dif) == 0 && svc_fingido(SYS_close, d, 0, 0, &dif) == -EBADF && !dif);
}

int main() {
    hilos(), memoria(), relojes(), textos(), archivos(), saltos(), puerta();
    printf(fallos ? "capa glibc: %d fallos\n" : "capa glibc: bien\n", fallos);
    fflush(stdout);
    fflush(stdout);
    _exit(fallos != 0);
}
