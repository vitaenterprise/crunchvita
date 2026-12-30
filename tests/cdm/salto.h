// Decodifica un MP4 en claro de corrido y después de un salto, y compara imagen a imagen. El mismo código corre en el PC y en la
// Vita: las sumas por grupo tienen que ser iguales en las dos. Vídeo: ver tests/cdm/salto.sh.
#pragma once
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "../../cdm/anfitrion.h"
#include "../../motor/src/core/fmp4.h"

inline int salto(cdm::Cdm& m, const std::string& f, void (*di)(const char*)) {
    char l[200];
    std::string e;
    vt::Fmp4Init ini;
    std::vector<vt::Sample> ms;
    const uint8_t* d = (const uint8_t*)f.data();
    if (!vt::fmp4_parse_init(d, f.size(), ini, nullptr, &e) || !vt::fmp4_parse_fragments(d, f.size(), ini, ms, &e) ||
        !m.abreVideo(ini.width, ini.height, ini.sps[0][1], &e)) return di(e.c_str()), 1;
    std::vector<uint8_t> params;
    for (auto* ps : {&ini.sps, &ini.pps})
        for (auto& n : *ps) params.insert(params.end(), {0, 0, 0, 1}), params.insert(params.end(), n.begin(), n.end());
    std::vector<size_t> claves;
    for (size_t i = 0; i < ms.size(); i++) if (ms[i].key) claves.push_back(i);
    using Sumas = std::map<int64_t, uint32_t>;
    auto corre = [&](size_t de, size_t a) {
        Sumas r;
        auto suma = [&](const cdm::Imagen& g) {
            uint32_t h = 2166136261u;
            for (int p = 0; p < 3; p++)
                for (int y = 0; y < (p ? g.alto / 2 : g.alto); y++)
                    for (int x = 0; x < (p ? g.ancho / 2 : g.ancho); x++) h = (h ^ g.plano[p][y * g.paso[p] + x]) * 16777619u;
            r[g.us] = h;
        };
        for (size_t i = de; i < a; i++) {
            std::vector<uint8_t> x(d + ms[i].offset, d + ms[i].offset + ms[i].size);
            vt::avcc_to_annexb_in_place(ini, x.data(), x.size());
            if (ms[i].key) x.insert(x.begin(), params.begin(), params.end());
            cdm::Muestra q;
            q.datos = x.data(), q.tam = x.size(), q.us = ms[i].pts * 1000000 / ini.timescale;
            m.decodifica(q, suma);
        }
        m.vaciaVideo();
        return r;
    };
    int mal = 0;
    auto compara = [&](const char* que, const Sumas& a, const Sumas& b) {
        int n = 0, distintas = 0;
        for (auto& x : b) if (a.count(x.first)) n++, distintas += a.at(x.first) != x.second;
        snprintf(l, sizeof l, "salto: %s: %d imágenes, %d distintas", que, n, distintas);
        di(l);
        mal += distintas + (n == 0);
    };
    const Sumas uno = corre(0, claves[2] + 60);
    for (int k = 0; k < 3; k++) {
        uint32_t h = 2166136261u;
        for (auto& x : uno) if (x.first >= ms[claves[k]].pts * 1000000 / ini.timescale && (k == 2 || x.first < ms[claves[k + 1]].pts * 1000000 / ini.timescale)) h = (h ^ x.second) * 16777619u;
        snprintf(l, sizeof l, "salto: grupo %d, suma %08x", k, (unsigned)h);
        di(l);
    }
    compara("tras saltar", uno, corre(claves[1], claves[2] + 60));
    compara("de corrido otra vez", uno, corre(0, claves[1] + 60));
    m.cierraVideo();
    return mal;
}
