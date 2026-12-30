"""La tabla de la descarga del módulo está en la app y en tools/cdm.py: tienen que ser iguales y cubrir el archivo entero."""
import os, re, sys
r = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(r, "tools"))
import cdm
s = open(os.path.join(r, "src/api/modulo.cpp"), encoding="utf-8").read()
app = [tuple(map(int, t.split(","))) for t in re.findall(r"^    \{([\d, ]+)\},$", s, re.M)]
assert app == cdm.TROZOS and cdm.IMAGEN in s and cdm.SHA256 in s and str(cdm.LARGO) in s, "no coinciden"
fin = 0
for t in app:
    assert t[4] == fin
    fin += t[5]
assert cdm.LARGO <= fin <= cdm.LARGO + 4096
print("trozos: bien")
