// Onglet Transferts : d'un appareil à l'autre (PS5, disques, Switch, NAS).
// Écran principal : DEPUIS / VERS / QUE FAIRE ? ; puis choix des éléments et options, suivi des
// transferts, et sauvegarde complète de la console (cases à cocher par catégorie).
// Règle : un jeu en cours d'utilisation n'est jamais touché — le moteur refuse et la tâche attend.
#include <algorithm>
#include "core/ours.hpp"
#include <cctype>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <ctime>

#include "ui.hpp"
#include "ui_util.hpp"
#include "vault_flow.cpp"  // le parcours du coffre

namespace app {

using pbc::Json;
using namespace ui_util;

// « cette PS5 · Interne », « PS5 du salon · Interne » : noms d'endroits venus du moteur, en français ; seuls ces deux
// mots sont traduits (jamais le nom donné à une console ou à un disque).
static std::string place_text(const std::string& s) {
    std::string out, part;
    std::size_t a = 0;
    for (;;) {
        const std::size_t b = s.find(" · ", a);
        part = s.substr(a, b == std::string::npos ? std::string::npos : b - a);
        if (part == "Interne" || part == "cette PS5") part = tr(part.c_str());
        out += part;
        if (b == std::string::npos) break;
        out += " · ";
        a = b + 4;  // « · » fait deux octets en UTF-8, plus les deux espaces
    }
    return out;
}

std::string Task::phase_text() const {
    const double f = phase_fraction();
    if (f < 0) return "";
    const int pct = static_cast<int>(f * 100);
    std::string t = phase == "verify" ? trf("Vérification %d %%", pct) : trf("Comparaison avec la copie déjà là %d %%", pct);
    if (phase_eta) t += " · " + std::string(tr("reste")) + " " + duration_text(static_cast<double>(phase_eta));
    return t;
}

namespace {

struct Action { const char* name; const char* text; };
const Action actions[] = {
    {N_("Copier"), N_("L'original reste. Vérifié fichier par fichier (empreinte).")},
    {N_("Déplacer"), N_("Copie vérifiée, puis l'original est supprimé. Libère de la place.")},
    {N_("Compresser"), N_("Jeu PS5 en image .ffpfsc : souvent 30 à 40 % de place en moins.")},
    {N_("Synchroniser"), N_("Sauvegardes : garder la plus récente des deux côtés.")},
};
constexpr int action_count = 4;

// Catégories du choix des éléments (clé du moteur, libellé).
struct Cat { const char* kind; const char* name; };
const Cat cats[] = {{"game_ps5", N_("Jeux PS5")}, {"game_ps4", N_("Jeux PS4")}, {"app", N_("Applications")}, {"rom", "ROM"}, {"pkg", N_("Fichiers d'installation")}};
constexpr int cat_count = 5;
const char* const native_type = N_("installé (.pkg)");  // image_type d'un jeu installé par la console (moteur, scan)

// Sauvegarde complète : catégories dans l'ordre de restauration.
struct FullCat { const char* id; const char* name; const char* text; bool expert; bool on; };
const FullCat full_cats[] = {
    {"accounts", N_("Comptes"), N_("utilisateurs, identifiant de compte, activation hors ligne"), false, true},
    {"saves", N_("Sauvegardes de jeux"), N_("images chiffrées + versions lisibles"), false, true},
    {"games", N_("Jeux"), N_("leurs inscriptions (les images restent sur vos disques)"), false, true},
    {"images", N_("Tous les jeux (images et installés)"), N_("l'interne, les clés USB, l'étendu et ceux installés par la console"), false, false},
    {"homebrew", N_("Applications homebrew et leurs données"), N_("émulateurs, profils, thèmes, BIOS (/data)"), false, true},
    {"settings", N_("Démarrage et réglages"), N_("payloads au démarrage, shadowmount, kstuff"), false, true},
    {"captures", N_("Captures et vidéos"), N_("photos, clips"), false, true},
    {"system", N_("Système (expert)"), N_("registre, bases des applis · restauration guidée seulement"), true, false},
};
constexpr int full_count = 8;

std::uint64_t item_bytes(const Item& it, bool saves) {
    std::uint64_t b = 0;
    for (const auto& c : it.components) if (saves || c.part != "save") b += c.bytes;
    return b;
}

}  // namespace

const char* task_kind(const std::string& t) {
    if (t == "transfer") return tr("Transfert");
    if (t == "link_send") return tr("Envoi vers une autre PS5");
    if (t == "compress") return tr("Compression");
    if (t == "make_pkg") return tr("Création d'un paquet .pkg");
    if (t == "uncompress") return tr("Décompression");
    if (t == "full_backup") return tr("Sauvegarde complète");
    if (t == "make_image") return tr("Création d'image");
    if (t == "extract_image") return tr("Extraction d'image");
    if (t == "validate_image") return tr("Vérification d'image");
    if (t == "read_speed_test") return tr("Test de vitesse");
    if (t == "build_ampr_index") return tr("Index AMPR");
    if (t == "set_read_only") return tr("Lecture seule");
    if (t == "backup") return tr("Sauvegarde");
    if (t == "restore" || t == "restore_save") return tr("Restauration");
    if (t == "import_switch" || t == "export_switch") return tr("Synchro Switch");
    if (t == "files_copy") return tr("Fichiers · copie");
    if (t == "files_move") return tr("Fichiers · déplacement");
    if (t == "files_delete") return tr("Fichiers · suppression");
    if (t == "game_uninstall") return tr("Désinstallation");
    if (t == "install_job") return tr("Installation");
    return tr("Tâche");
}

namespace {

bool active(const std::string& st) { return st == "queued" || st == "running" || st == "paused"; }

}  // namespace

// ---- Données --------------------------------------------------------------------------------

std::vector<Ui::TrDevice> Ui::tr_devices() const {
    std::vector<TrDevice> v;
    std::string disks;
    std::uint64_t free = 0;
    for (const auto& p : snap_->places) {
        if (p.type != "usb" && p.type != "internal") continue;
        disks += (disks.empty() ? "" : " · ") + (p.type == "internal" ? std::string(tr("Interne")) : p.label);
        free += p.free;
    }
    v.push_back({"ps5", tr("Cette PS5"), disks.empty() ? std::string(tr("tous ses disques")) : disks, "ps5", dev_internal, free, false});
    for (const auto& p : snap_->places) {
        if (p.type != "usb" && p.type != "internal") continue;
        v.push_back({p.id, p.type == "internal" ? std::string(tr("Stockage interne")) : p.label,
                     p.type == "internal" ? std::string(tr("PS5 · interne")) : trf("Disque USB · %s", p.mount.c_str()), p.type,
                     p.type == "usb" ? dev_usb : dev_internal, p.free, true});
    }
    // Rangés par famille : NAS, puis nuage (avec le logo de son service), puis Switch.
    auto cloudy = [](const std::string& t) { return cloud_proto(t); };
    for (int fam = 0; fam < 3; ++fam)
        for (const auto& r : remotes_all_.items()) {
            const std::string t = r["type"].as_string();
            if ((fam == 0 && t != "switch" && !cloudy(t)) || (fam == 1 && cloudy(t)) || (fam == 2 && t == "switch")) {
                const std::string host = r["config"]["host"].as_string(), service = t == "share" ? host : r["config"]["service"].as_string();
                std::string sub;
                if (t == "share") sub = std::string(tr("Partage · lecture seule"));  // lien reçu : une source, jamais une destination
                else if (t == "switch") sub = "Switch · " + host;
                else if (cloudy(t)) {
                    const char* svc = t == "gdrive" ? "Google Drive" : t == "dropbox" ? "Dropbox" : t == "onedrive" ? "OneDrive" : t == "mega" ? "MEGA" : service == "b2" ? "Backblaze B2" : service == "aws" ? "Amazon S3" : "S3";
                    sub = trf("Nuage · %s", svc);
                } else sub = trf("NAS · %s", host.c_str());
                v.push_back({r["id"].as_string(), r["name"].as_string(), sub, t,
                             t == "switch" ? dev_switch : cloudy(t) ? cloud_dev(t, service) : dev_nas, 0, false});
            }
        }
    // Autres PS5 jumelées : chacun de leurs disques est une destination (sauvegarde vérifiée, comme vers le NAS).
    for (const auto& p : snap_->places) {
        if (p.type != "peer") continue;
        v.push_back({p.id, p.label, trf("Autre PS5 · %s libres", size_text(p.free).c_str()), "peer", dev_internal, p.free, true});
    }
    // Dernière carte : « + Ajouter un service » (NAS, nuage, Switch, PS5) sans quitter Transferts ; il apparaît ensuite ici.
    v.push_back({"add", tr("+ Ajouter un service"), tr("NAS, nuage, Switch, PS5…"), "add", dev_cloud, 0, false});
    return v;
}

std::vector<Ui::TrGroup> Ui::tr_groups(const std::vector<TrDevice>& devs) const {
    std::vector<TrGroup> g;
    auto add = [&](const std::string& key, const std::string& name, int image, int i) {
        for (auto& x : g) if (x.key == key) { x.members.push_back(i); return; }
        g.push_back({key, name, image, {i}});
    };
    for (int i = 0; i < static_cast<int>(devs.size()); ++i) {
        const TrDevice& d = devs[static_cast<std::size_t>(i)];
        const std::string& k = d.kind;
        if (k == "ps5" || k == "internal" || k == "usb") add("ps5", tr("Cette PS5"), dev_internal, i);
        else if (k == "peer") {  // « example (12.40) · USB 0 » → bulle « example (12.40) »
            const auto dot = d.name.find(" · ");
            const std::string inst = d.id.substr(0, d.id.find(':', 5));
            add(inst, dot == std::string::npos ? d.name : d.name.substr(0, dot), dev_internal, i);
        } else if (k == "share") add("share", tr("Partages reçus"), dev_cloud, i);
        else if (cloud_proto(k)) add("cloud", tr("Nuage"), dev_cloud, i);
        else if (k == "switch") add("switch", "Switch", dev_switch, i);
        else if (k == "add") add("add", d.name, dev_nas, i);
        else add("nas", "NAS", dev_nas, i);
    }
    for (auto& x : g) if (x.members.size() == 1) x.image = devs[static_cast<std::size_t>(x.members[0])].image;  // seule : son image (logo du service)
    // Ordre : Cette PS5, « + Ajouter un service », les autres PS5, les consoles (Switch), les NAS, le nuage.
    auto rank = [](const std::string& k) { return k == "ps5" ? 0 : k == "add" ? 1 : k == "switch" ? 3 : k == "nas" ? 4 : k == "cloud" ? 5 : k == "share" ? 6 : 2; };
    std::stable_sort(g.begin(), g.end(), [&](const TrGroup& a, const TrGroup& b) { return rank(a.key) < rank(b.key); });
    return g;
}

std::vector<const Item*> Ui::tr_items() const {
    const auto devs = tr_devices();
    const TrDevice* from = tr_from_ < static_cast<int>(devs.size()) ? &devs[static_cast<std::size_t>(tr_from_)] : nullptr;
    std::vector<const Item*> v;
    if (!from || (from->kind != "ps5" && from->kind != "usb" && from->kind != "internal")) return v;
    const char* kind = tr_action_ == 2 ? "game_ps5" : cats[tr_cat_].kind;  // Compresser : jeux PS5 seulement
    const bool pkgs = std::string(kind) == "pkg";
    auto take = [&](const Item& it) { if (from->kind == "ps5" || it.place == from->id) v.push_back(&it); };
    for (const auto& it : pkgs ? tr_pkgs_ : snap_->items) if (it.kind == kind) take(it);
    // Paquets .pkg : aussi les jeux installés par la console (même clé que dans Jeux PS5 / PS4 : une seule sélection)
    if (pkgs) for (const auto& it : snap_->items) if (it.image_type == native_type) take(it);
    std::sort(v.begin(), v.end(), [](const Item* a, const Item* b) { return a->title < b->title; });
    return v;
}

void Ui::load_tr_backups(const std::string& place) {
    if (tr_backups_loading_ || (place == tr_backups_place_ && tr_backups_loaded_ && now_ - tr_backups_loaded_ < 60000)) return;
    tr_backups_loading_ = true;
    tr_backups_loaded_ = now_;
    if (place != tr_backups_place_) tr_backups_ = Json::object();
    tr_backups_place_ = place;
    model_.command("GET", "/api/v2/backups?place=" + url_encode(place), "", [this](const std::string& e, const std::string& body) {
        Json j;
        if (!Json::parse(body, j)) j = Json::object();
        if (!e.empty()) j.set("error", e);
        std::lock_guard<std::mutex> l(async_mu_);
        pending_tr_backups_ = std::move(j);
        has_pending_tr_backups_ = true;
    });
}

// Sauvegardes complètes de l'appareil, les plus récentes d'abord.
std::vector<std::size_t> Ui::tr_backup_rows() const {
    std::vector<std::size_t> rows;
    const Json& list = tr_backups_["backups"];
    for (std::size_t i = 0; i < list.size(); ++i) if (list[i]["complete"].as_bool(true)) rows.push_back(i);
    std::sort(rows.begin(), rows.end(), [&](std::size_t a, std::size_t b) {
        const std::string ta = list[a]["title"].as_string(), tb = list[b]["title"].as_string();
        if (ta != tb) return ta < tb;
        return list[a]["created_unix"].as_int() > list[b]["created_unix"].as_int();
    });
    return rows;
}

// ---- Dessin ---------------------------------------------------------------------------------

void Ui::tr_device_card(Surface& s, const TrDevice& d, int x, int y, int w, int h, bool focus, bool chosen, const std::string& tag) {
    // La carte commune (device_card) : même dessin que l'onglet Appareils ; « + Ajouter un service » en carte légère.
    DevCard c;
    c.dev = d.image; c.name = d.name; c.tag = tag; c.light = d.kind == "add";
    c.line = h < 100 && (d.has_free || d.free) ? trf("%s libres · %s", size_text(d.free).c_str(), d.sub.c_str()) : d.sub;
    if (chosen) c.line_col = color::accent;
    const int tx = device_card(s, c, x, y, w, h, focus, chosen);
    if (h >= 100 && (d.has_free || d.free)) s.text(font_, tx, y + 92, trf("%s libres", size_text(d.free).c_str()), small, chosen ? color::accent : color::muted, x + w - 18 - tx);
}

void Ui::load_images() {
    if (!tr_images_loading_ && (!tr_images_loaded_ || now_ - tr_images_loaded_ > 20000)) {
        tr_images_loading_ = true;
        tr_images_loaded_ = now_;
        model_.command("GET", "/api/v2/images?measure=0", "", [this](const std::string& e, const std::string& body) {
            Json j;
            if (!e.empty() || !Json::parse(body, j)) j = Json::object();
            std::lock_guard<std::mutex> l(async_mu_);
            pending_images_ = std::move(j);
            has_pending_images_ = true;
        });
    }
}

// ---- Outils de l'image (fiche du jeu, Triangle) ------------------------------------------------

void Ui::open_image_tools(const Item& it) {
    if (it.kind != "game_ps5" && it.kind != "game_ps4") { toast(tr("Les outils d'image concernent les jeux PS5 et PS4.")); return; }
    load_images();
    const auto f = tr_images_.find(it.key);
    if (f == tr_images_.end()) { toast(tr_images_loading_ ? tr("Lecture des images en cours…") : tr("Aucune image ni dossier de jeu trouvé pour ce jeu.")); return; }
    const Json& g = f->second;
    const std::string st = g["storage"].as_string(), ct = g["container"].as_string();
    std::vector<std::pair<std::string, std::string>> a;  // (action, libellé)
    if (st == "native") {
        a = {{"native_send", tr("Envoyer vers…")}, {"speed", tr("Test de vitesse de lecture")}};
    } else if (st == "image" && ct == "ffpfsc") {
        a = {{"validate", tr("Vérifier l'image")}, {"repair", tr("Vérifier et réparer")}, {"uncompress", tr("Décompresser en dossier")},
             {"uncompress_exfat", tr("Décompresser en image .exfat")}, {"make_pkg", tr("Créer un paquet .pkg (Kraken)")}, {"read_only", tr("Lecture seule (ShadowMount)")},
             {"speed", tr("Test de vitesse de lecture")}, {"transfer", tr("Copier ou déplacer vers un autre disque…")}};
    } else if (st == "image") {
        a = {{"validate", tr("Vérifier l'image")}, {"extract", tr("Extraire en dossier")}};
        if (ct != "ffpkg") a.push_back({"compress", tr("Compresser en .ffpfsc")});
        a.push_back({"make_pkg", tr("Créer un paquet .pkg (Kraken)")});
        a.push_back({"speed", tr("Test de vitesse de lecture")});
        a.push_back({"transfer", tr("Copier ou déplacer vers un autre disque…")});
    } else {
        a = {{"compress", tr("Compresser en .ffpfsc")}, {"make_pkg", tr("Créer un paquet .pkg (Kraken)")}, {"make_image", tr("Créer une image .exfat")}, {"ampr", tr("Construire l'index AMPR")},
             {"speed", tr("Test de vitesse de lecture")}, {"transfer", tr("Copier ou déplacer vers un autre disque…")}};
    }
    if (st != "native") a.insert(a.begin(), {"install", tr("Installer…")});  // le monter là où il est, ou ailleurs
    // Désinstaller d'ici, comme dans la Bibliothèque (jamais Backup Center ni PS5 Center).
    if (it.key.rfind("save:", 0) != 0 && it.title_id.size() == 9 && !pbc::is_ours(it.title_id) && (it.title_id.rfind("PPSA", 0) == 0 || it.title_id.rfind("CUSA", 0) == 0))
        a.push_back({"uninstall", tr("Désinstaller de cette PS5…")});
    img_item_ = it.key;
    img_actions_.clear();
    std::vector<std::string> labels;
    for (auto& [id, label] : a) { img_actions_.push_back(id); labels.push_back(label); }
    std::string where = g["disk"]["label"].as_string();
    open_popup(5, it.title + " · " + (st == "native" ? std::string(tr("installé")) : st == "image" ? trf("image .%s", ct.c_str()) : std::string(tr("dossier"))) + (where.empty() ? "" : " · " + where), labels, 0);
    // Une ligne pour dire à quoi sert chaque outil.
    for (const auto& id : img_actions_) {
        if (false) {}
        else if (id == "validate") popup_subs_.push_back(tr("relit tout et contrôle chaque bloc, sans rien modifier"));
        else if (id == "repair") popup_subs_.push_back(tr("contrôle, puis corrige les blocs abîmés"));
        else if (id == "uncompress") popup_subs_.push_back(tr("recrée le dossier du jeu à côté"));
        else if (id == "uncompress_exfat") popup_subs_.push_back(tr("image non compressée, pour les consoles qui ne lisent pas le .ffpfsc"));
        else if (id == "read_only") popup_subs_.push_back(tr("l'image est montée sans écriture (conseillé pour APR-EMU)"));
        else if (id == "speed") popup_subs_.push_back(tr("mesure la vitesse de lecture du disque du jeu"));
        else if (id == "transfer") popup_subs_.push_back(tr("vers un autre disque, copie vérifiée"));
        else if (id == "install") popup_subs_.push_back(tr("le monter là où il est, ou sur un autre disque ou une autre PS5"));
        else if (id == "extract") popup_subs_.push_back(tr("recrée le dossier du jeu à côté"));
        else if (id == "compress") popup_subs_.push_back(tr("prend moins de place, se lance tel quel"));
        else if (id == "make_image") popup_subs_.push_back(tr("regroupe le dossier en une seule image"));
        else if (id == "make_pkg") popup_subs_.push_back(tr("un seul fichier compressé et vérifié, à côté ; l'original reste"));
        else if (id == "ampr") popup_subs_.push_back(tr("pour les jeux APR-EMU : prépare leur index"));
        else popup_subs_.push_back("");
    }
}

void Ui::open_tr_format() {
    open_actions(tr("Dans quel format ?"), {
        {tr("Image ShadowMount (.ffpfsc)"), [this] { tr_format_ = 0; }},
        {trf("Paquet Kraken (.pkg) · %s", tr("Rapide (conseillé)")), [this] { tr_format_ = 1; tr_pkg_level_ = 1; }},
        {trf("Paquet Kraken (.pkg) · %s", tr("Sans compression (le plus sûr)")), [this] { tr_format_ = 1; tr_pkg_level_ = 0; }},
        {trf("Paquet Kraken (.pkg) · %s", tr("Plus petit (plus lent)")), [this] { tr_format_ = 1; tr_pkg_level_ = 2; }},
        {tr("Annuler"), [] {}}});
    popup_note_ = tr("Image .ffpfsc : montée telle quelle par ShadowMount. Paquet .pkg : un seul fichier, lancé par Kraken Mount ; en .pkg on copie, l'original reste.");
}

void Ui::load_packages() {
    pk_at_ = now_;
    model_.command("GET", "/api/v2/images?measure=0", "", [this](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j)) return;
        Json list = Json::array();
        for (const auto& x : j["images"].items()) if (x["container"].as_string() == "pkg") list.push(x);
        post_ui([this, list] { set_packages(list); });
    });
}

// Les paquets .pkg des disques deviennent des lignes de Transferts › Copier (catégorie « Paquets .pkg ») : on les envoie
// vers un autre disque, le NAS, le nuage ou une autre PS5 comme le reste.
void Ui::set_packages(const Json& list) {
    pk_list_ = list;
    pk_loaded_ = true;
    tr_pkgs_.clear();
    for (const auto& x : list.items()) {
        Item it;
        it.key = "pkg:" + x["path"].as_string();
        it.kind = "pkg";
        it.title = x["title"].as_string().empty() ? x["title_id"].as_string() : x["title"].as_string();
        if (it.title.empty()) it.title = x["path"].as_string().substr(x["path"].as_string().rfind('/') + 1);
        it.title_id = x["title_id"].as_string();
        it.place = x["disk"]["id"].as_string();
        it.image_type = ".pkg";
        it.location = x["path"].as_string();
        it.components.push_back({"game", ".pkg", static_cast<std::uint64_t>(x["size"].as_int())});
        tr_pkgs_.push_back(std::move(it));
    }
    std::vector<std::string> gone;
    for (const auto& k : tr_sel_) if (k.rfind("pkg:", 0) == 0 && std::none_of(tr_pkgs_.begin(), tr_pkgs_.end(), [&](const Item& i) { return i.key == k; })) gone.push_back(k);
    for (const auto& k : gone) tr_sel_.erase(k);
}

std::string Ui::package_line(const Json& x) const {
    std::string t = x["title"].as_string().empty() ? x["title_id"].as_string() : x["title"].as_string();
    t += " · " + std::string(tr(x["disk"]["label"].as_string().c_str())) + " · " + size_text(static_cast<std::uint64_t>(x["size"].as_int()));
    const std::string v = x["validation"].as_string();
    if (x["running"].as_bool()) t += std::string(" · ") + tr("en cours de jeu");
    else if (v == "ok") {
        const std::time_t at = static_cast<std::time_t>(x["validated_at"].as_int());
        char d[16];
        std::strftime(d, sizeof d, "%d/%m/%Y", std::localtime(&at));
        t += " · " + trf("✓ vérifié le %s", d);
    }
    else if (v == "bad") t += std::string(" · ") + tr("paquet abîmé");
    else t += std::string(" · ") + tr("jamais vérifié");
    return t;
}

void Ui::open_packages() {
    model_.command("GET", "/api/v2/images?measure=0", "", [this](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j)) { post_toast(e.empty() ? std::string(tr("Liste impossible")) : e); return; }
        Json list = Json::array();
        for (const auto& x : j["images"].items()) if (x["container"].as_string() == "pkg") list.push(x);
        post_ui([this, list] {
            set_packages(list);
            pk_at_ = now_;
            std::vector<std::pair<std::string, std::function<void()>>> acts;
            for (const auto& i : list.items()) { const Json x = i; acts.push_back({package_line(x), [this, x] { open_package(x); }}); }
            if (acts.empty()) { toast(tr("Aucun paquet .pkg sur les disques : Outils d'un jeu › Créer un paquet .pkg")); return; }
            acts.push_back({tr("Fermer"), [] {}});
            open_actions(tr("Fichiers d'installation"), std::move(acts));
            popup_note_ = tr("Les paquets .pkg des disques de cette console (créés ici, Orbit…) : choisissez-en un pour le vérifier, le copier, le déplacer ou le supprimer.");
        });
    });
}

void Ui::open_install(const std::string& path, const std::string& name, std::uint64_t bytes, const std::string& disk_id_in, bool pkg) {
    std::string disk_id = disk_id_in;
    if (disk_id.empty()) {  // le disque du jeu : le point de montage le plus long qui contient le chemin
        std::size_t best = 0;
        for (const auto& p : snap_->places)
            if ((p.type == "internal" || p.type == "usb") && !p.mount.empty() && path.rfind(p.mount + "/", 0) == 0 && p.mount.size() > best) { best = p.mount.size(); disk_id = p.id; }
        if (disk_id.empty()) for (const auto& p : snap_->places) if (p.type == "internal") disk_id = p.id;
    }
    std::string here_label = tr("ce disque");
    for (const auto& p : snap_->places) if (p.id == disk_id) here_label = p.label;
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    acts.push_back({trf("Le monter là où il est (%s)", here_label.c_str()), [this, path, pkg] {
        Json b = Json::object();
        b.set("path", path);
        model_.command("POST", "/api/v2/install/here", b.dump(), [this, pkg](const std::string& e, const std::string& body) {
            Json j;
            Json::parse(body, j);
            post_toast(!e.empty() ? e : j["by"].as_string() == "krakenmount" ? std::string(tr("Rangé dans le dossier de jeux : Kraken Mount le monte et l'inscrit"))
                       : j["by"].as_string() == "smp_ours" ? std::string(tr("Rangé dans le dossier de jeux : notre ShadowMount intégré le monte et l'inscrit"))
                       : j["by"].as_string() == "smp_theirs" ? std::string(tr("Rangé dans le dossier de jeux : ShadowMountPlus le monte et l'inscrit dès que vous fermez l'application"))
                       : pkg ? std::string(tr("Préparation lancée : le jeu apparaîtra sur l'écran d'accueil et se lancera depuis son .pkg"))
                       : j["already"].as_bool() ? std::string(tr("Déjà installé : dans le dossier de jeux, monté par ShadowMount"))
                                                : std::string(tr("Rangé dans le dossier de jeux de ce disque : ShadowMount le monte dans quelques secondes")));
            std::lock_guard<std::mutex> l(async_mu_);
            pk_at_ = 0;
            apps_dl_at_ = 0;
        });
    }});
    if (pkg) acts.push_back({tr("Installer par la console (comme un jeu du Store)"), [this, path, name] {
        open_actions(trf("Installer « %s » par la console ?", name.c_str()), {
            {tr("Oui, installer"), [this, path] {
                Json b = Json::object();
                b.set("path", path);
                model_.command("POST", "/api/v2/packages/install", b.dump(), [this](const std::string& e, const std::string&) {
                    post_toast(e.empty() ? tr("Installation demandée : la console l'installe en arrière-plan (sa notification montre l'avancement)") : e);
                });
            }},
            {tr("Annuler"), [] {}}});
        popup_note_ = tr("La console recopie le jeu dans son stockage, à l'endroit choisi dans ses réglages (Stockage) : il faut la place du jeu entier. Le paquet reste où il est ; on pourra le libérer après. Jamais pendant une partie.");
    }});
    const std::uint64_t need = bytes + (512ull << 20);
    for (const auto& p : snap_->places) {
        if (p.readonly || p.id == disk_id) continue;
        const bool local = p.type == "internal" || p.type == "usb", peer = p.type == "peer";
        if (!local && !peer) continue;
        const std::string pid = p.id, label = place_text(p.label);
        const bool small = bytes && p.free && p.free < need;
        const std::string line = trf("L'installer sur %s", label.c_str()) + " · " + (small ? trf("%s libres · trop petit", size_text(p.free).c_str()) : p.free ? trf("%s libres", size_text(p.free).c_str()) : std::string());
        acts.push_back({line, [this, path, name, pid, label, local, small, disk_id, bytes, pkg] {
            if (small) { toast(trf("Pas assez de place sur %s", label.c_str())); return; }
            if (!local) {  // une autre PS5 : copie vérifiée dans son dossier de jeux, montée là-bas
                Json b = Json::object();
                b.set("path", path); b.set("place", pid); b.set("game", true);
                model_.command("POST", "/api/v2/packages/send", b.dump(), [this](const std::string& e, const std::string&) {
                    post_toast(e.empty() ? tr("Ajouté aux tâches : suivez-le dans Transferts › Transferts en cours") : e);
                });
                return;
            }
            // Copie vérifiée puis montage ou inscription (Kraken Mount, notre Kraken, ShadowMount) : une tâche à étapes, reprise
            // après un redémarrage du moteur (install_jobs.cpp).
            auto go = [this, path, name, pid, disk_id, bytes, pkg](const char* mode) {
                auto ends = [&](const char* x) { const std::size_t n = std::strlen(x); return path.size() > n && strcasecmp(path.c_str() + path.size() - n, x) == 0; };
                Json b = Json::object();
                b.set("src_place", disk_id); b.set("path", path); b.set("dst_place", pid); b.set("how", "mount");
                b.set("as", pkg ? "pkg" : "image"); b.set("size", static_cast<std::int64_t>(bytes)); b.set("title", name);
                b.set("dir", !pkg && !ends(".exfat") && !ends(".ffpkg") && !ends(".ffpfsc") && !ends(".ffpfs"));
                b.set("move", std::string(mode) == "move");
                model_.command("POST", "/api/v2/install/from", b.dump(), [this](const std::string& e, const std::string&) {
                    post_toast(e.empty() ? tr("Installation lancée : suivez ses étapes dans Transferts en cours") : e);
                    std::lock_guard<std::mutex> l(async_mu_);
                    pk_at_ = 0;
                });
            };
            open_actions(tr("Après la copie, que fait-on de l'original ?"), {
                {tr("Le garder (deux exemplaires)"), [go] { go("copy"); }},
                {tr("Le retirer une fois la copie vérifiée"), [go] { go("move"); }},
                {tr("Annuler"), [] {}}});
        }});
    }
    if (pkg)  // un paquet : l'envoyer sur une autre PS5 et l'y faire installer par sa console, en une fois
        for (const auto& p : snap_->places) {
            if (p.readonly || p.type != "peer" || (bytes && p.free && p.free < need)) continue;
            const std::string pid = p.id;
            acts.push_back({trf("L'envoyer sur %s et l'y installer", p.label.c_str()), [this, path, pid] {
                Json b = Json::object();
                b.set("path", path); b.set("place", pid); b.set("install", true);
                model_.command("POST", "/api/v2/packages/send", b.dump(), [this](const std::string& e, const std::string&) {
                    post_toast(e.empty() ? tr("Envoi lancé : l'autre PS5 l'installera une fois la copie vérifiée") : e);
                });
            }});
        }
    acts.push_back({tr("Annuler"), [] {}});
    open_actions(trf("Installer « %s »", name.c_str()), std::move(acts));
    popup_note_ = pkg ? tr("Paquet .pkg Kraken : « Le monter là où il est » le lance depuis le paquet, sans rien décompresser — par Kraken Mount s'il est installé, sinon par notre version intégrée (Paramètres › Montage des jeux). Ou : l'installer par la console, ou ailleurs.")
                      : tr("Monté par ShadowMount : rien n'est décompressé, le jeu se lance depuis l'image ou le dossier. Sur un autre disque ou une autre PS5 : copie vérifiée, puis montée.");
}

