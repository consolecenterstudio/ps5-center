#include "backup/full.hpp"

#include <sys/stat.h>

#include <dirent.h>

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <set>

#include "accounts/accounts.hpp"
#include "core/fs.hpp"
#include "core/ours.hpp"
#include "images/images.hpp"

namespace pbc::full {

namespace {

struct Cat {
    const char* id;
    const char* label;
    std::vector<const char*> dirs;  // dossiers copiés tels quels (chemins console)
};

// Réglages de démarrage connus (dans /data) : copiés à part, et retirés des homebrews. Noms relevés sur les consoles
// (ps5_autoloader, elf-arsenal, pldmgr, nanodns, krakenmount) et les anciens noms ; dossiers ou fichiers.
const std::vector<const char*> boot_dirs = {"/data/etaHEN", "/data/shadowmount", "/data/ShadowMountPlus", "/data/kstuff",
                                           "/data/.kstuff_noautomount", "/data/ps5_autoloader", "/data/ps5_autoload",
                                           "/data/Arsenal", "/data/elf-arsenal", "/data/pldmgr", "/data/nanodns",
                                           "/data/krakenmount", "/data/payloads", "/data/homebrew-autoload"};
// Chaîne de démarrage posée sur une clé USB (lue par l'autoloader au démarrage).
const std::vector<const char*> usb_boot_names = {"ps5_autoloader", "ps5_autoload", "homebrew-autoload"};

bool ends_with(const std::string& s, const char* e) {
    const std::size_t n = std::char_traits<char>::length(e);
    return s.size() >= n && s.compare(s.size() - n, n, e) == 0;
}

const std::vector<Cat>& table() {
    static const std::vector<Cat> t = {
        // + /user/home/<uid> sans les sauvegardes. Trophées et np_uds (≈ 120 Mo) : copiés ; remis plus tard, guidés (A2).
        {"accounts", "Comptes", {"/system_data/priv/home", "/user/trophy2", "/user/trophy", "/user/np_uds"}},
        {"saves", "Sauvegardes de jeux", {"/system_data/savedata_prospero", "/system_data/savedata"}},  // bases PS5 et PS4 + /user/home/<uid>/savedata*
        {"games", "Jeux (inscriptions)", {"/user/appmeta"}},  // + petits fichiers de /user/app/<TID>
        {"images", "Images des jeux", {}},                    // images restées sur l'interne
        {"homebrew", "Applications homebrew et leurs données", {"/data"}},
        {"settings", "Démarrage et réglages", {}},            // boot_dirs
        {"captures", "Captures et vidéos", {"/user/av_contents"}},
        {"system", "Système (expert)", {"/system_data/settings", "/system_data/priv/mms", "/user/license", "/system_data/priv/license"}},
    };
    return t;
}

constexpr std::uint64_t small_file = 16ull << 20;  // inscription d'un jeu : param, icônes, liens (pas l'image)

// Taille d'une arborescence, sans suivre les liens. `skip` : chemins console exclus. `left` : les identifiants
// rencontrés (jamais copiés), pour le plan et le bilan.
void walk(const std::string& console, const std::vector<std::string>& skip, std::uint64_t& bytes, std::uint64_t& files,
          std::vector<std::string>* left = nullptr, int depth = 0) {
    for (const auto& s : skip) if (console == s) return;
    const std::string h = fs::host(console);
    struct ::stat st {};
    if (::lstat(h.c_str(), &st) != 0 || S_ISLNK(st.st_mode)) return;
    if (S_ISREG(st.st_mode)) {
        if (skip_file(console)) { if (left && secret_file(console)) left->push_back(console); return; }
        bytes += static_cast<std::uint64_t>(st.st_size);
        ++files;
        return;
    }
    if (!S_ISDIR(st.st_mode) || depth > 24) return;
    DIR* d = ::opendir(h.c_str());
    if (!d) return;
    while (dirent* e = ::readdir(d)) {
        const std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        walk(fs::join(console, n), skip, bytes, files, left, depth + 1);
    }
    ::closedir(d);
}

bool exists_dir(const std::string& console) {
    struct ::stat st {};
    return ::lstat(fs::host(console).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

// Fichiers d'inscription des jeux : /user/app/<TID>/* de moins de 16 Mo (pas app.pkg ni l'image).
std::vector<Source> game_files(std::uint64_t& bytes, std::uint64_t& files) {
    std::vector<Source> out;
    std::vector<fs::Entry> titles;
    if (!fs::list(fs::host("/user/app"), titles)) return out;
    for (const auto& t : titles) {
        if (!t.dir) continue;
        const std::string dir = fs::join("/user/app", t.name);
        std::vector<fs::Entry> inner;
        if (!fs::list(fs::host(dir), inner)) continue;
        for (const auto& f : inner) {
            if (f.dir || f.size > small_file || skip_file(fs::join(dir, f.name))) continue;  // pas les liens de montage
            struct ::stat st {};
            if (::lstat(fs::host(fs::join(dir, f.name)).c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
            out.push_back({fs::join(dir, f.name), "games/user/app/" + t.name + "/" + f.name, false});  // rangés dans « Jeux » (avant 3.2.8 : « user/… », hors catégorie)
            bytes += f.size;
            ++files;
        }
    }
    return out;
}

// Dossiers de sauvegarde de chaque compte (/user/home/<uid>/savedata*).
// PS5 (savedata_prospero, _meta) et PS4 (savedata, savedata_meta : icônes et .sfo, comme pour PS5).
bool is_save_dir(const std::string& n) { return n == "savedata_prospero" || n == "savedata_prospero_meta" || n == "savedata" || n == "savedata_meta"; }

// Ce que l'app elle-même écrit dans /data (état, mises à jour, copies de travail, backups) : jamais
// recopié dans « homebrews ».
bool own_data(const std::string& n) {
    return n.rfind("pbck", 0) == 0 || n.rfind("pbc-", 0) == 0 || n.rfind("PBC", 0) == 0 || n == "save_files" || n == "mount_sd" || n == "mount_owner";
}

// Contenu de /user/home/<uid> : `saves` vrai = seulement les sauvegardes, faux = tout le reste.
std::vector<Source> home_parts(bool saves, const std::string& cat, std::uint64_t& bytes, std::uint64_t& files) {
    std::vector<Source> out;
    std::vector<fs::Entry> users;
    if (!fs::list(fs::host("/user/home"), users)) return out;
    for (const auto& u : users) {
        if (!u.dir) continue;
        const std::string dir = fs::join("/user/home", u.name);
        std::vector<fs::Entry> inner;
        if (!fs::list(fs::host(dir), inner)) continue;
        for (const auto& e : inner) {
            if (is_save_dir(e.name) != saves) continue;
            const std::string p = fs::join(dir, e.name);
            struct ::stat st {};
            if (::lstat(fs::host(p).c_str(), &st) != 0 || S_ISLNK(st.st_mode)) continue;
            out.push_back({p, cat + "/user/home/" + u.name + "/" + e.name, S_ISDIR(st.st_mode)});
            walk(p, {}, bytes, files);
        }
    }
    return out;
}

// Les profils de la console : numéro (/user/home/<id>) et nom (username.dat).
Json users_json() {
    Json a = Json::array();
    std::vector<fs::Entry> users;
    if (!fs::list(fs::host("/user/home"), users)) return a;
    for (const auto& u : users) {
        if (!u.dir) continue;
        std::string name;
        if (fs::read(fs::host(fs::join(fs::join("/user/home", u.name), "username.dat")), name, 256)) name = std::string(name.c_str());
        Json j = Json::object();
        j.set("uid", u.name);
        j.set("name", name.empty() ? u.name : name);
        a.push(std::move(j));
    }
    return a;
}

std::vector<std::string> data_skips() {
    std::vector<std::string> v;
    std::vector<fs::Entry> top;
    if (fs::list(fs::host("/data"), top)) for (const auto& e : top) if (own_data(e.name)) v.push_back(fs::join("/data", e.name));
    return v;
}

bool exists_entry(const std::string& console) {
    struct ::stat st {};
    return ::lstat(fs::host(console).c_str(), &st) == 0 && (S_ISDIR(st.st_mode) || S_ISREG(st.st_mode));
}

std::vector<std::string> boot_list() {
    std::vector<std::string> v;
    for (const char* d : boot_dirs) if (exists_entry(d)) v.emplace_back(d);
    for (int n = 0; n < 8; ++n)
        for (const char* b : usb_boot_names) {
            const std::string p = "/mnt/usb" + std::to_string(n) + "/" + b;
            if (exists_dir(p)) v.push_back(p);
        }
    return v;
}

Json left_json(const std::vector<std::string>& left) {
    Json a = Json::array();
    for (std::size_t i = 0; i < left.size() && i < 100; ++i) a.push(left[i]);
    return a;
}

// Un numéro de jeu (PPSA12345, CUSA12345) dans un nom de fichier, sinon vide.
std::string tid_in(const std::string& n) {
    for (std::size_t i = 0; i + 9 <= n.size(); ++i) {
        if (n.compare(i, 4, "PPSA") != 0 && n.compare(i, 4, "CUSA") != 0) continue;
        bool digits = true;
        for (std::size_t k = i + 4; k < i + 9; ++k) if (!std::isdigit(static_cast<unsigned char>(n[k]))) digits = false;
        if (digits) return n.substr(i, 9);
    }
    return {};
}

// Où est un jeu connu : l'image montée (meta « image »), sinon sa source hors de /user ; vide : installé par la console.
// (Le lieu d'un jeu monté est celui de son inscription, l'interne : il ne dit pas où est l'image.)
std::string game_location(const Item& it) {
    for (const auto& c : it.components) {
        if (c.part == Part::save) continue;
        if (c.meta.is_object() && !c.meta["image"].as_string().empty()) return c.meta["image"].as_string();
        for (const auto& s : c.sources) if (s.source.rfind("/user/", 0) != 0) return s.source;
    }
    return {};
}

bool is_game(const Item& it) { return it.kind == Kind::game_ps5 || it.kind == Kind::game_ps4; }

struct DataGame {
    std::string path, tid, where;  // where : dossier de l'autre copie (autre disque)
    bool dir = false, elsewhere = false;
    std::uint64_t bytes = 0, files = 0;
};

// Les jeux rangés dans le dossier de jeux de l'interne (/data/homebrew) : images (.exfat, .ffpfsc, .ffpkg, .ffpfs),
// paquets .pkg et dossiers de jeux du commerce (param « standard ») ; les applis homebrew du même dossier n'en sont
// pas. `elsewhere` : le même jeu est aussi sur un autre disque (référencé, jamais recopié). `sizes` : parcourt les dossiers.
std::vector<DataGame> data_games(const std::vector<Item>& items, bool sizes) {
    std::vector<DataGame> out;
    const std::string root = "/data/homebrew";
    std::vector<fs::Entry> es;
    if (!fs::list(fs::host(root), es)) return out;
    auto ends = [](const std::string& n, const char* x) {
        const std::size_t k = std::char_traits<char>::length(x);
        if (n.size() <= k) return false;
        for (std::size_t i = 0; i < k; ++i)
            if (std::tolower(static_cast<unsigned char>(n[n.size() - k + i])) != x[i]) return false;
        return true;
    };
    for (const auto& e : es) {
        DataGame g;
        g.path = fs::join(root, e.name);
        g.dir = e.dir;
        if (e.dir) {
            std::string text;
            Json j;
            if (!fs::read(fs::host(fs::join(g.path, "sce_sys/param.json")), text, 256 * 1024) || !Json::parse(text, j) ||
                j["applicationDrmType"].as_string() != "standard") continue;  // une appli homebrew : catégorie « Homebrews »
            g.tid = j["titleId"].as_string();
        } else if (!ends(e.name, ".exfat") && !ends(e.name, ".ffpfsc") && !ends(e.name, ".ffpkg") && !ends(e.name, ".ffpfs") && !ends(e.name, ".pkg")) continue;
        if (g.tid.empty()) g.tid = tid_in(e.name);
        if (g.tid.empty()) g.tid = e.name;
        if (!e.dir) {  // B20 (29/11) : un fichier au numéro d'une appli connue (BlackBox, Orbit Store…) n'est pas un jeu
            bool app = false, game = false;
            for (const auto& it : items) if (it.title_id == g.tid) { app = app || it.kind == Kind::app; game = game || is_game(it); }
            if (app && !game) continue;
        }
        if (sizes) {
            if (e.dir) walk(g.path, {}, g.bytes, g.files);
            else { g.bytes = e.size; g.files = 1; }
        }
        for (const auto& it : items) {
            if (!is_game(it) || it.title_id != g.tid) continue;
            const std::string loc = game_location(it);
            if (!loc.empty() && loc.rfind("/data/", 0) != 0) { g.elsewhere = true; g.where = std::string(fs::dirname(loc)); }
        }
        out.push_back(std::move(g));
    }
    return out;
}


// B20 (29/11, propriétaire) : cocher les jeux = TOUS les jeux, où qu'ils soient : images de l'interne, images des clés USB
// et du stockage étendu, jeux installés par la console (/user/app/<numéro>). Un jeu une seule fois (l'interne d'abord).
// À la restauration, ceux d'une clé et ceux installés par la console sont remis à la main (restore_rule), jamais d'office.
struct GameTotals { std::uint64_t internal = 0, usb = 0, installed = 0, pkg = 0; int n_internal = 0, n_usb = 0, n_installed = 0, n_pkg = 0; };
// B20 (29/11, propriétaire : « tu comptes mal ») : la MÊME liste que Transferts (images::discover) — jeux installés par la
// console, images (.ffpfsc, .exfat…), dossiers et paquets .pkg, sur l'interne, les clés USB et le stockage étendu — plus
// les jeux installés par la console qu'elle ne voit pas encore. Jamais une appli (BlackBox, Orbit…), jamais les nôtres.
std::vector<Source> all_game_images(const std::vector<Item>& items, std::uint64_t& bytes, std::uint64_t& files, int& games, GameTotals* t = nullptr,
                                    const std::set<std::string>* skip = nullptr) {  // B21 : chemins décochés (mode sélection)
    std::vector<Source> out;
    std::set<std::string> paths, native_tids;
    GameTotals tot;
    auto is_app_only = [&](const std::string& tid) {
        bool app = false, game = false;
        for (const auto& it : items) if (it.title_id == tid) { app = app || it.kind == Kind::app; game = game || is_game(it); }
        return app && !game;
    };
    auto add = [&](const std::string& path, const std::string& tid, bool dir, std::uint64_t size, char where) {
        if (skip && skip->count(path)) return;
        if (!paths.insert(path).second) return;
        std::uint64_t fb = size, fn = 1;
        if (dir) { fb = 0; fn = 0; walk(path, {}, fb, fn); if (!fn) return; }
        out.push_back({path, "images/" + (tid.empty() ? std::string("autres") : tid) + "/" + std::string(fs::basename(path)), dir});
        bytes += fb; files += fn; ++games;
        if (where == 'n') { tot.installed += fb; ++tot.n_installed; }
        else if (where == 'p') { tot.pkg += fb; ++tot.n_pkg; }
        else if (where == 'u') { tot.usb += fb; ++tot.n_usb; }
        else { tot.internal += fb; ++tot.n_internal; }
    };
    for (const auto& g : images::discover(false)) {
        if (!g.title_id.empty() && (pbc::is_ours(g.title_id) || is_app_only(g.title_id))) continue;
        fs::Entry e;
        if (!fs::stat(fs::host(g.path), e)) continue;
        const bool ext = g.path.rfind("/mnt/usb", 0) == 0 || g.path.rfind("/mnt/ext", 0) == 0;
        const char where = g.kind == images::Kind::native ? 'n' : g.kind == images::Kind::fpkg ? 'p' : ext ? 'u' : 'i';
        if (g.kind == images::Kind::native) native_tids.insert(g.title_id);
        add(g.path, g.title_id, e.dir, e.size, where);
    }
    for (const auto& it : items) {  // installés par la console, pas encore vus par la liste
        if (!is_game(it) || it.title_id.size() != 9 || native_tids.count(it.title_id)) continue;
        const std::string app = "/user/app/" + it.title_id;
        if (!exists_dir(app)) continue;
        bool has_data = false;
        for (const auto& c : it.components) if (c.part != Part::save && c.bytes > (64ull << 20)) has_data = true;  // pas une inscription seule
        if (has_data) add(app, it.title_id, true, 0, 'n');
    }
    if (t) *t = tot;
    return out;
}


std::string strip_slash(const char* p) { return std::string(p + 1); }  // « /data » → « data »

// Données que les applis gardent dans /user/download/<TID> (Jelly5 : son compte dans download0.dat, 336 Mo sur la PS5-01 ;
// Orbit, RetroArch… : relevé du 29/11, une cinquantaine d'applis). Plan « sans oubli » A1, élargi en B18 : TOUTES les applis
// installées, où qu'elles soient (/data/homebrew, clé USB, stockage étendu), jamais un jeu ; sans plafond de taille (la
// taille est montrée dans le plan, et chaque dossier s'écarte à la demande comme ceux de /data). Remises au même endroit.
std::vector<std::string> homebrew_downloads(const std::vector<Item>& items, const std::vector<std::string>& games_in_data) {
    std::set<std::string> apps, games;
    std::vector<std::string> roots = {"/data/homebrew"};  // l'interne, puis les clés USB et le stockage étendu
    for (int n = 0; n < 8; ++n) roots.push_back("/mnt/usb" + std::to_string(n) + "/homebrew");
    for (int n = 0; n < 2; ++n) roots.push_back("/mnt/ext" + std::to_string(n) + "/homebrew");
    for (const auto& r : roots) {
        std::vector<fs::Entry> hb;
        if (fs::list(fs::host(r), hb))
            for (const auto& a : hb)
                if (a.dir && a.name.size() == 9 && std::find(games_in_data.begin(), games_in_data.end(), r + "/" + a.name) == games_in_data.end()) apps.insert(a.name);
    }
    for (const auto& it : items) {
        if (it.title_id.size() != 9) continue;
        if (is_game(it)) games.insert(it.title_id);
        else if (it.kind == Kind::app) apps.insert(it.title_id);
    }
    std::vector<std::string> out;
    std::vector<fs::Entry> dl;
    if (!fs::list(fs::host("/user/download"), dl)) return out;
    for (const auto& e : dl) {
        if (!e.dir || !apps.count(e.name) || games.count(e.name) || own_data(e.name)) continue;
        const std::string d = "/user/download/" + e.name;
        std::vector<fs::Entry> in;  // un dossier non vide suffit : la taille est comptée une seule fois, par l'appelant
        if (fs::list(fs::host(d), in) && !in.empty()) out.push_back(d);
    }
    return out;
}
}  // namespace

const std::vector<std::string>& categories() {
    static const std::vector<std::string> v = [] {
        std::vector<std::string> r;
        for (const auto& c : table()) r.emplace_back(c.id);
        return r;
    }();
    return v;
}

Json plan(const std::vector<Item>& items) {
    Json cats = Json::object();
    const auto boots = boot_list();
    for (const auto& c : table()) {
        std::uint64_t bytes = 0, files = 0;
        std::string detail;
        Json extra = Json::object();
        const std::string id = c.id;
        if (id == "games") {
            game_files(bytes, files);
            for (const char* d : c.dirs) walk(d, {}, bytes, files);
            int n = 0;
            for (const auto& it : items) if (it.kind == Kind::game_ps5 || it.kind == Kind::game_ps4) ++n;
            detail = std::to_string(n) + " jeux · leurs inscriptions (les images restent sur vos disques)";
            extra.set("count", n);
        } else if (id == "images") {
            int games = 0;
            GameTotals tot;
            all_game_images(items, bytes, files, games, &tot);  // B20 : tous les jeux, le vrai total
            detail = std::to_string(games) + " jeu(x), tous : l'interne, les clés USB et ceux installés par la console";
            extra.set("count", games);
            extra.set("already", 0);
            Json w = Json::object();
            w.set("internal", static_cast<double>(tot.internal)); w.set("n_internal", tot.n_internal);
            w.set("usb", static_cast<double>(tot.usb)); w.set("n_usb", tot.n_usb);
            w.set("installed", static_cast<double>(tot.installed)); w.set("n_installed", tot.n_installed);
            w.set("pkg", static_cast<double>(tot.pkg)); w.set("n_pkg", tot.n_pkg);
            extra.set("where", std::move(w));
        } else if (id == "settings") {
            std::vector<std::string> left;
            for (const auto& d : boots) walk(d, {}, bytes, files, &left);
            if (!left.empty()) extra.set("secrets", static_cast<std::int64_t>(left.size()));
            detail = boots.empty() ? "aucun réglage de démarrage trouvé" : std::to_string(boots.size()) + " dossier(s) : payloads, shadowmount, kstuff…";
        } else if (id == "accounts" || id == "saves") {
            home_parts(id == "saves", id, bytes, files);
            for (const char* d : c.dirs) walk(d, {}, bytes, files);
        } else if (id == "homebrew") {
            auto skip = data_skips();
            skip.insert(skip.end(), boots.begin(), boots.end());
            for (const auto& g : data_games(items, false)) skip.push_back(g.path);  // « Images des jeux », pas les homebrews
            std::vector<std::string> left;
            std::vector<std::pair<std::uint64_t, std::string>> sizes;  // par dossier de /data : les plus gros, à écarter au besoin
            std::vector<fs::Entry> top;
            if (fs::list(fs::host("/data"), top))
                for (const auto& e : top) {
                    const std::string p = fs::join("/data", e.name);
                    std::uint64_t b = 0, n = 0;
                    walk(p, skip, b, n, &left);
                    bytes += b;
                    files += n;
                    if (e.dir) sizes.push_back({b, e.name});
                }
            {   // + données des applis dans /user/download (A1)
                std::vector<std::string> gp;
                for (const auto& g : data_games(items, false)) gp.push_back(g.path);
                std::int64_t napps = 0;
                for (const auto& d : homebrew_downloads(items, gp)) { walk(d, {}, bytes, files); ++napps; }
                if (napps) extra.set("downloads", napps);
            }
            std::sort(sizes.begin(), sizes.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            Json big = Json::array();
            for (std::size_t i = 0; i < sizes.size() && i < 3; ++i) {
                if (sizes[i].first < (1ull << 30)) break;  // 1 Gio et plus
                Json x = Json::object();
                x.set("id", sizes[i].second);
                x.set("bytes", static_cast<double>(sizes[i].first));
                big.push(std::move(x));
            }
            if (big.size()) extra.set("big", std::move(big));
            if (!left.empty()) extra.set("secrets", static_cast<std::int64_t>(left.size()));
            int n = 0;
            for (const auto& it : items) if (it.kind == Kind::app) ++n;
            detail = std::to_string(n) + " applis · émulateurs, profils, thèmes, BIOS (/data)";
            extra.set("count", n);
        } else {
            for (const char* d : c.dirs) walk(d, {}, bytes, files);
        }
        Json j = extra;
        j.set("label", c.label);
        j.set("bytes", static_cast<double>(bytes));
        j.set("files", static_cast<double>(files));
        if (!detail.empty()) j.set("detail", detail);
        cats.set(c.id, std::move(j));
    }
    Json out = Json::object();
    out.set("categories", std::move(cats));
    return out;
}

namespace { std::string entry_of(const std::string& cat, const std::string& console); }  // défini plus bas, même espace anonyme
bool make_item(const std::vector<std::string>& wanted, const std::vector<Item>& items, Item& out, std::string& error,
               const std::vector<std::string>& exclude) {
    out = Item{};
    out.key = "system:full-backup";
    out.kind = Kind::app;
    out.title = "Cette PS5 — sauvegarde complète";
    out.platform = "PS5";
    out.place_id = "internal";
    out.image_type = "sauvegarde complète";
    const auto boots = boot_list();
    for (const auto& c : table()) {
        if (std::find(wanted.begin(), wanted.end(), c.id) == wanted.end()) continue;
        Component comp;
        comp.part = Part::config;
        comp.label = c.label;
        comp.meta = Json::object();
        comp.meta.set("category", c.id);
        const std::string id = c.id;
        std::uint64_t bytes = 0, files = 0;
        if (id == "games") {
            comp.sources = game_files(bytes, files);
            Json titles = Json::object();  // {numéro: {title, native}} : native = installé par la console (Store, disque)
            for (const auto& it : items) {
                if ((it.kind != Kind::game_ps5 && it.kind != Kind::game_ps4) || it.title_id.empty()) continue;
                const std::string d = "/user/app/" + it.title_id;
                struct ::stat ls {};
                const bool native = fs::exists(fs::host(d + "/app.pkg")) && ::lstat(fs::host(d + "/mount.lnk").c_str(), &ls) != 0 && ::lstat(fs::host(d + "/mount_img.lnk").c_str(), &ls) != 0;
                Json g = Json::object();
                g.set("title", it.title);
                if (native) g.set("native", true);
                titles.set(it.title_id, std::move(g));
            }
            comp.meta.set("titles", std::move(titles));
            for (const char* d : c.dirs) if (exists_dir(d)) { comp.sources.push_back({d, id + "/" + strip_slash(d), true}); walk(d, {}, bytes, files); }
        } else if (id == "images") {
            int games = 0;
            std::set<std::string> skip;  // B21 : jeux décochés (« images:<chemin> »)
            for (const auto& x : exclude) if (x.rfind("images:", 0) == 0) skip.insert(x.substr(7));
            comp.sources = all_game_images(items, bytes, files, games, nullptr, &skip);  // B20 : tous les jeux
            Json ex = Json::array();
            for (const auto& x : skip) ex.push(x);
            if (ex.size()) comp.meta.set("excluded", std::move(ex));
        } else if (id == "settings") {
            std::vector<std::string> left;
            for (const auto& d : boots) { comp.sources.push_back({d, id + "/" + d.substr(1), exists_dir(d)}); walk(d, {}, bytes, files, &left); }
            if (!left.empty()) comp.meta.set("left_out", left_json(left));
        } else if (id == "homebrew") {
            // /data entier, sauf les réglages de démarrage (catégorie à part) : un dossier par entrée.
            std::vector<std::string> left;
            Json excluded = Json::array();
            std::vector<std::string> games_in_data;  // jeux du dossier de jeux de l'interne : « Images des jeux »
            for (const auto& g : data_games(items, false)) games_in_data.push_back(g.path);
            std::vector<fs::Entry> top;
            if (fs::list(fs::host("/data"), top))
                for (const auto& e : top) {
                    const std::string p = fs::join("/data", e.name);
                    if (std::find(boots.begin(), boots.end(), p) != boots.end() || own_data(e.name)) continue;
                    if (std::find(exclude.begin(), exclude.end(), p) != exclude.end()) { excluded.push(p); continue; }  // écarté à la demande
                    struct ::stat st {};
                    if (::lstat(fs::host(p).c_str(), &st) != 0 || S_ISLNK(st.st_mode)) continue;
                    if (!S_ISDIR(st.st_mode) && skip_file(p)) { if (secret_file(p)) left.push_back(p); continue; }
                    bool has_games = false;
                    for (const auto& g : games_in_data) if (g.rfind(p + "/", 0) == 0) has_games = true;
                    if (has_games && S_ISDIR(st.st_mode)) {  // /data/homebrew : les applis oui, les jeux non
                        std::vector<fs::Entry> kids;
                        if (fs::list(fs::host(p), kids))
                            for (const auto& k : kids) {
                                const std::string kp = fs::join(p, k.name);
                                if (std::find(games_in_data.begin(), games_in_data.end(), kp) != games_in_data.end()) continue;
                                struct ::stat ks {};
                                if (::lstat(fs::host(kp).c_str(), &ks) != 0 || S_ISLNK(ks.st_mode)) continue;
                                if (!S_ISDIR(ks.st_mode) && skip_file(kp)) { if (secret_file(kp)) left.push_back(kp); continue; }
                                comp.sources.push_back({kp, id + "/data/" + e.name + "/" + k.name, S_ISDIR(ks.st_mode)});
                                walk(kp, {}, bytes, files, &left);
                            }
                        continue;
                    }
                    comp.sources.push_back({p, id + "/data/" + e.name, S_ISDIR(st.st_mode)});
                    walk(p, {}, bytes, files, &left);
                }
            for (const auto& d : homebrew_downloads(items, games_in_data)) {  // A1 / B18 : données des applis dans /user/download
                if (std::find(exclude.begin(), exclude.end(), d) != exclude.end()) { excluded.push(d); continue; }  // écarté à la demande
                comp.sources.push_back({d, id + d, true});
                walk(d, {}, bytes, files, &left);
            }
            if (!left.empty()) comp.meta.set("left_out", left_json(left));
            if (excluded.size()) comp.meta.set("excluded", std::move(excluded));
        } else {
            if (id == "accounts" || id == "saves") comp.sources = home_parts(id == "saves", id, bytes, files);
            if (id == "accounts") {  // B21 : profils décochés (« accounts:<numéro> »)
                std::set<std::string> skip;
                for (const auto& x : exclude) if (x.rfind("accounts:", 0) == 0) skip.insert(x.substr(9));
                if (!skip.empty()) {
                    std::vector<Source> kept;
                    std::uint64_t gb = 0, gn = 0;
                    for (const auto& src : comp.sources) {
                        if (skip.count(entry_of("accounts", src.source))) { walk(src.source, {}, gb, gn); continue; }
                        kept.push_back(src);
                    }
                    comp.sources = std::move(kept);
                    bytes -= std::min(bytes, gb);
                    files -= std::min(files, gn);
                    Json ex = Json::array();
                    for (const auto& x : skip) ex.push(x);
                    comp.meta.set("excluded", std::move(ex));
                }
            }
            if (id == "saves") {  // B21 : parties décochées, par profil et par jeu
                std::set<std::string> skip;
                for (const auto& x : exclude) if (x.rfind("saves:", 0) == 0) skip.insert(x.substr(6));
                if (!skip.empty()) {
                    std::vector<Source> kept;
                    Json ex = Json::array();
                    std::uint64_t gone = 0, gone_n = 0;
                    for (const auto& src : comp.sources) {
                        std::vector<fs::Entry> kids;
                        if (!src.dir || !fs::list(fs::host(src.source), kids)) { kept.push_back(src); continue; }
                        bool any = false;
                        for (const auto& k : kids) if (skip.count(entry_of("saves", fs::join(src.source, k.name)))) any = true;
                        if (!any) { kept.push_back(src); continue; }
                        for (const auto& k : kids) {
                            const std::string cp = fs::join(src.source, k.name), eid = entry_of("saves", cp);
                            if (skip.count(eid)) { walk(cp, {}, gone, gone_n); ex.push(eid); continue; }
                            kept.push_back({cp, src.relative + "/" + k.name, k.dir});
                        }
                    }
                    comp.sources = std::move(kept);
                    bytes -= std::min(bytes, gone);
                    files -= std::min(files, gone_n);
                    if (ex.size()) comp.meta.set("excluded", std::move(ex));
                }
            }
            std::set<std::string> cskip;  // B21 : captures d'un jeu décochées (« captures:<numéro> »)
            if (id == "captures") for (const auto& x : exclude) if (x.rfind("captures:", 0) == 0) cskip.insert(x.substr(9));
            for (const char* d : c.dirs) {
                if (!exists_dir(d)) continue;
                if (cskip.empty()) { comp.sources.push_back({d, id + "/" + strip_slash(d), true}); walk(d, {}, bytes, files); continue; }
                // /user/av_contents/<genre>/<appli>/<jeu> : trois niveaux ouverts, le dossier d'un jeu décoché laissé de côté
                std::function<void(const std::string&, int)> take = [&](const std::string& dir, int depth) {
                    std::vector<fs::Entry> kids;
                    if (depth >= 3 || !fs::list(fs::host(dir), kids)) { comp.sources.push_back({dir, id + dir, true}); walk(dir, {}, bytes, files); return; }
                    for (const auto& k : kids) {
                        const std::string kp = fs::join(dir, k.name);
                        if (depth == 2 && cskip.count(k.name)) continue;
                        if (k.dir) take(kp, depth + 1);
                        else { comp.sources.push_back({kp, id + kp, false}); walk(kp, {}, bytes, files); }
                    }
                };
                take(d, 0);
            }
            if (!cskip.empty()) { Json ex = Json::array(); for (const auto& x : cskip) ex.push(x); comp.meta.set("excluded", std::move(ex)); }
        }
        if (comp.sources.empty()) continue;
        if (id == "accounts" || id == "saves") comp.meta.set("users", users_json());  // restauration : associer les profils
        if (id == "accounts") comp.meta.set("registry", accounts::registry_slots());  // « Réactiver l'identifiant » (lecture seule ici)
        comp.bytes = bytes;
        out.components.push_back(std::move(comp));
    }
    if (out.components.empty()) { error = "rien à sauvegarder dans les catégories choisies"; return false; }
    return true;
}

bool secret_file(const std::string& p) {
    std::string n(fs::basename(p));
    for (auto& ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    // Du code ou une image n'est jamais un identifiant, même si son nom en parle (Wine :
    // windows.security.credentials….dll ; une bibliothèque cookie.js) : l'écarter casserait l'appli.
    for (const char* x : {".dll", ".so", ".exe", ".elf", ".prx", ".sprx", ".sys", ".drv", ".js", ".py", ".lua", ".wasm",
                          ".html", ".css", ".png", ".jpg", ".svg", ".webp", ".mo"})
        if (n.size() > std::strlen(x) && n.compare(n.size() - std::strlen(x), std::strlen(x), x) == 0) return false;
    // Une partie n'est jamais un identifiant (password.sav : une vraie partie Switch, dont le jeu s'appelle ainsi).
    for (const char* x : {".sav", ".srm", ".save", ".state", ".sl2", ".mcr", ".mcd", ".eep", ".fla", ".dsv", ".sgm"})
        if (n.size() > std::strlen(x) && n.compare(n.size() - std::strlen(x), std::strlen(x), x) == 0) return false;
    if (n.size() > 5 && std::isdigit(static_cast<unsigned char>(n.back())))  // emplacements numérotés : .sav0, .state1 …
        for (const char* x : {".sav", ".state", ".srm"}) {
            const std::size_t l = std::strlen(x);
            if (n.size() > l + 1 && n.compare(n.size() - 1 - l, l, x) == 0) return false;
        }
    for (const char* w : {"token", "secret", "password", "passwd", "credential", "cookie"})
        if (n.find(w) != std::string::npos) return true;
    return false;
}

namespace {
bool transient_file(const std::string& p) {  // verrous, liens de montage des jeux
    const std::string n(fs::basename(p));
    return ends_with(n, ".lock") || (p.rfind("/user/app/", 0) == 0 && ends_with(n, ".lnk"));
}
}  // namespace

bool skip_file(const std::string& p) { return secret_file(p) || transient_file(p); }

bool is_pbc_settings(const std::string& path) { return ends_with(path, (std::string("/") + pbc_settings_rel).c_str()); }

bool is_pbc_vault(const std::string& path) { return ends_with(path, (std::string("/") + pbc_vault_rel).c_str()); }

int restore_rule(const Json& f) {
    const std::string src = f["source"].as_string();
    if (is_pbc_settings(f["path"].as_string()) || is_pbc_vault(f["path"].as_string()) || transient_file(src)) return 1;
    if (src.rfind("/mnt/", 0) == 0) return 2;
    if (src.rfind("/user/app/", 0) == 0 && category_of(f["path"].as_string()) == "images") return 2;  // B20 : jeu installé par la console, à la main
    return 0;
}

std::string category_of(const std::string& rel) {
    const auto a = rel.find('/');
    if (a == std::string::npos) return {};
    const auto b = rel.find('/', a + 1);
    const std::string c = rel.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
    for (const auto& t : table()) if (c == t.id) return c;
    return {};
}

namespace {
std::vector<std::string> split_path(const std::string& p) {
    std::vector<std::string> v;
    std::string cur;
    for (char c : p) {
        if (c == '/') { if (!cur.empty()) v.push_back(cur); cur.clear(); }
        else cur += c;
    }
    if (!cur.empty()) v.push_back(cur);
    return v;
}

bool looks_tid(const std::string& s) {
    if (s.size() != 9) return false;
    for (int i = 0; i < 4; ++i) if (!std::isupper(static_cast<unsigned char>(s[static_cast<std::size_t>(i)]))) return false;
    for (int i = 4; i < 9; ++i) if (!std::isdigit(static_cast<unsigned char>(s[static_cast<std::size_t>(i)]))) return false;
    return true;
}

// Ligne d'un fichier (chemin console, sans la catégorie) : le jeu, l'appli, le compte ou le dossier qu'il représente.
std::string entry_of(const std::string& cat, const std::string& console) {
    const auto s = split_path(console);
    auto first = [&](std::size_t n) {
        std::string r;
        for (std::size_t i = 0; i < n && i < s.size(); ++i) r += (r.empty() ? "" : "/") + s[i];
        return r;
    };
    if (s.empty()) return console;
    if (cat == "saves" && s.size() >= 6 && s[0] == "user" && s[1] == "home" && s[4] == "user" && ends_with(s[3], "_meta")) return s[2] + "/" + s[5];  // icône, param.sfo : avec leur jeu
    if (cat == "saves" && s.size() >= 5 && s[0] == "user" && s[1] == "home") return s[2] + "/" + s[4];  // compte / jeu
    if ((cat == "saves" || cat == "accounts") && s.size() >= 3 && s[0] == "user" && s[1] == "home") return s[2];
    if (cat == "games" && s.size() >= 3 && s[0] == "user") return s[2];  // user/app/<TID>, user/appmeta/<TID>
    if ((cat == "homebrew" || cat == "settings") && s.size() >= 2 && s[0] == "data") return s[1];
    if (cat == "captures" && s.size() >= 5) return s[4];  // B21 : par jeu (numéro), toutes sortes confondues
    if (cat == "captures" && s.size() >= 3) return s[2];
    if (cat == "images") return s.size() >= 3 ? s[2] : first(1);
    return first(3);
}

// Nom lisible : le titre du jeu pour un numéro (« PPSA01474 » → « Ratchet… »), sinon le nom du dossier.
std::string entry_label(const std::string& id, const std::vector<Item>& items) {
    std::string tid = id, user;
    if (const auto p = id.find('/'); p != std::string::npos) { user = id.substr(0, p); tid = id.substr(p + 1); }
    if (!user.empty()) {  // le nom du profil (username.dat), sinon son numéro
        std::string name;
        if (fs::read(fs::host("/user/home/" + user + "/username.dat"), name, 256) && !std::string(name.c_str()).empty()) user = name.c_str();
    }
    if (looks_tid(tid))
        for (const auto& it : items)
            if (it.title_id == tid) return user.empty() ? it.title : it.title + " · " + user;
    return id;
}
}  // namespace

int compare_here(const Json& f, const std::string& here) {
    struct ::stat st {};
    if (::stat(fs::host(here.empty() ? f["source"].as_string() : here).c_str(), &st) != 0) return 1;
    const bool has_time = f.has("mtime");
    if (static_cast<std::int64_t>(st.st_size) == f["size"].as_int() && (!has_time || static_cast<std::int64_t>(st.st_mtime) == f["mtime"].as_int())) return 0;
    if (has_time && static_cast<std::int64_t>(st.st_mtime) > f["mtime"].as_int()) return 2;
    return 1;
}

bool save_extra(const std::string& p) {
    const std::string n(fs::basename(p));
    return n.rfind("sdimg_sce_bu_", 0) == 0 || n.rfind("sce_bu_", 0) == 0;
}

bool looks_title_id(const std::string& s) { return looks_tid(s); }

std::vector<std::pair<std::string, std::string>> saves_to_import(const Json& m, const std::function<std::string(const std::string&)>& dst_of, bool force) {
    std::set<std::pair<std::string, std::string>> all, need;
    for (const auto& f : m["files"].items()) {
        if (category_of(f["path"].as_string()) != "saves") continue;
        const std::string src = f["source"].as_string();
        const auto s = split_path(src);  // user/home/<uid>/savedata[_prospero]/<TID>/… ou …_meta/user/<TID>/…
        if (s.size() < 6 || s[0] != "user" || s[1] != "home" || (s[3] != "savedata_prospero" && s[3] != "savedata_prospero_meta" && s[3] != "savedata" && s[3] != "savedata_meta")) continue;
        const bool meta = ends_with(s[3], "_meta");
        if (meta && (s.size() < 7 || s[4] != "user")) continue;
        const std::pair<std::string, std::string> k{s[2], meta ? s[5] : s[4]};
        if (!looks_tid(k.second)) continue;
        if (!meta) all.insert(k);
        if (save_extra(src) || need.count(k)) continue;
        const std::string dst = dst_of(s[2]);
        if (dst.empty()) continue;
        const int c = compare_here(f, "/user/home/" + dst + src.substr(11 + s[2].size()));
        if (c == 1 || (c == 2 && force)) need.insert(k);
    }
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& k : need) if (all.count(k)) out.push_back(k);  // une image dans l'archive : sinon rien à importer
    return out;
}

Json details(const std::string& cat, const std::vector<Item>& items) {
    struct Acc { std::uint64_t bytes = 0, files = 0; std::string state, place; };
    std::map<std::string, Acc> acc;
    if (cat == "images") {  // B20/B21 : tous les jeux, un par chemin (le mode sélection décoche un chemin)
        std::uint64_t b = 0, f = 0;
        int n = 0;
        for (const auto& src : all_game_images(items, b, f, n)) {
            auto& a = acc[src.source];
            std::uint64_t sb = 0, sf = 0;
            walk(src.source, {}, sb, sf);
            a.bytes = sb; a.files = sf;
            a.state = src.source.rfind("/user/app/", 0) == 0 ? "installed" : src.source.rfind("/mnt/", 0) == 0 ? "external" : "copy";
            a.place = std::string(fs::dirname(src.source));
        }
    } else if (cat == "captures") {  // B21 : une ligne par jeu, toutes sortes de captures confondues
        std::vector<fs::Entry> kinds;
        if (fs::list(fs::host("/user/av_contents"), kinds))
            for (const auto& k : kinds) {
                std::vector<fs::Entry> apps;
                if (!k.dir || !fs::list(fs::host(fs::join("/user/av_contents", k.name)), apps)) continue;
                for (const auto& a : apps) {
                    std::vector<fs::Entry> games;
                    const std::string ad = fs::join(fs::join("/user/av_contents", k.name), a.name);
                    if (!a.dir || !fs::list(fs::host(ad), games)) continue;
                    for (const auto& g : games) { auto& x = acc[g.name]; walk(fs::join(ad, g.name), {}, x.bytes, x.files); }
                }
            }
    } else {
        Item item;
        std::string err;
        if (make_item({cat}, items, item, err))
            for (const auto& c : item.components)
                for (const auto& src : c.sources) {
                    std::vector<fs::Entry> kids;
                    const bool open = src.dir && fs::list(fs::host(src.source), kids) && !kids.empty();
                    if (!open) {
                        auto& a = acc[entry_of(cat, src.source)];
                        walk(src.source, {}, a.bytes, a.files);
                        continue;
                    }
                    for (const auto& k : kids) {  // un niveau plus bas : un jeu, une appli, un compte
                        const std::string p = fs::join(src.source, k.name);
                        std::string id = entry_of(cat, p);
                        if (cat == "saves" && split_path(p).size() == 4) {  // /user/home/<uid>/savedata_prospero : ses jeux
                            std::vector<fs::Entry> games;
                            if (k.dir && fs::list(fs::host(p), games)) {
                                for (const auto& g : games) { auto& a = acc[entry_of(cat, fs::join(p, g.name))]; walk(fs::join(p, g.name), {}, a.bytes, a.files); }
                                continue;
                            }
                        }
                        auto& a = acc[id];
                        walk(p, {}, a.bytes, a.files);
                    }
                }
    }
    Json list = Json::array();
    for (const auto& [id, a] : acc) {
        Json j = Json::object();
        j.set("id", id);
        j.set("label", entry_label(id, items));
        j.set("bytes", static_cast<double>(a.bytes));
        j.set("files", static_cast<double>(a.files));
        if (!a.state.empty()) j.set("state", a.state);
        if (!a.place.empty()) j.set("place", a.place);
        list.push(std::move(j));
    }
    Json out = Json::object();
    out.set("category", cat);
    out.set("entries", std::move(list));
    return out;
}

Json restore_details(const Json& m, const std::string& cat, bool same_console, const std::vector<Item>& items) {
    const Json check = cat == "saves" ? saves_to_check(m) : Json::array();
    struct Acc { std::int64_t files = 0, same = 0, restore = 0, newer = 0, bytes = 0, by_hand = 0; };
    std::map<std::string, Acc> acc;
    const bool can = restorable(cat, same_console);
    for (const auto& f : m["files"].items()) {
        if (category_of(f["path"].as_string()) != cat) continue;
        const int rule = restore_rule(f);
        if (rule == 1) continue;
        const std::string src = f["source"].as_string();
        auto& a = acc[entry_of(cat, src)];  // la ligne existe (une partie à voir peut n'avoir que sa copie de secours)
        if (cat == "saves" && save_extra(src)) continue;  // la copie de secours de la PS5 : refaite par elle, pas comptée
        ++a.files;
        if (rule == 2) { ++a.by_hand; continue; }
        if (!can) continue;
        const int c = compare_here(f);
        if (c == 0) { ++a.same; continue; }
        if (c == 2) { ++a.newer; continue; }
        ++a.restore;
        a.bytes += f["size"].as_int();
    }
    Json list = Json::array();
    for (const auto& [id, a] : acc) {
        Json j = Json::object();
        j.set("id", id);
        j.set("label", entry_label(id, items));
        j.set("files", a.files);
        if (can) {
            j.set("same", a.same);
            j.set("restore", a.restore);
            j.set("newer_here", a.newer);
            j.set("bytes", a.bytes);
            j.set("state", a.restore ? "restore" : a.newer ? "newer_here" : a.by_hand ? "by_hand" : "same");
        } else j.set("state", "manual");
        if (a.by_hand) j.set("by_hand", a.by_hand);
        for (const auto& x : check.items())
            if (cat == "saves" && x["uid"].as_string() + "/" + x["title_id"].as_string() == id) { j.set("to_check", x["why"]); j.set("state", "to_check"); }
        list.push(std::move(j));
    }
    Json out = Json::object();
    out.set("category", cat);
    out.set("entries", std::move(list));
    return out;
}

std::vector<std::pair<std::string, std::string>> save_games(const Json& m) {
    std::set<std::pair<std::string, std::string>> seen;
    for (const auto& f : m["files"].items()) {
        if (category_of(f["path"].as_string()) != "saves") continue;
        const auto s = split_path(f["source"].as_string());  // user/home/<uid>/savedata_prospero|savedata/<TID>/… (PS5 ou PS4)
        if (s.size() >= 6 && s[0] == "user" && s[1] == "home" && (s[3] == "savedata_prospero" || s[3] == "savedata") && looks_tid(s[4])) seen.insert({s[2], s[4]});
    }
    return {seen.begin(), seen.end()};
}

Json saves_to_check(const Json& m) {
    struct S { bool image = false, empty = false, unverified = false; };
    std::map<std::pair<std::string, std::string>, S> acc;
    for (const auto& f : m["files"].items()) {
        if (category_of(f["path"].as_string()) != "saves") continue;
        const auto s = split_path(f["source"].as_string());  // user/home/<uid>/savedata_prospero|savedata/<TID>/<fichier> (PS5 ou PS4)
        if (s.size() < 6 || s[0] != "user" || s[1] != "home" || (s[3] != "savedata_prospero" && s[3] != "savedata") || !looks_tid(s[4])) continue;
        auto& a = acc[{s[2], s[4]}];
        const std::string& n = s.back();
        if (n.rfind("sdimg_", 0) != 0 || n.rfind("sdimg_sce_bu_", 0) == 0) continue;  // image principale seulement
        a.image = true;
        if (f["size"].as_int() <= 0) a.empty = true;
        if (f["sha256"].as_string().size() != 64) a.unverified = true;
    }
    Json out = Json::array();
    for (const auto& [k, a] : acc) {
        if (a.image && !a.empty && !a.unverified) continue;
        Json j = Json::object();
        j.set("uid", k.first);
        j.set("title_id", k.second);
        j.set("why", !a.image ? "no_image" : a.empty ? "empty" : "unverified");
        out.push(std::move(j));
    }
    return out;
}

int license_rule(const Json& f, bool same_console) {
    const std::string src = f["source"].as_string();
    if (src.rfind("/user/license/", 0) != 0 || src.find("..") != std::string::npos) return 0;
    const std::string base(fs::basename(src));
    if (src.find('/', 14) != std::string::npos || !(ends_with(base, ".rif") || ends_with(base, ".idx"))) return 0;
    if (fs::exists(fs::host(src))) return 1;
    if (!same_console && base.rfind("fake", 0) != 0) return 3;
    return 2;
}

bool restorable(const std::string& cat, bool same_console) {
    if (cat == "accounts" || cat == "system") return false;  // comptes, registre, licences : guidés plus tard
    if (cat == "games") return same_console;  // inscriptions des jeux : propres à la console
    if (cat == "saves") return true;           // par l'import vérifié (saves::restore_save), sur le profil associé
    return !cat.empty();
}

Json report(const Json& m, const std::vector<Item>& items) {
    struct Acc { std::int64_t files = 0, bytes = 0, verified = 0; };
    std::map<std::string, Acc> acc;
    std::set<std::string> chosen, saved_images;
    Json left = Json::array();  // identifiants jamais copiés : à ressaisir après une restauration
    for (const auto& c : m["components"].items()) {
        const std::string id = c["meta"]["category"].as_string();
        if (!id.empty()) chosen.insert(id);
        for (const auto& p : c["meta"]["left_out"].items()) left.push(p);
    }
    for (const auto& f : m["files"].items()) {
        const std::string rel = f["path"].as_string(), cat = category_of(rel);
        if (cat.empty()) continue;
        chosen.insert(cat);
        auto& a = acc[cat];
        ++a.files;
        a.bytes += f["size"].as_int();
        if (f["sha256"].as_string().size() == 64) ++a.verified;
        if (cat == "images") {  // config/images/<numéro>/…
            const std::string rest = rel.substr(rel.find("/images/") + 8);
            saved_images.insert(rest.substr(0, rest.find('/')));
        }
    }
    Json cats = Json::object(), skipped = Json::array();  // catégories pas dans cette archive : jamais « Tout revient »
    bool all_ok = true;
    for (const auto& t : table()) {
        Json j = Json::object();
        j.set("label", t.label);
        if (!chosen.count(t.id)) { j.set("state", "skipped"); cats.set(t.id, std::move(j)); skipped.push(t.id); continue; }
        const Acc a = acc[t.id];
        const bool ok = a.files == a.verified;
        all_ok = all_ok && ok;
        j.set("state", ok ? "verified" : "incomplete");
        j.set("files", a.files);
        j.set("bytes", a.bytes);
        j.set("verified", a.verified);
        cats.set(t.id, std::move(j));
    }
    // Jeux dont l'image n'existe que sur l'interne (aucun autre disque n'a ce numéro), et pas dans l'archive.
    Json lost = Json::array();
    for (const auto& dg : data_games(items, false)) {
        if (dg.elsewhere || saved_images.count(dg.tid)) continue;
        Json g = Json::object();  // « Copier ces jeux… » : la clé de l'élément pour le sauvegarder
        g.set("title", std::string(fs::basename(dg.path)));
        for (const auto& it : items)
            if (is_game(it) && it.title_id == dg.tid) { g.set("title", it.title); g.set("key", it.key); break; }
        g.set("path", dg.path);
        lost.push(std::move(g));
    }
    Json manual = Json::array();
    manual.push("boot");                                  // la chaîne de démarrage (le jailbreak) se refait toujours à la main
    if (!chosen.count("accounts")) manual.push("accounts");
    if (!chosen.count("settings")) manual.push("settings");
    Json out = Json::object();
    out.set("categories", std::move(cats));
    out.set("skipped", std::move(skipped));
    out.set("verified", all_ok);
    out.set("created", m["created"]);
    out.set("created_unix", m["created_unix"]);
    out.set("bytes", m["bytes"]);
    out.set("console", m["console"]);
    out.set("lost_games", std::move(lost));
    out.set("left_out", std::move(left));
    out.set("saves_to_check", saves_to_check(m));
    Json excl = Json::array();  // dossiers écartés à la demande
    for (const auto& c : m["components"].items()) for (const auto& p : c["meta"]["excluded"].items()) excl.push(p);
    out.set("excluded", std::move(excl));
    out.set("changed", m["changed"].is_array() ? m["changed"] : Json::array());  // bougeaient pendant la copie : pas dans l'archive
    out.set("unreadable", m["unreadable"].is_array() ? m["unreadable"] : Json::array());  // illisibles (droits) : pas dans l'archive
    out.set("manual", std::move(manual));
    bool vault = false;  // le coffre joint : connexions et réglages chiffrés
    for (const auto& f : m["files"].items()) vault = vault || is_pbc_vault(f["path"].as_string());
    out.set("vault", vault);
    return out;
}

Json restore_plan(const Json& m, bool same_console) {
    struct Acc { std::int64_t files = 0, same = 0, restore = 0, newer = 0, bytes = 0, by_hand = 0; };
    std::map<std::string, Acc> acc;
    int lic[4] = {0, 0, 0, 0};  // Système › licences : selon license_rule
    for (const auto& f : m["files"].items()) {
        const std::string cat = category_of(f["path"].as_string());
        if (cat.empty()) continue;
        const int rule = restore_rule(f);
        if (rule == 1 && is_pbc_settings(f["path"].as_string())) { auto& a = acc[cat]; ++a.files; ++a.restore; continue; }  // appliqués par le moteur
        if (rule == 1) continue;
        if (cat == "saves" && save_extra(f["source"].as_string())) continue;  // copie de secours de la PS5 : refaite par elle
        auto& a = acc[cat];
        ++a.files;
        if (rule == 2) { ++a.by_hand; continue; }  // chaîne de démarrage sur clé USB : à la main
        if (cat == "system") ++lic[license_rule(f, same_console)];
        if (!restorable(cat, same_console)) continue;
        const int c = compare_here(f);
        if (c == 0) { ++a.same; continue; }
        if (c == 2) { ++a.newer; continue; }  // plus récent ici : gardé
        ++a.restore;
        a.bytes += f["size"].as_int();
    }
    // Ordre sûr : réglages, puis comptes et parties, applis, jeux, captures ; système à part.
    static const char* order[] = {"settings", "accounts", "saves", "homebrew", "games", "images", "captures", "system"};
    Json steps = Json::array();
    for (const char* id : order) {
        const auto it = acc.find(id);
        if (it == acc.end()) continue;
        Json j = Json::object();
        j.set("id", id);
        for (const auto& t : table()) if (std::string(t.id) == id) j.set("label", t.label);
        j.set("files", it->second.files);
        if (!restorable(id, same_console)) {
            j.set("state", "manual");
        } else {
            j.set("same", it->second.same);
            j.set("restore", it->second.restore);
            j.set("newer_here", it->second.newer);
            j.set("bytes", it->second.bytes);
            j.set("state", it->second.restore ? "restore" : "same");
        }
        if (it->second.by_hand) j.set("by_hand", it->second.by_hand);
        if (std::string(id) == "saves") j.set("to_check", static_cast<std::int64_t>(saves_to_check(m).size()));
        if (std::string(id) == "system") {
            j.set("licenses_here", lic[1]);
            j.set("licenses_add", lic[2]);
            j.set("licenses_skipped", lic[3]);
        }
        steps.push(std::move(j));
    }
    std::map<std::string, std::string> users;  // numéro → nom
    for (const auto& c : m["components"].items())
        for (const auto& u : c["meta"]["users"].items()) users[u["uid"].as_string()] = u["name"].as_string();
    for (const auto& [uid, tid] : save_games(m)) { (void)tid; if (!users.count(uid)) users[uid] = uid; }
    Json profiles = Json::array();
    for (const auto& [uid, name] : users) {
        Json j = Json::object();
        j.set("uid", uid);
        j.set("name", name);
        int games = 0;
        for (const auto& [u2, tid] : save_games(m)) { (void)tid; if (u2 == uid) ++games; }
        j.set("games", games);
        profiles.push(std::move(j));
    }
    Json out = Json::object();
    out.set("profiles", std::move(profiles));
    out.set("steps", std::move(steps));
    out.set("same_console", same_console);
    out.set("created", m["created"]);
    out.set("created_unix", m["created_unix"]);
    out.set("console", m["console"]);
    return out;
}

}  // namespace pbc::full
