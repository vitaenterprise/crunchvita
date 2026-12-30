// Lectura de tarjetas, con respuestas inventadas que tienen la forma de las de Crunchyroll.
#include <cstdio>

#include "../src/api/catalogo.h"

static int fallos = 0;
#define COMPRUEBA(c) \
    do { if (!(c)) { fallos++; fprintf(stderr, "FALLO %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static bool lee(const char* t, cv::Obra& o) { o = {}; auto j = vt::jparse(t, nullptr); return j && cv::lee_obra(*j, o); }

int main() {
    cv::Obra o;
    COMPRUEBA(lee(R"({"type":"series","id":"S1","title":"Una","description":" x ","images":{"poster_tall":[[{"source":"https://w/imgsrv/60x90/catalog/crunchyroll/a.jpg"}]]},
        "series_metadata":{"season_count":2,"episode_count":30,"series_launch_year":2023}})", o));
    COMPRUEBA(!o.episodio && o.sinopsis == "x" && o.alta == "catalog/crunchyroll/a.jpg" && o.ancha.empty() && o.detalle == "2023  ·  2 temporadas");
    COMPRUEBA(lee(R"({"playhead":600,"fully_watched":false,"panel":{"type":"episode","id":"E1","title":"Uno","episode_metadata":{"series_id":"S1","series_title":"Una",
        "episode":"3","season_number":2,"duration_ms":1200000,"is_premium_only":true,"versions":[{"audio_locale":"ja-JP","guid":"J1"}]}}})", o));
    COMPRUEBA(o.episodio && o.serie == "S1" && o.detalle == "T2 E3" && o.dura == 1200 && o.avance() == 0.5 && o.premium);
    COMPRUEBA(o.version("ja-JP") == "J1" && o.version("es-419") == "E1");
    COMPRUEBA(lee(R"({"id":"E2","title":"Dos","series_id":"S1","season_id":"T","duration_ms":1000,"episode":"4","images":{"thumbnail":[[{"source":"x/catalog/b"}]]},"versions":null})", o));
    COMPRUEBA(o.episodio && o.ancha == "catalog/b" && o.detalle == "E4" && o.versiones.empty());
    COMPRUEBA(!lee(R"({"type":"movie_listing","id":"P","title":"Peli"})", o) && !lee(R"({"type":"series","title":"sin id"})", o) && !lee("[]", o) && !lee(R"({"panel":null})", o));
    COMPRUEBA(cv::imagen("", 1, 2).empty() && cv::imagen("catalog/a", 180, 270).find("width=180,height=270/catalog/a") != std::string::npos);
    printf(fallos ? "catalogo: %d fallos\n" : "catalogo: bien\n", fallos);
    return fallos != 0;
}
