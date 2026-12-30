// Los textos de la app en español, inglés y portugués. La clave es el propio texto en español; la tabla, en textos.cpp.
#pragma once
#include <string>

namespace cv {

// idioma: "es", "en" o "pt"; otro cualquiera, inglés.
void ponIdioma(const std::string& idioma);
const char* idioma();
const char* idiomaCatalogo();  // el que se pide al servicio: es-419, en-US o pt-BR

const char* T(const char* es);               // traducido; lo que no esté en la tabla sale igual
#define N_(es) es                            // marca un texto que se traducirá después, para tests/textos.py
const char* nombreIdioma(const std::string& codigo);  // «ja-JP» → «Japonés»; vacío → «Sin subtítulos»
int ordenIdioma(const std::string& codigo);  // para las listas: sin subtítulos, el de la app y los demás

}  // namespace cv
