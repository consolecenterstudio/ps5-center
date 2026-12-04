// PS5 Center : les Switch de la maison (docs/CONCEPTION-switch.md), sur demande seulement : rien au démarrage, rien sur un tic.
// 1. « Déployer sur les Switch » : un .nro d'une appli du catalogue (figé ici), téléchargé de sa dernière version publiée sur
//    GitHub (HTTPS vérifié, empreinte SHA-256 publiée comparée), envoyé par le FTP (ou SMB) déjà réglé de la Switch : sous un
//    nom temporaire, vérifié (taille et relecture complète comparée), puis seulement mis en place ; l'ancien gardé en .bak
//    (un seul). Échec : le temporaire est effacé, l'ancien remis. Le moteur n'écrit que sous /switch/<appli>/ (ou le .nro
//    déjà présent dans /switch/), jamais ailleurs.
// 2. « Associer Akira à une PS5 » : le moteur fait l'association par code PIN (rp::regist, 0.4) avec le compte du profil
//    Akira, puis remplace SEULEMENT rp_regist_key, rp_key et rp_key_type de la bonne entrée de /switch/akira/akira.toml,
//    ligne à ligne (le reste à l'octet près), avec akira.toml.bak avant. Entrée absente : rien n'est écrit. Les clés et le PIN
//    ne sont jamais rendus, journalisés ni gardés sur la PS5.
#include "engine.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <thread>

#include "accounts/accounts.hpp"
#include "arsenal.hpp"
#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/http_client.hpp"
#include "core/util.hpp"
#include "link/link.hpp"
#include "rp/rp.hpp"
#include "store/remotes.hpp"

