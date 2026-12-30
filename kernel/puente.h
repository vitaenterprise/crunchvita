// Puente de kernel: devuelve a la app las llamadas svc de Linux que hace el módulo.
#pragma once
#include <stdint.h>

typedef struct PuentePeticion {
    uint32_t inicio, tamano;  // código cuyas llamadas svc son de Linux; tamaño 0 para apagarlo
    uint32_t puerta;          // función ARM de la app que las atiende; recibe la dirección de vuelta en [sp - 8]
} PuentePeticion;

#ifdef __cplusplus
extern "C" {
#endif
// 0 si va bien. Solo un proceso a la vez; al cerrarse el proceso se apaga solo.
int crunchvitaPuente(const PuentePeticion* p);
#ifdef __cplusplus
}
#endif