void Ui::open_package(const Json& x) {
    const std::string path = x["path"].as_string(), name = x["title"].as_string().empty() ? x["title_id"].as_string() : x["title"].as_string();
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    acts.push_back({tr("Vérifier le paquet"), [this, path] {
        Json b = Json::object();
        b.set("type", "validate_image"); b.set("source", path);
        model_.command("POST", "/api/v2/tasks", b.dump(), [this](const std::string& e, const std::string&) {
            post_toast(e.empty() ? tr("Ajouté aux tâches : suivez-le dans Transferts › Transferts en cours") : e);
        });
    }});
    acts.push_back({tr("Installer…"), [this, x, path, name] {
        open_install(path, name, static_cast<std::uint64_t>(x["size"].as_int()), "", true);
    }});
    acts.push_back({tr("Copier ou déplacer vers un autre disque…"), [this, x, path, name] {
        std::vector<std::pair<std::string, std::function<void()>>> dests;
        for (const auto& p : snap_->places) {
            if ((p.type != "internal" && p.type != "usb") || p.id == x["disk"]["id"].as_string() || p.mount == x["disk"]["mount"].as_string()) continue;
            const std::string dir = (p.mount == "/user" ? std::string("/data") : p.mount) + "/homebrew", label = p.label;
            dests.push_back({label + " · " + trf("%s libres", size_text(p.free).c_str()), [this, path, name, dir, label] {
                auto go = [this, path, dir](const char* mode) {
                    Json b = Json::object();
                    b.set("type", "transfer"); b.set("source", path); b.set("target_dir", dir); b.set("mode", mode);
                    model_.command("POST", "/api/v2/images/plan", b.dump(), [this, b](const std::string& e, const std::string& resp) {
                        Json pl;
                        if (!e.empty()) { post_toast(e); return; }
                        if (Json::parse(resp, pl) && !pl["ok"].as_bool(true)) { post_toast(pl["error"].as_string()); return; }
                        model_.command("POST", "/api/v2/tasks", b.dump(), [this](const std::string& e2, const std::string&) {
                            post_toast(e2.empty() ? tr("Ajouté aux tâches : suivez-le dans Transferts › Transferts en cours") : e2);
                            std::lock_guard<std::mutex> l(async_mu_);
                            pk_at_ = 0;
                        });
                    });
                };
                open_actions(trf("« %s » vers %s", name.c_str(), label.c_str()), {
                    {tr("Copier (l'original reste)"), [go] { go("copy"); }},
                    {tr("Déplacer (copie vérifiée, puis l'original retiré)"), [go] { go("move"); }},
                    {tr("Annuler"), [] {}}});
            }});
        }
        if (dests.empty()) { toast(tr("Aucun autre disque sur cette console")); return; }
        dests.push_back({tr("Annuler"), [] {}});
        open_actions(tr("Copier ou déplacer vers un autre disque…"), std::move(dests));
        popup_note_ = tr("Copie vérifiée ; un paquet .pkg n'est jamais inscrit dans ShadowMount.");
    }});
    acts.push_back({tr("Envoyer vers un NAS, le nuage ou une autre PS5…"), [this, path, name] {
        std::vector<std::pair<std::string, std::function<void()>>> dests;
        for (const auto& p : snap_->places) {
            if (p.readonly || (p.type != "ftp" && p.type != "peer")) continue;  // NAS, nuage, autre PS5 (pas les partages reçus)
            const std::string pid = p.id, label = p.label;
            dests.push_back({label, [this, path, pid] {
                Json b = Json::object();
                b.set("path", path); b.set("place", pid);
                model_.command("POST", "/api/v2/packages/send", b.dump(), [this](const std::string& e, const std::string&) {
                    post_toast(e.empty() ? tr("Ajouté aux tâches : suivez-le dans Transferts › Transferts en cours") : e);
                });
            }});
        }
        if (dests.empty()) { toast(tr("Aucun NAS, nuage ni autre PS5 : Appareils › + Ajouter un service")); return; }
        dests.push_back({tr("Annuler"), [] {}});
        open_actions(trf("Envoyer « %s »", name.c_str()), std::move(dests));
        popup_note_ = tr("Copie vérifiée ; l'original reste. Autre PS5 : dans son dossier de jeux ; NAS ou nuage : dans « Paquets .pkg ».");
    }});
    acts.push_back({tr("Supprimer ce paquet…"), [this, path, name] {
        open_actions(trf("Supprimer « %s » ?", name.c_str()), {
            {tr("Oui, supprimer ce paquet pour de bon"), [this, path] {
                Json b = Json::object();
                b.set("path", path); b.set("confirm", "SUPPRIMER");
                model_.command("POST", "/api/v2/packages/delete", b.dump(), [this](const std::string& e, const std::string&) {
                    post_toast(e.empty() ? tr("Paquet supprimé") : e);
                    std::lock_guard<std::mutex> l(async_mu_);
                    pk_at_ = 0;
                });
            }},
            {tr("Annuler"), [] {}}});
        popup_note_ = tr("Le jeu, son image ou son dossier ne sont pas touchés : seulement ce fichier .pkg.");
    }});
    acts.push_back({tr("Fermer"), [] {}});
    open_actions(name + " · " + tr("paquet .pkg"), std::move(acts));
    popup_note_ = x["path"].as_string();
}

void Ui::run_image_tool(const std::string& a) {
    if (a.empty()) return;
    if (a == "install") {  // Installer… : le chemin et la taille de l'image ou du dossier
        const auto f = tr_images_.find(img_item_);
        if (f == tr_images_.end()) return;
        const Json& g = f->second;
        std::string title = g["title"].as_string();
        for (const auto& i : snap_->items) if (i.key == img_item_) title = i.title;
        open_install(g["path"].as_string(), title, static_cast<std::uint64_t>(g["size"].as_int()), "", g["container"].as_string() == "pkg");
        return;
    }
    // Paquet .pkg : d'abord la compression (Rapide conseillé ; Sans compression si une console refuse le paquet compressé).
    if (a == "make_pkg") {
        open_actions(tr("Créer un paquet .pkg (Kraken)"), {
            {tr("Rapide (conseillé)"), [this] { run_image_tool("make_pkg:1"); }},
            {tr("Sans compression (le plus sûr)"), [this] { run_image_tool("make_pkg:0"); }},
            {tr("Plus petit (plus lent)"), [this] { run_image_tool("make_pkg:2"); }},
            {tr("Annuler"), [] {}}});
        popup_note_ = tr("Le paquet est relu et vérifié avant d'être gardé ; l'original reste. Sans compression : plus gros, mais lu par toutes les consoles.");
        return;
    }
    if (a == "uninstall") {
        for (const auto& x : snap_->items)
            if (x.key == img_item_) {
                const std::string detail = std::string(tr(x.image_type.c_str())) + (x.location.empty() ? std::string() : "  ·  " + x.location);
                uninstall_flow("", "", x.title_id, x.title, detail);
            }
        return;
    }
    if (a == "native_send") {  // Transferts › Paquets .pkg, depuis cette PS5, le jeu déjà coché : NAS, nuage, autre PS5 ; copier ou déplacer
        const auto devs = tr_devices();
        for (int i = 0; i < static_cast<int>(devs.size()); ++i) if (devs[static_cast<std::size_t>(i)].kind == "ps5") { tr_from_ = i; break; }
        if (tr_to_ == tr_from_) tr_to_ = tr_from_ == 0 ? 1 : 0;
        sheet_ = false;
        tab_ = transfers;
        tr_screen_ = 0;
        tr_zone_ = 1;
        tr_action_ = 0;
        tr_cat_ = tr_pill_ = 4;  // Paquets .pkg
        tr_sel_ = {img_item_};
        tr_preset_ = true;
        toast(tr("Choisissez la destination, puis Copier ou Déplacer."));
        return;
    }
    if (a == "transfer") {  // Transferts, source = disque du jeu, jeu déjà coché
        const auto devs = tr_devices();
        const auto f = tr_images_.find(img_item_);
        const std::string disk = f != tr_images_.end() ? f->second["disk"]["id"].as_string() : "";
        for (int i = 0; i < static_cast<int>(devs.size()); ++i) if (devs[static_cast<std::size_t>(i)].id == disk) tr_from_ = i;
        if (tr_to_ == tr_from_) tr_to_ = tr_from_ == 0 ? 1 : 0;
        sheet_ = false;
        tab_ = transfers;
        tr_screen_ = 0;
        tr_zone_ = 1;
        tr_action_ = 0;
        tr_cat_ = tr_pill_ = 0;
        tr_sel_ = {img_item_};
        tr_preset_ = true;
        toast(tr("Choisissez la destination, puis Copier ou Déplacer."));
        return;
    }
    const std::string item = ",\"item\":" + json_str(img_item_);
    std::string body;
    if (a == "validate") body = "{\"type\":\"validate_image\"" + item + "}";
    else if (a == "repair") body = "{\"type\":\"validate_image\",\"repair\":true" + item + "}";
    else if (a == "uncompress") body = "{\"type\":\"uncompress\",\"to\":\"folder\"" + item + "}";
    else if (a == "uncompress_exfat") body = "{\"type\":\"uncompress\",\"to\":\"exfat\"" + item + "}";
    else if (a == "read_only") body = "{\"type\":\"set_read_only\"" + item + "}";
    else if (a == "speed") body = "{\"type\":\"read_speed_test\",\"seconds\":20" + item + "}";
    else if (a == "extract") body = "{\"type\":\"extract_image\"" + item + "}";
    else if (a == "compress") body = "{\"type\":\"compress\"" + item + "}";
    else if (a == "make_image") body = "{\"type\":\"make_image\"" + item + "}";
    else if (a.rfind("make_pkg:", 0) == 0) body = "{\"type\":\"make_pkg\",\"pkg_level\":" + a.substr(9, 1) + item + "}";
    else if (a == "ampr") body = "{\"type\":\"build_ampr_index\"" + item + "}";
    else return;
    // D'abord le plan (place nécessaire, jeu en cours, image montée…), puis la tâche.
    model_.command("POST", "/api/v2/images/plan", body, [this, body](const std::string& e, const std::string& resp) {
        Json p;
        if (!e.empty()) { post_toast(e); return; }
        if (Json::parse(resp, p) && !p["ok"].as_bool(true)) { post_toast(p["error"].as_string().empty() ? tr("Opération impossible") : p["error"].as_string()); return; }
        model_.command("POST", "/api/v2/tasks", body, [this](const std::string& e2, const std::string&) {
            post_toast(e2.empty() ? tr("Ajouté aux tâches : suivez-le dans Transferts › Transferts en cours") : e2);
        });
    });
    sheet_ = false;
}

void Ui::draw_transfers(Surface& s) {
    if (!switches_loaded_ || now_ - switches_loaded_ > 15000) load_remotes();
    load_images();
    switch (tr_screen_) {
        case 1: draw_tr_choice(s); break;
        case 2: draw_tr_progress(s); break;
        case 3: draw_tr_full(s); break;
        case 4: draw_tr_sync(s); break;
        case 5: draw_tr_files(s); break;
        default: draw_tr_main(s); break;
    }
}

void Ui::draw_tr_main(Surface& s) {
    draw_page_head(s, tr("Transferts"), tr("Copier, déplacer ou compresser jeux, applis et ROM entre vos appareils."));
    const auto devs = tr_devices();
    const int n = static_cast<int>(devs.size());
    tr_from_ = std::min(tr_from_, std::max(0, n - 1));
    tr_to_ = std::min(tr_to_, std::max(0, n - 1));
    // Rangées DEPUIS / VERS : une seule ligne chacune, qui défile à gauche / droite (comme les rangées de l'Accueil) :
    // « Que faire ? » et les boutons du bas restent toujours à l'écran, quel que soit le nombre d'appareils.
    const int gap = 20, per = 5, cw = (1920 - 2 * margin - (per - 1) * gap) / per, ch = 84;
    const int lines = 1, rows_h = ch;
    const auto groups = tr_groups(devs);
    const int gn = static_cast<int>(groups.size());
    // Une bulle par appareil ou famille ; ouverte (Croix), la rangée montre ses éléments à la place, Rond la referme.
    auto row = [&](const char* label, int y, int zone, int chosen) {
        s.text(font_, margin, y, label, small, color::accent);
        const bool open = tr_open_[zone] >= 0 && tr_open_[zone] < gn;
        std::vector<TrDevice> cards;
        std::vector<int> idx;  // index de l'appareil (ouvert) ou du groupe (fermé)
        int focus_i = 0;
        if (open) {
            const TrGroup& g = groups[static_cast<std::size_t>(tr_open_[zone])];
            s.text(font_, margin + Surface::measure(label, small) + 20, y, "› " + g.name, small, color::text);
            for (int m : g.members) {
                TrDevice d = devs[static_cast<std::size_t>(m)];
                const auto dot = d.name.find(" · ");
                if (g.key.rfind("peer:", 0) == 0 && dot != std::string::npos) d.name = d.name.substr(dot + 3);
                if (d.kind == "ps5") d.name = tr("Tous ses disques");
                cards.push_back(d); idx.push_back(m);
            }
            tr_msel_[zone] = std::min(tr_msel_[zone], std::max(0, static_cast<int>(cards.size()) - 1));
            focus_i = tr_msel_[zone];
        } else {
            for (int gi = 0; gi < gn; ++gi) {
                const TrGroup& g = groups[static_cast<std::size_t>(gi)];
                if (g.members.size() == 1) { cards.push_back(devs[static_cast<std::size_t>(g.members[0])]); idx.push_back(gi); continue; }
                TrDevice d;
                d.name = g.name; d.kind = "group"; d.image = g.image;
                std::string chosen_name;
                std::uint64_t free = 0;
                for (int m : g.members) { if (m == chosen) chosen_name = devs[static_cast<std::size_t>(m)].name; free += devs[static_cast<std::size_t>(m)].has_free && devs[static_cast<std::size_t>(m)].kind != "ps5" ? devs[static_cast<std::size_t>(m)].free : 0; }
                std::string members;
                for (int m : g.members) {
                    std::string nm = devs[static_cast<std::size_t>(m)].name;
                    const auto dot = nm.find(" · ");
                    if (g.key.rfind("peer:", 0) == 0 && dot != std::string::npos) nm = nm.substr(dot + 3);
                    if (members.find(nm) == std::string::npos) members += (members.empty() ? "" : " · ") + nm;
                }
                d.sub = !chosen_name.empty() ? chosen_name : members;  // comme Appareils : qui est dedans ; le nombre est en étiquette
                (void)free;
                cards.push_back(d); idx.push_back(gi);
            }
            if (tr_zone_ != zone)  // rangée sans le curseur : il revient sur la bulle de l'appareil choisi
                for (int gi = 0; gi < gn; ++gi)
                    for (int m : groups[static_cast<std::size_t>(gi)].members) if (m == chosen) tr_gsel_[zone] = gi;
            tr_gsel_[zone] = std::min(tr_gsel_[zone], std::max(0, gn - 1));
            focus_i = tr_gsel_[zone];
        }
        const int cn = static_cast<int>(cards.size());
        // Trop de cartes : la dernière place montre ce qui est caché (« + 2 de plus › NAS · Nuage »), toujours à la même taille.
        const int vis = cn > per ? per - 1 : per;
        int& first = tr_first_[zone];
        if (focus_i < first) first = focus_i;
        if (focus_i >= first + vis) first = focus_i - vis + 1;
        first = std::max(0, std::min(first, std::max(0, cn - vis)));
        if (first > 0) s.text(font_, margin - 34, y + 30 + ch / 2 - 22, "‹", large, color::accent);
        if (cn > per) {
            // Ce qui reste à droite d'abord ; arrivé au bout, ce qui est passé à gauche (« ‹ 2 avant »).
            std::string names;
            int right = 0, left = 0;
            for (int i = first + vis; i < cn; ++i) ++right;
            for (int i = 0; i < first; ++i) ++left;
            const bool ahead = right > 0;
            for (int i = 0; i < cn; ++i) {
                if (ahead ? i < first + vis : i >= first) continue;
                const std::string nm = cards[static_cast<std::size_t>(i)].name;
                if (names.find(nm) == std::string::npos) names += (names.empty() ? "" : " · ") + nm;
            }
            const int px = margin + vis * (cw + gap), py = y + 30;
            DevCard more;
            more.light = true; more.name = ahead ? trf("+ %d de plus ›", right) : trf("‹ %d avant", left); more.line = names;
            device_card(s, more, px, py, cw, ch, false);
        }
        for (int i = first; i < cn && i < first + vis; ++i) {
            const int x = margin + (i - first) * (cw + gap), cy = y + 30;
            bool is_chosen, other;
            if (open) { is_chosen = idx[static_cast<std::size_t>(i)] == chosen; other = zone == 1 && idx[static_cast<std::size_t>(i)] == tr_from_; }
            else {
                const TrGroup& g = groups[static_cast<std::size_t>(idx[static_cast<std::size_t>(i)])];
                is_chosen = std::find(g.members.begin(), g.members.end(), chosen) != g.members.end();
                other = zone == 1 && g.members.size() == 1 && g.members[0] == tr_from_;
            }
            const bool grp = !open && cards[static_cast<std::size_t>(i)].kind == "group";  // famille : « 3 › » en étiquette, comme Appareils
            tr_device_card(s, cards[static_cast<std::size_t>(i)], x, cy, cw, ch, tr_zone_ == zone && i == focus_i, is_chosen,
                           grp ? std::to_string(groups[static_cast<std::size_t>(idx[static_cast<std::size_t>(i)])].members.size()) + " ›" : std::string());
            if (other) s.rect(x, cy, cw, ch, rgb(6, 16, 29, 150), 20);
        }
    };
    {   // Le mode, toujours visible : « Mode simple · ≡ Mode expert » (sinon on ne trouve pas le mode expert).
        const std::string m = tr_expert() ? tr("Mode expert · ≡ pour le mode simple") : tr("Mode simple · ≡ pour le mode expert");
        const int mw = Surface::measure(m, small) + 40, mx = 1920 - margin - mw;
        s.rect(mx, 140, mw, 40, rgb(255, 255, 255, 20), 20);  // charte C35 : du verre, pas de fond plein
        s.text(font_, mx + 20, 146, m, small, rgb(185, 203, 224));
    }
    {   // B14 : bandeau « En cours » sous le titre dès qu'un transfert tourne (jeu, %, vitesse, temps restant, et la file).
        const Task* cur = nullptr;
        int queued = 0;
        for (const auto& t : snap_->tasks) { if (t.state == "running" && !cur) cur = &t; else if (t.state == "queued") ++queued; }
        if (cur) {
            std::string line = cur->title.empty() ? std::string(task_kind(cur->type)) : cur->title;
            if (cur->total) {
                const double f = std::min(1.0, static_cast<double>(cur->done) / static_cast<double>(cur->total));
                line += " · " + std::to_string(static_cast<int>(f * 100)) + " %";
                if (cur->speed > 0) line += trf(" · %s/s · reste %s", size_text(static_cast<std::uint64_t>(cur->speed)).c_str(), duration_text(static_cast<double>(cur->total - std::min(cur->done, cur->total)) / cur->speed).c_str());
            }
            if (queued) line += " · " + trf("et %d en attente", queued);
            const int bx = margin, bwid = 1920 - 2 * margin;
            s.rect(bx, 200, bwid, 46, rgb(11, 26, 46), 23);
            spinner(s, bx + 30, 223, 12);
            s.text(font_, bx + 56, 210, std::string(tr("EN COURS")) + " · " + line, small, color::text, bwid - 80);
        }
    }
    // Aéré : titres de section un peu plus loin des cartes, plus d'espace entre DEPUIS, VERS et QUE FAIRE.
    // B13 phase 2 (maquette « Quoi, puis Vers où ») : en mode simple, « Depuis » se déduit (cette PS5, tous ses disques) ;
    // ≡ Actions › Choisir d'où ça part… pour un NAS ou une autre PS5. La rangée VERS OÙ ? remonte à sa place.
    const bool simple = !tr_expert() && !tr_from_set_;
    if (simple) for (int i = 0; i < n; ++i) if (devs[static_cast<std::size_t>(i)].kind == "ps5") { tr_from_ = i; break; }
    if (simple && tr_zone_ == 0) tr_zone_ = 1;
    const int y_from = 262, y_to = simple ? y_from : y_from + 30 + rows_h + 24, y_act = y_to + 30 + rows_h + 24;
    if (!simple) row(tr("DEPUIS"), y_from, 0, tr_from_);
    row(simple ? tr("VERS OÙ ?") : tr("VERS"), y_to, 1, tr_to_);
    if (simple) s.text(font_, margin + Surface::measure(tr("VERS OÙ ?"), small) + 24, y_to, tr("depuis cette PS5, tous ses disques · ≡ pour partir d'ailleurs"), small, color::muted);
    s.text(font_, margin, y_act, tr("QUE FAIRE ?"), small, color::accent);
    // B13 : mode simple par défaut, Copier et Déplacer seulement (deux grandes cartes) ; le reste dans le mode expert.
    const bool expert = tr_expert();
    const int shown = expert ? action_count : 2, slot = expert ? 1 : 2;
    const int aw0 = (1920 - 2 * margin - 3 * gap) / 4, aw = slot * aw0 + (slot - 1) * gap, ah = lines > 1 ? 96 : 128;
    for (int i = 0; i < shown; ++i) {
        const int x = margin + i * (aw + gap), y = y_act + 30;
        const bool focus = tr_zone_ == 2 && tr_action_ == i, chosen = focus;  // un seul cadre à l écran : l action choisie n est plus encadrée quand le curseur est ailleurs (bug revu le 28/11)
        card_frame(s, x, y, aw, ah, focus, chosen);
        s.text(font_, x + 22, y + 18, tr(actions[i].name), large, color::text);
        s.text(font_, x + 22, y + 62, tr(actions[i].text), small, color::muted, aw - 44);
    }
    // En bas : sauvegarde complète et transferts en cours.
    int running = 0, waiting = 0;
    for (const auto& t : snap_->tasks) { if (t.state == "running") ++running; else if (active(t.state)) ++waiting; }
    const int by = y_act + 30 + ah + 22, bw0 = (1920 - 2 * margin - 3 * gap) / 4, bh = lines > 1 ? 92 : 112;
    const int bw = expert ? bw0 : (1920 - 2 * margin - 2 * gap) / 3;  // mode simple : sauvegarde complète, paquets, en cours
    (void)slot;
    if (now_ - pk_at_ > 10000) load_packages();
    const std::vector<int> bottom = expert ? std::vector<int>{0, 1, 2, 3} : std::vector<int>{0, 2, 3};
    for (std::size_t bi = 0; bi < bottom.size(); ++bi) {
        const int i = bottom[bi];
        const int x = margin + static_cast<int>(bi) * (bw + gap);
        const bool focus = tr_zone_ == 3 && tr_opt_ == i;
        card_frame(s, x, by, bw, bh, focus);  // même bulle que les actions au-dessus
        if (i == 0) {
            s.text(font_, x + 24, by + (bh - 74) / 2, tr("Sauvegarde complète de la PS5"), large, color::text, bw - 48);
            s.text(font_, x + 24, by + (bh - 74) / 2 + 44, tr("Comptes, sauvegardes, jeux, homebrews, réglages : tout cocher, tout retrouver après une remise à zéro."), small, color::muted, bw - 48);
        } else if (i == 1) {
            s.text(font_, x + 24, by + (bh - 74) / 2, tr("Fichiers"), large, color::text, bw - 48);
            s.text(font_, x + 24, by + (bh - 74) / 2 + 44, tr("Copier ou déplacer n'importe quels fichiers ou dossiers, d'un endroit à l'autre."), small, color::muted, bw - 48);
        } else if (i == 2) {  // Paquets .pkg (docs/PLAN-paquets-fpkg.md, lot 2)
            std::uint64_t total = 0;
            int n = 0;
            for (const auto& x : pk_list_.items()) { ++n; total += static_cast<std::uint64_t>(x["size"].as_int()); }
            s.text(font_, x + 24, by + (bh - 74) / 2, tr("Fichiers d'installation"), large, color::text, bw - 48);  // les .pkg : réinstaller sans retélécharger
            s.text(font_, x + 24, by + (bh - 74) / 2 + 44, n ? trf("%d fichier(s) d'installation (.pkg) · %s", n, size_text(total).c_str()) : std::string(pk_loaded_ ? tr("aucun sur les disques : ils servent à réinstaller un jeu sans le retélécharger") : tr("Recherche des paquets…")), small, color::muted, bw - 48);
        } else {
            const std::string b = trf("%d en cours · %d en attente", running, waiting);
            s.text(font_, x + 24, by + (bh - 74) / 2, tr("Transferts en cours"), large, color::text, bw - 120);
            s.text(font_, x + 24, by + (bh - 74) / 2 + 44, b, small, running ? color::accent : color::muted, bw - 120);
            if (running) spinner(s, x + bw - 60, by + bh / 2, 20);
        }
    }
    if (tr_zone_ == 0 && tr_open_[0] >= 0) draw_footer(s, {{0, tr("Choisir la source")}, {2, tr("Ajouter un service")}, {3, tr("Inverser")}, {-1, tr("Options : actions")}, {1, tr("Refermer")}});
    else if (tr_zone_ == 0) draw_footer(s, {{0, tr("Ouvrir / choisir")}, {2, tr("Ajouter un service")}, {3, tr("Inverser")}, {-1, tr("Options : actions")}});
    else if (tr_zone_ == 1) draw_footer(s, {{0, tr_open_[1] >= 0 ? tr("Choisir la destination") : tr("Ouvrir / choisir")}, {2, tr("Ajouter un service")}, {-1, tr("Options : actions")}, {1, tr_open_[1] >= 0 ? tr("Refermer") : tr("Retour")}});
    else if (tr_zone_ == 2) draw_footer(s, {{0, tr_action_ == 3 ? tr("Ouvrir la synchronisation") : tr("Choisir les éléments")}, {3, tr("Inverser")}, {-1, tr("Options : actions")}, {1, tr("Retour")}});
    else draw_footer(s, {{0, tr("Ouvrir")}, {-1, tr("Options : actions")}, {1, tr("Retour")}});
}

void Ui::draw_tr_choice(Surface& s) {
    const auto devs = tr_devices();
    if (devs.empty()) return;
    const TrDevice& from = devs[static_cast<std::size_t>(std::min<int>(tr_from_, static_cast<int>(devs.size()) - 1))];
    const TrDevice& to = devs[static_cast<std::size_t>(std::min<int>(tr_to_, static_cast<int>(devs.size()) - 1))];
    if (from.kind == "ftp") { draw_tr_restore(s, from, to); return; }
    s.text(font_, margin, 112, trf("TRANSFERTS · %s → %s · %s", from.name.c_str(), to.name.c_str(), tr(actions[tr_action_].name)), small, color::accent);
    s.text(font_, margin, 140, tr_action_ == 2 ? tr("Quels jeux compresser") : tr("Quoi transférer"), title, color::text);
    // Catégories
    int x = margin;
    const int py = 222;
    for (int i = 0; i < cat_count; ++i) {
        if (tr_action_ == 2 && i) break;
        int count = 0;
        for (const auto& it : i == 4 ? tr_pkgs_ : snap_->items) if (it.kind == cats[i].kind) ++count;
        if (i == 4) for (const auto& it : snap_->items) if (it.image_type == native_type) ++count;  // jeux installés (.pkg)
        char b[64];
        std::snprintf(b, sizeof b, "%s · %d", tr(cats[i].name), count);
        const int w = Surface::measure(b, body) + 40;
        const bool on = tr_cat_ == i, focus = tr_zone_ == 0 && tr_pill_ == i;
        pill(s, x, py + 2, w, 44, b, on);
        if (focus) s.outline(x - 4, py - 2, w + 8, 52, color::accent, 26, 3);
        x += w + 14;
    }
    {
        const char* all = tr("Tout cocher");
        const int w = Surface::measure(all, body) + 40;
        const bool focus = tr_zone_ == 0 && tr_pill_ == (tr_action_ == 2 ? 1 : cat_count);
        s.rect(x, py, w, 48, color::panel, 24);
        s.outline(x, py, w, 48, focus ? color::accent : color::line, 24, focus ? 3 : 1);
        s.text(font_, x + 20, py + 11, all, body, color::text);
    }
    // Liste
    const auto items = tr_items();
    const int lx = margin, lw = 1130, ly = 300, rh = 92, vis = 6;
    tr_row_ = std::min(tr_row_, std::max(0, static_cast<int>(items.size()) - 1));
    if (tr_row_ < tr_top_) tr_top_ = tr_row_;
    if (tr_row_ >= tr_top_ + vis) tr_top_ = tr_row_ - vis + 1;
    if (items.empty()) {
        s.rect(lx, ly, lw, 180, color::panel, 20);
        s.text(font_, lx + 32, ly + 40, from.kind == "switch" || from.kind == "ftp" ? tr("Le contenu de cet appareil se choisit dans sa synchronisation (Transferts › Synchroniser).") : tr("Rien de ce type sur cet appareil."), body, color::muted, lw - 64);
        s.text(font_, lx + 32, ly + 96, tr("≡ Parcourir les fichiers du disque pour choisir n'importe quels fichiers."), small, color::accent, lw - 64);
    }
    for (int i = tr_top_; i < static_cast<int>(items.size()) && i < tr_top_ + vis; ++i) {
        const Item& it = *items[static_cast<std::size_t>(i)];
        const int y = ly + (i - tr_top_) * (rh + 10);
        const bool focus = tr_zone_ == 1 && tr_row_ == i, on = tr_sel_.count(it.key) > 0;
        s.rect(lx, y, lw, rh, focus ? color::panel2 : color::panel, 18);
        s.outline(lx, y, lw, rh, focus ? color::accent : on ? color::accent2 : color::line, 18, focus ? 3 : 1);
        s.rect(lx + 22, y + (rh - 32) / 2, 32, 32, on ? color::accent2 : rgb(34, 52, 77), 8);
        if (on) for (int d = 0; d < 9; ++d) { s.rect(lx + 28 + d, y + rh / 2 + d / 2 - 2, 4, 4, color::text, 2); }
        if (on) for (int d = 0; d < 13; ++d) { s.rect(lx + 34 + d, y + rh / 2 + 2 - d, 4, 4, color::text, 2); }
        cover(s, it, lx + 74, y + 10, rh - 20, false);
        const int tx = lx + 74 + rh, tw = lw - (tx - lx) - 170;
        s.text(font_, tx, y + 14, it.title, body, color::text, tw);
        std::string place = "?";
        for (const auto& p : snap_->places) if (p.id == it.place) place = p.type == "internal" ? std::string(tr("Interne")) : p.label;
        std::string sub;
        const auto img = tr_images_.find(it.key);
        if (img != tr_images_.end()) {  // le moteur sait comment et où vit le jeu
            const Json& g = img->second;
            const std::string st = g["storage"].as_string(), ct = g["container"].as_string();
            std::string disk = g["disk"]["label"].as_string();
            if (disk == "internal" || g["disk"]["id"].as_string() == "internal") disk = tr("Interne");
            sub = (disk.empty() ? place : disk) + " · " +
                  (st == "native" ? std::string(tr("installé (natif)")) : st == "image" ? trf("image .%s", ct.c_str()) : std::string(tr("dossier")));
            if (ct == "ffpfsc") sub += std::string(" · ") + tr("déjà compressée");
            else if (st == "folder" && it.kind == "game_ps5") sub += std::string(" · ") + tr("compressible");
            if (g["running"].as_bool()) sub += std::string(" · ") + tr("en cours de jeu");
            else if (g["mounted"].as_bool()) sub += std::string(" · ") + tr("monté");
        } else {
            sub = place;
            if (!it.image_type.empty()) sub += " · " + std::string(tr(it.image_type.c_str()));
        }
        s.text(font_, tx, y + 50, sub, small, color::muted, tw);
        const std::string sz = size_text(item_bytes(it, tr_saves_));
        s.text(font_, lx + lw - 24 - Surface::measure(sz, body), y + 30, sz, body, color::text);
    }
    if (static_cast<int>(items.size()) > vis) {  // barre de défilement
        const int track = vis * (rh + 10) - 10, bar = std::max(40, track * vis / static_cast<int>(items.size()));
        const int by = ly + (track - bar) * tr_top_ / std::max(1, static_cast<int>(items.size()) - vis);
        s.rect(lx + lw + 10, ly, 6, track, rgb(255, 255, 255, 20), 3);
        s.rect(lx + lw + 10, by, 6, bar, color::accent, 3);
    }
    // Options
    const int ox = lx + lw + 40, ow = 1920 - margin - ox;
    s.text(font_, ox, ly - 34, tr("OPTIONS"), small, color::accent);
    struct Opt { std::string name, text; bool on; };
    const char* lvl = tr_pkg_level_ == 0 ? N_("Sans compression (le plus sûr)") : tr_pkg_level_ == 2 ? N_("Plus petit (plus lent)") : N_("Rapide (conseillé)");
    const std::string fmt = tr_format_ ? trf("Format : paquet .pkg (%s) — Triangle pour changer", tr(lvl)) : std::string(tr("Format : image .ffpfsc — Triangle pour changer"));
    const Opt opts[] = {{tr_action_ == 2 ? tr("Compresser") : tr("Compresser avant l'envoi"), (tr_compress_ || tr_action_ == 2) ? fmt : std::string(tr("dossiers PS5 → image .ffpfsc")), tr_compress_ || tr_action_ == 2},
                        {tr("Avec les sauvegardes"), tr("les sauvegardes du jeu suivent"), tr_saves_},
                        {tr_verify_ ? tr("Vérification complète") : tr("Vérification rapide"), tr_verify_ ? tr("SHA-256 de chaque fichier copié") : tr("présence et taille ; original gardé si déplacement"), tr_verify_}};
    for (int i = 0; i < 3; ++i) {
        const int y = ly + i * 112;
        const bool focus = tr_zone_ == 2 && tr_opt_ == i;
        s.rect(ox, y, ow, 100, focus ? color::panel2 : color::panel, 18);
        s.outline(ox, y, ow, 100, focus ? color::accent : color::line, 18, focus ? 3 : 1);
        s.text(font_, ox + 22, y + 18, opts[i].name, body, color::text, ow - 120);
        s.text(font_, ox + 22, y + 56, opts[i].text, small, color::muted, ow - 120);
        const int sx = ox + ow - 84, sy = y + 34;  // interrupteur
        s.rect(sx, sy, 60, 32, opts[i].on ? color::accent2 : rgb(34, 52, 77), 16);
        s.rect(opts[i].on ? sx + 32 : sx + 4, sy + 4, 24, 24, color::text, 12);
    }
    // Résumé et lancement
    std::uint64_t total = 0;
    int count = 0;
    for (const auto& it : snap_->items) if (tr_sel_.count(it.key)) { total += item_bytes(it, tr_saves_); ++count; }
    for (const auto& it : tr_pkgs_) if (tr_sel_.count(it.key)) { total += item_bytes(it, true); ++count; }
    const int sy = 922, sh = 76;
    s.rect(margin, sy - 12, 1920 - 2 * margin, sh + 4, rgb(11, 26, 46), 18);
    const std::string b = count > 1 ? trf("%d éléments · %s → %s", count, size_text(total).c_str(), to.name.c_str())
                                    : trf("%d élément · %s → %s", count, size_text(total).c_str(), to.name.c_str());
    s.text(font_, margin + 24, sy, b, body, color::text, 1100);
    std::string room = to.has_free ? trf("Place libre : %s", size_text(to.free).c_str()) : std::string(tr("Place libre vérifiée par le moteur avant de commencer"));
    const bool tight = to.has_free && total > to.free;
    if (tight) room = trf("Pas assez de place : %s libres", size_text(to.free).c_str());
    s.text(font_, margin + 24, sy + 34, room, small, tight ? color::bad : color::muted, 1100);
    const char* go = tr_action_ == 2 ? tr("Compresser") : tr("Lancer le transfert");
    const int gw = Surface::measure(go, body) + 80, gx = 1920 - margin - 24 - gw;
    const bool focus = tr_zone_ == 3;
    s.rect(gx, sy + 2, gw, 52, count && !tight ? color::accent2 : rgb(34, 52, 77), 26);
    if (focus) s.outline(gx - 4, sy - 2, gw + 8, 60, color::accent, 30, 3);
    s.text(font_, gx + 40, sy + 13, go, body, color::text);
    if (tr_zone_ == 1) draw_footer(s, {{0, tr("Cocher")}, {2, tr("Catégorie suivante")}, {-1, tr("Options : actions")}, {-1, tr("Bas : bouton Lancer")}, {1, tr("Retour")}});
    else if (tr_zone_ == 2 && tr_opt_ == 0 && (tr_compress_ || tr_action_ == 2)) draw_footer(s, {{0, tr_action_ == 2 ? tr("Format") : tr("Choisir")}, {3, tr("Format")}, {1, tr("Retour")}});
    else draw_footer(s, {{0, tr_zone_ == 3 ? tr("Lancer") : tr("Choisir")}, {1, tr("Retour")}});
}