namespace pbc {

namespace {
Gate sw_accounts_gate{"switch-accounts"};

// ---- Le catalogue (une version du moteur le change, comme les payloads) ----------------------------------------------
struct SwApp { const char* id; const char* name; const char* repo; const char* asset; const char* dir; const char* license; };
const SwApp kSwApps[] = {
    {"akira", "Akira", "chiaki-ng/akira", "akira.nro", "/switch/akira", "AGPL-3.0"},
    {"ftpd", "ftpd", "mtheall/ftpd", "ftpd.nro", "/switch/ftpd", "GPL-3.0"},
};
constexpr std::uint64_t kMaxNro = 64u << 20;

const SwApp* sw_app(const std::string& id) {
    for (const auto& a : kSwApps) if (id == a.id) return &a;
    return nullptr;
}

// Seuls chemins où le moteur écrit sur une Switch : sous /switch/, sans « .. ».
bool sw_allowed(const std::string& p) { return p.rfind("/switch/", 0) == 0 && p.find("..") == std::string::npos && p.find('\\') == std::string::npos; }

std::string gh_base() {
#if !defined(PBCK_PS5)
    if (const char* u = std::getenv("PBC_SWITCH_GH")) return u;  // essais du Mac : un faux GitHub
#endif
    return "https://api.github.com/";
}
bool good_asset_url(const std::string& u, const SwApp& a) {
#if !defined(PBCK_PS5)
    if (std::getenv("PBC_SWITCH_GH") && u.rfind("http://127.0.0.1:", 0) == 0) return true;
#endif
    return u.rfind(std::string("https://github.com/") + a.repo + "/releases/download/", 0) == 0;
}

// La connexion a été refusée parce que la Switch veut un identifiant (ex. « 430 Invalid user » en anonyme).
bool anonymous_refused(const store::FtpConfig& c, const std::string& err) {
    const bool anon = c.user.empty() || c.user == "anonymous";
    return anon && (err.find("identifiant ou mot de passe refusé") != std::string::npos || err.find("430") != std::string::npos);
}

// ---- La version d'un .nro, lue dans sa section NACP (display_version), sans l'exécuter -----------------------------
std::uint32_t le32(const unsigned char* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24; }
std::uint64_t le64(const unsigned char* p) { return le32(p) | static_cast<std::uint64_t>(le32(p + 4)) << 32; }
std::string clean_version(const char* p, std::size_t n) {
    std::string v;
    for (std::size_t i = 0; i < n && p[i]; ++i) if (p[i] >= 0x20 && p[i] < 0x7f) v += p[i];
    return v;
}
// `at(off, n, out)` lit n octets à off ; vide si ce n'est pas un .nro avec ses ressources.
template <class At> std::string nro_version(At at) {
    std::string h;
    if (!at(0, 0x80, h) || h.size() < 0x20 || h.compare(0x10, 4, "NRO0") != 0) return {};
    const std::uint32_t size = le32(reinterpret_cast<const unsigned char*>(h.data()) + 0x18);
    std::string a;
    if (!at(size, 0x38, a) || a.size() < 0x28 || a.compare(0, 4, "ASET") != 0) return {};
    const auto* ap = reinterpret_cast<const unsigned char*>(a.data());
    const std::uint64_t nacp = le64(ap + 0x18), nacp_size = le64(ap + 0x20);
    if (nacp_size < 0x3070) return {};
    std::string v;
    if (!at(size + nacp + 0x3060, 0x10, v)) return {};
    return clean_version(v.data(), v.size());
}
std::string nro_version_file(const std::string& host) {
    return nro_version([&](std::uint64_t off, std::size_t n, std::string& out) {
        FILE* f = std::fopen(host.c_str(), "rb");
        if (!f) return false;
        out.assign(n, '\0');
        const bool ok = ::fseeko(f, static_cast<off_t>(off), SEEK_SET) == 0;
        const std::size_t got = ok ? std::fread(&out[0], 1, n, f) : 0;
        std::fclose(f);
        out.resize(got);
        return got == n;
    });
}
std::string nro_version_store(store::Store& st, const std::string& path) {
    return nro_version([&](std::uint64_t off, std::size_t n, std::string& out) {
        std::string err;
        auto r = st.open_at(path, off, err);
        if (!r) return false;
        out.assign(n, '\0');
        std::size_t got = 0;
        while (got < n) { const long k = r->read(&out[got], n - got); if (k <= 0) break; got += static_cast<std::size_t>(k); }
        out.resize(got);
        return got == n;
    });
}

// Où l'appli est (ou ira) sur la Switch : /switch/<appli>/<nom>.nro, ou le .nro déjà rangé directement dans /switch/.
struct Where { std::string path; bool present = false; std::uint64_t size = 0; std::string version; };
Where sw_where(store::Store& st, const SwApp& a) {
    Where w;
    const std::string spots[] = {std::string(a.dir) + "/" + a.asset, std::string("/switch/") + a.asset};
    w.path = spots[0];
    for (const auto& p : spots) {
        fs::Entry e;
        if (st.stat(p, e) && !e.dir) { w.path = p; w.present = true; w.size = e.size; w.version = nro_version_store(st, p); break; }
    }
    return w;
}

// ---- Base64 et hexadécimal (clés de l'association) --------------------------------------------------------------
bool unhex(const std::string& h, std::string& out) {
    out.clear();
    if (h.size() % 2) return false;
    auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for (std::size_t i = 0; i < h.size(); i += 2) {
        const int a = v(h[i]), b = v(h[i + 1]);
        if (a < 0 || b < 0) return false;
        out += static_cast<char>(a << 4 | b);
    }
    return true;
}
void wipe(std::string& s) { std::fill(s.begin(), s.end(), '\0'); s.clear(); }

// ---- akira.toml, lu ligne à ligne ---------------------------------------------------------------------------------
// Les deux formes d'Akira : l'ancienne ([[consoles]] host_addr/console_id, [[registrations]] console_id/profile_id/clés) et
// la nouvelle ([[paired_consoles]] address/hardware_id, [[profiles.pairings]] hardware_id/clés, sous son [[profiles]]).
struct TomlVal { std::string text; std::size_t line = 0; char quote = 0; };
struct TomlBlock { std::string table; std::size_t parent = 0, line = 0; std::map<std::string, TomlVal> keys; };
struct Toml { std::vector<std::string> lines; std::vector<TomlBlock> blocks; std::string eol = "\n"; };

std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

bool toml_read(const std::string& text, Toml& t) {
    t = {};
    if (text.find("\r\n") != std::string::npos) t.eol = "\r\n";
    std::size_t i = 0;
    while (i <= text.size()) {
        const std::size_t nl = text.find('\n', i);
        std::string l = text.substr(i, nl == std::string::npos ? std::string::npos : nl - i);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        t.lines.push_back(l);
        if (nl == std::string::npos) break;
        i = nl + 1;
    }
    t.blocks.push_back({});  // avant le premier en-tête
    std::size_t last_profile = 0;
    bool in_multi = false;
    for (std::size_t n = 0; n < t.lines.size(); ++n) {
        const std::string l = trim(t.lines[n]);
        if (in_multi) { if (l.find("\"\"\"") != std::string::npos || l.find("'''") != std::string::npos) in_multi = false; continue; }
        if (l.empty() || l[0] == '#') continue;
        if (l[0] == '[') {
            const bool arr = l.size() > 1 && l[1] == '[';
            const std::size_t e = l.find(arr ? "]]" : "]");
            if (e == std::string::npos) return false;
            TomlBlock b;
            b.line = n;
            b.table = trim(l.substr(arr ? 2 : 1, e - (arr ? 2 : 1)));
            if (b.table == "profiles") last_profile = t.blocks.size();
            if (b.table == "profiles.pairings") b.parent = last_profile;
            t.blocks.push_back(b);
            continue;
        }
        const std::size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trim(l.substr(0, eq));
        std::string v = trim(l.substr(eq + 1));
        if (v.rfind("\"\"\"", 0) == 0 || v.rfind("'''", 0) == 0) { if (v.size() < 6 || v.find(v.substr(0, 3), 3) == std::string::npos) in_multi = true; continue; }
        TomlVal tv;
        tv.line = n;
        if (!v.empty() && (v[0] == '"' || v[0] == '\'')) {
            const std::size_t q = v.find(v[0], 1);
            if (q == std::string::npos) continue;
            tv.quote = v[0];
            tv.text = v.substr(1, q - 1);
        } else {
            const std::size_t h = v.find('#');
            tv.text = trim(h == std::string::npos ? v : v.substr(0, h));
        }
        t.blocks.back().keys[k] = tv;
    }
    return true;
}
const std::string& tget(const TomlBlock& b, const char* k) {
    static const std::string none;
    const auto it = b.keys.find(k);
    return it == b.keys.end() ? none : it->second.text;
}
// La ligne `k = …` de ce bloc, avec une nouvelle valeur (même guillemets, même espacement avant la valeur, commentaire gardé).
bool tset(Toml& t, const TomlBlock& b, const char* k, const std::string& value, bool quoted) {
    const auto it = b.keys.find(k);
    if (it == b.keys.end()) return false;
    std::string& l = t.lines[it->second.line];
    const std::size_t eq = l.find('=');
    std::size_t start = eq + 1;
    while (start < l.size() && (l[start] == ' ' || l[start] == '\t')) ++start;
    std::size_t end;
    if (it->second.quote) {
        end = l.find(it->second.quote, start + 1);
        if (end == std::string::npos) return false;
        ++end;
    } else {
        end = start;
        while (end < l.size() && l[end] != ' ' && l[end] != '\t' && l[end] != '#') ++end;
    }
    const char q = it->second.quote ? it->second.quote : '"';
    l = l.substr(0, start) + (quoted ? std::string(1, q) + value + q : value) + l.substr(end);
    return true;
}
std::string toml_text(const Toml& t) {
    std::string out;
    for (std::size_t i = 0; i < t.lines.size(); ++i) { out += t.lines[i]; if (i + 1 < t.lines.size()) out += t.eol; }
    return out;
}

void toml_reparse(Toml& t) {
    std::string x = toml_text(t);
    toml_read(x, t);
    wipe(x);
}
std::string toml_str(const std::string& v) {
    std::string o = "\"";
    for (char c : v) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7f) o += c;
    }
    return o + "\"";
}
// hardware_id d'Akira : l'adresse MAC de la PS5 en 12 chiffres hexadécimaux minuscules, sans séparateur.
std::string norm_mac(const std::string& m) {
    std::string o;
    for (char c : m) {
        if (c == ':' || c == '-' || c == '.') continue;
        o += static_cast<char>(c >= 'A' && c <= 'F' ? c - 'A' + 'a' : c);
    }
    return o.size() == 12 && o.find_first_not_of("0123456789abcdef") == std::string::npos ? o : std::string();
}
bool same_account(const std::string& b64v, const std::string& bytes) {
    std::string a;
    const bool same = rp::unb64(b64v, a) && a.size() == 8 && a == bytes;
    wipe(a);
    return same;
}

