// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
// Quand PS5 Center lance le moteur : la règle seule (aucun appel système), essayée sur l'hôte (tests/test_center_launch.cpp).
// Rien tant que le moteur répond. Chargeur muet (9021), moteur introuvable, lancement coupé ou relance en cours : on regarde
// de nouveau, de loin en loin, sans compter. Moteur envoyé mais qui ne répond pas, ou qui s'arrête : 3 envois au plus, de plus
// en plus espacés, puis on attend « Réessayer » (✕). Un moteur resté en marche 2 minutes remet le compte à zéro.
#include <cstdint>

namespace center::launch {

enum class Result { sent, restarting, missing, no_loader, disabled };   // ce qu'un essai a donné
constexpr int max_sends = 3;
constexpr std::uint64_t second = 1000000;

class Policy {
public:
    // Vrai : essayer maintenant (l'appelant rend le résultat avec done()). now : µs depuis le lancement de l'appli.
    bool due(std::uint64_t now, bool up) {
        if (up) {
            if (!up_since_) up_since_ = now ? now : 1;
            seen_ = true;
            lost_ = false;
            if (now - up_since_ > 120 * second) sends_ = 0;
            return false;
        }
        up_since_ = 0;
        if (seen_ && !lost_) { lost_ = true; next_ = now + 45 * second; }  // vu puis perdu : il se relance seul après une mise à jour
        if (!seen_ && now < 2 * second) return false;
        return !failed() && now >= next_;
    }
    void done(std::uint64_t now, Result r) {
        if (r == Result::sent) { ++sends_; next_ = now + (sends_ < max_sends ? 45 * static_cast<std::uint64_t>(sends_) : 20) * second; }
        else next_ = now + 15 * second;
        last_ = now;
    }
    void retry(std::uint64_t now) { sends_ = 0; next_ = now; lost_ = true; }
    // Vrai : 3 envois, et toujours rien 20 s après le dernier.
    bool gave_up(std::uint64_t now, bool up) const { return !up && sends_ >= max_sends && now >= last_ + 20 * second; }
    bool seen() const { return seen_; }
    int sends() const { return sends_; }

private:
    bool failed() const { return sends_ >= max_sends; }
    std::uint64_t next_ = 0, last_ = 0, up_since_ = 0;
    int sends_ = 0;
    bool seen_ = false, lost_ = false;
};

// Le marqueur de relance posé par le moteur vaut 2 minutes ; daté du futur (horloge fausse), il ne vaut rien.
inline bool marker_fresh(std::int64_t now, std::int64_t mtime) { return now >= mtime && now - mtime < 120; }

}  // namespace center::launch
