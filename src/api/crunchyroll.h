// API de Crunchyroll. Todo bloquea: llamar desde un hilo de trabajo. Nada de aquí escribe en el registro
// tokens, enlaces firmados ni datos de la cuenta.
#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "core/http.h"
#include "core/json_util.h"
#include "mpd.h"

namespace cv {

struct Stream {
    std::string episodio, token, audio, subtitulos;
    std::vector<std::pair<std::string, std::string>> audios;  // idioma e identificador del episodio en él
    std::vector<std::string> subs;                            // los que hay dentro de la imagen
    bool faltan = false;                                      // se pidieron subtítulos que no hay
    int renueva = 270;  // segundos entre avisos de mantiene()
    Manifiesto manifiesto;
};

struct Perfil {
    std::string id, nombre, foto;  // foto: dirección, o vacío
    bool pin = false, elegido = false;
};

// Parte de un episodio que se puede saltar, en segundos.
struct Tramo {
    enum Clase { Opening, Resumen, Ending, Adelanto } clase;
    double de, a;
};

class Crunchyroll {
public:
    explicit Crunchyroll(std::string carpeta) : dir_(std::move(carpeta)) {}

    std::atomic<bool> sinGuardar{false};  // la sesión nueva no se pudo escribir en la tarjeta
    bool prepara(std::string* error);  // sesión guardada y credenciales de cliente vigentes
    bool haySesion();
    bool acceso(std::string* error);
    // Enseña un código con muestra(codigo, minutos) y espera a que se acepte en crunchyroll.com/activate.
    bool entra(const std::function<void(const std::string&, int)>& muestra, const std::atomic<bool>* cancela, bool* caducado, std::string* error);

    std::vector<Tramo> tramos(const std::string& episodio);  // vacío si no los hay o no se pudieron leer
    bool perfiles(std::vector<Perfil>& p, std::string* error);
    // El servicio comprueba el PIN; malPin dice si lo ha rechazado. No se guarda.
    bool cambiaPerfil(const Perfil& p, const std::string& pin, bool* malPin, std::string* error);
    std::string perfil();                    // el de la sesión, según el propio token
    // Hasta confirmar un perfil no se guarda nada en la cuenta: la sesión nueva empieza en el principal, que puede ser de otra persona.
    void confirmaPerfil(const std::string& id);
    std::string cuenta(std::string* error);  // identificador, para las rutas que lo llevan; vacío si falla
    bool cierraSesion();                       // solo la de esta consola
    bool manda(const std::string& metodo, const std::string& ruta, const std::string& json, std::string* error);
    bool guardaAvance(const std::string& episodio, int segundo, std::string* error);
    vt::JDocPtr datos(const std::string& ruta, std::string* error);  // GET con sesión; la ruta empieza por /
    // subtitulos: idioma de los que van dentro de la imagen; vacío, sin ellos. Si no los hay, prueba la otra variante
    // (España y Latinoamérica, Brasil y Portugal). siempre: también si el audio ya está en ese idioma.
    bool abre(const std::string& episodio, const std::string& subtitulos, bool siempre, Stream& s, std::string* error);
    bool libera(Stream& s);  // siempre, también tras un error: hay límite de streams
    bool mantiene(const Stream& s, int segundo, std::string* error);  // cada s.renueva segundos como mucho
    void liberaPendiente();  // el stream que quedó abierto si la app se cerró de golpe
    bool licencia(const Stream& s, const std::string& peticion, std::string& respuesta, std::string* error);

private:
    bool guarda();
    void adopta(const vt::JVal& j);
    vt::HttpResponse pide(vt::HttpRequest r, std::string* error);  // con Bearer; renueva una vez si caducó

    std::string dir_, basic_, agente_;
    std::recursive_mutex m_;
    std::string aparato_, renueva_, token_, cuenta_, perfil_, confirmado_;
    double caduca_ = 0;
};

}  // namespace cv