// Une association à mettre dans akira.toml : la PS5 (adresse, MAC, nom), le compte (8 octets) et son nom, les clés.
struct Grant { std::string instance, ip, mac, console, user, account, rk64, k64; int type = 0; };
void wipe(Grant& g) { wipe(g.rk64); wipe(g.k64); wipe(g.account); }

// Le profil d'Akira de ce compte (profile_id) ; absent : ajouté à la fin, avec le numéro suivant.
std::string akira_profile(Toml& t, const Grant& g) {
    long top = 0;
    for (const auto& b : t.blocks) {
        if (b.table != "profiles") continue;
        if (same_account(tget(b, "account_id"), g.account)) return tget(b, "profile_id");
        top = std::max(top, std::atol(tget(b, "profile_id").c_str()));
    }
    const std::string id = std::to_string(top + 1);
    for (const std::string& l : {std::string(), std::string("[[profiles]]"), "profile_id = " + id, "online_id = " + toml_str(g.user),
                                 "account_id = " + toml_str(rp::b64(reinterpret_cast<const std::uint8_t*>(g.account.data()), 8))})
        t.lines.push_back(l);
    toml_reparse(t);
    return id;
}

// Met l'association `g` dans le fichier : l'entrée qui existe (ancienne forme [[registrations]] ou nouvelle
// [[profiles.pairings]]) voit SEULEMENT rp_regist_key, rp_key et rp_key_type remplacés ; sans entrée, on l'ajoute dans la
// forme d'aujourd'hui ([[paired_consoles]] et [[profiles.pairings]] sous le bon profil). Le reste reste à l'octet près.
bool akira_grant(Toml& t, const Grant& g, std::string& why) {
    const std::string pid = akira_profile(t, g);
    std::vector<std::string> cids, hws;
    if (!g.mac.empty()) hws.push_back(g.mac);
    for (const auto& b : t.blocks) {
        if (b.table == "consoles" && tget(b, "host_addr") == g.ip) cids.push_back(tget(b, "console_id"));
        if (b.table == "paired_consoles" && (tget(b, "address") == g.ip || (!g.mac.empty() && norm_mac(tget(b, "hardware_id")) == g.mac))) hws.push_back(norm_mac(tget(b, "hardware_id")));
    }
    bool found = false, ok = true;
    const auto has = [](const std::vector<std::string>& v, const std::string& x) { return !x.empty() && std::find(v.begin(), v.end(), x) != v.end(); };
    for (const auto& b : t.blocks) {
        const bool hit = (b.table == "registrations" && tget(b, "profile_id") == pid && has(cids, tget(b, "console_id")))
                      || (b.table == "profiles.pairings" && b.parent && tget(t.blocks[b.parent], "profile_id") == pid && has(hws, norm_mac(tget(b, "hardware_id"))));
        if (!hit) continue;
        found = true;
        ok = ok && tset(t, b, "rp_regist_key", g.rk64, true) && tset(t, b, "rp_key", g.k64, true) && tset(t, b, "rp_key_type", std::to_string(g.type), false);
    }
    if (!ok) { why = "entry"; return false; }
    if (found) return true;
    if (g.mac.empty()) { why = "entry"; return false; }  // sans l'identifiant de la PS5, on ne crée rien
    bool known = false;
    for (const auto& b : t.blocks) known = known || (b.table == "paired_consoles" && norm_mac(tget(b, "hardware_id")) == g.mac);
    if (!known) {
        for (const std::string& l : {std::string(), std::string("[[paired_consoles]]"), "hardware_id = " + toml_str(g.mac), std::string("firmware = \"ps5_1\""),
                                     "name = " + toml_str(g.console), std::string("name_source = \"pairing\""), "address = " + toml_str(g.ip)})
            t.lines.push_back(l);
        toml_reparse(t);
    }
    // Sous son profil : juste après le dernier sous-tableau « profiles.… » de ce profil.
    std::size_t pi = 0;
    for (std::size_t i = 0; i < t.blocks.size(); ++i) if (t.blocks[i].table == "profiles" && tget(t.blocks[i], "profile_id") == pid) pi = i;
    if (!pi) { why = "entry"; return false; }
    std::size_t j = pi + 1;
    while (j < t.blocks.size() && t.blocks[j].table.rfind("profiles.", 0) == 0) ++j;
    std::size_t at = j < t.blocks.size() ? t.blocks[j].line : t.lines.size();
    while (at > t.blocks[pi].line + 1 && trim(t.lines[at - 1]).empty()) --at;  // avant les lignes vides qui séparent
    const std::vector<std::string> add = {std::string(), std::string("[[profiles.pairings]]"), "hardware_id = " + toml_str(g.mac), "rp_regist_key = " + toml_str(g.rk64),
                                          "rp_key = " + toml_str(g.k64), "rp_key_type = " + std::to_string(g.type)};
    t.lines.insert(t.lines.begin() + static_cast<long>(at), add.begin(), add.end());
    toml_reparse(t);
    return true;
}

// L'association `g` est-elle bien dans le fichier relu (les clés de cette PS5, sous le bon profil) ?
bool akira_has(const Toml& t, const Grant& g) {
    std::string pid;
    for (const auto& b : t.blocks) if (b.table == "profiles" && same_account(tget(b, "account_id"), g.account)) pid = tget(b, "profile_id");
    for (const auto& b : t.blocks) {
        const bool mine = (b.table == "registrations" && tget(b, "profile_id") == pid) || (b.table == "profiles.pairings" && b.parent && tget(t.blocks[b.parent], "profile_id") == pid);
        if (!pid.empty() && mine && tget(b, "rp_key") == g.k64 && tget(b, "rp_regist_key") == g.rk64) return true;
    }
    return false;
}

