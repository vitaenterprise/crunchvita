@ Entrada de las llamadas svc. Va delante del manejador del kernel, así que pasa por aquí cada llamada de cada proceso:
@ mira si viene del código registrado y, si no, sigue con el del kernel sin haber cambiado nada.
@
@ Al entrar: modo supervisor, interrupciones desactivadas, r0-r12 del usuario, lr = dirección de vuelta, SPSR = su estado.
@ Debajo de sp hay sitio libre; el manejador del kernel también lo usa. Datos: wiki.henkaku.xyz/vita/SceExcpmgr y
@ PSP2Modules de Princess-of-Sleeping (MIT), solo como documentación.
    .arch armv7-a
    .cpu cortex-a9
    .syntax unified
    .arm
    .text
    .align 3

    .global puente_entrada
    .type puente_entrada, %function
puente_entrada:
    .word 0                         @ aquí escribe el kernel la dirección del manejador siguiente
    .word 0
    stmdb   sp, {r0-r3}
    ldr     r0, =puente_estado
    ldr     r1, [r0, #0]            @ inicio
    ldr     r2, [r0, #4]            @ tamaño; 0 si está apagado
    sub     r1, lr, r1
    cmp     r1, r2
    bhs     1f
    mrc     p15, 0, r1, c2, c0, 1   @ TTBR1: distinto en cada proceso
    ldr     r2, [r0, #8]
    cmp     r1, r2
    bne     1f
    mrs     r2, spsr
    and     r3, r2, #0x1F
    cmp     r3, #0x10               @ modo usuario
    bne     1f

    @ Es nuestra: volver al usuario, pero a su puerta, con la dirección de vuelta guardada en [sp - 8].
    ldr     r3, [r0, #12]
    tst     r2, #0x20
    orrne   r1, lr, #1              @ venía de Thumb
    moveq   r1, lr
    bic     r2, r2, #0x20           @ la puerta es ARM
    bic     r2, r2, #0x06000000     @ fuera de cualquier bloque IT
    bic     r2, r2, #0x0000FC00
    msr     spsr_cxsf, r2
    mov     lr, r3
    cps     #0x1F                   @ modo sistema: su sp es el del usuario
    sub     r2, sp, #8
    strt    r1, [r2]                @ con los permisos del usuario
    cps     #0x13
    ldmdb   sp, {r0-r3}
    clrex
    movs    pc, lr

1:  ldr     r0, puente_entrada
    add     r0, r0, #8              @ conserva el bit de Thumb
    str     r0, [sp, #-20]
    ldmdb   sp, {r0-r3}
    ldr     pc, [sp, #-20]
    .ltorg