// Gestionnaire des transferts (B14, maquette docs/maquettes/transferts-gestionnaire.html) : quatre onglets, □ pour passer
// de l'un à l'autre. En attente : dans l'ordre où ils partiront (« Passer en premier » d'abord). Rien de lourd ici : la
// liste vient de l'instantané déjà lu (snap_->tasks), filtrée à chaque image sans copie.
int Ui::tr_mgr_tab() const {
    if (tr_tab_ >= 0) return tr_tab_;
    bool run = false, wait = false;
    for (const auto& t : snap_->tasks) { if (t.state == "running" || t.state == "paused") run = true; else if (t.state == "queued") wait = true; }
    return run ? 0 : wait ? 1 : 2;
}

std::vector<const Task*> Ui::tr_mgr_list(int tab) const {
    std::vector<const Task*> v;
    for (const auto& t : snap_->tasks) {
        const bool in = tab == 0 ? (t.state == "running" || t.state == "paused") : tab == 1 ? t.state == "queued"
                      : tab == 2 ? (t.state == "done" || t.state == "cancelled") : t.state == "failed";
        if (in) v.push_back(&t);
    }
    if (tab == 1) std::stable_sort(v.begin(), v.end(), [](const Task* x, const Task* y) { return x->first > y->first; });
    if (tab >= 2) std::reverse(v.begin(), v.end());  // les plus récents en haut
    return v;
}

void Ui::draw_tr_progress(Surface& s) {
    const int tab = tr_mgr_tab();
    const auto list = tr_mgr_list(tab);
    int count[4] = {0, 0, 0, 0};
    for (const auto& t : snap_->tasks)
        ++count[t.state == "running" || t.state == "paused" ? 0 : t.state == "queued" ? 1 : t.state == "failed" ? 3 : 2];
    s.text(font_, margin, 112, tr("Transferts en cours"), title, color::text);
    s.text(font_, margin, 178, tr("Ils continuent même si l'app est fermée."), body, color::muted);
    {   // Onglets, à droite du titre (comme les vues de Sauvegarde complète).
        static const char* names[] = {N_("En cours (%d)"), N_("En attente (%d)"), N_("Terminés (%d)"), N_("Échecs (%d)")};
        std::string lab[4];
        int x = 1920 - margin;
        for (int i = 0; i < 4; ++i) { lab[i] = trf(names[i], count[i]); x -= Surface::measure(lab[i], body) + 40 + 12; }
        x += 12;
        for (int i = 0; i < 4; ++i) {
            const int w = Surface::measure(lab[i], body) + 40;
            const bool on = tab == i;
            pill(s, x, 126, w, 44, lab[i], on, !on && i == 3 && count[3] ? color::bad : 0);
            x += w + 12;
        }
    }
    tr_task_ = std::min(tr_task_, std::max(0, static_cast<int>(list.size()) - 1));
    const int w = 1920 - 2 * margin, h = 106, rows = 6;
    if (list.empty()) {
        static const char* none[] = {N_("Rien ne tourne en ce moment."), N_("Rien en attente."), N_("Aucun transfert terminé."), N_("Aucun échec.")};
        s.rect(margin, 250, w, 140, color::panel, 20);
        s.text(font_, margin + 32, 300, tr(none[tab]), body, color::muted);
    }
    const int top = std::max(0, tr_task_ - (rows - 1));
    for (int i = top; i < static_cast<int>(list.size()) && i < top + rows; ++i) {
        const Task& t = *list[static_cast<std::size_t>(i)];
        const int y = 240 + (i - top) * (h + 12);
        const bool focus = tr_task_ == i;
        s.rect(margin, y, w, h, focus ? color::panel2 : color::panel, 18);
        s.outline(margin, y, w, h, focus ? color::accent : color::line, 18, focus ? 3 : 1);
        const Item* it = nullptr;
        for (const auto& x : snap_->items) if (x.key == t.item) it = &x;
        int tx = margin + 24;
        if (tab == 1) { const std::string n = std::to_string(i + 1) + "."; s.text(font_, tx, y + 32, n, large, color::muted); tx += 64; }
        if (it) { cover(s, *it, tx, y + 13, h - 26, false); tx += h; }
        s.text(font_, tx, y + 14, t.title.empty() ? std::string(task_kind(t.type)) : t.title, body, color::text, 900);
        const bool ph = t.state == "running" && t.phase_fraction() >= 0;  // vérification : sa propre barre
        std::string sub = std::string(task_kind(t.type)) + " · " + (ph ? t.phase_text() : t.state == "running" && !t.step.empty() ? t.step : std::string(state_name(t.state)));
        if (t.state == "queued" && t.first) sub += " · " + std::string(tr("passe en premier"));
        if (!t.error.empty()) sub += " · " + t.error;
        s.text(font_, tx, y + 48, sub, small, t.state == "failed" ? color::bad : color::muted, 900);
        const int px = margin + w - 560, pw = 400;
        if (ph) {
            const double f = t.phase_fraction();
            s.rect(px, y + 30, pw, 10, rgb(255, 255, 255, 26), 5);
            s.rect(px, y + 30, std::max(10, static_cast<int>(pw * f)), 10, color::ok, 5);
            std::string line = t.phase_text() + " · " + size_text(static_cast<std::uint64_t>(f * static_cast<double>(t.phase_total))) + " / " + size_text(t.phase_total);
            if (t.files_total > 1) line += " · " + trf("%d/%d fichiers", static_cast<int>(t.files_done), static_cast<int>(t.files_total));
            s.text(font_, px, y + 54, line, small, color::muted, 540);
        } else if (t.total) {
            const double f = std::min(1.0, static_cast<double>(t.done) / static_cast<double>(t.total));
            s.rect(px, y + 30, pw, 10, rgb(255, 255, 255, 26), 5);
            s.rect(px, y + 30, std::max(10, static_cast<int>(pw * f)), 10, t.state == "done" ? color::ok : color::accent2, 5);
            char p[160];
            std::string tail;
            if (t.state == "running" && t.speed > 0) tail = trf(" · %s/s · reste %s", size_text(static_cast<std::uint64_t>(t.speed)).c_str(), duration_text(static_cast<double>(t.total - std::min(t.done, t.total)) / t.speed).c_str());
            std::snprintf(p, sizeof p, "%d %% · %s / %s%s", static_cast<int>(f * 100), size_text(t.done).c_str(), size_text(t.total).c_str(), tail.c_str());
            s.text(font_, px, y + 54, t.type == "install_job" ? install_job_line(t) : std::string(p), small, color::muted, 540);
        }
        if (t.state == "running") spinner(s, margin + w - 60, y + h / 2, 18);
    }
    if (static_cast<int>(list.size()) > rows) s.text(font_, margin, 240 + rows * (h + 12) + 4, trf("%d en tout : Haut / bas pour les voir", static_cast<int>(list.size())), small, color::muted);
    // Charte : ✕ l'action de la ligne, △ Passer en premier, □ onglet suivant, ≡ Actions, ○ Retour.
    const Task* cur = tr_task_ < static_cast<int>(list.size()) ? list[static_cast<std::size_t>(tr_task_)] : nullptr;
    const char* x = !cur ? nullptr : cur->state == "paused" ? tr("Reprendre") : cur->state == "running" || cur->state == "queued" ? tr("Pause")
                  : cur->state == "failed" || cur->state == "cancelled" ? tr("Refaire") : tr("Détails");
    if (x && cur->state == "queued") draw_footer(s, {{0, x}, {3, tr("Passer en premier")}, {2, tr("Onglet suivant")}, {-1, tr("Options : actions")}, {1, tr("Retour")}});
    else if (x) draw_footer(s, {{0, x}, {2, tr("Onglet suivant")}, {-1, tr("Options : actions")}, {1, tr("Retour")}});
    else draw_footer(s, {{2, tr("Onglet suivant")}, {-1, tr("Options : actions")}, {1, tr("Retour")}});
}

// ≡ Actions du gestionnaire : d'abord la ligne choisie, puis toute la liste.
void Ui::tr_mgr_menu(const Task* cur) {
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    if (cur && (cur->type == "files_copy" || cur->type == "files_move") && (cur->state == "cancelled" || cur->state == "failed")) {
        const Task t = *cur;
        acts.push_back({tr("Que faire de cette copie ?…"), [this, t] { files_task_menu(t); }});
    }
    if (cur && cur->state == "running" && cur->phase == "verify") { const Task t = *cur; acts.push_back({tr("Vérification…"), [this, t] { verify_menu(t); }}); }
    if (cur) { const Task t = *cur; acts.push_back({tr("Détails"), [this, t] { task_details(t); }}); }
    if (cur && (cur->state == "failed" || cur->state == "paused")) { const std::string id = cur->id; acts.push_back({cur->state == "failed" ? tr("Refaire") : tr("Reprendre"), [this, id] { model_.command("POST", "/api/v2/tasks/" + id + "/resume", "{}"); }}); }
    if (cur && active(cur->state)) {
        const std::string id = cur->id, name = cur->title;
        acts.push_back({tr("Annuler la tâche…"), [this, id, name] {
            open_actions(trf("Arrêter « %s » ?", name.c_str()), {
                {tr("Oui, arrêter la tâche"), [this, id] { model_.command("POST", "/api/v2/tasks/" + id + "/cancel", "{}"); post_toast(tr("Tâche arrêtée")); }},
                {tr("Non, continuer"), [] {}},
            });
            popup_note_ = tr("Ce qui est déjà copié reste vérifié ; la tâche pourra être relancée.");
        }});
    }
    if (cur && !active(cur->state)) { const std::string id = cur->id; acts.push_back({tr("Retirer de la liste"), [this, id] { model_.command("POST", "/api/v2/tasks/" + id + "/remove", "{}"); }}); }
    std::vector<std::string> to_pause, to_resume;
    int finished = 0;
    for (const auto& t : snap_->tasks) {
        if (t.state == "running" || t.state == "queued") to_pause.push_back(t.id);
        else if (t.state == "paused") to_resume.push_back(t.id);
        else if (!active(t.state)) ++finished;
    }
    if (!to_pause.empty()) acts.push_back({trf("Tout mettre en pause (%d)", static_cast<int>(to_pause.size())), [this, to_pause] {
        for (const auto& id : to_pause) model_.command("POST", "/api/v2/tasks/" + id + "/pause", "{}");
        post_toast(tr("Transferts en pause"));
    }});
    if (!to_resume.empty()) acts.push_back({trf("Tout reprendre (%d)", static_cast<int>(to_resume.size())), [this, to_resume] {
        for (const auto& id : to_resume) model_.command("POST", "/api/v2/tasks/" + id + "/resume", "{}");
        post_toast(tr("Transferts repris"));
    }});
    if (finished) acts.push_back({trf("Vider les terminés (%d)", finished), [this, finished] {
        open_actions(tr("Vider les transferts terminés ?"), {
            {trf("Oui, retirer les %d terminés de la liste", finished), [this] {
                for (const char* st : {"done", "failed", "cancelled"})
                    model_.command("POST", "/api/v2/tasks/clear", std::string("{\"state\":\"") + st + "\"}", [this](const std::string& e, const std::string&) { if (!e.empty()) post_toast(e); });
                post_toast(tr("Transferts terminés retirés de la liste"));
                tr_task_ = 0;
            }},
            {tr("Annuler"), [] {}},
        });
        popup_note_ = tr("Seulement la liste : rien n'est retiré des disques. Les transferts en cours ne sont pas touchés.");
    }});
    if (!acts.empty()) open_actions(cur ? cur->title : std::string(tr("Transferts")), std::move(acts));
}

void Ui::draw_tr_full(Surface& s) {
    if (!tr_full_loading_ && (!tr_full_loaded_ || now_ - tr_full_loaded_ > (tr_full_info_["computing"].as_bool() || !tr_full_info_.is_object() ? 3000u : 60000u))) {
        tr_full_loading_ = true;
        if (!tr_full_loaded_)  // 29/11 : les listes à cocher calculées d'avance (sinon le premier ✕ tombait sur « calcul en cours »)
            for (const char* c : {"images", "homebrew", "saves", "captures", "accounts"})
                model_.command("GET", std::string("/api/v2/fullbackup/details?cat=") + c, "", [](const std::string&, const std::string&) {});
        tr_full_loaded_ = now_;
        model_.command("GET", "/api/v2/fullbackup", "", [this](const std::string& e, const std::string& body) {
            Json j;
            if (!e.empty() || !Json::parse(body, j)) j = Json::object();
            std::lock_guard<std::mutex> l(async_mu_);
            pending_full_info_ = std::move(j);
            has_pending_full_info_ = true;
        });
    }
    // B22 : le fil d'Ariane suit le chemin (ouvert depuis Sauvegardes : ○ y ramène)
    s.text(font_, margin, 112, tab_ == backups ? tr("SAUVEGARDES · SAUVEGARDE COMPLÈTE") : tr("TRANSFERTS · SAUVEGARDE COMPLÈTE"), small, color::accent);
    s.text(font_, margin, 140, tr("Tout ce qui est à vous sur cette PS5"), title, color::text);
    s.text(font_, margin, 206, tr("Cochez ce que vous voulez garder. Après une remise à zéro, rouvrez l'app : tout revient dans le bon ordre."), body, color::muted);
    static const char* modes[] = {N_("Sauvegarder"), N_("Restaurer"), N_("Vers une autre PS5")};
    int mx = margin + 3 * 12;
    for (int i = 0; i < 3; ++i) mx += Surface::measure(tr(modes[i]), body) + 40;
    for (int i = 2; i >= 0; --i) {
        const int w = Surface::measure(tr(modes[i]), body) + 40;
        mx -= w;
        const bool on = tr_full_mode_ == i, focus = tr_zone_ == 0 && on;
        pill(s, mx, 270, w, 44, tr(modes[i]), on);
        if (focus) s.outline(mx - 4, 266, w + 8, 52, color::accent, 26, 3);
        mx -= 12;
    }
    if (tr_full_mode_ == 1) { draw_tr_full_restore(s); return; }
    const int gap = 18, cw = (1920 - 2 * margin - gap) / 2, ch = 96, y0 = 340;
    std::uint64_t total = 0;
    int checked = 0;
    for (int i = 0; i < full_count; ++i) {
        const FullCat& c = full_cats[i];
        const int x = margin + (i % 2) * (cw + gap), y = y0 + (i / 2) * (ch + 14);
        const bool on = !tr_full_off_.count(i), focus = tr_zone_ == 1 && tr_full_ == i;
        const Json& info = tr_full_info_["categories"][c.id];
        const bool known = info.is_object();
        if (on && known) {
            std::uint64_t b = static_cast<std::uint64_t>(info["bytes"].as_int());
            for (const auto& [p, sz] : tr_full_excl_) {  // B21 : ce qui est décoché, catégorie par catégorie
                const bool mine = std::string(c.id) == "homebrew" ? p[0] == '/' : p.rfind(std::string(c.id) + ":", 0) == 0;
                if (mine) b -= std::min(b, sz);
            }
            total += b;
        }
        if (on) ++checked;
        s.rect(x, y, cw, ch, focus ? color::panel2 : color::panel, 18);
        s.outline(x, y, cw, ch, focus ? color::accent : color::line, 18, focus ? 3 : 1);
        s.rect(x + 24, y + (ch - 34) / 2, 34, 34, on ? color::accent2 : rgb(34, 52, 77), 9);
        if (on) {
            for (int d = 0; d < 9; ++d) s.rect(x + 30 + d, y + ch / 2 + d / 2 - 2, 4, 4, color::text, 2);
            for (int d = 0; d < 13; ++d) s.rect(x + 36 + d, y + ch / 2 + 2 - d, 4, 4, color::text, 2);
        }
        s.text(font_, x + 84, y + 14, tr(c.name), large, color::text, cw - 220);
        std::string detail = known && !info["detail"].as_string().empty() ? info["detail"].as_string() : std::string(tr(c.text));
        if (known && std::string(c.id) == "images" && info["where"].is_object()) {  // B20 : tous les jeux, le vrai total par endroit
            const Json& w = info["where"];
            detail = trf("%d jeu(x) · interne %s · disques externes %s · installés par la console %s · paquets .pkg %s", static_cast<int>(info["count"].as_int()),
                         size_text(static_cast<std::uint64_t>(w["internal"].as_int())).c_str(), size_text(static_cast<std::uint64_t>(w["usb"].as_int())).c_str(),
                         size_text(static_cast<std::uint64_t>(w["installed"].as_int())).c_str(), size_text(static_cast<std::uint64_t>(w["pkg"].as_int())).c_str());
        }
        int n_out = 0;  // B21 : décochés dans cette catégorie
        for (const auto& [p, sz] : tr_full_excl_) n_out += std::string(c.id) == "homebrew" ? p[0] == '/' : p.rfind(std::string(c.id) + ":", 0) == 0;
        if (known && n_out) detail = trf("%d élément(s) décoché(s)", n_out) + " · " + detail;
        else if (known && info["big"].size())  // le plus gros dossier : Détails pour l'écarter
            detail += " · " + trf("le plus gros : %s (%s)", info["big"][0]["id"].as_string().c_str(), size_text(static_cast<std::uint64_t>(info["big"][0]["bytes"].as_int())).c_str());
        if (known && info["secrets"].as_int())  // jetons, mots de passe : jamais copiés, à ressaisir
            detail += " · " + trf("%d identifiant(s) non copié(s)", static_cast<int>(info["secrets"].as_int()));
        s.text(font_, x + 84, y + 56, detail, small, c.expert ? color::warn : color::muted, cw - 260);
        std::string sz = known ? size_text(static_cast<std::uint64_t>(info["bytes"].as_int())) : std::string("…");
        s.text(font_, x + cw - 28 - Surface::measure(sz, body), y + 32, sz, body, color::text);
        if (!known || tr_full_info_["computing"].as_bool()) spinner(s, x + cw - 120, y + ch / 2, 14);
    }
    // Barre du bas : résumé, destination, lancement.
    const auto devs = tr_devices();
    const std::string dest = tr_to_ < static_cast<int>(devs.size()) ? devs[static_cast<std::size_t>(tr_to_)].name : std::string("?");
    const int by = 788, bw = 1920 - 2 * margin, bh = 110;
    s.rect(margin, by, bw, bh, rgb(11, 26, 46), 20);
    const std::string b = checked > 1 ? trf("%d catégories · %s → %s / PBC Backup / Cette PS5", checked, total ? size_text(total).c_str() : tr("taille en calcul"), dest.c_str())
                                      : trf("%d catégorie · %s → %s / PBC Backup / Cette PS5", checked, total ? size_text(total).c_str() : tr("taille en calcul"), dest.c_str());
    s.text(font_, margin + 28, by + 22, b, body, color::text, bw - 700);
    {   // place libre et durée estimée (vitesse mesurée vers cette destination, sinon une valeur prudente)
        const TrDevice* dv = tr_to_ < static_cast<int>(devs.size()) ? &devs[static_cast<std::size_t>(tr_to_)] : nullptr;
        const bool tight = dv && dv->has_free && total > dv->free;
        double bps = dv ? tr_full_info_["speeds"][dv->id].as_number() : 0;
        if (bps < 1e5) bps = 30e6;
        std::string l2 = tight ? trf("Pas assez de place : %s libres", size_text(dv->free).c_str()) : std::string(tr_full_info_["vault"].as_bool() ? tr("Avec le coffre : connexions gardées.") : tr_full_info_.has("vault") ? tr("Sans coffre : connexions pas gardées.") : "") + " " + tr("Une seule sauvegarde datée, vérifiée fichier par fichier.");
        if (!tight && total) l2 = trf("≈ %s", duration_text(static_cast<double>(total) / bps).c_str()) + (dv && dv->has_free ? " · " + trf("%s libres", size_text(dv->free).c_str()) : std::string()) + " · " + l2;
        s.text(font_, margin + 28, by + 62, l2, small, tight ? color::warn : color::muted, bw - 700);
    }
    const char* go = tr_full_mode_ == 0 ? tr("Tout sauvegarder") : tr_full_mode_ == 1 ? tr("Restaurer") : tr("Transférer");
    const int gw = Surface::measure(go, body) + 80, gx = margin + bw - 28 - gw;
    const char* pick = tr("Destination…");
    const int dw = Surface::measure(pick, body) + 60, dx = gx - 20 - dw;
    s.rect(dx, by + 29, dw, 52, color::panel2, 26);
    if (tr_zone_ == 2 && tr_opt_ == 0) s.outline(dx - 4, by + 25, dw + 8, 60, color::accent, 30, 3);
    s.text(font_, dx + 30, by + 41, pick, body, color::text);
    s.rect(gx, by + 29, gw, 52, color::accent2, 26);
    if (tr_zone_ == 2 && tr_opt_ == 1) s.outline(gx - 4, by + 25, gw + 8, 60, color::accent, 30, 3);
    s.text(font_, gx + 40, by + 41, go, body, color::text);
    const char* next_mode = tr(modes[(tr_full_mode_ + 1) % 3]);
    if (tr_zone_ == 1) draw_footer(s, {{0, tr("Cocher / décocher")}, {3, go}, {2, next_mode}, {-1, tr("Options : actions")}, {1, tr("Retour")}});
    else if (tr_zone_ == 2) draw_footer(s, {{0, tr("Choisir")}, {3, go}, {2, next_mode}, {1, tr("Retour")}});
    else draw_footer(s, {{0, tr("Choisir")}, {2, next_mode}, {1, tr("Retour")}});
}

// ---- Depuis un NAS : choisir des sauvegardes et les remettre sur la PS5 --------------------------

void Ui::draw_tr_restore(Surface& s, const TrDevice& from, const TrDevice& to) {
    load_tr_backups(from.id);
    const bool here = to.kind == "ps5";  // « Cette PS5 » : chaque fichier retourne à sa place d'origine
    s.text(font_, margin, 112, trf("TRANSFERTS · %s → %s · Restaurer", from.name.c_str(), to.name.c_str()), small, color::accent);
    s.text(font_, margin, 140, tr("Quoi remettre sur la PS5"), title, color::text);
    const auto rows = tr_backup_rows();
    const Json& list = tr_backups_["backups"];
    const int lx = margin, lw = 1130, ly = 230, rh = 92, vis = 7;
    tr_row_ = std::min(tr_row_, std::max(0, static_cast<int>(rows.size()) - 1));
    if (tr_row_ < tr_top_) tr_top_ = tr_row_;
    if (tr_row_ >= tr_top_ + vis) tr_top_ = tr_row_ - vis + 1;
    if (rows.empty()) {
        s.rect(lx, ly, lw, 180, color::panel, 20);
        if (tr_backups_loading_) { spinner(s, lx + 60, ly + 90, 22); s.text(font_, lx + 110, ly + 76, tr("Lecture des sauvegardes du NAS…"), body, color::muted); }
        else {
            const std::string err = tr_backups_["error"].as_string();
            s.text(font_, lx + 32, ly + 50, err.empty() ? tr("Aucune sauvegarde sur cet appareil pour l'instant.") : trf("NAS injoignable : %s", err.c_str()), body, err.empty() ? color::muted : color::bad, lw - 64);
            if (!err.empty()) s.text(font_, lx + 32, ly + 96, tr("Vérifiez qu'il est allumé et que la PS5 peut le joindre (réseau, pare-feu)."), small, color::muted, lw - 64);
        }
    }
    for (int r = tr_top_; r < static_cast<int>(rows.size()) && r < tr_top_ + vis; ++r) {
        const Json& b = list[rows[static_cast<std::size_t>(r)]];
        const int y = ly + (r - tr_top_) * (rh + 10);
        const bool focus = tr_zone_ == 1 && tr_row_ == r, on = tr_sel_.count("bk:" + b["bundle"].as_string()) > 0;
        s.rect(lx, y, lw, rh, focus ? color::panel2 : color::panel, 18);
        s.outline(lx, y, lw, rh, focus ? color::accent : on ? color::accent2 : color::line, 18, focus ? 3 : 1);
        s.rect(lx + 22, y + (rh - 32) / 2, 32, 32, on ? color::accent2 : rgb(34, 52, 77), 8);
        if (on) {
            for (int d = 0; d < 9; ++d) s.rect(lx + 28 + d, y + rh / 2 + d / 2 - 2, 4, 4, color::text, 2);
            for (int d = 0; d < 13; ++d) s.rect(lx + 34 + d, y + rh / 2 + 2 - d, 4, 4, color::text, 2);
        }
        const Item* it = nullptr;
        for (const auto& i : snap_->items) if (i.key == b["key"].as_string()) it = &i;
        int tx = lx + 74;
        if (it) { cover(s, *it, tx, y + 10, rh - 20, false); tx += rh; }
        s.text(font_, tx, y + 14, b["title"].as_string(), body, color::text, lw - (tx - lx) - 170);
        std::string parts;
        for (const auto& p : b["parts"].items()) { if (!parts.empty()) parts += ", "; parts += part_name(p.as_string()); }
        s.text(font_, tx, y + 50, b["created"].as_string().substr(0, 16) + " · " + parts, small, color::muted, lw - (tx - lx) - 170);
        const std::string sz = size_text(static_cast<std::uint64_t>(b["bytes"].as_int()));
        s.text(font_, lx + lw - 24 - Surface::measure(sz, body), y + 30, sz, body, color::text);
    }
    // À droite : où ça va, et ce qui se passe.
    const int ox = lx + lw + 40, ow = 1920 - margin - ox;
    s.text(font_, ox, ly - 34, tr("OÙ ÇA VA"), small, color::accent);
    s.rect(ox, ly, ow, 300, color::panel, 18);
    s.text(font_, ox + 22, ly + 20, here ? tr("À sa place d'origine") : tr("Dans un dossier du disque"), body, color::text, ow - 44);
    s.text(font_, ox + 22, ly + 60, here ? tr("Jeu, mises à jour, applis : chaque fichier revient où il était, inscription comprise. Rien n'est écrasé.")
                                         : trf("Copié dans « PBC Restaurés » sur %s : les fichiers, sans inscription du jeu.", to.name.c_str()),
           small, color::muted, ow - 44);
    s.text(font_, ox + 22, ly + 170, tr("Les sauvegardes de jeu (saves) se remettent sur un compte depuis l'onglet Parties."), small, color::warn, ow - 44);
    // Résumé et lancement
    std::uint64_t total = 0;
    int count = 0;
    for (const auto i : rows) if (tr_sel_.count("bk:" + list[i]["bundle"].as_string())) { total += static_cast<std::uint64_t>(list[i]["bytes"].as_int()); ++count; }
    const int sy = 922;
    s.rect(margin, sy - 12, 1920 - 2 * margin, 80, rgb(11, 26, 46), 18);
    const std::string b = count > 1 ? trf("%d sauvegardes · %s → %s", count, size_text(total).c_str(), to.name.c_str())
                                    : trf("%d sauvegarde · %s → %s", count, size_text(total).c_str(), to.name.c_str());
    s.text(font_, margin + 24, sy, b, body, color::text, 1100);
    s.text(font_, margin + 24, sy + 34, tr("Chaque fichier est vérifié à l'arrivée (empreinte)."), small, color::muted, 1100);
    const char* go = tr("Restaurer");
    const int gw = Surface::measure(go, body) + 80, gx = 1920 - margin - 24 - gw;
    s.rect(gx, sy + 2, gw, 52, count ? color::accent2 : rgb(34, 52, 77), 26);
    if (tr_zone_ == 3) s.outline(gx - 4, sy - 2, gw + 8, 60, color::accent, 30, 3);
    s.text(font_, gx + 40, sy + 13, go, body, color::text);
    draw_footer(s, {{0, tr_zone_ == 3 ? tr("Restaurer") : tr("Cocher")}, {-1, tr("Bas : bouton Lancer")}, {1, tr("Retour")}});
}

void Ui::input_tr_restore(std::uint32_t k) {
    const auto rows = tr_backup_rows();
    const int count = static_cast<int>(rows.size());
    if (k & key::circle) { if (tr_zone_ == 3) tr_zone_ = 1; else { tr_screen_ = 0; tr_zone_ = 2; } return; }
    if (tr_zone_ == 3) {
        if (k & key::up) tr_zone_ = 1;
        if (k & key::cross) tr_restore_launch();
        return;
    }
    tr_zone_ = 1;
    if (k & key::up) tr_row_ = std::max(0, tr_row_ - 1);
    if (k & key::down) { if (tr_row_ + 1 < count) ++tr_row_; else tr_zone_ = 3; }
    if ((k & (key::cross | key::square)) && tr_row_ < count) {
        const std::string key = "bk:" + tr_backups_["backups"][rows[static_cast<std::size_t>(tr_row_)]]["bundle"].as_string();
        if (!tr_sel_.erase(key)) tr_sel_.insert(key);
    }
}

void Ui::tr_restore_launch() {
    const auto devs = tr_devices();
    if (tr_from_ >= static_cast<int>(devs.size()) || tr_to_ >= static_cast<int>(devs.size())) return;
    const TrDevice& from = devs[static_cast<std::size_t>(tr_from_)];
    const TrDevice& to = devs[static_cast<std::size_t>(tr_to_)];
    const Json& list = tr_backups_["backups"];
    int queued = 0, saves_only = 0;
    for (const auto i : tr_backup_rows()) {
        const Json& b = list[i];
        if (!tr_sel_.count("bk:" + b["bundle"].as_string())) continue;
        std::string parts = "[";
        for (const auto& p : b["parts"].items()) {
            if (p.as_string() == "save") continue;  // les saves passent par un compte (onglet Sauvegardes)
            if (parts.size() > 1) parts += ",";
            parts += json_str(p.as_string());
        }
        parts += "]";
        if (parts == "[]") { ++saves_only; continue; }
        std::string target;
        if (to.kind != "ps5") {
            std::string mount = "/data";
            for (const auto& p : snap_->places) if (p.id == to.id) mount = p.type == "internal" ? std::string("/data") : p.mount;
            target = mount + "/PBC Restaurés/" + b["title"].as_string();
        }
        model_.command("POST", "/api/v2/tasks", "{\"type\":\"restore\",\"place\":" + json_str(from.id) + ",\"bundle\":" + json_str(b["bundle"].as_string()) +
                       ",\"parts\":" + parts + ",\"target\":" + json_str(target) + ",\"overwrite\":false}",
                       [this](const std::string& e, const std::string&) { if (!e.empty()) post_toast(e); });
        ++queued;
    }
    if (!queued && !saves_only) { toast(tr("Cochez au moins une sauvegarde.")); return; }
    tr_sel_.clear();
    tr_screen_ = 2; tr_tab_ = -1;
    tr_task_ = 0;
    if (saves_only) toast(queued ? tr("Restaurations lancées ; les saves seules se remettent depuis l'onglet Parties.") : tr("Ce sont des saves : remettez-les sur un compte depuis l'onglet Parties."));
    else toast(queued > 1 ? tr("Restaurations ajoutées à la file") : tr("Restauration ajoutée à la file"));
}

