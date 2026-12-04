// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// La PS5 annonce son arrêt ou son redémarrage par deux drapeaux du système (repérés par ShadowMountPlus, GPL-3.0).
// SHUTDOWN_ON_GOING : le moteur se ferme tout de suite. L'écran d'accueil qui se ferme (drapeau seul) : plus rien de neuf
// (montage, relevé), sans s'arrêter — c'est aussi le début d'une mise en veille, dont on revient. Lecture seule, sans attente.
#include <cstdint>

namespace pbc::power {

enum class Now { run, quiet, stop };

// info : drapeau « SceSystemStateMgrInfo » (état dans les 16 bits bas) ; status : « SceSystemStateMgrStatus ». Zéro : illisible.
inline Now decide(std::uint64_t info, std::uint64_t status) {
    const unsigned state = static_cast<unsigned>(info & 0xFFFFu);
    if (state == 100) return Now::stop;                                          // SHUTDOWN_ON_GOING
    if (state == 300 || state == 500 || (status & 0x200000u)) return Now::quiet;  // veille qui commence, accueil qui se ferme
    return Now::run;
}

Now now();  // rapide (deux lectures) ; Now::run si la console ne dit rien (Mac, droits)

}  // namespace pbc::power
