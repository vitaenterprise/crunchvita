// Prueba el anfitrión con un vídeo público de demostración: licencia del servidor de pruebas de Widevine y descifrado.
// Uso: descifra libwidevinecdm.so archivo.mp4 URL_LICENCIA > vídeo I420 en crudo, o AAC con ADTS
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#include "../../cdm/anfitrion.h"
#include "../../cdm/glibc.h"
#include "../../motor/src/core/fmp4.h"

static std::string lee(const char* p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
static double ahora() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

int main(int c, char** v) {
    if (c < 4) return 2;
    cdm::g_registro = [](const char* l) { fprintf(stderr, "  %s\n", l); };
    cdm::g_falta = [](const char* n) { fprintf(stderr, "  el CDM pide %s\n", n); };
    std::string e, f = lee(v[2]);
    vt::Fmp4Init ini;
    vt::SegmentIndex indice;
    const uint8_t* d = (const uint8_t*)f.data();
    if (!vt::fmp4_parse_init(d, f.size(), ini, &indice, &e)) return fprintf(stderr, "mp4: %s\n", e.c_str()), 1;
    std::vector<vt::Sample> muestras;
    if (!vt::fmp4_parse_fragments(d, f.size(), ini, muestras, &e)) return fprintf(stderr, "mp4: %s\n", e.c_str()), 1;
    const size_t p = f.find("pssh");
    const std::string pssh = f.substr(p - 4, ((uint8_t)f[p - 2] << 8) | (uint8_t)f[p - 1]);

    double t = ahora();
    static cdm::Cdm m;
    if (!m.abre(lee(v[1]), "", &e)) return fprintf(stderr, "abrir: %s\n", e.c_str()), 1;
    fprintf(stderr, "CDM %s abierto en %.1f s\n", m.version().c_str(), ahora() - t);
    t = ahora();
    int vueltas = 0;
    const std::string url = v[3];
    std::string sesion;
    const bool bien = m.sesion(pssh, [&](const std::string& q, std::string& r, std::string* err) {
        vueltas++;
        char a[] = "/tmp/cvXXXXXX";
        const int fd = mkstemp(a);
        if (fd < 0 || write(fd, q.data(), q.size()) != (ssize_t)q.size()) return false;
        close(fd);
        FILE* h = popen(("curl -sSfm 30 --data-binary @" + std::string(a) + " '" + url + "'").c_str(), "r");
        char b[4096];
        for (size_t n; h && (n = fread(b, 1, sizeof b, h)) > 0;) r.append(b, n);
        const int s = h ? pclose(h) : -1;
        unlink(a);
        if (s && err) *err = "el servidor de licencias falló";
        return s == 0;
    }, &sesion, &e);
    if (!bien) return fprintf(stderr, "licencia: %s\n", e.c_str()), 1;
    fprintf(stderr, "licencia en %.1f s, %d mensajes, clave del vídeo: %s\n", ahora() - t, vueltas, m.tieneClave(ini.kid) ? "sí" : "no");

    t = ahora();
    size_t cifradas = 0;
    uint32_t suma = 2166136261u;  // FNV-1a de lo descifrado, para compararlo con el de la consola
    std::vector<uint8_t> claro;
    size_t imagenes = 0;
    auto resume = [&](const uint8_t* p, size_t n) {
        for (size_t i = 0; i < n; i++) suma = (suma ^ p[i]) * 16777619u;
        fwrite(p, 1, n, stdout);
    };
    auto pinta = [&](const cdm::Imagen& g) {
        imagenes++;
        for (int p = 0; p < 3; p++)
            for (int y = 0; y < (p ? g.alto / 2 : g.alto); y++) resume(g.plano[p] + y * g.paso[p], p ? g.ancho / 2 : g.ancho);
    };
    if (ini.isVideo && !m.abreVideo(ini.width, ini.height, ini.sps[0][1], &e)) return fprintf(stderr, "%s\n", e.c_str()), 1;
    for (const vt::Sample& s : muestras) {
        std::vector<vt::Fmp4Subsample> trozos = s.subs;
        cdm::Muestra x;
        x.us = s.pts * 1000000 / ini.timescale;
        if (s.encrypted) x.clave = ini.kid, x.iv = s.iv, cifradas++;
        claro.assign(d + s.offset, d + s.offset + s.size);
        if (ini.isVideo) {
            if (!vt::avcc_to_annexb_in_place(ini, claro.data(), claro.size())) return fprintf(stderr, "NAL rotas\n"), 1;
            if (s.key) {
                std::vector<uint8_t> antes;
                for (auto* ps : {&ini.sps, &ini.pps})
                    for (auto& n : *ps) antes.insert(antes.end(), {0, 0, 0, 1}), antes.insert(antes.end(), n.begin(), n.end());
                claro.insert(claro.begin(), antes.begin(), antes.end());
                if (!trozos.empty()) trozos[0].clear += antes.size();
            }
        }
        x.datos = claro.data(), x.tam = claro.size();
        x.trozos = (const cdm::Trozo*)trozos.data(), x.numTrozos = trozos.size();
        if (ini.isVideo) {
            const auto r = m.decodifica(x, pinta);
            if (r != cdm::Descifrado::Bien && r != cdm::Descifrado::FaltanDatos) return fprintf(stderr, "no se pudo decodificar: %d\n", (int)r), 1;
            continue;
        }
        if (s.encrypted && m.descifra(x, claro.data()) != cdm::Descifrado::Bien) return fprintf(stderr, "no se pudo descifrar\n"), 1;
        uint8_t adts[7];
        vt::make_adts_header(ini, claro.size(), adts);
        fwrite(adts, 1, 7, stdout);
        resume(claro.data(), claro.size());
    }
    if (ini.isVideo) {
        while (m.decodifica(cdm::Muestra(), pinta) == cdm::Descifrado::Bien) {}
        m.cierraVideo();
        fprintf(stderr, "%zu imágenes\n", imagenes);
    }
    fflush(stdout);
    fprintf(stderr, "%zu muestras, %zu cifradas, %.1f s de contenido en %.1f s, suma %08x\n", muestras.size(), cifradas,
            (double)(muestras.back().dts - muestras[0].dts) / ini.timescale, ahora() - t, suma);
    m.cierra(sesion);
    fprintf(stderr, "sesión cerrada, clave: %s\n", m.tieneClave(ini.kid) ? "sí" : "no");
    fflush(stderr);
    _exit(0);
}
