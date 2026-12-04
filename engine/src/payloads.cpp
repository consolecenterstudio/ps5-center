// Payloads rangés par nous (docs/CONCEPTION-boutique-payloads.md, P1, P2, P5) : importer un .elf d'un disque, d'un NAS ou
// d'une autre PS5, garder ses versions, revenir, retirer. Ceux de Payload Manager ne sont jamais modifiés d'ici. Rien ne se
// lance à l'import ; le lancement (tools.cpp) relit le fichier et compare son empreinte.
#include "engine.hpp"

#include <algorithm>
#include <ctime>

#include "core/fs.hpp"
#include "core/util.hpp"
#include "store/store.hpp"

namespace pbc {

namespace {

constexpr std::size_t kMaxElf = 64u << 20;
constexpr std::size_t kVersions = 5;

bool name_ok(const std::string& n) {
    if (n.empty() || n.size() > 48 || n[0] == '.' || n[0] == '-') return false;
    for (char c : n) if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) return false;
    return n.find("..") == std::string::npos;
}
// Un exécutable ELF 64 bits, petit-boutiste, x86-64.
bool elf_ok(const std::string& b) {
    return b.size() > 64 && b.compare(0, 4, "\x7f" "ELF", 4) == 0 && b[4] == 2 && b[5] == 1 && static_cast<unsigned char>(b[18]) == 62 && b[19] == 0;
}
std::string sha_of(const std::string& b) { Sha256 h; h.add(b.data(), b.size()); return h.hex(); }

}  // namespace

std::string Engine::payloads_dir() const { return fs::join(dir_, "payloads"); }

// Nos payloads, pour /tools : {key:"ours/<nom>", name, file, origin, sha256, version, versions:[…]}.
Json Engine::payloads_ours() {
    Json a = Json::array();
    std::vector<fs::Entry> es;
    fs::list(fs::host(payloads_dir()), es);
    std::sort(es.begin(), es.end(), [](const fs::Entry& x, const fs::Entry& y) { return x.name < y.name; });
    for (const auto& e : es) {
        std::string t;
        Json m;
        if (!e.dir || !name_ok(e.name)) continue;
        const std::string d = fs::join(payloads_dir(), e.name);
        if (!fs::read(fs::host(fs::join(d, "meta.json")), t, 1u << 18) || !Json::parse(t, m) || !name_ok(m["file"].as_string())) continue;
        if (!fs::exists(fs::host(fs::join(d, m["file"].as_string())))) continue;
        Json p = Json::object();
        p.set("key", "ours/" + e.name); p.set("name", e.name); p.set("file", m["file"]); p.set("origin", "ours");
        p.set("sha256", m["sha256"]); p.set("version", m["version"]); p.set("imported", m["imported"]); p.set("source", m["source"]);
        p.set("versions", m["versions"].is_array() ? m["versions"] : Json::array());
        p.set("autoload", false);
        a.push(p);
    }
    return a;
}

Json Engine::payload_import(const Json& b, std::string& error) {
    const std::string place = b["place"].as_string(), path = b["path"].as_string();
    const std::string file(fs::basename(path));
    if (place.empty() || path.empty() || path[0] != '/' || !name_ok(file) || file.size() < 5 || file.substr(file.size() - 4) != ".elf") { error = "seul un fichier .elf s'importe"; return Json(); }
    std::string name = b["name"].as_string().empty() ? file.substr(0, file.size() - 4) : b["name"].as_string();
    if (!name_ok(name)) { error = "nom invalide"; return Json(); }
    if (tool_protected(file)) { error = "cet outil ne se lance pas d'ici"; return Json(); }
    Json listing;
    if (!files_list(place, std::string(fs::dirname(path)), listing, error)) return Json();  // mêmes contrôles de chemin que Fichiers
    bool found = false;
    for (const auto& e : listing["entries"].items())
        if (e["name"].as_string() == file && !e["dir"].as_bool()) {
            found = true;
            if (static_cast<std::uint64_t>(e["size"].as_int()) > kMaxElf) { error = "fichier trop gros"; return Json(); }
        }
    if (!found) { error = "fichier introuvable"; return Json(); }
    auto st = open_files_place(place, error);
    if (!st) return Json();
    std::string elf;
    if (!st->read_small(path, elf, kMaxElf) || elf.empty()) { error = "lecture impossible"; return Json(); }
    if (!elf_ok(elf)) { error = "ce fichier n'est pas un payload de PS5 (ELF 64 bits x86-64)"; return Json(); }
    const std::string sha = sha_of(elf), want = b["sha256"].as_string();
    if (!want.empty() && want != sha) { error = "fichier refusé : il ne correspond pas à l'empreinte attendue"; return Json(); }
    std::lock_guard<std::mutex> l(payloads_mu_);
    const std::string d = fs::join(payloads_dir(), name);
    std::string t;
    Json m = Json::object();
    if (fs::read(fs::host(fs::join(d, "meta.json")), t, 1u << 18)) { Json old; if (Json::parse(t, old) && old.is_object()) m = old; }
    Json versions = Json::array();
    if (!m["sha256"].as_string().empty() && m["sha256"].as_string() != sha) {  // celle d'avant est gardée
        const std::string keep = fs::join(d, "versions/" + m["sha256"].as_string());
        fs::mkdirs(fs::host(fs::join(d, "versions")));
        std::string cur;
        if (!fs::read(fs::host(fs::join(d, m["file"].as_string())), cur, kMaxElf) || sha_of(cur) != m["sha256"].as_string() || !fs::write_atomic(fs::host(keep), cur)) { error = "version d'avant impossible à garder : rien n'a changé"; return Json(); }
        Json v = Json::object();
        v.set("sha256", m["sha256"]); v.set("version", m["version"]); v.set("file", m["file"]); v.set("imported", m["imported"]);
        versions.push(v);
    }
    for (const auto& v : m["versions"].items()) {
        if (v["sha256"].as_string() == sha) continue;
        if (versions.size() < kVersions) versions.push(v);
        else fs::remove_tree(fs::host(fs::join(d, "versions/" + v["sha256"].as_string())));
    }
    fs::mkdirs(fs::host(d));
    if (!fs::write_atomic(fs::host(fs::join(d, file)), elf)) { error = "fichier impossible à écrire"; return Json(); }
    if (!m["file"].as_string().empty() && m["file"].as_string() != file) fs::remove_tree(fs::host(fs::join(d, m["file"].as_string())));
    Json n = Json::object();
    n.set("file", file); n.set("sha256", sha); n.set("version", b["version"]); n.set("imported", static_cast<std::int64_t>(std::time(nullptr)));
    n.set("source", place); n.set("versions", versions);
    fs::write_atomic(fs::host(fs::join(d, "meta.json")), n.dump());
    ++revision_;
    log("payload importé : %s (%s)", name.c_str(), sha.substr(0, 12).c_str());
    Json out = Json::object();
    out.set("key", "ours/" + name); out.set("sha256", sha);
    return out;
}

