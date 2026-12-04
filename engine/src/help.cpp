// Dépannage (PS5 Center) : des vérifications sur ce que le moteur sait déjà (aucun appel système, aucune connexion), et un
// rapport à joindre à un message, en un zip sans donnée sensible : jamais un jeton, un mot de passe, une adresse, un nom de
// console, de joueur, d'ami ou de NAS. Les fonctions qui lisent la console se coupent ici (center-features.json).
#include "engine.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <fcntl.h>
#include <unistd.h>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/util.hpp"
#include "core/zip.hpp"
#include "link/link.hpp"

namespace pbc {

namespace {
Gate features_gate{"features-file"}, journal_gate{"journal"};
constexpr const char* kFeatures[] = {"sensors", "gallery", "trophies", "remoteplay", "launch", "webplay", "body", "parental_close", "overlay_toggle", "tvwatch", "fan_native", "multipad", "foldercopy", "wake", "lightbar", "led", "trophy_write", "fps_native"};
}

// ---- Fonctions que l'on peut couper ----
// Capteurs : coupés tant qu'on ne les a pas allumés (appels système neufs, jamais essayés sur une console). Réglage pas encore
// lu ou illisible : tout est coupé.
Json Engine::center_features() {
    const auto s = features_s_;
    (void)small_ready(s, features_gate, 2000);  // pas lu : la route répond 503
    std::lock_guard<std::mutex> l(s->mu);
    Json f = Json::object();
    f.set("sensors", s->loaded && s->data["sensors"].as_bool(false));
    f.set("gallery", s->loaded && s->data["gallery"].as_bool(true));
    f.set("trophies", s->loaded && s->data["trophies"].as_bool(true));
    f.set("remoteplay", s->loaded && s->data["remoteplay"].as_bool(true));
    f.set("launch", s->loaded && s->data["launch"].as_bool(false));  // 0.3 « Lancer » : coupé tant que l'essai sur une console n'est pas fait
    f.set("webplay", s->loaded && s->data["webplay"].as_bool(false));  // 0.4 : jeu dans la page (prototype), coupé par défaut
    f.set("body", s->loaded && s->data["body"].as_bool(false));
    f.set("parental_close", s->loaded && s->data["parental_close"].as_bool(false));
    f.set("overlay_toggle", s->loaded && s->data["overlay_toggle"].as_bool(false));
    f.set("fan_native", s->loaded && s->data["fan_native"].as_bool(false));
    f.set("multipad", s->loaded && s->data["multipad"].as_bool(false));
    f.set("foldercopy", s->loaded && s->data["foldercopy"].as_bool(false));  // 2/12 : Stockage › copier un dossier vers une clé ou un NAS  // C29d : joueurs 2 à 4, manette virtuelle par invité (essai à faire sur la PS5)  // C39 : seuil des ventilateurs écrit par le moteur, essai à faire
    f.set("wake", s->loaded && s->data["wake"].as_bool(false));  // 0.6.15 : réveiller une PS5 en repos (Remote Play), essai à faire
    f.set("lightbar", s->loaded && s->data["lightbar"].as_bool(false));  // 0.6.15 : barre lumineuse de la manette dans PS5 Center, essai à faire
    f.set("led", s->loaded && s->data["led"].as_bool(false));  // 0.6.17 : LED de la console (PS5-01 seulement, armée par son nom), essai à faire
    f.set("fps_native", s->loaded && s->data["fps_native"].as_bool(false));  // C30 B0 (4/12) : nos images/s, lues au pilote d'affichage, essai à faire
    f.set("trophy_write", s->loaded && s->data["trophy_write"].as_bool(false));  // 0.6.19 : un trophée bronze d'un jeu de test (PS5-01, armée), essai à faire  // 0.6.17 : LED de la console (PS5-01 seulement, armée par son nom), essai à faire  // 0.6.15 : barre lumineuse de la manette dans PS5 Center, essai à faire
    f.set("tvwatch", s->loaded && s->data["tvwatch"].as_bool(false));  // C22 : regarder depuis la télé, essai à faire (décodeur C29e)  // C30 : régler la barre en jeu d'onionHEN, essai à faire  // C21 : fermeture douce, coupée tant que le propriétaire ne l'a pas vue  // 0.7 : lire le ventilateur (signature d'un projet public), coupé par défaut
    return f;
}

bool Engine::center_feature(const std::string& k) { return center_features()[k].as_bool(); }

// Sans attendre le disque (boucle du moteur, pages qui ne font qu'afficher l'état) : le réglage déjà lu, sinon « coupé ».
// Mêmes valeurs par défaut que center_features().
bool Engine::center_feature_now(const std::string& k) {
    const auto s = features_s_;
    {
        std::lock_guard<std::mutex> l(s->mu);
        if (s->loaded) return s->data[k].as_bool(k == "gallery" || k == "trophies" || k == "remoteplay");
    }
    (void)bounded::start(features_gate, [s] { small_read(*s); });  // pas encore lu : lu à part (borné), la réponse suivante l'aura
    return false;
}

bool Engine::center_feature_set(const Json& b, std::string& error) {
    for (const auto& [k, v] : b.members()) {
        if (k == "pin") continue;  // C21 P1 : le code parent, pas une fonction
        bool known = false;
        for (const char* x : kFeatures) known = known || k == x;
        if (!known || v.as_bool(true) != v.as_bool(false)) { error = "réglage invalide"; return false; }
    }
    if (!family_pin_check(b["pin"].as_string(), error)) return false;  // C21 P1 : une fonction ne change qu'avec le code parent, s'il y en a un
    if (!small_ready(features_s_, features_gate, 2000)) { error = "le disque n'a pas répondu"; return false; }
    std::lock_guard<std::mutex> l(features_s_->mu);
    for (const auto& [k, v] : b.members()) if (k != "pin") features_s_->data.set(k, v);
    (void)writer_->put(features_s_->path, features_s_->data.dump());  // sous le verrou : jamais deux écritures dans le désordre
    if (b.has("webplay") && !b["webplay"].as_bool()) play_stop();  // coupé : le port du jeu dans la page se ferme
    return true;
}

Json Engine::bounded_state() {
    Json j = Json::object();
    std::lock_guard<std::mutex> l(bounded::state().mu);
    j.set("running", static_cast<std::int64_t>(bounded::state().running)); j.set("late", static_cast<std::int64_t>(bounded::state().late));
    j.set("max_running", static_cast<std::int64_t>(bounded::kMaxRunning)); j.set("max_late", static_cast<std::int64_t>(bounded::kMaxLate));
    return j;
}

// ---- Masquer ----
namespace {
bool word(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

void replace_all(std::string& s, const std::string& what, const char* by) {
    if (what.size() < 3) return;
    for (std::size_t p = s.find(what); p != std::string::npos; p = s.find(what, p)) { s.replace(p, what.size(), by); p += std::char_traits<char>::length(by); }
}

// Adresses, identifiants longs, adresses web et de courriel.
std::string mask(const std::string& in) {
    std::string out;
    std::size_t i = 0;
    while (i < in.size()) {
        if (in.compare(i, 7, "http://") == 0 || in.compare(i, 8, "https://") == 0 || in.compare(i, 6, "ftp://") == 0 || in.compare(i, 7, "sftp://") == 0 || in.compare(i, 6, "smb://") == 0) {
            while (i < in.size() && !std::isspace(static_cast<unsigned char>(in[i])) && in[i] != '"' && in[i] != ')') ++i;
            out += "<adresse>";
            continue;
        }
        if (word(in[i]) && (i == 0 || !word(in[i - 1]))) {
            std::size_t e = i;
            while (e < in.size() && (word(in[e]) || in[e] == '.' || in[e] == '-' || in[e] == ':' || in[e] == '@' || in[e] == '+' || in[e] == '/' || in[e] == '=')) ++e;
            std::string t = in.substr(i, e - i);
            while (!t.empty() && (t.back() == '.' || t.back() == ':' || t.back() == '-')) t.pop_back();
            // IPv4 (avec ou sans port)
            int dots = 0, colons = 0;
            bool ip = true, v6 = true;
            for (const char c : t) {
                if (c == '.') ++dots;
                if (c == ':') ++colons;
                if (!std::isdigit(static_cast<unsigned char>(c)) && c != '.' && c != ':') ip = false;
                if (!std::isxdigit(static_cast<unsigned char>(c)) && c != ':') v6 = false;
            }
            if (ip && dots == 3) { out += "<ip>"; i += t.size(); continue; }
            if (v6 && colons >= 2 && t.size() > 8) { out += "<ip>"; i += t.size(); continue; }
            if (t.find('@') != std::string::npos) { out += "<courriel>"; i += t.size(); continue; }
            // un bloc de lettres et chiffres
            std::size_t w = i;
            while (w < in.size() && word(in[w])) ++w;
            const std::string b = in.substr(i, w - i);
            std::size_t hex = 0, digit = 0;
            for (const char c : b) { if (std::isxdigit(static_cast<unsigned char>(c))) ++hex; if (std::isdigit(static_cast<unsigned char>(c))) ++digit; }
            const bool title = (b.compare(0, 4, "PPSA") == 0 || b.compare(0, 4, "CUSA") == 0 || b.compare(0, 4, "NPXS") == 0) && b.size() <= 12;
            if (!title && ((hex == b.size() && digit > 0 && b.size() >= 8 && digit < b.size()) || (b.size() >= 16 && digit >= 2) || (hex == b.size() && b.size() >= 16))) { out += "<id>"; i = w; continue; }
            out += b;
            i = w;
            continue;
        }
        out += in[i++];
    }
    return out;
}
}  // namespace

// Masque plusieurs textes (les noms ne sont lus qu'une fois). Faux : les comptes n'ont pas répondu, rien n'est donné.
bool Engine::help_scrub(std::vector<std::string>& texts) {
    std::vector<std::string> names;
    auto add = [&](const std::string& n) { if (n.size() >= 3) names.push_back(n); };
    add(console_name());
    std::vector<std::pair<std::string, std::string>> accs;
    std::vector<std::string> ids;
    if (!accounts_bounded(accs, &ids)) return false;
    for (const auto& a : accs) { add(a.first); add(a.second); }
    for (const auto& i : ids) add(i);
    if (link_) { const Json ps = link_->peers(); for (const auto& p : ps.items()) { add(p["name"].as_string()); add(p["host"].as_string()); add(p["instance"].as_string()); } }
    const Json rs = remotes_json();
    for (const auto& r : rs.items()) for (const auto& [k, v] : r.members()) if (v.is_string() && k != "type" && k != "use") add(v.as_string());
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });  // le plus long d'abord
    for (auto& s : texts) { for (const auto& n : names) replace_all(s, n, "<nom>"); s = mask(s); }
    return true;
}

