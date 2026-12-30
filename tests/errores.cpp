// Cada error técnico, con el mensaje que debe salir. Los de libcurl y los nuestros son literales del código.
#include <cassert>
#include <cstdio>
#include <string>

#include "errores.h"
#include "textos.h"

using namespace cv;

static void es(const Fallo& f, const char* titulo, bool reintentar = true, bool entrar = false) {
    if (f.titulo != titulo || f.reintentar != reintentar || f.entrar != entrar) {
        printf("salió «%s» (%d, %d) y se esperaba «%s»\n", f.titulo.c_str(), f.reintentar, f.entrar, titulo);
        assert(false);
    }
    // Lo técnico no llega nunca a la pantalla.
    for (const char* t : {"HTTP", "http", "SSL", "CDM", "403"}) assert((f.titulo + f.consejo).find(t) == std::string::npos);
    assert(titulo[0] == 0 || !f.consejo.empty());
}

int main() {
    ponIdioma("es");
    es(explica("", true), "");
    es(explicaVideo("", false), "");
    es(explica("Timeout was reached", false), "Sin conexión");
    es(explica("Could not resolve hostname", true), "El wifi no tiene internet");
    es(explica("SSL peer certificate or SSH remote key was not OK", true), "No se pudo asegurar la conexión");
    es(explica("Problem with the SSL CA cert (path? access rights?)", true), "No se pudo asegurar la conexión");
    es(explica("Timeout was reached", true), "La conexión se cortó");
    es(explica("SSL connect error", true), "La conexión se cortó");
    es(explica("Failure when receiving data from the peer", true), "La conexión se cortó");
    es(explica("Transferred a partial file", true), "La conexión se cortó");
    es(explica("HTTP 503 ", true), "Crunchyroll tiene problemas");
    es(explica("HTTP 429 ", true), "Demasiadas peticiones");
    es(explica("HTTP 403 bloqueo de Cloudflare", true), "Crunchyroll desconfía de esta conexión");
    es(explica("HTTP 400 content.bad_request", true), "Crunchyroll rechazó la petición");
    es(explica("el inicio ha llegado vacío", true), "Crunchyroll respondió algo inesperado");
    es(explica("el código caducó sin usarse", true), "El código caducó");
    es(explica("sin episodios en esta región", true), "No disponible en tu región", false);
    es(explica("no se pudo guardar la sesión en la tarjeta", true), "No se pudo guardar");
    // La sesión solo caduca si lo dice el servicio: un corte al renovarla no obliga a entrar de nuevo.
    es(explica(std::string(kSesionRechazada) + ": HTTP 400 invalid_grant", true), "La sesión ha caducado", false, true);
    es(explica("renovar la sesión: Timeout was reached", true), "La conexión se cortó");
    es(explica("renovar la sesión: HTTP 503 ", true), "Crunchyroll tiene problemas");
    es(explica("renovar la sesión: Timeout was reached", false), "Sin conexión");
    // Vídeo
    es(explicaVideo("Falta el módulo de Widevine", true), "Falta preparar la consola", false);
    es(explicaVideo("pedir el episodio: HTTP 420 TOO_MANY_ACTIVE_STREAMS", true), "Hay demasiados aparatos viendo a la vez");
    es(explicaVideo("pedir el episodio: HTTP 403 premium_required", true), "Solo para cuentas Premium", false);
    es(explicaVideo("pedir el episodio: HTTP 404 ", true), "Este episodio ya no está disponible", false);
    es(explicaVideo("servidor de licencias: HTTP 403 ", true), "Crunchyroll no da permiso para este vídeo");
    es(explicaVideo("servidor de licencias: HTTP 503 ", true), "Crunchyroll tiene problemas");
    es(explicaVideo("servidor de licencias: Timeout was reached", true), "La conexión se cortó");
    es(explicaVideo("la licencia no trae claves utilizables", true), "Crunchyroll no da permiso para este vídeo");
    es(explicaVideo("se cortó la descarga: HTTP 403", true), "Crunchyroll cortó el vídeo");
    es(explicaVideo("se cortó la descarga: Could not resolve hostname", false), "Sin conexión");
    es(explicaVideo("sin memoria para el módulo", true), "No queda memoria para el vídeo");
    es(explicaVideo("decodificador del CDM: 3", true), "El episodio no se pudo reproducir");
    ponIdioma("en");
    assert(explica("HTTP 503 ", true).titulo != "Crunchyroll tiene problemas");
    puts("errores: bien");
}
