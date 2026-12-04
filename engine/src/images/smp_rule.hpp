// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Quand lancer NOTRE ShadowMount : seulement si celui de la console est absent depuis un bon moment. À l'arrêt et au
// redémarrage, la PS5 ferme le sien quelques secondes avant de s'éteindre : le nôtre ne doit surtout pas le remplacer là
// (vu le 2026-11-25). Au démarrage, Payload Manager lance le sien après nous.
#include <cstdint>

namespace pbc {
class SmpRule {
public:
    // now : secondes ; running : le sien tourne. Vrai : le nôtre peut démarrer.
    bool may_start(std::int64_t now, bool running) {
        if (running) { seen_ = true; since_ = 0; return false; }
        if (!since_ || now < since_) since_ = now;
        return now - since_ >= (seen_ ? 300 : 90);
    }
private:
    bool seen_ = false;
    std::int64_t since_ = 0;
};
}  // namespace pbc