// ---- Vérifications ---- (ce que le moteur sait déjà)
Json Engine::help_checks() {
    Json a = Json::array();
    auto add = [&](const char* k, const char* state, const std::string& what) { Json x = Json::object(); x.set("key", k); x.set("state", state); x.set("what", what); a.push(x); };
    add("engine", "ok", engine_version);
    std::vector<Place> ps;
    { MuGuard l(mu_, __FILE__, __LINE__); ps = places_; }
    std::string low;
    for (const auto& p : ps) if (p.total > 0 && p.free < p.total / 10) low += (low.empty() ? "" : ", ") + p.label;
    add("disk", low.empty() ? "ok" : "todo", low);
    std::int64_t on = 0, off = 0;
    if (link_) { const Json peers = link_->peers(); for (const auto& p : peers.items()) if (p["paired"].as_bool() && p["scope"].as_string() != "friend") (p["online"].as_bool() ? on : off) += 1; }
    add("peers", off ? "todo" : "ok", std::to_string(on) + "/" + std::to_string(on + off));
    std::string failed;
    std::int64_t bad = 0;
    for (const auto& t : queue_->list()) { const Json x = t.to_json(); if (x["state"].as_string() == "failed") { ++bad; if (failed.empty()) failed = x["title"].as_string(); } }
    add("tasks", bad ? "todo" : "ok", failed);
    add("sensors", center_feature("sensors") ? "ok" : "off", "");
    const Json bs = bounded_state();
    add("blocked", bs["late"].as_int() ? "todo" : "ok", std::to_string(bs["late"].as_int()));
    Json out = Json::object();
    out.set("checks", a);
    out.set("bounded", bs);
    return out;
}