// ---- Entrées --------------------------------------------------------------------------------

void Ui::tr_launch() {
    const auto devs = tr_devices();
    if (tr_to_ >= static_cast<int>(devs.size())) return;
    const TrDevice& to = devs[static_cast<std::size_t>(tr_to_)];
    std::vector<std::string> keys(tr_sel_.begin(), tr_sel_.end());
    if (keys.empty()) { toast(tr("Cochez au moins un élément.")); return; }
    static const char* modes[] = {"copy", "move"};
    int natives = 0;
    std::vector<std::pair<std::string, std::string>> moving;  // Déplacer des jeux installés : numéro, titre (une confirmation pour tous)
    for (const auto& key : keys) {
        // Jeu installé par la console depuis un .pkg : il part en paquet « Titre [ID].pkg » (copie seulement, jamais retiré).
        const Item* native = nullptr;
        for (const auto& it : snap_->items) if (it.key == key && it.image_type == native_type) native = &it;
        if (key.rfind("pkg:", 0) == 0) {  // un paquet .pkg d'un disque
            const std::string path = key.substr(4);
            if (tr_action_ == 2) { toast(tr("Un paquet .pkg est déjà compressé : copiez-le ou déplacez-le.")); continue; }
            if (to.kind == "ps5") { toast(tr("Choisissez un disque précis, le NAS, le nuage ou une autre PS5.")); continue; }
            Json b = Json::object();
            if (to.kind == "internal" || to.kind == "usb") {  // un disque d'ici : copie (ou déplacement) vérifiée
                std::string mount;
                for (const auto& p : snap_->places) if (p.id == to.id) mount = p.mount;
                b.set("type", "transfer"); b.set("source", path); b.set("target_dir", (mount == "/user" ? std::string("/data") : mount) + "/homebrew");
                b.set("mode", tr_action_ == 1 ? "move" : "copy");
                model_.command("POST", "/api/v2/tasks", b.dump(), [this](const std::string& e, const std::string&) { if (!e.empty()) post_toast(e); });
            } else {  // NAS, nuage, autre PS5 : copie vérifiée, l'original reste
                b.set("path", path); b.set("place", to.id);
                model_.command("POST", "/api/v2/packages/send", b.dump(), [this](const std::string& e, const std::string&) { if (!e.empty()) post_toast(e); });
            }
            ++natives;
            pk_at_ = 0;
            continue;
        }
        if (native) {
            if (tr_action_ == 2) { toast(tr("Jeu installé par la console : il ne se compresse pas, il se copie en paquet .pkg.")); continue; }
            if (to.kind == "ps5") { toast(tr("Choisissez un disque précis, le NAS, le nuage ou une autre PS5.")); continue; }
            if (tr_action_ == 1) {  // Déplacer : copie vérifiée, puis désinstallé ici (confirmé une fois, plus bas)
                if (to.kind == "internal" || to.kind == "usb") { toast(tr("Pour changer de disque sur cette PS5 : Paramètres de la console › Stockage (elle déplace ses jeux elle-même).")); continue; }
                moving.push_back({native->title_id, native->title});
                continue;
            }
            Json b = Json::object();
            b.set("installed", native->title_id);  // son app.pkg : sur l'interne ou un stockage étendu, le moteur le trouve
            b.set("place", to.id);
            model_.command("POST", "/api/v2/packages/send", b.dump(), [this](const std::string& e, const std::string&) { if (!e.empty()) post_toast(e); });
            ++natives;
            continue;
        }
        std::string body;
        if ((to.kind == "ftp" || to.kind == "peer") && tr_action_ != 2)  // vers le NAS ou une autre PS5 : une sauvegarde vérifiée, rangée comme les autres
            body = "{\"type\":\"backup\",\"item\":" + json_str(key) + ",\"parts\":" + (tr_saves_ ? std::string("[]") : std::string("[\"game\",\"update\",\"dlc\",\"app\",\"state\",\"config\"]")) + ",\"place\":" + json_str(to.id) + "}";
        else if (tr_action_ == 2)
            body = "{\"type\":\"compress\",\"item\":" + json_str(key) + ",\"target\":" + json_str(to.id) + ",\"format\":\"" + (tr_format_ ? "pkg" : "ffpfsc") +
                   "\",\"pkg_level\":" + std::to_string(tr_pkg_level_) + "}";
        else
            body = "{\"type\":\"transfer\",\"mode\":\"" + std::string(modes[tr_action_ == 1 && !(tr_compress_ && tr_format_)]) + "\",\"item\":" + json_str(key) + ",\"to\":" + json_str(to.id) +
                   ",\"saves\":" + (tr_saves_ ? "true" : "false") + ",\"verify\":true,\"verify_mode\":" + std::string(tr_verify_ ? "\"full\"" : "\"quick\"") + ",\"compress\":" + (tr_compress_ ? "true" : "false") +
                   ",\"format\":\"" + (tr_format_ ? "pkg" : "ffpfsc") + "\",\"pkg_level\":" + std::to_string(tr_pkg_level_) + "}";
        model_.command("POST", "/api/v2/tasks", body, [this](const std::string& e, const std::string&) { if (!e.empty()) post_toast(e); });
    }
    tr_sel_.clear();
    tr_screen_ = 2; tr_tab_ = -1;
    tr_task_ = 0;
    if (!moving.empty()) {
        const bool peer = to.kind == "peer";
        const std::string what = moving.size() == 1 ? moving[0].second : trf("%d jeux installés", static_cast<int>(moving.size()));
        const std::string place = to.id;
        open_hold_confirm(trf("Déplacer %s vers %s ?", what.c_str(), to.name.c_str()),
                          std::string(peer ? tr("Copie vérifiée, installation là-bas, puis désinstallé ici.") : tr("Copie vérifiée du .pkg, puis désinstallé ici pour être installé ailleurs.")) + "\n" +
                              tr("Vos parties sont sauvegardées d'abord et restent sur la console. Si une étape échoue, rien n'est désinstallé."),
                          [this, moving, place, peer] {
            for (const auto& m : moving) {
                Json b = Json::object();
                b.set("installed", m.first);
                b.set("place", place);
                b.set("move", true);
                b.set("install", peer);
                b.set("confirm", "DESINSTALLER");
                model_.command("POST", "/api/v2/packages/send", b.dump(), [this](const std::string& e, const std::string&) {
                    post_toast(e.empty() ? std::string(tr("Déplacement lancé : suivez-le dans Tâches")) : e);
                });
            }
        }, tr("Maintenez Carré 5 secondes pour confirmer"));
        return;
    }
    if (natives) { toast(tr_action_ == 1 ? tr("Paquets .pkg : déplacés vers un disque ; vers le NAS, le nuage ou une autre PS5, copiés (l'original reste).")
                                          : tr("Paquets .pkg : copie vérifiée, l'original reste.")); return; }
    if (to.kind == "ftp" && tr_action_ == 1) { toast(tr("Vers le NAS : copie vérifiée, l'original reste sur la console.")); return; }
    if (to.kind == "peer") { toast(tr("Vers l'autre PS5 : copie vérifiée dans son « PBC Backup », l'original reste ici.")); return; }
    toast(keys.size() > 1 ? tr("Transferts ajoutés à la file") : tr("Transfert ajouté à la file"));
}

void Ui::input_transfers(std::uint32_t k) {
    const auto devs = tr_devices();
    const int n = static_cast<int>(devs.size());
    if (tr_screen_ == 4) { input_tr_sync(k); return; }
    if (tr_screen_ == 5) { input_tr_files(k); return; }
    if (tr_screen_ == 0) {
        const bool expert = tr_expert();
        if (!expert) { tr_action_ = std::min(tr_action_, 1); if (tr_zone_ == 3 && tr_opt_ == 1) tr_opt_ = 2; }
        if (k & key::options) {  // ≡ Actions : mode simple / expert (gardé dans les réglages)
            std::vector<std::pair<std::string, std::function<void()>>> acts;
            if (!expert) acts.push_back({tr("Choisir d'où ça part…"), [this] {
                const auto ds = tr_devices();
                std::vector<std::pair<std::string, std::function<void()>>> from;
                for (int i = 0; i < static_cast<int>(ds.size()); ++i) {
                    const auto& d = ds[static_cast<std::size_t>(i)];
                    if (d.kind == "add" || d.kind == "share") continue;
                    from.push_back({d.name, [this, i] { tr_from_ = i; tr_from_set_ = true; tr_zone_ = 1; }});
                }
                open_actions(tr("D'où ça part ?"), std::move(from));
            }});
            if (!expert && tr_from_set_) acts.push_back({tr("Repartir de cette PS5"), [this] { tr_from_set_ = false; }});
            acts.push_back({expert ? tr("Passer en mode simple") : tr("Passer en mode expert"), [this, expert] {
                tr_expert_set_ = expert ? 0 : 1;
                model_.command("POST", "/api/v2/settings", std::string("{\"transfers_expert\":") + (expert ? "false" : "true") + "}");
                toast(expert ? tr("Mode simple : Copier ou Déplacer") : tr("Mode expert : compresser, synchroniser, sauvegarde complète, fichiers"));
            }});
            open_actions(tr("Transferts"), std::move(acts));
            popup_note_ = tr("Le mode expert ajoute Compresser, Synchroniser, la sauvegarde complète et les fichiers. Le choix est gardé.");
            return;
        }
        if (k & key::triangle) { std::swap(tr_from_, tr_to_); return; }
        if ((k & key::square) && tr_zone_ <= 1) { open_add_service(); return; }  // Carré : ajouter un service
        if (tr_zone_ <= 1) {
            const int z = tr_zone_;
            int& v = z == 0 ? tr_from_ : tr_to_;
            const auto groups = tr_groups(devs);
            const int gn = static_cast<int>(groups.size());
            auto pick = [&](int dev) {  // un appareil choisi : on passe à la rangée suivante
                if (devs[static_cast<std::size_t>(dev)].kind == "add") { open_add_service(); return; }
                if (z == 1 && devs[static_cast<std::size_t>(dev)].kind == "share") { toast(tr("Partage en lecture seule : choisissez une autre destination.")); return; }
                // Même disque que la source : permis (Compresser écrit l'image à côté du jeu) ; refusé plus loin pour Copier / Déplacer.
                v = dev;
                tr_open_[z] = -1;
                tr_zone_ += 1;
                if (tr_zone_ == 1 && tr_to_ == tr_from_) tr_to_ = tr_from_ == 0 ? 1 : 0;
            };
            if (tr_open_[z] >= 0 && tr_open_[z] < gn) {  // bulle ouverte : ses éléments
                const auto& m = groups[static_cast<std::size_t>(tr_open_[z])].members;
                const int mn = static_cast<int>(m.size());
                if ((k & key::left) && tr_msel_[z] == 0) { tr_open_[z] = -1; tr_first_[z] = 0; return; }  // Gauche au début : on ressort de la bulle
                if (k & key::left) tr_msel_[z] = std::max(0, tr_msel_[z] - 1);
                if (k & key::right) tr_msel_[z] = std::min(mn - 1, tr_msel_[z] + 1);
                if (k & key::circle) { tr_open_[z] = -1; tr_first_[z] = 0; return; }
                if (k & key::cross) pick(m[static_cast<std::size_t>(std::min(tr_msel_[z], mn - 1))]);
                return;
            }
            if (k & key::left) tr_gsel_[z] = std::max(0, tr_gsel_[z] - 1);
            if (k & key::right) tr_gsel_[z] = std::min(std::max(0, gn - 1), tr_gsel_[z] + 1);
            if (k & key::cross && tr_gsel_[z] < gn) {
                const TrGroup& g = groups[static_cast<std::size_t>(tr_gsel_[z])];
                if (g.members.size() == 1) { pick(g.members[0]); return; }
                tr_open_[z] = tr_gsel_[z];
                tr_msel_[z] = 0;
                for (int i = 0; i < static_cast<int>(g.members.size()); ++i) if (g.members[static_cast<std::size_t>(i)] == v) tr_msel_[z] = i;
                tr_first_[z] = 0;
                return;
            }
            if (k & key::down) { tr_zone_ += 1; if (tr_zone_ == 1 && tr_to_ == tr_from_) tr_to_ = tr_from_ == 0 ? 1 : 0; }
            if ((k & (key::up | key::circle)) && z == 1 && (expert || tr_from_set_)) tr_zone_ = 0;  // mode simple : pas de rangée Depuis
            return;
        }
        if (tr_zone_ == 2) {
            if (k & key::left) tr_action_ = std::max(0, tr_action_ - 1);
            if (k & key::right) tr_action_ = std::min(expert ? action_count - 1 : 1, tr_action_ + 1);
            if (k & (key::up | key::circle)) tr_zone_ = 1;
            if (k & key::down) { tr_zone_ = 3; tr_opt_ = expert ? std::clamp(tr_action_, 0, 3) : tr_action_ + 2; }  // même colonne (bug vu le 19/11 : le curseur sautait à gauche)
            if (k & key::cross) {
                if (tr_from_ == tr_to_ && tr_action_ != 2) { toast(tr("Même disque : seulement pour Compresser (l'image est écrite à côté du jeu).")); return; }
                if (tr_from_ == tr_to_) toast(tr("Compresser sur le même disque : l'image est écrite à côté du jeu, vérifiée, et le jeu d'origine reste en place."));
                const TrDevice& f = devs[static_cast<std::size_t>(tr_from_)];
                const TrDevice& t = devs[static_cast<std::size_t>(tr_to_)];
                if (f.kind == "add" || t.kind == "add") { open_add_service(); return; }
                if (t.kind == "share") { toast(tr("Partage en lecture seule : choisissez une autre destination.")); tr_zone_ = 1; return; }
                if (tr_action_ == 3 || f.kind == "switch" || t.kind == "switch") {  // les Switch passent par l'écran Synchroniser
                    tr_screen_ = 4; sy_zone_ = 0; sy_card_ = 0; sy_a_ = 0; sy_b_ = static_cast<int>(switches_.size());  // B : Eden
                    return;
                }
                if (f.kind == "peer") { toast(tr("Depuis l'autre PS5 : ouvrez Backup Center sur elle et envoyez vers celle-ci.")); return; }
                if (t.kind == "peer" && tr_action_ == 2) { toast(tr("Compresser vers l'autre PS5 : bientôt. Copiez, puis compressez là-bas.")); return; }
                if (f.kind == "ftp") {  // depuis le NAS : ses sauvegardes, remises sur la PS5
                    if (t.kind == "ftp") {  // B9 : d'un NAS à l'autre par Fichiers (copie vérifiée par la PS5, rien ne passe ailleurs)
                        open_share_files(f.id);
                        fl_from_downloads_ = false;
                        toast(tr("D'un NAS à l'autre : choisissez les dossiers (ex. PBC Backup), puis le NAS de destination. Copie vérifiée."));
                        return;
                    }
                    if (tr_action_ != 0) { toast(tr("Depuis le NAS, on copie (restaure) : l'original reste sur le NAS.")); tr_action_ = 0; }
                    tr_screen_ = 1; tr_zone_ = 1; tr_row_ = tr_top_ = 0; tr_sel_.clear();
                    load_tr_backups(f.id);
                    return;
                }
                tr_screen_ = 1; tr_zone_ = 1; tr_row_ = tr_top_ = 0;
                if (tr_preset_) tr_preset_ = false;  // venu de la fiche : sa catégorie et le jeu coché restent
                else { tr_cat_ = tr_pill_ = 0; tr_sel_.clear(); }
            }
            return;
        }
        if (k & key::left) tr_opt_ = expert ? std::max(0, tr_opt_ - 1) : (tr_opt_ == 3 ? 2 : 0);  // mode simple : 0, 2, 3
        if (k & key::right) tr_opt_ = expert ? std::min(3, tr_opt_ + 1) : (tr_opt_ == 0 ? 2 : 3);
        if (k & key::up) { tr_zone_ = 2; tr_action_ = expert ? std::clamp(tr_opt_, 0, action_count - 1) : tr_opt_ - 2; }  // remonte sur l'action du dessus
        if (k & key::circle) tr_zone_ = 2;
        if ((k & key::cross) && tr_opt_ == 2) { open_packages(); return; }  // Paquets .pkg
        if ((k & key::cross) && tr_opt_ == 1) {  // Fichiers
            tr_screen_ = 5; fl_step_ = 0; fl_zone_ = 0; fl_row_ = fl_top_ = 0; fl_sel_.clear();
            if (fl_place_[0] >= 0) fl_pcur_ = fl_place_[0];
            return;
        }
        if (k & key::cross) {
            tr_screen_ = tr_opt_ == 0 ? 3 : 2; tr_tab_ = -1; tr_zone_ = 1; tr_full_ = 0; tr_task_ = 0;  // 0 sauvegarde complète, 3 en cours
            if (tr_screen_ == 3 && tr_to_ < n && (devs[static_cast<std::size_t>(tr_to_)].kind == "ps5" || devs[static_cast<std::size_t>(tr_to_)].kind == "internal" || devs[static_cast<std::size_t>(tr_to_)].kind == "switch"))
                for (int i = 0; i < n; ++i) if (devs[static_cast<std::size_t>(i)].kind == "usb" || devs[static_cast<std::size_t>(i)].kind == "ftp") { tr_to_ = i; break; }
        }
        return;
    }
    if (tr_screen_ == 1 && tr_from_ < n && devs[static_cast<std::size_t>(tr_from_)].kind == "ftp") { input_tr_restore(k); return; }
    if (tr_screen_ == 1) {
        const auto items = tr_items();
        const int count = static_cast<int>(items.size());
        // Charte : □ = vue suivante de l'écran, ici la catégorie suivante (Jeux PS5 › Jeux PS4 › Applications › ROM ›
        // Fichiers d'installation), d'où qu'on soit (le propriétaire, 28/11). Cocher : ✕.
        if (k & key::square) {
            const int nc = tr_action_ == 2 ? 1 : cat_count;
            tr_cat_ = (tr_cat_ + 1) % nc; tr_pill_ = tr_cat_; tr_row_ = tr_top_ = 0;
            return;
        }
        if (tr_zone_ == 0) {
            const int last = tr_action_ == 2 ? 1 : cat_count;  // dernière pastille : « Tout cocher »
            if (k & key::left) tr_pill_ = std::max(0, tr_pill_ - 1);
            if (k & key::right) tr_pill_ = std::min(last, tr_pill_ + 1);
            if ((k & (key::left | key::right)) && tr_pill_ < last) { tr_cat_ = tr_pill_; tr_row_ = tr_top_ = 0; }
            if (k & key::cross) {
                if (tr_pill_ == last) for (const Item* it : tr_items()) tr_sel_.insert(it->key);
                else tr_zone_ = 1;
            }
            if (k & key::down) tr_zone_ = 1;
            if (k & key::circle) { tr_screen_ = 0; tr_zone_ = 2; }
            return;
        }
        if (tr_zone_ == 1) {
            if (k & key::up) { if (tr_row_ == 0) tr_zone_ = 0; else --tr_row_; }
            if (k & key::down) { if (tr_row_ + 1 < count) ++tr_row_; else tr_zone_ = 3; }
            if (k & key::right) { tr_zone_ = 2; tr_opt_ = 0; }
            if ((k & key::cross) && tr_row_ < count) {
                const std::string& key = items[static_cast<std::size_t>(tr_row_)]->key;
                if (!tr_sel_.erase(key)) tr_sel_.insert(key);
            }
            // ≡ : actions de l'élément ; un jeu ou une appli installés ici se désinstallent d'ici, comme dans la Bibliothèque.
            if (k & key::options) {
                std::vector<std::pair<std::string, std::function<void()>>> acts;
                std::string head = tr("Quoi transférer");
                if (tr_row_ < count) {
                    const Item& it = *items[static_cast<std::size_t>(tr_row_)];
                    const std::string key2 = it.key, tid = it.title_id, title2 = it.title;
                    head = title2;
                    acts.push_back({tr("Cocher / décocher"), [this, key2] { if (!tr_sel_.erase(key2)) tr_sel_.insert(key2); }});
                    if ((it.kind == "game_ps5" || it.kind == "game_ps4" || it.kind == "app") && key2.rfind("save:", 0) != 0 &&
                        tid.size() == 9 && !pbc::is_ours(tid) && (tid.rfind("PPSA", 0) == 0 || tid.rfind("CUSA", 0) == 0)) {
                        const std::string detail = std::string(tr(it.image_type.c_str())) + (it.location.empty() ? std::string() : "  ·  " + it.location);
                        acts.push_back({tr("Désinstaller de cette PS5…"), [this, tid, title2, detail] { uninstall_flow("", "", tid, title2, detail); }});
                    }
                }
                // Le propriétaire (28/11) : en mode simple aussi, pouvoir parcourir le disque et choisir n'importe quels fichiers.
                acts.push_back({tr("Parcourir les fichiers du disque…"), [this] {
                    tr_screen_ = 5; fl_step_ = 0; fl_zone_ = 0; fl_row_ = fl_top_ = 0; fl_sel_.clear();
                    if (fl_place_[0] >= 0) fl_pcur_ = fl_place_[0];
                }});
                acts.push_back({tr("Fermer"), [] {}});
                open_actions(head, std::move(acts));
                return;
            }
            if (k & key::circle) { tr_screen_ = 0; tr_zone_ = 2; }
            return;
        }
        if (tr_zone_ == 2) {
            if (k & key::up) { if (tr_opt_ == 0) tr_zone_ = 0; else --tr_opt_; }
            if (k & key::down) { if (tr_opt_ < 2) ++tr_opt_; else tr_zone_ = 3; }
            if (k & (key::left | key::circle)) tr_zone_ = 1;
            if ((k & key::triangle) && tr_opt_ == 0 && (tr_compress_ || tr_action_ == 2)) { open_tr_format(); return; }  // le format
            if (k & key::cross) {
                if (tr_opt_ == 0) { if (tr_action_ == 2) open_tr_format(); else tr_compress_ = !tr_compress_; }
                else if (tr_opt_ == 1) tr_saves_ = !tr_saves_;
                else tr_verify_ = !tr_verify_;
            }
            return;
        }
        if (k & key::up) tr_zone_ = 1;
        if (k & key::circle) tr_zone_ = 1;
        if (k & key::cross) tr_launch();
        return;
    }
    if (tr_screen_ == 2) {
        const int tab = tr_mgr_tab();
        const auto list = tr_mgr_list(tab);
        if (k & key::square) { tr_tab_ = (tab + 1) % 4; tr_task_ = 0; return; }
        if (k & key::left) { tr_tab_ = (tab + 3) % 4; tr_task_ = 0; return; }
        if (k & key::right) { tr_tab_ = (tab + 1) % 4; tr_task_ = 0; return; }
        if (k & key::up) tr_task_ = std::max(0, tr_task_ - 1);
        if (k & key::down) tr_task_ = std::min(std::max(0, static_cast<int>(list.size()) - 1), tr_task_ + 1);
        if (k & key::circle) { tr_screen_ = 0; tr_zone_ = 3; return; }
        const Task* cur = tr_task_ < static_cast<int>(list.size()) ? list[static_cast<std::size_t>(tr_task_)] : nullptr;
        if (k & key::options) { tr_mgr_menu(cur); return; }
        if (cur && (k & key::cross)) {  // ✕ : pause / reprendre ; refaire un échec ; détails d'un terminé
            if (cur->state == "done") { task_details(*cur); return; }
            const char* a = cur->state == "paused" || cur->state == "failed" ? "resume" : cur->state == "running" || cur->state == "queued" ? "pause" : nullptr;
            if (cur->state == "cancelled") a = "resume";
            if (a) model_.command("POST", "/api/v2/tasks/" + cur->id + "/" + a, "{}", [this](const std::string& e, const std::string&) { if (!e.empty()) post_toast(e); });
        }
        if (cur && (k & key::triangle) && cur->state == "queued") {
            model_.command("POST", "/api/v2/tasks/" + cur->id + "/first", "{}", [this](const std::string& e, const std::string&) {
                post_toast(e.empty() ? tr("Passe juste après celui en cours") : e);
            });
        }
        return;
    }
    // Sauvegarde complète. Charte : □ = filtre suivant (Sauvegarder › Restaurer › Vers une autre PS5) d'où qu'on soit,
    // △ = l'action principale, ≡ = menu de l'élément (Détails…), ✕ = cocher (liste faite de cases).
    if (k & key::square) { tr_full_mode_ = (tr_full_mode_ + 1) % 3; if (tr_zone_ == 2 && tr_full_mode_ == 1) tr_zone_ = 1; return; }
    if (tr_zone_ == 0) {
        if (k & key::left) tr_full_mode_ = std::max(0, tr_full_mode_ - 1);
        if (k & key::right) tr_full_mode_ = std::min(2, tr_full_mode_ + 1);
        if (k & (key::down | key::cross)) tr_zone_ = 1;
        if (k & key::circle) { tr_screen_ = 0; tr_zone_ = 3; }
        return;
    }
    if (tr_full_mode_ == 1) { input_tr_full_restore(k); return; }
    if (tr_zone_ == 1) {
        if (k & key::left && tr_full_ % 2) --tr_full_;
        if (k & key::right && !(tr_full_ % 2)) ++tr_full_;
        if (k & key::up) { if (tr_full_ < 2) tr_zone_ = 0; else tr_full_ -= 2; }
        if (k & key::down) { if (tr_full_ + 2 < full_count) tr_full_ += 2; else { tr_zone_ = 2; tr_opt_ = 1; } }
        if (k & key::cross) { if (!tr_full_off_.erase(tr_full_)) tr_full_off_.insert(tr_full_); }
        if (k & key::options) {
            const int i = tr_full_;
            open_actions(tr(full_cats[i].name), {
                {std::string(full_cats[i].id) != "settings" && std::string(full_cats[i].id) != "games" && std::string(full_cats[i].id) != "system" ? tr("Choisir les éléments…") : tr("Détails"),
                 [this, i] { fr_details(full_cats[i].id, false); }},  // B21 : le mode sélection
                {tr("Cocher / décocher"), [this, i] { if (!tr_full_off_.erase(i)) tr_full_off_.insert(i); }},
                {tr("Fiches de récupération des applis"), [this] { recovery_cards(); }},
            });
            return;
        }
        if (k & key::circle) { tr_screen_ = 0; tr_zone_ = 3; }
        if (!(k & key::triangle)) return;
        tr_opt_ = 1;  // △ : « Tout sauvegarder », comme le bouton du bas
    } else {
        if (k & key::left) tr_opt_ = 0;
        if (k & key::right) tr_opt_ = 1;
        if (k & key::up) tr_zone_ = 1;
        if (k & key::circle) { tr_zone_ = 1; return; }
        if (k & key::triangle) tr_opt_ = 1;
        else if (!(k & key::cross)) return;
    }
    if (tr_opt_ == 0) {  // destination : la suivante (disques, NAS) ; la source « Cette PS5 » est exclue
        for (int step = 1; step <= n; ++step) {
            const int c = (tr_to_ + step) % std::max(1, n);
            const std::string& kd = devs[static_cast<std::size_t>(c)].kind;
            if (kd == "usb" || kd == "ftp" || kd == "peer") { tr_to_ = c; break; }  // disques, NAS, autre PS5
        }
        return;
    }
    if (tr_full_mode_ != 0) { toast(tr("Vers une autre PS5 : jumelez-la (Appareils › PlayStation 5), puis choisissez un de ses disques comme destination.")); return; }
    if (tr_to_ == 0 || tr_to_ >= n) { toast(tr("Choisissez une destination (disque USB, NAS ou autre PS5).")); return; }
    std::string list = "[";
    for (int i = 0; i < full_count; ++i)
        if (!tr_full_off_.count(i)) list += (list.size() > 1 ? "," : "") + json_str(full_cats[i].id);
    list += "]";
    Json ex = Json::array();
    for (const auto& [p, sz] : tr_full_excl_) ex.push(p);
    const std::string body = "{\"type\":\"full_backup\",\"categories\":" + list + ",\"place\":" + json_str(devs[static_cast<std::size_t>(tr_to_)].id) + ",\"exclude\":" + ex.dump() + "}";
    auto go = [this, body] {
        model_.command("POST", "/api/v2/tasks", body, [this](const std::string& e, const std::string& r) {
            Json j;
            (void)Json::parse(r, j);
            post_toast(!e.empty() ? e : j["vault"].as_bool() ? std::string(tr("Sauvegarde complète lancée, avec le coffre")) : std::string(tr("Sauvegarde complète lancée")));
        });
        tr_screen_ = 2; tr_tab_ = -1;
        tr_task_ = 0;
    };
    if (tr_full_info_["vault"].as_bool() || !tr_full_info_.has("vault")) { go(); return; }
    open_actions(tr("Les connexions ne seront pas gardées"), {{tr("Créer le coffre…"), [this] { if (vault_) vault_->open(); }}, {tr("Sauvegarder sans les connexions"), go}, {tr("Annuler"), [] {}}});
    popup_note_ = tr("Aucun coffre ici : vos NAS, Switch, nuages et PS5 jumelées devront être reconnectés à la main après une réinitialisation. Un coffre les garde, chiffrés, dans cette sauvegarde.");
}

// ---- Transferts › Synchroniser ---------------------------------------------------------------------------
// En haut, les synchros habituelles : chaque Switch avec Eden / ProsperoEden (cartes aux deux images et l'état).
// En dessous, « Nouvelle synchro » : côté A et côté B parmi les Switch, Eden, les NAS, les comptes PS5 et les
// disques USB ; seules les paires que le moteur sait comparer (Switch ⇄ Eden) sont actives, les autres « bientôt ».
std::vector<Ui::SySide> Ui::sy_sides() const {
    std::vector<SySide> out;
    for (const auto& sw : switches_) out.push_back({sw.second, "switch", sw.first, dev_switch});
    out.push_back({"Eden / ProsperoEden", "eden", "", dev_internal});
    for (const auto& a : overview_["accounts"].items()) if (a["on_console"].as_bool()) out.push_back({a["name"].as_string() + " (PS5)", "account", a["key"].as_string(), dev_internal});
    for (const auto& p : snap_->places) {
        if (p.type == "ftp") out.push_back({p.label, "nas", p.id, dev_nas});
        else if (p.type == "usb") out.push_back({p.label, "usb", p.id, dev_usb});
    }
    return out;
}

void Ui::open_switch_sync(const std::string& remote_id) {
    const int accounts = static_cast<int>(overview_["accounts"].size());
    for (std::size_t i = 0; i < switches_.size(); ++i)
        if (switches_[i].first == remote_id) { tab_ = parties; pt_player_ = accounts + static_cast<int>(i); pt_zone_ = 1; saves_row_ = 0; return; }
}