// Écrit akira.toml : copie avant (akira.toml.bak, s'il existait), envoi sous .part relu, puis mise en place ; échec : l'original
// remis. `had` : le fichier existait (`original` est son contenu).
bool akira_write(store::Store& st, bool had, const std::string& original, const std::string& next, std::string& why) {
    const std::string path = "/switch/akira/akira.toml", bak = path + ".bak", part = path + ".part";
    std::string back;
    if (had) {
        const bool ok = st.write_small(bak, original) && st.read_small(bak, back, 1u << 20) && back == original;
        wipe(back);
        if (!ok) { why = "backup"; return false; }
    }
    bool ok = st.write_small(part, next) && st.read_small(part, back, 1u << 20) && back == next;
    wipe(back);
    if (ok) { if (had) st.remove(path); ok = st.rename(part, path); }
    if (ok) { ok = st.read_small(path, back, 1u << 20) && back == next; wipe(back); }
    if (!ok) {
        st.remove(part);
        if (had && (!st.read_small(path, back, 1u << 20) || back != original)) st.write_small(path, original);
        if (!had) st.remove(path);
        wipe(back);
        why = "write";
        return false;
    }
    return true;
}

// Elf-Arsenal (arsenal.hpp), s'il est sur cette PS5 : un code PIN d'association. 1 : code obtenu ; 0 : pas d'Arsenal ;
// -1 : Arsenal n'a pas donné de code (« failed » ou « timeout » : 20 s d'attente puis une seconde demande).
int arsenal_pin(const std::string& ip, std::uint32_t& pin) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        const int o = arsenal::open(ip);
        if (o == 0) return attempt ? -1 : 0;
        if (o < 0) return -1;
        for (int i = 0; i < 40; ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            arsenal::Status st;
            if (!arsenal::status(ip, st)) continue;
            if (!st.pin.empty()) { pin = static_cast<std::uint32_t>(std::strtoul(st.pin.c_str(), nullptr, 10)); return 1; }
            if (st.state == "failed" || st.state == "timeout") break;
        }
        if (!attempt) std::this_thread::sleep_for(std::chrono::seconds(20));
    }
    return -1;
}

// Ouvre une Switch enregistrée ; code « anonymous_refused » quand elle veut un identifiant.
std::unique_ptr<store::Store> sw_open(const store::Remote& r, std::string& err, std::string& code) {
    auto st = store::connect(r.type, r.ftp, err);
    if (!st && anonymous_refused(r.ftp, err)) {
        code = "anonymous_refused";
        err = msgf("la Switch refuse la connexion anonyme : donnez l'identifiant FTP réglé sur la Switch (Appareils › %s)", r.name);
    }
    return st;
}
}  // namespace

// ---- Les Switch enregistrées et le catalogue : aucun appel réseau -----------------------------------------------------
Json Engine::switch_list() {
    Json o = Json::object();
    Json apps = Json::array();
    for (const auto& a : kSwApps) {
        Json x = Json::object();
        x.set("id", a.id); x.set("name", a.name); x.set("repo", a.repo); x.set("license", a.license);
        x.set("path", std::string(a.dir) + "/" + a.asset);
        apps.push(x);
    }
    o.set("apps", apps);
    Json sw = Json::array();
    if (remotes_) for (const auto& r : remotes_->list()) {
        if (r.type != "switch") continue;
        Json x = Json::object();
        x.set("id", r.id); x.set("name", r.name); x.set("host", r.ftp.host);
        x.set("proto", r.ftp.proto.empty() ? std::string("ftp") : r.ftp.proto);
        x.set("anonymous", r.ftp.user.empty() || r.ftp.user == "anonymous");
        // Sa configuration, telle qu'enregistrée (Backup Center › Appareils) : jamais le mot de passe.
        x.set("port", static_cast<std::int64_t>(r.ftp.port));
        x.set("user", r.ftp.user.empty() || r.ftp.user == "anonymous" ? std::string() : r.ftp.user);
        x.set("root", r.ftp.root.empty() ? std::string("/") : r.ftp.root);
        sw.push(x);
    }
    o.set("switches", sw);
    return o;
}

// ---- La dernière version publiée (10 min en cache) ------------------------------------------------------------------
bool Engine::switch_release(const std::string& app, Json& rel, std::string& error) {
    const SwApp* a = sw_app(app);
    if (!a) { error = "appli inconnue"; return false; }
    {
        std::lock_guard<std::mutex> l(switch_s_->mu);
        auto it = switch_s_->releases.find(app);
        if (it != switch_s_->releases.end() && now_unix() - it->second.first < 600) { rel = it->second.second; return true; }
    }
    http::Call c;
    c.url = gh_base() + "repos/" + a->repo + "/releases/latest";
    c.headers.push_back({"Accept", "application/vnd.github+json"});
    c.timeout_s = 20;
    const http::Reply r = http::call(c, {}, 1u << 20);
    Json j;
    if (!r.ok() || !Json::parse(r.body, j) || !j.is_object()) { error = r.error.empty() ? msgf("GitHub a répondu %d", r.status) : msgf("GitHub injoignable : %s", r.error); return false; }
    rel = Json::object();
    rel.set("app", app);
    rel.set("version", j["tag_name"].as_string());
    for (const auto& x : j["assets"].items()) {
        if (x["name"].as_string() != a->asset) continue;
        rel.set("url", x["browser_download_url"].as_string());
        rel.set("size", x["size"].as_int(0));
        const std::string d = x["digest"].as_string();
        rel.set("sha256", d.rfind("sha256:", 0) == 0 ? d.substr(7) : std::string());
    }
    if (rel["url"].as_string().empty() || !good_asset_url(rel["url"].as_string(), *a)) { error = msgf("%s n'est pas dans la dernière version publiée", a->asset); return false; }
    if (rel["size"].as_int(0) <= 0 || static_cast<std::uint64_t>(rel["size"].as_int(0)) > kMaxNro) { error = "fichier publié trop gros ou vide"; return false; }
    std::lock_guard<std::mutex> l(switch_s_->mu);
    switch_s_->releases[app] = {now_unix(), rel};
    return true;
}

