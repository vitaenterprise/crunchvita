#!/usr/bin/env python3
"""Crea assets/letras/ a partir de Archivo (OFL), la variable de Google Fonts. Necesita fonttools.
  python3 tools/letras.py Archivo.ttf"""
import os
import sys

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

SALIDA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../assets/letras")
# Alfabeto latino y puntuación; lo demás (japonés, símbolos) lo ponen las letras de la consola.
LETRAS = [*range(0x20, 0x250), *range(0x1E00, 0x1F00), *range(0x2010, 0x2060), *range(0x20A0, 0x20C0), 0x2122]
for nombre, peso, ancho in (("normal", 400, 100), ("media", 650, 100), ("titulo", 800, 125)):
    f = instancer.instantiateVariableFont(TTFont(sys.argv[1]), {"wght": peso, "wdth": ancho})
    o = subset.Options(layout_features=["kern", "mark", "mkmk", "ccmp", "locl"], hinting=False, name_IDs=["*"])
    s = subset.Subsetter(o)
    s.populate(unicodes=LETRAS)
    s.subset(f)
    # El espacio de Archivo es estrecho y a 13-16 px casi desaparece.
    if nombre != "titulo":
        a, l = f["hmtx"]["space"]
        f["hmtx"]["space"] = (round(a * 1.35), l)
    f.save(os.path.join(SALIDA, nombre + ".ttf"))
