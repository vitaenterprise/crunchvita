#!/usr/bin/env python3
"""Dibuja con Chrome el icono y la LiveArea. La Vita solo acepta PNG de 8 bits con paleta.
Los botones se recortan con el fondo incluido: así las esquinas redondeadas no necesitan transparencia."""
import os, subprocess, tempfile
from PIL import Image

SYS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "sce_sys")
# Marca «Mordisco»: la luna es la C de Crunch, con un bocado y las migas hechas estrellas.
CIELO = '<rect width="128" height="128" fill="url(#cielo)"/>'
ICONO = '''<g fill="#fff"><circle cx="104" cy="30" r="1.6" opacity=".8"/><circle cx="112" cy="58" r="1.2" opacity=".6"/><circle cx="100" cy="100" r="1.5" opacity=".6"/><circle cx="76" cy="14" r="1.2" opacity=".6"/></g>
<mask id="luna"><rect width="128" height="128" fill="#000"/><circle cx="64" cy="66" r="44" fill="#fff"/>
<g fill="#000"><circle cx="82" cy="62" r="29"/><circle cx="23" cy="47" r="9"/><circle cx="33" cy="35" r="9.500"/><circle cx="46" cy="25" r="9"/></g></mask>
<g mask="url(#luna)"><rect width="128" height="128" fill="#EEF1FF"/><circle cx="82" cy="66" r="46" fill="none" stroke="#C9D0F5" stroke-width="7" opacity=".55"/>
<g fill="#B4BDEB"><circle cx="37" cy="68" r="5.500"/><circle cx="48" cy="88" r="4"/><circle cx="66" cy="100" r="5"/><circle cx="49" cy="49" r="3"/></g></g>
<g fill="#EEF1FF"><circle cx="19" cy="31" r="3.200"/><circle cx="29" cy="20" r="2.400"/><circle cx="13" cy="43" r="1.900"/></g>'''
DEFS = '''<svg style="position:absolute;width:0;height:0"><defs>
<linearGradient id="cielo" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#0F1013"/><stop offset="1" stop-color="#3A1425"/></linearGradient>
<linearGradient id="noche" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#0F1013"/><stop offset="1" stop-color="#3A1425"/></linearGradient><symbol id="icono" viewBox="0 0 128 128">%s</symbol><symbol id="sola" viewBox="0 0 128 128">%s</symbol></defs></svg>''' % (CIELO + ICONO, ICONO.split("</g>\n", 1)[1])
COLINAS = '''<path d="M0 330Q190 250 400 318T840 280V500H0Z" fill="#24121A"/><path d="M0 400Q260 330 520 392T840 372V500H0Z" fill="#180E13"/>'''
PUNTOS = "".join(f'<circle cx="{(i * 197 + 31) % 840}" cy="{(i * 89 + 17) % 250}" r="{1 + i % 3 * .5}" fill="#fff" opacity="{.35 + i % 4 * .15}"/>' for i in range(46))
TEXTOS = {"es": ["Seguir viendo", "Mi lista", "Buscar"], "en": ["Continue", "My list", "Search"],
          "pt": ["Continuar", "Minha lista", "Buscar"]}
DIBUJOS = ['<path d="M4 12a8 8 0 1 0 2.600-5.900M4 4v4h4"/><path d="M10 9v6l5-3z" fill="#F23A6B"/>',
           '<path d="M6 3h12v18l-6-4.500L6 21z"/><path d="M12 7v6M9 10h6"/>',
           '<circle cx="10.500" cy="10.500" r="6.500"/><path d="M15.500 15.500L21 21"/>']
SITIOS = [("seguir", 10), ("lista", 300), ("buscar", 590)]


def foto(cuerpo, w, h, d, n, alfa=False):
    f, p = os.path.join(d, n + ".html"), os.path.join(d, n + ".png")
    estilo = '''@font-face{font-family:Archivo;font-weight:400;src:url(LETRAS/normal.ttf)}@font-face{font-family:Archivo;font-weight:600;src:url(LETRAS/media.ttf)}@font-face{font-family:Archivo;font-weight:800;src:url(LETRAS/titulo.ttf)}
body{margin:0;background:%s;color:#EEF0FA;font-family:"Archivo","Noto Sans",sans-serif;overflow:hidden}div,.a{position:absolute}
.b{top:329px;width:240px;height:124px;border-radius:14px;background:#0F1013;opacity:.92;box-sizing:border-box;border:1.500px solid #F23A6B66;text-align:center}
.b svg{margin-top:16px}.b p{margin:4px 0;font-size:21px;font-weight:600}''' % ("transparent" if alfa else "#0F1013")
    estilo = estilo.replace("LETRAS", "file://" + os.path.abspath(os.path.join(SYS, "../assets/letras")))
    with open(f, "w") as s:
        s.write(f'<!doctype html><meta charset="utf-8"><style>{estilo}</style>{DEFS}{cuerpo}')
    subprocess.run(["google-chrome", "--headless=new", "--allow-file-access-from-files", f"--user-data-dir={d}/p", "--hide-scrollbars", "--default-background-color=00000000", f"--window-size={w},{h}",
                    f"--screenshot={p}", "file://" + f], check=True, stderr=subprocess.DEVNULL, timeout=60)
    return Image.open(p).convert("RGBA" if alfa else "RGB").crop((0, 0, w, h))


