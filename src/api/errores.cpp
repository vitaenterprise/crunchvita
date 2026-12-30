#include "errores.h"

#include <initializer_list>

#include "textos.h"

namespace cv {

const char* const kSesionRechazada = "sesión rechazada";

namespace {
// Sin distinguir mayúsculas (las de letras con tilde sí).
bool tiene(const std::string& s, std::initializer_list<const char*> palabras) {
    std::string m = s;
    for (char& l : m)
        if (l >= 'A' && l <= 'Z') l = (char)(l + 32);
    for (const char* p : palabras)
        if (m.find(p) != std::string::npos) return true;
    return false;
}

// Lo que se sabe seguro; vacío si no es nada de esto.
Fallo conocido(const std::string& e, bool hayRed) {
    if (tiene(e, {"falta el módulo"})) return {T("Falta preparar la consola"), T("Cierra CrunchVita y ábrela otra vez: te dirá lo que falta."), false};
    if (tiene(e, {"en la tarjeta"})) return {T("No se pudo guardar"), T("Puede que la tarjeta de memoria esté llena. Borra algo y prueba otra vez.")};
    if (tiene(e, {kSesionRechazada, "no hay sesión"}))
        return {T("La sesión ha caducado"), T("Crunchyroll ya no reconoce esta consola. Entra de nuevo con un código."), false, true};
    if (tiene(e, {"perfil elegido"})) return {T("Vuelve a elegir tu perfil"), T("Toca tu foto, arriba a la derecha, o entra en Ajustes y Perfil."), false};
    if (!hayRed) return {T("Sin conexión"), T("Enciende el wifi, pulsa el botón PS y vuelve a la app: la Vita no se conecta mientras hay una abierta.")};
    // Los textos en inglés son los de libcurl.
    if (tiene(e, {"certificate", "ssl ca cert"}))
        return {T("No se pudo asegurar la conexión"), T("Revisa que la fecha y la hora de la consola sean correctas. También pasa si el wifi pide entrar en una página.")};
    if (tiene(e, {"resolve"})) return {T("El wifi no tiene internet"), T("La consola está conectada al wifi, pero no llega a Crunchyroll. Revisa el router.")};
    // Sin verificar en la consola: límite de aparatos, plan y región. El código exacto queda en el registro.
    if (tiene(e, {"http 420", "active_stream", "active stream", "concurrent"}))
        return {T("Hay demasiados aparatos viendo a la vez"), T("Cierra Crunchyroll en otro aparato y prueba otra vez en un momento.")};
    if (tiene(e, {"http 429"})) return {T("Demasiadas peticiones"), T("Crunchyroll ha limitado tu conexión por un rato. Prueba en unos minutos.")};
    if (tiene(e, {"cloudflare"})) return {T("Crunchyroll desconfía de esta conexión"), T("Suele pasarse solo en unos minutos.")};
    if (tiene(e, {"http 5"})) return {T("Crunchyroll tiene problemas"), T("No es cosa de tu consola. Prueba en unos minutos.")};
    if (tiene(e, {"premium", "subscription", "entitlement"})) return {T("Solo para cuentas Premium"), T("Tu plan de Crunchyroll no incluye este episodio."), false};
    if (tiene(e, {"región", "region", "country", "geo"})) return {T("No disponible en tu región"), T("Crunchyroll no lo ofrece desde aquí."), false};
    if (tiene(e, {"timeout", "timed out", "connect", "peer", "network", "returned nothing", "transferred", "failure when", "failed sending", "ssl"}))
        return {T("La conexión se cortó"), T("El wifi va lento o se perdió un momento. Prueba otra vez, más cerca del router si puedes.")};
    return {};
}
}  // namespace

Fallo explica(const std::string& e, bool hayRed) {
    if (e.empty()) return {};
    const Fallo f = conocido(e, hayRed);
    if (!f.empty()) return f;
    if (tiene(e, {"caducó sin usarse"})) return {T("El código caducó"), T("Prueba otra vez y saldrá uno nuevo.")};
    if (tiene(e, {"http 4"})) return {T("Crunchyroll rechazó la petición"), T("Prueba otra vez. Si pasa siempre, puede que CrunchVita necesite una actualización.")};
    return {T("Crunchyroll respondió algo inesperado"), T("Prueba otra vez. Si pasa siempre, puede que CrunchVita necesite una actualización.")};
}

Fallo explicaVideo(const std::string& e, bool hayRed) {
    if (e.empty()) return {};
    const Fallo f = conocido(e, hayRed);
    if (!f.empty()) return f;
    // El servicio decide quién ve qué: se explica y se para aquí.
    if (tiene(e, {"licencia"})) return {T("Crunchyroll no da permiso para este vídeo"), T("Prueba con otro episodio. Si pasa con todos, revisa tu suscripción.")};
    if (tiene(e, {"memoria"})) return {T("No queda memoria para el vídeo"), T("Cierra CrunchVita y ábrela otra vez.")};
    if (tiene(e, {"pedir el episodio: http 404"})) return {T("Este episodio ya no está disponible"), T("Puede que Crunchyroll lo haya retirado."), false};
    if (tiene(e, {"http 4"})) return {T("Crunchyroll cortó el vídeo"), T("Prueba otra vez. Si pasa siempre, puede que CrunchVita necesite una actualización.")};
    return {T("El episodio no se pudo reproducir"), T("Prueba otra vez o elige otro.")};
}

}  // namespace cv
