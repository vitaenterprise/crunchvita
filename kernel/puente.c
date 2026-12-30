// Módulo de kernel del puente. Lo carga la app (nunca config.txt) y queda residente hasta reiniciar.
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/proc_event.h>
#include <psp2kern/kernel/sysclib.h>
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/threadmgr.h>
#include <taihen.h>

#include "puente.h"

// El orden lo conoce entrada.S.
volatile struct { uint32_t inicio, tamano, ttbr1, puerta; } puente_estado;
extern uint32_t puente_entrada[];

static SceUID dueno = -1;
static int en_su_sitio = 0;

int module_get_export_func(SceUID pid, const char *modname, uint32_t libnid, uint32_t funcnid, uintptr_t *func);

enum { ERROR_ARGUMENTO = 0x80010016, ERROR_OCUPADO = 0x80010010, ERROR_SITIO = 0x80010026 };

static uint32_t ttbr1(void) {
    uint32_t v;
    __asm__ volatile("mrc p15, 0, %0, c2, c0, 1" : "=r"(v));
    return v;
}

static void apaga(void) {
    puente_estado.tamano = 0;
    __asm__ volatile("dsb" ::: "memory");
    dueno = -1;
}

static int al_cerrar(SceUID pid, SceProcEventInvokeParam1 *a, int b) {
    (void)a, (void)b;
    if (pid == dueno) apaga();
    return 0;
}

int crunchvitaPuente(const PuentePeticion *usuario) {
    uint32_t estado;
    ENTER_SYSCALL(estado);
    PuentePeticion p;
    int r = ksceKernelMemcpyFromUser(&p, usuario, sizeof p);
    const SceUID yo = ksceKernelGetProcessId();
    if (r < 0) goto fin;
    r = ERROR_SITIO;
    if (!en_su_sitio) goto fin;
    r = ERROR_OCUPADO;
    if (dueno >= 0 && dueno != yo) goto fin;
    if (!p.tamano) {
        apaga();
        r = 0;
        goto fin;
    }
    r = ERROR_ARGUMENTO;
    // Solo memoria de aplicación, y una puerta ARM fuera del tramo.
    if (p.tamano > 0x4000000 || p.inicio < 0x80000000 || p.inicio > 0xC0000000 || (p.puerta & 3) || p.puerta < 0x80000000 ||
        p.puerta > 0xC0000000 || p.puerta - p.inicio < p.tamano)
        goto fin;
    apaga();
    dueno = yo;
    puente_estado.inicio = p.inicio;
    puente_estado.ttbr1 = ttbr1();
    puente_estado.puerta = p.puerta;
    __asm__ volatile("dsb" ::: "memory");
    puente_estado.tamano = p.tamano;
    __asm__ volatile("dsb" ::: "memory");
    r = 0;
fin:
    EXIT_SYSCALL(estado);
    return r;
}

int _start(SceSize n, void *a) __attribute__((weak, alias("module_start")));
int module_start(SceSize n, void *a) {
    (void)n, (void)a;
    static SceProcEventHandler avisos;
    int (*registra)(int, uint32_t, void *) = NULL;
    int (*de_quien)(SceUID, const void *, uint32_t *, const void **, SceKernelModuleName *) = NULL;
    // Las bibliotecas y las funciones cambian de número entre 3.60 y 3.63 o posteriores.
    if (module_get_export_func(KERNEL_PID, "SceExcpmgr", 0x4CA0FDD5, 0x03499636, (uintptr_t *)&registra) < 0 &&
        module_get_export_func(KERNEL_PID, "SceExcpmgr", 0x1496A5B5, 0x00063675, (uintptr_t *)&registra) < 0)
        return SCE_KERNEL_START_FAILED;
    if (module_get_export_func(KERNEL_PID, "SceKernelModulemgr", 0xC445FA63, 0x8309E043, (uintptr_t *)&de_quien) < 0 &&
        module_get_export_func(KERNEL_PID, "SceKernelModulemgr", 0x92C9FFC2, 0x5564A860, (uintptr_t *)&de_quien) < 0)
        return SCE_KERNEL_START_FAILED;

    memset(&avisos, 0, sizeof avisos);
    avisos.size = sizeof avisos;
    avisos.exit = al_cerrar;
    avisos.kill = al_cerrar;
    const SceUID uid = ksceKernelRegisterProcEventHandler("crunchvita_puente", &avisos, 0);
    if (uid < 0) return SCE_KERNEL_START_FAILED;
    if (registra(2, 0, puente_entrada) < 0) {  // 2: SVC; 0: antes que el resto
        ksceKernelUnregisterProcEventHandler(uid);
        return SCE_KERNEL_START_FAILED;
    }

    // Detrás tiene que haber quedado el manejador de siempre. Si no, no se deja activar.
    uint32_t nid;
    const void *texto;
    SceKernelModuleName nombre;
    const void *siguiente = (const void *)(puente_entrada[0] & ~1u);
    memset(&nombre, 0, sizeof nombre);
    if (siguiente && de_quien(KERNEL_PID, siguiente, &nid, &texto, &nombre) >= 0)
        en_su_sitio = !strncmp(nombre.s, "SceKernelIntrMgr", sizeof nombre.s);
    return SCE_KERNEL_START_SUCCESS;  // ya está en la cadena: no se puede descargar
}

int module_stop(SceSize n, void *a) {
    (void)n, (void)a;
    return SCE_KERNEL_STOP_CANCEL;
}
