#include "modulo.h"

#include <mbedtls/sha256.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/vshbridge.h>
#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../../cdm/svc.h"
#include "core/http.h"
#include "core/util.h"
#include "textos.h"

namespace cv {

using namespace vt;

namespace {
const char* const kImagen = "https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_15509.81.0_bob_recovery_stable-channel_mp-v2.bin.zip";
const char* const kHuella = "f676be06ade5ae6ec35097f2a08bf3d9154f982a38f9d5e482bd273ea889605c";
constexpr size_t kLargo = 9460236;

// tools/cdm.py lleva los mismos y tests/trozos.py los compara.
struct Trozo {
    int64_t zip, lee;
    int bits;               // cuántos del byte anterior son ya del bloque
    size_t tira;            // lo que sale antes del tramo
    size_t sitio, cuanto;   // en el módulo
};
const Trozo kTrozos[] = {
    {312876041, 93204, 7, 96432, 0, 65536},
    {436496643, 108496, 1, 263790, 65536, 65536},
    {436735223, 172169, 0, 64707, 131072, 131072},
    {437282873, 289019, 5, 28264, 262144, 262144},
    {437680703, 541175, 3, 16967, 524288, 524288},
    {446361269, 1053973, 3, 148651, 1048576, 1048576},
    {449426663, 2037631, 3, 12386, 2097152, 2097152},
    {451994281, 3333875, 2, 146465, 4194304, 4194304},
    {457338955, 642683, 0, 29330, 8388608, 1073152},
};

bool falla(std::string* e, const std::string& s) { if (e) *e = s; return false; }

// deflate copia de los 32 KB anteriores; en estos puntos vale suponerlos a cero, y la huella final lo confirma.
bool infla(const Trozo& t, const std::string& d, std::string& so) {
    z_stream z{};
    if (inflateInit2(&z, -15) != Z_OK) return false;
    const std::string cero(32768, '\0');
    inflateSetDictionary(&z, (const Bytef*)cero.data(), cero.size());
    const uint8_t* p = (const uint8_t*)d.data();
    if (t.bits) inflatePrime(&z, t.bits, *p >> (8 - t.bits));
    z.next_in = (Bytef*)p + (t.bits ? 1 : 0), z.avail_in = d.size() - (t.bits ? 1 : 0);
    std::string nada(t.tira, '\0');
    z.next_out = (Bytef*)&nada[0], z.avail_out = nada.size();
    int r = Z_OK;
    while (z.avail_out && r == Z_OK) r = inflate(&z, Z_NO_FLUSH);
    if (r == Z_OK && !z.avail_out) {
        z.next_out = (Bytef*)&so[t.sitio], z.avail_out = t.cuanto;
        while (z.avail_out && r == Z_OK) r = inflate(&z, Z_NO_FLUSH);
    }
    const bool bien = !z.avail_out && (r == Z_OK || r == Z_STREAM_END);
    inflateEnd(&z);
    return bien;
}

std::string huella(const std::string& s) {
    uint8_t h[32];
    mbedtls_sha256_context c;
    mbedtls_sha256_init(&c), mbedtls_sha256_starts(&c, 0);
    mbedtls_sha256_update(&c, (const uint8_t*)s.data(), s.size());
    mbedtls_sha256_finish(&c, h), mbedtls_sha256_free(&c);
    std::string t;
    for (uint8_t b : h) t += str_printf("%02x", b);
    return t;
}
}  // namespace

const int64_t kModuloDescarga = [] { int64_t n = 0; for (auto& t : kTrozos) n += t.lee; return n; }();

bool hayModulo(const std::string& carpeta) {
    FILE* f = fopen((carpeta + "/libwidevinecdm.so").c_str(), "rb");
    if (!f) return false;
    uint8_t b[20] = {};
    const bool elf = fread(b, 1, sizeof b, f) == sizeof b && !memcmp(b, "\x7f" "ELF\x01", 5) && b[18] == 40;  // ARM de 32 bits
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fclose(f);
    return elf && n > (4 << 20);  // una copia por FTP a medias se nota al abrirlo; aquí basta con descartar lo que no es
}

Requisitos compruebaRequisitos(const std::string& carpeta) {
    Requisitos r;
    r.modulo = hayModulo(carpeta);
    std::string e;
    r.permiso = cdm::puente_carga("ux0:app/CRVT00001/module", &e);
    uint8_t b[8] = {};
    const int k = _vshKernelSearchModuleByName("kubridge", b);
    r.kubridge = k >= 0;
#ifdef CV_FINGE  // pruebas: qué se da por ausente (1 permiso, 2 kubridge, 4 módulo)
    r.permiso &= !(CV_FINGE & 1), r.kubridge &= !(CV_FINGE & 2);
#endif
    r.detalle = e.empty() ? str_printf("kubridge %08x", (unsigned)k) : e;
    VT_LOG("requisitos: permiso %d, kubridge %d (%08x), módulo %d %s", r.permiso, r.kubridge, (unsigned)k, r.modulo, e.c_str());
    return r;
}

bool bajaModulo(const std::string& carpeta, Descarga& avance, const std::atomic<bool>& cancela, std::string* error) {
    const double t0 = monotonic_seconds();
    std::string so(kLargo + 4096, '\0');
    for (const Trozo& t : kTrozos) {
        const int64_t extra = t.bits ? 1 : 0;
        HttpRequest q;
        q.url = kImagen, q.rangeStart = t.zip - extra, q.rangeEnd = t.zip + t.lee - 1, q.cancel = &cancela;
        HttpResponse x;
        for (int i = 0; i < 4; i++) {
            avance.ahora = 0, q.progressNow = &avance.ahora;
            x = http_request(q);
            if (cancela) return falla(error, T("Cancelado"));
            if (x.status == 206 && (int64_t)x.body.size() == t.lee + extra) break;
            VT_LOG("módulo: trozo %d, intento %d: %s, %u bytes", (int)(&t - kTrozos) + 1, i + 1, x.describe().c_str(), (unsigned)x.body.size());
            if (x.status == 404 || x.status == 403) return falla(error, T("Google ya no ofrece esa imagen. Usa la opción del PC."));
            if (i == 3) return falla(error, T("Se cortó la descarga. Prueba otra vez."));
            sceKernelDelayThread(1500 * 1000);
        }
        if (!infla(t, x.body, so)) return falla(error, T("Lo descargado no es lo esperado"));
        avance.ahora = 0, avance.antes += t.lee;
    }
    so.resize(kLargo);
    if (huella(so) != kHuella) return falla(error, T("Lo descargado no es lo esperado"));
    if (!write_file_atomic(carpeta + "/libwidevinecdm.so", so)) return falla(error, T("No se pudo guardar. ¿Queda sitio en la tarjeta?"));
    VT_LOG("módulo: descargado y comprobado en %.1f s", monotonic_seconds() - t0);
    return true;
}

}  // namespace cv
