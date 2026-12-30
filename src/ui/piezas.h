// Piezas de la interfaz: colores, textos, tarjetas, estantes que se deslizan y rótulos de botones.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "api/catalogo.h"
#include "ui/gfx.h"
#include "vita/input.h"
#include "vita/thumbs.h"

struct vita2d_texture;

namespace cv {

using vt::g_gfx;
using vt::Input;
using vt::Rect;
using vt::rgba;

namespace c {
constexpr uint32_t fondo = rgba(15, 16, 19), panel = rgba(30, 31, 36), alto = rgba(48, 49, 56);
constexpr uint32_t acento = rgba(242, 58, 107), oscuro = rgba(15, 16, 19), mal = rgba(255, 150, 120), vidrio = rgba(255, 255, 255, 24), vidrioFuerte = rgba(255, 255, 255, 46);
constexpr uint32_t texto = rgba(243, 241, 238), suave = rgba(170, 167, 162), velo = rgba(8, 8, 10, 210), carril = rgba(255, 255, 255, 60);
}  // namespace c

constexpr float CABECERA = 84, PIE = 508;  // el contenido va entre las dos

extern vt::ThumbCache g_minis;
extern bool g_dedo;  // lo último que se usó fue la pantalla táctil: no se marca el foco
extern bool g_circuloAcepta;  // la consola acepta con el círculo

void letra(float x, float y, float px, uint32_t color, const std::string& s, bool fuerte = false);
void corta(float x, float y, float ancho, float px, uint32_t color, const std::string& s, bool fuerte = false);  // con «…» si no cabe
void centro(float cx, float y, float px, uint32_t color, const std::string& s, bool fuerte = false);
float ancho(const std::string& s, float px, bool fuerte = false);
void centroParrafo(float cx, float y, float w, float px, uint32_t color, const std::string& s, int lineas);
// Letra ancha y gruesa, para títulos.
void titular(float x, float y, float px, uint32_t color, const std::string& s);
void centroTitular(float cx, float y, float px, uint32_t color, const std::string& s);
float anchoTitular(const std::string& s, float px);
// El sello de la marca: a lo elegido le falta un bocado en la esquina de arriba a la derecha. boca: su tamaño, 0 sin él.
void caja(const Rect& r, float radio, uint32_t color, float boca = 0);
enum Icono { I_NADA = -1, I_CASA, I_LUPA, I_LISTA, I_RUEDA, I_VER, I_MAS, I_HECHO };
void icono(Icono i, float x, float y, float lado, uint32_t color);
void pulsador(const Rect& r, const std::string& texto, bool elegido, Icono i = I_NADA, float px = 18);
float anchoPulsador(const std::string& texto, Icono i = I_NADA, float px = 18);
void ondas(float y, uint32_t color, float ancho = 960);
void foco(const Rect& r, float radio = 8);  // solo el borde, para campos
void marca(float x, float y, float lado);
// Fondo: la imagen que se pida con ambiente() en cada fotograma, muy oscurecida, y las ondas.
void ambiente(const std::string& origen);
void dibujaFondo();
void aviso(const std::string& s, float segundos = 3.5f);
void dibujaAviso(float y = 440);
void vacio(const std::string& titulo, const std::string& detalle);  // en el centro de la pantalla

// Un rótulo del pie: hace lo mismo pulsando el botón que tocándolo.
struct Accion {
    uint32_t boton;
    std::string texto;
    std::function<void()> hacer;
    bool repite = false;  // también mientras se mantiene pulsado
};
void dibujaPie(const std::vector<Accion>& a);
bool ejecutaPie(const std::vector<Accion>& a, Input& in);

// Desplazamiento con inercia: sigue al foco con los botones y al dedo con el táctil.
class Rollo {
public:
    float v() const { return pos_; }
    void a(float destino) { destino_ = destino, sigue_ = true; }
    void arrastra(float d) { sigue_ = false, vel_ = vel_ * 0.5f + d * 0.5f, pos_ += d; }
    void paso(float maximo, bool tocando);
    bool quieto() const { return !sigue_ && vel_ < 0.4f && vel_ > -0.4f; }  // soltado y ya parado
    void cero() { pos_ = destino_ = vel_ = 0, sigue_ = true; }

private:
    float pos_ = 0, destino_ = 0, vel_ = 0;
    bool sigue_ = true;
};

// Tarjetas: alta (cartel de serie) o ancha (episodio).
constexpr float ALTA_W = 140, ALTA_H = 210, ANCHA_W = 220, ANCHA_H = 124, HUECO = 16, ROTULO = 46;
void tarjeta(const Obra& o, float x, float y, bool ancha, bool elegida);
void recorta(vita2d_texture* t, const Rect& r, float radio, float alfa = 1, float boca = 0, float marco = 0);  // llena el hueco; boca se cuenta desde el borde de un marco
// La foto de un perfil o, mientras no llega, su inicial.
void fotoPerfil(const std::string& foto, const std::string& nombre, float x, float y, float d, uint32_t color, float alfa = 1);
// El mismo color, más transparente.
inline uint32_t tenue(uint32_t c, float alfa) { return vt::with_alpha(c, (uint8_t)((c >> 24) * alfa)); }
// Con boca, va elegida: marco de color y bocado.
void imagenEn(const std::string& origen, const Rect& r, int pw, int ph, float boca = 0, float alfa = 1);
void barraAvance(const Obra& o, const Rect& r);

inline float mezcla(float a, float b, float t) { return a + (b - a) * t; }
inline bool sonAnchas(const std::vector<Obra>& v) { return !v.empty() && v[0].episodio; }

// Fila horizontal. La elegida queda siempre a la izquierda; si la fila tiene el foco (g = 1), además crece y muestra su título al lado.
class Estante {
public:
    int sel = 0;
    static float alto(bool ancha, float g) { return mezcla(ancha ? 126 : 164, 211, g); }
    bool mueve(Input& in, const std::vector<Obra>& v, float y, float g, bool foco, bool arrastra);  // true: se ha tocado la tarjeta sel
    void dibuja(const std::vector<Obra>& v, float y, float g, bool foco);

private:
    Rollo x_;
    Rect sitio(int i, float y, bool ancha, float g) const;
};

// Cuadrícula vertical.
class Rejilla {
public:
    int sel = 0;
    void cero() { sel = 0, y_.cero(); }
    // Devuelve la tarjeta tocada o -1. sale: se quiso subir desde la primera fila.
    int mueve(Input& in, const std::vector<Obra>& v, const Rect& r, bool foco, bool* sale = nullptr);
    void dibuja(const std::vector<Obra>& v, const Rect& r, bool foco);

private:
    Rollo y_;
    void medidas(const std::vector<Obra>& v, const Rect& r, int& col, float& w, float& h, float& x0) const;
};

// Lista de opciones: ajustes y paneles.
struct Opcion {
    std::string texto, valor;
    std::function<void()> hacer;
    bool marcada = false;
};
class Lista {
public:
    std::vector<Opcion> filas;
    int sel = 0;
    void pon(std::vector<Opcion> f, int s = 0) { filas = std::move(f), sel = s, y_.cero(); }
    void mueve(Input& in, const Rect& r);
    void dibuja(const Rect& r, bool foco);
    void acepta();
    void ve() { y_.a(sel * H - 2 * H); }  // desplaza hasta la elegida

    static constexpr float H = 58;  // alto de una fila

private:
    Rollo y_;
};

}  // namespace cv
