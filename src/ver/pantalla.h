// Pantalla del reproductor: vídeo, barra y mandos. Todo se puede hacer solo con botones o solo con el dedo.
#pragma once

#include "visionado.h"

namespace cv {

// Botones recién pulsados y toques, una lectura por fotograma.
class Mando {
public:
    void lee();
    void invierte(bool si) { invertido_ = si; }  // consolas que aceptan con el círculo: aquí siempre es X
    bool pulsa(unsigned boton) const { return (ahora_ & ~antes_ & boton) != 0; }
    bool repite(unsigned boton) const;  // al pulsar y, si se mantiene, varias veces por segundo
    bool alguno() const { return (ahora_ & ~antes_) != 0 || (dedo_ && !dedoAntes_); }
    bool dedo() const { return dedo_; }
    bool suelta() const { return dedoAntes_ && !dedo_; }
    float x() const { return x_; }
    float y() const { return y_; }
    float x0() const { return x0_; }  // dónde empezó el toque
    float y0() const { return y0_; }
    bool toque(float x, float y, float w, float h) const;  // empezó y acabó dentro

private:
    unsigned ahora_ = 0, antes_ = ~0u;  // lo que ya venía pulsado al abrir no cuenta
    int fotogramas_ = 0;
    bool invertido_ = false;
    bool dedo_ = false, dedoAntes_ = false;
    float x_ = 0, y_ = 0, x0_ = 0, y0_ = 0;
};

class Pantalla {
public:
    enum Orden { Sigue, Volver, Siguiente, Idiomas, Reintentar, Entrar };
    // salta: pasar solo los openings y endings. siguiente: título del episodio que va después, o vacío. seguido: pasar a él sin preguntar.
    Orden dibuja(Visionado& v, const Mando& m, const std::string& titulo, const std::string& siguiente, bool seguido, bool salta, bool hayRed);

private:
    float idiomasX_ = 960;    // dónde empieza su rótulo
    bool saleTramo(double ahora, bool mandos) const;
    double visible_ = 0;      // hasta cuándo se ven los mandos
    double destino_ = -1;     // salto elegido y aún sin aplicar
    double aplicaEn_ = 0;
    bool arrastra_ = false;
    std::string episodio_;    // el de los tramos de abajo
    int saltados_ = 0;        // un bit por tramo que ya se saltó solo: si se vuelve atrás, es para verlo
    int tramo_ = -1;          // en el que está
    double tramoDesde_ = 0;
    double fin_ = 0;          // cuándo acabó el episodio
};

}  // namespace cv
