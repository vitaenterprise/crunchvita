// Lo que hace falta de un manifiesto DASH de Crunchyroll: SegmentBase, un archivo por calidad y pssh de Widevine.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cv {

struct Pista {
    bool video = false;
    int ancho = 0, alto = 0;
    int bps = 0;
    std::string codec, url;
    int64_t finIndice = 0;  // último byte de cabecera más índice
};

struct Manifiesto {
    std::vector<Pista> pistas;
    std::string pssh;  // en binario
    // El mejor vídeo H.264 que no pase de esa altura; el más bajo si todos pasan. nullptr si no hay.
    const Pista* video(int altoMaximo) const;
    const Pista* audio() const;
};

bool lee_mpd(const std::string& xml, Manifiesto& m, std::string* error);
bool base64(const std::string& texto, std::string& binario);  // admite espacios; false si no es válido

}  // namespace cv
