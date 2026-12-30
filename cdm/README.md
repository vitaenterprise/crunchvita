# CDM host

Loads Google's `libwidevinecdm.so`, which each user obtains and which is **used unmodified**, with the user's own account.

| File | What it does |
|---|---|
| `elf.cpp`, `zona_vita.cpp` | ELF loader. Code memory comes from `kubridge` |
| `glibc.cpp` | The C library functions the module asks for |
| `svc.cpp`, `svc_vita.cpp` | Direct system calls, with the [kernel bridge](../kernel/README.md) |
| `anfitrion.cpp` | The host: license session, audio decryption and video decoding inside the module |

This project **does not extract keys, does not save decrypted video and does not work around license restrictions**. If the service refuses a
license, the app says so and stops. Contributions that change this will not be accepted.

Written from public documentation: the ELF and ARM ABI specifications, Chromium's CDM interface (BSD) and TheFlow's `so_util` (MIT).
