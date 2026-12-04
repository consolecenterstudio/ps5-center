// B22 (29/11) : ce que dit la carte « Sauvegarde complète » de Sauvegardes, d'après la dernière sauvegarde complète de
// CETTE PS5 (étape « full » de /api/v2/start : at, verified). Règles pures, testées sur le Mac (tests/test_full_card.cpp) ;
// la page web suit les mêmes (manage.js, fullCardState).
#pragma once
#include <cstdint>

namespace pbc::full_card {

enum State { never = 0, verified = 1, old = 2, unverified = 3 };

constexpr std::int64_t old_after_s = 30 * 86400;  // plus de 30 jours : « ancienne »

// never : jamais faite ; old : plus de 30 jours (ou une date dans le futur : l'heure a reculé) ; unverified : pas relue
// jusqu'au bout (incomplète) ; verified : tout va bien. Seul « verified » est en vert, les autres en orange.
inline State state(std::int64_t at, bool is_verified, std::int64_t now) {
    if (at <= 0) return never;
    if (now - at > old_after_s || now < at) return old;
    return is_verified ? verified : unverified;
}

inline bool warn(State s) { return s != verified; }

}  // namespace pbc::full_card
