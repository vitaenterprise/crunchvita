#include "catalogo.h"

#include <algorithm>
#include <map>

#include "core/util.h"
#include "crunchyroll.h"
#include "textos.h"

namespace cv {

using namespace vt;

namespace {

// images.poster_tall es una lista de listas con la misma imagen en varios tamaños: basta la ruta del original.
std::string origen(const JVal& v, const char* clase) {
    const std::string u = jstr(v, (std::string("images.") + clase + ".0.0.source").c_str());
    const size_t p = u.find("/catalog/");
    return p == std::string::npos ? "" : u.substr(p + 1);
}

const JVal* lista_de(const JDocPtr& j, const char* donde = "data") {
    const JVal* d = j ? jget(*j, donde) : nullptr;
    return d && d->IsArray() ? d : nullptr;
}

void lee_obras(const JVal& d, std::vector<Obra>& o) {
    for (auto& x : d.GetArray()) {
        Obra y;
        if (lee_obra(x, y)) o.push_back(std::move(y));
    }
}

}  // namespace

std::string imagen(const std::string& origen, int w, int h) {
    if (origen.empty()) return "";
    return "https://imgsrv.crunchyroll.com/cdn-cgi/image/format=jpeg,quality=80,fit=cover,width=" + std::to_string(w) + ",height=" +
           std::to_string(h) + "/" + origen;
}

std::string Obra::version(const std::string& audio) const {
    for (auto& v : versiones) if (v.first == audio) return v.second;
    return id;
}

bool lee_obra(const JVal& x, Obra& o) {
    const JVal* panel = jget(x, "panel");
    const JVal& v = panel && panel->IsObject() ? *panel : x;
    const std::string tipo = jstr(v, "type");
    o.id = jstr(v, "id"), o.titulo = jstr(v, "title"), o.sinopsis = trim(jstr(v, "description"));
    if (o.id.empty() || o.titulo.empty()) return false;
    const JVal* m = jget(v, "episode_metadata");
    if (!m && jget(v, "season_id") && jget(v, "duration_ms")) m = &v;  // en una temporada los datos van sueltos
    o.episodio = m != nullptr;
    if (m) {
        o.serie = jstr(*m, "series_id"), o.tituloSerie = jstr(*m, "series_title"), o.numero = jstr(*m, "episode"), o.temporada = jstr(*m, "season_id");
        o.dura = (int)(jint(*m, "duration_ms") / 1000), o.premium = jbool(*m, "is_premium_only");
        if (const JVal* vs = jget(*m, "versions"))
            if (vs->IsArray()) for (auto& y : vs->GetArray()) o.versiones.push_back({jstr(y, "audio_locale"), jstr(y, "guid")});
        const std::string t = jstr(*m, "season_number");
        o.detalle = o.numero.empty() ? "" : t.empty() || t == "0" ? "E" + o.numero : str_printf(T("T%s E%s"), t.c_str(), o.numero.c_str());
        o.ancha = origen(v, "thumbnail");
        o.visto = (int)jint(x, "playhead"), o.completo = jbool(x, "fully_watched");
        return !o.serie.empty();
    }
    if (tipo != "series") return false;  // películas sueltas y música: la app aún no las abre
    o.temporadas = (int)jint(v, "series_metadata.season_count"), o.episodios = (int)jint(v, "series_metadata.episode_count");
    const std::string ano = jstr(v, "series_metadata.series_launch_year");
    if (o.temporadas > 1) o.detalle = str_printf(T("%d temporadas"), o.temporadas);
    else if (o.episodios > 0) o.detalle = o.episodios == 1 ? T("1 episodio") : str_printf(T("%d episodios"), o.episodios);
    if (!ano.empty() && ano != "0") o.detalle = ano + (o.detalle.empty() ? "" : "  ·  " + o.detalle);
    o.alta = origen(v, "poster_tall"), o.ancha = origen(v, "poster_wide");
    return true;
}

JDocPtr Catalogo::pide(const std::string& ruta, std::string* error) {
    return api_.datos(ruta + (contains(ruta, "?") ? "&" : "?") + "preferred_audio_language=" + audio(), error);
}

bool Catalogo::inicio(std::vector<Coleccion>& c, std::string* error) {
    const std::string yo = api_.cuenta(error);
    if (yo.empty()) return false;
    JDocPtr j = pide("/content/v2/discover/" + yo + "/home_feed?n=40&start=0", error);
    const JVal* d = lista_de(j);
    if (!d) return false;
    c.clear();
    for (auto& x : d->GetArray()) {
        const std::string clase = jstr(x, "response_type"), recurso = jstr(x, "resource_type");
        Coleccion k;
        k.titulo = trim(jstr(x, "title"));
        if (k.titulo.empty()) continue;
        if (recurso == "curated_collection" && clase == "series") {
            const JVal* ids = jget(x, "ids");
            if (!ids || !ids->IsArray()) continue;
            std::string l;
            int n = 0;
            for (auto& i : ids->GetArray()) if (n++ < 20) l += (l.empty() ? "" : ",") + jstr(&i);
            if (l.empty()) continue;
            k.ruta = "/content/v2/cms/objects/" + l;
        } else if (recurso == "dynamic_collection" && (clase == "history" || clase == "watchlist" || clase == "recommendations" || clase == "browse" || clase == "recent_episodes")) {
            // El enlace trae ya su idioma, y el de novedades pide 100 de golpe.
            std::string r = jstr(x, "link");
            const size_t p = r.find('?');
            std::string q;
            if (p != std::string::npos) {
                for (size_t i = p + 1; i < r.size();) {
                    const size_t f = std::min(r.find('&', i), r.size());
                    const std::string t = r.substr(i, f - i);
                    if (!starts_with(t, "locale=") && !starts_with(t, "n=")) q += t + "&";
                    i = f + 1;
                }
                r.resize(p);
            }
            if (!starts_with(r, "/content/")) continue;
            k.ruta = r + "?" + q + "n=20";
            if (clase == "history") k.clase = Coleccion::Seguir;
            // En un perfil que no es el principal, el enlace de la lista da 400; esta forma vale en todos.
            if (clase == "watchlist") k.clase = Coleccion::Lista, k.ruta = "/content/v2/discover/" + yo + "/watchlist?order=desc&n=20";
        } else {
            continue;
        }
        c.push_back(std::move(k));
    }
    // Lo que el usuario tiene a medias, siempre lo primero.
    std::stable_partition(c.begin(), c.end(), [](const Coleccion& k) { return k.clase == Coleccion::Seguir; });
    if (c.empty() && error) *error = "el inicio ha llegado vacío";
    return !c.empty();
}

bool Catalogo::carga(const std::string& ruta, std::vector<Obra>& o, std::string* error) {
    JDocPtr j = pide(ruta, error);
    const JVal* d = lista_de(j);
    if (!d) return false;
    lee_obras(*d, o);
    return true;
}

bool Catalogo::busca(const std::string& t, std::vector<Obra>& o, std::string* error, int n) {
    JDocPtr j = pide("/content/v2/discover/search?type=series&n=" + std::to_string(n) + "&q=" + url_encode(t), error);
    const JVal* d = lista_de(j);
    if (!d) return false;
    for (auto& g : d->GetArray())
        if (const JVal* i = jget(g, "items")) if (i->IsArray()) lee_obras(*i, o);
    return true;
}

bool Catalogo::lista(std::vector<Obra>& o, std::string* error) {
    const std::string yo = api_.cuenta(error);
    return !yo.empty() && carga("/content/v2/discover/" + yo + "/watchlist?order=desc&n=100", o, error);
}

bool Catalogo::aMedias(Obra& o, std::string* error) {
    const std::string yo = api_.cuenta(error);
    std::vector<Obra> v;
    if (yo.empty() || !carga("/content/v2/discover/" + yo + "/history?n=20", v, error)) return false;
    for (Obra& x : v) if (!x.completo) return o = std::move(x), true;
    return true;
}

void Catalogo::avances(std::vector<Obra>& o) {
    const std::string yo = api_.cuenta(nullptr);
    if (yo.empty()) return;
    std::map<std::string, Obra*> por;
    for (size_t i = 0; i < o.size();) {
        std::string l;
        for (size_t n = 0; i < o.size() && n < 50; i++, n++) l += (n ? "," : "") + o[i].id, por[o[i].id] = &o[i];
        JDocPtr j = api_.datos("/content/v2/" + yo + "/playheads?content_ids=" + l, nullptr);
        if (const JVal* d = lista_de(j))
            for (auto& x : d->GetArray()) {
                auto p = por.find(jstr(x, "content_id"));
                if (p != por.end()) p->second->visto = (int)jint(x, "playhead"), p->second->completo = jbool(x, "fully_watched");
            }
    }
}

bool Catalogo::ficha(const std::string& id, Ficha& f, std::string* error) {
    JDocPtr t = pide("/content/v2/cms/series/" + id + "/seasons", error);
    const JVal* d = lista_de(t);
    if (!d) return false;
    for (auto& x : d->GetArray()) {
        const std::string n = jstr(x, "season_number"), t = jstr(x, "title");  // varias pueden llamarse igual
        f.temporadas.push_back({jstr(x, "id"), n.empty() || n == "0" ? t : str_printf(T("T%s"), n.c_str()) + "  ·  " + t});
    }
    // Lo demás ayuda, pero sin ello la ficha también sirve.
    if (f.serie.sinopsis.empty() || f.serie.ancha.empty()) {
        std::vector<Obra> o;
        if (carga("/content/v2/cms/objects/" + id, o, nullptr) && !o.empty()) f.serie = o[0];
    }
    std::vector<Obra> s;
    if (carga("/content/v2/discover/up_next/" + id, s, nullptr) && !s.empty()) f.sigue = s[0];
    const std::string yo = api_.cuenta(nullptr);
    if (JDocPtr j = api_.datos("/content/v2/" + yo + "/watchlist?content_ids=" + id, nullptr))
        if (const JVal* w = lista_de(j))
            for (auto& x : w->GetArray()) f.enLista |= jstr(x, "id") == id;
    return true;
}

bool Catalogo::episodios(const std::string& temporada, std::vector<Obra>& o, std::string* error) {
    if (!carga("/content/v2/cms/seasons/" + temporada + "/episodes", o, error)) return false;
    avances(o);
    return true;
}

bool Catalogo::ponEnLista(const std::string& serie, bool si, std::string* error) {
    const std::string yo = api_.cuenta(error);
    if (yo.empty()) return false;
    const std::string r = "/content/v2/" + yo + "/watchlist";
    return si ? api_.manda("POST", r, "{\"content_id\":" + json_string(serie) + "}", error) : api_.manda("DELETE", r + "/" + serie, "", error);
}

}  // namespace cv