void Ui::draw_tr_sync(Surface& s) {
    s.text(font_, margin, 112, tr("Synchroniser"), title, color::text);
    s.text(font_, margin, 196, tr("Synchros habituelles"), large, color::text);
    const int cw = 560, ch = 170, gap = 24, cy = 256;
    const int n = static_cast<int>(switches_.size());
    sy_card_ = std::clamp(sy_card_, 0, std::max(0, n - 1));
    if (!n) s.text(font_, margin, cy + 40, tr("Aucune Switch ajoutée : ajoutez-la dans l'onglet Appareils."), body, color::muted);
    const int first = std::clamp(sy_card_ - 2, 0, std::max(0, n - 3));
    for (int i = first; i < n && i < first + 3; ++i) {
        const int x = margin + (i - first) * (cw + gap);
        const bool focus = sy_zone_ == 0 && i == sy_card_;
        card_frame(s, x, cy, cw, ch, focus);
        if (devices_[dev_switch].valid()) s.image(devices_[dev_switch], x + 16, cy + 16, 90, 90);
        s.text(font_, x + 118, cy + 40, "⇄", large, color::accent);
        if (devices_[dev_internal].valid()) s.image(devices_[dev_internal], x + 166, cy + 16, 90, 90);
        s.text(font_, x + 272, cy + 22, switches_[static_cast<std::size_t>(i)].second, body, color::text, cw - 290);
        s.text(font_, x + 272, cy + 58, "Eden / ProsperoEden", small, color::muted, cw - 290);
        // État : la dernière comparaison gardée, sinon « pas encore comparée ».
        const auto c = sync_cache_.find("switch:" + switches_[static_cast<std::size_t>(i)].first + "|eden:/data/prosperoeden");
        std::string state = tr("Pas encore comparée");
        std::uint32_t tone = color::muted;
        if (c != sync_cache_.end()) {
            int diff = 0;
            for (const auto& e : c->second["entries"].items()) { const std::string st = e["status"].as_string(); diff += st == "a_newer" || st == "b_newer" || st == "same_day"; }
            state = diff ? trf("%d sauvegarde(s) différente(s)", diff) : std::string(tr("À jour"));
            tone = diff ? color::warn : color::ok;
        }
        s.text(font_, x + 272, cy + 96, state, small, tone, cw - 290);
        s.text(font_, x + 16, cy + 128, tr("Comparer et synchroniser ›"), small, focus ? color::accent : color::muted, cw - 32);
    }
    // Nouvelle synchro : côté A, côté B.
    const auto sides = sy_sides();
    const int ns = static_cast<int>(sides.size());
    if (ns) { sy_a_ = std::clamp(sy_a_, 0, ns - 1); sy_b_ = std::clamp(sy_b_, 0, ns - 1); }
    const int ny = 480;
    s.text(font_, margin, ny, tr("Nouvelle synchro"), large, color::text);
    auto side_card = [&](int zone, int idx, int x, const char* label) {
        const bool focus = sy_zone_ == zone;
        s.rect(x, ny + 60, 700, 150, color::panel, 22);
        s.outline(x, ny + 60, 700, 150, focus ? color::accent : color::line, 22, focus ? 4 : 2);
        s.text(font_, x + 24, ny + 76, label, small, color::muted);
        if (idx < ns) {
            const SySide& sd = sides[static_cast<std::size_t>(idx)];
            if (devices_[sd.image].valid()) s.image(devices_[sd.image], x + 24, ny + 106, 90, 90);
            s.text(font_, x + 132, ny + 124, sd.name, large, color::text, 500);
        }
        if (focus) s.text(font_, x + 700 - 80, ny + 124, "‹  ›", large, color::accent);
    };
    side_card(1, sy_a_, margin, tr("Côté A"));
    s.text(font_, margin + 724, ny + 110, "⇄", title, color::accent);
    side_card(2, sy_b_, margin + 820, tr("Côté B"));
    const bool supported = sy_a_ < ns && sy_b_ < ns &&
        ((sides[static_cast<std::size_t>(sy_a_)].kind == "switch" && sides[static_cast<std::size_t>(sy_b_)].kind == "eden") ||
         (sides[static_cast<std::size_t>(sy_a_)].kind == "eden" && sides[static_cast<std::size_t>(sy_b_)].kind == "switch"));
    const std::string go = supported ? std::string(tr("Comparer")) : std::string(tr("Bientôt"));
    const int gw = Surface::measure(go, body) + 64, gy = ny + 236;
    s.rect(margin, gy, gw, 60, sy_zone_ == 3 ? color::text : supported ? rgb(61, 139, 255, 140) : rgb(255, 255, 255, 22), 30);
    s.text(font_, margin + 32, gy + 14, go, body, sy_zone_ == 3 ? color::bg : supported ? color::text : color::muted);
    if (!supported) s.text(font_, margin + gw + 24, gy + 18, tr("Pour l'instant : une Switch avec Eden / ProsperoEden. Les autres paires arrivent."), small, color::muted, 1920 - margin - (margin + gw + 24));
    if (sy_zone_ == 0) draw_footer(s, {{0, tr("Ouvrir")}, {-1, tr("Bas : nouvelle synchro")}, {1, tr("Retour")}});
    else draw_footer(s, {{0, tr("Valider")}, {-1, tr("Gauche / droite : changer")}, {1, tr("Retour")}});
}

void Ui::input_tr_sync(std::uint32_t k) {
    const auto sides = sy_sides();
    const int ns = static_cast<int>(sides.size()), n = static_cast<int>(switches_.size());
    if (k & key::circle) { tr_screen_ = 0; tr_zone_ = 2; return; }
    if (k & key::up) sy_zone_ = std::max(0, sy_zone_ - 1);
    if (k & key::down) sy_zone_ = std::min(3, sy_zone_ + 1);
    if (sy_zone_ == 0) {
        if (k & key::left) sy_card_ = std::max(0, sy_card_ - 1);
        if (k & key::right) sy_card_ = std::min(std::max(0, n - 1), sy_card_ + 1);
        if ((k & key::cross) && sy_card_ < n) open_switch_sync(switches_[static_cast<std::size_t>(sy_card_)].first);
        return;
    }
    if (sy_zone_ == 1 || sy_zone_ == 2) {
        int& v = sy_zone_ == 1 ? sy_a_ : sy_b_;
        if ((k & key::left) && ns) v = (v + ns - 1) % ns;
        if ((k & key::right) && ns) v = (v + 1) % ns;
        if (k & key::cross) sy_zone_ += 1;
        return;
    }
    if ((k & key::cross) && sy_a_ < ns && sy_b_ < ns) {
        const SySide &a = sides[static_cast<std::size_t>(sy_a_)], &b = sides[static_cast<std::size_t>(sy_b_)];
        if (a.kind == "switch" && b.kind == "eden") { open_switch_sync(a.id); return; }
        if (a.kind == "eden" && b.kind == "switch") { open_switch_sync(b.id); return; }
        toast(tr("Bientôt : cette paire n'est pas encore prise en charge."));
    }
}

// ---- Transferts › Fichiers : n'importe quels fichiers ou dossiers, d'un endroit à l'autre -------------------------------
// Étape 0 DEPUIS (cocher), étape 1 VERS (choisir le dossier), puis Copier ici / Déplacer ici. Le moteur fait le travail
// (tâche « files ») : jamais d'écrasement, chaque fichier vérifié, originaux retirés seulement après (Déplacer).
namespace {
const char* fl_kind(const std::string& k) {
    return k == "here" ? N_("Cette PS5") : k == "peer" ? N_("Autre PS5") : k == "nas" ? "NAS" : k == "switch" ? "Switch" : k == "share" ? N_("Partage") : "";
}
std::string fl_child(const std::string& p, const std::string& name) { return (p == "/" ? std::string() : p) + "/" + name; }
std::string fl_parent(const std::string& p) { const auto i = p.rfind('/'); return i == 0 || i == std::string::npos ? std::string("/") : p.substr(0, i); }
std::string fl_q(const std::string& v) {  // encodage d'adresse (paramètres)
    static const char* h = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : v) { if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '/' || c == ':') o += static_cast<char>(c); else { o += '%'; o += h[c >> 4]; o += h[c & 15]; } }
    return o;
}
}  // namespace

void Ui::fl_open(int side, int place, const std::string& path) {
    if (place < 0 || place >= static_cast<int>(fl_places_.items().size())) return;
    const Json& p = fl_places_.items()[static_cast<std::size_t>(place)];
    fl_place_[side] = place;
    fl_path_[side] = path.empty() ? (p["root"].as_string().empty() ? std::string("/") : p["root"].as_string()) : path;
    fl_loading_[side] = true;
    fl_error_[side].clear();
    if (side == 0) fl_sel_.clear();
    fl_row_ = fl_top_ = 0;
    const std::string id = p["id"].as_string(), at = fl_path_[side];
    model_.command("GET", "/api/v2/files/list?place=" + fl_q(id) + "&path=" + fl_q(at), "", [this, side, at](const std::string& e, const std::string& body) {
        Json j;
        const bool ok = e.empty() && Json::parse(body, j);
        post_ui([this, side, at, ok, j, e] {
            if (fl_path_[side] != at) return;  // un autre dossier a été ouvert entre-temps
            fl_loading_[side] = false;
            if (!ok) { fl_entries_[side] = Json::array(); fl_error_[side] = e.empty() ? tr("Réponse illisible") : e; return; }
            fl_entries_[side] = j["entries"];
            fl_free_[side] = static_cast<std::uint64_t>(j["free"].as_int());
        });
    });
}

namespace {
// Un jeu qui s'installe (« Installer… » depuis Fichiers) : une image, un .pkg, ou un dossier.
bool installable_entry(const pbc::Json& e) {
    if (e["dir"].as_bool()) return true;
    std::string n = e["name"].as_string();
    for (auto& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const char* x : {".pkg", ".exfat", ".ffpkg", ".ffpfsc", ".ffpfs"}) {
        const std::size_t l = std::strlen(x);
        if (n.size() > l && n.compare(n.size() - l, l, x) == 0) return true;
    }
    return false;
}
}  // namespace

void Ui::draw_tr_files(Surface& s) {
    if (!fl_places_.is_array() && !fl_places_loading_) {
        fl_places_loading_ = true;
        model_.command("GET", "/api/v2/files/places", "", [this](const std::string& e, const std::string& body) {
            Json j;
            const bool ok = e.empty() && Json::parse(body, j) && j.is_array();
            post_ui([this, ok, j, e] {
                fl_places_loading_ = false;
                if (!ok) { post_toast(e.empty() ? std::string(tr("Réponse illisible")) : e); return; }
                fl_places_ = j;
                if (!fl_pending_place_.empty()) {  // lien reçu ouvert depuis Téléchargements
                    int k = 0;
                    for (const auto& p : j.items()) { if (p["id"].as_string() == fl_pending_place_) { fl_pending_place_.clear(); fl_open(0, k, ""); break; } ++k; }
                    fl_pending_place_.clear();
                }
                int here2 = -1, here1 = -1, i = 0;
                for (const auto& p : j.items()) { if (p["kind"].as_string() == "here") { if (here1 < 0) here1 = i; else if (here2 < 0) here2 = i; } ++i; }
                if (fl_place_[0] < 0 && here1 >= 0) fl_open(0, here1, "");
                if (fl_place_[1] < 0) { fl_place_[1] = here2 >= 0 ? here2 : here1; fl_path_[1].clear(); }
                fl_pcur_ = std::max(0, fl_place_[0]);
            });
        });
    }
    const int side = fl_step_;
    s.text(font_, margin, 112, tr("Fichiers"), title, color::text);
    s.text(font_, margin, 178, side == 0 ? tr("1 · DEPUIS  →  2 · VERS  →  Copier ou déplacer") : tr("1 · DEPUIS ✓  →  2 · VERS  →  Copier ou déplacer"), body, color::muted);
    const auto& places = fl_places_.items();
    // Colonne des endroits.
    const int lx = margin, lw = 470, top = 240;
    int y = top;
    for (int i = 0; i < static_cast<int>(places.size()) && y < 900; ++i) {
        const Json& p = places[static_cast<std::size_t>(i)];
        const bool focus = fl_zone_ == 0 && fl_pcur_ == i, chosen = fl_place_[side] == i;
        s.rect(lx, y, lw, 84, chosen ? color::panel2 : color::panel, 18);
        s.outline(lx, y, lw, 84, focus ? color::accent : chosen ? color::accent2 : color::line, 18, focus ? 4 : chosen ? 3 : 1);
        s.text(font_, lx + 20, y + 12, tr(fl_kind(p["kind"].as_string())), small, color::accent, lw - 40);
        s.text(font_, lx + 20, y + 40, p["label"].as_string(), body, color::text, lw - 40);
        y += 96;
    }
    if (places.empty()) s.text(font_, lx, top, tr("Chargement…"), body, color::muted);
    // Dossier ouvert.
    const int rx = lx + lw + 40, rw = 1920 - margin - rx;
    s.text(font_, rx, top, fl_path_[side], body, color::muted, rw);
    const auto& ents = fl_entries_[side].items();
    const int extra = side == 1 || !fl_sel_.empty() ? 1 : 0;  // VERS : « Nouveau dossier » ; DEPUIS : « Suivant »
    const int count = 1 + static_cast<int>(ents.size()) + extra, rh = 58, vis = 11;
    if (fl_row_ < fl_top_) fl_top_ = fl_row_;
    if (fl_row_ >= fl_top_ + vis) fl_top_ = fl_row_ - vis + 1;
    if (fl_loading_[side]) s.text(font_, rx, top + 50, tr("Chargement…"), body, color::muted);
    else if (!fl_error_[side].empty()) s.text(font_, rx, top + 50, fl_error_[side], body, color::warn, rw);
    else for (int r = fl_top_; r < std::min(count, fl_top_ + vis); ++r) {
        const int ry = top + 44 + (r - fl_top_) * (rh + 6);
        const bool focus = fl_zone_ == 1 && fl_row_ == r;
        s.rect(rx, ry, rw, rh, focus ? color::panel2 : color::panel, 14);
        if (focus) s.outline(rx - 3, ry - 3, rw + 6, rh + 6, color::accent, 16, 3);
        std::string name, size_s;
        bool dir = true, checked = false, special = false;
        if (r == 0) { name = std::string("‹  ") + tr("Dossier parent"); special = true; }
        else if (r == count - 1 && extra) { name = side == 1 ? std::string("+  ") + tr("Nouveau dossier…") : std::string(tr("Suivant : choisir la destination")) + "  →"; special = true; }
        else {
            const Json& e = ents[static_cast<std::size_t>(r - 1)];
            name = e["name"].as_string(); dir = e["dir"].as_bool();
            if (!dir) size_s = size_text(static_cast<std::uint64_t>(e["size"].as_int()));
            checked = side == 0 && fl_sel_.count(name);
        }
        int tx = rx + 20;
        if (side == 0 && !special) {
            s.rect(tx, ry + 17, 24, 24, checked ? color::accent2 : color::panel2, 6);
            s.outline(tx, ry + 17, 24, 24, checked ? color::accent2 : color::muted, 6, 2);
            if (checked) s.text(font_, tx + 4, ry + 14, "✓", body, color::text);
            tx += 40;
        }
        if (!special && dir) { s.rect(tx, ry + 18, 28, 22, color::warn, 4); tx += 42; }
        else if (!special) { s.rect(tx + 4, ry + 15, 20, 28, rgb(43, 74, 117), 3); tx += 42; }
        s.text(font_, tx, ry + 13, name, body, special ? color::accent : color::text, rx + rw - tx - 180);
        if (!size_s.empty()) s.text(font_, rx + rw - 20 - Surface::measure(size_s, small), ry + 18, size_s, small, color::muted);
    }
    // Résumé sous la liste.
    std::string info;
    if (side == 0) {
        std::uint64_t bytes = 0;
        for (const auto& e : ents) if (fl_sel_.count(e["name"].as_string()) && !e["dir"].as_bool()) bytes += static_cast<std::uint64_t>(e["size"].as_int());
        info = fl_sel_.empty() ? std::string(tr("Cochez des fichiers ou des dossiers")) : trf("%d élément(s)", static_cast<int>(fl_sel_.size())) + (bytes ? " · " + size_text(bytes) : std::string());
    } else {
        info = trf("Destination : %s", fl_path_[1].c_str());
        if (fl_free_[1]) info += " · " + trf("%s libres", size_text(fl_free_[1]).c_str());
    }
    s.text(font_, rx, 952, info, body, color::accent, rw);
    if (fl_zone_ == 0) draw_footer(s, {{0, tr("Ouvrir cet endroit")}, {1, side == 0 ? tr("Retour") : tr("Retour : DEPUIS")}});
    else if (side == 0) {
        const auto& fe = fl_entries_[0].items();  // la ligne sous le curseur : un jeu qui s'installe → Carré : Installer…
        const bool inst = fl_row_ >= 1 && fl_row_ - 1 < static_cast<int>(fe.size()) && installable_entry(fe[static_cast<std::size_t>(fl_row_ - 1)]);
        draw_footer(s, {{0, tr("Ouvrir le dossier")}, {-1, tr("L2 : cocher")}, {2, inst ? tr("Installer…") : ""}, {3, fl_sel_.empty() ? "" : tr("Choisir la destination")},
                        {-1, fl_sel_.empty() ? "" : tr("Options : supprimer…")}, {1, tr("Dossier parent")}});
    }
    else draw_footer(s, {{0, tr("Ouvrir le dossier")}, {3, tr("Choisir ce dossier")}, {1, tr("Dossier parent")}});
}


// « Installer… » d'un jeu vu dans Fichiers, où qu'il soit (la source : NAS, nuage, autre PS5, disque d'ici) : la cible est
// une PS5 — celle-ci ou une autre jumelée — et un de ses disques ; jamais un NAS (docs/maquettes/installer-depuis-partout.html).
// « Installer… » (maquettes installer-depuis-partout.html et installer-etapes.html) : la PS5 et le disque cibles, puis
// le format quand il y a le choix (l'image, le .pkg rangé à côté — monté ou par la console —, ou l'image convertie en
// .pkg), chacun avec ses étapes et son temps estimé ; ce qui n'est pas possible est grisé avec la raison.
void Ui::open_install_from(const Json& src, const std::string& path, const std::string& name, std::uint64_t bytes, bool dir, const Json& alt, const std::string& title) {
    std::string low = name;
    for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const bool pkg = !dir && low.size() > 4 && low.compare(low.size() - 4, 4, ".pkg") == 0;
    const std::string sid = src["id"].as_string(), src_label = src["label"].as_string(), platform = src["platform"].as_string();
    // L'image et le .pkg de ce jeu (le second rangé à côté, s'il y en a un).
    std::string img_path, pkg_path;
    std::uint64_t img_size = 0, pkg_size = 0;
    if (pkg) { pkg_path = path; pkg_size = bytes; } else { img_path = path; img_size = bytes; }
    if (alt.is_object() && !alt["path"].as_string().empty()) {
        if (pkg && !alt["dir"].as_bool() && alt["container"].as_string() != "pkg") { img_path = alt["path"].as_string(); img_size = static_cast<std::uint64_t>(alt["size"].as_int()); }
        if (!pkg && alt["container"].as_string() == "pkg") { pkg_path = alt["path"].as_string(); pkg_size = static_cast<std::uint64_t>(alt["size"].as_int()); }
    }
    const std::string shown = title.empty() ? name : title;
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    for (const auto& p : fl_places_.items()) {
        const std::string kind = p["kind"].as_string(), pid = p["id"].as_string();
        if ((kind != "here" && kind != "peer") || p["readonly"].as_bool() || pid == sid) continue;
        const std::string label = kind == "peer" ? place_text(p["label"].as_string()) : trf("cette PS5 · %s", place_text(p["label"].as_string()).c_str());
        const std::uint64_t free = static_cast<std::uint64_t>(p["free"].as_int());
        const std::string room = free ? trf("%s libres", size_text(free).c_str()) : std::string();
        acts.push_back({trf("L'installer sur %s", label.c_str()) + (room.empty() ? "" : " · " + room), [this, sid, pid, label, free, platform, img_path, img_size, pkg_path, pkg_size, dir, shown] {
            Json q = Json::object();
            q.set("src_place", sid); q.set("dst_place", pid); q.set("free", static_cast<std::int64_t>(free)); q.set("platform", platform);
            if (!img_path.empty()) { q.set("image_path", img_path); q.set("image_size", static_cast<std::int64_t>(img_size)); q.set("image_dir", dir); }
            if (!pkg_path.empty()) { q.set("pkg_path", pkg_path); q.set("pkg_size", static_cast<std::int64_t>(pkg_size)); }
            model_.command("POST", "/api/v2/install/options", q.dump(), [this, sid, pid, label, img_path, img_size, pkg_path, pkg_size, dir, shown](const std::string& e, const std::string& body) {
                Json r;
                if (!e.empty() || !Json::parse(body, r)) { post_toast(e.empty() ? std::string(tr("Réponse illisible")) : e); return; }
                post_ui([this, r, sid, pid, label, img_path, img_size, pkg_path, pkg_size, dir, shown] { open_install_formats(r, sid, pid, label, img_path, img_size, pkg_path, pkg_size, dir, shown); });
            });
        }});
    }
    if (acts.empty()) { toast(tr("Aucune PS5 ni disque où l'installer")); return; }
    acts.push_back({tr("Annuler"), [] {}});
    open_actions(trf("Installer « %s » · depuis %s", shown.c_str(), src_label.c_str()), std::move(acts));
    popup_note_ = tr("Copie vérifiée vers le disque choisi, puis montée ou installée. Jamais pendant une partie ; la source reste là où elle est.");
}

// « fake PKG PS5 », « PKG officiel PS5 », « PKG PS4 » : ce que dit l'en-tête d'un .pkg (vide s'il n'a pas été lu).
static std::string pkg_desc(const Json& p) {
    if (!p.is_object() || p["platform"].as_string().empty()) return "";
    std::string plat = p["platform"].as_string();
    for (auto& c : plat) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const std::int64_t f = p.has("fake") ? p["fake"].as_int() : -1;
    return (f == 1 ? std::string("fake PKG") : f == 0 ? std::string(tr("PKG officiel")) : std::string("PKG")) + " " + plat;
}

// Le format, avec ses étapes et son temps estimé (« Installer l'image · 3 étapes · ~22 min »).
void Ui::open_install_formats(const Json& r, const std::string& sid, const std::string& pid, const std::string& label, const std::string& img_path, std::uint64_t img_size,
                              const std::string& pkg_path, std::uint64_t pkg_size, bool dir, const std::string& shown) {
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    // Les .pkg nommés par ce que dit leur en-tête (fake PKG PS5, PKG PS4…) et par leur fichier : on sait lequel on prend.
    const std::string pd = pkg_desc(r["pkg"]);
    const std::string pkg_file = pkg_path.substr(pkg_path.find_last_of('/') + 1);
    for (const auto& o : r["options"].items()) {
        const std::string as = o["as"].as_string();
        std::string name;
        if (as == "image") name = dir ? std::string(tr("Installer le dossier")) : trf("Installer l'image (.%s)", img_path.substr(img_path.find_last_of('.') + 1).c_str());
        else if (as == "pkg") name = pd.empty() ? std::string(tr("Lancer depuis le .pkg avec Kraken")) : trf("Lancer depuis le .pkg (%s) avec Kraken", pd.c_str());
        else if (as == "console") name = pd.empty() ? std::string(tr("Installer le .pkg par la console")) : trf("Installer le .pkg (%s) par la console", pd.c_str());
        else if (as == "convert") name = tr("Convertir en .pkg puis l'installer");
        else continue;
        const int n = static_cast<int>(o["steps"].size());
        std::string sub = o["ok"].as_bool() ? trf("%d étapes · ~%s", n, duration_text(static_cast<double>(o["eta"].as_int())).c_str())
                                           : std::string(tr("impossible")) + " : " + tr(o["why"].as_string().c_str());
        if (o["ok"].as_bool() && as == "convert") sub += " · " + trf("%s libres nécessaires pendant la conversion", size_text(static_cast<std::uint64_t>(o["need"].as_int())).c_str());
        if ((as == "pkg" || as == "console") && !pkg_file.empty()) sub += " · " + pkg_file;
        if (!o["note"].as_string().empty()) sub += " · " + std::string(tr(o["note"].as_string().c_str()));
        const bool ok = o["ok"].as_bool();
        const std::string why = o["why"].as_string();
        const std::string src_path = as == "image" || as == "convert" ? img_path : pkg_path;
        const std::uint64_t size = as == "image" || as == "convert" ? img_size : pkg_size;
        acts.push_back({name + " · " + sub, [this, ok, why, as, sid, pid, src_path, size, dir, shown] {
            if (!ok) { toast(tr(why.c_str())); return; }
            Json b = Json::object();
            b.set("src_place", sid); b.set("path", src_path); b.set("dir", dir && as == "image"); b.set("dst_place", pid);
            b.set("how", as == "console" ? "console" : "mount"); b.set("as", as); b.set("size", static_cast<std::int64_t>(size)); b.set("title", shown);
            model_.command("POST", "/api/v2/install/from", b.dump(), [this](const std::string& e, const std::string&) {
                post_toast(e.empty() ? tr("Installation lancée : suivez ses étapes dans Transferts en cours") : e);
            });
        }});
    }
    if (acts.empty()) { toast(tr("Ce format ne s'installe pas")); return; }
    acts.push_back({tr("Annuler"), [] {}});
    open_actions(trf("%s → %s", shown.c_str(), label.c_str()), std::move(acts));
    popup_note_ = tr("Le temps est estimé d'après les vitesses mesurées les fois d'avant ; il se précise pendant. On peut tout arrêter à n'importe quelle étape : ce qui a été copié est retiré, la source n'est jamais touchée.");
}

// Textes venus du moteur (raisons, notes d'une installation), traduits à l'affichage.
[[maybe_unused]] const char* install_engine_texts[] = {N_("kstuff absent"), N_("pas assez de place"), N_("conversion : seulement sur cette PS5 pour l'instant"), N_("l'autre PS5 ne répond pas"), N_("l'autre PS5 a une version trop ancienne pour les .pkg"), N_("ShadowMountPlus l'inscrit dès que l'application est fermée"),
    N_("mise à jour : elle s'installe par la console, une fois le jeu installé"), N_("contenu additionnel : il s'installe par la console, une fois le jeu installé"),
    N_("jeu PS4 : Kraken ne lance que des .pkg PS5"), N_("paquet officiel de Sony : Kraken ne lance que des fake PKG"), N_("jeu PS4 : la conversion fabrique un .pkg PS5"),
    N_("paquet officiel : il lui faut sa licence pour se lancer")};

// Une installation par étapes, en une ligne : « Étape 2 sur 4 · Conversion en .pkg · 43 % · reste ~31 min ».
std::string install_job_line(const Task& t) {
    const Json& rep = t.report;
    const Json& steps = rep["steps"];
    const int n = static_cast<int>(steps.size()), cur = static_cast<int>(rep["cur"].as_int());
    if (!n) return "";
    const std::string key = steps[static_cast<std::size_t>(std::clamp(cur, 0, n - 1))]["key"].as_string(), as = rep["as"].as_string();
    std::string label = key == "copy" ? trf("Copie depuis %s", rep["source"].as_string().c_str()) : key == "verify" ? std::string(tr("Vérification"))
                      : key == "convert" ? std::string(tr("Conversion en .pkg")) : key == "cleanup" ? std::string(tr("Rangement"))
                      : as == "console" ? std::string(tr("Installation par la console")) : as == "image" ? std::string(tr("Montage (ShadowMount)")) : std::string(tr("Installation (Kraken)"));
    if (t.state == "done") return rep["note"].as_string().empty() ? std::string(tr("Installé")) + " · " + place_text(rep["target"].as_string()) : std::string(tr(rep["note"].as_string().c_str()));
    std::string line = trf("Étape %d sur %d", cur + 1, n) + " · " + label;
    if (t.total) line += " · " + trf("%d %%", static_cast<int>(std::min<std::uint64_t>(100, t.done * 100 / t.total)));
    if (t.speed > 0) line += " · " + size_text(static_cast<std::uint64_t>(t.speed)) + "/s";
    if (rep["eta"].as_int() > 0 && t.state == "running") line += " · " + std::string(tr("reste")) + " ~" + duration_text(static_cast<double>(rep["eta"].as_int()));
    return line;
}

void Ui::input_tr_files(std::uint32_t k) {
    const int side = fl_step_;
    const int np = static_cast<int>(fl_places_.items().size());
    if (fl_zone_ == 0) {
        if (k & key::up) fl_pcur_ = std::max(0, fl_pcur_ - 1);
        if (k & key::down) fl_pcur_ = std::min(std::max(0, np - 1), fl_pcur_ + 1);
        if (k & (key::cross | key::right)) {
            if (fl_pcur_ != fl_place_[side] || fl_entries_[side].items().empty() || fl_path_[side].empty()) fl_open(side, fl_pcur_, "");
            fl_zone_ = 1;
        }
        if (k & key::circle) {
            if (side == 1) { fl_step_ = 0; fl_pcur_ = std::max(0, fl_place_[0]); }
            else if (fl_from_downloads_) { fl_from_downloads_ = false; tr_screen_ = 0; tab_ = downloads; }  // ouvert depuis Téléchargements : on y revient
            else { tr_screen_ = 0; tr_zone_ = 3; tr_opt_ = 1; }
        }
        return;
    }
    const auto& ents = fl_entries_[side].items();
    const int extra = side == 1 || !fl_sel_.empty() ? 1 : 0, count = 1 + static_cast<int>(ents.size()) + extra;
    if (k & key::up) fl_row_ = std::max(0, fl_row_ - 1);
    if (k & key::down) fl_row_ = std::min(count - 1, fl_row_ + 1);
    // Règle des touches : ○ (ou ←) = dossier parent ; à la racine de l'endroit, retour à la liste des endroits.
    if (k & (key::circle | key::left)) {
        const auto& pl = fl_places_.items();
        std::string root = fl_place_[side] >= 0 && fl_place_[side] < static_cast<int>(pl.size()) ? pl[static_cast<std::size_t>(fl_place_[side])]["root"].as_string() : std::string();
        if (root.empty()) root = "/";
        if (fl_path_[side] == root || fl_path_[side] == "/" || fl_path_[side].empty()) {
            // Ouvert depuis Téléchargements (un lien reçu) : à la racine du partage, ○ ramène à Téléchargements, au même endroit.
            if (fl_from_downloads_ && side == 0 && (k & key::circle)) { fl_from_downloads_ = false; tr_screen_ = 0; tab_ = downloads; return; }
            fl_zone_ = 0; fl_pcur_ = std::max(0, fl_place_[side]);
        }
        else fl_open(side, fl_place_[side], fl_parent(fl_path_[side]));
        return;
    }
    const bool parent_row = fl_row_ == 0, mk_row = extra && fl_row_ == count - 1;
    const Json* e = !parent_row && !mk_row && fl_row_ - 1 < static_cast<int>(ents.size()) ? &ents[static_cast<std::size_t>(fl_row_ - 1)] : nullptr;
    if (side == 0) {
        if ((k & key::cross) && mk_row) {  // « Suivant : choisir la destination »
            fl_step_ = 1; fl_zone_ = 1;
            if (fl_place_[1] < 0) fl_place_[1] = fl_place_[0];
            fl_open(1, fl_place_[1], fl_path_[1]);
            return;
        }
        // ✕ ouvre un dossier (un fichier : le coche) ; L2 coche ; △ passe à la destination.
        if (k & key::cross) {
            if (parent_row) fl_open(0, fl_place_[0], fl_parent(fl_path_[0]));
            else if (e && (*e)["dir"].as_bool()) fl_open(0, fl_place_[0], fl_child(fl_path_[0], (*e)["name"].as_string()));
            else if (e) { const std::string n = (*e)["name"].as_string(); if (fl_sel_.count(n)) fl_sel_.erase(n); else fl_sel_.insert(n); }
        }
        if ((k & key::l2) && e) { const std::string n = (*e)["name"].as_string(); if (fl_sel_.count(n)) fl_sel_.erase(n); else fl_sel_.insert(n); }
        if ((k & key::square) && e && installable_entry(*e) && fl_place_[0] >= 0) {  // Carré : Installer… (le jeu sous le curseur)
            const Json& sp = fl_places_.items()[static_cast<std::size_t>(fl_place_[0])];
            open_install_from(sp, fl_child(fl_path_[0], (*e)["name"].as_string()), (*e)["name"].as_string(), static_cast<std::uint64_t>((*e)["size"].as_int()), (*e)["dir"].as_bool());
            return;
        }
        if ((k & key::options) && !fl_sel_.empty()) { files_delete_flow(); return; }
        if ((k & key::options) && fl_place_[0] >= 0) {  // rien de coché : ce dossier (ou celui sous le curseur) devient une bibliothèque de jeux
            const Json& sp = fl_places_.items()[static_cast<std::size_t>(fl_place_[0])];
            const std::string dir = e && (*e)["dir"].as_bool() ? fl_child(fl_path_[0], (*e)["name"].as_string()) : fl_path_[0];
            if (sp["kind"].as_string() == "switch" || dir.empty()) return;
            const std::string pid = sp["id"].as_string(), label = sp["label"].as_string();
            open_actions(label + " · " + dir, {
                {tr("Utiliser comme bibliothèque de jeux"), [this, pid, dir] {
                    Json b = Json::object(); b.set("place", pid); b.set("path", dir);
                    model_.command("POST", "/api/v2/gamelibs/add", b.dump(), [this](const std::string& e2, const std::string&) {
                        post_toast(e2.empty() ? tr("Bibliothèque de jeux ajoutée : ses jeux apparaissent bientôt dans « À installer »") : e2);
                    });
                    gamelib_at_ = 0;
                }},
                {tr("Annuler"), [] {}}});
            popup_note_ = tr("Ses jeux (images, .pkg, dossiers de jeu) sont lus en fond et montrés dans l'Accueil et la Bibliothèque, prêts à installer. Rien n'y est modifié.");
            return;
        }
        if ((k & (key::r2 | key::triangle)) && !fl_sel_.empty()) {
            fl_step_ = 1; fl_zone_ = 1;
            if (fl_place_[1] < 0) fl_place_[1] = fl_place_[0];
            fl_open(1, fl_place_[1], fl_path_[1]);
        }
        return;
    }
    if (k & key::cross) {
        if (parent_row) fl_open(1, fl_place_[1], fl_parent(fl_path_[1]));
        else if (mk_row) {
            open_keyboard(tr("Nom du nouveau dossier"), "", [this](const std::string& name) {
                if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos) { toast(tr("Nom de dossier invalide")); return; }
                const std::string path = fl_child(fl_path_[1], name), id = fl_places_.items()[static_cast<std::size_t>(fl_place_[1])]["id"].as_string();
                Json b = Json::object();
                b.set("place", id);
                b.set("path", path);
                model_.command("POST", "/api/v2/files/mkdir", b.dump(), [this, path](const std::string& err, const std::string&) {
                    post_ui([this, path, err] { if (!err.empty()) toast(err); else fl_open(1, fl_place_[1], path); });
                });
            });
        } else if (e && (*e)["dir"].as_bool()) fl_open(1, fl_place_[1], fl_child(fl_path_[1], (*e)["name"].as_string()));
    }
    if (k & key::triangle) {  // choisir ce dossier : Copier ici / Déplacer ici
        const auto& pl = fl_places_.items();
        if (fl_place_[0] < 0 || fl_place_[1] < 0 || fl_sel_.empty()) return;
        const Json& sp = pl[static_cast<std::size_t>(fl_place_[0])];
        const Json& dp = pl[static_cast<std::size_t>(fl_place_[1])];
        Json body = Json::object();
        body.set("src_place", sp["id"]); body.set("src_dir", fl_path_[0]);
        body.set("dst_place", dp["id"]); body.set("dst_dir", fl_path_[1]);
        Json names = Json::array();
        for (const auto& n : fl_sel_) names.push(n);
        body.set("names", names);
        // Depuis un lien reçu (lecture seule) : un téléchargement, suivi dans Téléchargements ; jamais « Déplacer ».
        if (sp["readonly"].as_bool()) {
            open_actions(trf("%d élément(s) → %s", static_cast<int>(fl_sel_.size()), fl_path_[1].c_str()), {
                {tr("Télécharger ici"), [this, body] {
                    Json b = body;
                    b.set("move", false);
                    model_.command("POST", "/api/v2/files/copy", b.dump(), [this](const std::string& err, const std::string&) {
                        post_toast(err.empty() ? std::string(tr("Téléchargement lancé : suivez-le dans Téléchargements")) : err);
                    });
                    fl_sel_.clear(); fl_step_ = 0; tr_screen_ = 0; tab_ = downloads; dl_zone_ = 1; dl_row_ = 0;
                }},
                {tr("Annuler"), [] {}},
            });
            popup_note_ = tr("Pause et reprise sans repartir de zéro. Chaque fichier est vérifié ; rien n'est jamais écrasé.");
            return;
        }
        auto launch = [this, body](bool move) {
            Json b = body;
            b.set("move", move);
            model_.command("POST", "/api/v2/files/copy", b.dump(), [this, move](const std::string& err, const std::string&) {
                post_toast(err.empty() ? std::string(move ? tr("Déplacement lancé : suivez-le dans Transferts en cours") : tr("Copie lancée : suivez-la dans Transferts en cours")) : err);
            });
            fl_sel_.clear(); fl_step_ = 0; tr_screen_ = 2; tr_tab_ = -1; tr_zone_ = 1; tr_task_ = 0;
        };
        open_actions(trf("%d élément(s) → %s", static_cast<int>(fl_sel_.size()), fl_path_[1].c_str()), {
            {tr("Copier ici"), [launch] { launch(false); }},
            {tr("Déplacer ici"), [launch] { launch(true); }},
            {tr("Annuler"), [] {}},
        });
        popup_note_ = std::string(tr("Rien n'est jamais écrasé : un fichier identique est sauté, un fichier différent est gardé à côté « (2) ». Chaque fichier est vérifié.")) + " " +
                      tr("Déplacer : les originaux sont retirés seulement après une copie vérifiée de tout.");
    }
}

