# Contributing

**English** · [Español](CONTRIBUTING.es.md) · [Português](CONTRIBUTING.pt-BR.md)

You can test on other consoles (3.65, PS TV, PS Vita 1000), [report problems](https://github.com/vitaenterprise/crunchvita/issues), improve translations or send code. Code and
comments are in Spanish; issues and pull requests can be in any of the three languages. For big changes, open an issue first.

## Where things are

| Path | What it is |
|---|---|
| `src/ui/` | Screens, keyboard and touch |
| `src/api/` | Crunchyroll API, catalogue, errors, translations (`textos.cpp`) and Widevine module download |
| `src/ver/` | Player |
| `cdm/`, `kernel/` | [Module host](cdm/README.md) and [kernel bridge](kernel/README.md) |
| `motor/` | Network, JSON, MP4 and threads, based on VivoTube |
| `tests/` | Tests on the PC: `sh tests/run.sh` |
| `tools/` | `cdm.py` gets the module; `imagenes.py` and `letras.py` generate images and fonts |

## Rules

1. **No key extraction, downloads, saved video or ways around a license.** Such contributions are not accepted.
2. **Never block the main thread**, the one that draws. Network, files, JSON and the module go on other threads.
3. **Test video and the module on a real console.** Compiling is not enough, and emulators do not load kernel plugins.
4. **Everything works with buttons alone and with touch alone.**
5. **All visible text uses `T("…")`** and has its row in `src/api/textos.cpp`, in the three languages.
6. **No Sony or Google files, tokens or personal data.** Copied code must be compatible with MIT and listed in `NOTICE`.

An accepted pull request may land as a new commit that credits you. Contributions use the [MIT license](LICENSE).