def icono(x, y, t, r=0):
    return f'<svg class="a" style="left:{x}px;top:{y}px;border-radius:{r}px" width="{t}" height="{t}"><use href="#icono"/></svg>'


def fondo():
    return f'<svg class="a" width="840" height="500"><rect width="840" height="500" fill="url(#noche)"/>{PUNTOS}{COLINAS}</svg>' + icono(32, 112, 72, 36) + \
        '<div style="left:114px;top:130px;font-size:23px;font-weight:800">CrunchVita</div>'


def guarda(im, ruta):
    paleta = im.quantize(256, Image.Quantize.MAXCOVERAGE)
    im.quantize(palette=paleta, dither=Image.Dither.FLOYDSTEINBERG).save(os.path.join(SYS, ruta), optimize=True)


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
    f = fondo()
    guarda(foto(f, 840, 500, d, "fondo"), "livearea/contents/bg0.png")  # los botones los pone la consola encima
    for l, t in TEXTOS.items():
        b = "".join(f'<div class="b" style="left:{x}px"><svg width="48" height="48" viewBox="0 0 24 24" fill="none" stroke="#F23A6B" stroke-width="1.600" '
                    f'stroke-linecap="round" stroke-linejoin="round">{g}</svg><p>{s}</p></div>' for (_, x), g, s in zip(SITIOS, DIBUJOS, t))
        im = foto(f + b, 840, 500, d, l)
        for q, x in SITIOS:
            guarda(im.crop((x, 329, x + 240, 453)), f"livearea/contents/{q}_{l}.png")
    # La consola pone «Iniciar» en la parte de abajo del botón.
    guarda(foto(f'<svg class="a" width="280" height="158"><rect width="280" height="158" fill="url(#cielo)"/></svg>' + icono(98, 14, 84, 42), 280, 158, d, "s"),
           "livearea/contents/startup.png")
    guarda(foto(icono(0, 0, 128), 500, 128, d, "i").crop((0, 0, 128, 128)), "icon0.png")
    # Dentro de la app va sola, con transparencia: el fondo cambia con cada carátula.
    os.makedirs(os.path.join(SYS, "../assets"), exist_ok=True)
    foto('<svg class="a" width="128" height="128"><use href="#sola"/></svg>', 500, 128, d, "m", True).crop((0, 0, 128, 128)).save(os.path.join(SYS, "../assets/marca.png"), optimize=True)
    # Ondas del fondo: blancas y casi transparentes; la app las tiñe y las mueve despacio.
    ondas = '''<svg class="a" width="960" height="280" viewBox="0 200 960 280"><g fill="#fff"><path opacity=".10" d="M0 300C180 220 300 330 480 320S760 190 960 235V420C760 330 640 400 480 385S160 380 0 400Z"/>
<path opacity=".08" d="M0 330C200 290 320 370 520 340S800 260 960 300V470C760 380 560 440 400 420S140 400 0 430Z"/></g><g fill="none" stroke="#fff"><path opacity=".6" d="M0 300C180 220 300 330 480 320S760 190 960 235"/>
<path opacity=".35" d="M0 330C200 290 320 370 520 340S800 260 960 300"/><path opacity=".2" d="M0 352C240 330 420 330 560 352S820 330 960 350"/></g></svg>'''
    foto(ondas, 960, 280, d, "o", True).save(os.path.join(SYS, "../assets/ondas.png"), optimize=True)
    # Iconos en fila, de 48x48: inicio, buscar, mi lista, ajustes, ver, más, hecho.
    iconos = ['<path d="M3 11l9-8 9 8v10h-6v-7H9v7H3z"/>', '<circle cx="10.5" cy="10.5" r="6.5"/><path d="M15.5 15.5L21 21"/>', '<path d="M6 3h12v18l-6-4.5L6 21z"/>',
              '<path d="M9.93 5.31L10.13 2.28L13.87 2.28L14.07 5.31L15.27 5.81L17.55 3.80L20.20 6.45L18.19 8.73L18.69 9.93L21.72 10.13L21.72 13.87L18.69 14.07L18.19 15.27L20.20 17.55L17.55 20.20L15.27 18.19L14.07 18.69L13.87 21.72L10.13 21.72L9.93 18.69L8.73 18.19L6.45 20.20L3.80 17.55L5.81 15.27L5.31 14.07L2.28 13.87L2.28 10.13L5.31 9.93L5.81 8.73L3.80 6.45L6.45 3.80L8.73 5.81Z"/><circle cx="12" cy="12" r="3"/>',
              '<path d="M7 4.5l12 7.500-12 7.500z" fill="#fff"/>', '<path d="M12 4.500v15M4.500 12h15"/>', '<path d="M4.500 12.500l5 5 10-11"/>']
    fila = "".join(f'<svg class="a" style="left:{i * 48}px;top:0" width="48" height="48" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">{g}</svg>'
                   for i, g in enumerate(iconos))
    foto(fila, 500, 48, d, "ic", True).crop((0, 0, 48 * len(iconos), 48)).save(os.path.join(SYS, "../assets/iconos.png"), optimize=True)