// Copie « Fichiers » annulée ou en échec : retirer ce qu'elle a créé (deux confirmations), ou la retirer de la liste.
// Transfert en vérification : arrêter seulement la vérification (copie gardée) ou annuler tout le transfert.
void Ui::verify_menu(const Task& t) {
    const std::string id = t.id;
    open_actions(tr("Vérification en cours"), {
        {tr("Arrêter la vérification (garder la copie)"), [this, id] {
            model_.command("POST", "/api/v2/tasks/" + id + "/skip-verify", "{}", [this](const std::string& e, const std::string&) {
                post_toast(e.empty() ? std::string(tr("Vérification arrêtée : la copie est gardée, marquée non vérifiée")) : e);
            });
        }},
        {tr("Annuler le transfert (la copie est retirée)"), [this, id] { model_.command("POST", "/api/v2/tasks/" + id + "/cancel", "{}"); }},
        {tr("Fermer"), [] {}},
    });
    popup_note_ = tr("Pause et redémarrage ne perdent rien : le transfert reprend là où il s'est arrêté. Un déplacement non vérifié garde l'original.");
}

void Ui::files_task_menu(const Task& t) {
    const std::string id = t.id;
    const int copied = static_cast<int>(t.report["copied"].as_int());
    open_actions(tr("Copie interrompue"), {
        {tr("Retirer les fichiers copiés…"), [this, id, copied] {
            open_actions(tr("Retirer les fichiers que cette copie a créés ?"), {
                {tr("Oui, retirer ces fichiers"), [this, id] {
                    model_.command("POST", "/api/v2/tasks/" + id + "/cleanup", "{}", [this](const std::string& e, const std::string&) {
                        post_toast(e.empty() ? std::string(tr("Retrait en cours…")) : e);
                    });
                }},
                {tr("Annuler"), [] {}},
            });
            popup_note_ = (copied > 0 ? trf("%d fichier(s) créé(s) par cette copie.", copied) + " " : std::string()) +
                          tr("Seulement ce que cette copie a créé : un fichier qui était déjà là n'est jamais touché, ni rien d'autre.");
        }},
        {tr("Retirer de la liste"), [this, id] { model_.command("POST", "/api/v2/tasks/" + id + "/remove", "{}"); }},
        {tr("Fermer"), [] {}},
    });
    popup_note_ = tr("Les fichiers déjà copiés sont restés à destination.");
}

// « Supprimer » (Fichiers, côté DEPUIS) : plusieurs validations. 1) la liste de ce qui part, « Continuer » ;
// 2) maintenir Carré 5 s. Le moteur exige aussi sa propre confirmation et refuse les endroits protégés.
void Ui::files_delete_flow() {
    const auto& pl = fl_places_.items();
    if (fl_place_[0] < 0 || static_cast<std::size_t>(fl_place_[0]) >= pl.size() || fl_sel_.empty()) return;
    const Json& place = pl[static_cast<std::size_t>(fl_place_[0])];
    if (place["kind"].as_string() == "peer") { toast(tr("Suppression sur l'autre PS5 : pas encore possible")); return; }
    if (place["readonly"].as_bool()) { toast(tr("Partage en lecture seule")); return; }
    const std::string place_id = place["id"].as_string(), dir = fl_path_[0];
    std::vector<std::string> names(fl_sel_.begin(), fl_sel_.end());
    std::uint64_t bytes = 0;
    int folders = 0;
    for (const auto& e : fl_entries_[0].items())
        if (fl_sel_.count(e["name"].as_string())) { if (e["dir"].as_bool()) ++folders; else bytes += static_cast<std::uint64_t>(e["size"].as_int()); }
    std::string list;
    for (std::size_t i = 0; i < names.size() && i < 6; ++i) list += (list.empty() ? "" : "\n") + std::string("• ") + names[i];
    if (names.size() > 6) list += "\n" + trf("… et %d autre(s)", static_cast<int>(names.size() - 6));
    std::string note = place["label"].as_string() + " · " + dir + "\n" + list + "\n";
    if (bytes) note += trf("Fichiers : %s", size_text(bytes).c_str()) + (folders ? " · " : "");
    if (folders) note += trf("%d dossier(s), avec tout leur contenu", folders);
    note += "\n" + std::string(tr("Définitif : pas de corbeille."));
    const int n = static_cast<int>(names.size());
    open_actions(trf("Supprimer %d élément(s) ?", n), {
        {tr("Continuer"), [this, place_id, dir, names, n] {
            open_hold_confirm(trf("Supprimer définitivement %d élément(s) ?", n),
                              tr("Ils ne pourront plus être remis."),
                              [this, place_id, dir, names] {
                Json b = Json::object();
                b.set("place", place_id);
                b.set("dir", dir);
                Json a = Json::array();
                for (const auto& x : names) a.push(x);
                b.set("names", a);
                b.set("confirm", "SUPPRIMER");
                model_.command("POST", "/api/v2/files/delete", b.dump(), [this](const std::string& err, const std::string&) {
                    post_ui([this, err] {
                        if (!err.empty()) { toast(err); return; }
                        fl_sel_.clear();
                        toast(tr("Suppression lancée : suivez-la dans Transferts en cours"));
                    });
                });
            });
        }},
        {tr("Annuler"), [] {}},
    });
    popup_note_ = note;
}

// « Désinstaller » : 1) ce qui va se passer, garder (par défaut) ou supprimer l'image ;
// 2) Carré maintenu 5 s. Le travail et les vérifications (jeu fermé, parties sauvegardées d'abord) se font dans le moteur
// de la console qui a le jeu — ici ou sur une PS5 jumelée.
void Ui::uninstall_flow(const std::string& inst, const std::string& console_name, const std::string& title_id, const std::string& title, const std::string& detail) {
    // D'abord, demander au moteur de la console qui a le jeu comment il se désinstalle (ShadowMountPlus ou la console)
    // et ce qui peut partir avec (son image, son dossier, son .pkg — ou rien pour un jeu installé par la console).
    const std::string url = inst.empty() ? "/api/v2/games/uninstall-info?title_id=" + url_encode(title_id)
                                         : "/api/v2/link/peer-uninstall-info?instance=" + url_encode(inst) + "&title_id=" + url_encode(title_id);
    model_.command("GET", url, "", [this, inst, console_name, title_id, title, detail](const std::string& e, const std::string& body) {
        Json info;
        if (!e.empty() || !Json::parse(body, info)) info = Json::object();  // inconnu : comme avant (une image)
        post_ui([this, inst, console_name, title_id, title, detail, info] { uninstall_menu(inst, console_name, title_id, title, detail, info); });
    });
}

void Ui::uninstall_menu(const std::string& inst, const std::string& console_name, const std::string& title_id, const std::string& title, const std::string& detail, const Json& info) {
    const std::string kind = info.has("kind") ? info["kind"].as_string() : std::string("image");
    const bool by_console = info["by"].as_string() == "console";
    auto go = [this, inst, console_name, title_id, title, kind](bool delete_source) {
        const std::string q = !delete_source ? trf("Désinstaller %s ?", title.c_str()) : kind == "pkg" ? trf("Désinstaller %s et supprimer son .pkg ?", title.c_str())
                            : kind == "folder" ? trf("Désinstaller %s et supprimer son dossier ?", title.c_str()) : trf("Désinstaller %s et supprimer son image ?", title.c_str());
        open_hold_confirm(q, tr("Le jeu est retiré de la console ; vos parties restent."),
                          [this, inst, console_name, title_id, title, delete_source] {
            Json b = Json::object();
            if (!inst.empty()) b.set("instance", inst);
            b.set("title_id", title_id);
            b.set("delete_source", delete_source);
            b.set("confirm", "DESINSTALLER");
            model_.command("POST", inst.empty() ? "/api/v2/games/uninstall" : "/api/v2/link/peer-uninstall", b.dump(),
                           [this, console_name, title](const std::string& err, const std::string&) {
                post_toast(!err.empty() ? err : console_name.empty() ? trf("Désinstallation de %s lancée : suivez-la dans Tâches", title.c_str())
                                                                     : trf("%s : désinstallation de %s lancée", console_name.c_str(), title.c_str()));
            });
        }, tr("Maintenez Carré 5 secondes pour confirmer"));
    };
    std::string note = std::string(tr("Vos parties sont sauvegardées d'abord (copie restaurable) et restent sur la console.")) + "\n" +
                       (kind == "pkg" ? tr("Lancé depuis son .pkg (Kraken) : la console le désinstalle elle-même.")
                        : by_console ? tr("Installé par la console : elle le désinstalle elle-même ; rien d'autre à supprimer.")
                                     : tr("Le jeu est retiré de ShadowMountPlus puis désinstallé."));
    if (!detail.empty()) note += "\n" + detail;
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    if (kind == "pkg") {
        acts.push_back({tr("Désinstaller et garder le .pkg"), [go] { go(false); }});
        acts.push_back({tr("Désinstaller et supprimer le .pkg"), [go] { go(true); }});
    } else if (kind == "folder") {
        acts.push_back({tr("Désinstaller et garder le dossier"), [go] { go(false); }});
        acts.push_back({tr("Désinstaller et supprimer le dossier"), [go] { go(true); }});
    } else if (kind == "image") {
        acts.push_back({tr("Désinstaller et garder l'image"), [go] { go(false); }});
        acts.push_back({tr("Désinstaller et supprimer l'image"), [go] { go(true); }});
    } else {
        acts.push_back({tr("Désinstaller"), [go] { go(false); }});
    }
    acts.push_back({tr("Annuler"), [] {}});
    open_actions(console_name.empty() ? trf("Désinstaller %s de cette PS5 ?", title.c_str()) : trf("Désinstaller %s de %s ?", title.c_str(), console_name.c_str()), std::move(acts));
    popup_note_ = note;
}

// Autre PS5 : la liste de ses jeux et applis installés, puis le même parcours (le travail se fait là-bas).
void Ui::peer_uninstall_list(const std::string& inst, const std::string& name) {
    model_.command("GET", "/api/v2/link/peer?instance=" + inst + "&what=items", "", [this, inst, name](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j)) { post_toast(e.empty() ? std::string(tr("Lecture impossible")) : e); return; }
        post_ui([this, inst, name, j] {
            std::vector<std::pair<std::string, std::function<void()>>> rows;
            const Json& list = j.is_array() ? j : j["items"];
            for (const auto& it : list.items()) {
                const std::string kind = it["kind"].as_string(), key = it["key"].as_string(), tid = it["title_id"].as_string(), title = it["title"].as_string();
                if ((kind != "game_ps5" && kind != "game_ps4" && kind != "app") || key.rfind("save:", 0) == 0 || tid.size() != 9 || pbc::is_ours(tid)) continue;
                if (tid.rfind("PPSA", 0) != 0 && tid.rfind("CUSA", 0) != 0) continue;
                const std::string detail = tr(it["image_type"].as_string().c_str());
                rows.push_back({title + (detail.empty() ? std::string() : "  ·  " + detail), [this, inst, name, tid, title, detail] { uninstall_flow(inst, name, tid, title, detail); }});
            }
            if (rows.empty()) { toast(tr("Aucun jeu à désinstaller là-bas")); return; }
            rows.push_back({tr("Fermer"), [] {}});
            open_actions(trf("Désinstaller un jeu sur %s", name.c_str()), std::move(rows));
        });
    });
}

// ---- Bibliothèques de jeux non installés (maquette docs/maquettes/bibliotheque-nas.html) -------------------------
// L'index du moteur (dossiers déclarés : NAS, nuages, USB, l'autre PS5), relu toutes les 60 s seulement sur l'Accueil
// et la Bibliothèque : une liste déjà prête, rien n'est lu sur le réseau depuis l'écran.
void Ui::load_gamelib() {
    if (gamelib_at_ && now_ - gamelib_at_ < 60000) return;
    gamelib_at_ = now_ ? now_ : 1;
    model_.command("GET", "/api/v2/gamelibs/games", "", [this](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j) || !j.is_object()) return;
        post_ui([this, j] { gamelib_ = j; });
    });
}

// Un par jeu (le premier trouvé), absents de cette PS5 (sauvegarde seule comprise), dans l'ordre des titres.
std::vector<std::size_t> Ui::gamelib_missing() const {
    std::vector<std::size_t> out;
    if (!gamelib_.is_object()) return out;
    std::set<std::string> here, seen;
    for (const auto& it : snap_->items) if (!it.title_id.empty() && it.key.rfind("save:", 0) != 0) here.insert(it.title_id);
    const Json& games = gamelib_["games"];
    for (std::size_t i = 0; i < games.size(); ++i) {
        const std::string tid = games[i]["title_id"].as_string();
        const std::string k = tid.empty() ? games[i]["path"].as_string() : tid;
        if ((!tid.empty() && here.count(tid)) || !seen.insert(k).second) continue;
        out.push_back(i);
    }
    auto low = [](std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
    std::sort(out.begin(), out.end(), [&games, &low](std::size_t a, std::size_t b) { return low(games[a]["title"].as_string()) < low(games[b]["title"].as_string()); });
    return out;
}

// Un jeu d'une bibliothèque : d'où il vient, son format, et « Installer… » (la PS5 et le disque cibles).
void Ui::open_gamelib_game(const Json& g) {
    if (!fl_places_.is_array()) {  // les cibles possibles : celles de Fichiers
        model_.command("GET", "/api/v2/files/places", "", [this, g](const std::string& e, const std::string& body) {
            Json j;
            if (!e.empty() || !Json::parse(body, j) || !j.is_array()) { post_toast(e.empty() ? std::string(tr("Réponse illisible")) : e); return; }
            post_ui([this, j, g] { if (!fl_places_.is_array()) fl_places_ = j; open_gamelib_game(g); });
        });
        return;
    }
    const std::string path = g["path"].as_string();
    const auto slash = path.find_last_of('/');
    const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    Json src = Json::object();
    src.set("id", g["place"]); src.set("label", g["place_label"]); src.set("platform", g["platform"]);
    const std::uint64_t bytes = static_cast<std::uint64_t>(g["size"].as_int());
    const bool dir = g["dir"].as_bool();
    Json alt;  // le .pkg (ou l'image) rangé à côté : l'autre format proposé
    for (const auto& v : g["variants"].items())
        if ((v["container"].as_string() == "pkg") != (g["container"].as_string() == "pkg") && !v["dir"].as_bool()) { alt = v; break; }
    std::string on_peer;
    for (const auto& p : peer_games_.items())
        for (const auto& pg : p["games"].items()) if (pg["title_id"].as_string() == g["title_id"].as_string()) on_peer = p["name"].as_string();
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    acts.push_back({tr("Installer…"), [this, src, path, name, bytes, dir, alt, title = g["title"].as_string()] { open_install_from(src, path, name, bytes, dir, alt, title); }});
    // Ses mises à jour et ses DLC en .pkg : installés par la console, une fois le jeu installé (même parcours : la PS5, puis le format).
    auto extra = [&](const Json& x, const std::string& label, const std::string& shown) {
        const std::string xp = x["path"].as_string(), xn = xp.substr(xp.find_last_of('/') + 1);
        const std::uint64_t xs = static_cast<std::uint64_t>(x["size"].as_int());
        acts.push_back({label, [this, src, xp, xn, xs, shown] { open_install_from(src, xp, xn, xs, false, Json(), shown); }});
    };
    for (const auto& u : g["updates"].items()) {
        const std::string v = u["version"].as_string();
        extra(u, v.empty() ? std::string(tr("Installer la mise à jour…")) : trf("Installer la mise à jour %s…", v.c_str()),
              g["title"].as_string() + " · " + (v.empty() ? std::string(tr("mise à jour")) : trf("mise à jour %s", v.c_str())));
    }
    for (const auto& d : g["dlcs"].items()) {
        std::string dn = d["path"].as_string();
        dn = dn.substr(dn.find_last_of('/') + 1);
        if (dn.size() > 4) dn.resize(dn.size() - 4);
        extra(d, trf("Installer le DLC « %s »…", dn.c_str()), g["title"].as_string() + " · DLC " + dn);
    }
    acts.push_back({tr("Fermer"), [] {}});
    open_actions(g["title"].as_string(), std::move(acts));
    const std::string main_pd = g["container"].as_string() == "pkg" ? pkg_desc(g["pkg"]) : "";
    std::string note = trf("Sur %s", g["place_label"].as_string().c_str()) + " · " + (dir ? std::string(tr("dossier")) : !main_pd.empty() ? main_pd : "." + g["container"].as_string());
    if (bytes) note += " · " + size_text(bytes);
    if (!g["platform"].as_string().empty()) { std::string pl = g["platform"].as_string(); for (auto& c : pl) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); note += " · " + pl; }
    if (!g["version"].as_string().empty()) note += " · " + trf("Version %s", g["version"].as_string().c_str());
    if (!g["title_id"].as_string().empty()) note += " · " + g["title_id"].as_string();
    // L'autre format, les mises à jour et les DLC en .pkg (jamais pris pour le jeu), un backport.
    if (alt.is_object()) { const std::string d = alt["container"].as_string() == "pkg" ? pkg_desc(alt["pkg"]) : ""; note += " · " + trf("aussi en %s", (d.empty() ? "." + alt["container"].as_string() : d).c_str()); }
    const std::size_t nu = g["updates"].size(), nd = g["dlcs"].size();
    if (nu == 1) note += " · " + (g["updates"][static_cast<std::size_t>(0)]["version"].as_string().empty() ? std::string(tr("une mise à jour en .pkg")) : trf("mise à jour %s en .pkg", g["updates"][static_cast<std::size_t>(0)]["version"].as_string().c_str()));
    else if (nu > 1) note += " · " + trf("%d mises à jour en .pkg", static_cast<int>(nu));
    if (nd) note += " · " + trf("%d DLC en .pkg", static_cast<int>(nd));
    if (g["backport"].as_bool()) note += " · " + (g["backport_fw"].as_string().empty() ? std::string(tr("backport disponible")) : trf("backport disponible (%s)", g["backport_fw"].as_string().c_str()));
    if (!on_peer.empty()) note += " · " + trf("déjà sur %s", on_peer.c_str());
    popup_note_ = note + "\n" + path;
}

// Paramètres › Bibliothèques de jeux : les dossiers déclarés ; Relire, Retirer. On en ajoute depuis Fichiers.
void Ui::open_gamelibs() {
    model_.command("GET", "/api/v2/gamelibs", "", [this](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j)) { post_toast(e.empty() ? std::string(tr("Réponse illisible")) : e); return; }
        post_ui([this, j] {
            std::vector<std::pair<std::string, std::function<void()>>> acts;
            for (const auto& l : j["libs"].items()) {
                const std::string place = l["place"].as_string(), path = l["path"].as_string();
                const std::string label = l["label"].as_string().empty() ? std::string(tr("appareil absent")) : l["label"].as_string();
                const std::string state = l["scanning"].as_bool() ? std::string(tr("lecture…")) : l["error"].as_string() == "lecture incomplète" ? std::string(tr("lecture incomplète")) : !l["error"].as_string().empty() ? std::string(tr("injoignable"))
                                        : l["scanned_at"].as_int() ? trf("%d jeu(x)", static_cast<int>(l["games"].as_int())) : std::string(tr("pas encore lu"));
                acts.push_back({label + " · " + path + " · " + state, [this, place, path, label] {
                    open_actions(label + " · " + path, {
                        {tr("Relire maintenant"), [this, place, path] {
                            Json b = Json::object(); b.set("place", place); b.set("path", path);
                            model_.command("POST", "/api/v2/gamelibs/rescan", b.dump(), [this](const std::string& e2, const std::string&) { post_toast(e2.empty() ? tr("Relecture demandée") : e2); });
                            gamelib_at_ = 0;
                        }},
                        {tr("Retirer cette bibliothèque"), [this, place, path] {
                            Json b = Json::object(); b.set("place", place); b.set("path", path);
                            model_.command("POST", "/api/v2/gamelibs/remove", b.dump(), [this](const std::string& e2, const std::string&) { post_toast(e2.empty() ? tr("Bibliothèque retirée (rien n'est effacé)") : e2); });
                            gamelib_at_ = 0;
                        }},
                        {tr("Annuler"), [] {}}});
                }});
            }
            acts.push_back({tr("Ajouter un dossier…"), [this] { tab_ = transfers; tr_screen_ = 5; fl_step_ = 0; fl_zone_ = 0; fl_row_ = fl_top_ = 0; fl_sel_.clear(); toast(tr("Fichiers : ouvrez le dossier des jeux, puis Options › « Utiliser comme bibliothèque de jeux »")); }});
            acts.push_back({tr("Fermer"), [] {}});
            open_actions(tr("Bibliothèques de jeux"), std::move(acts));
            popup_note_ = tr("Des dossiers où sont rangés des jeux pas forcément installés (NAS, nuage, disque USB, l'autre PS5) : lus en fond, montrés dans l'Accueil et la Bibliothèque (« À installer »). Rien n'y est jamais modifié.");
        });
    });
}

// ---- Sauvegarde complète › Restaurer : l'archive, son bilan, le plan (lecture seule), puis la restauration -----------

namespace {
std::string fr_date(std::int64_t t) {
    if (t <= 0) return "?";
    const std::time_t tt = static_cast<std::time_t>(t);
    std::tm tmv{};
    ::localtime_r(&tt, &tmv);
    char b[32];
    std::strftime(b, sizeof b, "%d/%m/%Y %H:%M", &tmv);
    return b;
}
const char* fr_step_name(const std::string& id) {
    if (id == "settings") return N_("Réglages et démarrage");
    if (id == "accounts") return N_("Comptes");
    if (id == "saves") return N_("Sauvegardes de jeux");
    if (id == "homebrew") return N_("Applications homebrew et leurs données");
    if (id == "games") return N_("Jeux");
    if (id == "images") return N_("Images des jeux");
    if (id == "captures") return N_("Captures et vidéos");
    return N_("Système (expert)");
}
}  // namespace

// Où la remettre : cette PS5, ou une PS5 jumelée (c'est elle qui lit l'archive et restaure).
void Ui::fr_open_archive() {
    std::vector<std::pair<std::string, std::function<void()>>> rows;
    if (link_peers_.is_array())
        for (const auto& p : link_peers_.items()) {
            if (!p["paired"].as_bool()) continue;
            bool cap = false;
            for (const auto& c : p["caps"].items()) if (c.as_string() == "full_restore") cap = true;
            const std::string inst = p["instance"].as_string(), name = p["name"].as_string().empty() ? inst : p["name"].as_string();
            if (!p["online"].as_bool())
                rows.push_back({trf("Sur %s", name.c_str()) + " · " + tr("injoignable"), [this, name] { toast(trf("%s ne répond pas : allumez-la, puis réessayez", name.c_str())); }});
            else if (!cap)
                rows.push_back({trf("Sur %s", name.c_str()) + " · " + tr("à mettre à jour d'abord"), [this, name] { toast(trf("Mettez %s à jour pour qu'elle puisse restaurer", name.c_str())); }});
            else rows.push_back({trf("Sur %s", name.c_str()) + " · " + tr("c'est elle qui restaure"), [this, inst, name] { fr_load(inst, name); }});
        }
    if (rows.empty()) { fr_load("", ""); return; }
    rows.insert(rows.begin(), {tr("Sur cette PS5"), [this] { fr_load("", ""); }});
    open_actions(tr("Où la remettre ?"), std::move(rows));
}

void Ui::fr_load(const std::string& on, const std::string& name) {
    const Json& a = fr_archives_["archives"][static_cast<std::size_t>(fr_sel_)];
    const std::string q = "?place=" + url_encode(a["place"].as_string()) + "&bundle=" + url_encode(a["bundle"].as_string());
    fr_on_ = on;
    fr_on_name_ = name;
    fr_peer_ = Json();
    fr_peer_live_ = false;
    fr_report_ = Json();
    fr_plan_ = Json();
    fr_off_.clear();
    fr_map_.clear();
    fr_map_init_ = false;
    fr_force_.clear();
    fr_row_ = 0;
    fr_stage_ = 1;
    model_.command("GET", "/api/v2/fullbackup/report" + q, "", [this](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j)) { j = Json::object(); j.set("error", e.empty() ? std::string("?") : e); }
        std::lock_guard<std::mutex> l(async_mu_);
        pending_fr_report_ = std::move(j);
        has_pending_fr_report_ = true;
    });
    model_.command("GET", "/api/v2/fullbackup/restore-plan" + q + (on.empty() ? std::string() : "&on=" + url_encode(on)), "", [this](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j)) { j = Json::object(); j.set("error", e.empty() ? std::string("?") : e); }
        std::lock_guard<std::mutex> l(async_mu_);
        pending_fr_plan_ = std::move(j);
        has_pending_fr_plan_ = true;
    });
}

void Ui::fr_show(const std::string& place, const std::string& bundle) {
    Json a = Json::object();
    a.set("place", place);
    a.set("bundle", bundle);
    Json list = Json::array();
    list.push(a);
    fr_archives_ = Json::object();
    fr_archives_.set("archives", list);
    fr_loaded_ = now_;  // la liste complète se relira en revenant à l'étape 1
    fr_sel_ = 0;
    tab_ = transfers;
    tr_screen_ = 3;
    tr_full_mode_ = 1;
    tr_zone_ = 1;
    fr_load("", "");  // le bilan de cette archive, sur cette PS5
}

void Ui::fr_details(const std::string& cat, bool restore) {
    std::string path = "/api/v2/fullbackup/details?cat=" + url_encode(cat);
    if (restore) {
        const Json& a = fr_archives_["archives"][static_cast<std::size_t>(fr_sel_)];
        path += "&place=" + url_encode(a["place"].as_string()) + "&bundle=" + url_encode(a["bundle"].as_string());
        if (!fr_on_.empty()) path += "&on=" + url_encode(fr_on_);  // le détail vu par l'autre PS5
    }
    std::string name = cat;
    for (const auto& c : full_cats) if (cat == c.id) name = tr(c.name);
    model_.command("GET", path, "", [this, name, restore, cat](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j)) { post_toast(e.empty() ? std::string(tr("Réponse illisible")) : e); return; }
        if (j["computing"].as_bool() && !j["entries"].size()) { post_toast(tr("Calcul des détails… réessayez dans un instant.")); return; }
        post_ui([this, j, name, restore, cat] {
            const auto devs = tr_devices();
            std::vector<std::pair<std::string, std::function<void()>>> rows;
            std::vector<ChkRow> chk;
            int newer = 0;
            for (const auto& x : j["entries"].items()) newer += static_cast<int>(x["newer_here"].as_int());
            if (restore && newer) {  // « Remplacer quand même » : l'état d'ici est d'abord mis de côté, comme le reste
                const bool on = fr_force_.count(cat) > 0;
                rows.push_back({on ? trf("Garder les %d plus récent(s) ici", newer) : trf("Remplacer quand même les %d plus récent(s) ici", newer), [this, cat, on] {
                    if (on) fr_force_.erase(cat); else fr_force_.insert(cat);
                    toast(on ? tr("Les plus récents ici seront gardés") : tr("Ils seront remplacés ; leur état actuel est d'abord mis de côté sur la console"));
                }});
            }
            for (const auto& x : j["entries"].items()) {
                std::string line = x["label"].as_string();
                const std::string st = x["state"].as_string();
                if (restore) {
                    if (st == "manual") line += " · " + std::string(tr("à la main"));
                    else {
                        line += " · " + trf("%d déjà là (même taille, même date) · %d à remettre", static_cast<int>(x["same"].as_int()), static_cast<int>(x["restore"].as_int()));
                        if (x["newer_here"].as_int()) line += " · " + trf("%d plus récent(s) ici, gardé(s)", static_cast<int>(x["newer_here"].as_int()));
                    }
                    const std::string why = x["to_check"].as_string();
                    if (!why.empty()) line += " · " + std::string(tr("à voir")) + " : " + (why == "no_image" ? tr("pas d'image dans l'archive") : why == "empty" ? tr("image vide") : tr("non vérifiée"));
                } else {
                    line += " · " + size_text(static_cast<std::uint64_t>(x["bytes"].as_int()));
                    if (st == "elsewhere") {
                        std::string where = x["place"].as_string();
                        for (const auto& d : devs) if (d.id == where) where = d.name;
                        line += " · " + trf("déjà sur %s, pas recopiée", where.c_str());
                    } else if (st == "copy") line += " · " + std::string(tr("copiée (seulement sur l'interne)"));
                }
                if (!restore && (cat == "homebrew" || cat == "images" || cat == "saves" || cat == "captures" || cat == "accounts")) {  // B21 : mode sélection
                    const std::string id = x["id"].as_string();
                    const std::string p = cat == "homebrew" ? (id.rfind("user/", 0) == 0 ? "/" : "/data/") + id : cat + ":" + id;
                    chk.push_back({x["label"].as_string().empty() ? id : x["label"].as_string(), p, static_cast<std::uint64_t>(x["bytes"].as_int())});
                    continue;
                }
                rows.push_back({line, [] {}});
            }
            if (!chk.empty()) { chk_title_ = name; chk_rows_ = std::move(chk); chk_row_ = 0; chk_open_ = true; return; }  // l'écran à cocher
            if (rows.empty()) rows.push_back({tr("Rien dans cette catégorie."), [] {}});
            open_actions(name, std::move(rows));
        });
    });
}

