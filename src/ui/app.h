// La app: entrada, secciones, ficha de serie y reproductor. Todo lo que espera a la red va en `trabajos`.
#pragma once
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../../cdm/anfitrion.h"
#include "api/crunchyroll.h"
#include "api/errores.h"
#include "idiomas.h"
#include "piezas.h"
#include "ver/pantalla.h"
#include "vita/threads.h"

namespace cv {

struct Ajustes {
    std::string idioma;  // de los textos: es, en, pt, o vacío para el de la consola
    std::string audio = "ja-JP", subtitulos;
    bool seguido = true;   // al acabar, el siguiente
    bool adelanta = true;  // preparar el episodio mientras se mira la ficha
    std::string perfil, nombrePerfil, fotoPerfil;  // el elegido la última vez
    bool salta = false;                // pasar openings y endings sin preguntar
    bool pregunta = false;             // preguntar el perfil en cada arranque
    std::vector<std::string> busquedas;  // las últimas, de la más nueva a la más vieja
    void lee(const std::string& ruta);
    std::string texto() const;
};

class App;
extern App* g_app;

class Vista {
public:
    virtual ~Vista() = default;
    virtual void mueve(Input& in) = 0;
    virtual void dibuja() = 0;
    virtual std::vector<Accion> pie() = 0;
    virtual void refresca() {}  // se ha visto algo: los avances han cambiado
    virtual void repite() {}    // vuelve a haber red: pedir otra vez lo que falló, y nada más

protected:
    // Trabajo en otro hilo; `listo` va en el principal, y solo si la pantalla sigue viva.
    template <class T, class W, class D>
    void aparte(W trabajo, D listo);
    std::shared_ptr<bool> viva_ = std::make_shared<bool>(true);
};

class App {
public:
    explicit App(std::string carpeta) : api(carpeta), catalogo(api), dir_(std::move(carpeta)) {}
    Crunchyroll api;
    Catalogo catalogo;
    Ajustes ajustes;
    vt::JobPool trabajos;

    void corre(void (*empiezaFotograma)());  // no vuelve: la app se cierra desde el sistema

    void ficha(const Obra& o);  // de una serie o de la de un episodio
    void cierraFicha();
    void ve(const Obra& ep, double desde = -1);  // desde: segundo; -1, por donde iba
    void adelanta(const Obra& ep);  // deja el episodio abierto y en pausa por si se elige
    void olvidaAdelanto();
    // Ventana con dos botones; empieza en «Cancelar». Tocar fuera o ○ también cancela.
    void confirma(const std::string& titulo, const std::string& detalle, const std::string& si, std::function<void()> hacer);
    void panel(const std::string& titulo, std::vector<Opcion> f, int sel = 0);
    void teclado(const std::string& texto, std::function<void(const std::string&)> f);  // f, con lo que se busque
    void cierraTeclado();
    void busca();  // desde cualquier pantalla: teclado y, con lo escrito, la sección Buscar
    void recuerda(const std::string& busqueda);
    void seccion(int i);
    void refrescaListas();  // ha cambiado «Mi lista»
    void guardaAjustes();
    void cambiaIdioma();
    void preparado();  // la consola ya lo tiene todo, o el usuario lo deja para luego
    Fallo falla(const char* donde, const std::string& e);  // al registro, y devuelve lo que se enseña
    // Lo que se puede hacer ante un fallo: reintentar, entrar de nuevo o nada.
    std::vector<Accion> remedio(const Fallo& f, std::function<void()> otra);
    void sal(bool olvida = true);  // cierra la sesión de esta consola; olvida: también el perfil y las búsquedas
    void entraDeNuevo();           // tras un rechazo: comprueba que sigue rechazada antes de borrarla
    void pidePerfiles();  // desde Ajustes
    void cierraPerfiles();
    void perfilElegido(const Perfil& p, bool siempre);
    void sueltaVideo();   // cierra lo que haya abierto...
    void esperaSuelto();  // ...y espera a que suelte su stream; en un hilo de trabajo

private:
    enum Fase { Conectando, Eligiendo, Dentro, Fallo_ };
    void escribeAjustes();
    void miraRed();
    void repiteLoFallado();
    void conecta();
    void entrada();
    void entradaCodigo(const std::string& cod, double caduca);
    void accesos();
    void navega();
    std::vector<Accion> pie(Vista& v);
    void cabecera();
    void reproductor();
    void cierraVer();
    void recoge();
    std::unique_ptr<Visionado> nuevo(const Obra& ep, double desde = -1);
    void aplicaIdiomas();

