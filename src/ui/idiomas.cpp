#include "idiomas.h"

#include <algorithm>

#include "api/textos.h"

namespace cv {

namespace {
constexpr Rect MARCO{70, 44, 820, 424};
Rect lista(int c) { return {MARCO.x + 16 + c * 402, MARCO.y + 66, 386, MARCO.h - 80}; }
}  // namespace

void PanelIdiomas::abre(const IdiomasEpisodio& i) {
    i_ = i;
    const auto antes = [](const std::string& a, const std::string& b) { return ordenIdioma(a) < ordenIdioma(b); };
    std::stable_sort(i_.subs.begin(), i_.subs.end(), antes);
    std::stable_sort(i_.audios.begin(), i_.audios.end(), [&](auto& a, auto& b) { return antes(a.first, b.first); });
    audio = i.audio, subtitulos = i.subtitulos, col_ = 1, abierto_ = true;
    rellena();
    for (Lista& l : l_)
        for (int k = 0; k < (int)l.filas.size(); k++) if (l.filas[k].marcada) l.sel = k, l.ve();
}

void PanelIdiomas::rellena() {
    std::vector<Opcion> a, s;
    for (auto& x : i_.audios) a.push_back({nombreIdioma(x.first), "", [this, c = x.first] { audio = c, rellena(); }, x.first == audio});
    for (auto& x : i_.subs) s.push_back({nombreIdioma(x), "", [this, c = x] { subtitulos = c, rellena(); }, x == subtitulos});
    l_[0].filas = std::move(a), l_[1].filas = std::move(s);
}

std::vector<Accion> PanelIdiomas::pie() {
    return {{vt::BTN_CONFIRM, T("Elegir"), [this] { l_[col_].acepta(); }},
            {vt::BTN_CANCEL, cambiado() ? T("Aplicar") : T("Cerrar"), [this] { abierto_ = false; }}};
}

bool PanelIdiomas::mueve(Input& in) {
    if (in.pressed(vt::BTN_SELECT)) return abierto_ = false, true;
    if (in.pressed(vt::BTN_LEFT)) col_ = 0;
    if (in.pressed(vt::BTN_RIGHT)) col_ = 1;
    if (in.touchBegan) for (int c = 0; c < 2; c++) if (lista(c).contains(in.tx, in.ty)) col_ = c;
    if (!ejecutaPie(pie(), in)) {
        l_[col_].mueve(in, lista(col_));
        if (in.tapped && !MARCO.contains(in.tapX, in.tapY)) abierto_ = false;
    }
    return !abierto_;
}

void PanelIdiomas::dibuja() {
    g_gfx.rect(0, 0, 960, 544, c::velo);
    caja(MARCO, 16, c::panel);
    const char* const t[] = {T("Audio"), T("Subtítulos")};
    for (int c = 0; c < 2; c++) {
        titular(lista(c).x + 18, MARCO.y + 22, 23, c == col_ || g_dedo ? c::texto : c::suave, t[c]);
        l_[c].dibuja(lista(c), c == col_);
    }
    g_gfx.rect(MARCO.x + 409, MARCO.y + 70, 1, MARCO.h - 90, c::carril);
    dibujaPie(pie());
}

}  // namespace cv
