// Uso: salto libwidevinecdm.so video.mp4
#include <unistd.h>

#include <fstream>
#include <iterator>

#include "salto.h"

static std::string lee(const char* p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
int main(int c, char** v) {
    if (c < 3) return 2;
    static cdm::Cdm m;
    std::string e;
    if (!m.abre(lee(v[1]), "", &e)) return puts(e.c_str()), 1;
    const int r = salto(m, lee(v[2]), [](const char* l) { puts(l); });
    fflush(stdout);
    _exit(r != 0);
}
