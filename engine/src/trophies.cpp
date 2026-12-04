// Trophées PS5 (PS5 Center), en LECTURE SEULE : les jeux, leur progression par joueur, et la liste d'un jeu. Rien n'est
// déblocable ni modifiable d'ici. Les trophées PS4 sont chiffrés : non lus.
// Format lu dans des projets publics, comme du texte (rien repris) : TROPHY.UCP (conteneur « B228C60A » avec tropconf.json et
// tropmeta_<langue>.json) et TRPTITLE.DAT (« T2PD » : blocs de 1024 octets suivis de leur SHA-256 ; pas de chiffrement).
// Sources : B-a-t-a-n-g/PS5_Trophy_Hexpat (GPL-3.0), kauansilvalopes/trophy (GPL-3.0 ou plus), kiikeep/KIK-Trophy (MIT).
// Tout est vérifié avant usage (bornes, empreintes) ; un fichier qui ne ressemble pas à ce format est dit « illisible ».
#include "engine.hpp"

#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <mutex>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <ctime>
#include <map>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/ours.hpp"
#include "core/util.hpp"
#include "images/images.hpp"
#include "tasks/tasks.hpp"

namespace pbc {

namespace {
constexpr const char* conf_root = "/user/trophy2/nobackup/conf";

std::uint32_t be32(const std::string& s, std::size_t p) {
    return p + 4 > s.size() ? 0 : static_cast<std::uint32_t>(static_cast<unsigned char>(s[p])) << 24 | static_cast<std::uint32_t>(static_cast<unsigned char>(s[p + 1])) << 16 |
                                      static_cast<std::uint32_t>(static_cast<unsigned char>(s[p + 2])) << 8 | static_cast<unsigned char>(s[p + 3]);
}
std::uint64_t be64(const std::string& s, std::size_t p) { return static_cast<std::uint64_t>(be32(s, p)) << 32 | be32(s, p + 4); }

bool good_set(const std::string& n) {  // NPWR12345_00
    if (n.size() != 12 || n.compare(0, 4, "NPWR") != 0 || n[9] != '_') return false;
    for (std::size_t i = 4; i < 12; ++i) if (i != 9 && (n[i] < '0' || n[i] > '9')) return false;
    return true;
}

// TROPHY.UCP lu par morceaux : l'en-tête et la table (88 entrées pour un gros jeu), puis seulement l'entrée voulue — jamais
// tout le fichier (33 Mo relevés sur une PS5, presque tout en images ; tropconf.json est près de la fin).
// En-tête : B228C60A, version, taille totale (u64), nombre d'entrées (u32 à 0x10), taille d'une entrée (64, u32 à 0x14),
// table à 0x60 ; une entrée = nom (32 octets), position (u64 à +0x20), taille (u64 à +0x28), tout en gros-boutiste.
struct Ucp { std::string path, table; std::uint32_t n = 0; std::uint64_t size = 0; };

bool ucp_open(const std::string& host_path, Ucp& u) {
    u = {};
    FILE* f = std::fopen(host_path.c_str(), "rb");
    if (!f) return false;
    std::string head(0x60, '\0');
    bool ok = std::fread(&head[0], 1, head.size(), f) == head.size() && be32(head, 0) == 0xB228C60Au && be32(head, 0x14) == 64;
    const std::uint32_t n = ok ? be32(head, 0x10) : 0;
    ok = ok && n > 0 && n <= 4096 && ::fseeko(f, 0, SEEK_END) == 0;
    const off_t end = ok ? ::ftello(f) : 0;
    ok = ok && end > 0 && 0x60 + static_cast<std::uint64_t>(n) * 64 <= static_cast<std::uint64_t>(end) && ::fseeko(f, 0x60, SEEK_SET) == 0;
    if (ok) { u.table.assign(static_cast<std::size_t>(n) * 64, '\0'); ok = std::fread(&u.table[0], 1, u.table.size(), f) == u.table.size(); }
    std::fclose(f);
    if (!ok) { u = {}; return false; }
    u.path = host_path; u.n = n; u.size = static_cast<std::uint64_t>(end);
    return true;
}

// Une entrée, par son nom (au plus `limit` octets). Vide si absente, hors du fichier ou trop grosse.
std::string ucp_get(const Ucp& u, const std::string& want, std::uint64_t limit) {
    for (std::uint32_t i = 0; i < u.n; ++i) {
        const std::size_t p = static_cast<std::size_t>(i) * 64;
        const std::string name(u.table.data() + p, ::strnlen(u.table.data() + p, 32));
        if (name != want) continue;
        const std::uint64_t off = be64(u.table, p + 32), size = be64(u.table, p + 40);
        if (off > u.size || size > u.size - off || size > limit) return {};
        FILE* f = std::fopen(u.path.c_str(), "rb");
        if (!f) return {};
        std::string out(static_cast<std::size_t>(size), '\0');
        const bool ok = ::fseeko(f, static_cast<off_t>(off), SEEK_SET) == 0 && std::fread(&out[0], 1, out.size(), f) == out.size();
        std::fclose(f);
        return ok ? out : std::string();
    }
    return {};
}

// L'identifiant d'un trophée : un nombre, ou (fichiers de la PS5, relevé du 27/11) une chaîne de chiffres « "0001" ».
std::int64_t trophy_id(const Json& v) {
    if (v.is_number()) return v.as_int(-1);
    const std::string t = v.as_string();
    if (t.empty() || t.size() > 4 || t.find_first_not_of("0123456789") != std::string::npos) return -1;
    return std::atoi(t.c_str());
}

// Un champ sous l'un de ses noms (ceux de nos notes, ou ceux des fichiers de la console).
const Json& field(const Json& j, std::initializer_list<const char*> names) {
    static const Json none;
    for (const char* n : names) if (j.has(n)) return j[n];
    return none;
}

// Le flux de TRPTITLE.DAT, bloc par bloc, chaque empreinte vérifiée (un bloc vide a une empreinte vide).
bool dat_stream(const std::string& d, std::string& out) {
    if (d.size() < 0x40 || d.compare(0, 4, "T2PD") != 0) return false;
    const std::uint64_t block = be64(d, 8), count = be64(d, 0x20);
    if (block != 0x420 || count == 0 || count > 4096 || 0x40 + count * block > d.size()) return false;
    for (std::uint64_t k = 0; k < count; ++k) {
        const std::string data = d.substr(static_cast<std::size_t>(0x40 + k * block), 0x400), sum = d.substr(static_cast<std::size_t>(0x40 + k * block + 0x400), 0x20);
        const bool empty = data.find_first_not_of('\0') == std::string::npos;
        if (empty && sum.find_first_not_of('\0') == std::string::npos) { out += data; continue; }
        static const char* const hx = "0123456789abcdef";
        std::string hex;
        for (unsigned char c : sum) { hex += hx[c >> 4]; hex += hx[c & 15]; }
        if (sha256_hex(data) != hex) return false;
        out += data;
    }
    return out.size() >= 0x40 && out.compare(0, 4, "T2TD") == 0;
}

struct Earned { std::int64_t at = 0; };
// Les trophées gagnés : identifiant → heure (Unix, 0 si inconnue). Enregistrements de type 0x800 et de taille 0x50.
bool earned_of(const std::string& path, std::map<std::int64_t, Earned>& out) {
    std::string d, s;
    if (!fs::read(path, d, 8u << 20) || !dat_stream(d, s)) return false;
    bool any = false;
    for (std::size_t p = 0; p + 0x60 <= s.size(); p += 16) {
        if (be32(s, p) != 0x800 || be32(s, p + 4) != 0x50) continue;
        const std::uint32_t id = be32(s, p + 0x10), flags = be32(s, p + 0x14);
        if (id > 1023) continue;
        any = true;
        if ((flags & 1) == 0) { p += 0x60 - 16; continue; }
        const std::uint64_t ticks = be64(s, p + 0x20);  // microsecondes depuis l'an 1
        const std::int64_t at = static_cast<std::int64_t>(ticks / 1000000) - 62135596800LL;
        out[id] = {at > 0 ? at : 0};
        p += 0x60 - 16;
    }
    return any;
}

struct Set { std::string id, title; std::int64_t mtime = 0; std::vector<Json> trophies; bool ok = false; };
}  // namespace

// B8 : trophées gagnés dans le contenu d'un TRPTITLE.DAT (empreintes de blocs vérifiées) ; -1 s'il est illisible ou abîmé.
int trophies_earned_count(const std::string& d) {
    std::string s;
    if (!dat_stream(d, s)) return -1;
    int n = 0;
    for (std::size_t p = 0; p + 0x60 <= s.size(); p += 16) {
        if (be32(s, p) != 0x800 || be32(s, p + 4) != 0x50) continue;
        if (be32(s, p + 0x10) > 1023) continue;
        if (be32(s, p + 0x14) & 1) ++n;
        p += 0x60 - 16;
    }
    return n;
}

namespace {

// Le catalogue d'un jeu, dans la langue demandée (ou l'anglais, ou la première trouvée).
Set read_set(const std::string& id, const std::string& lang, bool details) {
    Set s;
    s.id = id;
    const std::string path = fs::host(std::string(conf_root) + "/" + id + "/TROPHY.UCP");
    fs::Entry e;
    Ucp u;
    if (!fs::stat(path, e) || !ucp_open(path, u)) return s;
    s.mtime = e.mtime;
    Json conf, meta;
    if (!Json::parse(ucp_get(u, "tropconf.json", 4u << 20), conf)) return s;
    const Json& list = field(conf, {"trophies", "trophyList"});
    if (!list.is_array()) return s;
    for (const std::string& l : {lang, std::string("en-US"), std::string("en-GB"), std::string("fr-FR"), std::string("ja-JP")})
        if (!l.empty() && !meta.is_object()) { Json m; if (Json::parse(ucp_get(u, "tropmeta_" + l + ".json", 4u << 20), m) && m.is_object()) meta = m; }
    const Json& md = meta.has("metadata") ? meta["metadata"] : meta;
    s.title = field(field(md, {"titleMetadata"}), {"name", "titleName"}).as_string();
    if (s.title.empty()) s.title = field(md, {"titleName", "name"}).as_string();
    std::map<std::int64_t, std::pair<std::string, std::string>> text;
    const Json& tmeta = field(md, {"trophyMetadata", "trophies"});  // gardé nommé : jamais une boucle sur un temporaire
    if (details) for (const auto& t : tmeta.items())
        text[trophy_id(field(t, {"id", "trophyId"}))] = {field(t, {"name", "trophyName"}).as_string(), field(t, {"detail", "trophyDetail", "description"}).as_string()};
    for (const auto& t : list.items()) {
        Json x = Json::object();
        const std::int64_t tid = trophy_id(field(t, {"id", "trophyId"}));
        if (tid < 0 || tid > 1023) continue;
        x.set("id", tid); x.set("grade", field(t, {"grade", "trophyGrade", "trophyType"}).as_string()); x.set("hidden", field(t, {"hidden", "isHidden"}).as_bool());
        if (details) { const auto n = text.find(tid); x.set("name", n == text.end() ? std::string() : n->second.first); x.set("detail", n == text.end() ? std::string() : n->second.second); }
        s.trophies.push_back(x);
    }
    s.ok = !s.trophies.empty();
    return s;
}

std::string dat_path(const std::string& user, const std::string& set) { return fs::host("/user/home/" + user + "/trophy2/nobackup/data/" + set + "/TRPTITLE.DAT"); }

std::string lang_code(const std::string& l) {  // notre langue → celle des fichiers de trophées
    if (l.rfind("fr", 0) == 0) return l == "fr-CA" ? "fr-CA" : "fr-FR";
    static const std::map<std::string, const char*> m = {{"en", "en-US"}, {"de", "de-DE"}, {"es", "es-ES"}, {"es-419", "es-419"}, {"it", "it-IT"}, {"ja", "ja-JP"}, {"ko", "ko-KR"}, {"nl", "nl-NL"}, {"pl", "pl-PL"},
        {"pt-BR", "pt-BR"}, {"pt-PT", "pt-PT"}, {"ru", "ru-RU"}, {"tr", "tr-TR"}, {"ar", "ar-AE"}, {"zh-Hans", "zh-Hans"}, {"zh-Hant", "zh-Hant"}, {"vi", "vi-VN"}};
    const auto i = m.find(l);
    return i == m.end() ? std::string("en-US") : i->second;
}
}  // namespace

// La progression de chaque joueur dans chaque jeu. `sets` : les catalogues déjà lus (relus s'ils ont changé).
namespace {
Gate gate{"trophies", 2};
struct Job { std::string lang; std::vector<std::pair<std::string, std::string>> accs; Json sets = Json::object(), out = Json::object(); };

void compute(Job& job) {
    const std::string& lang = job.lang;
    std::vector<fs::Entry> dirs;
    const bool present = fs::list(fs::host(conf_root), dirs);
    Json sets = Json::array();
    // Par joueur : le total de ses trophées, et les derniers gagnés (tous jeux réunis).
    struct Won { std::int64_t at = 0, id = 0; std::string set, title, name, grade; };
    struct Sum { std::int64_t earned = 0, games = 0, complete = 0; std::map<std::string, std::int64_t> grades; std::vector<Won> won; };
    std::map<std::string, Sum> sums;
    for (const auto& e : dirs) {
        if (!e.dir || !good_set(e.name)) continue;
        // Le catalogue n'est relu que s'il a changé.
        fs::Entry fe;
        if (!fs::stat(fs::host(std::string(conf_root) + "/" + e.name + "/TROPHY.UCP"), fe)) continue;
        const std::string mark = lang + "|" + std::to_string(fe.mtime) + "|" + std::to_string(fe.size);
        Json c = job.sets[e.name];
        if (c["mark"].as_string() != mark) {
            const Set s = read_set(e.name, lang, true);
            c = Json::object();
            c.set("mark", mark); c.set("ok", s.ok); c.set("title", s.title);
            Json grades = Json::object(), ids = Json::array();
            for (const auto& t : s.trophies) { grades.set(t["grade"].as_string(), grades[t["grade"].as_string()].as_int(0) + 1); Json q = Json::array(); q.push(t["id"]); q.push(t["grade"]); q.push(t["name"]); ids.push(q); }
            c.set("grades", grades); c.set("ids", ids);
            job.sets.set(e.name, c);
        }
        Json j = Json::object();
        j.set("id", e.name); j.set("title", c["title"]); j.set("readable", c["ok"]);
        if (!c["ok"].as_bool()) { sets.push(j); continue; }
        std::map<std::int64_t, std::string> grade_of, name_of;
        for (const auto& q : c["ids"].items()) { grade_of[q[std::size_t{0}].as_int()] = q[std::size_t{1}].as_string(); name_of[q[std::size_t{0}].as_int()] = q[std::size_t{2}].as_string(); }
        j.set("total", static_cast<std::int64_t>(grade_of.size())); j.set("grades", c["grades"]);
        Json players = Json::array();
        for (const auto& a : job.accs) {
            const std::string p = dat_path(a.first, e.name);
            if (!fs::exists(p)) continue;
            Json y = Json::object();
            y.set("user", a.first); y.set("name", a.second);
            std::map<std::int64_t, Earned> got;
            if (!earned_of(p, got)) { y.set("readable", false); players.push(y); continue; }
            y.set("readable", true);
            std::int64_t n = 0, last = 0;
            Json gr = Json::object();
            for (const auto& [id, x] : got) {
                const auto g = grade_of.find(id);
                if (g == grade_of.end()) continue;  // un trophée qui n'est pas dans ce catalogue ne compte pas
                ++n; last = std::max(last, x.at);
                gr.set(g->second, gr[g->second].as_int(0) + 1);
                Sum& sum = sums[a.first];
                ++sum.earned; ++sum.grades[g->second];
                if (x.at) sum.won.push_back({x.at, id, e.name, c["title"].as_string(), name_of[id], g->second});
            }
            if (n) ++sums[a.first].games;
            if (n && n == static_cast<std::int64_t>(grade_of.size())) ++sums[a.first].complete;
            y.set("earned", n); y.set("grades", gr); y.set("last", last);
            players.push(y);
        }
        j.set("players", players);
        sets.push(j);
    }
    Json players = Json::array();
    for (const auto& a : job.accs) {
        const auto i = sums.find(a.first);
        if (i == sums.end()) continue;
        Sum& u = i->second;
        const std::size_t keep = std::min<std::size_t>(12, u.won.size());
        std::partial_sort(u.won.begin(), u.won.begin() + static_cast<std::ptrdiff_t>(keep), u.won.end(), [](const Won& x, const Won& y) { return x.at > y.at; });
        Json p = Json::object(), gr = Json::object(), recent = Json::array();
        for (const auto& [g, n] : u.grades) gr.set(g, n);
        for (std::size_t k = 0; k < keep; ++k) {
            const Won& w = u.won[k];
            Json r = Json::object();
            r.set("set", w.set); r.set("title", w.title); r.set("id", w.id); r.set("name", w.name); r.set("grade", w.grade); r.set("at", w.at);
            recent.push(r);
        }
        p.set("user", a.first); p.set("name", a.second); p.set("earned", u.earned); p.set("games", u.games); p.set("complete", u.complete); p.set("grades", gr); p.set("recent", recent);
        players.push(p);
    }
    job.out.set("players", players);
    job.out.set("present", present); job.out.set("sets", sets);
    job.out.set("ps4", false);  // chiffrés : non lus
}
}  // namespace

// Gardée 60 s (un catalogue pèse plusieurs Mio). Le travail de fichiers se fait dans un fil à part, 20 s au plus.
// 3.2.62 : pour le bilan de la maison, la dernière lecture suffit (le bilan est gardé 10 min) : jamais 20 s d'attente
// pour relire les trophées si on les a déjà ; une lecture en cours n'est pas attendue (try_lock).
Json Engine::trophies_known() {
    std::unique_lock<std::mutex> l(trophies_mu_, std::try_to_lock);
    if (!l.owns_lock() || !trophies_at_) return Json();
    return trophies_;
}

Json Engine::trophies() {
    if (!center_feature("trophies")) { Json o = Json::object(); o.set("off", true); o.set("sets", Json::array()); return o; }
    std::lock_guard<std::mutex> l(trophies_mu_);
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    const std::string lang = lang_code(settings().language);
    if (trophies_at_ && now - trophies_at_ < 60 && trophies_lang_ == lang) return trophies_;
    auto job = std::make_shared<Job>();
    job->lang = lang; job->sets = trophy_sets_;
    if (!accounts_bounded(job->accs)) return Json();
    if (!run_bounded(gate, 20000, [job] { compute(*job); })) {
        log("trophées : le disque n'a pas répondu");
        return Json();
    }
    trophy_sets_ = job->sets; trophies_ = job->out; trophies_at_ = now; trophies_lang_ = lang;
    return trophies_;
}

// Les trophées d'un jeu pour un joueur : nom, grade, gagné ou non, quand. Un trophée caché et pas gagné garde son secret.
Json Engine::trophy_list(const std::string& set, const std::string& user, std::string& error) {
    if (!good_set(set)) { error = "jeu inconnu"; return Json(); }
    bool known = false;
    std::vector<std::pair<std::string, std::string>> accs;
    if (!accounts_bounded(accs)) { error = "le disque n'a pas répondu"; return Json(); }
    for (const auto& a : accs) known = known || a.first == user;
    if (!known) { error = "compte inconnu"; return Json(); }
    if (!center_feature("trophies")) { error = "lecture des trophées coupée"; return Json(); }
    struct Box { Set s; std::map<std::int64_t, Earned> got; bool read = false; };
    auto box = std::make_shared<Box>();
    const std::string lang = lang_code(settings().language);
    if (!run_bounded(gate, 10000, [box, set, user, lang] { box->s = read_set(set, lang, true); box->read = earned_of(dat_path(user, set), box->got); })) { error = "le disque n'a pas répondu"; return Json(); }
    const Set& s = box->s;
    if (!s.ok) { error = "trophées illisibles (format inconnu)"; return Json(); }
    const std::map<std::int64_t, Earned>& got = box->got;
    const bool read = box->read;
    Json a = Json::array();
    for (auto t : s.trophies) {
        const auto g = got.find(t["id"].as_int());
        t.set("earned", g != got.end());
        if (g != got.end()) t.set("at", g->second.at);
        else if (t["hidden"].as_bool()) { t.set("name", ""); t.set("detail", ""); }
        a.push(t);
    }
    Json out = Json::object();
    out.set("id", set); out.set("title", s.title); out.set("progress_readable", read); out.set("trophies", a);
    return out;
}

// L'image d'un jeu ou d'un trophée gagné : une PNG du catalogue.
bool Engine::trophy_icon(const std::string& set, const std::string& id, std::string& png) {
    if (!good_set(set) || id.size() > 4 || id.find_first_not_of("0123456789") != std::string::npos) return false;
    if (!center_feature("trophies")) return false;
    auto box = std::make_shared<std::string>();
    const std::string path = fs::host(std::string(conf_root) + "/" + set + "/TROPHY.UCP");
    const std::string want = id;
    if (!run_bounded(gate, 10000, [box, path, want] {  // la table, puis seulement l'image voulue (8 Mo au plus)
            Ucp u;
            if (!ucp_open(path, u)) return;
            if (want.empty()) {
                for (const char* n : {"icon0.png", "icon0_en-US.png", "icon0_en-GB.png", "icon0_fr-FR.png", "icon0_ja-JP.png"}) if (box->empty()) *box = ucp_get(u, n, 8u << 20);
            } else {
                char n[16];
                std::snprintf(n, sizeof n, "trop%04d.png", std::atoi(want.c_str()));
                *box = ucp_get(u, n, 8u << 20);
            }
        })) return false;
    png = *box;
    return png.size() > 8 && png.compare(1, 3, "PNG") == 0;
}

// ---- 0.6.19 : un trophée débloqué en écrivant TRPTITLE.DAT --------------------------------------------------------------
// Idée de la méthode publique de Trophy Manager (github.com/kauansilvalopes/trophy, src/t2pd.hpp, GPL-3.0-or-later ; aucune
// ligne reprise) : un déblocage reproduit octet pour octet dans le fichier du joueur, empreintes des blocs recalculées. Ici :
// UN trophée bronze, d'un jeu qui n'est pas ASTRO's Playroom, sur la console armée par son nom, sans jeu ni tâche en cours ;
// le dossier du jeu copié et vérifié AVANT ; le fichier écrit à côté, relu, puis mis à sa place par un renommage ; au premier
// écart : abandon, journal, plus rien avant le prochain démarrage du moteur. Rien n'est envoyé à PSN.
namespace {
std::atomic<bool> g_tw_off{false};
std::mutex g_tw_mu;
const char* const kTwBlockedTitles[] = {"PPSA01325"};  // ASTRO's PLAYROOM (jamais, quelle que soit la console)

void put32(std::string& s, std::size_t p, std::uint32_t v) { for (int i = 0; i < 4; ++i) s[p + i] = static_cast<char>(v >> (24 - 8 * i)); }
void put64(std::string& s, std::size_t p, std::uint64_t v) { for (int i = 0; i < 8; ++i) s[p + i] = static_cast<char>(v >> (56 - 8 * i)); }

// Un enregistrement (type, taille totale) dans le flux, aligné sur 16 octets ; pour 0x800, celui de ce trophée.
long tw_find(const std::string& s, std::uint32_t type, std::uint32_t size, long id = -1) {
    for (std::size_t p = 0x180; p + size <= s.size(); p += 16)  // comme la méthode d'origine : les enregistrements après 0x1c0 du fichier (0x180 du flux sans l'en-tête)
        if (be32(s, p) == type && be32(s, p + 4) == size && (id < 0 || be32(s, p + 0x10) == static_cast<std::uint32_t>(id))) return static_cast<long>(p);
    return -1;
}

// Le fichier refait à partir du flux modifié : en-tête inchangé, chaque bloc suivi de son SHA-256 (un bloc vide : 0).
bool tw_rebuild(const std::string& file, const std::string& stream, std::string& out) {
    const std::uint64_t block = be64(file, 8), count = be64(file, 0x20);
    if (block != 0x420 || stream.size() != count * 0x400) return false;
    out = file;
    for (std::uint64_t k = 0; k < count; ++k) {
        const std::string data = stream.substr(static_cast<std::size_t>(k * 0x400), 0x400);
        const std::size_t at = static_cast<std::size_t>(0x40 + k * block);
        out.replace(at, 0x400, data);
        std::string sum(32, '\0');
        if (data.find_first_not_of('\0') != std::string::npos) {
            const std::string hex = sha256_hex(data);
            for (std::size_t i = 0; i < 32; ++i) sum[i] = static_cast<char>(std::strtol(hex.substr(i * 2, 2).c_str(), nullptr, 16));
        }
        out.replace(at + 0x400, 32, sum);
    }
    return true;
}

bool tw_copy_dir(const std::string& from, const std::string& to, int& files) {  // fichiers seulement (un dossier de jeu en a peu)
    std::vector<fs::Entry> es;
    if (!fs::list(from, es)) return false;
    fs::mkdirs(to);
    for (const auto& e : es) {
        if (e.dir) continue;
        std::string d, back;
        if (!fs::read(fs::join(from, e.name), d, 64u << 20) || !fs::write_atomic(fs::join(to, e.name), d) || !fs::read(fs::join(to, e.name), back, 64u << 20) || back != d) return false;
        ++files;
    }
    return files > 0;
}

bool tw_name_ok(const std::string& x) { return !x.empty() && x.size() <= 16 && x.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos; }
}  // namespace

Json Engine::trophy_write_status() {
    Json j = Json::object();
    std::string armed;
    (void)fs::read(fs::host(fs::join(dir_, "trophy-armed")), armed, 256);
    j.set("armed", !armed.empty() && armed == console_name());
    j.set("disabled", g_tw_off.load());
    Json backups = Json::array();  // les copies gardées (joueur/jeu), pour « Revenir en arrière »
    std::vector<fs::Entry> us;
    if (fs::list(fs::host(fs::join(dir_, "trophy-backup")), us))
        for (const auto& u : us) {
            std::vector<fs::Entry> ss;
            if (u.dir && fs::list(fs::host(fs::join(fs::join(dir_, "trophy-backup"), u.name)), ss))
                for (const auto& x : ss) if (x.dir) { Json b = Json::object(); b.set("user", u.name); b.set("set", x.name); backups.push(b); }
        }
    j.set("backups", backups);
    return j;
}

bool Engine::trophy_write_arm(const Json& body, std::string& error) {
    if (!center_feature("trophy_write")) { error = "trophées en écriture coupés (Dépannage) : essai à faire avec l'accord du propriétaire"; return false; }
    const std::string name = body["console_name"].as_string();
    if (name.empty() || name != console_name()) { error = "trophées : le nom donné n'est pas celui de cette console : rien n'est armé"; return false; }
    if (!body["offline_confirmed"].as_bool()) { error = "trophées : confirmez d'abord que cette console n'est pas connectée au PSN"; return false; }
    if (!fs::write_atomic(fs::host(fs::join(dir_, "trophy-armed")), name)) { error = "écriture impossible"; return false; }
    log("trophées en écriture : console armée (%s), hors PSN confirmé", name.c_str());
    return true;
}

bool Engine::trophy_write_disarm(std::string& error) {
    (void)error;
    (void)::unlink(fs::host(fs::join(dir_, "trophy-armed")).c_str());
    log("trophées en écriture : console désarmée");
    return true;
}

bool Engine::trophy_unlock(const Json& body, std::string& error) {
    if (!center_feature("trophy_write")) { error = "trophées en écriture coupés (Dépannage) : essai à faire avec l'accord du propriétaire"; return false; }
    if (!trophy_write_status()["armed"].as_bool()) { error = "trophées : cette console n'est pas armée pour l'essai"; return false; }
    if (g_tw_off.load()) { error = "trophées : un essai a échoué, plus rien n'est tenté avant le prochain démarrage du moteur"; return false; }
    const std::string user = body["user"].as_string(), set = body["set"].as_string();
    const std::int64_t id = body["id"].as_int(-1);
    if (!tw_name_ok(user) || !good_set(set) || id < 0 || id > 127) { error = "trophée inconnu"; return false; }
    if (std::time(nullptr) < 1700000000) { error = "trophées : l'horloge de la console n'est pas à l'heure"; return false; }
    const std::string run = images::running_title_soon();
    if (!run.empty() && run != "?" && !pbc::is_ours(run)) { error = "un jeu est ouvert : fermez-le d'abord"; return false; }
    if (std::string rt, rn; queue_->running(rt, rn)) { error = "une tâche est en cours : attendez la fin"; return false; }
    for (const char* t : kTwBlockedTitles) {  // jamais ASTRO's Playroom : son lot de trophées, d'après le lien de ce jeu sur la console
        std::string bind;
        if (fs::read(fs::host(std::string("/system_data/priv/appmeta/") + t + "/trophy2/npbind.dat"), bind, 1u << 16) && bind.find(set) != std::string::npos) { error = "trophées : ce jeu est exclu de l'essai"; return false; }
    }
    const Set cat = read_set(set, "en-US", false);
    if (!cat.ok) { error = "trophées : catalogue de ce jeu illisible"; return false; }
    std::string upper = cat.title;
    for (auto& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (upper.find("ASTRO'S PLAYROOM") != std::string::npos || upper.find("ASTRO’S PLAYROOM") != std::string::npos) { error = "trophées : ce jeu est exclu de l'essai"; return false; }
    std::string grade;
    for (const auto& t : cat.trophies) if (t["id"].as_int() == id) grade = t["grade"].as_string();
    if (grade != "B" && grade != "b") { error = "trophées : seuls les trophées bronze sont permis pour l'essai"; return false; }
    std::lock_guard<std::mutex> l(g_tw_mu);
    const std::string dir = fs::host("/user/home/" + user + "/trophy2/nobackup/data/" + set), path = fs::join(dir, "TRPTITLE.DAT");
    std::string file, stream;
    if (!fs::read(path, file, 8u << 20) || !dat_stream(file, stream)) { error = "trophées : fichier du joueur illisible ou abîmé : rien n'est écrit"; return false; }
    const long st = tw_find(stream, 0x800, 0x50, id), h = tw_find(stream, 0x2, 0x60), a = tw_find(stream, 0x600, 0x1f0), b = tw_find(stream, 0x700, 0xb0);
    if (st < 0 || h < 0 || a < 0 || b < 0) { log("trophées en écriture : format inattendu (%s) : rien n'est écrit", set.c_str()); error = "trophées : format du fichier inconnu, rien n'est écrit"; return false; }
    if (be32(stream, static_cast<std::size_t>(st) + 0x14) & 1) { error = "trophées : ce trophée est déjà gagné"; return false; }
    // 1. La copie du dossier, vérifiée, avant toute écriture (gardée : la première reste, pour revenir à l'état d'origine).
    const std::string bdir = fs::host(fs::join(fs::join(fs::join(dir_, "trophy-backup"), user), set));
    if (!fs::exists(bdir)) {
        int n = 0;
        if (!tw_copy_dir(dir, bdir, n)) { g_tw_off = true; log("trophées en écriture : copie du dossier impossible (%s) : essai abandonné", set.c_str()); error = "trophées : copie du dossier impossible : rien n'est écrit"; return false; }
        log("trophées en écriture : dossier %s copié (%d fichier(s))", set.c_str(), n);
    }
    // 2. Le déblocage dans le flux.
    const std::uint64_t ticks = (static_cast<std::uint64_t>(std::time(nullptr)) + 62135596800ULL) * 1000000ULL;
    const std::size_t S = static_cast<std::size_t>(st), H = static_cast<std::size_t>(h), A = static_cast<std::size_t>(a), B = static_cast<std::size_t>(b);
    put32(stream, S + 0x14, 0x11);
    put32(stream, S + 0x18, 0x2000);
    put64(stream, S + 0x20, ticks);
    put64(stream, S + 0x30, ticks);
    static const unsigned char trailer[16] = {0x55, 0, 0, 0, 0, 0, 0, 0x08, 0, 0, 0, 0, 0, 0, 0, 0x01};
    for (int i = 0; i < 16; ++i) stream[S + 0x40 + i] = static_cast<char>(trailer[i]);
    for (const std::size_t bm : {A + 0x80, A + 0x180, B + 0x40}) stream[bm + static_cast<std::size_t>(id / 8)] = static_cast<char>(static_cast<unsigned char>(stream[bm + static_cast<std::size_t>(id / 8)]) | (1u << (id % 8)));
    for (const std::size_t t : {A + 0x40, A + 0x70, B + 0x20}) put64(stream, t, ticks);
    if (be64(stream, H + 0x20) < ticks) put64(stream, H + 0x20, ticks);
    put64(stream, H + 0x28, 0);
    put64(stream, H + 0x18, be64(stream, H + 0x18) + 2);
    put64(stream, A + 0x10, be64(stream, A + 0x10) + 1);
    // 3. Le fichier refait, vérifié (empreintes, taille), écrit à côté, relu, puis mis à sa place par un renommage.
    std::string out, check;
    if (!tw_rebuild(file, stream, out) || out.size() != file.size() || !dat_stream(out, check) || check != stream) { g_tw_off = true; log("trophées en écriture : fichier refait invalide : essai abandonné"); error = "trophées : fichier refait invalide, rien n'est écrit"; return false; }
    const std::string tmp = path + ".pbc-new";
    std::string back;
    if (!fs::write_atomic(tmp, out) || !fs::read(tmp, back, 8u << 20) || back != out || ::rename(tmp.c_str(), path.c_str()) != 0 || !fs::read(path, back, 8u << 20) || back != out) {
        g_tw_off = true;
        (void)::unlink(tmp.c_str());
        log("trophées en écriture : écriture refusée (%s) : essai abandonné ; la copie est dans trophy-backup", set.c_str());
        error = "trophées : écriture refusée : essai abandonné (la copie est gardée)";
        return false;
    }
    log("trophées en écriture : %s n° %lld débloqué (une écriture)", set.c_str(), static_cast<long long>(id));
    return true;
}

bool Engine::trophy_restore(const Json& body, std::string& error) {
    if (g_tw_off.load()) { error = "trophées : un essai a échoué, plus rien n'est tenté avant le prochain démarrage du moteur"; return false; }
    const std::string user = body["user"].as_string(), set = body["set"].as_string();
    if (!tw_name_ok(user) || !good_set(set)) { error = "trophée inconnu"; return false; }
    const std::string run = images::running_title_soon();
    if (!run.empty() && run != "?" && !pbc::is_ours(run)) { error = "un jeu est ouvert : fermez-le d'abord"; return false; }
    std::lock_guard<std::mutex> l(g_tw_mu);
    const std::string bdir = fs::host(fs::join(fs::join(fs::join(dir_, "trophy-backup"), user), set)), dir = fs::host("/user/home/" + user + "/trophy2/nobackup/data/" + set);
    std::string kept, s;
    if (!fs::read(fs::join(bdir, "TRPTITLE.DAT"), kept, 8u << 20) || !dat_stream(kept, s)) { error = "trophées : aucune copie valable de ce jeu : rien à remettre"; return false; }
    int n = 0;
    if (!tw_copy_dir(bdir, dir, n)) {
        g_tw_off = true;
        log("trophées en écriture : remise de la copie refusée (%s) : plus rien avant le prochain démarrage du moteur", set.c_str());
        error = "trophées : la console a refusé la remise de la copie";
        return false;
    }
    (void)fs::remove_tree(bdir);  // remise : le prochain essai refera sa copie
    log("trophées en écriture : %s remis d'origine (%d fichier(s))", set.c_str(), n);
    return true;
}

}  // namespace pbc