// {app} : la version publiée, et sur chaque Switch ce qui est là (une connexion de quelques secondes chacune, en parallèle).
Json Engine::switch_plan(const Json& b, std::string& error) {
    Json rel;
    if (!switch_release(b["app"].as_string(), rel, error)) return Json();
    const SwApp* a = sw_app(b["app"].as_string());
    std::vector<store::Remote> list;
    if (remotes_) for (const auto& r : remotes_->list()) if (r.type == "switch") list.push_back(r);
    std::vector<Json> rows(list.size());
    std::vector<std::thread> th;
    for (std::size_t i = 0; i < list.size(); ++i)
        th.emplace_back([&, i] {
            Json x = Json::object();
            x.set("id", list[i].id);
            x.set("name", list[i].name);
            std::string err, code;
            auto st = sw_open(list[i], err, code);
            x.set("online", static_cast<bool>(st));
            if (!st) { x.set("error", err); x.set("code", code); rows[i] = x; return; }
            const Where w = sw_where(*st, *a);
            x.set("path", w.path);
            x.set("present", w.present);
            x.set("current", w.version);
            // À jour : même taille, et la version lue dans le .nro est celle publiée (téléchargée, ou le numéro de la version).
            std::string tag = rel["version"].as_string();
            if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) tag.erase(0, 1);
            const std::string have = switch_s_->local_version(a->id, rel);
            x.set("uptodate", w.present && w.size == static_cast<std::uint64_t>(rel["size"].as_int(0)) && !w.version.empty() && (w.version == have || w.version == tag));
            rows[i] = x;
        });
    for (auto& t : th) t.join();
    Json o = Json::object();
    o.set("app", a->id);
    o.set("name", a->name);
    o.set("version", rel["version"]);
    o.set("size", rel["size"]);
    o.set("sha256_published", !rel["sha256"].as_string().empty());
    Json sw = Json::array();
    for (auto& r : rows) sw.push(r);
    o.set("switches", sw);
    return o;
}

std::string Engine::SwitchS::local_version(const std::string& app, const Json& rel) {
    std::lock_guard<std::mutex> l(mu);
    auto it = files.find(app);
    return it != files.end() && it->second.tag == rel["version"].as_string() ? it->second.version : std::string();
}

// {app, switch, confirm} : une Switch par confirmation ; les envois passent l'un après l'autre, dans un fil à part.
bool Engine::switch_deploy(const Json& b, Json& out, std::string& error) {
    const SwApp* a = sw_app(b["app"].as_string());
    if (!a) { error = "appli inconnue"; return false; }
    if (!b["confirm"].as_bool()) { error = "confirmez l'envoi"; return false; }
    store::Remote r;
    if (!remotes_ || !remotes_->find(b["switch"].as_string(), r) || r.type != "switch") { error = "Switch inconnue"; return false; }
    Json job = Json::object();
    job.set("id", random_id(6));
    job.set("app", a->id);
    job.set("name", a->name);
    job.set("switch", r.id);
    job.set("switch_name", r.name);
    job.set("state", "queued");  // queued, download, send, verify, done, uptodate, failed
    job.set("at", now_unix());
    bool spawn = false;
    {
        std::lock_guard<std::mutex> l(switch_s_->mu);
        for (const auto& j : switch_s_->jobs.items())
            if (j["switch"].as_string() == r.id && j["app"].as_string() == a->id && (j["state"].as_string() == "queued" || j["state"].as_string() == "download" || j["state"].as_string() == "send" || j["state"].as_string() == "verify")) { error = "déjà en cours pour cette Switch"; return false; }
        Json all = Json::array();
        all.push(job);
        for (const auto& j : switch_s_->jobs.items()) if (all.size() < 30) all.push(j);
        switch_s_->jobs = all;
        if (!switch_s_->worker) { switch_s_->worker = true; spawn = true; }
    }
    log("switch : envoi de %s demandé vers %s", a->name, r.name.c_str());
    if (spawn) std::thread([this, s = switch_s_] { switch_worker(s); }).detach();
    out = job;
    return true;
}

Json Engine::switch_jobs() {
    std::lock_guard<std::mutex> l(switch_s_->mu);
    return switch_s_->jobs;
}

void Engine::switch_update(const std::shared_ptr<SwitchS>& s, const std::string& id, const std::function<void(Json&)>& f) {
    std::lock_guard<std::mutex> l(s->mu);
    Json all = Json::array();
    for (const auto& j : s->jobs.items()) { Json x = j; if (x["id"].as_string() == id) f(x); all.push(x); }
    s->jobs = all;
}

void Engine::switch_worker(std::shared_ptr<SwitchS> s) {
    for (;;) {
        Json job;
        {
            std::lock_guard<std::mutex> l(s->mu);
            const auto& items = s->jobs.items();
            for (auto it = items.rbegin(); it != items.rend(); ++it) if ((*it)["state"].as_string() == "queued") { job = *it; break; }  // le plus ancien d'abord
            if (!job.is_object()) { s->worker = false; return; }
        }
        const std::string id = job["id"].as_string();
        std::string err, code;
        const std::string state = switch_run(s, job, err, code);
        switch_update(s, id, [&](Json& x) { x.set("state", state); x.set("error", err); x.set("code", code); x.set("finished", now_unix()); });
        log("switch : %s vers %s : %s%s%s", job["name"].as_string().c_str(), job["switch_name"].as_string().c_str(), state.c_str(), err.empty() ? "" : " : ", msg_text(err).c_str());
    }
}

// Le fichier publié sur le disque de la PS5 (<état>/switch/<appli>.nro), téléchargé une fois par version, empreinte vérifiée.
bool Engine::switch_fetch(const std::shared_ptr<SwitchS>& s, const Json& rel, const std::string& app, std::string& host, std::string& err) {
    const std::string dir = fs::host(fs::join(dir_, "switch"));
    host = dir + "/" + app + ".nro";
    {
        std::lock_guard<std::mutex> l(s->mu);
        auto it = s->files.find(app);
        fs::Entry e;
        if (it != s->files.end() && it->second.tag == rel["version"].as_string() && fs::stat(host, e) && e.size == static_cast<std::uint64_t>(rel["size"].as_int(0))) return true;
    }
    fs::mkdirs(dir);
    const std::string part = host + ".part";
    FILE* f = std::fopen(part.c_str(), "wb");
    if (!f) { err = "le disque de la console n'a pas pu l'écrire"; return false; }
    Sha256 h;
    std::uint64_t got = 0;
    const std::uint64_t want = static_cast<std::uint64_t>(rel["size"].as_int(0));
    http::Call c;
    c.url = rel["url"].as_string();
    c.timeout_s = 30;
    const http::Reply r = http::fetch(c, [&](const char* p, std::size_t n) {
        got += n;
        if (got > want) return false;
        h.add(p, n);
        return std::fwrite(p, 1, n, f) == n;
    });
    const bool closed = std::fclose(f) == 0;
    const std::string sum = h.hex();
    if (!r.ok() || !closed || got != want) { std::remove(part.c_str()); err = r.error.empty() ? msgf("téléchargement incomplet (%d)", r.status) : msgf("téléchargement impossible : %s", r.error); return false; }
    if (!rel["sha256"].as_string().empty() && sum != rel["sha256"].as_string()) { std::remove(part.c_str()); err = "empreinte du fichier téléchargé différente de celle publiée : rien n'est envoyé"; return false; }
    if (std::rename(part.c_str(), host.c_str()) != 0) { std::remove(part.c_str()); err = "le disque de la console n'a pas pu l'écrire"; return false; }
    SwitchS::File fl;
    fl.tag = rel["version"].as_string();
    fl.version = nro_version_file(host);
    fl.sha256 = sum;
    std::lock_guard<std::mutex> l(s->mu);
    s->files[app] = fl;
    return true;
}

