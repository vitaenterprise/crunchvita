// Módulo de usuario de un solo uso: lleva la petición de la app al puente y se va. Existe porque sus importaciones se
// resuelven al cargarlo, cuando el puente ya está; las de la app se resuelven al abrirla.
#include <psp2/kernel/modulemgr.h>

#include "puente.h"

typedef struct { const PuentePeticion *peticion; int *resultado; } Orden;

int _start(SceSize n, const void *a) __attribute__((weak, alias("module_start")));
int module_start(SceSize n, const void *a) {
    if (n != sizeof(Orden)) return SCE_KERNEL_START_FAILED;
    const Orden *o = a;
    *o->resultado = crunchvitaPuente(o->peticion);
    return SCE_KERNEL_START_NO_RESIDENT;
}
int module_stop(SceSize n, const void *a) { (void)n, (void)a; return SCE_KERNEL_STOP_SUCCESS; }
