// Déploiement (docs/CONCEPTION-deploiement.md, PS5 Center) : un jeu, une image, un .pkg ou un homebrew vers une ou plusieurs
// PS5 en une fois. Chaque PS5 cible est une installation par étapes (install_jobs.cpp) ; ici, on les relie : aperçu,
// un seul téléchargement d'une source lente, attente d'une PS5 éteinte ou en partie, rapport gardé après un redémarrage.
// Jamais une sauvegarde complète ni une partie ; jamais un jeu déjà présent remplacé.
#include "engine.hpp"

#include <chrono>
#include <cstring>
#include <ctime>
#include <strings.h>
#include <thread>

#include "core/fs.hpp"
#include "core/ours.hpp"
#include "images/images.hpp"
#include "images/pkg_head.hpp"
#include "link/link.hpp"
#include "places/places.hpp"
#include "store/store.hpp"

namespace pbc {

namespace {

std::int64_t now_s() { return static_cast<std::int64_t>(std::time(nullptr)); }

// PPSA12345 / CUSA12345 trouvé dans un nom.
std::string title_id_in(const std::string& s) {
    for (const char* k : {"PPSA", "CUSA"})
        for (std::size_t p = s.find(k); p != std::string::npos; p = s.find(k, p + 1)) {
            bool ok = p + 9 <= s.size();
            for (std::size_t i = p + 4; ok && i < p + 9; ++i) ok = s[i] >= '0' && s[i] <= '9';
            if (ok && (p + 9 == s.size() || s[p + 9] < '0' || s[p + 9] > '9')) return s.substr(p, 9);
        }
    return "";
}

bool ends(const std::string& s, const char* x) { const std::size_t n = std::strlen(x); return s.size() > n && strcasecmp(s.c_str() + s.size() - n, x) == 0; }

bool over(const std::string& st) { return st == "done" || st == "already" || st == "refused" || st == "failed" || st == "cancelled"; }
bool running(const std::string& st) { return st == "copy" || st == "verify" || st == "install"; }

// Source lente (NAS, nuage, autre PS5) : lue une seule fois, les copies suivantes partent de la première arrivée.
bool slow_source(const std::string& place) { return place.rfind("remote:", 0) == 0 || place.rfind("peerfiles:", 0) == 0; }

void set_error(Json& t, const std::string& e) { t.set("error", e); }

// Taille d'un dossier (bornée : un jeu n'a pas 20 000 dossiers) ; faux si illisible.
bool tree_size(store::Store& st, const std::string& dir, std::uint64_t& total, int& left, const std::atomic<bool>& quit) {
    if (quit || --left < 0) return false;
    std::vector<fs::Entry> es;
    if (!st.list(dir, es)) return false;
    for (const auto& e : es) {
        if (e.name == "." || e.name == "..") continue;
        if (e.dir) { if (!tree_size(st, fs::join(dir, e.name), total, left, quit)) return false; }
        else total += e.size;
    }
    return true;
}

}  // namespace

std::string Engine::deploy_file() const { return fs::host(fs::join(dir_, "deploys.json")); }
void Engine::deploy_save_locked() { fs::write_atomic(deploy_file(), deploys_.dump()); }

void Engine::deploy_load() {
    std::string t;
    Json j;
    std::lock_guard<std::mutex> l(deploy_mu_);
    if (fs::read(deploy_file(), t, 8u << 20) && Json::parse(t, j) && j.is_array()) deploys_ = j;
    else deploys_ = Json::array();
}

// Une copie de sauvegarde ou un jeu installé ici se ramène au fichier (image) ou au dossier du jeu : seul lui part, jamais
// les parties qui l'accompagnent.
bool Engine::deploy_resolve(const Json& s, Json& file, std::string& error) {
    const std::string kind = s["kind"].as_string();
    file = Json::object();
    file.set("kind", "file");
    if (kind == "file") { file = s; return true; }
    if (kind == "backup") {
        const std::string place_id = s["place"].as_string(), name = s["bundle"].as_string();
        if (name.empty() || name.find("..") != std::string::npos || name.find('/') != std::string::npos) { error = "copie invalide"; return false; }
        if (slow_source(place_id) || place_id.rfind("peer:", 0) == 0) { error = "déployer une copie : seulement depuis un disque de cette PS5 pour l'instant"; return false; }
        Place place;
        std::string folder, text;
        Json m;
        if (place_id.empty() || !resolve_place(place_id, place, error)) { if (error.empty()) error = "copie invalide"; return false; }
        if (!places::backup_folder(place, settings().custom_folder, folder)) { error = "dossier introuvable"; return false; }
        const std::string bundle = fs::join(folder, name);
        if (!fs::read(fs::host(fs::join(bundle, "manifest.json")), text) || !Json::parse(text, m)) { error = "copie illisible (manifeste)"; return false; }
        if (!fs::exists(fs::host(fs::join(bundle, "complete")))) { error = "copie incomplète"; return false; }
        for (const auto& c : m["components"].items()) {
            if (c["part"].as_string() != "app") continue;
            const std::string app = fs::join(bundle, "data/app"), image = c["meta"]["image"].as_string();
            std::string path;
            if (!image.empty()) path = fs::join(fs::join(app, "image"), std::string(fs::basename(image)));
            else {
                std::vector<fs::Entry> es;
                fs::list(fs::host(app), es);
                for (const auto& e : es) if (e.dir && e.name != "image" && e.name != "registration") { path = fs::join(app, e.name); break; }
            }
            if (path.empty() || !fs::exists(fs::host(path))) break;
            file.set("place", place.id); file.set("path", path); file.set("title", m["item"]["title"]); file.set("title_id", m["item"]["title_id"]);
            return true;
        }
        error = "cette copie ne contient pas de jeu à déployer";
        return false;
    }
    if (kind == "item") {
        if (!s["instance"].as_string().empty() && s["instance"].as_string() != "here") { error = "déployer depuis une autre PS5 : lancez-le sur elle"; return false; }
        MuGuard l(mu_, __FILE__, __LINE__);
        for (const auto& it : items_) {
            if (it.key != s["key"].as_string()) continue;
            if (pbc::is_ours(it.title_id)) { error = "nos applications s'installent par Mises à jour"; return false; }
            for (const auto& c : it.components) {
                if (c.part != Part::app || c.sources.empty()) continue;
                const std::string& path = c.sources[0].source;
                // /user/app/<ID> sans image : posé par un .pkg, ses fichiers ne se recopient pas.
                if (path.rfind("/user/app/", 0) == 0) break;
                std::string place;
                std::size_t best = 0;
                for (const auto& p : places_) {
                    const std::string mount = p.mount == "/user" ? std::string("/data") : p.mount;
                    if (!mount.empty() && path.rfind(mount + "/", 0) == 0 && mount.size() > best) { best = mount.size(); place = p.id; }
                }
                if (place.empty()) break;
                file.set("place", place); file.set("path", path); file.set("title", it.title); file.set("title_id", it.title_id);
                return true;
            }
            error = "ce jeu a été posé par un .pkg : déployez le .pkg d'origine ou une de ses copies";
            return false;
        }
        error = "jeu inconnu";
        return false;
    }
    error = "source invalide";
    return false;
}

// La source : ce que c'est, sa taille, les façons de l'installer. Faux (avec la raison) si elle ne se déploie pas.
bool Engine::deploy_source(const Json& asked, Json& out, std::string& error) {
    Json s;
    if (!deploy_resolve(asked, s, error)) return false;
    const std::string place = s["place"].as_string(), path = s["path"].as_string();
    const std::string name(fs::basename(path)), parent(fs::dirname(path));
    if (place.empty() || path.empty() || path[0] != '/' || name.empty()) { error = "source invalide"; return false; }
    Json listing;
    if (!files_list(place, parent, listing, error)) return false;
    bool found = false, dir = false;
    std::uint64_t bytes = 0;
    const Json& entries = listing["entries"].is_array() ? listing["entries"] : listing["items"].is_array() ? listing["items"] : listing;
    for (const auto& e : entries.items())
        if (e["name"].as_string() == name) { found = true; dir = e["dir"].as_bool(); bytes = static_cast<std::uint64_t>(e["size"].as_int()); }
    if (!found) { error = "fichier introuvable"; return false; }
    if (ends(name, ".pbck")) { error = "une sauvegarde ne se déploie pas sur une autre PS5"; return false; }
    const bool pkg = !dir && ends(name, ".pkg");
    if (!dir && !pkg && !ends(name, ".exfat") && !ends(name, ".ffpkg") && !ends(name, ".ffpfsc") && !ends(name, ".ffpfs")) { error = msgf("ce format ne s'installe pas : %s", name); return false; }
    std::string title = s["title"].as_string(), tid = s["title_id"].as_string().empty() ? title_id_in(name) : s["title_id"].as_string();
    {
        const Json games = gamelib_games();
        for (const auto& g : games["games"].items())
            if (g["place"].as_string() == place && g["path"].as_string() == path) {
                if (title.empty()) title = g["title"].as_string();
                if (tid.empty()) tid = g["title_id"].as_string();
            }
    }
    pkghead::Head ph;
    std::string e2;
    auto st = open_files_place(place, e2);
    if (!st) { error = e2; return false; }
    if (pkg) {
        if (pkghead::read(*st, path, ph)) { if (tid.empty()) tid = ph.title_id(); }
        if (ph.kind == "patch" || ph.kind == "dlc") { error = "seul un jeu complet se déploie (pas une mise à jour ni un contenu additionnel)"; return false; }
    }
    if (dir) {
        // Un dossier de jeu ou d'appli, rien d'autre (jamais un dossier quelconque, jamais une sauvegarde).
        fs::Entry pe;
        if (!st->stat(fs::join(path, "sce_sys"), pe) || !pe.dir) { error = "ce dossier n'est pas un jeu ni une application"; return false; }
        std::string pj;
        Json p;
        if (st->read_small(fs::join(path, "sce_sys/param.json"), pj, 1u << 20) && Json::parse(pj, p)) {
            if (tid.empty()) tid = p["titleId"].as_string();
            out.set("version", p["contentVersion"].as_string());
            if (title.empty()) {
                const Json& lp = p["localizedParameters"];
                title = lp[lp["defaultLanguage"].as_string()]["titleName"].as_string();
            }
        }
        int left = 20000;
        bytes = 0;
        if (!tree_size(*st, path, bytes, left, quit_)) { error = "dossier illisible"; return false; }
    }
    Json as = Json::array();
    if (!pkg) as.push("image");
    else { if (pkghead::kraken_refusal(ph).empty()) as.push("pkg"); as.push("console"); }
    out.set("title", title.empty() ? name : title);
    out.set("title_id", tid);
    out.set("kind", pkg ? "pkg" : tid.rfind("CUSA", 0) == 0 ? "game_ps4" : "game_ps5");
    if (!out.has("version")) out.set("version", "");
    out.set("bytes", bytes);
    out.set("dir", dir);
    out.set("name", name);
    out.set("as", as);
    out.set("place", place);
    out.set("path", path);
    return true;
}

// L'état d'une PS5 cible : allumée, en partie, nom, ce titre déjà là. Pour une autre PS5 : un appel (premier plan), le reste du cache.
Json Engine::deploy_target_state(const std::string& instance, const std::string& tid) {
    Json o = Json::object();
    const bool here = instance == "here";
    o.set("online", here);
    o.set("playing", false);
    o.set("name", here ? console_name() : std::string());
    bool known = here;
    if (!here && link_) {
        const Json ps = link_->peers();
        for (const auto& p : ps.items())
            if (p["instance"].as_string() == instance && p["paired"].as_bool() && p["scope"].as_string() != "friend") {
                known = true;
                o.set("name", p["name"].as_string().empty() ? p["host"].as_string() : p["name"].as_string());
                o.set("online", p["online"].as_bool());
            }
    }
    o.set("known", known);
    if (here) {
        const std::string run = images::running_title_soon();  // « ? » : inconnu, donc on attend
        o.set("playing", run == "?" || (!run.empty() && foreground_app()["game"].as_bool()));
    } else if (o["online"].as_bool()) {
        Json fg;
        std::string e;
        if (link_->call(instance, "GET", "/api/v2/app/foreground", Json::object(), fg, e, 5)) o.set("playing", fg["game"].as_bool());
        else o.set("online", false);  // ne répond pas : comme éteinte, on réessaiera
    }
    Json there = Json::object();
    there.set("present", false);
    // Sa liste de jeux, lue maintenant (aperçu et lancement seulement) : le cache peut dater d'avant sa dernière installation.
    Json fresh;
    if (!here && !tid.empty() && o["online"].as_bool()) {
        Json got;
        std::string e;
        if (link_->call(instance, "GET", "/api/v2/items", Json(), got, e, 8) && got.is_array()) fresh = got;
    }
    if (!tid.empty()) {
        MuGuard l(mu_, __FILE__, __LINE__);
        if (here) {
            for (const auto& it : items_)
                if (it.title_id == tid && it.key.rfind("save:", 0) != 0) there.set("present", true);
        } else {
            const Json& items = fresh.is_array() ? fresh : peer_backups_[instance]["items"];
            for (const auto& it : items.items())
                if (it["title_id"].as_string() == tid && it["key"].as_string().rfind("save:", 0) != 0) there.set("present", true);
        }
    }
    // Posé à l'instant par un déploiement : la liste de cette PS5 (son analyse) peut ne pas encore le montrer.
    if (!tid.empty() && !there["present"].as_bool()) {
        std::lock_guard<std::mutex> l(deploy_mu_);
        for (const auto& j : deploys_.items()) {
            if (j["title_id"].as_string() != tid) continue;
            for (const auto& t : j["targets"].items())
                if (t["instance"].as_string() == instance && t["state"].as_string() == "done" && t["confirmed"].as_bool() && now_s() - t["ended"].as_int() < 600) there.set("present", true);
        }
    }
    o.set("there", there);
    return o;
}

// L'aperçu d'une cible : le disque, la place, pourquoi c'est impossible. Rien n'est écrit.
Json Engine::deploy_plan_target(const Json& src, const Json& t) {
    const std::string inst = t["instance"].as_string();
    Json o = deploy_target_state(inst, src["title_id"].as_string());
    o.set("instance", inst);
    const std::uint64_t need = static_cast<std::uint64_t>(src["bytes"].as_int()) + (512ull << 20);
    o.set("need", need);
    o.set("as", src["as"]);
    const std::string want = t["place"].as_string();
    const Json places = files_places();
    std::string dst, label;
    std::uint64_t free = 0;
    for (const auto& p : places.items()) {
        const std::string id = p["id"].as_string();
        std::string short_id = id;
        if (inst == "here") {
            if (p["kind"].as_string() != "here") continue;
        } else {
            const std::string pre = "peerfiles:" + inst + ":";
            if (id.rfind(pre, 0) != 0) continue;
            short_id = id.substr(pre.size());
        }
        if (!want.empty() && want != short_id && want != id) continue;
        const std::uint64_t f = static_cast<std::uint64_t>(p["free"].as_int());
        if (dst.empty() || f > free) { dst = id; label = p["label"].as_string(); free = f; }
    }
    o.set("place", inst == "here" || dst.empty() ? dst : dst.substr(("peerfiles:" + inst + ":").size()));
    o.set("dst", dst);
    o.set("place_label", label);
    o.set("free", free);
    const double v = install_speed("copy", src["place"].as_string()), vv = install_speed("verify", "");
    o.set("eta", static_cast<std::int64_t>((v > 0 ? static_cast<double>(src["bytes"].as_int()) / v : 0) + (vv > 0 ? static_cast<double>(src["bytes"].as_int()) / vv : 0) + 10));
    std::string why;
    bool ok = false;
    if (!o["known"].as_bool()) why = "PS5 inconnue ou pas jumelée";
    else if (!o["online"].as_bool()) why = msgf("cette PS5 est éteinte ou ne répond pas");
    else if (o["there"]["present"].as_bool()) why = msgf("déjà installé sur cette PS5");
    else if (dst.empty()) why = "disque introuvable sur cette console";
    else if (dst == src["place"].as_string()) why = "le jeu est déjà sur ce disque : « Le monter là où il est »";
    else if (free < need) why = "pas assez de place";
    else ok = true;
    if (ok && o["playing"].as_bool()) why = msgf("partie en cours : l'installation attendra la fin");
    o.set("ok", ok);
    if (!why.empty()) o.set("why", why);
    return o;
}

Json Engine::deploy_plan(const Json& b, std::string& error) {
    Json src = Json::object();
    if (!deploy_source(b["source"], src, error)) return Json();
    const Json& ts = b["targets"];
    if (!ts.is_array() || ts.size() == 0 || ts.size() > 32) { error = "aucune PS5 choisie"; return Json(); }
    Json out = Json::object(), a = Json::array();
    for (const char* k : {"title", "title_id", "kind", "version", "bytes"}) out.set(k, src[k]);
    for (const auto& t : ts.items()) a.push(deploy_plan_target(src, t));
    out.set("targets", a);
    return out;
}

Json Engine::deploy_start(const Json& b, std::string& error) {
    Json src = Json::object();
    if (b["replace"].as_bool()) { error = "remplacer un jeu déjà installé : pas par le déploiement"; return Json(); }
    if (!deploy_source(b["source"], src, error)) return Json();
    const Json& ts = b["targets"];
    if (!ts.is_array() || ts.size() == 0 || ts.size() > 32) { error = "aucune PS5 choisie"; return Json(); }
    const bool wait_off = b["wait_offline"].as_bool();
    std::set<std::string> seen;
    Json targets = Json::array();
    for (const auto& t : ts.items()) {
        const std::string inst = t["instance"].as_string();
        if (!seen.insert(inst).second) { error = "une PS5 est choisie deux fois"; return Json(); }
        const std::string as = t["as"].as_string();
        bool as_ok = as.empty();
        for (const auto& x : src["as"].items()) if (x.as_string() == as) as_ok = true;
        if (!as_ok) { error = "format d'installation inconnu"; return Json(); }
        const Json p = deploy_plan_target(src, t);
        Json o = Json::object();
        for (const char* k : {"instance", "name", "place", "place_label", "dst"}) o.set(k, p[k]);
        o.set("want", t["place"].as_string());
        o.set("as", as.empty() ? src["as"][std::size_t{0}].as_string() : as);
        o.set("confirmed", false);
        o.set("bytes_done", 0); o.set("bytes_total", src["bytes"]); o.set("bps", 0); o.set("eta", p["eta"]);
        o.set("task", ""); o.set("error", "");
        std::string st = "waiting";
        if (p["there"]["present"].as_bool()) st = "already";
        else if (p["known"].as_bool() && !p["online"].as_bool() && wait_off) st = "offline";
        else if (!p["ok"].as_bool()) { st = "refused"; set_error(o, p["why"].as_string()); }
        o.set("state", st);
        targets.push(o);
    }
    const std::string id = "dep-" + random_id(6);
    Json j = Json::object();
    j.set("id", id);
    for (const char* k : {"title", "title_id", "version", "bytes", "dir", "name"}) j.set(k, src[k]);
    j.set("src_place", src["place"]);
    j.set("src_path", src["path"]);
    std::string label;
    { const Json places = files_places(); for (const auto& p : places.items()) if (p["id"].as_string() == src["place"].as_string()) label = p["label"].as_string(); }
    j.set("source_label", label);
    j.set("wait_offline", wait_off);
    j.set("created", now_s()); j.set("finished", 0); j.set("state", "waiting");
    j.set("targets", targets);
    {
        std::lock_guard<std::mutex> l(deploy_mu_);
        // Jamais deux envois du même titre vers la même PS5 en même temps.
        const std::string key = src["title_id"].as_string().empty() ? src["name"].as_string() : src["title_id"].as_string();
        for (const auto& x : deploys_.items()) {
            if (x["finished"].as_int()) continue;
            if ((x["title_id"].as_string().empty() ? x["name"].as_string() : x["title_id"].as_string()) != key) continue;
            for (const auto& t : x["targets"].items())
                if (!over(t["state"].as_string()) && seen.count(t["instance"].as_string())) { error = msgf("%s : déjà en route vers cette PS5", x["title"].as_string()); return Json(); }
        }
        Json all = Json::array();
        all.push(j);
        std::size_t done = 0;
        for (const auto& x : deploys_.items()) {  // les 30 derniers ; un envoi en cours n'est jamais retiré
            if (x["finished"].as_int() && ++done >= 30) continue;
            all.push(x);
        }
        deploys_ = all;
        deploy_save_locked();
    }
    deploy_update(id, targets[std::size_t{0}]["instance"].as_string(), [](Json&) { return true; });  // tout déjà là ou refusé : fini tout de suite
    log("déploiement %s : %s vers %zu PS5", id.c_str(), j["title"].as_string().c_str(), targets.size());
    Json out = Json::object();
    out.set("id", id);
    return out;
}

Json Engine::deploys_json() {
    std::lock_guard<std::mutex> l(deploy_mu_);
    Json a = Json::array();
    for (const auto& x : deploys_.items()) {
        Json o = Json::object(), ts = Json::array();
        for (const char* k : {"id", "title", "title_id", "version", "source_label", "created", "finished", "state"}) o.set(k, x[k]);
        for (const auto& t : x["targets"].items()) {
            Json n = Json::object();
            for (const char* k : {"instance", "name", "place_label", "state", "confirmed", "bytes_done", "bytes_total", "bps", "eta", "error", "task"}) n.set(k, t[k]);
            ts.push(n);
        }
        o.set("targets", ts);
        a.push(o);
    }
    Json out = Json::object();
    out.set("jobs", a);
    return out;
}

// Une cible change d'état (sous le verrou) ; f rend vrai si le changement est à garder sur le disque.
void Engine::deploy_update(const std::string& id, const std::string& instance, const std::function<bool(Json&)>& f) {
    bool keep = false;
    {
        std::lock_guard<std::mutex> l(deploy_mu_);
        Json all = Json::array();
        for (const auto& x : deploys_.items()) {
            if (x["id"].as_string() != id) { all.push(x); continue; }
            Json j = x, ts = Json::array();
            for (const auto& t : x["targets"].items()) {
                Json n = t;
                if (t["instance"].as_string() == instance) keep = f(n) || keep;
                ts.push(n);
            }
            j.set("targets", ts);
            // L'état de l'envoi se lit sur ses cibles.
            std::size_t fin = 0, good = 0, busy = 0, cancelled = 0;
            for (const auto& t : ts.items()) {
                const std::string st = t["state"].as_string();
                if (over(st)) ++fin;
                if (st == "done" || st == "already") ++good;
                if (st == "cancelled") ++cancelled;
                if (running(st)) ++busy;
            }
            const std::size_t n = ts.size();
            const std::string st = fin < n ? (busy ? "running" : "waiting") : good == n ? "done" : good ? "partial" : cancelled == n ? "cancelled" : "failed";
            if (st != j["state"].as_string()) keep = true;
            j.set("state", st);
            if (fin == n) { if (!j["finished"].as_int()) j.set("finished", now_s()); }
            else j.set("finished", 0);
            all.push(j);
        }
        deploys_ = all;
        if (keep) deploy_save_locked();
    }
    if (keep) ++revision_;
}

bool Engine::deploy_action(const std::string& id, const std::string& act, const std::string& instance, std::string& error) {
    Json job;
    {
        std::lock_guard<std::mutex> l(deploy_mu_);
        for (const auto& x : deploys_.items()) if (x["id"].as_string() == id) job = x;
        if (!job.is_object()) { error = "envoi inconnu"; return false; }
        if (act == "remove") {
            if (!job["finished"].as_int()) { error = "envoi en cours : arrêtez-le d'abord"; return false; }
            Json all = Json::array();
            for (const auto& x : deploys_.items()) if (x["id"].as_string() != id) all.push(x);
            deploys_ = all;
            deploy_save_locked();
        }
    }
    if (act == "remove") { ++revision_; return true; }
    if (act != "cancel" && act != "retry") { error = "action inconnue"; return false; }
    int touched = 0;
    for (const auto& t : job["targets"].items()) {
        const std::string inst = t["instance"].as_string();
        if (!instance.empty() && inst != instance) continue;
        std::string task;
        bool done = false;
        deploy_update(id, inst, [&](Json& n) {
            const std::string st = n["state"].as_string();
            if (act == "cancel") {
                if (over(st)) return false;
                task = n["task"].as_string();
                n.set("state", "cancelled");
            } else {
                if (st != "failed" && st != "cancelled" && st != "refused") return false;
                n.set("state", "waiting"); n.set("task", ""); n.set("bytes_done", 0); n.set("bps", 0); n.set("next", 0);
                n.set("no_relay", true);  // une relance repart de la source d'origine
            }
            set_error(n, "");
            done = true;
            return true;
        });
        if (!done) continue;
        ++touched;
        std::string e;
        if (!task.empty()) (void)install_cancel(task, e);
    }
    if (!touched) { error = act == "cancel" ? msgf("rien à arrêter") : msgf("rien à relancer"); return false; }
    return true;
}

// Une passe sur un envoi : suivre les copies en route, lancer les cibles prêtes.
void Engine::deploy_step(const Json& job) {
    const std::string id = job["id"].as_string(), src_place = job["src_place"].as_string(), src_path = job["src_path"].as_string();
    const bool slow = slow_source(src_place);
    const std::int64_t t = now_s();
    // Première arrivée d'une source lente : d'où partent les copies suivantes. « console » : le .pkg peut être retiré après.
    std::string relay_place, relay_path;
    bool first_busy = false;
    for (const auto& x : job["targets"].items()) {
        if (running(x["state"].as_string())) first_busy = true;
        if (x["state"].as_string() != "done" || x["as"].as_string() == "console" || !relay_place.empty()) continue;
        const std::string dst = x["dst"].as_string();
        if (dst.rfind("peerfiles:", 0) == 0) {
            relay_place = dst;
            relay_path = fs::join("/homebrew", job["name"].as_string());
        } else {
            MuGuard l(mu_, __FILE__, __LINE__);
            for (const auto& p : places_)
                if (p.id == dst && !p.mount.empty()) { relay_place = dst; relay_path = fs::join(images::games_root(p.mount == "/user" ? std::string("/data") : p.mount), job["name"].as_string()); }
        }
    }
    for (const auto& x : job["targets"].items()) {
        if (quit_) return;
        const std::string inst = x["instance"].as_string(), st = x["state"].as_string();
        if (over(st)) continue;
        if (running(st)) {  // suivre son installation par étapes
            Json jb;
            const std::string task = x["task"].as_string();
            { std::lock_guard<std::mutex> l(jobs_mu_); jb = jobs_[task]; }
            deploy_update(id, inst, [&](Json& n) {
                if (n["state"].as_string() == "cancelled" || n["task"].as_string() != task) return false;
                if (!jb.is_object()) { n.set("state", "failed"); set_error(n, msgf("suivi perdu : l'installation n'est plus dans la liste des tâches")); return true; }
                const std::string js = jb["state"].as_string();
                if (js == "done") {
                    n.set("state", "done");
                    n.set("ended", now_s());
                    n.set("confirmed", n["as"].as_string() != "console");  // par la console : demandée, son résultat n'est pas connu
                    n.set("bytes_done", n["bytes_total"]); n.set("bps", 0); n.set("eta", 0);
                    return true;
                }
                if (js == "failed" || js == "cancelled") { n.set("state", js); n.set("bps", 0); set_error(n, jb["error"].as_string()); return true; }
                const Json& cur = jb["steps"][static_cast<std::size_t>(jb["cur"].as_int())];
                const std::string k = cur["key"].as_string() == "verify" ? "verify" : cur["key"].as_string() == "copy" ? "copy" : "install";
                const bool changed = k != n["state"].as_string();
                n.set("state", k);
                if (k != "install") { n.set("bytes_done", cur["done"]); if (cur["total"].as_int() > 0) n.set("bytes_total", cur["total"]); }
                n.set("bps", cur["rate"]); n.set("eta", jb["eta"]);
                return changed;
            });
            continue;
        }
        if (x["next"].as_int() > t) continue;
        if (slow && first_busy && relay_place.empty() && !x["no_relay"].as_bool()) continue;  // la première copie est en route : les autres en partiront
        const Json state = deploy_target_state(inst, job["title_id"].as_string());
        auto later = [&](const char* s) { deploy_update(id, inst, [&](Json& n) { if (over(n["state"].as_string())) return false; const bool c = n["state"].as_string() != s; n.set("state", s); n.set("next", t + 30); return c; }); };
        auto end = [&](const char* s, const std::string& e) { deploy_update(id, inst, [&](Json& n) { if (over(n["state"].as_string())) return false; n.set("state", s); set_error(n, e); return true; }); };
        if (!state["online"].as_bool()) {
            if (job["wait_offline"].as_bool()) later("offline");
            else end("failed", msgf("cette PS5 est éteinte ou ne répond pas"));
            continue;
        }
        if (state["there"]["present"].as_bool()) { end("already", ""); continue; }
        if (state["playing"].as_bool()) { later("waiting"); continue; }
        // L'aperçu est refait juste avant : le disque (choisi, ou le plus libre) et sa place.
        Json src = Json::object(), tg = Json::object(), as = Json::array();
        as.push(x["as"]);
        src.set("title_id", job["title_id"]); src.set("bytes", job["bytes"]); src.set("place", src_place); src.set("as", as);
        tg.set("instance", inst); tg.set("place", x["want"]);
        const Json plan = deploy_plan_target(src, tg);
        if (!plan["ok"].as_bool()) { end("refused", plan["why"].as_string()); continue; }
        auto request = [&](const std::string& sp, const std::string& path) {
            Json r = Json::object();
            r.set("src_place", sp); r.set("path", path); r.set("dst_place", plan["dst"]); r.set("dir", job["dir"]);
            r.set("as", x["as"]); r.set("how", x["as"].as_string() == "console" ? "console" : "mount");
            r.set("size", job["bytes"]); r.set("title", job["title"]);
            return r;
        };
        std::string err, task;
        if (slow && !relay_place.empty() && !x["no_relay"].as_bool() && relay_place != plan["dst"].as_string()) {
            task = install_from(request(relay_place, relay_path), err);
            if (task.empty()) log("déploiement %s : première arrivée illisible (%s), reprise de la source", id.c_str(), msg_text(err).c_str());
        }
        if (task.empty()) { err.clear(); task = install_from(request(src_place, src_path), err); }
        if (task.empty()) { end("failed", err.empty() ? std::string("refusé") : err); continue; }
        first_busy = true;
        bool stopped = false;
        deploy_update(id, inst, [&](Json& n) {
            if (over(n["state"].as_string())) { stopped = true; return false; }  // arrêté pendant le lancement
            n.set("state", "copy"); n.set("task", task); n.set("started", t);
            for (const char* k : {"dst", "place", "place_label"}) n.set(k, plan[k]);
            return true;
        });
        if (stopped) { std::string e; (void)install_cancel(task, e); }
    }
}

void Engine::deploy_loop() {
    while (!quit_) {
        for (int i = 0; i < 10 && !quit_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(200));
        std::vector<Json> live;
        {
            std::lock_guard<std::mutex> l(deploy_mu_);
            for (const auto& x : deploys_.items()) if (!x["finished"].as_int()) live.push_back(x);
        }
        for (const auto& j : live) { if (quit_) return; deploy_step(j); }
    }
}

}  // namespace pbc
