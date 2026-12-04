// C30, voie A : la barre d'infos en jeu des outils déjà installés (PrefBar, onionHEN). PS5 Center ne dessine rien et
// n'injecte rien : il regarde seulement si l'outil est là (lecture de fichiers, bornée, à la demande) et, pour onionHEN,
// prépare le réglage par son propre moyen documenté (config.ini, [overlay] enabled). Ce réglage est coupé par défaut
// (Dépannage, « overlay_toggle ») : essai sur une console seulement avec l'accord du propriétaire. Le fichier est copié
// avant d'être réécrit. Rien au démarrage du moteur ni dans sa boucle.
#include "engine.hpp"

#include <algorithm>
#include <map>
#include <sstream>
#include <vector>

#include "core/bounded.hpp"
#include "core/fs.hpp"

namespace pbc {

namespace {
Gate overlay_gate{"overlay-files"};
const char* const kOnionPaths[] = {"/data/OnionHEN/config.ini", "/user/data/OnionHEN/config.ini"};
const char* const kPrefBarDir = "/data/prefbar";

// [overlay] enabled du fichier d'onionHEN : 1 allumée, 0 coupée, -1 pas dit (onionHEN la montre alors par défaut).
int ini_overlay(const std::string& text) {
    std::istringstream in(text);
    std::string line, section;
    while (std::getline(in, line)) {
        const auto a = line.find_first_not_of(" \t\r");
        if (a == std::string::npos || line[a] == ';' || line[a] == '#') continue;
        if (line[a] == '[') { section = line.substr(a + 1, line.find(']') == std::string::npos ? std::string::npos : line.find(']') - a - 1); continue; }
        if (section != "overlay") continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(a, eq - a), v = line.substr(eq + 1);
        while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
        const auto b = v.find_first_not_of(" \t");
        v = b == std::string::npos ? std::string() : v.substr(b, v.find_last_not_of(" \t\r") - b + 1);
        if (k == "enabled") return v == "true" || v == "1" ? 1 : 0;
    }
    return -1;
}

// Le même fichier avec [overlay] enabled réécrit (ajouté s'il manque) ; le reste ne bouge pas.
std::string ini_set_overlay(const std::string& text, bool on) {
    std::istringstream in(text);
    std::string line, section, out;
    bool done = false, had_section = false;
    while (std::getline(in, line)) {
        const auto a = line.find_first_not_of(" \t\r");
        if (a != std::string::npos && line[a] == '[') {
            if (section == "overlay" && !done) { out += std::string("enabled=") + (on ? "true" : "false") + "\n"; done = true; }
            section = line.substr(a + 1, line.find(']') == std::string::npos ? std::string::npos : line.find(']') - a - 1);
            had_section = had_section || section == "overlay";
        } else if (section == "overlay" && a != std::string::npos && line[a] != ';' && line[a] != '#') {
            const auto eq = line.find('=');
            std::string k = eq == std::string::npos ? std::string() : line.substr(a, eq - a);
            while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
            if (k == "enabled") { out += std::string("enabled=") + (on ? "true" : "false") + "\n"; done = true; continue; }
        }
        out += line + "\n";
    }
    if (!done) out += std::string(had_section ? "" : "\n[overlay]\n") + "enabled=" + (on ? "true" : "false") + "\n";
    return out;
}

// --- Réglages d'onionHEN (29/11, propriétaire : « comme Oignon, des menus pour activer des choses », ventilateurs) -------
// Une liste blanche, tirée du fichier d'onionHEN lui-même (schéma 1, valeurs écrites dans ses commentaires). Jamais :
// kstuff, le jailbreak des applis, le journal, la reprise après repos. Ventilateurs bornés à 60–80 °C (étude C31).
struct OnionKey { const char* section; const char* key; const char* type; std::vector<std::string> choices; int min, max; };
const std::vector<OnionKey>& onion_schema() {
    static const std::vector<OnionKey> k = {
        {"cooling", "fan_control", "choice", {"automatic", "temperature_threshold"}, 0, 0},
        {"cooling", "temperature_threshold_celsius", "int", {}, 60, 80},
        {"overlay", "enabled", "bool", {}, 0, 0},
        {"overlay", "show_fps", "bool", {}, 0, 0},
        {"overlay", "show_cpu", "bool", {}, 0, 0},
        {"overlay", "show_gpu", "bool", {}, 0, 0},
        {"overlay", "show_memory", "bool", {}, 0, 0},
        {"overlay", "show_fan_duty", "bool", {}, 0, 0},
        {"overlay", "show_ip_address", "bool", {}, 0, 0},
        {"overlay", "background", "bool", {}, 0, 0},
        {"overlay", "edge", "choice", {"top", "bottom"}, 0, 0},
        {"overlay", "align", "choice", {"left", "center", "right"}, 0, 0},
        {"overlay", "font_size", "choice", {"small", "medium", "large"}, 0, 0},
        {"overlay", "cpu_usage_mode", "choice", {"average", "per_core"}, 0, 0},
        {"shortcuts", "toolbox", "choice", {"off", "l2_r3", "long_share", "share"}, 0, 0},
        {"shortcuts", "cheats_menu", "choice", {"off", "r3_l3", "l2_triangle", "long_options", "long_share", "share"}, 0, 0},
        {"home_screen", "show_title_ids", "bool", {}, 0, 0},
        {"game_menu", "show_onionhen_options", "bool", {}, 0, 0},
        {"startup", "open_after_load", "choice", {"none", "home_menu"}, 0, 0},
        {"startup", "show_thanks", "bool", {}, 0, 0},
        {"toolbox", "language", "choice", {"system", "zh-Hans", "zh-Hant", "en", "ja", "ko", "fr", "de", "it", "es", "pt-BR", "pl", "ru", "ar", "th"}, 0, 0},
        {"cheats", "mirror", "choice", {"auto", "github", "cnb"}, 0, 0},
    };
    return k;
}

std::string trim_ws(const std::string& v) {
    const auto b = v.find_first_not_of(" \t\r");
    return b == std::string::npos ? std::string() : v.substr(b, v.find_last_not_of(" \t\r") - b + 1);
}

// Toutes les valeurs « section.clé » du fichier (commentaires ignorés).
std::map<std::string, std::string> ini_values(const std::string& text) {
    std::map<std::string, std::string> out;
    std::istringstream in(text);
    std::string line, section;
    while (std::getline(in, line)) {
        const std::string t = trim_ws(line);
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;
        if (t[0] == '[') { section = trim_ws(t.substr(1, t.find(']') == std::string::npos ? std::string::npos : t.find(']') - 1)); continue; }
        const auto eq = t.find('=');
        if (eq == std::string::npos) continue;
        out[section + "." + trim_ws(t.substr(0, eq))] = trim_ws(t.substr(eq + 1));
    }
    return out;
}

// Le même fichier avec section.clé réécrite (ajoutée à la fin de sa section, ou dans une section neuve) ; le reste ne bouge pas.
std::string ini_set(const std::string& text, const std::string& sec, const std::string& key, const std::string& value) {
    std::istringstream in(text);
    std::string line, section, out;
    bool done = false, had = false;
    const std::string w = key + "=" + value + "\n";
    while (std::getline(in, line)) {
        const std::string t = trim_ws(line);
        if (!t.empty() && t[0] == '[') {
            if (section == sec && !done) {  // fin de la bonne section : on ajoute avant les lignes vides qui la terminent
                std::size_t cut = out.size();
                while (cut >= 2 && out[cut - 1] == '\n' && out[cut - 2] == '\n') --cut;
                out.insert(cut, w);
                done = true;
            }
            section = trim_ws(t.substr(1, t.find(']') == std::string::npos ? std::string::npos : t.find(']') - 1));
            had = had || section == sec;
        } else if (section == sec && !t.empty() && t[0] != ';' && t[0] != '#') {
            const auto eq = t.find('=');
            if (eq != std::string::npos && trim_ws(t.substr(0, eq)) == key) { if (!done) out += w; done = true; continue; }
        }
        out += line + "\n";
    }
    if (!done) out += std::string(had ? "" : "\n[" + sec + "]\n") + w;
    return out;
}

const OnionKey* onion_key(const std::string& id) {
    for (const auto& k : onion_schema()) if (id == std::string(k.section) + "." + k.key) return &k;
    return nullptr;
}

bool onion_valid(const OnionKey& k, const std::string& v) {
    if (std::string(k.type) == "bool") return v == "true" || v == "false";
    if (std::string(k.type) == "choice") return std::find(k.choices.begin(), k.choices.end(), v) != k.choices.end();
    if (v.empty() || v.size() > 3 || v.find_first_not_of("0123456789") != std::string::npos) return false;
    const int n = std::stoi(v);
    return n >= k.min && n <= k.max;
}
}  // namespace

// {tools: [{id, name, installed, path?, enabled?, can_toggle, trial}], toggle_on} ; lecture seule, 2 s au plus.
Json Engine::overlay_tools() {
    struct Found { bool prefbar = false; std::string onion_path; int onion_on = -1; };
    auto f = std::make_shared<Found>();
    const bool ok = run_bounded(overlay_gate, 2000, [f] {
        f->prefbar = fs::is_dir(fs::host(kPrefBarDir));
        for (const char* p : kOnionPaths) {
            std::string t;
            if (!fs::read(fs::host(p), t, 1u << 20)) continue;
            f->onion_path = p;
            f->onion_on = ini_overlay(t);
            break;
        }
    });
    Json out = Json::object(), tools = Json::array();
    out.set("read", ok);
    Json pb = Json::object();
    pb.set("id", "prefbar"); pb.set("name", "PrefBar"); pb.set("installed", ok && f->prefbar);
    pb.set("can_toggle", false);  // pas de réglage documenté pour l'allumer : triple appui sur le pavé tactile, pendant une partie
    tools.push(pb);
    Json on = Json::object();
    on.set("id", "onionhen"); on.set("name", "onionHEN"); on.set("installed", ok && !f->onion_path.empty());
    if (ok && !f->onion_path.empty()) { on.set("path", f->onion_path); on.set("enabled", f->onion_on != 0); }
    on.set("can_toggle", true);
    tools.push(on);
    out.set("tools", tools);
    out.set("toggle_on", center_feature_now("overlay_toggle"));  // essai à faire : coupé par défaut
    return out;
}

bool Engine::overlay_set(const Json& b, std::string& error) {
    if (!center_feature("overlay_toggle")) { error = "réglage de la barre en jeu coupé (Dépannage) : essai à faire avec l'accord du propriétaire"; return false; }
    if (b["tool"].as_string() != "onionhen" || !b.has("enabled")) { error = "seul onionHEN se règle d'ici"; return false; }
    const bool on = b["enabled"].as_bool();
    auto res = std::make_shared<std::string>();
    if (!run_bounded(overlay_gate, 3000, [res, on] {
            int done = 0;
            for (const char* p : kOnionPaths) {  // onionHEN lit les deux : les deux sont tenus pareils
                std::string t;
                if (!fs::read(fs::host(p), t, 1u << 20)) continue;
                if (!fs::write_atomic(fs::host(std::string(p) + ".pbc-avant"), t)) { *res = "copie de sûreté impossible : rien n'est changé"; return; }
                if (!fs::write_atomic(fs::host(p), ini_set_overlay(t, on))) { *res = "le fichier d'onionHEN n'a pas pu être écrit"; return; }
                ++done;
            }
            if (!done) *res = "onionHEN introuvable sur cette PS5";
        })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
    if (!res->empty()) { error = *res; return false; }
    log("barre en jeu : onionHEN %s (prise en compte au prochain lancement d'onionHEN)", on ? "allumée" : "coupée");
    return true;
}

// {installed, read, path?, toggle_on, settings: [{id, type, value, choices?, min?, max?}]} ; lecture seule, 2 s au plus.
Json Engine::onion_settings() {
    struct Found { std::string path, text; };
    auto f = std::make_shared<Found>();
    const bool ok = run_bounded(overlay_gate, 2000, [f] {
        for (const char* p : kOnionPaths) {
            std::string t;
            if (!fs::read(fs::host(p), t, 1u << 20)) continue;
            f->path = p; f->text = std::move(t);
            break;
        }
    });
    Json out = Json::object(), list = Json::array();
    out.set("read", ok);
    out.set("installed", ok && !f->path.empty());
    out.set("toggle_on", center_feature_now("overlay_toggle"));  // même réglage que la barre en jeu : coupé par défaut
    if (ok && !f->path.empty()) {
        out.set("path", f->path);
        const auto vals = ini_values(f->text);
        for (const auto& k : onion_schema()) {
            const std::string id = std::string(k.section) + "." + k.key;
            Json x = Json::object();
            x.set("id", id);
            x.set("type", std::string(k.type));
            const auto it = vals.find(id);
            if (it != vals.end()) x.set("value", it->second);  // absente : onionHEN prend sa valeur par défaut
            if (!k.choices.empty()) { Json c = Json::array(); for (const auto& v : k.choices) c.push(v); x.set("choices", c); }
            if (std::string(k.type) == "int") { x.set("min", static_cast<std::int64_t>(k.min)); x.set("max", static_cast<std::int64_t>(k.max)); }
            list.push(std::move(x));
        }
        out.set("origin", fs::exists(fs::host(f->path + ".pbc-origine")));  // « Revenir au réglage d'origine » possible
    }
    out.set("settings", list);
    return out;
}

// {set: {"section.clé": "valeur", …}} ou {restore: true} (le fichier d'avant notre premier changement).
bool Engine::onion_set(const Json& b, std::string& error) {
    if (!center_feature("overlay_toggle")) { error = "réglage de la barre en jeu coupé (Dépannage) : essai à faire avec l'accord du propriétaire"; return false; }
    const bool restore = b["restore"].as_bool(false);
    std::vector<std::pair<const OnionKey*, std::string>> changes;
    if (!restore) {
        if (!b["set"].is_object() || b["set"].members().empty()) { error = "rien à changer"; return false; }
        for (const auto& [id, v] : b["set"].members()) {
            const OnionKey* k = onion_key(id);
            if (!k) { error = "réglage non proposé : " + id; return false; }
            const std::string val = v.is_string() ? v.as_string() : v.type() == Json::Type::boolean ? (v.as_bool() ? "true" : "false") : v.is_number() ? std::to_string(v.as_int()) : std::string();
            if (!onion_valid(*k, val)) { error = std::string(k->type) == "int" ? "valeur hors bornes (60 à 80 °C)" : "valeur non proposée : " + id; return false; }
            changes.emplace_back(k, val);
        }
    }
    auto res = std::make_shared<std::string>();
    if (!run_bounded(overlay_gate, 3000, [res, changes, restore] {
            int done = 0;
            for (const char* p : kOnionPaths) {  // onionHEN lit les deux : les deux sont tenus pareils
                std::string t;
                if (!fs::read(fs::host(p), t, 1u << 20)) continue;
                const std::string origin = fs::host(std::string(p) + ".pbc-origine");
                if (restore) {
                    std::string o;
                    if (!fs::read(origin, o, 1u << 20)) { *res = "aucun réglage d'origine gardé : rien n'a été changé d'ici"; return; }
                    if (!fs::write_atomic(fs::host(p), o)) { *res = "le fichier d'onionHEN n'a pas pu être écrit"; return; }
                    ++done;
                    continue;
                }
                if (!fs::exists(origin) && !fs::write_atomic(origin, t)) { *res = "copie de sûreté impossible : rien n'est changé"; return; }
                if (!fs::write_atomic(fs::host(std::string(p) + ".pbc-avant"), t)) { *res = "copie de sûreté impossible : rien n'est changé"; return; }
                for (const auto& [k, v] : changes) t = ini_set(t, k->section, k->key, v);
                if (!fs::write_atomic(fs::host(p), t)) { *res = "le fichier d'onionHEN n'a pas pu être écrit"; return; }
                ++done;
            }
            if (!done && res->empty()) *res = "onionHEN introuvable sur cette PS5";
        })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
    if (!res->empty()) { error = *res; return false; }
    if (restore) log("onionHEN : réglages d'origine remis (prise en compte au prochain lancement d'onionHEN)");
    else for (const auto& [k, v] : changes) log("onionHEN : %s.%s = %s (prise en compte au prochain lancement d'onionHEN)", k->section, k->key, v.c_str());
    return true;
}

}  // namespace pbc
