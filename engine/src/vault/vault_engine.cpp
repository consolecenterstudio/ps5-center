// Coffre (docs/CONCEPTION-coffre.md) : le moteur fabrique, garde à jour, ouvre et remet le coffre.
// - Un fil à part (aucun tant qu'il n'y a ni coffre ni demande) : il attend ; une fois par minute, il regarde la date de
//   quelques petits fichiers d'état. Un changement qui se calme refait le coffre. Rien dans le fil HTTP, rien dans les ticks.
// - La dérivation du mot de passe (lente) passe par l'exécuteur borné, une à la fois. Le mot de passe n'est jamais gardé.
// - Aucun secret dans une réponse, un journal ou un message d'erreur. Le code de secours est montré une fois, à la télé.
#include "engine.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <set>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "backup/full.hpp"
#include "core/util.hpp"
#include "places/places.hpp"
#include "store/peer.hpp"
#include "store/remotes.hpp"
#include "vault/fields.hpp"
#include "vault/vault.hpp"

namespace pbc {

namespace {
// Décisions du propriétaire (25/11), faciles à changer ici.
constexpr bool kMegaDefault = true;      // (b) MEGA compris, case décochable
constexpr bool kKeepFriends = true;      // (c) appareils amis repris, avec leur date de fin
constexpr std::size_t kKeepFiles = 3;    // coffres gardés par endroit
constexpr int kDeriveMs = 1500;          // durée visée de la dérivation
constexpr std::int64_t kRotateEvery = 86400;  // jeton OneDrive renouvelé : coffre refait au plus une fois par jour
constexpr std::int64_t kPendingFor = 1800;  // code de secours pas confirmé : oublié après 30 minutes
constexpr std::int64_t kOpenFor = 600;   // un coffre ouvert est oublié après 10 minutes
constexpr const char* kFolder = "coffre";
constexpr const char* kExt = ".pbcvault";

Gate kdf_gate{"vault-kdf"}, io_gate{"vault-io"};

#if defined(PBCK_PS5)
int tick_ms() { return 60000; }
#else
int tick_ms() { const char* t = std::getenv("PBC_VAULT_TICK"); return t ? std::atoi(t) : 60000; }  // essais
#endif

void sync_dir(const std::string& host) {
    const int fd = ::open(host.c_str(), O_RDONLY);
    if (fd >= 0) { (void)::fsync(fd); ::close(fd); }
}
// Secrets posés sur le disque de la console : lisibles par le moteur seulement, jamais à moitié écrits.
bool write_private(const std::string& host, std::string_view data) {
    if (!fs::mkdirs(std::string(fs::dirname(host)))) return false;
    const std::string tmp = host + ".part";
    ::unlink(tmp.c_str());
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return false;
    std::size_t done = 0;
    while (done < data.size()) {
        const ssize_t n = ::write(fd, data.data() + done, data.size() - done);
        if (n <= 0) break;
        done += static_cast<std::size_t>(n);
    }
    const bool ok = done == data.size() && ::fsync(fd) == 0;
    ::close(fd);
    if (!ok || ::rename(tmp.c_str(), host.c_str()) != 0) { ::unlink(tmp.c_str()); return false; }
    sync_dir(std::string(fs::dirname(host)));  // le remplacement lui-même survit à une coupure
    return true;
}
bool erase(const std::string& host) {
    const bool ok = ::unlink(host.c_str()) == 0;
    sync_dir(std::string(fs::dirname(host)));
    return ok;
}

// Essais sur l'hôte : le processus meurt ici, sans rien finir (« kill:<étape> » dans ce fichier).
void die_here(const char* step) {
#if !defined(PBCK_PS5)
    std::string h;
    if (fs::read(fs::host("/data/pbc-test-vault-fail"), h, 64) && h.find(std::string("kill:") + step) != std::string::npos) ::_exit(9);
#else
    (void)step;
#endif
}

Json read_json(const std::string& host, std::uint64_t limit = 32u << 20) {
    std::string t;
    Json j;
    return fs::read(host, t, limit) && Json::parse(t, j) ? j : Json();
}

void wipe_field(const Json& j, const char* k) { vault::wipe(const_cast<std::string&>(j[k].as_string())); }

std::string err_text(vault::Err e) {
    switch (e) {
        case vault::Err::ok: return "";
        case vault::Err::not_vault: return "ce fichier n'est pas un coffre, ou il est incomplet";
        case vault::Err::newer: return "ce coffre vient d'une version plus récente : mettez l'appli à jour";
        case vault::Err::rounds: return "ce coffre est refusé : réglage de protection hors limites";
        case vault::Err::too_big: return "ce fichier est trop gros pour un coffre";
        case vault::Err::secret: return "mot de passe ou code de secours incorrect";
        case vault::Err::damaged: return "ce coffre a été modifié ou abîmé : rien n'a été remis";
    }
    return "coffre illisible";
}

bool good_name(const std::string& n) {
    const std::string x = kExt;
    return n.size() > x.size() && n.size() <= 160 && n.compare(n.size() - x.size(), x.size(), x) == 0 && n.find('/') == std::string::npos && n.find('\\') == std::string::npos && n[0] != '.' && n.find('\0') == std::string::npos;
}

}  // namespace

// Un endroit où ranger ou chercher des coffres ; ne garde que ses propres données, pour l'exécuteur borné.
struct VaultTarget {
    std::string id, label, custom, base;  // base : le dossier « PBC Backup » de l'endroit, connu une fois ouvert
    bool local = false;
    store::Remote r;
    std::shared_ptr<link::Link> link;     // une autre PS5 jumelée
    std::string inst, place;
    std::string dir() const { return fs::join(base, kFolder); }
    // Disque de la console : retrouvé par son témoin au moment d'écrire. Débranché, rien n'est créé à sa place.
    std::unique_ptr<store::Store> open(std::string& err) {
        if (link) { base = "/"; return store::peer(*link, inst, place, "PS5"); }
        if (local) {
            const auto all = places::detect();
            const Place* p = places::find(all, id);
            if (!p) { err = "cet endroit n'est pas là : le coffre y sera copié à son retour"; return nullptr; }
            base = custom.empty() ? fs::join(p->mount, places::default_folder) : custom;
            return store::local();
        }
        base = r.folder();
        store::FtpConfig c = r.ftp;
        c.account = r.id;
        return store::connect(r.type, c, err);
    }
};

namespace {

std::string put_file(store::Store& st, const std::string& dir, const std::string& prefix, const std::string& name, const std::string& data) {
    if (!st.mkdirs(dir) || !st.write_small(fs::join(dir, name), data)) return "écriture impossible";
    std::string back;
    if (!st.read_small(fs::join(dir, name), back, vault::kMaxFile + 1) || back != data) { st.remove(fs::join(dir, name)); return "relecture différente"; }
    std::vector<fs::Entry> l;
    std::vector<std::string> mine;
    if (st.list(dir, l)) for (const auto& e : l) if (!e.dir && good_name(e.name) && e.name.find(prefix) != std::string::npos) mine.push_back(e.name);
    auto date = [](const std::string& n) { return n.size() > 24 ? n.substr(n.size() - 24) : n; };  // la date finit le nom (le début change si la console est renommée)
    std::sort(mine.begin(), mine.end(), [&](const std::string& a, const std::string& b) { return date(a) < date(b); });
    for (std::size_t i = 0; i + kKeepFiles < mine.size(); ++i) st.remove(fs::join(dir, mine[i]));
    return "";
}

}  // namespace

struct Engine::VaultState {
    std::mutex mu;
    std::condition_variable cv;
    bool quit = false, has = false, kick = false;  // kick : un réglage du coffre a changé, sans attendre la minute
    vault::Key key;
    Json places = Json::array();   // endroits choisis
    Json labels = Json::object();  // leurs noms, même débranchés
    bool mega = kMegaDefault;
    std::int64_t at = 0, created = 0;   // dernier coffre fait, coffre mis en place
    std::uint64_t bytes = 0;
    std::string name, fp, fp_full, error;
    Json counts = Json::object();
    std::map<std::string, Json> copies;     // par endroit : {name, at, error}
    std::set<std::string> unclassified;
    std::string sig, sig_seen;
    bool stale = false;                     // des changements attendent d'être mis au coffre
    // Créé ou nouveau code, pas encore confirmé à la télé : en mémoire seulement. Le code de secours n'est jamais écrit.
    std::string pend_kind, pend_code;       // « create » ou « code »
    vault::Key pend_key;
    Json pend_places = Json::array(), pend_labels = Json::object();
    bool pend_mega = true;
    std::int64_t pend_at = 0;
    void drop_pending() { pend_kind.clear(); vault::wipe(pend_code); vault::wipe(pend_key.key); pend_key = vault::Key(); }
    std::int64_t interrupted = 0;           // une remise a été coupée : tout est revenu comme avant (à dire)
    bool done = false;                      // le fil est sorti
    // Demande en cours : une à la fois.
    std::string job_id, job_kind, job_state, job_error;
    Json job_body, job_out;
    // Coffre ouvert, en attente d'un choix (10 minutes).
    std::string open_id;
    std::int64_t open_at = 0;
    bool open_by_code = false;
    Json open_content;
    vault::Key open_key;
    Json checks = Json::array();            // après une remise : appareil par appareil
    Json report;
    int fails = 0;
    std::int64_t next_try = 0;
    void wrong_secret() { next_try = now_unix() + std::min<std::int64_t>(60, 2ll << std::min(fails, 5)); ++fails; }
    void close_open() { open_id.clear(); open_content = Json(); vault::wipe(open_key.key); open_key = vault::Key(); open_by_code = false; }
};

// Ce qu'une remise peut toucher : copié dans vault/before avant d'y toucher.
namespace {
constexpr const char* kTouched[] = {"remotes.json", "plans.json", "settings.json", "emulator-settings.json", "sync-prefs.json", "gamelibs.json", "family.json", "center-features.json", "notices.json", "vault/vault.key"};
std::string before_name(std::string f) { for (auto& c : f) if (c == '/') c = '_'; return f; }
}  // namespace

// Le journal (vault/apply.json) n'existe que pendant une remise. Là au démarrage : elle a été coupée ; chaque fichier reprend
// son contenu d'avant, puis c'est dit à la télé et sur le web. Coupé pendant ce retour : il est refait pareil.
void Engine::vault_recover() {
    vault_ = std::make_shared<VaultState>();
    const std::string base = fs::join(dir_, "vault"), journal = fs::host(fs::join(base, "apply.json")), note = fs::host(fs::join(base, "interrupted.json"));
    const Json j = read_json(journal, 1u << 20);
    if (fs::exists(journal)) {
        bool ok = true;
        for (const auto& [f, had] : j["files"].members()) {
            bool known = false;
            for (const char* k : kTouched) known = known || f == k;
            if (!known) continue;
            const std::string host = fs::host(fs::join(dir_, f));
            if (had.as_bool()) {
                std::string t;
                ok = fs::read(fs::host(fs::join(base, "before/" + before_name(f))), t, 32u << 20) && (f == "vault/vault.key" ? write_private(host, t) : fs::write_atomic(host, t)) && ok;
            } else if (fs::exists(host)) ok = erase(host) && ok;
        }
        if (const std::string p = fs::host(fs::join(base, "identity-pending.json")); fs::exists(p)) ok = erase(p) && ok;
        log("vault: remise coupée, état d'avant remis ok=%d", ok ? 1 : 0);
        if (ok) {
            Json n = Json::object();
            n.set("at", j["at"]);
            (void)write_private(note, n.dump());
            die_here("recover");
            (void)erase(journal);  // en dernier : le retour serait refait
        }
    }
    vault_->interrupted = read_json(note, 4096)["at"].as_int();
}

void Engine::vault_init() {
    const std::string base = fs::join(dir_, "vault");
    // Identité remise à la demande du joueur (même console, réinitialisée) : posée avant que la liaison ne démarre.
    const std::string pending = fs::host(fs::join(base, "identity-pending.json"));
    if (const Json j = read_json(pending); j.is_object()) {
        const std::string id = j["link_id"].as_string();
        bool ok = id.size() == 16 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
        ok = ok && fs::write_atomic(fs::host(fs::join(dir_, "link-peers.json")), j["peers"].dump(true) + "\n");
        ok = ok && fs::write_atomic(fs::host(fs::join(dir_, "devices.json")), j["devices"].dump(true) + "\n");
        ok = ok && fs::write_atomic(fs::host(fs::join(dir_, "link-id")), id);
        if (ok) ::unlink(pending.c_str());  // en dernier : coupé avant, tout est refait pareil au prochain démarrage
        log("vault: identité remise ok=%d", ok ? 1 : 0);
    }
    const Json j = read_json(fs::host(fs::join(base, "vault.key")), 1u << 20);
    if (!j.is_object()) { ::unlink(fs::host(fs::join(base, std::string("current") + kExt)).c_str()); return; }  // pas de clé : rien à garder
    auto& s = *vault_;
    vault::Key k;
    k.rounds = static_cast<std::uint32_t>(j["rounds"].as_int());
    const bool ok = vault::from_hex(j["key"].as_string(), k.key) && vault::from_hex(j["id"].as_string(), k.id) && vault::from_hex(j["pw_salt"].as_string(), k.pw_salt) &&
                    vault::from_hex(j["pw_wrap"].as_string(), k.pw_wrap) && vault::from_hex(j["rec_salt"].as_string(), k.rec_salt) && vault::from_hex(j["rec_wrap"].as_string(), k.rec_wrap);
    wipe_field(j, "key");
    if (!ok || !k.valid()) { log("vault: vault.key illisible"); return; }
    s.key = k;
    s.has = true;
    s.mega = j["mega"].as_bool(kMegaDefault);
    s.places = j["places"].is_array() ? j["places"] : Json::array();
    s.labels = j["labels"].is_object() ? j["labels"] : Json::object();
    s.at = j["at"].as_int();
    s.created = j["created"].as_int();
    s.bytes = static_cast<std::uint64_t>(j["bytes"].as_int());
    s.name = j["name"].as_string();
    s.fp = j["fp"].as_string();
    s.fp_full = j["fp_full"].as_string();
    s.counts = j["counts"].is_object() ? j["counts"] : Json::object();
    for (const auto& [id, c] : j["copies"].members()) s.copies[id] = c;
}

// Sous vault_->mu.
bool Engine::vault_save_locked() {
    auto& s = *vault_;
    Json j = Json::object();
    j.set("format", "pbc-vault-key");
    j.set("key", vault::to_hex(s.key.key));
    j.set("id", vault::to_hex(s.key.id));
    j.set("rounds", static_cast<std::int64_t>(s.key.rounds));
    j.set("pw_salt", vault::to_hex(s.key.pw_salt));
    j.set("pw_wrap", vault::to_hex(s.key.pw_wrap));
    j.set("rec_salt", vault::to_hex(s.key.rec_salt));
    j.set("rec_wrap", vault::to_hex(s.key.rec_wrap));
    j.set("mega", s.mega);
    j.set("places", s.places);
    j.set("labels", s.labels);
    j.set("at", s.at);
    j.set("created", s.created);
    j.set("bytes", s.bytes);
    j.set("name", s.name);
    j.set("fp", s.fp);
    j.set("fp_full", s.fp_full);
    j.set("counts", s.counts);
    Json c = Json::object();
    for (const auto& [id, x] : s.copies) c.set(id, x);
    j.set("copies", c);
    std::string text = j.dump();
    const bool ok = write_private(fs::host(fs::join(dir_, "vault/vault.key")), text);
    vault::wipe(text);
    wipe_field(j, "key");
    return ok;
}

// Ce que le coffre contient : listes blanches seulement (vault/fields.cpp).
Json Engine::vault_collect(bool mega, std::set<std::string>& odd) {
    using vault::Kind;
    Json rem = Json::array(), plans = Json::array(), peers = Json::array(), devs = Json::array(), libs = Json::array();
    for (const auto& r : remotes_->list()) {
        if (r.type == "mega" && !mega) continue;
        Json x = vault::keep(Kind::remote, r.to_json(true), odd);
        x.set("config", vault::keep(Kind::remote_config, x["config"], odd));
        rem.push(x);
    }
    for (const auto& p : plans_->list()) plans.push(vault::keep(Kind::plan, p.to_json(), odd));
    const Json pj = read_json(fs::host(fs::join(dir_, "link-peers.json")));
    for (const auto& p : pj["peers"].items()) if (kKeepFriends || p["scope"].as_string().empty()) peers.push(vault::keep(Kind::peer, p, odd));
    Json all;
    { MuGuard l(mu_, __FILE__, __LINE__); all = devices_; }
    for (const auto& d : all.items()) if (kKeepFriends || d["scope"].as_string() != "friend") devs.push(vault::keep(Kind::device, d, odd));
    const Json gl = read_json(gamelib_file());
    for (const auto& x : gl["libs"].items()) libs.push(vault::keep(Kind::lib, x, odd));
    Json j = Json::object();
    j.set("format", "pbc-vault");
    j.set("content", 1);
    Json con = Json::object();
    con.set("name", console_name());
    con.set("link_id", link_id_);
    con.set("engine", engine_version);
    j.set("console", con);
    j.set("remotes", rem);
    j.set("plans", plans);
    j.set("settings", vault::keep(Kind::settings, settings().to_json(), odd));
    for (const char* f : {"emulator-settings.json", "sync-prefs.json"})
        if (const Json v = read_json(fs::host(fs::join(dir_, f))); v.is_object()) j.set(f, v);
    j.set("libs", libs);
    j.set("family", vault::keep(Kind::family, read_json(fs::host(fs::join(dir_, "family.json"))), odd));
    j.set("features", vault::keep(Kind::features, read_json(fs::host(fs::join(dir_, "center-features.json"))), odd));
    j.set("notices", vault::keep(Kind::notices, read_json(fs::host(fs::join(dir_, "notices.json"))), odd));
    Json id = Json::object();
    id.set("link_id", link_id_);
    id.set("peers", peers);
    id.set("devices", devs);
    {
        Json rph = Json::array();
        std::string t;
        if (Json h; fs::read(rp_hosts_file(), t, 1u << 20) && Json::parse(t, h)) { for (const auto& x : h["hosts"].items()) rph.push(vault::keep(Kind::rphost, x, odd)); vault::wipe(t); }
        if (rph.size()) id.set("remoteplay", rph);
    }
    j.set("identity", id);
    // Fichiers de connexion d'applis que la sauvegarde complète n'emporte jamais en clair (jf-token…) : petits, chiffrés
    // ici seulement, remis sur la même console. 64 Ko chacun, 512 Ko en tout.
    Json files = Json::array();
    std::size_t total = 0;
    for (const auto& p : full_last_secrets()) {
        struct stat st {};
        const std::string h = fs::host(p);
        if (::stat(h.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > (64 << 10) || total + static_cast<std::size_t>(st.st_size) > (512u << 10)) continue;
        std::string data;
        if (!fs::read(h, data, 64u << 10)) continue;
        total += data.size();
        Json f = Json::object();
        f.set("path", p);
        f.set("hex", vault::to_hex(vault::Bytes(data.begin(), data.end())));
        vault::wipe(data);
        files.push(f);
    }
    if (files.size()) j.set("app_files", files);
    return j;
}

namespace {
Json counts_of(const Json& c) {
    std::map<std::string, std::int64_t> n{{"devices", 0}, {"clouds", 0}, {"mega", 0}};
    for (const auto& r : c["remotes"].items()) ++n[vault::remote_group(r["type"].as_string())];
    Json o = Json::object();
    for (const auto& [k, v] : n) o.set(k, v);
    std::int64_t family = 0, friends = 0, guests = 0;
    for (const auto& d : c["identity"]["devices"].items()) ++(d["scope"].as_string() == "friend" ? friends : family);
    std::int64_t paired = 0;
    for (const auto& p : c["identity"]["peers"].items()) ++(p["scope"].as_string().empty() ? paired : guests);
    o.set("peers", paired); o.set("paired_devices", family); o.set("friends", friends); o.set("guest_of", guests);
    o.set("plans", static_cast<std::int64_t>(c["plans"].size()));
    o.set("settings", c["settings"].size() > 0);
    o.set("app_files", static_cast<std::int64_t>(c["app_files"].size()));
    return o;
}

std::string fingerprint(const vault::Bytes& key, const Json& c, bool rotating) {
    Json x = c;
    if (!rotating) {  // sans les jetons qui tournent
        Json rem = Json::array();
        for (auto r : c["remotes"].items()) {
            if (r["type"].as_string() == "onedrive") { Json cfg = r["config"]; cfg.set("password", ""); r.set("config", cfg); }
            rem.push(r);
        }
        x.set("remotes", rem);
    }
    Json id = x["identity"];
    Json peers = Json::array();
    for (auto p : id["peers"].items()) { p.set("host", ""); p.set("port", 0); peers.push(p); }  // une adresse changée par la box n'est pas un réglage
    id.set("peers", peers);
    x.set("identity", id);
    std::string text = x.dump();
    const std::string h = sha256_hex(text);
    vault::wipe(text);
    return vault::to_hex(vault::hkdf_sha256(key, h, "pbc-vault 1 empreinte", 16));
}

std::string stamp(std::int64_t t) {  // 20261125-093000 (UTC) : l'ordre des noms est celui des dates
    std::string s = iso_time(t), o;
    for (char c : s) if (c >= '0' && c <= '9') o += c;
    return o.size() == 14 ? o.substr(0, 8) + "-" + o.substr(8) : o;
}

std::string file_prefix(const std::string& console, const vault::Bytes& id) {
    std::string n;
    for (char c : safe_name(console, 40)) n += c == ' ' || c == '/' ? '-' : c;
    return (n.empty() ? std::string("PS5") : n) + "-" + vault::to_hex(id).substr(0, 8) + "-";  // deux consoles du même nom ne se mélangent pas
}
}  // namespace

// Les fichiers qui décident si le coffre est à jour : leur date et leur taille, rien d'ouvert.
std::string Engine::vault_signature() const {
    std::string s;
    for (const char* f : {"remotes.json", "link-peers.json", "devices.json", "plans.json", "settings.json", "emulator-settings.json", "sync-prefs.json", "gamelibs.json", "family.json", "center-features.json", "notices.json", "remoteplay-hosts.json"}) {
        struct ::stat st {};
        if (::stat(fs::host(fs::join(dir_, f)).c_str(), &st) == 0) s += std::to_string(static_cast<long long>(st.st_mtime)) + "." + std::to_string(static_cast<long long>(st.st_size)) + "." + std::to_string(static_cast<unsigned long long>(st.st_ino));
        s += "|";
    }
    return s;
}

// Refait le coffre s'il a changé (`force` : même sans changement), puis le copie aux endroits choisis. Fil du coffre, ou
// fil d'une sauvegarde complète qui démarre. Faux : pas de coffre, ou échec (dit dans l'état).
bool Engine::vault_refresh(bool force, bool copy) {
    std::unique_lock<std::mutex> one(vault_make_mu_);
    auto& s = *vault_;
    vault::Key k;
    bool mega;
    std::string fp0, full0, name0;
    std::int64_t at0;
    Json places, labels;
    {
        std::lock_guard<std::mutex> l(s.mu);
        if (!s.has) return false;
        k = s.key; mega = s.mega; fp0 = s.fp; full0 = s.fp_full; name0 = s.name; at0 = s.at; places = s.places; labels = s.labels;
    }
    const std::string sig = vault_signature(), path = fs::host(fs::join(dir_, std::string("vault/current") + kExt));
    std::set<std::string> odd;
    Json c = vault_collect(mega, odd);
    Json vo = Json::object();
    vo.set("places", places);
    vo.set("labels", labels);
    vo.set("mega", mega);
    c.set("vault", vo);
    const std::string fp = fingerprint(k.key, c, false), full = fingerprint(k.key, c, true);
    const std::int64_t now = now_unix();
    std::string err;
    const bool needed = force || !fs::exists(path) || name0.empty() || fp != fp0 || (full != full0 && (now - at0 >= kRotateEvery || now < at0));
    if (needed) {
        Json body = c;
        body.set("created", now);
        std::string text = body.dump(), file, back;
        vault::Bytes plain;
        if (text.size() > vault::kMaxFile - vault::kHeader - vault::kTag) err = "les réglages sont trop gros pour un coffre";
        else if (!vault::write(k, text, file) || !write_private(path, file)) err = "écriture du coffre impossible";
        else if (!fs::read(path, back, vault::kMaxFile + 1) || vault::read_with_key(back, k.key, plain) != vault::Err::ok || plain != text) err = "le coffre écrit ne se relit pas";
        vault::wipe(text);
        vault::wipe(plain);
        std::lock_guard<std::mutex> l(s.mu);
        if (!s.has || s.key.id != k.id) { vault::wipe(k.key); return false; }  // oublié ou refait entre-temps
        s.error = err;
        if (err.empty()) {
            s.at = now;
            s.bytes = file.size();
            s.name = file_prefix(console_name(), k.id) + stamp(now) + kExt;
            s.fp = fp;
            s.fp_full = full;
            s.counts = counts_of(c);
            vault_save_locked();
        }
    }
    vault::wipe(k.key);
    {
        std::lock_guard<std::mutex> l(s.mu);
        if (err.empty()) s.sig = sig;  // échec (disque plein…) : réessayé au passage suivant, une minute plus tard
        s.stale = !err.empty() || (!needed && full != full0);
        s.unclassified = odd;
    }
    for (const auto& u : odd) log("vault: champ non classé, pas gardé : %s", u.c_str());
    if (!err.empty()) { log("vault: %s", err.c_str()); return false; }
    one.unlock();  // une copie lente (NAS) ne retient jamais une sauvegarde complète
    if (copy) vault_copy();
    return true;
}

namespace {
bool target_of(const Json& places, const std::string& id, VaultTarget& t) {
    for (const auto& p : places.items()) if (p["id"].as_string() == id) { t.id = id; t.label = p["label"].as_string(); return true; }
    return false;
}
}  // namespace

// Travail court sur un appareil : dans l'exécuteur borné, attendu `ms` au plus (moins si le moteur s'arrête).
bool Engine::vault_io(int ms, std::function<void()> fn) {
#if !defined(PBCK_PS5)
    // Essais sur le Mac seulement : délai réseau du coffre raccourci (un NAS figé n'attend pas 60 s). La console garde ses délais.
    if (const char* c = std::getenv("PBC_VAULT_IO_MS"); c && std::atoi(c) > 0 && std::atoi(c) < ms) ms = std::atoi(c);
#endif
    auto t = bounded::start(io_gate, std::move(fn));
    if (!t) return false;
    auto& st = bounded::state();
    for (int waited = 0; waited < ms && !quit_; waited += 100) {
        std::unique_lock<std::mutex> l(st.mu);
        if (st.cv.wait_for(l, std::chrono::milliseconds(100), [&] { return t->done; })) return true;
    }
    return bounded::wait(t, io_gate, 1);
}

// Prépare un endroit (aucun accès disque ni réseau ici).
bool Engine::vault_target(const std::string& id, VaultTarget& t, std::string& error) {
    t.id = id;
    if (store::parse_peer_id(id, t.inst, t.place)) {
        if (!link_) { error = "liaison indisponible"; return false; }
        t.link = link_;
        return true;
    }
    if (id.rfind("remote:", 0) == 0) {
        if (!remotes_->find(id, t.r) || t.r.type == "switch") { error = "appareil inconnu"; return false; }
        return true;
    }
    if (id.empty() || id == "auto") { error = "endroit inconnu"; return false; }
    t.local = true;  // le disque lui-même est cherché dans l'exécuteur borné (VaultTarget::open)
    return true;
}

// Le dernier coffre va aux endroits choisis qui ne l'ont pas encore. Un endroit absent sera servi à son retour.
void Engine::vault_copy() {
    auto& s = *vault_;
    Json places;
    std::string name, prefix, file;
    {
        std::lock_guard<std::mutex> l(s.mu);
        if (!s.has || s.name.empty()) return;
        places = s.places;
        name = s.name;
        prefix = "-" + vault::to_hex(s.key.id).substr(0, 8) + "-";
    }
    if (!fs::read(fs::host(fs::join(dir_, std::string("vault/current") + kExt)), file, vault::kMaxFile + 1)) return;
    Json peers = link_ ? link_->peers() : Json::array();
    for (const auto& pj : places.items()) {
        if (quit_) return;
        const std::string id = pj.as_string();
        {
            std::lock_guard<std::mutex> l(s.mu);
            const auto it = s.copies.find(id);
            if (it != s.copies.end() && it->second["name"].as_string() == name && it->second["error"].as_string().empty()) continue;
        }
        VaultTarget t;
        auto res = std::make_shared<std::string>();
        std::string err;
        bool online = true;
        if (vault_target(id, t, err) && t.link) {
            online = false;
            for (const auto& p : peers.items()) online = online || (p["instance"].as_string() == t.inst && p["paired"].as_bool() && p["online"].as_bool());
        }
        if (!err.empty()) {}
        else if (!online) err = "cette PS5 est éteinte : le coffre y sera copié à son retour";
        else if (t.r.read_only()) err = "lecture seule";
        else {
            const auto tp = std::make_shared<VaultTarget>(t);
            if (!vault_io(t.local ? 20000 : 60000, [tp, res, prefix, name, file] {
                    std::string e;
                    auto st = tp->open(e);
                    *res = st ? put_file(*st, tp->dir(), prefix, name, file) : (e.empty() ? std::string("connexion impossible") : e);
                })) err = "l'endroit n'a pas répondu";
            else err = *res;
            if (quit_) return;
        }
        Json c = Json::object();
        c.set("name", name);
        c.set("at", now_unix());
        c.set("error", err);
        std::lock_guard<std::mutex> l(s.mu);
        if (!err.empty()) { const auto it = s.copies.find(id); if (it != s.copies.end() && it->second["name"].as_string() != name) c.set("last_name", it->second["error"].as_string().empty() ? it->second["name"] : it->second["last_name"]); }
        s.copies[id] = c;
        vault_save_locked();
    }
}

// Dérivation lente dans l'exécuteur borné ; le fil du coffre attend le résultat sans bloquer l'arrêt du moteur.
bool Engine::vault_derive(std::function<void()> fn) {
    auto t = bounded::start(kdf_gate, std::move(fn));
    if (!t) return false;
    auto& st = bounded::state();
    for (int i = 0; i < 1200 && !quit_; ++i) {
        std::unique_lock<std::mutex> l(st.mu);
        if (st.cv.wait_for(l, std::chrono::milliseconds(100), [&] { return t->done; })) return true;
    }
    return false;
}

Json Engine::vault_status() {
    auto& s = *vault_;
    const Json known = places_json();
    Json out = Json::object();
    std::int64_t paired = 0;
    if (link_) { const Json pr = link_->peers(); for (const auto& p : pr.items()) paired += p["paired"].as_bool() ? 1 : 0; }
    const bool fresh = remotes_->list().empty() && plans_->list().empty() && paired == 0;
    bool has_mega = false;
    for (const auto& r : remotes_->list()) has_mega = has_mega || r.type == "mega";
    const Settings cfg = settings();
    const bool start_seen = cfg.home_ack.count("vault_start") > 0;
    std::lock_guard<std::mutex> l(s.mu);
    const std::int64_t now = now_unix();
    if (!s.open_id.empty() && (now - s.open_at > kOpenFor || now < s.open_at)) s.close_open();
    out.set("exists", s.has);
    out.set("fresh", fresh);  // console neuve : rien à écraser, on propose de reprendre
    out.set("mega", s.mega);
    out.set("has_mega", has_mega);
    out.set("start_seen", start_seen);
    out.set("created", s.created);
    out.set("at", s.at);
    out.set("name", s.name);
    out.set("bytes", s.bytes);
    out.set("counts", s.counts);
    out.set("stale", s.stale);
    out.set("error", s.error);
    Json pl = Json::array();
    for (const auto& p : s.places.items()) {
        VaultTarget t;
        Json x = Json::object();
        x.set("id", p);
        const bool here = target_of(known, p.as_string(), t);
        x.set("label", here ? Json(t.label) : s.labels[p.as_string()]);
        const auto it = s.copies.find(p.as_string());
        x.set("at", it == s.copies.end() ? Json(0) : it->second["at"]);
        x.set("ok", it != s.copies.end() && it->second["name"].as_string() == s.name && it->second["error"].as_string().empty());
        x.set("error", it == s.copies.end() ? Json("") : it->second["error"]);
        pl.push(x);
    }
    out.set("places", pl);
    Json odd = Json::array();
    for (const auto& u : s.unclassified) odd.push(u);
    out.set("unclassified", odd);
    if (!s.job_id.empty()) {
        Json j = Json::object();
        j.set("id", s.job_id);
        j.set("kind", s.job_kind);
        j.set("state", s.job_state);
        j.set("error", s.job_error);
        j.set("out", s.job_out);
        out.set("job", j);
    }
    if (!s.pend_kind.empty() && (now - s.pend_at > kPendingFor || now < s.pend_at)) s.drop_pending();
    out.set("pending", s.pend_kind);  // à confirmer à la télé : « create » ou « code »
    out.set("interrupted", s.interrupted);
    if (!s.open_id.empty()) {
        Json o = Json::object();
        o.set("id", s.open_id);
        o.set("left", kOpenFor - (now - s.open_at));
        o.set("by_code", s.open_by_code);
        o.set("created", s.open_content["created"]);
        o.set("console", s.open_content["console"]["name"]);
        o.set("same_id", s.open_content["identity"]["link_id"].as_string() == link_id_);
        o.set("counts", counts_of(s.open_content));
        Json names = Json::object(), seen = Json::object();
        for (const char* g : {"devices", "clouds", "mega"}) {
            Json a = Json::array();
            for (const auto& r : s.open_content["remotes"].items()) if (vault::remote_group(r["type"].as_string()) == g) a.push(r["name"]);
            names.set(g, a);
        }
        Json pn = Json::array();
        for (const auto& p : s.open_content["identity"]["peers"].items()) pn.push(p["name"]);
        names.set("peers", pn);
        o.set("names", names);
        out.set("opened", o);
    }
    out.set("wait", std::max<std::int64_t>(0, s.next_try - now));
    if (s.report.is_object()) out.set("report", s.report);
    out.set("checks", s.checks);
    return out;
}

// Sauvegarde complète : le coffre mis à jour s'il le faut (quelques millisecondes, aucune dérivation), puis une copie qui ne
// bougera plus pendant l'archivage.
bool Engine::full_attach_vault(std::string& file) {
    std::string data, name;
    file = fs::join(dir_, "vault/archive.pbcvault");
    return vault_refresh(false, false) && vault_file(data, name) && write_private(fs::host(file), data);
}

bool Engine::vault_start_seen() {  // « Commencer » sur une console neuve : plus proposé
    Settings c = settings();
    c.home_ack["vault_start"] = {"1"};
    return set_settings(c);
}

bool Engine::vault_exists() { std::lock_guard<std::mutex> l(vault_->mu); return vault_->has; }

std::string Engine::vault_pending_code() {
    std::lock_guard<std::mutex> l(vault_->mu);
    return vault_->pend_kind.empty() ? std::string() : vault_->pend_code;
}

void Engine::vault_drop_pending() { std::lock_guard<std::mutex> l(vault_->mu); vault_->drop_pending(); }

void Engine::vault_close() {
    std::lock_guard<std::mutex> l(vault_->mu);
    vault_->close_open();
    if (vault_->interrupted) { (void)erase(fs::host(fs::join(dir_, "vault/interrupted.json"))); vault_->interrupted = 0; }  // lu
}

bool Engine::vault_file(std::string& data, std::string& name) {
    {
        std::lock_guard<std::mutex> l(vault_->mu);
        if (!vault_->has || vault_->name.empty()) return false;
        name = vault_->name;
    }
    return fs::read(fs::host(fs::join(dir_, std::string("vault/current") + kExt)), data, vault::kMaxFile + 1);
}

// Un coffre envoyé depuis la page web (chiffré : il ne s'ouvre qu'à la télé). Trois au plus.
bool Engine::vault_upload(const std::string& data, std::string& name, std::string& error) {
    if (const auto e = vault::check(data); e != vault::Err::ok) { error = err_text(e); return false; }
    const std::string dir = fs::host(fs::join(dir_, "vault/in"));
    name = "envoi-" + stamp(now_unix()) + "-" + random_id(2) + kExt;
    if (!write_private(fs::join(dir, name), data)) { error = "écriture impossible"; return false; }
    std::vector<fs::Entry> l;
    if (fs::list(dir, l)) for (std::size_t i = 0; i + kKeepFiles < l.size(); ++i) ::unlink(fs::join(dir, l[i].name).c_str());
    return true;
}

// Endroits choisis : un disque USB reçoit son témoin (identifiant stable, quel que soit le port), les noms sont retenus.
bool Engine::vault_places(const Json& in, const Json& known, Json& out, Json& labels, std::string& error) {
    for (const auto& p : in.items()) {
        std::string id = p.as_string();
        VaultTarget t;
        if (target_of(known, id, t)) labels.set(id, t.label);
        else if (!labels.has(id)) { error = "endroit inconnu"; return false; }
        if (id.rfind("mount:", 0) == 0) {
            auto r = std::make_shared<std::string>();
            const std::string want = id;
            if (!run_bounded(io_gate, 8000, [r, want] {
                    auto all = places::detect();
                    for (auto& x : all) if (x.id == want && places::ensure_marker(x)) *r = x.id;
                }) || r->empty()) { error = "disque en lecture seule ?"; return false; }
            labels.set(*r, t.label);
            id = *r;
        }
        bool in_list = false;
        for (const auto& x : out.items()) in_list = in_list || x.as_string() == id;
        if (!in_list && out.size() < 16) out.push(id);
    }
    return true;
}

// Réglages sans secret : où le coffre est copié, MEGA compris ou non.
bool Engine::vault_options(const Json& b, std::string& error) {
    auto& s = *vault_;
    const Json known = places_json();
    Json places = Json::array(), labels;
    { std::lock_guard<std::mutex> l(s.mu); labels = s.labels; }
    if (b.has("places") && !vault_places(b["places"], known, places, labels, error)) return false;
    std::lock_guard<std::mutex> l(s.mu);
    if (!s.has) { error = "pas encore de coffre"; return false; }
    if (b.has("places")) {
        s.places = places;
        s.labels = labels;
        for (auto it = s.copies.begin(); it != s.copies.end();) { bool in = false; for (const auto& x : places.items()) in = in || x.as_string() == it->first; it = in ? std::next(it) : s.copies.erase(it); }
    }
    if (b.has("mega")) s.mega = b["mega"].as_bool();
    s.stale = true;
    s.sig_seen = s.sig = "réglage";  // refait tout de suite
    s.kick = true;
    s.cv.notify_all();
    if (!vault_save_locked()) { error = "écriture impossible"; return false; }
    return true;
}

// « Retirer le coffre » : la clé et la copie de cette console. Les coffres déjà rangés ailleurs restent (chiffrés).
bool Engine::vault_forget() {
    std::lock_guard<std::mutex> l(vault_->mu);
    auto& s = *vault_;
    ::unlink(fs::host(fs::join(dir_, std::string("vault/current") + kExt)).c_str());
    const bool ok = ::unlink(fs::host(fs::join(dir_, "vault/vault.key")).c_str()) == 0 || !s.has;
    vault::wipe(s.key.key);
    s.drop_pending();
    s.has = false;
    s.key = vault::Key();
    s.copies.clear();
    s.places = Json::array();
    s.at = s.created = 0;
    s.name.clear(); s.fp.clear(); s.fp_full.clear(); s.error.clear();
    s.counts = Json::object();
    s.stale = false;
    return ok;
}

// Une demande longue : faite dans le fil du coffre, suivie par vault_status (« job »). Une à la fois.
bool Engine::vault_post(const std::string& kind, const Json& body, std::string& id, std::string& error) {
    auto& s = *vault_;
    const std::int64_t now = now_unix();
    std::lock_guard<std::mutex> l(s.mu);
    if (s.quit) { error = "moteur en cours d'arrêt"; return false; }
    if (s.job_state == "running" || s.job_state == "queued") { error = "une demande du coffre est déjà en cours"; return false; }
    if ((kind == "open" || kind == "new-code") && s.next_try > now) { error = msgf("trop d'essais : attendez %d s", s.next_try - now); return false; }
    if ((kind == "create" || kind == "change") && !vault::password_ok(body["password"].as_string())) { error = "mot de passe trop court : 12 caractères au moins"; return false; }
    if (kind == "create" && s.has && !body["replace"].as_bool()) { error = "un coffre existe déjà"; return false; }
    if (kind == "confirm" && s.pend_kind.empty()) { error = "rien à confirmer : recommencez"; return false; }
    if ((kind == "change" || kind == "refresh" || kind == "new-code") && !s.has) { error = "pas encore de coffre"; return false; }
    if (kind == "apply" && (s.open_id.empty() || body["open"].as_string() != s.open_id || now - s.open_at > kOpenFor)) { error = "ce coffre n'est plus ouvert : recommencez"; return false; }
    if (kind == "apply" && body["mode"].as_string() != "same" && body["mode"].as_string() != "other") { error = "dites si c'est la même console ou une autre"; return false; }
    s.job_id = random_id(6);
    s.job_kind = kind;
    s.job_state = "queued";
    s.job_error.clear();
    s.job_out = Json();
    s.job_body = body;
    if (kind == "open") s.close_open();
    id = s.job_id;
    vault_thread_start_locked();
    s.cv.notify_all();
    return true;
}

void Engine::vault_thread_start_locked() {
    if (!vault_thread_.joinable()) vault_thread_ = std::thread([this] { vault_loop(); });
}

void Engine::vault_start() {
    std::lock_guard<std::mutex> l(vault_->mu);
    if (vault_->has) vault_thread_start_locked();
}

void Engine::vault_stop() {
    if (!vault_) return;
    auto& s = *vault_;
    if (!vault_thread_.joinable()) { std::lock_guard<std::mutex> l(s.mu); s.quit = true; return; }
    std::unique_lock<std::mutex> l(s.mu);
    s.quit = true;
    s.cv.notify_all();
    // Le fil ne fait plus d'appel lent lui-même ; s'il traîne quand même (disque interne muet), il est laissé : le processus
    // sort juste après par _exit, sans destructeur.
    const bool out = s.cv.wait_for(l, std::chrono::milliseconds(1500), [&] { return s.done; });
    l.unlock();
    if (out) vault_thread_.join();
    else { vault_thread_.detach(); log("vault: fil laissé à l'arrêt"); }
}

void Engine::vault_loop() {
    const auto keep = vault_;
    auto& s = *keep;
    struct Out { VaultState& v; ~Out() { std::lock_guard<std::mutex> l(v.mu); v.done = true; v.cv.notify_all(); } } out_mark{s};
    bounded::cancel() = &quit_;  // les attentes bornées de ce fil (petits réglages) cèdent à l'arrêt
    int turns = 0;
    for (;;) {
        std::string kind;
        Json body;
        bool has;
        {
            std::unique_lock<std::mutex> l(s.mu);
            auto ready = [&] { return s.quit || s.kick || s.job_state == "queued"; };
            if (s.has) s.cv.wait_for(l, std::chrono::milliseconds(tick_ms()), ready);
            else s.cv.wait(l, ready);
            if (s.quit) return;
            has = s.has;
            s.kick = false;
            if (s.job_state == "queued") { s.job_state = "running"; kind = s.job_kind; body = std::move(s.job_body); s.job_body = Json(); }
        }
        if (!kind.empty()) {
            Json out = Json::object();
            std::string err = vault_job(kind, body, out);
            wipe_field(body, "password");
            wipe_field(body, "code");
            std::lock_guard<std::mutex> l(s.mu);
            s.job_out = out;
            s.job_error = err;
            s.job_state = err.empty() ? "done" : "failed";
            ++revision_;
            continue;
        }
        if (!has) continue;
        // Une minute de calme après un changement : le coffre est refait une fois, pas à chaque écriture.
        const std::string sig = vault_signature();
        bool changed, calm;
        {
            std::lock_guard<std::mutex> l(s.mu);
            changed = sig != s.sig;
            calm = sig == s.sig_seen || s.sig_seen == "réglage";
            s.sig_seen = sig;
            if (changed) s.stale = true;
        }
        if (changed && calm) (void)vault_refresh(false, true);
        else if (++turns % 5 == 0) vault_copy();  // un endroit revenu reçoit le dernier coffre
    }
}

// Fil du coffre. Rend le message d'erreur (vide : réussi) ; `out` : sans secret.
std::string Engine::vault_job(const std::string& kind, const Json& body, Json& out) {
    auto& s = *vault_;
    if (kind == "create" || kind == "change" || kind == "new-code") {
        Json places = Json::array(), labels = Json::object();
        if (std::string e; kind == "create" && !vault_places(body["places"], places_json(), places, labels, e)) return e;
        struct R { vault::Key k; std::string code; bool ok = false, refused = false; };
        auto res = std::make_shared<R>();
        if (kind != "create") { std::lock_guard<std::mutex> l(s.mu); res->k = s.key; }
        auto pw = std::make_shared<std::string>(body["password"].as_string());
        if (!vault_derive([res, pw, kind] {
                if (kind == "new-code") {
                    res->refused = !vault::password_opens(res->k, *pw);
                    res->ok = !res->refused && vault::new_code(res->k, res->code);
                } else {
                    const std::uint32_t n = vault::calibrate(kDeriveMs);
                    res->ok = kind == "create" ? vault::create(*pw, n, res->k, res->code) : vault::rewrap(*pw, n, res->k);
                }
                vault::wipe(*pw);
            })) return "le calcul du coffre n'a pas abouti : réessayez";
        if (res->refused) {
            std::lock_guard<std::mutex> l(s.mu);
            s.wrong_secret();
            vault::wipe(res->k.key);
            return err_text(vault::Err::secret);
        }
        if (!res->ok) return "le calcul du coffre n'a pas abouti : réessayez";
        if (kind != "change") {  // rien n'est créé ni remplacé avant que le code soit montré et confirmé à la télé
            std::lock_guard<std::mutex> l(s.mu);
            s.drop_pending();
            s.pend_kind = kind == "create" ? "create" : "code";
            s.pend_key = res->k;
            s.pend_code = res->code;
            s.pend_places = places;
            s.pend_labels = labels;
            s.pend_mega = body["mega"].as_bool(kMegaDefault);
            s.pend_at = now_unix();
            s.fails = 0;
            vault::wipe(res->k.key);
            vault::wipe(res->code);
            return "";
        }
        {
            std::lock_guard<std::mutex> l(s.mu);
            const vault::Key old = s.key;
            s.key = res->k;
            vault::wipe(res->k.key);
            if (!vault_save_locked()) { s.key = old; return "écriture impossible"; }
        }
        log("vault: mot de passe changé");
        if (!vault_refresh(true, true)) return "le coffre n'a pas pu être écrit";
        return "";
    }
    if (kind == "confirm") {  // le code est noté : le coffre existe pour de bon dès que vault.key est remplacé
        bool fresh;
        {
            std::lock_guard<std::mutex> l(s.mu);
            if (s.pend_kind.empty()) return "rien à confirmer : recommencez";
            fresh = s.pend_kind == "create";
            const bool had = s.has;
            const vault::Key old = s.key;
            const Json places0 = s.places, labels0 = s.labels, counts0 = s.counts;
            const auto copies0 = s.copies;
            const std::string name0 = s.name, fp0 = s.fp, full0 = s.fp_full;
            const bool mega0 = s.mega;
            const std::int64_t at0 = s.at, created0 = s.created;
            s.key = s.pend_key;
            s.has = true;
            if (fresh) {
                s.created = now_unix();
                s.at = 0;
                s.name.clear(); s.fp.clear(); s.fp_full.clear(); s.copies.clear();
                s.mega = s.pend_mega;
                s.places = s.pend_places;
                s.labels = s.pend_labels;
            }
            die_here("before-key");
            if (!vault_save_locked()) {
                s.has = had; s.key = old; s.places = places0; s.labels = labels0; s.counts = counts0; s.copies = copies0; s.name = name0; s.fp = fp0; s.fp_full = full0; s.mega = mega0; s.at = at0; s.created = created0;
                return "écriture impossible";
            }
            s.drop_pending();
        }
        die_here("after-key");
        log("vault: %s", fresh ? "coffre créé" : "nouveau code de secours");
        return vault_refresh(true, true) ? "" : "le coffre n'a pas pu être écrit";
    }
    if (kind == "refresh") return vault_refresh(true, true) ? "" : "le coffre n'a pas pu être écrit";
    if (kind == "find") return vault_find(body, out);
    if (kind == "open") return vault_open(body, out);
    if (kind == "apply") return vault_apply(body, out);
    return "action inconnue";
}

// Les coffres trouvés : partout ici (USB, interne, envoyés par la page web), ou à un endroit donné (NAS, autre PS5).
std::string Engine::vault_find(const Json& body, Json& out) {
    Json found = Json::array();
    const std::string only = body["place"].as_string();
    const Json known = places_json();
    auto add = [&](const std::string& id, const std::string& label, const std::vector<fs::Entry>& l) {
        for (const auto& e : l) {
            if (e.dir || !good_name(e.name) || e.size > vault::kMaxFile || found.size() >= 60) continue;
            Json x = Json::object();
            x.set("place", id); x.set("label", label); x.set("file", e.name); x.set("size", e.size); x.set("mtime", e.mtime);
            found.push(x);
        }
    };
    std::string err;
    int looked = 0;
    for (const auto& p : known.items()) {
        const std::string id = p["id"].as_string();
        if (only.empty() ? id.rfind("remote:", 0) == 0 || id.rfind("peer:", 0) == 0 : id != only) continue;
        VaultTarget t;
        if (!vault_target(id, t, err)) continue;
        auto l = std::make_shared<std::vector<fs::Entry>>();
        auto e = std::make_shared<std::string>();
        const auto tp = std::make_shared<VaultTarget>(t);
        if (!vault_io(t.local ? 5000 : 30000, [tp, l, e] { auto st = tp->open(*e); if (st) (void)st->list(tp->dir(), *l); })) { err = "l'endroit n'a pas répondu"; continue; }
        if (!e->empty()) { err = *e; continue; }
        ++looked;
        add(id, p["label"].as_string(), *l);
    }
    if (only.empty()) {
        std::vector<fs::Entry> l;
        if (fs::list(fs::host(fs::join(dir_, "vault/in")), l)) add("upload", "", l);
    } else if (!looked) return err.empty() ? std::string("endroit inconnu") : err;
    out.set("files", found);
    return "";
}

std::string Engine::vault_open(const Json& body, Json& out) {
    auto& s = *vault_;
    const std::string id = body["place"].as_string(), name = body["file"].as_string(), bundle = body["bundle"].as_string();
    auto file = std::make_shared<std::string>();
    std::string err;
    if (bundle.empty() && !good_name(name)) return "fichier introuvable";
    if (bundle.find("..") != std::string::npos) return "fichier introuvable";
    if (bundle.empty() && id == "upload") { if (!fs::read(fs::host(fs::join(fs::join(dir_, "vault/in"), name)), *file, vault::kMaxFile + 1)) return "fichier introuvable"; }
    else {  // lu dans l'exécuteur borné : ni un NAS ni une autre PS5 qui se taisent ne retiennent ce fil
        VaultTarget t;
        if (!vault_target(id, t, err)) return err;
        if (!bundle.empty()) t.custom = settings().custom_folder;
        const auto tp = std::make_shared<VaultTarget>(t);
        auto e = std::make_shared<std::string>();
        if (!vault_io(t.local ? 20000 : 60000, [tp, name, bundle, file, e] {
                auto st = tp->open(*e);
                if (!st) { if (e->empty()) *e = "connexion impossible"; return; }
                if (bundle.empty()) { if (!st->read_small(fs::join(tp->dir(), name), *file, vault::kMaxFile + 1)) *e = "fichier introuvable"; return; }
                std::string root = tp->base, text;  // le coffre joint à une sauvegarde complète
                if (!tp->local && !tp->link && bundle.find('/') != std::string::npos) root = tp->r.ftp.root.empty() ? std::string("/") : tp->r.ftp.root;
                const std::string path = fs::join(root, bundle);
                Json m;
                *e = "cette sauvegarde complète ne contient pas de coffre";
                if (!(st->read_small(fs::join(path, "manifest.json"), text) || st->read_small(fs::join(path, "_pbc/manifest.json"), text)) || !Json::parse(text, m) || m["item"]["key"].as_string() != "system:full-backup") return;
                for (const auto& f : m["files"].items()) {
                    if (!full::is_pbc_vault(f["path"].as_string())) continue;
                    const std::string stored = f["stored"].as_string().empty() ? fs::join("data", f["path"].as_string()) : f["stored"].as_string();
                    if (stored.find("..") == std::string::npos && st->read_small(fs::join(path, stored), *file, vault::kMaxFile + 1)) e->clear();
                    return;
                }
            })) return quit_ ? "moteur en cours d'arrêt" : "l'endroit n'a pas répondu";
        if (!e->empty()) return *e;
    }
    struct R { vault::Err e = vault::Err::secret; vault::Key k; vault::Bytes json; };
    auto res = std::make_shared<R>();
    const bool by_code = !body["code"].as_string().empty();
    auto secret = std::make_shared<std::string>(by_code ? body["code"].as_string() : body["password"].as_string());
    if (!vault_derive([res, file, secret, by_code] {
            res->e = vault::read(*file, *secret, by_code, res->k, res->json);
            vault::wipe(*secret);
        })) return "le calcul du coffre n'a pas abouti : réessayez";
    Json c;
    if (res->e == vault::Err::ok) {
        if (!Json::parse(res->json, c) || c["format"].as_string() != "pbc-vault") res->e = vault::Err::damaged;
        else if (c["content"].as_int() > 1) res->e = vault::Err::newer;
    }
    vault::wipe(res->json);
    std::lock_guard<std::mutex> l(s.mu);
    if (res->e == vault::Err::secret) {  // 2 s, 4, 8… 60 s : le prochain essai attend
        s.wrong_secret();
    }
    if (res->e != vault::Err::ok) { vault::wipe(res->k.key); return err_text(res->e); }
    s.fails = 0;
    s.next_try = 0;
    s.open_id = random_id(8);
    s.open_at = now_unix();
    s.open_by_code = by_code;
    s.open_content = c;
    s.open_key = res->k;
    vault::wipe(res->k.key);
    out.set("open", s.open_id);
    return "";
}

// Remet ce qui est coché. Rien n'est écrasé sans « Remplacer » ; l'état d'avant est gardé, et revient si une étape échoue.
std::string Engine::vault_apply(const Json& body, Json& out) {
    auto& s = *vault_;
    Json c;
    vault::Key okey;
    {
        std::lock_guard<std::mutex> l(s.mu);
        if (s.open_id.empty() || s.open_id != body["open"].as_string()) return "ce coffre n'est plus ouvert : recommencez";
        c = s.open_content;
        okey = s.open_key;
    }
    const bool same = body["mode"].as_string() == "same", replace = body["replace"].as_bool();
    auto want = [&](const char* g) { return body["groups"][g].as_bool(); };
    const std::string old_id = c["identity"]["link_id"].as_string();
    if (same) {  // même sans reprendre l'identité : jetons qui tournent et coffre ne vont jamais à deux consoles vivantes
        if (old_id.size() != 16 || old_id.find_first_not_of("0123456789abcdef") != std::string::npos) return "ce coffre n'a pas d'identité de console";
        if (old_id != link_id_) {
            for (std::int64_t left = started_at_ + 15 - now_unix(); left > 0 && left <= 15 && !quit_; left = started_at_ + 15 - now_unix()) ::usleep(200 * 1000);  // le temps d'entendre les autres PS5
            const Json pr = link_ ? link_->peers() : Json::array();
            for (const auto& p : pr.items())
                if (p["instance"].as_string() == old_id && p["online"].as_bool()) return "la console de ce coffre répond encore sur le réseau : choisissez « C'est une autre console »";
        }
    }
    // L'état d'avant, gardé sur la console (privé), et en mémoire pour revenir en arrière ; puis le journal : tant qu'il est
    // là, une coupure fait tout revenir au démarrage suivant (vault_recover).
    const std::string journal = fs::host(fs::join(dir_, "vault/apply.json"));
    std::map<std::string, std::string> before;
    Json jf = Json::object();
    for (const char* f : kTouched) {
        std::string t;
        const std::string host = fs::host(fs::join(dir_, f));
        const bool had = fs::exists(host);
        if (had && (!fs::read(host, t, 32u << 20) || !write_private(fs::host(fs::join(dir_, "vault/before/" + before_name(f))), t))) return "écriture impossible";
        if (had) before[f] = t;
        jf.set(f, had);
    }
    {
        Json jr = Json::object();
        jr.set("at", now_unix());
        jr.set("files", jf);
        if (!write_private(journal, jr.dump())) return "écriture impossible";
    }
    sync_dir(fs::host(fs::join(dir_, "vault")));
    const Settings set0 = settings();
    const auto rem0 = remotes_->list();
    const auto plans0 = plans_->list();
    Json lib0;
    { std::lock_guard<std::mutex> l(gamelib_mu_); lib0 = gamelib_; }
    auto back = [&] {
        (void)remotes_->set_all(rem0);
        (void)plans_->set_all(plans0);
        (void)set_settings(set0);
        for (const char* f : {"emulator-settings.json", "sync-prefs.json"}) {
            const std::string h = fs::host(fs::join(dir_, f));
            if (before.count(f)) fs::write_atomic(h, before[f]);
            else ::unlink(h.c_str());
        }
        { std::lock_guard<std::mutex> l(catalog_mu_); catalog_.load_manual(fs::host(fs::join(dir_, "emulator-settings.json"))); }
        { std::lock_guard<std::mutex> l(gamelib_mu_); gamelib_ = lib0; gamelib_save_locked(); }
        (void)erase(journal);
        ++revision_;
    };
    auto broken = [&](const char* step) {
        die_here(step);
#if !defined(PBCK_PS5)
        std::string h;  // essais : couper à cette étape
        return fs::read(fs::host("/data/pbc-test-vault-fail"), h, 64) && h.find("kill:") == std::string::npos && h.find(step) != std::string::npos;
#else
        (void)step;
        return false;
#endif
    };
    Json rep = Json::object(), reconnect = Json::array();
    std::vector<std::pair<std::string, std::string>> ids;
    std::vector<store::Remote> add;
    for (const auto& r : c["remotes"].items()) {
        const std::string g = vault::remote_group(r["type"].as_string());
        if (!want(g.c_str())) continue;
        // Un jeton qui tourne n'est jamais partagé par deux consoles vivantes : sur une autre console, on s'y reconnecte.
        if (r["type"].as_string() == "onedrive" && !same) { reconnect.push(r["name"]); continue; }
        store::Remote x = store::Remote::from_json(r);
        if (x.id.rfind("remote:", 0) == 0 && !x.expired()) add.push_back(x);
    }
    int added = 0, replaced = 0, kept = 0;
    if (!remotes_->restore(add, replace, ids, added, replaced, kept) || broken("remotes")) { back(); return "les appareils n'ont pas pu être remis : rien n'a changé"; }
    rep.set("remotes_added", added); rep.set("remotes_replaced", replaced); rep.set("remotes_kept", kept);
    if (want("plans")) {
        int n = 0;
        for (const auto& pj : c["plans"].items()) {
            plans::Plan p = plans::Plan::from_json(vault::remap(pj, ids)), cur;
            if (p.id.empty()) continue;
            const bool have = plans_->get(p.id, cur);
            bool twin = false;
            if (!have && !p.kind.empty()) for (const auto& x : plans_->list()) twin = twin || (x.kind == p.kind && x.action == p.action);
            if (twin || (have && !replace)) continue;
            p.next_run = plans::next_run(p, now_unix(), utc_offset());
            plans_->put(p);
            ++n;
        }
        rep.set("plans", n);
        if (broken("plans")) { back(); return "les plans n'ont pas pu être remis : rien n'a changé"; }
    }
    if (want("settings")) {
        Json sj = set0.to_json();
        const Json vs = vault::remap(c["settings"], ids);
        for (const auto& [k, v] : vs.members()) if (vault::classified(vault::Kind::settings, k) && (same || !vault::same_console_setting(k))) sj.set(k, v);
        for (const char* k : {"update_source", "update_channel", "tv_seen_version", "center_seen_version", "system_language"}) sj.set(k, set0.to_json()[k]);
        if (!set_settings(Settings::from_json(sj)) || broken("settings")) { back(); return "les réglages n'ont pas pu être remis : rien n'a changé"; }
        rep.set("settings", true);
        bool ok = true;
        {
            const std::string f = fs::host(fs::join(dir_, "emulator-settings.json"));
            if (c["emulator-settings.json"].is_object() && (replace || !fs::exists(f))) { ok = fs::write_atomic(f, c["emulator-settings.json"].dump(true) + "\n"); if (ok) { std::lock_guard<std::mutex> l(catalog_mu_); catalog_.load_manual(f); } }
        }
        {
            std::lock_guard<std::mutex> l(sync_mu_);
            const std::string f = fs::host(fs::join(dir_, "sync-prefs.json"));
            Json all = read_json(f);
            if (!all.is_object()) all = Json::object();
            const Json sp = vault::remap(c["sync-prefs.json"], ids);
            bool changed = false;
            for (const auto& [k, v] : sp.members()) if (replace || !all.has(k)) { all.set(k, v); changed = true; }
            if (changed) ok = fs::write_atomic(f, all.dump(true)) && ok;
        }
        {
            std::lock_guard<std::mutex> l(gamelib_mu_);
            Json libs = gamelib_["libs"].is_array() ? gamelib_["libs"] : Json::array();
            const Json vl = vault::remap(c["libs"], ids);
            for (const auto& x : vl.items()) {
                bool have = false;
                for (const auto& y : libs.items()) have = have || (y["place"].as_string() == x["place"].as_string() && y["path"].as_string() == x["path"].as_string());
                if (have || x["place"].as_string().empty()) continue;
                Json j = Json::object();
                j.set("place", x["place"]); j.set("path", x["path"]); j.set("games", Json::array()); j.set("scanned_at", 0); j.set("rescan", true);
                libs.push(j);
            }
            gamelib_.set("libs", libs);
            gamelib_save_locked();
            ++gamelib_rev_;
        }
        if (!ok || broken("files")) { back(); return "les réglages n'ont pas pu être remis : rien n'a changé"; }
        // Petits réglages de PS5 Center, par leurs voies normales (un disque muet n'empêche pas le reste).
        std::string e2;
        if (c["notices"]["rules"].is_object()) (void)notices_act("rules", c["notices"]["rules"], e2);
        if (c["features"].size()) (void)center_feature_set(c["features"], e2);
        if (same) for (const auto& [u, r] : c["family"]["rules"].members()) { Json x = Json::object(); x.set("user", u); x.set("daily_minutes", r["daily_minutes"]); (void)family_set_rule(x, e2); }
    }
    bool restart = false;
    if (same && want("identity")) {
        // Réunis à ce qui est déjà associé ici ; posés au prochain démarrage du moteur, avant la liaison.
        Json devs = Json::array();
        std::set<std::string> have;
        { MuGuard l(mu_, __FILE__, __LINE__); for (const auto& d : devices_.items()) { devs.push(d); have.insert(d["id"].as_string()); } }
        std::set<std::string> odd;
        for (const auto& d : c["identity"]["devices"].items()) if (d["token"].as_string().size() == 32 && !have.count(d["id"].as_string()) && (kKeepFriends || d["scope"].as_string() != "friend")) devs.push(vault::keep(vault::Kind::device, d, odd));
        Json pf = read_json(fs::host(fs::join(dir_, "link-peers.json")));
        Json peers = Json::array();
        std::set<std::string> known;
        for (const auto& p : pf["peers"].items()) { peers.push(p); known.insert(p["instance"].as_string()); }
        for (const auto& p : c["identity"]["peers"].items()) if (!p["token"].as_string().empty() && !known.count(p["instance"].as_string()) && p["instance"].as_string() != old_id) peers.push(vault::keep(vault::Kind::peer, p, odd));
        Json pj = Json::object(), id = Json::object();
        pj.set("format", "pbc-link-peers");
        pj.set("peers", peers);
        id.set("link_id", old_id);
        id.set("peers", pj);
        id.set("devices", devs);
        if (!write_private(fs::host(fs::join(dir_, "vault/identity-pending.json")), id.dump()) || broken("identity")) {
            ::unlink(fs::host(fs::join(dir_, "vault/identity-pending.json")).c_str());
            back();
            return "l'identité de la console n'a pas pu être remise : rien n'a changé";
        }
        // Lecture à distance : réunies à celles d'ici (une association d'ici gagne), écrites tout de suite.
        if (c["identity"]["remoteplay"].size()) {
            std::lock_guard<std::mutex> l(rp_store_->mu);
            std::string t;
            Json cur;
            if (!fs::read(rp_hosts_file(), t, 1u << 20) || !Json::parse(t, cur)) cur = Json::object();
            vault::wipe(t);
            Json hosts = Json::array();
            std::set<std::string> seen;
            for (const auto& h : cur["hosts"].items()) { hosts.push(h); seen.insert(h["instance"].as_string() + "/" + h["user_id"].as_string()); }
            for (const auto& h : c["identity"]["remoteplay"].items())
                if (!h["rp_key"].as_string().empty() && !seen.count(h["instance"].as_string() + "/" + h["user_id"].as_string())) hosts.push(vault::keep(vault::Kind::rphost, h, odd));
            Json f = Json::object();
            f.set("format", "pbc-remoteplay-hosts");
            f.set("hosts", hosts);
            (void)write_private(rp_hosts_file(), f.dump(true) + "\n");
            rep.set("remoteplay", static_cast<std::int64_t>(c["identity"]["remoteplay"].size()));
        }
        restart = true;
        rep.set("peers", static_cast<std::int64_t>(c["identity"]["peers"].size()));
        rep.set("paired_devices", static_cast<std::int64_t>(c["identity"]["devices"].size()));
    }
    // Fichiers de connexion d'applis : la même console seulement (une session ne va jamais à deux consoles), en dernier.
    if (same && want("apps")) {
        std::vector<std::pair<std::string, std::string>> undo;  // chemin, contenu d'avant (« \x01 » : n'existait pas)
        bool ok = true;
        std::int64_t n = 0;
        for (const auto& f : c["app_files"].items()) {
            const std::string p = f["path"].as_string();
            vault::Bytes b;
            if (p.rfind("/", 0) != 0 || p.find("/../") != std::string::npos || !full::secret_file(p) || !vault::from_hex(f["hex"].as_string(), b)) continue;
            const std::string h = fs::host(p);
            std::string old;
            const bool had = fs::exists(h);
            if (had && !replace) continue;
            if (had && !fs::read(h, old, 64u << 10)) continue;
            const std::string dir = h.substr(0, h.rfind('/'));
            std::string data(b.begin(), b.end());
            vault::wipe(b);
            if (!fs::mkdirs(dir) || !fs::write_atomic(h, data)) { vault::wipe(data); ok = false; break; }
            vault::wipe(data);
            undo.push_back({h, had ? old : std::string("\x01")});
            ++n;
        }
        if (!ok || broken("apps")) {
            for (auto& [h, old] : undo) { if (old == "\x01") ::unlink(h.c_str()); else fs::write_atomic(h, old); vault::wipe(old); }
            if (restart) ::unlink(fs::host(fs::join(dir_, "vault/identity-pending.json")).c_str());
            back();
            return "les fichiers de connexion des applis n'ont pas pu être remis : rien n'a changé";
        }
        for (auto& u : undo) vault::wipe(u.second);
        rep.set("app_files", n);
    }
    rep.set("reconnect", reconnect);
    rep.set("restart", restart);
    if (same) {  // la console reprend aussi son coffre : même clé, même mot de passe
        std::lock_guard<std::mutex> l(s.mu);
        if (!s.has && okey.valid()) {
            s.key = okey;
            s.has = true;
            s.created = now_unix();
            s.mega = c["vault"]["mega"].as_bool(kMegaDefault);
            s.labels = c["vault"]["labels"].is_object() ? vault::remap(c["vault"]["labels"], ids) : Json::object();
            s.places = vault::remap(c["vault"]["places"].is_array() ? c["vault"]["places"] : Json::array(), ids);
            vault_save_locked();
            rep.set("vault_kept", true);
        }
    }
    vault::wipe(okey.key);
    die_here("end");
    if (!erase(journal)) { back(); return "écriture impossible"; }  // la remise est acquise ici
    {
        std::lock_guard<std::mutex> l(s.mu);
        rep.set("by_code", s.open_by_code);
        s.close_open();
        s.report = rep;
        s.checks = Json::array();
        for (const auto& r : add) { Json x = Json::object(); x.set("name", r.name); x.set("state", "wait"); s.checks.push(x); }
    }
    out = rep;
    ++revision_;
    log("vault: remis, appareils +%d ~%d =%d, redémarrage %d", added, replaced, kept, restart ? 1 : 0);
    // Chaque appareil répond-il ? (lecture seule, en suivant) ; puis la relance, si l'identité est revenue.
    for (std::size_t i = 0; i < add.size() && !quit_; ++i) {
        std::string rid = add[i].id;
        for (const auto& [a, b] : ids) if (a == rid) rid = b;
        store::Remote cur;
        if (!remotes_->find(rid, cur)) cur = add[i];
        auto res = std::make_shared<bool>(false);
#if !defined(PBCK_PS5)
        const bool skip = std::getenv("PBC_VAULT_OFFLINE") && vault::remote_group(cur.type) != "devices";  // essais : aucun service réel appelé
#else
        constexpr bool skip = false;
#endif
        const bool done = !skip && vault_io(8000, [cur, res] {
            std::string e;
            store::FtpConfig cfg = cur.ftp;
            cfg.account = cur.id;
            auto st = store::connect(cur.type, cfg, e);
            std::vector<fs::Entry> l;
            *res = st && st->list(cur.type == "switch" ? std::string("/JKSV") : cur.ftp.root.empty() ? std::string("/") : cur.ftp.root, l);
        });
        std::lock_guard<std::mutex> l(s.mu);
        Json a = Json::array();
        for (std::size_t k = 0; k < s.checks.size(); ++k) { Json x = s.checks[k]; if (k == i) x.set("state", done && *res ? "ok" : "reconnect"); a.push(x); }
        s.checks = a;
    }
    return "";
}

}  // namespace pbc
