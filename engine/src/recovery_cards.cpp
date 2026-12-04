// Fiches de récupération (plan « sauvegarde sans oubli », C et B1) : pour les applis dont la remise demande plus qu'une
// réinstallation (Jelly5, Mortalfin, RetroArch, Crux2), ce qu'il faut garder, où c'est sur cette console, et par quel
// chemin ça revient (sauvegarde complète ou coffre). Lecture seule, calcul à la demande dans un fil borné, rien sur un
// tic. Les secrets ne sont jamais lus : on dit seulement s'ils existent et qu'ils passent par le coffre.
#include "engine.hpp"

#include <algorithm>
#include <memory>
#include <set>

#include "core/bounded.hpp"
#include "core/ours.hpp"
#include "core/fs.hpp"
#include "backup/full.hpp"

namespace pbc {

namespace {
Gate cards_gate{"recovery-cards"};

enum class Via : std::uint8_t { full, vault };
struct Want { const char* label; const char* path; Via via; const char* note; };  // path : « @ » = dossier de l'appli
struct Card { const char* tid; const char* name; std::vector<Want> wants; const char* check; };

// Chemins vus sur la PS5-01 le 27/11 (lecture seule) et dans les notes de reprise. « @ » = dossier de l'appli installée.
const std::vector<Card>& cards() {
    static const std::vector<Card> c = {
        {"PPSA99505", "Jelly5", {
             {"Compte et serveurs", "/user/download/PPSA99505", Via::full, "lisible seulement appli ouverte ; remis en entier"},
         }, "la bibliothèque du bon serveur s'affiche"},
        {"PPSA99141", "Mortalfin", {
             {"Serveur", "/data/jf-server", Via::full, ""},
             {"Utilisateur", "/data/jf-user", Via::full, ""},
             {"Identifiant d'utilisateur", "/data/jf-userid", Via::full, ""},
             {"Identifiant de l'appareil", "/data/jf-device-id", Via::full, ""},
             {"Session (jeton)", "/data/jf-token", Via::vault, "sans coffre : se reconnecter"},
         }, "le compte est accepté sans se reconnecter"},
        {"PPSA99169", "RetroArch", {
             {"Réglages", "@/retroarch.cfg", Via::full, ""},
             {"Réglages par cœur", "@/config", Via::full, ""},
             {"Listes de jeux", "@/playlists", Via::full, ""},
             {"BIOS", "@/system", Via::full, ""},
             {"Cœurs", "@/cores", Via::full, ""},
         }, "les listes de jeux s'affichent et un jeu démarre"},
        {"PPSA99249", "Crux2", {
             {"BIOS", "@/bios", Via::full, "remis à leur place exacte"},
         }, "un jeu PS2 démarre avec son BIOS"},
    };
    return c;
}

// Dossier de l'appli : l'interne d'abord, puis les disques USB (applis installées ailleurs).
std::string card_app_dir(const char* tid) {
    std::vector<std::string> roots = {"/data/homebrew"};
    for (int n = 0; n < 8; ++n) roots.push_back("/mnt/usb" + std::to_string(n) + "/homebrew");
    for (const auto& r : roots) if (fs::is_dir(fs::host(r + "/" + tid))) return r + "/" + tid;
    return {};
}

// B18 : une fiche automatique pour CHAQUE appli installée (pas seulement les quatre ci-dessus) : son dossier, et ses
// données de /user/download quand elle en a. Ni les nôtres, ni les jeux.
struct AutoApp { std::string tid, name; };
std::vector<AutoApp> auto_apps(const std::vector<Item>& items) {
    std::vector<AutoApp> out;
    std::set<std::string> seen;
    for (const auto& c : cards()) seen.insert(c.tid);
    seen.insert(kBackupCenterTid);
    seen.insert(kPs5CenterTid);
    std::set<std::string> games;
    for (const auto& it : items) if (it.title_id.size() == 9 && it.kind != Kind::app) games.insert(it.title_id);
    for (const auto& it : items) {
        if (it.kind != Kind::app || it.title_id.size() != 9 || !seen.insert(it.title_id).second) continue;
        out.push_back({it.title_id, it.title.empty() ? it.title_id : it.title});
    }
    // + les dossiers d'applis des disques (une appli sur clé USB pas encore relevée) : jamais un jeu connu
    std::vector<std::string> roots = {"/data/homebrew"};
    for (int n = 0; n < 8; ++n) roots.push_back("/mnt/usb" + std::to_string(n) + "/homebrew");
    for (const auto& r : roots) {
        std::vector<fs::Entry> es;
        if (!fs::list(fs::host(r), es)) continue;
        for (const auto& e : es)
            if (e.dir && e.name.size() == 9 && !games.count(e.name) && seen.insert(e.name).second) out.push_back({e.name, e.name});
    }
    // 29/11 (essai 9) : seulement les vraies applis : un dossier à leur numéro (interne, clé USB) ou des données dans
    // /user/download. Les dossiers de Home Screen Manager (« Outils », « Video »…) et ce qui n'a ni l'un ni l'autre : écartés.
    out.erase(std::remove_if(out.begin(), out.end(), [](const AutoApp& a) {
        return card_app_dir(a.tid.c_str()).empty() && !fs::is_dir(fs::host("/user/download/" + a.tid));
    }), out.end());
    std::sort(out.begin(), out.end(), [](const AutoApp& a, const AutoApp& b) { return a.name < b.name; });
    return out;
}

void measure(const std::string& host, int depth, std::uint64_t& bytes, std::uint64_t& files) {
    fs::Entry e;
    if (!fs::stat(host, e)) return;
    if (!e.dir) { bytes += e.size; ++files; return; }
    if (depth > 8) return;
    std::vector<fs::Entry> es;
    if (!fs::list(host, es)) return;
    for (const auto& c : es) measure(fs::join(host, c.name), depth + 1, bytes, files);
}
}  // namespace

// [{tid, name, installed, dir, check, files:[{label, path, via, note, present, bytes, files}], present, missing}]
Json Engine::recovery_cards_in(const Json& m, const std::vector<Item>& items) {
    bool vault = false;
    for (const auto& f : m["files"].items()) vault = vault || full::is_pbc_vault(f["path"].as_string());
    // Un fichier voulu est dans l'archive si une source est ce chemin ou un fichier dessous ; « @ » : le dossier de
    // l'appli, où qu'elle ait été (interne ou USB), reconnu à « /homebrew/<numéro> ».
    auto in_archive = [&m](const std::string& want, const char* tid) {
        const bool rel = want[0] == '@';
        const std::string tail = rel ? want.substr(1) : want;
        const std::string home = std::string("/homebrew/") + tid;
        for (const auto& f : m["files"].items()) {
            const std::string src = f["source"].as_string();
            if (rel) {
                const auto p = src.find(home);
                if (p == std::string::npos) continue;
                const std::string rest = src.substr(p + home.size());
                if (rest == tail || rest.rfind(tail + "/", 0) == 0) return true;
            } else if (src == tail || src.rfind(tail + "/", 0) == 0) return true;
        }
        return false;
    };
    Json out = Json::array();
    for (const auto& c : cards()) {
        Json card = Json::object();
        card.set("tid", c.tid);
        card.set("name", c.name);
        card.set("check", c.check);
        Json files = Json::array();
        std::int64_t ok = 0, missing = 0;
        for (const auto& w : c.wants) {
            Json f = Json::object();
            f.set("label", w.label);
            f.set("note", w.note);
            std::string st;
            if (w.via == Via::vault) st = vault ? "vault" : "no_vault";
            else st = in_archive(w.path, c.tid) ? "in" : "missing";
            if (st == "in" || st == "vault") ++ok; else ++missing;
            f.set("state", st);
            files.push(std::move(f));
        }
        card.set("files", std::move(files));
        card.set("ok", ok);
        card.set("missing", missing);
        out.push(std::move(card));
    }
    for (const auto& a : auto_apps(items)) {  // B18
        Json card = Json::object(), files = Json::array();
        card.set("tid", a.tid); card.set("name", a.name); card.set("auto", true); card.set("check", "l'appli s'ouvre comme avant");
        std::int64_t ok = 0, missing = 0;
        auto want = [&](const char* label, const std::string& path) {
            Json f = Json::object();
            f.set("label", label);
            const bool in = in_archive(path, a.tid.c_str());
            f.set("state", in ? "in" : "missing");
            (in ? ok : missing) += 1;
            files.push(std::move(f));
        };
        if (!card_app_dir(a.tid.c_str()).empty()) want("Appli", "@");  // une appli sans dossier à son numéro : ses données seulement
        if (fs::is_dir(fs::host("/user/download/" + a.tid))) want("Données de l'appli (/user/download)", "/user/download/" + a.tid);
        card.set("files", std::move(files)); card.set("ok", ok); card.set("missing", missing);
        out.push(std::move(card));
    }
    return out;
}

Json Engine::recovery_cards() {
    const bool vault = vault_exists();
    auto out = std::make_shared<Json>(Json::array());
    std::vector<Item> items;
    { MuGuard l(mu_, __FILE__, __LINE__); items = items_; }
    const auto autos = auto_apps(items);
    const bool ok = run_bounded(cards_gate, 6000, [out, vault, autos] {
        for (const auto& c : cards()) {
            Json card = Json::object();
            card.set("tid", c.tid);
            card.set("name", c.name);
            card.set("check", c.check);  // en français : la télé et le web traduisent (leurs N_())
            const std::string dir = card_app_dir(c.tid);
            card.set("installed", !dir.empty());
            card.set("dir", dir);
            Json files = Json::array();
            std::int64_t present = 0, missing = 0;
            for (const auto& w : c.wants) {
                std::string p = w.path;
                if (p[0] == '@') { if (dir.empty()) continue; p = dir + p.substr(1); }
                Json f = Json::object();
                f.set("label", w.label);
                f.set("path", p);
                f.set("via", w.via == Via::vault ? "vault" : "full");
                if (*w.note) f.set("note", w.note);
                std::uint64_t b = 0, n = 0;
                if (w.via == Via::vault) { fs::Entry e; n = fs::stat(fs::host(p), e) ? 1 : 0; }  // un secret : jamais lu, seulement vu
                else measure(fs::host(p), 0, b, n);
                f.set("present", n > 0);
                if (w.via == Via::full) { f.set("bytes", b); f.set("files", n); }
                else f.set("vault", vault);
                (n > 0 ? present : missing) += 1;
                files.push(std::move(f));
            }
            card.set("files", std::move(files));
            card.set("present", present);
            card.set("missing", missing);
            out->push(std::move(card));
        }
        for (const auto& a : autos) {  // B18 : présence seulement (un stat), jamais un parcours de l'appli entière
            Json card = Json::object(), files = Json::array();
            card.set("tid", a.tid); card.set("name", a.name); card.set("auto", true); card.set("check", "l'appli s'ouvre comme avant");
            const std::string dir = card_app_dir(a.tid.c_str());
            card.set("installed", !dir.empty());
            card.set("dir", dir);
            std::int64_t present = 0, missing = 0;
            auto want = [&](const char* label, const std::string& path) {
                Json f = Json::object();
                f.set("label", label); f.set("path", path); f.set("via", "full");
                const bool has = !path.empty() && fs::exists(fs::host(path));
                f.set("present", has);
                (has ? present : missing) += 1;
                files.push(std::move(f));
            };
            if (!dir.empty()) want("Appli", dir);
            if (fs::is_dir(fs::host("/user/download/" + a.tid))) want("Données de l'appli (/user/download)", "/user/download/" + a.tid);
            card.set("files", std::move(files)); card.set("present", present); card.set("missing", missing);
            out->push(std::move(card));
        }
    });
    Json r = Json::object();
    if (!ok) { r.set("error", "lecture des fiches trop longue"); r.set("cards", Json::array()); return r; }
    r.set("cards", *out);
    r.set("vault", vault);
    return r;
}

}  // namespace pbc
