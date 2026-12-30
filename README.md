<div align="center">

<h1><img src="docs/media/logo.png" alt="CrunchVita" width="560"></h1>

**Your anime, at home on the PS Vita. Native app, buttons or touch, your own Crunchyroll account.**

[![CI](https://img.shields.io/github/actions/workflow/status/vitaenterprise/crunchvita/ci.yml?branch=main&label=CI)](https://github.com/vitaenterprise/crunchvita/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/vitaenterprise/crunchvita?include_prereleases)](https://github.com/vitaenterprise/crunchvita/releases)
[![Downloads](https://img.shields.io/github/downloads/vitaenterprise/crunchvita/total)](https://github.com/vitaenterprise/crunchvita/releases)
[![License](https://img.shields.io/badge/license-MIT-F23A6B.svg)](LICENSE)
[![PS Vita](https://img.shields.io/badge/PS%20Vita-HENkaku%20%7C%20Ens%C5%8D-3A1425)](#install)

English · [Español](README.es.md) · [Português](README.pt-BR.md)

<img src="docs/media/hero.jpg" alt="CrunchVita running on a handheld console, showing its Home screen" width="800">

[**Download the VPK**](https://github.com/vitaenterprise/crunchvita/releases) · [Install](#install) · [Controls](#controls) · [How it works](#how-it-works) · [Contribute](CONTRIBUTING.md)

</div>

An unofficial, native Crunchyroll client built for the console, not a web page in a window. Your lists, your profiles and your place in
each episode are the ones in your account.

> **Status:** beta. Tested on a **PS Vita 2000 with firmware 3.60**. Firmware 3.65, PS TV and other models need testing:
> [tell us how it goes](https://github.com/vitaenterprise/crunchvita/issues).

## Features

- **Episodes with subtitles** at 480p, streamed from your own account.
- **Audio and subtitles your way**: change them inside the player.
- **Skip openings, recaps and endings**, by hand or automatically, and go straight to the next episode.
- **Pick up where you left off**: progress and *My list* are kept in your account.
- **Profiles**, with or without PIN, and a default one if you want.
- **Sign in with a QR code**: your password is never typed on the console.
- **Search** with its own keyboard and results as you type.
- **Buttons or touch**: everything works with either one alone.
- **LiveArea shortcuts** to keep watching, your list and search.
- **English, Spanish and Portuguese.**

| Series | Search |
|---|---|
| ![Series](docs/media/details.jpg) | ![Search](docs/media/keyboard.jpg) |
| **First-time setup** | **Settings** |
| ![First-time setup](docs/media/setup.jpg) | ![Settings](docs/media/settings.jpg) |

## Install

You need a console with HENkaku or Ensō and a Crunchyroll account with access to what you want to watch.

1. In HENkaku Settings, turn on **Enable Unsafe Homebrew**.
2. Download [kubridge.skprx](https://github.com/bythos14/kubridge/releases), copy it to `ur0:tai/`, add the line `ur0:tai/kubridge.skprx` under `*KERNEL` in
   `ur0:tai/config.txt`, and restart the console.
3. Download the VPK from [Releases](https://github.com/vitaenterprise/crunchvita/releases), copy it to the console and install it with VitaShell.
4. Open CrunchVita. It checks the steps above and offers to download the **Widevine module** (8 MB) from Google's servers.
5. Scan the QR code with your phone, or go to `crunchyroll.com/activate` and type the code on the screen.

The Widevine module is Google's and is **not included**. If you prefer a PC, run `python3 tools/cdm.py` and copy `libwidevinecdm.so` to
`ux0:data/crunchvita/`.

To update, install the new version over the old one. Your session and settings are kept.

## Controls

| To | Press |
|---|---|
| Change section | L and R |
| Open or accept | ✕ |
| Search | △ |
| Refresh | START |
| Go back | ○ |
| **In the player:** pause | ✕ or START |
| Jump 10 s | Left and right |
| Jump 85 s, the length of an opening | L and R |
| Skip opening or ending | △ |
| Next episode | □ |
| Audio and subtitles | SELECT |

The bottom of the screen always shows what each button does. On consoles that accept with ○, ✕ and ○ are swapped.

## How it works

```text
Crunchyroll ── HTTPS ──▶ CrunchVita ── encrypted video ──▶ Google's Widevine module (unmodified)
                             ▲                                         │
                             └──── picture and sound, in memory ───────┘
                                                                       │ Linux calls
                                              kubridge + a small kernel bridge (kernel/)
```

The Vita has no Widevine of its own. CrunchVita loads the Linux ARM module, provides the system functions it expects and asks Crunchyroll
for a license with your account, as any other player does. Video is decoded by the processor inside the module. Details in
[cdm/](cdm/README.md) and [kernel/](kernel/README.md).

## Limits

- No downloads, no key extraction and no saving video, by design. It does not unlock anything your plan does not include.
- 480p. 720p is too tight for the console's processor.
- Crunchyroll can change its private API without notice: videos may stop working until an update comes out.
- Using an unofficial app may go against Crunchyroll's terms. Use it at your own risk.

## If something goes wrong

| This happens | Try this |
|---|---|
| Asks for permission or kubridge | Repeat steps 1 and 2 and restart the console |
| Too many devices | Stop watching on another device and try again |
| Nothing loads and it mentions the date | Set the console's date and time |
| No connection | Check the Wi‑Fi: the app tries again by itself when it returns |
| It closes by itself | Copy `ux0:data/crunchvita/log.txt` before opening it again and [report it](https://github.com/vitaenterprise/crunchvita/issues) |

## Privacy

No telemetry and no server of ours. The app talks to Crunchyroll, to Google for the Widevine module, and to GitHub for the public client
data it needs to sign in. Your session stays in `ux0:data/crunchvita/sesion.json`: **never share that file**. The log leaves out
titles, searches, codes and account data, but read it before sharing it.

## Build

```bash
git clone https://github.com/vitaenterprise/crunchvita.git && cd crunchvita
tools/setup-vitasdk.sh "$HOME/vitasdk"      # once; Linux
export VITASDK="$HOME/vitasdk" PATH="$HOME/vitasdk/bin:$PATH"
cmake -S . -B build && make -C build        # build/crunchvita.vpk
sh tests/run.sh                             # tests on the PC
```

To contribute, see [CONTRIBUTING.md](CONTRIBUTING.md).

## Thanks

CrunchVita exists because others went first:

- **[Breezyslasher](https://github.com/Breezyslasher)**, who got Widevine working on the Vita in [VitaSurf](https://github.com/Breezyslasher/VitaSurf) and added InputStream Adaptive with Widevine to Kodi for Vita. That
  work and its public notes proved this was possible.
- **[SilverCrow2323](https://github.com/SilverCrow2323)**, for the port of [Kodi](https://github.com/SilverCrow2323/kodi-vita) to the Vita.
- **[bythos14](https://github.com/bythos14/kubridge)** and **[TheFloW](https://github.com/TheOfficialFloW)**, for kubridge and so_util: the way to load Linux code on the Vita.
- **[VivoTube](https://github.com/hamburger101/VivoTube)** and **[YouVita](https://github.com/vitaenterprise/youvita)**, for the network, MP4 and interface engine.
- **[crunchy-labs](https://github.com/crunchy-labs)** and **[Crunchyroll-Plus](https://github.com/Crunchyroll-Plus/crunchyroll-docs)**, for documenting the API.
- **[Princess-of-Sleeping](https://github.com/Princess-of-Sleeping)** and the **[HENkaku wiki](https://wiki.henkaku.xyz)**, for the knowledge about the kernel.
- **[VitaSDK](https://vitasdk.org)**, **[taiHEN](https://github.com/yifanlu/taiHEN)** and **[vita2d](https://github.com/xerpi/libvita2d)**, the base of all of it, and [vitacompanion](https://github.com/devnoname120/vitacompanion), used in testing.

## License

[MIT](LICENSE). Other components: [NOTICE](NOTICE). No code from VitaSurf or Kodi is included.

Not affiliated with Crunchyroll, Sony or Google. Series titles and artwork in the screenshots belong to their owners.
