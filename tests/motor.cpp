// Pruebas del motor en el PC.
#include <cstdio>
#include <string>
#include <vector>

#include "fmp4.h"
#include "json_util.h"
#include "recovery.h"
#include "util.h"

static int fallos = 0;
#define COMPRUEBA(c) \
    do { if (!(c)) { fallos++; fprintf(stderr, "FALLO %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main() {
    using namespace vt;
    COMPRUEBA(url_encode("a b/ñ") == "a%20b%2F%C3%B1");
    COMPRUEBA(format_duration(3723) == "1:02:03");

    std::string err;
    JDocPtr j = jparse(R"({"data":[{"id":"X1","n":7}]})", &err);
    COMPRUEBA(j && jstr(*j, "data.0.id") == "X1" && jint(*j, "data.0.n") == 7);
    COMPRUEBA(!jparse("{roto", &err) && !err.empty());

    // Dos NAL con su tamaño delante pasan a Annex B, con SPS y PPS antes.
    Fmp4Init init;
    init.sps = {{0x67, 1}};
    init.pps = {{0x68, 2}};
    const uint8_t nal[] = {0, 0, 0, 2, 0x65, 9, 0, 0, 0, 1, 0x41};
    std::vector<uint8_t> out;
    COMPRUEBA(avcc_to_annexb(init, nal, sizeof nal, true, out));
    const std::vector<uint8_t> bien = {0, 0, 0, 1, 0x67, 1, 0, 0, 0, 1, 0x68, 2, 0, 0, 0, 1, 0x65, 9, 0, 0, 0, 1, 0x41};
    COMPRUEBA(out == bien);
    const uint8_t corto[] = {0, 0, 0, 9, 0x65};
    COMPRUEBA(!avcc_to_annexb(init, corto, sizeof corto, false, out));

    std::vector<uint8_t> sitio(nal, nal + sizeof nal);
    COMPRUEBA(avcc_to_annexb_in_place(init, sitio.data(), sitio.size()) && sitio == std::vector<uint8_t>(bien.begin() + 12, bien.end()));
    COMPRUEBA(!avcc_to_annexb_in_place(init, sitio.data(), 7));

    // Un fragmento cifrado mínimo: moov con encv y moof con senc.
    auto caja = [](const char* t, std::vector<uint8_t> c) {
        const uint32_t n = c.size() + 8;
        std::vector<uint8_t> o = {(uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n};
        o.insert(o.end(), t, t + 4), o.insert(o.end(), c.begin(), c.end());
        return o;
    };
    auto une = [](std::vector<std::vector<uint8_t>> v) { std::vector<uint8_t> o; for (auto& x : v) o.insert(o.end(), x.begin(), x.end()); return o; };
    auto ceros = [](size_t n) { return std::vector<uint8_t>(n); };
    std::vector<uint8_t> tenc = {0, 0, 0, 0, 0, 0, 1, 8};
    for (int i = 1; i <= 16; i++) tenc.push_back(i);
    const auto sinf = caja("sinf", une({caja("schm", {0, 0, 0, 0, 'c', 'e', 'n', 'c'}), caja("schi", caja("tenc", tenc))}));
    const auto avcc = caja("avcC", {1, 0x42, 0, 0x1e, 0xff, 0xe1, 0, 1, 0x67, 1, 0, 1, 0x68});
    const auto stsd = caja("stsd", une({{0, 0, 0, 0, 0, 0, 0, 2}, caja("encv", une({ceros(78), avcc, sinf})), caja("avc1", une({ceros(78), avcc}))}));
    const auto moov = caja("moov", caja("trak", caja("mdia", une({caja("mdhd", une({ceros(12), {0, 0, 0, 25}, ceros(4)})), caja("minf", caja("stbl", stsd))}))));
    auto moof = [&](uint8_t entrada, std::vector<uint8_t> senc) {
        const auto tfhd = caja("tfhd", {0, 2, 0, 2, 0, 0, 0, 1, 0, 0, 0, entrada});
        const auto trun = caja("trun", {0, 0, 2, 0, 0, 0, 0, 1, 0, 0, 0, 20});
        return caja("moof", caja("traf", une({tfhd, trun, senc.empty() ? senc : caja("senc", senc)})));
    };
    Fmp4Init cif;
    COMPRUEBA(fmp4_parse_init(moov.data(), moov.size(), cif, nullptr, &err) && cif.isVideo && cif.encryptedEntries == 2);
    COMPRUEBA(cif.ivSize == 8 && cif.kid[15] == 16 && cif.scheme == 0x63656e63);
    const std::vector<uint8_t> senc = {0, 0, 0, 2, 0, 0, 0, 1, 9, 8, 7, 6, 5, 4, 3, 2, 0, 1, 0, 4, 0, 0, 0, 16};
    auto lee = [&](std::vector<uint8_t> m, std::vector<Sample>& o) {
        m = une({m, ceros(200)});
        return fmp4_parse_fragments(m.data(), m.size(), cif, o, &err);
    };
    std::vector<Sample> una, otra, mala;
    COMPRUEBA(lee(moof(1, senc), una) && una.size() == 1 && una[0].encrypted && una[0].iv[0] == 9 && una[0].iv[8] == 0);
    COMPRUEBA(una.size() == 1 && una[0].subs.size() == 1 && una[0].subs[0].clear == 4 && una[0].subs[0].cipher == 16);
    COMPRUEBA(lee(moof(2, {}), otra) && otra.size() == 1 && !otra[0].encrypted);  // principio sin cifrar
    COMPRUEBA(!lee(moof(1, {}), mala) && mala.empty());                            // cifrado sin senc
    // Dos muestras cifradas y la segunda cortada: la primera no puede salir como si fuera en claro.
    const auto corta = caja("moof", caja("traf", une({caja("tfhd", {0, 2, 0, 2, 0, 0, 0, 1, 0, 0, 0, 1}),
                                                      caja("trun", {0, 0, 2, 0, 0, 0, 0, 2, 0, 0, 0, 20, 0, 0, 0, 250})})));
    COMPRUEBA(!fmp4_parse_fragments(corta.data(), corta.size(), cif, mala, &err) && mala.empty());
    auto rota = senc;
    rota.back() = 17;
    COMPRUEBA(!lee(moof(1, rota), mala) && mala.empty());
    rota = senc, rota[7] = 200;
    COMPRUEBA(!lee(moof(1, rota), mala) && mala.empty());

    Fmp4Init nada;
    COMPRUEBA(!fmp4_parse_init(corto, sizeof corto, nada, nullptr, &err));

    Recovery r;
    r.note(false), r.note(true);
    COMPRUEBA(r.times() == 0);
    r.note(false), r.note(false), r.note(false), r.note(true);
    COMPRUEBA(r.times() == 1);

    printf(fallos ? "motor: %d fallos\n" : "motor: bien\n", fallos);
    return fallos != 0;
}