void Ui::draw_checklist(Surface& s) {
    const int w = 1240, h = 820, x = (1920 - w) / 2, y = (1080 - h) / 2;
    s.rect(0, 0, 1920, 1080, rgb(2, 8, 20, 170));
    window_frame(s, x, y, w, h);
    const int n = static_cast<int>(chk_rows_.size());
    int kept = 0;
    std::uint64_t total = 0;
    for (const auto& r : chk_rows_) if (!tr_full_excl_.count(r.key)) { ++kept; total += r.size; }
    s.text(font_, x + 40, y + 28, chk_title_, large, color::text, w - 80);
    s.text(font_, x + 40, y + 84, trf("%d coché(s) sur %d · %s", kept, n, size_text(total).c_str()), body, color::accent, w - 80);
    s.text(font_, x + 40, y + 124, tr("Décochez ce que vous ne voulez pas dans cette sauvegarde ; tout est coché au départ."), small, color::muted, w - 80);
    const int rh = 56, per = 10, first = std::clamp(chk_row_ - per + 1, 0, std::max(0, n - per));
    int yy = y + 172;
    for (int i = first; i < n && i < first + per; ++i) {
        const auto& r = chk_rows_[static_cast<std::size_t>(i)];
        const bool on = !tr_full_excl_.count(r.key), focus = i == chk_row_;
        if (focus) s.rect(x + 24, yy, w - 48, rh - 6, color::panel2, 16);
        if (focus) s.outline(x + 22, yy - 2, w - 44, rh - 2, color::accent, 18, 3);
        s.rect(x + 44, yy + 11, 28, 28, on ? color::accent2 : rgb(34, 52, 77), 7);  // la case
        if (on) {
            for (int d = 0; d < 7; ++d) s.rect(x + 49 + d, yy + 25 + d / 2 - 2, 3, 3, color::text, 1);
            for (int d = 0; d < 11; ++d) s.rect(x + 54 + d, yy + 29 - d, 3, 3, color::text, 1);
        }
        const std::string sz = size_text(r.size);
        s.text(font_, x + 92, yy + 11, r.label, body, on ? color::text : color::muted, w - 300);
        s.text(font_, x + w - 48 - Surface::measure(sz, body), yy + 11, sz, body, on ? color::text : color::muted);
        yy += rh;
    }
    if (n > per) { const std::string pos = std::to_string(chk_row_ + 1) + " / " + std::to_string(n); s.text(font_, x + w - 40 - Surface::measure(pos, small), y + 34, pos, small, color::muted); }
    draw_footer(s, {{0, tr("Cocher / décocher")}, {2, tr("Tout cocher / tout décocher")}, {1, tr("Fermer")}});
}

void Ui::input_checklist(std::uint32_t k) {
    const int n = static_cast<int>(chk_rows_.size());
    if (k & key::up) chk_row_ = std::max(0, chk_row_ - 1);
    if (k & key::down) chk_row_ = std::min(std::max(0, n - 1), chk_row_ + 1);
    if ((k & key::left) && n) chk_row_ = std::max(0, chk_row_ - 10);
    if ((k & key::right) && n) chk_row_ = std::min(n - 1, chk_row_ + 10);
    if ((k & key::cross) && chk_row_ < n) {
        const auto& r = chk_rows_[static_cast<std::size_t>(chk_row_)];
        if (!tr_full_excl_.erase(r.key)) tr_full_excl_[r.key] = r.size;
    }
    if (k & key::square) {  // tout : si tout est coché, tout décocher ; sinon tout cocher
        bool all = true;
        for (const auto& r : chk_rows_) all = all && !tr_full_excl_.count(r.key);
        for (const auto& r : chk_rows_) { if (all) tr_full_excl_[r.key] = r.size; else tr_full_excl_.erase(r.key); }
    }
    if (k & key::circle) chk_open_ = false;
}

void Ui::fr_system(const Json& step) {
    const Json& a = fr_archives_["archives"][static_cast<std::size_t>(fr_sel_)];
    const std::string place = a["place"].as_string(), bundle = a["bundle"].as_string();
    const int add = static_cast<int>(step["licenses_add"].as_int()), skipped = static_cast<int>(step["licenses_skipped"].as_int());
    std::vector<std::pair<std::string, std::function<void()>>> rows;
    std::string lic = add ? trf("Licences des jeux · %d à ajouter", add) : std::string(tr("Licences des jeux · toutes déjà là"));
    if (skipped) lic += " · " + trf("%d licence(s) PSN d'une autre PS5, non remise(s)", skipped);
    rows.push_back({lic, [this, add, place, bundle] {
        if (!add) return;
        open_hold_confirm(trf("Ajouter %d licence(s) ?", add), tr("Seules celles qui manquent sont copiées et vérifiées ; aucune licence déjà là n'est remplacée. Si un jeu ne se lance pas ensuite, redémarrez la PS5."),
                          [this, place, bundle] {
                              Json b = Json::object();
                              b.set("place", place);
                              b.set("bundle", bundle);
                              if (!fr_on_.empty()) b.set("on", fr_on_);
                              model_.command("POST", "/api/v2/fullbackup/licenses", b.dump(), [this](const std::string& e, const std::string& body) {
                                  Json r;
                                  if (!e.empty() || !Json::parse(body, r)) { post_toast(e.empty() ? std::string(tr("Réponse illisible")) : e); return; }
                                  std::string t = trf("%d licence(s) ajoutée(s)", static_cast<int>(r["added"].as_int()));
                                  if (r["failed"].as_int()) t += " · " + trf("%d en échec", static_cast<int>(r["failed"].as_int()));
                                  post_toast(t);
                                  post_ui([this] { fr_load(fr_on_, fr_on_name_); });
                              });
                          });
    }});
    const std::string fa = step["firmware_archive"].as_string(), fh = step["firmware_here"].as_string();
    const std::string why = !fr_plan_["same_console"].as_bool() ? std::string(tr("propres à l'autre PS5 : jamais remis ici"))
                            : fa.empty() ? std::string(tr("version du système inconnue (archive trop ancienne)"))
                            : fa == fh ? trf("même système (%s)", fa.c_str()) : trf("système différent : archive %s, ici %s", fa.c_str(), fh.c_str());
    const auto later = [this] { toast(tr("Pas encore par l'assistant : il faut d'abord prouver sur une console que le système garde ce qui est remis.")); };
    rows.push_back({std::string(tr("Bases des applis · à la main")) + " · " + why, later});
    rows.push_back({std::string(tr("Registre système · à la main")) + " · " + why, later});
    open_actions(tr("Système (expert)"), std::move(rows));
}

// B7 : remettre seulement les captures et vidéos de l'archive (galerie vide après une remise en service). Même tâche que
// Restaurer, une seule catégorie ; ce qui est déjà là est gardé.
void Ui::fr_captures_only(const std::string& place, const std::string& bundle, int n) {
    const std::string on = fr_on_.empty() ? std::string() : ",\"on\":" + json_str(fr_on_);
    const std::string body = "{\"type\":\"full_restore\",\"place\":" + json_str(place) + ",\"bundle\":" + json_str(bundle) + ",\"categories\":[\"captures\"],\"profiles\":{},\"force_newer\":[]" + on + "}";
    open_hold_confirm(trf("Remettre %d capture(s) et vidéo(s) dans la galerie ?", n),
                      tr("Seules les captures et vidéos de cette sauvegarde reviennent ; rien d'autre n'est touché. Ce qui est déjà dans la galerie est gardé."),
                      [this, body] {
                          model_.command("POST", "/api/v2/tasks", body, [this](const std::string& e, const std::string&) { post_toast(e.empty() ? tr("Remise des captures lancée : suivez-la dans Tâches") : e); });
                      });
}

void Ui::fr_todo() {
    const Json& a = fr_archives_["archives"][static_cast<std::size_t>(fr_sel_)];
    const std::string place = a["place"].as_string(), bundle = a["bundle"].as_string();
    std::string q = "/api/v2/fullbackup/todo?place=" + url_encode(place) + "&bundle=" + url_encode(bundle);
    if (!fr_on_.empty()) q += "&on=" + url_encode(fr_on_);
    toast(tr("Vérification sur la console…"));
    model_.command("GET", q, "", [this, place, bundle](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j)) { post_toast(e.empty() ? std::string(tr("Réponse illisible")) : e); return; }
        post_ui([this, j, place, bundle] {
            std::vector<std::pair<std::string, std::function<void()>>> rows;
            int done = 0, total = 0, n = 0;
            for (const auto& s : j["steps"].items()) {
                const std::string id = s["id"].as_string(), st = s["state"].as_string();
                ++n;
                if (st != "info") { ++total; if (st == "done") ++done; }
                std::string name, detail;
                std::function<void()> act = [this] { fr_todo(); };  // « Vérifier » : relire l'état
                if (id == "boot") {
                    name = tr("Chaîne de démarrage");
                    std::string names;
                    for (const auto& x : s["usb_names"].items()) names += (names.empty() ? "" : ", ") + x.as_string();
                    if (st == "done") detail = tr("en place sur cette console");
                    else if (!s["data_here"].as_bool()) detail = tr("pas encore remise : restaurez « Réglages et démarrage »");
                    else detail = trf("sur la clé USB : %s · à copier", names.c_str());
                    if (s["usb_files"].as_int() && !s["usb_here"].as_bool()) {
                        const Json usbs = s["usbs"];
                        act = [this, usbs, place, bundle] {
                            std::vector<std::pair<std::string, std::function<void()>>> u;
                            for (const auto& x : usbs.items()) {
                                const std::string id2 = x["id"].as_string(), label = x["label"].as_string();
                                u.push_back({label + (x["has_chain"].as_bool() ? " · " + std::string(tr("déjà en place")) : std::string()), [this, id2, label, place, bundle] {
                                    open_hold_confirm(trf("Copier la chaîne de démarrage sur %s ?", label.c_str()),
                                                      tr("Les fichiers de la clé de l'archive y sont copiés et vérifiés. Ce qui y est déjà est renommé (mis de côté), jamais effacé."),
                                                      [this, id2, label, place, bundle] {
                                                          Json b = Json::object();
                                                          b.set("place", place);
                                                          b.set("bundle", bundle);
                                                          b.set("usb", id2);
                                                          if (!fr_on_.empty()) b.set("on", fr_on_);
                                                          model_.command("POST", "/api/v2/fullbackup/todo/usb", b.dump(), [this, label](const std::string& e2, const std::string& body2) {
                                                              Json r;
                                                              if (!e2.empty() || !Json::parse(body2, r)) { post_toast(e2.empty() ? std::string(tr("Réponse illisible")) : e2); return; }
                                                              std::string t = trf("%d fichier(s) copié(s) sur %s", static_cast<int>(r["copied"].as_int()), label.c_str());
                                                              if (r["failed"].as_int()) t += " · " + trf("%d en échec", static_cast<int>(r["failed"].as_int()));
                                                              if (r["set_aside"].size()) t += " · " + std::string(tr("l'ancien contenu est mis de côté"));
                                                              post_toast(t);
                                                          });
                                                      });
                                }});
                            }
                            if (u.empty()) { toast(tr("Branchez une clé USB sur la console qui restaure, puis réessayez")); return; }
                            open_actions(tr("Sur quelle clé USB ?"), std::move(u));
                        };
                    }
                } else if (id == "activation") {
                    name = tr("Activation hors ligne");
                    detail = s["todo"].as_int() ? trf("%d identifiant(s) à réactiver : étape « Comptes »", static_cast<int>(s["todo"].as_int())) : std::string(tr("rien à refaire"));
                } else if (id == "video") {
                    name = tr("Sortie vidéo et mode repos");
                    detail = tr("pas dans la sauvegarde : à régler dans Paramètres de la PS5 (Écran et vidéo, Économie d'énergie)");
                    act = [this] { toast(tr("Paramètres de la PS5 › Écran et vidéo, puis Système › Économie d'énergie")); };
                } else if (id == "name") {  // B5 : la liste de reprise
                    name = tr("Nom de la console");
                    const std::string want = s["expected"].as_string(), here = s["here"].as_string();
                    detail = st == "done" ? trf("« %s », comme dans la sauvegarde", want.c_str())
                           : st == "todo" ? trf("ici « %s », la sauvegarde dit « %s » : Paramètres › Système › Logiciel système › Informations sur la console", here.c_str(), want.c_str())
                                          : std::string(tr("pas de nom dans cette sauvegarde"));
                } else if (id == "apps") {
                    name = tr("Applis et leurs données");
                    std::string names;
                    for (const auto& x : s["missing"].items()) names += (names.empty() ? "" : ", ") + x.as_string();
                    detail = st == "done" ? std::string(tr("fiches de récupération complètes")) : st == "todo" ? trf("à revoir : %s (≡ Fiches de récupération)", names.c_str())
                                                                                                 : std::string(tr("fiches pas encore lues : Vérifier"));
                } else if (id == "saves") {
                    name = tr("Parties");
                    detail = st == "done" ? tr("déjà sur cette console") : st == "todo" ? tr("à remettre : étape « Sauvegardes de jeux »") : tr("rien à remettre de cette sauvegarde");
                } else if (id == "captures") {  // B7 : la galerie se remet seule, sans le reste
                    name = tr("Captures et vidéos");
                    const int nr = static_cast<int>(s["restore"].as_int());
                    detail = st == "done" ? std::string(tr("déjà dans la galerie")) : st == "todo" ? trf("%d fichier(s) à remettre · ✕ pour les remettre seules", nr)
                                                                                         : std::string(tr("pas de captures dans cette sauvegarde"));
                    if (st == "todo") act = [this, place, bundle, nr] { fr_captures_only(place, bundle, nr); };
                } else if (id == "connections") {
                    name = tr("Connexions (NAS, Switch, nuages)");
                    detail = st == "done" ? trf("%d connexion(s) revenue(s) avec le coffre", static_cast<int>(s["count"].as_int()))
                           : !s["vault"].as_bool() ? std::string(tr("coffre absent : remettez les réglages de Backup Center de cette sauvegarde"))
                                                   : std::string(tr("aucune connexion enregistrée ici"));
                } else if (id == "devices") {
                    name = tr("Appareils de jeu à distance");
                    detail = tr("Switch et Mac : refaites l'association dans PS5 Center › Switch › Configurer pour jouer à distance");
                } else if (id == "sony") {
                    name = tr("Sauvegarde Sony sur clé USB");
                    detail = st == "done" ? tr("faite il y a moins de 3 mois") : tr("conseil : Commencer › Sauvegarde Sony sur clé USB");
                } else if (id == "nanodns") {
                    name = "NanoDNS";
                    detail = s["resolves"].as_bool() ? tr("répond : un vrai nom a été résolu") : s["in_archive"].as_bool() ? tr("ne répond pas : relancez-le avec la chaîne de démarrage, puis Vérifier")
                                                                                                                        : tr("pas utilisé dans cette sauvegarde");
                } else {
                    name = tr("Lecture à distance");
                    detail = s["listening"].as_bool() ? tr("activée ; réassociez chaque appareil depuis lui (code à 8 chiffres)")
                                                      : tr("pas activée : Paramètres › Système › Lecture à distance, puis Vérifier");
                }
                const char* tag = st == "done" ? tr("vérifié") : st == "todo" ? tr("à faire") : tr("consignes");
                rows.push_back({std::to_string(n) + " · " + name + " · " + tag + " — " + detail, act});
            }
            const std::string who = fr_on_.empty() ? std::string(tr("cette PS5")) : fr_on_name_;
            open_actions(trf("À faire vous-même · %s (%d / %d)", who.c_str(), done, total), std::move(rows));
        });
    });
}

// B8 : les trophées de l'archive (profil d'origine choisi) vers un profil de cette console (choisi). Rien n'est écrit
// avant « Remettre » maintenu ; jamais par-dessus une progression plus avancée ; « Revenir à avant » ensuite.
void Ui::fr_trophies(const std::string& from, const std::string& to) {
    const Json& a = fr_archives_["archives"][static_cast<std::size_t>(fr_sel_)];
    const std::string place = a["place"].as_string(), bundle = a["bundle"].as_string();
    std::string q = "/api/v2/fullbackup/trophies?place=" + url_encode(place) + "&bundle=" + url_encode(bundle);
    if (!from.empty()) q += "&from=" + url_encode(from);
    if (!to.empty()) q += "&to=" + url_encode(to);
    toast(tr("Lecture des trophées de l'archive…"));
    model_.command("GET", q, "", [this, place, bundle](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j)) { post_toast(e.empty() ? std::string(tr("Réponse illisible")) : e); return; }
        post_ui([this, j, place, bundle] {
            fr_tro_ = j;
            const std::string from = j["from"].as_string(), to = j["to"].as_string();
            auto name_of = [](const Json& list, const std::string& uid) {
                for (const auto& p : list.items()) if (p["uid"].as_string() == uid) return p["name"].as_string();
                return std::string("—");
            };
            std::vector<std::pair<std::string, std::function<void()>>> rows;
            rows.push_back({trf("Profil d'origine (archive) : %s", name_of(j["from_profiles"], from).c_str()), [this, j, to] {
                std::vector<std::pair<std::string, std::function<void()>>> u;
                for (const auto& p : j["from_profiles"].items()) {
                    const std::string uid = p["uid"].as_string();
                    u.push_back({p["name"].as_string() + " · " + trf("%d liste(s)", static_cast<int>(p["sets"].as_int())), [this, uid, to] { fr_tro_sel_.clear(); fr_trophies(uid, to); }});
                }
                open_actions(tr("Profil d'origine"), std::move(u));
            }});
            rows.push_back({trf("Vers le profil (cette PS5) : %s", name_of(j["to_profiles"], to).c_str()), [this, j, from] {
                std::vector<std::pair<std::string, std::function<void()>>> u;
                for (const auto& p : j["to_profiles"].items()) {
                    const std::string uid = p["uid"].as_string();
                    u.push_back({p["name"].as_string(), [this, uid, from] { fr_tro_sel_.clear(); fr_trophies(from, uid); }});
                }
                open_actions(tr("Vers quel profil ?"), std::move(u));
            }});
            if (!j["console_ready"].as_bool())
                rows.push_back({tr("La console n'a pas encore créé ses dossiers de trophées : lancez une fois un jeu qui a des trophées, puis revenez ici"), [this, from, to] { fr_trophies(from, to); }});
            if (!j["same_console"].as_bool())
                rows.push_back({j["same_account"].as_bool() ? tr("Autre PS5, même compte : ses trophées peuvent venir ici") : tr("Autre PS5 et autre compte : rien ne sera remis sur ce profil"), [] {}});
            if (!j["has_conf"].as_bool())
                rows.push_back({tr("Sauvegarde d'avant le 26/11 : sans les définitions, la console devra les retrouver en lançant chaque jeu"), [] {}});
            int can = 0;
            for (const auto& s : j["sets"].items()) {
                const std::string id = s["id"].as_string(), st = s["state"].as_string();
                const bool pick = st == "missing" || st == "ahead";
                can += pick ? 1 : 0;
                const char* what = st == "missing" ? tr("absente ici : à remettre") : st == "ahead" ? tr("plus avancée dans l'archive") : st == "same" ? tr("identique")
                                 : st == "keep" ? tr("plus avancée ici : jamais touchée") : tr("abîmée dans l'archive : écartée");
                std::string line = (fr_tro_sel_.count(id) ? "✓ " : pick ? "○ " : "  ") + id + " · " + what;
                if (s["earned_archive"].as_int() >= 0) line += " · " + trf("%d trophée(s) dans l'archive", static_cast<int>(s["earned_archive"].as_int()));
                if (s["earned_here"].as_int() >= 0) line += " · " + trf("%d ici", static_cast<int>(s["earned_here"].as_int()));
                rows.push_back({line, [this, id, pick, from, to] {
                    if (!pick) { toast(tr("Rien à remettre pour cette liste")); return; }
                    if (!fr_tro_sel_.insert(id).second) fr_tro_sel_.erase(id);
                    fr_trophies(from, to);
                }});
            }
            if (!j["sets"].size()) rows.push_back({tr("Aucun trophée de ce profil dans l'archive"), [] {}});
            if (!fr_tro_sel_.empty() && j["console_ready"].as_bool() && !to.empty())
                rows.push_back({trf("Remettre la sélection (%d)…", static_cast<int>(fr_tro_sel_.size())), [this, place, bundle, from, to] {
                    open_hold_confirm(trf("Remettre %d liste(s) de trophées ?", static_cast<int>(fr_tro_sel_.size())),
                                      tr("L'état actuel est copié avant. Chaque fichier est relu ; au moindre écart, tout revient comme avant. Redémarrez ensuite la PS5 et regardez le jeu."),
                                      [this, place, bundle, from, to] {
                                          Json b = Json::object(), sets = Json::array();
                                          for (const auto& id : fr_tro_sel_) sets.push(id);
                                          b.set("place", place); b.set("bundle", bundle); b.set("from", from); b.set("to", to); b.set("sets", sets);
                                          model_.command("POST", "/api/v2/fullbackup/trophies/restore", b.dump(), [this, from, to](const std::string& e2, const std::string& body2) {
                                              Json r;
                                              if (!e2.empty() || !Json::parse(body2, r)) { post_toast(e2.empty() ? std::string(tr("Réponse illisible")) : e2); return; }
                                              int ok = 0, bad = 0;
                                              for (const auto& x : r["sets"].items()) { ok += x["result"].as_string() == "restored"; bad += x["result"].as_string() == "failed"; }
                                              post_ui([this, r, ok, bad, from, to] {
                                                  fr_tro_journal_ = r["journal"].as_string();
                                                  fr_tro_sel_.clear();
                                                  toast(bad ? std::string(tr("Une relecture a échoué : tout est revenu comme avant")) : trf("%d liste(s) remise(s) : redémarrez la PS5 puis regardez le jeu", ok));
                                                  fr_trophies(from, to);
                                              });
                                          });
                                      });
                }});
            if (!fr_tro_journal_.empty())
                rows.push_back({tr("Revenir à avant (dernière remise)"), [this, from, to] {
                    open_hold_confirm(tr("Revenir à avant la dernière remise de trophées ?"), tr("Les fichiers ajoutés sont retirés, les fichiers remplacés remis à l'identique."), [this, from, to] {
                        Json b = Json::object();
                        b.set("journal", fr_tro_journal_);
                        model_.command("POST", "/api/v2/fullbackup/trophies/undo", b.dump(), [this, from, to](const std::string& e2, const std::string&) {
                            post_ui([this, e2, from, to] {
                                if (!e2.empty()) { toast(e2); return; }
                                fr_tro_journal_.clear();
                                toast(tr("Revenu à avant : redémarrez la PS5"));
                                fr_trophies(from, to);
                            });
                        });
                    });
                }});
            open_actions(trf("Trophées · %d liste(s) à remettre", can), std::move(rows));
        });
    });
}

void Ui::fr_map_ask(std::size_t i) {
    const Json& prof = fr_plan_["profiles"];
    if (i >= prof.size()) return;
    const Json& p = prof[i];
    const std::string uid = p["uid"].as_string();
    std::vector<std::pair<std::string, std::function<void()>>> rows;
    for (const auto& l : fr_plan_["local_profiles"].items()) {
        const std::string dst = l["uid"].as_string();
        rows.push_back({l["name"].as_string() + (fr_map_[uid] == dst ? "  ✓" : ""), [this, i, uid, dst] { fr_map_[uid] = dst; fr_map_ask(i + 1); }});
    }
    rows.push_back({std::string(tr("Ne pas remettre ses parties")) + (fr_map_[uid].empty() ? "  ✓" : ""), [this, i, uid] { fr_map_[uid] = ""; fr_map_ask(i + 1); }});
    open_actions(trf("Parties de « %s » vers…", p["name"].as_string().c_str()) + (p["ambiguous"].as_bool() ? " · " + std::string(tr("plusieurs profils de ce nom ici : choisissez")) : std::string()), std::move(rows));
}

void Ui::fr_copy_lost() {
    const Json& lost = fr_report_["lost_games"];
    const std::string place = fr_archives_["archives"][static_cast<std::size_t>(fr_sel_)]["place"].as_string();
    if (!lost.size() || place.empty()) { toast(tr("Aucun jeu seulement sur l'interne : rien à copier.")); return; }
    const int n = static_cast<int>(lost.size());
    open_hold_confirm(trf("Copier %d jeu(x) restés seulement sur l'interne ?", n),
                      tr("Une copie vérifiée de chaque jeu, à côté de la sauvegarde complète. L'original reste sur la console."),
                      [this, place] {
                          for (const auto& g : fr_report_["lost_games"].items()) {
                              if (g["key"].as_string().empty()) continue;  // pas reconnu comme jeu : rien à copier par élément
                              Json b = Json::object();
                              b.set("type", "backup");
                              b.set("item", g["key"]);
                              Json parts = Json::array();
                              parts.push("app");
                              b.set("parts", parts);
                              b.set("place", place);
                              model_.command("POST", "/api/v2/tasks", b.dump(), [this](const std::string& e, const std::string&) { if (!e.empty()) post_toast(e); });
                          }
                          toast(tr("Copies lancées : suivez-les dans Tâches"));
                      });
}

// B22 : l'écran à cocher (Sauvegarder / Restaurer), ouvert depuis Sauvegardes › Sauvegarde complète ; Transferts est
// gardé tel qu'on l'a laissé et revient à la sortie. pick : « Choisir les éléments… » (le mode sélection, B21).
void Ui::mg_open_full(int mode, bool pick) {
    if (!mg_full_open_) { mg_full_prev_screen_ = tr_screen_ == 3 ? 0 : tr_screen_; mg_full_prev_zone_ = tr_zone_; }
    mg_full_open_ = true;
    tr_screen_ = 3;
    tr_full_mode_ = mode;
    tr_zone_ = 1;
    tr_full_ = 0;
    fr_stage_ = 0;
    if (!pick) return;
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    for (int i = 0; i < full_count; ++i) {
        const std::string id = full_cats[i].id;
        if (id == "settings" || id == "games" || id == "system") continue;
        acts.push_back({tr(full_cats[i].name), [this, i] { tr_full_ = i; fr_details(full_cats[i].id, false); }});
    }
    open_actions(tr("Choisir les éléments…"), std::move(acts));
}

// B22 : les archives des sauvegardes complètes (toutes les PS5, le nom de chacune), relues ; la même liste dans
// Transferts › Sauvegarde complète › Restaurer et dans Sauvegardes › Sauvegarde complète.
void Ui::fr_archives_load(bool verifying) {
    if (fr_loading_ || (fr_loaded_ && now_ - fr_loaded_ <= (verifying ? 2000u : 60000u))) return;
    fr_loading_ = true;
    fr_loaded_ = now_;
    model_.command("GET", "/api/v2/fullbackup/archives", "", [this](const std::string& e, const std::string& body) {
        Json j;
        if (!e.empty() || !Json::parse(body, j)) j = Json::object();
        std::lock_guard<std::mutex> l(async_mu_);
        pending_fr_archives_ = std::move(j);
        has_pending_fr_archives_ = true;
    });
}

void Ui::draw_fr_rows(Surface& s, int lx, int lw, int y0, int vis, int sel, bool focus_on) {
    const auto devs = tr_devices();
    auto place_name = [&](const std::string& id) {
        for (const auto& d : devs) if (d.id == id) return d.name;
        return id;
    };
    const Json& list = fr_archives_["archives"];
    const int n = static_cast<int>(list.size()), rh = 84;
    const int top = std::max(0, sel - vis + 1);
    for (int i = top; i < n && i < top + vis; ++i) {
        const Json& a = list[static_cast<std::size_t>(i)];
        const int y = y0 + (i - top) * (rh + 12);
        const bool focus = focus_on && sel == i;
        s.rect(lx, y, lw, rh, focus ? color::panel2 : color::panel, 18);
        s.outline(lx, y, lw, rh, focus ? color::accent : color::line, 18, focus ? 3 : 1);
        const std::string who = a["console"]["name"].as_string().empty() ? std::string("PS5") : a["console"]["name"].as_string();
        s.text(font_, lx + 28, y + 12, who + " · " + fr_date(a["created_unix"].as_int()), large, color::text, lw - 360);
        std::string sub = place_name(a["place"].as_string()) + " · " + size_text(static_cast<std::uint64_t>(a["bytes"].as_int()));
        const Json& ck = a["check"];
        const std::string cs = ck["state"].as_string();
        bool warn = false;
        if (cs == "running") {
            const double tb = ck["bytes_total"].as_number();
            sub += " · " + trf("Vérification en cours : %s", (std::to_string(tb > 0 ? static_cast<int>(100.0 * ck["bytes_done"].as_number() / tb) : 0) + " %").c_str());
        } else if (cs == "done") {
            const int badn = static_cast<int>(ck["missing"].as_int() + ck["bad"].as_int());
            warn = badn > 0;
            sub += " · " + (badn ? trf("Relue : %s fichier(s) manquant(s) ou abîmé(s)", std::to_string(badn).c_str()) : std::string(tr("Relue : tout est intact")));
        } else if (cs == "stopped") sub += " · " + std::string(tr("Vérification arrêtée"));
        else if (cs == "failed") { warn = true; sub += " · " + trf("Vérification impossible : %s", ck["error"].as_string().c_str()); }
        s.text(font_, lx + 28, y + 50, sub, small, warn ? color::warn : color::muted, lw - 360);
        const std::string st = a["state"].as_string();
        const char* tag = st == "partial" ? tr("partielle") : st == "legacy" ? tr("ancienne version : lue en partie") : tr("complète");
        s.text(font_, lx + lw - 28 - Surface::measure(tag, body), y + 28, tag, body, st == "partial" || st == "legacy" ? color::warn : color::ok);
    }
}

