#pragma once
// Démarrage de PS5 Center : ce qui est lu avant le premier écran, et ce qui attend.
// Avant le premier écran : l'atlas Inter, les deux polices Inter (latin étendu, grec, cyrillique : 2 × 124 Ko), et
// l'arabe (100 Ko) si l'interface est en arabe. La police des idéogrammes de la langue choisie (chinois, japonais,
// coréen : ~2 Mo) est « lourde » : un premier écran (logo) s'affiche d'abord, puis elle est lue, puis l'appli.
// i18n::tv_renderable (partagé avec Backup Center) ne regarde que la police de la langue choisie : présente, ou
// attendue (fonts::expect). Après le premier écran rempli : les autres polices (noms de jeux ou de consoles dans une
// autre écriture), une par image, puis les sons. Une police ajoutée plus tard sert dès l'image suivante.
#include <string_view>

#include "fonts.hpp"

namespace center::start {

// Police de secours de la langue de l'interface (Inter pour le latin et le cyrillique).
inline app::fonts::Slot language_slot(std::string_view code) { return app::fonts::language_slot(code); }

// La police lourde de la langue choisie (idéogrammes), lue après le premier affichage ; slot_count : aucune.
inline app::fonts::Slot heavy_slot(std::string_view code) {
    const app::fonts::Slot s = app::fonts::language_slot(code);
    return s >= app::fonts::cjk_sc && s <= app::fonts::cjk_kr ? s : app::fonts::slot_count;
}

// Lue avant le premier affichage : Inter, et l'arabe pour une interface en arabe.
inline bool needed_first(app::fonts::Slot s, std::string_view code) {
    return s == app::fonts::inter_medium || s == app::fonts::inter_semibold || (s == app::fonts::arabic && code == "ar");
}

}  // namespace center::start
