# Cómo colaborar

[English](CONTRIBUTING.md) · **Español** · [Português](CONTRIBUTING.pt-BR.md)

Puedes probar en otras consolas (3.65, PS TV, PS Vita 1000), [avisar de problemas](https://github.com/vitaenterprise/crunchvita/issues), mejorar las traducciones o enviar código.
Para cambios grandes, abre antes un issue.

## Dónde está cada cosa

| Ruta | Qué es |
|---|---|
| `src/ui/` | Pantallas, teclado y táctil |
| `src/api/` | API de Crunchyroll, catálogo, errores, traducciones (`textos.cpp`) y descarga del módulo de Widevine |
| `src/ver/` | Reproductor |
| `cdm/`, `kernel/` | [Anfitrión del módulo](cdm/README.md) y [puente de kernel](kernel/README.md) |
| `motor/` | Red, JSON, MP4 e hilos, basado en VivoTube |
| `tests/` | Pruebas en el PC: `sh tests/run.sh` |
| `tools/` | `cdm.py` obtiene el módulo; `imagenes.py` y `letras.py` generan imágenes y letra |

## Reglas

1. **Nada de extraer claves, descargar, guardar vídeo ni saltarse una licencia.** Esas aportaciones no se aceptan.
2. **Nunca bloquees el hilo principal**, el que dibuja. Red, archivos, JSON y el módulo van en otros hilos.
3. **Prueba el vídeo y el módulo en una consola real.** Que compile no basta, y los emuladores no cargan plugins de kernel.
4. **Todo funciona solo con botones y solo con el dedo.**
5. **Todo texto visible usa `T("…")`** y tiene su fila en `src/api/textos.cpp`, en los tres idiomas.
6. **Nada de archivos de Sony ni de Google, tokens ni datos personales.** El código copiado debe ser compatible con MIT y constar en `NOTICE`.

Un pull request aceptado puede entrar como un commit nuevo que te cita. Lo que aportes usa la [licencia MIT](LICENSE).