// Le rapport : un zip, tout masqué.
std::string Engine::help_report() {
    Json st = Json::object();
    st.set("engine", engine_version); st.set("firmware", firmware()); st.set("now", static_cast<std::int64_t>(std::time(nullptr)));
    st.set("features", center_features()); st.set("checks", help_checks()["checks"]);
    Json disks = Json::array();
    std::vector<Place> ps;
    { MuGuard l(mu_, __FILE__, __LINE__); ps = places_; }
    for (const auto& p : ps) { Json d = Json::object(); d.set("type", static_cast<std::int64_t>(p.type == Place::Type::internal ? 0 : 1)); d.set("free", p.free); d.set("total", p.total); disks.push(d); }
    st.set("disks", disks);
    Json tasks = Json::array();
    for (const auto& t : queue_->list()) {
        if (tasks.size() >= 40) break;
        const Json x = t.to_json();
        Json y = Json::object();
        for (const char* k : {"type", "state", "step", "error", "created", "finished"}) y.set(k, x[k]);
        tasks.push(y);
    }
    // La fin du journal et les versions des applis : dans un fil à part.
    struct Box { std::string log_text, bc, pc; };
    auto box = std::make_shared<Box>();
    std::string path = log_file_path();
#if !defined(PBCK_PS5)
    if (path.empty()) path = fs::host("/data/pbc-test-journal.txt");  // Mac (tests) : pas de journal sur fichier
#endif
    const std::string apps(fs::dirname(app_dir_));
    if (!run_bounded(journal_gate, 5000, [box, path, apps] {
            for (auto& [tid, to] : {std::pair<const char*, std::string*>{"PPSA99950", &box->bc}, {"PPSA99951", &box->pc}}) {
                std::string t;
                Json v;
                if (fs::read(fs::host(fs::join(fs::join(apps, tid), "version.json")), t, 65536) && Json::parse(t, v)) *to = v["version"].as_string();
            }
            const int f = path.empty() ? -1 : ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
            if (f < 0) return;
            const off_t size = ::lseek(f, 0, SEEK_END), from = size > 200 * 1024 ? size - 200 * 1024 : 0;
            std::string& text = box->log_text;
            text.resize(static_cast<std::size_t>(size - from));
            const ssize_t n = text.empty() ? 0 : ::pread(f, text.data(), text.size(), from);
            text.resize(n > 0 ? static_cast<std::size_t>(n) : 0);
            ::close(f);
            if (from > 0) text.erase(0, std::min(text.size(), text.find('\n') + 1));
        })) return {};
    st.set("backup_center", box->bc); st.set("ps5_center", box->pc);
    const std::string read_me = "Rapport de PS5 Center. Noms, adresses, identifiants et jetons sont masques. Relisez les fichiers avant de les envoyer.\r\n"
                                "PS5 Center report. Names, addresses, ids and tokens are masked. Read the files before sending them.\r\n";
    std::vector<std::string> texts{st.dump(), tasks.dump(), box->log_text};
    if (!help_scrub(texts)) return {};
    return zip::build({{"LISEZMOI.txt", read_me}, {"etat.json", texts[0]}, {"taches.json", texts[1]}, {"journal.txt", texts[2]}});
}

// La page de PS5 Center sur le téléphone.
Json Engine::help_qr() {
    Json j = Json::object();
    const std::string ip = link::local_ipv4();
    if (ip.empty()) return j;
    const std::string url = "http://" + ip + ":52372/";
    j.set("url", url);
    j.set("qr", qr_code(url));
    return j;
}

}  // namespace pbc
