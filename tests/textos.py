"""Todo texto marcado con T("...") o N_("...") tiene que estar en src/api/textos.cpp, en los tres idiomas y con los mismos %."""
import glob, os, re
r = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src")
lit = r'"((?:[^"\\]|\\.)*)"'
tabla = open(os.path.join(r, "api/textos.cpp"), encoding="utf-8").read()
filas = re.findall(rf"^    \{{{lit}, {lit}, {lit}\}},", tabla, re.M)
assert len(filas) > 150
claves = [f[0] for f in filas]
assert len(set(claves)) == len(claves), [c for c in claves if claves.count(c) > 1]
for f in filas:
    assert all(f) and len({tuple(re.findall(r"%[a-z]", x)) for x in f}) == 1, f
usados = set()
for p in glob.glob(os.path.join(r, "**", "*.[ch]*"), recursive=True):
    s = re.sub(r"^\s*(//|#define).*$", "", open(p, encoding="utf-8").read(), flags=re.M)
    usados |= set(re.findall(rf"\b(?:T|N_)\({lit}\)", s))
faltan = usados - set(claves)
assert not faltan, f"sin traducir: {faltan}"
sobran = [c for c in claves if c not in usados]
assert not sobran, f"sin usar: {sobran}"
print("textos: bien")
