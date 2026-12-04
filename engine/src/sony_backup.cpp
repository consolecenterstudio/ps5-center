// Reprise guidée, lot 0 : la sauvegarde système de Sony sur une clé USB (Paramètres › Système › Logiciel système ›
// Sauvegarde et restauration). LECTURE SEULE : on ne crée, ne modifie, ne copie ni ne restaure jamais une archive Sony ;
// on les trouve (/mnt/usbN/PS5/EXPORT/BACKUP/<AAAAMMJJHHMM>_NN/), on mesure leur taille, et on garde trois mots
// distincts : « détectée » (présente sur la clé), « nouvelle » (absente du relevé « avant »), « confirmée terminée »
// (l'utilisateur a vu « Sauvegarde terminée » à l'écran de Sony). L'archive est chiffrée : on ne prouve jamais qu'elle
// se restaurera. Calcul à la demande, disque lu dans un fil borné (6 s), rien sur un tic.
#include "engine.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <memory>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "places/places.hpp"

namespace pbc {

namespace {
Gate sony_gate{"sony-backup"};
constexpr const char* kSonyDir = "/PS5/EXPORT/BACKUP";

struct Found {
    std::string place, label, mount, dir;
    std::uint64_t bytes = 0;
    std::uint64_t files = 0;
};

// « 202611272340_01 » → « 2026-11-27 23:40 » ; vide si le nom n'a pas cette forme.
std::string name_date(const std::string& n) {
    if (n.size() < 12 || n.substr(0, 12).find_first_not_of("0123456789") != std::string::npos) return {};
    return n.substr(0, 4) + "-" + n.substr(4, 2) + "-" + n.substr(6, 2) + " " + n.substr(8, 2) + ":" + n.substr(10, 2);
}

// Taille d'un dossier d'archive (deux niveaux au plus : l'archive Sony est plate).
void measure(const std::string& host_dir, int depth, std::uint64_t& bytes, std::uint64_t& files) {
    std::vector<fs::Entry> es;
    if (!fs::list(host_dir, es)) return;
    for (const auto& e : es) {
        if (e.dir) { if (depth < 2) measure(fs::join(host_dir, e.name), depth + 1, bytes, files); continue; }
        bytes += e.size;
        ++files;
    }
}

std::string key_of(const std::string& place, const std::string& dir) { return place + "|" + dir; }
}  // namespace

std::string Engine::sony_state_path() const { return fs::host(fs::join(dir_, "sony-backup.json")); }

void Engine::sony_state_load_locked() {
    if (sony_loaded_) return;
    sony_loaded_ = true;
    std::string t;
    Json j;
    sony_state_ = fs::read(sony_state_path(), t, 1u << 20) && Json::parse(t, j) && j.is_object() ? j : Json::object();
}

// Les clés USB et ce qu'elles contiennent sous PS5/EXPORT/BACKUP.
Json Engine::sony_backups() {
    struct Disk { std::string id, label, mount; };
    std::vector<Disk> disks;
    {
        MuGuard l(mu_, __FILE__, __LINE__);
        for (const auto& p : places_) if (p.type == Place::Type::usb && !p.mount.empty()) disks.push_back({p.id, p.label, p.mount});
    }
    struct Box { std::vector<Found> found; std::vector<std::pair<std::uint64_t, std::uint64_t>> space; };
    auto box = std::make_shared<Box>();
    const bool ok = run_bounded(sony_gate, 6000, [box, disks] {
        for (const auto& d : disks) {
            fs::Space sp;
            const bool has = fs::space(fs::host(d.mount), sp);
            box->space.emplace_back(has ? sp.free : 0, has ? sp.total : 0);
            const std::string root = fs::host(d.mount + kSonyDir);
            std::vector<fs::Entry> es;
            if (!fs::list(root, es)) continue;
            for (const auto& e : es) {
                if (!e.dir || e.name.empty() || e.name[0] == '.') continue;
                Found f{d.id, d.label, d.mount, e.name};
                measure(fs::join(root, e.name), 0, f.bytes, f.files);
                box->found.push_back(std::move(f));
            }
        }
    });
    Json out = Json::object();
    Json jd = Json::array();
    for (std::size_t i = 0; i < disks.size(); ++i) {
        Json d = Json::object();
        d.set("place", disks[i].id);
        d.set("label", disks[i].label);
        if (ok && i < box->space.size()) { d.set("free", box->space[i].first); d.set("total", box->space[i].second); }
        jd.push(std::move(d));
    }
    out.set("disks", std::move(jd));
    if (!ok) { out.set("error", "la clé USB n'a pas répondu"); out.set("backups", Json::array()); return out; }

    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    std::lock_guard<std::mutex> l(sony_mu_);
    sony_state_load_locked();
    const Json& before = sony_state_["before"];
    const bool has_before = before.is_object();
    auto in_before = [&](const std::string& k) {
        for (const auto& x : before["list"].items()) if (x.as_string() == k) return true;
        return false;
    };
    std::sort(box->found.begin(), box->found.end(), [](const Found& a, const Found& b) { return a.dir > b.dir; });  // la plus récente d'abord
    Json jb = Json::array();
    for (const auto& f : box->found) {
        const std::string k = key_of(f.place, f.dir);
        // Stable : même taille qu'à la lecture précédente, faite il y a au moins 5 s (une écriture en cours la fait grandir).
        auto& seen = sony_seen_[k];
        const bool stable = seen.second > 0 && now - seen.second >= 5 && seen.first == f.bytes && f.bytes > 0;
        if (seen.first != f.bytes || seen.second == 0) seen = {f.bytes, now};
        Json b = Json::object();
        b.set("place", f.place);
        b.set("label", f.label);
        b.set("dir", f.dir);
        b.set("path", f.mount + kSonyDir + "/" + f.dir);
        b.set("date", name_date(f.dir));
        b.set("bytes", f.bytes);
        b.set("files", f.files);
        b.set("stable", stable);
        b.set("new", has_before && !in_before(k));
        for (const auto& c : sony_state_["confirmed"].items())
            if (c["key"].as_string() == k) { b.set("confirmed_at", c["at"].as_int()); b.set("confirmed_bytes", c["bytes"].as_int()); }
        // Copies vers un NAS ou un nuage (lot 2) : état lu dans la tâche de copie (copie vérifiée fichier par fichier).
        Json copies = Json::array();
        for (const auto& c : sony_state_["copies"].items()) {
            if (c["key"].as_string() != k) continue;
            Json x = Json::object();
            x.set("dst", c["dst"].as_string());
            x.set("label", c["label"].as_string());
            x.set("at", c["at"].as_int());
            tasks::Task t;
            x.set("state", queue_->get(c["task"].as_string(), t) ? std::string(tasks::to_string(t.state)) : std::string("unknown"));
            copies.push(std::move(x));
        }
        b.set("copies", std::move(copies));
        jb.push(std::move(b));
    }
    out.set("backups", std::move(jb));
    {
        Json all = Json::array();
        for (const auto& c : sony_state_["copies"].items()) {
            if (c["dst_dir"].as_string().empty()) continue;  // copie d'avant la 3.2.43 : son dossier n'est pas noté
            tasks::Task t;
            const std::string st = queue_->get(c["task"].as_string(), t) ? std::string(tasks::to_string(t.state)) : std::string("unknown");
            if (st != "done") continue;  // seulement une copie vérifiée et finie
            Json x = Json::object();
            x.set("dst", c["dst"]); x.set("label", c["label"]); x.set("dir", c["dir"]); x.set("date", name_date(c["dir"].as_string()));
            x.set("bytes", c["bytes"]); x.set("at", c["at"]);
            all.push(std::move(x));
        }
        out.set("copies", std::move(all));
    }
    if (has_before) out.set("before_at", before["at"].as_int());
    return out;
}

// « Avant » : relevé des archives déjà là, pour reconnaître la nouvelle au retour (la date du fichier ne suffit pas).
Json Engine::sony_backup_before(std::string& error) {
    const Json now_list = sony_backups();
    if (now_list.has("error")) { error = now_list["error"].as_string(); return Json(); }
    Json list = Json::array();
    for (const auto& b : now_list["backups"].items()) list.push(key_of(b["place"].as_string(), b["dir"].as_string()));
    Json before = Json::object();
    before.set("at", static_cast<std::int64_t>(std::time(nullptr)));
    before.set("list", std::move(list));
    std::lock_guard<std::mutex> l(sony_mu_);
    sony_state_load_locked();
    sony_state_.set("before", std::move(before));
    if (!fs::write_atomic(sony_state_path(), sony_state_.dump())) { error = "relevé impossible à enregistrer"; return Json(); }
    return now_list;
}

// « Je confirme : terminée » : seulement une archive présente et stable ; garde la taille confirmée (une copie identique
// ailleurs se vérifiera contre elle).
Json Engine::sony_backup_confirm(const Json& body, std::string& error) {
    const std::string place = body["place"].as_string(), dir = body["dir"].as_string();
    if (place.empty() || dir.empty() || dir.find('/') != std::string::npos || dir.find("..") != std::string::npos) { error = "archive inconnue"; return Json(); }
    const Json all = sony_backups();
    const Json* hit = nullptr;
    for (const auto& b : all["backups"].items()) if (b["place"].as_string() == place && b["dir"].as_string() == dir) hit = &b;
    if (!hit) { error = "archive introuvable sur la clé"; return Json(); }
    if (!(*hit)["stable"].as_bool()) { error = "la taille de l'archive bouge encore : attendez la fin de la sauvegarde"; return Json(); }
    Json c = Json::object();
    c.set("key", key_of(place, dir));
    c.set("at", static_cast<std::int64_t>(std::time(nullptr)));
    c.set("bytes", (*hit)["bytes"].as_int());
    std::lock_guard<std::mutex> l(sony_mu_);
    sony_state_load_locked();
    Json list = Json::array();
    for (const auto& x : sony_state_["confirmed"].items()) if (x["key"].as_string() != key_of(place, dir)) list.push(x);
    list.push(std::move(c));
    while (list.items().size() > 50) { Json t = Json::array(); for (std::size_t i = 1; i < list.items().size(); ++i) t.push(list.items()[i]); list = std::move(t); }
    sony_state_.set("confirmed", std::move(list));
    if (!fs::write_atomic(sony_state_path(), sony_state_.dump())) { error = "confirmation impossible à enregistrer"; return Json(); }
    Json r = Json::object();
    r.set("ok", true);
    return r;
}

// Lot 2 : copier une archive confirmée vers un NAS ou un nuage, en copie vérifiée (tâche « Fichiers », relue fichier par
// fichier). Rangée sous « PBC Backup/Sauvegarde Sony/<console>/<AAAAMMJJHHMM_NN> » ; rien n'est retiré de la clé.
// Jamais restaurée par nous : le jour venu, on la remet sur une clé exFAT et c'est la console qui la restaure.
Json Engine::sony_backup_copy(const Json& body, std::string& error) {
    const std::string place = body["place"].as_string(), dir = body["dir"].as_string();
    std::string dst = body["dst"].as_string();
    if (dst.rfind("peer:", 0) == 0) dst = "peerfiles:" + dst.substr(5);  // l'autre PS5 : par « Fichiers »
    if (dst == place) { error = "choisissez un autre endroit que la clé de la sauvegarde"; return Json(); }
    std::string name = console_name();
    for (char& ch : name) if (ch == '/' || ch == '\\' || ch == ':') ch = '-';
    std::string dst_dir, label;
    if (dst.rfind("remote:", 0) == 0) {
        store::Remote r;
        if (!remotes_->find(dst, r) || r.type == "switch" || r.type == "share" || r.read_only()) { error = "destination inconnue"; return Json(); }
        dst_dir = r.folder() + "/Sauvegarde Sony/" + name;
        label = r.name;
    } else if (dst.rfind("peerfiles:", 0) == 0) {  // chemin relatif au disque de l'autre PS5
        bool found = false;
        const Json fp = files_places();
        for (const auto& f : fp.items())
            if (f["id"].as_string() == dst) { found = true; label = f["label"].as_string(); }
        if (!found) { error = "destination inconnue"; return Json(); }
        dst_dir = "/PBC Backup/Sauvegarde Sony/" + name;
    } else {  // un disque de cette console : son dossier PBC Backup
        Place pl;
        std::string folder;
        if (!resolve_place(dst, pl, error)) return Json();
        if (!places::backup_folder(pl, settings().custom_folder, folder)) { error = "dossier PBC Backup impossible à créer"; return Json(); }
        dst_dir = folder + "/Sauvegarde Sony/" + name;
        label = pl.label;
    }
    const Json all = sony_backups();
    const Json* hit = nullptr;
    for (const auto& b : all["backups"].items()) if (b["place"].as_string() == place && b["dir"].as_string() == dir) hit = &b;
    if (!hit) { error = "archive introuvable sur la clé"; return Json(); }
    if ((*hit)["confirmed_at"].as_int() <= 0) { error = "confirmez d'abord que la sauvegarde de la console est terminée"; return Json(); }
    Json req = Json::object();
    req.set("src_place", place);
    req.set("src_dir", (*hit)["path"].as_string().substr(0, (*hit)["path"].as_string().size() - dir.size() - 1));
    Json names = Json::array();
    names.push(dir);
    req.set("names", std::move(names));
    req.set("dst_place", dst);
    req.set("dst_dir", dst_dir);
    req.set("move", false);
    const std::string task = files_copy(req, error);
    if (task.empty()) return Json();
    Json c = Json::object();
    c.set("key", key_of(place, dir));
    c.set("dst", dst);
    c.set("label", label);
    c.set("task", task);
    c.set("dst_dir", dst_dir);  // pour la remettre sur une clé plus tard
    c.set("dir", dir);
    c.set("bytes", (*hit)["bytes"].as_int());
    c.set("at", static_cast<std::int64_t>(std::time(nullptr)));
    {
        std::lock_guard<std::mutex> l(sony_mu_);
        sony_state_load_locked();
        Json list = Json::array();
        for (const auto& x : sony_state_["copies"].items())
            if (!(x["key"].as_string() == key_of(place, dir) && x["dst"].as_string() == dst)) list.push(x);  // une copie suivie par archive et destination
        list.push(std::move(c));
        sony_state_.set("copies", std::move(list));
        (void)fs::write_atomic(sony_state_path(), sony_state_.dump());
    }
    Json out = Json::object();
    out.set("task", task);
    return out;
}

// B17 : une copie (interne, NAS, nuage, autre PS5) remise sur une clé USB, là où la console la cherche. Copie vérifiée ;
// jamais par-dessus un dossier déjà sur la clé ; la place est vérifiée avant.
Json Engine::sony_backup_put_back(const Json& body, std::string& error) {
    const std::string dst = body["dst"].as_string(), dir = body["dir"].as_string(), usb = body["usb"].as_string();
    if (dir.empty() || dir.find('/') != std::string::npos || dir.find("..") != std::string::npos) { error = "archive inconnue"; return Json(); }
    std::string src_dir;
    std::int64_t bytes = 0;
    {
        std::lock_guard<std::mutex> l(sony_mu_);
        sony_state_load_locked();
        for (const auto& c : sony_state_["copies"].items())
            if (c["dst"].as_string() == dst && c["dir"].as_string() == dir) { src_dir = c["dst_dir"].as_string(); bytes = c["bytes"].as_int(); }
    }
    if (src_dir.empty()) { error = "copie inconnue"; return Json(); }
    Place pl;
    if (!resolve_place(usb, pl, error)) return Json();
    if (pl.type != Place::Type::usb) { error = "choisissez une clé USB"; return Json(); }
    const std::string root = pl.mount + kSonyDir;
    if (fs::exists(fs::host(root + "/" + dir))) { error = "cette sauvegarde est déjà sur la clé"; return Json(); }
    fs::Space sp;
    if (fs::space(fs::host(pl.mount), sp) && sp.free < static_cast<std::uint64_t>(bytes) + (64u << 20)) { error = "pas assez de place sur la clé"; return Json(); }
    if (!fs::mkdirs(fs::host(root))) { error = "dossier impossible sur la clé"; return Json(); }
    Json req = Json::object(), names = Json::array();
    names.push(dir);
    req.set("src_place", dst);
    req.set("src_dir", src_dir);
    req.set("names", std::move(names));
    req.set("dst_place", usb);
    req.set("dst_dir", root);
    req.set("move", false);
    const std::string task = files_copy(req, error);
    if (task.empty()) return Json();
    Json out = Json::object();
    out.set("task", task);
    return out;
}

}  // namespace pbc
