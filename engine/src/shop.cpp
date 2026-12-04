// Boutique homebrew, en lecture (docs/CONCEPTION-boutique-payloads.md, PS5 Center) : le catalogue ProsperoStore, lu par le
// moteur seul, gardé ici, vérifié avant d'être montré. Signature Ed25519 du manifeste, puis empreinte de chaque fichier qu'il
// nomme ; un manifeste plus ancien que le dernier accepté est refusé. Rien n'est installé ni exécuté ici.
#include "engine.hpp"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <thread>

#include "core/ed25519.hpp"
#include "core/fs.hpp"
#include "core/http_client.hpp"
#include "core/ours.hpp"
#include "core/util.hpp"

namespace pbc {

namespace {

constexpr std::int64_t kFresh = 6 * 3600;

std::int64_t now_s() { return static_cast<std::int64_t>(std::time(nullptr)); }

std::string unhex(const std::string& h) {
    std::string o;
    for (std::size_t i = 0; i + 1 < h.size(); i += 2) o += static_cast<char>(std::strtol(h.substr(i, 2).c_str(), nullptr, 16));
    return o;
}

// Sur la console : l'adresse et les clés publiées par ProsperoStore (keys/*.pub.pem du dépôt, comparées le 24/11), rien
// d'autre. Sur le Mac, les essais donnent leur serveur et leur clé.
std::string base_url() {
#if !defined(PBCK_PS5)
    if (const char* u = std::getenv("PBC_SHOP_URL")) return u;
#endif
    return "https://prosperostore.net/api/v1/";
}
std::vector<std::string> keys() {
#if !defined(PBCK_PS5)
    if (const char* k = std::getenv("PBC_SHOP_KEY")) return {unhex(k)};
#endif
    return {unhex("87391bf1698ecef101bf5e29dc8585ee5947d571e19470de7411c5d3b137b5cf"), unhex("509bcfab7edfb4e5ed23639488517c6ef2657c13b6b7f2bf699c8989d9b0dd7b")};
}
std::string sha256_text(const std::string& s) { Sha256 h; h.add(s.data(), s.size()); return h.hex(); }

bool good_id(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (char c : id) if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    return true;
}

bool fetch(const std::string& url, std::string& out, std::size_t limit, std::string& error) {
    http::Call c;
    c.url = url;
    c.timeout_s = 20;
    c.redirects = 0;  // le catalogue ne redirige pas : jamais suivi ailleurs
    http::Reply r = http::call(c, {}, limit);
    if (!r.ok()) { error = r.error.empty() ? msgf("la boutique a répondu %d", r.status) : msgf("boutique injoignable : %s", r.error); return false; }
    out = std::move(r.body);
    return true;
}

bool signed_ok(const std::string& manifest, const std::string& sig) {
    const auto ks = keys();
    for (const auto& k : ks) if (ed25519::verify(sig, manifest, k)) return true;
    return false;
}

// Image connue par ses premiers octets (jamais autre chose servi comme icône).
const char* image_type(const std::string& b) {
    if (b.size() > 8 && b.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0) return "image/png";
    if (b.size() > 3 && b.compare(0, 3, "\xff\xd8\xff", 3) == 0) return "image/jpeg";
    if (b.size() > 12 && b.compare(0, 4, "RIFF", 4) == 0 && b.compare(8, 4, "WEBP", 4) == 0) return "image/webp";
    return nullptr;
}

}  // namespace

std::string Engine::shop_dir() const { return fs::join(dir_, "shop"); }

// Ce qui est gardé ici, relu et vérifié à nouveau (signature et empreinte) : un fichier abîmé ne sert pas.
void Engine::shop_load_locked() {
    if (shop_loaded_) return;
    shop_loaded_ = true;
    const std::string d = shop_dir();
    std::string t, m, s, i;
    Json st;
    if (fs::read(fs::host(fs::join(d, "state.json")), t, 1u << 16) && Json::parse(t, st)) { shop_sequence_ = st["sequence"].as_int(); shop_at_ = st["at"].as_int(); }
    if (!fs::read(fs::host(fs::join(d, "manifest.json")), m, 1u << 20) || !fs::read(fs::host(fs::join(d, "manifest.sig")), s, 64) || !fs::read(fs::host(fs::join(d, "index.json")), i, 8u << 20)) return;
    Json mj, ij;
    if (!signed_ok(m, s) || !Json::parse(m, mj) || mj["sequence"].as_int() < shop_sequence_) return;
    if (sha256_text(i) != mj["files"]["index.json"].as_string() || !Json::parse(i, ij) || !ij["apps"].is_array()) return;
    shop_manifest_ = mj;
    shop_index_ = ij;
}

bool Engine::shop_refresh(std::string& error) {
    std::lock_guard<std::mutex> one(shop_fetch_mu_);  // une lecture à la fois
    const std::string base = base_url();
    std::string m, s, i;
    if (!fetch(base + "manifest.json", m, 1u << 20, error) || !fetch(base + "manifest.sig", s, 4096, error)) return false;
    if (!signed_ok(m, s)) { error = "catalogue refusé : sa signature n'est pas celle de ProsperoStore"; log("boutique : signature refusée"); return false; }
    Json mj;
    if (!Json::parse(m, mj) || mj["schema"].as_int() != 3 || !mj["files"].is_object()) { error = "catalogue illisible (format inconnu)"; return false; }
    bool same = false;
    {
        std::lock_guard<std::mutex> l(shop_mu_);
        shop_load_locked();
        if (mj["sequence"].as_int() < shop_sequence_) { error = "catalogue refusé : plus ancien que celui déjà reçu"; return false; }
        same = shop_index_.is_object() && mj["files"]["index.json"].as_string() == shop_manifest_["files"]["index.json"].as_string();
    }
    Json ij;
    if (!same) {
        if (!fetch(base + "index.json", i, 8u << 20, error)) return false;
        if (sha256_text(i) != mj["files"]["index.json"].as_string()) { error = "catalogue refusé : le fichier ne correspond pas à son empreinte"; return false; }
        if (!Json::parse(i, ij) || !ij["apps"].is_array()) { error = "catalogue illisible (format inconnu)"; return false; }
    }
    std::lock_guard<std::mutex> l(shop_mu_);
    const std::string d = shop_dir();
    fs::mkdirs(fs::host(d));
    if (!same) { shop_index_ = ij; fs::write_atomic(fs::host(fs::join(d, "index.json")), i); }
    if (mj["commit"].as_string() != shop_manifest_["commit"].as_string()) shop_details_ = Json::object();
    shop_manifest_ = mj;
    shop_sequence_ = mj["sequence"].as_int();
    shop_at_ = now_s();
    shop_error_.clear();
    fs::write_atomic(fs::host(fs::join(d, "manifest.json")), m);
    fs::write_atomic(fs::host(fs::join(d, "manifest.sig")), s);
    Json st = Json::object();
    st.set("sequence", shop_sequence_); st.set("at", shop_at_);
    fs::write_atomic(fs::host(fs::join(d, "state.json")), st.dump());
    log("boutique : catalogue %lld, %zu applis", static_cast<long long>(shop_sequence_), shop_index_["apps"].size());
    return true;
}

// Lecture en fond : jamais dans une réponse (une demande d'écran n'attend pas Internet).
void Engine::shop_refresh_async() {
    if (shop_busy_.exchange(true)) return;
    std::thread([this] {
        std::string e;
        const bool ok = shop_refresh(e);
        { std::lock_guard<std::mutex> l(shop_mu_); shop_error_ = ok ? std::string() : e; shop_tried_ = now_s(); }
        shop_busy_ = false;
        ++revision_;
    }).detach();
}

// Version installée ici (param.json de l'appli), vide si absente ou illisible.
static std::string installed_version(const std::string& tid) {
    std::string t;
    Json p;
    if (!fs::read(fs::host("/user/app/" + tid + "/sce_sys/param.json"), t, 1u << 20) || !Json::parse(t, p)) return {};
    return p["contentVersion"].as_string();
}

Json Engine::shop_apps() {
    bool stale = false;
    Json index;
    Json out = Json::object();
    {
        std::lock_guard<std::mutex> l(shop_mu_);
        shop_load_locked();
        const std::int64_t t = now_s();
        stale = (!shop_index_.is_object() || t - shop_at_ > kFresh) && t - shop_tried_ > 60;  // un échec n'est pas réessayé sans arrêt
        index = shop_index_;
        out.set("source", "ProsperoStore");
        out.set("at", shop_at_);
        if (!shop_error_.empty()) out.set("error", shop_error_);
    }
    if (stale) shop_refresh_async();
    out.set("busy", shop_busy_.load());
    out.set("ready", index.is_object());
    std::set<std::string> here;
    { MuGuard l(mu_, __FILE__, __LINE__); for (const auto& it : items_) if (it.key.rfind("save:", 0) != 0) here.insert(it.title_id); }
    const Json mine = shop_installed();  // C13 : nos reçus (from_shop)
    Json a = Json::array();
    for (const auto& x : index["apps"].items()) {
        if (x["status"].as_string() != "available") continue;
        const std::string tid = x["titleid"].as_string();
        if (!good_id(x["id"].as_string()) || is_ours(tid)) continue;
        Json j = Json::object();
        for (const char* k : {"id", "titleid", "name", "kind", "category", "description", "author", "version", "content_version", "format", "size", "released", "icon_hash"}) j.set(k, x[k]);
        Json in = Json::object();
        bool update = false;
        if (here.count(tid)) {
            const std::string v = installed_version(tid), n = x["content_version"].as_string();
            in.set("version", v.empty() ? std::string("?") : v);
            in.set("from_shop", mine.has(tid));  // C13 : faux = installée ailleurs (« Gérer ce titre » possible)
            update = !v.empty() && !n.empty() && compare_versions(v, n) < 0;
            j.set("installed", in);
        }
        j.set("update", update);
        a.push(j);
    }
    out.set("apps", a);
    return out;
}

// Une fiche complète (licence, empreinte, adresse) : elle aussi vérifiée par le manifeste signé.
Json Engine::shop_app(const std::string& id, std::string& error) {
    if (!good_id(id)) { error = "appli inconnue"; return Json(); }
    std::string want;
    Json d;
    {
        std::lock_guard<std::mutex> l(shop_mu_);
        shop_load_locked();
        want = shop_manifest_["files"]["apps/" + id + ".json"].as_string();
        d = shop_details_[id];
    }
    if (want.empty()) { error = "appli inconnue"; return Json(); }
    if (!d.is_object()) {
        std::string t;
        if (!fetch(base_url() + "apps/" + id + ".json", t, 1u << 20, error)) return Json();
        if (sha256_text(t) != want) { error = "fiche refusée : elle ne correspond pas à son empreinte (actualisez la boutique)"; return Json(); }
        if (!Json::parse(t, d) || d["id"].as_string() != id) { error = "fiche illisible"; return Json(); }
        std::lock_guard<std::mutex> l(shop_mu_);
        if (shop_details_.size() > 60) shop_details_ = Json::object();  // mémoire bornée
        shop_details_.set(id, d);
    }
    Json out = Json::object();
    for (const char* k : {"id", "titleid", "name", "kind", "category", "description", "license", "author", "version", "content_version", "format", "size", "sha256", "source_repo", "release_url", "release_notes", "released", "conflicts_with", "safety", "page"}) out.set(k, d[k]);
    // Ce qui s'installera : un zip du catalogue, avec une licence et une empreinte. L'installation elle-même vient plus tard.
    std::string why;
    if (d["status"].as_string() != "available") why = msgf("cette appli n'est plus proposée");
    else if (d["format"].as_string() != "zip") why = msgf("ce format ne s'installe pas encore depuis la boutique");
    else if (d["license"].as_string().empty()) why = msgf("pas de licence indiquée : pas d'installation");
    else if (d["sha256"].as_string().size() != 64 || (d["artifact_url"].as_string().rfind("https://", 0) != 0 && base_url().rfind("https://", 0) == 0)) why = msgf("fiche incomplète : pas d'empreinte ou d'adresse sûre");
    out.set("installable", why.empty());
    out.set("install_ready", true);
    if (!why.empty()) out.set("why", why);
    return out;
}

bool Engine::shop_icon(const std::string& id, std::string& body, std::string& type, std::string& error) {
    std::string hash, url;
    {
        std::lock_guard<std::mutex> l(shop_mu_);
        shop_load_locked();
        for (const auto& x : shop_index_["apps"].items()) if (x["id"].as_string() == id) { hash = x["icon_hash"].as_string(); url = x["icon_small"].as_string(); }
    }
    const std::string base = base_url(), origin = base.substr(0, base.find('/', base.find("//") + 2) + 1);
    if (!good_id(id) || !good_id(hash) || url.rfind(origin, 0) != 0) { error = "pas d'icône"; return false; }  // même serveur que le catalogue, rien d'autre
    const std::string dir = fs::join(shop_dir(), "icons"), file = fs::host(fs::join(dir, id + "-" + hash));
    if (!fs::read(file, body, 512u << 10)) {
        if (!fetch(url, body, 512u << 10, error)) return false;
        if (!image_type(body)) { error = "pas d'icône"; return false; }
        fs::mkdirs(fs::host(dir));
        fs::write_atomic(file, body);
    }
    const char* t = image_type(body);
    if (!t) { error = "pas d'icône"; return false; }
    type = t;
    return true;
}

}  // namespace pbc
