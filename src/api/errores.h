// Explica los fallos con palabras y diciendo qué hacer. Sin dependencias de la consola: se prueba en el PC.
// Adaptado de errores.cpp de YouVita (MIT, ver NOTICE). El texto técnico va al registro y nunca a la pantalla.
#pragma once
#include <string>

namespace cv {

struct Fallo {
    std::string titulo, consejo;
    bool reintentar = true;  // false: volver a pedirlo no cambiará nada
    bool entrar = false;     // hace falta iniciar sesión de nuevo
    bool empty() const { return titulo.empty(); }
    void clear() { *this = Fallo(); }
};

// Así empieza el error de acceso() cuando el servicio rechaza la sesión guardada, y solo entonces.
extern const char* const kSesionRechazada;

// `e` es el error técnico; vacío da un Fallo vacío. hayRed: si la consola está conectada ahora.
Fallo explica(const std::string& e, bool hayRed);
Fallo explicaVideo(const std::string& e, bool hayRed);  // un episodio que no pudo empezar o se cortó

}  // namespace cv