std::string Engine::switch_run(const std::shared_ptr<SwitchS>& s, const Json& job, std::string& err, std::string& code) {
    const std::string id = job["id"].as_string(), app = job["app"].as_string();
    const SwApp* a = sw_app(app);
    store::Remote r;
    if (!a || !remotes_ || !remotes_->find(job["switch"].as_string(), r)) { err = "Switch inconnue"; return "failed"; }
    switch_update(s, id, [](Json& x) { x.set("state", "download"); });
    Json rel;
    std::string host;
    if (!switch_release(app, rel, err) || !switch_fetch(s, rel, app, host, err)) return "failed";
    const std::uint64_t size = static_cast<std::uint64_t>(rel["size"].as_int(0));
    const std::string version = s->local_version(app, rel);
    switch_update(s, id, [&](Json& x) { x.set("version", rel["version"]); x.set("total", static_cast<std::int64_t>(size)); x.set("done", static_cast<std::int64_t>(0)); });
    auto st = sw_open(r, err, code);
    if (!st) return "failed";
    const Where w = sw_where(*st, *a);
    if (!sw_allowed(w.path)) { err = "chemin refusé"; return "failed"; }
    switch_update(s, id, [&](Json& x) { x.set("from", w.version); x.set("path", w.path); });
    if (w.present && w.size == size && !version.empty() && w.version == version) return "uptodate";
    fs::Space sp;
    if (st->space(w.path, sp) && sp.free < size + (1u << 20)) { err = "carte SD de la Switch pleine"; return "failed"; }
    // 1. Envoi sous <nom>.nro.part (le Writer écrit lui-même dans un .part, puis le renomme : on vise donc « .part »).
    const std::string part = w.path + ".part", bak = w.path + ".bak";
    switch_update(s, id, [](Json& x) { x.set("state", "send"); });
    auto cleanup = [&] { st->remove(part); st->remove(part + ".part"); };
    {
        auto wr = st->create(part, err);
        if (!wr) { cleanup(); return "failed"; }
        FILE* f = std::fopen(host.c_str(), "rb");
        if (!f) { wr->abort(); cleanup(); err = "fichier téléchargé illisible"; return "failed"; }
        std::vector<char> buf(256u << 10);
        std::uint64_t sent = 0;
        std::int64_t shown = 0;
        bool ok = true;
        for (std::size_t n; ok && (n = std::fread(buf.data(), 1, buf.size(), f)) > 0;) {
            ok = wr->write(buf.data(), n);
            sent += n;
            if (now_unix() != shown) { shown = now_unix(); switch_update(s, id, [&](Json& x) { x.set("done", static_cast<std::int64_t>(sent)); }); }
        }
        std::fclose(f);
        if (!ok || sent != size) { wr->abort(); cleanup(); if (err.empty()) err = "envoi interrompu (Switch déconnectée ?)"; return "failed"; }
        if (!wr->commit(err)) { cleanup(); return "failed"; }
    }
    // 2. Vérification : taille, puis relecture complète comparée octet par octet au fichier publié.
    switch_update(s, id, [&](Json& x) { x.set("state", "verify"); x.set("done", static_cast<std::int64_t>(size)); });
    fs::Entry e;
    if (!st->stat(part, e) || e.size != size) { cleanup(); err = "taille différente après l'envoi"; return "failed"; }
    {
        auto rd = st->open(part, err);
        FILE* f = rd ? std::fopen(host.c_str(), "rb") : nullptr;
        if (!f) { cleanup(); if (err.empty()) err = "relecture impossible"; return "failed"; }
        std::vector<char> x(64u << 10), y(64u << 10);
        std::uint64_t seen = 0;
        bool same = true;
        for (long n; same && (n = rd->read(x.data(), x.size())) > 0;) {
            same = std::fread(y.data(), 1, static_cast<std::size_t>(n), f) == static_cast<std::size_t>(n) && std::memcmp(x.data(), y.data(), static_cast<std::size_t>(n)) == 0;
            seen += static_cast<std::uint64_t>(n);
        }
        std::fclose(f);
        rd.reset();
        if (!same || seen != size) { cleanup(); err = "le fichier relu sur la Switch est différent : rien n'est remplacé"; return "failed"; }
    }
    // 3. Mise en place : l'ancien devient .bak (un seul gardé), le nouveau prend sa place ; échec → l'ancien remis.
    if (w.present) {
        st->remove(bak);
        if (!st->rename(w.path, bak)) { cleanup(); err = "copie de l'ancienne version impossible : rien n'est remplacé"; return "failed"; }
    }
    if (!st->rename(part, w.path)) {
        if (w.present) st->rename(bak, w.path);
        cleanup();
        err = "renommage refusé : l'ancienne version est remise";
        return "failed";
    }
    return "done";
}

// ---- « Configurer pour jouer à distance » : tout d'un trait, pour une Switch --------------------------------------------
Json Engine::switch_setup_state() {
    std::lock_guard<std::mutex> l(switch_s_->mu);
    return switch_s_->setup.is_object() ? switch_s_->setup : [] { Json j = Json::object(); j.set("state", "idle"); return j; }();
}

void Engine::switch_step(const std::shared_ptr<SwitchS>& s, std::size_t i, const char* state, const std::string& why) {
    std::lock_guard<std::mutex> l(s->mu);
    Json steps = Json::array();
    std::size_t n = 0;
    for (const auto& x : s->setup["steps"].items()) { Json y = x; if (n++ == i) { y.set("state", state); y.set("why", why); } steps.push(y); }
    s->setup.set("steps", steps);
}