void Ui::draw_tr_full_restore(Surface& s) {
    bool verifying = false;  // une vérification en cours : la liste se relit toutes les 2 s
    for (const auto& a : fr_archives_["archives"].items()) if (a["check"]["state"].as_string() == "running") verifying = true;
    if (fr_stage_ == 0) fr_archives_load(verifying);
    const int n = static_cast<int>(fr_archives_["archives"].size());
    const int lx = margin, lw = 1920 - 2 * margin, y0 = 340;
    if (fr_stage_ == 0) {
        s.text(font_, lx, y0 - 6, tr("Quelle sauvegarde complète ? Trouvées sur l'interne, vos disques, vos NAS et vos nuages."), body, color::muted, lw);
        if (!n) {
            s.rect(lx, y0 + 44, lw, 150, color::panel, 20);
            if (fr_loading_ || !fr_archives_.is_object()) { spinner(s, lx + 60, y0 + 119, 22); s.text(font_, lx + 110, y0 + 104, tr("Recherche des sauvegardes complètes…"), body, color::muted); }
            else s.text(font_, lx + 32, y0 + 100, tr("Aucune sauvegarde complète pour l'instant : faites-en une avec « Sauvegarder »."), body, color::muted, lw - 64);
        }
        fr_sel_ = std::min(fr_sel_, std::max(0, n - 1));
        draw_fr_rows(s, lx, lw, y0 + 44, 4, fr_sel_, tr_zone_ == 1);
        draw_footer(s, {{0, tr("Voir le plan")}, {2, tr("Vers une autre PS5")}, {-1, tr("Options : actions")}, {1, tr("Retour")}});
        return;
    }
    // Étape 2 : le bilan de l'archive et le plan de restauration (rien n'est touché).
    const Json& rep = fr_report_;
    const Json& plan = fr_plan_;
    const int tw = (lw - 18) / 2, th = 116;
    const Json lost = rep["lost_games"];
    std::string manual;
    for (const auto& m : rep["manual"].items()) {
        const std::string id = m.as_string();
        const char* t = id == "boot" ? tr("la chaîne de démarrage") : id == "accounts" ? tr("les comptes") : tr("les réglages de démarrage");
        manual += (manual.empty() ? "" : ", ") + std::string(t);
    }
    std::string part;  // archive partielle : jamais « Tout revient »
    for (const auto& x : rep["skipped"].items()) part += (part.empty() ? "" : ", ") + std::string(tr(rep["categories"][x.as_string()]["label"].as_string().c_str()));
    if (!part.empty()) part = trf("Seulement ce qui a été choisi. Pas dans cette archive : %s.", part.c_str());
    s.rect(lx, y0 - 10, tw, th, rgb(14, 40, 34), 18);
    s.text(font_, lx + 22, y0 - 2, tr("Si votre SSD est intact"), body, color::ok);
    {
        const auto ls = wrap(!rep.is_object() ? std::string(tr("Lecture du bilan…")) : !part.empty() ? part : std::string(tr("Tout revient. Les jeux sont déjà sur leurs disques : il suffit de les réinscrire.")), small, tw - 44);
        for (std::size_t i = 0; i < ls.size() && i < 3; ++i) s.text(font_, lx + 22, y0 + 30 + static_cast<int>(i) * 25, ls[i], small, color::text, tw - 44);
    }
    s.rect(lx + tw + 18, y0 - 10, tw, th, rgb(46, 36, 16), 18);
    s.text(font_, lx + tw + 40, y0 - 2, tr("Si votre SSD est perdu"), body, color::warn);
    const std::string lost_t = !part.empty() ? part : lost.size() ? trf("Tout revient sauf %d jeu(x) resté(s) seulement sur l'interne.", static_cast<int>(lost.size())) : std::string(tr("Tout revient."));
    {
        auto ls = wrap(lost_t, small, tw - 44);
        std::string hand = trf("À refaire à la main : %s.", manual.c_str());
        if (rep["left_out"].size()) hand += " " + trf("%d identifiant(s) à ressaisir (jamais copiés)", static_cast<int>(rep["left_out"].size()));
        if (rep.has("vault")) hand += std::string(" ") + (rep["vault"].as_bool() ? tr("Coffre joint : connexions à reprendre avec son mot de passe.") : tr("Pas de coffre : connexions à refaire."));
        if (rep["changed"].size()) hand += " " + trf("%d fichier(s) changé(s) pendant la copie, pas dans l'archive", static_cast<int>(rep["changed"].size()));
        if (rep["unreadable"].size()) hand += " " + trf("%d fichier(s) illisible(s) sur la console, pas dans l'archive", static_cast<int>(rep["unreadable"].size()));
        for (const auto& l : wrap(hand, small, tw - 44)) ls.push_back(l);
        for (std::size_t i = 0; i < ls.size() && i < 3; ++i) s.text(font_, lx + tw + 40, y0 + 30 + static_cast<int>(i) * 25, ls[i], small, color::text, tw - 44);
    }
    if (!fr_map_init_ && plan["profiles"].size()) {
        fr_map_init_ = true;
        for (const auto& p : plan["profiles"].items()) {
            fr_map_[p["uid"].as_string()] = p["suggest"].as_string();  // même numéro ici, sinon un seul profil du même nom ; plusieurs : à choisir
        }
    }
    const Json& steps = plan["steps"];
    const int ns = static_cast<int>(steps.size());
    // Les étapes sur deux colonnes (jusqu'aux 8 catégories), dans l'ordre de restauration.
    const int sy = y0 + th + 4, srh = 74, cw2 = (lw - 18) / 2;
    if (!plan.is_object() || !plan["error"].as_string().empty() || !ns) {
        if (!plan["error"].as_string().empty()) s.text(font_, lx, sy + 20, plan["error"].as_string(), body, color::bad, lw);
        else { spinner(s, lx + 30, sy + 40, 18); s.text(font_, lx + 70, sy + 26, tr("Comparaison avec la console, sans rien toucher…"), body, color::muted); }
    }
    fr_row_ = std::min(fr_row_, std::max(0, ns - 1));
    for (int i = 0; i < ns && i < 8; ++i) {
        const Json& st = steps[static_cast<std::size_t>(i)];
        const std::string id = st["id"].as_string();
        const bool manual_step = st["state"].as_string() == "manual";
        const bool on = !manual_step && !fr_off_.count(id), focus = tr_zone_ == 1 && fr_row_ == i;
        const int x = lx + (i % 2) * (cw2 + 18), y = sy + (i / 2) * (srh + 6);
        s.rect(x, y, cw2, srh, focus ? color::panel2 : color::panel, 14);
        s.outline(x, y, cw2, srh, focus ? color::accent : color::line, 14, focus ? 3 : 1);
        s.rect(x + 18, y + 21, 32, 32, on ? color::accent2 : rgb(34, 52, 77), 8);
        if (on) {
            for (int d = 0; d < 9; ++d) s.rect(x + 24 + d, y + 37 + d / 2 - 2, 4, 4, color::text, 2);
            for (int d = 0; d < 13; ++d) s.rect(x + 30 + d, y + 39 - d, 4, 4, color::text, 2);
        }
        std::string sub, tag;
        std::uint32_t tone = color::muted;
        if (manual_step) {
            int todo = 0;
            for (const auto& x : plan["activations"].items()) if (!x["same"].as_bool()) ++todo;
            sub = id == "system" ? (st["licenses_add"].as_int() ? trf("%d licence(s) à ajouter · bases et registre : à la main", static_cast<int>(st["licenses_add"].as_int())) : std::string(tr("licences déjà là · bases et registre : à la main"))) : id == "accounts" && todo ? trf("%d identifiant(s) à réactiver : Croix", todo) : tr("à faire vous-même : Croix pour être guidé");
            tag = tr("à la main");
        }
        else {
            sub = trf("%d déjà là (même taille, même date) · %d à remettre", static_cast<int>(st["same"].as_int()), static_cast<int>(st["restore"].as_int()));
            if (st["newer_here"].as_int()) sub += " · " + (fr_force_.count(id) ? trf("%d plus récent(s) ici, remplacé(s)", static_cast<int>(st["newer_here"].as_int()))
                                                                               : trf("%d plus récent(s) ici, gardé(s)", static_cast<int>(st["newer_here"].as_int())));
            if (id == "games" && st.has("games_found"))  // retrouvés sur leurs disques (réinscrits), introuvables (à réinstaller)
                sub = trf("%d déjà là · %d retrouvé(s) sur leurs disques · %d introuvable(s)", static_cast<int>(st["games_here"].as_int()),
                          static_cast<int>(st["games_found"].as_int()), static_cast<int>(st["games_missing"].as_int()));
            if (id == "games" && st["games_reinstall"].as_int()) sub += " · " + trf("%d à réinstaller (Store, disque)", static_cast<int>(st["games_reinstall"].as_int()));
            if (id == "saves" && st["to_check"].as_int()) sub += " · " + trf("%d partie(s) à voir", static_cast<int>(st["to_check"].as_int()));
            if (st.has("backup_center")) {  // réglages de Backup Center : plans ajoutés, appareils à reconnecter (jamais de mot de passe)
                const Json& bc = st["backup_center"];
                if (bc["plans"].as_int()) sub += " · " + trf("Backup Center : %d plan(s) à ajouter", static_cast<int>(bc["plans"].as_int()));
                std::string names;
                for (const auto& n : bc["reconnect"].items()) names += (names.empty() ? "" : ", ") + n.as_string();
                if (!names.empty()) sub += " · " + trf("à reconnecter : %s", names.c_str());
            }
            if (st["by_hand"].as_int()) sub += " · " + trf("%d sur clé USB : à remettre à la main", static_cast<int>(st["by_hand"].as_int()));
            if (st["restore"].as_int()) { tag = size_text(static_cast<std::uint64_t>(st["bytes"].as_int())); tone = color::accent; }
            else { tag = tr("déjà là"); tone = color::ok; }
        }
        const int tagw = Surface::measure(tag, body);
        s.text(font_, x + 66, y + 8, std::to_string(i + 1) + " · " + tr(fr_step_name(id)), body, manual_step ? color::muted : color::text, cw2 - 66 - tagw - 40);
        s.text(font_, x + 66, y + 42, sub, small, color::muted, cw2 - 66 - 20);
        s.text(font_, x + cw2 - 20 - tagw, y + 8, tag, body, tone);
    }
    // Barre du bas : la sécurité, puis « Restaurer ».
    const int by = 788, bh = 110;
    s.rect(margin, by, lw, bh, rgb(11, 26, 46), 20);
    if (!fr_on_.empty() && (fr_peer_live_ || fr_peer_["tasks"].size()) && !fr_peer_loading_ && now_ - fr_peer_at_ > 2000u) {
        fr_peer_loading_ = true;  // suivi de ses tâches, seulement après un lancement d'ici
        fr_peer_at_ = now_;
        model_.command("GET", "/api/v2/fullbackup/peer-restore", "", [this](const std::string& e, const std::string& body) {
            Json j;
            if (!e.empty() || !Json::parse(body, j)) { j = Json::object(); j.set("error", e.empty() ? std::string("?") : e); }
            std::lock_guard<std::mutex> l(async_mu_);
            pending_fr_peer_ = std::move(j);
            has_pending_fr_peer_ = true;
        });
    }
    const std::string head = !fr_on_.empty() ? trf("Sur %s : c'est elle qui lit l'archive et restaure ; son état actuel est mis de côté chez elle.", fr_on_name_.c_str())
                             : plan["same_console"].as_bool() || !plan.is_object() ? std::string(tr("Sur cette PS5. Avant d'écrire, l'état actuel est mis de côté sur la console."))
                                                                                   : std::string(tr("Venant d'une autre PS5 : les parties vont sur les profils associés ; les jeux se réinstallent."));
    s.text(font_, margin + 28, by + 22, head, body, color::text, lw - 500);
    if (!fr_on_.empty() && fr_peer_["tasks"].size()) {  // sa restauration, suivie d'ici
        int done = 0, total = 0, failed = 0;
        std::string cur;
        for (const auto& t : fr_peer_["tasks"].items()) {
            ++total;
            const std::string st = t["state"].as_string();
            if (st == "done") ++done;
            else if (st == "failed" || st == "cancelled") ++failed;
            else if (st == "running" && cur.empty()) {
                const double tb = t["progress"]["bytes_total"].as_number();
                cur = t["title"].as_string() + (tb > 0 ? " · " + std::to_string(static_cast<int>(100.0 * t["progress"]["bytes_done"].as_number() / tb)) + " %" : std::string());
            }
        }
        std::string line = trf("%s restaure : %d / %d terminée(s)", fr_on_name_.c_str(), done, total);
        if (failed) line += " · " + trf("%d en échec ou annulée(s)", failed);
        if (!cur.empty()) line += " · " + cur;
        s.text(font_, margin + 28, by + 62, line, small, failed ? color::warn : color::accent, lw - 500);
    } else if (!fr_on_.empty() && !fr_peer_["error"].as_string().empty()) {
        s.text(font_, margin + 28, by + 62, trf("%s ne répond pas : %s", fr_on_name_.c_str(), fr_peer_["error"].as_string().c_str()), small, color::warn, lw - 500);
    } else if (plan["profiles"].size()) {
        std::string pm;
        for (const auto& p : plan["profiles"].items()) {
            std::string to = tr("aucun");
            for (const auto& l : plan["local_profiles"].items()) if (l["uid"].as_string() == fr_map_[p["uid"].as_string()]) to = l["name"].as_string();
            pm += (pm.empty() ? "" : ", ") + p["name"].as_string() + " → " + to;
        }
        s.text(font_, margin + 28, by + 62, trf("Profils : %s", pm.c_str()), small, color::muted, lw - 500);
    } else s.text(font_, margin + 28, by + 62, tr("Jamais pendant une partie. Un fichier plus récent ici est gardé."), small, color::muted, lw - 500);
    const char* go = tr("Restaurer");
    const int gw = Surface::measure(go, body) + 80, gx = margin + lw - 28 - gw;
    s.rect(gx, by + 29, gw, 52, color::accent2, 26);
    if (tr_zone_ == 2) s.outline(gx - 4, by + 25, gw + 8, 60, color::accent, 30, 3);
    s.text(font_, gx + 40, by + 41, go, body, color::text);
    const bool lost_any = fr_report_["lost_games"].size() > 0;
    (void)lost_any;
    if (tr_zone_ == 1) draw_footer(s, {{0, tr("Cocher / décocher")}, {3, tr("Restaurer")}, {2, tr("Vers une autre PS5")}, {-1, tr("Options : actions")}, {1, tr("Retour")}});
    else if (tr_zone_ == 0) draw_footer(s, {{0, tr("Choisir")}, {2, tr("Vers une autre PS5")}, {1, tr("Retour")}});
    else draw_footer(s, {{0, tr("Restaurer")}, {2, tr("Vers une autre PS5")}, {-1, tr("Options : actions")}, {1, tr("Retour")}});
}

// ≡ sur le plan de restauration : toutes les actions, « Détails » en premier (charte §2).
void Ui::fr_menu(const std::string& step) {
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    if (!step.empty()) acts.push_back({tr("Détails"), [this, step] { fr_details(step, true); }});
    if (fr_plan_["profiles"].size()) acts.push_back({tr("Associer les profils"), [this] { fr_map_ask(0); }});
    if (fr_plan_.is_object() && fr_plan_["error"].as_string().empty()) acts.push_back({tr("Trophées (remise guidée)"), [this] { fr_tro_sel_.clear(); fr_trophies(); }});  // B8
    if (fr_report_["cards"].size()) acts.push_back({tr("Fiches de récupération (dans cette archive)"), [this] {  // B6 : fichier par fichier
        std::string note;
        int auto_ok = 0;
        for (const auto& c : fr_report_["cards"].items()) {
            if (c["auto"].as_bool() && !c["missing"].as_int()) { ++auto_ok; continue; }  // B18 : complète, seulement comptée
            note += (note.empty() ? "" : "\n") + c["name"].as_string() + "  ·  " + trf("%d sur %d", static_cast<int>(c["ok"].as_int()), static_cast<int>(c["ok"].as_int() + c["missing"].as_int()));
            for (const auto& f : c["files"].items()) {
                const std::string st = f["state"].as_string();
                const char* what = st == "in" ? tr("dans l'archive") : st == "vault" ? tr("par le coffre") : st == "no_vault" ? tr("coffre absent : à refaire") : tr("absent de l'archive");
                note += "\n    " + std::string(tr(f["label"].as_string().c_str())) + "  ·  " + what;
            }
        }
        if (auto_ok) note += (note.empty() ? "" : "\n") + trf("%d autre(s) appli(s) : tout est dans l'archive", auto_ok);
        open_actions(tr("Fiches de récupération"), {{tr("Fermer"), [] {}}});
        popup_note_ = note;
    }});
    if (fr_peer_["active"].as_int())
        acts.push_back({tr("Arrêter chez elle"), [this] {  // ce qui est déjà remis reste remis
            open_hold_confirm(trf("Arrêter la restauration sur %s ?", fr_on_name_.c_str()), tr("Ce qui est déjà remis reste remis ; le reste n'est pas touché."), [this] {
                model_.command("POST", "/api/v2/fullbackup/peer-restore", "{\"cancel\":true}", [this](const std::string& e, const std::string&) { post_toast(e.empty() ? tr("Arrêtée chez elle") : e); });
                fr_peer_at_ = 0;
            });
        }});
    else if (fr_on_.empty() && fr_report_["lost_games"].size()) acts.push_back({tr("Copier ces jeux…"), [this] { fr_copy_lost(); }});
    if (fr_plan_.is_object() && fr_plan_["error"].as_string().empty()) acts.push_back({tr("À faire vous-même"), [this] { fr_todo(); }});
    if (acts.empty()) return;
    open_actions(tr("Restaurer"), std::move(acts));
}

void Ui::input_tr_full_restore(std::uint32_t k) {
    const int n = static_cast<int>(fr_archives_["archives"].size());
    if (fr_stage_ == 0) {
        if (k & key::up) { if (fr_sel_ > 0) --fr_sel_; else tr_zone_ = 0; }
        if (k & key::down && fr_sel_ + 1 < n) ++fr_sel_;
        if (k & key::cross && n) fr_open_archive();
        if ((k & key::options) && n && fr_sel_ < n) {  // ≡ : Détails (le plan et le bilan), relire chaque fichier ou arrêter
            const Json& a = fr_archives_["archives"][static_cast<std::size_t>(fr_sel_)];
            const bool running = a["check"]["state"].as_string() == "running";
            const std::string place = a["place"].as_string(), bundle = a["bundle"].as_string();
            open_actions(fr_date(a["created_unix"].as_int()), {
                {tr("Détails"), [this] { fr_open_archive(); }},
                {tr("Ouvrir le coffre joint…"), [this, place, bundle] { if (vault_) vault_->restore_bundle(place, bundle); }},
                {running ? tr("Arrêter la vérification") : tr("Vérifier l'archive"), [this, running, place, bundle] {
                    Json b = Json::object();
                    b.set("place", place);
                    b.set("bundle", bundle);
                    if (running) b.set("cancel", true);
                    model_.command("POST", "/api/v2/fullbackup/verify", b.dump(), [this, running](const std::string& e, const std::string&) {
                        post_toast(!e.empty() ? e : running ? tr("Vérification arrêtée") : tr("Vérification lancée : chaque fichier est relu"));
                    });
                    fr_loaded_ = 0;
                }},
            });
            return;
        }
        if (k & key::circle) tr_zone_ = 0;
        return;
    }
    const Json& steps = fr_plan_["steps"];
    const int ns = std::min(8, static_cast<int>(steps.size()));
    if (tr_zone_ == 1) {
        if (k & key::left && fr_row_ % 2) --fr_row_;
        if (k & key::right && !(fr_row_ % 2) && fr_row_ + 1 < ns) ++fr_row_;
        if (k & key::up) { if (fr_row_ >= 2) fr_row_ -= 2; }
        if (k & key::down) { if (fr_row_ + 2 < ns) fr_row_ += 2; else tr_zone_ = 2; }
        if ((k & key::cross) && fr_row_ < ns) {
            const Json& st = steps[static_cast<std::size_t>(fr_row_)];
            int todo = 0;
            for (const auto& x : fr_plan_["activations"].items()) if (!x["same"].as_bool()) ++todo;
            if (st["state"].as_string() == "manual" && st["id"].as_string() == "accounts" && todo) {
                const Json& a = fr_archives_["archives"][static_cast<std::size_t>(fr_sel_)];
                const std::string place = a["place"].as_string(), bundle = a["bundle"].as_string();
                std::vector<std::pair<std::string, std::function<void()>>> rows;
                for (const auto& x : fr_plan_["activations"].items()) {
                    if (x["same"].as_bool()) continue;
                    const std::string name = x["name"].as_string();
                    rows.push_back({trf("Réactiver l'identifiant de « %s »", name.c_str()) + (x["ambiguous"].as_bool() ? " · " + std::string(tr("plusieurs profils de ce nom : renommez-en un")) : x["user_id"].as_string().empty() ? " · " + std::string(tr("aucun profil de ce nom ici")) : std::string()),
                                    [this, name, place, bundle] {
                                        open_hold_confirm(trf("Réactiver l'identifiant de « %s » ?", name.c_str()),
                                                          tr("L'identifiant que ce profil avait dans la sauvegarde est réécrit (comme OffAct). L'état d'avant est gardé sur la console. Les parties faites depuis sous l'identifiant actuel deviendront étrangères. Redémarrez la PS5 ensuite."),
                                                          [this, name, place, bundle] {
                                                              Json b = Json::object();
                                                              b.set("place", place);
                                                              b.set("bundle", bundle);
                                                              b.set("name", name);
                                                              b.set("confirm", true);
                                                              if (!fr_on_.empty()) b.set("on", fr_on_);  // le profil de ce nom chez elle
                                                              model_.command("POST", "/api/v2/fullbackup/activate", b.dump(), [this](const std::string& e, const std::string&) {
                                                                  post_toast(e.empty() ? tr("Identifiant réactivé : redémarrez la PS5 pour finaliser") : e);
                                                              });
                                                          });
                                    }});
                }
                open_actions(tr("Identifiants de compte"), std::move(rows));
            } else if (st["state"].as_string() == "manual" && st["id"].as_string() == "system") fr_system(st);
            else if (st["state"].as_string() == "manual") fr_todo();
            else if (!fr_off_.erase(st["id"].as_string())) fr_off_.insert(st["id"].as_string());
        }
        if (k & key::options) { fr_menu(fr_row_ < ns ? steps[static_cast<std::size_t>(fr_row_)]["id"].as_string() : std::string()); return; }
        if (k & key::circle) { fr_stage_ = 0; tr_zone_ = 1; fr_loaded_ = 0; }
        if (!(k & key::triangle)) return;  // △ : Restaurer, comme le bouton du bas
    } else {
        if (k & key::up) tr_zone_ = 1;
        if (k & key::circle) { tr_zone_ = 1; return; }
        if (k & key::options) { fr_menu(std::string()); return; }
        if (!(k & (key::cross | key::triangle))) return;
    }
    if (fr_sel_ >= n) return;
    std::string cats = "[";
    int count = 0;
    for (const auto& st : steps.items())
        if (st["state"].as_string() != "manual" && !fr_off_.count(st["id"].as_string()) && st["restore"].as_int()) { cats += (count++ ? "," : "") + json_str(st["id"].as_string()); }
    cats += "]";
    if (!count) { toast(tr("Rien à remettre : tout est déjà là.")); return; }
    const Json& a = fr_archives_["archives"][static_cast<std::size_t>(fr_sel_)];
    Json pm = Json::object();
    for (const auto& [src, dst] : fr_map_) pm.set(src, dst);
    Json fn = Json::array();
    for (const auto& c : fr_force_) fn.push(c);
    const std::string on = fr_on_.empty() ? std::string() : ",\"on\":" + json_str(fr_on_);
    const std::string body = "{\"type\":\"full_restore\",\"place\":" + json_str(a["place"].as_string()) + ",\"bundle\":" + json_str(a["bundle"].as_string()) + ",\"categories\":" + cats + ",\"profiles\":" + pm.dump() + ",\"force_newer\":" + fn.dump() + on + "}";
    if (!fr_on_.empty()) {  // chez elle : suivie ici, sur cet écran
        open_hold_confirm(trf("Restaurer la sauvegarde complète du %s sur %s ?", fr_date(a["created_unix"].as_int()).c_str(), fr_on_name_.c_str()),
                          tr("C'est elle qui lit l'archive et restaure. Son état actuel est d'abord mis de côté chez elle. Un fichier plus récent chez elle est gardé."),
                          [this, body] {
                              model_.command("POST", "/api/v2/tasks", body, [this](const std::string& e, const std::string&) {
                                  post_toast(e.empty() ? trf("Restauration lancée sur %s : suivie ici", fr_on_name_.c_str()) : e);
                              });
                              fr_peer_live_ = true;
                              fr_peer_at_ = now_;  // première lecture dans 2 s
                          });
        return;
    }
    open_hold_confirm(trf("Restaurer la sauvegarde complète du %s ?", fr_date(a["created_unix"].as_int()).c_str()),
                      tr("L'état actuel de ce qui sera remplacé est d'abord mis de côté sur la console. Un fichier plus récent ici est gardé."),
                      [this, body] {
                          model_.command("POST", "/api/v2/tasks", body, [this](const std::string& e, const std::string&) { post_toast(e.empty() ? tr("Restauration lancée : suivez-la dans Tâches") : e); });
                          tr_screen_ = 2; tr_tab_ = -1;
                          tr_task_ = 0;
                      });
}

// ---- Reprise guidée, lot 0 : la sauvegarde système de Sony sur une clé USB --------------------------------------------
// Lecture seule : on guide jusqu'à l'écran de Sony, on relève ce qui est déjà sur la clé, on reconnaît la nouvelle archive
// à son nom au retour, et l'utilisateur confirme qu'il a vu « Sauvegarde terminée ». Rien n'est écrit sur la clé.
void Ui::sony_flow() {
    model_.command("GET", "/api/v2/sony-backup", "", [this](const std::string& e, const std::string& body) {
        Json j;
        const bool ok = e.empty() && Json::parse(body, j) && j.is_object();
        post_ui([this, ok, j, e] {
            if (!ok) { toast(e.empty() ? std::string(tr("Réponse illisible")) : e); return; }
            sony_menu(j);
        });
    });
}

void Ui::sony_guide() {
    open_actions(tr("Lancer la sauvegarde de la console"), {{tr("Compris"), [] {}}});
    popup_note_ = std::string(tr("Paramètres › Système › Logiciel système › Sauvegarde et restauration › Sauvegarder votre PS5.")) + "\n" +
                  tr("La console redémarre deux fois : c'est normal. À la fin, elle affiche « Sauvegarde terminée ».") + "\n" +
                  tr("Revenez ensuite ici : Paramètres › Commencer › Sauvegarde Sony sur clé USB.") + "\n" +
                  tr("Pas dedans : les trophées et les jeux du stockage étendu.");
}

void Ui::sony_menu(const Json& j) {
    if (j.has("error")) { toast(j["error"].as_string()); return; }
    if (j["disks"].items().empty()) { toast(tr("Branchez une clé USB en FAT32 ou exFAT (pas le stockage étendu), puis rouvrez cette étape.")); return; }
    const bool has_before = j.has("before_at");
    std::string note;
    int shown = 0;
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    acts.push_back({tr("Préparer : noter ce qui est déjà sur la clé"), [this] {
        model_.command("POST", "/api/v2/sony-backup/before", "{}", [this](const std::string& err, const std::string&) {
            if (!err.empty()) { post_toast(err); return; }
            post_ui([this] { sony_guide(); });
        });
    }});
    acts.push_back({tr("Le chemin dans les Paramètres de la console"), [this] { sony_guide(); }});
    bool offered = false, offered_copy = false;
    for (const auto& b : j["backups"].items()) {
        const std::string date = b["date"].as_string().empty() ? b["dir"].as_string() : b["date"].as_string();
        const std::string size = size_text(static_cast<std::uint64_t>(b["bytes"].as_int()));
        const bool confirmed = b["confirmed_at"].as_int() > 0, fresh = b["new"].as_bool();
        if (shown < 4) {
            note += (note.empty() ? "" : "\n") + b["label"].as_string() + "  ·  " + date + "  ·  " + size +
                    (confirmed ? std::string("  ·  ") + tr("confirmée terminée") : fresh ? std::string("  ·  ") + tr("nouvelle") : std::string());
            for (const auto& c : b["copies"].items()) {
                const std::string st = c["state"].as_string(), lb = c["label"].as_string();
                note += "\n    " + (st == "done" ? trf("copie vérifiée sur %s", lb.c_str()) : st == "failed" || st == "cancelled" ? trf("copie sur %s : échouée", lb.c_str()) : trf("copie en cours vers %s", lb.c_str()));
            }
            ++shown;
        }
        // Lot 2 + B17 : une archive confirmée se copie N'IMPORTE OÙ (interne, autre clé, NAS, nuage, l'autre PS5), en copie
        // vérifiée ; rien n'est retiré de la clé.
        if (confirmed && !offered_copy) {
            offered_copy = true;
            const std::string place = b["place"].as_string(), dir = b["dir"].as_string();
            acts.push_back({tr("Copier vers… (copie vérifiée)"), [this, place, dir] {
                std::vector<std::pair<std::string, std::function<void()>>> u;
                for (const auto& pl : snap_->places) {
                    if (pl.type == "switch" || pl.readonly || pl.id == place) continue;
                    const std::string dst = pl.id, lb = pl.label;
                    u.push_back({lb + (pl.type == "internal" ? "  ·  " + std::string(tr("perdue si la console est effacée : gardez aussi une copie ailleurs")) : std::string()), [this, place, dir, dst, lb] {
                        Json c = Json::object();
                        c.set("place", place);
                        c.set("dir", dir);
                        c.set("dst", dst);
                        model_.command("POST", "/api/v2/sony-backup/copy", c.dump(), [this, lb](const std::string& err, const std::string&) {
                            post_toast(err.empty() ? trf("Copie de la sauvegarde Sony vers %s lancée : suivez-la dans Tâches", lb.c_str()) : err);
                        });
                    }});
                }
                open_actions(tr("Copier la sauvegarde Sony vers…"), std::move(u));
            }});
        }
        // Confirmer : une nouvelle (absente du relevé « avant ») ; sans relevé, la plus récente seulement.
        if (!confirmed && (fresh || (!has_before && !offered))) {
            offered = true;
            const std::string place = b["place"].as_string(), dir = b["dir"].as_string();
            acts.push_back({trf("Je confirme : « Sauvegarde terminée » (%s, %s)", date.c_str(), size.c_str()), [this, place, dir] {
                Json c = Json::object();
                c.set("place", place);
                c.set("dir", dir);
                model_.command("POST", "/api/v2/sony-backup/confirm", c.dump(), [this](const std::string& err, const std::string&) {
                    post_toast(err.empty() ? std::string(tr("Sauvegarde Sony confirmée. Gardez la clé à part, ailleurs que la console.")) : err);
                    post_ui([this] { start_at_ = 0; });  // l'étape de Commencer est relue
                });
            }});
        }
    }
    // B17 : une copie (interne, NAS, nuage, autre PS5) remise sur une clé, là où la console la cherche pour restaurer.
    for (const auto& c : j["copies"].items()) {
        const std::string dst = c["dst"].as_string(), dir = c["dir"].as_string(), lb = c["label"].as_string();
        const std::string date = c["date"].as_string().empty() ? dir : c["date"].as_string();
        const Json disks = j["disks"];
        acts.push_back({trf("Remettre sur une clé USB : %s (copie sur %s)", date.c_str(), lb.c_str()), [this, dst, dir, disks] {
            std::vector<std::pair<std::string, std::function<void()>>> u;
            for (const auto& d : disks.items()) {
                const std::string usb = d["place"].as_string(), ul = d["label"].as_string();
                u.push_back({ul + (d.has("free") ? "  ·  " + trf("%s libres", size_text(static_cast<std::uint64_t>(d["free"].as_int())).c_str()) : std::string()), [this, dst, dir, usb, ul] {
                    Json c = Json::object();
                    c.set("dst", dst);
                    c.set("dir", dir);
                    c.set("usb", usb);
                    model_.command("POST", "/api/v2/sony-backup/put-back", c.dump(), [this, ul](const std::string& err, const std::string&) {
                        post_toast(err.empty() ? trf("La sauvegarde Sony revient sur %s : suivez-la dans Tâches", ul.c_str()) : err);
                    });
                }});
            }
            open_actions(tr("Sur quelle clé USB ?"), std::move(u));
        }});
    }
    if (note.empty()) note = tr("Aucune sauvegarde Sony sur la clé pour l'instant.");
    for (const auto& d : j["disks"].items())
        if (d.has("total")) note += "\n" + trf("%s : %s libres sur %s", d["label"].as_string().c_str(), size_text(static_cast<std::uint64_t>(d["free"].as_int())).c_str(), size_text(static_cast<std::uint64_t>(d["total"].as_int())).c_str());
    note += "\n" + std::string(tr("Confirmez seulement après avoir vu « Sauvegarde terminée » à l'écran de la console. L'archive est chiffrée : on vérifie sa présence et sa taille, pas son contenu."));
    open_actions(tr("Sauvegarde Sony sur clé USB"), std::move(acts));
    popup_note_ = note;
}

// Fiches de récupération (plan « sans oubli ») : Jelly5, Mortalfin, RetroArch, Crux2 — ce qu'il faut garder, ce qui est
// là, et par où ça revient. Lecture seule ; les secrets ne sont jamais lus ni montrés.
namespace {
[[maybe_unused]] const char* const card_texts[] = {N_("Appli"), N_("Données de l'appli (/user/download)"), N_("l'appli s'ouvre comme avant"), N_("Compte et serveurs"), N_("lisible seulement appli ouverte ; remis en entier"), N_("la bibliothèque du bon serveur s'affiche"),
    N_("Serveur"), N_("Utilisateur"), N_("Identifiant d'utilisateur"), N_("Identifiant de l'appareil"), N_("Session (jeton)"), N_("sans coffre : se reconnecter"),
    N_("le compte est accepté sans se reconnecter"), N_("Réglages"), N_("Réglages par cœur"), N_("Listes de jeux"), N_("Cœurs"),
    N_("les listes de jeux s'affichent et un jeu démarre"), N_("remis à leur place exacte"), N_("un jeu PS2 démarre avec son BIOS")};
}
void Ui::recovery_cards() {
    model_.command("GET", "/api/v2/recovery-cards", "", [this](const std::string& e, const std::string& body) {
        Json j;
        const bool ok = e.empty() && Json::parse(body, j) && j.is_object();
        post_ui([this, ok, j, e] {
            if (!ok) { toast(e.empty() ? std::string(tr("Réponse illisible")) : e); return; }
            if (j.has("error")) { toast(j["error"].as_string()); return; }
            std::string note;
            const bool vault = j["vault"].as_bool();
            int auto_ok = 0;
            for (const auto& c : j["cards"].items()) {
                if (c["auto"].as_bool() && !c["missing"].as_int()) { ++auto_ok; continue; }  // B18 : tout est là, seulement comptée
                bool any = c["installed"].as_bool();
                for (const auto& f : c["files"].items()) any = any || f["present"].as_bool();
                note += (note.empty() ? "" : "\n") + c["name"].as_string() + (any ? std::string() : std::string("  ·  ") + tr("pas sur cette console"));
                for (const auto& f : c["files"].items()) {
                    const bool v = f["via"].as_string() == "vault";
                    const std::string st = !f["present"].as_bool() ? std::string(tr("absent sur cette console"))
                                         : v || !f.has("bytes") ? std::string(tr("présent")) : trf("présent · %s", size_text(static_cast<std::uint64_t>(f["bytes"].as_int())).c_str());
                    const char* how = v ? (vault ? tr("par le coffre") : tr("coffre absent : à refaire")) : tr("par la sauvegarde complète");
                    note += "\n    " + std::string(tr(f["label"].as_string().c_str())) + "  ·  " + st + "  ·  " + how;
                }
                if (any) note += "\n    " + trf("Après la remise : %s", tr(c["check"].as_string().c_str()));
            }
            if (auto_ok) note += (note.empty() ? "" : "\n") + trf("%d autre(s) appli(s) : tout est présent", auto_ok);
            open_actions(tr("Fiches de récupération des applis"), {{tr("Fermer"), [] {}}});
            popup_note_ = note;
        });
    });
}

}  // namespace app