    std::string dir_, acceso_;  // acceso_: el de la LiveArea que se ha tocado y aún no se ha atendido
    cdm::Cdm cdm_;
    Input in_;
    Mando mando_;

    std::atomic<int> fase_{Conectando};
    std::mutex m_;
    std::string mensaje_, codigo_;  // codigo_: tal como lo manda el servicio
    double caducaCodigo_ = 0;       // en monotonic_seconds()
    std::atomic<bool> hiloHecho_{false};
    vt::Thread hilo_;

    std::unique_ptr<Vista> secciones_[4], ficha_, viejaFicha_, teclado_, viejoTeclado_, perfiles_, viejosPerfiles_, prepara_, viejaPrepara_;
    std::vector<Perfil> listaPerfiles_;  // la deja el hilo de entrada, con m_
    std::atomic<int> abiertos_{0};       // vídeos aún cerrándose
    int sec_ = 0;
    bool red_ = true, llena_ = false;     // llena_: ya se avisó de que no se puede guardar
    std::atomic<bool> sinGuardar_{false};
    unsigned vueltasRed_ = 0;
    double repetidoEn_ = -100;
    bool renovando_ = false;
    float crece_[4] = {1, 0, 0, 0};
    Lista panel_;
    std::string tituloPanel_;
    bool panelAbierto_ = false;
    struct { std::string titulo, detalle, si; std::function<void()> hacer; bool enSi = false; } confirma_;
    bool confirmando_ = false;
    void mueveConfirma();
    void dibujaConfirma();

    std::unique_ptr<Visionado> ver_, adelanto_;
    std::vector<std::unique_ptr<Visionado>> cerrando_;
    Pantalla pantalla_;
    PanelIdiomas idiomas_;
    bool avisado_ = false, seguia_ = false;  // ya se dijo si falta un idioma; no estaba en pausa al abrir idiomas_
    bool siempreSubs_ = false;               // elegidos en el reproductor: también si el audio ya está en ese idioma
    Obra viendo_, siguiente_;
    std::map<std::string, double> vistos_;  // en esta sesión: el servicio tarda en devolver lo recién guardado
    double adelantoDesde_ = 0;
    std::shared_ptr<bool> turno_;  // el de la búsqueda del episodio siguiente
};

std::unique_ptr<Vista> creaInicio();
std::unique_ptr<Vista> creaBuscar(const std::string& texto = "");
std::unique_ptr<Vista> creaLista();
std::unique_ptr<Vista> creaAjustes();
std::unique_ptr<Vista> creaPreparar(const std::string& carpeta);
std::unique_ptr<Vista> creaPerfiles(std::vector<Perfil> p, bool obligatorio);
std::unique_ptr<Vista> creaFicha(const Obra& o);
std::unique_ptr<Vista> creaTeclado(const std::string& texto, std::function<void(const std::string&)> listo);

template <class T, class W, class D>
void Vista::aparte(W trabajo, D listo) {
    auto r = std::make_shared<T>();
    std::weak_ptr<bool> viva = viva_;
    g_app->trabajos.post([r, trabajo] { *r = trabajo(); }, [r, viva, listo] { if (!viva.expired()) listo(*r); });
}

}  // namespace cv
