// Boutique homebrew : installer ici une appli du catalogue signé (docs/CONCEPTION-boutique-payloads.md, B4 et B6).
// Attente → taille et empreinte → contenu de l'archive → dépliage à côté → échange des dossiers → inscription. La version
// d'avant reste (une seule) : « Revenir ». Les données de l'appli (/data/<appli>) ne sont jamais touchées.
#include "engine.hpp"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <thread>
#include <unistd.h>

#include "core/fs.hpp"
#include "core/http_client.hpp"
#include "core/ours.hpp"
#include "core/perms.hpp"
#include "core/unzip.hpp"
#include "core/util.hpp"
#include "images/images.hpp"
#include "link/link.hpp"
#include "store/store.hpp"
#include "tasks/tasks.hpp"

namespace pbc {

namespace {

constexpr const char* kRoot = "/data/homebrew";
constexpr std::uint64_t kMaxZip = 2ull << 30;

std::int64_t now_s() { return static_cast<std::int64_t>(std::time(nullptr)); }

bool title_ok(const std::string& t) {
    if (t.size() != 9) return false;
    for (std::size_t i = 0; i < 9; ++i) if (i < 4 ? !(t[i] >= 'A' && t[i] <= 'Z') : !(t[i] >= '0' && t[i] <= '9')) return false;
    return true;
}
std::string live_dir(const std::string& tid) { return fs::join(kRoot, tid); }
std::string new_dir(const std::string& tid) { return fs::join(kRoot, ".pbc-new-" + tid); }
std::string old_dir(const std::string& tid) { return fs::join(kRoot, ".pbc-previous-shop-" + tid); }
bool move_dir(const std::string& a, const std::string& b) { return ::rename(fs::host(a).c_str(), fs::host(b).c_str()) == 0; }

bool address_ok(const std::string& u) {
#if !defined(PBCK_PS5)
    if (const char* b = std::getenv("PBC_SHOP_URL"); b && u.rfind("http://127.0.0.1:", 0) == 0) return true;  // essais du Mac
#endif
    return u.rfind("https://", 0) == 0;
}

// Un param.json qui dit bien ce titre.
bool right_title(const std::string& dir, const std::string& tid, std::string& version) {
    std::string t;
    Json p;
    if (!fs::read(fs::host(fs::join(dir, "sce_sys/param.json")), t, 1u << 20) || !Json::parse(t, p) || p["titleId"].as_string() != tid) return false;
    version = p["contentVersion"].as_string();
    return true;
}

}  // namespace

Json Engine::shop_installed() {
    std::lock_guard<std::mutex> l(shop_job_mu_);
    return shop_installed_locked();
}
Json Engine::shop_installed_locked() {
    if (!shop_installed_.is_object()) {
        std::string t;
        Json j;
        shop_installed_ = fs::read(fs::host(fs::join(shop_dir(), "installed.json")), t, 4u << 20) && Json::parse(t, j) && j.is_object() ? j : Json::object();
    }
    return shop_installed_;
}
void Engine::shop_installed_save_locked() {
    fs::mkdirs(fs::host(shop_dir()));
    fs::write_atomic(fs::host(fs::join(shop_dir(), "installed.json")), shop_installed_.dump());
}

// Au démarrage : un échange de dossiers coupé net (courant, plantage) est défait ; les restes d'attente partent.
void Engine::shop_recover() {
    const std::string marker = fs::host(fs::join(shop_dir(), "swap.json"));
    std::string t;
    Json j;
    if (fs::read(marker, t, 1u << 16) && Json::parse(t, j) && title_ok(j["title_id"].as_string())) {
        const std::string tid = j["title_id"].as_string();
        if (!fs::exists(fs::host(live_dir(tid))) && fs::exists(fs::host(old_dir(tid)))) {
            move_dir(old_dir(tid), live_dir(tid));
            log("boutique : échange coupé, version d'avant remise (%s)", tid.c_str());
        }
        fs::remove_tree(fs::host(new_dir(tid)));
        ::unlink(marker.c_str());
    }
    fs::remove_tree(fs::host(fs::join(shop_dir(), "incoming")));
}

bool Engine::shop_remote(const std::string& instance, const char* method, const std::string& what, const Json& body, Json& out, std::string& error) {
    bool known = false, online = false;
    if (link_) {
        const Json ps = link_->peers();
        for (const auto& p : ps.items())
            if (p["instance"].as_string() == instance && p["paired"].as_bool()) { known = true; online = p["online"].as_bool(); }
    }
    if (!known) { error = "PS5 inconnue ou pas jumelée"; return false; }
    if (!online) { error = msgf("cette PS5 est éteinte ou ne répond pas"); return false; }
    return link_->call(instance, method, "/api/v2/shop/" + what, body, out, error, 45);
}

Json Engine::shop_jobs() {
    std::lock_guard<std::mutex> l(shop_job_mu_);
    Json a = Json::array();
    if (shop_job_.is_object()) a.push(shop_job_);
    Json o = Json::object();
    o.set("jobs", a);
    return o;
}

void Engine::shop_job_set(const std::function<void(Json&)>& f) {
    std::lock_guard<std::mutex> l(shop_job_mu_);
    f(shop_job_);
}

// Aucune appli du commerce ni un titre venu d'ailleurs n'est remplacé ; rien pendant une partie ou une copie.
bool Engine::shop_may_install(const std::string& tid, std::string& error) {
    if (!title_ok(tid)) { error = "fiche illisible"; return false; }
    if (is_ours(tid)) { error = "nos applications s'installent par Mises à jour"; return false; }
    const std::string run = images::running_title_soon();
    if (run == "?") { error = msgf("la console ne dit pas quelle application est ouverte"); return false; }
    if (!run.empty() && !is_ours(run)) { error = "un jeu est ouvert : fermez-le d'abord"; return false; }
    if (std::string id, ttl; queue_->running(id, ttl)) { error = "une copie est en cours"; return false; }
    bool ours_before = false;
    { std::lock_guard<std::mutex> l(shop_job_mu_); ours_before = shop_installed_locked().has(tid); }
    if (ours_before) return true;
    bool there = fs::exists(fs::host(live_dir(tid))) || fs::exists(fs::host("/user/app/" + tid));
    { MuGuard l(mu_, __FILE__, __LINE__); for (const auto& it : items_) if (it.title_id == tid && it.key.rfind("save:", 0) != 0) there = true; }
    if (there) { error = "ce titre est déjà installé et ne vient pas de la boutique : il n'est pas remplacé"; return false; }
    return true;
}

Json Engine::shop_install(const Json& b, std::string& error) {
    if (!b["acknowledge"].as_bool()) { error = "confirmez d'abord : la vérification ne prouve pas que l'appli est sans danger"; return Json(); }
    const std::string id = b["id"].as_string();
    Json app = shop_app(id, error);
    if (!app.is_object()) return Json();
    if (!app["installable"].as_bool()) { error = app["why"].as_string(); return Json(); }
    const std::string tid = app["titleid"].as_string();
    if (!shop_may_install(tid, error)) return Json();
    Json detail;
    { std::lock_guard<std::mutex> l(shop_mu_); detail = shop_details_[id]; }
    if (!address_ok(detail["artifact_url"].as_string())) { error = "fiche incomplète : pas d'empreinte ou d'adresse sûre"; return Json(); }
    fs::Space sp;
    const std::uint64_t size = static_cast<std::uint64_t>(app["size"].as_int());
    if (size > kMaxZip) { error = "archive refusée : trop grosse"; return Json(); }
    if (fs::space(fs::host("/data"), sp) && sp.free < size * 4 + (256ull << 20)) { error = "pas assez de place"; return Json(); }
    Json job = Json::object();
    job.set("id", "shop-" + random_id(6)); job.set("app", id); job.set("title_id", tid); job.set("title", app["name"]); job.set("version", app["content_version"]);
    job.set("state", "download"); job.set("bytes_done", 0); job.set("bytes_total", size); job.set("started", now_s()); job.set("finished", 0); job.set("error", "");
    {
        std::lock_guard<std::mutex> l(shop_job_mu_);
        if (shop_job_.is_object() && !shop_job_["finished"].as_int()) { error = "une installation de la boutique est déjà en cours"; return Json(); }
        if (shop_thread_.joinable()) shop_thread_.join();
        shop_job_ = job;
        shop_cancel_ = false;
        shop_thread_ = std::thread([this, detail] { shop_run(detail); });
    }
    ++revision_;
    return job;
}

bool Engine::shop_cancel(std::string& error) {
    std::lock_guard<std::mutex> l(shop_job_mu_);
    if (!shop_job_.is_object() || shop_job_["finished"].as_int()) { error = "rien à arrêter"; return false; }
    shop_cancel_ = true;
    return true;
}

void Engine::shop_run(const Json& d) {
    const std::string tid = d["titleid"].as_string(), want = d["sha256"].as_string();
    const std::string dir = fs::join(shop_dir(), "incoming"), zip = fs::host(fs::join(dir, tid + ".zip"));
    std::string error;
    auto done = [&](const char* state, const std::string& e) {
        fs::remove_tree(fs::host(dir));
        fs::remove_tree(fs::host(new_dir(tid)));
        shop_job_set([&](Json& j) { j.set("state", state); j.set("error", e); j.set("finished", now_s()); });
        log("boutique : %s %s (%s)", tid.c_str(), state, msg_text(e).c_str());
        ++revision_;
    };
    auto step = [&](const char* s, std::uint64_t total) { shop_job_set([&](Json& j) { j.set("state", s); j.set("bytes_done", 0); j.set("bytes_total", total); }); ++revision_; };
    auto stop = [&] { return quit_.load() || shop_cancel_.load(); };
    // 1. Télécharger, en comptant et en calculant l'empreinte.
    fs::remove_tree(fs::host(dir));
    fs::mkdirs(fs::host(dir));
    Sha256 h;
    std::uint64_t got = 0;
    const std::uint64_t size = static_cast<std::uint64_t>(d["size"].as_int()), cap = size ? size : kMaxZip;
    FILE* f = std::fopen(zip.c_str(), "wb");
    if (!f) { done("failed", msgf("fichier impossible à écrire")); return; }
    bool written = true;
    std::int64_t tick = 0;
    const http::Response r = http::get(d["artifact_url"].as_string(), [&](const char* p, std::size_t n) {
        if (stop() || got + n > cap) return false;
        if (std::fwrite(p, 1, n, f) != n) { written = false; return false; }
        h.add(p, n);
        got += n;
        if (now_s() != tick) { tick = now_s(); shop_job_set([&](Json& j) { j.set("bytes_done", got); }); }
        return true;
    }, 30);
    if (std::fclose(f) != 0) written = false;
    if (stop()) { done("cancelled", ""); return; }
    if (!written) { done("failed", msgf("fichier impossible à écrire")); return; }
    if (h.hex() != want || (size && got != size)) {
        done("failed", r.error.empty() || got ? msgf("fichier refusé : il ne correspond pas à l'empreinte du catalogue") : msgf("téléchargement impossible : %s", r.error));
        return;
    }
    // 2. Le contenu, avant d'écrire quoi que ce soit.
    step("verify", 0);
    std::vector<zip::Entry> es;
    if (!unzip::list(zip, tid, unzip::Limits{}, es, error)) { done("failed", error); return; }
    std::uint64_t total = 0;
    for (const auto& e : es) total += e.size;
    fs::Space sp;
    if (fs::space(fs::host("/data"), sp) && sp.free < total + (256ull << 20)) { done("failed", msgf("pas assez de place")); return; }
    // 3. Déplier à côté.
    step("unpack", total);
    fs::mkdirs(fs::host(kRoot));
    fs::remove_tree(fs::host(new_dir(tid)));
    if (!unzip::extract(zip, es, tid, fs::host(new_dir(tid)), [&](std::uint64_t n) {
            if (now_s() != tick) { tick = now_s(); shop_job_set([&](Json& j) { j.set("bytes_done", n); }); }
            return !stop();
        }, error)) { done(stop() ? "cancelled" : "failed", stop() ? std::string() : error); return; }
    std::string version;
    if (!right_title(new_dir(tid), tid, version) || !fs::exists(fs::host(fs::join(new_dir(tid), "eboot.bin")))) { done("failed", msgf("archive refusée : ce n'est pas l'appli annoncée")); return; }
    const perms::Report pr = perms::apply_app(fs::host(new_dir(tid)));
    if (!pr.ok()) { done("failed", msgf("droits d'exécution impossibles à appliquer")); return; }
    // 4. Échanger les dossiers : l'ancien reste à côté.
    if (stop()) { done("cancelled", ""); return; }
    if (!shop_may_install(tid, error)) { done("failed", error); return; }  // une partie a pu commencer entre-temps
    step("install", 0);
    const std::string marker = fs::host(fs::join(shop_dir(), "swap.json"));
    Json mk = Json::object();
    mk.set("title_id", tid);
    const bool had = fs::exists(fs::host(live_dir(tid)));
    if (had) {
        fs::write_atomic(marker, mk.dump());
        fs::remove_tree(fs::host(old_dir(tid)));
        if (!move_dir(live_dir(tid), old_dir(tid))) { ::unlink(marker.c_str()); done("failed", msgf("ancienne version impossible à mettre de côté")); return; }
    }
    if (!move_dir(new_dir(tid), live_dir(tid))) {
        if (had) move_dir(old_dir(tid), live_dir(tid));
        ::unlink(marker.c_str());
        done("failed", msgf("rangement impossible"));
        return;
    }
    if (!images::register_folder(tid, live_dir(tid), error)) {
        fs::remove_tree(fs::host(live_dir(tid)));
        if (had) { std::string e2; move_dir(old_dir(tid), live_dir(tid)); (void)images::register_folder(tid, live_dir(tid), e2); }
        ::unlink(marker.c_str());
        done("failed", error);
        return;
    }
    ::unlink(marker.c_str());
    {
        std::lock_guard<std::mutex> l(shop_job_mu_);
        Json all = shop_installed_locked();
        Json x = Json::object();
        for (const char* k : {"id", "name", "author", "license", "source_repo", "sha256"}) x.set(k, d[k]);
        x.set("version", version); x.set("at", now_s()); x.set("source", "ProsperoStore");
        if (had) { Json p = all[tid]; p.set("previous", Json()); x.set("previous", p); }
        all.set(tid, x);
        shop_installed_ = all;
        shop_installed_save_locked();
    }
    if (images_uses() == "ours") smp_scan_now();
    done("done", "");
}

// C13 : « Gérer ce titre », comme ProsperoStore. L'appli doit être au catalogue, rangée dans /data/homebrew/<titre> avec un
// param.json qui dit bien ce titre (c'est le dossier que nos mises à jour échangent). Seul notre reçu est écrit : rien dans
// le jeu, rien chez Orbit, BlackBox ou ProsperoStore. Ses mises à jour passent ensuite par shop_install (même confirmation,
// jamais pendant une partie, version d'avant gardée).
bool Engine::shop_adopt(const Json& b, std::string& error) {
    const std::string id = b["id"].as_string();
    const Json app = shop_app(id, error);
    if (!app.is_object()) return false;
    const std::string tid = app["titleid"].as_string();
    if (!title_ok(tid)) { error = "fiche illisible"; return false; }
    if (is_ours(tid)) { error = "nos applications s'installent par Mises à jour"; return false; }
    std::string version;
    if (!right_title(live_dir(tid), tid, version)) { error = "ce titre n'est pas rangé dans /data/homebrew sous son numéro : la Boutique ne peut pas le gérer"; return false; }
    std::lock_guard<std::mutex> l(shop_job_mu_);
    if (shop_job_.is_object() && !shop_job_["finished"].as_int()) { error = "une installation de la boutique est déjà en cours"; return false; }
    Json all = shop_installed_locked();
    if (all.has(tid)) { error = "déjà gérée par la Boutique"; return false; }
    Json x = Json::object();
    for (const char* k : {"id", "name", "author", "license", "source_repo", "sha256"}) x.set(k, app[k]);
    x.set("version", version.empty() ? std::string("?") : version);
    x.set("at", now_s());
    x.set("source", "ProsperoStore");
    x.set("adopted", true);  // installée ailleurs, confiée ensuite à la Boutique
    x.set("location", live_dir(tid));
    all.set(tid, x);
    shop_installed_ = all;
    shop_installed_save_locked();
    ++revision_;
    log("boutique : %s confiée à la Boutique (installée ailleurs, version %s)", tid.c_str(), version.c_str());
    return true;
}

// Revenir à la version d'avant : les deux dossiers sont échangés, on peut donc refaire l'inverse.
bool Engine::shop_rollback(const std::string& tid, std::string& error) {
    if (!shop_may_install(tid, error)) return false;
    Json all;
    {
        std::lock_guard<std::mutex> l(shop_job_mu_);
        if (shop_job_.is_object() && !shop_job_["finished"].as_int()) { error = "une installation de la boutique est déjà en cours"; return false; }
        all = shop_installed_locked();
    }
    if (!all[tid]["previous"].is_object() || !fs::exists(fs::host(old_dir(tid)))) { error = "pas de version d'avant gardée"; return false; }
    const std::string tmp = new_dir(tid), marker = fs::host(fs::join(shop_dir(), "swap.json"));
    Json mk = Json::object();
    mk.set("title_id", tid);
    fs::write_atomic(marker, mk.dump());
    fs::remove_tree(fs::host(tmp));
    if (!move_dir(live_dir(tid), tmp)) { ::unlink(marker.c_str()); error = "rangement impossible"; return false; }
    if (!move_dir(old_dir(tid), live_dir(tid))) { move_dir(tmp, live_dir(tid)); ::unlink(marker.c_str()); error = "rangement impossible"; return false; }
    move_dir(tmp, old_dir(tid));
    ::unlink(marker.c_str());
    if (!images::register_folder(tid, live_dir(tid), error)) return false;
    std::lock_guard<std::mutex> l(shop_job_mu_);
    all = shop_installed_locked();
    Json now = all[tid], before = now["previous"];
    now.set("previous", Json());
    before.set("previous", now);
    all.set(tid, before);
    shop_installed_ = all;
    shop_installed_save_locked();
    ++revision_;
    log("boutique : %s, version d'avant remise", tid.c_str());
    return true;
}

}  // namespace pbc
