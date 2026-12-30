// Para enlazar el catálogo sin la red: aquí solo se prueba lo que lee.
#include "../src/api/crunchyroll.h"
namespace cv {
std::string Crunchyroll::cuenta(std::string*) { return ""; }
vt::JDocPtr Crunchyroll::datos(const std::string&, std::string*) { return nullptr; }
bool Crunchyroll::manda(const std::string&, const std::string&, const std::string&, std::string*) { return false; }
}
