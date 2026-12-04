#pragma once
// « Installer sur… » (docs/CONCEPTION-deploiement.md) : ce que l'écran garde. Le moteur fait l'aperçu, l'envoi, le suivi et le
// rapport (/api/v2/deploy). Moteur plus ancien (404) : un POST /install/from par PS5 allumée, suivi par /tasks.
#include <cstdint>
#include <string>
#include <vector>

#include "core/json.hpp"

namespace center::deploy {

// kind : « file » (bibliothèque, disque, NAS, nuage), « item » (jeu installé ici, sa clé) ou « backup » (copie d'un disque d'ici).
struct Source {
    std::string title, tid, place, place_label, path;
    std::uint64_t bytes = 0;
    bool dir = false, pkg = false;
    std::string kind = "file", key;  // key : clé de l'objet, ou nom du dossier de la copie
    pbc::Json json() const {
        pbc::Json s = pbc::Json::object();
        s.set("kind", kind);
        if (kind == "item") { s.set("key", key); return s; }
        s.set("place", place);
        if (kind == "backup") { s.set("bundle", key); return s; }
        s.set("path", path); s.set("dir", dir); s.set("title", title); s.set("title_id", tid);
        return s;
    }
};
struct Disk { std::string id, instance, label; std::uint64_t free = 0; };  // instance vide : cette PS5
struct Target {
    int console = 0;
    std::string instance, name, disk, disk_label, why;
    std::uint64_t free = 0, need = 0;
    bool on = false, possible = false, wait = false;  // wait : éteinte, partira à son retour
};

// La place demandée par le moteur (install/options) : la taille et 512 Mio.
inline std::uint64_t need(const Source& s) { return s.bytes + (512ull << 20); }

}  // namespace center::deploy
