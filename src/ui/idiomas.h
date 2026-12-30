// «Audio y subtítulos», encima del reproductor: dos listas con lo que trae el episodio. Se aplica al cerrarla.
#pragma once
#include <string>

#include "piezas.h"
#include "ver/visionado.h"

namespace cv {

class PanelIdiomas {
public:
    std::string audio, subtitulos;  // lo elegido
    void abre(const IdiomasEpisodio& i);
    bool abierto() const { return abierto_; }
    bool cambiado() const { return audio != i_.audio || subtitulos != i_.subtitulos; }
    bool mueve(Input& in);  // true al cerrarse
    void dibuja();

private:
    IdiomasEpisodio i_;
    Lista l_[2];  // audio y subtítulos
    int col_ = 0;
    bool abierto_ = false;
    void rellena();
    std::vector<Accion> pie();
};

}  // namespace cv
