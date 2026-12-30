// Módulo de ensayo: usa lo mismo que exige el cargador al de verdad.
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

extern "C" int no_existe_a_proposito();
static int orden = 0;
static std::string texto = "inicializado";
__attribute__((constructor)) static void antes() { orden++; }
static thread_local int propio = 41;
struct Base { virtual int da() const { return 1; } virtual ~Base() {} };
struct Hija : Base { int da() const override { return 2; } };
static const Base* const objetos[] = {new Hija, new Base};
static int grande[1 << 20];

extern "C" {
int inicio() { return orden == 1 && texto == "inicializado"; }
int hilo() { return ++propio; }
int virtuales() { return objetos[0]->da() * 10 + objetos[1]->da(); }
int ceros() { for (int x : grande) if (x) return 0; return 1; }
int excepcion(int n) {
    try {
        std::vector<int> v(3);
        return v.at(n);
    } catch (const std::out_of_range&) { return -7; }
}
int falta() { return no_existe_a_proposito(); }
}