// {switch, pins: {instance ("" : cette PS5) : code}} : répond tout de suite ; l'avancement se lit à part. Les PS5 : celle-ci et
// mes PS5 jumelées allumées (jamais une amie). Le code PIN vient d'Elf-Arsenal s'il est là, sinon de `pins`.
bool Engine::switch_setup(const Json& b, std::string& error) {
    if (!center_feature("remoteplay")) { error = "jouer à distance est coupé (Dépannage)"; return false; }
    store::Remote r;
    if (!remotes_ || !remotes_->find(b["switch"].as_string(), r) || r.type != "switch") { error = "Switch inconnue"; return false; }
    std::vector<SetupPs5> ps5s;
    SetupPs5 here;
    here.name = console_name();
    {
        auto box = std::make_shared<std::vector<accounts::Account>>();
        auto addr = std::make_shared<std::string>();
        auto front = std::make_shared<std::string>();
        if (!run_bounded(sw_accounts_gate, 5000, [box, addr, front] { *box = accounts::list(); *addr = link::local_ipv4(); *front = foreground_user_hex(); })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
        for (const auto& a : *box) { if (a.user_id == *front) here.accounts.insert(here.accounts.begin(), {a.account_id, a.name}); else here.accounts.push_back({a.account_id, a.name}); }
        here.ip = *addr;
        here.arsenal_ip = "127.0.0.1";
    }
#if !defined(PBCK_PS5)
    std::string t;
    if (fs::read(fs::host("/data/pbc-test-switch-ps5-ip"), t, 64)) here.ip = trim(t.substr(0, t.find('\n')));
#endif
    ps5s.push_back(here);
    const Json peers = link() ? link()->peers() : Json::array();
    for (const auto& p : peers.items()) {
        if (!p["paired"].as_bool() || !p["scope"].as_string().empty() || !p["online"].as_bool()) continue;
        SetupPs5 x;
        x.instance = p["instance"].as_string();
        x.name = p["name"].as_string();
        x.ip = x.arsenal_ip = p["lan_ip"].as_string().empty() ? p["host"].as_string() : p["lan_ip"].as_string();
        ps5s.push_back(x);
    }
    std::map<std::string, std::string> pins;
    for (const auto& x : ps5s) {
        std::string d;
        for (char c : b["pins"][x.instance].as_string()) if (c >= '0' && c <= '9') d += c;
        if (!d.empty() && d.size() != 8) { error = "le code PIN a 8 chiffres"; return false; }
        if (!d.empty()) pins[x.instance] = d;
    }
    const auto s = switch_s_;
    {
        std::lock_guard<std::mutex> l(s->mu);
        if (s->setup["state"].as_string() == "running") { error = "une configuration est déjà en cours"; return false; }
        Json st = Json::object();
        st.set("state", "running");
        st.set("switch", r.id);
        st.set("switch_name", r.name);
        st.set("at", now_unix());
        Json steps = Json::array();
        auto add = [&](const char* k, const std::string& name, const std::string& inst) { Json x = Json::object(); x.set("step", k); x.set("name", name); x.set("instance", inst); x.set("state", "pending"); x.set("why", ""); steps.push(x); };
        add("akira", "Akira", "");
        add("ftpd", "ftpd", "");
        add("config", "akira.toml", "");
        for (const auto& x : ps5s) add("ps5", x.name, x.instance);
        add("write", "akira.toml", "");
        add("verify", r.name, "");
        st.set("steps", steps);
        s->setup = st;
    }
    log("switch : configuration de %s pour jouer à distance (%d PS5)", r.name.c_str(), static_cast<int>(ps5s.size()));
    std::thread([this, s, r, ps5s, pins] { switch_setup_run(s, r, ps5s, pins); }).detach();
    return true;
}

void Engine::switch_setup_run(std::shared_ptr<SwitchS> s, store::Remote r, std::vector<SetupPs5> ps5s, std::map<std::string, std::string> pins) {
    auto finish = [&](const char* state) {
        std::lock_guard<std::mutex> l(s->mu);
        s->setup.set("state", state);
        s->setup.set("finished", now_unix());
    };
    // 1 et 2. Akira installée ou mise à jour (comme « Déployer », suivie dans les envois) ; ftpd mis à jour s'il est déjà là.
    auto send = [&](const char* app, std::string& err, std::string& code) {
        Json job = Json::object();
        job.set("id", random_id(6)); job.set("app", app); job.set("name", sw_app(app)->name); job.set("switch", r.id); job.set("switch_name", r.name);
        job.set("state", "queued"); job.set("at", now_unix());
        { std::lock_guard<std::mutex> l(s->mu); Json all = Json::array(); all.push(job); for (const auto& j : s->jobs.items()) if (all.size() < 30) all.push(j); s->jobs = all; }
        const std::string state = switch_run(s, job, err, code);
        switch_update(s, job["id"].as_string(), [&](Json& x) { x.set("state", state); x.set("error", err); x.set("code", code); x.set("finished", now_unix()); });
        return state;
    };
    std::string err, code;
    switch_step(s, 0, "running", "");
    const std::string ak = send("akira", err, code);
    if (ak == "failed") { switch_step(s, 0, "failed", err); { std::lock_guard<std::mutex> l(s->mu); s->setup.set("code", code); } finish("failed"); return; }
    switch_step(s, 0, ak == "uptodate" ? "uptodate" : "done", "");
    switch_step(s, 1, "running", "");
    {
        auto st = sw_open(r, err, code);
        Where w;
        if (st) w = sw_where(*st, *sw_app("ftpd"));
        st.reset();
        if (!w.present) switch_step(s, 1, "skipped", "");
        else { err.clear(); const std::string f = send("ftpd", err, code); switch_step(s, 1, f == "failed" ? "failed" : f == "uptodate" ? "uptodate" : "done", err); }
    }
    // 3. Le fichier d'Akira : lu (en mémoire), ou à créer.
    switch_step(s, 2, "running", "");
    const std::string path = "/switch/akira/akira.toml";
    auto st = sw_open(r, err, code);
    if (!st) { switch_step(s, 2, "failed", err); finish("failed"); return; }
    std::string original;
    fs::Entry e;
    const bool had = st->stat(path, e);
    if (had && !st->read_small(path, original, 1u << 20)) { switch_step(s, 2, "failed", "akira.toml illisible"); finish("failed"); return; }
    Toml tm;
    if (!toml_read(had ? original : std::string("version = 10\nactive_profile_id = 1\n"), tm)) { wipe(original); switch_step(s, 2, "failed", "akira.toml illisible"); finish("failed"); return; }
    switch_step(s, 2, had ? "done" : "created", "");
    st.reset();
    // 4. Chaque PS5 : son compte (celui qu'Akira connaît déjà, sinon le joueur au premier plan, sinon le premier activé),
    //    le code PIN (Elf-Arsenal, ou donné), puis l'association.
    std::vector<Grant> grants;
    bool need_pin = false;
    for (std::size_t i = 0; i < ps5s.size(); ++i) {
        const std::size_t si = 3 + i;
        SetupPs5 p = ps5s[i];
        switch_step(s, si, "running", "");
        if (!p.instance.empty()) {
            Json out;
            std::string e2;
            if (!link() || !link()->call(p.instance, "GET", "/api/v2/accounts", Json(), out, e2, 8)) { switch_step(s, si, "failed", e2.empty() ? "autre PS5 injoignable" : e2); continue; }
            for (const auto& a : out.items()) p.accounts.push_back({a["account_id"].as_string(), a["name"].as_string()});
        }
        std::string acc, user;
        for (int pass = 0; pass < 2 && acc.empty(); ++pass)
            for (const auto& [id, name] : p.accounts) {
                std::uint8_t x[8];
                if (!rp::account_bytes(id, x) || !acc.empty()) continue;
                bool known = false;
                for (const auto& b : tm.blocks) known = known || (b.table == "profiles" && same_account(tget(b, "account_id"), std::string(reinterpret_cast<char*>(x), 8)));
                if (pass == 1 || known) { acc.assign(reinterpret_cast<char*>(x), 8); user = name; }
            }
        if (acc.empty()) { switch_step(s, si, "failed", "aucun compte activé sur cette PS5"); continue; }
        std::uint32_t pin = 0;
        auto it = pins.find(p.instance);
        if (it != pins.end()) pin = static_cast<std::uint32_t>(std::strtoul(it->second.c_str(), nullptr, 10));
        else {
            const int a = arsenal_pin(p.arsenal_ip, pin);
            if (a == 0) { need_pin = true; switch_step(s, si, "no_pin", ""); wipe(acc); continue; }
            if (a < 0) { switch_step(s, si, "failed", "arsenal"); wipe(acc); continue; }
        }
        std::string ip = p.ip;
        int port = rp::kPort;
#if !defined(PBCK_PS5)
        std::string t;  // Mac (essais) : la fausse PS5 sur 127.0.0.1
        if (fs::read(fs::host("/data/pbc-test-rp-port"), t, 16)) port = std::atoi(t.c_str());
        ip = "127.0.0.1";
#endif
        std::uint8_t idv[8];
        std::memcpy(idv, acc.data(), 8);
        const rp::Result res = rp::regist(ip, port, pin, idv);
        std::memset(idv, 0, sizeof idv);
        pin = 0;
        if (!res.ok) { switch_step(s, si, "failed", res.why); wipe(acc); continue; }
        std::string rk, k;
        if (!unhex(res.host.regist_key, rk) || rk.size() > 16 || !unhex(res.host.rp_key, k) || k.size() != 16) { wipe(rk); wipe(k); wipe(acc); switch_step(s, si, "failed", "bad_response"); continue; }
        rk.resize(16, '\0');
        Grant g;
        g.instance = p.instance; g.ip = p.ip; g.mac = norm_mac(res.host.mac); g.console = p.name; g.user = user; g.account = acc; g.type = res.host.key_type;
        g.rk64 = rp::b64(reinterpret_cast<const std::uint8_t*>(rk.data()), 16);
        g.k64 = rp::b64(reinterpret_cast<const std::uint8_t*>(k.data()), 16);
        wipe(rk); wipe(k); wipe(acc);
        grants.push_back(g);
        switch_step(s, si, "paired", user);
    }
    const std::size_t wi = 3 + ps5s.size();
    auto drop = [&] { for (auto& g : grants) wipe(g); for (auto& l : tm.lines) wipe(l); wipe(original); };
    if (grants.empty()) { drop(); switch_step(s, wi, "skipped", ""); switch_step(s, wi + 1, "skipped", ""); finish(need_pin ? "needs_pin" : "failed"); return; }
    // 5. Le fichier : relu juste avant (il ne doit pas avoir changé), les associations mises, puis écrit avec sa copie avant.
    switch_step(s, wi, "running", "");
    st = sw_open(r, err, code);
    std::string now_text;
    const bool still = st && (had ? st->read_small(path, now_text, 1u << 20) && now_text == original : !st->stat(path, e));
    wipe(now_text);
    if (!still) { drop(); switch_step(s, wi, "failed", st ? "changed" : "switch"); switch_step(s, wi + 1, "skipped", ""); finish("failed"); return; }
    std::string why;
    for (const auto& g : grants) if (!akira_grant(tm, g, why)) break;
    std::string next = toml_text(tm);
    if (why.empty() && !akira_write(*st, had, original, next, why)) {}
    wipe(next);
    if (!why.empty()) { drop(); switch_step(s, wi, "failed", why); switch_step(s, wi + 1, "skipped", ""); finish("failed"); return; }
    switch_step(s, wi, "done", "");
    log("switch : akira.toml : %d association(s) mise(s) en place", static_cast<int>(grants.size()));
    // 6. Vérification : le fichier relu porte bien chaque association.
    switch_step(s, wi + 1, "running", "");
    std::string back;
    Toml chk;
    bool good = st->read_small(path, back, 1u << 20) && toml_read(back, chk);
    for (const auto& g : grants) good = good && akira_has(chk, g);
    wipe(back);
    for (auto& l : chk.lines) wipe(l);
    drop();
    switch_step(s, wi + 1, good ? "done" : "failed", good ? "" : "verify");
    bool all = good;
    { std::lock_guard<std::mutex> l(s->mu); for (const auto& x : s->setup["steps"].items()) all = all && (x["step"].as_string() != "ps5" || x["state"].as_string() == "paired"); }
    finish(!good ? "failed" : all ? "ready" : need_pin ? "needs_pin" : "partial");
}

}  // namespace pbc