// Revenir à une version gardée : l'actuelle est gardée à son tour.
bool Engine::payload_rollback(const std::string& key, const std::string& sha, std::string& error) {
    const std::string name = key.rfind("ours/", 0) == 0 ? key.substr(5) : std::string();
    if (!name_ok(name)) { error = "seuls nos payloads ont des versions gardées"; return false; }
    std::lock_guard<std::mutex> l(payloads_mu_);
    const std::string d = fs::join(payloads_dir(), name);
    std::string t, cur, old;
    Json m, pick;
    if (!fs::read(fs::host(fs::join(d, "meta.json")), t, 1u << 18) || !Json::parse(t, m)) { error = msgf("outil introuvable : %s", key); return false; }
    Json versions = Json::array();
    for (const auto& v : m["versions"].items()) if (v["sha256"].as_string() == sha) pick = v; else versions.push(v);
    if (!pick.is_object()) { error = "version inconnue"; return false; }
    const std::string keep = fs::join(d, "versions/" + sha);
    if (!fs::read(fs::host(keep), old, kMaxElf) || sha_of(old) != sha) { error = "version gardée abîmée : rien n'a changé"; return false; }
    if (!fs::read(fs::host(fs::join(d, m["file"].as_string())), cur, kMaxElf) || !fs::write_atomic(fs::host(fs::join(d, "versions/" + m["sha256"].as_string())), cur)) { error = "version d'avant impossible à garder : rien n'a changé"; return false; }
    if (!fs::write_atomic(fs::host(fs::join(d, pick["file"].as_string())), old)) { error = "fichier impossible à écrire"; return false; }
    if (pick["file"].as_string() != m["file"].as_string()) fs::remove_tree(fs::host(fs::join(d, m["file"].as_string())));
    Json v = Json::object();
    for (const char* k : {"sha256", "version", "file", "imported"}) v.set(k, m[k]);
    Json all = Json::array();
    all.push(v);
    for (const auto& x : versions.items()) all.push(x);
    for (const char* k : {"sha256", "version", "file", "imported"}) m.set(k, pick[k]);
    m.set("versions", all);
    fs::write_atomic(fs::host(fs::join(d, "meta.json")), m.dump());
    fs::remove_tree(fs::host(keep));
    ++revision_;
    log("payload : %s, version %s remise", name.c_str(), sha.substr(0, 12).c_str());
    return true;
}

bool Engine::payload_remove(const std::string& key, std::string& error) {
    const std::string name = key.rfind("ours/", 0) == 0 ? key.substr(5) : std::string();
    if (!name_ok(name)) { error = "seuls nos payloads se retirent d'ici"; return false; }
    const Json t = tools_json();
    for (const auto& p : t["payloads"].items())
        if (p["key"].as_string() == key && p["pid"].as_int() > 0) { error = "ce payload tourne : arrêtez-le d'abord"; return false; }
    std::lock_guard<std::mutex> l(payloads_mu_);
    const std::string d = fs::join(payloads_dir(), name);
    if (!fs::exists(fs::host(d))) { error = msgf("outil introuvable : %s", key); return false; }
    fs::remove_tree(fs::host(d));
    ++revision_;
    log("payload retiré : %s", name.c_str());
    return true;
}

}  // namespace pbc
