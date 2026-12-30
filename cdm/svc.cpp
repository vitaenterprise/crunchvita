#include "svc.h"

#include "glibc.h"

namespace cdm {

// r: r0-r12 del módulo, como en Linux: número en r7, argumentos en r0-r5, resultado o -error en r0.
extern "C" __attribute__((used)) void cdm_atiende(uint32_t* r) {
    r[0] = (uint32_t)linux_llama(r[7], r[0], r[1], r[2], r[3], r[4], r[5]);
}

extern "C" __attribute__((naked, target("arm"))) void cdm_puerta() {
    asm volatile(
        ".fpu neon\n\t"
        "sub sp, sp, #8\n\t"            // la dirección de vuelta queda a salvo en [sp]
        "push {r0-r12, lr}\n\t"
        "mrs r4, apsr\n\t"
        "vmrs r5, fpscr\n\t"
        "mov r6, sp\n\t"
        "bic sp, sp, #7\n\t"            // el módulo llama con la pila a 4 bytes
        "vpush {d0-d7}\n\t"
        "vpush {d16-d31}\n\t"
        "mov r0, r6\n\t"
        "bl cdm_atiende\n\t"
        "vpop {d16-d31}\n\t"
        "vpop {d0-d7}\n\t"
        "mov sp, r6\n\t"
        "vmsr fpscr, r5\n\t"
        "msr apsr_nzcvqg, r4\n\t"
        "pop {r0-r12, lr}\n\t"
        "ldr pc, [sp], #8\n\t");
}

}  // namespace cdm
