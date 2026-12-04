// Archive ZIP venue d'Internet (boutique) : lue en flux, bornée, rien n'est cru sur parole. Voir zip.hpp pour les sauvegardes JKSV.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "core/zip.hpp"

namespace pbc::unzip {

struct Limits { std::uint64_t entries = 20000, total = 8ull << 30, central = 16ull << 20; };

// Les entrées, après tous les contrôles : un seul dossier `root` en tête, ni « .. », ni chemin absolu, ni lien, ni nom en double
// (même à la casse près), ni chiffrement, ni zip64, ni taille dépliée trop grande.
bool list(const std::string& host_zip, const std::string& root, const Limits& lim, std::vector<zip::Entry>& out, std::string& error);
// Déplie tout sous `host_dir` (qui ne doit pas exister) ; le CRC de chaque fichier est vérifié. En cas d'échec, `host_dir` est retiré.
// `strip` : le dossier de tête, absent à l'arrivée. `step` : octets écrits (faux : arrêter).
bool extract(const std::string& host_zip, const std::vector<zip::Entry>& entries, const std::string& strip, const std::string& host_dir,
             const std::function<bool(std::uint64_t)>& step, std::string& error);

}  // namespace pbc::unzip
