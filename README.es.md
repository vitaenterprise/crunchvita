<div align="center">

<h1><img src="docs/media/logo.png" alt="CrunchVita" width="560"></h1>

**Tu anime, como en casa en la PS Vita. App nativa, con botones o táctil y tu propia cuenta de Crunchyroll.**

[![CI](https://img.shields.io/github/actions/workflow/status/vitaenterprise/crunchvita/ci.yml?branch=main&label=CI)](https://github.com/vitaenterprise/crunchvita/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/vitaenterprise/crunchvita?include_prereleases)](https://github.com/vitaenterprise/crunchvita/releases)
[![Downloads](https://img.shields.io/github/downloads/vitaenterprise/crunchvita/total)](https://github.com/vitaenterprise/crunchvita/releases)
[![License](https://img.shields.io/badge/license-MIT-F23A6B.svg)](LICENSE)
[![PS Vita](https://img.shields.io/badge/PS%20Vita-HENkaku%20%7C%20Ens%C5%8D-3A1425)](#instalar)

[English](README.md) · Español · [Português](README.pt-BR.md)

<img src="docs/media/hero.es.jpg" alt="CrunchVita en una consola portátil, con su pantalla de Inicio" width="800">

[**Descargar el VPK**](https://github.com/vitaenterprise/crunchvita/releases) · [Instalar](#instalar) · [Controles](#controles) · [Cómo funciona](#cómo-funciona) · [Colaborar](CONTRIBUTING.es.md)

</div>

Un cliente de Crunchyroll no oficial y nativo, hecho para la consola: no es una web metida en una ventana. Tus listas, tus perfiles y
el punto por el que vas en cada episodio son los de tu cuenta.

> **Estado:** beta. Probado en una **PS Vita 2000 con firmware 3.60**. Falta probar el firmware 3.65, PS TV y otros modelos:
> [cuéntanos cómo te va](https://github.com/vitaenterprise/crunchvita/issues).

## Qué ofrece

- **Episodios con subtítulos** a 480p, desde tu propia cuenta.
- **Audio y subtítulos a tu gusto**: se cambian dentro del reproductor.
- **Salta openings, resúmenes y endings**, a mano o solo, y pasa directo al siguiente episodio.
- **Sigue por donde ibas**: el avance y *Mi lista* se guardan en tu cuenta.
- **Perfiles**, con o sin PIN, y uno por defecto si quieres.
- **Entra con un código QR**: la contraseña nunca se escribe en la consola.
- **Búsqueda** con teclado propio y resultados mientras escribes.
- **Botones o táctil**: todo funciona solo con uno de los dos.
- **Accesos en la LiveArea** para seguir viendo, tu lista y buscar.
- **Español, inglés y portugués.**

| Ficha | Búsqueda |
|---|---|
| ![Ficha](docs/media/details.es.jpg) | ![Búsqueda](docs/media/keyboard.es.jpg) |
| **Primera vez** | **Ajustes** |
| ![Primera vez](docs/media/setup.es.jpg) | ![Ajustes](docs/media/settings.es.jpg) |

## Instalar

Necesitas una consola con HENkaku o Ensō y una cuenta de Crunchyroll con acceso a lo que quieras ver.

1. En los ajustes de HENkaku, activa **Enable Unsafe Homebrew**.
2. Descarga [kubridge.skprx](https://github.com/bythos14/kubridge/releases), cópialo a `ur0:tai/`, añade la línea `ur0:tai/kubridge.skprx` debajo de `*KERNEL` en
   `ur0:tai/config.txt` y reinicia la consola.
3. Descarga el VPK de [Releases](https://github.com/vitaenterprise/crunchvita/releases), cópialo a la consola e instálalo con VitaShell.
4. Abre CrunchVita. Comprueba lo anterior y ofrece bajar el **módulo de Widevine** (8 MB) de los servidores de Google.
5. Escanea el código QR con el móvil, o entra en `crunchyroll.com/activate` y escribe el código de la pantalla.

El módulo de Widevine es de Google y **no va incluido**. Si prefieres un PC, ejecuta `python3 tools/cdm.py` y copia `libwidevinecdm.so` a
`ux0:data/crunchvita/`.

Para actualizar, instala la versión nueva encima. La sesión y los ajustes se conservan.

## Controles

| Para | Pulsa |
|---|---|
| Cambiar de sección | L y R |
| Abrir o aceptar | ✕ |
| Buscar | △ |
| Actualizar | START |
| Volver | ○ |
| **En el reproductor:** pausar | ✕ o START |
| Saltar 10 s | Izquierda y derecha |
| Saltar 85 s, lo que dura un opening | L y R |
| Saltar opening o ending | △ |
| Episodio siguiente | □ |
| Audio y subtítulos | SELECT |

El pie de la pantalla siempre dice qué hace cada botón. En las consolas que aceptan con ○, ✕ y ○ se intercambian.

## Cómo funciona

```text
Crunchyroll ── HTTPS ──▶ CrunchVita ── vídeo cifrado ──▶ módulo Widevine de Google (sin modificar)
                             ▲                                       │
                             └──── imagen y sonido, en memoria ──────┘
                                                                     │ llamadas de Linux
                                       kubridge + un puente de kernel pequeño (kernel/)
```

La Vita no tiene Widevine propio. CrunchVita carga el módulo de Linux ARM, le da las funciones del sistema que espera y pide a Crunchyroll
una licencia con tu cuenta, como cualquier otro reproductor. El vídeo lo decodifica el procesador, dentro del módulo. Más detalles, en inglés, en
[cdm/](cdm/README.md) y [kernel/](kernel/README.md).

## Límites

- Sin descargas, sin extraer claves y sin guardar vídeo, a propósito. No desbloquea nada que tu plan no incluya.
- 480p. 720p va demasiado justo para el procesador de la consola.
- Crunchyroll puede cambiar su API privada sin avisar: los vídeos pueden dejar de funcionar hasta que salga una actualización.
- Usar una app no oficial puede ir contra las condiciones de Crunchyroll. Úsala bajo tu responsabilidad.

## Si algo falla

| Pasa esto | Prueba |
|---|---|
| Pide el permiso o kubridge | Repite los pasos 1 y 2 y reinicia la consola |
| Demasiados aparatos | Deja de ver en otro aparato y prueba otra vez |
| No carga nada y habla de la fecha | Pon bien la fecha y la hora de la consola |
| Sin conexión | Mira el wifi: la app lo intenta sola cuando vuelve |
| Se cierra sola | Copia `ux0:data/crunchvita/log.txt` antes de abrirla otra vez y [avisa aquí](https://github.com/vitaenterprise/crunchvita/issues) |

## Privacidad

Sin telemetría y sin servidores nuestros. La app habla con Crunchyroll, con Google para el módulo de Widevine y con GitHub para los datos
públicos de cliente que necesita al entrar. Tu sesión se queda en `ux0:data/crunchvita/sesion.json`: **no compartas nunca ese archivo**.
El registro no guarda títulos, búsquedas, códigos ni datos de la cuenta, pero léelo antes de compartirlo.

## Compilar

```bash
git clone https://github.com/vitaenterprise/crunchvita.git && cd crunchvita
tools/setup-vitasdk.sh "$HOME/vitasdk"      # solo una vez; Linux
export VITASDK="$HOME/vitasdk" PATH="$HOME/vitasdk/bin:$PATH"
cmake -S . -B build && make -C build        # build/crunchvita.vpk
sh tests/run.sh                             # pruebas en el PC
```

Para colaborar: [CONTRIBUTING.es.md](CONTRIBUTING.es.md).

## Agradecimientos

CrunchVita existe porque otros llegaron antes:

- **[Breezyslasher](https://github.com/Breezyslasher)**, que hizo funcionar Widevine en la Vita con [VitaSurf](https://github.com/Breezyslasher/VitaSurf) y añadió InputStream Adaptive con Widevine a Kodi para Vita. Su trabajo
  y sus notas públicas demostraron que era posible.
- **[SilverCrow2323](https://github.com/SilverCrow2323)**, por llevar [Kodi](https://github.com/SilverCrow2323/kodi-vita) a la Vita.
- **[bythos14](https://github.com/bythos14/kubridge)** y **[TheFloW](https://github.com/TheOfficialFloW)**, por kubridge y so_util: la forma de cargar código de Linux en la Vita.
- **[VivoTube](https://github.com/hamburger101/VivoTube)** y **[YouVita](https://github.com/vitaenterprise/youvita)**, por el motor de red, MP4 e interfaz.
- **[crunchy-labs](https://github.com/crunchy-labs)** y **[Crunchyroll-Plus](https://github.com/Crunchyroll-Plus/crunchyroll-docs)**, por documentar la API.
- **[Princess-of-Sleeping](https://github.com/Princess-of-Sleeping)** y la **[wiki de HENkaku](https://wiki.henkaku.xyz)**, por lo que se sabe del kernel.
- **[VitaSDK](https://vitasdk.org)**, **[taiHEN](https://github.com/yifanlu/taiHEN)** y **[vita2d](https://github.com/xerpi/libvita2d)**, la base de todo, y [vitacompanion](https://github.com/devnoname120/vitacompanion), usado en las pruebas.

## Licencia

[MIT](LICENSE). Otros componentes: [NOTICE](NOTICE). No incluye código de VitaSurf ni de Kodi.

Sin relación con Crunchyroll, Sony ni Google. Los títulos y las ilustraciones de las capturas son de sus dueños.
