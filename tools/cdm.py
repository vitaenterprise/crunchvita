#!/usr/bin/env python3
"""Gets libwidevinecdm.so (32-bit ARM) for CrunchVita. Works on Windows, Mac and Linux; it only needs Python 3.8 or later.

  python3 cdm.py [FOLDER]    saves it in FOLDER, or in the current one

Then copy it to ux0:data/crunchvita/ on the console, over FTP or USB. The app can also download it by itself.
Español: guarda el archivo en la carpeta indicada; cópialo a ux0:data/crunchvita/. Português: salva o arquivo na pasta; copie para lá.

The module belongs to Google and has its own terms: it is downloaded from Google's servers, not modified and not redistributed. It is inside
an official 1.2 GB ChromeOS recovery image, but only the 8 MB that matter are requested.
"""
import hashlib, locale, os, sys, urllib.request, zlib

IMAGEN = "https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_15509.81.0_bob_recovery_stable-channel_mp-v2.bin.zip"
SHA256 = "f676be06ade5ae6ec35097f2a08bf3d9154f982a38f9d5e482bd273ea889605c"
LARGO = 9460236
# Los mismos que en src/api/modulo.cpp. Zip desde, cuánto, bits del byte anterior, salida que se tira, sitio en el módulo y cuánto.
TROZOS = [
    (312876041, 93204, 7, 96432, 0, 65536),
    (436496643, 108496, 1, 263790, 65536, 65536),
    (436735223, 172169, 0, 64707, 131072, 131072),
    (437282873, 289019, 5, 28264, 262144, 262144),
    (437680703, 541175, 3, 16967, 524288, 524288),
    (446361269, 1053973, 3, 148651, 1048576, 1048576),
    (449426663, 2037631, 3, 12386, 2097152, 2097152),
    (451994281, 3333875, 2, 146465, 4194304, 4194304),
    (457338955, 642683, 0, 29330, 8388608, 1073152),
]

TEXTOS = {
    "en": ("Downloading from Google: {} of {}", "The download is not what was expected. Try again; if it repeats, Google has changed the image.",
           "Done: {}\nCopy it to ux0:data/crunchvita/ on the console.", "Failed: {}", "the server did not send the requested part"),
    "es": ("Descargando de Google: {} de {}", "Lo descargado no es lo esperado. Prueba otra vez; si se repite, Google ha cambiado la imagen.",
           "Listo: {}\nCópialo a ux0:data/crunchvita/ de la consola.", "No se pudo: {}", "el servidor no ha mandado el trozo pedido"),
    "pt": ("Baixando do Google: {} de {}", "O arquivo baixado não é o esperado. Tente de novo; se repetir, o Google mudou a imagem.",
           "Pronto: {}\nCopie para ux0:data/crunchvita/ no console.", "Falhou: {}", "o servidor não enviou a parte pedida"),
}
try:
    locale.setlocale(locale.LC_CTYPE, "")
except locale.Error:
    pass
T = TEXTOS.get((locale.getlocale()[0] or os.environ.get("LANG") or "en")[:2].lower(), TEXTOS["en"])


def baja(desde, cuanto):
    r = urllib.request.Request(IMAGEN, headers={"Range": f"bytes={desde}-{desde + cuanto - 1}"})
    with urllib.request.urlopen(r, timeout=60) as e:
        d = e.read(cuanto + 1) if e.status == 206 else b""
    if len(d) != cuanto:
        raise OSError(T[4])
    return d


def relleno(n):
    """Bloques deflate válidos que acaban en el bit n de un byte y dejan 32 KB de ceros detrás. Devuelve bits, cuántos y lo que producen."""
    v = largo = sale = 0
    def pon(x, bits):
        nonlocal v, largo
        v |= x << largo
        largo += bits
    if n % 2:  # el único código de largo impar: un literal de 9 bits. Detrás, 32768 ceros de 8 bits
        pon(0b010, 3), pon(int(f"{456:09b}"[::-1], 2), 9)
        pon(int.from_bytes(b"\x0c" * 32768, "little"), 8 * 32768), pon(0, 7)
        sale = 32769
    while largo % 8 != n:
        pon(0b010, 10)  # bloque vacío
    return v, largo, sale


def extrae(d, bits, tira, cuanto):
    if bits:  # el bloque empieza a mitad del primer byte, y no se puede correr: los bloques sin comprimir van alineados
        v, largo, sale = relleno(8 - bits)
        v |= d[0] >> (8 - bits) << largo
        d, tira = v.to_bytes(largo // 8 + 1, "little") + d[1:], tira + sale
    return zlib.decompressobj(-15, zdict=bytes(32768)).decompress(d, tira + cuanto)[tira:]


def main(carpeta):
    so = bytearray()
    for i, (zip_, lee, bits, tira, sitio, cuanto) in enumerate(TROZOS):
        print("\r" + T[0].format(i + 1, len(TROZOS)), end="", flush=True)
        so[sitio:sitio + cuanto] = extrae(baja(zip_ - bool(bits), lee + bool(bits)), bits, tira, cuanto)
    print()
    del so[LARGO:]
    if hashlib.sha256(so).hexdigest() != SHA256:
        sys.exit(T[1])
    os.makedirs(carpeta, exist_ok=True)
    ruta = os.path.abspath(os.path.join(carpeta, "libwidevinecdm.so"))
    with open(ruta, "wb") as f:
        f.write(so)
    print(T[2].format(ruta))


if __name__ == "__main__":
    if len(sys.argv) > 2 or "-h" in sys.argv or "--help" in sys.argv:
        sys.exit(__doc__)
    try:
        main(sys.argv[1] if len(sys.argv) == 2 else ".")
    except (OSError, zlib.error) as e:
        sys.exit("\n" + T[3].format(e))
