#pragma once
// Jaquettes des listes de jeux de PS5 Center (lot 76). Même source que Backup Center : /api/v2/cover du moteur
// partagé (mêmes caches), avec la clé « tid:ps5:<titre> » (ou « tid:ps4: »), qui marche pour un jeu de n'importe quelle
// PS5 : le moteur prend sa jaquette dans la bibliothèque, sinon l'icône officielle, sinon celle d'une PS5 jumelée.
//
// Performance : seules les tuiles dessinées demandent leur image, une seule lecture par jeu (cache en mémoire), un fil
// à part pour lire et décoder, et la mémoire (32 vignettes de 128 × 128, 2 Mo) n'est prise qu'à la première demande.
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "center_http.hpp"
#include "gfx.hpp"

namespace center {

class Covers {
public:
    // Listes : 128 px, 32 vignettes (2 Mo). Grille de Jeux (lot 82) : sa taille exacte, 18 vignettes (trois rangées, 5 Mo) ;
    // la mémoire n'est prise qu'au premier affichage.
    explicit Covers(Endpoint ep, int px = 128, int count = 32, bool whole = false) : size(px), slots(count), contain(whole), ep_(std::move(ep)) {}
    const int size, slots;
    const bool contain;  // l'image entière, centrée (visionneuse) ; sinon un carré plein
    ~Covers() { stop(); }
    Covers(const Covers&) = delete;
    Covers& operator=(const Covers&) = delete;
    // Image prête, sinon demande son chargement (le plus récent d'abord) et renvoie une image vide.
    app::Image get(const std::string& key);
    std::uint64_t serial() const { return serial_.load(); }  // change quand une image arrive (ou manque)
    bool no_memory() const { return no_memory_.load(); }    // 29/11 : la réserve n'a pas pu être prise : jamais d'image, jamais d'arrêt
    void stop();

private:
    void loop();
    Endpoint ep_;
    std::mutex mu_;
    std::condition_variable cv_;
    std::unique_ptr<std::uint32_t[]> mem_;  // 29/11 : pris sans exception (new nothrow) : un refus ne fait pas planter l'appli
    std::atomic<bool> no_memory_{false};
    struct Slot { std::string key; bool ready = false, failed = false; std::uint64_t used = 0, at = 0; };
    std::vector<Slot> table_;
    std::deque<std::string> wanted_;
    std::uint64_t tick_ = 0;
    std::atomic<std::uint64_t> serial_{1};
    std::atomic<bool> quit_{false};
    std::thread thread_;
};

// La clé d'un jeu pour /api/v2/cover : « tid:ps4: » pour un CUSA, sinon « tid:ps5: ».
inline std::string cover_key(const std::string& tid, const std::string& kind = {}) {
    for (const char* p : {"shop:", "gal:", "galv:", "trp:"}) if (tid.rfind(p, 0) == 0) return tid;  // galerie (vignette, en grand), trophées
    if (tid.empty()) return tid;  // « shop:<id> » : icône de la Boutique
    return (kind == "game_ps4" || tid.rfind("CUSA", 0) == 0 ? "tid:ps4:" : "tid:ps5:") + tid;
}

}  // namespace center
