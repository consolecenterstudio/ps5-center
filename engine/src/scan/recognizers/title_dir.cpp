#include "scan/recognizers/title_dir.hpp"

#include "core/fs.hpp"
#include "core/util.hpp"

#include <algorithm>

namespace pbc::scan {

bool read_param(const std::string& path, std::string& title_id, std::string& title, int& category) {
    std::string text;
    Json j;
    if (!fs::read(fs::host(path), text, 256 * 1024) || !Json::parse(text, j)) return false;
    title_id = j["titleId"].as_string();
    category = static_cast<int>(j["applicationCategoryType"].as_int(0));
    const Json& loc = j["localizedParameters"];
    const std::string& def = loc["defaultLanguage"].as_string();
    for (const char* lang : {"fr-FR", "fr-CA", "en-US", def.c_str()}) {
        const std::string& t = loc[lang]["titleName"].as_string();
        if (!t.empty()) { title = t; break; }
    }
    if (title.empty()) title = title_id;
    return !title_id.empty();
}

bool is_retail(const std::string& path) {
    std::string text;
    Json j;
    if (!fs::read(fs::host(path), text, 256 * 1024) || !Json::parse(text, j)) return false;
    if (j["applicationDrmType"].as_string() == "standard") return true;
    // Jeu gratuit ou démo du commerce (signature « free », vu sur la PS5-02 : Beast of Reincarnation, UB1599, concept
    // 10014719) : vrai numéro de concept Sony (8 chiffres) et éditeur réel ; les homebrews ont l'éditeur UP9000 et leur
    // propre numéro comme concept (99000, 50011…).
    const Json& c = j["conceptId"];
    std::int64_t concept_no = c.is_number() ? c.as_int() : 0;
    if (c.is_string()) { const std::string v = c.as_string(); if (!v.empty() && v.size() <= 12 && v.find_first_not_of("0123456789") == std::string::npos) concept_no = std::stoll(v); }
    return concept_no >= 10000000 && j["contentId"].as_string().rfind("UP9000", 0) != 0;
}

namespace {
std::uint64_t tree_bytes(const std::string& host_dir, int depth = 0) {
    if (depth > 12) return 0;
    std::vector<fs::Entry> entries;
    if (!fs::list(host_dir, entries)) return 0;
    std::uint64_t total = 0;
    for (const auto& e : entries) total += e.dir ? tree_bytes(fs::join(host_dir, e.name), depth + 1) : e.size;
    return total;
}
}  // namespace

// Valeur texte d'un param.sfo (jeu PS4) : clé TITLE, APP_VER…, sinon vide.
std::string sfo_string(const std::string& path, const std::string& key) {
    const std::string k0 = key + std::string(1, '\0');
    std::string d;
    if (!fs::read(fs::host(path), d, 64 * 1024) || d.size() < 20 || d.compare(0, 4, std::string("\0PSF", 4)) != 0) return "";
    auto u32 = [&](std::size_t o) { return o + 4 <= d.size() ? static_cast<std::uint32_t>(static_cast<unsigned char>(d[o])) | static_cast<std::uint32_t>(static_cast<unsigned char>(d[o + 1])) << 8 |
                                                               static_cast<std::uint32_t>(static_cast<unsigned char>(d[o + 2])) << 16 | static_cast<std::uint32_t>(static_cast<unsigned char>(d[o + 3])) << 24 : 0u; };
    const std::uint32_t keys = u32(8), data = u32(12), n = u32(16);
    for (std::uint32_t i = 0; i < n && i < 256; ++i) {
        const std::size_t e = 20 + static_cast<std::size_t>(i) * 16;
        if (e + 16 > d.size()) break;
        const std::size_t ko = keys + (static_cast<unsigned char>(d[e]) | static_cast<unsigned char>(d[e + 1]) << 8);
        if (ko >= d.size() || d.compare(ko, k0.size(), k0) != 0) continue;
        const std::size_t vo = data + u32(e + 12), len = u32(e + 4);
        if (vo >= d.size()) return "";
        std::string t = d.substr(vo, std::min<std::size_t>(len, d.size() - vo));
        t = t.substr(0, t.find('\0'));
        return t;
    }
    return "";
}
std::string sfo_title(const std::string& path) { return sfo_string(path, "TITLE"); }

// Version d'un jeu installé : contentVersion (param.json, PS5, « 01.000.000 ») ou APP_VER (param.sfo, PS4, « 01.00 »).
std::string installed_version(const std::string& id) {
    const std::string meta = installed_meta(id);
    if (meta.empty()) return "";
    if (id.rfind("CUSA", 0) == 0) return sfo_string(meta + "/param.sfo", "APP_VER");
    std::string text;
    Json j;
    if (!fs::read(fs::host(meta + "/param.json"), text, 256 * 1024) || !Json::parse(text, j)) return "";
    return j["contentVersion"].as_string();
}

std::string installed_meta(const std::string& id) {
    for (const char* b : {"", "/mnt/ext0", "/mnt/ext1"}) {
        const std::string m = std::string(b) + "/user/appmeta/" + id;
        if (fs::is_dir(fs::host(m))) return m;
    }
    return "/user/appmeta/" + id;
}

std::string installed_pkg(const std::string& id) {
    if (id.size() != 9 || (id.rfind("PPSA", 0) != 0 && id.rfind("CUSA", 0) != 0)) return "";
    for (const char* b : {"", "/mnt/ext0", "/mnt/ext1"}) {
        const std::string d = std::string(b) + "/user/app/" + id;
        fs::Entry e;
        if (fs::stat(fs::host(d + "/app.pkg"), e) && !e.dir && !fs::exists(fs::host(d + "/mount.lnk")) && !fs::exists(fs::host(d + "/mount_img.lnk"))) return d + "/app.pkg";
    }
    return "";
}

namespace {
// Jeu installé par la console depuis un .pkg : /user/app/<ID>/app.pkg (le paquet gardé par le système ; sur un stockage
// étendu : /mnt/ext0 ou /mnt/ext1 devant), sa fiche dans /user/appmeta/<ID> (param.json pour un jeu PS5, param.sfo pour un jeu PS4). Aucun sce_sys : sans cette brique, ces
// jeux n'apparaissaient nulle part dans Transferts. Il ne part qu'en paquet .pkg (Transferts › Copier) : le composant n'a
// pas de source copiable, jamais remis tel quel dans /user/app (une réinstallation passe par la console).
bool native_title(const DirView& dir, std::vector<Item>& out) {
    std::string base;  // « » (interne), « /mnt/ext0 » (stockage étendu USB), « /mnt/ext1 » (M.2)
    for (const char* b : {"", "/mnt/ext0", "/mnt/ext1"}) if (dir.path.rfind(std::string(b) + "/user/app/", 0) == 0) base = b;
    if (dir.path.rfind(base + "/user/app/", 0) != 0 || !dir.has("app.pkg", false) || dir.has("mount.lnk", false) || dir.has("mount_img.lnk", false)) return false;
    const std::string id(fs::basename(dir.path));
    const bool ps4 = id.rfind("CUSA", 0) == 0;
    if (id.size() != 9 || (!ps4 && id.rfind("PPSA", 0) != 0)) return false;
    const std::string meta = installed_meta(id);
    std::string title_id = id, title;
    int category = 0;
    if (!ps4) { std::string t; if (read_param(fs::join(meta, "param.json"), t, title, category) && t != id) return false; }
    else title = sfo_title(fs::join(meta, "param.sfo"));
    if (title.empty()) title = id;
    const std::string pkg = fs::join(dir.path, "app.pkg");
    fs::Entry pe;
    if (!fs::stat(fs::host(pkg), pe) || pe.dir) return false;
    Item it;
    it.key = "title:" + title_id;
    it.kind = ps4 ? Kind::game_ps4 : category != 0 ? Kind::app : Kind::game_ps5;
    it.title = title;
    it.title_id = title_id;
    it.platform = ps4 ? "PS4" : "PS5";
    it.place_id = dir.place ? dir.place->id : "";
    it.image_type = "installé (.pkg)";
    if (fs::exists(fs::host(fs::join(meta, "icon0.png")))) it.cover = fs::join(meta, "icon0.png");
    Component app;
    app.part = Part::app;
    app.label = "Jeu installé (.pkg)";
    app.bytes = pe.size;
    Json m = Json::object();
    m.set("native", true);
    m.set("pkg", pkg);
    app.meta = m;
    it.components.push_back(std::move(app));
    out.push_back(std::move(it));
    return true;
}
}  // namespace

Verdict TitleDirRecognizer::visit(const DirView& dir, std::vector<Item>& out) {
    if (!dir.has("sce_sys", true)) return native_title(dir, out) ? Verdict::claimed : Verdict::descend;
    const std::string param = fs::join(dir.path, "sce_sys/param.json");
    std::string title_id, title;
    int category = 0;
    if (!read_param(param, title_id, title, category)) return Verdict::descend;

    const bool homebrew = dir.path.rfind("/data/homebrew/", 0) == 0;
    Item it;
    it.key = "title:" + title_id;
    // applicationCategoryType : 0 = jeu ; autre (65536…) = application. Les homebrews sont des applications.
    it.kind = homebrew || category != 0 || !is_retail(param) ? Kind::app : Kind::game_ps5;
    it.title = title;
    it.title_id = title_id;
    it.platform = "PS5";
    it.place_id = dir.place ? dir.place->id : "";
    it.image_type = "dossier";
    if (fs::exists(fs::host(fs::join(dir.path, "sce_sys/icon0.png")))) it.cover = fs::join(dir.path, "sce_sys/icon0.png");

    Component app;
    app.part = Part::app;
    app.label = it.kind == Kind::app ? "Application" : "Jeu installé";
    // Jeu monté par shadowmount depuis une image : /user/app/<ID> n'est que son inscription (sce_sys,
    // icône, mount.lnk) ; mount_img.lnk donne l'image (.ffpfsc / .exfat / .ffpkg) — le vrai jeu.
    std::string image;
    {
        std::string lnk;
        if (fs::read(fs::host(fs::join(dir.path, "mount_img.lnk")), lnk, 4096)) {
            image = lnk.substr(0, lnk.find_first_of("\r\n"));
            while (!image.empty() && (image.back() == ' ' || image.back() == '\t')) image.pop_back();
        }
    }
    fs::Entry img;
    if (!image.empty() && image[0] == '/' && fs::stat(fs::host(image), img) && !img.dir) {
        const auto dot = image.rfind('.');
        it.image_type = "image " + (dot == std::string::npos ? std::string("") : image.substr(dot));
        app.label = "Jeu (image " + (dot == std::string::npos ? std::string("") : image.substr(dot)) + ")";
        app.sources.push_back({image, "image/" + std::string(fs::basename(image)), false});
        app.sources.push_back({dir.path, "registration/" + std::string(fs::basename(dir.path)), true});
        app.bytes = img.size + tree_bytes(fs::host(dir.path));
        app.restore_to = std::string(fs::dirname(image));
        Json m = Json::object();
        m.set("image", image);
        m.set("registration", dir.path);
        app.meta = m;
    } else {
        app.sources.push_back({dir.path, std::string(fs::basename(dir.path)), true});
        app.bytes = tree_bytes(fs::host(dir.path));
        app.restore_to = dir.path;
    }
    it.components.push_back(std::move(app));

    auto cfg = config_dirs_.find(title_id);
    if (cfg != config_dirs_.end() && fs::is_dir(fs::host(cfg->second))) {
        Component c;
        c.part = Part::config;
        c.label = "Configuration";
        c.sources.push_back({cfg->second, std::string(fs::basename(cfg->second)), true});
        c.bytes = tree_bytes(fs::host(cfg->second));
        c.restore_to = cfg->second;
        it.components.push_back(std::move(c));
    }
    auto files = config_files_.find(title_id);
    if (files != config_files_.end() && cfg == config_dirs_.end()) {
        Component c;
        c.part = Part::config;
        c.label = "Configuration";
        for (const auto& f : files->second) {
            fs::Entry e;
            if (!fs::stat(fs::host(f), e) || e.dir) continue;
            c.sources.push_back({f, fs::join(std::string(fs::basename(fs::dirname(f))), std::string(fs::basename(f))), false});
            c.bytes += e.size;
            if (c.restore_to.empty()) c.restore_to = std::string(fs::dirname(f));
        }
        if (!c.sources.empty()) it.components.push_back(std::move(c));
    }
    // Backport ShadowMountPlus du jeu (dossier backports/<Title ID>) : une partie du jeu, copiée et envoyée avec lui.
    {
        std::vector<std::string> roots = {"/data/shadowmount/backports", "/data/homebrew/backports"};
        for (int u = 0; u < 8; ++u) roots.push_back("/mnt/usb" + std::to_string(u) + "/homebrew/backports");
        for (const auto& r : roots) {
            const std::string d = fs::join(r, title_id);
            if (!fs::is_dir(fs::host(d))) continue;
            Component c;
            c.part = Part::backport;
            c.label = "Backport (ShadowMountPlus)";
            c.sources.push_back({d, title_id, true});
            c.bytes = tree_bytes(fs::host(d));
            c.restore_to = d;
            it.components.push_back(std::move(c));
            break;
        }
    }
    out.push_back(std::move(it));
    return Verdict::claimed;
}

}  // namespace pbc::scan
