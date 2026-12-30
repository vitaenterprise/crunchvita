# Kernel bridge

The CDM is a Linux ARM library and makes about 750 direct Linux system calls (`svc 0`, number in `r7`). The Vita uses the same instruction with the
number in `r12`. The bridge tells them apart by return address and process (TTBR1) and hands the first kind back to the app. Every other
call goes on to the kernel's own handler, unchanged.

| File | What it does |
|---|---|
| `entrada.S` | First SVC handler. **Every call of every process** goes through it: review any change instruction by instruction |
| `puente.c` → `puente.skprx` | Registers the entry and keeps which code range to serve. One process only; it turns off when the app closes |
| `orden.c` → `orden.suprx` | Carries the app's request to the bridge and unloads |
| `../cdm/svc.cpp` | The gate, inside the app: saves the registers, answers the call with `glibc.cpp` and returns |

- The app loads it with taiHEN from its own folder. **Never add it to `config.txt`:** if something fails, a restart is enough to remove it.
- Once loaded it stays until the console restarts, because it is part of the handler chain. It does nothing while the app is closed.
- After registering, it checks that `SceKernelIntrMgr` comes next; otherwise it refuses to work.
- Tested on a PS Vita 2000 with 3.60 and Ensō. 3.65 is untested.

Written from public documentation: [SceExcpmgr](https://wiki.henkaku.xyz/vita/SceExcpmgr), the VitaSDK headers and, to learn the stack and registers on
entry, `svc_handler.S` of PSP2Modules (Princess-of-Sleeping, MIT). No code was copied.
