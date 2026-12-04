// SPDX-License-Identifier: AGPL-3.0-or-later
#include "center_ui.hpp"

#include <map>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>

#include "audio.hpp"
#include "core/ours.hpp"
#include "i18n.hpp"
#include "kb_layout.hpp"  // ticket #3 : la disposition du clavier selon la langue (commune avec Backup Center)
#include "vault_flow.cpp"  // le parcours du coffre, commun avec Backup Center (app/src ; inclus ici, jamais compilé seul)

namespace center {

using app::FontSize;
using app::rgb;
using app::tr;
using app::trf;
using app::N_;

namespace {
// Même mise en page que Backup Center (marge, barre du haut, aides du bas) ; l'accent passe au violet.
constexpr int margin = 96;
namespace col {
constexpr auto panel = rgb(26, 20, 58), panel2 = rgb(37, 28, 80),
               line = rgb(58, 46, 108), text = rgb(242, 238, 252), muted = rgb(167, 160, 196), accent = rgb(167, 123, 255),
               light = rgb(217, 200, 255), ok = rgb(95, 211, 154), warn = rgb(240, 184, 103), bad = rgb(255, 123, 138),
               off = rgb(110, 104, 136);
}
// C26 : la configuration réunie (comme Backup Center) : Commencer, Switch, la liaison et Dépannage y entrent.
// E15 (C25) : rangées et nommées comme Backup Center (Commencer, Notifications, Général… Coffre, Réseau, Mises à jour et
// démarrage… Soutenir le projet, puis À propos en dernier) ; celles propres à PS5 Center à la place la plus proche.
const char* const set_names[] = {N_("Commencer"), N_("Notifications"), N_("Général"), N_("Sons"), N_("Affichage"), N_("Comportement"), N_("Switch"), N_("Coffre"), N_("Réseau"), N_("Mises à jour et démarrage"), N_("Dépannage"), N_("Soutenir le projet"), N_("À propos")};
const char* const set_heads[] = {N_("COMMENCER"), N_("NOTIFICATIONS"), N_("GÉNÉRAL"), N_("SONS"), N_("AFFICHAGE"), N_("COMPORTEMENT"), N_("SWITCH"), N_("COFFRE"), N_("RÉSEAU"), N_("MISES À JOUR ET DÉMARRAGE"), N_("DÉPANNAGE"), N_("SOUTENIR LE PROJET"), N_("À PROPOS")};  // titres de rubrique (charte §4.3)
constexpr int set_count = 13;
enum { sec_start, sec_notices, sec_general, sec_sounds, sec_display, sec_behavior, sec_switch, sec_vault, sec_network, sec_updates, sec_help, sec_support, sec_about };
// 1/12 (propriétaire, comme Backup Center) : « Général » a trois onglets, Général, Notifications et Sons ; □ passe de l'un à
// l'autre. Les trois sections gardent tout ce qu'elles avaient (rien de perdu), seul le menu change.
const int set_menu[] = {sec_start, sec_general, sec_display, sec_behavior, sec_switch, sec_vault, sec_network, sec_updates, sec_help, sec_support, sec_about};
constexpr int set_menu_count = static_cast<int>(sizeof set_menu / sizeof *set_menu);
static_assert(set_menu_count == set_count - 2, "chaque section a sa place dans le menu (Notifications et Sons dans Général)");
bool in_general(int sec) { return sec == sec_general || sec == sec_notices || sec == sec_sounds; }
int set_menu_index(int sec) {  // Notifications et Sons sont des onglets de Général
    if (in_general(sec)) sec = sec_general;
    for (int i = 0; i < set_menu_count; ++i) if (set_menu[i] == sec) return i;
    return 0;
}
const char* const tab_names[] = {N_("Accueil"), N_("Maison"), N_("Jeux"), N_("Joueurs"), N_("Boutique"), N_("Mises à jour"), N_("Amis")};
// C29c : les quatre niveaux de la liaison (center_model.hpp, LinkQuality) et ce qu'ils veulent dire.
const char* const link_names[] = {N_("Excellent"), N_("Bon"), N_("Jouable"), N_("Faible")};
const char* const link_hints[] = {N_("comme sur place"), N_("tous les jeux"), N_("jeux d'aventure, pas de compétition"), N_("la partie peut saccader")};

// 29/11 : les fonctions en essai (moteur : help.cpp, kFeatures), chacune avec ce qu'elle fait, l'endroit où elle se règle et le
// refus du moteur quand elle est coupée. Aucune n'est perdue : tests/test_essais_table.py compare cette table, celle du
// web (hub.js, HUB_ESSAIS) et le moteur.
struct Essai { const char* key; const char* name; const char* use; const char* where; const char* refused; };
const Essai kEssais[] = {
    {"launch", N_("Lancer un jeu"), N_("« Reprendre » et « Lancer » démarrent le jeu sur cette PS5."), N_("Joueurs et Jeux"), "lancer est coupé (Dépannage)"},
    {"foldercopy", N_("Copier un dossier"), N_("Un dossier de cette PS5 vers une clé ou un NAS, en copie seulement."), N_("Maison › Stockage et dossiers"), "copier un dossier est coupé (Dépannage)"},
    {"multipad", N_("Joueurs 2 à 4"), N_("Un ami invité à jouer a sa propre manette, joueur 2, 3 ou 4."), N_("Jouer à distance"), nullptr},
    {"tvwatch", N_("Regarder depuis la télé"), N_("Voir la partie qui se joue sur une autre PS5."), N_("Maison, une PS5 en jeu"), "regarder depuis la télé : essai à faire (Dépannage)"},
    {"sensors", N_("Lire les capteurs"), N_("Température et modèle de la console, lus à l'ouverture de Santé, 2 secondes au plus."), N_("Maison › Santé"), nullptr},
    {"body", N_("Lire le ventilateur"), N_("La vitesse du ventilateur de cette PS5."), N_("Maison › Santé"), nullptr},
    {"trophies", N_("Lire les trophées"), N_("Les trophées de chaque joueur."), N_("Joueurs › Trophées"), nullptr},
    {"gallery", N_("Lire la galerie"), N_("Captures et vidéos de la console."), N_("Joueurs › Galerie"), nullptr},
    {"remoteplay", N_("Vérifier pour jouer à distance"), N_("L'état de la Lecture à distance, avant de jouer d'une autre PS5."), N_("Maison, fiche de la console"), "jouer à distance est coupé (Dépannage)"},
    {"webplay", N_("Jouer dans la page web"), N_("Jouer depuis un navigateur du même réseau."), N_("Maison, fiche de la console"), "jouer dans la page est coupé (Dépannage)"},
    {"parental_close", N_("Fermeture douce"), N_("À la fin du temps : un message, puis le jeu se ferme."), N_("Joueurs, contrôle parental"), "la fermeture douce est coupée (Dépannage)"},
    {"overlay_toggle", N_("Barre d'infos en jeu"), N_("Images par seconde et chaleur pendant une partie, par onionHEN."), N_("Paramètres › Affichage"), "réglage de la barre en jeu coupé (Dépannage) : essai à faire avec l'accord du propriétaire"},
    {"fps_native", N_("Images par seconde par PS5 Center"), N_("Le rythme de l'image à l'écran, lu par PS5 Center lui-même pendant une partie, sans onionHEN ; seulement quand En jeu ou un bandeau le demande."), N_("Maison › En jeu"), nullptr},
    {"wake", N_("Réveiller une PS5"), N_("Sort de repos une PS5 associée, par la lecture à distance."), N_("Maison › une PS5 en repos"), "réveil à distance coupé (Dépannage) : essai à faire avec l'accord du propriétaire"},
    {"lightbar", N_("Barre lumineuse"), N_("La barre de la manette prend la couleur de PS5 Center tant que l'appli est ouverte, puis reprend la sienne."), N_("Paramètres › Affichage"), nullptr},
    {"led", N_("LED de la console"), N_("Une seule couleur sur la LED de cette PS5, puis remise d'origine ; seulement sur la console armée par son nom."), N_("Santé › cette PS5 (web)"), "LED de la console coupée (Dépannage) : essai à faire avec l'accord du propriétaire"},
    {"trophy_write", N_("Trophées en écriture"), N_("Débloquer un seul trophée bronze d'un jeu de test, avec une copie avant et un retour en arrière ; seulement sur la console armée, hors PSN."), N_("Trophées › la liste d'un jeu (web)"), "trophées en écriture coupés (Dépannage) : essai à faire avec l'accord du propriétaire"},
    {"fan_native", N_("Seuil des ventilateurs"), N_("Les ventilateurs accélèrent plus tôt, réglé par PS5 Center lui-même, sans onionHEN."), N_("Maison › Santé"), "seuil des ventilateurs coupé (Dépannage) : essai à faire avec l'accord du propriétaire"},
};
constexpr int kEssaiCount = static_cast<int>(sizeof kEssais / sizeof *kEssais);
int essai_index(const char* key) { for (int i = 0; i < kEssaiCount; ++i) if (std::string(kEssais[i].key) == key) return i; return -1; }

// C29c : le refus du moteur tant que quelqu'un joue ou regarde dans la page (sans « cut_play ») : la télé pose la question.
const char* const kCutPlay = "des amis jouent ou regardent sur cette PS5 : leur partie s'arrête";
// Lancer (29/11) : le refus du moteur quand la tâche en cours touche CE jeu (son texte fixe, error_key) : la télé pose la question.
const char* const kGameBusy = "%s est en cours pour ce jeu : attendre la fin, ou la mettre en pause et lancer ?";
const char* const game_views[] = {N_("Tout"), N_("Sur une seule PS5"), N_("Sur plusieurs PS5"), N_("Pour faire de la place"), N_("Jamais joués"), N_("À sauvegarder"), N_("Applications")};
// Lot 81 : où est chaque copie (champ « storage » du moteur), et le filtre « Où » de l'affichage.
const char* const store_codes[] = {"", "internal", "usb", "ext", "m2"};
const char* const store_names[] = {N_("Partout"), N_("Interne"), N_("USB"), N_("Stockage étendu"), N_("M.2")};
// 4/12 : les noms de disques que le moteur envoie en français (« Interne », « Stockage étendu », « Stockage M.2 »,
// « USB 1 », « Salon · Interne ») : traduits à l'affichage, le nom de la console gardé tel quel. Comme pcPlaceText (web).
const char* const place_names[] = {N_("Interne"), N_("Stockage étendu"), N_("Stockage M.2")};
std::string place_text(const std::string& label) {
    (void)place_names;  // pour le catalogue de la télé
    static const std::string sep = " · ";
    const auto at = label.rfind(sep);
    if (at != std::string::npos) return label.substr(0, at + sep.size()) + tr(label.substr(at + sep.size()).c_str());
    return tr(label.c_str());
}
const char* store_name(const std::string& code) {
    for (int i = 1; i < 5; ++i) if (code == store_codes[i]) return store_names[i];
    return "";
}
const char* const game_sorts[] = {N_("titre"), N_("taille"), N_("temps de jeu"), N_("dernière copie")};
// Recherche sans casse ni accents latins courants (les autres écritures telles quelles).
std::string folded(const std::string& s) {
    static const char* const from = "ÀÂÄàâäÉÈÊËéèêëÎÏîïÔÖôöÙÛÜùûüÇç";
    static const char to[] = "aaaaaaeeeeeeeeiiiioooouuuuuucc";
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto u = static_cast<unsigned char>(s[i]);
        if (u >= 'A' && u <= 'Z') { out += static_cast<char>(u + 32); continue; }
        bool done = false;
        if (u == 0xC3 && i + 1 < s.size())
            for (int k = 0; to[k] && !done; ++k) if (from[2 * k + 1] == s[i + 1]) { out += to[k]; ++i; done = true; }
        if (!done) out += s[i];
    }
    return out;
}

bool deploy_over(const std::string& st) { return st == "done" || st == "already" || st == "refused" || st == "failed" || st == "cancelled"; }
std::string deploy_state(const pbc::Json& t) {
    const std::string st = t["state"].as_string();
    return st == "done" ? (t["confirmed"].as_bool() ? tr("terminée") : tr("demandée à la console")) : st == "already" ? tr("déjà là") : st == "refused" ? tr("refusée")
         : st == "failed" ? tr("échec") : st == "cancelled" ? tr("arrêtée") : st == "offline" ? tr("attend son retour") : st == "copy" ? tr("copie")
         : st == "verify" ? tr("vérification") : st == "install" ? tr("installation") : tr("en attente");
}
std::string clock_text(std::int64_t t);  // « 21:42 » (plus bas)
std::string minutes_text(std::int64_t m);  // « 1 h 05 » (plus bas, avec les sessions de jeu)
std::string size_text(std::uint64_t b) {
    const char* u[] = {tr("o"), tr("Ko"), tr("Mo"), tr("Go"), tr("To")};
    double v = static_cast<double>(b);
    int i = 0;
    while (v >= 1000 && i < 4) { v /= 1000; ++i; }
    char out[48];
    if (i && v < 10) std::snprintf(out, sizeof out, "%.1f %s", v, u[i]); else std::snprintf(out, sizeof out, "%.0f %s", v, u[i]);
    for (char* p = out; *p; ++p) if (*p == '.') { *p = app::i18n::decimal(); break; }
    return out;
}

// « il y a 3 min », « il y a 2 h », « il y a 4 j ».
std::string ago(std::int64_t at) {
    if (at <= 0) return tr("jamais vue");
    const std::int64_t d = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::time(nullptr)) - at);
    if (d < 120) return tr("à l'instant");
    if (d < 7200) return trf("il y a %d min", static_cast<int>(d / 60));
    if (d < 172800) return trf("il y a %d h", static_cast<int>(d / 3600));
    return trf("il y a %d j", static_cast<int>(d / 86400));
}

// Bloc 4 : la dernière copie d'un jeu, toutes PS5 réunies (« copie il y a 3 j · NAS (FTP) »), ou « pas sauvegardé ».
std::string saved_text(const Game& g) {
    if (!g.saved) return tr("pas sauvegardé");
    if (g.old_copy()) return g.saved_at.empty() ? trf("copie ancienne, %s", ago(g.saved).c_str()) : trf("copie ancienne, %s · %s", ago(g.saved).c_str(), g.saved_at.c_str());  // plus de 30 jours
    return g.saved_at.empty() ? trf("copie %s", ago(g.saved).c_str()) : trf("copie %s · %s", ago(g.saved).c_str(), g.saved_at.c_str());
}

// Versions « 3.2.15 » : -1 plus ancienne, 0 égale, 1 plus récente.
int compare_versions(const std::string& a, const std::string& b) {
    int x[3] = {0, 0, 0}, y[3] = {0, 0, 0};
    std::sscanf(a.c_str(), "%d.%d.%d", &x[0], &x[1], &x[2]);
    std::sscanf(b.c_str(), "%d.%d.%d", &y[0], &y[1], &y[2]);
    for (int i = 0; i < 3; ++i) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

std::vector<std::string> wrap(const std::string& text, FontSize size, int max_w) {
    std::vector<std::string> lines;
    if (const std::size_t nl = text.find('\n'); nl != std::string::npos) {  // retour à la ligne voulu
        lines = wrap(text.substr(0, nl), size, max_w);
        if (lines.empty()) lines.push_back("");
        for (auto& l : wrap(text.substr(nl + 1), size, max_w)) lines.push_back(std::move(l));
        return lines;
    }
    std::string cur;
    std::size_t i = 0;
    while (i <= text.size()) {
        const std::size_t sp = text.find(' ', i);
        const std::string word = text.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
        const std::string tryline = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && Surface::measure(tryline, size) > max_w) { lines.push_back(cur); cur = word; }
        else cur = tryline;
        if (sp == std::string::npos) break;
        i = sp + 1;
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}
}  // namespace

// ---- Entrées -------------------------------------------------------------------------------

// Coffre : les fenêtres, le clavier et les appels de PS5 Center pour le parcours commun (vault_flow.cpp).
void Ui::vault_setup() {
    vault_ = std::make_shared<vaultui::Flow>();
    vaultui::Host h;
    h.menu = [this](std::string title, std::string note, std::vector<vaultui::Choice> items, int sel) {
        Dialog d;
        d.title = title;
        d.note = std::move(note);
        for (auto& c : items) d.choices.push_back({c.label, c.fn});
        d.sel = std::max(0, std::min(sel, static_cast<int>(items.size()) - 1));
        dialog_ = std::make_unique<Dialog>(std::move(d));
        vault_title_ = std::move(title);
    };
    h.ask = [this](std::string title, std::function<void(std::string)> done) {
        open_keyboard(std::move(title), "", nullptr);
        kb_done_ = [this, done] { std::string t = std::move(kb_text_); kb_text_.clear(); done(std::move(t)); };
    };
    auto box = vault_box_;
    h.call = [this, box](std::string method, std::string path, std::string body, std::function<void(std::string, pbc::Json)> done) {
        model_.request(std::move(method), std::move(path), std::move(body), [box, done](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(box->mu);
            box->list.push_back([done, e, j] { done(e, j); });
        });
    };
    h.toast = [this](std::string t) { toast(std::move(t)); };
    h.dismiss = [this] { if (dialog_ && dialog_->title == vault_title_) dialog_.reset(); };
    vault_->set_host(std::move(h));
}

bool Ui::update(const Input& in, std::uint64_t now_ms) {
    now_ = now_ms;
    if (!started_) started_ = now_ms;
    bool dirty = false;
    if (!features_boot_ && snap_ && snap_->connected) { features_boot_ = true; essais_load(); }  // 0.6.15 : une fois (barre lumineuse)
    if (model_.serial() != seen_serial_) {
        seen_serial_ = model_.serial(); snap_ = model_.snapshot(); dirty = true;
        // C27 : un petit son quand une partie commence sur une autre PS5 ; jamais au premier relevé, ni si l'on joue ici.
        std::vector<std::string> now_playing;
        bool here_game = false;
        for (const auto& c : snap_->consoles) { if (c.here && c.fg_game) here_game = true; if (!c.here && c.online && c.fg_game) now_playing.push_back(c.id); }
        bool fresh = false;
        for (const auto& id : now_playing) if (std::find(playing_seen_.begin(), playing_seen_.end(), id) == playing_seen_.end()) fresh = true;
        if (fresh && playing_init_ && !here_game) app::audio::play(app::audio::Sound::success);  // coupé avec les sons (Paramètres › Sons)
        if (snap_->consoles_loaded) { playing_seen_ = std::move(now_playing); playing_init_ = true; }
    }
    if (snap_->settings_loaded && snap_->theme != theme_seen_ && (!theme_local_at_ || now_ - theme_local_at_ > 3000)) {  // lot 79 : le thème du moteur
        theme_seen_ = snap_->theme;
        if (theme::set(theme_seen_)) dirty = true;
    }
    if (view_.serial() != seen_view_) { seen_view_ = view_.serial(); dirty = true; }
    if (tiles_.serial() != seen_tiles_) { seen_tiles_ = tiles_.serial(); dirty = true; }
    if (snap_->games_list != game_list_seen_) { game_list_seen_ = snap_->games_list; game_list_ = snap_->games_list; dirty = true; }  // choisi ailleurs (web)
    if (covers_.serial() != seen_covers_) { seen_covers_ = covers_.serial(); dirty = true; }  // une jaquette est arrivée
    if (const std::int64_t m = static_cast<std::int64_t>(std::time(nullptr)) / 60; m != minute_seen_) { minute_seen_ = m; dirty = true; }  // 2/12 : les durées affichées
    {   // sons de l'interface, musique, volume : les réglages du moteur, partagés avec Backup Center (musique non par défaut)
        const bool local = sound_local_at_ && now_ - sound_local_at_ < 3000;  // choisi ici, pas encore relu
        const bool su = local ? sound_ui_l_ : snap_->sound_ui, mu = local ? music_l_ : snap_->music;
        const int vo = local ? volume_l_ : snap_->volume;
        const int k = (su ? 1 : 0) | (mu ? 2 : 0) | (vo << 2);
        if (k != sound_key_) { sound_key_ = k; app::audio::configure(su, mu, vo); }
    }
    if (snap_->settings_loaded && snap_->language != seen_language_) {  // langue changée (ici, dans Backup Center ou sur le web)
        seen_language_ = snap_->language;
        if (seen_language_ != app::i18n::setting()) { (void)app::i18n::apply(seen_language_); dirty = true; }
    }
    std::vector<std::function<void()>> steps;  // toutes les réponses arrivées depuis l'image d'avant, dans l'ordre
    {
        std::lock_guard<std::mutex> l(*pending_mu_);
        if (!pending_toast_->empty()) { toast(*pending_toast_); pending_toast_->clear(); dirty = true; app::audio::play(app::audio::Sound::notify); }  // C23 : le son des bulles (le résultat d'une action), coupé avec les sons
        steps.swap(pending_step_->q);
    }
    for (auto& f : steps) { f(); dirty = true; }  // hors du verrou : une étape peut en demander d'autres
    if (!vault_) vault_setup();
    {
        std::vector<std::function<void()>> todo;
        { std::lock_guard<std::mutex> l(vault_box_->mu); todo.swap(vault_box_->list); }
        for (auto& f : todo) { f(); dirty = true; }
    }
    vault_->tick(now_, snap_->connected && snap_->settings_loaded && !dialog_ && !kb_open_ && !settings_ && !welcome_on() && !engine_wait() && (tab_ == home || tab_ == consoles) && hub_ == Hub::none && !sheet_);
    if (free_.phase && !free_.asked && now_ >= free_.next) free_follow();  // suivi de la désinstallation (et de la copie de ses parties)  // « Pour faire de la place » : copie, puis désinstallation
    if (!welcome_done_) welcome_tick();  // 2/12 : une fois (rien à lire ensuite)
    first_tick();  // 2/12 : une fois, l'écran de départ commun (première installation seulement)
    if (!whats_new_done_) whats_new_tick();  // 1/12 : une fois par version (rien à lire ensuite)
    reopen_tick();  // 3.2.57 : une version plus récente installée pendant que l'appli est ouverte : la rouvrir (une fois)
    if (settings_redraw_) { settings_redraw_ = false; dirty = true; }  // Paramètres : la page a défilé jusqu'à la carte choisie
    if (!dialog_ && !settings_ && !welcome_on())  // un ami propose un envoi : la fenêtre s'ouvre, une fois par proposition
        for (const auto& o : snap_->offers_in)
            if (o.state == "waiting" && offers_seen_.insert(o.id).second) { open_incoming(o); dirty = true; break; }
    if (!start_applied_ && snap_->settings_loaded) {  // lot 77 : Paramètres › Affichage, « Onglet à l'ouverture »
        start_applied_ = true;
        if (snap_->start_tab == "games" && tab_ == home && !sheet_) { tab_ = games; dirty = true; }
    }
    if (snap_->task_note_id != seen_task_note_) {  // lot 77 : « Message à la fin d'une tâche »
        seen_task_note_ = snap_->task_note_id;
        if (snap_->task_toast && !snap_->task_note.empty()) { toast(snap_->task_note); dirty = true; }
    }
    if (hub_ == Hub::tasks && tsk_next_ && now_ >= tsk_next_ && !hub_loading_ && !dialog_) { tsk_next_ = 0; tasks_load(true); }  // seulement pendant une tâche, écran ouvert
    if (watch_ && now_ >= watch_poll_at_) { watch_poll_at_ = now_ + 1000; watch_poll(); }  // C22 : l'état, écran ouvert seulement
    if (hub_due_ && now_ >= hub_due_) { if (hub_ != Hub::none) hub_open(hub_, false); hub_due_ = 0; dirty = true; }  // □ □ □ : seul le menu où l'on s'arrête est lu
    if (dep_ && dep_step_ == 2 && !dep_busy_ && now_ >= dep_next_) deploy_poll();  // seulement sur l'écran de suivi
    if (rp_poll_at_ && now_ >= rp_poll_at_) remote_poll();  // 0.4 : seulement pendant une association (10 s au plus côté moteur)
    if (phone_poll_at_ && now_ >= phone_poll_at_) phone_poll();  // seulement pendant « Associer un téléphone »
    if (sw_poll_at_ && now_ >= sw_poll_at_ && hub_ == Hub::switches) switch_poll();  // seulement pendant un envoi, écran ouvert
    if (sw_setup_at_ && now_ >= sw_setup_at_) switch_setup_poll();  // seulement pendant une configuration « jouer à distance »
    if (!toast_.empty() && now_ > toast_until_) { toast_.clear(); dirty = true; }
    if (in.quit_progress != quit_) { quit_ = in.quit_progress; dirty = true; }
    if (tab_ == home && last_tab_ != home) model_.week_load();  // « Joué cette semaine » : une fois par ouverture de l'Accueil
    if (tab_ == shop && !shop_id_.empty() && shop_poll_at_ && now_ >= shop_poll_at_) shop_poll();
    if (sister_busy_ && now_ >= sister_poll_at_) sister_poll();  // l'appli sœur s'installe : une lecture par seconde, pas plus  // seulement pendant une installation, fiche ouverte
    if (tab_ == shop && shop_state_ == ShopState::loading && shop_retry_ && now_ >= shop_retry_) { shop_retry_ = 0; shop_load(false); }
    if (tab_ == shop && shop_state_ == ShopState::none) shop_load(false);  // une fois, à la première ouverture
    if (tab_ == shop && !shop_dl_loading_ && !shop_dl_.is_object()) shop_dl_load(false);  // C14 : Orbit, BlackBox (une fois)
    last_tab_ = static_cast<int>(tab_);
    model_.watch(hub_ == Hub::organize || hub_ == Hub::search ? Watch::games : tab_ == processes ? Watch::procs : tab_ == games ? Watch::games : tab_ == friends ? Watch::friends : Watch::consoles);
    if (tab_ == players && hub_ == Hub::none) { go_view(players, 0, false); dirty = true; }  // Joueurs n'a que des menus : jamais vide
    if (tab_ == home && hub_ == Hub::none && !settings_ && (!home_read_at_ || now_ - home_read_at_ > 60000)) home_load();  // Accueil à l'écran : une lecture par minute au plus
    {   // 0.3 : vitrine après 3 ou 10 min sans touche (Paramètres › Affichage), seulement sur un écran calme
        if (!last_key_at_) last_key_at_ = now_;
        const bool calm = !dialog_ && !kb_open_ && !settings_ && !welcome_on() && !engine_wait() && !dep_ && snap_->settings_loaded;
        if (!showcase_ && calm && snap_->showcase_min > 0 && now_ - last_key_at_ > static_cast<std::uint64_t>(snap_->showcase_min) * 60000) { showcase_ = true; showcase_at_ = now_; showcase_key_ = 0; dirty = true; }
        if (showcase_) {  // redessinée seulement quand l'image (20 s) ou la minute change
            const std::uint64_t key = (now_ - showcase_at_) / 20000 * 100000 + static_cast<std::uint64_t>(std::time(nullptr) / 60 % 100000);
            if (key != showcase_key_) { showcase_key_ = key; dirty = true; }
        }
    }
    model_.showcase(showcase_);
    model_.home_live(!showcase_ && tab_ == consoles && !sheet_ && !settings_ && hub_ == Hub::none && !dep_ && !sess_ && !welcome_on());  // santé toutes les 5 s : Maison à l'écran
    std::uint32_t k = in.pressed;
    // C21 P13 ; 29/11 : le code parent tapé est gardé 2 min au plus après sa saisie (jamais prolongé par les touches), puis redemandé
    if ((!parental_pin_.empty() || !fam_pins_.empty()) && pin_at_ && now_ - pin_at_ > 120000) { parental_pin_.clear(); fam_pins_.clear(); pin_at_ = 0; }
    if (k) last_key_at_ = now_;
    if (k && showcase_) { showcase_ = false; return true; }  // la touche ramène où l'on était, sans rien faire d'autre
    if (layout::mirrored() && (k & (key::left | key::right)) && (k & (key::left | key::right)) != (key::left | key::right))
        k ^= key::left | key::right;  // mise en page en miroir : ◀ ▶ suivent l'écran (coupé par défaut)
    if (!k) return dirty;
    if (k & (key::up | key::down | key::left | key::right)) app::audio::play(app::audio::Sound::move);
    else if (k & key::circle) app::audio::play(app::audio::Sound::back);
    else if (k & (key::cross | key::triangle)) app::audio::play(app::audio::Sound::select);
    if (engine_wait() && engine_ != Engine::starting && !snap_->too_old() && !kb_open_ && !dialog_) {  // pas de moteur : ✕ « Réessayer »
        if (k & key::cross) { retry_ = true; engine_ = Engine::starting; }
        return true;
    }
    if (kb_open_) { input_keyboard(k); return true; }
    if (dialog_) { input_dialog(k); return true; }
    if (watch_) { input_watch(k); return true; }  // C22 : rien d'autre ne réagit pendant « Regarder »
    if (inv_card_.is_object()) { if (k & (key::circle | key::cross)) inv_card_ = pbc::Json(); return true; }  // C29b
    const bool free_keys = !welcome_on();
    if ((k & key::touchpad) && free_keys) {  // pavé tactile : l'Accueil, d'où qu'on soit (rien n'est annulé en cours de route)
        close_overlays();
        go_tab(home);
        return true;
    }
    if ((k & key::r3) && free_keys) {  // Paramètres, d'où qu'on soit (○ ramène où on était)
        if (settings_) return true;  // E2 (C25) : comme Backup Center, R3 n'est jamais « fermer » ; ○ ramène
        open_settings(-1);
        return true;
    }
    if ((k & key::l3) && free_keys) {  // L3 : la barre du haut sur deux rangées (encore L3 : fermer)
        if (menus_open_) { menus_open_ = false; return true; }
        const bool in_settings = settings_;
        close_overlays();
        menus_open_ = true;
        menus_sel_ = in_settings ? tab_count : static_cast<int>(bar_tab());  // E7 : Paramètres est la dernière case
        menus_row_ = 0; menus_view_ = in_settings ? 0 : std::max(0, view_index());
        return true;
    }
    if (menus_open_) { input_menus(k); return true; }
    // 2/12 : l'écran de départ (après les touches de partout, comme Backup Center : R3, L3 et le pavé le laissent attendre)
    if (first_shown()) { input_first(k); return true; }
    if (hdr_icon_ && !welcome_on()) {  // E3 (C25) : sur ♥ ou la loupe (posés par L1 / R1), comme Backup Center
        const bool next = layout::mirrored() ? (k & key::l1) != 0 : (k & key::r1) != 0, prev = (k & (key::l1 | key::r1)) && !next;
        if (next) { if (hdr_icon_ == 1) hdr_icon_ = 2; else { hdr_icon_ = 0; open_settings(-1); } }
        else if (prev) { if (hdr_icon_ == 2) hdr_icon_ = 1; else hdr_icon_ = 0; }  // ♥ ← : retour sur le dernier onglet
        else if (k & key::cross) { const int h = hdr_icon_; hdr_icon_ = 0; if (h == 1) open_settings(sec_support); else hub_open(Hub::search, true); }
        else if (k & (key::circle | key::down)) hdr_icon_ = 0;
        return true;
    }
    if (settings_ && (k & (key::l1 | key::r1))) {  // L1 / R1 : Paramètres → Accueil, ou ← la loupe (le parcours de Backup Center)
        const bool next = layout::mirrored() ? (k & key::l1) != 0 : (k & key::r1) != 0;
        settings_ = false; news_open_ = false;
        if (next) { go_tab(home); model_.refresh_now(); }
        else hdr_icon_ = 2;
        return true;
    }
    if (settings_) { input_settings(k); return true; }
    if (hub_ != Hub::none && !((k & (key::l1 | key::r1)) && !gal_view_)) { input_hub(k); return true; }
    if (dep_) { input_deploy(k); return true; }
    if (sess_) { input_sessions(k); return true; }  // sessions de jeu (depuis Jeux ou le temps de jeu)
    if (k & (key::l1 | key::r1)) {  // L1 / R1 : l'onglet d'à côté, d'où qu'on soit, comme Backup Center (la barre défile)
        const bool next = layout::mirrored() ? (k & key::l1) != 0 : (k & key::r1) != 0;  // en miroir : L1 va vers la gauche, l'onglet suivant
        const int at = static_cast<int>(bar_tab());
        if (next && at == tab_count - 1) { close_overlays(); hdr_icon_ = 1; return true; }  // E3 : après Amis, ♥ puis la loupe puis ⚙
        if (!next && at == 0) { close_overlays(); open_settings(-1); return true; }        // et avant l'Accueil, Paramètres
        close_overlays();
        go_tab(static_cast<Tab>((static_cast<int>(bar_tab()) + (next ? 1 : tab_count - 1)) % tab_count));
        model_.refresh_now();
        return true;
    }
    // □ : la vue suivante de l'onglet où l'on est (C26, comme Backup Center), jamais une action. Le seul endroit, avec les
    // menus (input_hub) ; vérifié par tests/test_center_square.py.
    if (k & key::square) { view_next(); return true; }
    if (sheet_) input_sheet(k);
    else if (tab_ == home) input_home(k);
    else if (tab_ == consoles) input_consoles(k);
    else if (tab_ == updates) input_updates(k);
    else if (tab_ == games) input_games(k);
    else if (tab_ == shop) input_shop(k);
    else if (tab_ == friends) input_friends(k);
    else if (proc_payloads_) input_payloads(k);
    else input_processes(k);
    return true;
}

const Console* Ui::console_at(int i) const {
    if (i < 0 || i >= static_cast<int>(snap_->consoles.size())) return nullptr;
    return &snap_->consoles[static_cast<std::size_t>(i)];
}

void Ui::derive() const {
    const std::int64_t minute = static_cast<std::int64_t>(std::time(nullptr)) / 60;  // « injoignable depuis… », fin d'un accès d'ami
    const std::string& lang = app::i18n::setting();
    Derived& d = derived_;
    if (d.serial == seen_serial_ && d.filter == group_filter_ && d.view == game_view_ && d.store == game_store_ && d.minute == minute && d.lang == lang && d.sort == game_sort_ && d.console == game_console_ && d.search == game_search_) return;
    d.serial = seen_serial_; d.filter = group_filter_; d.view = game_view_; d.store = game_store_; d.minute = minute; d.lang = lang; d.sort = game_sort_; d.console = game_console_; d.search = game_search_;
    d.todos = todos_calc();
    d.views = group_views_calc();
    d.rows = card_rows_calc();
    d.games = game_rows_calc();
    d.to_back_up = -1;
    if (snap_->games_loaded) { d.to_back_up = 0; for (const auto& g : snap_->games) d.to_back_up += g.unsaved() ? 1 : 0; }  // une fois par changement, pas à chaque image
}
const std::vector<Ui::Todo>& Ui::todos_all() const { derive(); return derived_.todos; }
std::vector<Ui::Todo> Ui::todos() const {  // 29/11 : une carte masquée revient seule quand son titre ou sa ligne change
    std::vector<Todo> out;
    for (const auto& t : todos_all()) if (!home_is_hidden(todo_sig(t))) out.push_back(t);
    return out;
}
const std::vector<Ui::GroupView>& Ui::group_views() const { derive(); return derived_.views; }
const std::vector<Ui::CardRow>& Ui::card_rows() const { derive(); return derived_.rows; }
const std::vector<const Game*>& Ui::game_rows() const { derive(); return derived_.games; }

std::vector<Ui::Todo> Ui::todos_calc() const {
    std::vector<Todo> out;
    std::string my_bc, my_pc;
    for (const auto& c : snap_->consoles) if (c.here) { my_bc = c.bc_app; my_pc = c.pc_version; }
#ifdef CENTER_VERSION
    if (my_pc.empty()) my_pc = CENTER_VERSION;
#endif
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    for (int i = 0; i < static_cast<int>(snap_->consoles.size()); ++i) {
        const Console& c = snap_->consoles[static_cast<std::size_t>(i)];
        const std::string name = console_name(c);
        if (c.online && c.total && (c.free < c.total / 10 || c.free < 20000000000ull))
            out.push_back({0, i, trf("%s : disque presque plein", name.c_str()), trf("%s libres sur %s", size_text(c.free).c_str(), size_text(c.total).c_str())});
        if (!c.here && !c.online && c.last_seen > 0 && now - c.last_seen > 3 * 86400)
            out.push_back({1, i, trf("%s injoignable depuis %d jours", name.c_str(), static_cast<int>((now - c.last_seen) / 86400)), trf("vue %s", ago(c.last_seen).c_str()), false});
        if (!c.here && c.online && !c.bc_version.empty() && compare_versions(c.bc_version, snap_->version) < 0)
            out.push_back({2, i, trf("Moteur plus ancien sur %s", name.c_str()), c.bc_version + " → " + snap_->version});
        if (!c.here && c.online && c.suite_known && !c.bc_app.empty() && !my_bc.empty() && compare_versions(c.bc_app, my_bc) < 0)
            out.push_back({3, i, trf("Backup Center à mettre à jour sur %s", name.c_str()), c.bc_app + " → " + my_bc});
        if (!c.here && c.online && c.suite_known && !c.pc_version.empty() && compare_versions(c.pc_version, my_pc) < 0)
            out.push_back({4, i, trf("PS5 Center à mettre à jour sur %s", name.c_str()), c.pc_version + " → " + my_pc});
        if (c.here) {  // 1/12 : une version plus récente de PS5 Center trouvée par le moteur (comme la bulle de Backup Center)
            const pbc::Json& su = snap_->apps_suite[pbc::kPs5CenterTid];
            const std::string av = su["update"]["available"].as_string(), cur = su["version"].as_string();
            if (su["installed"].as_bool() && !av.empty() && compare_versions(av, cur) > 0)
                out.push_back({14, i, trf("PS5 Center : mise à jour %s disponible", av.c_str()), !su["update"]["install_error"].as_string().empty() ? trf("Installation impossible : %s", tr(su["update"]["install_error"].as_string().c_str()))  // 0.6.18
                               : snap_->update_auto_install ? tr("Installation automatique, jamais pendant une partie") : tr("Croix : l'installer (jamais pendant une partie)")});
        }
        if (c.online && c.rules_refused > 0)
            out.push_back({7, i, trf("%s : des règles n'ont pas pu agir", name.c_str()), trf("Quand… alors… · %d en 24 h", c.rules_refused)});
        if (c.online && c.full_at > 0 && now - c.full_at > 30 * 86400)  // ancienne seulement : une console neuve n'est pas harcelée
            out.push_back({9, i, trf("Sauvegarde complète ancienne sur %s", name.c_str()), trf("la dernière : %s", ago(c.full_at).c_str())});
    }
    if (snap_->games_loaded) {  // bloc 4 : des parties sans aucune copie (jeux déjà lus : rien de plus n'est demandé)
        int n = 0;
        for (const auto& g : snap_->games) n += g.unsaved() ? 1 : 0;
        if (n) out.push_back({8, -1, trf("%d jeu(x) à sauvegarder", n), tr("Jeux › À sauvegarder"), true});
    }
    {   // 1/12 (propriétaire, comme Backup Center) : des notifications pas encore vues : une carte qui ouvre le journal ; la plus
        // récente d'abord (items[0]) ; en alerte s'il y en a une grave.
        int graves = 0, unread = 0;
        std::string last;
        for (const auto& x : home_notices_["items"].items()) {
            if (x["read"].as_bool()) continue;
            ++unread;
            graves += x["grave"].as_bool() ? 1 : 0;
            if (last.empty()) last = x["title"].as_string();
        }
        if (unread) out.push_back({11, -1, trf("Notifications · %d non lue(s)", unread), graves ? trf("dont %d grave(s)", graves) + " · " + last : last, graves > 0});
    }
    if (!snap_->start_off) {  // E12 (C25) : « Commencer » tant qu'il reste une étape (comme Backup Center)
        const auto st = start_list();
        int left = 0;
        const char* next = nullptr;
        for (const auto& [t, done] : st) if (!done) { ++left; if (!next) next = t; }
        if (left) out.insert(out.begin(), Todo{13, -1, trf("Commencer · Encore %d étapes", left), trf("Prochaine : %s", tr(next)), false});
    }
    if (const pbc::Json& n = home_night_["active"]; n.is_object())  // C18 : la soirée en cours : le récap, puis Terminer
        out.insert(out.begin(), Todo{12, -1, trf("Soirée en cours : %s", n["name"].as_string().c_str()), tr("Le récap par PS5 et par joueur"), false});
    // C24 « Installer Backup Center » : plus une carte d'À faire (29/11) : la tuile de l'appli sœur, toujours sur l'Accueil, la
    // remplace (« Activer PS5 Backup Center ») ; l'étape reste dans Commencer.
    if (const int w = snap_->offers_waiting())  // un ami veut vous envoyer une copie : rien n'arrive sans « Accepter »
        out.push_back({6, -1, trf("%d propositions d'amis à accepter", w), tr("Rien n'arrive sans votre accord"), true});
    for (const auto& f : snap_->friends)  // l'accès d'un ami finit dans la semaine : le renouveler ou le laisser finir
        if (f.expires > now && f.expires - now < 7 * 86400)
            out.push_back({5, -1, trf("Accès de %s : fin dans %d jours", f.name.c_str(), static_cast<int>((f.expires - now + 86399) / 86400)), rights_text(f.rights), false});
    return out;
}

void Ui::open_todo(const Todo& t) {
    if (t.kind == 11) { hub_open(Hub::notices); return; }  // C23 : le journal
    if (t.kind == 12) { hub_open(Hub::night); return; }    // C18 : la soirée en cours
    if (t.kind == 13) { open_start(); return; }            // E12 : Commencer
    if (t.kind == 14) {  // 1/12 : PS5 Center, une version plus récente ici : l'installer (Annuler d'abord), comme Paramètres › Mises à jour
        const std::string av = snap_->apps_suite[pbc::kPs5CenterTid]["update"]["available"].as_string();
        open_dialog(trf("Mettre à jour %s ?", "PS5 Center"), trf("Version %s : fichiers vérifiés, l'ancienne version est gardée. Jamais pendant une partie.", av.c_str()),
                    {{tr("Annuler"), nullptr}, {tr("Mettre à jour"), [this] { pbc::Json b = pbc::Json::object(); b.set("tid", pbc::kPs5CenterTid); run("POST", "/api/v2/apps/install", b.dump(), trf("%s : recherche puis installation…", "PS5 Center")); model_.refresh_now(); }}});
        return;
    }
    if (t.kind == 10) {  // C24 : installer Backup Center ici, ou ne plus le proposer
        const Console* c = console_at(t.console);
        if (!c) return;
        const Console here = *c;
        open_dialog(tr("Installer Backup Center ?"), tr("Backup Center protège vos jeux et vos parties : sauvegardes, copies, restauration. Deux applis distinctes, le même moteur."),
                    {{tr("Plus tard"), nullptr},
                     {tr("Installer…"), [this, here] { install_app(here, pbc::kBackupCenterTid, "Backup Center"); }},
                     {tr("Ne plus proposer"), [this] { save_setting("suite_suggest_off", true); toast(tr("Ne sera plus proposé")); }}});
        return;
    }
    if (t.kind == 5) { tab_ = friends; journal_ = false; offer_view_ = 0; friend_sel_ = 0; model_.refresh_now(); return; }
    if (t.kind == 6) { tab_ = friends; journal_ = false; offer_view_ = 1; offer_sel_ = 0; model_.refresh_now(); return; }
    if (t.kind == 8) { tab_ = games; game_view_ = 5; game_console_.clear(); game_search_.clear(); game_sel_ = 0; return; }
    const Console* c = console_at(t.console);
    if (!c) return;
    if (t.kind == 0 && c->here) { tab_ = games; game_view_ = 3; game_sel_ = 0; model_.refresh_now(); return; }  // faire de la place ici
    if (t.kind == 2 || t.kind == 3) { tab_ = updates; model_.refresh_now(); return; }
    if (t.kind == 7) { sheet_ = true; sheet_id_ = c->id; sheet_here_ = c->here; sheet_sel_ = 0; ev_ = true; ev_sel_ = 0; ev_peer_ = c->here ? std::string() : c->id; ev_name_ = console_name(*c); rules_load(); return; }
    sheet_ = true; sheet_id_ = c->id; sheet_here_ = c->here; sheet_sel_ = 0;  // la fiche : diagnostic, installer, bibliothèque…
}

void Ui::input_consoles(std::uint32_t k) {
    const int n = static_cast<int>(snap_->consoles.size());
    if (!n) return;
    const auto& views = group_views();
    if ((k & key::l2) && views.size() > 1) { group_filter_ = (group_filter_ + 1) % static_cast<int>(views.size() + 1); focus_ = 0; return; }  // Tout, puis chaque groupe
    const auto& rows = card_rows();
    const auto order = console_order();
    const int m = static_cast<int>(order.size());
    if (!m) return;
    focus_ = std::clamp(focus_, 0, m - 1);
    int r = 0, col = 0, pos = 0;  // la rangée et la colonne de la carte choisie
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const int len = static_cast<int>(rows[static_cast<std::size_t>(i)].idx.size());
        if (focus_ < pos + len) { r = i; col = focus_ - pos; break; }
        pos += len;
    }
    auto start_of = [&](int row) { int p = 0; for (int i = 0; i < row; ++i) p += static_cast<int>(rows[static_cast<std::size_t>(i)].idx.size()); return p; };
    if (k & key::right) focus_ = std::min(m - 1, focus_ + 1);
    if (k & key::left) focus_ = std::max(0, focus_ - 1);
    if (k & key::down) {
        if (r + 1 < static_cast<int>(rows.size())) focus_ = start_of(r + 1) + std::min(col, static_cast<int>(rows[static_cast<std::size_t>(r + 1)].idx.size()) - 1);
    }
    if ((k & key::up) && r > 0) focus_ = start_of(r - 1) + std::min(col, static_cast<int>(rows[static_cast<std::size_t>(r - 1)].idx.size()) - 1);
    if (k & key::triangle) { open_message({}); return; }  // 0.3 : message vers une télé (« À table ! »…)
    if (k & key::options) {  // ≡ Actions (C26) : installer un jeu, message, actualiser
        open_dialog(tr("Maison"), "", {{tr("Installer un jeu…"), [this] { open_deploy(false); }}, {tr("Message à une télé…"), [this] { open_message({}); }},
                                         {tr("Actualiser"), [this] { model_.refresh_now(); toast(tr("Actualisation…")); }}, {tr("Fermer"), nullptr}}, true);
        return;
    }
    if (k & key::cross) {
        if (const Console* c = console_at(order[static_cast<std::size_t>(focus_)])) { sheet_ = true; sheet_id_ = c->id; sheet_here_ = c->here; sheet_sel_ = 0; }
    }
}

std::vector<Ui::Choice> Ui::sheet_actions(const Console& c) {
    std::vector<Choice> a;
    const std::string id = c.id, name = c.here ? std::string(tr("cette PS5")) : c.name;
    const bool here = c.here;
    if (!c.online) {  // éteinte : seulement ce que cette PS5 sait déjà d'elle (et où on la range)
        if (c.paired) a.push_back({tr("Réveiller"), [this, id] {  // 0.6.15 : en repos, par la lecture à distance (essai)
            pbc::Json b = pbc::Json::object();
            b.set("instance", id);
            run("POST", "/api/v2/wake", b.dump(), tr("Réveil demandé : PS5 Center dit quand elle répond"));
        }});
        a.push_back({tr("Historique"), [this, id] { hist_ = true; hist_sel_ = 0; model_.history_of(id); }});
        if (!c.key.empty()) a.push_back({tr("Groupe…"), [this, c] { choose_group(c); }});
        return a;
    }
    if (!here && c.fg_game && c.paired) a.push_back({tr("Regarder la partie…"), [this, c] { ask_watch(c); }});  // C22
    if (!c.fg_tid.empty() && !(here && c.fg_tid == pbc::kPs5CenterTid)) {  // pas « Fermer PS5 Center » depuis PS5 Center
        const std::string tid = c.fg_tid, title = c.fg_title;
        const bool game = c.fg_game;
        a.push_back({trf("Fermer %s…", title.c_str()), [this, id, here, tid, title, game, name] {
            open_dialog(trf("Fermer %s ?", title.c_str()),
                        game ? trf("Sur %s. Une partie non enregistrée est perdue.", name.c_str()) : trf("Sur %s.", name.c_str()),
                        {{tr("Fermer"), [this, id, here, tid] {
                              pbc::Json b = pbc::Json::object();
                              b.set("title_id", tid);
                              if (!here) b.set("instance", id);
                              run("POST", here ? "/api/v2/app/close" : "/api/v2/link/close-app", b.dump(), tr("Appli fermée"));
                          }, true},
                         {tr("Annuler"), nullptr}});
        }});
    }
    a.push_back({tr("Message…"), [this, id] { open_message({id}); }});  // 0.3 : vers la télé de cette PS5
    if (!here && c.link.level >= 0) a.push_back({tr("Liaison…"), [this, c, name] { link_sheet(c, name); }});  // C29c
    if (!here && compare_versions(c.bc_version, snap_->version) < 0) {
        a.push_back({trf("Mettre à jour Backup Center (%s)…", snap_->version.c_str()), [this, id, name] {
            open_dialog(trf("Mettre à jour Backup Center sur %s ?", name.c_str()),
                        tr("La version de cette PS5 est envoyée et vérifiée là-bas ; l'ancienne version est gardée. Si un jeu est ouvert, fermez-le d'abord."),
                        {{tr("Mettre à jour"), [this, id] { pbc::Json b = pbc::Json::object(); b.set("peer", id); run("POST", "/api/v2/update/push", b.dump(), tr("Mise à jour envoyée")); }},
                         {tr("Annuler"), nullptr}});
        }});
    }
    if (here)  // nos applis ici : « Mettre à jour (x.y.z) » seulement si le moteur a trouvé une version plus récente
        for (const auto& [tid, app] : {std::pair<const char*, const char*>{pbc::kBackupCenterTid, "Backup Center"}, {pbc::kPs5CenterTid, "PS5 Center"}}) {
            const pbc::Json& su = snap_->apps_suite[tid];
            const std::string avail = su["update"]["available"].as_string(), ver = su["version"].as_string();
            if (!su["installed"].as_bool() || avail.empty() || compare_versions(avail, ver) <= 0) continue;
            const std::string label = trf("Mettre à jour %s (%s)…", app, avail.c_str()), t = tid, n = app;
            a.push_back({label, [this, t, n, avail] {
                open_dialog(trf("Mettre à jour %s ?", n.c_str()), trf("Version %s : fichiers vérifiés, l'ancienne version est gardée. Jamais pendant une partie.", avail.c_str()),
                            {{tr("Mettre à jour"), [this, t, n] { pbc::Json b = pbc::Json::object(); b.set("tid", t); run("POST", "/api/v2/apps/install", b.dump(), trf("%s : recherche puis installation…", n.c_str())); model_.refresh_now(); }},
                             {tr("Annuler"), nullptr}});
            }});
        }
    if (c.suite_known && c.bc_app.empty()) a.push_back({tr("Installer Backup Center…"), [this, c] { install_app(c, pbc::kBackupCenterTid, "Backup Center"); }});
    if (c.suite_known && c.pc_version.empty() && !here) a.push_back({tr("Installer PS5 Center…"), [this, c] { install_app(c, pbc::kPs5CenterTid, "PS5 Center"); }});
    a.push_back({tr("Nom et couleur…"), [this, c] { style_console(c); }});
    if (!c.key.empty()) a.push_back({tr("Groupe…"), [this, c] { choose_group(c); }});
    if (here || (c.online && c.paired)) a.push_back({tr("Quand… alors…"), [this, c, here] { ev_ = true; ev_sel_ = 0; ev_peer_ = here ? std::string() : c.id; ev_name_ = console_name(c); rules_load(); }});
    if (here || (c.online && c.paired)) a.push_back({tr("Jouer à distance…"), [this, c, here] { rp_ = true; rp_user_ = 0; rp_peer_ = here ? std::string() : c.id; rp_name_ = console_name(c); remote_load(); }});
    a.push_back({tr("Temps de jeu"), [this, id, here] { play_ = true; play_sel_ = 0; model_.playtime_of(here ? std::string("here") : id); }});
    if (here || c.remote) a.push_back({tr("Diagnostic"), [this, id, here] { diag_ = true; model_.diagnose(here ? std::string("here") : id); }});
    if (!here) a.push_back({tr("Voir sa bibliothèque"), [this, id] { lib_ = true; lib_sel_ = 0; model_.library_of(id); }});
    if (!here) a.push_back({tr("Installer un paquet .pkg de cette PS5…"), [this, c] { pkg_to_peer(c); }});
    if (here || c.online) a.push_back({tr("Journal du moteur"), [this, id, here] { log_ = true; log_sel_ = 0; log_search_.clear(); model_.log_of(here ? std::string("here") : id); }});
    if (here || (c.online && c.paired)) a.push_back({tr("Stockage et dossiers…"), [this, c] { files_open(c); }});  // C40 : lecture seule
    if (here) a.push_back({tr("Déplacer un jeu vers un autre disque…"), [this] { move_game(); }});
    if (here) a.push_back({tr("Automatisations"), [this] { auto_ = true; auto_sel_ = 0; model_.autos_load(); }});
    a.push_back({tr("Historique"), [this, id, here] { hist_ = true; hist_sel_ = 0; model_.history_of(here ? std::string("here") : id); }});
    auto power = [this, id, here, name, c](const char* action) {
        const bool off = std::string(action) == "off";
        std::string note = c.fg_game ? trf("Un jeu est ouvert (%s) : il sera fermé sans enregistrer.", c.fg_title.c_str()) + " " : std::string();
        note += off ? std::string(tr("On ne peut pas la rallumer à distance : il faudra appuyer sur son bouton."))
                    : std::string(tr("Elle revient seule ; PS5 Center dit quand elle répond, puis quand le moteur est prêt."));
        open_dialog(off ? trf("Éteindre %s ?", name.c_str()) : trf("Redémarrer %s ?", name.c_str()), note,
                    {{off ? tr("Éteindre") : tr("Redémarrer"), [this, id, here, action, off] {
                          pbc::Json b = pbc::Json::object();
                          b.set("action", std::string(action));
                          if (!here) b.set("instance", id);
                          run("POST", here ? "/api/v2/power" : "/api/v2/link/power", b.dump(), off ? tr("Extinction demandée") : tr("Redémarrage demandé"));
                      }, true},
                     {tr("Annuler"), nullptr}});
    };
    if (!here && c.online && c.paired) a.push_back({tr("Mettre les jeux de cette PS5 qui lui manquent…"), [this, c] { like_this(c); }});
    // 2/12, règle 3 : redémarrer et éteindre (la console, puis son groupe) forment le dernier groupe, après un filet.
    a.push_back({tr("Redémarrer…"), [power] { power("reboot"); }, false, 1});
    a.push_back({tr("Éteindre…"), [power] { power("off"); }, false, 1});
    for (const auto& g : group_views()) {  // son groupe, s'il en a un et qu'il y a au moins deux PS5
        if (g.id.empty() || g.id == "~" || g.idx.size() < 2) continue;
        bool in = false;
        for (const int i : g.idx) in = in || snap_->consoles[static_cast<std::size_t>(i)].id == c.id;
        if (!in) continue;
        a.push_back({trf("Redémarrer le groupe « %s »…", g.name.c_str()), [this, g] { group_power(g, "reboot"); }, false, 1});
        a.push_back({trf("Éteindre le groupe « %s »…", g.name.c_str()), [this, g] { group_power(g, "off"); }, false, 1});
    }
    return a;
}

void Ui::like_this(const Console& target) {
    if (!snap_->games_loaded) { model_.refresh_now(); toast(tr("Lecture des jeux de vos consoles…")); return; }
    int here_i = -1, there_i = -1;
    for (std::size_t i = 0; i < snap_->consoles.size(); ++i) { if (snap_->consoles[i].here) here_i = static_cast<int>(i); if (snap_->consoles[i].id == target.id) there_i = static_cast<int>(i); }
    std::vector<Like> todo;
    for (const auto& g : snap_->games) {
        std::string key;
        bool there = false;
        for (const auto& w : g.where) { if (w.console == here_i) key = w.key; if (w.console == there_i) there = true; }
        if (!key.empty() && !there && !pbc::is_ours(g.tid)) todo.push_back({key, g.title, 0, false, std::string()});
    }
    if (todo.empty()) { toast(trf("%s a déjà tous les jeux de cette PS5.", console_name(target).c_str())); return; }
    if (todo.size() > 20) todo.resize(20);  // 20 au plus par envoi : le reste au tour suivant
    toast(trf("Vérification de %d jeux…", static_cast<int>(todo.size())));
    like_step(target.id, console_name(target), std::move(todo), 0);
}

// Un jeu à la fois : l'aperçu du moteur (système, place, partie en cours, format), puis la fenêtre de confirmation.
void Ui::like_step(std::string instance, std::string name, std::vector<Like> todo, std::size_t at) {
    if (at < todo.size()) {
        pbc::Json b = pbc::Json::object(), src = pbc::Json::object(), ts = pbc::Json::array(), t = pbc::Json::object();
        src.set("kind", "item"); src.set("key", todo[at].key);
        t.set("instance", instance); t.set("place", "");
        ts.push(t);
        b.set("source", src); b.set("targets", ts);
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("POST", "/api/v2/deploy/plan", b.dump(), [this, step, mu, instance, name, todo, at](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, instance, name, todo, at, e, j] {
                std::vector<Like> next = todo;
                const pbc::Json& t = j["targets"][std::size_t{0}];
                next[at].bytes = static_cast<std::uint64_t>(j["bytes"].as_number());
                next[at].ok = e.empty() && t["ok"].as_bool();
                next[at].why = !e.empty() ? e : t["ok"].as_bool() ? std::string() : t["why"].as_string();
                like_step(instance, name, std::move(next), at + 1);
            };
        });
        return;
    }
    std::uint64_t total = 0;
    int ok = 0;
    std::string refused;
    for (const auto& x : todo) {
        if (x.ok) { ++ok; total += x.bytes; }
        else refused += (refused.empty() ? "" : ", ") + x.title + (x.why.empty() ? std::string() : " (" + x.why + ")");
    }
    std::string note = ok ? trf("%d jeux, %s en tout, copiés puis installés sur %s ; vérifiés chacun par le moteur (système, place, partie en cours).", ok, size_text(total).c_str(), name.c_str()) : std::string();
    if (!refused.empty()) note += (note.empty() ? "" : " ") + trf("Laissés de côté : %s.", refused.c_str());
    if (!ok) { open_dialog(trf("Rien à mettre sur %s", name.c_str()), note, {{tr("Fermer"), nullptr}}); return; }
    open_dialog(trf("Mettre %d jeux sur %s ?", ok, name.c_str()), note,
                {{tr("Envoyer"), [this, instance, todo] {
                      for (const auto& x : todo) {
                          if (!x.ok) continue;
                          pbc::Json b = pbc::Json::object(), src = pbc::Json::object(), ts = pbc::Json::array(), t = pbc::Json::object();
                          src.set("kind", "item"); src.set("key", x.key);
                          t.set("instance", instance); t.set("place", "");
                          ts.push(t);
                          b.set("source", src); b.set("targets", ts); b.set("wait_offline", false); b.set("replace", false);
                          run("POST", "/api/v2/deploy", b.dump(), tr("Envoi lancé : suivez-le dans Tâches"));
                      }
                  }}, {tr("Annuler"), nullptr}});
}

void Ui::group_power(const GroupView& g, const std::string& action) {
    const bool off = action == "off";
    std::vector<std::pair<std::string, std::string>> todo;  // instance (vide : cette PS5), nom
    std::string names, games, here_name;
    int skipped = 0;
    bool here = false;
    for (const int i : g.idx) {
        const Console& c = snap_->consoles[static_cast<std::size_t>(i)];
        if (!c.online) { ++skipped; continue; }
        if (c.fg_game) { games += (games.empty() ? "" : ", ") + console_name(c) + " (" + c.fg_title + ")"; continue; }  // jamais pendant une partie : pas touchée
        if (c.here) { here = true; here_name = console_name(c); }
        else todo.push_back({c.id, console_name(c)});
        names += (names.empty() ? "" : ", ") + console_name(c);
    }
    if (here) todo.push_back({std::string(), here_name});  // cette PS5 en dernier : les autres reçoivent la demande avant
    if (todo.empty()) { toast(games.empty() ? std::string(tr("Aucune PS5 allumée dans ce groupe.")) : trf("Jeu ouvert : pas touchée (%s)", games.c_str())); return; }
    std::string note = trf("PS5 allumées : %s.", names.c_str());
    if (skipped) note += " " + trf("Éteintes, laissées de côté : %d.", skipped);
    if (!games.empty()) note += " " + trf("Jeu ouvert : pas touchée (%s)", games.c_str()) + ".";
    note += " " + std::string(off ? tr("On ne peut pas les rallumer à distance : il faudra appuyer sur leur bouton.") : tr("Une PS5 qui copie ou envoie quelque chose refuse : elle est nommée à la fin."));
    open_dialog(off ? trf("Éteindre le groupe « %s » ?", g.name.c_str()) : trf("Redémarrer le groupe « %s » ?", g.name.c_str()), note,
                {{off ? tr("Éteindre") : tr("Redémarrer"), [this, todo, action, games] { group_power_step(todo, action, 0, {}, games); }, true}, {tr("Annuler"), nullptr}});
}

void Ui::group_power_step(std::vector<std::pair<std::string, std::string>> todo, std::string action, int ok, std::vector<std::string> refused, std::string games) {
    if (todo.empty()) {
        std::string t = trf("Demandé à %d PS5", ok);
        std::string list;
        for (const auto& r : refused) list += (list.empty() ? "" : ", ") + r;
        if (!list.empty()) t += " · " + trf("refusé : %s", list.c_str());
        if (!games.empty()) t += " · " + trf("Jeu ouvert : pas touchée (%s)", games.c_str());
        toast(t);
        return;
    }
    const auto [id, name] = todo.front();
    todo.erase(todo.begin());
    pbc::Json b = pbc::Json::object();
    b.set("action", action);
    if (!id.empty()) b.set("instance", id);
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", id.empty() ? "/api/v2/power" : "/api/v2/link/power", b.dump(), [this, step, mu, todo, action, ok, refused, games, name = name](const std::string& e, const pbc::Json&) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, todo, action, ok, refused, games, name, e] {
            std::vector<std::string> r = refused;
            if (!e.empty()) r.push_back(name + " (" + e + ")");
            group_power_step(todo, action, e.empty() ? ok + 1 : ok, r, games);
        };
    });
}

// Installer l'une de nos applis (téléchargée là-bas depuis sa propre source, vérifiée, puis installée) : POST /api/v2/apps/install
// {tid, instance?} → une tâche du moteur, visible des deux applis. Moteur sans cette route : « moteur trop ancien ».
void Ui::install_app(const Console& c, const char* tid, const char* name) {
    const std::string who = c.here ? std::string(tr("cette PS5")) : c.name, t = tid, id = c.id;
    const bool here = c.here;
    open_dialog(trf("Installer %s sur %s ?", name, who.c_str()),
                tr("L'appli est téléchargée, vérifiée, puis installée. Rien n'est supprimé."),
                {{tr("Installer"), [this, t, id, here, name] {
                      pbc::Json b = pbc::Json::object();
                      b.set("tid", t);
                      if (!here) b.set("instance", id);
                      run("POST", "/api/v2/apps/install", b.dump(), trf("Installation de %s lancée", name));
                  }},
                 {tr("Annuler"), nullptr}});
}

void Ui::input_sheet(std::uint32_t k) {
    if (hist_) {  // historique : lecture seule
        if (k & key::circle) { hist_ = false; return; }
        if (k & key::triangle) { model_.history_of(snap_->hist_of); return; }
        const int n = static_cast<int>(snap_->hist.size());
        if (k & key::down) hist_sel_ = std::min(std::max(0, n - 1), hist_sel_ + 1);
        if (k & key::up) hist_sel_ = std::max(0, hist_sel_ - 1);
        return;
    }
    if (auto_) {
        if (k & key::circle) { auto_ = false; return; }
        if (k & key::triangle) { model_.autos_load(); return; }
        const int n = static_cast<int>(snap_->autos.size());
        if (k & key::down) auto_sel_ = std::min(std::max(0, n - 1), auto_sel_ + 1);
        if (k & key::up) auto_sel_ = std::max(0, auto_sel_ - 1);
        if ((k & key::cross) && auto_sel_ < n) edit_auto(snap_->autos[static_cast<std::size_t>(auto_sel_)]);
        return;
    }
    if (rp_) { input_remote(k); return; }
    if (ev_) { input_rules(k); return; }
    if (play_) {  // temps de jeu : lecture seule ; △ toutes les sessions de cette PS5, ✕ celles d'un jeu
        if (k & key::circle) { play_ = false; return; }
        const int n = static_cast<int>(snap_->played.size());
        std::string who = tr("Cette PS5");
        for (const auto& c : snap_->consoles) if (!sheet_here_ && c.id == sheet_id_) who = c.name; else if (sheet_here_ && c.here) who = console_name(c);
        const std::string pid = sheet_here_ ? std::string("here") : sheet_id_;
        if (k & key::triangle) { open_sessions(pid, "", trf("Consoles › Sessions de jeu · %s", who.c_str()), ""); return; }
        if ((k & key::cross) && play_sel_ < n) { const auto& p = snap_->played[static_cast<std::size_t>(play_sel_)]; open_sessions(pid, p.tid, trf("Sessions de jeu · %s", p.title.c_str()), who); return; }
        if (k & key::down) play_sel_ = std::min(std::max(0, n - 1), play_sel_ + 1);
        if (k & key::up) play_sel_ = std::max(0, play_sel_ - 1);
        return;
    }
    if (files_) { input_files(k); return; }  // C40
    if (log_) {  // journal du moteur : lecture seule ; △ relire, R2 chercher (comme Jeux et Boutique)
        if (k & key::circle) { log_ = false; return; }
        if ((k & key::r2) && snap_->log_loaded && !snap_->log_state) { open_keyboard(tr("Rechercher dans le journal"), log_search_, [this](const std::string& x) { log_search_ = x; log_sel_ = 0; }); return; }
        if (k & key::triangle) { log_sel_ = 0; model_.log_of(sheet_here_ ? std::string("here") : sheet_id_); return; }
        const int n = static_cast<int>(log_rows().size());
        if (k & key::down) log_sel_ = std::min(std::max(0, n - 1), log_sel_ + 1);
        if (k & key::up) log_sel_ = std::max(0, log_sel_ - 1);
        if (k & key::right) log_sel_ = std::min(std::max(0, n - 1), log_sel_ + 10);  // une page
        if (k & key::left) log_sel_ = std::max(0, log_sel_ - 10);
        return;
    }
    if (diag_) {  // diagnostic : lecture seule, △ refait le test
        if (k & key::circle) { diag_ = false; return; }
        if (k & key::triangle) model_.diagnose(sheet_here_ ? std::string("here") : sheet_id_);
        return;
    }
    if (lib_) {  // bibliothèque d'une PS5 jumelée : ✕ ouvre la fiche d'un élément
        if (k & key::circle) { lib_ = false; return; }
        const int n = static_cast<int>(snap_->lib.size());
        if (k & key::triangle) { model_.library_of(sheet_id_); return; }
        if ((k & key::cross) && snap_->lib_of == sheet_id_ && lib_sel_ < n) { open_lib_item(snap_->lib[static_cast<std::size_t>(lib_sel_)]); return; }
        if (k & key::down) lib_sel_ = std::min(std::max(0, n - 1), lib_sel_ + 1);
        if (k & key::up) lib_sel_ = std::max(0, lib_sel_ - 1);
        return;
    }
    if (k & key::circle) { sheet_ = false; return; }
    const Console* c = nullptr;
    for (const auto& x : snap_->consoles) if (x.id == sheet_id_ && x.here == sheet_here_) c = &x;
    if (!c) { sheet_ = false; return; }
    auto acts = sheet_actions(*c);
    const int n = static_cast<int>(acts.size());
    if (!n) return;
    sheet_sel_ = std::clamp(sheet_sel_, 0, n - 1);
    if (k & key::down) sheet_sel_ = std::min(n - 1, sheet_sel_ + 1);
    if (k & key::up) sheet_sel_ = std::max(0, sheet_sel_ - 1);
    if (k & key::cross) acts[static_cast<std::size_t>(sheet_sel_)].fn();
}

std::vector<int> Ui::update_rows() const {
    std::vector<int> r;
    for (int i = 0; i < static_cast<int>(snap_->consoles.size()); ++i) if (!snap_->consoles[static_cast<std::size_t>(i)].here) r.push_back(i);
    return r;
}

void Ui::input_updates(std::uint32_t k) {
    const auto rows = update_rows();
    const int n = static_cast<int>(rows.size());
    if (k & key::circle) return;  // C26 : ○ remonte d'un niveau, jamais « retour à Maison »
    if (!n) return;
    if (k & key::down) up_sel_ = std::min(n - 1, up_sel_ + 1);
    if (k & key::up) up_sel_ = std::max(0, up_sel_ - 1);
    up_sel_ = std::clamp(up_sel_, 0, n - 1);
    if (k & key::cross) {
        const Console& c = snap_->consoles[static_cast<std::size_t>(rows[static_cast<std::size_t>(up_sel_)])];
        if (!c.online) { toast(trf("%s ne répond pas : la mise à jour lui sera proposée à son retour.", c.name.c_str())); return; }
        if (compare_versions(c.bc_version, snap_->version) >= 0) { toast(trf("%s est déjà à jour.", c.name.c_str())); return; }
        if (!snap_->push["state"].as_string().empty() && !snap_->push["finished"].as_int()) { toast(tr("Une mise à jour est déjà en cours.")); return; }
        for (auto& a : sheet_actions(c)) if (a.label.rfind(tr("Mettre à jour"), 0) == 0) { a.fn(); return; }
    }
}

std::vector<const Game*> Ui::game_rows_calc() const {
    std::vector<const Game*> r;
    const int only = game_console_index();
    for (const auto& g : game_view_ == 6 ? snap_->apps : snap_->games) {  // « Applications » : les applis seulement
        const std::size_t n = g.where.size();
        if (game_view_ == 1 && n != 1) continue;
        if (game_view_ == 2 && n < 2) continue;
        if (game_view_ == 4 && g.played > 0) continue;  // aucun temps relevé sur les PS5 allumées
        if (game_view_ == 5 && !g.unsaved()) continue;  // une partie sur une PS5, aucune copie de moins de 30 jours (bloc 4)
        if (game_view_ == 3) {  // faire de la place ICI : les jeux de cette PS5 qui existent aussi ailleurs (propose seulement)
            bool here = false;
            for (const auto& w : g.where) if (w.console >= 0 && w.console < static_cast<int>(snap_->consoles.size()) && snap_->consoles[static_cast<std::size_t>(w.console)].here) here = true;
            if (!here || n < 2) continue;
        }
        if (only >= 0 || game_store_) {  // une seule PS5, et/ou un seul endroit (interne, USB…)
            bool in = false;
            for (const auto& w : g.where) in = in || ((only < 0 || w.console == only) && (!game_store_ || w.store == store_codes[game_store_]));
            if (!in) continue;
        }
        if (!game_search_.empty() && folded(g.title).find(folded(game_search_)) == std::string::npos && folded(g.tid).find(folded(game_search_)) == std::string::npos) continue;
        r.push_back(&g);
    }
    if (game_view_ == 4) std::stable_sort(r.begin(), r.end(), [](const Game* a, const Game* b) { return a->bytes() > b->bytes(); });  // les plus gros d'abord
    else if (game_view_ == 5) std::stable_sort(r.begin(), r.end(), [](const Game* a, const Game* b) { return a->played > b->played; });  // les plus joués d'abord
    else if (game_view_ != 3 && game_sort_) {  // titre (ordre de départ), taille, temps de jeu, dernière copie
        std::stable_sort(r.begin(), r.end(), [this](const Game* a, const Game* b) {
            return game_sort_ == 1 ? a->bytes() > b->bytes() : game_sort_ == 2 ? a->played > b->played : a->saved > b->saved;
        });
    }
    if (game_view_ == 3) {  // les plus gros d'abord : ce qu'on libérerait ici
        auto here_bytes = [this](const Game* g) { std::uint64_t b = 0; for (const auto& w : g->where) if (snap_->consoles[static_cast<std::size_t>(w.console)].here) b = w.bytes; return b; };
        std::sort(r.begin(), r.end(), [&](const Game* a, const Game* b) { return here_bytes(a) > here_bytes(b); });
    }
    return r;
}

// OPTIONS : ce que Jeux montre. Chaque choix s'applique et rouvre la fenêtre, ○ la ferme.
void Ui::game_display() {
    const int at = game_console_index();
    const std::string who = at < 0 ? std::string(tr("Toutes les PS5")) : console_name(snap_->consoles[static_cast<std::size_t>(at)]);
    std::vector<Choice> ch;
    if (game_view_ != 5) ch.push_back({trf("Filtre : %s", tr(game_views[game_view_])), [this] {  // C34 : Tout → une seule PS5 → … → Applications
        static const int order[] = {0, 1, 2, 3, 4, 6};
        int k = 0;
        for (int i = 0; i < 6; ++i) if (order[i] == game_view_) k = i;
        game_view_ = order[(k + 1) % 6]; game_sel_ = 0; game_display();
    }});
    if (game_view_ != 3) ch.push_back({trf("Tri : %s", tr(game_sorts[game_sort_])), [this] { game_sort_ = (game_sort_ + 1) % 4; game_sel_ = 0; game_display(); }});
    ch.push_back({trf("%s : %s", tr("PS5 affichée"), who.c_str()), [this] {
        const int all = static_cast<int>(snap_->consoles.size());
        int i = game_console_index();
        for (int step = 0; step <= all; ++step) {  // -1 : toutes
            i = i + 1 >= all ? -1 : i + 1;
            if (i < 0 || snap_->consoles[static_cast<std::size_t>(i)].online) break;
        }
        game_console_ = i < 0 ? std::string() : snap_->consoles[static_cast<std::size_t>(i)].key;
        game_sel_ = 0;
        game_display();
    }});
    ch.push_back({trf("%s : %s", tr("Où"), tr(store_names[game_store_])), [this] { game_store_ = (game_store_ + 1) % 5; game_sel_ = 0; game_display(); }});
    if (game_view_ != 3 && snap_->covers) ch.push_back({game_list_ ? tr("Voir en grille de jaquettes") : tr("Voir en liste"), [this] { game_list_ = !game_list_; save_setting("center_games_list", game_list_); }});
    if (game_view_ == 5) {  // À sauvegarder : toutes les parties de cette PS5 montrées, d'un coup
        int n = 0;
        for (const Game* g : game_rows()) for (const auto& w : g->where)
            if (w.save && !w.item.empty() && w.console >= 0 && w.console < static_cast<int>(snap_->consoles.size()) && snap_->consoles[static_cast<std::size_t>(w.console)].here) ++n;
        if (n) ch.push_back({trf("Sauvegarder les parties de cette PS5 (%d)…", n), [this] { save_many(); }});
    }
    ch.push_back({tr("Fermer"), nullptr});
    open_dialog(tr("Affichage"), "", std::move(ch), true);
}

int Ui::game_console_index() const {
    if (!game_console_.empty())
        for (std::size_t i = 0; i < snap_->consoles.size(); ++i) if (snap_->consoles[i].key == game_console_) return static_cast<int>(i);
    return -1;
}

void Ui::input_games(std::uint32_t k) {
    if (k & key::circle) return;  // C26 : ○ remonte d'un niveau, jamais « retour à Maison »
    if (k & key::triangle) { model_.refresh_now(); toast(tr("Actualisation…")); return; }
    if (k & key::options) { game_display(); return; }  // OPTIONS : l'affichage (tri, PS5, grille ou liste) ; « Installer sur… » reste dans ✕
    if (k & key::r2) { open_keyboard(tr("Rechercher un jeu"), game_search_, [this](const std::string& x) { game_search_ = x; game_sel_ = 0; }); return; }
    const int n = static_cast<int>(game_rows().size());
    if (!n) return;
    if (games_list()) {
        if (k & key::down) game_sel_ = std::min(n - 1, game_sel_ + 1);
        if (k & key::up) game_sel_ = std::max(0, game_sel_ - 1);
    } else {
        if (k & key::right) game_sel_ = std::min(n - 1, game_sel_ + 1);
        if (k & key::left) game_sel_ = std::max(0, game_sel_ - 1);
        if ((k & key::down) && game_sel_ / grid_cols < (n - 1) / grid_cols) game_sel_ = std::min(n - 1, game_sel_ + grid_cols);
        if ((k & key::up) && game_sel_ >= grid_cols) game_sel_ -= grid_cols;
    }
    if (k & key::cross) { const auto& rows = game_rows(); game_actions(*rows[static_cast<std::size_t>(std::clamp(game_sel_, 0, n - 1))]); }
}

// Mettre un jeu de cette PS5 aussi sur une PS5 jumelée (même chemin que Backup Center : /link/send-check puis
// /link/send-game). Place libre vérifiée avant ; refusé si un jeu est ouvert là-bas ; système trop ancien : confirmation.
// Jeux › ✕ : « Mettre aussi sur… » (une PS5 jumelée) ou « Envoyer sa partie à un ami… » (proposition, il accepte à sa télé).
// Jeux › ✕ › « Sauvegarder sa partie… » (bloc 4) : exactement ce que fait Backup Center (même tâche du moteur).
// - Destination : celle de Backup Center (Paramètres › Où ranger, `default_place` ; « auto » = premier USB, sinon
//   l'interne, comme `Engine::resolve_place`). Ici, elle est lue et montrée avant ; introuvable : on renvoie vers « Où
//   ranger », rien n'est lancé. Sur une autre de nos PS5 : son moteur choisit avec ses propres réglages ; s'il n'en a
//   aucun, même renvoi.
// - Jeu ouvert : Backup Center copie quand même (le moteur ne refuse pas une copie de partie) ; la confirmation le dit.
void Ui::save_now(bool on_here, const std::string& inst, const std::string& item, const std::string& who, const std::string& title, bool open) {
    const std::string open_note = open ? trf("« %s » est ouvert : comme dans Backup Center, la copie se fait quand même. Elle prend la partie telle que le jeu l'a enregistrée ; ce qu'il n'a pas encore enregistré n'y sera pas.", title.c_str()) + "\n" : std::string();
    const std::string done = on_here ? trf("Sauvegarde de %s lancée", title.c_str()) : trf("%s : sauvegarde de %s lancée là-bas", who.c_str(), title.c_str());
    auto launch = [this, who, done](const std::string& path, const std::string& body) {
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.command("POST", path, body, [this, step, mu, who, done](const std::string& err) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, err, who, done] {
                if (err.empty()) { toast(done); return; }
                if (err.find("destination introuvable") != std::string::npos) { no_place(who); return; }
                toast(err);
            };
        });
        model_.refresh_now();
    };
    if (!on_here) {
        pbc::Json b = pbc::Json::object();
        b.set("instance", inst); b.set("action", "backup_saves"); b.set("item", item);
        const std::string body = b.dump();
        open_dialog(trf("Sauvegarder la partie de « %s » ?", title.c_str()),
                    open_note + trf("Vers l'endroit choisi dans Backup Center sur %s (Où ranger). Les actions sont faites par %s ; elles apparaissent dans Tâches.", who.c_str(), who.c_str()),
                    {{tr("Sauvegarder"), [launch, body] { launch("/api/v2/link/peer-action", body); }}, {tr("Annuler"), nullptr}});
        return;
    }
    // Ici : l'endroit de Backup Center, lu et montré avant.
    backup_place_then(who, [this, item, title, open_note, launch](const std::string& id, const std::string& label) {
        pbc::Json parts = pbc::Json::array();
        parts.push("save");
        pbc::Json b = pbc::Json::object();
        b.set("type", "backup"); b.set("item", item); b.set("parts", parts); b.set("place", id);
        const std::string body = b.dump();
        open_dialog(trf("Sauvegarder la partie de « %s » ?", title.c_str()),
                    open_note + trf("Vers %s, l'endroit choisi dans Backup Center (Où ranger), comme une sauvegarde faite là-bas. Suivi dans Tâches.", label.c_str()),
                    {{tr("Sauvegarder"), [launch, body] { launch("/api/v2/tasks", body); }}, {tr("Annuler"), nullptr}});
    });
}

// L'endroit de Backup Center sur cette PS5 (Paramètres › Où ranger, `default_place` ; « auto » = premier USB, sinon
// l'interne, comme `Engine::resolve_place`), lu à la demande (une fois, pas en boucle). Aucun : renvoi vers « Où ranger ».
void Ui::backup_place_then(const std::string& who, std::function<void(const std::string&, const std::string&)> then) {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/settings", "", [this, step, mu, who, then](const std::string& e1, const pbc::Json& st) {
        std::lock_guard<std::mutex> l1(*mu);
        *step = [this, step, mu, who, then, e1, st] {  // la 2ᵉ lecture part du fil de l'écran
            if (!e1.empty()) { toast(e1); return; }
            model_.request("GET", "/api/v2/places", "", [this, step, mu, who, then, st](const std::string& e2, const pbc::Json& pl) {
                std::lock_guard<std::mutex> l(*mu);
                *step = [this, who, then, e2, st, pl] {
                    if (!e2.empty()) { toast(e2); return; }
                    const std::string want = st["default_place"].as_string().empty() ? std::string("auto") : st["default_place"].as_string();
                    std::string id, label;
                    for (const auto& p : pl.items()) {
                        const std::string t = p["type"].as_string();
                        if (want == "auto" ? t == "usb" : p["id"].as_string() == want) { id = p["id"].as_string(); label = p["label"].as_string(); break; }
                    }
                    if (id.empty() && want == "auto")
                        for (const auto& p : pl.items()) if (p["type"].as_string() == "internal") { id = p["id"].as_string(); label = p["label"].as_string(); break; }
                    if (id.empty()) { no_place(who); return; }
                    then(id, label);
                };
            });
        };
    });
}

// Jeux › À sauvegarder › OPTIONS › « Sauvegarder les N parties de cette PS5… » : la même tâche que Backup Center pour
// chaque jeu montré qui a sa partie ICI, une après l'autre, vers l'endroit de Backup Center (montré avant).
void Ui::save_many() {
    std::vector<std::pair<std::string, std::string>> todo;  // clé de l'élément, titre
    std::string here_name = tr("Cette PS5"), open;
    for (const Game* g : game_rows())
        for (const auto& w : g->where) {
            if (w.console < 0 || w.console >= static_cast<int>(snap_->consoles.size())) continue;
            const Console& c = snap_->consoles[static_cast<std::size_t>(w.console)];
            if (!c.here) continue;
            here_name = console_name(c);
            if (!w.save || w.item.empty()) continue;
            todo.emplace_back(w.item, g->title);
            if (c.fg_game && !g->tid.empty() && c.fg_tid == g->tid) open = g->title;
        }
    if (todo.empty()) { toast(tr("Aucune partie de cette PS5 dans cette vue.")); return; }
    backup_place_then(here_name, [this, todo, open, here_name](const std::string& id, const std::string& label) {
        std::string names;
        for (std::size_t i = 0; i < todo.size() && i < 6; ++i) names += (i ? ", " : "") + todo[i].second;
        if (todo.size() > 6) names += ", …";
        const std::string note = (open.empty() ? std::string() : trf("« %s » est ouvert : comme dans Backup Center, la copie se fait quand même. Elle prend la partie telle que le jeu l'a enregistrée ; ce qu'il n'a pas encore enregistré n'y sera pas.", open.c_str()) + "\n")
                               + trf("Vers %s, l'endroit choisi dans Backup Center (Où ranger). Une sauvegarde par jeu, l'une après l'autre, suivies dans Tâches : %s.", label.c_str(), names.c_str());
        open_dialog(trf("Sauvegarder ces parties (%d) ?", static_cast<int>(todo.size())), note,
                    {{tr("Sauvegarder"), [this, todo, id, here_name] {
                        // Une après l'autre : chaque réponse lance la suivante (l'étape d'écran ne garde qu'une réponse à la fois).
                        auto next = std::make_shared<std::function<void(std::size_t, int)>>();
                        std::weak_ptr<std::function<void(std::size_t, int)>> wk = next;  // pas de cycle : chaque réponse tient la suite
                        *next = [this, todo, id, here_name, wk](std::size_t i, int failed) {
                            const auto self = wk.lock();
                            if (!self) return;
                            if (i >= todo.size()) {
                                toast(failed ? trf("Sauvegardes lancées : %d, refusées : %d", static_cast<int>(todo.size()) - failed, failed) : trf("Sauvegardes lancées : %d", static_cast<int>(todo.size())));
                                model_.refresh_now();
                                return;
                            }
                            pbc::Json parts = pbc::Json::array();
                            parts.push("save");
                            pbc::Json b = pbc::Json::object();
                            b.set("type", "backup"); b.set("item", todo[i].first); b.set("parts", parts); b.set("place", id);
                            auto step = pending_step_;
                            auto mu = pending_mu_;
                            model_.command("POST", "/api/v2/tasks", b.dump(), [step, mu, self, i, failed, here_name, this](const std::string& err) {
                                std::lock_guard<std::mutex> l(*mu);
                                *step = [this, self, i, failed, err, here_name] {
                                    if (err.find("destination introuvable") != std::string::npos) { no_place(here_name); return; }  // l'endroit a disparu : on s'arrête
                                    (*self)(i + 1, failed + (err.empty() ? 0 : 1));
                                };
                            });
                        };
                        (*next)(0, 0);
                    }}, {tr("Annuler"), nullptr}});
    });
}

// Aucun endroit de sauvegarde : jamais deviner, renvoyer vers le réglage de Backup Center.
void Ui::no_place(const std::string& who) {
    open_dialog(tr("Aucun endroit de sauvegarde"), trf("Choisissez-en un dans Backup Center sur %s : Paramètres › Où ranger. Rien n'a été lancé.", who.c_str()), {{tr("Fermer"), nullptr}}, true);
}

void Ui::game_actions(const Game& g) {
    if (g.app) {  // lot 81 : une appli, en lecture seule : où elle est, sur chaque PS5
        std::string note;
        for (const auto& w : g.where) {
            const char* where = store_name(w.store);
            note += (note.empty() ? "" : "\n") + console_name(snap_->consoles[static_cast<std::size_t>(w.console)]) + (*where ? " · " + std::string(tr(where)) : std::string()) + (w.bytes ? " · " + size_text(w.bytes) : std::string());
        }
        open_dialog(g.title, note, {{tr("Fermer"), nullptr}});
        return;
    }
    std::string key;
    std::uint64_t save = 0;
    bool here = false;
    for (const auto& w : g.where) if (snap_->consoles[static_cast<std::size_t>(w.console)].here) { key = w.key; save = w.save; here = true; }
    std::vector<const Snapshot::Host*> friends;
    for (const auto& h : snap_->hosts) if (h.can_send) friends.push_back(&h);
    const bool can_save = !key.empty() && save && !friends.empty();
    const bool can_free = game_view_ == 3 && here && g.where.size() >= 2 && !pbc::is_ours(g.tid);  // ailleurs aussi : on peut le retirer d'ici
    const Game game = g;
    std::vector<Choice> ch;
    ch.push_back({tr("Installer sur…"), [this, game] { install_game(game); }});
    {   // Sauvegarder sa partie : sur cette PS5 si elle l'a, sinon sur la première de nos PS5 allumées qui l'a (jamais un ami)
        const Game::Where* src = nullptr;
        for (const auto& w : g.where) {
            if (!w.save || w.item.empty() || w.console < 0 || w.console >= static_cast<int>(snap_->consoles.size())) continue;
            const Console& c = snap_->consoles[static_cast<std::size_t>(w.console)];
            if (!c.online) continue;
            if (c.here) { src = &w; break; }
            if (!src) src = &w;
        }
        if (src) {
            const Console& c = snap_->consoles[static_cast<std::size_t>(src->console)];
            const bool on_here = c.here, open = c.fg_game && !g.tid.empty() && c.fg_tid == g.tid;  // le jeu est ouvert sur cette PS5-là
            const std::string inst = c.id, item = src->item, who = console_name(c), title = g.title;
            ch.push_back({trf("Sauvegarder sa partie (%s)…", who.c_str()), [this, on_here, inst, item, who, title, open] { save_now(on_here, inst, item, who, title, open); }});
        }
    }
    {   // lot 62 : ses sessions de jeu, sur cette PS5 si le jeu y est, sinon sur la première PS5 allumée qui l'a
        std::string sid, who;
        for (const auto& w : g.where) {
            const Console& c = snap_->consoles[static_cast<std::size_t>(w.console)];
            if (c.here) { sid = "here"; who = console_name(c); break; }
            if (sid.empty() && c.online) { sid = c.id; who = console_name(c); }
        }
        if (!sid.empty()) ch.push_back({tr("Sessions de jeu"), [this, sid, who, game] { open_sessions(sid, game.tid, trf("Sessions de jeu · %s", game.title.c_str()), who); }});
    }
    if (can_save) {
        const Snapshot::Sendable item{"save", g.title, g.tid, key, save};
        ch.push_back({tr("Envoyer sa partie à un ami…"), [this, item] {
            std::vector<Choice> who;
            for (const auto& h : snap_->hosts) {
                if (!h.can_send) continue;
                const Snapshot::Host host = h;
                who.push_back({h.name.empty() ? std::string(tr("Ami")) : h.name, [this, host, item] { propose(host, item); }});
            }
            who.push_back({tr("Annuler"), nullptr});
            open_dialog(trf("Envoyer la partie de « %s » à…", item.title.c_str()), tr("Il reçoit une proposition à accepter à sa télé ; sa partie à lui est sauvegardée d'abord."), std::move(who), true);
        }});
    }
    if (can_free) ch.push_back({tr("Désinstaller de cette PS5…"), [this, game] { free_here(game); }, true});
    ch.push_back({tr("Annuler"), nullptr});
    std::string note = save ? trf("Sa partie ici : %s", size_text(save).c_str()) : std::string();
    for (const auto& w : g.where) {  // sa version, ses DLC et où il est (lot 81) sur chaque PS5
        const char* where = store_name(w.store);
        if (w.ver.empty() && w.dlc < 0 && !*where) continue;
        note += (note.empty() ? "" : "\n") + console_name(snap_->consoles[static_cast<std::size_t>(w.console)]) + trf("%s : %s", "", "") + (w.ver.empty() ? std::string(tr("version inconnue")) : trf("version %s", w.ver.c_str())) + (w.dlc > 0 ? " · " + trf("DLC : %d", w.dlc) : std::string())
              + (*where ? " · " + std::string(tr(where)) : std::string()) + (w.bytes ? " · " + size_text(w.bytes) : std::string());
    }
    if (g.versions_differ()) note += "\n" + std::string(tr("Versions différentes : « Installer sur… » peut mettre la même partout."));
    open_dialog(g.title, note, std::move(ch), true);
}

void Ui::free_here(const Game& g) {
    if (free_.phase) { toast(tr("Une désinstallation est déjà en cours.")); return; }
    for (const auto& c : snap_->consoles) if (c.here && c.fg_tid == g.tid) { toast(tr("Le jeu est ouvert : fermez-le d'abord.")); return; }
    std::string key, elsewhere;
    std::uint64_t save = 0, bytes = 0;
    for (const auto& w : g.where) {
        const Console& c = snap_->consoles[static_cast<std::size_t>(w.console)];
        if (c.here) { key = w.key; save = w.save; bytes = w.bytes; }
        else if (elsewhere.empty()) elsewhere = console_name(c);
    }
    auto step = pending_step_;
    auto mu = pending_mu_;
    const std::string tid = g.tid, title = g.title;
    model_.request("GET", "/api/v2/games/uninstall-info?title_id=" + tid, "", [this, step, mu, tid, title, key, save, bytes, elsewhere](const std::string& err, const pbc::Json& info) {
        std::lock_guard<std::mutex> l(*mu);
        if (!err.empty()) { *step = [this, err] { toast(err); }; return; }
        const std::string kind = info["kind"].is_string() ? info["kind"].as_string() : std::string("image");
        const bool by_console = info["by"].as_string() == "console";
        *step = [this, tid, title, key, save, bytes, elsewhere, kind, by_console] {
            const std::string head = trf("Désinstaller %s de cette PS5 ?", title.c_str());
            const char* how = kind == "pkg" ? "Lancé depuis son .pkg (Kraken) : la console le désinstalle elle-même."
                            : by_console ? "Installé par la console : elle le désinstalle elle-même ; rien d'autre à supprimer."
                                         : "Le jeu est retiré de ShadowMountPlus puis désinstallé.";
            const std::string note = (save ? trf("D'abord une copie de sa partie (%s), attendue jusqu'au bout ; puis la désinstallation, qui libère %s. Le jeu reste sur %s.", size_text(save).c_str(), size_text(bytes).c_str(), elsewhere.c_str())
                                           : trf("Aucune partie ici. La désinstallation libère %s ; le jeu reste sur %s.", size_text(bytes).c_str(), elsewhere.c_str())) +
                                     " " + std::string(tr(how));
            auto last = [this, tid, title, head](bool del) {
                return [this, tid, title, head, del] {
                    pbc::Json b = pbc::Json::object();
                    b.set("title_id", tid); b.set("delete_source", del); b.set("confirm", "DESINSTALLER");
                    const std::string body = b.dump();
                    open_dialog(tr("Dernière confirmation"), head, {{tr("Désinstaller"), [this, tid, title, body] {
                        free_ = FreeJob{tid, title, "", body, "", 2, -1, true, 0};  // le moteur copie d'abord ses parties lui-même
                        free_follow();
                    }, true}, {tr("Annuler"), nullptr}});
                };
            };
            std::vector<Choice> ch;
            if (kind == "pkg" || kind == "folder" || kind == "image") {
                ch.push_back({tr(kind == "pkg" ? "Désinstaller et garder le .pkg" : kind == "folder" ? "Désinstaller et garder le dossier" : "Désinstaller et garder l'image"), last(false)});
                auto drop = last(true);
                ch.push_back({tr(kind == "pkg" ? "Désinstaller et supprimer le .pkg" : kind == "folder" ? "Désinstaller et supprimer le dossier" : "Désinstaller et supprimer l'image"),
                              [this, drop] { open_dialog(tr("Définitif"), tr("Définitif : pas de corbeille."), {{tr("Continuer"), drop, true}, {tr("Annuler"), nullptr}}); }, true});
            } else ch.push_back({tr("Continuer"), last(false)});
            ch.push_back({tr("Annuler"), nullptr});
            open_dialog(head, note, std::move(ch));
        };
    });
}

// Un pas toutes les 2 s : où en est la désinstallation (GET /games/uninstall) ? Pendant que le moteur copie les parties
// (step « backup_saves »), l'avancement de cette copie (sa tâche dans GET /tasks) ; finie, la liste et le total relus.
void Ui::free_follow() {
    if (!free_.phase) return;
    auto step = pending_step_;
    auto mu = pending_mu_;
    if (free_.asked && free_.task != "uninstall") {  // la désinstallation (la copie des parties est faite par le moteur)
        free_.task = "uninstall";
        model_.command("POST", "/api/v2/games/uninstall", free_.body, [this, step, mu](const std::string& err) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, err] {
                const std::string t = free_.title;
                if (!err.empty()) { free_ = FreeJob{}; toast(err); return; }
                free_.asked = false; free_.next = now_ + 1500;
                toast(trf("Désinstallation de %s lancée : ses parties sont copiées d'abord.", t.c_str()));
            };
        });
        return;
    }
    if (free_.asked) return;
    free_.asked = true;
    model_.request("GET", "/api/v2/games/uninstall", "", [this, step, mu](const std::string&, const pbc::Json& j) {
        const std::string st = j["state"].as_string(), why = j["error"].as_string(), stp = j["step"].as_string(), task = j["backup_task"].as_string();
        const int pct = stp == "backup_saves" && !task.empty() ? -2 : -1;  // -2 : lire l'avancement de la copie (GET /tasks), seulement à cette étape
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, st, why, stp, task, pct] {
            free_.asked = false; free_.next = now_ + 2000; free_.step = stp;
            if (st == "running" || st.empty()) {
                if (pct == -2 && !free_.asked) {
                    free_.asked = true;
                    auto step2 = pending_step_;
                    auto mu2 = pending_mu_;
                    model_.request("GET", "/api/v2/tasks", "", [this, step2, mu2, task](const std::string&, const pbc::Json& tj) {
                        int p = -1;
                        for (const auto& t : (tj["tasks"].is_array() ? tj["tasks"] : tj).items())
                            if (t["id"].as_string() == task) p = static_cast<int>(t["progress"].as_number() <= 1.0 ? t["progress"].as_number() * 100 : t["progress"].as_number());
                        std::lock_guard<std::mutex> l2(*mu2);
                        *step2 = [this, p] { free_.pct = p; free_.asked = false; };
                    });
                }
                return;
            }
            const std::string t = free_.title;
            free_ = FreeJob{};
            toast(st == "failed" ? trf("Désinstallation de %s : %s", t.c_str(), tr(why.c_str())) : trf("%s désinstallé de cette PS5.", t.c_str()));
            model_.refresh_now();  // la liste et le total à libérer
        };
    });
}

// ---- Lot 57 : installer un .pkg de cette PS5 sur une autre ------------------------------------------------------------
// La copie vérifiée part dans son dossier homebrew, puis sa console l'installe (POST /packages/send {install: true}) ;
// la place est vérifiée avant (le .pkg et 5 %), et jamais pendant une partie là-bas.
void Ui::pkg_to_peer(const Console& c) {
    const std::string who = console_name(c);
    if (c.fg_game) { toast(trf("Un jeu est ouvert sur %s : réessayez après la partie.", who.c_str())); return; }
    auto step = pending_step_;
    auto mu = pending_mu_;
    const std::string inst = c.id;
    // ses disques vus d'ici (/places, type « peer » : id peer:<instance>:<disque>), le plus libre ; puis nos .pkg
    model_.request("GET", "/api/v2/places", "", [this, step, mu, who, inst](const std::string& e0, const pbc::Json& pl) {
        Snapshot::PeerPlace place;
        for (const auto& p : pl.items()) {
            const std::string id = p["id"].as_string();
            if (p["type"].as_string() != "peer" || id.rfind("peer:" + inst + ":", 0) != 0 || p["readonly"].as_bool()) continue;
            const std::uint64_t free = static_cast<std::uint64_t>(p["free"].as_number());
            if (place.id.empty() || free > place.free) place = Snapshot::PeerPlace{id, inst, p["label"].as_string(), free};
        }
        std::lock_guard<std::mutex> l0(*mu);
        *step = [this, e0, who, place] {
            if (!e0.empty()) { toast(e0); return; }
            if (place.id.empty()) { toast(trf("Aucun disque de %s n'est vu d'ici.", who.c_str())); return; }
            auto step1 = pending_step_;
            auto mu1 = pending_mu_;
            model_.request("GET", "/api/v2/images?measure=0", "", [this, step1, mu1, who, place](const std::string& err, const pbc::Json& j) {
        struct Pkg { std::string path, title; std::uint64_t size = 0; };
        std::vector<Pkg> pkgs;
        for (const auto& x : j["images"].items())
            if (x["container"].as_string() == "pkg") pkgs.push_back({x["path"].as_string(), x["title"].as_string().empty() ? x["title_id"].as_string() : x["title"].as_string(), static_cast<std::uint64_t>(x["size"].as_number())});
        std::sort(pkgs.begin(), pkgs.end(), [](const Pkg& a, const Pkg& b) { return a.size > b.size; });
        std::lock_guard<std::mutex> l(*mu1);
        *step1 = [this, err, pkgs, who, place] {
            if (!err.empty()) { toast(err); return; }
            if (pkgs.empty()) { toast(tr("Aucun paquet .pkg sur cette PS5.")); return; }
            std::vector<Choice> ch;
            for (std::size_t i = 0; i < pkgs.size() && i < 7; ++i) {
                const Pkg p = pkgs[i];
                const bool fits = !p.size || place.free >= p.size + p.size / 20;
                ch.push_back({p.title + (p.size ? " · " + size_text(p.size) : std::string()) + (fits ? std::string() : " · " + std::string(tr("pas assez de place"))), [this, p, fits, who, place] {
                    if (!fits) { toast(trf("Pas assez de place sur %s.", who.c_str())); return; }
                    pbc::Json b = pbc::Json::object();
                    b.set("path", p.path); b.set("place", place.id); b.set("install", true);
                    const std::string body = b.dump();
                    open_dialog(trf("Installer « %s » sur %s ?", p.title.c_str(), who.c_str()),
                                trf("Copie vérifiée vers %s (%s libres), puis sa console l'installe. Jamais pendant une partie là-bas.", place.label.c_str(), size_text(place.free).c_str()),
                                {{tr("Envoyer et installer"), [this, body] { run("POST", "/api/v2/packages/send", body, tr("Envoi lancé : l'autre PS5 l'installera une fois la copie vérifiée")); }}, {tr("Annuler"), nullptr}});
                }});
            }
            ch.push_back({tr("Annuler"), nullptr});
            open_dialog(trf("Installer sur %s…", who.c_str()), trf("Les paquets .pkg de cette PS5, les plus gros d'abord. Place libre là-bas : %s.", size_text(place.free).c_str()), std::move(ch), true);
        };
    });
        };
    });
}

// ---- Lot 58 : déplacer un jeu entre les disques de cette PS5 ----------------------------------------------------------
// Les jeux qui se déplacent (images et dossiers de ShadowMount ; un jeu installé par le système, non : le moteur le
// refuse), un disque d'arrivée, la vérification du moteur (POST /images/plan), puis la tâche « transfer » en mode move
// (copie vérifiée, puis l'original retiré) ; « Sauvegarder sa partie d'abord » proposé ; jamais si le jeu est ouvert.
void Ui::move_game() {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/images?measure=0", "", [this, step, mu](const std::string& err, const pbc::Json& j) {
        struct G { std::string path, title, tid, item, disk, disk_label; std::uint64_t size = 0; bool running = false; };
        std::vector<G> games;
        for (const auto& x : j["images"].items()) {
            const std::string path = x["path"].as_string();
            if (x["container"].as_string() == "pkg" || path.rfind("/user/app/", 0) == 0 || pbc::is_ours(x["title_id"].as_string())) continue;
            games.push_back({path, x["title"].as_string().empty() ? x["title_id"].as_string() : x["title"].as_string(), x["title_id"].as_string(), x["item"].as_string(),
                             x["disk"]["id"].as_string(), x["disk"]["label"].as_string(), static_cast<std::uint64_t>(x["size"].as_number()), x["running"].as_bool()});
        }
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, err, games] {
            if (!err.empty()) { toast(err); return; }
            if (games.empty()) { toast(tr("Aucun jeu à déplacer : un jeu installé par le système se déplace depuis les réglages de la console.")); return; }
            std::vector<Choice> ch;
            for (std::size_t i = 0; i < games.size() && i < 7; ++i) {
                const G g = games[i];
                ch.push_back({g.title + " · " + place_text(g.disk_label) + (g.size ? " · " + size_text(g.size) : std::string()), [this, g] {
                    if (g.running) { toast(tr("Le jeu est ouvert : fermez-le d'abord.")); return; }
                    auto step2 = pending_step_;
                    auto mu2 = pending_mu_;
                    model_.request("GET", "/api/v2/places", "", [this, step2, mu2, g](const std::string& e2, const pbc::Json& pl) {
                        struct D { std::string id, label, dir; std::uint64_t free = 0; };
                        std::vector<D> ds;
                        for (const auto& p : pl.items()) {
                            const std::string t = p["type"].as_string(), id = p["id"].as_string(), mount = p["mount"].as_string();
                            if ((t != "internal" && t != "usb") || id == g.disk || mount.empty()) continue;
                            ds.push_back({id, p["label"].as_string(), (mount == "/user" ? std::string("/data") : mount) + "/homebrew", static_cast<std::uint64_t>(p["free"].as_number())});
                        }
                        std::lock_guard<std::mutex> l2(*mu2);
                        *step2 = [this, e2, ds, g] {
                            if (!e2.empty()) { toast(e2); return; }
                            if (ds.empty()) { toast(tr("Aucun autre disque sur cette console")); return; }
                            std::vector<Choice> dc;
                            for (const auto& d : ds) dc.push_back({place_text(d.label) + " · " + trf("%s libres", size_text(d.free).c_str()), [this, g, d] {
                                pbc::Json b = pbc::Json::object();
                                b.set("type", "transfer"); b.set("source", g.path); b.set("target_dir", d.dir); b.set("mode", "move");
                                const std::string body = b.dump();
                                auto step3 = pending_step_;
                                auto mu3 = pending_mu_;
                                model_.request("POST", "/api/v2/images/plan", body, [this, step3, mu3, g, d, body](const std::string& e3, const pbc::Json& plan) {
                                    const bool ok = e3.empty() && plan["ok"].as_bool();
                                    const std::string why = !e3.empty() ? e3 : center_detail::engine_error(plan, "error");
                                    const std::uint64_t bytes = static_cast<std::uint64_t>(plan["source_bytes"].as_number());
                                    std::lock_guard<std::mutex> l3(*mu3);
                                    *step3 = [this, ok, why, bytes, g, d, body] {
                                        if (!ok) { toast(why.empty() ? std::string(tr("Opération impossible")) : why); return; }
                                        const std::string head = trf("Déplacer « %s » vers %s ?", g.title.c_str(), place_text(d.label).c_str());
                                        const std::string note = trf("%s : copie vérifiée, puis l'original est retiré de %s. Jamais pendant une partie.", size_text(bytes).c_str(), place_text(g.disk_label).c_str());
                                        auto go = [this, g, body](bool save) {
                                            return [this, g, body, save] {
                                                if (save && !g.item.empty()) {  // la partie d'abord : les tâches passent dans l'ordre
                                                    pbc::Json t = pbc::Json::object(), parts = pbc::Json::array();
                                                    parts.push("save");
                                                    t.set("type", "backup"); t.set("item", g.item); t.set("parts", parts);
                                                    model_.command("POST", "/api/v2/tasks", t.dump(), nullptr);
                                                }
                                                run("POST", "/api/v2/tasks", body, save ? tr("Partie sauvegardée d'abord, puis déplacement : suivis dans l'Historique de cette PS5.") : tr("Déplacement ajouté aux tâches : suivi dans l'Historique de cette PS5."));
                                            };
                                        };
                                        std::vector<Choice> fc;
                                        if (!g.item.empty()) fc.push_back({tr("Sauvegarder sa partie d'abord, puis déplacer"), go(true)});
                                        fc.push_back({tr("Déplacer"), go(false)});
                                        fc.push_back({tr("Annuler"), nullptr});
                                        open_dialog(head, note, std::move(fc));
                                    };
                                });
                            }});
                            dc.push_back({tr("Annuler"), nullptr});
                            open_dialog(trf("« %s » vers…", g.title.c_str()), tr("Un autre disque de cette console."), std::move(dc), true);
                        };
                    });
                }});
            }
            ch.push_back({tr("Annuler"), nullptr});
            open_dialog(tr("Déplacer un jeu vers un autre disque…"), tr("Images et dossiers de jeux (ShadowMount) ; un jeu installé par le système se déplace depuis les réglages de la console."), std::move(ch), true);
        };
    });
}

void Ui::send_game(const Game& g) {
    std::string key;
    std::uint64_t bytes = 0;
    std::vector<int> has;
    for (const auto& w : g.where) { has.push_back(w.console); if (snap_->consoles[static_cast<std::size_t>(w.console)].here) { key = w.key; bytes = w.bytes; } }
    if (key.empty()) { toast(tr("Ce jeu n'est pas sur cette PS5.")); return; }
    std::vector<Choice> where;
    const std::string title = g.title;
    for (const auto& p : snap_->peer_places) {
        const Console* c = nullptr;
        int ci = -1;
        for (int i = 0; i < static_cast<int>(snap_->consoles.size()); ++i) if (snap_->consoles[static_cast<std::size_t>(i)].id == p.instance) { c = &snap_->consoles[static_cast<std::size_t>(i)]; ci = i; }
        if (!c || !c->online || std::find(has.begin(), has.end(), ci) != has.end()) continue;  // éteinte, ou elle l'a déjà
        const std::string who = console_name(*c);
        const std::string label = (p.label.rfind(who, 0) == 0 ? p.label : who + " · " + p.label) + " · " + trf("%s libres", size_text(p.free).c_str());
        const bool room = p.free > bytes + (bytes / 20);  // le jeu et 5 % de marge
        const bool busy = c->fg_game;
        const std::string place = p.id;
        where.push_back({label, [this, room, busy, who, place, key, title] {
            if (!room) { toast(trf("Pas assez de place sur %s.", who.c_str())); return; }
            if (busy) { toast(trf("Un jeu est ouvert sur %s : réessayez après la partie.", who.c_str())); return; }
            pbc::Json b = pbc::Json::object();
            b.set("place", place); b.set("item", key);
            auto step = pending_step_;
            auto mu = pending_mu_;
            model_.request("POST", "/api/v2/link/send-check", b.dump(), [this, step, mu, place, key, title, who](const std::string&, const pbc::Json& j) {
                auto go = [this, place, key, title, who] {
                    pbc::Json s = pbc::Json::object();
                    s.set("place", place); s.set("item", key); s.set("format", "auto"); s.set("user_id", ""); s.set("keep_copy", false);
                    run("POST", "/api/v2/link/send-game", s.dump(), trf("« %s » part vers %s : copie vérifiée, puis installation là-bas.", title.c_str(), who.c_str()));
                };
                std::lock_guard<std::mutex> l(*mu);
                // Toujours une confirmation, « Annuler » par défaut ; système trop ancien là-bas : on le dit.
                const bool old = !j["ok"].as_bool(true);
                const std::string note = old ? trf("« %s » demande le système %s ; %s est en %s.", title.c_str(), j["required"].as_string().c_str(), who.c_str(), j["firmware"].as_string().c_str())
                                             : std::string(tr("Copie vérifiée, puis installation là-bas ; le jeu reste ici. Suivi dans les tâches de Backup Center."));
                const std::string head = trf("Mettre « %s » sur %s ?", title.c_str(), who.c_str());
                *step = [this, note, head, old, go] { open_dialog(head, note, {{tr(old ? "Continuer quand même" : "Mettre aussi sur…"), go}, {tr("Annuler"), nullptr}}); };
            });
        }});
    }
    if (where.empty()) { toast(tr("Aucune autre PS5 jumelée et allumée : Appareils › PlayStation 5.")); return; }
    where.push_back({tr("Annuler"), nullptr});
    open_dialog(trf("Mettre « %s » aussi sur…", title.c_str()), tr("Copie vérifiée, puis installation là-bas ; le jeu reste ici. Suivi dans les tâches de Backup Center."), std::move(where), true);
}

void Ui::input_processes(std::uint32_t k) {
    const int n = static_cast<int>(snap_->procs.size());
    if (k & key::circle) { go_view(consoles, 0, false); return; }  // C26 : Processus est une vue de Maison : ○ y remonte
    if (k & key::triangle) { model_.refresh_now(); toast(tr("Actualisation…")); return; }
    {   // gauche / droite : une autre PS5 (celles qui répondent)
        std::vector<int> on;
        for (int i = 0; i < static_cast<int>(snap_->consoles.size()); ++i) if (snap_->consoles[static_cast<std::size_t>(i)].online) on.push_back(i);
        if (!on.empty() && (k & (key::left | key::right))) {
            int at = 0;
            for (int i = 0; i < static_cast<int>(on.size()); ++i) if (on[static_cast<std::size_t>(i)] == proc_console_) at = i;
            at = std::clamp(at + ((k & key::right) ? 1 : -1), 0, static_cast<int>(on.size()) - 1);
            proc_console_ = on[static_cast<std::size_t>(at)];
            const Console& c = snap_->consoles[static_cast<std::size_t>(proc_console_)];
            model_.procs_of(c.here ? std::string() : c.id);
            proc_sel_ = 0;
            return;
        }
    }
    if (!n) return;
    if (k & key::down) proc_sel_ = std::min(n - 1, proc_sel_ + 1);
    if (k & key::up) proc_sel_ = std::max(0, proc_sel_ - 1);
    proc_sel_ = std::clamp(proc_sel_, 0, n - 1);
    if (k & key::cross) {
        const Proc p = snap_->procs[static_cast<std::size_t>(proc_sel_)];
        if (!snap_->procs_of.empty()) { toast(tr("Arrêter un outil : seulement sur cette PS5 pour l'instant.")); return; }
        if (p.prot || p.self) { toast(trf("%s est protégé : il ne s'arrête pas d'ici.", p.name.c_str())); return; }
        open_dialog(trf("Arrêter %s ?", p.name.c_str()), tr("L'outil est arrêté proprement, puis de force s'il ne répond pas. Ce qu'il faisait est interrompu."),
                    {{tr("Arrêter"), [this, p] {
                          pbc::Json b = pbc::Json::object();
                          b.set("pid", static_cast<std::int64_t>(p.pid));
                          b.set("name", p.name);
                          run("POST", "/api/v2/tools/stop", b.dump(), trf("%s arrêté", p.name.c_str()));
                      }, true},
                     {tr("Annuler"), nullptr}});
    }
}

void Ui::open_dialog(std::string title, std::string note, std::vector<Choice> choices, bool pick) {
    dialog_ = std::make_unique<Dialog>();
    dialog_->title = std::move(title);
    dialog_->note = std::move(note);
    dialog_->choices = std::move(choices);
    if (pick)  // 2/12, règles 3 et 4 : ce qu'on fait, puis ce qui efface (rouge), puis « Fermer » seul en dernier ; l'ordre est gardé dans chaque groupe
        std::stable_sort(dialog_->choices.begin(), dialog_->choices.end(), [](const Choice& a, const Choice& b) { return choice_kind(a) < choice_kind(b); });
    dialog_->sel = pick ? 0 : static_cast<int>(dialog_->choices.size()) - 1;
    if (!pick) {  // confirmation (charte) : « Annuler » (sinon « Plus tard ») en tête et sous le curseur, où qu'il ait été écrit
        for (const char* safe : {tr("Annuler"), tr("Plus tard")}) {
            bool done = false;
            for (std::size_t i = 0; i < dialog_->choices.size() && !done; ++i)
                if (dialog_->choices[i].label == safe && !dialog_->choices[i].fn) {
                    std::rotate(dialog_->choices.begin(), dialog_->choices.begin() + static_cast<std::ptrdiff_t>(i), dialog_->choices.begin() + static_cast<std::ptrdiff_t>(i) + 1);
                    dialog_->sel = 0;
                    done = true;
                }
            if (done) break;
        }
    }
}

int Ui::choice_kind(const Choice& c) {
    if (c.danger) return 1;
    if (!c.fn) for (const char* safe : {tr("Fermer"), tr("Annuler"), tr("Plus tard"), tr("Retour")}) if (c.label == safe) return 2;
    return 0;
}

// Fenêtres communes (2/12) : la palette violette de PS5 Center ; Backup Center passe la sienne, bleue, au même code.
const app::win::Palette& Ui::window_palette() {
    static const app::win::Palette p{rgb(28, 20, 66), col::line, col::text, col::muted, col::accent, rgb(167, 123, 255, 46),
                                     col::bad, col::ok, col::warn, rgb(255, 255, 255, 10), rgb(22, 16, 48),
                                     col::panel, col::panel2, rgb(167, 123, 255, 22), col::light};
    return p;
}

void Ui::input_dialog(std::uint32_t k) {
    auto& d = *dialog_;
    if (!d.news.empty()) { if (k & (key::cross | key::circle)) dialog_.reset(); return; }  // « Quoi de neuf » : Compris, ou Fermer
    const int n = static_cast<int>(d.choices.size());
    if (k & key::circle) { auto fn = d.on_circle; dialog_.reset(); if (fn) fn(); return; }
    if (k & key::down) d.sel = std::min(n - 1, d.sel + 1);
    if (k & key::up) d.sel = std::max(0, d.sel - 1);
    if (k & key::cross) {
        auto fn = d.choices[static_cast<std::size_t>(d.sel)].fn;
        dialog_.reset();  // avant l'action : elle peut en ouvrir une autre
        if (fn) fn();
    }
}

void Ui::toast(std::string text) {  // C23 : comme Backup Center : 3,5 s (4,5 s si plus d'une ligne)
    toast_until_ = now_ + (Surface::measure(text, app::body) > 1100 ? 4500 : 3500);
    toast_ = std::move(text);
}

void Ui::run(const std::string& method, const std::string& path, const std::string& body, std::string done_text) {
    auto pending = pending_toast_;
    auto mu = pending_mu_;
    auto step = pending_step_;
    model_.command(method, path, body, [this, pending, mu, step, method, path, body, done_text](const std::string& err) {
        std::lock_guard<std::mutex> l(*mu);
        if (const std::string e2 = err; std::any_of(std::begin(kEssais), std::end(kEssais), [&](const Essai& x) { return x.refused && (e2 == x.refused || e2 == tr(x.refused)); })) {
            *step = [this, err, method, path, body, done_text] { (void)essai_catch(err, [this, method, path, body, done_text] { run(method, path, body, done_text); }); };
            return;  // 29/11 : une fonction en essai coupée : la question sur place, puis l'action redemandée
        }
        if (err == tr(kCutPlay)) {  // C29c : des amis jouent ici (jeu dans la page) : la question, « Annuler » d'abord
            *step = [this, err, method, path, body, done_text] {
                open_dialog(tr("Couper la partie des amis ?"), err,
                            {{tr("Annuler"), nullptr}, {tr("Couper quand même"), [this, method, path, body, done_text] {
                                 pbc::Json b;
                                 if (!pbc::Json::parse(body, b) || !b.is_object()) b = pbc::Json::object();
                                 b.set("cut_play", true);
                                 run(method, path, b.dump(), done_text);
                             }, true}});
            };
            return;
        }
        *pending = err.empty() ? done_text : err;
    });
    model_.refresh_now();
}

// C29c : la liaison avec une autre PS5 : son niveau, son chemin, les dernières mesures ; si elle est faible, baisser la
// qualité du jeu dans la page d'un geste (center_play_q : 1080 → 720 → 540).
void Ui::link_sheet(const Console& c, const std::string& name) {
    const LinkQuality& q = c.link;
    if (q.level < 0) return;
    std::string note = std::string(tr(link_names[q.level])) + " · " + trf("%d ms", q.median) + " · " + tr(link_hints[q.level]) + "\n";
    note += trf("Chemin : %s", c.remote ? tr("par Internet") : tr("réseau local")) + "\n";
    note += trf("Dernières mesures : de %d à %d ms", q.lo, q.hi);
    std::vector<Choice> ch;
    const int lower = snap_->play_q == 1080 ? 720 : snap_->play_q == 720 ? 540 : 0;
    if (q.level == 3 && lower) ch.push_back({trf("Jouer en %dp (moins de données)", lower), [this, lower] { save_setting("center_play_q", static_cast<std::int64_t>(lower)); toast(trf("Jeu dans la page : %dp", lower)); }});
    ch.push_back({tr("Fermer"), nullptr});
    open_dialog(trf("Liaison avec %s", name.c_str()), note, std::move(ch), true);  // un menu : le curseur sur le premier choix
}

// ---- Dessin --------------------------------------------------------------------------------

void draw_splash(app::Surface& s, const app::Image& logo) {
    for (int y = 0; y < app::screen_h; y += 4) {  // le fond de l'appli (même dégradé que draw_backdrop)
        const unsigned k = static_cast<unsigned>(y * 255 / app::screen_h);
        auto mix = [k](unsigned a, unsigned b) { return (a * (255 - k) + b * k) / 255; };
        s.rect(0, y, app::screen_w, 4, rgb(mix(15, 7), mix(10, 5), mix(44, 26)));
    }
    const int side = 192;
    if (logo.valid()) s.image(logo, (app::screen_w - side) / 2, (app::screen_h - side) / 2 - 40, side, side, 0);
}

void Ui::draw_backdrop(Surface& s) {
    const std::size_t n = static_cast<std::size_t>(app::screen_w) * app::screen_h;
    if (backdrop_.size() == n) { std::memcpy(s.pixels(), backdrop_.data(), n * 4); return; }
    for (int y = 0; y < app::screen_h; y += 4) {
        const unsigned t = static_cast<unsigned>(y * 255 / app::screen_h);
        auto mix = [t](unsigned a, unsigned b) { return (a * (255 - t) + b * t) / 255; };
        s.rect(0, y, app::screen_w, 4, theme::current ? theme::mix(theme::top, theme::bottom, static_cast<int>(t) * 100 / 255)
                                                      : rgb(mix(15, 7), mix(10, 5), mix(44, 26)));  // de haut (15,10,44) en bas (7,5,26)
    }
    for (int g = 0; g < 6; ++g) s.rect(1260 - g * 70, -360 - g * 50, 1100 + g * 140, 760 + g * 100, theme::current ? (theme::rgb_of(theme::glow) | ((theme::glow >> 24) / 9) << 24) : rgb(122, 77, 255, 10), 400 + g * 60);  // halo en haut à droite
    backdrop_.assign(s.pixels(), s.pixels() + n);
}

// C27 : le jeu mis en avant : en cours sur n'importe quelle PS5 (l'un après l'autre, 8 s chacun), sinon le plus joué de la
// semaine ; rien : le fond habituel.
std::string Ui::featured_tid() const {
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    std::vector<std::string> p;
    for (const auto& c : snap_->consoles) if (playing_now(c, now) && !c.fg_tid.empty()) p.push_back(c.fg_tid);
    if (!p.empty()) return p[static_cast<std::size_t>(now_ / 8000 % p.size())];
    if (snap_->week_loaded && !snap_->week_top.empty()) return snap_->week_top[0].tid;
    return {};
}

// L'image floue à droite, fondue vers la gauche et vers le bas (le texte reste lisible), comme l'Accueil de Backup Center.
// Faux : pas encore de jaquette (le fond habituel est alors dessiné par l'appelant).
bool Ui::draw_hero_bg(Surface& s, const std::string& tid, bool dark) {
    if (tid.empty() || !snap_->covers) return false;
    const app::Image img = covers_.get(cover_key(tid));
    if (!img.valid()) return false;
    const std::size_t n = static_cast<std::size_t>(app::screen_w) * app::screen_h;
    const std::string key = tid + (dark ? "|d|" : "|l|") + std::to_string(static_cast<int>(theme::current)) + (s.mirrored() ? "|m" : "");
    if (hero_key_ == key && hero_bg_.size() == n) { std::memcpy(s.pixels(), hero_bg_.data(), n * 4); return true; }
    // 2/12 (vu sur la vraie télé, thème clair) : le fondu de l'image prenait un violet foncé fixe, que le thème ne traduit pas ;
    // la moitié droite de l'Accueil restait sombre et le haut de l'écran illisible. rgb(12, 8, 30) est le fond du thème choisi
    // (center::theme : bg2 ; Nuit : le même violet qu'avant, à 4 près). La vitrine (dark) reste sombre, voulu.
    const std::uint32_t bg = dark ? rgb(6, 4, 18) : rgb(12, 8, 30);
    if (dark) s.rect(0, 0, app::screen_w, app::screen_h, bg, 0);
    else draw_backdrop(s);
    const bool light = !dark && theme::current && theme::luma(app::theme::at(theme::current).bg) > 0.4;  // thème clair : une image plus légère
    s.image_soft(img, 820, -160, 1240, 1240, dark ? 90 : light ? 64 : 120);
    s.fade(820, 0, 760, 1080, bg, true, true);
    s.fade(0, 560, 1920, 520, bg, false, false);
    hero_bg_.assign(s.pixels(), s.pixels() + n);
    hero_key_ = key;
    return true;
}

void Ui::glyph(Surface& s, int which, int x, int y) {
    // Touches de la manette, à leurs vraies couleurs, sur une pastille sombre (comme Backup Center).
    // 0 croix, 1 rond, 2 carré, 3 triangle.
    static const std::uint32_t tone[4] = {rgb(122, 180, 255), rgb(255, 107, 107), rgb(243, 154, 215), rgb(63, 213, 176)};
    const std::uint32_t c = tone[which & 3];
    s.rect(x - 4, y - 4, 34, 34, rgb(22, 16, 48), 17);
    s.outline(x - 4, y - 4, 34, 34, rgb(255, 255, 255, 40), 17, 1);
    if (which == 0) for (int i = 0; i < 14; ++i) { s.rect(x + 5 + i, y + 5 + i, 3, 3, c); s.rect(x + 18 - i, y + 5 + i, 3, 3, c); }
    if (which == 1) s.outline(x + 4, y + 4, 18, 18, c, 9, 3);
    if (which == 2) s.outline(x + 5, y + 5, 16, 16, c, 2, 3);
    if (which == 3) { for (int i = 0; i < 15; ++i) { s.rect(x + 12 - i / 2, y + 4 + i, 3, 3, c); s.rect(x + 12 + i / 2, y + 4 + i, 3, 3, c); } s.rect(x + 5, y + 17, 17, 3, c); }
}

// Lot 70 ; 2/12 : la carte (ombre et halo en bandes autour du fond opaque, contour sur ses bandes) est celle du code commun
// aux deux applis (app/src/window_kit.hpp, win::card), au pixel près la même qu'avant.

void Ui::card(Surface& s, int x, int y, int w, int h, bool focus, bool dim) {
    app::win::card(s, x, y, w, h, focus, window_palette(), dim ? rgb(22, 17, 48) : 0);  // 2/12 : la carte commune aux deux applis
}

void Ui::pill(Surface& s, int right, int cy, const std::string& text, std::uint32_t c) {
    const int w = Surface::measure(text, app::small) + 28;
    s.rect(right - w, cy - 16, w, 32, (c & 0x00FFFFFFu) | (50u << 24), 16);
    // Lisibilité (lot 52, contraste ≥ 4,5:1) : sur sa propre teinte, le violet et le gris « éteint » sont trop proches ;
    // la pastille garde sa teinte, son texte est plus clair.
    const std::uint32_t tc = c == col::accent ? col::light : c == col::off ? col::muted : c;
    s.text(font_, right - w + 14, cy - 14, text, app::small, tc);
}

void Ui::fit_text(Surface& s, int x, int y, int w, const std::string& text, FontSize sz, std::uint32_t c) {
    if (sz > app::small && Surface::measure(text, sz) > w) {
        const FontSize smaller = static_cast<FontSize>(sz - 1);
        s.text(font_, x, y + (Surface::line_height(sz) - Surface::line_height(smaller)) / 2, text, smaller, c, w);  // même milieu de ligne
        return;
    }
    s.text(font_, x, y, text, sz, c, w);
}

void Ui::fit_label(Surface& s, int x, int y, int w, int h, const std::string& text, std::uint32_t c) {
    for (const FontSize sz : {app::body, app::small})  // les langues longues (allemand, russe…) : plus petit plutôt que coupé
        if (Surface::measure(text, sz) <= w) { s.text(font_, x, y + (h - Surface::line_height(sz)) / 2, text, sz, c, w); return; }
    const int n = std::min(2, static_cast<int>(wrap(text, app::small, w).size())), lh = Surface::line_height(app::small) + 6;
    para(s, x, y + (h - (n * lh - 6)) / 2, text, app::small, c, w, 2);
}

int Ui::para(Surface& s, int x, int y, const std::string& text, FontSize sz, std::uint32_t c, int w, int max_lines) {
    const auto lines = wrap(text, sz, w);
    const int lh = Surface::line_height(sz) + 6;
    int n = 0;
    for (const auto& l : lines) { if (n >= max_lines) break; s.text(font_, x, y + n * lh, l, sz, c, w); ++n; }
    return n * lh;
}

void Ui::draw_header(Surface& s) {
    if (logo_.valid()) s.image(logo_, margin - 4, 30, 64, 64, 0);
    s.text(font_, margin + 72, 36, "PS5 Center", app::body, col::text);
    const int brand_w = std::max(Surface::measure("PS5 Center", app::body), Surface::measure(tr("Vos consoles, réunies."), app::small));
    s.text(font_, margin + 72, 68, tr("Vos consoles, réunies."), app::small, col::muted, brand_w + 60);
    // À droite, comme Backup Center : l'état et les deux versions (sur deux lignes), la loupe (⌕), l'engrenage (⚙, R3).
    const bool ok = snap_->connected;
    std::string mine;  // PS5 Center (cette appli), puis le moteur / Backup Center : les deux versions, comme sur les cartes
#ifdef CENTER_VERSION
    mine = CENTER_VERSION;
#endif
    for (const auto& k : snap_->consoles) if (k.here && !k.pc_version.empty()) mine = k.pc_version;
    if (mine.empty()) mine = snap_->apps_suite[pbc::kPs5CenterTid]["version"].as_string();  // aperçu Mac : la version installée
    // C34 : comme Backup Center, le point d'état puis la version de CETTE appli, rien d'autre (moteur et Backup Center :
    // Paramètres › À propos et Santé).
    const std::string l1 = ok ? (mine.empty() ? std::string() : "v" + mine) : snap_->ever_connected ? tr("Reconnexion…") : tr("Connexion au moteur…");
    const std::string l2;
    const int gx = 1920 - margin - 56, lx = gx - 70, hx = lx - 70;  // E5 : ♥, la loupe, ⚙ (comme Backup Center)
    const int lab_w = std::min(std::max(Surface::measure(l1, app::small), Surface::measure(l2, app::small)), 300);
    const int st_left = hx - 18 - lab_w - 22;
    const int ty = l2.empty() ? 49 : 36;
    s.rect(st_left, ty + 7, 12, 12, ok ? col::ok : snap_->ever_connected ? col::bad : col::warn, 6);
    s.text(font_, st_left + 22, ty, l1, app::small, col::muted, lab_w);
    if (!l2.empty()) s.text(font_, st_left + 22, ty + 28, l2, app::small, col::muted, lab_w);
    auto bubble = [&](int x_center, const char* t) {  // sous l'icône posée par L1 / R1 : ce que fait ✕
        const int tw = 36 + Surface::measure(t, app::small), tx = std::min(x_center - tw / 2, 1920 - margin - tw);
        s.rect(tx - 14, 100, tw + 28, 44, col::panel, 22);
        s.outline(tx - 14, 100, tw + 28, 44, col::accent, 22, 1);
        glyph(s, 0, tx, 108);
        s.text(font_, tx + 36, 106, t, app::small, col::text);
    };
    {   // ♥ : Soutenir le projet (Paramètres › Soutenir le projet)
        const bool on = hdr_icon_ == 1 || (settings_ && set_sec_ == sec_support);
        s.rect(hx, 34, 56, 56, on ? rgb(255, 255, 255, 40) : rgb(255, 255, 255, 16), 28);
        s.outline(hx, 34, 56, 56, on ? rgb(255, 94, 91) : rgb(255, 255, 255, 30), 28, on ? 3 : 1);
        const int hw = Surface::measure("♥", app::large);
        s.text(font_, hx + 28 - hw / 2, 34 + 28 - 19, "♥", app::large, rgb(255, 94, 91));
    }
    {   // ⌕ : Tout rechercher
        const bool on = hub_ == Hub::search || hdr_icon_ == 2;
        const int x0 = lx, y0 = 34, ccx = x0 + 28, ccy = y0 + 28;
        s.rect(x0, y0, 56, 56, on ? rgb(255, 255, 255, 40) : rgb(255, 255, 255, 16), 28);
        s.outline(x0, y0, 56, 56, on ? col::accent : rgb(255, 255, 255, 30), 28, on ? 3 : 1);
        const std::uint32_t c = on ? col::text : rgb(200, 190, 230);
        s.outline(ccx - 12, ccy - 12, 20, 20, c, 10, 3);
        for (int i = 0; i < 8; ++i) s.rect(ccx + 4 + i, ccy + 4 + i, 4, 4, c, 2);
    }
    {   // ⚙ : Paramètres (R3)
        const bool on = settings_ || from_settings_;
        const int ccx = gx + 28, ccy = 34 + 28;
        s.rect(gx, 34, 56, 56, on ? rgb(255, 255, 255, 40) : rgb(255, 255, 255, 16), 28);
        s.outline(gx, 34, 56, 56, on ? col::accent : rgb(255, 255, 255, 30), 28, on ? 3 : 1);
        const std::uint32_t c = on ? col::text : rgb(200, 190, 230);
        static const int tx[8] = {0, 11, 15, 11, 0, -11, -15, -11}, tyy[8] = {-15, -11, 0, 11, 15, 11, 0, -11};
        for (int i = 0; i < 8; ++i) s.rect(ccx + tx[i] - 4, ccy + tyy[i] - 4, 8, 8, c, 2);
        s.rect(ccx - 11, ccy - 11, 22, 22, c, 11);
        s.rect(ccx - 5, ccy - 5, 10, 10, on ? rgb(60, 40, 110) : rgb(30, 20, 60), 5);
    }
    if (hdr_icon_ == 1) bubble(hx + 28, tr("Soutenir le projet"));
    if (hdr_icon_ == 2) bubble(lx + 28, tr("Rechercher"));
    // Onglets : une pastille de largeur fixe entre la marque et l'état, L1 et R1 toujours visibles aux bouts ; s'ils ne
    // tiennent pas tous, elle défile et de petites flèches ‹ › disent qu'il y en a d'autres de ce côté (comme Backup Center).
    const int px0 = margin + 72 + brand_w + 44, px1 = st_left - 26;
    hdr_px0_ = px0; hdr_px1_ = px1;
    s.rect(px0, 34, px1 - px0, 56, rgb(255, 255, 255, 16), 28);
    s.outline(px0, 34, px1 - px0, 56, rgb(255, 255, 255, 22), 28, 1);
    s.rect(px0 + 10, 48, 40, 28, rgb(255, 255, 255, 18), 8);
    s.text(font_, px0 + 16, 49, s.mirrored() ? "R1" : "L1", app::small, col::muted);  // en miroir : chaque touche de son côté de la manette
    s.rect(px1 - 50, 48, 40, 28, rgb(255, 255, 255, 18), 8);
    s.text(font_, px1 - 44, 49, s.mirrored() ? "L1" : "R1", app::small, col::muted);
    constexpr int pad = 22;
    const int nt = tab_count;
    std::vector<int> wv;
    int total = 0;
    for (int i = 0; i < nt; ++i) { wv.push_back(Surface::measure(tr(tab_names[i]), app::body) + pad); total += wv.back() + 2; }
    int a0 = px0 + 58, a1 = px1 - 58;
    const bool overflow = total > a1 - a0;
    if (overflow) { a0 += 22; a1 -= 22; }  // place des flèches
    const int active = settings_ || from_settings_ || hub_ == Hub::search ? -1 : static_cast<int>(bar_tab());
    if (!overflow) hdr_first_ = 0;
    else {
        hdr_first_ = std::clamp(hdr_first_, 0, nt - 1);
        auto last_fit = [&](int first) { int x = a0, last = first - 1; for (int i = first; i < nt; ++i) { if (x + wv[static_cast<std::size_t>(i)] > a1) break; x += wv[static_cast<std::size_t>(i)] + 2; last = i; } return last; };
        if (active >= 0 && active < hdr_first_) hdr_first_ = active;
        while (active >= 0 && last_fit(hdr_first_) < active && hdr_first_ < active) ++hdr_first_;
        while (hdr_first_ > 0 && last_fit(hdr_first_ - 1) >= nt - 1) --hdr_first_;  // pas de vide à droite
    }
    int vis_last = hdr_first_ - 1, used = 0;
    for (int i = hdr_first_, xx = a0; i < nt; ++i) {
        if (xx + wv[static_cast<std::size_t>(i)] > a1) break;
        xx += wv[static_cast<std::size_t>(i)] + 2; used = xx - a0; vis_last = i;
    }
    const int nvis = vis_last - hdr_first_ + 1, extra = nvis > 0 ? std::max(0, (a1 - a0 - used) / nvis) : 0;
    int x = a0;
    for (int i = hdr_first_; i <= vis_last; ++i) {
        const int w = wv[static_cast<std::size_t>(i)] + extra;
        const std::string t = tr(tab_names[i]);
        const int tw = Surface::measure(t, app::body);
        if (i == active) {  // onglet actif : verre éclairé, texte blanc, trait lumineux dessous
            s.rect(x, 40, w, 44, rgb(255, 255, 255, 34), 22);
            s.outline(x, 40, w, 44, rgb(255, 255, 255, 50), 22, 1);
            s.rect(x + (w - tw) / 2 - 2, 80, tw + 4, 8, rgb(167, 123, 255, 80), 4);
            s.rect(x + (w - tw) / 2, 81, tw, 4, col::accent, 2);
        }
        s.text(font_, x + (w - tw) / 2, 46, t, app::body, i == active ? col::text : rgb(190, 180, 220));
        x += w + 2;
    }
    if (hdr_first_ > 0) s.text(font_, a0 - 20, 44, "‹", app::body, col::accent);   // d'autres onglets à gauche
    if (vis_last < nt - 1) s.text(font_, a1 + 6, 44, "›", app::body, col::accent);  // et à droite
}

// ---- C26 : L3, la barre sur deux rangées ----------------------------------------------------------------------------
// Rangée 1 : les onglets, puis ⌕ et ⚙ ; rangée 2 : les vues de celui qui est choisi (les rubriques pour ⚙).
void Ui::input_menus(std::uint32_t k) {
    // E7 (C25) : comme Backup Center : une grille, les onglets puis Paramètres, sur deux rangées ; ✕ y va.
    const int n = tab_count + 1, cols = (n + 1) / 2;
    const int nv = menus_sel_ < tab_count ? static_cast<int>(views_of(static_cast<Tab>(menus_sel_)).size()) : 0;
    if (k & key::circle) { menus_open_ = false; return; }
    if (menus_row_ == 1 && nv >= 2) {  // C34 : la rangée des vues : ←→ choisir, ↑ la grille, ✕ y aller
        if (k & key::left) menus_view_ = (menus_view_ + nv - 1) % nv;
        if (k & key::right) menus_view_ = (menus_view_ + 1) % nv;
        if (k & key::up) menus_row_ = 0;
        if (k & key::cross) { menus_open_ = false; go_view(static_cast<Tab>(menus_sel_), menus_view_, false); }
        return;
    }
    menus_row_ = 0;
    if (k & (key::left | key::l1)) { menus_sel_ = (menus_sel_ + n - 1) % n; menus_view_ = 0; }
    if (k & (key::right | key::r1)) { menus_sel_ = (menus_sel_ + 1) % n; menus_view_ = 0; }
    if (k & key::down) {
        if (menus_sel_ < cols) menus_sel_ = std::min(n - 1, menus_sel_ + cols);
        else if (nv >= 2) { menus_row_ = 1; menus_view_ = std::clamp(menus_view_, 0, nv - 1); }
    }
    if ((k & key::up) && menus_sel_ >= cols) menus_sel_ -= cols;
    if (!(k & key::cross)) return;
    menus_open_ = false;
    if (menus_sel_ >= tab_count) { open_settings(-1); return; }
    go_tab(static_cast<Tab>(std::clamp(menus_sel_, 0, tab_count - 1)));
}

void Ui::draw_menus(Surface& s) {
    // La barre du haut elle-même, allongée sur place : même verre, mêmes L1 / R1, même trait sous l'onglet actif ; deux
    // rangées au lieu d'une (comme Backup Center). Les vues de chaque onglet restent sur □.
    const std::vector<View> views = menus_sel_ < tab_count ? views_of(static_cast<Tab>(menus_sel_)) : std::vector<View>();
    const bool vrow = views.size() >= 2;  // C34 : la rangée des vues de l'onglet choisi, sous la grille
    const int n = tab_count + 1, cols = (n + 1) / 2, top = 34, rh = 50, h = (vrow ? 3 : 2) * rh + 6;
    auto name_of = [&](int i) { return i < tab_count ? std::string(tr(tab_names[i])) : "⚙ " + std::string(tr("Paramètres")); };
    int px0 = hdr_px0_, px1 = hdr_px1_;
    std::vector<int> cwv(static_cast<std::size_t>(cols), 0);
    for (int i = 0; i < n; ++i) cwv[static_cast<std::size_t>(i % cols)] = std::max(cwv[static_cast<std::size_t>(i % cols)], Surface::measure(name_of(i), app::body) + 22);
    int used = 0;
    for (int w : cwv) used += w + 2;
    if (px1 - px0 - 116 < used) px1 = std::min(1920 - margin, px0 + used + 116);  // pas la place : la barre s'étire et recouvre l'état
    const int a0 = px0 + 58, spare = std::max(0, (px1 - 58 - a0 - used) / cols);
    s.rect(0, top + h + 10, 1920, 1080 - top - h - 10, rgb(0, 0, 0, 90), 0);  // le reste un peu en retrait
    s.rect(px0, top, px1 - px0, h, col::panel, 28);                        // opaque : rien ne passe dessous
    s.rect(px0, top, px1 - px0, h, rgb(255, 255, 255, 16), 28);
    s.outline(px0, top, px1 - px0, h, rgb(255, 255, 255, 22), 28, 1);
    s.rect(px0 + 10, 48, 40, 28, rgb(255, 255, 255, 18), 8);
    s.text(font_, px0 + 16, 49, s.mirrored() ? "R1" : "L1", app::small, col::muted);
    s.rect(px1 - 50, 48, 40, 28, rgb(255, 255, 255, 18), 8);
    s.text(font_, px1 - 44, 49, s.mirrored() ? "L1" : "R1", app::small, col::muted);
    const int cur = settings_ ? tab_count : static_cast<int>(bar_tab());
    for (int i = 0; i < n; ++i) {
        const int c = i % cols, w = cwv[static_cast<std::size_t>(c)] + spare;
        int x = a0;
        for (int j = 0; j < c; ++j) x += cwv[static_cast<std::size_t>(j)] + spare + 2;
        const int y = top + 4 + (i / cols) * rh;
        const std::string nm = name_of(i);
        const int tw = Surface::measure(nm, app::body);
        if (i == cur) {  // là où l'on est : verre éclairé et trait lumineux, comme dans la barre
            s.rect(x, y, w, 42, rgb(255, 255, 255, 34), 21);
            s.rect(x + (w - tw) / 2 - 2, y + 36, tw + 4, 8, rgb(167, 123, 255, 80), 4);
            s.rect(x + (w - tw) / 2, y + 37, tw, 4, col::accent, 2);
        }
        if (i == menus_sel_) s.outline(x - 2, y - 2, w + 4, 46, col::accent, 23, 3);
        s.text(font_, x + (w - tw) / 2, y + 3, nm, app::body, i == cur || i == menus_sel_ ? col::text : rgb(190, 180, 220));
    }
    if (vrow) {  // les mêmes vues que □, dans le même ordre ; l'active de l'onglet où l'on est, éclairée
        derive();
        const int now_v = menus_sel_ == static_cast<int>(bar_tab()) && !settings_ ? view_index() : -1;
        int vx = a0;
        const int vy = top + 8 + 2 * rh;
        for (int i = 0; i < static_cast<int>(views.size()); ++i) {
            vx += view_pill(s, vx, vy, view_label(views[static_cast<std::size_t>(i)]), i == now_v, menus_row_ == 1 && i == menus_view_) + 10;
        }
    }
    s.rect(0, 980, 1920, 100, col::panel, 0);  // l'aide de l'écran du dessous ne déborde pas sous celle-ci
    draw_footer(s, {{0, tr("Aller")}, {-1, tr("Flèches : choisir")}, {1, tr("Fermer")}});
}

std::vector<std::pair<const char*, bool>> Ui::start_list() const {
    bool paired = false, bc = true, rules = false;
    for (const auto& c : snap_->consoles) {
        if (!c.here && c.paired) paired = true;
        if (c.here && c.suite_known) bc = !c.bc_app.empty();
    }
    for (const auto& p : home_family_["players"].items()) rules = rules || p["daily_minutes"].as_int(0) > 0 || p["slots"].members().size() || p["blocked"].size();
    return {{N_("Jumeler une autre PS5"), paired}, {N_("Associer un téléphone"), snap_->phones > 0}, {N_("Installer Backup Center"), bc},
            {N_("Inviter un ami"), !snap_->friends.empty()}, {N_("Régler le contrôle parental"), rules}};
}

void Ui::start_go(int i) {
    switch (i) {
    case 0:  // le jumelage se fait dans Backup Center (Appareils › PlayStation 5)
        open_dialog(tr("Jumeler une autre PS5"), bc_missing() ? tr("Installez d'abord Backup Center (fiche de cette PS5) : c'est lui qui jumelle vos autres PS5 (Appareils › PlayStation 5).")
                                                              : tr("Jumelez vos autres PS5 dans Backup Center (Appareils › PlayStation 5) : elles apparaîtront ici, avec leur espace libre, ce qui tourne et leurs mises à jour."),
                    {{tr("Fermer"), nullptr}});
        break;
    case 1: settings_ = false; from_settings_ = false; hub_open(Hub::help); break;  // le code QR et le code d'association
    case 2: { int here = 0; for (int k = 0; k < static_cast<int>(snap_->consoles.size()); ++k) if (snap_->consoles[static_cast<std::size_t>(k)].here) here = k; open_todo(Todo{10, here, "", "", false}); break; }
    case 3: close_overlays(); go_tab(friends); break;
    case 4: close_overlays(); hub_open(Hub::players); break;
    default: break;
    }
}

// 2/12 (propriétaire : « reprendre la façon de Backup Center ») : Commencer est une page des Paramètres, une carte par étape ;
// la tuile « Commencer » de l'Accueil y mène, sur la première étape à faire.
void Ui::open_start() {
    open_settings(sec_start);
    const auto st = start_list();
    set_zone_ = 1;
    set_row_ = 0;
    for (int i = 0; i < static_cast<int>(st.size()); ++i) if (!st[static_cast<std::size_t>(i)].second) { set_row_ = i; break; }
}

// Pourquoi chaque étape (sa ligne d'aide, entière).
const char* Ui::start_why(int i) const {
    switch (i) {
    case 0: return tr("Jumelez vos autres PS5 dans Backup Center (Appareils › PlayStation 5) : elles apparaîtront ici, avec leur espace libre, ce qui tourne et leurs mises à jour.");
    case 1: return tr("Un code QR et un code à 6 chiffres : PS5 Center et Backup Center s'ouvrent sur le téléphone, sans rien installer.");
    case 2: return tr("Backup Center protège vos jeux et vos parties : sauvegardes, copies, restauration. Deux applis distinctes, le même moteur.");
    case 3: return tr("Des droits limités à la console d'un ami, jusqu'à une date choisie.");
    default: return tr("Temps de jeu par jour, plages horaires et jeux bloqués, pour chaque joueur.");
    }
}

void Ui::open_settings(int sec) {
    close_overlays();
    settings_ = true; set_zone_ = 0; set_row_ = 0; news_open_ = false;
    if (sec >= 0) set_sec_ = sec;
    if (set_sec_ == sec_support) support_load();
    model_.command("POST", "/api/v2/update/check", "{\"auto\":true}");  // comme Backup Center : une recherche à l'entrée (si « automatiquement »)
}

std::string Ui::overlay_text(const pbc::Json& j) const {
    if (!j.is_object() || !j["tools"].is_array()) return tr("Barre d'infos en jeu : à vérifier (moteur plus ancien)");
    std::vector<std::string> found;
    for (const auto& t : j["tools"].items()) {
        if (!t["installed"].as_bool()) continue;
        std::string x = trf("%s installé", t["name"].as_string().c_str());
        if (t.has("enabled")) x += " · " + std::string(t["enabled"].as_bool() ? tr("barre allumée") : tr("barre coupée"));
        found.push_back(x);
    }
    if (found.empty()) return tr("Barre d'infos en jeu : aucun outil installé (PrefBar, onionHEN)");
    std::string out = trf("%s : %s", tr("Barre d'infos en jeu"), "");
    for (std::size_t i = 0; i < found.size(); ++i) out += (i ? ", " : "") + found[i];
    return out;
}

// Paramètres › Affichage › Barre d'infos en jeu : ce qui est installé ; onionHEN se règle par son propre fichier. Le réglage
// est coupé par défaut (Dépannage) : essai sur une console seulement avec l'accord du propriétaire.
void Ui::overlay_menu() {
    std::vector<Choice> ch;
    bool onion = false, on = false, pref = false;
    for (const auto& t : set_overlay_["tools"].items()) {
        if (t["id"].as_string() == "onionhen" && t["installed"].as_bool()) { onion = true; on = t["enabled"].as_bool(); }
        if (t["id"].as_string() == "prefbar" && t["installed"].as_bool()) pref = true;
    }
    const bool trial = set_overlay_["toggle_on"].as_bool();
    if (onion) {
        pbc::Json b = pbc::Json::object();
        b.set("tool", "onionhen"); b.set("enabled", !on);
        const std::string body = b.dump();
        ch.push_back({std::string(on ? tr("Couper la barre d'onionHEN") : tr("Allumer la barre d'onionHEN")) + (trial ? "" : " · " + std::string(tr("essai à faire"))), [this, body] {
            auto step = pending_step_;
            auto mu = pending_mu_;
            model_.request("POST", "/api/v2/overlay", body, [this, step, mu](const std::string& e, const pbc::Json& j) {
                std::lock_guard<std::mutex> l(*mu);
                *step = [this, e, j] { if (essai_catch(e, nullptr)) return; if (!e.empty()) { toast(e); return; } set_overlay_ = j; toast(tr("Pris en compte au prochain lancement d'onionHEN")); };
            });
        }});
    }
    ch.push_back({tr("Fermer"), nullptr});
    std::string note = overlay_text(set_overlay_) + ".\n";
    if (pref) note += std::string(tr("PrefBar : triple appui sur le pavé tactile pendant une partie pour la montrer ou la cacher.")) + "\n";
    if (onion && !trial) { note += tr("Le réglage d'onionHEN est en essai : activez-le ici d'abord."); ch.insert(ch.end() - 1, essai_choice(essai_index("overlay_toggle"))); }
    open_dialog(tr("Barre d'infos en jeu"), note, std::move(ch), true);
}

// ---- C22 étape 1 : regarder une autre PS5 depuis la télé (images comptées ; le décodeur viendra avec C29e) -----------
void Ui::ask_watch(const Console& c) {
    const std::string name = console_name(c), game = c.fg_title, id = c.id, tid = c.fg_tid;
    // 1/12 (C22 §3) : liaison faible (C29c) : on le dit avant, et l'on propose 540p pour cette fois.
    const bool weak = c.link.level == 3;
    std::string body = trf("Le joueur sur %s reçoit une demande et l'accepte. Votre manette n'est jamais envoyée.", name.c_str());
    if (weak) body += std::string("\n") + tr("Liaison faible : l'image peut saccader");
    auto go = [this, id, tid, game](int q) {
                    pbc::Json b = pbc::Json::object();
                    b.set("instance", id); b.set("q", static_cast<std::int64_t>(q)); b.set("client", "tv");  // C29e : la télé reçoit elle-même
                    auto step = pending_step_;
                    auto mu = pending_mu_;
                    model_.request("POST", "/api/v2/watch/start", b.dump(), [this, step, mu, tid, game](const std::string& e, const pbc::Json& j) {
                        std::lock_guard<std::mutex> l(*mu);
                        *step = [this, e, j, tid, game] {
                            if (essai_catch(e, nullptr)) return;  // 29/11 : regarder est en essai : la question sur place
                            if (!e.empty()) { toast(e); return; }
                            watch_leave();  // une seule à la fois
                            watch_ = true; watch_wait_ = false; watch_json_ = j; watch_tid_ = tid; watch_game_ = game; watch_poll_at_ = now_ + 1000; watch_band_until_ = now_ + 3000;
                        };
                    });
    };
    std::vector<Choice> ch{{tr("Annuler"), nullptr}};
    if (weak && snap_->play_q > 540) ch.push_back({tr("Regarder en 540p"), [go] { go(540); }});
    ch.push_back({tr("Regarder"), [this, go] { go(snap_->play_q); }});
    open_dialog(trf("Regarder « %s » sur %s ?", game.c_str(), name.c_str()), body, std::move(ch));
}

void Ui::watch_poll() {
    if (watch_wait_) return;  // la précédente n'est pas revenue : on n'en empile pas une autre
    watch_wait_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/watch", "", [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] {
            watch_wait_ = false;
            if (!watch_ || !e.empty() || !j.is_object()) return;
            watch_json_ = j;
            if (j["state"].as_string() == "ready" && !watch_stream_on_ && !watch_page_asked_) watch_open_stream();  // C29e
        };
    });
}

// C29e : la session est prête chez nous : le ticket, le port et l'empreinte du certificat, puis le client de la télé.
void Ui::watch_open_stream() {
    watch_page_asked_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/watch/page", "{}", [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] {
            if (!watch_ || watch_stream_on_) return;
            if (!e.empty() || j["ticket"].as_string().empty()) { watch_page_asked_ = false; return; }  // relu à la prochaine lecture
            watch_stream_.start(static_cast<int>(j["port"].as_int(0)), j["ticket"].as_string(), j["fp"].as_string(), static_cast<int>(watch_json_["q"].as_int(720)));
            watch_stream_on_ = true;
        };
    });
}

// Quitter « Regarder » : le client de la télé s'arrête seul (sans attendre), le moteur ferme la session.
void Ui::watch_leave() {
    if (watch_stream_on_) watch_stream_.stop();
    if (watch_ && !watch_closed_) model_.command("POST", "/api/v2/watch/stop", "{}");
    watch_stream_on_ = watch_page_asked_ = watch_closed_ = false;
}

std::string Ui::watch_view(std::string& reason, std::int64_t& frames) {
    const pbc::Json& w = watch_json_;
    reason = w["reason"].as_string();
    frames = w["frames"].as_int(0);
    std::string st = w["state"].as_string();
    if (st == "ready") st = "connecting";  // la télé ouvre son client
    if (!watch_stream_on_) return st;
    const WatchStream::Stats x = watch_stream_.stats();
    frames = x.frames;
    const std::string name = w["name"].as_string();
    switch (x.state) {
        case WatchStream::State::idle:
        case WatchStream::State::connecting: return "connecting";
        case WatchStream::State::live: return WatchStream::now_ms() - x.last_ms > 2000 ? "slow" : "live";  // plus d'image depuis 2 s
        case WatchStream::State::full: reason = tr("Déjà 4 spectateurs : réessayez plus tard."); break;
        case WatchStream::State::ended: reason = x.frames ? trf("La partie est finie sur %s", name.c_str()) : std::string(tr("La liaison est perdue")); break;
        case WatchStream::State::lost:
        case WatchStream::State::error: reason = tr("La liaison est perdue"); break;
    }
    if (!watch_closed_) { watch_closed_ = true; model_.command("POST", "/api/v2/watch/stop", "{}"); }  // fini : la session se ferme chez nous
    return "ended";
}

void Ui::draw_watch(Surface& s) {
    if (watch_tid_.empty() || !draw_hero_bg(s, watch_tid_, true)) draw_backdrop(s);  // la dernière image floue du jeu (C27)
    const pbc::Json& w = watch_json_;
    std::string reason;
    std::int64_t frames = 0;
    const std::string st = watch_view(reason, frames), name = w["name"].as_string();
    // Au centre : l'état (l'image elle-même viendra avec le décodeur).
    std::string big, small;
    std::uint32_t c = col::text;
    if (st == "waiting") big = trf("En attente de l'accord sur %s…", name.c_str());
    else if (st == "connecting") big = trf("Connexion à %s…", name.c_str());
    else if (st == "live" || st == "slow") {
        big = st == "slow" ? std::string(tr("Liaison lente…")) : std::string(tr("En direct"));
        small = trf("%d images reçues", static_cast<int>(frames)) + " · " + tr("l'image viendra avec le décodeur (essai à faire avec l'accord du propriétaire)");
        c = st == "slow" ? col::warn : col::ok;
    } else { big = reason.empty() ? std::string(tr("La liaison est perdue")) : reason; c = col::warn; }
    s.text(font_, (1920 - std::min(Surface::measure(big, app::title), 1700)) / 2, 470, big, app::title, c, 1700);
    if (!small.empty()) para(s, 260, 570, small, app::body, col::muted, 1400, 3);
    // En haut, le bandeau (3 s, △ le rappelle ; toujours là tant que ce n'est pas « en direct »).
    if (now_ < watch_band_until_ || (st != "live")) {
        s.rect(0, 0, 1920, 120, rgb(0, 0, 0, 140), 0);
        const std::int64_t since = w["since"].as_int(0), now = static_cast<std::int64_t>(std::time(nullptr));
        std::string line = name + " · " + watch_game_;
        if (since > 0 && now > since) line += " · " + trf("depuis %s", minutes_text((now - since) / 60).c_str());
        s.text(font_, margin, 40, line, app::body, col::text, 1300);
        const std::string q = std::to_string(w["q"].as_int(720)) + "p";
        s.text(font_, 1920 - margin - Surface::measure(q, app::body), 40, q, app::body, col::muted);
        draw_footer(s, {{3, tr("Infos")}, {-1, "OPTIONS " + std::string(tr("Actions"))}, {1, tr("Retour")}});
    }
}

void Ui::input_watch(std::uint32_t k) {
    if (k & key::circle) { watch_leave(); watch_ = false; watch_json_ = pbc::Json(); return; }  // la session se ferme tout de suite
    if (k & key::triangle) { watch_band_until_ = now_ + 3000; return; }
    if (k & key::options) {
        const int q = snap_->play_q, next = q == 540 ? 720 : q == 720 ? 1080 : 540;
        open_dialog(watch_game_.empty() ? std::string(tr("Regarder")) : trf("Regarder « %s »", watch_game_.c_str()), "",  // 2/12, règle 1
                    {{trf("Qualité : %dp", q), [this, next] { save_setting("center_play_q", static_cast<std::int64_t>(next)); toast(trf("Qualité : %dp (à la prochaine fois)", next)); }},
                     {std::string(tr("Prendre la main…")) + " · " + tr("à venir"), [this] { toast(tr("Prendre la main : à venir")); }},
                     {tr("Fermer"), nullptr}}, true);
    }
}

void Ui::support_load() {
    if (support_asked_) return;
    support_asked_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/support", "", [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] { if (e.empty() && j.is_object()) support_ = j; else support_asked_ = false; };
    });
}

void Ui::draw_title(Surface& s, const std::string& title, const std::string& sub) {
    s.text(font_, margin, 118, title, app::title, col::text, 1920 - margin * 2);  // un nom très long est coupé (…), jamais hors de l'écran
    int right = 1920 - margin;  // C34 : les vues de □ (écrans principaux), en pastilles à droite du titre, l'active éclairée
    if (title_views_) {
        const auto v = views_of(bar_tab());
        if (v.size() >= 2) {
            derive();
            const int at = view_index();
            std::vector<std::string> names;
            int total = 0;
            for (const auto& x : v) { names.push_back(view_label(x)); total += Surface::measure(names.back(), app::small) + 40 + 10; }
            int vx = 1920 - margin - total + 10;
            right = vx - 24;
            for (std::size_t i = 0; i < names.size(); ++i) vx += view_pill(s, vx, 130, names[i], static_cast<int>(i) == at) + 10;
        }
    }
    const int tw = std::min(Surface::measure(title, app::title), 1920 - margin * 2), avail = right - margin - tw - 28;
    if (Surface::measure(sub, app::small) <= avail) s.text(font_, margin + tw + 28, 140, sub, app::small, col::muted, avail);
    else if (avail >= 360) para(s, margin + tw + 28, 124, sub, app::small, col::muted, avail, 2);  // langues longues : sur deux lignes
    else if (right < 1920 - margin) {  // N1 : des pastilles : elles d'abord ; le sous-titre coupé net à la place restante, jamais dessous
        if (avail >= 160) para(s, margin + tw + 28, 124, sub, app::small, col::muted, avail, 2);  // des mots entiers, pas de « … »
    }
    else s.text(font_, margin, 196, sub, app::small, col::muted, 1920 - margin * 2);  // titre très long, sans pastilles : sous le titre
}

int Ui::keyed_text(Surface& s, int x, int y, const std::string& t, std::uint32_t color, bool draw) {
    static const char* const keys[] = {"L1 / R1 ", "OPTIONS  ", "OPTIONS ", "L2 ", "R2 ", "L1 ", "R1 ", "L3 ", "R3 "};
    auto cap = [&](int at, const std::string& k) {  // une pastille (40 × 26), ≡ dessiné en trois traits pour OPTIONS
        if (!draw) return 46;
        s.rect(at, y + 3, 40, 26, rgb(255, 255, 255, 30), 8);
        s.outline(at, y + 3, 40, 26, col::muted, 8, 2);
        if (k == "OPTIONS") for (int i = 0; i < 3; ++i) s.rect(at + 11, y + 9 + i * 6, 18, 2, col::muted, 1);
        else s.text(font_, at + 5, y + 2, k, app::small, col::muted);
        return 46;
    };
    int w = 0;
    std::size_t from = 0;
    while (from <= t.size()) {
        std::size_t to = t.find(" · ", from);
        const std::string part = t.substr(from, to == std::string::npos ? std::string::npos : to - from);
        if (w) w += draw ? s.text(font_, x + w, y, " · ", app::small, color) : Surface::measure(" · ", app::small);
        std::string rest = part;
        for (const char* k : keys) {
            const std::string kk = k;
            if (part.rfind(kk, 0) != 0) continue;
            rest = part.substr(kk.size());
            if (kk == "L1 / R1 ") { w += cap(x + w, "L1"); w += cap(x + w, "R1"); }
            else { std::string name = kk.substr(0, kk.find(' ')); w += cap(x + w, name); }
            break;
        }
        w += draw ? s.text(font_, x + w, y, rest, app::small, color) : Surface::measure(rest, app::small);
        if (to == std::string::npos) break;
        from = to + 3;
    }
    return w;
}

// Le pied de page de Backup Center, à l'identique (C26) : à gauche les aides de l'écran (sur deux lignes équilibrées si
// elles ne tiennent pas sur une) ; à droite, sur deux lignes : « L3 Menus · R3 Paramètres » puis « [pavé] Accueil ·
// ○ Maintenir 2 s : quitter ».
void Ui::draw_footer(Surface& s, std::initializer_list<std::pair<int, std::string>> hints) {
    const std::initializer_list<std::pair<int, std::string>> on_heart = {{0, tr("Soutenir le projet")}, {-1, "L1 / R1 " + std::string(tr("Onglets"))}, {1, tr("Fermer")}};
    const std::initializer_list<std::pair<int, std::string>> on_loupe = {{0, tr("Rechercher")}, {-1, "L1 / R1 " + std::string(tr("Onglets"))}, {1, tr("Fermer")}};
    if (hdr_icon_ == 1) hints = on_heart;
    else if (hdr_icon_ == 2) hints = on_loupe;
    const std::uint32_t hc = rgb(214, 206, 236);
    auto keycap = [&](int x, int y, const char* k) {
        s.rect(x, y + 3, 40, 26, rgb(255, 255, 255, 30), 8);
        s.outline(x, y + 3, 40, 26, col::muted, 8, 2);
        s.text(font_, x + 5, y + 2, k, app::small, col::muted);
    };
    const bool on_home = tab_ == home && hub_ == Hub::none && !settings_ && !sheet_;
    const std::string menus = tr("Menus"), params = tr("Paramètres"), accueil = tr("Accueil"), quit = tr("Maintenir 2 s : quitter");
    const int w_menus = 50 + Surface::measure(menus, app::small) + 28, w_params = settings_ ? 0 : 50 + Surface::measure(params, app::small) + 28;
    const int w_home = on_home ? 0 : 50 + Surface::measure(accueil, app::small) + 28, w_quit = 34 + Surface::measure(quit, app::small);
    const int rw = std::max(w_menus + w_params - 28, w_home + w_quit), r = 1920 - margin, y1 = 998, y2 = 1040;
    {   // L3 : la barre sur deux rangées ; R3 : Paramètres, d'où qu'on soit
        int x = r - (w_menus + w_params - 28);
        keycap(x, y1, "L3");
        s.text(font_, x + 50, y1, menus, app::small, col::muted);
        x += w_menus;
        if (!settings_) { keycap(x, y1, "R3"); s.text(font_, x + 50, y1, params, app::small, col::muted); }
    }
    {
        int x = r - (w_home + w_quit);
        if (!on_home) {  // le pavé tactile dessiné (rectangle arrondi), puis « Accueil »
            s.rect(x, y2 + 4, 40, 24, rgb(255, 255, 255, 30), 8);
            s.outline(x, y2 + 4, 40, 24, col::muted, 8, 2);
            s.text(font_, x + 50, y2, accueil, app::small, col::muted);
            x += w_home;
        }
        glyph(s, 1, x, y2 + 2);
        s.text(font_, x + 34, y2, quit, app::small, col::muted);
    }
    // À gauche : les aides de l'écran, jamais coupées ni sous le bloc de droite.
    struct H { int which; std::string text; int w; };
    std::vector<H> items;
    for (const auto& h : hints) {
        if (h.second.empty()) continue;
        const int w = h.first >= 0 ? 40 + Surface::measure(h.second, app::small) : keyed_text(s, 0, 0, h.second, hc, false);
        items.push_back({h.first, h.second, w + 38});
    }
    // E1 (C25) : l'ordre fixe de la charte §3, comme Backup Center : ✕ · △ · □ · L2 · R2 · ≡ · déplacement · L1 / R1 · ○.
    auto rank = [](const H& h) {
        auto starts = [&](const char* k) { return h.text.rfind(k, 0) == 0; };
        if (h.which == 0) return 0;
        if (h.which == 3) return 1;
        if (h.which == 2) return 2;
        if (h.which == 1) return 8;
        if (starts("L2 ")) return 3;
        if (starts("R2 ")) return 4;
        if (starts("OPTIONS ")) return 5;
        if (starts("L1 ") || starts("R1 ")) return 7;
        return 6;
    };
    std::stable_sort(items.begin(), items.end(), [&](const H& a, const H& b) { return rank(a) < rank(b); });
    const int avail = r - rw - 48 - margin;
    auto width = [&](std::size_t from, std::size_t to) { int w = 0; for (std::size_t i = from; i < to; ++i) w += items[i].w; return w; };
    std::size_t split = items.size();
    if (width(0, items.size()) > avail) {
        int best = 1 << 30;
        for (std::size_t k = 1; k < items.size(); ++k) {
            const int m = std::max(width(0, k), width(k, items.size()));
            if (m < best) { best = m; split = k; }
        }
    }
    auto line = [&](std::size_t from, std::size_t to, int y) {
        int x = margin;
        for (std::size_t i = from; i < to; ++i) {
            const H& h = items[i];
            if (h.which >= 0) { glyph(s, h.which, x, y + 2); s.text(font_, x + 40, y, h.text, app::small, hc); }
            else keyed_text(s, x, y, h.text, hc);  // « L2 … », « R2 … », « OPTIONS … » : la touche en pastille
            x += h.w;
        }
    };
    if (split >= items.size()) line(0, items.size(), 1018);
    else { line(0, split, y1); line(split, items.size(), y2); }
    // L'avancement de l'appui maintenu : la carte « Quitter » au centre (draw_quit), comme Backup Center.
}

std::string Ui::console_name(const Console& c) const {
    const std::string chosen = c.key.empty() ? std::string() : snap_->names[c.key]["name"].as_string();
    if (!chosen.empty()) return chosen;  // le nom choisi dans PS5 Center (affichage seulement)
    return c.here && c.name.empty() ? std::string(tr("Cette PS5")) : c.name;
}

namespace {
struct Swatch { const char* id; const char* label; std::uint32_t c; };
const Swatch swatches[] = {{"violet", N_("Violet"), rgb(167, 123, 255)}, {"blue", N_("Bleu"), rgb(124, 196, 255)}, {"green", N_("Vert"), rgb(95, 211, 154)},
                           {"orange", N_("Orange"), rgb(240, 184, 103)}, {"pink", N_("Rose"), rgb(243, 154, 215)}, {"grey", N_("Gris"), rgb(160, 160, 176)}};
}  // namespace

std::uint32_t Ui::console_color(const Console& c) const {
    const std::string id = c.key.empty() ? std::string() : snap_->names[c.key]["color"].as_string();
    for (const auto& w : swatches) if (id == w.id) return w.c;
    return 0;
}

// Nom puis couleur, choisis dans des listes (pas de clavier à la manette) ; le web permet un nom libre.
void Ui::style_console(const Console& c) {
    const std::string key = c.key, sys = c.name;
    if (key.empty()) { toast(tr("Mettez à jour Backup Center (moteur trop ancien)")); return; }
    std::vector<Choice> names;
    for (const char* n : {N_("Salon"), N_("Bureau"), N_("Chambre"), N_("Salle de jeux"), N_("Chez un ami")}) {
        const std::string label = std::string("PS5 ") + tr(n);
        names.push_back({label, [this, key, label] {
            std::vector<Choice> colors;
            for (const auto& w : swatches) colors.push_back({tr(w.label), [this, key, label, w] { model_.set_console_style(key, label, w.id); toast(tr("Enregistré")); }});
            colors.push_back({tr("Annuler"), nullptr});
            open_dialog(trf("Couleur de %s", label.c_str()), tr("La couleur marque sa carte et ses pastilles, ici et sur le web."), std::move(colors), true);
        }});
    }
    names.push_back({trf("Le nom du système (%s)", sys.empty() ? "PS5" : sys.c_str()), [this, key] { model_.set_console_style(key, "", ""); toast(tr("Enregistré")); }});
    names.push_back({tr("Annuler"), nullptr});
    open_dialog(trf("Nom de %s", console_name(c).c_str()), tr("Seulement l'affichage dans PS5 Center : le nom de la console dans le système ne change pas. Un nom libre se tape sur le web."), std::move(names), true);
}

std::string Ui::console_line(const Console& c, bool uptime) const {
    std::string l;
    if (!c.firmware.empty()) l = trf("Système %s", c.firmware.c_str());
    auto add = [&](const std::string& t) { if (!t.empty()) l += (l.empty() ? "" : " · ") + t; };
    if (c.here) add(tr("cette PS5"));
    if (uptime && (c.here || c.online) && c.started > 0) {  // le démarrage de son moteur : à peu près celui de la console (fiche seulement : la carte est étroite)
        const std::int64_t d = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::time(nullptr)) - c.started);
        add(trf("allumée depuis environ %s", d >= 2 * 86400 ? trf("%d j", static_cast<int>(d / 86400)).c_str() : minutes_text(d / 60).c_str()));
    }
    if (c.here) return l;
    if (!c.online) add(trf("vue %s", ago(c.last_seen).c_str()));
    else {
        add(c.remote ? tr("par Internet") : tr("réseau local"));
        if (c.link.level >= 0) { add(tr(link_names[c.link.level])); add(trf("%d ms", c.link.median)); }  // C29c : le niveau, puis le chiffre
        else if (c.rtt_ms >= 0) add(trf("%d ms", c.rtt_ms));
    }
    return l;
}

void Ui::draw_consoles(Surface& s) {
    int n = 0, on = 0, todo = 0, hidden = 0;  // les consoles affichées ; celles masquées (Paramètres › Affichage) sont dites à part
    for (const auto& c : snap_->consoles) {
        if (!snap_->show_offline && !c.online && !c.here) { ++hidden; continue; }
        ++n;
        if (c.online) ++on;
        if (!c.here && compare_versions(c.bc_version, snap_->version) < 0) ++todo;
    }
    std::string sub = hidden ? trf("%d PS5 · masquées : %d", n, hidden) : trf("%d PS5 · allumées : %d", n, on);
    int playing = 0;
    for (const auto& c : snap_->consoles) if (c.online && c.fg_game) ++playing;
    if (playing) sub += " · " + trf("en jeu : %d", playing);
    if (todo) sub += " · " + trf("%d à mettre à jour", todo);
    {   // C35 : le groupe affiché est un filtre (L2), dit dans le sous-titre ; une seule rangée de pastilles (les vues)
        const auto& gv = group_views();
        if (gv.size() > 1 && group_filter_ > 0 && group_filter_ <= static_cast<int>(gv.size())) sub += " · " + trf("Groupe : %s", gv[static_cast<std::size_t>(group_filter_ - 1)].name.c_str());
    }
    draw_title(s, tr("Maison"), snap_->consoles_loaded ? sub : std::string(tr("Recherche de vos consoles…")));
    // C35 : plus de bouton coloré : « Installer un jeu… » est dans ≡ Actions (l'aide du bas le dit).
    int y0 = 236;
    for (const auto& c : snap_->consoles)
        if (c.here && c.suite_known && c.bc_app.empty()) {  // PS5 Center seul : les sauvegardes passent par Backup Center
            s.rect(margin, 214, 1920 - margin * 2, 64, rgb(240, 184, 103, 36), 18);
            s.outline(margin, 214, 1920 - margin * 2, 64, col::warn, 18, 2);
            s.text(font_, margin + 24, 230, tr("Backup Center n'est pas installé sur cette PS5. Pour sauvegarder vos jeux et vos parties, installez-le depuis la fiche de cette PS5."), app::small, col::text, 1920 - margin * 2 - 48);
            y0 = 300;
        }
    constexpr int cw = 560, ch = 300, gap = 24;
    const auto& views = group_views();
    if (views.size() > 1) group_filter_ = std::clamp(group_filter_, 0, static_cast<int>(views.size()));  // C35 : plus de rangée de groupes
    const auto& rowsv = card_rows();
    const auto order = console_order();
    focus_ = std::clamp(focus_, 0, std::max(0, static_cast<int>(order.size()) - 1));
    const int fit = 2;  // C26 : Maison = les consoles seulement (« À faire » est dans l'Accueil)
    int focus_row = 0;
    for (int i = 0, pos = 0; i < static_cast<int>(rowsv.size()); ++i) { const int len = static_cast<int>(rowsv[static_cast<std::size_t>(i)].idx.size()); if (focus_ < pos + len) { focus_row = i; break; } pos += len; }
    const int first_row = std::max(0, focus_row - (fit - 1));
    int y = y0;
    for (int r = first_row, flat = [&] { int p = 0; for (int i = 0; i < first_row; ++i) p += static_cast<int>(rowsv[static_cast<std::size_t>(i)].idx.size()); return p; }();
         r < static_cast<int>(rowsv.size()) && r < first_row + fit; ++r) {
      const CardRow& row = rowsv[static_cast<std::size_t>(r)];
      if (!row.label.empty()) { s.text(font_, margin, y, row.label, app::small, col::light); y += 40; }
      for (int j = 0; j < static_cast<int>(row.idx.size()); ++j, ++flat) {
        const int i = row.idx[static_cast<std::size_t>(j)];
        const Console& c = snap_->consoles[static_cast<std::size_t>(i)];
        const int x = margin + j * (cw + gap);
        const bool f = flat == focus_;
        card(s, x, y, cw, ch, f, !c.online);
        if (c.fg_game && !c.fg_tid.empty() && snap_->covers) game_cover(s, x + 18, y + 30, 142, c.fg_tid, c.fg_title);  // 0.3 : la jaquette du jeu en cours (ou de la dernière partie)
        else if (ps5_.valid()) s.image(ps5_, x + 14, y + 30, 150, 150, 0, c.online ? 255 : 110);
        const int tx = x + 180, tw = cw - 180 - 24;
        if (const std::uint32_t cc = console_color(c)) s.rect(x + 2, y + 18, 6, ch - 36, cc, 3);  // la couleur choisie
        const std::uint32_t dot = !c.online ? col::off : (!c.here && compare_versions(c.bc_version, snap_->version) < 0) ? col::warn : col::ok;
        s.rect(tx, y + 34, 14, 14, dot, 7);
        const std::string name = console_name(c);
        const std::string det = tr("Détails");
        int dw = f ? Surface::measure(det, app::small) + 66 : 0;  // la carte choisie : « ✕ Détails » en haut à droite
        // 3.2.60 (vu à la télé : « exampleP… » coupé par « ✕ Détails ») : un nom qui ne tient pas passe en plus petit ; s'il ne
        // tient toujours pas, la pastille laisse la place (l'aide du bas dit déjà « ✕ Détails »).
        const bool big = Surface::measure(name, app::large) <= tw - 26 - dw;
        if (!big && f && Surface::measure(name, app::body) > tw - 26 - dw) dw = 0;
        if (big) s.text(font_, tx + 26, y + 22, name, app::large, c.online ? col::text : col::muted, tw - 26 - dw);
        else s.text(font_, tx + 26, y + 26, name, app::body, c.online ? col::text : col::muted, tw - 26 - dw);
        if (f && dw) {
            const int bx = x + cw - 20 - dw;
            s.rect(bx, y + 20, dw, 40, rgb(255, 255, 255, 22), 20);
            glyph(s, 0, bx + 10, y + 26);
            s.text(font_, bx + 46, y + 25, det, app::small, col::text);
        }
        s.text(font_, tx, y + 66, console_line(c), app::small, col::muted, tw);
        // 0.3 « Maison » : ce qui se passe (jeu, joueur, depuis quand), puis l'espace ou la santé.
        const std::int64_t tnow = static_cast<std::int64_t>(std::time(nullptr));
        if (c.online) {
            const std::string fg = !c.fg_known ? std::string(tr("inconnu")) : c.fg_tid.empty() ? std::string(tr("Menu d'accueil")) : c.fg_title;
            const std::string fl = c.fg_game ? fg : trf("Au premier plan : %s", fg.c_str());
            fit_text(s, tx, y + 104, tw, Surface::measure(fl, app::body) <= tw ? fl : fg, app::body, col::text);
            std::string who;
            if (c.fg_game) {
                who = c.player;  // inconnu : rien plutôt que « inconnu »
                if (c.play_since > 0) who += (who.empty() ? "" : " · ") + trf("depuis %s", minutes_text(std::max<std::int64_t>(0, tnow - c.play_since) / 60).c_str());
                s.text(font_, tx, y + 144, who, app::small, col::muted, tw);
            } else if (c.details && c.total) {
                const bool low = c.free < c.total / 10;
                s.text(font_, tx, y + 144, trf("%s libres sur %s", size_text(c.free).c_str(), size_text(c.total).c_str()), app::small, low ? col::warn : col::muted, tw);
            }
            const std::string vl = vitals_line(c);  // vide : rien de connu, rien d'affiché  // « températures · fréquence », puis « mémoire · consommation »
            if (vl.empty() && !c.fg_game) {  // les autres disques : USB, stockage étendu, M.2 (libre / total)
                std::string more;
                for (const auto& d : c.disks) {
                    if (d.kind == "internal" || !d.total) continue;
                    const std::string n = d.kind == "ext" ? tr("Stockage étendu") : d.kind == "m2" ? std::string("M.2") : d.label.empty() ? std::string(tr("USB")) : d.label;
                    more += (more.empty() ? "" : "   ") + n + trf("%s : %s", "", "") + trf("%s libres sur %s", size_text(d.free).c_str(), size_text(d.total).c_str());
                }
                if (!more.empty()) fit_text(s, x + 24, y + 186, cw - 48, more, app::small, col::muted);
            }
            const std::size_t nl = vl.find('\n');
            s.text(font_, x + 24, y + 180, vl.substr(0, nl), app::small, c.cpu_temp >= 85 || c.soc_temp >= 85 ? col::warn : col::light, cw - 48);  // sous la jaquette, toute la largeur
            if (nl != std::string::npos) s.text(font_, x + 24, y + 208, vl.substr(nl + 1), app::small, col::light, cw - 48);
        } else {
            fit_text(s, tx, y + 104, tw, tr("Éteinte ou injoignable"), app::body, col::muted);
            if (c.fg_game && !c.fg_title.empty())
                s.text(font_, tx, y + 144, c.player.empty() ? trf("Dernière partie : %s", c.fg_title.c_str()) : trf("Dernière partie : %s · %s", c.fg_title.c_str(), c.player.c_str()), app::small, col::muted, tw);
        }
        // Backup Center : la version là-bas, en couleur si elle n'est pas celle d'ici.
        const int by = y + ch - 44;  // Backup Center à gauche, PS5 Center à droite : la version là-bas, en couleur si elle n'est pas celle d'ici
        s.rect(x + 24, by - 12, cw - 48, 1, col::line);
        const int half = (cw - 48) / 2;
        s.text(font_, x + 24, by, "Backup Center", app::small, col::muted);
        const int cmp = c.here ? 0 : compare_versions(c.bc_version, snap_->version);
        const bool no_bc = c.suite_known && c.bc_app.empty();
        const std::string v = no_bc ? std::string(tr("pas installé")) : c.bc_version.empty() ? std::string("—") : cmp < 0 ? c.bc_version + " → " + snap_->version : c.bc_version;
        const std::uint32_t vc = no_bc || c.bc_version.empty() ? col::muted : cmp < 0 ? col::warn : col::ok;
        {
            std::string mine;  // PS5 Center ici
            for (const auto& k : snap_->consoles) if (k.here) mine = k.pc_version;
#ifdef CENTER_VERSION
            if (mine.empty()) mine = CENTER_VERSION;
#endif
            const int pcmp = c.here || mine.empty() || c.pc_version.empty() ? 0 : compare_versions(c.pc_version, mine);
            const bool no_pc = c.suite_known && c.pc_version.empty();
            const std::string pv = !c.suite_known ? std::string("—") : no_pc ? std::string(tr("pas installé")) : pcmp < 0 ? c.pc_version + " → " + mine : c.pc_version;
            const std::uint32_t pc = !c.suite_known || no_pc ? col::muted : pcmp < 0 ? col::warn : col::ok;
            // 3.2.60 (vu à la télé : « Backup Center 3.2.… » coupé alors qu'il restait de la place) : PS5 Center prend ce qu'il
            // lui faut à droite (jamais plus à gauche qu'avant) ; Backup Center a tout le reste.
            const int rw = Surface::measure("PS5 Center", app::small) + 12 + Surface::measure(pv, app::small);
            const int rx = std::max(x + 24 + half + 16, x + cw - 24 - rw);
            s.text(font_, rx, by, "PS5 Center", app::small, col::muted);
            const int end = x + cw - 24, from = std::max(rx + Surface::measure("PS5 Center", app::small) + 12, end - Surface::measure(pv, app::small));
            s.text(font_, from, by, pv, app::small, pc, end - from);
            {   // C26 : jamais sur le nom (« Backup Center pas installé » se chevauchait) : la valeur commence après lui, coupée au besoin
                const int bend = rx - 16, bfrom = std::max(x + 24 + Surface::measure("Backup Center", app::small) + 12, bend - Surface::measure(v, app::small));
                s.text(font_, bfrom, by, v, app::small, vc, bend - bfrom);
            }
        }
      }
      y += ch + gap + 8;

    }
    if (snap_->consoles_loaded && n == 1) {  // seule : dire comment en ajouter une
        const int x = margin + cw + gap, y = y0;
        s.rect(x, y, cw * 2 + gap, ch, rgb(255, 255, 255, 8), 22);
        s.outline(x, y, cw * 2 + gap, ch, col::line, 22, 2);
        s.text(font_, x + 32, y + 32, tr("Aucune autre PS5 jumelée"), app::large, col::text);
        para(s, x + 32, y + 86, bc_missing() ? tr("Installez d'abord Backup Center (fiche de cette PS5) : c'est lui qui jumelle vos autres PS5 (Appareils › PlayStation 5).") : tr("Jumelez vos autres PS5 dans Backup Center (Appareils › PlayStation 5) : elles apparaîtront ici, avec leur espace libre, ce qui tourne et leurs mises à jour."), app::body, col::muted, cw * 2 + gap - 64, 4);
    }
    const std::string next_view = views.size() > 1 ? (group_filter_ == static_cast<int>(views.size()) ? std::string(tr("Tout")) : views[static_cast<std::size_t>(group_filter_)].name) : std::string();
    if (views.size() > 1) draw_footer(s, {{0, tr("Détails")}, {3, tr("Message")}, {2, hub_next_name()}, {-1, "L2 " + next_view}, {-1, "OPTIONS " + std::string(tr("Actions"))}});
    else draw_footer(s, {{0, tr("Détails")}, {3, tr("Message")}, {2, hub_next_name()}, {-1, "OPTIONS " + std::string(tr("Actions"))}});
}


// ---- C26 : l'Accueil (Aperçu) — qui joue, « À faire », les dernières notifications, « Joué cette semaine » ----------
void Ui::home_load() {
    home_read_at_ = now_;
    auto step = pending_step_;
    auto mu = pending_mu_;
    auto read = [this, step, mu](const char* path, pbc::Json Ui::*into) {  // les réponses vont dans la file (aucune perdue)
        model_.request("GET", path, "", [this, step, mu, into](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e, j, into] { if (e.empty() && j.is_object()) this->*into = j; };
        });
    };
    read("/api/v2/notices", &Ui::home_notices_);
    read("/api/v2/family", &Ui::home_family_);  // C17 : reprendre
    if (!home_fam_peers_at_ || now_ - home_fam_peers_at_ > 60000) {  // C17 : les joueurs des autres PS5, une fois par minute au plus
        home_fam_peers_at_ = now_ ? now_ : 1;
        for (const auto& c : snap_->consoles) {
            if (c.here || !c.online || !c.paired) continue;
            model_.request("GET", "/api/v2/link/peer?instance=" + c.id + "&what=family", "", [this, step, mu, id = c.id](const std::string& e, const pbc::Json& j) {
                std::lock_guard<std::mutex> l(*mu);
                *step = [this, e, j, id] { if (e.empty() && j.is_object()) home_family_peers_[id] = j; };
            });
        }
    }
    read("/api/v2/night", &Ui::home_night_);    // C18 : une soirée en cours
}

// C17 : le dernier jeu de chaque joueur de cette PS5 qui ne joue pas en ce moment, du plus récent au plus ancien, 3 au plus.
std::vector<Ui::Resume> Ui::resume_list() const {
    std::vector<Resume> out;
    // 1/12 (C17) : sur toutes les PS5 : ici, puis chaque PS5 jumelée allumée ; un joueur qui joue quelque part n'a pas de carte.
    std::set<std::string> busy;
    auto scan = [&](const pbc::Json& fam, const std::string& console) {
        for (const auto& p : fam["players"].items()) if (p["open"].is_object()) busy.insert(p["name"].as_string());
        for (const auto& p : fam["players"].items()) {
            if (p["open"].is_object() || !p["recent"].size()) continue;
            const pbc::Json& g = p["recent"][std::size_t{0}];
            if (g["title_id"].as_string().empty() || g["name"].as_string().empty()) continue;  // plus sur cette PS5 : rien à reprendre
            out.push_back({g["title_id"].as_string(), g["name"].as_string(), p["name"].as_string(), g["last"].as_int(0), console});
        }
    };
    scan(home_family_, "");
    for (const auto& c : snap_->consoles) if (!c.here && c.online && c.paired) if (const auto it = home_family_peers_.find(c.id); it != home_family_peers_.end()) scan(it->second, c.id);
    out.erase(std::remove_if(out.begin(), out.end(), [&](const Resume& r) { return busy.count(r.player) > 0; }), out.end());
    // Un même joueur sur deux PS5 : sa partie la plus récente seulement.
    std::sort(out.begin(), out.end(), [](const Resume& a, const Resume& b) { return a.last > b.last; });
    std::set<std::string> seen;
    out.erase(std::remove_if(out.begin(), out.end(), [&](const Resume& r) { return !seen.insert(r.player).second; }), out.end());
    std::sort(out.begin(), out.end(), [](const Resume& a, const Resume& b) { return a.last > b.last; });
    if (out.size() > 3) out.resize(3);
    return out;
}

// Le lancement existant (/launch-app : coupé par défaut dans Dépannage, jamais pendant une partie ; une tâche qui touche CE jeu :
// la question « Mettre en pause et lancer », Annuler d'abord ; des amis qui jouent dans la page : la question de C29c, par run()).
void Ui::resume_game(const std::string& tid, const std::string& game, const std::string& console) {
    if (!console.empty()) {  // C17 : sur une PS5 jumelée, par la liaison ; elle garde ses règles (Lancer en essai, jamais pendant une partie)
        std::string where = console;
        for (const auto& c : snap_->consoles) if (!c.here && c.id == console) where = console_name(c);
        pbc::Json b = pbc::Json::object();
        b.set("instance", console); b.set("title_id", tid);
        const std::string body = b.dump();
        open_dialog(trf("Reprendre %s ?", game.c_str()), trf("Le jeu se lance sur %s. Jamais pendant une partie.", where.c_str()),
                    {{tr("Annuler"), nullptr}, {tr("Lancer"), [this, body, game] { run("POST", "/api/v2/link/launch-app", body, trf("%s se lance…", game.c_str())); }, true}});
        return;
    }
    pbc::Json b = pbc::Json::object();
    b.set("title_id", tid);
    const std::string body = b.dump();
    open_dialog(trf("Reprendre %s ?", game.c_str()), tr("Le jeu se lance sur cette PS5. Jamais pendant une partie."),
                {{tr("Annuler"), nullptr}, {tr("Lancer"), [this, body, game] {
                    auto step = pending_step_;
                    auto mu = pending_mu_;
                    model_.request("POST", "/api/v2/launch-app", body, [this, step, mu, body, game](const std::string& e, const pbc::Json& r) {
                        std::lock_guard<std::mutex> l(*mu);
                        *step = [this, e, r, body, game] {
                            if (e == tr(kCutPlay)) {  // C29c : des amis jouent ici : la question, « Annuler » d'abord
                                pbc::Json b;
                                if (!pbc::Json::parse(body, b) || !b.is_object()) b = pbc::Json::object();
                                b.set("cut_play", true);
                                open_dialog(tr("Couper la partie des amis ?"), e, {{tr("Annuler"), nullptr}, {tr("Couper quand même"), [this, b, game] { run("POST", "/api/v2/launch-app", b.dump(), trf("%s se lance…", game.c_str())); }, true}});
                                return;
                            }
                            if (r["error_key"].as_string() == kGameBusy) {  // une tâche touche ce jeu : attendre, ou la mettre en pause
                                pbc::Json b;
                                if (!pbc::Json::parse(body, b) || !b.is_object()) b = pbc::Json::object();
                                b.set("pause_task", true);
                                open_dialog(tr("Une tâche est en cours pour ce jeu"), e, {{tr("Annuler"), nullptr}, {tr("Mettre en pause et lancer"), [this, b, game] { run("POST", "/api/v2/launch-app", b.dump(), trf("%s se lance…", game.c_str())); }, true}});
                                return;
                            }
                            if (essai_catch(e, [this, body, game] { run("POST", "/api/v2/launch-app", body, trf("%s se lance…", game.c_str())); })) return;
                            if (!e.empty()) { toast(e); return; }
                            // C29g : le joueur au premier plan a demandé une copie de sa partie d'abord ; une notification dit la suite.
                            toast(r["state"].as_string() == "saving" ? trf("Votre partie est copiée d'abord, puis %s se lance.", game.c_str())
                                  : r["already"].as_bool() ? trf("%s était déjà ouverte : elle passe au premier plan.", game.c_str())  // 0.6.18 : comme le web
                                  : trf("%s se lance…", game.c_str()));
                        };
                    });
                    model_.refresh_now();
                }}});
}

void Ui::input_home(std::uint32_t k) {
    const auto& tds = todos();
    const int m = static_cast<int>(tds.size());
    if (k & key::triangle) {  // 29/11 : △ masque la tuile choisie jusqu'au prochain changement ; ailleurs : actualiser
        if (home_zone_ == 0 && m) { home_hide_ask(todo_sig(tds[static_cast<std::size_t>(std::clamp(home_sel_, 0, m - 1))]), [this] { home_sel_ = std::max(0, home_sel_ - 1); }); return; }
        if (home_zone_ == 1) { home_hide_ask(notices_sig(), [this, m] { home_zone_ = m ? 0 : 2; }); return; }
        if (home_zone_ == 3) { home_hide_ask(sister_sig(), [this, m] { home_zone_ = m ? 0 : 1; }); return; }
        model_.refresh_now(); home_load(); toast(tr("Actualisation…")); return;
    }
    if (k & key::options) {
        std::vector<Choice> acts{{tr("Message à une télé…"), [this] { open_message({}); }}, {tr("Installer un jeu…"), [this] { open_deploy(false); }}};
        std::vector<Console> playing;  // C22 : les autres PS5 qui jouent
        for (const auto& c : snap_->consoles) if (!c.here && c.online && c.paired && c.fg_game) playing.push_back(c);
        if (!playing.empty()) acts.push_back({tr("Regarder une partie…"), [this, playing] {
            if (playing.size() == 1) { ask_watch(playing[0]); return; }
            std::vector<Choice> ch;
            for (const auto& c : playing) ch.push_back({console_name(c) + " · " + c.fg_title, [this, c] { ask_watch(c); }});
            ch.push_back({tr("Fermer"), nullptr});
            open_dialog(tr("Regarder une partie…"), "", std::move(ch), true);
        }});
        acts.push_back({tr("Actualiser"), [this] { model_.refresh_now(); home_load(); }});
        acts.push_back({tr("Fermer"), nullptr});
        open_dialog(tr("Accueil"), "", std::move(acts), true);  // 2/12, règle 1 : sur quoi on agit
        return;
    }
    const auto rs = resume_list();  // C17 : « Reprendre » (zone 2), derrière les cartes « En jeu » s'il reste de la place
    int playing = 0;
    for (const auto& c : snap_->consoles) playing += c.online && c.fg_game ? 1 : 0;
    const int r = std::min(std::max(0, 2 - playing), static_cast<int>(rs.size()));  // deux cartes : la 3ᵉ place est la tuile de l'appli sœur
    if (home_zone_ == 3) {  // la tuile de l'appli sœur, à droite de « En ce moment »
        if (!sister_shown() || home_is_hidden(sister_sig())) { home_zone_ = m ? 0 : 1; return; }  // plus de tuile : ailleurs
        if ((k & key::left) && r) { home_zone_ = 2; home_rsel_ = r - 1; return; }
        if (k & key::down) { home_zone_ = m ? 0 : 1; return; }
        if (k & key::cross) sister_act();
        return;
    }
    if (home_zone_ == 2) {
        if (!r) { home_zone_ = m ? 0 : 1; return; }  // plus de cartes : la touche ne fait rien d'autre
        {
            home_rsel_ = std::clamp(home_rsel_, 0, r - 1);
            if ((k & key::right) && home_rsel_ == r - 1 && sister_shown() && !home_is_hidden(sister_sig())) { home_zone_ = 3; return; }
            if (k & key::right) home_rsel_ = std::min(r - 1, home_rsel_ + 1);
            if (k & key::left) home_rsel_ = std::max(0, home_rsel_ - 1);
            if (k & key::down) { home_zone_ = m ? 0 : 1; return; }
            if (k & key::cross) resume_game(rs[static_cast<std::size_t>(home_rsel_)].tid, rs[static_cast<std::size_t>(home_rsel_)].game, rs[static_cast<std::size_t>(home_rsel_)].console);
            return;
        }
    }
    if (home_zone_ == 0 && !m) home_zone_ = 1;
    if (home_zone_ == 0) {
        home_sel_ = std::clamp(home_sel_, 0, m - 1);
        if (k & key::right) home_sel_ = std::min(m - 1, home_sel_ + 1);
        if (k & key::left) home_sel_ = std::max(0, home_sel_ - 1);
        if ((k & key::down) && notices_row()) { home_zone_ = 1; return; }
        if ((k & key::up) && (r || (sister_shown() && !home_is_hidden(sister_sig())))) { home_zone_ = r ? 2 : 3; return; }
        if (k & key::cross) open_todo(tds[static_cast<std::size_t>(home_sel_)]);
        return;
    }
    if (!notices_row() && home_zone_ == 1) { home_zone_ = m ? 0 : r ? 2 : 3; return; }  // notifications masquées, ou rien à montrer
    if ((k & key::up) && m) { home_zone_ = 0; return; }
    if ((k & key::up) && (r || (sister_shown() && !home_is_hidden(sister_sig())))) { home_zone_ = r ? 2 : 3; return; }
    if (k & key::cross) go_view(home, 1, false);  // les notifications : tout le journal
}

// 29/11 : la tuile de l'appli sœur. Absente : « Activer » installe en un geste (le chemin de C24, /apps/install) et la tuile
// suit l'avancement (/apps/suite, une fois par seconde, seulement pendant l'installation, 10 min au plus). Présente :
// « Ouvrir » ferme PS5 Center et ouvre Backup Center (le relancement du moteur, déjà utilisé après une mise à jour).
std::string Ui::sister_line() const {
    if (!sister_busy_) {
        for (const auto& c : snap_->consoles) if (c.here && !c.suite_known) return tr("Lecture…");
        return tr("Activer PS5 Backup Center");
    }
    const pbc::Json& up = sister_suite_[pbc::kBackupCenterTid]["update"];
    const double done = up["bytes_done"].as_number(), total = up["bytes_total"].as_number();
    if (total > 0 && done > 0) return trf("Installation… %d %%", static_cast<int>(std::min(100.0, 100.0 * done / total)));
    return tr("Installation…");
}

void Ui::sister_poll() {
    sister_poll_at_ = now_ + 1000;
    if (now_ - sister_since_ > 10 * 60 * 1000) { sister_busy_ = false; toast(tr("L'installation n'a pas fini : réessayez depuis l'Accueil")); return; }
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/apps/suite", "", [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] {
            if (!sister_busy_ || !e.empty() || !j.is_object()) return;
            sister_suite_ = j;
            const pbc::Json& a = j[pbc::kBackupCenterTid];
            const std::string st = a["update"]["state"].as_string();
            if (a["installed"].as_bool() && (st == "installed" || st == "up_to_date")) { sister_busy_ = false; model_.refresh_now(); toast(tr("PS5 Backup Center est activé")); }
            else if (st == "error") { sister_busy_ = false; toast(trf("Activation impossible : %s", a["update"]["message"].as_string().c_str())); }
        };
    });
}

void Ui::sister_act() {
    const Console* me = nullptr;
    for (const auto& c : snap_->consoles) if (c.here) me = &c;
    if (!me || !me->suite_known) { toast(tr("Lecture…")); return; }
    if (sister_busy_) { toast(sister_line()); return; }
    if (me->bc_app.empty()) {
        open_dialog(tr("Activer PS5 Backup Center ?"), tr("Il est téléchargé, vérifié puis installé sur cette PS5, en un geste. Rien n'est supprimé. L'avancement s'affiche sur la tuile."),
                    {{tr("Annuler"), nullptr},
                     {tr("Activer"), [this] {
                          pbc::Json b = pbc::Json::object();
                          b.set("tid", pbc::kBackupCenterTid);
                          auto step = pending_step_;
                          auto mu = pending_mu_;
                          model_.request("POST", "/api/v2/apps/install", b.dump(), [this, step, mu](const std::string& e, const pbc::Json&) {
                              std::lock_guard<std::mutex> l(*mu);
                              *step = [this, e] {
                                  if (!e.empty()) { toast(e); return; }
                                  sister_busy_ = true; sister_since_ = now_; sister_poll_at_ = now_ + 1000; sister_suite_ = pbc::Json();
                                  toast(tr("Activation de PS5 Backup Center…"));
                              };
                          });
                      }, true}});
        return;
    }
    open_dialog(tr("Ouvrir PS5 Backup Center ?"), tr("PS5 Center se ferme et Backup Center s'ouvre à sa place."),
                {{tr("Annuler"), nullptr},
                 {tr("Ouvrir"), [this] {
                      pbc::Json b = pbc::Json::object();
                      b.set("delay", static_cast<std::int64_t>(1));
                      b.set("title_id", pbc::kBackupCenterTid);
                      model_.command("POST", "/api/v2/update/relaunch-app", b.dump(), [this](const std::string& e) {
                          if (e.empty()) exit_ = true;  // le moteur ouvre Backup Center dès que PS5 Center s'est fermé
                          else { std::lock_guard<std::mutex> l(*pending_mu_); *pending_toast_ = e; }
                      });
                  }, true}});
}

// 1/12 : une carte est masquée si sa signature est dans la liste, ou s'il existe « signature@T » avec T à venir (commun avec
// Backup Center).
namespace {
std::string hide_base(const std::string& k) { const auto a = k.rfind('@'); return a == std::string::npos ? k : k.substr(0, a); }
std::int64_t hide_until(const std::string& k) { const auto a = k.rfind('@'); return a == std::string::npos ? 0 : std::atoll(k.c_str() + a + 1); }
}  // namespace
bool Ui::home_is_hidden(const std::string& sig) const {
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    for (const auto& k : home_hidden()) if (k == sig || (hide_base(k) == sig && hide_until(k) > now)) return true;
    return false;
}

void Ui::home_hide_ask(const std::string& sig, std::function<void()> after) {
    open_dialog(tr("Masquer"), "", {{tr("Annuler"), nullptr},
                                    {tr("Masquer jusqu'au prochain changement"), [this, sig, after] { home_hide(sig); if (after) after(); }},
                                    {tr("Me le rappeler demain"), [this, sig, after] { home_hide(sig, static_cast<std::int64_t>(std::time(nullptr)) + 86400); if (after) after(); }}}, true);
}

// Masquer : la signature de la tuile rejoint la liste ; les signatures des tuiles qui ne sont plus à l'écran (contenu changé,
// tuile partie) sont retirées en même temps : la liste ne grossit pas.
void Ui::home_hide(const std::string& sig, std::int64_t until) {
    std::vector<std::string> live{notices_sig(), sister_sig()}, keys;
    for (const auto& t : todos_all()) live.push_back(todo_sig(t));
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    for (const auto& k : home_hidden()) {  // les clés des cartes encore là, sauf celles expirées (retirées ici)
        const std::string b = hide_base(k);
        if (b != sig && std::find(live.begin(), live.end(), b) != live.end() && (k == b || hide_until(k) > now)) keys.push_back(k);
    }
    keys.push_back(until > 0 ? sig + "@" + std::to_string(until) : sig);
    home_hidden_local_ = keys; home_hidden_at_ = now_ ? now_ : 1;
    pbc::Json a = pbc::Json::array();
    for (const auto& k : keys) a.push(k);
    pbc::Json b = pbc::Json::object();
    b.set("card", "pc_home"); b.set("keys", a);
    model_.command("POST", "/api/v2/home-ack", b.dump(), [this](const std::string& e) { if (!e.empty()) { std::lock_guard<std::mutex> l(*pending_mu_); *pending_toast_ = e; } });
    model_.refresh_now();
    toast(until > 0 ? tr("Revient demain") : tr("Masquée jusqu'au prochain changement"));
}

void Ui::home_unhide_all() {
    home_hidden_local_.clear(); home_hidden_at_ = now_ ? now_ : 1;
    pbc::Json b = pbc::Json::object();
    b.set("card", "pc_home"); b.set("keys", pbc::Json::array());
    model_.command("POST", "/api/v2/home-ack", b.dump(), [this](const std::string& e) { if (!e.empty()) { std::lock_guard<std::mutex> l(*pending_mu_); *pending_toast_ = e; } });
    model_.refresh_now();
    toast(tr("Les tuiles masquées reviennent sur l'Accueil"));
}

// 3.2.57 (propriétaire : pas de mises à jour passées à l'Accueil) : la rangée Notifications de l'Accueil, sans les
// notifications de mise à jour déjà vues (le moteur leur donne leur appli, « app » ; le journal les garde toutes).
std::vector<const pbc::Json*> Ui::home_notice_list() const {
    std::vector<const pbc::Json*> out;
    for (const auto& x : home_notices_["items"].items()) {
        if (x["read"].as_bool() && !x["app"].as_string().empty()) continue;
        out.push_back(&x);
        if (out.size() == 6) break;  // les 6 plus récentes
    }
    return out;
}
// La rangée est là : pas masquée, et quelque chose à montrer (vide : elle disparaît ; pas encore lue : « Lecture… »).
bool Ui::notices_row() const { return !home_is_hidden(notices_sig()) && (!home_notices_.is_object() || !home_notice_list().empty()); }

std::string Ui::notices_sig() const {  // la plus récente et le nombre de non lues : une nouvelle notification la fait revenir
    const pbc::Json& items = home_notices_["items"];
    return "n|" + std::to_string(items.size() ? items[std::size_t{0}]["at"].as_int(0) : 0) + "|" + std::to_string(home_notices_["unread"].as_int(0));
}

bool Ui::sister_shown() const {  // absente, en cours d'installation, ou une mise à jour : sinon rien à faire, pas de tuile
    if (sister_busy_) return true;
    for (const auto& c : snap_->consoles) if (c.here) { if (!c.suite_known) return false; if (c.bc_app.empty()) return true; }
    const pbc::Json& up = snap_->apps_suite[pbc::kBackupCenterTid]["update"];
    return up["state"].as_string() == "available" && !up["available"].as_string().empty();
}

std::string Ui::sister_sig() const {
    for (const auto& c : snap_->consoles) if (c.here) return "s|" + c.bc_app + "|" + snap_->apps_suite[pbc::kBackupCenterTid]["update"]["available"].as_string();
    return "s|";
}

void Ui::draw_home(Surface& s) {
    int n = 0, on = 0, playing = 0;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    for (const auto& c : snap_->consoles) { ++n; if (c.online) ++on; if (c.online && c.fg_game) ++playing; }
    draw_title(s, tr("Accueil"), snap_->consoles_loaded ? trf("%d PS5 · allumées : %d", n, on) + (playing ? " · " + trf("en jeu : %d", playing) : std::string()) : std::string(tr("Recherche de vos consoles…")));
    constexpr int cw = 560, gap = 24;
    int y = 236;
    {   // en ce moment : qui joue sur quelle PS5 (jaquette, joueur, depuis quand)
        s.text(font_, margin, y, tr("EN CE MOMENT"), app::small, col::light);
        y += 40;
        int j = 0;
        for (const auto& c : snap_->consoles) {
            if (!(c.online && c.fg_game) || j >= 2) continue;  // deux cartes : la 3ᵉ place est la tuile de l'appli sœur
            const int x = margin + j * (cw + gap);
            card(s, x, y, cw, 132, false);
            if (snap_->covers && !c.fg_tid.empty()) game_cover(s, x + 16, y + 16, 100, c.fg_tid, c.fg_title);
            s.text(font_, x + 136, y + 16, c.fg_title, app::body, col::text, cw - 160);
            s.text(font_, x + 136, y + 58, c.player.empty() ? trf("En jeu sur %s", console_name(c).c_str()) : trf("%s joue sur %s", c.player.c_str(), console_name(c).c_str()), app::small, col::muted, cw - 160);
            if (c.play_since > 0) s.text(font_, x + 136, y + 90, trf("depuis %s", minutes_text(std::max<std::int64_t>(0, now - c.play_since) / 60).c_str()), app::small, col::muted, cw - 160);
            ++j;
        }
        const auto rs = resume_list();  // C17 : le dernier jeu de chacun, sur toutes les PS5, derrière les cartes « En jeu »
        for (std::size_t i = 0; i < rs.size() && j + static_cast<int>(i) < 2; ++i) {
            const int x = margin + (j + static_cast<int>(i)) * (cw + gap);
            card(s, x, y, cw, 132, home_zone_ == 2 && static_cast<int>(i) == home_rsel_);
            if (snap_->covers) game_cover(s, x + 16, y + 16, 100, rs[i].tid, rs[i].game);
            s.text(font_, x + 136, y + 12, trf("Reprendre %s", rs[i].game.c_str()), app::body, col::text, cw - 160);
            std::string where = tr("sur cette PS5");
            for (const auto& c : snap_->consoles) if (!rs[i].console.empty() && !c.here && c.id == rs[i].console) where = trf("sur %s", console_name(c).c_str());
            s.text(font_, x + 136, y + 50, rs[i].player + (rs[i].last > 0 ? " · " + ago(rs[i].last) : std::string()) + " · " + where, app::small, col::muted, cw - 160);
            std::int64_t saved = 0;  // l'état de sa partie : la dernière copie, toutes PS5 réunies (déjà lue avec les jeux)
            for (const auto& g : snap_->games) if (g.tid == rs[i].tid) saved = g.saved;
            s.text(font_, x + 136, y + 86, saved ? trf("partie copiée %s", ago(saved).c_str()) : std::string(tr("partie jamais copiée")), app::small, saved ? col::ok : col::warn, cw - 160);
        }
        if (!j && rs.empty()) s.text(font_, margin, y + 8, snap_->consoles_loaded ? tr("Personne ne joue en ce moment") : tr("Lecture…"), app::body, col::muted, cw * 2);
        if (sister_shown() && !home_is_hidden(sister_sig())) {   // 29/11 : la tuile de l'appli sœur, seulement s'il y a quelque chose à faire
            const int x = margin + 2 * (cw + gap);
            const Console* me = nullptr;
            for (const auto& c : snap_->consoles) if (c.here) me = &c;
            const bool have = me && me->suite_known && !me->bc_app.empty();
            card(s, x, y, cw, 132, home_zone_ == 3);
            s.rect(x, y, 6, 132, have ? col::ok : col::accent, 3);
            s.text(font_, x + 28, y + 16, "PS5 Backup Center", app::body, col::text, cw - 56);
            s.text(font_, x + 28, y + 58, sister_busy_ || !have ? sister_line() : trf("Ouvrir · version %s", me->bc_app.c_str()), app::small, have && !sister_busy_ ? col::text : col::accent, cw - 56);
            s.text(font_, x + 28, y + 90, have ? tr("Vos sauvegardes, copies et restaurations") : tr("Il protège vos jeux et vos parties"), app::small, col::muted, cw - 56);
        }
        y += 132 + 28;
    }
    const auto& tds = todos();
    const int tsel = home_zone_ == 0 ? home_sel_ : -1;  // la rangée « À faire » de Maison, reprise telle quelle
    const int y_end = y - 40 + gap + 8;
    if (!tds.empty()) {  // « À faire » : une carte par alerte (trois visibles, la rangée défile)
        const int ty = y_end - gap - 8 + 40;
        s.text(font_, margin, ty, trf("À FAIRE · %d", static_cast<int>(tds.size())), app::small, col::light);
        const int sel = std::max(0, tsel), first = std::max(0, sel - 2);
        for (int j = first; j < static_cast<int>(tds.size()) && j < first + 3; ++j) {
            const Todo& t = tds[static_cast<std::size_t>(j)];
            const int x = margin + (j - first) * (cw + gap), yy = ty + 40;
            const bool f = j == tsel;
            card(s, x, yy, cw, 140, f);
            s.rect(x, yy, 6, 140, t.warn ? col::warn : col::muted, 3);
            if (Surface::measure(t.title, app::small) <= cw - 52) {
                fit_text(s, x + 26, yy + 22, cw - 52, t.title, app::body, col::text);
                s.text(font_, x + 26, yy + 70, t.line, app::small, col::muted, cw - 52);
            } else {  // même en petit, trop long : le titre sur deux lignes
                para(s, x + 26, yy + 14, t.title, app::small, col::text, cw - 52, 2);
                s.text(font_, x + 26, yy + 92, t.line, app::small, col::muted, cw - 52);
            }
        }
    }
    {   // « Joué cette semaine » (lot 68) : sous « À faire », s'il reste la place (sinon rien : jamais par-dessus)
        const int ny = tds.empty() ? y : y_end - gap - 8 + 40 + 40 + 140 + 28;  // les notifications, puis la semaine
        const bool nrow = notices_row();
        {
            const auto items = home_notice_list();
            const int unread = static_cast<int>(home_notices_["unread"].as_int(0));
            if (nrow) {  // 29/11 : masquée jusqu'à la prochaine notification ; 3.2.57 : vide, elle disparaît
            int graves = 0;
            for (const auto& x : home_notices_["items"].items()) graves += x["grave"].as_bool() && !x["read"].as_bool() ? 1 : 0;
            s.text(font_, margin, ny, unread ? trf("NOTIFICATIONS · %d non lues", unread) + (graves ? " · " + trf("dont %d grave(s)", graves) : std::string()) : std::string(tr("NOTIFICATIONS")), app::small, graves ? col::warn : col::light);
            card(s, margin, ny + 40, cw * 3 + gap * 2, 96, home_zone_ == 1);
            int ly = ny + 52;
            const int colw = (cw * 3 + gap * 2 - 56) / 3;
            for (std::size_t i = 0; i < items.size() && i < 6; ++i) {  // 1/12 : les 6 plus récentes, comme Backup Center (2 rangées de 3)
                const pbc::Json& x = *items[i];
                const int cx = margin + 28 + static_cast<int>(i % 3) * colw, cy = ly + static_cast<int>(i / 3) * 38;
                if (!x["read"].as_bool()) s.rect(cx, cy + 9, 8, 8, x["grave"].as_bool() ? col::bad : col::accent, 4);  // pas encore vue
                s.text(font_, cx + 16, cy, x["title"].as_string(), app::small, x["grave"].as_bool() ? col::bad : x["read"].as_bool() ? col::muted : col::text, colw - 40);
            }
            if (!items.size()) s.text(font_, margin + 28, ly, home_notices_.is_object() ? tr("Aucune notification.") : tr("Lecture…"), app::small, col::muted);
            }
        }
        // C34 : « Joué cette semaine » en grandes jaquettes, comme les rangées de Backup Center : le jeu, son temps de la
        // semaine, le joueur qui y a le plus joué et sa PS5 ; à gauche, le total.
        const int wy = nrow ? ny + 40 + 96 + 24 : ny, wh = 232, ww = cw * 3 + gap * 2;  // sans la rangée : la semaine remonte
        if (snap_->consoles_loaded && wy + wh <= 952) {
            card(s, margin, wy, ww, wh, false);
            s.text(font_, margin + 28, wy + 18, tr("JOUÉ CETTE SEMAINE"), app::small, col::light);
            const int lw = 360;  // la colonne du total
            if (!snap_->week_loaded) s.text(font_, margin + 28, wy + 60, tr("Lecture…"), app::body, col::muted);
            else if (!snap_->week_ps5) para(s, margin + 28, wy + 56, tr("Le temps de jeu par session arrive avec un Backup Center à jour sur vos PS5."), app::body, col::muted, ww - 56, 2);
            else {
                s.text(font_, margin + 28, wy + 64, minutes_text(snap_->week_minutes), app::title, col::text, lw - 40);
                std::string sub = trf("%d PS5 · 7 derniers jours", snap_->week_ps5);
                if (snap_->week_old) sub += " · " + trf("%d sans le relevé", snap_->week_old);
                para(s, margin + 28, wy + 150, sub, app::small, col::muted, lw - 40, 2);
                if (snap_->week_top.empty()) s.text(font_, margin + lw + 20, wy + 96, tr("Aucune partie ces 7 derniers jours."), app::body, col::muted, ww - lw - 60);
                const int tile = 150, step = 214;
                int gx = margin + lw + 20;
                for (std::size_t i = 0; i < snap_->week_top.size() && gx + step <= margin + ww; ++i, gx += step) {
                    const auto& g = snap_->week_top[i];
                    if (snap_->covers) game_cover(s, gx, wy + 16, tile, g.tid, week_name(g));
                    else s.rect(gx, wy + 16, tile, tile, rgb(255, 255, 255, 14), 18);  // jaquettes coupées (Affichage) : une tuile
                    s.text(font_, gx, wy + 170, week_name(g), app::small, col::text, step - 20);
                    std::string line = minutes_text(g.minutes);
                    if (!g.player.empty()) line += " · " + g.player;
                    if (snap_->week_ps5 > 1 && g.console >= 0 && g.console < static_cast<int>(snap_->consoles.size())) line += " · " + console_name(snap_->consoles[static_cast<std::size_t>(g.console)]);
                    s.text(font_, gx, wy + 198, line, app::small, col::muted, step - 20);
                }
            }
        }
    }
    draw_footer(s, {{home_zone_ >= 1 || (home_zone_ == 0 && !tds.empty()) ? 0 : -1, home_zone_ == 3 ? tr("Choisir") : home_zone_ == 2 ? tr("Reprendre…") : home_zone_ == 0 && !tds.empty() ? tr("Ouvrir") : home_zone_ == 1 ? tr("Toutes les notifications") : ""}, {3, (home_zone_ == 0 && !tds.empty()) || home_zone_ == 1 || home_zone_ == 3 ? tr("Masquer") : tr("Actualiser")}, {2, hub_next_name()}, {-1, "OPTIONS " + std::string(tr("Actions"))}});
}

// ---- 0.3 « Vivant » : message vers une télé, santé des cartes, vitrine ---------------------------------------------
namespace {
std::string deg(int c) { return c > 0 ? std::to_string(c) + " °C" : std::string("—"); }
}  // namespace

// La santé d'une carte de la Maison : relue toutes les 5 s (Maison à l'écran, capteurs allumés). « — » : inconnu.
std::string Ui::vitals_line(const Console& c) const {
    if (!c.vitals) return tr("Santé : lecture…");
    if (!c.sensors) return tr("Santé : capteurs en essai, désactivés (Santé, OPTIONS)");
    // Seulement ce qui est connu : une valeur inconnue disparaît (jamais un tiret seul).
    std::string a, b;
    auto add = [](std::string& l, const std::string& x) { l += (l.empty() ? "" : " · ") + x; };
    if (c.cpu_temp > 0) add(a, trf("CPU %s", deg(c.cpu_temp).c_str()));
    if (c.soc_temp > 0) add(a, trf("SoC %s", deg(c.soc_temp).c_str()));
    if (c.mhz > 0) add(a, trf("%d MHz", c.mhz));
    if (c.mem_free_mb >= 0) add(b, trf("mém. libre %s", size_text(static_cast<std::uint64_t>(c.mem_free_mb) << 20).c_str()));
    if (c.watts >= 0) add(b, std::to_string(c.watts) + " W");
    if (a.empty()) return b;
    return b.empty() ? a : a + "\n" + b;  // deux lignes sur la carte
}

std::string Ui::week_name(const Snapshot::WeekGame& g) const {
    if (!g.name.empty()) return g.name;
    for (const auto& x : snap_->games) if (x.tid == g.tid && !x.title.empty() && x.title != x.tid) return x.title;
    return trf("Jeu %s", g.tid.c_str());
}

// Vers qui : mes PS5 allumées (jamais un ami : elles ne sont pas dans « consoles »). Une seule allumée : elle, sans demander.
void Ui::open_message(std::vector<std::string> ids) {
    if (!ids.empty()) { message_text(std::move(ids)); return; }
    std::vector<const Console*> on;
    for (const auto& c : snap_->consoles) if (c.online) on.push_back(&c);
    if (on.empty()) { toast(tr("Aucune PS5 allumée")); return; }
    if (on.size() == 1) { message_text({on[0]->here ? std::string() : on[0]->id}); return; }
    std::vector<Choice> ch;
    std::vector<std::string> others;
    for (const Console* c : on) if (!c->here) others.push_back(c->id);
    ch.push_back({trf("Toutes les autres PS5 allumées (%d)", static_cast<int>(others.size())), [this, others] { message_text(others); }});
    for (const Console* c : on) {
        const std::string id = c->here ? std::string() : c->id;
        ch.push_back({c->here ? trf("%s (cette PS5)", console_name(*c).c_str()) : console_name(*c), [this, id] { message_text({id}); }});
    }
    ch.push_back({tr("Annuler"), nullptr});
    open_dialog(tr("Message · vers quelle PS5 ?"), tr("Il s'affiche en notification du système, même en jeu ; les règles « Silencieux » de la PS5 qui le reçoit s'appliquent."), std::move(ch), true);
}

void Ui::message_text(std::vector<std::string> ids) {
    std::vector<Choice> ch;
    for (const char* m : {N_("À table !"), N_("Encore 10 minutes"), N_("On éteint bientôt")}) {
        const std::string text = tr(m);
        ch.push_back({text, [this, text, ids] { send_message(text, ids); }});
    }
    ch.push_back({tr("Écrire un message…"), [this, ids] {
        open_keyboard(tr("Votre message (80 caractères au plus)"), "", nullptr);
        kb_done_ = [this, ids] {
            const std::string text = kb_text_;
            if (text.find_first_not_of(' ') == std::string::npos) return;
            open_dialog(trf("Envoyer « %s » ?", text.c_str()), "", {{tr("Envoyer"), [this, text, ids] { send_message(text, ids); }}, {tr("Annuler"), nullptr}});
        };
    }});
    ch.push_back({tr("Annuler"), nullptr});
    open_dialog(tr("Message"), "", std::move(ch), true);
}

void Ui::send_message(const std::string& text, std::vector<std::string> ids) {
    if (msg_at_ && now_ - msg_at_ < 10000) { toast(tr("Un message vient de partir : attendez 10 secondes")); return; }
    msg_at_ = now_;
    struct Tally { int left = 0, sent = 0; std::string err; };
    auto t = std::make_shared<Tally>();
    t->left = static_cast<int>(ids.size());
    auto pending = pending_toast_;
    auto mu = pending_mu_;
    for (const auto& id : ids) {
        pbc::Json b = pbc::Json::object();
        b.set("text", text);
        if (!id.empty()) b.set("instance", id);
        model_.command("POST", id.empty() ? "/api/v2/notify" : "/api/v2/link/notify", b.dump(), [t, pending, mu](const std::string& err) {
            if (err.empty()) ++t->sent; else if (t->err.empty()) t->err = err;
            if (--t->left > 0) return;
            std::lock_guard<std::mutex> l(*mu);
            *pending = t->sent ? (t->err.empty() ? app::trf("Envoyé à %d PS5", t->sent) : app::trf("Envoyé à %d PS5 · %s", t->sent, t->err.c_str())) : t->err;
        });
    }
}

// Vitrine : l'heure, puis ce qui se joue, une jaquette, la semaine ; une image toutes les 20 s. Rien n'est lu de plus que
// la Maison : seulement le dernier relevé. N'importe quelle touche ramène où l'on était.
void Ui::draw_showcase(Surface& s) {
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    struct Slide { std::string tid, title, line, sub; };
    std::vector<Slide> slides;
    for (const auto& c : snap_->consoles) {
        if (!playing_now(c, now)) continue;  // une partie lue il y a plus de 35 s n'est plus montrée
        Slide x;
        x.tid = c.fg_tid;
        x.title = c.fg_title;
        x.line = c.player.empty() ? trf("En jeu sur %s", console_name(c).c_str()) : trf("%s joue sur %s", c.player.c_str(), console_name(c).c_str());
        if (c.play_since > 0) x.sub = trf("depuis %s", minutes_text(std::max<std::int64_t>(0, now - c.play_since) / 60).c_str());
        slides.push_back(std::move(x));
    }
    if (snap_->week_loaded && snap_->week_minutes > 0) {
        Slide x;
        if (!snap_->week_top.empty()) { x.tid = snap_->week_top[0].tid; x.title = week_name(snap_->week_top[0]); }
        x.line = trf("Cette semaine : %s de jeu", minutes_text(snap_->week_minutes).c_str());
        if (!snap_->week_top.empty()) x.sub = trf("Le plus joué : %s", week_name(snap_->week_top[0]).c_str());
        slides.push_back(std::move(x));
    }
    if (slides.empty()) {
        int on = 0;
        for (const auto& c : snap_->consoles) if (c.online) ++on;
        slides.push_back({"", "", tr("Personne ne joue en ce moment"), trf("%d PS5 · allumées : %d", static_cast<int>(snap_->consoles.size()), on)});
    }
    const Slide& x = slides[static_cast<std::size_t>((now_ - showcase_at_) / 20000 % slides.size())];
    if (x.tid.empty() || !draw_hero_bg(s, x.tid, true)) s.rect(0, 0, 1920, 1080, rgb(6, 4, 18), 0);  // C27 : l'image floue derrière
    // 3.2.57 (vu sur la vraie télé, thème clair) : le fond de la vitrine est toujours sombre (voulu) ; ses textes l'étaient aussi
    // en thème clair (le thème les traduisait en encre foncée). Ils gardent ici leurs couleurs claires, dans tous les thèmes.
    const std::uint32_t light = rgb(242, 238, 252), soft = rgb(196, 188, 226);
    const int sz = 420, cy = 300;
    int tx = margin;
    if (!x.tid.empty()) { game_cover(s, margin, cy, sz, x.tid, x.title); tx = margin + sz + 64; }
    s.exact_colors(true);
    s.text(font_, margin, 80, clock_text(now), app::title, light);
    if (!x.title.empty()) s.text(font_, tx, cy + 40, x.title, app::title, light, 1920 - tx - margin);
    s.text(font_, tx, cy + (x.title.empty() ? 40 : 140), x.line, app::large, light, 1920 - tx - margin);
    if (!x.sub.empty()) s.text(font_, tx, cy + (x.title.empty() ? 110 : 210), x.sub, app::body, soft, 1920 - tx - margin);
    s.text(font_, margin, 1080 - 90, tr("N'importe quelle touche : retour"), app::small, soft);
    s.exact_colors(false);
}

// Messages du moteur que PS5 Center peut afficher (refus de ses routes) : dans les catalogues, traduits à l'affichage.
[[maybe_unused]] const char* const engine_messages[] = {N_("la fermeture douce est coupée (Dépannage)"), N_("ce titre n'est pas rangé dans /data/homebrew sous son numéro : la Boutique ne peut pas le gérer"), N_("déjà gérée par la Boutique"), N_("%s demande à jouer"), N_("%s demande à regarder"), N_("PS5 Center › Jouer à distance : Accepter ou Refuser"), N_("c'est la page de l'hôte : fermez-la sur son appareil"), N_("personne en attente : la page de jeu est fermée"), N_("Demande : %s veut regarder"), N_("Demande : %s veut jouer"), N_("%s veut regarder"), N_("%s veut jouer"), N_("%s regarde"), N_("%s joue"), N_("des amis jouent ou regardent sur cette PS5 : leur partie s'arrête"), N_("action manquante"), N_("plan inconnu"), N_("appli inconnue"), N_("une partie est en cours : fermez le jeu d'abord"), N_("automatisation inconnue"), N_("choisissez au moins un droit"), N_("choisissez une durée (0 : sans fin)"), N_("trop d'invitations en cours : attendez qu'elles expirent"), N_("liaison indisponible"), N_("action inconnue"), N_("mode repos désactivé : il peut planter une console débridée (redémarrer ou éteindre)"), N_("une copie est en cours"), N_("un envoi est en cours"), N_("un redémarrage ou un arrêt est déjà demandé"), N_("donnez un nom au plan"), N_("automatisation inconnue (reboot, update_self, update_peers)"), N_("choisissez quoi sauvegarder"), N_("choisissez au moins un jour"), N_("destination invalide"), N_("jeu inconnu"), N_("cet appareil n'est pas un ami"), N_("appareil inconnu"), N_("confirmation manquante"), N_("numéro de jeu invalide"), N_("le jeu est ouvert : fermez-le d'abord"), N_("jeu introuvable sur cette PS5"), N_("une désinstallation est déjà en cours"), N_("PS5 inconnue ou pas jumelée"), N_("adresse de cette PS5 introuvable"), N_("une mise à jour d'une autre PS5 est déjà en cours"), N_("Backup Center ne se désinstalle pas lui-même"), N_("PS5 Center ne se désinstalle pas d'ici"), N_("autre PS5 injoignable"), N_("écrivez un message"), N_("message trop long (80 caractères au plus)"), N_("un message vient de partir : attendez 10 secondes"), N_("lancer est coupé (Dépannage)"), N_("nos applis ne se lancent pas d'ici"), N_("un lancement est déjà en cours"), N_("la console a refusé de lancer ce jeu"), N_("jouer à distance est coupé (Dépannage)"), N_("le code PIN a 8 chiffres"), N_("choisissez un compte"), N_("une association est déjà en cours"), N_("compte introuvable sur cette PS5"), N_("ce compte n'est pas activé : activez-le d'abord (PSN ou hors ligne)"), N_("PS5 injoignable"), N_("adresse de la PS5 inconnue"), N_("association inconnue"), N_("le disque de la console n'a pas pu l'écrire"), N_("jouer dans la page est coupé (Dépannage)"), N_("associez d'abord PS5 Center à cette PS5 (code PIN)"), N_("le certificat n'a pas pu être fait"), N_("le port du jeu dans la page est occupé"), N_("choisissez : jouer ou regarder"), N_("choisissez une durée"), N_("5 invitations au plus : retirez-en une"), N_("invitation inconnue"), N_("un essai de session est déjà en cours"), N_("demandez 15 ou 30 minutes"), N_("une demande attend déjà un parent"), N_("4 demandes par jour au plus"), N_("demande inconnue ou déjà répondue"), N_("période inconnue"), N_("onionHEN introuvable sur cette PS5"), N_("copie de sûreté impossible : rien n'est changé"), N_("le fichier d'onionHEN n'a pas pu être écrit"), N_("%s est en cours pour ce jeu : attendre la fin, ou la mettre en pause et lancer ?"), N_("la tâche n'a pas pu être mise en pause"), N_("La copie de sa partie"), N_("La copie du jeu"), N_("La restauration"), N_("Le déplacement du jeu"), N_("L'opération sur l'image du jeu"), N_("La copie de fichiers"), N_("Une tâche")};

// ---- Paramètres ------------------------------------------------------------------------------------------------------
// Lot 77 : comme Backup Center, en 7 rubriques. Les réglages communs (langue, sons, mises à jour automatiques) sont
// ceux du moteur : changés ici, ils le sont aussi dans Backup Center. Ceux d'Affichage et de Comportement sont propres
// à PS5 Center (moteur : center_*). L'alimentation reste sur les cartes des consoles.

void Ui::save_sound(bool ui, bool music, int volume) {
    sound_ui_l_ = ui; music_l_ = music; volume_l_ = std::clamp(volume, 0, 100); sound_local_at_ = now_;
    pbc::Json b = pbc::Json::object();
    b.set("sound_ui", ui); b.set("music", music); b.set("volume", static_cast<std::int64_t>(volume_l_));
    model_.command("POST", "/api/v2/settings", b.dump(), [this](const std::string&) { model_.refresh_now(); });
}

// 3.2.61 (vu deux fois à la télé : « Lecture… » sans fin) : les règles des notifications, lues une fois, quel que soit le chemin
// vers la vue (↑ ↓ dans les rubriques, □ depuis Général, L2). Une réponse vide ou en erreur se relit au plus toutes les 5 s.
void Ui::notices_rules_load() {
    if (set_sec_ != sec_notices || set_notices_.is_object() || (notices_asked_at_ && now_ - notices_asked_at_ < 5000)) return;
    notices_asked_at_ = now_ ? now_ : 1;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/notices", "", [this, step, mu](const std::string&, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, j] { if (j.is_object() && j["rules"].is_object()) set_notices_ = j["rules"]; };
    });
}

// Une règle des notifications : envoyée, la réponse du moteur remplace ce qui est montré.
void Ui::notices_rule(const char* key, pbc::Json value) {
    pbc::Json b = pbc::Json::object();
    b.set(key, std::move(value));
    set_notices_.set(key, b[key]);  // tout de suite à l'écran
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/notices/rules", b.dump(), [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] { if (!e.empty()) toast(e); if (j.is_object() && j["rules"].is_object()) set_notices_ = j["rules"]; };
    });
}

// Un réglage du moteur (Affichage, Comportement, Mises à jour) : envoyé, puis relu.
void Ui::save_setting(const char* key, pbc::Json value) {
    pbc::Json b = pbc::Json::object();
    b.set(key, std::move(value));
    model_.command("POST", "/api/v2/settings", b.dump(), [this](const std::string& err) { if (!err.empty()) toast(err); model_.refresh_now(); });
}

// Nos applis (Mises à jour) : « Mettre à jour (x.y.z)… », la même fenêtre que sur la carte de cette PS5.
void Ui::update_app(bool center_app) {
    for (const auto& c : snap_->consoles)
        if (c.here) for (auto& a : sheet_actions(c)) if (a.label.find(center_app ? "PS5 Center" : "Backup Center") != std::string::npos && a.label.rfind(tr("Mettre à jour"), 0) == 0) { a.fn(); return; }
    toast(tr("À jour"));
}

int Ui::settings_rows() const {
    switch (set_sec_) {
    case sec_general: return 2;  // 3.2.63 : la langue (✕ : la liste), puis le thème — comme Backup Center
    case sec_sounds: return 3;
    case sec_display: return 9;  // C30 : + la barre d'infos en jeu ; 30/11 : + les réglages d'onionHEN
    case sec_behavior: return 2;
    case sec_notices: return 7;
    case sec_updates: return 6;
    case sec_network: return 2;
    case sec_vault: return 1;
    case sec_start: return 10;  // 2/12 : les 5 étapes, les 3 choses à savoir (l'ancien « Bienvenue »), la carte de l'Accueil, « Revoir l'écran de départ »
    case sec_switch: case sec_help: return 1;  // C26 : une ligne, qui ouvre l'écran
    default: return 0;
    }
}

// Paramètres › Réseau : Tailscale « à côté » (docs/ETUDE-tailscale-26-11.md, voie A). Une aide seulement : rien n'est
// installé ni lu sur la PS5 ; l'adresse et le réseau du salon viennent de /status (déjà lu).
void Ui::tailscale_help() {
    const std::string ip = snap_->welcome_address;
    const bool v4 = std::count(ip.begin(), ip.end(), '.') == 3;
    const std::string net = v4 ? ip.substr(0, ip.rfind('.')) + ".0/24" : std::string(tr("le réseau de la maison"));
    const std::string url = ip.empty() ? std::string(tr("l'adresse de PS5 Center")) : "http://" + ip + ":52372";
    open_dialog(tr("Accéder de partout avec Tailscale"), trf("Rien n'est installé sur la PS5 : Tailscale tourne sur un appareil de la maison, toujours allumé.\n1. Installez Tailscale sur un ordinateur, un NAS ou un routeur compatible.\n2. Activez-y le routeur de sous-réseau pour %s, puis approuvez-le dans la console d'administration de Tailscale.\n3. Installez Tailscale sur votre téléphone, avec le même compte.\n4. Hors de la maison, ouvrez %s.\nPS5 Center ne voit ni votre compte Tailscale ni ses clés. Entre deux maisons, utilisez plutôt « PS5 à distance ».", net.c_str(), url.c_str()), {{tr("Fermer"), nullptr}});
}

void Ui::input_settings(std::uint32_t k) {
    // 3.2.63 (propriétaire : « on ne voit pas qu'il y a une suite » dans Commencer, Appareils, Réseau) : ↓ sur la dernière carte
    // fait descendre la page jusqu'à la fin (le texte sous les cartes se lit) ; ↑, une autre carte ou une autre rubrique : non.
    struct TailWatch {
        Ui& u; int row0, sec0, zone0; std::uint32_t k;
        ~TailWatch() {
            const bool same = u.set_row_ == row0 && static_cast<int>(u.set_sec_) == sec0 && u.set_zone_ == zone0;
            if (same && u.set_zone_ == 1 && (k & key::down)) u.set_tail_ = true;
            else if (!same || (k & key::up)) u.set_tail_ = false;
        }
    } tail_watch{*this, set_row_, static_cast<int>(set_sec_), set_zone_, k};
    if (news_open_) {  // Nouveautés : ↑ ↓ d'un point à l'autre, ○ referme
        const pbc::Json& v = snap_->news["versions"][static_cast<std::size_t>(0)]["notes"];
        const int n = static_cast<int>((v[app::i18n::current().code].is_array() ? v[app::i18n::current().code] : v["fr"]).size());
        if (k & key::circle) news_open_ = false;
        if (k & key::down) news_top_ = std::min(std::max(0, n - 1), news_top_ + 1);
        if (k & key::up) news_top_ = std::max(0, news_top_ - 1);
        return;
    }
    if (k & key::square) { view_next(); return; }  // 1/12 : Général › Général, Sons, Notifications (3.2.63) : □ de l'un à l'autre (vues des Paramètres)
    const int rows = settings_rows();
    if (set_zone_ == 0) {
        if (k & key::circle) { settings_ = false; return; }
        if (k & key::down) set_sec_ = set_menu[std::min(set_menu_count - 1, set_menu_index(set_sec_) + 1)];
        if (k & key::up) set_sec_ = set_menu[std::max(0, set_menu_index(set_sec_) - 1)];
        if (k & (key::cross | key::right)) {
            if (rows) { set_zone_ = 1; set_row_ = 0; }
        }
        if (set_sec_ == sec_about) model_.credits_load();
        if (set_sec_ == sec_updates) model_.news_load();
        if (set_sec_ == sec_support) support_load();
        if (set_sec_ == sec_display && !set_overlay_.is_object()) {  // C30 : une lecture, à l'entrée de la rubrique
            set_overlay_ = pbc::Json::array();  // demandée (pas d'objet : « Lecture… »)
            auto step = pending_step_;
            auto mu = pending_mu_;
            model_.request("GET", "/api/v2/overlay", "", [this, step, mu](const std::string& e, const pbc::Json& j) {
                std::lock_guard<std::mutex> l(*mu);
                *step = [this, e, j] { set_overlay_ = e.empty() && j.is_object() ? j : pbc::Json::object(); };
            });
        }
        notices_rules_load();
        return;
    }
    if (k & key::circle) { set_zone_ = 0; return; }
    if (k & key::down) set_row_ = std::min(rows - 1, set_row_ + 1);
    if (k & key::up) set_row_ = std::max(0, set_row_ - 1);
    const bool change = (k & (key::cross | key::left | key::right)) != 0;
    const bool su = sound_local_at_ && now_ - sound_local_at_ < 3000 ? sound_ui_l_ : snap_->sound_ui;
    const bool mu = sound_local_at_ && now_ - sound_local_at_ < 3000 ? music_l_ : snap_->music;
    const int vo = sound_local_at_ && now_ - sound_local_at_ < 3000 ? volume_l_ : snap_->volume;
    switch (set_sec_) {
    case sec_general:
        if (set_row_ == 0 && (k & key::cross)) { open_language(); break; }  // 3.2.63 : la langue d'abord, comme Backup Center
        if (set_row_ == 1 && change) {  // le thème : appliqué tout de suite, gardé par le moteur (le même que Backup Center)
            const int n = app::theme::count(), at = (theme::current + ((k & key::left) ? n - 1 : 1)) % n;
            theme_seen_ = app::theme::at(at).id;
            theme_local_at_ = now_;
            theme::set(theme_seen_);
            save_setting("theme", theme_seen_);
        }
        break;
    case sec_sounds:
        if (set_row_ == 0 && change) save_sound(!su, mu, vo);
        if (set_row_ == 1 && change) save_sound(su, !mu, vo);
        if (set_row_ == 2 && (k & key::left)) save_sound(su, mu, vo - 10);
        if (set_row_ == 2 && (k & key::right)) save_sound(su, mu, vo + 10);
        break;
    case sec_display:
        if (!change) break;
        if (set_row_ == 0) save_setting("center_start_tab", std::string(snap_->start_tab == "games" ? "consoles" : "games"));
        if (set_row_ == 1) save_setting("center_show_offline", !snap_->show_offline);
        if (set_row_ == 2) save_setting("center_covers", !snap_->covers);
        if (set_row_ == 3) save_setting("center_compact", !snap_->compact);
        if (set_row_ == 4) { game_list_ = !game_list_; save_setting("center_games_list", game_list_); }
        if (set_row_ == 5) save_setting("center_showcase", static_cast<std::int64_t>(snap_->showcase_min == 0 ? 3 : snap_->showcase_min == 3 ? 10 : 0));  // jamais → 3 → 10 min
        if (set_row_ == 6 && (k & key::cross)) overlay_menu();  // C30
        if (set_row_ == 7 && (k & key::cross)) { settings_ = false; from_settings_ = true; onion_from_health_ = false; hub_open(Hub::onion); }  // 30/11
        if (set_row_ == 8 && (k & key::cross)) {  // 0.6.15 : barre lumineuse de la manette (essai, coupé par défaut)
            const int i = essai_index("lightbar");
            if (hub_features_["lightbar"].as_bool()) essai_post(i, false, "", nullptr); else essai_ask(i, nullptr);
        }
        break;
    case sec_behavior:
        if (!change) break;
        if (set_row_ == 0) save_setting("center_refresh", static_cast<std::int64_t>(snap_->refresh_s == 60 ? 15 : 60));
        if (set_row_ == 1) save_setting("center_task_toast", !snap_->task_toast);
        break;
    case sec_notices: {
        if (!set_notices_.is_object()) break;
        const pbc::Json& r = set_notices_;
        if (set_row_ == 0 && change) notices_rule("silent", !r["silent"].as_bool());
        if (set_row_ == 1 && change) notices_rule("quiet", !r["quiet"].as_bool());
        if ((set_row_ == 2 || set_row_ == 3) && (k & (key::left | key::right))) {
            const char* key2 = set_row_ == 2 ? "from" : "to";
            notices_rule(key2, static_cast<std::int64_t>((r[key2].as_int(set_row_ == 2 ? 22 : 8) + ((k & key::left) ? 23 : 1)) % 24));
        }
        if (set_row_ == 4 && change) notices_rule("grave", !r["grave"].as_bool(true));
        if (set_row_ == 5 && change) notices_rule("in_game", !r["in_game"].as_bool(true));
        if (set_row_ == 6 && (k & key::cross)) home_unhide_all();  // 29/11
        break;
    }
    case sec_updates:
        if (set_row_ <= 1 && (k & key::cross)) update_app(set_row_ == 0);
        if (set_row_ == 2 && (k & key::cross)) {  // Backup Center et PS5 Center
            model_.command("POST", "/api/v2/update/check", "{}", [this](const std::string&) { model_.refresh_now(); });
            toast(tr("Recherche des mises à jour…"));
        }
        if (set_row_ == 3 && change) save_setting("update_auto_check", !snap_->update_auto_check);
        if (set_row_ == 4 && change) save_setting("update_auto_install", !snap_->update_auto_install);
        if (set_row_ == 5 && (k & key::cross)) { model_.news_load(); news_open_ = true; news_top_ = 0; }
        break;
    case sec_network:
        if (set_row_ == 0 && (k & key::cross)) {
            model_.diagnose("here");  // « Tester les ports » : /network/test, à la demande
            toast(tr("Test en cours…"));
        }
        if (set_row_ == 1 && (k & key::cross)) tailscale_help();
        break;
    case sec_vault:
        if (k & key::cross) vault_->open();
        break;
    case sec_start:  // 2/12 : chaque carte ouvre son écran (✕ Voir) ; rien n'est fait sans vous
        if (!(k & key::cross)) break;
        if (set_row_ < 5) start_go(set_row_);
        else if (set_row_ == 5) { close_overlays(); go_tab(consoles); }   // Toutes vos PS5 : la Maison
        else if (set_row_ == 6) start_go(1);                              // Aussi sur votre téléphone : le code QR et le code
        else if (set_row_ == 7) start_go(3);                              // Amis et automatisations : l'onglet Amis
        else if (set_row_ == 9) open_first(true);                         // 2/12 : Revoir l'écran de départ
        else if (snap_->start_off) { save_setting("center_start_off", false); toast(tr("La carte revient sur l'Accueil")); }
        else { save_setting("center_start_off", true); toast(tr("Retrouvez-la dans Paramètres › Commencer")); }
        break;
    case sec_switch: case sec_help:  // l'écran lui-même ; ○ ramène aux Paramètres
        if (k & key::cross) { settings_ = false; from_settings_ = true; hub_open(set_sec_ == sec_switch ? Hub::switches : Hub::help); }
        break;
    default: break;
    }
}

void Ui::draw_settings(Surface& s) {
    draw_title(s, tr("Paramètres"), tr("Langue, thème, liaison et le reste."));  // E16 (C25)
    const int y0 = 236, lw = 420;
    const int at = set_menu_index(set_sec_);
    namespace win = app::win;
    const auto& P = window_palette();
    for (int i = 0; i < set_menu_count; ++i)  // 11 entrées (E15 ; 1/12 Notifications et Sons dans Général) : au-dessus de l'aide du bas
        win::rubric(s, font_, margin, y0 + i * 56, lw, tr(set_names[set_menu[i]]), i == at, set_zone_ == 0 && i == at, P);  // 2/12 : la pastille commune
    const int x = margin + lw + 64, w = 1920 - margin - x;
    if (news_open_) { draw_news(s, x, y0, w); return; }
    // 2/12 : la page défile pour garder la carte choisie au-dessus de l'aide du bas (défaut vu à la télé : « Barre d'infos en
    // jeu » passait dessous) ; rien n'est dessiné sous la ligne win::page_bottom.
    if (set_zone_ == 0) set_scroll_ = 0;
    int focus_top = 0, focus_bot = 0;
    // 3.2.57 (vu sur la vraie télé) : l'en-tête reste en place (le titre, et pour Commencer « N étapes sur M ») ; seules les
    // cartes défilent, dans la zone en dessous : jamais une ligne coupée sous le titre.
    s.text(font_, x, y0 + 2, tr(set_heads[set_sec_]), app::small, col::light);
    int top = y0 + 40;
    if (set_sec_ == sec_start) {
        int done = 0;
        const auto st0 = start_list();
        for (const auto& e : st0) done += e.second ? 1 : 0;
        top += para(s, x, top, trf("%d étapes sur %d", done, static_cast<int>(st0.size())) + " · " + tr("Chaque étape ouvre son écran. Rien n'est fait sans vous."), app::small, col::muted, w, 2) + 14;
    }
    s.push_clip(x - 24, top - 12, w + 48, win::page_bottom - (top - 12));
    int y = top - set_scroll_;
    auto row = [&](int r, const std::string& label, const std::string& line, const std::string& value, std::uint32_t vc, const std::string& mark = std::string(), std::uint32_t mc = 0, int lines = 2) {
        const bool f = set_zone_ == 1 && r == set_row_;
        if (f) focus_top = y;
        win::setting(s, font_, x, y, w, f, P, label, line, value, vc, mark, mc, lines);
        if (f) focus_bot = y - 14;
    };
    auto yes = [&](bool on) { return std::string(on ? tr("Oui") : tr("Non")); };
    const bool local = sound_local_at_ && now_ - sound_local_at_ < 3000;
    const bool su = local ? sound_ui_l_ : snap_->sound_ui, mu = local ? music_l_ : snap_->music;
    const int vo = local ? volume_l_ : snap_->volume;
    switch (set_sec_) {
    case sec_general: {
        {   // 3.2.63 : la langue d'abord (✕ : la liste), le même texte que Backup Center
            const app::i18n::Language* sys = app::i18n::find(app::i18n::system_code());
            const app::i18n::Language* chosen = app::i18n::find(app::i18n::setting());
            auto shown = [](const app::i18n::Language* l) { return !l ? std::string("English") : l->tv_ok ? app::i18n::label(*l) : l->english; };
            row(0, tr("Langue"), "", app::i18n::setting() == "auto" || !chosen ? trf("Automatique (%s)", shown(sys).c_str()) : shown(chosen), col::text);
        }
        {   // 2/12 (propriétaire : « la partie thème, je l'amènerai aussi dans PS5 Center ») : les vignettes de Backup Center, accent violet
            const bool f = set_zone_ == 1 && set_row_ == 1;
            const int th_h = 264;  // 3.2.60 : les noms des thèmes sur deux lignes au plus
            if (f) focus_top = y;
            card(s, x, y, w, th_h, f);
            s.text(font_, x + 30, y + 22, tr("Thème"), app::body, col::text);
            const std::string name = std::string("←  ") + tr(app::theme::at(theme::current).name) + "  →";
            s.text(font_, x + w - 30 - Surface::measure(name, app::body), y + 22, name, app::body, col::text);
            win::themes(s, font_, x, y + 72, w, theme::current, true, P);
            y += th_h + 14;
            if (f) focus_bot = y - 14;
        }
        break;
    }
    case sec_sounds:
        row(0, tr("Sons de l'interface"), tr("clics, déplacements, fin d'une tâche"), su ? tr("Activés") : tr("Coupés"), su ? col::ok : col::muted);
        row(1, tr("Musique d'ambiance"), tr("coupée par défaut, comme dans Backup Center"), mu ? tr("Activée") : tr("Coupée"), mu ? col::ok : col::muted);
        row(2, tr("Volume"), "", "←  " + std::to_string(vo) + " %  →", col::text);
        break;
    case sec_display:
        row(0, tr("Onglet à l'ouverture"), "", snap_->start_tab == "games" ? tr("Jeux") : tr("Accueil"), col::text);
        row(1, tr("Consoles éteintes"), tr("sur la page Maison"), snap_->show_offline ? tr("Affichées") : tr("Masquées"), snap_->show_offline ? col::ok : col::muted);
        row(2, tr("Jaquettes dans les listes"), tr("Jeux, Bibliothèque, Temps de jeu"), snap_->covers ? tr("Affichées") : tr("Masquées"), snap_->covers ? col::ok : col::muted);
        row(3, tr("Listes"), tr("compactes : plus de lignes à l'écran"), snap_->compact ? tr("Compactes") : tr("Normales"), col::text);
        row(4, tr("Onglet Jeux"), tr("grille de jaquettes ou liste"), game_list_ ? tr("Liste") : tr("Grille"), col::text);
        row(5, tr("Vitrine"), tr("l'heure et ce qui se joue, quand personne ne touche la manette"), snap_->showcase_min == 0 ? std::string(tr("Jamais")) : trf("après %d min", snap_->showcase_min), snap_->showcase_min ? col::ok : col::muted);
        row(6, tr("Barre d'infos en jeu"), tr("images par seconde et chaleur, par PrefBar ou onionHEN s'ils sont installés"), set_overlay_.is_object() ? "›" : tr("Lecture…"), col::text);  // C30
        row(7, tr("Réglages d'onionHEN"), tr("ventilateurs, barre en jeu, raccourcis, écran d'accueil"), "›", col::text);  // 30/11
        row(8, tr("Barre lumineuse"), tr("La barre de la manette prend la couleur de PS5 Center tant que l'appli est ouverte, puis reprend la sienne."),
            !hub_features_.is_object() ? std::string(tr("Lecture…")) : hub_features_["lightbar"].as_bool() ? std::string(tr("activée")) : std::string(tr("désactivée")), hub_features_["lightbar"].as_bool() ? col::ok : col::muted);  // 0.6.15 (essai)
        break;
    case sec_start: {  // 2/12 : comme Backup Center, une carte par étape (✓ ou •, titre, aide, état), puis l'ancien « Bienvenue »
        const auto st = start_list();
        s.text(font_, x, y, app::win::upper(tr("Les étapes"), app::i18n::current().code == "tr"), app::small, col::light, w);
        y += 40;
        for (int i = 0; i < static_cast<int>(st.size()); ++i) {
            const bool ok = st[static_cast<std::size_t>(i)].second, f = set_zone_ == 1 && set_row_ == i;
            if (f) focus_top = y;
            win::step(s, font_, x, y, w, f, P, ok ? "✓" : "•", ok ? col::ok : col::accent, tr(st[static_cast<std::size_t>(i)].first), ok ? tr("fait") : tr("à faire"), ok ? col::ok : col::warn, start_why(i), tr("Voir"));
            if (f) focus_bot = y - 14;
        }
        y += 10;
        s.text(font_, x, y, app::win::upper(tr("Bienvenue dans PS5 Center"), app::i18n::current().code == "tr"), app::small, col::light, w);
        y += 40;
        const std::string addr = snap_->welcome_address.empty() ? std::string(tr("adresse de cette PS5")) : snap_->welcome_address;
        row(5, tr("Toutes vos PS5, réunies"), tr("Leur état, leurs jeux, leurs mises à jour et ce qui tourne, sur une seule page. Les sauvegardes restent dans Backup Center."), "›", col::text, "", 0, 4);
        row(6, tr("Aussi sur votre téléphone"), trf("PS5 Center : http://%s:52372 · Backup Center : http://%s:52370. La première fois, entrez ce code : %s (aussi dans Paramètres › Réseau).", addr.c_str(), addr.c_str(), pair_code().empty() ? "—" : pair_code().c_str()), "›", col::text, "", 0, 4);
        row(7, tr("Amis et automatisations"), tr("L'onglet Amis donne des droits limités à la console d'un ami, jusqu'à une date. Dans la fiche de cette PS5, Automatisations : les tâches de la nuit, désactivées tant que vous ne les activez pas."), "›", col::text, "", 0, 4);
        row(8, snap_->start_off ? tr("Remettre la carte sur l'Accueil") : tr("Ne plus afficher sur l'Accueil"), "", "", col::text);
        row(9, tr("Revoir l'écran de départ"), tr("Les quatre écrans du premier lancement : langue, l'essentiel, l'appli sœur, le téléphone."), "›", col::text);
        break;
    }
    case sec_switch:
        row(0, tr("Ouvrir Switch"), tr("les Switch enregistrées, « Configurer pour jouer à distance », Akira"), "›", col::text);
        break;
    case sec_help:
        row(0, tr("Ouvrir Dépannage"), tr("vérifications, fonctions d'essai, rapport"), "›", col::text);
        break;
    case sec_vault:
        row(0, tr("Coffre…"), tr("Un mot de passe, et vos connexions reviennent après une réinitialisation."), "›", col::text);
        for (const char* t : {tr("Un fichier chiffré, sur une clé USB, un NAS ou une autre de vos PS5."), tr("Dedans : NAS, Switch, nuages, PS5 jumelées, appareils associés, plans et réglages."),
                              tr("Il suit vos changements de lui-même ; la sauvegarde complète l'emporte avec elle."), tr("Le mot de passe se tape ici, à la télé : il ne passe jamais par le réseau.")})
            y += para(s, x, y + 10, t, app::small, col::muted, w, 2) + 4;
        break;
    case sec_behavior:
        row(0, tr("Relire les consoles"), tr("toutes les 60 s : moins d'appels sur le réseau"), snap_->refresh_s == 60 ? tr("Toutes les 60 s") : tr("Toutes les 15 s"), col::text);
        row(1, tr("Message à la fin d'une tâche"), tr("une copie, une installation… de cette PS5"), yes(snap_->task_toast), snap_->task_toast ? col::ok : col::muted);
        para(s, x, y + 10, tr("Une confirmation est toujours demandée avant d'agir sur une console."), app::small, col::muted, w, 2);
        break;
    case sec_notices: {
        notices_rules_load();  // 3.2.61 : aussi quand on y arrive par □ (Général › Notifications), qui ne passait pas par la lecture
        const pbc::Json& r = set_notices_;
        if (!r.is_object()) { s.text(font_, x, y, tr("Lecture…"), app::small, col::muted); break; }
        char hh[16];
        auto hour = [&hh](std::int64_t h) { std::snprintf(hh, sizeof hh, "%02d h", static_cast<int>(h)); return std::string(hh); };
        row(0, tr("Silencieux"), tr("rien ne s'affiche à la télé ; tout reste dans l'historique"), yes(r["silent"].as_bool()), r["silent"].as_bool() ? col::ok : col::muted);
        row(1, tr("Heures calmes"), tr("rien ne s'affiche entre ces deux heures"), yes(r["quiet"].as_bool()), r["quiet"].as_bool() ? col::ok : col::muted);
        row(2, tr("Début"), "", "←  " + hour(r["from"].as_int(22)) + "  →", col::text);
        row(3, tr("Fin"), "", "←  " + hour(r["to"].as_int(8)) + "  →", col::text);
        row(4, tr("Alertes graves"), tr("disque plein, tâche échouée, chaleur, sauvegarde incomplète"), r["grave"].as_bool(true) ? tr("Toujours") : tr("Comme les autres"), r["grave"].as_bool(true) ? col::ok : col::muted);
        row(5, tr("Pendant une partie"), "", r["in_game"].as_bool(true) ? tr("Affichées") : tr("Masquées"), col::text);
        row(6, tr("Remettre les tuiles masquées"), trf("Accueil : %d masquée(s) jusqu'au prochain changement", static_cast<int>(snap_->home_hidden.size())), "›", col::text);  // 29/11
        break;
    }
    case sec_updates: {
        for (int r = 0; r < 2; ++r) {
            const char* tid = r ? pbc::kBackupCenterTid : pbc::kPs5CenterTid;
            const pbc::Json& su2 = snap_->apps_suite[tid];
            const std::string ver = su2["version"].as_string(), avail = su2["update"]["available"].as_string();
            const bool newer = su2["installed"].as_bool() && !avail.empty() && compare_versions(avail, ver) > 0;
            row(r, r ? "Backup Center" : "PS5 Center", !su2["installed"].as_bool() && su2.is_object() ? std::string(tr("pas installé")) : newer ? trf("%s · %s disponible", ver.c_str(), avail.c_str()) : ver,
                newer ? tr("à mettre à jour") : su2["installed"].as_bool() ? tr("à jour") : "", newer ? col::warn : col::ok);
        }
        row(2, tr("Rechercher des mises à jour"), "", "", col::text);
        row(3, tr("Rechercher automatiquement"), "", yes(snap_->update_auto_check), snap_->update_auto_check ? col::ok : col::muted);
        row(4, tr("Installer automatiquement"), tr("jamais pendant une partie ni une copie"), yes(snap_->update_auto_install), snap_->update_auto_install ? col::ok : col::muted);
        const std::string nv = snap_->news["versions"][static_cast<std::size_t>(0)]["version"].as_string();
        row(5, tr("Nouveautés"), "", nv.empty() ? std::string() : trf("Version %s", nv.c_str()), col::text);
        break;
    }
    case sec_network: {
        row(0, tr("Tester les ports"), "TCP 52370 · TCP 52372 · UDP 52371", "", col::text);
        row(1, tr("Accéder de partout (Tailscale)"), tr("une aide : rien n'est installé sur la PS5"), "", col::text);
        const bool ready = snap_->diag_loaded && snap_->diag_of == "here";
        if (ready) for (const auto& pt : snap_->diag["ports"].items()) {
            const std::string st = pt["state"].as_string();
            const std::string what = pt["what"].as_string() == "web" ? std::string(tr("Page web et liaison")) : pt["what"].as_string() == "center" ? std::string("PS5 Center")
                                   : pt["what"].as_string() == "discovery" ? std::string(tr("Découverte")) : pt["what"].as_string() == "wan" ? std::string(tr("PS5 à distance")) : std::string("BitTorrent");
            s.text(font_, x + 30, y, what + " · " + pt["proto"].as_string() + " " + std::to_string(pt["port"].as_int()), app::body, col::text, w - 360);
            const std::string v = st == "open" ? std::string(tr("répond")) : st == "closed" ? std::string(tr("ne répond pas")) : std::string(tr("désactivée"));
            s.text(font_, x + w - 30 - Surface::measure(v, app::body), y, v, app::body, st == "open" ? col::ok : st == "closed" ? col::bad : col::muted);
            y += 50;
        }
        if (!pair_code().empty()) { s.text(font_, x, y + 10, trf("Associer un téléphone : code %s", pair_code().c_str()), app::body, col::text, w); y += 56; }
        if (!snap_->welcome_address.empty()) s.text(font_, x, y + 10, trf("Adresse de cette PS5 : %s", snap_->welcome_address.c_str()), app::small, col::muted);
        break;
    }
    case sec_support: {  // E5 (C25) : comme Backup Center › Soutenir le projet (mêmes liens et codes, /api/v2/support)
        s.text(font_, x, y, tr("Merci d'utiliser PS5 Center"), app::large, col::text, w);
        y += 70;
        y += para(s, x, y, tr("L'appli est gratuite et le restera : rien n'est bloqué, tout le monde a les mêmes fonctions et les mêmes mises à jour. Elle est faite par un développeur indépendant, sur son temps libre et ses propres consoles. Si elle a déjà sauvé une de vos parties, un petit coup de pouce aide à payer les consoles de test, les disques et les outils. Merci, vraiment."), app::small, col::muted, w, 5) + 20;
        std::vector<const pbc::Json*> all;
        for (const auto& l : support_["links"].items()) all.push_back(&l);
        for (const auto& c : support_["crypto"].items()) all.push_back(&c);
        const int n = static_cast<int>(all.size()), gap = 16;
        if (!n) { s.text(font_, x, y, support_.is_object() ? tr("Bientôt.") : tr("Lecture…"), app::small, col::muted); break; }
        const int cw = (w - gap * (n - 1)) / n, qs = std::min(cw - 32, 300);
        for (int i = 0; i < n; ++i) {
            const pbc::Json& it = *all[static_cast<std::size_t>(i)];
            const int cx = x + i * (cw + gap);
            const bool link = it.has("name");
            card(s, cx, y, cw, qs + 150, false);
            const pbc::Json& q = it["qr"];
            if (const int m = static_cast<int>(q.size()); m > 0) {  // noir sur blanc, comme le code de Dépannage
                const double cell = qs / (m + 4.0);
                s.rect(cx + 16, y + 16, qs, qs, rgb(255, 255, 255), 10);
                for (int r0 = 0; r0 < m; ++r0) {
                    const std::string line = q[static_cast<std::size_t>(r0)].as_string();
                    for (int c0 = 0; c0 < m && c0 < static_cast<int>(line.size()); ++c0)
                        if (line[static_cast<std::size_t>(c0)] == '1') s.rect(cx + 16 + static_cast<int>((c0 + 2) * cell), y + 16 + static_cast<int>((r0 + 2) * cell), static_cast<int>((c0 + 3) * cell) - static_cast<int>((c0 + 2) * cell), static_cast<int>((r0 + 3) * cell) - static_cast<int>((r0 + 2) * cell), rgb(10, 8, 24));
                }
            } else s.text(font_, cx + 16, y + 16 + qs / 2 - 14, tr("bientôt"), app::small, col::warn, cw - 32);
            s.text(font_, cx + 16, y + qs + 28, link ? std::string(tr(it["name"].as_string().c_str())) : it["coin"].as_string(), app::body, col::text, cw - 32);
            s.text(font_, cx + 16, y + qs + 70, link ? std::string(tr(it["detail"].as_string().c_str())) : it["network"].as_string(), app::small, link ? col::muted : col::light, cw - 32);
        }
        y += qs + 168;
        if (!support_["crypto"].items().empty()) s.text(font_, x, y, tr("Crypto : envoyez uniquement sur le réseau indiqué sous chaque code, sinon l'envoi est perdu."), app::small, col::warn, w);
        break;
    }
    case sec_about: {
        std::string bc;
        for (const auto& c : snap_->consoles) if (c.here) bc = c.bc_app;
        std::string pcv = snap_->apps_suite[pbc::kPs5CenterTid]["version"].as_string();  // aperçu Mac : la version installée
#ifdef CENTER_VERSION
        pcv = CENTER_VERSION;
#endif
        s.text(font_, x, y, trf("PS5 Center %s", pcv.c_str()), app::large, col::text);
        s.text(font_, x, y + 56, trf("Moteur %s", snap_->version.c_str()) + (bc.empty() ? std::string() : " · Backup Center " + bc), app::body, col::muted, w);
        s.text(font_, x, y + 100, trf("Licence : %s", "AGPL-3.0-or-later"), app::small, col::muted, w);  // 0.6.13 : PS5 Center reprend du code de chiaki-ng (AGPL)
        y += 156;
        s.text(font_, x, y, tr("CRÉDITS"), app::small, col::light);
        y += 40;
        int shown = 0;
        for (const auto& c : snap_->credits["used"].items()) {
            if (y > 940) break;
            s.text(font_, x, y, c["name"].as_string() + " · " + c["license"].as_string(), app::small, col::text, w);
            y += 36; ++shown;
        }
        if (!shown) s.text(font_, x, y, tr("Lecture…"), app::small, col::muted);
        break;
    }
    default: break;
    }
    const int content_end = y;  // 3.2.63 : le bas de ce qui est dessiné (la page défile jusque-là)
    s.pop_clip();
    if (set_zone_ == 1 && set_tail_ && focus_bot > focus_top && content_end > focus_bot)  // 3.2.63 : jusqu'à la fin de la page
        focus_bot = std::min(content_end + 16, focus_top + (win::page_bottom - 8 - top));
    if (set_zone_ == 1 && focus_bot > focus_top) {  // la carte choisie toujours entière, entre le haut de la page et l'aide du bas
        int to = set_scroll_;
        if (focus_bot > win::page_bottom - 8) to += focus_bot - (win::page_bottom - 8);
        if (focus_top < top) to -= top - focus_top;
        to = std::max(0, to);
        if (to != set_scroll_) { set_scroll_ = to; settings_redraw_ = true; }
    }
    // 3.2.63 : une flèche quand la page a une suite (▼) ou un début caché (▲), à droite des cartes.
    if (set_scroll_ > 0) s.text(font_, x + w + 4, top, "\xE2\x96\xB2", app::small, col::muted);
    if (content_end > win::page_bottom) s.text(font_, x + w + 4, win::page_bottom - 40, "\xE2\x96\xBC", app::small, col::muted);
    const bool ns = in_general(set_sec_);  // 1/12 : □ d'un onglet de Général à l'autre
    if (ns) draw_footer(s, {{0, set_zone_ == 0 ? tr("Ouvrir") : set_sec_ == sec_general && set_row_ == 0 ? tr("Choisir") : tr("Changer")}, {2, hub_next_name()}, {1, tr("Retour")}});
    else if (set_zone_ == 0) draw_footer(s, {{0, tr("Ouvrir")}, {1, tr("Retour")}});
    else if (set_sec_ == sec_network) draw_footer(s, {{0, set_row_ == 0 ? tr("Tester les ports") : tr("Ouvrir")}, {1, tr("Retour")}});
    else if (set_sec_ == sec_general && set_row_ == 0) draw_footer(s, {{0, tr("Choisir")}, {1, tr("Retour")}});
    else if (set_sec_ == sec_start) draw_footer(s, {{0, set_row_ != 8 ? tr("Voir") : tr("Changer")}, {1, tr("Retour")}});  // 2/12 : comme Backup Center
    else if (set_sec_ == sec_vault || set_sec_ == sec_switch || set_sec_ == sec_help) draw_footer(s, {{0, tr("Ouvrir")}, {1, tr("Retour")}});
    else if (set_sec_ == sec_updates && set_row_ != 3 && set_row_ != 4) draw_footer(s, {{0, tr("Ouvrir")}, {1, tr("Retour")}});
    else draw_footer(s, {{0, tr("Changer")}, {1, tr("Retour")}});
}

// Nouveautés de PS5 Center (/center/nouveautes.json, depuis nos docs NOUVEAUTES) : la version la plus récente, dans la
// langue affichée (sinon en français). ↑ ↓ font défiler point par point.
void Ui::draw_news(Surface& s, int x, int y0, int w) {
    const pbc::Json& v0 = snap_->news["versions"][static_cast<std::size_t>(0)];
    const std::string ver = v0["version"].as_string();
    s.text(font_, x, y0 + 2, ver.empty() ? std::string(tr("NOUVEAUTÉS")) : std::string(tr("NOUVEAUTÉS")) + " · " + trf("Version %s", ver.c_str()), app::small, col::light);
    const pbc::Json& notes = v0["notes"][app::i18n::current().code].is_array() ? v0["notes"][app::i18n::current().code] : v0["notes"]["fr"];
    int y = y0 + 44;
    if (!notes.size()) s.text(font_, x, y, tr("Lecture…"), app::small, col::muted);
    for (int i = std::clamp(news_top_, 0, std::max(0, static_cast<int>(notes.size()) - 1)); i < static_cast<int>(notes.size()); ++i) {
        const pbc::Json& p = notes[static_cast<std::size_t>(i)];
        if (y > 860) break;
        if (!p["title"].as_string().empty()) { s.text(font_, x, y, p["title"].as_string(), app::body, col::text, w); y += 46; }
        y += para(s, x, y, p["text"].as_string(), app::small, rgb(214, 206, 236), w, 4) + 26;
    }
    draw_footer(s, {{-1, "↑ ↓"}, {1, tr("Retour")}});
}

// 1/12 (le propriétaire : « je n'ai pas le pop-up des mises à jour ») ; 2/12 : « Le pop-up d'installation de Quoi de neuf, il
// faut qu'on l'ait dans PS5 Center aussi » : la même fenêtre que Backup Center (window_kit.hpp), en violet. Au premier
// lancement d'une version : les versions plus récentes que la dernière vue, jusqu'à celle-ci (trois au plus), avec leur date
// et le type de chaque point (nouveautes.json, dans la langue de l'appli), une seule fois par version (réglage
// « center_seen_version », télé ou web : le premier qui la montre). Une console neuve (pas encore « Bienvenue ») : marquée
// vue sans rien montrer. Rien sur l'aperçu Mac (pas de numéro de version).
namespace {
// « 0.6.1 » après « 0.5.9 » ? (nombres séparés par des points ; un vide vient avant tout)
bool version_after(const std::string& a, const std::string& b) {
    std::size_t i = 0, j = 0;
    while (i < a.size() || j < b.size()) {
        long x = 0, y = 0;
        while (i < a.size() && a[i] != '.') x = x * 10 + (a[i] >= '0' && a[i] <= '9' ? a[i] - '0' : 0), ++i;
        while (j < b.size() && b[j] != '.') y = y * 10 + (b[j] >= '0' && b[j] <= '9' ? b[j] - '0' : 0), ++j;
        if (x != y) return x > y;
        ++i; ++j;
    }
    return false;
}
}  // namespace

// 3.2.57 (vu sur la vraie télé) : après une installation, l'appli ouverte restait l'ancienne. Le moteur, prié de la relancer
// (/update/relaunch-app), attend qu'elle se ferme d'elle-même, puis la lance : déjà ouverte, elle n'était que ramenée au
// premier plan, avec l'ancien code. Comme Backup Center pour lui-même : la télé voit que la version installée (le disque, par
// /apps/suite, déjà lue) est plus récente que celle qui tourne, et propose de rouvrir ; « Rouvrir maintenant » demande au
// moteur de la relancer, puis l'appli se ferme elle-même. Une fois par version, jamais par-dessus une autre fenêtre ; une
// partie ne peut pas être au premier plan pendant que PS5 Center l'est, et elle n'est jamais touchée.
void Ui::reopen_tick() {
#ifdef CENTER_VERSION
    if (!snap_->connected || dialog_ || settings_ || kb_open_ || showcase_) return;
    const std::string inst = snap_->apps_suite[pbc::kPs5CenterTid]["version"].as_string();
    if (inst.empty() || inst == reopen_asked_ || !version_after(inst, CENTER_VERSION)) return;
    reopen_asked_ = inst;
    open_dialog(trf("PS5 Center %s est prête", inst.c_str()), trf("L'appli ouverte est encore en %s : rouvrez-la pour voir les nouveautés (environ 5 s). Le jeu en cours n'est pas touché.", CENTER_VERSION),
                {{tr("Plus tard"), nullptr},
                 {tr("Rouvrir maintenant"), [this] {
                      pbc::Json b = pbc::Json::object();
                      b.set("delay", static_cast<std::int64_t>(1));
                      b.set("title_id", pbc::kPs5CenterTid);
                      model_.command("POST", "/api/v2/update/relaunch-app", b.dump(), [this](const std::string& e) {
                          if (e.empty()) exit_ = true;  // l'appli se ferme ; le moteur la rouvre dès qu'elle a disparu
                          else { std::lock_guard<std::mutex> l(*pending_mu_); *pending_toast_ = e; }
                      });
                  }}});
#endif
}

void Ui::whats_new_tick() {
#ifdef CENTER_VERSION
    if (!snap_->connected || !snap_->settings_loaded || snap_->too_old()) return;
    const std::string me = CENTER_VERSION;
    if (snap_->seen_version == me) { whats_new_done_ = true; return; }
    if (!snap_->welcome_seen) { whats_new_done_ = true; model_.set_seen_version(me); return; }  // console neuve : « Bienvenue » d'abord
    if (dialog_ || settings_ || welcome_on()) return;  // jamais par-dessus une autre fenêtre
    if (!snap_->news.is_object()) { if (!whats_new_asked_) { whats_new_asked_ = true; model_.news_load(); } return; }  // lu une fois
    whats_new_done_ = true;
    const std::string seen = snap_->seen_version;
    model_.set_seen_version(me);
    const std::string code = app::i18n::current().code;
    // « Titre : texte », avec les deux-points de la langue.
    const char* colon = code.rfind("fr", 0) == 0 ? " : " : code.rfind("zh", 0) == 0 || code == "ja" ? "\xEF\xBC\x9A" : ": ";
    std::vector<NewsEntry> list;
    for (const auto& v : snap_->news["versions"].items()) {
        const std::string ver = v["version"].as_string();
        if (version_after(ver, me) || (seen.empty() ? ver != me : !version_after(ver, seen))) continue;
        const pbc::Json& notes = v["notes"][code].is_array() ? v["notes"][code] : v["notes"]["fr"];
        NewsEntry e;
        e.version = ver;
        e.date = v["date"].as_string();
        for (std::size_t i = 0; i < notes.size(); ++i) {
            const pbc::Json& n = notes[i];
            const std::string title = n["title"].as_string(), text = n["text"].as_string();
            if (title.empty() && text.empty()) continue;
            const std::string kind = !n["kind"].as_string().empty() ? n["kind"].as_string() : v["notes"]["fr"][i]["kind"].as_string();
            std::string item = title.empty() ? text : text.empty() ? title : title + colon + text;
            (kind == "added" ? e.added : kind == "fixed" ? e.fixed : e.improved).push_back(std::move(item));
        }
        if (!e.added.empty() || !e.improved.empty() || !e.fixed.empty()) list.push_back(std::move(e));
        if (list.size() == 3) break;  // les plus récentes d'abord (nouveautes.json est rangé ainsi)
    }
    if (list.empty()) return;
    open_dialog(tr("Quoi de neuf"), "", {{tr("Compris"), nullptr}}, true);
    dialog_->news = std::move(list);
#else
    whats_new_done_ = true; (void)whats_new_asked_;  // aperçu Mac : pas de numéro de version, rien à montrer
#endif
}

// ---- Première ouverture -------------------------------------------------------------------------------------------
// ---- 2/12 : l'écran de départ commun aux deux applis -------------------------------------------------------------------
// Seulement si le moteur est né sans réglage (première installation) ; après une mise à jour, c'est « Quoi de neuf ». Il se
// pose sur l'Accueil : une étape qui mène ailleurs (Maison, Santé, Paramètres) le laisse attendre, il revient au retour.
bool Ui::first_shown() const {
    return first_on_ && !first_list_.empty() && tab_ == home && hub_ == Hub::none && !settings_ && !sheet_ && !dep_ && !sess_ && !menus_open_ && !showcase_ && !watch_ && !engine_wait();
}

void Ui::first_tick() {
    if (first_asked_ || !snap_->connected || snap_->too_old() || !snap_->settings_loaded) return;
    first_asked_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/start/screen?app=PPSA99951&look=1", "", [this, step, mu](const std::string& e, const pbc::Json& j) {
        if (!e.empty() || !j.is_object() || !j["open"].as_bool()) return;  // moteur d'avant, ou rien à montrer
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, j] {  // sur le fil de l'écran
            first_ = j;
            first_list_.clear();
            for (const auto& x : j["left"].items()) first_list_.push_back(x.as_string());
            open_first(false);
        };
    });
}

void Ui::open_first(bool review) {
    if (review) first_list_ = {"welcome", "essentials", "sister", "phone"};
    if (first_list_.empty()) return;
    first_review_ = review;
    first_on_ = true;
    first_i_ = first_row_ = 0;
    first_auto_ = review ? snap_->update_auto_install : true;  // 2/12 (propriétaire) : activé par défaut, décochable
    if (review) { close_overlays(); go_tab(home); }
}

// Un écran passé (« Plus tard » compris) : noté dans le moteur pour les deux applis ; sa tuile reste dans Commencer.
void Ui::first_next() {
    const std::string id = first_list_[static_cast<std::size_t>(first_i_)];
    if (id == "sister") model_.command("POST", "/api/v2/settings", std::string("{\"update_auto_install\":") + (first_auto_ ? "true" : "false") + "}");
    if (!first_review_) {
        pbc::Json b = pbc::Json::object();
        b.set("app", pbc::kPs5CenterTid);
        b.set("seen", id);
        model_.command("POST", "/api/v2/start/screen", b.dump());
    }
    first_row_ = 0;
    if (++first_i_ >= static_cast<int>(first_list_.size())) { first_on_ = false; first_i_ = 0; model_.refresh_now(); }
}

// 3.2.60 : ○ « Plus tard » ferme la fenêtre. Les écrans qui restent sont notés passés dans le moteur (ils ne reviennent pas
// tout seuls ; « Revoir l'écran de départ » les remontre) ; leurs étapes restent dans la tuile « Commencer ». La case de
// mise à jour des deux applis n'est écrite que si son écran est à l'écran.
void Ui::first_close() {
    if (first_list_.empty()) { first_on_ = false; return; }
    if (first_list_[static_cast<std::size_t>(first_i_)] == "sister")
        model_.command("POST", "/api/v2/settings", std::string("{\"update_auto_install\":") + (first_auto_ ? "true" : "false") + "}");
    if (!first_review_)
        for (std::size_t i = static_cast<std::size_t>(first_i_); i < first_list_.size(); ++i) {
            pbc::Json b = pbc::Json::object();
            b.set("app", pbc::kPs5CenterTid);
            b.set("seen", first_list_[i]);
            model_.command("POST", "/api/v2/start/screen", b.dump());
        }
    first_on_ = false;
    first_i_ = first_row_ = 0;
}

std::vector<app::win::FirstRow> Ui::first_rows(std::vector<std::function<void()>>& acts) {
    std::vector<app::win::FirstRow> r;
    acts.clear();
    auto add = [&](app::win::FirstRow row, std::function<void()> fn) { r.push_back(std::move(row)); acts.push_back(std::move(fn)); };
    const std::string id = first_list_[static_cast<std::size_t>(first_i_)];
    if (id == "welcome") {
        const int v = static_cast<int>(first_["vaults"].as_int()), f = static_cast<int>(first_["fulls"].as_int());
        if ((v || f) && !first_review_)  // trouvé sur cette console : en premier
            add({"\xE2\x86\xBA", tr("Reprendre mes réglages"), v ? tr("Un coffre est sur cette console : NAS, nuages, appareils, plans et réglages reviennent.") : tr("Une sauvegarde complète est sur cette console : toute la PS5 peut revenir, dans le bon ordre."), tr("Reprendre"), 1},
                [this, v] {
                    if (v) { vault_->restore(); return; }
                    open_dialog(tr("Reprendre mes réglages"), tr("La sauvegarde complète se remet en place dans Backup Center (Transferts › Sauvegarde complète), dans le bon ordre."), {{tr("Fermer"), nullptr}});
                });
        // 2/12 : le même texte que Backup Center, avec la langue réelle (« Automatique (Français (Canada)) »).
        const app::i18n::Language* sys = app::i18n::find(app::i18n::system_code());
        const app::i18n::Language* chosen = app::i18n::find(app::i18n::setting());
        auto shown = [](const app::i18n::Language* l) { return !l ? std::string("English") : l->tv_ok ? app::i18n::label(*l) : l->english; };
        const std::string cur = app::i18n::setting() == "auto" || !chosen ? trf("Automatique (%s)", shown(sys).c_str()) : shown(chosen);
        add({"Aa", tr("Langue"), cur, tr("Changer"), 0}, [this] { open_language(); });  // 3.2.63 : la liste, comme Backup Center
    } else if (id == "essentials") {
        int found = 0, paired = 0;
        for (const auto& c : snap_->consoles) if (!c.here) { ++found; paired += c.paired ? 1 : 0; }
        add({"\xE2\x97\x86", tr("Les PS5 trouvées sur le réseau"), found ? trf("%d PS5 trouvée(s), %d jumelée(s)", found, paired) : std::string(tr("Aucune autre PS5 pour l'instant : allumées, elles apparaissent ici d'elles-mêmes.")),
             tr("Voir"), 0}, [this] { go_tab(consoles); });
        add({"\xE2\x99\xA5", tr("Ventilateurs et Santé"), tr("La chaleur et les ventilateurs de chaque PS5, en direct, et un seuil de ventilation réglable."), tr("Voir"), 0}, [this] { hub_open(Hub::health); });
    } else if (id == "sister") {
        const pbc::Json& bc = snap_->apps_suite[pbc::kBackupCenterTid];
        const bool has = bc["installed"].as_bool();
        add({"B", has ? "Backup Center " + bc["version"].as_string() : std::string(tr("Installer aussi Backup Center")), tr("Vos parties gardées toutes seules, sur une clé, un NAS ou un nuage. La sauvegarde complète de la PS5."),
             has ? tr("installé") : tr("Installer"), has ? 2 : 1},
            [this, has] { if (!has) start_go(2); });
        add({"\xE2\x86\xBB", tr("Mettre à jour les deux applis toutes seules"), tr("Jamais pendant une partie ni une copie."), first_auto_ ? tr("Activé") : tr("Désactivé"), 0}, [this] { first_auto_ = !first_auto_; });
    } else {
        const std::string ip = snap_->welcome_address.empty() ? std::string(tr("adresse de cette PS5")) : snap_->welcome_address;
        add({"@", tr("Adresse de la page"), trf("Backup Center : %s · PS5 Center : %s", ("http://" + ip + ":52370").c_str(), ("http://" + ip + ":52372").c_str()), "", 3}, nullptr);
        add({"#", tr("Code à 6 chiffres"), trf("La première fois, la page demande ce code : %s. Les appareils associés le restent.", pair_code().empty() ? "\xE2\x80\x94" : pair_code().c_str()), "", 3}, nullptr);
    }
    return r;
}

void Ui::draw_first(Surface& s) {
    app::win::veil(s, rgb(12, 8, 30), rgb(0, 0, 0, 140));  // 2/12 : tout l'écran, bande de l'aide du bas comprise
    std::vector<std::function<void()>> acts;
    const auto rows = first_rows(acts);
    const std::string id = first_list_[static_cast<std::size_t>(first_i_)];
    const bool last = first_i_ + 1 >= static_cast<int>(first_list_.size());
    const std::string title = id == "welcome" ? trf("Bienvenue dans %s", "PS5 Center") : id == "essentials" ? tr("L'essentiel") : id == "sister" ? tr("L'appli sœur") : tr("Sur votre téléphone");
    const char* sub = id == "welcome" ? tr("Toutes vos PS5 sur un écran.")
                    : id == "essentials" ? tr("Ce que PS5 Center montre dès aujourd'hui. Ce qui est passé reste dans la tuile « Commencer ».")
                    : id == "sister" ? tr("Deux applis distinctes, le même moteur : ce qui est réglé ici sert aux deux.")
                                     : tr("La page s'ouvre dans un navigateur du même réseau, sans rien installer.");
    const int n = static_cast<int>(rows.size());
    app::win::first_screen(s, font_, title, sub, first_i_, static_cast<int>(first_list_.size()), rows, n ? std::min(first_row_, n - 1) : -1,
                           last ? tr("Commencer") : tr("Choisir"), last ? "" : tr("Plus tard"), last ? "" : tr("Suivant"), window_palette());
}

// ↑ ↓ une ligne ; ✕ son bouton (dernier écran : Commencer) ; ○ Plus tard et R1 : l'écran suivant ; L1 : celui d'avant.
void Ui::input_first(std::uint32_t k) {
    std::vector<std::function<void()>> acts;
    const auto rows = first_rows(acts);
    const int n = static_cast<int>(rows.size());
    const bool last = first_i_ + 1 >= static_cast<int>(first_list_.size());
    if (k & key::up) first_row_ = std::max(0, first_row_ - 1);
    if (k & key::down) first_row_ = std::min(std::max(0, n - 1), first_row_ + 1);
    if (k & key::l1) { if (first_i_ > 0) { --first_i_; first_row_ = 0; } return; }
    if (k & key::circle) { first_close(); return; }  // 3.2.60 (vu à la télé) : « Plus tard » ferme, jamais l'écran suivant
    if (k & key::r1) { first_next(); return; }
    if (!(k & key::cross)) return;
    if (n && first_row_ < n && acts[static_cast<std::size_t>(first_row_)] && rows[static_cast<std::size_t>(first_row_)].kind < 2) { auto fn = acts[static_cast<std::size_t>(first_row_)]; fn(); return; }
    if (last) first_next();
}

bool Ui::welcome_on() const {
    return false;  // 2/12 : plus de page « Bienvenue » ; son contenu est dans Paramètres › Commencer (welcome_tick la marque vue)
}

// Première ouverture : comme Backup Center, rien ne s'impose ; la tuile « Commencer » de l'Accueil, et la page Commencer.
// Marquée vue une fois (le réglage « center_welcome_seen » garde son sens pour « Quoi de neuf » et le web).
void Ui::welcome_tick() {
    if (welcome_done_ || !snap_->connected || snap_->too_old() || !snap_->settings_loaded) return;
    welcome_done_ = true;
    if (!snap_->welcome_seen) model_.set_welcome_seen();
}

bool Ui::bc_missing() const {
    for (const auto& c : snap_->consoles) if (c.here) return c.suite_known && c.bc_app.empty();
    return false;
}
// Le code d'association de cette PS5, « 123 456 » (le même que dans Backup Center) ; vide : pas encore lu.
std::string Ui::pair_code() const { return snap_->pair_code.size() == 6 ? snap_->pair_code.substr(0, 3) + "\u00a0" + snap_->pair_code.substr(3) : std::string(); }

// ---- Groupes de consoles ------------------------------------------------------------------------------------------
std::vector<Ui::GroupView> Ui::group_views_calc() const {
    const pbc::Json& g = snap_->groups;
    std::vector<GroupView> out;
    const int n = static_cast<int>(snap_->consoles.size());
    // Lot 77 : Paramètres › Affichage, « Consoles éteintes : masquées » (cette PS5 reste toujours).
    auto hidden = [&](int i) { const Console& c = snap_->consoles[static_cast<std::size_t>(i)]; return !snap_->show_offline && !c.online && !c.here; };
    if (!g["groups"].size()) {  // aucun groupe : un seul ensemble, sans titre (l'écran d'avant)
        GroupView all;
        for (int i = 0; i < n; ++i) if (!hidden(i)) all.idx.push_back(i);
        out.push_back(std::move(all));
        return out;
    }
    std::vector<bool> placed(static_cast<std::size_t>(n), false);
    for (const auto& grp : g["groups"].items()) {
        GroupView v{grp["id"].as_string(), grp["name"].as_string(), {}};
        for (int i = 0; i < n; ++i) {
            const std::string& key = snap_->consoles[static_cast<std::size_t>(i)].key;
            if (!key.empty() && g["members"][key].as_string() == v.id) { placed[static_cast<std::size_t>(i)] = true; if (!hidden(i)) v.idx.push_back(i); }
        }
        if (!v.idx.empty()) out.push_back(std::move(v));
    }
    GroupView rest{"~", tr("Sans groupe"), {}};
    for (int i = 0; i < n; ++i) if (!placed[static_cast<std::size_t>(i)] && !hidden(i)) rest.idx.push_back(i);
    if (!rest.idx.empty()) out.push_back(std::move(rest));
    if (out.size() == 1 && out[0].id == "~") { out[0].name.clear(); out[0].id.clear(); }  // tous sans groupe : comme avant
    return out;
}

std::vector<int> Ui::console_order() const {
    std::vector<int> o;
    for (const auto& r : card_rows()) o.insert(o.end(), r.idx.begin(), r.idx.end());
    return o;
}

std::vector<Ui::CardRow> Ui::card_rows_calc() const {
    const auto& views = derived_.views;
    std::vector<CardRow> rows;
    const int f = views.size() > 1 ? std::clamp(group_filter_, 0, static_cast<int>(views.size())) : 0;
    for (int g = 0; g < static_cast<int>(views.size()); ++g) {
        if (f && f != g + 1) continue;
        const auto& v = views[static_cast<std::size_t>(g)];
        for (std::size_t i = 0; i < v.idx.size(); i += 3) {
            CardRow r;
            if (!i && !f && views.size() > 1) r.label = v.name + " · " + std::to_string(v.idx.size());  // « Tout » : le titre du groupe
            r.idx.assign(v.idx.begin() + static_cast<long>(i), v.idx.begin() + static_cast<long>(std::min(v.idx.size(), i + 3)));
            rows.push_back(std::move(r));
        }
    }
    return rows;
}

// Ranger une console : un groupe existant, un nouveau (nom dans une liste), ou aucun. Un groupe vide disparaît.
void Ui::choose_group(const Console& c) {
    const pbc::Json cur = snap_->groups;
    const std::string key = c.key, name = console_name(c), mine = cur["members"][key].as_string();
    auto save = [this, cur, key](const std::string& gid, const std::string& new_name) {
        pbc::Json groups = pbc::Json::array(), members = pbc::Json::object();
        for (const auto& [k, v] : cur["members"].members()) if (k != key) members.set(k, v);
        if (!gid.empty()) members.set(key, gid);
        bool added = false;
        auto used = [&](const std::string& id) { for (const auto& [k, v] : members.members()) if (v.as_string() == id) return true; return false; };
        for (const auto& g : cur["groups"].items()) if (used(g["id"].as_string())) groups.push(g);  // un groupe vide disparaît
        if (!new_name.empty()) { pbc::Json g = pbc::Json::object(); g.set("id", gid); g.set("name", new_name); groups.push(g); added = true; }
        (void)added;
        pbc::Json all = pbc::Json::object();
        all.set("groups", groups);
        all.set("members", members);
        model_.set_console_groups(all);
        { std::lock_guard<std::mutex> l(*pending_mu_); *pending_toast_ = tr("Enregistré"); }
        group_filter_ = 0;
    };
    std::vector<Choice> ch;
    for (const auto& g : cur["groups"].items()) {
        const std::string gid = g["id"].as_string(), gname = g["name"].as_string();
        ch.push_back({gid == mine ? gname + " ✓" : gname, [save, gid] { save(gid, ""); }});
    }
    ch.push_back({tr("Nouveau groupe…"), [this, cur, save] {
        int next = 1;  // un id jamais réutilisé : « g » + le plus grand numéro + 1
        for (const auto& g : cur["groups"].items()) { const std::string id = g["id"].as_string(); if (id.size() > 1 && id[0] == 'g') next = std::max(next, std::atoi(id.c_str() + 1) + 1); }
        const std::string gid = "g" + std::to_string(next);
        std::vector<Choice> names;
        for (const char* n : {N_("Maison"), N_("Chez mes parents"), N_("Chez un ami"), N_("Bureau"), N_("Résidence secondaire"), N_("Salle de jeux")}) {
            bool taken = false;
            for (const auto& g : cur["groups"].items()) if (g["name"].as_string() == tr(n)) taken = true;
            if (!taken) { const std::string label = tr(n); names.push_back({label, [save, gid, label] { save(gid, label); }}); }
        }
        names.push_back({tr("Annuler"), nullptr});
        open_dialog(tr("Nouveau groupe"), tr("Un lieu où sont vos consoles. Un nom libre se tape sur le web."), std::move(names), true);
    }});
    if (!mine.empty()) ch.push_back({tr("Aucun groupe"), [save] { save("", ""); }});
    ch.push_back({tr("Annuler"), nullptr});
    open_dialog(trf("Groupe de %s", name.c_str()), tr("Range les cartes par lieu, ici et sur le web ; rien ne change sur la console."), std::move(ch), true);
}

// ---- C40 : Stockage et dossiers (lecture seule) ------------------------------------------------------------------------
namespace {
bool files_system(const std::string& n) {  // dossiers du système, cachés tant que « Tout montrer » n'est pas choisi
    static const char* const sys[] = {"system", "system_ex", "system_data", "system_tmp", "preinst", "preinst2", "update", "dev", "proc", "mnt", "usr", "sandbox", "adm", "host", "hostapp", "app0", "eap_user", "eap_vsh"};
    for (const char* x : sys) if (n == x) return true;
    return false;
}
std::string files_join(const std::string& dir, const std::string& name) { return dir.empty() || dir.back() == '/' ? dir + name : dir + "/" + name; }
std::string files_enc(const std::string& s) {  // pour l'adresse de la demande
    std::string o;
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (std::isalnum(u) || c == '-' || c == '_' || c == '.' || c == '/') o += c;
        else { char b[4]; std::snprintf(b, sizeof b, "%%%02X", u); o += b; }
    }
    return o;
}
std::string files_up(const std::string& p) { const auto s = p.rfind('/'); return s == 0 || s == std::string::npos ? std::string("/") : p.substr(0, s); }
}  // namespace

void Ui::files_open(const Console& c) {
    files_ = true; files_wait_ = true; files_all_ = false; files_sel_ = 0;
    files_console_ = c.here ? std::string() : c.id;
    files_place_.clear(); files_path_.clear(); files_error_.clear();
    files_places_ = pbc::Json::array(); files_list_ = pbc::Json();
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/files/places", "", [this, step, mu, want = files_console_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, want] {
            if (!files_ || files_console_ != want) return;
            files_wait_ = false;
            if (!e.empty()) { files_error_ = e; return; }
            pbc::Json a = pbc::Json::array();
            for (const auto& p : j.items()) {
                const std::string kind = p["kind"].as_string(), id = p["id"].as_string();
                if (want.empty() ? kind == "here" : (kind == "peer" && id.rfind("peerfiles:" + want + ":", 0) == 0)) a.push(p);
            }
            files_places_ = a;
        };
    });
}

void Ui::files_load() {
    files_wait_ = true; files_error_.clear();
    auto step = pending_step_;
    auto mu = pending_mu_;
    const std::string place = files_place_, path = files_path_;
    model_.request("GET", "/api/v2/files/list?place=" + files_enc(place) + "&path=" + files_enc(path), "", [this, step, mu, place, path](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, place, path] {
            if (!files_ || files_place_ != place || files_path_ != path) return;
            files_wait_ = false;
            if (!e.empty()) { files_error_ = e; files_list_ = pbc::Json(); return; }
            files_list_ = j;
        };
    });
}

std::vector<pbc::Json> Ui::files_rows() const {
    std::vector<pbc::Json> out;
    if (files_place_.empty()) { for (const auto& p : files_places_.items()) out.push_back(p); return out; }
    for (const auto& x : files_list_["entries"].items()) {
        const std::string n = x["name"].as_string();
        if (!files_all_ && (n.empty() || n[0] == '.' || (files_path_ == files_root_ && x["dir"].as_bool() && files_system(n)))) continue;
        out.push_back(x);
    }
    std::stable_sort(out.begin(), out.end(), [](const pbc::Json& a, const pbc::Json& b) {
        if (a["dir"].as_bool() != b["dir"].as_bool()) return a["dir"].as_bool();
        return folded(a["name"].as_string()) < folded(b["name"].as_string());
    });
    return out;
}

void Ui::draw_files(Surface& s) {
    const int w = 1920 - margin * 2;
    std::string who = tr("cette PS5");
    for (const auto& c : snap_->consoles) if (files_console_.empty() ? c.here : c.id == files_console_) who = console_name(c);
    const auto rows = files_rows();
    const int n = static_cast<int>(rows.size());
    files_sel_ = std::clamp(files_sel_, 0, std::max(0, n - 1));
    draw_title(s, tr("Stockage et dossiers"), files_place_.empty() ? who : who + " › " + files_label_ + (files_path_ == files_root_ ? std::string() : " › " + files_path_.substr(files_root_.size() > 1 ? files_root_.size() : 0)));
    pill(s, 1920 - margin, 150, tr("lecture seule"), col::ok);
    int y = 236;
    if (files_wait_) s.text(font_, margin, y, tr("Lecture…"), app::body, col::muted);
    else if (!files_error_.empty()) para(s, margin, y, files_error_, app::body, col::warn, w, 3);
    else if (!n) s.text(font_, margin, y, files_place_.empty() ? tr("Aucun disque lu pour cette PS5.") : tr("Dossier vide."), app::body, col::muted);
    for (int i = std::max(0, files_sel_ - 6); i < n && y + 84 <= 944 && !files_wait_ && files_error_.empty(); ++i) {
        const pbc::Json& x = rows[static_cast<std::size_t>(i)];
        card(s, margin, y, w, 76, i == files_sel_);
        if (files_place_.empty()) {  // un disque : sa place
            const std::int64_t fr = x["free"].as_int(0), to = x["total"].as_int(0);
            s.text(font_, margin + 28, y + 10, x["label"].as_string(), app::body, col::text, 900);
            s.text(font_, margin + 28, y + 44, to ? trf("%s libres sur %s", size_text(static_cast<std::uint64_t>(fr)).c_str(), size_text(static_cast<std::uint64_t>(to)).c_str()) : std::string(), app::small, col::muted, 900);
            if (to > 0) { s.rect(margin + 960, y + 34, 600, 10, rgb(255, 255, 255, 30), 5); s.rect(margin + 960, y + 34, static_cast<int>(600 * std::clamp<double>(1.0 - static_cast<double>(fr) / static_cast<double>(to), 0, 1)), 10, col::accent, 5); }
            s.text(font_, margin + w - 60, y + 20, "›", app::body, col::muted);
        } else {
            const std::string nm = x["name"].as_string();
            std::string label = (x["dir"].as_bool() ? "▸ " : "") + nm;
            if (nm.size() >= 9 && (nm.rfind("PPSA", 0) == 0 || nm.rfind("CUSA", 0) == 0))
                for (const auto& g : snap_->games) if (g.tid == nm.substr(0, 9) && !g.title.empty()) { label += " — " + g.title; break; }
            s.text(font_, margin + 28, y + 22, label, app::body, x["dir"].as_bool() ? col::text : col::light, 1100);
            const std::string meta = (x["dir"].as_bool() ? std::string() : size_text(static_cast<std::uint64_t>(x["size"].as_int(0))) + " · ") + (x["mtime"].as_int(0) ? ago(x["mtime"].as_int(0)) : std::string());
            s.text(font_, margin + w - 28 - Surface::measure(meta, app::small), y + 28, meta, app::small, col::muted);
        }
        y += 84;
    }
    const bool dir_sel = !files_place_.empty() && n && rows[static_cast<std::size_t>(files_sel_)]["dir"].as_bool();
    const bool can_copy = dir_sel && files_console_.empty();  // 2/12 : un dossier de cette PS5 : ≡ le copie vers une clé ou un NAS
    draw_footer(s, {{files_place_.empty() || dir_sel ? 0 : -1, files_place_.empty() || dir_sel ? std::string(tr("Ouvrir")) : std::string()}, {-1, files_place_.empty() ? std::string() : "R2 " + std::string(files_all_ ? tr("Masquer le système") : tr("Tout montrer"))}, {-1, can_copy ? "OPTIONS " + std::string(tr("Copier vers…")) : std::string()}, {3, tr("Actualiser")}, {1, files_place_.empty() || files_path_ == files_root_ ? tr("Retour") : tr("Remonter")}});
}

void Ui::input_files(std::uint32_t k) {
    const auto rows = files_rows();
    const int n = static_cast<int>(rows.size());
    if (k & key::circle) {
        if (files_place_.empty()) { files_ = false; return; }
        files_sel_ = 0;
        if (files_path_ == files_root_) { files_place_.clear(); files_error_.clear(); return; }  // de nouveau la liste des disques
        files_path_ = files_up(files_path_);
        if (files_path_.size() < files_root_.size()) files_path_ = files_root_;
        files_load();
        return;
    }
    if (k & key::triangle) { if (files_place_.empty()) { for (const auto& c : snap_->consoles) if (files_console_.empty() ? c.here : c.id == files_console_) { files_open(c); return; } } else files_load(); return; }
    if ((k & key::r2) && !files_place_.empty()) { files_all_ = !files_all_; files_sel_ = 0; return; }
    if ((k & key::options) && !files_place_.empty() && files_console_.empty() && files_sel_ < n && rows[static_cast<std::size_t>(files_sel_)]["dir"].as_bool()) {
        files_copy_ask(files_join(files_path_, rows[static_cast<std::size_t>(files_sel_)]["name"].as_string()));  // 2/12
        return;
    }
    if (k & key::down) files_sel_ = std::min(std::max(0, n - 1), files_sel_ + 1);
    if (k & key::up) files_sel_ = std::max(0, files_sel_ - 1);
    if (!(k & key::cross) || files_wait_ || files_sel_ >= n) return;
    const pbc::Json& x = rows[static_cast<std::size_t>(files_sel_)];
    if (files_place_.empty()) {
        files_place_ = x["id"].as_string(); files_label_ = x["label"].as_string();
        files_root_ = x["root"].as_string().empty() ? std::string("/") : x["root"].as_string();
        files_path_ = files_root_; files_sel_ = 0;
        files_load();
    } else if (x["dir"].as_bool()) {
        files_path_ = files_join(files_path_, x["name"].as_string()); files_sel_ = 0;
        files_load();
    }
}

// 2/12 : Stockage › « Copier ce dossier vers… » (essai « foldercopy ») : une clé (un autre disque d'ici) ou un NAS ; la
// question, « Annuler » d'abord ; une copie seulement, jamais de suppression ni de déplacement.
void Ui::files_copy_ask(const std::string& path) {
    const std::string place = files_place_, name = path.substr(path.rfind('/') + 1);
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/files/places", "", [this, step, mu, place, path, name](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, place, path, name] {
            if (!e.empty()) { toast(e); return; }
            std::vector<Choice> ch;
            ch.push_back({tr("Annuler"), nullptr});
            for (const auto& p : j.items()) {
                const std::string id = p["id"].as_string(), kind = p["kind"].as_string(), label = p["label"].as_string();
                if (id == place || (kind != "here" && kind != "nas")) continue;
                ch.push_back({label, [this, place, path, name, id, label] {
                    auto go = [this, place, path, id, label] {
                        pbc::Json b = pbc::Json::object();
                        b.set("place", place); b.set("path", path); b.set("dst_place", id);
                        auto step2 = pending_step_;
                        auto mu2 = pending_mu_;
                        model_.request("POST", "/api/v2/storage/copy", b.dump(), [this, step2, mu2, place, path, id, label](const std::string& e2, const pbc::Json&) {
                            std::lock_guard<std::mutex> l2(*mu2);
                            *step2 = [this, e2, place, path, id, label] {
                                if (essai_catch(e2, [this, path] { files_copy_ask(path); })) return;  // l'essai coupé : la question sur place
                                toast(e2.empty() ? trf("Copie lancée vers %s (Tâches)", label.c_str()) : e2);
                            };
                        });
                    };
                    open_dialog(trf("Copier « %s » vers %s ?", name.c_str(), label.c_str()), tr("Dans « Copies PS5 Center » là-bas. Une copie seulement : rien n'est supprimé ni déplacé ici."),
                                {{tr("Annuler"), nullptr}, {tr("Copier"), go}});
                }});
            }
            if (ch.size() == 1) { toast(tr("Aucune clé ni NAS pour recevoir la copie")); return; }
            open_dialog(trf("Copier « %s » vers…", name.c_str()), tr("Une clé (un autre disque de cette PS5) ou un NAS."), std::move(ch), true);
        };
    });
}

void Ui::draw_sheet(Surface& s) {
    const Console* c = nullptr;
    for (const auto& x : snap_->consoles) if (x.id == sheet_id_ && x.here == sheet_here_) c = &x;
    if (!c) return;
    const std::string name = console_name(*c);
    std::string sub = console_line(*c, true);
    if (c->total) sub += " · " + trf("%s libres", size_text(c->free).c_str());
    draw_title(s, name, sub);
    const int lw = 1060, y0 = 236;
    s.text(font_, margin, y0, tr("AU PREMIER PLAN"), app::small, col::light);
    card(s, margin, y0 + 40, lw, 104, false, !c->online);
    if (!c->online) s.text(font_, margin + 30, y0 + 70, trf("Éteinte ou injoignable · vue %s", ago(c->last_seen).c_str()), app::body, col::muted, lw - 60);
    else {
        const std::string fg = !c->fg_known ? std::string(tr("inconnu")) : c->fg_tid.empty() ? std::string(tr("Menu d'accueil")) : c->fg_title;
        s.text(font_, margin + 30, y0 + 58, fg, app::large, col::text, lw - 260);
        s.text(font_, margin + 30, y0 + 100, !c->fg_known ? std::string(tr("la console ne dit pas quelle application est ouverte")) : c->fg_tid.empty() ? std::string(tr("aucune appli ouverte")) : (c->fg_game ? std::string(tr("jeu")) : std::string(tr("appli"))) + " · " + c->fg_tid, app::small, col::muted, lw - 260);
        if (!c->fg_tid.empty()) pill(s, margin + lw - 28, y0 + 92, c->fg_game ? tr("en jeu") : tr("ouverte"), col::light);
    }
    s.text(font_, margin, y0 + 180, tr("NOS APPLIS"), app::small, col::light);
    card(s, margin, y0 + 220, lw, 104, false, !c->online);
    s.text(font_, margin + 30, y0 + 238, "Backup Center", app::large, col::text);
    const int cmp = c->here ? 0 : compare_versions(c->bc_version, snap_->version);
    const bool bc_missing = c->suite_known && c->bc_app.empty();
    const std::string bcv = c->suite_known && !c->bc_app.empty() ? c->bc_app : c->bc_version;
    // Cette PS5 : une version plus récente trouvée par le moteur (/apps/suite) ? Une autre PS5 : comparée à la nôtre.
    auto newer = [this, c](const char* tid) {
        if (!c->here) return std::string();
        const pbc::Json& su = snap_->apps_suite[tid];
        const std::string avail = su["update"]["available"].as_string();
        return su["installed"].as_bool() && !avail.empty() && compare_versions(avail, su["version"].as_string()) > 0 ? avail : std::string();
    };
    const std::string bc_new = newer(pbc::kBackupCenterTid), pc_new = newer(pbc::kPs5CenterTid);
    s.text(font_, margin + 30, y0 + 280, bc_missing ? std::string(tr("pas installé")) : bcv.empty() ? std::string(tr("version inconnue")) : cmp < 0 ? trf("%s là-bas · %s disponible", c->bc_version.c_str(), snap_->version.c_str())
                                         : !bc_new.empty() ? trf("%s · %s disponible", bcv.c_str(), bc_new.c_str()) : bcv, app::small, col::muted, lw - 300);
    pill(s, margin + lw - 28, y0 + 272, bc_missing ? tr("pas installé") : bcv.empty() ? tr("inconnue") : cmp < 0 || !bc_new.empty() ? tr("à mettre à jour") : tr("à jour"), bc_missing ? col::warn : bcv.empty() ? col::muted : cmp < 0 || !bc_new.empty() ? col::warn : col::ok);
    if (c->suite_known) {
        card(s, margin, y0 + 340, lw, 104, false, !c->online);
        s.text(font_, margin + 30, y0 + 358, "PS5 Center", app::large, col::text);
        s.text(font_, margin + 30, y0 + 400, c->pc_version.empty() ? std::string(tr("pas installé")) : !pc_new.empty() ? trf("%s · %s disponible", c->pc_version.c_str(), pc_new.c_str()) : c->pc_version, app::small, col::muted, lw - 300);
        pill(s, margin + lw - 28, y0 + 392, c->pc_version.empty() ? tr("pas installé") : !pc_new.empty() ? tr("à mettre à jour") : c->here ? tr("à jour") : tr("installé"),
             c->pc_version.empty() ? col::muted : !pc_new.empty() ? col::warn : col::ok);
    }
    // Dernière sauvegarde complète (bloc 1) : /start, étape « full » (gardée en mémoire par le moteur), lue une fois par
    // fiche ouverte ; une autre PS5 par la liaison (what=start). Le nom de l'endroit seulement, jamais une adresse.
    const std::string fkey = (c->here ? std::string("here") : c->id);
    if (c->online && sheet_full_of_ != fkey) {
        sheet_full_of_ = fkey;
        sheet_full_ = pbc::Json();
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("GET", c->here ? "/api/v2/start" : "/api/v2/link/peer?instance=" + c->id + "&what=start", "", [this, step, mu, fkey](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, fkey, e, j] {
                if (sheet_full_of_ != fkey) return;  // une autre fiche entre-temps
                pbc::Json f = pbc::Json::object();
                for (const auto& x : j["steps"].items()) if (x["id"].as_string() == "full") f = x;
                if (!e.empty() || !j["steps"].is_array()) f.set("unknown", true);
                sheet_full_ = f;
            };
        });
    }
    s.text(font_, margin, y0 + 480, tr("SAUVEGARDE COMPLÈTE"), app::small, col::light);
    card(s, margin, y0 + 520, lw, 104, false, !c->online);
    {
        const pbc::Json& f = sheet_full_;
        const std::int64_t at = f["at"].as_int();
        const bool known = c->online && f.is_object() && !f["unknown"].as_bool();
        const std::string where = f["where"].as_string();
        s.text(font_, margin + 30, y0 + 538, !c->online ? std::string(tr("éteinte : rien de lu")) : !f.is_object() ? std::string(tr("Lecture…")) : !known ? std::string(tr("inconnue (moteur plus ancien ?)"))
                                         : !at ? std::string(tr("aucune")) : where.empty() ? ago(at) : ago(at) + " · " + where, app::large, col::text, lw - 300);
        s.text(font_, margin + 30, y0 + 580, tr("la dernière réussie, notée par cette console"), app::small, col::muted, lw - 300);
        if (known) pill(s, margin + lw - 28, y0 + 572, !at ? tr("à faire") : f["old"].as_bool() ? tr("ancienne") : tr("récente"), !at || f["old"].as_bool() ? col::warn : col::ok);
    }
    // Actions, à droite, sous l'image de la console.
    const int px = 1920 - margin - 560, pw = 560;
    s.rect(px, y0, pw, 700, rgb(255, 255, 255, 10), 26);
    s.outline(px, y0, pw, 700, col::line, 26, 2);
    if (ps5_.valid()) s.image(ps5_, px + (pw - 170) / 2, y0 + 18, 170, 170, 0, c->online ? 255 : 110);
    auto acts = sheet_actions(*c);
    sheet_sel_ = std::clamp(sheet_sel_, 0, std::max(0, static_cast<int>(acts.size()) - 1));
    int by = y0 + 210;
    if (!c->online) by += para(s, px + 28, by, tr("Cette console ne répond pas : rien ne peut lui être demandé pour l'instant. On ne peut pas l'allumer à distance."), app::body, col::muted, pw - 56, 5) + 24;
    const int na = static_cast<int>(acts.size()), first = std::max(0, std::min(sheet_sel_ - 4, na - 5));  // cinq à la fois : la liste défile
    for (int i = first; i < na && i < first + 5; ++i) {
        const bool f = i == sheet_sel_;
        if (f) for (int g = 2; g >= 1; --g) s.rect(px + 24 - g * 4, by - g * 4, pw - 48 + g * 8, 76 + g * 8, rgb(167, 123, 255, 24), 18 + g * 4);
        s.rect(px + 24, by, pw - 48, 76, f ? col::panel2 : rgb(255, 255, 255, 14), 18);
        s.outline(px + 24, by, pw - 48, 76, f ? col::accent : rgb(255, 255, 255, 24), 18, f ? 3 : 1);
        fit_label(s, px + 50, by, pw - 100, 76, acts[static_cast<std::size_t>(i)].label, col::text);
        by += 90;
    }
    // 3.2.60 (vu à la télé : Journal, Stockage, Automatisations… ne se devinaient pas) : ce qui reste plus haut et plus bas.
    if (first > 0) s.text(font_, px + pw - 64, y0 + 196, "\xE2\x96\xB2", app::small, col::muted);
    if (first + 5 < na) {
        const std::string more = "\xE2\x96\xBC  " + trf("%d sur %d", first + 5, na);
        s.text(font_, px + (pw - Surface::measure(more, app::small)) / 2, by - 6, more, app::small, col::muted);
    }
    draw_footer(s, {{0, tr("Choisir")}, {1, tr("Retour")}});
}

void Ui::draw_updates(Surface& s) {
    draw_title(s, tr("Mises à jour"), bc_missing() ? trf("Moteur %s", snap_->version.c_str()) : trf("Backup Center %s sur cette PS5 : la même version pour toutes", snap_->version.c_str()));
    const auto rows = update_rows();
    const int lw = 1060, y0 = 236;
    up_sel_ = std::clamp(up_sel_, 0, std::max(0, static_cast<int>(rows.size()) - 1));
    const std::string push_peer = snap_->push["peer"].as_string(), push_state = snap_->push["state"].as_string();
    const bool pushing = !push_state.empty() && !snap_->push["finished"].as_int();
    int todo = 0;
    s.text(font_, margin, y0, tr("AUTRES PS5"), app::small, col::light);
    int y = y0 + 40;
    if (rows.empty()) para(s, margin, y, bc_missing() ? tr("Installez d'abord Backup Center (fiche de cette PS5) : c'est lui qui jumelle vos autres PS5 (Appareils › PlayStation 5).") : tr("Aucune autre PS5 jumelée. Jumelez-les dans Backup Center (Appareils › PlayStation 5)."), app::body, col::muted, lw, 3);
    for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
        const Console& c = snap_->consoles[static_cast<std::size_t>(rows[static_cast<std::size_t>(r)])];
        const int cmp = compare_versions(c.bc_version, snap_->version);
        if (cmp < 0) ++todo;
        card(s, margin, y, lw, 104, r == up_sel_, !c.online);
        s.text(font_, margin + 30, y + 18, c.name + " · Backup Center", app::body, c.online ? col::text : col::muted, lw - 330);
        std::string line = c.bc_version.empty() ? std::string(tr("version inconnue")) : cmp < 0 ? c.bc_version + " → " + snap_->version : c.bc_version;
        line += " · " + (c.online ? (c.remote ? std::string(tr("par Internet")) : std::string(tr("réseau local"))) : trf("vue %s", ago(c.last_seen).c_str()));
        s.text(font_, margin + 30, y + 60, line, app::small, col::muted, lw - 330);
        std::string st;
        std::uint32_t sc = col::muted;
        if (pushing && push_peer == c.id) { st = tr("en cours"); sc = col::light; }
        else if (!push_state.empty() && push_peer == c.id && push_state == "failed") { st = tr("échec"); sc = col::bad; }
        else if (!c.online) { st = tr("en attente"); }
        else if (cmp < 0) { st = tr("à mettre à jour"); sc = col::warn; }
        else if (cmp > 0) { st = tr("plus récente là-bas"); sc = col::light; }
        else { st = tr("à jour"); sc = col::ok; }
        pill(s, margin + lw - 28, y + 52, st, sc);
        y += 120;
    }
    // Résumé à droite.
    const int px = 1920 - margin - 560, pw = 560;
    s.rect(px, y0, pw, 420, rgb(255, 255, 255, 10), 26);
    s.outline(px, y0, pw, 420, col::line, 26, 2);
    s.text(font_, px + 28, y0 + 26, tr("RÉSUMÉ"), app::small, col::light);
    s.text(font_, px + 28, y0 + 64, todo ? trf("%d PS5 à mettre à jour", todo) : std::string(tr("Toutes à jour")), app::large, col::text, pw - 56);
    int ny = y0 + 120;
    ny += para(s, px + 28, ny, tr("Les fichiers sont envoyés et vérifiés un par un ; l'ancienne version est gardée là-bas. Une PS5 qui ne répond pas sera servie à son retour."), app::small, col::muted, pw - 56, 5);
    if (!push_state.empty()) {
        const std::string who = snap_->push["name"].as_string(), msg = snap_->push["message"].as_string();
        std::string t = pushing ? trf("En cours : %s", who.c_str()) : push_state == "failed" ? trf("Échec : %s", who.c_str()) : trf("Terminé : %s", who.c_str());
        s.text(font_, px + 28, ny + 14, t, app::body, pushing ? col::light : push_state == "failed" ? col::bad : col::ok, pw - 56);
        if (!msg.empty()) para(s, px + 28, ny + 56, msg, app::small, col::muted, pw - 56, 3);
    }
    draw_footer(s, {{rows.empty() ? -1 : 0, rows.empty() ? "" : tr("Mettre à jour…")}, {2, hub_next_name()}, {-1, "L1 / R1 " + std::string(tr("onglets"))}});
}

void Ui::draw_processes(Surface& s) {
    proc_console_ = std::clamp(proc_console_, 0, std::max(0, static_cast<int>(snap_->consoles.size()) - 1));
    const bool here = snap_->procs_of.empty();
    std::string sub = here && snap_->free_memory_mb >= 0 ? trf("mémoire libre du système : %s", size_text(static_cast<std::uint64_t>(snap_->free_memory_mb) << 20).c_str()) : std::string();
    draw_title(s, tr("Processus"), sub);
    {   // la console : une pastille par PS5 qui répond, la choisie en violet (◀ ▶ pour changer)
        int vx = margin;
        for (int i = 0; i < static_cast<int>(snap_->consoles.size()); ++i) {
            const Console& c = snap_->consoles[static_cast<std::size_t>(i)];
            if (!c.online) continue;
            vx += view_pill(s, vx, 214, console_name(c), i == proc_console_) + 12;
        }
    }
    const int y0 = 278, w = 1920 - margin * 2;
    const int cx_name = margin + 24, cx_kind = margin + 620, cx_mem = margin + 960, cx_state = margin + w - 24;
    s.text(font_, cx_name, y0, tr("NOM"), app::small, col::light);
    s.text(font_, cx_kind, y0, tr("TYPE"), app::small, col::light);
    s.text(font_, cx_mem, y0, tr("MÉMOIRE"), app::small, col::light);
    if (!snap_->procs_loaded) { s.text(font_, cx_name, y0 + 60, tr("Lecture des processus…"), app::body, col::muted); }
    const int n = static_cast<int>(snap_->procs.size());
    proc_sel_ = std::clamp(proc_sel_, 0, std::max(0, n - 1));
    int maxmb = 1;
    for (const auto& p : snap_->procs) maxmb = std::max(maxmb, p.memory_mb);
    const int first = std::max(0, proc_sel_ - 7);
    int y = y0 + 44;
    for (int i = first; i < n && i < first + 8; ++i) {
        const Proc& p = snap_->procs[static_cast<std::size_t>(i)];
        const bool f = i == proc_sel_;
        if (f) { s.rect(margin, y, w, 74, rgb(167, 123, 255, 34), 16); s.rect(margin, y, 5, 74, col::accent, 2); }
        else s.rect(margin, y + 73, w, 1, col::line);
        s.text(font_, cx_name, y + 20, p.name, app::body, col::text, cx_kind - cx_name - 20);
        const bool engine = p.name == "pbc-engine2.elf";
        s.text(font_, cx_kind, y + 22, engine ? tr("notre moteur") : p.prot ? tr("système") : tr("outil"), app::small, col::muted);
        const int bw = 220;
        s.rect(cx_mem, y + 32, bw, 10, rgb(255, 255, 255, 26), 5);
        s.rect(cx_mem, y + 32, std::max(6, bw * p.memory_mb / maxmb), 10, col::accent, 5);
        s.text(font_, cx_mem + bw + 18, y + 22, trf("%d Mo", p.memory_mb), app::small, col::text);
        if (p.prot || p.self) pill(s, cx_state, y + 37, tr("protégé"), col::ok);
        else if (!here) pill(s, cx_state, y + 37, tr("lecture seule"), col::muted);
        else pill(s, cx_state, y + 37, tr("arrêter…"), f ? col::light : col::muted);
        y += 78;
    }
    const std::string proc_who = [&] { for (const auto& c : snap_->consoles) if (snap_->procs_of.empty() ? c.here : c.id == snap_->procs_of) return console_name(c); return std::string(tr("cette PS5")); }();
    if (snap_->procs_loaded && snap_->procs_failed) s.text(font_, cx_name, y0 + 60, trf("%s ne répond pas : réessayez avec « Actualiser ».", proc_who.c_str()), app::body, col::warn);
    else if (snap_->procs_loaded && !n) s.text(font_, cx_name, y0 + 60, tr("Aucun outil en marche."), app::body, col::muted);
    s.text(font_, margin, 960, tr("Arrêter un outil : seulement sur cette PS5 · relevé à l'ouverture et sur △."), app::small, col::muted);
    draw_footer(s, {{n ? 0 : -1, n ? tr("Arrêter…") : ""}, {3, tr("Actualiser")}, {2, hub_next_name()}, {-1, tr("Gauche / droite : une autre PS5")}, {1, tr("Retour")}});
}

void Ui::draw_library(Surface& s) {
    std::string who;
    for (const auto& c : snap_->consoles) if (c.id == sheet_id_ && !c.here) who = c.name;
    const bool ready = snap_->lib_loaded && snap_->lib_of == sheet_id_;
    int missing = 0;
    for (const auto& x : snap_->lib) if (x.here == "missing") ++missing;
    draw_title(s, trf("Consoles › Bibliothèque · %s", who.c_str()), !ready ? std::string(tr("Lecture de sa bibliothèque…"))
                                                        : trf("%d éléments · %d pas ici", static_cast<int>(snap_->lib.size()), missing));
    const int y0 = 236, w = 1920 - margin * 2, n = ready ? static_cast<int>(snap_->lib.size()) : 0;
    if (ready && !snap_->lib_error.empty()) s.text(font_, margin, y0, snap_->lib_error, app::body, col::bad, w);
    else if (ready && !n) s.text(font_, margin, y0, tr("Bibliothèque vide."), app::body, col::muted);
    lib_sel_ = std::clamp(lib_sel_, 0, std::max(0, n - 1));
    const ListLook lk = list_look();
    const int shown = lk.compact ? 9 : 7;
    const int first = std::max(0, lib_sel_ - (shown - 1));
    int y = y0;
    for (int i = first; i < n && i < first + shown; ++i) {
        const LibItem& x = snap_->lib[static_cast<std::size_t>(i)];
        card(s, margin, y, w, lk.h, i == lib_sel_);
        if (lk.covers) game_cover(s, margin + 14, y + (lk.h - lk.cover) / 2, lk.cover, x.tid, x.title, x.kind);
        s.text(font_, margin + lk.tx, y + lk.ty1, x.title, app::body, col::text, 1100 + 28 - lk.tx);
        s.text(font_, margin + lk.tx, y + lk.ty2, x.tid + (x.bytes ? " · " + size_text(x.bytes) : std::string()), app::small, col::muted, 1100 + 28 - lk.tx);
        const bool both = x.here == "both", save = x.here == "save_only";
        pill(s, margin + w - 28, y + lk.h / 2, both ? tr("aussi ici") : save ? tr("partie seulement") : tr("pas ici"), both ? col::ok : save ? col::light : col::warn);
        y += lk.h + 12;
    }
    s.text(font_, margin, 960, tr("Pour recevoir un jeu ici : Backup Center › Bibliothèque."), app::small, col::muted);
    draw_footer(s, {{0, tr("Ouvrir")}, {3, tr("Actualiser")}, {1, tr("Retour")}});
}

namespace {
// Désinstallable : jeu ou appli installés (pas une sauvegarde seule), jamais nos applis.
bool can_uninstall(const LibItem& x) {
    const bool kind = x.kind == "game_ps5" || x.kind == "game_ps4" || x.kind == "app";
    const bool tid = x.tid.size() == 9 && (x.tid.rfind("PPSA", 0) == 0 || x.tid.rfind("CUSA", 0) == 0);
    return kind && tid && !x.save_only && !pbc::is_ours(x.tid);
}
}  // namespace

void Ui::open_lib_item(const LibItem& x) {
    const Console* c = nullptr;
    for (const auto& y : snap_->consoles) if (y.id == sheet_id_ && !y.here) c = &y;
    if (!c) return;
    const std::string who = console_name(*c), inst = c->id, key = x.key, title = x.title;
    std::string note = x.tid + (x.image_type.empty() ? std::string() : " · " + x.image_type) + (x.bytes ? " · " + size_text(x.bytes) : std::string()) + " · " +
                       tr(x.here == "both" ? "aussi ici" : x.save_only ? "partie seulement" : "pas ici") + " · " +
                       (c->online ? trf("Les actions sont faites par %s ; elles apparaissent dans Tâches.", who.c_str())
                                  : trf("%s est hors ligne : dernière liste connue, actions indisponibles.", who.c_str()));
    std::vector<Choice> acts;
    if (c->online) {
        auto backup = [this, inst, who, key, title](const char* action, const char* head) {
            return [this, inst, who, key, title, action, head] {
                pbc::Json b = pbc::Json::object();
                b.set("instance", inst); b.set("action", action); b.set("item", key);
                const std::string body = b.dump(), done = trf("%s : sauvegarde de %s lancée là-bas", who.c_str(), title.c_str());
                open_dialog(tr(head), trf("Les actions sont faites par %s ; elles apparaissent dans Tâches.", who.c_str()),
                            {{tr("Continuer"), [this, body, done] { run("POST", "/api/v2/link/peer-action", body, done); }}, {tr("Annuler"), nullptr}});
            };
        };
        if (x.has_save) acts.push_back({tr("Sauvegarder sa partie là-bas"), backup("backup_saves", "Sauvegarder sa partie là-bas")});
        if (x.has_content) acts.push_back({tr("Faire une copie complète là-bas"), backup("backup", "Faire une copie complète là-bas")});
        if (can_uninstall(x)) {
            const LibItem copy = x;
            acts.push_back({trf("Désinstaller de %s…", who.c_str()), [this, inst, who, copy] { peer_uninstall(inst, who, copy); }, true});
        }
    }
    acts.push_back({tr("Fermer"), nullptr});
    open_dialog(title, note, std::move(acts), true);  // un menu : le curseur sur le premier choix
}

// Désinstaller là-bas, comme Backup Center : comment il se désinstalle (/link/peer-uninstall-info), garder ou supprimer
// l'image, « Définitif » si elle part, dernière confirmation ; « Annuler » par défaut à chaque fois.
void Ui::peer_uninstall(const std::string& inst, const std::string& who, const LibItem& x) {
    for (const auto& c : snap_->consoles)
        if (c.id == inst && c.fg_tid == x.tid) { toast(trf("Le jeu est ouvert sur %s : fermez-le d'abord.", who.c_str())); return; }
    auto step = pending_step_;
    auto mu = pending_mu_;
    const std::string tid = x.tid, title = x.title, detail = x.image_type;
    model_.request("GET", "/api/v2/link/peer-uninstall-info?instance=" + inst + "&title_id=" + tid, "", [this, step, mu, inst, who, tid, title, detail](const std::string& err, const pbc::Json& info) {
        std::lock_guard<std::mutex> l(*mu);
        if (!err.empty()) { *step = [this, err] { toast(err); }; return; }
        const std::string kind = info["kind"].is_string() ? info["kind"].as_string() : std::string("image");
        const bool by_console = info["by"].as_string() == "console";
        *step = [this, inst, who, tid, title, detail, kind, by_console] {
            const std::string head = trf("Désinstaller %s de %s ?", title.c_str(), who.c_str());
            const char* how = kind == "pkg" ? "Lancé depuis son .pkg (Kraken) : la console le désinstalle elle-même."
                            : by_console ? "Installé par la console : elle le désinstalle elle-même ; rien d'autre à supprimer."
                                         : "Le jeu est retiré de ShadowMountPlus puis désinstallé.";
            const std::string note = std::string(tr("Vos parties sont sauvegardées d'abord (copie restaurable) et restent sur la console.")) + " " + tr(how) +
                                     (detail.empty() ? std::string() : " (" + detail + ")");
            auto last = [this, inst, who, tid, title, head](bool del) {
                return [this, inst, who, tid, title, head, del] {
                    pbc::Json b = pbc::Json::object();
                    b.set("instance", inst); b.set("title_id", tid); b.set("delete_source", del); b.set("confirm", "DESINSTALLER");
                    const std::string body = b.dump(), done = trf("%s : désinstallation de %s lancée", who.c_str(), title.c_str());
                    open_dialog(tr("Dernière confirmation"), head,
                                {{tr("Désinstaller"), [this, body, done] { run("POST", "/api/v2/link/peer-uninstall", body, done); }, true}, {tr("Annuler"), nullptr}});
                };
            };
            std::vector<Choice> ch;
            if (kind == "pkg" || kind == "folder" || kind == "image") {
                ch.push_back({tr(kind == "pkg" ? "Désinstaller et garder le .pkg" : kind == "folder" ? "Désinstaller et garder le dossier" : "Désinstaller et garder l'image"), last(false)});
                auto drop = last(true);
                ch.push_back({tr(kind == "pkg" ? "Désinstaller et supprimer le .pkg" : kind == "folder" ? "Désinstaller et supprimer le dossier" : "Désinstaller et supprimer l'image"),
                              [this, drop] { open_dialog(tr("Définitif"), tr("Définitif : pas de corbeille."), {{tr("Continuer"), drop, true}, {tr("Annuler"), nullptr}}); }, true});
            } else ch.push_back({tr("Continuer"), last(false)});
            ch.push_back({tr("Annuler"), nullptr});
            open_dialog(head, note, std::move(ch));
        };
    });
}

// ---- Automatisations ---------------------------------------------------------------------------------------------
// La nuit, dans le moteur (plans « maintenance ») : jamais pendant une partie ni une copie, jamais de réveil, une à la fois.
namespace {
const char* auto_name(const std::string& a) {
    return a == "reboot" ? N_("Redémarrer chaque nuit") : a == "update_self" ? N_("Mettre à jour la nuit") : N_("Mettre à jour les autres PS5");
}
const char* auto_what(const std::string& a) {
    return a == "reboot" ? N_("Redémarre cette PS5 la nuit : la mémoire des outils est libérée, tout repart propre. Jamais pendant une partie.")
         : a == "update_self" ? N_("Installe sur cette PS5, la nuit, la version plus récente de nos applis trouvée ici ou sur une PS5 jumelée.")
                              : N_("Envoie nos applis (Backup Center et PS5 Center) aux PS5 jumelées qui ont une version plus ancienne, la nuit, une à la fois.");
}
// last_result : un code du moteur, dit en mots.
std::string result_text(const std::string& r) {
    if (r.empty() || r == "ok") return tr("faite");
    if (r == "ok:0") return tr("faite : rien à faire");
    if (r.rfind("ok:", 0) == 0) return trf("faite : %d mises à jour", std::atoi(r.c_str() + 3));
    auto why = [](const std::string& w) { return std::string(w == "jeu" ? tr("un jeu était ouvert") : w == "copie" ? tr("une copie était en cours") : w == "eteinte" ? tr("la console était éteinte") : tr("la console était occupée")); };
    if (r.rfind("remise:", 0) == 0) return trf("remise de 30 min : %s", why(r.substr(7)).c_str());
    if (r.rfind("pas_faite:", 0) == 0) return trf("pas faite : %s", why(r.substr(10)).c_str());
    if (r == "prevenu") return tr("redémarrage dans 5 min");
    if (r == "annulee") return tr("annulée cette fois");
    if (r.rfind("erreur:", 0) == 0) return trf("erreur : %s", r.substr(7).c_str());
    return r;
}
std::string hm(int minute) { char b[16]; std::snprintf(b, sizeof b, "%02d:%02d", minute / 60, minute % 60); return b; }
std::string days_of(const Snapshot::Auto& a) {
    if (a.timing == "daily" || a.weekdays == 127) return tr("tous les jours");
    if (a.weekdays == 31) return tr("en semaine");
    if (a.weekdays == 96) return tr("le week-end");
    return tr("certains jours");
}
}  // namespace

void Ui::save_auto(Snapshot::Auto a, std::string done) {
    if (!snap_->maint_ok) { toast(tr("Mettez à jour Backup Center (moteur trop ancien)")); return; }
    pbc::Json b = pbc::Json::object();
    if (!a.id.empty()) b.set("id", a.id);
    b.set("name", std::string(tr(auto_name(a.action))));
    b.set("kind", "maintenance");
    b.set("action", a.action);
    b.set("enabled", a.enabled);
    b.set("timing", a.timing);
    b.set("minute_of_day", static_cast<std::int64_t>(a.minute));
    b.set("weekdays", static_cast<std::int64_t>(a.weekdays));
    model_.command("POST", "/api/v2/plans", b.dump(), [this, done](const std::string& err) {
        std::lock_guard<std::mutex> l(*pending_mu_);
        *pending_toast_ = err.empty() ? done : err;
        model_.autos_load();
    });
}

void Ui::edit_auto(const Snapshot::Auto& a) {
    const std::string name = tr(auto_name(a.action));
    std::vector<Choice> ch;
    if (a.enabled && !a.id.empty())  // pas cette nuit (ou ce redémarrage annoncé), sans la désactiver
        ch.push_back({tr("Annuler cette fois"), [this, a] { run("POST", "/api/v2/plans/" + a.id + "/cancel-tonight", "{}", tr("Annulée pour cette fois")); model_.autos_load(); }});
    if (a.enabled) ch.push_back({tr("Désactiver"), [this, a] { Snapshot::Auto x = a; x.enabled = false; save_auto(x, tr("Désactivée")); }});
    else ch.push_back({tr("Activer…"), [this, a, name] {
        open_dialog(trf("Activer « %s » ?", name.c_str()), trf("Chaque nuit à %s, %s. Jamais pendant une partie ni pendant une copie ; une PS5 éteinte ou en repos ne fait rien.", hm(a.minute).c_str(), days_of(a).c_str()),
                    {{tr("Activer"), [this, a] { Snapshot::Auto x = a; x.enabled = true; save_auto(x, tr("Activée")); }}, {tr("Annuler"), nullptr}});
    }});
    ch.push_back({trf("Heure : %s…", hm(a.minute).c_str()), [this, a] {
        std::vector<Choice> t;
        for (int m : {2 * 60, 2 * 60 + 30, 3 * 60, 3 * 60 + 30, 3 * 60 + 45, 4 * 60, 4 * 60 + 30, 5 * 60})
            t.push_back({hm(m), [this, a, m] { Snapshot::Auto x = a; x.minute = m; save_auto(x, tr("Enregistré")); }});
        t.push_back({tr("Annuler"), nullptr});
        open_dialog(tr("À quelle heure ?"), "", std::move(t), true);
    }});
    ch.push_back({trf("Jours : %s…", days_of(a).c_str()), [this, a] {
        auto go = [this, a](const char* timing, unsigned days) { return [this, a, timing, days] { Snapshot::Auto x = a; x.timing = timing; x.weekdays = days; save_auto(x, tr("Enregistré")); }; };
        open_dialog(tr("Quels jours ?"), "", {{tr("Tous les jours"), go("daily", 127)}, {tr("En semaine"), go("weekly", 31)}, {tr("Le week-end"), go("weekly", 96)}, {tr("Annuler"), nullptr}}, true);
    }});
    ch.push_back({tr("Fermer"), nullptr});
    open_dialog(name, tr(auto_what(a.action)), std::move(ch), true);  // un menu : le curseur sur le premier choix
}

void Ui::draw_autos(Surface& s) {
    draw_title(s, tr("Consoles › Automatisations"), !snap_->autos_loaded ? std::string(tr("Lecture…")) : snap_->maint_ok ? std::string(tr("La nuit, jamais pendant une partie")) : std::string(tr("Attend le moteur")));
    const int lw = 1060, y0 = 236;
    int y = y0;
    if (snap_->autos_loaded && !snap_->maint_ok) {
        s.rect(margin, y, lw, 88, rgb(240, 184, 103, 30), 16);
        s.outline(margin, y, lw, 88, col::warn, 16, 2);
        para(s, margin + 24, y + 14, tr("Ce Backup Center ne fait pas encore les automatisations : mettez-le à jour. Rien n'est enregistré pour l'instant."), app::small, col::text, lw - 48, 2);  // /status sans « maintenance »
        y += 108;
    }
    const auto& as = snap_->autos;
    auto_sel_ = std::clamp(auto_sel_, 0, std::max(0, static_cast<int>(as.size()) - 1));
    for (int i = 0; i < static_cast<int>(as.size()); ++i) {
        const auto& a = as[static_cast<std::size_t>(i)];
        card(s, margin, y, lw, 128, i == auto_sel_, !a.enabled);
        s.text(font_, margin + 30, y + 16, tr(auto_name(a.action)), app::body, a.enabled ? col::text : col::muted, lw - 330);
        s.text(font_, margin + 30, y + 56, hm(a.minute) + " · " + days_of(a), app::small, col::muted, lw - 330);
        // Une PS5 éteinte à l'heure dite ne voit rien : l'heure prévue est passée de plus d'une heure sans exécution.
        const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
        const bool missed = a.enabled && a.next_run && a.next_run < now - 3600 && a.last_run < a.next_run;
        const std::string last = missed ? trf("pas faite : %s", tr("la console était éteinte"))
                               : !a.last_run && a.last_result.empty() ? std::string(tr("jamais faite"))
                               : trf("dernière fois %s · %s", a.last_run ? ago(a.last_run).c_str() : tr("jamais faite"), result_text(a.last_result).c_str());
        s.text(font_, margin + 30, y + 88, last, app::small, col::muted, lw - 330);
        const bool soon = a.last_result == "prevenu";
        pill(s, margin + lw - 28, y + 58, soon ? tr("redémarrage dans 5 min") : a.enabled ? tr("activée") : tr("désactivée"), soon ? col::warn : a.enabled ? col::ok : col::muted);
        y += 144;
    }
    const int px = 1920 - margin - 560, pw = 560;
    s.rect(px, y0, pw, 600, rgb(255, 255, 255, 10), 26);
    s.outline(px, y0, pw, 600, col::line, 26, 2);
    s.text(font_, px + 28, y0 + 26, tr("RÈGLES"), app::small, col::light);
    para(s, px + 28, y0 + 64, tr("Jamais pendant une partie ni pendant une copie : remise de 30 minutes, trois fois au plus, puis notée « pas faite ». Jamais de réveil : une PS5 éteinte ou en repos ne fait rien. Une à la fois. Un redémarrage est annoncé par une notification 5 minutes avant ; « Annuler cette fois », ici, l'arrête."), app::body, col::text, pw - 56, 12);
    draw_footer(s, {{0, tr("Régler")}, {3, tr("Actualiser")}, {1, tr("Retour")}});
}

// ---- Historique d'une console ------------------------------------------------------------------------------------
namespace {
const char* event_kind(const std::string& k) {
    static const std::pair<const char*, const char*> names[] = {
        {"backup", N_("Sauvegarde")}, {"full_backup", N_("Sauvegarde complète")}, {"restore", N_("Restauration")}, {"restore_save", N_("Restauration")},
        {"link_send", N_("Envoi vers une autre PS5")}, {"transfer", N_("Transfert")}, {"compress", N_("Compression")}, {"uncompress", N_("Décompression")},
        {"make_image", N_("Création d'image")}, {"make_pkg", N_("Création d'un paquet .pkg")}, {"extract_image", N_("Extraction d'image")},
        {"validate_image", N_("Vérification d'image")}, {"read_speed_test", N_("Test de vitesse")}, {"import_switch", N_("Synchro Switch")},
        {"export_switch", N_("Synchro Switch")}, {"files_copy", N_("Fichiers · copie")}, {"files_move", N_("Fichiers · déplacement")},
        {"files_delete", N_("Fichiers · suppression")}, {"game_uninstall", N_("Désinstallation")}, {"install_job", N_("Installation")},
        {"push", N_("Mise à jour de Backup Center")}, {"auto:reboot", N_("Redémarrer chaque nuit")}, {"auto:update_self", N_("Mettre à jour la nuit")},
        {"auto:update_peers", N_("Mettre à jour les autres PS5")}};
    for (const auto& [k2, v] : names) if (k == k2) return v;
    return nullptr;
}
std::string day_text(std::int64_t t) {
    const std::time_t now = std::time(nullptr), tt = static_cast<std::time_t>(t);
    std::tm a{}, b{};
    localtime_r(&now, &a);
    localtime_r(&tt, &b);
    const int da = a.tm_year * 400 + a.tm_yday, db = b.tm_year * 400 + b.tm_yday;
    if (da == db) return tr("Aujourd'hui");
    if (da - db == 1) return tr("Hier");
    char s[16];
    std::strftime(s, sizeof s, "%d/%m", &b);
    return s;
}
}  // namespace

void Ui::draw_history(Surface& s) {
    std::string who = tr("cette PS5");
    for (const auto& c : snap_->consoles) if (!c.here && c.id == snap_->hist_of) who = console_name(c);
    const bool ready = snap_->hist_loaded;
    const auto& hs = snap_->hist;
    draw_title(s, trf("Consoles › Historique · %s", who.c_str()), !ready ? std::string(tr("Lecture…")) : trf("%d événements · 30 derniers jours", static_cast<int>(hs.size())));
    const int y0 = 236, w = 1920 - margin * 2, n = ready ? static_cast<int>(hs.size()) : 0;
    if (ready && !n) para(s, margin, y0, snap_->hist_of == "here" ? tr("Rien dans l'historique pour l'instant : les copies, envois et mises à jour s'afficheront ici, par jour.")
                                                                  : tr("Rien pour l'instant : ce que cette PS5 a envoyé ou copié vers elle, et ses mises à jour, s'afficheront ici."), app::body, col::muted, w, 3);
    hist_sel_ = std::clamp(hist_sel_, 0, std::max(0, n - 1));
    const int first = std::max(0, hist_sel_ - 5);
    int y = y0;
    std::string day;
    for (int i = first; i < n && y < 900; ++i) {
        const auto& e = hs[static_cast<std::size_t>(i)];
        const std::string d = day_text(e.t);
        if (d != day) { day = d; s.text(font_, margin, y + 4, d, app::small, col::light); y += 44; }
        card(s, margin, y, w, 76, i == hist_sel_);
        char hmn[8];
        { const std::time_t tt = static_cast<std::time_t>(e.t); std::tm tmv{}; localtime_r(&tt, &tmv); std::strftime(hmn, sizeof hmn, "%H:%M", &tmv); }
        s.text(font_, margin + 28, y + 22, hmn, app::small, col::muted, 120);
        const char* k = event_kind(e.kind);
        const std::string what = k ? std::string(tr(k)) : e.kind;
        if (e.kind == "power_on") {  // allumée quand : de… à… (à 10 min près)
            const std::int64_t to = std::atoll(e.detail.c_str());
            char hm2[8];
            { const std::time_t tt = static_cast<std::time_t>(to); std::tm tmv{}; localtime_r(&tt, &tmv); std::strftime(hm2, sizeof hm2, "%H:%M", &tmv); }
            const std::string dur = minutes_text(std::max<std::int64_t>(0, to - e.t) / 60);
            s.text(font_, margin + 160, y + 14, e.state == "running" ? trf("Allumée depuis %s (%s)", hmn, dur.c_str()) : trf("Allumée de %s à %s environ (%s)", hmn, hm2, dur.c_str()), app::body, col::text, w - 700);
            pill(s, margin + w - 28, y + 38, e.state == "running" ? tr("allumée") : tr("éteinte"), e.state == "running" ? col::ok : col::muted);
            y += 86;
            continue;
        }
        s.text(font_, margin + 160, y + 14, (e.title.empty() ? what : what + " · " + e.title) + (e.where.empty() ? std::string() : " → " + e.where), app::body, col::text, w - 700);
        const std::string st = e.kind.rfind("auto:", 0) == 0 ? result_text(e.detail)
                             : e.state == "done" ? std::string(tr("faite")) : e.state == "failed" ? (e.detail.empty() ? std::string(tr("échec")) : trf("échec : %s", e.detail.c_str()))
                             : e.state == "cancelled" ? std::string(tr("annulée")) : std::string(tr("en cours"));
        pill(s, margin + w - 28, y + 38, st, e.state == "done" ? col::ok : e.state == "failed" ? col::bad : e.state == "cancelled" ? col::muted : col::light);
        y += 86;
    }
    draw_footer(s, {{3, tr("Actualiser")}, {1, tr("Retour")}});
}

// ---- Sessions de jeu (lot 62) ------------------------------------------------------------------------------------
namespace {
std::string minutes_text(std::int64_t m) {
    if (m < 60) return trf("%d min", static_cast<int>(m));
    char mm[8];
    std::snprintf(mm, sizeof mm, "%02lld", static_cast<long long>(m % 60));
    return trf("%d h %s", static_cast<int>(m / 60), mm);  // « 1 h 05 » ; arabe « 1 س 05 د » : se lit juste dans une phrase
}
std::string clock_text(std::int64_t t) {
    char b[8];
    const std::time_t tt = static_cast<std::time_t>(t);
    std::tm tmv{};
    localtime_r(&tt, &tmv);
    std::strftime(b, sizeof b, "%H:%M", &tmv);
    return b;
}
}  // namespace

void Ui::open_sessions(const std::string& id, const std::string& tid, std::string title, std::string who) {
    sess_ = true; sess_sel_ = 0; sess_id_ = id; sess_tid_ = tid; sess_title_ = std::move(title); sess_who_ = std::move(who);
    model_.sessions_of(id, tid);
}

void Ui::input_sessions(std::uint32_t k) {
    if (k & key::circle) { sess_ = false; return; }
    if (k & key::triangle) { sess_sel_ = 0; model_.sessions_of(sess_id_, sess_tid_); return; }
    const int n = snap_->sess_loaded ? static_cast<int>(snap_->sessions.size()) : 0;
    if (k & key::down) sess_sel_ = std::min(std::max(0, n - 1), sess_sel_ + 1);
    if (k & key::up) sess_sel_ = std::max(0, sess_sel_ - 1);
    if (k & key::right) sess_sel_ = std::min(std::max(0, n - 1), sess_sel_ + 8);
    if (k & key::left) sess_sel_ = std::max(0, sess_sel_ - 8);
}

void Ui::draw_sessions(Surface& s) {
    const bool ready = snap_->sess_loaded && snap_->sess_of == sess_id_ && snap_->sess_title == sess_tid_;
    const auto& v = snap_->sessions;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    std::int64_t m7 = 0, m30 = 0;
    if (ready) for (const auto& x : v) { if (x.start >= now - 7 * 86400) m7 += x.minutes; if (x.start >= now - 30 * 86400) m30 += x.minutes; }
    const std::string totals = !ready ? std::string(tr("Lecture…")) : snap_->sess_state || v.empty() ? std::string()
                             : trf("7 jours : %s · 30 jours : %s", minutes_text(m7).c_str(), minutes_text(m30).c_str());
    draw_title(s, sess_title_, sess_who_.empty() ? totals : totals.empty() ? sess_who_ : sess_who_ + " · " + totals);
    const int y0 = 236, w = 1920 - margin * 2, n = ready && !snap_->sess_state ? static_cast<int>(v.size()) : 0;
    if (ready && snap_->sess_state == 1) para(s, margin, y0, tr("Le moteur de cette PS5 ne relève pas encore les sessions de jeu : mettez Backup Center à jour sur cette PS5."), app::body, col::warn, w, 3);
    else if (ready && snap_->sess_state == 2) para(s, margin, y0, tr("Lecture impossible : la PS5 ne répond pas. Réessayez avec △."), app::body, col::bad, w, 3);
    else if (ready && !n) s.text(font_, margin, y0, tr("Aucune session de jeu relevée pour l'instant."), app::body, col::muted);
    sess_sel_ = std::clamp(sess_sel_, 0, std::max(0, n - 1));
    const int first = std::max(0, sess_sel_ - 4);  // cinq lignes avec leur jour tiennent toujours : la ligne choisie reste visible
    int y = y0;
    std::string day;
    for (int i = first; i < n; ++i) {
        const auto& x = v[static_cast<std::size_t>(i)];
        const std::string d = day_text(x.start);
        if (y + (d != day ? 44 : 0) + 76 > 950) break;  // la place jusqu'à la note du bas
        if (d != day) {  // le jour, et son total
            day = d;
            std::int64_t dm = 0;
            for (const auto& o : v) if (day_text(o.start) == d) dm += o.minutes;
            s.text(font_, margin, y + 4, d + " · " + minutes_text(dm), app::small, col::light);
            y += 44;
        }
        card(s, margin, y, w, 76, i == sess_sel_);
        ltr_text(s, margin + 28, y + 22, clock_text(x.start) + " – " + (x.open ? std::string("…") : clock_text(x.end > 0 ? x.end : x.start + x.minutes * 60)), app::small, col::muted);
        const std::string what = sess_tid_.empty() ? (x.name.empty() ? x.title : x.name) : std::string();
        const std::string line = what.empty() ? x.account : x.account.empty() ? what : what + " · " + x.account;
        s.text(font_, margin + 260, y + 14, line, app::body, col::text, w - 560);
        const int dw = Surface::measure(minutes_text(x.minutes), app::body);
        s.text(font_, margin + w - 28 - dw, y + 14, minutes_text(x.minutes), app::body, col::text);
        if (x.open) pill(s, margin + w - 28 - dw - 20, y + 38, tr("en cours"), col::ok);  // la partie en cours
        y += 86;
    }
    if (n) s.text(font_, margin, 960, tr("Compté par notre moteur quand un jeu est au premier plan."), app::small, col::muted);
    draw_footer(s, {{3, tr("Actualiser")}, {1, tr("Retour")}});
}

// ---- Amis --------------------------------------------------------------------------------------------------------
// Les droits sont vérifiés par le moteur qui reçoit la demande ; un ami ne peut jamais toucher la console elle-même.
namespace {
// Refus du moteur affichés au journal (traduits) : N_ pour qu'ils soient dans les catalogues.
[[maybe_unused]] const char* const engine_refusals[] = {N_("droit manquant"), N_("accès d'ami terminé")};
[[maybe_unused]] const char* const extend_labels[] = {N_("Renouveler…"), N_("Prolonger…")};
const char* const right_names[][2] = {{"see", N_("voir la console")}, {"library", N_("voir sa bibliothèque")}, {"send", N_("envoyer")}, {"receive", N_("recevoir")}};
std::string date_text(std::int64_t t) {
    char b[32];
    const std::time_t tt = static_cast<std::time_t>(t);
    std::tm tmv{};
    localtime_r(&tt, &tmv);
    std::strftime(b, sizeof b, "%d/%m/%Y", &tmv);
    return b;
}
std::string time_text(std::int64_t t) {
    char b[32];
    const std::time_t tt = static_cast<std::time_t>(t);
    std::tm tmv{};
    localtime_r(&tt, &tmv);
    std::strftime(b, sizeof b, "%d/%m %H:%M", &tmv);  // « 16/11 21:40 » (charte)
    return b;
}
// Ce qu'un ami a demandé, en mots (sinon la route elle-même).
std::string what_text(const std::string& what) {
    const auto sp = what.find(' ');
    const std::string path = sp == std::string::npos ? what : what.substr(sp + 1);
    if (path.rfind("/api/v2/places", 0) == 0) return tr("Voir l'espace des disques");
    if (path.rfind("/api/v2/app/foreground", 0) == 0) return tr("Voir ce qui est ouvert");
    if (path.rfind("/api/v2/items", 0) == 0) return tr("Voir la bibliothèque");
    if (path.rfind("/api/v2/cover", 0) == 0) return tr("Voir une jaquette");
    if (path.rfind("/api/v2/tools", 0) == 0) return tr("Voir les processus");
    if (path.rfind("/api/v2/settings", 0) == 0) return tr("Lire les réglages");
    if (path.rfind("/api/v2/power", 0) == 0) return tr("Éteindre ou redémarrer");
    if (path.rfind("/api/v2/app/close", 0) == 0) return tr("Fermer une appli");
    return what;
}
}  // namespace

std::string Ui::rights_text(const std::vector<std::string>& rights) const {
    std::string out;
    for (const auto& rn : right_names)
        if (std::find(rights.begin(), rights.end(), rn[0]) != rights.end()) out += (out.empty() ? "" : " · ") + std::string(tr(rn[1]));
    return out.empty() ? std::string(tr("aucun droit")) : out;
}

std::string Ui::until_text(std::int64_t expires) const {
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    if (!expires) return tr("sans fin");
    if (expires <= now) return trf("accès terminé le %s", date_text(expires).c_str());
    return trf("jusqu'au %s", date_text(expires).c_str());
}

void Ui::pick_rights(std::string title, std::function<void(std::vector<std::string>)> then) {
    auto go = [then](std::vector<std::string> r) { return [then, r] { then(r); }; };
    open_dialog(std::move(title), tr("Un ami ne peut jamais éteindre ni redémarrer la console, ouvrir ou fermer une appli, voir les processus ni rien supprimer. Envoyer et recevoir des copies : acceptés par le moteur bientôt, avec une acceptation à la télé à chaque envoi."),
                {{tr("Voir la console"), go({"see"})},
                 {tr("Voir la console et sa bibliothèque"), go({"see", "library"})},
                 {tr("Voir, bibliothèque, envoyer et recevoir"), go({"see", "library", "send", "receive"})},
                 {tr("Annuler"), nullptr}}, true);
}

void Ui::pick_days(std::string title, std::function<void(int)> then) {
    auto go = [then](int d) { return [then, d] { then(d); }; };
    open_dialog(std::move(title), tr("Les droits s'arrêtent seuls à la fin ; vous pourrez prolonger."),
                {{tr("1 jour"), go(1)}, {tr("1 semaine"), go(7)}, {tr("1 mois"), go(30)}, {tr("Sans fin"), go(0)}, {tr("Annuler"), nullptr}}, true);
}

void Ui::invite_friend() {
    pick_rights(tr("Inviter un ami : ses droits"), [this](std::vector<std::string> rights) {
        pick_days(tr("Inviter un ami : jusqu'à quand ?"), [this, rights](int days) {
            const std::string summary = rights_text(rights) + " · " + (days == 1 ? std::string(tr("1 jour")) : days == 7 ? std::string(tr("1 semaine")) : days == 30 ? std::string(tr("1 mois"))
                                                                      : days ? trf("%d jours", days) : std::string(tr("sans fin")));
            open_dialog(tr("Créer un code d'invitation ?"), summary, {{tr("Créer le code"), [this, rights, days] {
                pbc::Json b = pbc::Json::object(), rr = pbc::Json::array();
                for (const auto& r : rights) rr.push(r);
                b.set("rights", rr); b.set("days", static_cast<std::int64_t>(days));
                auto step = pending_step_;
                auto mu = pending_mu_;
                model_.request("POST", "/api/v2/link/invite-friend", b.dump(), [this, step, mu](const std::string& err, const pbc::Json& j) {
                    std::lock_guard<std::mutex> l(*mu);
                    if (!err.empty()) { *step = [this, err] { toast(err); }; return; }
                    std::string code = j["code"].as_string();
                    if (code.size() == 6) code = code.substr(0, 3) + " " + code.substr(3);
                    std::vector<std::string> rr;
                    for (const auto& r : j["rights"].items()) rr.push_back(r.as_string());
                    const std::string note = std::string(tr("À entrer dans les 10 minutes sur l'appareil de votre ami : PS5 Center ou Backup Center › Paramètres → Appareils.")) + " " +
                                             rights_text(rr) + " · " + until_text(j["until"].as_int());
                    *step = [this, code, note] { open_dialog(trf("Code d'invitation : %s", code.c_str()), note, {{tr("OK"), [this] { model_.refresh_now(); }}}); };
                });
            }}, {tr("Annuler"), nullptr}});
        });
    });
}

void Ui::open_friend(const Snapshot::Friend& f) {
    const std::string id = f.id, name = f.name.empty() ? std::string(tr("Ami")) : f.name;
    const bool ended = f.expires && f.expires <= static_cast<std::int64_t>(std::time(nullptr));
    auto set = [this](std::string id, pbc::Json body) {
        body.set("device", id);
        model_.command("POST", "/api/v2/link/friend", body.dump(), [this](const std::string& err) {
            std::lock_guard<std::mutex> l(*pending_mu_);
            *pending_toast_ = err.empty() ? std::string(tr("Enregistré")) : err;
            model_.refresh_now();
        });
    };
    std::vector<Choice> acts;
    acts.push_back({tr("Changer ses droits…"), [this, id, name, set] {
        pick_rights(trf("Droits de %s", name.c_str()), [id, set](std::vector<std::string> rights) {
            pbc::Json b = pbc::Json::object(), rr = pbc::Json::array();
            for (const auto& r : rights) rr.push(r);
            b.set("rights", rr);
            set(id, b);
        });
    }});
    acts.push_back({tr(ended ? "Renouveler…" : "Prolonger…"), [this, id, name, set] {
        pick_days(trf("Accès de %s : jusqu'à quand ?", name.c_str()), [id, set](int days) {
            pbc::Json b = pbc::Json::object();
            b.set("days", static_cast<std::int64_t>(days));
            set(id, b);
        });
    }});
    acts.push_back({tr("Journal"), [this, id, name] { journal_ = true; journal_name_ = name; journal_sel_ = 0; model_.journal_of(id); }});
    acts.push_back({tr("Retirer l'accès…"), [this, id, name] {
        open_dialog(trf("Retirer l'accès de %s ?", name.c_str()), tr("Immédiat : son appareil ne pourra plus rien demander à cette PS5. Pour revenir, il faudra une nouvelle invitation."),
                    {{tr("Retirer l'accès"), [this, id, name] { run("POST", "/api/v2/devices/" + id + "/forget", "{}", trf("Accès de %s retiré", name.c_str())); }, true}, {tr("Annuler"), nullptr}});
    }, true});
    acts.push_back({tr("Fermer"), nullptr});
    open_dialog(name, rights_text(f.rights) + " · " + until_text(f.expires), std::move(acts), true);  // un menu : le curseur sur le premier choix
}

void Ui::input_friends(std::uint32_t k) {
    if (journal_) {
        if (k & key::circle) { journal_ = false; return; }
        if (k & key::triangle) { model_.journal_of(snap_->journal_of); return; }
        const int n = static_cast<int>(snap_->journal.size());
        if (k & key::down) journal_sel_ = std::min(std::max(0, n - 1), journal_sel_ + 1);
        if (k & key::up) journal_sel_ = std::max(0, journal_sel_ - 1);
        return;
    }
    if (offer_view_) { input_offers(k); return; }
    if (k & key::circle) return;  // C26 : ○ remonte d'un niveau, jamais « retour à Maison »
    if (k & key::triangle) { model_.refresh_now(); toast(tr("Actualisation…")); return; }
    const auto rows = friend_rows();
    const int n = static_cast<int>(rows.size());
    if (k & key::down) friend_sel_ = std::min(n - 1, friend_sel_ + 1);
    if (k & key::up) friend_sel_ = std::max(0, friend_sel_ - 1);
    friend_sel_ = std::clamp(friend_sel_, 0, n - 1);
    if (k & key::cross) {
        const FriendRow r = rows[static_cast<std::size_t>(friend_sel_)];
        if (r.type == 0) { offer_view_ = 1; offer_sel_ = 0; }
        else if (r.type == 1) invite_friend();
        else if (r.type == 2) open_friend(snap_->friends[static_cast<std::size_t>(r.idx)]);
        else { offer_view_ = 2; offer_sel_ = 0; send_host_ = snap_->hosts[static_cast<std::size_t>(r.idx)].id; model_.sendables_load(send_host_); }
    }
}

void Ui::draw_friends(Surface& s) {
    const auto& fr = snap_->friends;
    draw_title(s, tr("Amis"), !snap_->friends_loaded ? std::string(tr("Lecture…")) : fr.empty() ? std::string(tr("Aucun ami pour l'instant"))
                                                                                                : trf("%d amis · leurs droits s'arrêtent seuls", static_cast<int>(fr.size())));
    const auto rows = friend_rows();
    const int lw = 1060, y0 = 236, n = static_cast<int>(rows.size());
    friend_sel_ = std::clamp(friend_sel_, 0, n - 1);
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    const int first = std::max(0, friend_sel_ - 5);
    int y = y0;
    for (int i = first; i < n && i < first + 6; ++i) {
        const bool f = i == friend_sel_;
        const FriendRow r = rows[static_cast<std::size_t>(i)];
        if (r.type == 0) {
            card(s, margin, y, lw, 104, f);
            s.rect(margin, y, 6, 104, col::warn, 3);
            s.text(font_, margin + 30, y + 18, trf("À accepter · %d", snap_->offers_waiting()), app::body, col::warn, lw - 400);
            s.text(font_, margin + 30, y + 60, tr("Des amis veulent vous envoyer une copie : rien n'arrive sans votre accord"), app::small, col::muted, lw - 60);
        } else if (r.type == 3) {
            const auto& h = snap_->hosts[static_cast<std::size_t>(r.idx)];
            int waiting = 0;
            for (const auto& o : snap_->offers_out) if (o.peer == h.id && o.state == "waiting") ++waiting;
            card(s, margin, y, lw, 104, f, !h.online || !h.can_send);
            s.text(font_, margin + 30, y + 18, h.name.empty() ? std::string(tr("Ami")) : h.name, app::body, h.online ? col::text : col::muted, lw - 400);
            s.text(font_, margin + 30, y + 60, trf("Vous êtes invité chez lui · %s", until_text(h.expires).c_str()), app::small, col::muted, lw - 400);
            pill(s, margin + lw - 28, y + 52, !h.can_send ? std::string(tr("envoi non autorisé")) : !h.online ? std::string(tr("hors ligne")) : waiting ? trf("%d en attente", waiting) : std::string(tr("Lui envoyer…")),
                 !h.can_send || !h.online ? col::off : waiting ? col::warn : col::accent);
        } else if (r.type == 1) {
            card(s, margin, y, lw, 104, f);
            s.text(font_, margin + 30, y + 18, tr("Inviter un ami…"), app::body, col::accent, lw - 60);
            s.text(font_, margin + 30, y + 60, tr("Ses droits, une durée, puis un code à 6 chiffres"), app::small, col::muted, lw - 60);
        } else {
            const auto& x = fr[static_cast<std::size_t>(r.idx)];
            const bool ended = x.expires && x.expires <= now, soon = x.expires > now && x.expires - now < 7 * 86400;
            card(s, margin, y, lw, 104, f, ended);
            s.text(font_, margin + 30, y + 18, x.name.empty() ? std::string(tr("Ami")) : x.name, app::body, ended ? col::muted : col::text, lw - 400);
            s.text(font_, margin + 30, y + 60, rights_text(x.rights), app::small, col::muted, lw - 400);
            pill(s, margin + lw - 28, y + 52, ended ? std::string(tr("accès terminé")) : soon ? trf("fin dans %d j", static_cast<int>((x.expires - now + 86399) / 86400)) : until_text(x.expires),
                 ended ? col::bad : soon ? col::warn : col::light);
        }
        y += 120;
    }
    const int px = 1920 - margin - 560, pw = 560;
    s.rect(px, y0, pw, 520, rgb(255, 255, 255, 10), 26);
    s.outline(px, y0, pw, 520, col::line, 26, 2);
    s.text(font_, px + 28, y0 + 26, tr("UN AMI PEUT"), app::small, col::light);
    int ny = y0 + 64 + para(s, px + 28, y0 + 64, snap_->offers_wait ? std::string(tr("voir la console, sa bibliothèque ; bientôt échanger des copies (acceptées à la télé). Seulement ce que vous cochez, jusqu'à la date choisie."))
                                                                    : std::string(tr("voir la console, sa bibliothèque, vous proposer des parties et des jeux, acceptés à la télé. Seulement ce que vous cochez, jusqu'à la date choisie.")),
                            app::body, col::text, pw - 56, 6);
    s.text(font_, px + 28, ny + 24, tr("JAMAIS"), app::small, col::light);
    ny += 62 + para(s, px + 28, ny + 62, tr("éteindre, redémarrer, ouvrir ou fermer une appli, voir les processus, supprimer. Le moteur de cette PS5 le refuse et le note au journal."), app::body, col::muted, pw - 56, 6);
    draw_footer(s, {{0, tr("Choisir")}, {3, tr("Actualiser")}, {2, hub_next_name()}, {-1, "L1 / R1 " + std::string(tr("onglets"))}});
}

void Ui::draw_journal(Surface& s) {
    const bool ready = snap_->journal_loaded;
    const auto& jl = snap_->journal;
    draw_title(s, trf("Amis › Journal · %s", journal_name_.c_str()), !ready ? std::string(tr("Lecture…")) : trf("%d demandes · 90 jours gardés", static_cast<int>(jl.size())));
    const int y0 = 236, w = 1920 - margin * 2, n = ready ? static_cast<int>(jl.size()) : 0;
    if (ready && !n) s.text(font_, margin, y0, tr("Aucune demande de cet ami pour l'instant."), app::body, col::muted);
    journal_sel_ = std::clamp(journal_sel_, 0, std::max(0, n - 1));
    const int first = std::max(0, journal_sel_ - 7);
    int y = y0;
    for (int i = first; i < n && i < first + 8; ++i) {
        const auto& e = jl[static_cast<std::size_t>(i)];
        card(s, margin, y, w, 76, i == journal_sel_);
        s.text(font_, margin + 28, y + 20, time_text(e.t), app::small, col::muted, 300);
        s.text(font_, margin + 340, y + 16, what_text(e.what), app::body, col::text, w - 800);
        pill(s, margin + w - 28, y + 38, e.ok ? std::string(tr("accepté")) : trf("refusé : %s", tr(e.why.c_str())), e.ok ? col::ok : col::warn);
        y += 86;
    }
    draw_footer(s, {{3, tr("Actualiser")}, {1, tr("Retour")}});
}

// ---- Envoi entre amis, à accepter (attend le moteur : routes proposées dans la conception) ----

std::vector<Ui::FriendRow> Ui::friend_rows() const {
    std::vector<FriendRow> out;
    if (snap_->offers_waiting()) out.push_back({0, -1});
    out.push_back({1, -1});
    for (int i = 0; i < static_cast<int>(snap_->friends.size()); ++i) out.push_back({2, i});
    for (int i = 0; i < static_cast<int>(snap_->hosts.size()); ++i) out.push_back({3, i});
    return out;
}

std::vector<const Snapshot::Offer*> Ui::waiting_in() const {
    std::vector<const Snapshot::Offer*> out;
    for (const auto& o : snap_->offers_in) if (o.state == "waiting") out.push_back(&o);
    return out;
}

void Ui::offer_act(const std::string& id, const std::string& action, pbc::Json body, std::string done_text) {
    auto pending = pending_toast_;
    auto mu = pending_mu_;
    model_.command("POST", "/api/v2/link/friend-offers/" + id + "/" + action, body.dump(), [this, pending, mu, done_text](const std::string& err) {
        std::lock_guard<std::mutex> l(*mu);
        *pending = err.empty() ? done_text : err;
        model_.refresh_now();
    });
}

void Ui::open_incoming(const Snapshot::Offer& o) {
    const std::string id = o.id, from = o.peer_name.empty() ? std::string(tr("Ami")) : o.peer_name, title = o.title.empty() ? o.tid : o.title;
    std::uint64_t free = 0;
    for (const auto& c : snap_->consoles) if (c.here) free = c.free;
    const bool game = o.kind == "game";
    const bool fits = !game || !free || free >= o.bytes + o.bytes / 20;  // taille annoncée + 5 % ; place inconnue : le moteur revérifie
    auto refuse = [this, id] { offer_act(id, "refuse", pbc::Json::object(), tr("Proposition refusée")); };
    std::vector<Choice> ch;
    std::string note;
    if (game) {
        note = trf("« %s » · %s · place libre ici : %s", title.c_str(), size_text(o.bytes).c_str(), free ? size_text(free).c_str() : tr("inconnue")) + ". " +
               (fits ? std::string(tr("Copie vérifiée, puis installation ; rien n'est remplacé. Un jeu ouvert : l'installation attend la fin de la partie."))
                     : std::string(tr("Pas assez de place ici : faites de la place dans Jeux, puis acceptez depuis Amis.")));
        if (fits) ch.push_back({tr("Accepter"), [this, id, title] { offer_act(id, "accept", pbc::Json::object(), trf("« %s » acceptée : il peut maintenant vous l'envoyer.", title.c_str())); }});
        else ch.push_back({tr("Accepter (pas assez de place)"), [this] { toast(tr("Pas assez de place ici")); }});
    } else {
        note = trf("« %s » · une partie · %s", title.c_str(), size_text(o.bytes).c_str()) + ". " +
               std::string(tr("La partie actuelle du compte choisi est sauvegardée d'abord (copie restaurable)."));
        ch.push_back({tr("Accepter… (choisir le compte)"), [this, id, title] { choose_account(id, title); }});
    }
    ch.push_back({tr("Plus tard"), nullptr});
    ch.push_back({tr("Refuser"), refuse, true});
    open_dialog(game ? trf("%s veut vous envoyer un jeu", from.c_str()) : trf("%s veut vous envoyer une partie", from.c_str()), note, std::move(ch));  // from : le nom de son appareil
    dialog_->on_circle = refuse;
}

void Ui::choose_account(const std::string& id, const std::string& title) {
    if (snap_->accounts.empty()) { toast(tr("Aucun compte trouvé sur cette PS5")); return; }
    std::vector<Choice> ch;
    for (const auto& a : snap_->accounts) {
        const std::string uid = a.id, name = a.name.empty() ? a.id : a.name;
        ch.push_back({name, [this, id, title, uid, name] {
            open_dialog(trf("Restaurer la partie reçue sur %s ?", name.c_str()),
                        trf("« %s » : la partie actuelle de %s pour ce jeu est sauvegardée d'abord, puis la partie reçue est restaurée, re-signée pour ce compte. Jamais pendant une partie : la restauration attend que le jeu soit fermé.", title.c_str(), name.c_str()),
                        {{tr("Accepter"), [this, id, uid, name] {
                             pbc::Json b = pbc::Json::object();
                             b.set("user_id", uid);
                             offer_act(id, "accept", b, trf("Acceptée : la partie sera restaurée sur %s.", name.c_str()));
                         }},
                         {tr("Annuler"), nullptr}});
        }});
    }
    ch.push_back({tr("Annuler"), nullptr});
    open_dialog(tr("Sur quel compte ?"), tr("La partie reçue remplacera celle de ce compte, après une sauvegarde."), std::move(ch), true);
}

void Ui::propose(const Snapshot::Host& h, const Snapshot::Sendable& x) {
    const std::string name = h.name.empty() ? std::string(tr("Ami")) : h.name;
    if (!h.can_send) { toast(tr("cet ami ne vous a pas autorisé à lui envoyer des copies")); return; }
    if (!h.online) { toast(trf("%s ne répond pas : réessayez quand sa PS5 sera allumée.", name.c_str())); return; }
    if (x.kind == "game" && h.free >= 0 && static_cast<std::uint64_t>(h.free) < x.bytes + x.bytes / 20) { toast(tr("Pas assez de place chez lui")); return; }
    int waiting = 0;
    for (const auto& o : snap_->offers_out) if (o.peer == h.id && o.state == "waiting") ++waiting;
    if (waiting >= 5) { toast(tr("5 propositions attendent déjà sa réponse")); return; }
    const std::string what = x.kind == "game" ? trf("Jeu · %s · format automatique", size_text(x.bytes).c_str()) : trf("Partie · %s", size_text(x.bytes).c_str());
    const std::string inst = h.id, key = x.key, kind = x.kind;
    open_dialog(trf("Proposer « %s » ?", x.title.c_str()), trf("À %s · %s", name.c_str(), what.c_str()) + ". " + std::string(tr("Rien ne part maintenant : il reçoit une proposition à accepter à sa télé (24 h).")),
                {{tr("Proposer l'envoi"), [this, inst, key, kind] {
                     pbc::Json b = pbc::Json::object();
                     b.set("instance", inst); b.set("item", key); b.set("kind", kind);  // « save » : la partie seule, même d'un jeu installé
                     auto pending = pending_toast_;
                     auto mu = pending_mu_;
                     model_.command("POST", "/api/v2/link/friend-offer", b.dump(), [this, pending, mu](const std::string& err) {
                         std::lock_guard<std::mutex> l(*mu);
                         *pending = err.empty() ? std::string(tr("Proposition envoyée : en attente de sa réponse")) : err;
                         model_.refresh_now();
                     });
                 }},
                 {tr("Annuler"), nullptr}});
}

namespace {
const char* offer_state(const std::string& st) {
    if (st == "waiting") return N_("en attente de sa réponse");
    if (st == "accepted") return N_("acceptée");
    if (st == "refused") return N_("refusée");
    if (st == "expired") return N_("expirée");
    if (st == "cancelled") return N_("annulée");
    if (st == "sending") return N_("envoi en cours");
    return N_("reçue chez lui");  // done
}
}  // namespace

void Ui::input_offers(std::uint32_t k) {
    if (k & key::circle) { offer_view_ = 0; return; }
    if (k & key::triangle) { model_.refresh_now(); if (offer_view_ == 2) model_.sendables_load(send_host_); toast(tr("Actualisation…")); return; }
    if (offer_view_ == 1) {
        const auto q = waiting_in();
        const int n = static_cast<int>(q.size());
        if (k & key::down) offer_sel_ = std::min(std::max(0, n - 1), offer_sel_ + 1);
        if (k & key::up) offer_sel_ = std::max(0, offer_sel_ - 1);
        if ((k & key::cross) && n) open_incoming(*q[static_cast<std::size_t>(std::clamp(offer_sel_, 0, n - 1))]);
        return;
    }
    const Snapshot::Host* h = nullptr;
    for (const auto& x : snap_->hosts) if (x.id == send_host_) h = &x;
    if (!h) { offer_view_ = 0; return; }
    std::vector<const Snapshot::Offer*> mine;
    for (const auto& o : snap_->offers_out) if (o.peer == h->id) mine.push_back(&o);
    const int n = static_cast<int>(mine.size() + snap_->sendables.size());
    if (k & key::down) offer_sel_ = std::min(std::max(0, n - 1), offer_sel_ + 1);
    if (k & key::up) offer_sel_ = std::max(0, offer_sel_ - 1);
    if (!(k & key::cross) || !n) return;
    const int i = std::clamp(offer_sel_, 0, n - 1);
    if (i < static_cast<int>(mine.size())) {  // acceptée : l'envoi part sur demande (copie vérifiée, suivie dans l'historique)
        const auto& o = *mine[static_cast<std::size_t>(i)];
        if (o.state != "accepted") return;
        const std::string id = o.id, name = h->name.empty() ? std::string(tr("Ami")) : h->name;
        open_dialog(trf("Envoyer « %s » maintenant ?", o.title.c_str()), trf("%s a accepté. La copie part vérifiée ; sa PS5 l'installe ou la restaure ensuite.", name.c_str()),
                    {{tr("Envoyer maintenant"), [this, id] { offer_act(id, "send", pbc::Json::object(), tr("Envoi en cours : suivi dans l'historique")); }}, {tr("Annuler"), nullptr}});
        return;
    }
    propose(*h, snap_->sendables[static_cast<std::size_t>(i - static_cast<int>(mine.size()))]);
}

void Ui::draw_queue(Surface& s) {
    const auto q = waiting_in();
    const int n = static_cast<int>(q.size()), w = 1920 - margin * 2;
    draw_title(s, tr("Amis › À accepter"), n ? trf("%d propositions · chacune attend 24 h", n) : std::string());
    if (!n) s.text(font_, margin, 236, tr("Rien à accepter pour l'instant."), app::body, col::muted);
    offer_sel_ = std::clamp(offer_sel_, 0, std::max(0, n - 1));
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    const int first = std::max(0, offer_sel_ - 5);
    int y = 236;
    for (int i = first; i < n && i < first + 6; ++i) {
        const auto& o = *q[static_cast<std::size_t>(i)];
        card(s, margin, y, w, 104, i == offer_sel_);
        s.text(font_, margin + 30, y + 18, "« " + (o.title.empty() ? o.tid : o.title) + " »", app::body, col::text, w - 500);
        s.text(font_, margin + 30, y + 60, trf("%s · %s · %s", o.peer_name.c_str(), o.kind == "game" ? tr("un jeu") : tr("une partie"), size_text(o.bytes).c_str()), app::small, col::muted, w - 500);
        const int h = o.expires > now ? static_cast<int>((o.expires - now + 3599) / 3600) : 0;
        pill(s, margin + w - 28, y + 52, trf("encore %d h", h), h <= 3 ? col::warn : col::light);
        y += 120;
    }
    draw_footer(s, {{0, tr("Répondre")}, {3, tr("Actualiser")}, {1, tr("Retour")}});
}

void Ui::draw_send(Surface& s) {
    const Snapshot::Host* h = nullptr;
    for (const auto& x : snap_->hosts) if (x.id == send_host_) h = &x;
    if (!h) return;
    const std::string name = h->name.empty() ? std::string(tr("Ami")) : h->name;
    std::vector<const Snapshot::Offer*> mine;
    for (const auto& o : snap_->offers_out) if (o.peer == h->id) mine.push_back(&o);
    const auto& items = snap_->sendables;
    const int nm = static_cast<int>(mine.size()), n = nm + static_cast<int>(items.size());
    draw_title(s, trf("Amis › Envoyer à %s", name.c_str()), !snap_->sendables_loaded ? std::string(tr("Lecture de vos parties et de vos jeux…")) : tr("Vos parties et vos jeux : il accepte à sa télé"));
    const int lw = 1060, y0 = 236;
    offer_sel_ = std::clamp(offer_sel_, 0, std::max(0, n - 1));
    const int first = std::max(0, offer_sel_ - 6);
    int y = y0;
    for (int i = first; i < n && i < first + 7; ++i) {
        const bool f = i == offer_sel_;
        card(s, margin, y, lw, 88, f);
        if (i < nm) {
            const auto& o = *mine[static_cast<std::size_t>(i)];
            const bool good = o.state == "accepted" || o.state == "sending" || o.state == "done", bad = o.state == "refused";
            s.rect(margin, y, 6, 88, o.state == "waiting" ? col::warn : good ? col::ok : col::muted, 3);
            s.text(font_, margin + 28, y + 12, "« " + o.title + " »", app::body, col::text, lw - 420);
            s.text(font_, margin + 28, y + 52, trf("Proposée · %s · %s", o.kind == "game" ? tr("un jeu") : tr("une partie"), size_text(o.bytes).c_str()), app::small, col::muted, lw - 420);
            pill(s, margin + lw - 28, y + 44, o.state == "accepted" ? std::string(tr("acceptée · Envoyer maintenant")) : std::string(tr(offer_state(o.state))),
                 o.state == "waiting" ? col::warn : good ? col::ok : bad ? col::bad : col::light);
        } else {
            const auto& x = items[static_cast<std::size_t>(i - nm)];
            s.text(font_, margin + 28, y + 12, x.title.empty() ? x.tid : x.title, app::body, col::text, lw - 420);
            s.text(font_, margin + 28, y + 52, x.kind == "game" ? trf("Jeu · %s · format automatique", size_text(x.bytes).c_str()) : trf("Partie · %s", size_text(x.bytes).c_str()),
                   app::small, col::muted, lw - 420);
            if (x.kind == "game" && h->free >= 0) {
                const bool fits = static_cast<std::uint64_t>(h->free) >= x.bytes + x.bytes / 20;
                pill(s, margin + lw - 28, y + 44, fits ? std::string(tr("ça tient")) : std::string(tr("pas assez de place")), fits ? col::ok : col::bad);
            }
        }
        y += 100;
    }
    if (snap_->sendables_loaded && !n) s.text(font_, margin, y0, tr("Aucune partie ni aucun jeu à envoyer sur cette PS5."), app::body, col::muted);
    const int px = 1920 - margin - 560, pw = 560;
    s.rect(px, y0, pw, 600, rgb(255, 255, 255, 10), 26);
    s.outline(px, y0, pw, 600, col::line, 26, 2);
    s.text(font_, px + 28, y0 + 26, tr("CHEZ LUI"), app::small, col::light);
    s.text(font_, px + 28, y0 + 64, h->can_send ? tr("Vous pouvez lui envoyer") : tr("cet ami ne vous a pas autorisé à lui envoyer des copies"), app::body, h->can_send ? col::text : col::warn, pw - 56);
    s.text(font_, px + 28, y0 + 104, until_text(h->expires), app::small, col::ok, pw - 56);
    s.text(font_, px + 28, y0 + 146, h->free >= 0 ? trf("Place libre chez lui : %s", size_text(static_cast<std::uint64_t>(h->free)).c_str()) : std::string(tr("Place libre chez lui : inconnue")), app::body, col::text, pw - 56);
    int ny = y0 + 206;
    const bool sees = std::find(h->rights.begin(), h->rights.end(), "see") != h->rights.end();
    if (h->free < 0 && !sees) ny += 14 + para(s, px + 28, ny, tr("Il ne vous a pas donné « voir la console » : sa PS5 vérifiera la place quand il acceptera."), app::small, col::muted, pw - 56, 3);
    s.text(font_, px + 28, ny + 20, tr("COMMENT ÇA SE PASSE"), app::small, col::light);
    para(s, px + 28, ny + 58, tr("Rien ne part avant qu'il accepte à sa télé. Une partie est restaurée sur le compte qu'il choisit, après une sauvegarde de la sienne ; un jeu est copié, vérifié, puis installé. 5 propositions en attente au plus, 24 h chacune."), app::body, col::muted, pw - 56, 9);
    const bool on_offer = offer_sel_ < nm;
    const bool can_go = on_offer && mine[static_cast<std::size_t>(offer_sel_)]->state == "accepted";
    if (on_offer && !can_go) draw_footer(s, {{3, tr("Actualiser")}, {1, tr("Retour")}});
    else draw_footer(s, {{0, can_go ? std::string(tr("Envoyer maintenant")) : std::string(tr("Proposer l'envoi…"))}, {3, tr("Actualiser")}, {1, tr("Retour")}});
}

namespace {
// Texte du moteur (clé française, « %s » remplis dans l'ordre) traduit : étapes du test de la liaison par Internet.
std::string fill(const std::string& key, const pbc::Json& args) {
    std::string t = tr(key.c_str()), out;
    std::size_t a = 0;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '%' && i + 1 < t.size() && t[i + 1] == 's') { out += a < args.size() ? args[a].as_string() : std::string(); ++a; ++i; }
        else out += t[i];
    }
    return out;
}
}  // namespace

void Ui::draw_playtime(Surface& s) {
    std::string who = tr("Cette PS5");
    for (const auto& c : snap_->consoles) if (!sheet_here_ && c.id == sheet_id_) who = c.name; else if (sheet_here_ && c.here) who = console_name(c);
    const bool ready = snap_->play_loaded;
    std::int64_t total = 0;
    for (const auto& p : snap_->played) total += p.seconds;
    auto hm = [](std::int64_t sec) { char b[32]; std::snprintf(b, sizeof b, "%lld h %02lld", static_cast<long long>(sec / 3600), static_cast<long long>((sec / 60) % 60)); return std::string(b); };
    draw_title(s, trf("Consoles › Temps de jeu · %s", who.c_str()), !ready ? std::string(tr("Lecture des jeux de vos consoles…")) : snap_->played.empty() ? std::string() : trf("%s au total", hm(total).c_str()));
    const int w = 1920 - margin * 2, n = static_cast<int>(snap_->played.size());
    if (ready && snap_->play_wait) {  // une autre PS5 : éteinte, ou son moteur ne relaie pas le temps de jeu
        bool off = false;
        for (const auto& c : snap_->consoles) if (c.id == snap_->play_of && !c.online) off = true;
        para(s, margin, 236, off ? trf("%s ne répond pas : son temps de jeu s'affichera quand elle sera allumée.", who.c_str())
                                 : std::string(tr("Lecture impossible : son Backup Center est peut-être trop ancien.")), app::body, col::muted, w, 3);
    }
    else if (ready && !n) s.text(font_, margin, 236, tr("Aucun temps de jeu relevé pour l'instant."), app::body, col::muted);
    play_sel_ = std::clamp(play_sel_, 0, std::max(0, n - 1));
    const ListLook lk = list_look();
    const int shown = lk.compact ? 9 : 7;
    const int first = std::max(0, play_sel_ - (shown - 1));
    std::int64_t top = 1;
    for (const auto& p : snap_->played) top = std::max(top, p.seconds);
    int y = 236;
    for (int i = first; i < n && i < first + shown; ++i) {
        const auto& p = snap_->played[static_cast<std::size_t>(i)];
        card(s, margin, y, w, lk.h, i == play_sel_);
        if (lk.covers) game_cover(s, margin + 14, y + (lk.h - lk.cover) / 2, lk.cover, p.tid, p.title);
        s.text(font_, margin + lk.tx, y + lk.ty1, p.title, app::body, col::text, 1000 + 28 - lk.tx);
        s.text(font_, margin + lk.tx, y + lk.ty2, p.tid, app::small, col::muted, 1000 + 28 - lk.tx);
        const int bw = 420;
        s.rect(margin + w - 28 - bw - 160, y + lk.h / 2 - 4, bw, 10, rgb(255, 255, 255, 26), 5);
        s.rect(margin + w - 28 - bw - 160, y + lk.h / 2 - 4, std::max(6, static_cast<int>(bw * p.seconds / top)), 10, col::accent, 5);
        s.text(font_, margin + w - 28 - 140, y + lk.h / 2 - 16, hm(p.seconds), app::body, col::text);
        y += lk.h + 12;
    }
    s.text(font_, margin, 960, tr("Compté par notre moteur quand un jeu est au premier plan."), app::small, col::muted);
    if (n) draw_footer(s, {{0, tr("Ses sessions")}, {3, tr("Sessions de jeu")}, {1, tr("Retour")}});
    else draw_footer(s, {{3, tr("Sessions de jeu")}, {1, tr("Retour")}});
}

void Ui::draw_diag(Surface& s) {
    std::string who = tr("Cette PS5");
    for (const auto& c : snap_->consoles) if (!sheet_here_ && c.id == sheet_id_) who = c.name; else if (sheet_here_ && c.here) who = console_name(c);
    const bool ready = snap_->diag_loaded;
    draw_title(s, trf("Consoles › Diagnostic · %s", who.c_str()), ready ? std::string() : std::string(tr("Test en cours…")));
    const int w = 1920 - margin * 2;
    int y = 236;
    const pbc::Json& d = snap_->diag;
    if (ready && d.is_null()) s.text(font_, margin, y, tr("Test impossible : moteur injoignable"), app::body, col::bad);
    for (const auto& p : d["ports"].items()) {  // ports de cette PS5 (comme Backup Center › Paramètres › Réseau)
        const std::string what = p["what"].as_string(), st = p["state"].as_string();
        const std::string label = what == "web" ? std::string(tr("Page web et liaison")) : what == "center" ? std::string("PS5 Center") : what == "discovery" ? std::string(tr("Découverte"))
                                : what == "wan" ? std::string(tr("PS5 à distance")) : std::string("BitTorrent");
        // 3.2.62 : l'accès par Internet pas activé est un choix (gris), avec l'endroit où l'activer ; jamais un défaut.
        const std::string state = what == "wan" && st == "off" ? std::string(tr("pas activé (Backup Center › Paramètres › Réseau)"))
                                : st == "open" ? std::string(tr("répond")) : st == "closed" ? std::string(tr("ne répond pas")) : st == "off" ? std::string(tr("désactivée")) : std::string(tr("pas encore dans le moteur"));
        card(s, margin, y, w, 80, false);
        s.text(font_, margin + 28, y + 22, label, app::body, col::text, 800);
        s.text(font_, margin + 900, y + 26, p["proto"].as_string() + " " + std::to_string(p["port"].as_int()), app::small, col::muted);
        pill(s, margin + w - 28, y + 40, state, st == "open" ? col::ok : st == "closed" ? col::bad : col::muted);
        y += 92;
    }
    for (const auto& st : d["steps"].items()) {  // liaison par Internet avec une PS5 à distance
        const std::string state = st["state"].as_string();
        card(s, margin, y, w, st["detail_key"].as_string().empty() ? 72 : 112, false);
        s.text(font_, margin + 28, y + 18, (state == "ok" ? "✓ " : state == "bad" ? "✗ " : "! ") + fill(st["key"].as_string(), st["args"]), app::body, state == "ok" ? col::ok : state == "bad" ? col::bad : col::warn, w - 56);
        if (!st["detail_key"].as_string().empty()) s.text(font_, margin + 28, y + 64, fill(st["detail_key"].as_string(), st["detail_args"]), app::small, col::muted, w - 56);
        y += st["detail_key"].as_string().empty() ? 84 : 124;
        if (y > 900) break;
    }
    if (!d["address"].as_string().empty()) s.text(font_, margin, 960, trf("Adresse de cette PS5 : %s", d["address"].as_string().c_str()), app::small, col::muted);
    draw_footer(s, {{3, tr("Refaire le test")}, {1, tr("Retour")}});
}

namespace {
// Lot 59 : une ligne du journal « 2026-11-24 10:00:00 PBC2 texte » → l'heure et le texte (étiquette PBC2 retirée).
void split_log(const std::string& line, std::string& when, std::string& what) {
    const bool stamped = line.size() > 20 && line[4] == '-' && line[7] == '-' && line[10] == ' ' && line[13] == ':';
    when = stamped ? line.substr(0, 19) : std::string();
    what = stamped ? line.substr(20) : line;
    if (what.rfind("PBC2 ", 0) == 0) what = what.substr(5);
    while (!what.empty() && (what.back() == '\n' || what.back() == '\r')) what.pop_back();
}
std::string lower_ascii(std::string s) { for (auto& ch : s) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a'); return s; }
// Les touches : app/src/kb_layout.hpp, la même table que Backup Center (disposition selon la langue, ticket #3).
const char* const kb_actions[5] = {N_("Maj"), "#+=", N_("Espace"), N_("Effacer"), N_("Terminé")};
const char* const kb_action_keys[5] = {"L1", "R1", nullptr, "L2", "R2"};  // △ : dessiné (glyph)
}  // namespace

// Une date ou une heure seule (« 2026-11-24 11:19:13 ») : toujours de gauche à droite, même en arabe (sans lettre,
// le moteur de texte la poserait de droite à gauche).
void Ui::ltr_text(Surface& s, int x, int y, const std::string& text, FontSize sz, std::uint32_t c) {
    const bool r = Surface::rtl();
    if (r) Surface::set_rtl(false);
    s.text(font_, x, y, text, sz, c);
    if (r) Surface::set_rtl(true);
}

std::vector<int> Ui::log_rows() const {
    std::vector<int> r;
    const std::string q = lower_ascii(log_search_);
    for (int i = 0; i < static_cast<int>(snap_->log_lines.size()); ++i)
        if (q.empty() || lower_ascii(snap_->log_lines[static_cast<std::size_t>(i)]).find(q) != std::string::npos) r.push_back(i);
    return r;
}

void Ui::draw_log(Surface& s) {
    std::string who = tr("Cette PS5");
    for (const auto& c : snap_->consoles) if (!sheet_here_ && c.id == sheet_id_) who = c.name; else if (sheet_here_ && c.here) who = console_name(c);
    const bool ready = snap_->log_loaded;
    const auto rows = log_rows();
    std::string sub = !ready ? std::string(tr("Lecture…")) : snap_->log_state ? std::string()
                    : log_search_.empty() ? trf("%d lignes du moteur, la plus récente en haut · lecture seule", static_cast<int>(rows.size()))
                    : trf("%d lignes contiennent « %s »", static_cast<int>(rows.size()), log_search_.c_str());
    draw_title(s, trf("Consoles › Journal du moteur · %s", who.c_str()), sub);
    const int w = 1920 - margin * 2, y0 = 236, rh = 46, shown = 12;
    if (ready && snap_->log_state == 1) para(s, margin, y0, tr("Le moteur de cette PS5 ne donne pas encore son journal : mettez Backup Center à jour sur cette PS5."), app::body, col::warn, w, 3);
    else if (ready && snap_->log_state == 2) para(s, margin, y0, tr("Journal illisible : la PS5 ne répond pas. Réessayez avec △."), app::body, col::bad, w, 3);
    else if (ready && rows.empty()) s.text(font_, margin, y0, log_search_.empty() ? tr("Aucune ligne du moteur pour l'instant.") : tr("Aucune ligne ne contient ce texte."), app::body, col::muted);
    if (!ready || rows.empty()) {
        if (ready && snap_->log_state) draw_footer(s, {{3, tr("Relire")}, {1, tr("Retour")}});
        else draw_footer(s, {{3, tr("Relire")}, {-1, "R2 " + std::string(tr("Rechercher"))}, {1, tr("Retour")}});
        return;
    }
    log_sel_ = std::clamp(log_sel_, 0, static_cast<int>(rows.size()) - 1);
    const int first = std::max(0, std::min(log_sel_ - shown / 2, static_cast<int>(rows.size()) - shown));
    std::string when, what;
    for (int i = first; i < static_cast<int>(rows.size()) && i < first + shown; ++i) {
        const int y = y0 + (i - first) * rh;
        const bool f = i == log_sel_;
        if (f) { s.rect(margin - 12, y - 4, w + 24, rh, col::panel2, 12); s.outline(margin - 12, y - 4, w + 24, rh, col::accent, 12, 2); }
        split_log(snap_->log_lines[static_cast<std::size_t>(rows[static_cast<std::size_t>(i)])], when, what);
        ltr_text(s, margin, y + 4, when, app::small, col::muted);
        s.text(font_, margin + 300, y + 4, what, app::small, f ? col::text : rgb(214, 206, 236), w - 310);
    }
    // La ligne choisie en entier (une ligne longue est coupée dans la liste)
    split_log(snap_->log_lines[static_cast<std::size_t>(rows[static_cast<std::size_t>(log_sel_)])], when, what);
    const int py = y0 + shown * rh + 16;
    s.rect(margin - 12, py, w + 24, 990 - py - 6, rgb(255, 255, 255, 10), 16);
    ltr_text(s, margin + 8, py + 12, when, app::small, col::light);
    para(s, margin + 8, py + 50, what, app::small, col::text, w - 16, 3);
    draw_footer(s, {{-1, "↑↓ ←→"}, {3, tr("Relire")}, {-1, "R2 " + std::string(tr("Rechercher"))}, {1, tr("Retour")}});
}

void Ui::open_keyboard(std::string title, std::string text, std::function<void(const std::string&)> apply) {
    kb_open_ = true;
    kb_title_ = std::move(title);
    kb_text_ = std::move(text);
    kb_apply_ = std::move(apply);
    kb_done_ = nullptr;
    kb_entry_ = false;
    kb_row_ = kb_col_ = 0;
    kb_shift_ = false;
    kb_step_ = 0;
}

// 1/12 (bogue trouvé par le propriétaire) : une saisie qui part à la validation seulement (code parent, renommer) : jamais à
// chaque touche comme une recherche. ≡, R2 ou « OK » valident ; ○ annule (rien n'est envoyé).
void Ui::open_entry(std::string title, std::string text, std::function<void(const std::string&)> done) {
    open_keyboard(std::move(title), std::move(text), nullptr);
    kb_entry_ = true;
    kb_done_ = [this, done] { std::string t = kb_text_; kb_text_.clear(); if (!t.empty() && done) done(t); };
}

void Ui::input_keyboard(std::uint32_t k) {
    auto changed = [&] { if (kb_apply_) kb_apply_(kb_text_); };
    auto backspace = [&] {
        if (kb_text_.empty()) return;
        std::size_t n = kb_text_.size() - 1;
        while (n > 0 && (static_cast<unsigned char>(kb_text_[n]) & 0xC0) == 0x80) --n;  // un caractère UTF-8 entier
        kb_text_.resize(n);
        changed();
    };
    const std::string kb_lang = app::i18n::current().code;
    const int n = app::kb::cols(kb_lang, kb_step_), cols = kb_row_ == 4 ? 5 : n;  // 10 colonnes, 12 en russe et en arabe
    const int from = kb_row_;
    if (k & key::up) kb_row_ = std::max(0, kb_row_ - 1);
    if (k & key::down) kb_row_ = std::min(4, kb_row_ + 1);
    if (kb_row_ != from) kb_col_ = kb_row_ == 4 ? std::min(4, kb_col_ * 5 / n) : from == 4 ? std::min(n - 1, kb_col_ * n / 5) : kb_col_;
    if (k & key::left) kb_col_ = (kb_col_ + cols - 1) % cols;
    if (k & key::right) kb_col_ = (kb_col_ + 1) % cols;
    if (k & key::l2) backspace();  // L2 : effacer une lettre (maintenu, il se répète) ; □ n'est jamais une action
    if (k & key::triangle) { kb_text_ += ' '; changed(); }
    if (kb_entry_ && (k & key::circle)) { kb_open_ = false; kb_done_ = nullptr; kb_text_.clear(); return; }  // 1/12 : ○ annule la saisie
    if (k & (key::circle | key::options | key::r2)) { kb_open_ = false; if (auto f = std::move(kb_done_)) { kb_done_ = nullptr; f(); } return; }  // le texte reste appliqué
    auto shift = [&] { kb_shift_ = !kb_shift_; };
    auto sym = [&] {  // R1 : la page suivante (russe et arabe : leur alphabet, puis le latin, les symboles, les accents)
        kb_step_ = (kb_step_ + 1) % app::kb::steps(kb_lang);
        kb_shift_ = false;
        if (kb_row_ < 4) kb_col_ = std::min(kb_col_, app::kb::cols(kb_lang, kb_step_) - 1);
    };
    if (k & key::l1) shift();
    if (k & key::r1) sym();
    if (k & key::cross) {
        if (kb_row_ < 4) { if (kb_text_.size() < 120) { app::kb::type(kb_text_, app::kb::key(kb_lang, kb_step_, kb_shift_, kb_row_, kb_col_)); changed(); } }
        else if (kb_col_ == 0) shift();
        else if (kb_col_ == 1) sym();
        else if (kb_col_ == 2) { kb_text_ += ' '; changed(); }
        else if (kb_col_ == 3) backspace();
        else { kb_open_ = false; if (auto f = std::move(kb_done_)) { kb_done_ = nullptr; f(); } }
    }
}

void Ui::draw_keyboard(Surface& s) {
    const int w = 1100, h = 520, x = (1920 - w) / 2, y = 1080 - h - 64 - 40;
    app::win::veil(s, rgb(7, 5, 26), rgb(0, 0, 0, 120));  // 2/12 : tout l'écran, bande de l'aide du bas comprise
    s.rect(x, y, w, h, col::panel, 26);
    s.outline(x, y, w, h, col::accent, 26, 2);
    s.text(font_, x + 40, y + 26, kb_title_, app::body, col::muted, w - 80);
    s.rect(x + 40, y + 66, w - 80, 64, rgb(12, 8, 30, 230), 16);
    const bool rtl = app::kb::rtl_text(kb_text_);  // arabe : écrit de droite à gauche, aligné à droite, le curseur à gauche
    const int fx = rtl ? x + w - 62 - std::min(Surface::measure(kb_text_, app::large), w - 140) : x + 62;
    const int tw = s.text(font_, fx, y + 79, kb_text_, app::large, col::text, w - 140);
    if ((now_ / 500) % 2 == 0 || kb_text_.empty()) s.rect(rtl ? fx - 6 : x + 64 + tw, y + 80, 3, 36, col::accent, 1);
    if (kb_text_.empty()) s.text(font_, x + 76, y + 79, tr("Tapez quelques lettres…"), app::large, col::off);
    const std::string kb_lang = app::i18n::current().code;
    const int n = app::kb::cols(kb_lang, kb_step_), tot = 10 * 92 + 9 * 8;  // même largeur pour 10 ou 12 colonnes
    const int kw = (tot - (n - 1) * 8) / n, kh = 62, gx = x + (w - tot) / 2, gy = y + 156;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < n; ++c) {
            const int kx = gx + c * (kw + 8), ky = gy + r * (kh + 8);
            const bool on = kb_row_ == r && kb_col_ == c;
            s.rect(kx, ky, kw, kh, on ? col::text : rgb(255, 255, 255, 22), 14);
            const std::string label = app::kb::label(app::kb::key(kb_lang, kb_step_, kb_shift_, r, c));
            s.text(font_, kx + (kw - Surface::measure(label, app::large)) / 2, ky + 12, label, app::large, on ? col::panel : col::text);
        }
    const int aw = (tot - 4 * 8) / 5, ay = gy + 4 * (kh + 8);
    for (int c = 0; c < 5; ++c) {  // chaque bouton porte la touche de la manette qui fait la même chose
        const int ax = gx + c * (aw + 8);
        const bool on = kb_row_ == 4 && kb_col_ == c, lit = (c == 0 && kb_shift_) || (c == 1 && kb_step_ != 0);
        s.rect(ax, ay, aw, kh, on ? col::text : lit ? rgb(167, 123, 255, 200) : c == 4 ? rgb(167, 123, 255, 120) : rgb(255, 255, 255, 22), 14);
        const std::string label = c == 1 ? std::string(app::kb::next_label(kb_lang, kb_step_)) : std::string(tr(kb_actions[c]));
        const int bw = kb_action_keys[c] ? Surface::measure(kb_action_keys[c], app::small) + 20 : 34;
        const int lw = Surface::measure(label, app::body), cx = ax + (aw - (bw + 10 + lw)) / 2;
        if (kb_action_keys[c]) {
            s.rect(cx, ay + 15, bw, 32, on ? col::panel : rgb(22, 17, 48), 16);
            s.text(font_, cx + 10, ay + 17, kb_action_keys[c], app::small, on ? col::text : col::light);
        } else glyph(s, 3, cx + 4, ay + 16);  // △ Espace
        s.text(font_, cx + bw + 10, ay + 16, label, app::body, on ? col::panel : col::text);
    }
    draw_footer(s, {{0, tr("Taper")}, {-1, "L2 " + std::string(tr("Effacer"))}, {1, tr("Fermer (le texte reste)")}});
}

// Lot 77 : l'allure des listes de jeux (Paramètres › Affichage) : jaquettes ou non, normales ou compactes.
Ui::ListLook Ui::list_look() const {
    ListLook l;
    l.covers = snap_->covers;
    l.compact = snap_->compact;
    l.h = l.compact ? 68 : 88;
    l.cover = l.compact ? 48 : 64;
    l.tx = l.covers ? 14 + l.cover + 18 : 28;
    l.ty1 = l.compact ? 1 : 12;
    l.ty2 = l.compact ? 33 : 52;
    return l;
}

// Lot 76 : jaquette d'un jeu dans une liste. Même dessin que Backup Center (Ui::cover, sans pastille) : l'image du
// moteur, sinon la carte bleu-violet avec le titre sans ses parenthèses de région, sur 3 lignes au plus.
void Ui::game_cover(Surface& s, int x, int y, int sz, const std::string& tid, const std::string& title, const std::string& kind) {
    const app::Image img = sz == grid_tile ? tiles_.get(cover_key(tid, kind)) : covers_.get(cover_key(tid, kind));
    if (img.valid()) { s.image(img, x, y, sz, sz, 16); return; }
    s.rect(x, y, sz, sz, rgb(91, 79, 208), 16);
    s.rect(x, y + sz / 3, sz, sz - sz / 3, rgb(47, 95, 196, 150), 16);
    s.rect(x, y + sz * 2 / 3, sz, sz / 3, rgb(20, 42, 94, 170), 16);
    std::string t;
    int depth = 0;
    for (char c : title) { if (c == '(' || c == '[') ++depth; else if ((c == ')' || c == ']') && depth) --depth; else if (!depth) t += c; }
    if (sz < 120 || sz == grid_tile) {  // grille : les pastilles des PS5 couvrent le bas, le titre est dessous
        // Une vignette de liste (64 px) n'a pas la place du titre sur 3 lignes : ses initiales, au centre (le titre est
        // écrit juste à côté). Plus grande, la tuile est celle de Backup Center, titre compris.
        std::string ini;  // la première lettre des deux premiers mots
        int got = 0;
        bool start = true;
        for (std::size_t i = 0; i < t.size() && got < 2; ++i) {
            const auto u = static_cast<unsigned char>(t[i]);
            if (t[i] == ' ' || t[i] == ':' || t[i] == '-') { start = true; continue; }
            if (!start || (u & 0xC0) == 0x80) continue;
            start = false;
            const std::size_t n = u < 0x80 ? 1 : u < 0xE0 ? 2 : u < 0xF0 ? 3 : 4;
            std::string cp = t.substr(i, n);
            if (n == 1) cp[0] = static_cast<char>(std::toupper(u));
            ini += cp;
            ++got;
        }
        const auto inf = sz == grid_tile ? app::title : app::body;
        const int iw = Surface::measure(ini, inf);
        s.text(font_, x + (sz - iw) / 2, y + (sz - Surface::line_height(inf)) / 2 - (sz == grid_tile ? 24 : 0), ini, inf, rgb(255, 255, 255), sz - 8);  // sur la carte bleu-violet, dans tous les thèmes
        return;
    }
    std::vector<std::string> lines;
    std::string line, word;
    const int maxw = sz - 32;
    const auto pf = sz < 160 ? app::small : app::body;
    const int lh = sz < 160 ? 26 : 34;
    auto push = [&] {
        if (word.empty()) return;
        const std::string tryl = line.empty() ? word : line + " " + word;
        if (!line.empty() && Surface::measure(tryl, pf) > maxw) { lines.push_back(line); line = word; } else line = tryl;
        word.clear();
    };
    for (char c : t) { if (c == ' ') push(); else word += c; }
    push();
    if (!line.empty()) lines.push_back(line);
    if (lines.size() > 3) { lines.resize(3); lines[2] += "…"; }
    int ty = y + sz - 16 - static_cast<int>(lines.size()) * lh;
    for (const auto& l : lines) { s.text(font_, x + 16, ty, l, pf, rgb(255, 255, 255), maxw); ty += lh; }
}

// 3.2.60 (vu à la télé : « taille inconnue » pour ASTRO, Cyberpunk, FC…) : le moteur ne connaît de ces jeux que leurs
// parties (le jeu n'est plus installé sur aucune PS5 allumée). On le dit, avec la taille des parties ; rien n'est relu.
std::uint64_t Ui::saves_only(const Game& g) {
    std::uint64_t sv = 0;
    for (const auto& w : g.where) sv = std::max<std::uint64_t>(sv, w.save);
    return g.bytes() ? 0 : sv;
}

void Ui::draw_games(Surface& s) {
    const auto& rows = game_rows();
    int consoles_with = 0;
    for (const auto& c : snap_->consoles) if (c.online) ++consoles_with;
    std::string missing;
    for (const auto& nm : snap_->games_missing) missing += (missing.empty() ? "" : ", ") + nm;
    // 29/11 : « À sauvegarder » : un titre court qui compte la liste (jamais tous les jeux), la règle en petit dessous, sur une ligne
    if (game_view_ == 5) {
        const int nn = static_cast<int>(rows.size());
        draw_title(s, snap_->games_loaded ? trf("À sauvegarder · %d jeu(x)", nn) : std::string(tr("À sauvegarder")), std::string());
        const std::string rule = !snap_->games_loaded ? std::string(tr("Lecture des jeux de vos consoles…"))
            : std::string(tr("Une partie, aucune copie de moins de 30 jours · les plus joués d'abord")) + (missing.empty() ? std::string() : " · " + trf("%s n'a pas répondu", missing.c_str()));
        const std::string keys = "OPTIONS " + std::string(tr("Affichage")) + " · R2 " + tr("Rechercher");
        s.text(font_, margin, 196, rule, app::small, col::muted, 1920 - margin * 2 - keyed_text(s, 0, 222, keys, col::muted, false) - 40);
    } else
    draw_title(s, tr("Jeux"), !snap_->games_loaded ? std::string(tr("Lecture des jeux de vos consoles…"))
                              : (game_view_ == 6 ? trf("%d applis sur %d PS5", static_cast<int>(snap_->apps.size()), consoles_with) : trf("%d jeux sur %d PS5", static_cast<int>(snap_->games.size()), consoles_with)) + (missing.empty() ? std::string() : " · " + trf("%s n'a pas répondu", missing.c_str()))
                              + (game_console_index() >= 0 ? " · " + console_name(snap_->consoles[static_cast<std::size_t>(game_console_index())]) : std::string())
                              + (game_store_ ? " · " + std::string(tr(store_names[game_store_])) : std::string())
                              + (game_search_.empty() ? std::string() : " · « " + game_search_ + " »") + (game_view_ == 4 ? " · " + std::string(tr("aucun temps de jeu relevé, les plus gros d'abord")) : std::string()) + (game_sort_ && game_view_ < 3 ? " · " + trf("Tri : %s", tr(game_sorts[game_sort_])) : std::string()));
    // C34 : les vues de □ sont sur la ligne du titre ; ici, le filtre de la Bibliothèque et les touches d'affichage.
    int vx = margin;
    if (game_view_ != 0 && game_view_ != 5) {
        const std::string t = trf("Filtre : %s", tr(game_views[game_view_]));
        const int w = Surface::measure(t, app::small) + 40;
        s.rect(vx, 214, w, 44, rgb(255, 255, 255, 14), 22);
        s.text(font_, vx + 20, 222, t, app::small, col::text);
        vx += w + 12;
    }
    // Les touches d'affichage et de recherche (le pied de page n'a pas la place).
    const std::string keys = "OPTIONS " + std::string(tr("Affichage")) + " · R2 " + tr("Rechercher");
    const int kw = keyed_text(s, 0, 222, keys, col::muted, false);
    if (vx + kw < 1920 - margin) keyed_text(s, 1920 - margin - kw, 222, keys, col::muted);
    const int y0 = 286, w = 1920 - margin * 2, n = static_cast<int>(rows.size());
    game_sel_ = std::clamp(game_sel_, 0, std::max(0, n - 1));
    if (snap_->games_loaded && !n) s.text(font_, margin, y0 + 20, game_view_ == 5 && game_search_.empty() && game_console_index() < 0 && !game_store_ ? tr("Rien à sauvegarder : chaque partie a une copie de moins de 30 jours.") : tr("Aucun jeu ici."), app::body, col::muted);
    if (game_view_ == 3) {  // ce qu'on libérerait ici, et la règle : on propose, on ne supprime pas
        std::uint64_t total = 0;
        for (const Game* g : rows) for (const auto& w : g->where) if (snap_->consoles[static_cast<std::size_t>(w.console)].here) total += w.bytes;
        const std::string line = !free_.phase ? std::string()
                               : free_.step == "backup_saves" || free_.step == "start" || free_.step.empty()
                                     ? (free_.pct >= 0 ? trf("« %s » : copie de sa partie en cours (%s), puis désinstallation…", free_.title.c_str(), (std::to_string(free_.pct) + " %").c_str())
                                                       : trf("« %s » : copie de sa partie en cours, puis désinstallation…", free_.title.c_str()))
                                     : trf("« %s » : désinstallation en cours…", free_.title.c_str());
        const std::string line2 = free_.phase ? line
                                  : trf("Jusqu'à %s à libérer sur cette PS5 : ces jeux existent aussi sur une autre PS5. Désinstaller d'ici, après une copie de sa partie.", size_text(total).c_str());
        s.text(font_, margin, 960, line2, app::small, free_.phase ? col::warn : col::muted, 1920 - margin * 2);
    }
    if (!games_list()) {
        draw_game_grid(s, rows);
        draw_footer(s, {{n ? 0 : -1, n ? tr("Choisir") : ""}, {3, tr("Actualiser")}, {2, hub_next_name()}, {-1, "OPTIONS " + std::string(tr("Actions"))}});
        return;
    }
    const ListLook lk = list_look();
    const int shown = (game_view_ == 3 ? 6 : 7) + (lk.compact ? 2 : 0);  // « Pour faire de la place » : une ligne de moins, pour le total en bas
    const int first = std::max(0, game_sel_ - (shown - 1));
    int y = y0;
    for (int i = first; i < n && i < first + shown; ++i) {
        const Game& g = *rows[static_cast<std::size_t>(i)];
        const bool f = i == game_sel_;
        card(s, margin, y, w, lk.h, f);
        std::uint64_t biggest = 0;
        for (const auto& wh : g.where) biggest = std::max(biggest, wh.bytes);
        if (lk.covers) game_cover(s, margin + 14, y + (lk.h - lk.cover) / 2, lk.cover, g.tid, g.title);
        s.text(font_, margin + lk.tx, y + lk.ty1, g.title, app::body, col::text, 760 + 28 - lk.tx);
        s.text(font_, margin + lk.tx, y + lk.ty2, g.tid + (biggest ? " · " + size_text(biggest) : std::string()) + (g.played > 0 ? " · " + trf("joué %s", minutes_text(g.played / 60).c_str()) : std::string())
                   + " · " + saved_text(g) + (g.versions_differ() ? " · " + std::string(tr("versions différentes")) : std::string()), app::small, g.versions_differ() || !g.saved || g.old_copy() ? col::warn : col::muted, 900);
        // Une pastille par PS5 qui a le jeu, de droite à gauche.
        int right = margin + w - 24;
        for (auto it = g.where.rbegin(); it != g.where.rend(); ++it) {
            if (it->console < 0 || it->console >= static_cast<int>(snap_->consoles.size())) continue;
            const Console& c = snap_->consoles[static_cast<std::size_t>(it->console)];
            const std::string name = console_name(c);
            const int pw = std::min(320, Surface::measure(name, app::small) + 28);
            if (right - pw < margin + 1010) break;
            const std::uint32_t cc = console_color(c);
            s.rect(right - pw, y + (lk.h - 32) / 2, pw, 34, cc ? ((cc & 0x00FFFFFFu) | (70u << 24)) : c.here ? rgb(167, 123, 255, 60) : rgb(255, 255, 255, 22), 17);
            s.text(font_, right - pw + 14, y + (lk.h - 32) / 2 + 3, name, app::small, col::text, pw - 28);
            right -= pw + 10;
        }
        y += lk.h + 12;
    }
    draw_footer(s, {{n ? 0 : -1, n ? tr("Choisir") : ""}, {3, tr("Actualiser")}, {2, hub_next_name()}, {-1, "OPTIONS " + std::string(tr("Actions"))}});
}

// Lot 82 : la grille de jaquettes (6 par rangée, deux rangées). Seules les tuiles dessinées demandent leur image.
void Ui::draw_game_grid(Surface& s, const std::vector<const Game*>& rows) {
    constexpr int sz = grid_tile, text_h = 72, pitch = sz + text_h + 20, y0 = 290;
    const int n = static_cast<int>(rows.size()), row = game_sel_ / grid_cols, top = std::max(0, row - 1);
    for (int i = top * grid_cols; i < n && i < (top + 2) * grid_cols; ++i) {
        const Game& g = *rows[static_cast<std::size_t>(i)];
        const int x = margin + (i % grid_cols) * (sz + grid_gap), y = y0 + (i / grid_cols - top) * pitch;
        const bool f = i == game_sel_;
        if (f) {
            for (int k = 3; k >= 1; --k) s.outline(x - 4 - k * 4, y - 4 - k * 4, sz + 8 + k * 8, sz + 8 + k * 8, rgb(167, 123, 255, 40), 20 + k * 4, 4);
            s.outline(x - 5, y - 5, sz + 10, sz + 10, col::accent, 20, 5);
        }
        game_cover(s, x, y, sz, g.tid, g.title);
        // Ses PS5, sur la jaquette : deux noms au plus, puis « +n ».
        int py = y + sz - 44, more = 0, drawn = 0;
        for (auto it = g.where.rbegin(); it != g.where.rend(); ++it) {
            if (it->console < 0 || it->console >= static_cast<int>(snap_->consoles.size())) continue;
            if (drawn == 2) { ++more; continue; }
            const Console& c = snap_->consoles[static_cast<std::size_t>(it->console)];
            const std::string name = console_name(c);
            const std::uint32_t cc = console_color(c);
            const int pw = std::min(sz - 24, Surface::measure(name, app::small) + 60);
            s.rect(x + 12, py, pw, 34, rgb(10, 8, 24, 225), 17);
            s.rect(x + 24, py + 12, 10, 10, cc ? cc : c.here ? col::accent : col::light, 5);
            s.text(font_, x + 42, py + 3, name, app::small, rgb(255, 255, 255), pw - 54);
            py -= 40;
            ++drawn;
        }
        if (more) {
            const std::string t = "+" + std::to_string(more);
            const int pw = Surface::measure(t, app::small) + 28;
            s.rect(x + sz - pw - 12, y + 12, pw, 34, rgb(10, 8, 24, 225), 17);
            s.text(font_, x + sz - pw + 2, y + 15, t, app::small, rgb(255, 255, 255));
        }
        s.text(font_, x, y + sz + 10, g.title, app::body, col::text, sz);
        const std::string sub = game_sort_ == 2 && g.played > 0 ? trf("joué %s", minutes_text(g.played / 60).c_str())
                              : game_sort_ == 3 ? saved_text(g)
                              : g.bytes() ? size_text(g.bytes()) : saves_only(g) ? trf("pas installé · parties : %s", size_text(saves_only(g)).c_str())
                              : std::string(tr("taille inconnue"));  // jamais le numéro du jeu à la place
        s.text(font_, x, y + sz + 46, sub, app::small, game_sort_ == 3 && (!g.saved || g.old_copy()) ? col::warn : col::muted, sz);
    }
}

// ---- Processus › Payloads (lot 84) : ce que /api/v2/tools donne aujourd'hui. Lancer et arrêter : cette PS5 seulement. ----
void Ui::input_payloads(std::uint32_t k) {
    const int n = static_cast<int>(snap_->payloads.size());
    if (k & key::circle) { go_view(updates, 0, false); return; }  // C26 : Payloads est une vue de Mises à jour : ○ y remonte
    if (k & key::options) { if (snap_->procs_of.empty()) payload_import(); else toast(tr("Lancer ou arrêter un payload : seulement sur cette PS5.")); return; }
    if (k & key::triangle) { model_.refresh_now(); toast(tr("Actualisation…")); return; }
    if (!n) return;
    if (k & key::down) pay_sel_ = std::min(n - 1, pay_sel_ + 1);
    if (k & key::up) pay_sel_ = std::max(0, pay_sel_ - 1);
    pay_sel_ = std::clamp(pay_sel_, 0, n - 1);
    if (!(k & key::cross)) return;
    const Payload p = snap_->payloads[static_cast<std::size_t>(pay_sel_)];
    if (!snap_->procs_of.empty()) { toast(tr("Lancer ou arrêter un payload : seulement sur cette PS5.")); return; }
    if (p.prot) { toast(trf("%s est protégé : il ne s'arrête pas d'ici.", p.name.c_str())); return; }
    pbc::Json b = pbc::Json::object();
    if (p.pid > 0) {
        b.set("pid", static_cast<std::int64_t>(p.pid)); b.set("name", p.proc.empty() ? p.file : p.proc);
        const std::string body = b.dump();
        open_dialog(trf("Arrêter %s ?", p.name.c_str()), tr("L'outil est arrêté proprement, puis de force s'il ne répond pas. Ce qu'il faisait est interrompu."),
                    {{tr("Arrêter"), [this, body, p] { run("POST", "/api/v2/tools/stop", body, trf("%s arrêté", p.name.c_str())); model_.refresh_now(); }, true}, {tr("Annuler"), nullptr}});
    } else if (p.origin == "ours") {  // les nôtres : lancer, revenir à une version gardée, retirer
        std::vector<Choice> ch{{tr("Lancer…"), [this, p] { payload_start(p); }}};
        for (std::size_t i = 0; i < p.versions.size() && i < 4; ++i) {
            pbc::Json v = pbc::Json::object();
            v.set("key", p.key); v.set("sha256", p.versions[i].first);
            const std::string body = v.dump();
            ch.push_back({trf("Revenir à : %s", (p.versions[i].second.empty() ? p.versions[i].first.substr(0, 8) : p.versions[i].second).c_str()), [this, body] { run("POST", "/api/v2/tools/rollback", body, tr("Version d'avant remise")); model_.refresh_now(); }});
        }
        pbc::Json d = pbc::Json::object();
        d.set("key", p.key);
        const std::string del = d.dump();
        ch.push_back({tr("Retirer…"), [this, p, del] { open_dialog(trf("Retirer %s ?", p.name.c_str()), tr("Le fichier et ses versions gardées sont effacés de cette PS5."), {{tr("Retirer"), [this, del] { run("POST", "/api/v2/tools/remove", del, tr("Payload retiré")); model_.refresh_now(); }, true}, {tr("Annuler"), nullptr}}); }, true});
        ch.push_back({tr("Annuler"), nullptr});
        open_dialog(p.name, p.file + (p.version.empty() ? std::string() : " · " + p.version), std::move(ch), true);
    } else payload_start(p);
}

void Ui::payload_start(const Payload& p) {
    pbc::Json b = pbc::Json::object();
    {
        b.set("key", p.key);
        if (!p.sha256.empty()) b.set("sha256", p.sha256);  // le fichier vu dans la liste, pas un autre
        const std::string body = b.dump();
        open_dialog(trf("Lancer %s ?", p.name.c_str()), tr("Le programme rangé sur cette PS5, lancé par notre moteur. Jamais pendant une partie. Un payload peut figer la console : ne lancez que ceux que vous connaissez."),
                    {{tr("Lancer"), [this, body, p] { run("POST", "/api/v2/tools/start", body, trf("%s lancé", p.name.c_str())); model_.refresh_now(); }}, {tr("Annuler"), nullptr}});
    }
}

// Importer : les .elf posés à la racine d'un disque de cette PS5, ou dans son dossier « payloads ».
void Ui::payload_import() {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/files/places", "", [this, step, mu](const std::string& e, const pbc::Json& places) {
        std::vector<std::pair<std::string, std::string>> dirs;
        for (const auto& p : places.items()) {
            if (p["kind"].as_string() != "here") continue;
            std::string root = p["root"].as_string() == "/user" ? std::string("/data") : p["root"].as_string();
            while (root.size() > 1 && root.back() == '/') root.pop_back();
            dirs.push_back({p["id"].as_string(), root});
            dirs.push_back({p["id"].as_string(), root + "/payloads"});
        }
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, dirs] { if (!e.empty()) { toast(e); return; } payload_find(dirs, 0, {}); };
    });
}

void Ui::payload_find(std::vector<std::pair<std::string, std::string>> dirs, std::size_t i, std::vector<std::pair<std::string, std::string>> found) {
    if (i >= dirs.size()) {
        if (found.empty()) { toast(tr("Aucun .elf à la racine d'un disque ni dans son dossier « payloads ».")); return; }
        std::vector<Choice> ch;
        for (std::size_t k = 0; k < found.size() && k < 6; ++k) {
            pbc::Json b = pbc::Json::object();
            b.set("place", found[k].first); b.set("path", found[k].second);
            const std::string body = b.dump();
            ch.push_back({found[k].second, [this, body] { run("POST", "/api/v2/tools/import", body, tr("Payload importé")); model_.refresh_now(); }});
        }
        ch.push_back({tr("Annuler"), nullptr});
        open_dialog(tr("Importer un .elf…"), tr("Copié et gardé par PS5 Center, jamais lancé tout seul. N'importez que des fichiers que vous connaissez."), std::move(ch));
        return;
    }
    auto step = pending_step_;
    auto mu = pending_mu_;
    const std::string place = dirs[i].first, path = dirs[i].second;
    std::string enc;
    for (const char c : path) { const auto u = static_cast<unsigned char>(c); if (std::isalnum(u) || c == '/' || c == '-' || c == '_' || c == '.') enc += c; else { char h[4]; std::snprintf(h, sizeof h, "%%%02X", u); enc += h; } }
    model_.request("GET", "/api/v2/files/list?place=" + place + "&path=" + enc, "", [this, step, mu, dirs, i, found, place, path](const std::string&, const pbc::Json& j) {
        std::vector<std::pair<std::string, std::string>> next = found;
        for (const auto& x : j["entries"].items()) {
            const std::string n = x["name"].as_string();
            if (!x["dir"].as_bool() && n.size() > 4 && n.compare(n.size() - 4, 4, ".elf") == 0) next.push_back({place, (path == "/" ? std::string() : path) + "/" + n});
        }
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, dirs, i, next] { if (tab_ == processes && proc_payloads_) payload_find(dirs, i + 1, next); };
    });
}

void Ui::draw_payloads(Surface& s) {
    const int n = static_cast<int>(snap_->payloads.size()), w = 1920 - margin * 2, y0 = 236;
    const bool here = snap_->procs_of.empty();
    std::string who;
    for (const auto& c : snap_->consoles) if (here ? c.here : c.id == snap_->procs_of) who = console_name(c);
    int on = 0;
    for (const auto& p : snap_->payloads) on += p.pid > 0;
    draw_title(s, tr("Processus › Payloads"), !snap_->procs_loaded ? std::string(tr("Lecture des processus…")) : who + (n ? " · " + trf("%d payloads, %d en marche", n, on) : std::string()));
    pay_sel_ = std::clamp(pay_sel_, 0, std::max(0, n - 1));
    if (snap_->procs_loaded && snap_->procs_failed) s.text(font_, margin, y0, trf("%s ne répond pas : réessayez avec « Actualiser ».", who.c_str()), app::body, col::warn, w);
    else if (snap_->procs_loaded && !n) para(s, margin, y0, tr("Aucun payload rangé sur cette console (Payload Manager absent ou vide)."), app::body, col::muted, w, 2);
    int y = y0;
    for (int i = std::max(0, pay_sel_ - 6); i < n && y < 920; ++i) {
        const Payload& p = snap_->payloads[static_cast<std::size_t>(i)];
        card(s, margin, y, w, 88, i == pay_sel_);
        s.rect(margin + 28, y + 37, 14, 14, p.pid > 0 ? col::ok : col::off, 7);
        s.text(font_, margin + 62, y + 12, p.name, app::body, col::text, 1000);
        s.text(font_, margin + 62, y + 52, p.file + (p.version.empty() ? std::string() : " · " + p.version) + (p.autoload ? " · " + std::string(tr("au démarrage de la console")) : std::string()), app::small, col::muted, 1000);
        pill(s, margin + w - 28, y + 44, p.prot ? tr("protégé") : p.pid > 0 ? tr("en marche") : tr("arrêté"), p.prot || p.pid > 0 ? col::ok : col::light);
        y += 100;
    }
    s.text(font_, margin, 960, tr("Attend le moteur : ordre et démarrage auto."), app::small, col::muted, w);
    draw_footer(s, {{n ? 0 : -1, n ? tr("Lancer ou arrêter…") : ""}, {-1, "OPTIONS " + std::string(tr("Importer un .elf…"))}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
}

// ---- Accueil : joueurs, galerie, trophées, santé --------------------------------------------------------------------
// Une rangée de boutons sous les cartes. Chaque écran est lu à son ouverture (et sur △), jamais en boucle.

int Ui::hub_index() const {
    if (hub_ == Hub::none) return hub_focus_;
    for (int i = 0; i < hub_count; ++i) if (hub_all[i] == hub_) return i;
    return -1;
}

int Ui::view_pill(Surface& s, int x, int y, const std::string& t, bool on, bool focus) {
    const int tw = Surface::measure(t, app::small), w = tw + 40;
    s.rect(x, y, w, 44, on ? rgb(255, 255, 255, 52) : rgb(255, 255, 255, 20), 22);
    if (on) s.rect(x + 20, y + 37, tw, 4, col::accent, 2);  // le trait, comme l'onglet actif ; jamais un fond plein (un bouton)
    if (focus) s.outline(x - 3, y - 3, w + 6, 50, col::accent, 25, 3);
    s.text(font_, x + 20, y + 6, t, app::small, on ? col::text : col::muted);  // 3.2.60 : la couleur du thème (lisible en thème clair), comme Backup Center
    return w;
}

std::string Ui::view_label(const View& v) const {
    std::string t = tr(v.name);
    if (v.kind == ViewKind::hub && v.arg == static_cast<int>(Hub::notices)) { if (const int u = static_cast<int>(home_notices_["unread"].as_int(0))) t += " · " + std::to_string(u); }
    if (v.kind == ViewKind::game && v.arg == 5 && derived_.to_back_up > 0) t += " · " + std::to_string(derived_.to_back_up);
    if (v.kind == ViewKind::game && v.arg == 0 && tab_ == games && game_view_ != 0 && game_view_ != 5) t += " · " + std::string(tr(game_views[game_view_]));
    return t;
}

std::string Ui::hub_next_name() const {  // □ : la vue suivante de l'onglet, dite dans l'aide (jamais une action)
    if (tab_ == shop && hub_ == Hub::none) return tr("Catégorie suivante");
    const auto v = views_of(bar_tab());
    if (v.size() < 2) return std::string();
    return trf("Vue : %s", tr(v[static_cast<std::size_t>((std::max(0, view_index()) + 1) % static_cast<int>(v.size()))].name));
}

void Ui::hub_close() {
    hub_ = Hub::none; ++hub_serial_; hub_due_ = 0; hub_loading_ = false;
    gal_items_.clear(); gal_items_.shrink_to_fit(); hub_data_.clear(); hub_peers_.clear(); trp_rows_.clear();
}

// ---- C26 : la structure de Backup Center (onglets, vues de □, barre L3, Accueil) -------------------------------------
std::vector<Ui::View> Ui::views_of(Tab t) const {
    const auto hub = [](const char* n, Hub h) { return View{n, ViewKind::hub, static_cast<int>(h)}; };
    if (settings_) {  // 1/12 : Paramètres › Général : ses trois onglets sont les vues de □ ; ailleurs, aucune
        if (in_general(set_sec_)) return {{N_("Général"), ViewKind::setsec, sec_general}, {N_("Sons"), ViewKind::setsec, sec_sounds}, {N_("Notifications"), ViewKind::setsec, sec_notices}};  // 3.2.63 : ordre naturel, comme Backup Center
        return {};
    }
    switch (t) {
    case home: return {{N_("Aperçu"), ViewKind::native, 0}, hub(N_("Notifications"), Hub::notices), hub(N_("Tâches"), Hub::tasks)};
    case consoles: return {{N_("Consoles"), ViewKind::native, 0}, hub(N_("Santé"), Hub::health), hub(N_("En jeu"), Hub::ingame), {N_("Processus"), ViewKind::procs, 0}};
    case games:  // C34 : 4 vues, ordre fixe ; « Sur une seule PS5 »… « Applications » : des filtres de la Bibliothèque (≡ Affichage)
        return {{N_("Bibliothèque"), ViewKind::game, 0}, {N_("À sauvegarder"), ViewKind::game, 5}, hub(N_("Organiser"), Hub::organize), hub(N_("Soirée jeu"), Hub::night)};
    case players: return {hub(N_("Joueurs"), Hub::players), hub(N_("Trophées"), Hub::trophies), hub(N_("Bilan"), Hub::recap), hub(N_("Moments"), Hub::moments), hub(N_("Galerie"), Hub::gallery)};
    case updates: return {{N_("Nos applis"), ViewKind::native, 0}, {N_("Payloads"), ViewKind::payloads, 0}};
    case friends: return {{N_("Amis"), ViewKind::native, 0}, {N_("Reçus"), ViewKind::offers, 1}};
    case shop: {  // C14 : Orbit et BlackBox seulement s'ils sont sur cette console (comme le bandeau de Backup Center)
        std::vector<View> v{{N_("Applis homebrew"), ViewKind::store, 0}};
        for (const auto& a : shop_dl_["apps"].items())
            if (a["present"].as_bool()) v.push_back(a["id"].as_string() == "orbit" ? View{"Orbit", ViewKind::store, 1} : View{"BlackBox", ViewKind::store, 2});
        return v;
    }
    default: return {{N_("Toutes"), ViewKind::native, 0}};
    }
}

Ui::Tab Ui::bar_tab() const {
    if (tab_ == processes) return proc_payloads_ ? updates : consoles;
    return tab_;
}

int Ui::view_index() const {
    const auto v = views_of(bar_tab());
    for (int i = 0; i < static_cast<int>(v.size()); ++i) {
        const View& x = v[static_cast<std::size_t>(i)];
        if (x.kind == ViewKind::setsec) { if (x.arg == set_sec_) return i; continue; }
        if (hub_ != Hub::none) { if (x.kind == ViewKind::hub && x.arg == static_cast<int>(hub_)) return i; continue; }
        if (x.kind == ViewKind::game && tab_ == games && (game_view_ == x.arg || (x.arg == 0 && game_view_ != 5))) return i;  // un filtre : dans la Bibliothèque
        if (x.kind == ViewKind::procs && tab_ == processes && !proc_payloads_) return i;
        if (x.kind == ViewKind::payloads && tab_ == processes && proc_payloads_) return i;
        if (x.kind == ViewKind::offers && tab_ == friends && offer_view_ == x.arg) return i;
        if (x.kind == ViewKind::store && tab_ == shop && shop_src_ == x.arg) return i;
        if (x.kind == ViewKind::native && tab_ == bar_tab() && !(tab_ == friends && offer_view_)) return i;
    }
    return hub_ == Hub::none ? 0 : -1;  // un écran hors des vues (⌕, Switch, Dépannage) : aucune
}

void Ui::go_view(Tab t, int i, bool lazy) {
    const auto v = views_of(t);
    if (v.empty()) return;
    const View x = v[static_cast<std::size_t>(std::clamp(i, 0, static_cast<int>(v.size()) - 1))];
    if (x.kind == ViewKind::setsec) {  // un onglet de Paramètres › Général : on reste dans les Paramètres
        set_sec_ = x.arg; set_row_ = 0;
        if (set_zone_ == 1 && !settings_rows()) set_zone_ = 0;
        return;
    }
    if (sheet_) { sheet_ = false; hist_ = auto_ = play_ = log_ = diag_ = lib_ = files_ = false; if (rp_) { rp_ = false; ++rp_serial_; } if (ev_) { ev_ = false; ++ev_serial_; } }
    from_settings_ = false;
    journal_ = false;
    if (x.kind != ViewKind::offers && t == friends) offer_view_ = 0;
    tab_ = t;
    if (x.kind == ViewKind::hub) {
        const Hub h = static_cast<Hub>(x.arg);
        if (lazy) { hub_ = h; ++hub_serial_; hub_reset(); hub_due_ = now_ + 350; }  // □ □ □ : seul le menu où l'on s'arrête est lu
        else hub_open(h);
        return;
    }
    if (hub_ != Hub::none) hub_close();
    if (x.kind == ViewKind::game) { game_view_ = x.arg; game_sel_ = 0; }
    else if (x.kind == ViewKind::procs) { tab_ = processes; proc_payloads_ = false; }
    else if (x.kind == ViewKind::payloads) { tab_ = processes; proc_payloads_ = true; }
    else if (x.kind == ViewKind::offers) { offer_view_ = x.arg; offer_sel_ = 0; }
    else if (x.kind == ViewKind::store && shop_src_ != x.arg) {  // une autre vue : ses filtres repartent de « Tout »
        shop_src_ = x.arg; shop_pill_ = shop_filter_ = 0; shop_pills_ = false; store_sel_ = 0; store_place_.clear(); store_dirty_ = true; shop_id_.clear();
        shop_cat_.clear(); shop_updates_ = shop_installed_ = false; shop_dirty_ = true; shop_sel_ = 0;
    }
    model_.refresh_now();
}

void Ui::go_tab(Tab t) {
    if (t == players) { go_view(players, 0, true); return; }  // Joueurs n'a que des menus : le premier, lu si l'on s'y arrête
    if (t == bar_tab() && hub_ == Hub::none && !sheet_) return;
    const int keep = t == games ? game_view_ : 0;  // Jeux garde sa vue ; les autres reviennent à la première
    go_view(t, t == games ? keep : 0, true);
}

// 3.2.63 : Paramètres › Général › Langue (et l'écran de départ) : la liste, comme Backup Center ; appliquée tout de suite,
// gardée par le moteur (la même que Backup Center).
void Ui::open_language() {
    const app::i18n::Language* sys = app::i18n::find(app::i18n::system_code());
    std::vector<Choice> ch;
    auto pick = [this](std::string code) { return [this, code] { (void)app::i18n::apply(code); seen_language_ = code; save_setting("language", code); }; };
    ch.push_back({trf("Automatique (%s)", !sys ? "English" : sys->tv_ok ? app::i18n::label(*sys).c_str() : sys->english.c_str()), pick("auto")});
    int sel = 0;
    for (const auto& l : app::i18n::languages()) {
        if (l.code == app::i18n::setting()) sel = static_cast<int>(ch.size());
        ch.push_back({l.tv_ok ? app::i18n::label(l) : trf("%s (bientôt sur la télé)", l.english.c_str()), pick(l.code)});
    }
    ch.push_back({tr("Fermer"), nullptr});
    open_dialog(tr("Langue"), "", std::move(ch), true);
    if (dialog_) dialog_->sel = sel;
}

void Ui::view_next() {
    const Tab t = bar_tab();
    const auto v = views_of(t);
    if (v.size() < 2) return;
    go_view(t, (std::max(0, view_index()) + 1) % static_cast<int>(v.size()), true);
}

void Ui::close_overlays() {
    hdr_icon_ = 0;
    if (sheet_) { sheet_ = false; hist_ = auto_ = play_ = log_ = diag_ = lib_ = files_ = false; if (rp_) { rp_ = false; ++rp_serial_; } if (ev_) { ev_ = false; ++ev_serial_; } }
    if (hub_ == Hub::search || from_settings_) hub_close();
    from_settings_ = false;
    menus_open_ = false;
    settings_ = false;
    news_open_ = false;
    journal_ = false;
    shop_credits_ = false;
}

// L3 : la barre du haut sur deux rangées, sur place : en haut les onglets, ⌕ et ⚙ ; en dessous les vues de celui qui est
// choisi (ou les rubriques des Paramètres). ✕ y va ; ○ ou L3 : la barre redevient comme avant (input_menus, draw_menus).
void Ui::hub_fetch(std::vector<std::string> paths, std::vector<pbc::Json> got, std::function<void(const std::vector<pbc::Json>&)> done) {
    if (got.size() == paths.size()) { done(got); return; }
    auto step = pending_step_;
    auto mu = pending_mu_;
    const std::string path = paths[got.size()];
    model_.request("GET", path, "", [this, step, mu, paths, got, done, n = hub_serial_](const std::string& e, const pbc::Json& j) {
        std::vector<pbc::Json> next = got;
        next.push_back(e.empty() ? j : pbc::Json());
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, paths, next, done, n, e] {
            if (hub_ == Hub::none || n != hub_serial_) return;
            if (next.size() == 1 && !e.empty()) hub_error_ = e;  // cette PS5 : la raison est dite
            hub_fetch(paths, next, done);
        };
    });
}

void Ui::hub_fetch_all(std::vector<std::string> paths, std::function<void(const std::vector<pbc::Json>&, bool)> done) {
    auto got = std::make_shared<std::vector<pbc::Json>>(paths.size());
    auto left = std::make_shared<std::size_t>(paths.size());
    for (std::size_t i = 0; i < paths.size(); ++i) {
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("GET", paths[i], "", [this, step, mu, i, got, left, done, n = hub_serial_](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, i, got, left, done, n, e, j] {
                if (hub_ == Hub::none || n != hub_serial_) return;
                (*got)[i] = e.empty() ? j : pbc::Json();
                if (i == 0 && !e.empty()) hub_error_ = e;  // cette PS5 : la raison est dite
                if (*left) --*left;
                done(*got, *left == 0);
            };
        });
    }
}

void Ui::hub_reset() {
    if (hub_ != Hub::players) { parental_pin_.clear(); fam_pins_.clear(); pin_who_.clear(); }  // C21 ; 29/11 : ni sa PS5 ni une autre
    hub_sel_ = 0; hub_loading_ = true; hub_waits_ = false; hub_error_.clear(); hub_data_.clear(); hub_peers_.clear(); trp_rows_.clear(); trp_set_.clear(); ply_ = false; gal_view_ = false; gal_marked_.clear(); gal_items_.clear(); hub_json_ = pbc::Json();
}

void Ui::hub_open(Hub h, bool typing) {
    hub_ = h;
    ++hub_serial_;
    help_essais_ = false;
    essais_load();  // 29/11 : les fonctions en essai de cette PS5, pour les régler à côté de leur fonction (une lecture)
    hub_due_ = 0;
    if (h != Hub::trophies) { trp_player_.clear(); trp_query_.clear(); }
    hub_reset();
    hub_focus_ = hub_index();
    if (!from_settings_) {  // C26 : le menu est une vue d'un onglet, qui s'allume dans la barre
        if (h == Hub::players || h == Hub::trophies || h == Hub::recap || h == Hub::moments || h == Hub::gallery) tab_ = players;
        else if (h == Hub::health || h == Hub::ingame) tab_ = consoles;
        else if (h == Hub::notices || h == Hub::tasks) tab_ = home;
        else if (h == Hub::organize || h == Hub::night) tab_ = games;
    }
    if (h == Hub::gallery) { gallery_load(false); return; }
    if (h == Hub::search) {
        hub_loading_ = false;
        if (typing) open_keyboard(tr("Rechercher partout"), hub_query_, [this](const std::string& x) { hub_query_ = x; hub_sel_ = 0; });
        return;
    }
    if (h == Hub::organize) { hub_loading_ = false; model_.refresh_now(); return; }
    if (h == Hub::night) {  // C18 : la soirée (et son récap), puis la préparation du jeu choisi (une lecture par PS5)
        night_prep_ = pbc::Json();
        night_list_.clear();
        for (const auto& g : snap_->games) if (!g.app && !g.tid.empty() && !g.where.empty()) night_list_.push_back({g.tid, g.title, static_cast<int>(g.where.size())});
        std::sort(night_list_.begin(), night_list_.end(), [](const NightGame& a, const NightGame& b) { return a.consoles != b.consoles ? a.consoles > b.consoles : a.title < b.title; });
        std::vector<std::string> p{"/api/v2/night?recap=1"};
        if (!night_tid_.empty()) p.push_back("/api/v2/night/prepare?title_id=" + night_tid_);
        hub_fetch(p, {}, [this](const std::vector<pbc::Json>& got) {
            hub_loading_ = false;
            hub_waits_ = !got[0].is_object() && hub_error_ == tr("Mettez à jour Backup Center (moteur trop ancien)");
            hub_json_ = got[0];
            if (got.size() > 1) night_prep_ = got[1];
        });
        return;
    }
    if (h == Hub::notices || h == Hub::help) {
        std::vector<std::string> p{h == Hub::notices ? "/api/v2/notices" : "/api/v2/help/checks"};
        if (h == Hub::help) { p.push_back("/api/v2/center/features"); p.push_back("/api/v2/help/qr"); }
        hub_fetch(p, {}, [this, h](const std::vector<pbc::Json>& got) {
            hub_loading_ = false;
            hub_waits_ = !got[0].is_object() && hub_error_ == tr("Mettez à jour Backup Center (moteur trop ancien)");
            hub_json_ = got[0];
            if (h == Hub::help) { hub_features_ = got[1]; hub_qr_ = got[2]; }
            // 1/12 (propriétaire) : ouvrir le journal ne marque plus tout comme vu : une par une (✕), ou « Tout marquer comme vu » (≡).
        });
        return;
    }
    if (h == Hub::onion) { onion_load(); return; }  // 30/11
    if (h == Hub::ingame) { ingame_ = pbc::Json(); ingame_at_ = 0; ingame_wait_ = false; ingame_load(); return; }  // C39b
    if (h == Hub::tasks) { tasks_load(false); return; }
    if (h == Hub::recap) { recap_load(); return; }
    if (h == Hub::moments) { moments_load(); return; }
    if (h == Hub::switches) { switch_load(); return; }
    if (h == Hub::health) {  // 0.7 : le ventilateur de cette PS5, à l'ouverture de Santé seulement
        hub_body_.clear();
        hub_overlay_.clear();  // C30
        health_hist_load();    // C41
        // « Sauvegarde complète » juste : la liste des archives fait reprendre au moteur la date de la plus récente de cette PS5
        // (lue à l'ouverture de Santé seulement ; la date arrive au relevé suivant).
        model_.command("GET", "/api/v2/fullbackup/archives", "");
        std::vector<std::string> ids{""};
        for (const auto& c : snap_->consoles) if (!c.here && c.online && c.paired) ids.push_back(c.id);
        for (const auto& id : ids) {  // une lecture par PS5 (la sienne, bornée à 2 s par son moteur), jamais en boucle
            auto step = pending_step_;
            auto mu = pending_mu_;
            const std::string path = id.empty() ? std::string("/api/v2/body") : "/api/v2/link/peer?instance=" + id + "&what=body";
            model_.request("GET", path, "", [this, step, mu, id, n = hub_serial_](const std::string& e, const pbc::Json& j) {
                std::lock_guard<std::mutex> l(*mu);
                *step = [this, e, j, n, id] { if (n == hub_serial_) hub_body_[id] = e.empty() && j.is_object() ? j : pbc::Json::object(); };
            });
            const std::string op = id.empty() ? std::string("/api/v2/overlay") : "/api/v2/link/peer?instance=" + id + "&what=overlay";  // C30
            model_.request("GET", op, "", [this, step, mu, id, n = hub_serial_](const std::string& e, const pbc::Json& j) {
                std::lock_guard<std::mutex> l(*mu);
                *step = [this, e, j, n, id] { if (n == hub_serial_) hub_overlay_[id] = e.empty() && j.is_object() ? j : pbc::Json::object(); };
            });
        }
    }
    const std::string what = h == Hub::players ? "family" : h == Hub::trophies ? "trophies" : "health";
    std::vector<std::string> paths{"/api/v2/" + what}, who, ids{""};
    for (const auto& c : snap_->consoles) if (c.here) who.push_back(console_name(c));
    if (who.empty()) who.push_back(tr("cette PS5"));
    for (const auto& c : snap_->consoles) if (!c.here && c.online && c.paired) { paths.push_back("/api/v2/link/peer?instance=" + c.id + "&what=" + what); who.push_back(console_name(c)); ids.push_back(c.id); }
    // 1/12 (lenteur vue par le propriétaire) : toutes les PS5 en même temps ; l'écran s'affiche dès la première réponse, puis
    // se complète, dans l'ordre (cette PS5 d'abord), sans attendre une PS5 lente ou injoignable par la liaison.
    auto slots = std::make_shared<std::vector<pbc::Json>>(paths.size());
    for (std::size_t i = 0; i < paths.size(); ++i) {
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("GET", paths[i], "", [this, step, mu, i, slots, who, ids, n = hub_serial_](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, i, slots, who, ids, n, e, j] {
                if (hub_ == Hub::none || n != hub_serial_) return;
                (*slots)[i] = e.empty() && j.is_object() ? j : pbc::Json();
                hub_loading_ = false;  // ce qu'il a, tout de suite
                if (i == 0) {
                    if (!e.empty()) hub_error_ = e;  // cette PS5 : la raison est dite
                    hub_waits_ = !j.is_object() && e == tr("Mettez à jour Backup Center (moteur trop ancien)");
                }
                hub_data_.clear(); hub_peers_.clear();
                for (std::size_t k = 0; k < slots->size(); ++k)  // une PS5 plus ancienne n'a pas cette page
                    if ((*slots)[k].is_object()) { hub_data_.push_back({who[k], (*slots)[k]}); hub_peers_.push_back(ids[k]); }
                trophy_rows();
                players_merge();
            };
        });
    }
}

// C41 : l'historique de Santé, une lecture par PS5 (la sienne, et chaque PS5 jumelée allumée), ramenée à 96 colonnes : le
// maximum de chaque colonne (la chaleur et la charge qui montent se voient), la mémoire libre au minimum, « en jeu » si un point
// de la colonne l'était.
// 1/12 : le seuil des ventilateurs de cette PS5 (C39, refusé tant que son essai n'est pas allumé : la question, puis on
// réessaie), le même choix depuis Santé (≡) et « En jeu » (✕). onionHEN au seuil : ses réglages, qui décident à sa place.
void Ui::fan_menu(std::function<void()> done) {
    std::vector<Choice> ch;
    ch.push_back({tr("Annuler"), nullptr});
    for (const int v : {0, 60, 65, 70, 75, 80}) ch.push_back({v ? std::to_string(v) + " °C" : std::string(tr("Réglage d'usine")), [this, v, done] {
        pbc::Json b = pbc::Json::object();
        b.set("target", v);
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("POST", "/api/v2/fan", b.dump(), [this, step, mu, v, done](const std::string& e, const pbc::Json&) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e, v, done] {
                if (essai_catch(e, nullptr)) return;
                if (!e.empty()) { toast(e); return; }
                toast(v ? trf("Seuil des ventilateurs : %d °C", v) : std::string(tr("Ventilateurs : réglage d'usine")));
                if (done) done();
            };
        });
    }});
    open_dialog(tr("Seuil des ventilateurs"), tr("Les ventilateurs accélèrent plus tôt, réglé par PS5 Center lui-même, sans onionHEN."), std::move(ch), true);
}

void Ui::health_hist_load() {
    static const char* const ranges[] = {"1h", "24h", "7d"};
    const std::string r = ranges[std::clamp(hist_range_, 0, 2)];
    std::vector<std::string> ids{""};
    for (const auto& c : snap_->consoles) if (!c.here && c.online && c.paired) ids.push_back(c.id);
    for (const auto& id : ids) {
        auto step = pending_step_;
        auto mu = pending_mu_;
        const std::string path = id.empty() ? "/api/v2/health/history?range=" + r : "/api/v2/link/peer?instance=" + id + "&what=health-" + r;
        model_.request("GET", path, "", [this, step, mu, id, n = hub_serial_](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e, j, n, id] {
                if (n != hub_serial_) return;
                HistView v;
                if (e.empty() && j.is_object()) {
                    v.sensors = j["sensors_on"].as_bool(); v.fan_on = j["fan_on"].as_bool(); v.load_ok = j["load_available"].as_bool();
                    const auto& pts = j["points"];
                    const std::size_t np = pts.size(), cols = 96;
                    if (np) {
                        for (auto* a : {&v.cpu, &v.fan, &v.load, &v.mem}) a->assign(cols, -1);
                        v.game.assign(cols, false);
                        const char* keys[] = {"cpu", "fan", "load", "mem"};
                        for (std::size_t i = 0; i < np; ++i) {
                            const pbc::Json& p = pts[i];
                            const std::size_t c = std::min(cols - 1, i * cols / np);
                            std::vector<int>* arr[] = {&v.cpu, &v.fan, &v.load, &v.mem};
                            for (int m = 0; m < 4; ++m) {
                                if (!p.has(keys[m])) continue;
                                const int x = static_cast<int>(p[keys[m]].as_int());
                                int& cell = (*arr[m])[c];
                                cell = cell < 0 ? x : m == 3 ? std::min(cell, x) : std::max(cell, x);
                                v.last[m] = x;
                            }
                            if (p["game"].as_bool()) v.game[c] = true;
                        }
                    }
                }
                hub_hist_[id] = std::move(v);
            };
        });
    }
}

void Ui::hub_post(const std::string& path, const std::string& body) {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", path, body, [this, step, mu, n = hub_serial_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n] {
            if (hub_ == Hub::none || n != hub_serial_) return;
            if (!e.empty()) { toast(e); return; }
            if (hub_ == Hub::help) hub_features_ = j; else hub_json_ = j;
        };
    });
}

// La recherche unique : écrans, jeux et consoles déjà connus ; aucun appel.
std::vector<Ui::Found> Ui::hub_found() {
    std::vector<Found> out;
    const std::string q = folded(hub_query_);
    auto hit = [&](const std::string& s) { return !q.empty() && folded(s).find(q) != std::string::npos; };
    const std::pair<const char*, Hub> screens[] = {{N_("Joueurs"), Hub::players}, {N_("Bilan de la maison"), Hub::recap}, {N_("Moments forts"), Hub::moments}, {N_("Galerie"), Hub::gallery}, {N_("Trophées"), Hub::trophies}, {N_("Santé"), Hub::health}, {N_("En jeu"), Hub::ingame}, {N_("Switch"), Hub::switches}, {N_("Tâches"), Hub::tasks}, {N_("Organiser"), Hub::organize}, {N_("Notifications"), Hub::notices}, {N_("Dépannage"), Hub::help}, {N_("Soirée jeu"), Hub::night}};
    for (const auto& [n, h] : screens) if (hit(tr(n))) out.push_back({tr(n), tr("écran"), [this, h = h] { hub_open(h); }});
    for (int i = 0; i < tab_count; ++i) if (hit(tr(tab_names[i]))) out.push_back({tr(tab_names[i]), tr("onglet"), [this, i] { hub_ = Hub::none; tab_ = static_cast<Tab>(i); }});
    if (hit(tr("Paramètres"))) out.push_back({tr("Paramètres"), tr("écran"), [this] { hub_ = Hub::none; settings_ = true; set_zone_ = 0; set_row_ = 0; }});
    if (hit(tr("Installer un jeu"))) out.push_back({tr("Installer un jeu"), tr("écran"), [this] { hub_ = Hub::none; open_deploy(false); }});
    // Les écrans de la fiche de cette PS5, et la vue « Jamais joués » de Jeux.
    std::string here_name = tr("Cette PS5");
    for (const auto& c : snap_->consoles) if (c.here) here_name = console_name(c);
    auto sheet_here = [this] { hub_ = Hub::none; tab_ = consoles; sheet_ = true; sheet_id_.clear(); sheet_here_ = true; sheet_sel_ = 0; };
    if (hit(tr("Quand… alors…"))) out.push_back({tr("Quand… alors…"), here_name, [this, sheet_here, here_name] { sheet_here(); ev_ = true; ev_sel_ = 0; ev_peer_.clear(); ev_name_ = here_name; rules_load(); }});
    if (hit(tr("Jouer à distance"))) out.push_back({tr("Jouer à distance"), here_name, [this, sheet_here, here_name] { sheet_here(); rp_ = true; rp_user_ = 0; rp_peer_.clear(); rp_name_ = here_name; remote_load(); }});
    if (hit(tr("Historique"))) out.push_back({tr("Historique"), here_name, [this, sheet_here] { sheet_here(); hist_ = true; hist_sel_ = 0; model_.history_of("here"); }});
    if (hit(tr("Jamais joués"))) out.push_back({tr("Jamais joués"), tr("Jeux"), [this] { hub_ = Hub::none; tab_ = games; game_view_ = 4; game_console_.clear(); game_search_.clear(); game_sel_ = 0; }});
    if (hit(tr("À sauvegarder"))) out.push_back({tr("À sauvegarder"), tr("Jeux"), [this] { hub_ = Hub::none; tab_ = games; game_view_ = 5; game_console_.clear(); game_search_.clear(); game_sel_ = 0; }});
    for (const auto& c : snap_->consoles) { const std::string n = console_name(c); if (hit(n)) { const std::string id = c.id; const bool here = c.here; out.push_back({n, tr("console"), [this, id, here] { hub_ = Hub::none; tab_ = consoles; sheet_ = true; sheet_id_ = id; sheet_here_ = here; sheet_sel_ = 0; }}); } }
    for (const auto& g : snap_->games) {
        if (out.size() > 60) break;
        if (!hit(g.title) && !hit(g.tid)) continue;
        const std::string title = g.title;
        out.push_back({g.title, tr("jeu"), [this, title] { hub_ = Hub::none; tab_ = games; game_view_ = 0; game_console_.clear(); game_search_ = title; game_sel_ = 0; }});
    }
    return out;
}

void Ui::gallery_load(bool more) {
    hub_loading_ = true;
    const char* const kinds[] = {"", "&kind=photo", "&kind=video"};
    const std::size_t from = more ? gal_items_.size() : 0;
    hub_fetch({"/api/v2/gallery?count=60&from=" + std::to_string(from) + kinds[gal_kind_] + (gal_title_.empty() ? std::string() : "&title=" + gal_title_) + (gal_src_ ? "&source=copies" : "")}, {}, [this, more](const std::vector<pbc::Json>& got) {
        hub_loading_ = false;
        hub_waits_ = !got[0].is_object() && hub_error_ == tr("Mettez à jour Backup Center (moteur trop ancien)");
        if (!got[0].is_object()) return;
        if (!more) gal_items_.clear();
        gal_info_ = got[0];
        const pbc::Json& items = got[0]["items"];
        for (const auto& x : items.items()) gal_items_.push_back(x);
        gal_more_ = static_cast<std::int64_t>(gal_items_.size()) < gal_info_["total"].as_int();
    });
}

void Ui::gallery_menu() {
    std::vector<Choice> ch;
    if (gal_view_) {  // dans la visionneuse : copier celle-ci, ou l'éditer (30/11)
        ch.push_back({tr("Copier vers…"), [this] { gallery_copy_to(); }});
        gallery_edit(ch);
        ch.push_back({tr("Fermer"), nullptr});
        std::string what = tr("Galerie");  // 2/12, règle 1 : la capture affichée (son jeu, sinon son nom)
        if (hub_sel_ >= 0 && hub_sel_ < static_cast<int>(gal_items_.size())) {
            const pbc::Json& it = gal_items_[static_cast<std::size_t>(hub_sel_)];
            if (!it["game"].as_string().empty()) what = it["game"].as_string();
            else if (!it["name"].as_string().empty()) what = it["name"].as_string();
        }
        open_dialog(what, "", std::move(ch), true);
        return;
    }
    ch.push_back(essai_choice(essai_index("gallery")));  // 29/11 : la fonction en essai, réglée ici
    if (!gal_items_.empty()) ch.push_back({tr("Copier vers…"), [this] { gallery_copy_to(); }});
    if (!gal_items_.empty()) ch.push_back({tr("Partager (lien 24 h)…"), [this] { gallery_share(); }});  // 29/11
    gallery_edit(ch);  // 30/11 : Éditer (jamais l'original)
    ch.push_back({gal_src_ ? tr("Galerie de la console") : tr("Mes copies"), [this] { gal_src_ ^= 1; gal_title_.clear(); gal_title_name_.clear(); gal_marked_.clear(); hub_sel_ = 0; gallery_load(false); }});
    if (hub_sel_ >= 0 && hub_sel_ < static_cast<int>(gal_items_.size())) {  // 29/11 : le jeu de cette capture, dans Jeux
        const pbc::Json& it = gal_items_[static_cast<std::size_t>(hub_sel_)];
        const std::string title = it["game"].as_string();
        if (!it["title_id"].as_string().empty() && !title.empty() && title != it["title_id"].as_string())
            ch.push_back({trf("Voir le jeu : %s", title.c_str()), [this, title] { hub_close(); tab_ = games; game_view_ = 0; game_console_.clear(); game_search_ = title; game_sel_ = 0; }});
    }
    ch.push_back({tr("Un jeu…"), [this] {
        std::vector<pbc::Json> gs;
        for (const auto& g : gal_info_["games"].items()) gs.push_back(g);
        std::sort(gs.begin(), gs.end(), [](const pbc::Json& a, const pbc::Json& b) { return a["count"].as_int() > b["count"].as_int(); });
        std::vector<Choice> cg;
        cg.push_back({tr("Tous les jeux"), [this] { gal_title_.clear(); gal_title_name_.clear(); hub_sel_ = 0; gallery_load(false); }});
        for (std::size_t i = 0; i < gs.size() && i < 30; ++i) {
            const std::string tid = gs[i]["title_id"].as_string(), name = gs[i]["name"].as_string();
            cg.push_back({name + " · " + std::to_string(gs[i]["count"].as_int()), [this, tid, name] { gal_title_ = tid; gal_title_name_ = name; hub_sel_ = 0; gallery_load(false); }});
        }
        cg.push_back({tr("Annuler"), nullptr});
        open_dialog(tr("Un jeu…"), tr("Les captures d'un seul jeu, le nombre à côté."), std::move(cg), true);
    }});
    ch.push_back({tr("Fermer"), nullptr});
    open_dialog(tr("Galerie"), "", std::move(ch), true);
}

// 30/11 : Éditer, jamais l'original : recadrer écrit une NOUVELLE image PNG dans « Mes copies » ; renommer, seulement nos copies.
void Ui::gallery_edit(std::vector<Choice>& ch) {
    if (hub_sel_ < 0 || hub_sel_ >= static_cast<int>(gal_items_.size())) return;
    const pbc::Json& it = gal_items_[static_cast<std::size_t>(hub_sel_)];
    if (it["kind"].as_string() != "video") ch.push_back({tr("Recadrer en copie PNG…"), [this] { gal_view_ = true; gal_crop_ = true; crop_cx_ = crop_cy_ = 0.5f; }});
    if (it["kind"].as_string() == "video" && it["ext"].as_string() == "webm") ch.push_back({tr("Couper la vidéo en copie…"), [this] { gallery_trim(); }});  // 2/12
    if (it["copy"].as_bool()) ch.push_back({tr("Renommer la copie…"), [this] { gallery_rename(); }});
}

// 2/12 : Éditer › Couper une vidéo : le début, puis la fin (m:ss), puis une NOUVELLE copie .webm dans « Mes copies » ; la coupe
// part de la dernière image clé avant le début. L'original n'est jamais modifié.
namespace {
int parse_mss(const std::string& s) {  // « 1:05 », « 65 » → 65 ; -1 : illisible
    const auto c = s.find(':');
    auto num = [](const std::string& x) { if (x.empty() || x.size() > 5 || x.find_first_not_of("0123456789") != std::string::npos) return -1; return std::atoi(x.c_str()); };
    if (c == std::string::npos) return num(s);
    const int m = num(s.substr(0, c)), sec = num(s.substr(c + 1));
    return m < 0 || sec < 0 || sec > 59 ? -1 : m * 60 + sec;
}
std::string mss(int s) { char b[16]; std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); return b; }
}  // namespace

void Ui::gallery_trim() {
    if (hub_sel_ < 0 || hub_sel_ >= static_cast<int>(gal_items_.size())) return;
    const pbc::Json& it = gal_items_[static_cast<std::size_t>(hub_sel_)];
    const std::string id = it["id"].as_string();
    const int dur = static_cast<int>(it["duration"].as_int(0));
    if (dur >= 2) {  // 3.2.65 : la barre de temps, à la manette (toute la vidéo au départ)
        trim_dur_ = dur; trim_a_ = 0; trim_b_ = dur; trim_side_ = 0;
        gal_view_ = true; gal_trim_ = true;
        return;
    }
    open_entry(tr("Couper : début (m:ss)"), "0:00", [this, id, dur](const std::string& a) {
        const int from = parse_mss(a);
        if (from < 0 || (dur > 0 && from >= dur)) { toast(tr("Début illisible : écrivez m:ss, par exemple 1:05")); return; }
        open_entry(tr("Couper : fin (m:ss)"), mss(dur > 0 ? dur : from + 30), [this, id, from](const std::string& z) {
            const int to = parse_mss(z);
            if (to < 0 || to - from < 1) { toast(tr("Fin illisible ou avant le début")); return; }
            gallery_trim_send(id, from, to);
        });
    });
}

void Ui::gallery_trim_send(const std::string& id, int from, int to) {
    pbc::Json b = pbc::Json::object();
    b.set("id", id); b.set("from", from); b.set("to", to);
    toast(tr("Coupe en cours…"));
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/gallery/trim", b.dump(), [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] {
            if (!e.empty()) { toast(e); return; }
            toast(trf("Copie coupée : %s, dans Mes copies", mss(static_cast<int>(j["seconds"].as_int(0))).c_str()));
            gallery_load(false);
        };
    });
}

// ← → : une seconde ; L2 R2 : dix secondes ; ↑ ↓ : le début ou la fin ; ✕ : la copie ; ○ : annuler (input_hub).
void Ui::input_gal_trim(std::uint32_t k) {
    int& v = trim_side_ == 0 ? trim_a_ : trim_b_;
    if (k & (key::up | key::down)) trim_side_ = 1 - trim_side_;
    if (k & key::left) v -= 1;
    if (k & key::right) v += 1;
    if (k & key::l2) v -= 10;
    if (k & key::r2) v += 10;
    trim_a_ = std::clamp(trim_a_, 0, std::max(0, trim_dur_ - 1));
    trim_b_ = std::clamp(trim_b_, trim_a_ + 1, trim_dur_);
    if (trim_side_ == 0 && trim_a_ >= trim_b_) trim_a_ = trim_b_ - 1;
    if (!(k & key::cross)) return;
    if (hub_sel_ < 0 || hub_sel_ >= static_cast<int>(gal_items_.size())) return;
    gal_trim_ = false;
    gallery_trim_send(gal_items_[static_cast<std::size_t>(hub_sel_)]["id"].as_string(), trim_a_, trim_b_);
}

void Ui::draw_gal_trim(Surface& s) {
    const int W = app::screen_w, x0 = margin, bw = W - 2 * margin, y0 = 760;
    s.rect(0, 700, W, 300, rgb(10, 8, 24, 225));
    s.text(font_, x0, 716, trf("Couper la vidéo · %s → %s · %s", mss(trim_a_).c_str(), mss(trim_b_).c_str(), mss(trim_b_ - trim_a_).c_str()), app::body, rgb(255, 255, 255), bw);
    const int d = std::max(1, trim_dur_);
    const int ax = x0 + static_cast<int>(static_cast<long long>(bw) * trim_a_ / d), bx = x0 + static_cast<int>(static_cast<long long>(bw) * trim_b_ / d);
    s.rect(x0, y0 + 40, bw, 16, rgb(255, 255, 255, 40), 8);
    s.rect(ax, y0 + 40, std::max(8, bx - ax), 16, col::accent, 8);
    for (int side = 0; side < 2; ++side) {
        const int hx = side == 0 ? ax : bx;
        const bool on = trim_side_ == side;
        s.rect(hx - (on ? 8 : 5), y0 + 24, on ? 16 : 10, 48, on ? rgb(255, 255, 255) : rgb(200, 190, 230), 5);
        const std::string lab = std::string(side == 0 ? tr("Début") : tr("Fin")) + " " + mss(side == 0 ? trim_a_ : trim_b_);
        const int lw = Surface::measure(lab, app::small);
        s.text(font_, std::clamp(hx - lw / 2, x0, x0 + bw - lw), y0 + 84, lab, app::small, on ? rgb(255, 255, 255) : rgb(190, 182, 214));
    }
    s.text(font_, x0, y0 + 130, tr("La coupe part de l'image clé avant le début. L'original n'est pas modifié."), app::small, rgb(214, 206, 236), bw);
    draw_footer(s, {{0, tr("Créer la copie")}, {-1, "← → " + std::string(tr("1 s"))}, {-1, "L2 R2 " + std::string(tr("10 s"))}, {-1, "↑ ↓ " + std::string(tr("Début ou fin"))}, {1, tr("Annuler")}});
}

void Ui::gallery_rename() {
    if (hub_sel_ < 0 || hub_sel_ >= static_cast<int>(gal_items_.size())) return;
    const pbc::Json& it = gal_items_[static_cast<std::size_t>(hub_sel_)];
    const std::string id = it["id"].as_string(), name = it["name"].as_string();
    open_entry(tr("Renommer la copie"), name.substr(0, name.rfind('.')), [this, id](const std::string& x) {
        pbc::Json b = pbc::Json::object();
        b.set("id", id); b.set("name", x);
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("POST", "/api/v2/gallery/rename", b.dump(), [this, step, mu](const std::string& e, const pbc::Json&) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e] { if (!e.empty()) { toast(e); return; } toast(tr("Copie renommée")); gallery_load(false); };
        });
    });
}

namespace {
constexpr int crop_w[] = {1, 4, 9, 16}, crop_h[] = {1, 3, 16, 9};
constexpr const char* crop_names[] = {"1:1", "4:3", "9:16", "16:9"};
}  // namespace

// Le cadre à l'écran : l'image en grand remplit l'écran (16:9, comme les captures de la PS5) ; le moteur fait le même calcul
// sur l'image elle-même (le plus grand cadre de ce format, divisé par le zoom, autour du même centre).
void Ui::crop_frame(int& x, int& y, int& w, int& h) const {
    const int W = app::screen_w, H = app::screen_h, f = std::clamp(crop_fmt_, 0, 3), z = crop_zoom_ + 1;
    w = W; h = H;
    if (W * crop_h[f] > H * crop_w[f]) w = H * crop_w[f] / crop_h[f]; else h = W * crop_h[f] / crop_w[f];
    w /= z; h /= z;
    x = std::clamp(static_cast<int>(crop_cx_ * W - w / 2.0f), 0, W - w);
    y = std::clamp(static_cast<int>(crop_cy_ * H - h / 2.0f), 0, H - h);
}

void Ui::input_gal_crop(std::uint32_t k) {
    const float step = 0.04f;
    if (k & key::left) crop_cx_ -= step;
    if (k & key::right) crop_cx_ += step;
    if (k & key::up) crop_cy_ -= step;
    if (k & key::down) crop_cy_ += step;
    if (k & key::r2) crop_fmt_ = (crop_fmt_ + 1) % 4;
    if (k & key::l2) crop_zoom_ = (crop_zoom_ + 1) % 3;
    int x, y, w, h;
    crop_frame(x, y, w, h);  // le centre suit le cadre (jamais de pas perdu contre un bord)
    crop_cx_ = (x + w / 2.0f) / app::screen_w;
    crop_cy_ = (y + h / 2.0f) / app::screen_h;
    if (k & key::cross) gallery_crop_save();
}

void Ui::gallery_crop_save() {
    if (hub_sel_ < 0 || hub_sel_ >= static_cast<int>(gal_items_.size())) return;
    pbc::Json b = pbc::Json::object();
    b.set("id", gal_items_[static_cast<std::size_t>(hub_sel_)]["id"]); b.set("format", crop_names[std::clamp(crop_fmt_, 0, 3)]); b.set("zoom", crop_zoom_ + 1);
    b.set("cx", static_cast<double>(crop_cx_)); b.set("cy", static_cast<double>(crop_cy_));
    gal_crop_ = false;
    toast(tr("Recadrage…"));
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/gallery/crop", b.dump(), [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] {
            if (!e.empty() || !j.is_object()) { toast(e.empty() ? std::string(tr("réponse illisible")) : e); return; }
            const std::string id = j["id"].as_string();
            toast(trf("Copie créée dans « Mes copies » : %s", id.substr(id.find('/') + 1).c_str()));
            if (gal_src_) gallery_load(false);
        };
    });
}

void Ui::draw_gal_crop(Surface& s) {
    int x, y, w, h;
    crop_frame(x, y, w, h);
    const int W = app::screen_w, H = app::screen_h;
    const std::uint32_t dim = rgb(0, 0, 0, 170);
    s.rect(0, 0, W, y, dim);
    s.rect(0, y + h, W, H - y - h, dim);
    s.rect(0, y, x, h, dim);
    s.rect(x + w, y, W - x - w, h, dim);
    s.outline(x, y, w, h, col::accent, 0, 4);
    s.rect(margin, 40, 1100, 104, rgb(10, 8, 24, 225), 28);
    s.text(font_, margin + 28, 50, trf("Recadrer en copie PNG · %s · ×%d", crop_names[std::clamp(crop_fmt_, 0, 3)], crop_zoom_ + 1), app::body, rgb(255, 255, 255), 1040);
    s.text(font_, margin + 28, 94, tr("Les flèches déplacent le cadre. L'original n'est pas modifié."), app::small, rgb(214, 206, 236), 1040);
    draw_footer(s, {{0, tr("Créer la copie")}, {-1, "R2 " + std::string(tr("Format"))}, {-1, "L2 " + std::string(tr("Zoom"))}, {1, tr("Annuler")}});
}

// 29/11 : un lien sur la capture choisie (le moteur la sert en .zip, en lecture seule, 24 h) ; l'adresse et son code QR à l'écran.
void Ui::gallery_share() {
    if (hub_sel_ < 0 || hub_sel_ >= static_cast<int>(gal_items_.size())) return;
    const pbc::Json& it = gal_items_[static_cast<std::size_t>(hub_sel_)];
    pbc::Json b = pbc::Json::object();
    b.set("kind", "gallery"); b.set("id", it["id"]); b.set("title", it["game"].as_string().empty() ? it["name"] : it["game"]); b.set("hours", 24);
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/shares/out", b.dump(), [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] {
            if (!e.empty() || !j.is_object()) { toast(e.empty() ? std::string(tr("réponse illisible")) : e); return; }
            gal_share_ = j;
        };
    });
}

void Ui::draw_gal_share(Surface& s) {
    const int w = 760, h = 620, x = (app::screen_w - w) / 2, y = 200;
    s.rect(0, 0, app::screen_w, app::screen_h, rgb(0, 0, 0, 150));
    s.rect(x, y, w, h, col::panel, 28);
    s.text(font_, x + 40, y + 30, tr("Partager cette capture"), app::body, col::text, w - 80);
    const pbc::Json& qr = gal_share_["qr"];
    if (const int q = static_cast<int>(qr.size()); q > 0) {  // noir sur blanc, comme le code de Dépannage
        const int cell = std::max(4, 300 / (q + 4)), side = cell * (q + 4), qx = x + (w - side) / 2, qy = y + 90;
        s.rect(qx, qy, side, side, rgb(255, 255, 255), 16);
        for (int r0 = 0; r0 < q; ++r0) {
            const std::string line = qr[static_cast<std::size_t>(r0)].as_string();
            for (int c0 = 0; c0 < q && c0 < static_cast<int>(line.size()); ++c0) if (line[static_cast<std::size_t>(c0)] == '1') s.rect(qx + (c0 + 2) * cell, qy + (r0 + 2) * cell, cell, cell, rgb(10, 8, 24));
        }
    }
    s.text(font_, x + 40, y + h - 130, gal_share_["url"].as_string(), app::small, col::text, w - 80);
    s.text(font_, x + 40, y + h - 90, tr("Valable 24 h, sur le même réseau. La galerie de la console n'est pas modifiée."), app::small, col::muted, w - 80);
    draw_footer(s, {{-1, "OPTIONS " + std::string(tr("Arrêter le lien"))}, {1, tr("Fermer")}});
}

void Ui::gallery_copy_to() {
    std::vector<std::string> ids = gal_marked_;
    if (ids.empty() && hub_sel_ < static_cast<int>(gal_items_.size())) ids.push_back(gal_items_[static_cast<std::size_t>(hub_sel_)]["id"].as_string());
    if (ids.empty()) return;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/files/places", "", [this, step, mu, ids](const std::string& e, const pbc::Json& places) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, places, ids] {
            if (!e.empty()) { toast(e); return; }
            std::vector<Choice> ch;
            for (const auto& p : places.items()) {
                if (ch.size() == 6) break;
                const std::string id = p["id"].as_string();
                pbc::Json b = pbc::Json::object(), a = pbc::Json::array();
                for (const auto& x : ids) a.push(x);
                b.set("ids", a); b.set("dst_place", id);
                const std::string body = b.dump();
                ch.push_back({p["label"].as_string(), [this, body] { gal_marked_.clear(); run("POST", "/api/v2/gallery/copy", body, tr("Copie lancée : suivez-la dans les tâches")); }});
            }
            ch.push_back({tr("Annuler"), nullptr});
            open_dialog(trf("Copier vers… (éléments : %d)", static_cast<int>(ids.size())), tr("Dans un dossier « Captures PS5 ». La galerie de la console n'est pas modifiée."), std::move(ch));
        };
    });
}


void Ui::input_hub(std::uint32_t k) {
    if (k & key::circle) {
        if (help_essais_) { help_essais_ = false; hub_sel_ = static_cast<int>(hub_json_["checks"].size()); return; }  // 29/11 : retour à Dépannage
        if (gal_crop_) { gal_crop_ = false; return; }  // 30/11 : ○ annule le recadrage (retour à l'image)
        if (gal_trim_) { gal_trim_ = false; return; }  // 3.2.65 : ○ annule la coupe
        if (gal_view_) { gal_view_ = false; return; }
        if (ply_) { ply_ = false; return; }
        if (!trp_set_.empty()) { trp_set_.clear(); hub_sel_ = 0; return; }
        if (hub_ == Hub::night && !night_tid_.empty() && !hub_json_["active"].is_object()) { night_tid_.clear(); night_prep_ = pbc::Json(); hub_sel_ = 0; return; }  // C18 : retour au choix du jeu
        if (hub_ == Hub::onion && onion_from_health_) { onion_from_health_ = false; hub_open(Hub::health); return; }  // 30/11 : retour à Santé
        if (hub_ == Hub::onion && onion_from_ingame_) { onion_from_ingame_ = false; hub_open(Hub::ingame); return; }  // 1/12 : retour à « En jeu »
        if (from_settings_) { hub_close(); from_settings_ = false; settings_ = true; return; }
        const Tab t = bar_tab();
        if (hub_ == Hub::search || view_index() < 0) { hub_close(); return; }  // ⌕, ou un écran ouvert d'ailleurs (Tout rechercher)
        if (view_index() > 0) go_view(t, 0, false);  // C26 : ○ remonte d'un niveau (la première vue de l'onglet), jamais « retour à Maison »
        return;
    }
    if ((k & key::square) && !gal_view_) { view_next(); return; }
    // 1/12 : Santé, le menu ≡ et la période (R2) répondent même pendant une lecture (jamais bloqués derrière elle).
    if (hub_ == Hub::health && (k & key::r2)) { hist_range_ = (hist_range_ + 1) % 3; health_hist_load(); return; }  // C41 : 1 h, 24 h, 7 jours
    if (hub_ == Hub::health && (k & key::options)) {  // 29/11 : les fonctions en essai de Santé, réglées ici
        auto fan = [this] { fan_menu(nullptr); };  // C41 : le seuil des ventilateurs de cette PS5, sur place (le même choix que « En jeu »)
        open_dialog(tr("Santé"), tr("Fonctions en essai de cette PS5."), {{tr("Seuil des ventilateurs…"), fan}, {tr("Ventilateurs et réglages d'onionHEN…"), [this] { onion_from_health_ = true; hub_open(Hub::onion); }}, essai_choice(essai_index("sensors")), essai_choice(essai_index("body")), {tr("Fermer"), nullptr}}, true);
        return;
    }
    if (hub_loading_) return;
    if ((k & key::triangle) && !gal_view_) { hub_open(hub_); return; }
    if (hub_ == Hub::onion) { input_onion(k); return; }  // 30/11
    if (hub_ == Hub::ingame && (k & key::options)) {  // C30 B0 : nos images/s (essai), réglées ici
        open_dialog(tr("En jeu"), tr("Fonctions en essai de cette PS5."), {essai_choice(essai_index("fps_native")), essai_choice(essai_index("overlay_toggle")), {tr("Fermer"), nullptr}}, true);
        return;
    }
    if (hub_ == Hub::ingame) { input_ingame(k); return; }  // C39b
    if (hub_ == Hub::players && ply_) { input_player(k); return; }
    if (hub_ == Hub::night) { input_night(k); return; }
    int n = 0;
    if (hub_ == Hub::search) {
        const auto found = hub_found();
        n = static_cast<int>(found.size());
        if (k & key::down) hub_sel_ = std::min(std::max(0, n - 1), hub_sel_ + 1);
        if (k & key::up) hub_sel_ = std::max(0, hub_sel_ - 1);
        if ((k & key::cross) && hub_sel_ < n) found[static_cast<std::size_t>(hub_sel_)].fn();
        else if (k & key::cross) hub_open(Hub::search);  // rien à ouvrir : écrire
        return;
    }
    if (hub_ == Hub::switches) {
        const int n = static_cast<int>(sw_["switches"].size());
        if (k & key::down) hub_sel_ = std::min(std::max(0, n - 1), hub_sel_ + 1);
        if (k & key::up) hub_sel_ = std::max(0, hub_sel_ - 1);
        if ((k & key::cross) && hub_sel_ < n) switch_actions();
        return;
    }
    if (hub_ == Hub::moments) {
        const int n = static_cast<int>(mom_.size());
        if (k & key::down) hub_sel_ = std::min(std::max(0, n - 1), hub_sel_ + 1);
        if (k & key::up) hub_sel_ = std::max(0, hub_sel_ - 1);
        return;
    }
    if (hub_ == Hub::recap) {  // ←→ : période précédente ou suivante (jamais après aujourd'hui) ; L2 : mois ou année
        if (k & key::left) { --rcp_offset_; recap_load(); }
        if ((k & key::right) && rcp_offset_ < 0) { ++rcp_offset_; recap_load(); }
        if (k & key::l2) { rcp_year_ = !rcp_year_; rcp_offset_ = 0; recap_load(); }
        if ((k & key::cross) && rcp_["shots"].size()) hub_open(Hub::gallery);
        return;
    }
    if (hub_ == Hub::organize) { if (k & key::right) hub_sel_ = std::min(4, hub_sel_ + 1); if (k & key::left) hub_sel_ = std::max(0, hub_sel_ - 1); return; }
    if (hub_ == Hub::notices) {
        if (k & key::l2) { ntc_grave_ = !ntc_grave_; hub_sel_ = 0; return; }  // L2 : graves seulement, ou toutes
        n = static_cast<int>(notice_rows().size());
        if (k & key::down) hub_sel_ = std::min(std::max(0, n - 1), hub_sel_ + 1);
        if (k & key::up) hub_sel_ = std::max(0, hub_sel_ - 1);
        const pbc::Json ru = hub_json_["rules"];
        auto flip = [ru](const char* key) { pbc::Json b = pbc::Json::object(); b.set(key, !ru[key].as_bool()); return b.dump(); };
        auto rules = [this, ru, flip] {
            std::vector<Choice> ch;
            auto add = [&](const char* label, const std::string& body) { ch.push_back({label, [this, body] { hub_post("/api/v2/notices/rules", body); }}); };
            add(ru["silent"].as_bool() ? tr("Silencieux : couper") : tr("Silencieux : activer"), flip("silent"));
            add(ru["quiet"].as_bool() ? tr("Heures calmes : couper") : tr("Heures calmes : activer"), flip("quiet"));
            add(ru["in_game"].as_bool(true) ? tr("Pendant une partie : ne plus montrer") : tr("Pendant une partie : montrer"), flip("in_game"));
            for (const auto& [from, to] : {std::pair<int, int>{21, 7}, {22, 8}, {23, 9}}) { pbc::Json b = pbc::Json::object(); b.set("from", static_cast<std::int64_t>(from)); b.set("to", static_cast<std::int64_t>(to)); b.set("quiet", true); add(trf("Heures calmes : de %d h à %d h", from, to).c_str(), b.dump()); }
            ch.push_back({tr("Annuler"), nullptr});
            open_dialog(tr("Règles des notifications"), tr("Ce qui est tu reste dans la liste."), std::move(ch), true);
        };
        // 1/12 (propriétaire) : chaque notification se marque comme vue, ou s'efface, seule.
        auto act = [this](const char* what, std::int64_t id, const char* done) {
            pbc::Json b = pbc::Json::object();
            b.set("id", id);
            auto step = pending_step_;
            auto mu = pending_mu_;
            model_.request("POST", std::string("/api/v2/notices/") + what, b.dump(), [this, step, mu, done, n = hub_serial_](const std::string& e, const pbc::Json& j) {
                std::lock_guard<std::mutex> l(*mu);
                *step = [this, e, j, n, done] { if (n != hub_serial_ || hub_ != Hub::notices) return; if (!e.empty()) { toast(e); return; } if (j.is_object()) hub_json_ = j; toast(tr(done)); };
            });
        };
        if ((k & key::cross) && n > 0) {
            const auto rows_now = notice_rows();
            const pbc::Json x = hub_json_["items"][static_cast<std::size_t>(rows_now[static_cast<std::size_t>(std::clamp(hub_sel_, 0, n - 1))])];
            const std::int64_t id = x["id"].as_int(-1);
            std::vector<Choice> ch;
            if (!x["read"].as_bool()) ch.push_back({tr("Marquer comme vue"), [act, id] { act("ack", id, N_("Marquée comme vue")); }});
            ch.push_back({tr("Effacer cette notification"), [act, id] { act("dismiss", id, N_("Notification effacée")); }});
            ch.push_back({tr("Fermer"), nullptr});
            open_dialog(x["title"].as_string(), x["detail"].as_string(), std::move(ch), true);
            return;
        }
        if (k & key::options)
            open_dialog(tr("Notifications"), "",
                        {{tr("Règles…"), rules},
                         {tr("Tout marquer comme vu"), [this] {
                              auto step = pending_step_;
                              auto mu = pending_mu_;
                              model_.request("POST", "/api/v2/notices/read", "{}", [this, step, mu, n = hub_serial_](const std::string& e, const pbc::Json& j) {
                                  std::lock_guard<std::mutex> l(*mu);
                                  *step = [this, e, j, n] { if (n != hub_serial_ || hub_ != Hub::notices) return; if (!e.empty()) { toast(e); return; } if (j.is_object()) hub_json_ = j; toast(tr("Tout est marqué comme vu")); };
                              });
                          }},
                         {tr("Essayer"), [this] { hub_post("/api/v2/notices/test", "{}"); }},
                         {tr("Vider le journal…"), [this] { open_dialog(tr("Vider le journal des notifications ?"), "", {{tr("Annuler"), nullptr}, {tr("Vider"), [this] { hub_post("/api/v2/notices/clear", "{}"); hub_sel_ = 0; }, true}}); }, true},
                         {tr("Fermer"), nullptr}}, true);
        return;
    }
    if (hub_ == Hub::help) {
        // 29/11 : les vérifications, puis une ligne « Fonctions en essai » qui ouvre la liste des dix (lire et régler) ; ○ y revient.
        const int checks = static_cast<int>(hub_json_["checks"].size());
        if (help_essais_) {
            if (k & key::down) hub_sel_ = std::min(kEssaiCount - 1, hub_sel_ + 1);
            if (k & key::up) hub_sel_ = std::max(0, hub_sel_ - 1);
            if (k & key::cross) {
                const int i = std::clamp(hub_sel_, 0, kEssaiCount - 1);
                if (hub_features_[kEssais[i].key].as_bool()) essai_post(i, false, "", nullptr); else essai_ask(i, nullptr);
            }
            return;
        }
        n = checks + 1;
        if (k & key::down) hub_sel_ = std::min(n - 1, hub_sel_ + 1);
        if (k & key::up) hub_sel_ = std::max(0, hub_sel_ - 1);
        if ((k & key::cross) && hub_sel_ == checks) { help_essais_ = true; hub_sel_ = 0; essais_load(); }
        return;
    }
    if (hub_ == Hub::gallery) {
        if (gal_share_.is_object()) {  // 29/11 : le lien de partage affiché : ○ referme, ≡ arrête le lien
            if (k & key::circle) gal_share_ = pbc::Json();
            else if (k & key::options) {
                pbc::Json b = pbc::Json::object();
                b.set("token", gal_share_["token"]);
                gal_share_ = pbc::Json();
                run("POST", "/api/v2/shares/out/stop", b.dump(), tr("Lien arrêté"));
            }
            return;
        }
        if (gal_crop_) { input_gal_crop(k); return; }  // 30/11
        if (gal_trim_) { input_gal_trim(k); return; }  // 3.2.65
        n = static_cast<int>(gal_items_.size());
        if ((k & key::r2) && !gal_view_) { gal_kind_ = (gal_kind_ + 1) % 3; hub_sel_ = 0; gal_view_ = false; gallery_load(false); return; }
        if (!n && (k & key::cross) && gal_info_["off"].as_bool()) { essai_ask(essai_index("gallery"), [this] { gallery_load(false); }); return; }  // 29/11
        if (!n) return;
        if (gal_view_) {
            const auto photo = [this](int i) { return gal_items_[static_cast<std::size_t>(i)]["kind"].as_string() != "video"; };  // 29/11 : les clips sont sautés
            if (k & key::right) { int j = hub_sel_ + 1; while (j < n && !photo(j)) ++j; if (j < n) hub_sel_ = j; return; }
            if (k & key::left) { int j = hub_sel_ - 1; while (j >= 0 && !photo(j)) --j; if (j >= 0) hub_sel_ = j; return; }
            if (k & key::right) hub_sel_ = std::min(n - 1, hub_sel_ + 1);
            if (k & key::left) hub_sel_ = std::max(0, hub_sel_ - 1);
        } else {
            if (k & key::right) hub_sel_ = std::min(n - 1, hub_sel_ + 1);
            if (k & key::left) hub_sel_ = std::max(0, hub_sel_ - 1);
            if ((k & key::down) && hub_sel_ / grid_cols < (n - 1) / grid_cols) hub_sel_ = std::min(n - 1, hub_sel_ + grid_cols);
            if ((k & key::up) && hub_sel_ >= grid_cols) hub_sel_ -= grid_cols;
            const std::string id = gal_items_[static_cast<std::size_t>(hub_sel_)]["id"].as_string();
            if (k & key::l2) { const auto at = std::find(gal_marked_.begin(), gal_marked_.end(), id); if (at == gal_marked_.end()) gal_marked_.push_back(id); else gal_marked_.erase(at); }
            if ((k & key::cross) && gal_items_[static_cast<std::size_t>(std::clamp(hub_sel_, 0, n - 1))]["kind"].as_string() == "video")
                toast(tr("Un clip se regarde sur le web : la lecture à la télé n'existe pas encore."));  // 29/11 : jamais ouvert en grand
            else if (k & key::cross) gal_view_ = true;  // C28 : une capture en grand
        }
        if (k & key::options) gallery_menu();
        if (gal_more_ && hub_sel_ >= n - grid_cols) gallery_load(true);  // la suite, en approchant de la fin
        return;
    }
    if (hub_ == Hub::tasks) {
        if (k & key::l2) { tsk_ps5_ = tsk_ps5_ + 1 >= static_cast<int>(hub_data_.size()) ? -1 : tsk_ps5_ + 1; hub_sel_ = 0; tasks_filter(); return; }
        if (k & key::r2) { tsk_state_ = (tsk_state_ + 1) % 4; hub_sel_ = 0; tasks_filter(); return; }
        n = static_cast<int>(tsk_rows_.size());
        if (k & key::down) hub_sel_ = std::min(std::max(0, n - 1), hub_sel_ + 1);
        if (k & key::up) hub_sel_ = std::max(0, hub_sel_ - 1);
        if (!(k & key::cross) || hub_sel_ >= n) return;
        const TaskRow& r = tsk_rows_[static_cast<std::size_t>(hub_sel_)];
        const std::string st = r.t["state"].as_string(), id = r.t["id"].as_string();
        if (st != "running" && st != "queued" && st != "paused") return;
        if (!hub_peers_[r.c].empty()) { toast(tr("Elle s'arrête sur la PS5 qui la fait.")); return; }
        if (id.rfind("send-", 0) == 0 || id.rfind("uninstall-", 0) == 0) { toast(tr("Elle s'arrête depuis son propre écran.")); return; }
        open_dialog(trf("Arrêter « %s » ?", r.t["title"].as_string().c_str()), tr("Ce qui est déjà copié peut rester à moitié : la tâche le dit à la fin."),
                    {{tr("Arrêter"), [this, id] { run("POST", "/api/v2/tasks/" + id + "/cancel", "{}", tr("Arrêt demandé")); tsk_next_ = now_ + 1500; }, true}, {tr("Annuler"), nullptr}});
        return;
    }
    if (hub_ == Hub::trophies && (k & key::cross) && !hub_data_.empty() && hub_data_[0].second["off"].as_bool()) {  // 29/11 : la question sur place
        essai_ask(essai_index("trophies"), [this] { hub_due_ = now_; });
        return;
    }
    if (hub_ == Hub::trophies) {
        const bool list = !trp_set_.empty();
        if (k & key::r2) { if (list) { trp_filter_ = (trp_filter_ + 1) % 3; trophy_show(); } else { trp_sort_ = (trp_sort_ + 1) % 4; trophy_rows(); } hub_sel_ = 0; return; }
        if ((k & key::options) && !list) {  // chercher un jeu par son nom
            open_keyboard(tr("Rechercher un jeu"), trp_query_, [this](const std::string& x) { trp_query_ = x; hub_sel_ = 0; trophy_rows(); });
            return;
        }
        if ((k & key::l2) && !list) {
            const std::vector<std::string> all = trophy_players();
            const auto at = std::find(all.begin(), all.end(), trp_player_);
            trp_player_ = at == all.end() ? (all.empty() ? std::string() : all.front()) : at + 1 == all.end() ? std::string() : *(at + 1);
            hub_sel_ = 0; trophy_rows();
            return;
        }
        n = static_cast<int>(list ? trp_show_.size() : trp_rows_.size());
    } else if (hub_ == Hub::players) n = static_cast<int>(player_groups().size());  // 0.6.18 : une carte par joueur
    else n += static_cast<int>(hub_data_.size());
    if (k & key::down) hub_sel_ = std::min(std::max(0, n - 1), hub_sel_ + 1);
    if (k & key::up) hub_sel_ = std::max(0, hub_sel_ - 1);
    if (hub_ == Hub::players && (k & (key::cross | key::options))) {
        const auto groups = player_groups();  // 0.6.18 : la carte choisie ; sa première PS5 (celle-ci d'abord)
        for (std::size_t gi = 0; gi < groups.size(); ++gi) {
                if (static_cast<int>(gi) != hub_sel_) continue;
                const std::size_t c = groups[gi][0].first, i = groups[gi][0].second;
                ply_c_ = c; ply_i_ = i;
                if (k & key::options) { pin_for(hub_peers_[c], hub_data_[c].second["players"][i]["user"].as_string()); fam_peer_ = hub_peers_[c]; fam_who_ = hub_data_[c].first; player_menu(hub_data_[c].second["players"][i]); }  // 29/11 : depuis n'importe quelle PS5
                else player_open();
                return;
            }
        return;
    }
    if (hub_ != Hub::trophies || !(k & key::cross) || !trp_set_.empty() || hub_sel_ >= n) return;
    const auto [c, i] = trp_rows_[static_cast<std::size_t>(hub_sel_)];
    const pbc::Json& x = hub_data_[c].second["sets"][i];
    if (!x["readable"].as_bool() || !x["players"].size()) { toast(tr("Rien à lire pour ce jeu.")); return; }
    const std::string set = x["id"].as_string(), title = x["title"].as_string(), peer = hub_peers_[c];
    std::vector<Choice> ch;
    std::string only;
    for (const auto& p : x["players"].items()) {
        const std::string user = p["user"].as_string();
        if (p["name"].as_string() == trp_player_) only = user;
        ch.push_back({p["name"].as_string(), [this, peer, set, title, user] { trophy_read(peer, set, title, user); }});
    }
    if (ch.size() == 1) only = x["players"][std::size_t{0}]["user"].as_string();
    if (!only.empty()) { trophy_read(peer, set, title, only); return; }
    ch.push_back({tr("Annuler"), nullptr});
    open_dialog(title, tr("Les trophées de quel joueur ?"), std::move(ch), true);
}

void Ui::trophy_read(const std::string& peer, const std::string& set, const std::string& title, const std::string& user) {
    hub_loading_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", peer.empty() ? "/api/v2/trophies/list?set=" + set + "&user=" + user : "/api/v2/link/peer?instance=" + peer + "&what=trophy-list&set=" + set + "&user=" + user, "", [this, step, mu, peer, set, title, n = hub_serial_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, peer, set, title, n] { if (hub_ == Hub::none || n != hub_serial_) return; hub_loading_ = false; if (!e.empty()) { toast(e); return; } trp_list_ = j; trp_set_ = set; trp_peer_ = peer; trp_title_ = title; trp_filter_ = 0; hub_sel_ = 0; trophy_show(); };
    });
}

// Les noms de joueurs qui ont des trophées, toutes PS5 réunies.
std::vector<std::string> Ui::trophy_players() const {
    std::vector<std::string> out;
    for (const auto& [who, d] : hub_data_) for (const auto& p : d["players"].items()) { const std::string n = p["name"].as_string(); if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n); }
    return out;
}

void Ui::trophy_rows() {
    trp_rows_.clear();
    if (hub_ != Hub::trophies) return;
    struct Row { std::size_t c, i; std::int64_t last; double done; std::string title; };
    std::vector<Row> rows;
    for (std::size_t c = 0; c < hub_data_.size(); ++c) {
        const pbc::Json& sets = hub_data_[c].second["sets"];
        for (std::size_t i = 0; i < sets.size(); ++i) {
            const pbc::Json& x = sets[i];
            Row r{c, i, 0, 0, folded(x["title"].as_string().empty() ? x["id"].as_string() : x["title"].as_string())};
            if (!trp_query_.empty() && r.title.find(folded(trp_query_)) == std::string::npos) continue;
            bool has = trp_player_.empty();
            for (const auto& p : x["players"].items()) {
                if (!trp_player_.empty() && p["name"].as_string() != trp_player_) continue;
                has = true;
                r.last = std::max(r.last, p["last"].as_int(0));
                r.done = std::max(r.done, p["earned"].as_number() / std::max<double>(1, x["total"].as_number()));
            }
            if (trp_sort_ == 3 && !(r.done >= 0.75 && r.done < 1)) continue;  // presque finis : de 75 % à 99 %
            if (has) rows.push_back(r);
        }
    }
    std::stable_sort(rows.begin(), rows.end(), [this](const Row& a, const Row& b) { return trp_sort_ == 0 ? a.last > b.last : trp_sort_ == 1 || trp_sort_ == 3 ? a.done > b.done : a.title < b.title; });
    for (const Row& r : rows) trp_rows_.emplace_back(r.c, r.i);
}

void Ui::trophy_show() {
    trp_show_.clear();
    const pbc::Json& list = trp_list_["trophies"];
    for (std::size_t i = 0; i < list.size(); ++i) if (trp_filter_ == 0 || list[i]["earned"].as_bool() == (trp_filter_ == 1)) trp_show_.push_back(static_cast<int>(i));
}

// C21 P1 : une fonction de Dépannage ne change qu'avec le code parent, s'il y en a un : le moteur le dit, la télé le demande
// une fois puis le garde (2 min sans touche au plus).
void Ui::features_post(pbc::Json b, const std::string& pin) {
    const std::string use = pin.empty() ? parental_pin_ : pin;
    if (!use.empty()) b.set("pin", use);
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/center/features", b.dump(), [this, step, mu, b, use, n = hub_serial_, typed = !pin.empty()](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, b, use, n, typed] {
            if (hub_ == Hub::none || n != hub_serial_) return;
            const bool need = e == "code parent demandé" || e == tr("code parent demandé") || e == "code parent faux" || e == tr("code parent faux");
            if (need) {
                if (!use.empty()) toast(e);
                open_entry(tr("Code parent"), "", [this, b](const std::string& p) { if (!p.empty()) features_post(b, p); });
                return;
            }
            if (!e.empty()) { toast(e); return; }
            if (!use.empty()) parental_pin_ = use;  // gardé seulement quand le moteur l'a accepté
            if (typed) pin_at_ = now_;       // 29/11 : tapé maintenant : 2 min au plus
            hub_features_ = j;
        };
    });
}

void Ui::essais_load() {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/center/features", "", [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] { if (e.empty() && j.is_object()) hub_features_ = j; };
    });
}

void Ui::essai_post(int i, bool on, const std::string& pin, std::function<void()> then) {
    if (i < 0 || i >= kEssaiCount) return;
    pbc::Json b = pbc::Json::object();
    b.set(kEssais[i].key, on);
    const std::string use = pin.empty() ? parental_pin_ : pin;
    if (!use.empty()) b.set("pin", use);
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/center/features", b.dump(), [this, step, mu, i, on, use, then, typed = !pin.empty()](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, i, on, use, then, typed] {
            const bool need = e == "code parent demandé" || e == tr("code parent demandé") || e == "code parent faux" || e == tr("code parent faux");
            if (need) {  // C21 P1 : le code parent protège ces réglages, ici comme dans Dépannage
                if (!use.empty()) toast(e);
                open_entry(tr("Code parent"), "", [this, i, on, then](const std::string& p) { if (!p.empty()) essai_post(i, on, p, then); });
                return;
            }
            if (!e.empty()) { toast(e); return; }
            if (!use.empty()) parental_pin_ = use;
            if (typed) pin_at_ = now_;  // 29/11 : tapé maintenant : 2 min au plus
            if (j.is_object()) hub_features_ = j;
            toast(on ? trf("%s : activé", tr(kEssais[i].name)) : trf("%s : désactivé", tr(kEssais[i].name)));
            if (on && then) then();
        };
    });
}

void Ui::essai_ask(int i, std::function<void()> then) {
    if (i < 0 || i >= kEssaiCount) return;
    open_dialog(trf("%s est en essai : l'activer ?", tr(kEssais[i].name)),
                std::string(tr(kEssais[i].use)) + " " + tr("Vous pourrez la désactiver ici, ou dans Dépannage › Fonctions en essai."),
                {{tr("Annuler"), nullptr}, {tr("Activer"), [this, i, then] { essai_post(i, true, "", then); }, true}});
}

bool Ui::essai_catch(const std::string& err, std::function<void()> retry) {
    if (err.empty()) return false;
    for (int i = 0; i < kEssaiCount; ++i)
        if (kEssais[i].refused && (err == kEssais[i].refused || err == tr(kEssais[i].refused))) { essai_ask(i, std::move(retry)); return true; }
    return false;
}

Ui::Choice Ui::essai_choice(int i) {
    const bool on = hub_features_[kEssais[i].key].as_bool();
    return {on ? trf("%s (essai) : désactiver", tr(kEssais[i].name)) : trf("%s (essai) : activer", tr(kEssais[i].name)), [this, i, on] {
                if (on) essai_post(i, false, "", nullptr);
                else essai_ask(i, nullptr);
            }};
}

void Ui::parental_forgot() {
    open_dialog(tr("Code oublié ?"), tr("Le code parent sera effacé dans 24 heures, et une notification le dit tout de suite. Taper le bon code d'ici là annule la remise à zéro."),
                {{tr("Annuler"), nullptr},
                 {tr("Demander la remise à zéro"), [this] {
                     pbc::Json b = pbc::Json::object();
                     b.set("action", "reset"); b.set("confirm", "OUBLIE");
                     run("POST", "/api/v2/family/pin", b.dump(), tr("Remise à zéro demandée : le code sera effacé dans 24 heures"));
                 }}});
}

// ---- La page d'un joueur ----
// C21 : OPTIONS sur un joueur. Un code parent réglé est demandé une fois (vérifié par le moteur), puis gardé en mémoire tant
// qu'on reste dans Joueurs ; jamais écrit nulle part ici.
// OPTIONS sur un joueur : ses réglages. C29g « Sauvegarder avant de jouer » (sans code parent : une copie ne retire rien),
// puis le contrôle parental (avec le code parent, s'il y en a un).
int Ui::fam_index() const {
    for (std::size_t i = 0; i < hub_data_.size() && i < hub_peers_.size(); ++i) if (hub_peers_[i] == fam_peer_) return static_cast<int>(i);
    return -1;
}

void Ui::family_post(const std::string& op, pbc::Json body, const std::string& done) {
    if (fam_peer_.empty()) { run("POST", "/api/v2/family/" + op, body.dump(), done); return; }
    pbc::Json b = pbc::Json::object();
    b.set("instance", fam_peer_); b.set("op", op); b.set("body", body);
    toast(trf("Envoi vers %s…", fam_who_.c_str()));  // l'autre PS5 peut être lente : on le dit tout de suite
    run("POST", "/api/v2/link/family", b.dump(), done);
}

void Ui::family_request(const std::string& op, pbc::Json body, std::function<void(const std::string&)> then) {
    std::string path = "/api/v2/family/" + op;
    if (!fam_peer_.empty()) {
        pbc::Json b = pbc::Json::object();
        b.set("instance", fam_peer_); b.set("op", op); b.set("body", body);
        body = b;
        path = "/api/v2/link/family";
        toast(trf("Envoi vers %s…", fam_who_.c_str()));
    }
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", path, body.dump(), [step, mu, then](const std::string& e, const pbc::Json&) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [e, then] { then(e); };
    });
}

void Ui::player_menu(const pbc::Json& x) {
    const pbc::Json p = x;
    const bool on = p["save_before"].as_bool();
    const std::string name = p["name"].as_string();
    open_dialog(trf("Réglages de %s", name.c_str()), fam_peer_.empty() ? std::string() : trf("Sur %s, par la liaison : c'est elle qui applique et vérifie le code parent.", fam_who_.c_str()),
                {{on ? std::string(tr("Sauvegarder avant de jouer : oui")) : std::string(tr("Sauvegarder avant de jouer : non")), [this, p, on] {
                      pbc::Json b = pbc::Json::object();
                      b.set("user", p["user"]); b.set("on", !on);
                      const std::string body = b.dump();
                      open_dialog(tr("Sauvegarder avant de jouer"),
                                  std::string(tr("Quand ce joueur lance un jeu depuis PS5 Center, sa partie de ce jeu est d'abord copiée à l'endroit choisi dans Backup Center (Où ranger), puis le jeu se lance. Une notification dit quand c'est fait. Copie impossible : le jeu se lance quand même.")) + " " + tr("Pas de nouvelle copie si la dernière a moins de 30 minutes, et 5 au plus par jeu : faites de la place dans Backup Center."),  // G6
                                  {{tr("Annuler"), nullptr},
                                   {on ? std::string(tr("Ne plus sauvegarder avant")) : std::string(tr("Sauvegarder avant de jouer")), [this, body, on] {
                                        pbc::Json b;
                                        if (!pbc::Json::parse(body, b)) b = pbc::Json::object();
                                        family_post("save-before", b, on ? tr("Plus de copie avant de jouer") : tr("Sa partie sera copiée avant chaque lancement"));
                                        hub_due_ = now_ + 800;  // relu après l'écriture
                                    }}});
                  }},
                 {tr("Contrôle parental…"), [this, p] { player_rule(p); }},
                 {tr("Fermer"), nullptr}},
                true);  // un menu : le curseur sur le premier choix
}

void Ui::player_rule(const pbc::Json& x) {
    const int fi = fam_index();  // 29/11 : le code parent de la PS5 du joueur (la sienne ou une autre)
    const bool locked = fi >= 0 && hub_data_[static_cast<std::size_t>(fi)].second["pin"].as_bool();
    if (!locked || !fam_pin().empty()) { parental_menu(x, locked); return; }
    const pbc::Json p = x;
    open_entry(fam_peer_.empty() ? std::string(tr("Code parent")) : trf("Code parent de %s", fam_who_.c_str()), "", [this, p](const std::string& pin) {
        pbc::Json b = pbc::Json::object();
        b.set("action", "check"); b.set("pin", pin);
        family_request("pin", b, [this, p, pin](const std::string& e) {  // vérifié par la PS5 du joueur, jamais ici
            if (e == "code parent faux" || e == tr("code parent faux")) {  // C21 P4 : « Code oublié » ne se demande qu'à la télé de SA PS5
                if (fam_peer_.empty()) open_dialog(tr("Code parent faux"), "", {{tr("Annuler"), nullptr}, {tr("Réessayer"), [this, p] { player_rule(p); }}, {tr("Code oublié…"), [this] { parental_forgot(); }}});
                else open_dialog(tr("Code parent faux"), trf("Code oublié : à la télé de %s.", fam_who_.c_str()), {{tr("Annuler"), nullptr}, {tr("Réessayer"), [this, p] { player_rule(p); }}});
                return;
            }
            if (!e.empty()) { toast(e); return; }
            fam_pin() = pin; pin_at_ = now_; parental_menu(p, true);  // 29/11 : 2 min au plus
        });
    });
}

void Ui::parental_set(const pbc::Json& p, pbc::Json fields, const std::string& done) {
    fields.set("user", p["user"]);
    if (!fam_pin().empty()) fields.set("pin", fam_pin());
    family_post("rule", fields, done);  // 29/11 : sa PS5, ou une autre par la liaison
    hub_due_ = now_ + 800;  // relu après l'écriture (pas en même temps)
}

void Ui::parental_menu(const pbc::Json& x, bool locked) {
    const std::string name = x["name"].as_string();
    const std::int64_t daily = x["daily_minutes"].as_int(0);
    const bool close = x["mode"].as_string() == "close";
    const int nblocked = static_cast<int>(x["blocked"].size()), nslots = static_cast<int>(x["slots"].members().size());
    std::vector<Choice> ch;
    ch.push_back({daily ? trf("Temps par jour : %s", minutes_text(daily).c_str()) : std::string(tr("Temps par jour : pas de limite")), [this, x] {
        std::vector<Choice> d;
        for (const int m : {0, 60, 90, 120, 180, 240}) {
            pbc::Json f = pbc::Json::object();
            f.set("daily_minutes", static_cast<std::int64_t>(m));
            d.push_back({m ? trf("%s par jour", minutes_text(m).c_str()) : std::string(tr("Pas de limite")), [this, x, f] { parental_set(x, f, tr("Contrôle parental enregistré")); }});
        }
        d.push_back({tr("Annuler"), nullptr});
        open_dialog(tr("Temps par jour"), "", std::move(d), true);
    }});
    const int fi = fam_index();  // la fonction « fermeture douce » de la PS5 du joueur
    const bool close_on = fi >= 0 && hub_data_[static_cast<std::size_t>(fi)].second["close_on"].as_bool();
    ch.push_back({close ? std::string(tr("Mode : fermeture douce")) : std::string(tr("Mode : rappel seul")), [this, x, close_on] {
        if (!close_on && fam_peer_.empty()) { essai_ask(essai_index("parental_close"), [this] { hub_due_ = now_; }); return; }  // 29/11 : la question sur place
        if (!close_on) { toast(trf("La fermeture douce est en essai, désactivée sur %s : activez-la à sa télé.", fam_who_.c_str())); return; }
        pbc::Json r = pbc::Json::object(), c = pbc::Json::object();
        r.set("mode", "remind"); c.set("mode", "close");
        open_dialog(tr("À la fin du temps"), tr("Fermeture douce : un message 5 minutes avant, puis « pensez à sauvegarder », puis le jeu se ferme une minute après. Jamais pendant une copie ni une installation. Une partie non sauvegardée est perdue."),
                    {{tr("Annuler"), nullptr},
                     {tr("Rappel seul (rien n'est coupé)"), [this, x, r] { parental_set(x, r, tr("Contrôle parental enregistré")); }},
                     {tr("Fermeture douce"), [this, x, c] { parental_set(x, c, tr("Contrôle parental enregistré")); }, true}});
    }});
    ch.push_back({nslots ? trf("Plages horaires : %d jours réglés", nslots) : std::string(tr("Plages horaires : aucune")), [this, x] {
        auto all = [](int from, int to) { pbc::Json s = pbc::Json::object(); for (int d = 0; d < 7; ++d) { pbc::Json day = pbc::Json::array(), r = pbc::Json::array(); r.push(static_cast<std::int64_t>(from)); r.push(static_cast<std::int64_t>(to)); day.push(r); s.set(std::to_string(d), day); } return s; };
        pbc::Json school = all(9 * 60, 21 * 60);  // semaine 17 h – 20 h, week-end 9 h – 21 h
        for (int d = 1; d <= 5; ++d) { pbc::Json day = pbc::Json::array(), r = pbc::Json::array(); r.push(static_cast<std::int64_t>(17 * 60)); r.push(static_cast<std::int64_t>(20 * 60)); day.push(r); school.set(std::to_string(d), day); }
        const std::pair<const char*, pbc::Json> presets[] = {{N_("Aucune plage"), pbc::Json::object()}, {N_("8 h – 20 h tous les jours"), all(8 * 60, 20 * 60)}, {N_("10 h – 21 h tous les jours"), all(10 * 60, 21 * 60)}, {N_("Semaine 17 h – 20 h, week-end 9 h – 21 h"), school}};
        std::vector<Choice> d;
        for (const auto& [label, s] : presets) { pbc::Json f = pbc::Json::object(); f.set("slots", s); d.push_back({tr(label), [this, x, f] { parental_set(x, f, tr("Contrôle parental enregistré")); }}); }
        d.push_back({tr("Annuler"), nullptr});
        open_dialog(tr("Plages horaires"), tr("Hors plage : en rappel seul, un message ; en fermeture douce, le jeu se ferme. Le détail jour par jour se règle sur le web."), std::move(d), true);
    }});
    ch.push_back({trf("Jeux bloqués · %d", nblocked), [this, x, close_on] {
        std::vector<Choice> d;
        for (const auto& g : x["recent"].items()) {
            const std::string tid = g["title_id"].as_string(), gname = g["name"].as_string();
            bool is = false;
            for (const auto& b : x["blocked"].items()) is = is || b.as_string() == tid;
            pbc::Json list = pbc::Json::array();
            for (const auto& b : x["blocked"].items()) if (b.as_string() != tid) list.push(b);
            if (!is) list.push(tid);
            pbc::Json f = pbc::Json::object();
            f.set("blocked", list);
            d.push_back({is ? trf("Débloquer %s", gname.c_str()) : trf("Bloquer %s", gname.c_str()), [this, x, f, is, close_on] {
                parental_set(x, f, tr("Contrôle parental enregistré"));
                // 29/11 : un jeu bloqué se ferme quel que soit le chemin, par la fermeture douce : coupée, la question sur place
                if (!is && !close_on && fam_peer_.empty()) essai_ask(essai_index("parental_close"), [this] { hub_due_ = now_; });
            }});
        }
        if (d.empty()) { toast(tr("Aucun jeu relevé pour ce joueur ces 30 derniers jours.")); return; }
        d.push_back({tr("Fermer"), nullptr});
        open_dialog(tr("Jeux bloqués"), tr("Un jeu bloqué lancé : un message, puis (en fermeture douce) il se ferme une minute après."), std::move(d), true);
    }});
    ch.push_back({locked ? std::string(tr("Code parent : changer ou retirer…")) : std::string(tr("Code parent : en régler un…")), [this, locked] {
        auto set_new = [this] {
            open_entry(tr("Nouveau code parent (4 à 8 chiffres)"), "", [this](const std::string& pin) {
                pbc::Json b = pbc::Json::object();
                b.set("action", "set"); b.set("pin", pin); b.set("old", fam_pin());
                family_request("pin", b, [this, pin](const std::string& e) {  // sa PS5, ou une autre par la liaison
                    if (!e.empty()) { toast(e); return; }
                    fam_pin() = pin; pin_at_ = now_;  // gardé seulement quand le moteur l'a accepté ; 2 min au plus
                    toast(tr("Code parent enregistré"));
                    if (hub_ == Hub::players) hub_open(Hub::players);
                });
            });
        };
        if (!locked) { set_new(); return; }
        open_dialog(tr("Code parent"), tr("Il protège ces réglages et Dépannage, à la télé et sur le web. Code oublié : à la télé, après un code faux ; il est effacé 24 heures plus tard."),
                    {{tr("Annuler"), nullptr}, {tr("Changer le code"), set_new},
                     {tr("Retirer le code"), [this] { pbc::Json b = pbc::Json::object(); b.set("action", "clear"); b.set("pin", fam_pin()); family_post("pin", b, tr("Code parent retiré")); fam_pin().clear(); hub_due_ = now_ + 800; }, true}});
    }});
    ch.push_back({tr("Fermer"), nullptr});
    open_dialog(fam_peer_.empty() ? trf("Contrôle parental : %s", name.c_str()) : trf("Contrôle parental : %s · %s", name.c_str(), fam_who_.c_str()), tr("Les règles suivent le joueur sur vos PS5. Rien n'est changé dans les réglages de Sony."), std::move(ch), true);  // un menu : le curseur sur le premier choix
}

std::vector<std::vector<std::pair<std::size_t, std::size_t>>> Ui::player_groups() const {
    std::vector<std::vector<std::pair<std::size_t, std::size_t>>> out;
    std::map<std::string, std::size_t> at;
    for (std::size_t c = 0; c < hub_data_.size(); ++c)
        for (std::size_t i = 0; i < hub_data_[c].second["players"].size(); ++i) {
            const std::string name = hub_data_[c].second["players"][i]["name"].as_string();
            const auto it = name.empty() ? at.end() : at.find(name);
            if (it == at.end()) { if (!name.empty()) at[name] = out.size(); out.push_back({{c, i}}); }
            else out[it->second].push_back({c, i});
        }
    return out;
}

void Ui::players_merge() {
    ply_merged_.clear();
    if (hub_ != Hub::players) return;
    for (const auto& [who, d] : hub_data_)
        for (const auto& p : d["players"].items()) {
            Merged& m = ply_merged_[p["name"].as_string()];
            ++m.consoles; m.today += p["today"].as_int(); m.week += p["week"].as_int(); m.month += p["month"].as_int();
        }
    for (auto it = ply_merged_.begin(); it != ply_merged_.end();) it = it->second.consoles < 2 ? ply_merged_.erase(it) : std::next(it);  // une seule PS5 : rien à réunir
}

void Ui::player_open() {
    ply_ = true; ply_sel_ = 0; ply_trp_ready_ = false; ply_trp_ = pbc::Json();
    const std::string peer = hub_peers_[ply_c_], user = hub_data_[ply_c_].second["players"][ply_i_]["user"].as_string();
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", peer.empty() ? std::string("/api/v2/trophies") : "/api/v2/link/peer?instance=" + peer + "&what=trophies", "", [this, step, mu, user, n = hub_serial_](const std::string&, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, j, user, n] {
            if (hub_ != Hub::players || !ply_ || n != hub_serial_) return;
            ply_trp_ready_ = true;
            for (const auto& p : j["players"].items()) if (p["user"].as_string() == user) ply_trp_ = p;
        };
    });
}

void Ui::input_player(std::uint32_t k) {
    const pbc::Json& p = hub_data_[ply_c_].second["players"][ply_i_];
    const int n = static_cast<int>(std::min<std::size_t>(8, p["recent"].size()));
    if (k & key::right) ply_sel_ = std::min(std::max(0, n - 1), ply_sel_ + 1);
    if (k & key::left) ply_sel_ = std::max(0, ply_sel_ - 1);
    if (k & key::options) { pin_for(hub_peers_[ply_c_], p["user"].as_string()); fam_peer_ = hub_peers_[ply_c_]; fam_who_ = hub_data_[ply_c_].first; player_menu(p); return; }  // 29/11 : depuis n'importe quelle PS5
    if (k & key::r2) { const std::string name = p["name"].as_string(); hub_open(Hub::trophies); trp_player_ = name; return; }
    if (k & key::l2) {  // 0.6 : demander du temps en plus ; un parent répond dans PS5 Center (page web), rien n'est accordé tout seul
        if (!hub_peers_[ply_c_].empty()) { toast(tr("Les demandes se font sur la PS5 du joueur.")); return; }
        if (p["daily_minutes"].as_int(0) <= 0) { toast(tr("Aucun rappel réglé pour ce joueur : rien à prolonger.")); return; }
        const std::string user = p["user"].as_string();
        std::vector<Choice> ch;
        for (const int m : {15, 30}) {
            pbc::Json b = pbc::Json::object();
            b.set("user", user); b.set("minutes", static_cast<std::int64_t>(m));
            const std::string body = b.dump();
            ch.push_back({trf("%d minutes de plus", m), [this, body] {
                auto step = pending_step_;
                auto mu = pending_mu_;
                model_.request("POST", "/api/v2/family/ask", body, [this, step, mu](const std::string& e, const pbc::Json&) {
                    std::lock_guard<std::mutex> l(*mu);
                    *step = [this, e] { toast(e.empty() ? std::string(tr("Demande envoyée : un parent répond dans PS5 Center (page web).")) : e); };
                });
            }});
        }
        ch.push_back({tr("Annuler"), nullptr});
        open_dialog(tr("Temps en plus…"), tr("La demande attend un parent ; rien n'est accordé tout seul."), std::move(ch), true);
        return;
    }
    if ((k & key::cross) && ply_sel_ < n) {
        const pbc::Json& g = p["recent"][static_cast<std::size_t>(ply_sel_)];
        const std::string title = g["name"].as_string(), tid = g["title_id"].as_string();
        auto see = [this, title] { hub_close(); tab_ = games; game_view_ = 0; game_console_.clear(); game_search_ = title; game_sel_ = 0; };
        if (!hub_peers_[ply_c_].empty() || tid.empty()) { see(); return; }  // une autre PS5 : seulement Voir dans Jeux
        open_dialog(title, "", {{tr("Reprendre (lancer sur cette PS5)"), [this, tid, title] { resume_game(tid, title); }}, {tr("Voir dans Jeux"), see}, {tr("Annuler"), nullptr}}, true);  // C17
    }
}

// La vue filtrée, refaite seulement quand les données ou un filtre changent.
void Ui::tasks_filter() {
    tsk_rows_.clear();
    for (const auto& r : tsk_all_) {
        const std::string st = r.t["state"].as_string();
        const bool live = st == "running" || st == "queued" || st == "paused";
        if (tsk_ps5_ >= 0 && static_cast<int>(r.c) != tsk_ps5_) continue;
        if ((tsk_state_ == 1 && !live) || (tsk_state_ == 2 && st != "failed") || (tsk_state_ == 3 && st != "done" && st != "cancelled")) continue;
        tsk_rows_.push_back(r);
    }
    hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, static_cast<int>(tsk_rows_.size()) - 1));
}

void Ui::tasks_load(bool silent) {
    if (!silent) hub_loading_ = true;
    std::vector<std::string> paths{"/api/v2/tasks/summary"}, who, ids{""};
    for (const auto& c : snap_->consoles) if (c.here) who.push_back(console_name(c));
    if (who.empty()) who.push_back(tr("cette PS5"));
    for (const auto& c : snap_->consoles) if (!c.here && c.online && c.paired) { paths.push_back("/api/v2/link/peer?instance=" + c.id + "&what=tasks-summary"); who.push_back(console_name(c)); ids.push_back(c.id); }
    hub_fetch_all(paths, [this, who, ids](const std::vector<pbc::Json>& got, bool) {  // 1/12 : toutes les PS5 en même temps, affichées au fil des réponses
        hub_loading_ = false;
        hub_waits_ = !got[0].is_object() && hub_error_ == tr("Mettez à jour Backup Center (moteur trop ancien)");
        hub_data_.clear(); hub_peers_.clear(); tsk_rows_.clear(); tsk_all_.clear();
        for (std::size_t i = 0; i < got.size(); ++i) if (got[i].is_object()) { hub_data_.push_back({who[i], got[i]}); hub_peers_.push_back(ids[i]); }  // une PS5 plus ancienne n'a pas cette liste
        std::vector<TaskRow> done;
        for (std::size_t c = 0; c < hub_data_.size(); ++c) {
            for (const auto& t : hub_data_[c].second["live"].items()) tsk_rows_.push_back({c, t});
            for (const auto& t : hub_data_[c].second["recent"].items()) done.push_back({c, t});
        }
        std::stable_sort(tsk_rows_.begin(), tsk_rows_.end(), [](const TaskRow& a, const TaskRow& b) { return (a.t["state"].as_string() == "running") > (b.t["state"].as_string() == "running"); });
        std::sort(done.begin(), done.end(), [](const TaskRow& a, const TaskRow& b) { return a.t["finished"].as_int() > b.t["finished"].as_int(); });
        const bool live = !tsk_rows_.empty();
        for (std::size_t i = 0; i < done.size() && i < 40; ++i) tsk_rows_.push_back(done[i]);
        tsk_all_ = tsk_rows_;
        if (tsk_ps5_ >= static_cast<int>(hub_data_.size())) tsk_ps5_ = -1;
        tasks_filter();
        tsk_next_ = live ? now_ + 5000 : 0;
    });
}

void Ui::draw_hub(Surface& s) {
    const char* const name = hub_ == Hub::switches ? N_("Switch") : hub_ == Hub::players ? N_("Joueurs") : hub_ == Hub::recap ? N_("Bilan de la maison") : hub_ == Hub::moments ? N_("Moments forts") : hub_ == Hub::gallery ? N_("Galerie") : hub_ == Hub::trophies ? N_("Trophées") : hub_ == Hub::health ? N_("Santé") : hub_ == Hub::ingame ? N_("En jeu") : hub_ == Hub::tasks ? N_("Tâches") : hub_ == Hub::notices ? N_("Notifications") : hub_ == Hub::help ? N_("Dépannage") : hub_ == Hub::organize ? N_("Organiser") : hub_ == Hub::night ? N_("Soirée jeu") : N_("Tout rechercher");
    if (hub_ == Hub::search) { draw_search(s); return; }
    if (hub_ == Hub::organize) { draw_organize(s); return; }
    if (hub_waits_ || (!hub_error_.empty() && hub_data_.empty() && gal_items_.empty() && !hub_json_.is_object() && !hub_loading_)) {
        draw_title(s, tr(name), "");
        para(s, margin, 260, hub_waits_ ? std::string(tr("Attend le moteur")) : hub_error_, app::body, hub_waits_ ? col::muted : col::warn, 1920 - margin * 2, 3);
        draw_footer(s, {{3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
        return;
    }
    if (hub_ == Hub::players && ply_) draw_player(s);
    else if (hub_ == Hub::players) draw_players(s);
    else if (hub_ == Hub::recap) draw_recap(s);
    else if (hub_ == Hub::moments) draw_moments(s);
    else if (hub_ == Hub::switches) draw_switch(s);
    else if (hub_ == Hub::gallery) { draw_gallery(s); if (gal_share_.is_object()) draw_gal_share(s); }
    else if (hub_ == Hub::trophies) draw_trophies(s);
    else if (hub_ == Hub::notices) draw_notices(s);
    else if (hub_ == Hub::help) draw_help(s);
    else if (hub_ == Hub::tasks) draw_tasks(s);
    else if (hub_ == Hub::night) draw_night(s);
    else if (hub_ == Hub::onion) draw_onion(s);  // 30/11
    else if (hub_ == Hub::ingame) draw_ingame(s);  // C39b
    else draw_health(s);
}

// ---- 0.6 « Souvenirs » : le bilan de la maison --------------------------------------------------------------------
namespace {
const char* const month_names[] = {N_("janvier"), N_("février"), N_("mars"), N_("avril"), N_("mai"), N_("juin"), N_("juillet"), N_("août"), N_("septembre"), N_("octobre"), N_("novembre"), N_("décembre")};

// Les bilans de chaque PS5 réunis en un : temps et parties additionnés, joueurs et jeux réunis (par nom, par jeu).
pbc::Json recap_merge(const std::vector<pbc::Json>& got) {
    std::int64_t minutes = 0, sessions = 0;
    std::map<std::string, std::int64_t> player_min, game_min, player_sessions;
    std::map<std::string, std::string> game_name;
    std::map<std::string, std::pair<std::string, std::int64_t>> player_top;
    pbc::Json record = pbc::Json::object(), plats = pbc::Json::array(), shots = pbc::Json::array();
    std::int64_t trophies = 0;
    bool complete = true;
    std::int64_t consoles = 0;
    for (std::size_t i = 0; i < got.size(); ++i) {
        const pbc::Json& r = got[i];
        if (!r.is_object()) continue;
        ++consoles;
        minutes += r["minutes"].as_int(0); sessions += r["sessions"].as_int(0);
        complete = complete && r["complete"].as_bool(true);
        for (const auto& p : r["players"].items()) {
            const std::string n = p["name"].as_string().empty() ? p["user"].as_string() : p["name"].as_string();
            player_min[n] += p["minutes"].as_int(0); player_sessions[n] += p["sessions"].as_int(0);
            const pbc::Json& t = p["top"];
            if (t.is_object() && t["minutes"].as_int(0) > player_top[n].second) player_top[n] = {t["name"].as_string().empty() ? trf("Jeu %s", t["title_id"].as_string().c_str()) : t["name"].as_string(), t["minutes"].as_int(0)};
        }
        for (const auto& g : r["games"].items()) {
            game_min[g["title_id"].as_string()] += g["minutes"].as_int(0);
            if (!g["name"].as_string().empty()) game_name[g["title_id"].as_string()] = g["name"].as_string();
        }
        if (r["record"]["minutes"].as_int(0) > record["minutes"].as_int(0)) record = r["record"];
        trophies += r["trophies"]["count"].as_int(0);
        for (const auto& x : r["trophies"]["platinum"].items()) plats.push(x);
        if (i == 0) shots = r["shots"];  // les captures de cette PS5 seulement
    }
    pbc::Json out = pbc::Json::object(), ps = pbc::Json::array(), gs = pbc::Json::array();
    std::vector<std::pair<std::string, std::int64_t>> pv(player_min.begin(), player_min.end()), gv(game_min.begin(), game_min.end());
    std::sort(pv.begin(), pv.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::sort(gv.begin(), gv.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    for (const auto& [n, m] : pv) { pbc::Json x = pbc::Json::object(); x.set("name", n); x.set("minutes", m); x.set("sessions", player_sessions[n]); x.set("top", player_top[n].first); ps.push(x); }
    for (std::size_t i = 0; i < gv.size() && i < 5; ++i) {
        pbc::Json x = pbc::Json::object();
        const auto nm = game_name.find(gv[i].first);
        x.set("name", nm != game_name.end() ? nm->second : trf("Jeu %s", gv[i].first.c_str()));
        x.set("minutes", gv[i].second);
        gs.push(x);
    }
    out.set("minutes", minutes); out.set("sessions", sessions); out.set("games_count", static_cast<std::int64_t>(game_min.size()));
    out.set("players", ps); out.set("games", gs); out.set("record", record); out.set("trophies", trophies); out.set("platinum", plats);
    out.set("shots", shots); out.set("complete", complete); out.set("consoles", consoles);
    return out;
}
}  // namespace

std::string Ui::rcp_at() const {
    const std::time_t now = std::time(nullptr);
    std::tm t{};
    ::localtime_r(&now, &t);
    int y = t.tm_year + 1900, m = t.tm_mon + 1;
    char b[16];
    if (rcp_year_) { std::snprintf(b, sizeof b, "%04d", y + rcp_offset_); return b; }
    int idx = y * 12 + (m - 1) + rcp_offset_;
    std::snprintf(b, sizeof b, "%04d-%02d", idx / 12, idx % 12 + 1);
    return b;
}

std::string Ui::rcp_label() const {
    const std::string at = rcp_at();
    if (rcp_year_) return at;
    return std::string(tr(month_names[std::clamp(std::atoi(at.substr(5).c_str()) - 1, 0, 11)])) + " " + at.substr(0, 4);
}

void Ui::recap_load() {
    hub_loading_ = true;
    if (rcp_offset_ == 0) {  // 0.6.12 : la dernière session finie ici, à côté (lecture seule, déjà en mémoire dans le moteur)
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("GET", "/api/v2/session/recap", "", [this, step, mu](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e, j] { last_sess_ = e.empty() ? j : pbc::Json(); };
        });
    }
    const std::string what = rcp_year_ ? "year" : "month";
    std::vector<std::string> paths{"/api/v2/recap?period=" + what + "&at=" + rcp_at()}, who{""};
    if (rcp_offset_ == 0)  // la période en cours : aussi mes autres PS5 allumées (jamais un ami), à l'ouverture seulement
        for (const auto& c : snap_->consoles) if (!c.here && c.online && c.paired) { paths.push_back("/api/v2/link/peer?instance=" + c.id + "&what=" + (rcp_year_ ? "recap-year" : "recap")); who.push_back(console_name(c)); }
    hub_fetch_all(paths, [this, who](const std::vector<pbc::Json>& got, bool all) {  // 1/12 : au fil des réponses
        hub_loading_ = false;
        rcp_ = recap_merge(got);
        rcp_absent_.clear();  // une PS5 qui n'a pas répondu : ses chiffres manquent, et on le dit (une fois toutes revenues)
        if (all) for (std::size_t i = 1; i < got.size() && i < who.size(); ++i) if (!got[i].is_object()) rcp_absent_ += (rcp_absent_.empty() ? "" : ", ") + who[i];
    });
}

void Ui::draw_recap(Surface& s) {
    const int w = 1920 - margin * 2;
    std::string sub = hub_loading_ ? std::string(tr("Lecture…")) : rcp_label();
    if (!hub_loading_ && rcp_["consoles"].as_int(1) > 1) sub += " · " + trf("%d PS5", static_cast<int>(rcp_["consoles"].as_int(1)));
    if (!hub_loading_ && !rcp_["complete"].as_bool(true)) sub += " · " + std::string(tr("depuis le début du suivi"));
    if (!hub_loading_ && !rcp_absent_.empty()) sub += " · " + trf("absente : %s", rcp_absent_.c_str());
    if (rcp_offset_ == 0 && last_sess_["game"].is_string() && !last_sess_["none"].as_bool()) {  // 0.6.12 : bilan de fin de session
        sub += " · " + trf("Dernière session : %s, %s", last_sess_["game"].as_string().c_str(), minutes_text(last_sess_["minutes"].as_int(0)).c_str());
        if (last_sess_["trophies_count"].as_int(0) > 0) sub += " · " + trf("%d trophée(s)", static_cast<int>(last_sess_["trophies_count"].as_int(0)));
        if (last_sess_["platinum"].as_bool()) sub += " · " + std::string(tr("platine"));
    }
    draw_title(s, tr("Bilan de la maison"), sub);
    const std::string per = "←→ " + std::string(tr("Période")), l2 = "L2 " + std::string(rcp_year_ ? tr("Voir le mois") : tr("Voir l'année"));
    auto footer = [&] {
        if (rcp_["shots"].size() && !hub_loading_) draw_footer(s, {{-1, per}, {-1, l2}, {0, tr("Voir les captures")}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
        else draw_footer(s, {{-1, per}, {-1, l2}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
    };
    if (hub_loading_) { footer(); return; }
    if (!rcp_["minutes"].as_int(0)) {
        para(s, margin, 280, tr("Aucune partie pendant cette période."), app::body, col::muted, w, 2);
        footer();
        return;
    }
    // Trois grands chiffres.
    const int cw = (w - 48) / 3;
    const std::pair<const char*, std::string> big[] = {{N_("Temps de jeu"), minutes_text(rcp_["minutes"].as_int(0))},
                                                       {N_("Parties"), std::to_string(rcp_["sessions"].as_int(0))},
                                                       {N_("Jeux différents"), std::to_string(rcp_["games_count"].as_int(0))}};
    for (int i = 0; i < 3; ++i) {
        const int x = margin + i * (cw + 24);
        card(s, x, 236, cw, 150, false);
        s.text(font_, x + 32, 256, tr(big[i].first), app::small, col::muted, cw - 64);
        fit_text(s, x + 32, 300, cw - 64, big[i].second, app::large, col::text);
    }
    // Les joueurs, et les jeux les plus joués.
    const int lw = (w - 48) / 2, rx = margin + lw + 48;
    s.text(font_, margin, 420, tr("LES JOUEURS"), app::small, col::light);
    int y = 460;
    for (const auto& p : rcp_["players"].items()) {
        if (y + 88 > 880) break;
        card(s, margin, y, lw, 80, false);
        fit_text(s, margin + 24, y + 10, lw - 260, p["name"].as_string(), app::body, col::text);
        s.text(font_, margin + lw - 230, y + 10, minutes_text(p["minutes"].as_int(0)), app::body, col::text, 206);
        if (!p["top"].as_string().empty()) fit_text(s, margin + 24, y + 46, lw - 48, trf("le plus joué : %s", p["top"].as_string().c_str()), app::small, col::muted);
        y += 92;
    }
    s.text(font_, rx, 420, tr("LES PLUS JOUÉS"), app::small, col::light);
    y = 460;
    int rank = 1;
    for (const auto& g : rcp_["games"].items()) {
        s.text(font_, rx, y, std::to_string(rank++), app::body, col::light);
        fit_text(s, rx + 48, y, lw - 300, g["name"].as_string(), app::body, col::text);
        s.text(font_, rx + lw - 230, y, minutes_text(g["minutes"].as_int(0)), app::body, col::muted, 230);
        y += 64;
    }
    // La soirée record et les trophées.
    std::string line;
    const std::string day = rcp_["record"]["day"].as_string();
    if (day.size() == 10)
        line = trf("Soirée record : le %d %s, %s", std::atoi(day.substr(8).c_str()), tr(month_names[std::clamp(std::atoi(day.substr(5, 2).c_str()) - 1, 0, 11)]), minutes_text(rcp_["record"]["minutes"].as_int(0)).c_str());
    if (rcp_["trophies"].as_int(0)) line += (line.empty() ? "" : "   ·   ") + trf("%d trophées gagnés", static_cast<int>(rcp_["trophies"].as_int(0)));
    for (const auto& pl : rcp_["platinum"].items()) line += "   ·   " + trf("Platine : %s (%s)", pl["game"].as_string().c_str(), pl["player"].as_string().c_str());
    fit_text(s, margin, 900, w, line, app::body, col::text);
    footer();
}

// ---- 0.6 « Souvenirs » : la frise des moments forts ------------------------------------------------------------------
void Ui::moments_load() {
    hub_loading_ = true;
    std::vector<std::string> paths{"/api/v2/moments?limit=60"}, who{""};
    for (const auto& c : snap_->consoles) if (!c.here && c.online && c.paired) { paths.push_back("/api/v2/link/peer?instance=" + c.id + "&what=moments"); who.push_back(console_name(c)); }
    hub_fetch_all(paths, [this, who](const std::vector<pbc::Json>& got, bool) {  // 1/12 : au fil des réponses
        hub_loading_ = false;
        mom_.clear();
        for (std::size_t i = 0; i < got.size(); ++i)
            for (const auto& e : got[i].items()) { pbc::Json x = e; if (i) x.set("console", who[i]); mom_.push_back(x); }
        std::sort(mom_.begin(), mom_.end(), [](const pbc::Json& a, const pbc::Json& b) { return a["at"].as_int(0) > b["at"].as_int(0); });
        if (mom_.size() > 100) mom_.resize(100);
    });
}

namespace {
std::string moment_text(const pbc::Json& e) {
    const std::string who = e["name"].as_string().empty() ? std::string(tr("Un joueur")) : e["name"].as_string();
    const std::string game = !e["game"].as_string().empty() ? e["game"].as_string() : trf("Jeu %s", e["title_id"].as_string().c_str());
    const std::string kind = e["kind"].as_string();
    if (kind == "new_game") return trf("%s découvre %s", who.c_str(), game.c_str());
    if (kind == "hours") return trf("%s : %d heures sur %s", who.c_str(), static_cast<int>(e["value"].as_int(0)), game.c_str());
    if (kind == "platinum") return trf("%s : platine sur %s", who.c_str(), game.c_str());
    std::string t = trf("%s a joué %s à %s", who.c_str(), minutes_text(e["value"].as_int(0)).c_str(), game.c_str());
    if (e["trophies"].as_int(0) > 0) t += " · " + trf("%d trophées", static_cast<int>(e["trophies"].as_int(0)));
    return t;
}
std::string moment_day(std::int64_t at) {
    const std::time_t x = static_cast<std::time_t>(at);
    std::tm d{};
    ::localtime_r(&x, &d);
    return std::to_string(d.tm_mday) + " " + tr(month_names[d.tm_mon]) + " " + std::to_string(d.tm_year + 1900);
}
}  // namespace

void Ui::draw_moments(Surface& s) {
    const int w = 1920 - margin * 2;
    draw_title(s, tr("Moments forts"), hub_loading_ ? tr("Lecture…") : tr("toutes vos PS5, les plus récents d'abord"));
    if (!hub_loading_ && mom_.empty()) para(s, margin, 280, tr("Aucun moment fort pour l'instant : jouez, ils arrivent."), app::body, col::muted, w, 2);
    const int n = static_cast<int>(mom_.size());
    hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, n - 1));
    int y = 236;
    std::string last_day;
    for (int i = std::max(0, hub_sel_ - 3); i < n && y + 70 <= 940; ++i) {
        const pbc::Json& e = mom_[static_cast<std::size_t>(i)];
        const std::string day = moment_day(e["at"].as_int(0));
        if (day != last_day) { s.text(font_, margin, y, day, app::small, col::light); y += 40; last_day = day; }
        card(s, margin, y, w, 64, i == hub_sel_);
        const std::string kind = e["kind"].as_string();
        const std::uint32_t c = kind == "platinum" || kind == "hours" ? col::accent : kind == "new_game" ? col::ok : col::text;
        fit_text(s, margin + 24, y + 14, w - 400, moment_text(e), app::body, c);
        if (!e["console"].as_string().empty()) s.text(font_, margin + w - 360, y + 18, e["console"].as_string(), app::small, col::muted, 336);
        y += 76;
    }
    draw_footer(s, {{3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
}

// ---- Les Switch de la maison ------------------------------------------------------------------------------------------
void Ui::switch_load() {
    hub_loading_ = true;
    sw_plan_ = pbc::Json();
    hub_fetch({"/api/v2/switch", "/api/v2/switch/jobs", "/api/v2/switch/setup"}, {}, [this](const std::vector<pbc::Json>& got) {
        hub_loading_ = false;
        sw_setup_ = got[2];
        if (sw_setup_["state"].as_string() == "running") sw_setup_at_ = now_ + 1000;
        hub_waits_ = !got[0].is_object() && hub_error_ == tr("Mettez à jour Backup Center (moteur trop ancien)");
        sw_ = got[0];
        sw_jobs_ = got[1];
        bool live = false;
        for (const auto& j : sw_jobs_.items()) { const std::string st = j["state"].as_string(); live = live || st == "queued" || st == "download" || st == "send" || st == "verify"; }
        sw_poll_at_ = live ? now_ + 2000 : 0;
        if (!sw_["switches"].size()) return;
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("POST", "/api/v2/switch/plan", "{\"app\":\"akira\"}", [this, step, mu, n = hub_serial_](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e, j, n] {
                if (n != hub_serial_) return;
                if (!e.empty()) { sw_plan_ = pbc::Json::object(); sw_plan_.set("error", e); } else sw_plan_ = j;
            };
        });
    });
}

void Ui::switch_poll() {
    sw_poll_at_ = 0;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/switch/jobs", "", [this, step, mu, n = hub_serial_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n] {
            if (n != hub_serial_ || hub_ != Hub::switches) return;
            if (e.empty()) sw_jobs_ = j;
            bool live = false;
            for (const auto& x : sw_jobs_.items()) { const std::string st = x["state"].as_string(); live = live || st == "queued" || st == "download" || st == "send" || st == "verify"; }
            sw_poll_at_ = live ? now_ + 2000 : 0;
        };
    });
}

namespace {
std::string sw_job_text(const pbc::Json& j) {
    const std::string st = j["state"].as_string();
    const std::int64_t total = j["total"].as_int(0);
    if (st == "queued") return tr("en attente");
    if (st == "download") return tr("téléchargement de la version publiée…");
    if (st == "send") return trf("envoi : %s", (std::to_string(total ? j["done"].as_int(0) * 100 / total : 0) + " %").c_str());
    if (st == "verify") return tr("vérification (relecture complète)…");
    if (st == "done") return j["from"].as_string().empty() ? trf("installée : %s", j["version"].as_string().c_str()) : trf("mise à jour faite : %s → %s", j["from"].as_string().c_str(), j["version"].as_string().c_str());
    if (st == "uptodate") return tr("déjà à jour");
    return trf("échec : %s", j["error"].as_string().c_str());
}
}  // namespace

namespace {
std::string sw_why(const std::string& w) {
    if (w == "refused") return tr("la PS5 a refusé le code PIN");
    if (w == "no_answer") return tr("la PS5 n'a pas ouvert l'association");
    if (w == "arsenal") return tr("Elf-Arsenal n'a pas donné de code");
    if (w == "changed") return tr("akira.toml a changé pendant la configuration (Akira ouverte ?) : fermez Akira et recommencez");
    if (w == "switch") return tr("la Switch ne répond plus");
    if (w == "backup") return tr("copie avant impossible : rien n'est remplacé");
    if (w == "write") return tr("écriture impossible : akira.toml est resté tel quel");
    if (w == "verify") return tr("relecture différente");
    if (w == "entry") return tr("entrée d'Akira impossible à compléter");
    if (w == "bad_response") return tr("réponse inattendue de la PS5");
    return w;
}
std::string sw_step_name(const pbc::Json& x) {
    const std::string k = x["step"].as_string();
    if (k == "akira") return tr("Installer ou mettre à jour Akira");
    if (k == "ftpd") return tr("Mettre à jour ftpd (s'il est là)");
    if (k == "config") return tr("Lire les réglages d'Akira");
    if (k == "ps5") return trf("Associer à %s", x["name"].as_string().c_str());
    if (k == "write") return tr("Écrire akira.toml (copie gardée avant)");
    if (k == "verify") return tr("Vérifier");
    return k;
}
std::string sw_step_state(const pbc::Json& x) {
    const std::string st = x["state"].as_string();
    if (st == "pending") return "";
    if (st == "running") return tr("en cours…");
    if (st == "done") return tr("fait");
    if (st == "uptodate") return tr("déjà à jour");
    if (st == "skipped") return tr("sans objet");
    if (st == "created") return tr("à créer");
    if (st == "paired") return trf("associée (compte %s)", x["why"].as_string().c_str());
    if (st == "no_pin") return tr("code PIN à donner (Elf-Arsenal absent)");
    return trf("échec : %s", sw_why(x["why"].as_string()).c_str());
}
}  // namespace

void Ui::draw_switch(Surface& s) {
    const int w = 1920 - margin * 2;
    draw_title(s, tr("Switch"), hub_loading_ ? tr("Lecture…") : tr("par le FTP de chaque Switch ; seulement dans /switch/"));
    const pbc::Json& list = sw_["switches"];
    const int n = static_cast<int>(list.size());
    if (!hub_loading_ && !n) para(s, margin, 280, tr("Aucune Switch enregistrée : ajoutez-la dans Backup Center › Appareils › Switch (adresse et port FTP de la Switch)."), app::body, col::muted, w, 3);
    hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, n - 1));
    const bool panel = sw_setup_["steps"].size() > 0;
    const int cw = panel ? (w - 40) / 2 : w;  // la configuration en cours (ou la dernière) à droite
    if (panel) {
        const int px = margin + cw + 40;
        const std::string state = sw_setup_["state"].as_string();
        const char* end = state == "ready" ? N_("Prête à jouer : ouvrez Akira sur la Switch.") : state == "partial" ? N_("Prête pour une partie des PS5 : voyez les étapes.") : state == "needs_pin" ? N_("Il manque des codes PIN : donnez-les ci-dessous.") : state == "failed" ? N_("Configuration arrêtée : rien n'a été remplacé sans copie avant.") : N_("Configuration en cours…");
        fit_text(s, px, 236, cw, trf("Configurer %s pour jouer à distance", sw_setup_["switch_name"].as_string().c_str()), app::body, col::text);
        fit_text(s, px, 286, cw, tr(end), app::small, state == "ready" ? col::ok : state == "failed" ? col::warn : col::light);
        int py = 340;
        for (const auto& x : sw_setup_["steps"].items()) {
            if (py + 50 > 940) break;
            const std::string st = x["state"].as_string();
            fit_text(s, px, py, cw / 2, sw_step_name(x), app::small, col::text);
            fit_text(s, px + cw / 2 + 10, py, cw / 2 - 10, sw_step_state(x), app::small, st == "failed" ? col::warn : st == "paired" || st == "done" || st == "uptodate" ? col::ok : col::muted);
            py += 50;
        }
    }
    int y = 236;
    for (int i = std::max(0, hub_sel_ - 2); i < n && y + 150 <= 700; ++i) {
        const pbc::Json& x = list[static_cast<std::size_t>(i)];
        card(s, margin, y, cw, 136, i == hub_sel_);
        s.text(font_, margin + 32, y + 18, x["name"].as_string(), app::large, col::text, cw - 460);
        s.text(font_, margin + cw - 420, y + 26, x["host"].as_string(), app::small, col::muted, 390);
        pbc::Json row;
        for (const auto& r : sw_plan_["switches"].items()) if (r["id"].as_string() == x["id"].as_string()) row = r;
        const std::string ver = sw_plan_["version"].as_string();
        std::string line;
        std::uint32_t c = col::muted;
        if (!sw_plan_.is_object()) line = tr("Lecture…");
        else if (!sw_plan_["error"].as_string().empty()) line = sw_plan_["error"].as_string();
        else if (!row.is_object()) line.clear();
        else if (!row["online"].as_bool()) { line = row["error"].as_string(); c = col::warn; }
        else if (!row["present"].as_bool()) line = trf("Akira absente · publiée : %s", ver.c_str());
        else if (row["uptodate"].as_bool()) { line = trf("Akira %s (à jour)", row["current"].as_string().c_str()); c = col::ok; }
        else line = trf("Akira %s · publiée : %s", row["current"].as_string().c_str(), ver.c_str());
        fit_text(s, margin + 32, y + 80, cw - 64, line + (x["anonymous"].as_bool() ? std::string("   ·   ") + tr("FTP anonyme") : std::string()), app::small, c);
        {   // sa configuration (jamais le mot de passe)
            std::string proto = x["proto"].as_string().empty() ? std::string("ftp") : x["proto"].as_string();
            for (auto& ch : proto) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            const std::string cfg = trf("%s, port %d", x["host"].as_string().c_str(), static_cast<int>(x["port"].as_int(0))) + " · " + proto + " · "
                                  + (x["anonymous"].as_bool() ? std::string(tr("connexion anonyme")) : trf("identifiant : %s", x["user"].as_string().c_str()));
            fit_text(s, margin + 32, y + 108, cw - 64, cfg, app::small, col::muted);
        }
        y += 150;
    }
    // Les derniers envois.
    int jy = std::max(y + 10, 720);
    for (const auto& j : sw_jobs_.items()) {
        if (jy + 44 > 940) break;
        fit_text(s, margin, jy, cw, j["name"].as_string() + " → " + j["switch_name"].as_string() + trf("%s : %s", "", "") + sw_job_text(j), app::small, j["state"].as_string() == "failed" ? col::warn : j["state"].as_string() == "done" ? col::ok : col::text);
        jy += 44;
    }
    draw_footer(s, {{n ? 0 : -1, n ? tr("Choisir") : ""}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
}

void Ui::switch_actions() {
    const pbc::Json& list = sw_["switches"];
    if (hub_sel_ >= static_cast<int>(list.size())) return;
    const pbc::Json x = list[static_cast<std::size_t>(hub_sel_)];
    const std::string id = x["id"].as_string();
    std::vector<Choice> ch;
    ch.push_back({tr("Configurer pour jouer à distance"), [this, id] { switch_setup(id, pbc::Json()); }});
    for (const auto& a : sw_["apps"].items()) { const std::string app = a["id"].as_string(); ch.push_back({trf("Déployer %s…", a["name"].as_string().c_str()), [this, id, app] { switch_deploy(id, app); }}); }
    ch.push_back({tr("Annuler"), nullptr});
    const std::string where = tr("Pour changer son adresse, son port ou son identifiant : Backup Center › Appareils › Switch (ou la page web de Backup Center, onglet Appareils).");
    open_dialog(x["name"].as_string(), std::string(x["anonymous"].as_bool() ? tr("FTP anonyme : sur le réseau de la maison, n'importe qui peut aussi écrire sur cette Switch. Réglez un identifiant sur la Switch si son serveur FTP le permet.") : tr("Par le FTP de chaque Switch ; seulement dans /switch/. Rien n'est envoyé sans votre confirmation, Switch par Switch.")) + "\n" + where, std::move(ch), true);
}

void Ui::switch_deploy(const std::string& id, const std::string& app) {
    pbc::Json b = pbc::Json::object();
    b.set("app", app);
    toast(tr("Lecture…"));
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/switch/plan", b.dump(), [this, step, mu, id, app](const std::string& e, const pbc::Json& p) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, p, id, app] {
            if (!e.empty()) { open_dialog(tr("Switch"), e, {{tr("Fermer"), nullptr}}); return; }
            pbc::Json r;
            for (const auto& x : p["switches"].items()) if (x["id"].as_string() == id) r = x;
            std::string sw_name = r["name"].as_string();
            if (!r["online"].as_bool()) { open_dialog(tr("Switch injoignable"), r["error"].as_string(), {{tr("Fermer"), nullptr}}); return; }
            const std::string name = p["name"].as_string(), ver = p["version"].as_string(), cur = r["current"].as_string();
            std::string what = r["uptodate"].as_bool() ? trf("%s est déjà à jour (%s).", name.c_str(), cur.c_str()) : r["present"].as_bool() ? trf("Remplace %s par %s.", cur.empty() ? "?" : cur.c_str(), ver.c_str()) : trf("Installe %s %s dans %s.", name.c_str(), ver.c_str(), r["path"].as_string().c_str());
            what += std::string(" ") + (p["sha256_published"].as_bool() ? tr("Empreinte publiée vérifiée avant l'envoi.") : tr("Empreinte non publiée : le fichier est vérifié par relecture complète sur la Switch."));
            what += std::string(" ") + tr("Fermez l'appli sur la Switch (revenez au menu) pendant l'envoi. L'ancienne version est gardée en .bak sur la Switch ; en cas d'échec, elle reste en place.");
            open_dialog(trf("Envoyer %s sur %s ?", name.c_str(), sw_name.c_str()), what, {{r["uptodate"].as_bool() ? tr("Vérifier quand même") : tr("Envoyer"), [this, id, app] {
                pbc::Json body = pbc::Json::object();
                body.set("app", app); body.set("switch", id); body.set("confirm", true);
                auto step2 = pending_step_;
                auto mu2 = pending_mu_;
                model_.request("POST", "/api/v2/switch/deploy", body.dump(), [this, step2, mu2](const std::string& e2, const pbc::Json&) {
                    std::lock_guard<std::mutex> l2(*mu2);
                    *step2 = [this, e2] {
                        if (!e2.empty()) { toast(e2); return; }
                        toast(tr("Envoi lancé : suivez-le ici"));
                        sw_poll_at_ = now_ + 500;
                    };
                });
            }}, {tr("Annuler"), nullptr}});
        };
    });
}

// « Configurer pour jouer à distance » : confirmé (« Annuler » sous le curseur), puis suivi chaque seconde ; codes PIN au clavier
// quand Elf-Arsenal n'est pas là.
void Ui::switch_setup(const std::string& id, const pbc::Json& pins) {
    auto go = [this, id, pins] {
        pbc::Json body = pbc::Json::object();
        body.set("switch", id);
        if (pins.is_object()) body.set("pins", pins);
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("POST", "/api/v2/switch/setup", body.dump(), [this, step, mu](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e, j] {
                if (!e.empty()) { open_dialog(tr("Configuration impossible"), e, {{tr("Fermer"), nullptr}}); return; }
                sw_setup_ = j;
                sw_setup_at_ = now_ + 1000;
            };
        });
    };
    if (pins.is_object()) { go(); return; }
    std::string name;
    for (const auto& x : sw_["switches"].items()) if (x["id"].as_string() == id) name = x["name"].as_string();
    open_dialog(trf("Configurer %s pour jouer à distance ?", name.c_str()),
                std::string(tr("D'un trait : Akira installée ou mise à jour, ses réglages créés ou complétés, puis une association avec chacune de vos PS5 allumées (code PIN pris dans Elf-Arsenal quand il est là), et une vérification.")) + " " +
                tr("Fermez Akira sur la Switch. akira.toml est copié avant d'être remplacé ; les clés ne sont jamais montrées."),
                {{tr("Configurer"), go}, {tr("Annuler"), nullptr}});
}

// Un code par PS5 qui en attend un, au clavier, l'un après l'autre ; puis la configuration relancée avec ces codes.
void Ui::switch_pins(const std::string& id, std::vector<std::pair<std::string, std::string>> left, pbc::Json pins) {
    if (left.empty()) { switch_setup(id, pins); return; }
    const auto [inst, name] = left.front();
    left.erase(left.begin());
    open_keyboard(trf("Code PIN de %s (8 chiffres)", name.c_str()), "", nullptr);
    kb_done_ = [this, id, left, pins, inst = inst] {
        std::string pin;
        for (char c : kb_text_) if (c >= '0' && c <= '9') pin += c;
        if (pin.size() != 8) { toast(tr("le code PIN a 8 chiffres")); return; }
        pbc::Json next = pins.is_object() ? pins : pbc::Json::object();
        next.set(inst, pin);
        switch_pins(id, left, next);
    };
}

void Ui::switch_setup_poll() {
    sw_setup_at_ = now_ + 1000;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/switch/setup", "", [this, step, mu](const std::string& e, const pbc::Json& st) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, st] {
            if (!e.empty()) return;
            sw_setup_ = st;
            if (st["state"].as_string() == "running") return;
            sw_setup_at_ = 0;
            if (hub_ == Hub::switches) sw_poll_at_ = now_ + 100;  // les envois aussi
            std::vector<std::pair<std::string, std::string>> need;
            for (const auto& x : st["steps"].items())
                if (x["step"].as_string() == "ps5" && (x["state"].as_string() == "no_pin" || x["state"].as_string() == "failed")) need.push_back({x["instance"].as_string(), x["name"].as_string()});
            const std::string id = st["switch"].as_string();
            if (!need.empty() && st["state"].as_string() != "failed")
                open_dialog(tr("Il manque des codes PIN : donnez-les ci-dessous."), tr("Sur chaque PS5 : Paramètres › Système › Lecture à distance › Associer un appareil, puis le code affiché."),
                            {{tr("Continuer avec ces codes"), [this, id, need] { switch_pins(id, need, pbc::Json::object()); }}, {tr("Annuler"), nullptr}});
            else if (!need.empty())
                open_dialog(tr("Configuration arrêtée : rien n'a été remplacé sans copie avant."), tr("Sur chaque PS5 : Paramètres › Système › Lecture à distance › Associer un appareil, puis le code affiché."),
                            {{tr("Continuer avec ces codes"), [this, id, need] { switch_pins(id, need, pbc::Json::object()); }}, {tr("Annuler"), nullptr}});
        };
    });
}


void Ui::draw_players(Surface& s) {
    const int w = 1920 - margin * 2;
    std::int64_t week = 0, month = 0;  // toutes les PS5 et tous les joueurs réunis
    for (const auto& [who, d] : hub_data_) for (const auto& p : d["players"].items()) { week += p["week"].as_int(); month += p["month"].as_int(); }
    draw_title(s, tr("Joueurs"), hub_loading_ ? std::string(tr("Lecture…")) : trf("toutes vos PS5 · 7 jours : %s · 30 jours : %s", minutes_text(week / 60).c_str(), minutes_text(month / 60).c_str()));
    if (!hub_loading_) s.text(font_, margin, 902, tr("Le bilan à garder (JSON, CSV) se télécharge depuis la page web."), app::small, col::muted, 1920 - margin * 2);
    int at = 0, y = 236;
    const int first = std::max(0, hub_sel_ - 2);
    for (const auto& grp : player_groups()) {  // 0.6.18 : une carte par joueur, toutes ses PS5 réunies
        const int i = at++;
        if (i < first || y + 206 > 944) continue;
        const pbc::Json& p = hub_data_[grp[0].first].second["players"][grp[0].second];
        std::int64_t sum[3] = {0, 0, 0};
        const pbc::Json* open = nullptr;
        const pbc::Json* last = nullptr;
        std::string per;  // le détail par console : « PS5 du salon 9 h 12 · PS5 du bureau 6 h 26 » (7 jours)
        for (const auto& [c, k] : grp) {
            const pbc::Json& q = hub_data_[c].second["players"][k];
            sum[0] += q["today"].as_int(); sum[1] += q["week"].as_int(); sum[2] += q["month"].as_int();
            if (!open && q["open"].is_object()) open = &q["open"];
            if (q["last_save"].is_object() && (!last || q["last_save"]["at"].as_int() > (*last)["at"].as_int())) last = &q["last_save"];
            if (grp.size() > 1) per += (per.empty() ? "" : " · ") + hub_data_[c].first + " " + minutes_text(q["week"].as_int() / 60);
        }
        card(s, margin, y, w, 206, i == hub_sel_);
        s.text(font_, margin + 32, y + 22, p["name"].as_string(), app::large, col::text, 420);
        s.text(font_, margin + 32, y + 76, grp.size() > 1 ? trf("%d PS5", static_cast<int>(grp.size())) : hub_data_[grp[0].first].first, app::small, col::light, 420);
        std::string line;
        if (open) line = trf("En jeu : %s", (*open)["name"].as_string().c_str());
        else if (last) line = (*last)["name"].as_string() + " · " + trf("partie enregistrée %s", ago((*last)["at"].as_int()).c_str());
        s.text(font_, margin + 32, y + 116, line, app::small, open ? col::ok : col::muted, 560);
        if (!per.empty()) s.text(font_, margin + 32, y + 156, trf("7 jours par PS5 : %s", per.c_str()), app::small, col::light, 600);
        else if (p["daily_minutes"].as_int(0) > 0) s.text(font_, margin + 32, y + 156, trf("rappel après %s par jour", minutes_text(p["daily_minutes"].as_int()).c_str()), app::small, col::muted, 560);
        int x = margin + 640;
        const char* const labels[] = {N_("AUJOURD'HUI"), N_("7 JOURS"), N_("30 JOURS")};
        for (int k = 0; k < 3; ++k) {
            s.text(font_, x, y + 26, tr(labels[k]), app::small, col::light, 190);
            fit_text(s, x, y + 60, 190, minutes_text(sum[k] / 60), app::large, col::text);
            x += 200;
        }
        x = margin + 640;
        for (const auto& g : p["recent"].items()) {
            if (x + 76 > margin + 1240) break;
            game_cover(s, x, y + 118, 72, g["title_id"].as_string(), g["name"].as_string());
            x += 84;
        }
        int gy = y + 24;
        for (std::size_t g = 0; g < p["recent"].size() && g < 4; ++g) {
            const pbc::Json& r = p["recent"][g];
            s.text(font_, margin + 1270, gy, r["name"].as_string(), app::small, col::text, 320);
            const std::string m = minutes_text(r["seconds"].as_int() / 60);
            s.text(font_, margin + w - 32 - Surface::measure(m, app::small), gy, m, app::small, col::muted);
            gy += 42;
        }
        y += 222;
    }
    if (!hub_loading_ && !at) s.text(font_, margin, 260, tr("Aucun joueur lu."), app::body, col::muted);
    draw_footer(s, {{at ? 0 : -1, at ? tr("Ouvrir") : ""}, {-1, at ? "OPTIONS " + std::string(tr("Réglages du joueur…")) : std::string()}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
}

std::uint32_t trophy_color(const std::string& g) { return g == "P" ? rgb(150, 200, 255) : g == "G" ? rgb(240, 200, 90) : g == "S" ? rgb(200, 205, 215) : rgb(205, 140, 90); }
const char* trophy_grade(const std::string& g) { return g == "P" ? tr("platine") : g == "G" ? tr("or") : g == "S" ? tr("argent") : tr("bronze"); }

// Quatre pastilles (platine, or, argent, bronze) et leur nombre.
void Ui::draw_grades(Surface& s, int x, int y, const pbc::Json& grades) {
    for (const char* g : {"P", "G", "S", "B"}) {
        const int v = static_cast<int>(grades[g].as_int(0));
        s.rect(x, y + 8, 16, 16, v ? trophy_color(g) : rgb(255, 255, 255, 24), 8);
        s.text(font_, x + 22, y, std::to_string(v), app::small, v ? col::text : col::muted, 60);
        x += 84;
    }
}

void Ui::draw_player(Surface& s) {
    const pbc::Json& p = hub_data_[ply_c_].second["players"][ply_i_];
    const int lw = 830, rx = margin + lw + 70, rw = 1920 - margin * 2 - lw - 70;
    std::string sub = hub_data_[ply_c_].first + (p["open"].is_object() ? " · " + trf("En jeu : %s", p["open"]["name"].as_string().c_str()) : std::string());
    if (const auto m = ply_merged_.find(p["name"].as_string()); m != ply_merged_.end())  // le même joueur sur plusieurs PS5
        sub += " · " + trf("toutes ses PS5 (%d) · 7 jours : %s · 30 jours : %s", m->second.consoles, minutes_text(m->second.week / 60).c_str(), minutes_text(m->second.month / 60).c_str());
    draw_title(s, p["name"].as_string(), sub);
    int x = margin;
    const std::pair<const char*, const char*> cols[] = {{N_("AUJOURD'HUI"), "today"}, {N_("7 JOURS"), "week"}, {N_("30 JOURS"), "month"}};
    for (const auto& [label, key] : cols) {
        s.text(font_, x, 236, tr(label), app::small, col::light, 250);
        fit_text(s, x, 270, 250, minutes_text(p[key].as_int() / 60), app::large, col::text);
        x += 277;
    }
    // Sept jours : une barre par jour, la plus haute pleine.
    const pbc::Json& days = p["days"];
    std::int64_t top = 1;
    for (const auto& d : days.items()) top = std::max(top, d.as_int());
    for (int i = 0; i < 7 && i < static_cast<int>(days.size()); ++i) {
        const std::int64_t v = days[static_cast<std::size_t>(i)].as_int();
        const int bx = margin + i * 118, h = v ? std::max(6, static_cast<int>(130 * v / top)) : 4;
        s.rect(bx, 520 - h, 84, h, v ? col::accent : rgb(255, 255, 255, 40), std::min(8, h / 2));
        if (v) fit_text(s, bx, 484 - h, 112, minutes_text(v / 60), app::small, col::muted);
        char b[16];
        const std::time_t tt = static_cast<std::time_t>(p["first_day"].as_int() + i * 86400 + 43200);
        std::tm tmv{};
        localtime_r(&tt, &tmv);
        std::strftime(b, sizeof b, "%d/%m", &tmv);
        s.text(font_, bx, 530, b, app::small, i == 6 ? col::text : col::muted, 112);
    }
    std::string line;
    if (p["last_save"].is_object()) line = p["last_save"]["name"].as_string() + " · " + trf("partie enregistrée %s", ago(p["last_save"]["at"].as_int()).c_str());
    if (p["save_before"].as_bool()) line += (line.empty() ? "" : " · ") + std::string(tr("copie de sa partie avant de jouer"));  // C29g
    s.text(font_, margin, 574, line, app::small, col::muted, lw);
    s.text(font_, margin, 608, (p["daily_minutes"].as_int(0) > 0 ? trf("rappel après %s par jour", minutes_text(p["daily_minutes"].as_int()).c_str()) : std::string(tr("aucun rappel de temps de jeu")))
                                 + (p["mode"].as_string() == "close" ? " · " + std::string(tr("fermeture douce")) : std::string()) + (p["blocked"].size() ? " · " + trf("%d jeux bloqués", static_cast<int>(p["blocked"].size())) : std::string()), app::small, col::muted, lw);  // C21
    // Ses trophées : le total et les derniers.
    s.text(font_, rx, 236, tr("DERNIERS TROPHÉES"), app::small, col::light, rw - 350);
    if (ply_trp_.is_object()) {
        draw_grades(s, rx + rw - 336, 236, ply_trp_["grades"]);
        const pbc::Json& rec = ply_trp_["recent"];
        int y = 284;
        for (std::size_t i = 0; i < rec.size() && i < 4; ++i) {
            const pbc::Json& t = rec[i];
            s.rect(rx, y + 24, 20, 20, trophy_color(t["grade"].as_string()), 10);
            const std::string at = ago(t["at"].as_int());
            s.text(font_, rx + 40, y, t["name"].as_string().empty() ? std::string(trophy_grade(t["grade"].as_string())) : t["name"].as_string(), app::body, col::text, rw - 60 - Surface::measure(at, app::small));
            s.text(font_, rx + rw - Surface::measure(at, app::small), y + 6, at, app::small, col::muted);
            s.text(font_, rx + 40, y + 42, t["title"].as_string(), app::small, col::muted, rw - 60);
            y += 88;
        }
        if (!rec.size()) s.text(font_, rx, 288, tr("Aucune date de trophée lue."), app::small, col::muted, rw);
    } else s.text(font_, rx, 288, ply_trp_ready_ ? tr("Aucun trophée PS5 lu pour ce joueur.") : tr("Lecture…"), app::small, col::muted, rw);
    s.text(font_, margin, 658, tr("JEUX RÉCENTS"), app::small, col::light);
    const pbc::Json& games_list = p["recent"];
    constexpr int sz = 178, pitch = 221;
    const int n = static_cast<int>(std::min<std::size_t>(8, games_list.size()));
    ply_sel_ = std::clamp(ply_sel_, 0, std::max(0, n - 1));
    for (int i = 0; i < n; ++i) {
        const pbc::Json& g = games_list[static_cast<std::size_t>(i)];
        const int gx = margin + i * pitch;
        if (i == ply_sel_) s.outline(gx - 5, 691, sz + 10, sz + 10, col::accent, 20, 5);
        game_cover(s, gx, 696, sz, g["title_id"].as_string(), g["name"].as_string());
        s.text(font_, gx, 882, g["name"].as_string(), app::small, col::text, pitch - 16);
        s.text(font_, gx, 912, minutes_text(g["seconds"].as_int() / 60), app::small, col::muted, pitch - 16);
    }
    if (!n) s.text(font_, margin, 700, tr("Aucune partie relevée en 30 jours."), app::body, col::muted);
    {   // 0.6 : la demande de temps en plus du jour, et le temps accordé
        std::string line;
        const pbc::Json& a = p["ask"];
        if (a.is_object()) {
            const int m = static_cast<int>(a["minutes"].as_int(0));
            const std::string st = a["state"].as_string();
            line = st == "yes" ? trf("Demande de %d min : accordée", m) : st == "no" ? trf("Demande de %d min : refusée", m) : trf("Demande de %d min : en attente d'un parent", m);
        }
        if (p["bonus_today"].as_int(0) > 0) line += (line.empty() ? "" : "   ·   ") + trf("Temps en plus aujourd'hui : %s", minutes_text(p["bonus_today"].as_int(0)).c_str());
        if (!line.empty()) fit_text(s, margin, 950, 1920 - margin * 2, line, app::small, col::muted);
    }
    draw_footer(s, {{n ? 0 : -1, n ? tr("Voir dans Jeux") : ""}, {-1, "R2 " + std::string(tr("Trophées"))}, {-1, "OPTIONS " + std::string(tr("Réglages du joueur…"))}, {-1, "L2 " + std::string(tr("Temps en plus…"))}, {2, hub_next_name()}, {1, tr("Retour")}});
}

// ---- C39b « En jeu » (sans injection) ----------------------------------------------------------------------------------
// L'état de la partie de cette PS5 (jeu, durée, processeur, ventilateur, seuil, images/s d'onionHEN), un bandeau système dans
// 5 s (le temps de revenir au jeu par le bouton PS), et les alertes en jeu (Paramètres de PS5 Center, gardés par le moteur).
void Ui::ingame_load() {
    if (ingame_wait_) return;  // une lecture à la fois
    ingame_wait_ = true;
    if (!ingame_.is_object()) hub_loading_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/ingame", "", [this, step, mu, n = hub_serial_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n] {
            ingame_wait_ = false;
            if (n != hub_serial_) return;
            hub_loading_ = false;
            ingame_at_ = now_;
            hub_waits_ = !e.empty() && e == tr("Mettez à jour Backup Center (moteur trop ancien)");
            if (e.empty() && j.is_object()) ingame_ = j; else if (!ingame_.is_object()) ingame_ = pbc::Json::object();
        };
    });
}

namespace {
constexpr int ingame_heat[] = {0, 80, 85, 90};
constexpr int ingame_minutes[] = {0, 60, 90, 120, 180};
constexpr int ingame_rows = 6;  // bandeau, seuil des ventilateurs (1/12), alertes, chaleur, seuil arrêté, durée
}  // namespace

void Ui::draw_ingame(Surface& s) {
    const int w = 1920 - margin * 2;
    if (hub_ == Hub::ingame && !ingame_wait_ && now_ - ingame_at_ > 5000) ingame_load();  // écran ouvert : toutes les 5 s
    const pbc::Json& g = ingame_;
    const bool playing = g["playing"].as_bool();
    draw_title(s, tr("En jeu"), hub_loading_ ? std::string(tr("Lecture…")) : playing ? g["title"].as_string() + " · " + minutes_text(g["minutes"].as_int(0)) : std::string(tr("Aucune partie en cours")));
    if (hub_loading_) { draw_footer(s, {{1, tr("Retour")}}); return; }
    int x = margin;
    const int y = 236;
    auto big = [&](const char* label, const std::string& v, std::uint32_t c, const std::string& sub) {
        card(s, x, y, 330, 170, false);
        s.text(font_, x + 24, y + 18, tr(label), app::small, col::muted, 290);
        fit_text(s, x + 24, y + 56, 290, v, app::large, c);
        if (!sub.empty()) s.text(font_, x + 24, y + 124, sub, app::small, col::muted, 290);
        x += 350;
    };
    const std::int64_t cpu = g["cpu"].as_int(0), fan = g["fan"].as_int(-1), fps = g["fps"].as_int(0), tgt = g["fan_target"].as_int(0);
    big(N_("Partie"), playing ? minutes_text(g["minutes"].as_int(0)) : std::string(tr("aucune")), playing ? col::text : col::muted, "");
    big(N_("Processeur"), cpu ? std::to_string(cpu) + " °C" : std::string(g["sensors_on"].as_bool() ? tr("inconnu") : tr("capteurs coupés")), cpu >= 85 ? col::warn : cpu ? col::text : col::muted, "");
    big(N_("Ventilateur"), fan >= 0 ? std::to_string(fan) + " %" : std::string(g["body_on"].as_bool() ? tr("non disponible") : tr("lecture coupée")), fan >= 0 ? col::text : col::muted, "");
    big(N_("Seuil des ventilateurs"), g["fan_onion"].as_bool() ? std::string("onionHEN") : tgt ? std::to_string(tgt) + " °C" : std::string(tr("Réglage d'usine")), g["fan_stopped"].as_bool() ? col::warn : col::text, g["fan_stopped"].as_bool() ? std::string(tr("arrêté")) : std::string());
    // C30 B0 : nos images/s (essai) ou celles d'onionHEN ; coupées : ≡ les allume ici.
    const bool fps_ours = g["fps_from"].as_string() == "ps5center", fps_native = g["fps_native"].as_bool();
    big(N_("Images par seconde"), fps ? std::to_string(fps) : std::string(fps_native && playing ? tr("Lecture…") : tr("avec onionHEN seulement")), fps ? col::text : col::muted,
        fps ? std::string(fps_ours ? "PS5 Center" : "onionHEN") : fps_native ? std::string() : std::string(tr("≡ : mesurer avec PS5 Center")));
    const pbc::Json& r = g["rules"];
    const bool on = r["alerts"].as_bool();
    const std::int64_t heat = r["heat"].as_int(85), mins = r["minutes"].as_int(0);
    hub_sel_ = std::clamp(hub_sel_, 0, ingame_rows - 1);
    int ry = 428;
    auto row = [&](int i, const std::string& label, const std::string& sub, const std::string& v, bool dim) {
        card(s, margin, ry, w, 78, i == hub_sel_, dim);
        s.text(font_, margin + 28, ry + 8, label, app::body, dim ? col::muted : col::text, w - 560);
        s.text(font_, margin + 28, ry + 44, sub, app::small, col::muted, w - 560);
        s.text(font_, margin + w - 28 - Surface::measure(v, app::body), ry + 20, v, app::body, dim ? col::muted : col::text);
        ry += 86;
    };
    const std::int64_t wait = g["banner_wait"].as_int(0);
    const bool by_onion = g["fan_onion"].as_bool();
    row(0, tr("Bandeau sur la télé"), tr("dans 5 s : revenez au jeu par le bouton PS"), wait ? trf("dans %d s", static_cast<int>(wait)) : std::string("›"), false);
    row(1, tr("Seuil des ventilateurs"), by_onion ? tr("réglé par onionHEN : ✕ ouvre ses réglages") : tr("Les ventilateurs accélèrent plus tôt, réglé par PS5 Center lui-même, sans onionHEN."), by_onion ? std::string("onionHEN ›") : tgt ? std::to_string(tgt) + " °C" : std::string(tr("Réglage d'usine")), false);  // 1/12
    row(2, tr("Alertes en jeu"), tr("une par sorte toutes les 15 min, 4 par heure au plus"), on ? tr("Allumées") : tr("Coupées"), false);
    row(3, tr("Console chaude"), tr("processeur au-delà de"), heat ? std::to_string(heat) + " °C" : std::string(tr("Jamais")), !on);
    row(4, tr("Seuil des ventilateurs arrêté"), tr("réglage d'usine remis par sécurité"), r["fan"].as_bool() ? tr("Oui") : tr("Non"), !on);
    row(5, tr("Durée de la partie"), tr("un bandeau à chaque palier"), mins ? trf("toutes les %d min", static_cast<int>(mins)) : std::string(tr("Jamais")), !on);
    draw_footer(s, {{0, hub_sel_ == 0 ? tr("Envoyer") : tr("Changer")}, {3, tr("Actualiser")}, {2, hub_next_name()}, {-1, "OPTIONS " + std::string(tr("Actions"))}, {1, tr("Retour")}});
}

void Ui::input_ingame(std::uint32_t k) {
    if (k & key::down) { hub_sel_ = std::min(ingame_rows - 1, hub_sel_ + 1); return; }
    if (k & key::up) { hub_sel_ = std::max(0, hub_sel_ - 1); return; }
    const int dir = (k & key::left) ? -1 : (k & (key::right | key::cross)) ? 1 : 0;
    if (!dir || !ingame_.is_object()) return;
    pbc::Json r = ingame_["rules"];
    if (hub_sel_ == 0) {
        if (!(k & key::cross)) return;
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("POST", "/api/v2/ingame/banner", "{\"delay\":5}", [this, step, mu](const std::string& e, const pbc::Json&) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e] { if (!e.empty()) { toast(e); return; } toast(tr("Bandeau dans 5 s : revenez au jeu")); ingame_at_ = 0; };
        });
        return;
    }
    if (hub_sel_ == 1) {  // 1/12 : le seuil des ventilateurs, ici aussi (onionHEN au seuil : ses réglages)
        if (!(k & key::cross)) return;
        if (ingame_["fan_onion"].as_bool()) { onion_from_ingame_ = true; onion_from_health_ = false; hub_open(Hub::onion); return; }
        fan_menu([this] { ingame_at_ = 0; });
        return;
    }
    if (hub_sel_ == 2) { const bool v = !r["alerts"].as_bool(); r.set("alerts", v); ingame_.set("rules", r); save_setting("center_ingame_alerts", v); return; }
    if (hub_sel_ == 4) { const bool v = !r["fan"].as_bool(true); r.set("fan", v); ingame_.set("rules", r); save_setting("center_ingame_fan", v); return; }
    const bool heat = hub_sel_ == 3;
    const int* vals = heat ? ingame_heat : ingame_minutes;
    const int n = heat ? 4 : 5;
    const std::int64_t cur = r[heat ? "heat" : "minutes"].as_int(heat ? 85 : 0);
    int at = 0;
    for (int i = 0; i < n; ++i) if (vals[i] == cur) at = i;
    const std::int64_t next = vals[(at + dir + n) % n];
    r.set(heat ? "heat" : "minutes", next);
    ingame_.set("rules", r);
    save_setting(heat ? "center_ingame_heat" : "center_ingame_minutes", next);
}

// ---- 30/11 Réglages d'onionHEN --------------------------------------------------------------------------------------
// Les réglages de son config.ini que le moteur accepte (liste blanche, overlay.cpp), en rubriques. Le web a la même table
// (hub.js HUB_ONION) ; test_center_onion.py vérifie qu'elles vont ensemble et que le moteur accepte chaque réglage.
namespace {
struct OnionShow { const char* rubric; const char* id; const char* label; };
constexpr OnionShow onion_show[] = {
    {N_("VENTILATEURS"), "cooling.fan_control", N_("Pilotage")},
    {"", "cooling.temperature_threshold_celsius", N_("Seuil de température")},
    {N_("BARRE EN JEU"), "overlay.enabled", N_("Barre en jeu")},
    {"", "overlay.show_fps", N_("Images par seconde")},
    {"", "overlay.show_cpu", N_("Processeur")},
    {"", "overlay.show_gpu", N_("Carte graphique")},
    {"", "overlay.show_memory", N_("Mémoire")},
    {"", "overlay.show_fan_duty", N_("Ventilateur")},
    {"", "overlay.show_ip_address", N_("Adresse IP")},
    {"", "overlay.background", N_("Fond")},
    {"", "overlay.edge", N_("Bord")},
    {"", "overlay.align", N_("Alignement")},
    {"", "overlay.font_size", N_("Taille")},
    {N_("RACCOURCIS"), "shortcuts.toolbox", N_("Toolbox")},
    {"", "shortcuts.cheats_menu", N_("Menu des cheats")},
    {N_("ÉCRAN D'ACCUEIL"), "home_screen.show_title_ids", N_("Identifiants des jeux")},
    {"", "game_menu.show_onionhen_options", N_("Entrées d'onionHEN dans le menu du jeu")},
};
constexpr int onion_n = static_cast<int>(sizeof onion_show / sizeof onion_show[0]);
constexpr int onion_steps[] = {60, 65, 70, 75, 80};  // les seuils proposés (le moteur borne à 60–80 °C)
const char* onion_word(const std::string& v) {  // la valeur d'un choix, en mots (les touches restent des touches)
    static const std::pair<const char*, const char*> w[] = {
        {"automatic", N_("Automatique")}, {"temperature_threshold", N_("Au seuil")}, {"top", N_("En haut")}, {"bottom", N_("En bas")},
        {"left", N_("À gauche")}, {"center", N_("Au centre")}, {"right", N_("À droite")}, {"small", N_("Petite")}, {"medium", N_("Moyenne")},
        {"large", N_("Grande")}, {"off", N_("Coupé")}, {"long_share", N_("CREATE maintenu")}, {"long_options", N_("OPTIONS maintenu")},
        {"true", N_("Oui")}, {"false", N_("Non")}};
    for (const auto& [k, l] : w) if (v == k) return l;
    return nullptr;
}
std::string onion_keys(const std::string& v) {  // les combinaisons de touches, telles qu'à la manette
    return v == "l2_r3" ? "L2 + R3" : v == "share" ? "CREATE" : v == "r3_l3" ? "R3 + L3" : v == "l2_triangle" ? "L2 + △" : std::string();
}
}  // namespace

void Ui::onion_load() {
    hub_loading_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/onionhen", "", [this, step, mu, n = hub_serial_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n] {
            if (n != hub_serial_) return;
            hub_loading_ = false;
            hub_waits_ = !e.empty() && e == tr("Mettez à jour Backup Center (moteur trop ancien)");
            onion_ = e.empty() && j.is_object() ? j : pbc::Json::object();
        };
    });
    model_.request("GET", "/api/v2/fan", "", [this, step, mu, n = hub_serial_](const std::string& e, const pbc::Json& j) {  // C39
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n] { if (n == hub_serial_) fan_ = e.empty() && j.is_object() ? j : pbc::Json::object(); };
    });
}

// C39 : le seuil natif. Refusé tant que son essai (Dépannage) n'est pas allumé : la question, puis on réessaie.
void Ui::fan_post(int target) {
    pbc::Json b = pbc::Json::object();
    b.set("target", target);
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/fan", b.dump(), [this, step, mu, target, n = hub_serial_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n, target] {
            if (n != hub_serial_ || hub_ != Hub::onion) return;
            if (essai_catch(e, [this, target] { fan_post(target); })) return;
            if (!e.empty()) { toast(e); return; }
            if (j.is_object()) fan_ = j;
            toast(target ? trf("Seuil des ventilateurs : %d °C", target) : std::string(tr("Ventilateurs : réglage d'usine")));
        };
    });
}

std::string Ui::fan_status() const {
    if (!fan_.is_object() || !fan_.has("target")) return tr("non disponible sur ce moteur");
    if (fan_["onionhen"].as_bool()) return tr("onionHEN règle déjà les ventilateurs");
    const std::string why = fan_["why"].as_string();
    std::string s = why == "trial" ? std::string(tr("en essai (Dépannage) : le premier changement demande votre accord"))
                  : why == "hot" ? std::string(tr("arrêté : la console chauffait trop, réglage d'usine remis"))
                  : why == "failed" ? std::string(tr("arrêté : la console a refusé le réglage"))
                  : std::string(tr("réglé par PS5 Center, sans onionHEN"));
    if (fan_["current"].as_int(0)) s += " · " + trf("actuel : %d °C", static_cast<int>(fan_["current"].as_int(0)));
    return s;
}

std::vector<int> Ui::onion_lines() const {
    std::vector<int> v{-1};
    if (onion_["installed"].as_bool()) { for (const int i : onion_rows()) v.push_back(i); v.push_back(1001); }
    else if (onion_["read"].as_bool()) v.push_back(1000);
    return v;
}

// Chaque changement part tout de suite ; refusé tant que l'essai (Dépannage) n'est pas allumé : la question, puis on réessaie.
void Ui::onion_post(const pbc::Json& body) {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/onionhen", body.dump(), [this, step, mu, body, n = hub_serial_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n, body] {
            if (n != hub_serial_ || hub_ != Hub::onion) return;
            if (essai_catch(e, [this, body] { onion_post(body); })) return;  // le refus de la barre en jeu (même réglage Dépannage)
            if (!e.empty()) { toast(e); return; }
            if (j.is_object()) onion_ = j;
            toast(body["restore"].as_bool() ? tr("Réglage d'origine remis : pris en compte au prochain lancement d'onionHEN") : tr("Pris en compte au prochain lancement d'onionHEN"));
        };
    });
}

const pbc::Json& Ui::onion_item(const std::string& id) const {
    static const pbc::Json none;
    for (const auto& x : onion_["settings"].items()) if (x["id"].as_string() == id) return x;
    return none;
}

std::vector<int> Ui::onion_rows() const {
    std::vector<int> r;
    for (int i = 0; i < onion_n; ++i) if (onion_item(onion_show[i].id).is_object()) r.push_back(i);
    return r;
}

std::string Ui::onion_value(const pbc::Json& x) const {
    if (!x.has("value")) return tr("par défaut");
    const std::string v = x["value"].as_string();
    if (x["type"].as_string() == "int") return v + " °C";
    if (const std::string k = onion_keys(v); !k.empty()) return k;
    const char* w = onion_word(v);
    return w ? std::string(tr(w)) : v;
}

void Ui::draw_onion(Surface& s) {
    const int w = 1920 - margin * 2;
    draw_title(s, tr("Réglages d'onionHEN"), hub_loading_ ? tr("Lecture…") : tr("prise en compte au prochain lancement d'onionHEN"));
    if (hub_loading_) { draw_footer(s, {{1, tr("Retour")}}); return; }
    const std::vector<int> lines = onion_lines();
    const int n = static_cast<int>(lines.size());
    hub_sel_ = std::clamp(hub_sel_, 0, n - 1);
    const bool installed = onion_["installed"].as_bool();
    int y = 236;
    if (!onion_["read"].as_bool()) { s.text(font_, margin, y, tr("La console n'a pas répondu à temps : △ pour relire."), app::small, col::warn, w); y += 44; }
    else if (installed && !onion_["toggle_on"].as_bool()) { s.text(font_, margin, y, tr("Réglage en essai (Dépannage) : le premier changement demande votre accord."), app::small, col::warn, w); y += 44; }
    const bool auto_fan = onion_item("cooling.fan_control")["value"].as_string() != "temperature_threshold";
    const int first = std::max(0, hub_sel_ - 7);
    const char* last_rub = "";
    for (int i = first; i < n && y + 64 <= 944; ++i) {
        const int L = lines[static_cast<std::size_t>(i)];
        const char* rub = L == -1 ? onion_show[0].rubric : L < 1000 ? onion_show[L].rubric : "";
        if (L >= 0 && L < 1000 && !*rub) for (int b = L; b >= 0 && !*rub; --b) rub = onion_show[b].rubric;  // la rubrique de cette ligne
        if (*rub && std::string(rub) != last_rub) { s.text(font_, margin, y + 8, tr(rub), app::small, col::accent, w); y += 44; last_rub = rub; if (y + 64 > 944) break; }
        if (L == -1) {  // C39 : le seuil natif, avec ou sans onionHEN
            const bool by_onion = fan_["onionhen"].as_bool();
            const std::int64_t tgt = fan_["target"].as_int(0);
            card(s, margin, y, w, 84, i == hub_sel_, by_onion || !fan_.has("target"));
            s.text(font_, margin + 28, y + 10, tr("Seuil des ventilateurs"), app::body, by_onion ? col::muted : col::text, w - 520);
            s.text(font_, margin + 28, y + 48, fan_status(), app::small, fan_["stopped"].as_bool() ? col::warn : col::muted, w - 56);
            const std::string v = !fan_.has("target") ? std::string(tr("Lecture…")) : tgt ? std::to_string(tgt) + " °C" : std::string(tr("Réglage d'usine"));
            s.text(font_, margin + w - 28 - Surface::measure(v, app::body), y + 10, v, app::body, by_onion ? col::muted : col::text);
            y += 92;
        } else if (L < 1000) {
            const OnionShow& o = onion_show[L];
            const pbc::Json& x = onion_item(o.id);
            const bool dim = std::string(o.id) == "cooling.temperature_threshold_celsius" && auto_fan;
            card(s, margin, y, w, 58, i == hub_sel_, dim);
            s.text(font_, margin + 28, y + 12, std::string(tr(o.label)) + (dim ? " · " + std::string(tr("utilisé au seuil seulement")) : std::string()), app::body, dim ? col::muted : col::text, w - 520);
            const std::string v = onion_value(x);
            s.text(font_, margin + w - 28 - Surface::measure(v, app::body), y + 12, v, app::body, x.has("value") ? col::text : col::muted);
            y += 66;
        } else if (L == 1000) {  // sans onionHEN : on le dit, et la Boutique propose de l'installer
            y += 10;
            para(s, margin, y, tr("onionHEN n'est pas installé sur cette PS5 : ces réglages sont ceux de son fichier config.ini."), app::body, col::text, w, 2);
            y += 90;
            card(s, margin, y, w, 92, i == hub_sel_);
            s.text(font_, margin + 32, y + 16, tr("Chercher onionHEN dans la Boutique"), app::body, col::text, w - 64);
            s.text(font_, margin + 32, y + 56, tr("Rien ne se télécharge sans votre accord."), app::small, col::muted, w - 64);
            y += 100;
        } else {
            y += 10;
            card(s, margin, y, w, 80, i == hub_sel_, !onion_["origin"].as_bool());
            s.text(font_, margin + 28, y + 10, tr("Revenir au réglage d'origine"), app::body, onion_["origin"].as_bool() ? col::text : col::muted, w - 56);
            s.text(font_, margin + 28, y + 46, onion_["origin"].as_bool() ? tr("le fichier d'avant notre premier changement") : tr("rien n'a encore été changé d'ici"), app::small, col::muted, w - 56);
            y += 88;
        }
    }
    const int L = lines[static_cast<std::size_t>(hub_sel_)];
    draw_footer(s, {{0, L == 1000 ? tr("Ouvrir") : L == 1001 ? tr("Revenir") : tr("Changer")}, {-1, L >= 1000 ? std::string() : "← → " + std::string(tr("Valeur"))}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
}

void Ui::input_onion(std::uint32_t k) {
    const std::vector<int> lines = onion_lines();
    const int n = static_cast<int>(lines.size());
    if (k & key::down) { hub_sel_ = std::min(n - 1, hub_sel_ + 1); return; }
    if (k & key::up) { hub_sel_ = std::max(0, hub_sel_ - 1); return; }
    hub_sel_ = std::clamp(hub_sel_, 0, n - 1);
    const int L = lines[static_cast<std::size_t>(hub_sel_)];
    const int dir = (k & key::left) ? -1 : (k & (key::right | key::cross)) ? 1 : 0;
    if (L == 1000) {
        if (k & key::cross) { hub_close(); from_settings_ = false; onion_from_health_ = false; settings_ = false; go_tab(shop); shop_search_ = "onionHEN"; shop_dirty_ = true; shop_sel_ = 0; }
        return;
    }
    if (L == 1001) {
        if (!(k & key::cross)) return;
        if (!onion_["origin"].as_bool()) { toast(tr("rien n'a encore été changé d'ici")); return; }
        open_dialog(tr("Revenir au réglage d'origine ?"), tr("onionHEN reprend le fichier d'avant notre premier changement, à son prochain lancement."),
                    {{tr("Annuler"), nullptr}, {tr("Revenir"), [this] { pbc::Json b = pbc::Json::object(); b.set("restore", true); onion_post(b); }, true}});
        return;
    }
    if (!dir) return;
    if (L == -1) {  // C39 : réglage d'usine (0), puis 60 à 80 °C par 5
        if (!fan_.has("target")) return;
        if (fan_["onionhen"].as_bool()) { toast(tr("onionHEN règle déjà les ventilateurs")); return; }
        constexpr int steps[] = {0, 60, 65, 70, 75, 80};
        const int cur = static_cast<int>(fan_["target"].as_int(0));
        int at = 0;
        for (int i = 0; i < 6; ++i) if (steps[i] <= cur) at = i;
        const int next = steps[std::clamp(steps[at] == cur ? at + dir : dir > 0 ? at + 1 : at, 0, 5)];
        if (next != cur) fan_post(next);
        return;
    }
    const OnionShow& o = onion_show[L];
    const pbc::Json& x = onion_item(o.id);
    const std::string t = x["type"].as_string(), v = x["value"].as_string();
    std::string next;
    if (t == "bool") next = v == "false" ? "true" : "false";
    else if (t == "int") {
        const int cur = v.empty() ? 70 : std::atoi(v.c_str());
        next = std::to_string(dir > 0 ? onion_steps[4] : onion_steps[0]);
        if (dir > 0) { for (const int st : onion_steps) if (st > cur) { next = std::to_string(st); break; } }
        else for (int i = 4; i >= 0; --i) if (onion_steps[i] < cur) { next = std::to_string(onion_steps[i]); break; }
    } else {
        const auto& c = x["choices"];
        const int m = static_cast<int>(c.size());
        if (!m) return;
        int at = -1;
        for (int i = 0; i < m; ++i) if (c[static_cast<std::size_t>(i)].as_string() == v) at = i;
        next = c[static_cast<std::size_t>(((at < 0 ? (dir > 0 ? -1 : 0) : at) + dir + m) % m)].as_string();
    }
    if (next == v) return;
    pbc::Json set = pbc::Json::object(), b = pbc::Json::object();
    set.set(o.id, next);
    b.set("set", set);
    onion_post(b);
}

void Ui::draw_gallery(Surface& s) {
    const int n = static_cast<int>(gal_items_.size());
    hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, n - 1));
    if (gal_view_ && n) {
        const pbc::Json& x = gal_items_[static_cast<std::size_t>(hub_sel_)];
        s.rect(0, 0, app::screen_w, app::screen_h, rgb(0, 0, 0));
        // C28 : l'image en grand (le moteur la réduit à 1280, centrée dans un carré), étirée sur l'écran en 16:9 ; la
        // précédente et la suivante sont demandées une fois celle-ci arrivée (jamais avant elle).
        const app::Image img = view_.get("galv:" + x["id"].as_string());
        if (img.valid()) s.image(img, 0, (app::screen_h - app::screen_w) / 2, app::screen_w, app::screen_w, 0);  // 29/11 : une seule image gardée
        else s.text(font_, margin, 500, view_.no_memory() ? tr("Pas assez de mémoire pour l'image en grand.") : tr("Lecture…"), app::body, rgb(220, 220, 230));
        if (gal_crop_ && x["kind"].as_string() != "video") { draw_gal_crop(s); return; }  // 30/11 : Recadrer
        if (gal_trim_ && x["kind"].as_string() == "video") { draw_gal_trim(s); return; }  // 3.2.65 : Couper
        if (x["kind"].as_string() == "video") {  // un clip : la vignette de la console ; la vidéo se regarde sur le web
            s.rect(margin, 40, 560, 64, rgb(10, 8, 24, 220), 32);
            s.text(font_, margin + 28, 52, tr("clip · se regarde sur le web"), app::body, rgb(255, 255, 255), 520);
        }
        s.rect(0, 1000, app::screen_w, 80, rgb(0, 0, 0, 200));
        s.text(font_, margin, 1020, (x["game"].as_string().empty() ? x["name"].as_string() : x["game"].as_string()) + " · " + ago(x["at"].as_int()) + " · " + size_text(static_cast<std::uint64_t>(x["size"].as_number())) + " · " + std::to_string(hub_sel_ + 1) + " / " + std::to_string(gal_info_["total"].as_int()), app::small, rgb(230, 230, 240), 1200);
        const std::string t = "OPTIONS " + std::string(tr("Copier ou éditer…"));  // dans la visionneuse : copier celle-ci, ou l'éditer (30/11)
        keyed_text(s, app::screen_w - margin - keyed_text(s, 0, 1020, t, rgb(230, 230, 240), false), 1020, t, rgb(230, 230, 240));
        return;
    }
    const char* const kinds[] = {N_("Tout"), N_("Photos"), N_("Clips")};
    draw_title(s, tr("Galerie"), hub_loading_ && !n ? std::string(tr("Lecture…")) : trf("photos : %d · clips : %d", static_cast<int>(gal_info_["photos"].as_int()), static_cast<int>(gal_info_["videos"].as_int())) + " · " + size_text(static_cast<std::uint64_t>(gal_info_["bytes"].as_number()))
                                    + (gal_info_["no_preview"]["count"].as_int() ? " · " + trf("%d sans aperçu", static_cast<int>(gal_info_["no_preview"]["count"].as_int())) : std::string()));  // 29/11
    s.text(font_, margin, 222, (gal_src_ ? std::string(tr("Mes copies")) + " · " : std::string()) + tr(kinds[gal_kind_]) + (gal_title_name_.empty() ? std::string() : " · " + gal_title_name_) + (gal_marked_.empty() ? std::string() : " · " + trf("cochés : %d", static_cast<int>(gal_marked_.size()))), app::small, col::light);
    const std::string keys = "R2 " + std::string(tr("Photos ou clips"));
    keyed_text(s, 1920 - margin - keyed_text(s, 0, 222, keys, col::muted, false), 222, keys, col::muted);
    if (!hub_loading_ && !n) s.text(font_, margin, 300, gal_info_["off"].as_bool() ? tr("Lecture de la galerie en essai, désactivée : ✕ pour l'activer.") : gal_src_ ? tr("Aucune copie ici : « Copier vers… » et « Recadrer » en créent dans « Captures PS5 ».") : !gal_info_["present"].as_bool(true) ? tr("Aucune capture sur cette PS5 : le dossier des captures n'existe pas encore (rien n'a été capturé, ou console réinitialisée).") : tr("Aucune capture ici."), app::body, col::muted, 1920 - 2 * margin);  // 0.6.14 : la raison
    constexpr int sz = grid_tile, pitch = sz + 74;
    const int top = std::max(0, hub_sel_ / grid_cols - 1);
    for (int i = top * grid_cols; i < n && i < (top + 2) * grid_cols; ++i) {
        const pbc::Json& g = gal_items_[static_cast<std::size_t>(i)];
        const int x = margin + (i % grid_cols) * (sz + grid_gap), y = 262 + (i / grid_cols - top) * pitch;
        if (i == hub_sel_) s.outline(x - 5, y - 5, sz + 10, sz + 10, col::accent, 20, 5);
        const std::string id = g["id"].as_string();
        game_cover(s, x, y, sz, "gal:" + id, g["game"].as_string().empty() ? g["name"].as_string() : g["game"].as_string());
        if (g["kind"].as_string() == "video") {  // 29/11 : une icône de lecture et la durée, même sans vignette
            const std::int64_t d = g["duration"].as_int(0);
            const std::string badge = d > 0 ? std::string(tr("clip")) + " · " + std::to_string(d / 60) + ":" + (d % 60 < 10 ? "0" : "") + std::to_string(d % 60) : std::string(tr("clip"));
            const int bw = Surface::measure(badge, app::small) + 32;
            s.rect(x + 12, y + 12, bw, 34, rgb(10, 8, 24, 225), 17);
            s.text(font_, x + 26, y + 15, badge, app::small, rgb(255, 255, 255), bw - 20);
            s.rect(x + sz / 2 - 36, y + sz / 2 - 36, 72, 72, rgb(10, 8, 24, 190), 36);
            s.text(font_, x + sz / 2 - 13, y + sz / 2 - 22, "▶", app::body, rgb(255, 255, 255));
        }
        if (std::find(gal_marked_.begin(), gal_marked_.end(), id) != gal_marked_.end()) { s.rect(x + sz - 48, y + 12, 36, 36, col::accent, 18); s.text(font_, x + sz - 41, y + 14, "✓", app::body, rgb(20, 10, 46)); }
        s.text(font_, x, y + sz + 6, g["game"].as_string().empty() ? g["name"].as_string() : g["game"].as_string(), app::small, col::text, sz);
        s.text(font_, x, y + sz + 36, ago(g["at"].as_int()), app::small, col::muted, sz);
    }
    draw_footer(s, {{gal_items_.empty() ? -1 : 0, gal_items_.empty() ? "" : tr("Voir")}, {3, tr("Actualiser")}, {2, hub_next_name()}, {-1, gal_items_.empty() ? std::string() : "L2 " + std::string(tr("Cocher"))}, {-1, "OPTIONS " + std::string(tr("Copier, éditer ou choisir un jeu…"))}, {1, tr("Retour")}});
}

namespace {
std::string title_match(const std::string& s) {  // minuscules sans accents, sans ™ ®, sans ponctuation ni espaces
    std::string f = folded(s), out;
    for (std::size_t i = 0; i < f.size(); ++i) {
        const auto u = static_cast<unsigned char>(f[i]);
        if (u == 0xE2 && i + 2 < f.size() && static_cast<unsigned char>(f[i + 1]) == 0x84 && static_cast<unsigned char>(f[i + 2]) == 0xA2) { i += 2; continue; }  // ™
        if (u == 0xC2 && i + 1 < f.size() && static_cast<unsigned char>(f[i + 1]) == 0xAE) { ++i; continue; }  // ®
        if (u == 0xE2 && i + 2 < f.size() && static_cast<unsigned char>(f[i + 1]) == 0x80) { i += 2; continue; }  // ’ “ ” – — … (ponctuation, comme le web)
        if (u < 0x80 && !std::isalnum(u)) continue;
        out += f[i];
    }
    return out;
}
}  // namespace

std::string Ui::trp_game_tid(const std::string& title) {
    const std::size_t sig = snap_->games.size() * 7919 + snap_->week_top.size() * 131 + hub_serial_;
    if (sig != trp_tid_sig_) { trp_tid_cache_.clear(); trp_tid_sig_ = sig; }
    if (const auto it = trp_tid_cache_.find(title); it != trp_tid_cache_.end()) return it->second;
    const std::string want = title_match(title);
    std::string tid;
    if (!want.empty()) {
        for (const auto& g : snap_->games) if (!g.tid.empty() && title_match(g.title) == want) { tid = g.tid; break; }
        if (tid.empty()) for (const auto& [who, d] : hub_data_) for (const auto& p : d["players"].items()) for (const auto& r : p["recent"].items())
            if (tid.empty() && !r["title_id"].as_string().empty() && title_match(r["name"].as_string()) == want) tid = r["title_id"].as_string();
        if (tid.empty()) for (const auto& w : snap_->week_top) if (!w.tid.empty() && title_match(w.name) == want) { tid = w.tid; break; }
    }
    trp_tid_cache_[title] = tid;
    return tid;
}

void Ui::draw_trophies(Surface& s) {
    const int w = 1920 - margin * 2;
    if (!trp_set_.empty()) {
        const pbc::Json& list = trp_list_["trophies"];
        const int n = static_cast<int>(trp_show_.size());
        const char* const filters[] = {N_("Tous"), N_("Gagnés"), N_("À gagner")};
        int got = 0;
        for (const auto& t : list.items()) got += t["earned"].as_bool();
        draw_title(s, trp_title_, std::to_string(got) + " / " + std::to_string(list.size()));
        s.text(font_, margin, 222, std::string(tr(filters[trp_filter_])) + " · " + std::to_string(n), app::small, col::light);
        hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, n - 1));
        int y = 268;
        for (int i = std::max(0, hub_sel_ - 5); i < n && y + 92 <= 944; ++i) {
            const pbc::Json& t = list[static_cast<std::size_t>(trp_show_[static_cast<std::size_t>(i)])];
            const bool on = t["earned"].as_bool(), secret = !on && t["hidden"].as_bool();
            const std::string g = t["grade"].as_string();
            card(s, margin, y, w, 92, i == hub_sel_, !on);
            s.rect(margin + 24, y + 34, 24, 24, on ? trophy_color(g) : rgb(255, 255, 255, 30), 12);
            if (on && trp_peer_.empty()) game_cover(s, margin + 64, y + 12, 68, "trp:" + trp_set_ + "/" + std::to_string(t["id"].as_int()), t["name"].as_string());
            s.text(font_, margin + 152, y + 12, secret ? std::string(tr("Trophée caché")) : t["name"].as_string(), app::body, on ? col::text : col::muted, 1060);
            s.text(font_, margin + 152, y + 54, secret ? std::string() : t["detail"].as_string(), app::small, col::muted, 1120);
            pill(s, margin + w - 28, y + 46, on ? (t["at"].as_int() ? ago(t["at"].as_int()) : std::string(tr("gagné"))) : std::string(trophy_grade(g)), on ? col::ok : col::muted);
            y += 104;
        }
        if (!n) s.text(font_, margin, 280, tr("Rien ici."), app::body, col::muted);
        draw_footer(s, {{-1, "R2 " + std::string(tr("Filtrer"))}, {2, hub_next_name()}, {1, tr("Retour")}});
        return;
    }
    const char* const sorts[] = {N_("Derniers gagnés"), N_("Progression"), N_("A à Z"), N_("Presque finis")};
    draw_title(s, tr("Trophées"), hub_loading_ ? tr("Lecture…") : tr("PS5 seulement, en lecture ; les trophées PS4 sont chiffrés"));
    const int n = static_cast<int>(trp_rows_.size());
    hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, n - 1));
    // Le total du joueur choisi (sur la première PS5 où il en a), ou de tous.
    if (!hub_loading_ && n) {
        int earned = 0, done = 0;
        pbc::Json grades = pbc::Json::object();
        for (const auto& [who, d] : hub_data_)
            for (const auto& p : d["players"].items()) {
                if (!trp_player_.empty() && p["name"].as_string() != trp_player_) continue;
                earned += static_cast<int>(p["earned"].as_int(0)); done += static_cast<int>(p["complete"].as_int(0));
                for (const char* g : {"P", "G", "S", "B"}) grades.set(g, grades[g].as_int(0) + p["grades"][g].as_int(0));
            }
        const std::string l = (trp_player_.empty() ? std::string(tr("Tous les joueurs")) : trp_player_) + (trp_query_.empty() ? std::string() : " · « " + trp_query_ + " »") + " · " + tr(sorts[trp_sort_]) + " · " + trf("trophées : %d · jeux finis : %d", earned, done);
        draw_grades(s, margin + s.text(font_, margin, 222, l, app::small, col::light, 1200) + 40, 222, grades);
    }
    int at = 0, y = 268;
    if (!hub_loading_ && n && !trp_player_.empty()) {  // son dernier trophée, toutes ses PS5 confondues
        const pbc::Json* best = nullptr;
        std::string where;
        for (const auto& [who, d] : hub_data_)
            for (const auto& p : d["players"].items()) {
                if (p["name"].as_string() != trp_player_) continue;
                for (const auto& t : p["recent"].items()) if (!best || t["at"].as_int() > (*best)["at"].as_int()) { best = &t; where = who; }
            }
        if (best) {
            s.text(font_, margin, 262, trf("Dernier trophée : %s (%s, %s) · %s", (*best)["name"].as_string().c_str(), (*best)["title"].as_string().c_str(), where.c_str(), ago((*best)["at"].as_int()).c_str()), app::small, col::muted, 1920 - margin * 2);
            y = 306;
        }
    }
    const int first = std::max(0, hub_sel_ - 3);
    for (; at < n; ++at) {
        if (at < first || y + 118 > 944) continue;
        const auto [c, i] = trp_rows_[static_cast<std::size_t>(at)];
        const pbc::Json& x = hub_data_[c].second["sets"][i];
        card(s, margin, y, w, 118, at == hub_sel_, !x["readable"].as_bool());
        {   // 29/11 : la jaquette du jeu (comme Jeux et l'Accueil), sinon l'icône du lot de trophées (cette PS5), sinon ses initiales
            const std::string gt = trp_game_tid(x["title"].as_string());
            game_cover(s, margin + 20, y + 23, 72, !gt.empty() ? gt : "trp:" + (hub_peers_[c].empty() ? x["id"].as_string() : std::string()), x["title"].as_string());
        }
        s.text(font_, margin + 116, y + 18, x["title"].as_string().empty() ? x["id"].as_string() : x["title"].as_string(), app::body, col::text, 620);
        s.text(font_, margin + 116, y + 66, hub_data_[c].first, app::small, col::light, 620);
        if (!x["readable"].as_bool()) { s.text(font_, margin + 800, y + 40, tr("illisible (format inconnu)"), app::small, col::warn, 600); y += 130; continue; }
        int py = y + 14, shown = 0;
        const double total = std::max<double>(1, x["total"].as_number());
        for (const auto& pl : x["players"].items()) {
            if ((!trp_player_.empty() && pl["name"].as_string() != trp_player_) || shown++ == 3) continue;
            const int got = static_cast<int>(pl["earned"].as_int(0));
            s.text(font_, margin + 780, py, pl["name"].as_string(), app::small, col::text, 200);
            if (!pl["readable"].as_bool()) s.text(font_, margin + 1000, py, tr("illisible (format inconnu)"), app::small, col::warn, 420);
            else {
                s.rect(margin + 1000, py + 12, 280, 10, rgb(255, 255, 255, 26), 5);
                if (got) s.rect(margin + 1000, py + 12, std::max(8, static_cast<int>(280 * std::min(1.0, got / total))), 10, col::accent, 5);
                s.text(font_, margin + 1296, py, std::to_string(got) + " / " + std::to_string(x["total"].as_int()), app::small, col::muted, 100);
                draw_grades(s, margin + 1400, py, pl["grades"]);
            }
            py += 34;
        }
        y += 130;
    }
    if (!hub_loading_ && !n) {
        bool any_present = false;  // 0.6.14 : une console sans dossier de trophées (remise en service) : on dit pourquoi
        for (const auto& [who, d] : hub_data_) any_present = any_present || d["present"].as_bool(true);
        s.text(font_, margin, 300, !trp_query_.empty() ? std::string(tr("Rien ici.")) : !hub_data_.empty() && hub_data_[0].second["off"].as_bool() ? std::string(tr("Lecture des trophées en essai, désactivée : ✕ pour l'activer."))
                                   : !any_present ? std::string(tr("Aucun trophée lu : pas encore de dossier de trophées sur cette PS5 (aucun trophée gagné, ou console réinitialisée).")) : std::string(tr("Aucun trophée PS5 lu sur ces consoles.")), app::body, col::muted, 1920 - 2 * margin);
    }
    draw_footer(s, {{n ? 0 : -1, n ? tr("Voir la liste") : ""}, {-1, "L2 " + std::string(tr("Joueur"))}, {-1, "R2 " + std::string(tr("Trier"))}, {-1, "OPTIONS " + std::string(tr("Rechercher un jeu"))}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
}

void Ui::draw_tasks(Surface& s) {
    const int w = 1920 - margin * 2, n = static_cast<int>(tsk_rows_.size());
    int live = 0;
    for (const auto& r : tsk_all_) { const std::string st = r.t["state"].as_string(); live += st == "running" || st == "queued" || st == "paused"; }
    draw_title(s, tr("Tâches"), hub_loading_ ? std::string(tr("Lecture…")) : trf("en cours ou en attente : %d · toutes vos PS5", live));
    {   // les filtres : L2 une PS5, R2 un état
        const char* const states[] = {N_("Tout"), N_("En cours"), N_("Échecs"), N_("Finies")};
        const std::string who = tsk_ps5_ >= 0 && tsk_ps5_ < static_cast<int>(hub_data_.size()) ? hub_data_[static_cast<std::size_t>(tsk_ps5_)].first : std::string(tr("Toutes les PS5"));
        s.text(font_, margin, 222, who + " · " + tr(states[tsk_state_]) + " · " + std::to_string(n), app::small, col::light, 1200);
    }
    hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, n - 1));
    int y = 268;
    for (int i = std::max(0, hub_sel_ - 5); i < n && y + 100 <= 944; ++i) {
        const TaskRow& r = tsk_rows_[static_cast<std::size_t>(i)];
        const std::string st = r.t["state"].as_string(), kind = r.t["type"].as_string();
        const bool on = st == "running" || st == "queued" || st == "paused";
        card(s, margin, y, w, 100, i == hub_sel_, !on && st != "failed");
        const char* k = event_kind(kind);
        s.text(font_, margin + 28, y + 12, r.t["title"].as_string().empty() ? std::string(k ? tr(k) : kind.c_str()) : r.t["title"].as_string(), app::body, col::text, 1000);
        std::string line = hub_data_[r.c].first + (k ? " · " + std::string(tr(k)) : std::string());
        const std::int64_t at = on ? r.t["created"].as_int() : r.t["finished"].as_int();
        if (at) line += " · " + ago(at);
        if (st == "failed" && !r.t["error"].as_string().empty()) line += " · " + r.t["error"].as_string();
        s.text(font_, margin + 28, y + 56, line, app::small, st == "failed" ? col::warn : col::muted, 1180);
        const double pct = r.t["pct"].as_number();
        if (st == "running" && pct >= 0) {
            s.rect(margin + 1260, y + 44, 220, 10, rgb(255, 255, 255, 26), 5);
            s.rect(margin + 1260, y + 44, std::max(8, static_cast<int>(220 * std::min(100.0, pct) / 100)), 10, col::accent, 5);
        }
        const std::string pl = st == "running" ? (pct >= 0 ? std::to_string(static_cast<int>(pct)) + " %" : std::string(tr("en cours"))) : st == "queued" ? std::string(tr("en attente")) : st == "paused" ? std::string(tr("en pause"))
                              : st == "done" ? std::string(tr("fini")) : st == "cancelled" ? std::string(tr("annulée")) : std::string(tr("échec"));
        pill(s, margin + w - 28, y + 50, pl, st == "done" ? col::ok : st == "failed" ? col::warn : on ? col::accent : col::light);
        y += 112;
    }
    if (!hub_loading_ && !n) s.text(font_, margin, 280, tsk_all_.empty() ? tr("Aucune tâche depuis 7 jours.") : tr("Rien ici."), app::body, col::muted);
    bool stop = false;
    if (hub_sel_ < n) { const std::string st = tsk_rows_[static_cast<std::size_t>(hub_sel_)].t["state"].as_string(); stop = st == "running" || st == "queued" || st == "paused"; }
    draw_footer(s, {{stop ? 0 : -1, stop ? tr("Arrêter…") : ""}, {-1, "L2 " + std::string(tr("PS5"))}, {-1, "R2 " + std::string(tr("Filtrer"))}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
}

// Notifications : les lignes montrées (toutes, ou les alertes graves seulement : disque plein, tâche échouée, chaleur).
std::vector<int> Ui::notice_rows() const {
    std::vector<int> r;
    const pbc::Json& items = hub_json_["items"];
    for (int i = 0; i < static_cast<int>(items.size()); ++i) if (!ntc_grave_ || items[static_cast<std::size_t>(i)]["grave"].as_bool()) r.push_back(i);
    return r;
}

void Ui::draw_notices(Surface& s) {
    const int w = 1920 - margin * 2;
    const pbc::Json& ru = hub_json_["rules"];
    std::string sub = ru["silent"].as_bool() ? std::string(tr("silencieux")) : ru["quiet"].as_bool() ? trf("calme de %d h à %d h", static_cast<int>(ru["from"].as_int()), static_cast<int>(ru["to"].as_int())) : std::string(tr("tout est montré"));
    if (!ru["in_game"].as_bool(true)) sub += " · " + std::string(tr("rien pendant une partie"));
    if (ntc_grave_) sub += " · " + std::string(tr("graves seulement"));
    draw_title(s, tr("Notifications"), hub_loading_ ? std::string(tr("Lecture…")) : sub);
    const pbc::Json& items = hub_json_["items"];
    const auto rows = notice_rows();
    const int n = static_cast<int>(rows.size());
    hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, n - 1));
    int y = 236;
    for (int i = std::max(0, hub_sel_ - 5); i < n && y + 92 <= 944; ++i) {
        const pbc::Json& x = items[static_cast<std::size_t>(rows[static_cast<std::size_t>(i)])];
        card(s, margin, y, w, 92, i == hub_sel_, !x["shown"].as_bool());
        if (!x["read"].as_bool()) s.rect(margin + 10, y + 38, 10, 10, col::accent, 5);  // 1/12 : pas encore vue
        s.text(font_, margin + 28, y + 12, x["title"].as_string(), app::body, x["read"].as_bool() ? col::light : col::text, 1250);
        s.text(font_, margin + 28, y + 54, x["detail"].as_string(), app::small, col::muted, 1250);
        const std::string at = ago(x["at"].as_int()), why = x["why"].as_string();
        s.text(font_, margin + w - 28 - Surface::measure(at, app::small), y + 14, at, app::small, col::muted);
        if (!why.empty()) { const std::string q = why == "silent" ? tr("tue : silencieux") : why == "quiet" ? tr("tue : heures calmes") : tr("tue : partie en cours"); s.text(font_, margin + w - 28 - Surface::measure(q, app::small), y + 54, q, app::small, col::warn); }
        else if (x["grave"].as_bool()) { const std::string q = tr("alerte grave"); s.text(font_, margin + w - 28 - Surface::measure(q, app::small), y + 54, q, app::small, col::bad); }
        y += 104;
    }
    if (!hub_loading_ && !n) s.text(font_, margin, 260, ntc_grave_ ? tr("Aucune alerte grave.") : tr("Aucune notification."), app::body, col::muted);
    draw_footer(s, {{-1, n ? std::string(tr("✕ Vue ou effacer · ≡ Réglages et actions")) : "OPTIONS " + std::string(tr("Actions"))}, {3, tr("Actualiser")}, {-1, "L2 " + std::string(ntc_grave_ ? tr("Toutes") : tr("Graves seulement"))}, {2, hub_next_name()}, {1, tr("Retour")}});
}

// ---- C18 : la Soirée jeu -----------------------------------------------------------------------------------------
namespace {
// Une PS5 pour ce jeu : ce qui est dit sous son nom, et si elle peut lancer (prête).
std::string night_line(const pbc::Json& c, const std::string& tid, bool& ready) {
    ready = false;
    if (!c["online"].as_bool()) return tr("En repos ou éteinte : allumez-la (pas de réveil à distance pour l'instant)");
    if (!c["error"].as_string().empty()) return c["error"].as_string();
    if (!c["installed"].as_bool()) {
        const std::int64_t need = c["size"].as_int(0), free = c["free"].as_int(-1);
        std::string t = trf("Pas installé : Jeux › Mettre aussi sur… (%s, %s libres)", size_text(static_cast<std::uint64_t>(std::max<std::int64_t>(0, need))).c_str(), free < 0 ? "?" : size_text(static_cast<std::uint64_t>(free)).c_str());
        if (free >= 0 && need > free) t += " · " + std::string(tr("pas assez de place"));
        return t;
    }
    const std::string run = c["running"].as_string();
    if (run == tid) return tr("Le jeu est déjà ouvert");
    if (!run.empty()) return tr("Un jeu est ouvert : fermez-le d'abord");
    if (c["copying"].as_bool()) return c["busy_what"].as_string().empty() ? std::string(tr("Une copie est en cours")) : trf("%s est en cours pour ce jeu", tr(c["busy_what"].as_string().c_str()));  // 29/11 : une tâche de CE jeu seulement
    if (!c["launch_on"].as_bool()) return tr("Lancer est en essai, désactivé sur cette PS5");
    ready = true;
    std::string t = c["version"].as_string().empty() ? std::string(tr("Prête")) : trf("Prête · version %s", c["version"].as_string().c_str());
    if (c["update_newer"].as_bool()) t += " · " + trf("mise à jour %s dans la bibliothèque : à installer d'abord", c["lib_update"].as_string().c_str());
    return t;
}
}  // namespace

void Ui::draw_night(Surface& s) {
    const int w = 1920 - margin * 2, lw = 1180, rx = margin + lw + 60, rw = 1920 - margin - rx;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    const pbc::Json& act = hub_json_["active"];
    if (act.is_object()) {  // la soirée en cours : le récap
        draw_title(s, tr("Soirée jeu"), trf("%s · commencée il y a %s", act["name"].as_string().c_str(), minutes_text((now - act["at"].as_int(now)) / 60).c_str()));
        int y = 236;
        s.text(font_, margin, y, tr("PAR PS5"), app::small, col::light);
        y += 44;
        for (const auto& c : act["per_console"].items()) {
            if (y + 84 > 944) break;
            card(s, margin, y, lw, 84, false);
            s.text(font_, margin + 28, y + 22, c["name"].as_string(), app::body, col::text, lw - 360);
            const bool unread = c["unread"].as_bool();
            pill(s, margin + lw - 24, y + 42, unread ? std::string(tr("pas lue")) : minutes_text(c["seconds"].as_int(0) / 60), unread ? col::warn : col::ok);
            y += 94;
        }
        int yr = 236;
        s.text(font_, rx, yr, tr("PAR JOUEUR"), app::small, col::light);
        yr += 44;
        for (const auto& p : act["per_player"].items()) {
            if (yr + 56 > 944) break;
            const std::string who = p["name"].as_string().empty() ? std::string(tr("Joueur inconnu")) : p["name"].as_string();
            const std::string m = minutes_text(p["seconds"].as_int(0) / 60);
            s.text(font_, rx, yr, who, app::body, col::text, rw - 200);
            s.text(font_, rx + rw - Surface::measure(m, app::body), yr, m, app::body, col::muted);
            yr += 56;
        }
        if (!act["per_player"].size()) para(s, rx, yr, tr("Les parties apparaissent ici dès qu'elles sont relevées (une fois par minute)."), app::small, col::muted, rw, 3);
        draw_footer(s, {{0, tr("Terminer la soirée…")}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
        return;
    }
    if (night_tid_.empty() && night_list_.empty() && snap_->games_loaded && !snap_->games.empty()) {  // les jeux sont arrivés après l'ouverture
        for (const auto& g : snap_->games) if (!g.app && !g.tid.empty() && !g.where.empty()) night_list_.push_back({g.tid, g.title, static_cast<int>(g.where.size())});
        std::sort(night_list_.begin(), night_list_.end(), [](const NightGame& a, const NightGame& b) { return a.consoles != b.consoles ? a.consoles > b.consoles : a.title < b.title; });
    }
    if (night_tid_.empty()) {  // choisir le jeu ; à droite, les soirées passées
        draw_title(s, tr("Soirée jeu"), hub_loading_ ? std::string(tr("Lecture…")) : std::string(tr("Choisissez le jeu de la soirée")));
        const int n = static_cast<int>(night_list_.size());
        hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, n - 1));
        int y = 236;
        for (int i = std::max(0, hub_sel_ - 6); i < n && y + 84 <= 944; ++i) {
            const NightGame& g = night_list_[static_cast<std::size_t>(i)];
            card(s, margin, y, lw, 84, i == hub_sel_);
            if (snap_->covers) game_cover(s, margin + 14, y + 10, 64, g.tid, g.title);
            s.text(font_, margin + 100, y + 8, g.title, app::body, col::text, lw - 140);
            s.text(font_, margin + 100, y + 46, trf("%s · sur %d PS5", g.tid.c_str(), g.consoles), app::small, col::muted, lw - 140);
            y += 94;
        }
        if (!n) s.text(font_, margin, 260, snap_->games_loaded ? tr("Aucun jeu connu sur vos PS5.") : tr("Lecture…"), app::body, col::muted);
        int yr = 236;
        s.text(font_, rx, yr, tr("SOIRÉES PASSÉES"), app::small, col::light);
        yr += 44;
        for (const auto& p : hub_json_["past"].items()) {
            if (yr + 84 > 944) break;
            s.text(font_, rx, yr, p["name"].as_string().empty() ? p["title_id"].as_string() : p["name"].as_string(), app::body, col::text, rw);
            s.text(font_, rx, yr + 38, ago(p["at"].as_int()) + " · " + minutes_text(p["seconds"].as_int(0) / 60), app::small, col::muted, rw);
            yr += 90;
        }
        if (!hub_loading_ && !hub_json_["past"].size()) para(s, rx, yr, tr("Aucune soirée pour l'instant."), app::small, col::muted, rw, 2);
        draw_footer(s, {{0, tr("Choisir")}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
        return;
    }
    // Préparer : une ligne par PS5, puis « Lancer partout ».
    const pbc::Json& cs = night_prep_["consoles"];
    const int n = static_cast<int>(cs.size());
    int on = 0;
    for (const auto& c : cs.items()) { bool r = false; (void)night_line(c, night_tid_, r); on += r && !night_off_.count(c["instance"].as_string()) ? 1 : 0; }
    draw_title(s, trf("Soirée : %s", night_game_.c_str()), hub_loading_ ? std::string(tr("Lecture…")) : trf("%d PS5 prêtes et cochées", on));
    hub_sel_ = std::clamp(hub_sel_, 0, n);
    int y = 236;
    for (int i = std::max(0, hub_sel_ - 5); i < n && y + 100 <= 860; ++i) {
        const pbc::Json& c = cs[static_cast<std::size_t>(i)];
        bool ready = false;
        const std::string line = night_line(c, night_tid_, ready);
        const bool checked = ready && !night_off_.count(c["instance"].as_string());
        card(s, margin, y, w, 100, i == hub_sel_, !ready);
        s.rect(margin + 28, y + 34, 32, 32, checked ? col::ok : col::light, 8);
        s.text(font_, margin + 84, y + 12, c["name"].as_string(), app::body, col::text, w - 140);
        s.text(font_, margin + 84, y + 56, line, app::small, ready ? col::muted : col::warn, w - 140);
        y += 110;
    }
    if (!hub_loading_ && !n) s.text(font_, margin, y + 8, hub_error_.empty() ? std::string(tr("Lecture…")) : hub_error_, app::body, col::muted);
    card(s, margin, y, w, 84, hub_sel_ == n);
    s.text(font_, margin + 28, y + 22, trf("Lancer « %s » sur %d PS5…", night_game_.c_str(), on), app::body, on ? col::text : col::muted, w - 56);
    draw_footer(s, {{0, hub_sel_ < n ? tr("Cocher ou décocher") : tr("Lancer partout…")}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
}

void Ui::input_night(std::uint32_t k) {
    if (hub_json_["active"].is_object()) {
        if (k & key::cross)
            open_dialog(tr("Terminer la soirée ?"), tr("Le récap est figé et gardé avec les 5 dernières soirées. Les jeux restent ouverts."),
                        {{tr("Annuler"), nullptr}, {tr("Terminer"), [this] { run("POST", "/api/v2/night/end", "{}", tr("Soirée terminée : récap gardé")); hub_due_ = now_ + 1500; }}});
        return;
    }
    if (night_tid_.empty()) {
        const int n = static_cast<int>(night_list_.size());
        if (k & key::down) hub_sel_ = std::min(std::max(0, n - 1), hub_sel_ + 1);
        if (k & key::up) hub_sel_ = std::max(0, hub_sel_ - 1);
        if ((k & key::cross) && hub_sel_ < n) {
            const NightGame& g = night_list_[static_cast<std::size_t>(hub_sel_)];
            night_tid_ = g.tid; night_game_ = g.title; night_off_.clear();
            hub_open(Hub::night);
        }
        return;
    }
    const pbc::Json& cs = night_prep_["consoles"];
    const int n = static_cast<int>(cs.size());
    if (k & key::down) hub_sel_ = std::min(n, hub_sel_ + 1);
    if (k & key::up) hub_sel_ = std::max(0, hub_sel_ - 1);
    if (!(k & key::cross)) return;
    if (hub_sel_ >= n) { night_launch(); return; }
    const pbc::Json& c = cs[static_cast<std::size_t>(hub_sel_)];
    bool ready = false;
    const std::string line = night_line(c, night_tid_, ready);
    if (!ready) { toast(line); return; }
    const std::string id = c["instance"].as_string();
    if (!night_off_.erase(id)) night_off_.insert(id);
}

// « Lancer partout » : le lancement existant sur chaque PS5 cochée et prête ; « Annuler » d'abord ; jamais tout seul.
void Ui::night_launch() {
    pbc::Json ids = pbc::Json::array();
    for (const auto& c : night_prep_["consoles"].items()) {
        bool ready = false;
        (void)night_line(c, night_tid_, ready);
        if (ready && !night_off_.count(c["instance"].as_string())) ids.push(c["instance"].as_string());
    }
    const int n = static_cast<int>(ids.size());
    if (!n) { toast(tr("Aucune PS5 prête et cochée")); return; }
    pbc::Json b = pbc::Json::object();
    b.set("title_id", night_tid_); b.set("name", night_game_); b.set("consoles", ids);
    const std::string body = b.dump(), game = night_game_;
    open_dialog(trf("Lancer « %s » sur %d PS5 ?", game.c_str(), n), tr("Le jeu se lance sur chaque PS5 cochée. Jamais pendant une partie."),
                {{tr("Annuler"), nullptr}, {tr("Lancer partout"), [this, body, game, n] { run("POST", "/api/v2/night/start", body, trf("« %s » se lance sur %d PS5…", game.c_str(), n)); hub_due_ = now_ + 6000; }}});
}

void Ui::draw_help(Surface& s) {
    const int lw = 1180;
    draw_title(s, help_essais_ ? tr("Fonctions en essai") : tr("Dépannage"), hub_loading_ ? tr("Lecture…") : help_essais_ ? tr("réglées pour cette PS5 ; chacune aussi à côté de sa fonction") : "");
    const pbc::Json& checks = hub_json_["checks"];
    const int n = static_cast<int>(checks.size());
    hub_sel_ = std::clamp(hub_sel_, 0, help_essais_ ? kEssaiCount - 1 : n);  // les vérifications, puis « Fonctions en essai »
    int y = 236;
    auto row = [&](int i, const std::string& what, const std::string& detail, const char* state, std::uint32_t c) {
        if (i < std::max(0, hub_sel_ - 6) || y + 84 > 944) return;
        card(s, margin, y, lw, 84, i == hub_sel_);
        s.text(font_, margin + 28, y + 10, what, app::body, col::text, lw - 320);
        s.text(font_, margin + 28, y + 48, detail, app::small, col::muted, lw - 320);
        pill(s, margin + lw - 24, y + 42, state, c);
        y += 94;
    };
    for (int i = 0; i < n && !help_essais_; ++i) {
        const pbc::Json& x = checks[static_cast<std::size_t>(i)];
        const std::string k = x["key"].as_string(), v = x["what"].as_string(), st = x["state"].as_string();
        const char* what = k == "engine" ? tr("Moteur") : k == "update" ? tr("Mises à jour") : k == "disk" ? tr("Place sur les disques") : k == "peers" ? tr("Autres PS5") : k == "tasks" ? tr("Tâches") : k == "blocked" ? tr("Lectures bloquées") : tr("Capteurs");
        const std::string d = k == "update" && st == "todo" ? trf("version %s à installer (onglet Mises à jour)", v.c_str()) : k == "disk" && st == "todo" ? trf("presque plein : %s. Voir Jeux › Pour faire de la place.", v.c_str())
                            : k == "peers" && st == "todo" ? trf("%s répondent : vérifiez qu'elles sont allumées et sur le même réseau", v.c_str()) : k == "tasks" && st == "todo" ? trf("échec : %s (voir Historique de la fiche)", v.c_str())
                            : k == "sensors" && st != "ok" ? std::string(tr("coupés par défaut")) : k == "tasks" ? std::string(tr("aucun échec récent")) : k == "disk" ? std::string(tr("assez de place partout")) : v;
        row(i, what, d, st == "ok" ? tr("bon") : st == "off" ? tr("coupé") : tr("à voir"), st == "ok" ? col::ok : st == "off" ? col::light : col::warn);
    }
    int lit = 0;
    for (int i = 0; i < kEssaiCount; ++i) lit += hub_features_[kEssais[i].key].as_bool() ? 1 : 0;
    if (!help_essais_ && !hub_loading_) row(n, tr("Fonctions en essai"), trf("%d activées sur %d · chacune aussi à côté de sa fonction", lit, kEssaiCount), "›", col::text);
    for (int i = 0; i < kEssaiCount && help_essais_; ++i) {  // les dix : ce qu'elle fait, où elle se règle aussi
        const bool on = hub_features_[kEssais[i].key].as_bool();
        row(i, tr(kEssais[i].name), std::string(tr(kEssais[i].use)) + " · " + tr(kEssais[i].where), on ? tr("activé") : tr("désactivé"), on ? col::ok : col::light);  // 3.2.62 : comme les boutons
    }
    // Le code QR de la page de PS5 Center, et où trouver le rapport.
    const int rx = margin + lw + 60;
    s.text(font_, rx, 236, tr("SUR VOTRE TÉLÉPHONE"), app::small, col::light);
    const pbc::Json& qr = hub_qr_["qr"];
    if (const int q = static_cast<int>(qr.size()); q > 0) {
        const int cell = std::max(4, 360 / (q + 4)), side = cell * (q + 4);
        s.rect(rx, 280, side, side, rgb(255, 255, 255), 16);
        for (int r0 = 0; r0 < q; ++r0) {
            const std::string line = qr[static_cast<std::size_t>(r0)].as_string();
            for (int c0 = 0; c0 < q && c0 < static_cast<int>(line.size()); ++c0) if (line[static_cast<std::size_t>(c0)] == '1') s.rect(rx + (c0 + 2) * cell, 280 + (r0 + 2) * cell, cell, cell, rgb(10, 8, 24));
        }
        s.text(font_, rx, 280 + side + 14, hub_qr_["url"].as_string(), app::small, col::text, 440);
        if (!pair_code().empty()) s.text(font_, rx, 280 + side + 54, trf("Associer un téléphone : code %s", pair_code().c_str()), app::small, col::text, 440);
        para(s, rx, 280 + side + 104, tr("Le rapport à joindre à un message (zip, noms et adresses masqués) se télécharge depuis la page web › Dépannage."), app::small, col::muted, 440, 5);
    }
    draw_footer(s, {{help_essais_ || hub_sel_ == n ? 0 : -1, help_essais_ ? tr("Allumer ou couper") : tr("Ouvrir")}, {3, tr("Actualiser")}, {2, hub_next_name()}, {1, tr("Retour")}});
}

// Organiser : un aperçu de dossiers, calculé avec ce qui est déjà lu. Rien n'est écrit sur la console.
void Ui::draw_organize(Surface& s) {
    const int w = 1920 - margin * 2;
    draw_title(s, tr("Organiser"), tr("aperçu seulement : rien n'est changé sur l'accueil de la PS5"));
    const char* const names[] = {N_("Les plus joués"), N_("Pas de temps relevé"), N_("Sur plusieurs PS5"), N_("Les plus gros"), N_("A à Z")};
    std::vector<std::vector<const Game*>> box(5);
    for (const auto& g : snap_->games) {
        if (g.played > 0) box[0].push_back(&g); else box[1].push_back(&g);
        if (g.where.size() >= 2) box[2].push_back(&g);
        box[3].push_back(&g);
        box[4].push_back(&g);
    }
    std::stable_sort(box[0].begin(), box[0].end(), [](const Game* a, const Game* b) { return a->played > b->played; });
    std::stable_sort(box[3].begin(), box[3].end(), [](const Game* a, const Game* b) { return a->bytes() > b->bytes(); });
    const int cw = (w - 4 * 20) / 5;
    for (int i = 0; i < 5; ++i) {
        const int x = margin + i * (cw + 20);
        card(s, x, 236, cw, 640, i == hub_sel_);
        s.text(font_, x + 24, 256, tr(names[i]), app::body, col::text, cw - 48);
        s.text(font_, x + 24, 300, std::to_string(box[static_cast<std::size_t>(i)].size()), app::small, col::muted);
        const int sz = (cw - 48 - 16) / 2;
        for (std::size_t k = 0; k < 6 && k < box[static_cast<std::size_t>(i)].size(); ++k) {
            const Game& g = *box[static_cast<std::size_t>(i)][k];
            game_cover(s, x + 24 + static_cast<int>(k % 2) * (sz + 16), 350 + static_cast<int>(k / 2) * (sz + 16), sz, g.tid, g.title);
        }
    }
    if (!snap_->games_loaded) s.text(font_, margin, 884, tr("Lecture des jeux de vos consoles…"), app::small, col::warn, w);
    s.text(font_, margin, 916, tr("Écrire ces dossiers sur l'accueil attend une étude : le format n'est pas assez connu pour y toucher."), app::small, col::muted, w);
    draw_footer(s, {{2, hub_next_name()}, {1, tr("Retour")}});
}

void Ui::draw_search(Surface& s) {
    const int w = 1920 - margin * 2;
    const auto found = hub_found();
    const int n = static_cast<int>(found.size());
    hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, n - 1));
    draw_title(s, tr("Tout rechercher"), hub_query_.empty() ? std::string(tr("écrans, jeux, consoles")) : "« " + hub_query_ + " » · " + std::to_string(n));
    int y = 236;
    for (int i = std::max(0, hub_sel_ - 6); i < n && y + 84 <= 944; ++i) {
        card(s, margin, y, w, 84, i == hub_sel_);
        s.text(font_, margin + 28, y + 24, found[static_cast<std::size_t>(i)].title, app::body, col::text, 1300);
        pill(s, margin + w - 28, y + 42, found[static_cast<std::size_t>(i)].line, col::light);
        y += 96;
    }
    if (!n) s.text(font_, margin, 260, hub_query_.empty() ? tr("Tapez quelques lettres.") : tr("Rien trouvé."), app::body, col::muted);
    draw_footer(s, {{0, n ? tr("Ouvrir") : tr("Écrire…")}, {n ? 3 : -1, n ? tr("Écrire…") : ""}, {2, hub_next_name()}, {1, tr("Retour")}});
}

void Ui::draw_health(Surface& s) {
    const int w = 1920 - margin * 2;
    draw_title(s, tr("Santé"), hub_loading_ ? tr("Lecture…") : tr("lu à l'ouverture ; rien n'est changé"));
    hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, static_cast<int>(hub_data_.size()) - 1));
    int y = 236;
    const std::string unk = tr("inconnu");
    for (std::size_t c = static_cast<std::size_t>(std::max(0, hub_sel_ - 1)); c < hub_data_.size() && y + 310 <= 916; ++c) {
        const pbc::Json& h = hub_data_[c].second;
        const std::string hid = c < hub_peers_.size() ? hub_peers_[c] : std::string();
        const auto hv = hub_hist_.find(hid);
        const bool curves = hv != hub_hist_.end();  // 1/12 : les courbes à la place des barres des disques (« Disques » reste en tuile) :
        const int ch = 314;                         // la carte garde sa hauteur, deux PS5 tiennent à l'écran, comme avant C41
        card(s, margin, y, w, ch, static_cast<int>(c) == hub_sel_);
        s.text(font_, margin + 32, y + 20, hub_data_[c].first, app::large, col::text, 700);
        s.text(font_, margin + 32, y + 74, (h["model"].as_string().empty() ? (h.has("sensors") && !h["sensors"].as_bool() ? std::string(tr("modèle : capteurs coupés")) : unk) : h["model"].as_string()) + " · " + (h["firmware"].as_string().empty() ? unk : h["firmware"].as_string()), app::small, col::light, 700);
        {   // C30 : la barre d'infos en jeu de l'outil installé (lecture seule)
            const std::string pid = c < hub_peers_.size() ? hub_peers_[c] : std::string();
            const auto ov = hub_overlay_.find(pid);
            const std::string t = ov == hub_overlay_.end() ? std::string(tr("Lecture…")) : overlay_text(ov->second);
            if (!t.empty()) s.text(font_, margin + 760, y + 74, t, app::small, col::muted, w - 800);
        }
        int x = margin + 32;
        auto big = [&](const char* label, const std::string& v, std::uint32_t cc) {
            s.text(font_, x, y + 118, label, app::small, col::muted, 250);
            fit_text(s, x, y + 152, 250, v, app::large, cc);
            x += 270;
        };
        const std::int64_t cpu = h["cpu_temp"].as_int(0), soc = h["soc_temp"].as_int(0), up = h["uptime"].as_int(0);
        // Capteurs coupés (Dépannage) : on le dit, plutôt qu'« inconnu ».
        const std::string off = h.has("sensors") && !h["sensors"].as_bool() ? std::string(tr("capteurs coupés")) : unk;
        big(tr("Processeur"), cpu ? std::to_string(cpu) + " °C" : off, cpu >= 85 ? col::warn : cpu ? col::text : col::muted);
        big(tr("Puce"), soc ? std::to_string(soc) + " °C" : off, soc >= 85 ? col::warn : soc ? col::text : col::muted);
        {   // 0.7 : sur cette PS5 seulement, si « Lire le ventilateur » est allumé (Dépannage)
            // Ici et sur chaque PS5 jumelée : la vitesse, ou pourquoi elle n'est pas lue (jamais « inconnu »).
            const std::string pid = c < hub_peers_.size() ? hub_peers_[c] : std::string();
            const auto it = hub_body_.find(pid);
            static const pbc::Json none;
            const pbc::Json& b = it == hub_body_.end() ? none : it->second;
            const pbc::Json& f = b["fan"];
            const std::string why = f["why"].as_string();
            const std::string fan = it == hub_body_.end() ? std::string(tr("Lecture…")) : !b.has("fan") && !b.has("off") ? std::string(tr("non disponible"))
                                  : b["off"].as_bool() ? std::string(tr("lecture coupée")) : f["pct"].is_number() ? std::to_string(f["pct"].as_int(0)) + " %"
                                  : why == "disabled" ? std::string(tr("lecture coupée (anomalie)")) : std::string(tr("non disponible"));
            big(tr("Ventilateur"), fan, f["pct"].is_number() ? col::text : col::muted);
        }
        big(tr("Allumée depuis"), up ? (up >= 86400 ? trf("%d j", static_cast<int>(up / 86400)) + " " + minutes_text(up % 86400 / 60) : minutes_text(up / 60)) : unk, col::text);
        // « Démarrages » : aucune lecture sûre connue, la case n'est plus montrée (la durée allumée est juste avant).
        {   // dernière sauvegarde complète : /status › full_at, déjà lu (aucun appel de plus)
            std::int64_t fa = 0;
            const std::string pid = c < hub_peers_.size() ? hub_peers_[c] : std::string();
            for (const auto& k : snap_->consoles) if (pid.empty() ? k.here : k.id == pid) fa = k.full_at;
            const bool old = fa > 0 && static_cast<std::int64_t>(std::time(nullptr)) - fa > 30 * 86400;
            big(tr("Sauvegarde complète"), fa ? ago(fa) : std::string(tr("Jamais")), !fa || old ? col::warn : col::text);
        }
        // C34 : les disques de cette PS5 d'après /storage (lu une fois par minute pour les cartes) : interne, USB, stockage
        // étendu, M.2 ; un disque sans taille connue n'est pas montré. Moteur plus ancien : la liste de /health, en repli.
        std::vector<Console::Disk> ds;
        {
            const std::string pid = c < hub_peers_.size() ? hub_peers_[c] : std::string();
            for (const auto& k : snap_->consoles) if (pid.empty() ? k.here : k.id == pid) ds = k.disks;
            if (ds.empty()) for (const auto& d : h["disks"].items()) ds.push_back({"", d["label"].as_string(), static_cast<std::uint64_t>(std::max(0.0, d["free"].as_number())), static_cast<std::uint64_t>(std::max(0.0, d["total"].as_number()))});
            ds.erase(std::remove_if(ds.begin(), ds.end(), [](const Console::Disk& d) { return d.total == 0; }), ds.end());
        }
        std::uint64_t all_free = 0;
        for (const auto& d : ds) all_free += d.free;
        big(tr("Disques"), ds.empty() ? std::string(tr("Lecture…")) : trf("%d · %s libres", static_cast<int>(ds.size()), size_text(all_free).c_str()), col::text);
        int dx = margin + 32;
        for (const auto& d : ds) {
            if (curves) break;  // 1/12 : les courbes occupent la rangée des disques
            if (dx + 380 > margin + w) break;
            const double total = static_cast<double>(d.total), used = total - static_cast<double>(d.free);
            const std::string name = d.kind == "internal" ? std::string(tr("Interne")) : d.kind == "ext" ? std::string(tr("Stockage étendu")) : d.kind == "m2" ? std::string("M.2") : d.label.empty() ? std::string(tr("USB")) : d.label;
            s.text(font_, dx, y + 218, name, app::small, col::text, 360);
            s.rect(dx, y + 254, 350, 10, rgb(255, 255, 255, 26), 5);
            s.rect(dx, y + 254, std::max(8, static_cast<int>(350 * std::clamp(used / total, 0.0, 1.0))), 10, static_cast<double>(d.free) < total / 10 ? col::warn : col::accent, 5);
            s.text(font_, dx, y + 274, trf("%s libres sur %s", size_text(d.free).c_str(), size_text(d.total).c_str()), app::small, col::muted, 360);
            dx += 410;
        }
        std::string note;
        for (const auto& nt : h["notes"].items()) {
            const std::string k = nt["key"].as_string(), v = nt["what"].as_string();
            note += (note.empty() ? "" : " · ") + (k == "hot" ? trf("chaude : %s °C", v.c_str()) : k == "disk" ? trf("disque presque plein : %s", v.c_str()) : trf("allumée depuis %s jours", v.c_str()));
        }
        if (!note.empty()) s.text(font_, margin + w - 32 - std::min(800, Surface::measure(note, app::small)), y + 34, note, app::small, col::warn, 800);
        if (curves) {  // C41 : l'historique, quatre petites courbes (barres : le maximum de chaque colonne ; la mémoire, le minimum)
            const HistView& v = hv->second;
            static const char* const periods[] = {N_("1 h"), N_("24 h"), N_("7 jours")};
            (void)periods;  // la période est dite dans l'aide du bas (R2)
            const int gw = (w - 64 - 3 * 24) / 4, gy = y + 204, gh = 62;
            const char* labels[] = {N_("Processeur"), N_("Ventilateur"), N_("Charge du processeur"), N_("Mémoire libre du système")};
            const std::vector<int>* arr[] = {&v.cpu, &v.fan, &v.load, &v.mem};
            const std::uint32_t colors[] = {col::warn, rgb(124, 196, 255), col::accent, col::ok};
            for (int m = 0; m < 4; ++m) {
                const int gx = margin + 32 + m * (gw + 24);
                const bool none = arr[m]->empty() || (m == 0 && !v.sensors) || (m == 1 && !v.fan_on) || (m == 2 && !v.load_ok);
                std::string val = v.last[m] < 0 || none ? std::string() : m == 0 ? std::to_string(v.last[m]) + " °C" : m == 3 ? size_text(static_cast<std::uint64_t>(v.last[m]) << 20) : std::to_string(v.last[m]) + " %";
                s.text(font_, gx, gy - 4, tr(labels[m]), app::small, col::muted, gw - 120);
                if (!val.empty()) s.text(font_, gx + gw - Surface::measure(val, app::small), gy - 4, val, app::small, col::text);
                s.rect(gx, gy + 28, gw, gh, rgb(255, 255, 255, 10), 8);
                if (none) { s.text(font_, gx + 14, gy + 52, m == 2 && v.sensors ? tr("non disponible sur cette PS5") : m == 1 && !v.fan_on ? tr("lecture coupée") : m == 0 && !v.sensors ? tr("capteurs coupés") : tr("Lecture…"), app::small, col::muted, gw - 28); continue; }
                int lo = 1 << 30, hi = -1;
                for (const int x : *arr[m]) if (x >= 0) { lo = std::min(lo, x); hi = std::max(hi, x); }
                if (m != 3) lo = 0;  // chaleur, ventilateur, charge : depuis zéro
                const int cols = static_cast<int>(arr[m]->size()), bw = std::max(1, gw / cols);
                for (int i = 0; i < cols; ++i) {
                    if (v.game[static_cast<std::size_t>(i)]) s.rect(gx + i * bw, gy + 28, bw, gh, rgb(143, 123, 255, 40));  // en jeu
                    const int x = (*arr[m])[static_cast<std::size_t>(i)];
                    if (x < 0 || hi < 0) continue;
                    const int bh = std::max(2, hi > lo ? (x - lo) * (gh - 8) / (hi - lo) + 4 : gh / 2);
                    s.rect(gx + i * bw, gy + 28 + gh - bh, std::max(1, bw - 1), bh, colors[m]);
                }
            }
        }
        y += ch + 14;
    }
    s.text(font_, margin, 910, !hub_data_.empty() && hub_data_[0].second.has("sensors") && !hub_data_[0].second["sensors"].as_bool() ? tr("Capteurs en essai, désactivés : OPTIONS pour les activer.") : tr("Le bilan à garder (JSON, CSV) se télécharge depuis la page web."), app::small, col::muted, w);
    draw_footer(s, {{-1, "R2 " + std::string(tr("Période")) + " · " + std::string(hist_range_ == 0 ? tr("1 h") : hist_range_ == 2 ? tr("7 jours") : tr("24 h"))}, {3, tr("Actualiser")}, {2, hub_next_name()}, {-1, "OPTIONS " + std::string(tr("Actions"))}, {1, tr("Retour")}});  // 1/12 : « ≡ Actions », comme partout
}

// ---- Jouer à distance (lot 85) : l'assistant. Il lit et guide ; il n'active rien et n'envoie rien. --------------------
// L'identifiant tel que les applis clientes le demandent : 8 octets, petit-boutiste, en Base64. Reste sur l'écran.
std::string remote_id(const std::string& hex) {
    if (hex.size() < 3 || hex.compare(0, 2, "0x") != 0) return {};
    std::uint64_t v = 0;
    for (std::size_t i = 2; i < hex.size(); ++i) {
        const char c = hex[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0 || i > 17) return {};
        v = v << 4 | static_cast<std::uint64_t>(d);
    }
    if (!v) return {};
    static const char* const b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned char b[9] = {};
    for (int i = 0; i < 8; ++i) b[i] = static_cast<unsigned char>(v >> (8 * i));
    std::string out;
    for (int i = 0; i < 9; i += 3) {
        const unsigned x = static_cast<unsigned>(b[i]) << 16 | static_cast<unsigned>(b[i + 1]) << 8 | b[i + 2];
        for (int k = 3; k >= 0; --k) out += b64[x >> (6 * k) & 63];
    }
    out[11] = '=';  // 8 octets : un seul caractère de remplissage
    return out;
}

void Ui::remote_load() {
    essais_load();  // 29/11
    rp_loading_ = true; rp_error_.clear(); rp_accounts_ = pbc::Json(); rp_status_ = pbc::Json();
    const unsigned n = ++rp_serial_;
    auto step = pending_step_;
    auto mu = pending_mu_;
    const bool here = rp_peer_.empty();
    model_.request("GET", "/api/v2/remoteplay/hosts", "", [this, step, mu, n](const std::string& e, const pbc::Json& h) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, h, n] { if (n == rp_serial_) rp_hosts_ = e.empty() && h.is_array() ? h : pbc::Json::array(); };
    });
    auto status = [this, step, mu, n, here] {
        model_.request("GET", here ? "/api/v2/remoteplay" : "/api/v2/link/peer?instance=" + rp_peer_ + "&what=remoteplay", "", [this, step, mu, n](const std::string& e, const pbc::Json& st) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e, st, n] {
                if (n != rp_serial_) return;
                rp_status_ = st; rp_waits_ = !e.empty() || !st.is_object(); rp_loading_ = false;
                const pbc::Json& front = rp_status_["accounts"];  // le joueur connecté d'abord
                for (std::size_t i = 0; i < front.size(); ++i)
                    if (front[i]["front"].as_bool())
                        for (std::size_t k = 0; k < rp_list().size(); ++k) if (rp_list()[k]["name"].as_string() == front[i]["name"].as_string()) rp_user_ = static_cast<int>(k);
            };
        });
    };
    if (!here) { status(); return; }  // l'identifiant d'un compte ne se montre que sur sa PS5
    model_.request("GET", "/api/v2/accounts", "", [this, step, mu, n, status](const std::string& e, const pbc::Json& acc) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, acc, n, status] { if (n != rp_serial_) return; rp_error_ = e; rp_accounts_ = acc; status(); };
    });
}

std::string Ui::rp_next() const {
    if (rp_waits_) return tr("Mettez à jour Backup Center (moteur trop ancien)");
    if (rp_status_["off"].as_bool()) return tr("En essai, désactivée : ✕ puis « Vérifier pour jouer à distance (essai) : activer ».");
    const pbc::Json& list = rp_list();
    if (!list.size()) return tr("Créez un utilisateur sur la PS5, puis activez son compte.");
    const pbc::Json& u = list[static_cast<std::size_t>(std::clamp(rp_user_, 0, static_cast<int>(list.size()) - 1))];
    const bool on = rp_peer_.empty() ? !remote_id(u["account_id"].as_string()).empty() : u["activated"].as_bool();
    if (!on) return tr("Activez ce compte, puis redémarrez la PS5 une fois.");
    if (rp_status_["port"].as_string() == "closed") return tr("Activez la Lecture à distance : Paramètres › Système › Lecture à distance.");
    return tr("Ajoutez cette PS5 dans l'appli cliente, puis demandez le code PIN sur la PS5.");
}

void Ui::remote_help() {
    static const std::pair<const char*, const char*> topics[] = {
        {N_("Le code PIN"), N_("Huit chiffres donnés par la PS5 seule : Paramètres › Système › Lecture à distance › Associer un appareil. Il ne dure que quelques minutes ; s'il expire, demandez-en un autre. PS5 Center ne le lit pas et ne le garde pas.")},
        {N_("Erreur de réseau PSN en demandant le code"), N_("Vu avec des comptes activés hors ligne : ce menu ne donne alors pas de code. Redémarrez la PS5 une fois après l'activation, puis réessayez. Si l'erreur reste, ce menu ne peut pas servir avec ce compte.")},
        {N_("Code 0x80108b10"), N_("Vu quand une autre session était ouverte : fermez-la sur l'autre appareil, puis réessayez. Ce n'est pas certain : le sens de ce code n'est pas publié.")},
        {N_("Code 0x80108b12"), N_("Vu quand la Lecture à distance n'était pas activée : Paramètres › Système › Lecture à distance › Activer. Ce n'est pas certain : le sens de ce code n'est pas publié.")},
        {N_("Code 0x80108b26"), N_("Vu avec une ancienne association refusée : associez de nouveau cet appareil, sans enlever les autres. Ce n'est pas certain : le sens de ce code n'est pas publié.")},
        {N_("Jouer hors de la maison"), N_("Faites d'abord l'association sur le même réseau. Ensuite, votre box doit laisser passer vers la PS5 les ports 9295 (TCP et UDP), 9296, 9297 et 9302 (UDP), ou passez par votre propre VPN. PS5 Center n'ouvre aucun port.")},
        {N_("Image saccadée ou en retard"), N_("Reliez la PS5 par câble, rapprochez l'appareil du Wi-Fi, puis baissez la définition dans l'appli cliente.")},
    };
    std::vector<Choice> ch;
    for (const auto& t : topics) {
        const char *title = t.first, *text = t.second;
        ch.push_back({tr(title), [this, title, text] { open_dialog(tr(title), tr(text), {{tr("Fermer"), nullptr}}); }});
    }
    ch.push_back({tr("Fermer"), nullptr});
    open_dialog(tr("Aide : jouer à distance"), "", std::move(ch), true);
}

void Ui::input_remote(std::uint32_t k) {
    if (k & key::circle) { rp_ = false; ++rp_serial_; return; }
    if (k & key::triangle) { remote_load(); return; }
    if (k & key::r2) { remote_help(); return; }
    const int n = static_cast<int>(rp_list().size());
    if (rp_loading_ || !n) return;
    if (k & key::right) rp_user_ = (rp_user_ + 1) % n;
    if (k & key::left) rp_user_ = (rp_user_ + n - 1) % n;
    if (k & key::cross) remote_actions();
}

// ✕ : associer PS5 Center (code PIN), montrer l'identifiant (sur sa PS5 seulement), oublier une association.
void Ui::remote_actions() {
    const int n = static_cast<int>(rp_list().size());
    const pbc::Json& u = rp_list()[static_cast<std::size_t>(std::clamp(rp_user_, 0, n - 1))];
    const std::string name = u["name"].as_string();
    std::vector<Choice> ch;
    ch.push_back({trf("Associer PS5 Center avec le code PIN (compte %s)…", name.c_str()), [this] { remote_pair(); }});
    if (rp_peer_.empty()) { ch.push_back(essai_choice(essai_index("remoteplay"))); ch.push_back(essai_choice(essai_index("webplay"))); }  // 29/11 : réglées ici
    if (rp_peer_.empty()) ch.push_back({tr("Associer un téléphone…"), [this] { phone_pair(); }});
    if (rp_peer_.empty()) ch.push_back({tr("Montrer l'identifiant"), [this, u] {
        const std::string id = remote_id(u["account_id"].as_string());
        if (id.empty()) { toast(tr("Ce compte n'a pas d'identifiant : activez-le d'abord.")); return; }
        open_dialog(id, trf("Identifiant de %s pour l'appli cliente (Base64). Ne le montrez pas : il désigne votre compte.", u["name"].as_string().c_str()), {{tr("Fermer"), nullptr}});
    }});
    bool paired = false;
    for (const auto& h : rp_hosts_.items()) paired = paired || (rp_peer_.empty() ? h["here"].as_bool() : h["instance"].as_string() == rp_peer_);
    if (paired) ch.push_back({tr("Jouer dans la page web (essai)…"), [this] { remote_play(); }});
    if (paired) ch.push_back({tr("Inviter par un lien…"), [this] { remote_invite(); }});
    if (paired) ch.push_back({tr("Invitations en cours…"), [this] { remote_invites(); }});
    if (paired) ch.push_back({tr("Salle de jeu…"), [this] { remote_room(); }});  // C29b
    if (rp_hosts_.size()) ch.push_back({tr("Oublier une association de PS5 Center…"), [this] { remote_forget(); }, true});
    ch.push_back({tr("Annuler"), nullptr});
    open_dialog(tr("Jouer à distance"), tr("PS5 Center s'associe comme une appli cliente : il servira à jouer dans la page web. Les clés restent sur cette PS5 et dans le coffre ; elles ne sont jamais montrées."), std::move(ch), true);
}

// « Associer un téléphone » : cette PS5, le compte choisi ; le code PIN d'Elf-Arsenal, l'adresse et l'identifiant.
void Ui::phone_pair() {
    const int n = static_cast<int>(rp_list().size());
    if (!n) return;
    const pbc::Json& u = rp_list()[static_cast<std::size_t>(std::clamp(rp_user_, 0, n - 1))];
    pbc::Json b = pbc::Json::object();
    b.set("user_id", u["user_id"]);
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/phone/pair", b.dump(), [this, step, mu](const std::string& e, const pbc::Json& st) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, st] {
            if (!e.empty()) { open_dialog(tr("Associer un téléphone…"), e, {{tr("Fermer"), nullptr}}); return; }
            phone_seen_.clear();
            phone_open_ = true;
            phone_show(st);
            phone_poll_at_ = now_ + 1000;
        };
    });
}

void Ui::phone_poll() {
    phone_poll_at_ = 0;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/phone/pair", "", [this, step, mu](const std::string& e, const pbc::Json& st) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, st] {
            if (!phone_open_) return;
            const std::string s = st["state"].as_string();
            if (e.empty()) phone_show(st);
            if (!e.empty() || s == "starting" || s == "waiting") phone_poll_at_ = now_ + 1000;
        };
    });
}

// La fenêtre, rouverte seulement quand l'état ou le code change (pas à chaque seconde).
void Ui::phone_show(const pbc::Json& st) {
    const std::string s = st["state"].as_string(), pin = st["pin"].as_string();
    if (s + pin == phone_seen_) return;
    phone_seen_ = s + pin;
    std::string note;
    if (s == "starting") note = tr("Demande du code à Elf-Arsenal…");
    else if (s == "waiting") note = trf("Code PIN : %s", (pin.substr(0, 4) + " " + pin.substr(4)).c_str()) + "   ·   " + trf("valable encore %d s", static_cast<int>(st["seconds_left"].as_int(0)));
    else if (s == "paired") note = tr("Téléphone associé : vous pouvez jouer depuis l'appli.");
    else if (s == "failed") note = tr("Elf-Arsenal n'a pas pu ouvrir l'association : réessayez dans 20 secondes.");
    else if (s == "timeout") note = tr("Le code a expiré : demandez-en un autre.");
    else if (s == "no_arsenal") note = tr("Elf-Arsenal n'est pas sur cette PS5 : prenez le code dans Paramètres › Système › Lecture à distance › Associer un appareil (compte PSN seulement).");
    if (s != "starting") {
        note += std::string("\n") + trf("Adresse de la PS5 : %s", st["address"].as_string().c_str());
        note += std::string("\n") + trf("Identifiant du compte %s (Base64) : %s", st["user"].as_string().c_str(), st["account_id"].as_string().c_str());
    }
    if (s != "paired") {
        note += std::string("\n") + tr("PXPlay : ajoutez une PS5 à la main avec l'adresse, puis saisissez l'identifiant du compte et le code PIN.");
        note += std::string("\n") + tr("chiaki-ng (Android) : ajoutez la console avec l'adresse, puis « Enregistrer » : identifiant du compte PSN (Base64) et code PIN.");
        note += std::string("\n") + tr("PS Remote Play (Sony) : connectez-vous avec le compte PSN de ce joueur, puis associez manuellement avec le code PIN. Ne marche pas avec un compte activé hors ligne.");
    }
    auto close = [this] { phone_open_ = false; phone_poll_at_ = 0; model_.command("POST", "/api/v2/phone/pair/stop", "{}"); };
    open_dialog(trf("Associer un téléphone (compte %s)…", st["user"].as_string().c_str()), note,
                {{tr("Nouveau code"), [this, close] { close(); phone_pair(); }}, {tr("Fermer"), close}});
    dialog_->on_circle = close;
}

void Ui::remote_pair() {
    if (rp_poll_at_) { toast(tr("Association en cours…")); return; }
    const int n = static_cast<int>(rp_list().size());
    const pbc::Json& u = rp_list()[static_cast<std::size_t>(std::clamp(rp_user_, 0, n - 1))];
    pbc::Json b = pbc::Json::object();
    b.set("instance", rp_peer_);
    if (rp_peer_.empty()) b.set("user_id", u["user_id"]); else b.set("user", u["name"]);
    open_keyboard(tr("Code PIN de la PS5 (8 chiffres)"), "", nullptr);
    kb_done_ = [this, b] {
        std::string pin;
        for (char c : kb_text_) if (c >= '0' && c <= '9') pin += c;
        if (pin.empty()) return;
        pbc::Json body = b;
        body.set("pin", pin);
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("POST", "/api/v2/remoteplay/pair", body.dump(), [this, step, mu](const std::string& e, const pbc::Json&) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e] {
                if (essai_catch(e, nullptr)) return;  // 29/11 : « vérifier pour jouer à distance » est en essai
                if (!e.empty()) { open_dialog(tr("Association impossible"), e, {{tr("Fermer"), nullptr}}); return; }
                rp_poll_at_ = now_ + 1000;
                toast(tr("Association en cours…"));
            };
        });
    };
}

std::string Ui::rp_why(const pbc::Json& st) const {
    const std::string w = st["why"].as_string(), code = st["reason"].as_string();
    if (w == "no_answer") return tr("La PS5 ne répond pas. Sur elle : Paramètres › Système › Lecture à distance › Associer un appareil, puis saisissez le code tant qu'il est affiché.");
    if (w == "refused") return code.empty() ? std::string(tr("La PS5 a refusé : vérifiez le code PIN (il change à chaque fois) et le compte choisi."))
                                            : trf("La PS5 a refusé (code %s) : vérifiez le code PIN (il change à chaque fois) et le compte choisi.", code.c_str());
    if (w == "disk") return tr("Associée, mais le disque de cette PS5 n'a pas pu garder les clés : réessayez.");
    if (w == "bad_response") return tr("Réponse inattendue de la PS5 : rien n'a été gardé.");
    return tr("La PS5 n'a pas répondu à temps : même réseau ? Réessayez.");
}

// Suivi d'une association : une lecture par seconde, écran ou pas, jusqu'à la fin (10 s au plus côté moteur).
void Ui::remote_poll() {
    rp_poll_at_ = now_ + 1000;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/remoteplay/pair", "", [this, step, mu](const std::string& e, const pbc::Json& st) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, st] {
            if (!e.empty() || st["state"].as_string() == "running") return;
            rp_poll_at_ = 0;
            if (st["state"].as_string() == "done") {
                open_dialog(tr("PS5 Center est associé"), trf("Avec %s, compte %s. Les clés restent sur cette PS5 et dans le coffre.", st["console"].as_string().c_str(), st["user"].as_string().c_str()), {{tr("Fermer"), nullptr}});
                if (rp_) remote_load();
            } else if (st["state"].as_string() == "failed") open_dialog(tr("Association impossible"), rp_why(st), {{tr("Fermer"), nullptr}});
        };
    });
}

// 0.4 (prototype) : une adresse https à ouvrir sur un autre appareil du réseau ; le lien sert une fois, une minute.
void Ui::remote_play() {
    pbc::Json b = pbc::Json::object();
    b.set("instance", rp_peer_);
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/play/start", b.dump(), [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] {
            if (essai_catch(e, [this] { remote_play(); })) return;  // 29/11 : la question sur place
            if (!e.empty()) { open_dialog(tr("Jouer dans la page web (essai)"), e, {{tr("Fermer"), nullptr}}); return; }
            open_dialog(tr("Jouer dans la page web (essai)"), trf("Sur un ordinateur, une tablette ou un téléphone du même réseau, ouvrez : %s. Le navigateur prévient d'abord : ce certificat est fait par cette PS5. Le lien sert une fois, pendant une minute. La vidéo de la PS5 n'arrive pas encore dans cette version.", j["url"].as_string().c_str()), {{tr("Fermer"), nullptr}});
        };
    });
}

// 0.4, étapes 3 et 4 : inviter par un lien (jouer, ou regarder en spectateur), pour une durée ; retirable à tout moment.
void Ui::remote_invite() {
    std::vector<Choice> ch;
    for (const char* role : {"play", "watch"}) {
        const std::string r = role;
        ch.push_back({r == "play" ? tr("Pour jouer (la manette compte)") : tr("Pour regarder (spectateur)"), [this, r] {
            std::vector<Choice> d;
            const std::pair<int, const char*> durations[] = {{15, N_("15 minutes")}, {60, N_("1 heure")}, {240, N_("4 heures")}, {1440, N_("24 heures")}};
            for (const auto& [m, label] : durations) {
                const int minutes = m;
                d.push_back({tr(label), [this, r, minutes] {
                    pbc::Json b = pbc::Json::object();
                    b.set("instance", rp_peer_); b.set("role", r); b.set("minutes", static_cast<std::int64_t>(minutes));
                    auto step = pending_step_;
                    auto mu = pending_mu_;
                    model_.request("POST", "/api/v2/play/invite", b.dump(), [this, step, mu, r](const std::string& e, const pbc::Json& j) {
                        std::lock_guard<std::mutex> l(*mu);
                        *step = [this, e, j, r] {
                            if (!e.empty()) { open_dialog(tr("Inviter par un lien…"), e, {{tr("Fermer"), nullptr}}); return; }
                            if (j["code"].as_string().empty()) {  // moteur d'avant le code court : la phrase d'avant
                                open_dialog(r == "play" ? tr("Invitation pour jouer") : tr("Invitation pour regarder"),
                                            trf("Envoyez cette adresse à la personne invitée (même réseau, ou par votre VPN) : %s. Elle marche jusqu'à son heure de fin ; retirez-la quand vous voulez (Invitations en cours).", j["url"].as_string().c_str()), {{tr("Fermer"), nullptr}});
                                return;
                            }
                            inv_card_ = j;  // C29b : code QR, code court, lien
                        };
                    });
                }});
            }
            d.push_back({tr("Annuler"), nullptr});
            open_dialog(tr("Valable pendant…"), "", std::move(d), true);
        }});
    }
    ch.push_back({tr("Annuler"), nullptr});
    open_dialog(tr("Inviter par un lien…"), tr("Comme un lien de partage : la personne ouvre la page de jeu de cette PS5. Seulement pour vos PS5 associées ; jamais une autre."), std::move(ch), true);
}

void Ui::remote_invites() {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/play/invites", "", [this, step, mu](const std::string& e, const pbc::Json& list) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, list] {
            if (!e.empty()) { toast(e); return; }
            if (!list.size()) { toast(tr("Aucune invitation en cours")); return; }
            std::vector<Choice> ch;
            for (const auto& x : list.items()) {
                const std::int64_t left = std::max<std::int64_t>(0, x["until"].as_int(0) - static_cast<std::int64_t>(std::time(nullptr))) / 60;
                const std::string label = (x["role"].as_string() == "watch" ? std::string(tr("Pour regarder (spectateur)")) : std::string(tr("Pour jouer (la manette compte)"))) + " · " + trf("encore %d min", static_cast<int>(left));
                const std::string id = x["id"].as_string();
                const std::string code = x["code"].as_string();
                if (!code.empty()) ch.push_back({label + " · " + code, [this, id] { invite_card(id); }});  // C29b : le code QR à revoir
                ch.push_back({code.empty() ? label : trf("Retirer « %s »…", code.c_str()), [this, label, id] {
                    open_dialog(trf("Retirer « %s » ?", label.c_str()), tr("Le lien ne marchera plus. Une partie déjà ouverte avec lui va jusqu'au bout."), {{tr("Annuler"), nullptr}, {tr("Retirer"), [this, id] {
                        pbc::Json b = pbc::Json::object();
                        b.set("id", id);
                        auto step2 = pending_step_;
                        auto mu2 = pending_mu_;
                        model_.request("POST", "/api/v2/play/invites/revoke", b.dump(), [this, step2, mu2](const std::string& e2, const pbc::Json&) {
                            std::lock_guard<std::mutex> l2(*mu2);
                            *step2 = [this, e2] { toast(e2.empty() ? std::string(tr("Invitation retirée")) : e2); };
                        });
                    }}}, true);
                }});
            }
            ch.push_back({tr("Annuler"), nullptr});
            open_dialog(tr("Invitations en cours…"), "", std::move(ch), true);
        };
    });
}

// ---- C29b : la carte d'invitation et la salle -------------------------------------------------------------------
void Ui::invite_card(const std::string& id) {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/play/qr?id=" + id, "", [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] { if (!e.empty()) { toast(e); return; } inv_card_ = j; };
    });
}

// Le code QR à gauche (le lien), le code court en grand à droite, le lien en petit ; rien n'est recalculé au rendu.
void Ui::draw_invite_card(Surface& s) {
    s.rect(0, 0, app::screen_w, app::screen_h, rgb(0, 0, 0, 170));
    const int w = 1240, h = 640, x = (1920 - w) / 2, y = (1080 - h) / 2;
    s.rect(x, y, w, h, col::panel, 28);
    const pbc::Json& qr = inv_card_["qr"];
    const int q = static_cast<int>(qr.size()), qx = x + 48, qy = y + 48;
    if (q > 0) {
        const int cell = std::max(4, 520 / (q + 4)), side = cell * (q + 4);
        s.rect(qx, qy, side, side, rgb(255, 255, 255), 16);
        for (int r0 = 0; r0 < q; ++r0) {
            const std::string line = qr[static_cast<std::size_t>(r0)].as_string();
            for (int c0 = 0; c0 < q && c0 < static_cast<int>(line.size()); ++c0) if (line[static_cast<std::size_t>(c0)] == '1') s.rect(qx + (c0 + 2) * cell, qy + (r0 + 2) * cell, cell, cell, rgb(10, 8, 24));
        }
    }
    const int tx = x + 48 + 560, tw = w - 560 - 96;
    s.text(font_, tx, y + 56, inv_card_["role"].as_string() == "watch" ? tr("Invitation pour regarder") : tr("Invitation pour jouer"), app::large, col::text, tw);
    s.text(font_, tx, y + 140, tr("CODE"), app::small, col::light);
    s.text(font_, tx, y + 176, inv_card_["code"].as_string(), app::large, col::accent, tw);
    para(s, tx, y + 270, tr("Scannez le code QR, ou ouvrez la page de jeu et tapez le code. Vous acceptez ou refusez chaque personne ici."), app::body, col::muted, tw, 4);
    s.text(font_, tx, y + 440, inv_card_["url"].as_string(), app::small, col::light, tw);
    const std::int64_t left = std::max<std::int64_t>(0, inv_card_["until"].as_int(0) - static_cast<std::int64_t>(std::time(nullptr))) / 60;
    if (left > 0) s.text(font_, tx, y + 486, trf("encore %d min", static_cast<int>(left)), app::small, col::light, tw);
    keyed_text(s, tx, y + h - 70, "○ " + std::string(tr("Fermer")), col::muted);
}

// Les demandes en attente, les présents, le verrou et les appareils bloqués. Jamais une adresse : un nom, un rôle.
void Ui::remote_room() {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/play/room", "", [this, step, mu](const std::string& e, const pbc::Json& room) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, room] {
            if (!e.empty()) { toast(e); return; }
            auto act = [this](const std::string& action, const std::string& id, const std::string& done) {
                pbc::Json b = pbc::Json::object();
                b.set("action", action); b.set("id", id);
                run("POST", "/api/v2/play/room", b.dump(), done);
            };
            const bool locked = room["locked"].as_bool();
            std::vector<Choice> ch;
            for (const auto& r : room["requests"].items()) {
                const std::string id = r["id"].as_string(), name = r["name"].as_string();
                const bool watch = r["role"].as_string() == "watch";
                ch.push_back({trf(watch ? "Demande : %s veut regarder" : "Demande : %s veut jouer", name.c_str()), [this, act, id, name, watch] {
                    open_dialog(trf(watch ? "%s veut regarder" : "%s veut jouer", name.c_str()), tr("Accepter ouvre la partie sur son appareil. Bloquer refuse aussi ses prochaines demandes, sans vous déranger."),
                                {{tr("Accepter"), [act, id, name] { act("accept", id, trf("%s peut entrer", name.c_str())); }},
                                 {tr("Refuser"), [act, id] { act("refuse", id, tr("Demande refusée")); }},
                                 {tr("Bloquer"), [act, id] { act("block", id, tr("Appareil bloqué")); }, true},
                                 {tr("Plus tard"), nullptr}});
                }});
            }
            const bool pads_off = room["pads"]["status"].as_string() == "error";  // le pilote : introuvable, ou arrêté pour cette session
            for (const auto& p : room["people"].items()) {
                if (p["host"].as_bool()) continue;  // la page de l'hôte lui-même : rien à retirer d'ici
                const std::string id = p["id"].as_string(), name = p["name"].as_string();
                std::string label = trf(p["role"].as_string() == "watch" ? "%s regarde" : "%s joue", name.c_str());
                if (const int slot = static_cast<int>(p["slot"].as_int(0)); slot > 0)  // C29d : sa propre manette, joueur 2, 3 ou 4
                    label += " · " + trf("joueur %d", slot) + (pads_off ? " · " + std::string(tr("manette indisponible")) : std::string());
                ch.push_back({label, [this, act, id, name] {
                    open_dialog(trf("Retirer %s ?", name.c_str()), tr("Sa partie s'arrête tout de suite. Bloquer refuse aussi ses prochaines demandes."),
                                {{tr("Annuler"), nullptr},
                                 {tr("Retirer"), [act, id] { act("kick", id, tr("Retiré de la partie")); }, true},
                                 {tr("Retirer et bloquer"), [act, id] { act("block", id, tr("Appareil bloqué")); }, true}});
                }});
            }
            ch.push_back({locked ? tr("Rouvrir la salle") : tr("Verrouiller la salle"), [act, locked] { act(locked ? "unlock" : "lock", "", locked ? tr("Salle rouverte") : tr("Salle verrouillée : plus aucune demande")); }});
            if (const int nb = static_cast<int>(room["blocked"].size()); nb > 0) {
                const pbc::Json blocked = room["blocked"];
                ch.push_back({trf("Appareils bloqués · %d", nb), [this, act, blocked] {
                    std::vector<Choice> bl;
                    for (const auto& b : blocked.items()) {
                        const std::string id = b["id"].as_string(), name = b["name"].as_string();
                        bl.push_back({trf("Débloquer %s", name.c_str()), [act, id] { act("unblock", id, tr("Appareil débloqué")); }});
                    }
                    bl.push_back({tr("Fermer"), nullptr});
                    open_dialog(tr("Appareils bloqués"), "", std::move(bl), true);
                }});
            }
            ch.push_back(essai_choice(essai_index("multipad")));  // C29d : joueurs 2 à 4, réglé ici (à la prochaine partie)
            ch.push_back({tr("Fermer"), nullptr});
            const int waiting = static_cast<int>(room["requests"].size());
            open_dialog(tr("Salle de jeu"), (locked ? std::string(tr("Verrouillée : plus aucune demande, même avec un code valable.")) : waiting ? trf("%d demande(s) en attente", waiting) : std::string(tr("Personne n'attend."))) + " " + tr("Jamais d'adresse ici : seulement le nom que chacun donne."), std::move(ch), true);
        };
    });
}

void Ui::remote_forget() {
    std::vector<Choice> ch;
    for (const auto& h : rp_hosts_.items()) {
        pbc::Json b = pbc::Json::object();
        b.set("instance", h["instance"]);
        b.set("user_id", h["user_id"]);
        const std::string label = h["console"].as_string() + " · " + h["user"].as_string(), body = b.dump();
        ch.push_back({label, [this, label, body] {
            open_dialog(trf("Oublier « %s » ?", label.c_str()), tr("PS5 Center ne pourra plus jouer sur cette PS5 avec ce compte avant une nouvelle association. L'association reste dans la liste de la PS5 : enlevez-la là-bas si vous voulez."),
                        {{tr("Annuler"), nullptr}, {tr("Oublier"), [this, body] {
                            auto step = pending_step_;
                            auto mu = pending_mu_;
                            model_.request("POST", "/api/v2/remoteplay/forget", body, [this, step, mu](const std::string& e, const pbc::Json& h2) {
                                std::lock_guard<std::mutex> l(*mu);
                                *step = [this, e, h2] { if (!e.empty()) { toast(e); return; } rp_hosts_ = h2; toast(tr("Association oubliée")); };
                            });
                        }}}, true);
        }});
    }
    ch.push_back({tr("Annuler"), nullptr});
    open_dialog(tr("Oublier une association de PS5 Center…"), "", std::move(ch), true);
}

void Ui::draw_remote(Surface& s) {
    const int w = 1920 - margin * 2, lw = 890, rx = margin + lw + 48, rw = w - lw - 48;
    draw_title(s, rp_peer_.empty() ? std::string(tr("Jouer à distance")) : std::string(tr("Jouer à distance")) + " · " + rp_name_, rp_loading_ ? tr("Lecture…") : tr("l'assistant vérifie et guide ; il ne change rien"));
    const int n = static_cast<int>(rp_list().size());
    rp_user_ = std::clamp(rp_user_, 0, std::max(0, n - 1));
    if (!rp_error_.empty()) s.text(font_, margin, 236, rp_error_, app::body, col::warn, w);
    s.text(font_, margin, 236, rp_error_.empty() ? tr("VÉRIFICATIONS") : "", app::small, col::light);
    int y = 280;
    auto row = [&](const std::string& what, const std::string& detail, const char* state, std::uint32_t c) {
        card(s, margin, y, lw, 92, false);
        s.text(font_, margin + 24, y + 12, what, app::body, col::text, lw - 300);
        fit_text(s, margin + 24, y + 54, lw - 110 - Surface::measure(state, app::small), detail, app::small, col::muted);
        pill(s, margin + lw - 24, y + 46, state, c);
        y += 104;
    };
    if (!rp_loading_) {
        if (n) {
            const pbc::Json& u = rp_list()[static_cast<std::size_t>(rp_user_)];
            const bool here = rp_peer_.empty(), ok = here ? !remote_id(u["account_id"].as_string()).empty() : u["activated"].as_bool(), off = here ? u["account_source"].as_string() == "offline" : u["offline"].as_bool();
            row(trf("Compte : %s", u["name"].as_string().c_str()) + (n > 1 ? "  ←→" : ""), ok ? (off ? tr("activé hors ligne") : tr("identifiant trouvé")) : tr("pas d'identifiant : activez-le d'abord"), ok ? tr("bon") : tr("à faire"), ok ? col::ok : col::warn);
        } else row(tr("Compte"), tr("aucun compte lu"), tr("inconnu"), col::light);
        const std::string ip = rp_status_["address"].as_string();
        row(tr("Réseau"), ip.empty() || ip == "127.0.0.1" ? std::string(tr("adresse inconnue")) : trf("adresse à donner à l'appli : %s", ip.c_str()), ip.empty() || ip == "127.0.0.1" ? tr("inconnu") : tr("bon"), ip.empty() || ip == "127.0.0.1" ? col::light : col::ok);
        const pbc::Json& en = rp_status_["enabled"];
        const bool en_known = en.as_bool(true) == en.as_bool(false);  // ni vrai ni faux : le moteur ne sait pas
        const std::string port = rp_status_["port"].as_string();
        const bool by_port = !en_known && port == "open";  // 3.2.62 : non lu, mais le port 9295 répond : activée
        row(tr("Lecture à distance activée"), rp_waits_ ? tr("Attend le moteur") : en_known ? (en.as_bool() ? tr("activée dans les Paramètres de la PS5") : tr("Paramètres › Système › Lecture à distance")) : by_port ? tr("activée (la PS5 répond)") : tr("le moteur ne sait pas le lire"),
            rp_waits_ ? tr("inconnu") : by_port ? tr("bon") : !en_known ? tr("inconnu") : en.as_bool() ? tr("bon") : tr("à faire"), rp_waits_ ? col::light : by_port ? col::ok : !en_known ? col::light : en.as_bool() ? col::ok : col::warn);
        row(tr("Port 9295"), rp_waits_ ? tr("Attend le moteur") : port == "open" ? tr("la PS5 répond") : port == "closed" ? tr("la PS5 ne répond pas sur ce port") : tr("pas mesuré"),
            port == "open" ? tr("bon") : port == "closed" ? tr("à faire") : tr("inconnu"), port == "open" ? col::ok : port == "closed" ? col::warn : col::light);
        {   // 0.4 : PS5 Center lui-même associé à cette PS5 (pour jouer dans la page web)
            std::string who;
            for (const auto& h : rp_hosts_.items()) if (rp_peer_.empty() ? h["here"].as_bool() : h["instance"].as_string() == rp_peer_) who += (who.empty() ? "" : ", ") + h["user"].as_string();
            row(tr("PS5 Center associé"), rp_poll_at_ ? std::string(tr("Association en cours…")) : who.empty() ? std::string(tr("pour jouer dans la page web : Associer, puis le code PIN de la PS5")) : trf("comptes : %s", who.c_str()),
                rp_poll_at_ ? tr("en cours") : who.empty() ? tr("à faire") : tr("bon"), rp_poll_at_ ? col::light : who.empty() ? col::light : col::ok);
        }
        s.text(font_, margin, y + 6, tr("PROCHAINE ÉTAPE"), app::small, col::light);
        para(s, margin, y + 40, rp_next(), app::body, col::text, lw, 2);
    }
    s.text(font_, rx, 236, tr("MARCHE À SUIVRE"), app::small, col::light);
    const char* const steps[] = {N_("Connectez votre compte sur la PS5. Après une activation hors ligne, redémarrez-la une fois."),
        N_("PS5 : Paramètres › Système › Lecture à distance › Activer."),
        N_("Même réseau pour le premier appairage. Dans l'appli cliente, ajoutez la PS5 par son adresse et collez l'identifiant."),
        N_("PS5 : Lecture à distance › Associer un appareil, puis saisissez vite les 8 chiffres dans l'appli."),
        N_("Erreur de réseau PSN à cette étape : ce menu ne marche pas avec ce compte hors ligne. Rien d'autre n'est proposé ici."),
        N_("Échec : vérifiez le compte connecté, l'activation, l'identifiant, et qu'aucune autre session n'est ouverte.")};
    int sy = 280, i = 1;
    for (const char* st : steps) {
        s.text(font_, rx, sy, std::to_string(i++), app::body, col::light);  // sans point : en arabe il passerait devant le chiffre
        sy += para(s, rx + 44, sy, tr(st), app::small, col::text, rw - 44, 3) + 14;
    }
    s.text(font_, rx, sy + 10, tr("APPLIS CLIENTES"), app::small, col::light);
    sy += 50;
    for (const std::string& line : {std::string("PS Remote Play (Sony) · ") + tr("compte PSN demandé"), std::string("chiaki-ng · Linux, Windows, macOS · AGPL"), std::string("PXPlay · iOS, Android · ") + tr("payante"), std::string("Chiaki · Switch · AGPL")}) {
        s.text(font_, rx, sy, line, app::small, col::muted, rw);
        sy += 34;
    }
    s.text(font_, margin, 960, tr("N'enlevez jamais une association existante et ne changez pas l'identifiant d'un compte : ses parties en dépendent."), app::small, col::muted, w);
    draw_footer(s, {{n ? 0 : -1, n ? tr("Choisir") : ""}, {-1, "R2 " + std::string(tr("Aide"))}, {3, tr("Actualiser")}, {1, tr("Retour")}});
}

// ---- Règles « Quand… alors… » ------------------------------------------------------------------------------------
namespace {
const char* rule_event(const std::string& e) {
    return e == "game_closed" ? N_("Un jeu se ferme") : e == "usb_in" ? N_("Une clé USB est branchée") : e == "peer_back" ? N_("Une autre de mes PS5 revient")
         : e == "disk_low" ? N_("Le disque interne est presque plein") : e == "long_game" ? N_("Une partie dure longtemps…")
         : e == "peer_absent" ? N_("Une de mes PS5 n'est plus vue…") : N_("Une tâche échoue");
}
// Avec sa durée, pour les deux événements qui en ont une.
std::string rule_text(const std::string& e, std::int64_t v) {
    if (e == "long_game" && v > 0) return trf("Une partie dure depuis %d h", static_cast<int>(v));
    if (e == "peer_absent" && v > 0) return trf("Une de mes PS5 n'a pas été vue depuis %d jours", static_cast<int>(v));
    return tr(rule_event(e));
}
}  // namespace

void Ui::rules_load() {
    ev_loading_ = true;
    const unsigned n = ++ev_serial_;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", ev_peer_.empty() ? std::string("/api/v2/events/rules") : "/api/v2/link/peer?instance=" + ev_peer_ + "&what=events", "", [this, step, mu, n](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n] { if (n != ev_serial_) return; ev_loading_ = false; ev_json_ = j; if (!e.empty()) toast(e); };
    });
}

void Ui::rules_post(const std::string& path, const std::string& body) {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", path, body, [this, step, mu, n = ev_serial_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n] { if (n != ev_serial_ || !ev_) return; if (!e.empty()) { toast(e); return; } ev_json_ = j; };
    });
}

// Nouvelle règle : l'événement, puis l'action (et le plan), puis le délai.
void Ui::rules_new() {
    if (ev_json_["rules"].size() >= 12) { toast(tr("12 règles au plus")); return; }
    // L'action (et le plan), puis le délai ; `value` : les heures ou les jours des deux événements qui en ont.
    auto then = [this](std::string e, std::int64_t value) {
        std::vector<std::pair<std::string, std::string>> acts{{"notify", ""}};
        for (const auto& p : ev_json_["plans"].items()) acts.push_back({"run_plan", p["id"].as_string()});
        std::vector<Choice> ch2;
        for (const auto& [act, plan] : acts) {
            std::string label = tr("Me prévenir");
            for (const auto& p : ev_json_["plans"].items()) if (p["id"].as_string() == plan && !plan.empty()) label = trf("Lancer le plan « %s »", p["name"].as_string().c_str());
            ch2.push_back({label, [this, e, act = act, plan = plan, value] {
                std::vector<Choice> ch3;
                for (const int h : {1, 6, 24}) {
                    pbc::Json b = pbc::Json::object();
                    b.set("event", e); b.set("action", act); b.set("plan", plan); b.set("cooldown_h", static_cast<std::int64_t>(h)); b.set("enabled", true);
                    if (value) b.set("value", value);
                    const std::string body = b.dump();
                    ch3.push_back({trf("Au plus une fois toutes les %d h", h), [this, body] { rules_post("/api/v2/events/rules", body); }});
                }
                ch3.push_back({tr("Annuler"), nullptr});
                open_dialog(tr("Délai entre deux fois"), tr("Jamais pendant une partie : un plan attend la fin de la partie."), std::move(ch3), true);
            }});
        }
        if (acts.size() == 1) ch2.push_back({tr("Aucun plan : créez-en un dans Backup Center (Plans)."), nullptr});
        ch2.push_back({tr("Annuler"), nullptr});
        open_dialog(tr("Alors…"), rule_text(e, value), std::move(ch2), true);
    };
    std::vector<Choice> ch;
    for (const auto& ev : ev_json_["events"].items()) {
        const std::string e = ev.as_string();
        ch.push_back({tr(rule_event(e)), [this, e, then] {
            if (e != "long_game" && e != "peer_absent") { then(e, 0); return; }
            std::vector<Choice> cv;  // depuis combien de temps
            for (const int v : e == "long_game" ? std::vector<int>{1, 2, 3, 4} : std::vector<int>{1, 3, 7, 14})
                cv.push_back({rule_text(e, v), [then, e, v] { then(e, v); }});
            cv.push_back({tr("Annuler"), nullptr});
            open_dialog(tr("Quand…"), tr(rule_event(e)), std::move(cv), true);
        }});
    }
    ch.push_back({tr("Annuler"), nullptr});
    open_dialog(tr("Quand…"), tr("Une règle agit sur cette PS5 seulement."), std::move(ch), true);
}

// 3.2.62 : sans règle, trois règles toutes faites, ajoutées en un geste (✕). Le plan des parties : celui des parties PS5
// (règle ps5_saves) ou un plan qui ne garde que les parties ; sans lui, les deux autres seulement.
std::vector<std::pair<std::string, std::string>> Ui::rule_presets() const {
    std::string plan, plan_name;
    for (const auto& p : ev_json_["plans"].items()) if (p["rule"].as_string() == "ps5_saves") { plan = p["id"].as_string(); plan_name = p["name"].as_string(); break; }
    if (plan.empty())
        for (const auto& p : ev_json_["plans"].items())
            if (p["parts"].size() == 1 && p["parts"][0].as_string() == "save") { plan = p["id"].as_string(); plan_name = p["name"].as_string(); break; }
    std::vector<std::pair<std::string, std::string>> out;  // texte, corps de la demande
    auto add = [&](const char* ev, const char* act, const std::string& pl, int h, std::string text) {
        pbc::Json b = pbc::Json::object();
        b.set("event", ev); b.set("action", act); b.set("plan", pl); b.set("cooldown_h", static_cast<std::int64_t>(h)); b.set("enabled", true);
        out.push_back({std::move(text), b.dump()});
    };
    if (!plan.empty()) add("game_closed", "run_plan", plan, 1, std::string(tr("Un jeu se ferme")) + " → " + trf("lancer le plan « %s »", plan_name.c_str()));
    add("disk_low", "notify", "", 24, std::string(tr("Le disque interne est presque plein")) + " → " + tr("me prévenir"));
    add("task_failed", "notify", "", 6, std::string(tr("Une tâche échoue")) + " → " + tr("me prévenir"));
    return out;
}

void Ui::input_rules(std::uint32_t k) {
    if (k & key::circle) { ev_ = false; ++ev_serial_; return; }
    if (ev_loading_) return;
    const pbc::Json& rules = ev_json_["rules"];
    const int n = static_cast<int>(rules.size());
    if (k & key::down) ev_sel_ = std::min(std::max(0, n - 1), ev_sel_ + 1);
    if (k & key::up) ev_sel_ = std::max(0, ev_sel_ - 1);
    if (!ev_peer_.empty()) { if (k & (key::cross | key::options | key::triangle)) toast(tr("Les règles se règlent sur leur PS5.")); return; }
    if (k & key::options) { rules_new(); return; }
    if (!n && (k & key::cross)) { for (const auto& [text, body] : rule_presets()) rules_post("/api/v2/events/rules", body); return; }  // 3.2.62 : en un geste
    if (ev_sel_ >= n) return;
    const pbc::Json r = rules[static_cast<std::size_t>(ev_sel_)];
    if (k & key::cross) { pbc::Json b = r; b.set("enabled", !r["enabled"].as_bool(true)); rules_post("/api/v2/events/rules", b.dump()); }
    if (k & key::triangle)
        open_dialog(tr("Supprimer cette règle ?"), tr(rule_event(r["event"].as_string())), {{tr("Supprimer"), [this, id = r["id"].as_string()] { rules_post("/api/v2/events/rules/" + id + "/delete", "{}"); ev_sel_ = 0; }, true}, {tr("Annuler"), nullptr}});
}

void Ui::draw_rules(Surface& s) {
    const int w = 1920 - margin * 2;
    const pbc::Json& rules = ev_json_["rules"];
    const int n = static_cast<int>(rules.size());
    draw_title(s, tr("Quand… alors…"), ev_loading_ ? std::string(tr("Lecture…")) : ev_name_ + " · " + trf("règles : %d / 12", n) + (ev_peer_.empty() ? std::string() : " · " + std::string(tr("en lecture"))));
    ev_sel_ = std::clamp(ev_sel_, 0, std::max(0, n - 1));
    auto plan_name = [this](const std::string& id) { for (const auto& p : ev_json_["plans"].items()) if (p["id"].as_string() == id) return p["name"].as_string(); return id; };
    int y = 236;
    for (int i = std::max(0, ev_sel_ - 3); i < n && y + 100 <= 690; ++i) {
        const pbc::Json& r = rules[static_cast<std::size_t>(i)];
        const bool on = r["enabled"].as_bool(true);
        card(s, margin, y, w, 100, i == ev_sel_, !on);
        const std::string act = r["action"].as_string() == "notify" ? std::string(tr("me prévenir")) : trf("lancer le plan « %s »", plan_name(r["plan"].as_string()).c_str());
        s.text(font_, margin + 28, y + 12, rule_text(r["event"].as_string(), r["value"].as_int(0)) + " → " + act, app::body, col::text, w - 300);
        const std::int64_t last = r["last"].as_int(0);
        const double ch = r["cooldown_h"].as_number(6);  // des heures rondes : « toutes les 6 h »
        const std::string every = ch == static_cast<int>(ch) ? trf("Au plus une fois toutes les %d h", static_cast<int>(ch)) : trf("au plus une fois toutes les %s", minutes_text(static_cast<std::int64_t>(ch * 60)).c_str());
        s.text(font_, margin + 28, y + 56, every + " · " + (last ? trf("dernière fois %s", ago(last).c_str()) : std::string(tr("jamais déclenchée"))), app::small, col::muted, w - 300);
        pill(s, margin + w - 28, y + 50, on ? tr("active") : tr("coupée"), on ? col::ok : col::light);
        y += 112;
    }
    if (!ev_loading_ && !n && !ev_peer_.empty()) para(s, margin, 260, tr("Aucune règle sur cette PS5."), app::body, col::muted, w, 3);
    if (!ev_loading_ && !n && ev_peer_.empty()) {  // 3.2.62 : trois règles toutes faites, ✕ les ajoute
        card(s, margin, y, w, 420, true);
        s.text(font_, margin + 28, y + 20, tr("Règles toutes faites"), app::body, col::text, w - 56);
        int py = y + 76;
        bool saves = false;
        for (const auto& pr : rule_presets()) {
            s.text(font_, margin + 28, py, "•  " + pr.first, app::body, col::text, w - 56);
            py += 56;
            if (pr.second.find("game_closed") != std::string::npos) saves = true;
        }
        if (!saves) para(s, margin + 28, py + 8, tr("Pas de plan des parties : créez-en un dans Backup Center (Plans) pour sauvegarder à la fermeture d'un jeu."), app::small, col::muted, w - 56, 2);
    }
    s.text(font_, margin, 716, tr("DERNIÈRES FOIS"), app::small, col::light);
    int jy = 756;
    for (const auto& x : ev_json_["journal"].items()) {
        if (jy > 930) break;
        const std::string res = x["result"].as_string();
        const std::string what = res == "queued" ? std::string(tr("plan lancé")) : res == "sent" ? std::string(tr("prévenu")) : res == "nothing" ? std::string(tr("rien à faire")) : res.rfind("refused:", 0) == 0 ? trf("refusé : %s", res.substr(8).c_str()) : res;
        s.text(font_, margin, jy, ago(x["at"].as_int()) + " · " + tr(rule_event(x["event"].as_string())) + (x["detail"].as_string().empty() ? std::string() : " (" + x["detail"].as_string() + ")") + " · " + what, app::small, col::muted, w);
        jy += 40;
    }
    if (!ev_json_["journal"].size()) s.text(font_, margin, jy, tr("Rien encore."), app::small, col::muted);
    if (ev_peer_.empty()) draw_footer(s, {{ev_loading_ ? -1 : 0, n ? tr("Couper ou rallumer") : ev_loading_ ? "" : tr("Ajouter ces règles")}, {-1, "OPTIONS " + std::string(tr("Nouvelle règle…"))}, {n ? 3 : -1, n ? tr("Supprimer…") : ""}, {1, tr("Retour")}});
    else draw_footer(s, {{1, tr("Retour")}});
}

// ---- Boutique (lot 84) ---------------------------------------------------------------------------------------------
void Ui::shop_load(bool refresh) {
    shop_state_ = ShopState::loading;
    const unsigned n = ++shop_serial_;
    auto step = pending_step_;
    auto mu = pending_mu_;
    auto read = [this, step, mu, n] {
        model_.request("GET", "/api/v2/shop/apps", "", [this, step, mu, n](const std::string& e, const pbc::Json& j) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e, j, n] {
                if (n != shop_serial_) return;
                shop_error_ = e;
                const bool ready = j["ready"].as_bool(true);  // faux : le moteur lit encore le catalogue
                if (e.empty() && j["apps"].is_array() && ready) { shop_apps_ = j; shop_state_ = ShopState::ready; shop_dirty_ = true; }
                else if (e.empty() && j["apps"].is_array() && j["busy"].as_bool()) { shop_state_ = ShopState::loading; shop_retry_ = now_ + 2000; }
                else if (e.empty() && j["apps"].is_array()) { shop_state_ = ShopState::failed; shop_error_ = center_detail::engine_error(j, "error"); if (shop_error_.empty()) shop_error_ = tr("Catalogue pas encore lu : réessayez avec « Actualiser »."); }
                else shop_state_ = e.empty() || e == tr("Mettez à jour Backup Center (moteur trop ancien)") ? ShopState::waits : ShopState::failed;
            };
        });
    };
    if (!refresh) { read(); return; }
    model_.request("POST", "/api/v2/shop/refresh", "{}", [step, mu, read](const std::string&, const pbc::Json&) {
        std::lock_guard<std::mutex> l(*mu);
        *step = read;
    });
}

void Ui::shop_open(const std::string& id) {
    shop_id_ = id; shop_app_ = pbc::Json(); shop_app_error_.clear(); shop_app_loading_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/shop/app?id=" + id, "", [this, step, mu, id](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, id, step, mu] {
            if (shop_id_ != id) return;
            shop_app_loading_ = false; shop_app_error_ = e; shop_app_ = j;
            if (!e.empty()) return;
            model_.request("GET", "/api/v2/shop/installed", "", [this, step, mu, id](const std::string& e2, const pbc::Json& m) {
                std::lock_guard<std::mutex> l2(*mu);
                *step = [this, e2, m, id] { if (shop_id_ == id) { shop_mine_ = e2.empty() ? m : pbc::Json(); shop_poll_at_ = now_; } };
            });
        };
    });
}

void Ui::shop_poll() {
    shop_poll_at_ = 0;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/shop/jobs", "", [this, step, mu](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j] {
            const bool was = shop_busy();
            if (e.empty() && j["jobs"].size()) shop_job_ = j["jobs"][std::size_t{0}];
            if (shop_busy()) { shop_poll_at_ = now_ + 2000; return; }
            if (was && !shop_id_.empty()) { shop_open(shop_id_); shop_load(false); }  // finie : fiche et catalogue relus une fois
        };
    });
}

const std::vector<int>& Ui::shop_rows() {
    if (!shop_dirty_) return shop_rows_;
    shop_dirty_ = false;
    shop_rows_.clear();
    const std::string q = folded(shop_search_);
    const pbc::Json& apps = shop_apps_["apps"];
    for (int i = 0; i < static_cast<int>(apps.size()); ++i) {
        const pbc::Json& a = apps[static_cast<std::size_t>(i)];
        if (!shop_cat_.empty() && a["category"].as_string() != shop_cat_) continue;
        if (shop_updates_ && !a["update"].as_bool()) continue;
        if (shop_installed_ && a["installed"]["version"].as_string().empty()) continue;
        if (!q.empty() && folded(a["name"].as_string()).find(q) == std::string::npos && folded(a["author"].as_string()).find(q) == std::string::npos) continue;
        shop_rows_.push_back(i);
    }
    return shop_rows_;
}

// C13 : installée ici mais sans notre reçu (moteur d'avant C13 : from_shop absent, rien n'est proposé).
bool Ui::shop_adoptable() const {
    for (const auto& a : shop_apps_["apps"].items())
        if (a["id"].as_string() == shop_id_)
            return !a["installed"]["version"].as_string().empty() && !a["installed"]["from_shop"].as_bool(true) && !shop_mine_.has(a["titleid"].as_string());
    return false;
}

const char* shop_category(const std::string& c) {
    static const std::pair<const char*, const char*> all[] = {{"console-ports", N_("Portages consoles")}, {"pc-ports", N_("Portages PC")}, {"homebrew-games", N_("Jeux homebrew")}, {"emulators", N_("Émulateurs")},
        {"streaming", N_("Diffusion")}, {"video", N_("Vidéo")}, {"music", N_("Musique")}, {"ai", N_("IA")}, {"utilities", N_("Utilitaires")}, {"tools", N_("Outils")}, {"showcases", N_("Démos")}};
    for (const auto& [id, name] : all) if (c == id) return tr(name);
    return "";
}

void Ui::input_shop(std::uint32_t k) {
    if (!shop_id_.empty()) {  // la fiche
        if (k & key::circle) { shop_id_.clear(); shop_poll_at_ = 0; return; }
        const std::string tid = shop_app_["titleid"].as_string(), name = shop_app_["name"].as_string();
        if ((k & key::options) && shop_mine_[tid]["previous"].is_object() && !shop_busy()) {
            pbc::Json b = pbc::Json::object();
            b.set("title_id", tid);
            const std::string body = b.dump(), id = shop_id_;
            open_dialog(trf("Revenir à la version d'avant de « %s » ?", name.c_str()), tr("Les deux versions sont échangées : vous pourrez refaire l'inverse. Ses données ne changent pas."),
                        {{tr("Revenir"), [this, body, id] { run("POST", "/api/v2/shop/rollback", body, tr("Version d'avant remise")); shop_open(id); }}, {tr("Annuler"), nullptr}});
            return;
        }
        if (!(k & key::cross)) return;
        if (shop_busy()) {
            if (shop_job_["app"].as_string() != shop_id_) { toast(tr("Une autre installation est en cours.")); return; }
            open_dialog(trf("Arrêter l'installation de « %s » ?", name.c_str()), "", {{tr("Arrêter"), [this] { run("POST", "/api/v2/shop/cancel", "{}", tr("Arrêt demandé")); }, true}, {tr("Annuler"), nullptr}});
            return;
        }
        if (shop_adoptable()) {  // C13 : seulement notre reçu ; ses mises à jour passeront ensuite par « Installer ici »
            pbc::Json b = pbc::Json::object();
            b.set("id", shop_id_);
            const std::string body = b.dump(), id = shop_id_;
            open_dialog(trf("Gérer « %s » depuis la Boutique ?", name.c_str()),
                        tr("Installée ailleurs : la Boutique note seulement qu'elle s'en occupe, rien n'est changé dans l'appli ni dans une autre boutique. Ses mises à jour remplaceront ensuite son dossier entier (la version d'avant est gardée, ses données ne changent pas)."),
                        {{tr("Annuler"), nullptr}, {tr("Gérer ce titre"), [this, body, id] { run("POST", "/api/v2/shop/adopt", body, tr("Géré par la Boutique")); shop_load(false); shop_open(id); }}});
            return;
        }
        const std::string why = center_detail::engine_error(shop_app_, "why");
        if (!shop_app_["install_ready"].as_bool() || !shop_app_["installable"].as_bool()) { toast(why.empty() ? std::string(tr("Attend le moteur : l'installation depuis la Boutique.")) : why); return; }
        pbc::Json b = pbc::Json::object();
        b.set("id", shop_id_); b.set("acknowledge", true);
        const std::string body = b.dump();
        open_dialog(trf("Installer « %s » sur cette PS5 ?", name.c_str()), tr("Téléchargée, vérifiée, puis installée ; la version d'avant est gardée. La vérification prouve que c'est le bon fichier, pas qu'il est sans danger."),
                    {{tr("Installer"), [this, body] {
                          auto step = pending_step_;
                          auto mu = pending_mu_;
                          model_.request("POST", "/api/v2/shop/install", body, [this, step, mu](const std::string& e, const pbc::Json& j) {
                              std::lock_guard<std::mutex> l(*mu);
                              *step = [this, e, j] { if (!e.empty()) { toast(e); return; } shop_job_ = j; shop_poll_at_ = now_ + 1000; };
                          });
                      }}, {tr("Annuler"), nullptr}});
        return;
    }
    if (shop_credits_) { if (k & (key::circle | key::cross | key::options)) shop_credits_ = false; return; }
    if (shop_pills_) {  // C14 : la rangée des filtres (← → choisit, ↓ ○ ✕ revient à la grille ; le disque change sur ✕)
        const int n = static_cast<int>(shop_pills().size()), disk = shop_src_ ? n - 1 : -1;
        if (k & key::left) { shop_pill_ = std::max(0, shop_pill_ - 1); if (shop_pill_ != disk) shop_pill_apply(); }
        if (k & key::right) { shop_pill_ = std::min(n - 1, shop_pill_ + 1); if (shop_pill_ != disk) shop_pill_apply(); }
        if ((k & key::cross) && shop_pill_ == disk) {  // les disques où ils ont rangé quelque chose, l'un après l'autre
            std::vector<std::string> places;
            const std::string app = shop_src_ == 1 ? "orbit" : "blackbox";
            for (const auto& x : shop_dl_["items"].items())
                if (x["app"].as_string() == app && std::find(places.begin(), places.end(), x["place_label"].as_string()) == places.end()) places.push_back(x["place_label"].as_string());
            const auto at = std::find(places.begin(), places.end(), store_place_);
            store_place_ = store_place_.empty() ? (places.empty() ? std::string() : places.front()) : at == places.end() || at + 1 == places.end() ? std::string() : *(at + 1);
            store_dirty_ = true; store_sel_ = 0;
            return;
        }
        if (k & (key::down | key::circle | key::cross)) shop_pills_ = false;
        return;
    }
    if (k & key::circle) return;  // C26 : ○ remonte d'un niveau, jamais « retour à Maison »
    if (k & key::triangle) { if (shop_src_) shop_dl_load(true); else shop_load(true); return; }
    if (shop_src_) { input_store(k); return; }
    if (k & key::options) {
        auto step = pending_step_;
        auto mu = pending_mu_;
        model_.request("GET", "/api/v2/shop/installed", "", [this, step, mu](const std::string& e, const pbc::Json& m) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e, m] { if (!e.empty()) { toast(e); return; } shop_mine_ = m; shop_credits_ = true; };
        });
        return;
    }
    if (shop_state_ != ShopState::ready) return;
    if (k & key::r2) { open_keyboard(tr("Rechercher une appli"), shop_search_, [this](const std::string& x) { shop_search_ = x; shop_dirty_ = true; shop_sel_ = 0; }); return; }

    const auto& rows = shop_rows();
    const int n = static_cast<int>(rows.size());
    if ((k & key::up) && shop_sel_ < grid_cols) { shop_pills_ = true; shop_pill_ = shop_filter_; return; }  // C14 : les filtres
    if (!n) return;
    if (k & key::right) shop_sel_ = std::min(n - 1, shop_sel_ + 1);
    if (k & key::left) shop_sel_ = std::max(0, shop_sel_ - 1);
    if ((k & key::down) && shop_sel_ / grid_cols < (n - 1) / grid_cols) shop_sel_ = std::min(n - 1, shop_sel_ + grid_cols);
    if ((k & key::up) && shop_sel_ >= grid_cols) shop_sel_ -= grid_cols;
    if (k & key::cross) shop_open(shop_apps_["apps"][static_cast<std::size_t>(rows[static_cast<std::size_t>(shop_sel_)])]["id"].as_string());
}

void Ui::draw_shop(Surface& s) {
    const int w = 1920 - margin * 2;
    if (shop_credits_) {
        draw_title(s, tr("Boutique › Crédits"), tr("les applis installées depuis la Boutique, leurs auteurs et leurs licences"));
        int y = 236;
        s.text(font_, margin, y, std::string("ProsperoStore · darkxex/ps5-homebrew-catalog · GPL-3.0"), app::small, col::muted, w);
        y += 56;
        if (!shop_mine_.is_object() || shop_mine_.members().empty()) s.text(font_, margin, y, tr("Aucune appli installée depuis la Boutique."), app::body, col::muted, w);
        else for (const auto& [tid, a] : shop_mine_.members()) {
            if (y > 900) break;
            card(s, margin, y, w, 92, false);
            s.text(font_, margin + 28, y + 12, a["name"].as_string() + " · " + a["version"].as_string(), app::body, col::text, 1000);
            s.text(font_, margin + 28, y + 54, a["author"].as_string() + " · " + a["license"].as_string() + " · " + a["source_repo"].as_string(), app::small, col::muted, w - 56);
            y += 104;
        }
        draw_footer(s, {{1, tr("Retour")}});
        return;
    }
    if (shop_state_ != ShopState::ready) {
        draw_title(s, tr("Boutique"), shop_state_ == ShopState::loading ? tr("Lecture du catalogue…") : "");
        if (shop_state_ == ShopState::waits) {
            s.text(font_, margin, 260, tr("Attend le moteur"), app::large, col::text);
            para(s, margin, 320, tr("Le catalogue d'applis homebrew arrive avec un prochain moteur : icônes, fiches, licences, fichiers vérifiés. Rien n'est téléchargé pour l'instant."), app::body, col::muted, w, 4);
        } else if (shop_state_ == ShopState::failed) para(s, margin, 260, shop_error_, app::body, col::warn, w, 3);
        draw_footer(s, {{3, tr("Actualiser")}, {1, tr("Retour")}});
        return;
    }
    const auto& rows = shop_rows();
    const pbc::Json& apps = shop_apps_["apps"];
    const int n = static_cast<int>(rows.size());
    shop_sel_ = std::clamp(shop_sel_, 0, std::max(0, n - 1));
    draw_title(s, tr("Boutique"), trf("%d applis homebrew", n) + " · " + trf("Source : %s", shop_apps_["source"].as_string().empty() ? "ProsperoStore" : shop_apps_["source"].as_string().c_str()) + (shop_search_.empty() ? std::string() : " · « " + shop_search_ + " »"));
    draw_shop_pills(s);
    if (!n) s.text(font_, margin, 300, tr("Aucune appli ici."), app::body, col::muted);
    constexpr int sz = grid_tile, pitch = sz + 92, y0 = 290;
    const int top = std::max(0, shop_sel_ / grid_cols - 1);
    for (int i = top * grid_cols; i < n && i < (top + 2) * grid_cols; ++i) {
        const pbc::Json& a = apps[static_cast<std::size_t>(rows[static_cast<std::size_t>(i)])];
        const int x = margin + (i % grid_cols) * (sz + grid_gap), y = y0 + (i / grid_cols - top) * pitch;
        if (i == shop_sel_) {
            for (int g = 3; g >= 1; --g) s.outline(x - 4 - g * 4, y - 4 - g * 4, sz + 8 + g * 8, sz + 8 + g * 8, rgb(167, 123, 255, 40), 20 + g * 4, 4);
            s.outline(x - 5, y - 5, sz + 10, sz + 10, col::accent, 20, 5);
        }
        game_cover(s, x, y, sz, "shop:" + a["id"].as_string(), a["name"].as_string());
        const bool upd = a["update"].as_bool(), inst = !a["installed"]["version"].as_string().empty();
        if (upd || inst) {
            const std::string t = upd ? tr("mise à jour") : tr("installée");
            const int pw = Surface::measure(t, app::small) + 32;
            s.rect(x + 12, y + sz - 46, pw, 34, rgb(10, 8, 24, 230), 17);
            s.text(font_, x + 28, y + sz - 43, t, app::small, rgb(255, 255, 255));
        }
        s.text(font_, x, y + sz + 10, a["name"].as_string(), app::body, col::text, sz);
        s.text(font_, x, y + sz + 46, a["author"].as_string() + (a["version"].as_string().empty() ? std::string() : " · " + a["version"].as_string()), app::small, col::muted, sz);
    }
    if (shop_pills_) draw_footer(s, {{-1, "← → " + std::string(tr("Filtrer"))}, {1, tr("Retour")}});
    else draw_footer(s, {{0, tr("Voir la fiche")}, {-1, "OPTIONS " + std::string(tr("Crédits"))}, {3, tr("Actualiser")}, {2, hub_next_name()}});
}

void Ui::draw_shop_app(Surface& s) {
    const int w = 1920 - margin * 2;
    const pbc::Json* a = nullptr;
    for (const auto& x : shop_apps_["apps"].items()) if (x["id"].as_string() == shop_id_) a = &x;
    if (!a) { draw_title(s, tr("Boutique"), ""); draw_footer(s, {{1, tr("Retour")}}); return; }
    draw_title(s, (*a)["name"].as_string(), (*a)["author"].as_string());
    game_cover(s, margin, 236, grid_tile, "shop:" + shop_id_, (*a)["name"].as_string());
    const int x = margin + grid_tile + 48, tw = w - grid_tile - 48;
    int y = 236;
    auto line = [&](const std::string& k, const std::string& v) {
        if (v.empty()) return;
        s.text(font_, x, y, k, app::small, col::muted, 250);
        s.text(font_, x + 270, y, v, app::small, col::text, tw - 270);
        y += 38;
    };
    line(tr("Version"), (*a)["version"].as_string());
    line(tr("Installée ici"), (*a)["installed"]["version"].as_string().empty() ? std::string() : (*a)["installed"]["version"].as_string() + (shop_adoptable() ? " · " + std::string(tr("installée hors de la Boutique")) : std::string()));
    line(tr("Taille"), (*a)["size"].as_number() > 0 ? size_text(static_cast<std::uint64_t>((*a)["size"].as_number())) : std::string());
    line(tr("Catégorie"), shop_category((*a)["category"].as_string()));
    line(tr("Licence"), shop_app_["license"].as_string().empty() ? std::string(shop_app_loading_ ? tr("Lecture…") : tr("inconnue : pas d'installation")) : shop_app_["license"].as_string());
    line(tr("Code source"), shop_app_["source_repo"].as_string());
    line(tr("Catalogue"), shop_apps_["source"].as_string().empty() ? std::string("ProsperoStore") : shop_apps_["source"].as_string());
    y += 14;
    if (!shop_app_error_.empty()) y += para(s, x, y, shop_app_error_, app::small, col::warn, tw, 2) + 10;
    const std::string desc = shop_app_["description"].as_string().empty() ? (*a)["description"].as_string() : shop_app_["description"].as_string();
    y = std::max(y + para(s, x, y, desc, app::body, col::text, tw, 7), 236 + grid_tile) + 30;
    para(s, margin, y, tr("Le fichier est vérifié avec l'empreinte du catalogue. Cela prouve que c'est le bon fichier, pas qu'il est sans danger."), app::small, col::muted, w, 2);
    const std::string why = center_detail::engine_error(shop_app_, "why");
    const bool mine = shop_job_["app"].as_string() == shop_id_, busy = mine && shop_busy(), can = shop_app_["install_ready"].as_bool() && shop_app_["installable"].as_bool();
    if (busy || (mine && shop_job_["finished"].as_int())) {
        const std::string st = shop_job_["state"].as_string(), err = center_detail::engine_error(shop_job_, "error");
        const char* label = st == "download" ? tr("téléchargement") : st == "done" ? tr("terminée") : st == "failed" ? tr("échec") : st == "cancelled" ? tr("arrêtée") : st == "verify" ? tr("vérification") : tr("installation");
        s.text(font_, margin, 838, err.empty() ? std::string(label) : std::string(label) + " · " + err, app::body, err.empty() ? col::text : col::bad, w);
        if (const double all = shop_job_["bytes_total"].as_number(); busy && all > 0) {
            s.rect(margin + 420, 852, 600, 12, rgb(255, 255, 255, 26), 6);
            s.rect(margin + 420, 852, std::max(8, static_cast<int>(600 * std::min(1.0, shop_job_["bytes_done"].as_number() / all))), 12, col::accent, 6);
        }
    }
    const bool adopt = !busy && shop_adoptable();  // C13
    const std::string t = adopt ? std::string(tr("Gérer ce titre…")) : busy ? std::string(tr("Arrêter…")) : can ? std::string(shop_app_loading_ ? tr("Lecture…") : tr("Installer ici")) : std::string(tr("Installer ici")) + " · " + (why.empty() ? std::string(tr("Attend le moteur")) : why);
    s.text(font_, margin, 914, t, app::body, can || busy || adopt ? col::text : col::muted, w);  // C35 : une ligne d'état ; ✕ dans l'aide du bas
    const char* cross = adopt ? tr("Gérer ce titre…") : busy ? tr("Arrêter…") : tr("Installer ici");
    if (shop_mine_[shop_app_["titleid"].as_string()]["previous"].is_object()) draw_footer(s, {{0, cross}, {-1, "OPTIONS " + std::string(tr("Version d'avant…"))}, {1, tr("Retour")}});
    else draw_footer(s, {{0, cross}, {1, tr("Retour")}});
}

// ---- Installer sur… ------------------------------------------------------------------------------------------------
// L'aperçu, l'envoi, le suivi et le rapport viennent du moteur (/api/v2/deploy) : l'écran grise avec la raison du plan et ne
// devine rien. Les sources : jeux des bibliothèques (/gamelibs/games), images et .pkg d'ici (/images), jeu installé ici, copie
// de sauvegarde d'un disque d'ici. Tout est lu à l'ouverture, rien ensuite (sauf le suivi). Moteur sans /deploy : /install/from.
void Ui::deploy_fetch(std::vector<std::string> paths, std::vector<pbc::Json> got, std::function<void(const std::vector<pbc::Json>&)> done) {
    if (got.size() == paths.size()) { done(got); return; }
    auto step = pending_step_;
    auto mu = pending_mu_;
    const std::string path = paths[got.size()];
    model_.request("GET", path, "", [this, step, mu, paths, got, done](const std::string& e, const pbc::Json& j) {
        std::vector<pbc::Json> next = got;
        next.push_back(j);
        if (!e.empty()) next.back() = pbc::Json();  // une lecture manquée n'arrête pas les autres
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, paths, next, done, n = dep_serial_] { if (dep_ && n == dep_serial_) deploy_fetch(paths, next, done); };
    });
}

void Ui::deploy_reset() {
    dep_ = true; dep_loaded_ = false; dep_busy_ = true; dep_step_ = 0; dep_sel_ = 0; dep_group_ = -1; dep_console_ = false; dep_game_ = false;
    ++dep_serial_;
    dep_error_.clear(); dep_src_.clear(); dep_disks_.clear(); dep_refused_.clear(); dep_dst_.clear(); dep_alts_.clear(); dep_version_.clear();
    dep_jobs_ = pbc::Json();
}

void Ui::deploy_read(std::function<void()> done) {
    deploy_fetch({"/api/v2/deploy", "/api/v2/files/places", "/api/v2/gamelibs/games", "/api/v2/items", "/api/v2/images?measure=0", "/api/v2/saves/overview?full=1"}, {}, [this, done](const std::vector<pbc::Json>& r) {
        dep_legacy_ = !r[0]["jobs"].is_array();
        for (const auto& p : r[1].items()) {
            const std::string id = p["id"].as_string(), kind = p["kind"].as_string();
            if (kind != "here" && kind != "peer") continue;
            std::string inst;
            if (kind == "peer") { const auto a = id.find(':'), b = id.find(':', a == std::string::npos ? 0 : a + 1); if (b != std::string::npos) inst = id.substr(a + 1, b - a - 1); }
            dep_disks_.push_back({id, inst, place_text(p["label"].as_string()), static_cast<std::uint64_t>(p["free"].as_number())});
        }
        if (!r[1].is_array()) dep_error_ = tr("moteur injoignable");
        auto file = [](std::string title, std::string tid, std::string place, std::string label, std::string path, std::uint64_t bytes, bool dir, bool pkg) {
            deploy::Source s;
            s.title = std::move(title); s.tid = std::move(tid); s.place = std::move(place); s.place_label = std::move(label); s.path = std::move(path);
            s.bytes = bytes; s.dir = dir; s.pkg = pkg;
            return s;
        };
        for (const auto& x : r[2]["games"].items())
            dep_src_.push_back(file(x["title"].as_string(), x["title_id"].as_string(), x["place"].as_string(), place_text(x["place_label"].as_string()), x["path"].as_string(),
                                    static_cast<std::uint64_t>(x["size"].as_number()), x["dir"].as_bool(), x["container"].as_string() == "pkg"));
        std::map<std::string, std::uint64_t> bytes;
        for (const auto& it : r[3].items()) {
            std::uint64_t b = 0;
            for (const auto& cp : it["components"].items()) if (cp["part"].as_string() != "save") b += static_cast<std::uint64_t>(cp["bytes"].as_number());
            bytes[it["key"].as_string()] = b;
        }
        for (const auto& x : r[4]["images"].items()) {
            const std::string path = x["path"].as_string(), tid = x["title_id"].as_string();
            if (path.rfind("/user/app/", 0) == 0 || pbc::is_ours(tid)) continue;  // installé par la console, ou nos applis : pas des sources
            bool seen = false;
            for (const auto& y : dep_src_) seen = seen || y.path == path;  // déjà dans une bibliothèque
            if (seen) continue;
            std::uint64_t b = static_cast<std::uint64_t>(x["size"].as_number());
            if (!b) b = bytes[x["item"].as_string()];
            dep_src_.push_back(file(x["title"].as_string().empty() ? tid : x["title"].as_string(), tid, x["disk"]["id"].as_string(), place_text(x["disk"]["label"].as_string()), path, b,
                                    x["kind"].as_string() == "folder", x["container"].as_string() == "pkg"));
        }
        // Les copies de sauvegarde : seulement pour le jeu choisi dans la bibliothèque, de la plus récente à la plus ancienne.
        for (const auto& x : r[5]["entries"].items()) {
            if (!dep_game_ || x["title_id"].as_string() != dep_tid_) continue;
            for (const auto& b : x["backups"].items()) {
                const std::string place = b["place"].as_string(), full = b["bundle"].as_string(), bundle = full.substr(full.rfind('/') == std::string::npos ? 0 : full.rfind('/') + 1);  // le nom du dossier
                if (bundle.empty() || place.rfind("peer", 0) == 0 || place.rfind("remote:", 0) == 0) continue;
                deploy::Source s;
                s.kind = "backup"; s.key = bundle; s.place = place; s.place_label = place_text(b["place_label"].as_string()); s.tid = dep_tid_; s.title = x["title"].as_string();
                dep_backups_.push_back({b["created_unix"].as_int(), s});
            }
        }
        std::sort(dep_src_.begin(), dep_src_.end(), [](const deploy::Source& a, const deploy::Source& b) { return a.title < b.title; });
        dep_busy_ = false; dep_loaded_ = true;
        done();
    });
}

void Ui::open_deploy(bool follow) {
    deploy_reset();
    dep_step_ = follow ? 2 : 0;
    deploy_read([] {});
}

// « Installer sur… » d'un jeu : le jeu installé ici, puis ses fichiers connus, puis ses copies. La première que le moteur accepte.
void Ui::install_game(const Game& g) {
    deploy_reset();
    dep_step_ = 1; dep_game_ = true; dep_tid_ = g.tid; dep_title_ = g.title; dep_pick_ = 0;
    dep_backups_.clear();
    const Game game = g;
    dep_send_ = nullptr;
    for (const auto& w : g.where) if (snap_->consoles[static_cast<std::size_t>(w.console)].here) dep_send_ = [this, game] { dep_ = false; send_game(game); };
    deploy_read([this, game] {
        for (const auto& w : game.where)
            if (snap_->consoles[static_cast<std::size_t>(w.console)].here && !w.key.empty()) {
                deploy::Source s;
                s.kind = "item"; s.key = w.key; s.title = game.title; s.tid = game.tid; s.bytes = w.bytes;
                s.place_label = console_name(snap_->consoles[static_cast<std::size_t>(w.console)]);
                if (!dep_legacy_) dep_alts_.push_back(s);
            }
        for (const auto& s : dep_src_) if (s.tid == game.tid) dep_alts_.push_back(s);
        std::sort(dep_backups_.begin(), dep_backups_.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        if (!dep_legacy_) for (const auto& b : dep_backups_) dep_alts_.push_back(b.second);
        dep_src_ = dep_alts_;
        dep_pick_ = 0;
        if (dep_src_.empty()) { dep_error_ = tr("Ce jeu n'est que sur une autre PS5 : ouvrez PS5 Center sur elle pour l'installer ailleurs."); return; }
        deploy_plan();
    });
}

// L'aperçu de la source choisie : une ligne par PS5, dite par le moteur.
void Ui::deploy_plan() {
    dep_dst_.clear(); dep_group_ = -1; dep_error_.clear(); dep_version_.clear();
    if (dep_legacy_) { deploy_targets(); return; }
    pbc::Json b = pbc::Json::object(), ts = pbc::Json::array();
    for (const auto& c : snap_->consoles) {
        if (!c.here && c.id.empty()) continue;
        pbc::Json t = pbc::Json::object();
        t.set("instance", c.here ? std::string("here") : c.id); t.set("place", "");
        ts.push(t);
    }
    b.set("source", dep_src_[static_cast<std::size_t>(dep_pick_)].json()); b.set("targets", ts);
    dep_busy_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/deploy/plan", b.dump(), [this, step, mu, n = dep_serial_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n] {
            if (!dep_ || n != dep_serial_) return;
            dep_busy_ = false;
            if (!e.empty()) {
                if (dep_first_error_.empty() || dep_pick_ == 0) dep_first_error_ = e;
                if (dep_game_ && dep_pick_ + 1 < static_cast<int>(dep_src_.size())) { ++dep_pick_; deploy_plan(); return; }  // la source suivante
                dep_error_ = dep_first_error_;  // la raison de la première, la plus naturelle
                return;
            }
            auto& src = dep_src_[static_cast<std::size_t>(dep_pick_)];
            src.bytes = static_cast<std::uint64_t>(j["bytes"].as_number());
            src.pkg = j["kind"].as_string() == "pkg";
            dep_version_ = j["version"].as_string();
            for (const auto& t : j["targets"].items()) {
                if (src.pkg && t["as"].size() == 1 && t["as"][std::size_t{0}].as_string() == "console") dep_console_ = true;
                dep_only_console_ = src.pkg && t["as"].size() == 1;
                dep_dst_.push_back(deploy_row(t));
            }
        };
    });
}

deploy::Target Ui::deploy_row(const pbc::Json& t) {
    deploy::Target r;
    r.instance = t["instance"].as_string();
    for (int i = 0; i < static_cast<int>(snap_->consoles.size()); ++i) {
        const Console& c = snap_->consoles[static_cast<std::size_t>(i)];
        if ((c.here ? std::string("here") : c.id) == r.instance) { r.console = i; r.name = console_name(c); }
    }
    if (r.name.empty()) r.name = t["name"].as_string();
    r.disk = t["dst"].as_string(); r.disk_label = t["place_label"].as_string();
    if (const std::string n = t["name"].as_string() + " · "; r.disk_label.rfind(n, 0) == 0) r.disk_label.erase(0, n.size());  // « Salon · Interne » : le nom est déjà sur la ligne
    r.disk_label = place_text(r.disk_label);  // 4/12 : « Interne » traduit
    r.free = static_cast<std::uint64_t>(t["free"].as_number()); r.need = static_cast<std::uint64_t>(t["need"].as_number());
    r.possible = t["ok"].as_bool();
    r.why = center_detail::engine_error(t, "why");
    r.wait = !r.possible && t["known"].as_bool() && !t["online"].as_bool() && !t["there"]["present"].as_bool();
    if (r.wait) { r.possible = true; r.why = tr("éteinte : partira à son retour"); r.disk.clear(); r.disk_label.clear(); }
    return r;
}

// ← → : le disque suivant de cette PS5, revu par le moteur.
void Ui::deploy_next_disk(int d) {
    auto& t = dep_dst_[static_cast<std::size_t>(dep_sel_)];
    std::vector<const deploy::Disk*> mine;
    int at = 0;
    for (const auto& x : dep_disks_) if (x.instance == (t.instance == "here" ? std::string() : t.instance)) { if (x.id == t.disk) at = static_cast<int>(mine.size()); mine.push_back(&x); }
    if (mine.size() < 2 || t.wait) return;
    const std::string place = mine[static_cast<std::size_t>((at + d + static_cast<int>(mine.size())) % static_cast<int>(mine.size()))]->id, inst = t.instance;
    pbc::Json b = pbc::Json::object(), ts = pbc::Json::array(), x = pbc::Json::object();
    x.set("instance", inst); x.set("place", place); ts.push(x);
    b.set("source", dep_src_[static_cast<std::size_t>(dep_pick_)].json()); b.set("targets", ts);
    dep_busy_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("POST", "/api/v2/deploy/plan", b.dump(), [this, step, mu, inst, n = dep_serial_](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, inst, n] {
            if (!dep_ || n != dep_serial_) return;
            dep_busy_ = false;
            if (!e.empty()) { toast(e); return; }
            for (auto& r : dep_dst_) if (r.instance == inst) { const bool on = r.on; r = deploy_row(j["targets"][std::size_t{0}]); r.on = on && r.possible; }
        };
    });
}

// Moteur sans /deploy : l'aperçu se fait ici, une ligne par console et son disque le plus libre.
void Ui::deploy_targets() {
    const deploy::Source& src = dep_src_[static_cast<std::size_t>(dep_pick_)];
    for (int i = 0; i < static_cast<int>(snap_->consoles.size()); ++i) {
        const Console& c = snap_->consoles[static_cast<std::size_t>(i)];
        deploy::Target t;
        t.console = i;
        t.name = console_name(c);
        t.need = deploy::need(src);
        bool same = false, any = false;
        for (const auto& d : dep_disks_) {
            if (d.instance != (c.here ? std::string() : c.id)) continue;
            if (c.here && d.id == src.place) { same = true; continue; }
            if (!any || d.free > t.free) { any = true; t.free = d.free; t.disk = d.id; t.disk_label = d.label; }
        }
        const bool there = !src.tid.empty() && snap_->has_title.count(std::to_string(i) + "|" + src.tid) != 0;
        if (!c.online) t.why = tr("Éteinte ou injoignable");
        else if (there) t.why = tr("déjà là");
        else if (c.fg_game) t.why = tr("partie en cours");
        else if (!any) t.why = same ? tr("déjà sur ce disque") : tr("aucun disque vu d'ici");
        else if (!src.bytes) t.why = tr("taille inconnue");
        else if (t.free < t.need) t.why = tr("pas assez de place");
        t.possible = t.why.empty();
        dep_dst_.push_back(std::move(t));
    }
}

void Ui::deploy_launch(std::vector<deploy::Target> todo, std::size_t i) {
    const deploy::Source src = dep_src_[static_cast<std::size_t>(dep_pick_)];
    auto step = pending_step_;
    auto mu = pending_mu_;
    pbc::Json b = pbc::Json::object();
    if (!dep_legacy_) {
        pbc::Json ts = pbc::Json::array();
        bool wait = false;
        for (const auto& t : todo) {
            pbc::Json x = pbc::Json::object();
            x.set("instance", t.instance); x.set("place", t.disk);
            if (src.pkg) x.set("as", dep_console_ ? "console" : "pkg");
            wait = wait || t.wait;
            ts.push(x);
        }
        b.set("source", src.json()); b.set("targets", ts); b.set("wait_offline", wait); b.set("replace", false);
        model_.request("POST", "/api/v2/deploy", b.dump(), [this, step, mu](const std::string& e, const pbc::Json&) {
            std::lock_guard<std::mutex> l(*mu);
            *step = [this, e] {
                dep_busy_ = false;
                if (!e.empty()) { toast(e); return; }
                dep_step_ = 2; dep_sel_ = 0; dep_next_ = 0; dep_jobs_ = pbc::Json();
            };
        });
        return;
    }
    if (i >= todo.size()) { dep_busy_ = false; dep_step_ = 2; dep_sel_ = 0; dep_next_ = 0; dep_jobs_ = pbc::Json(); return; }
    b.set("src_place", src.place); b.set("path", src.path); b.set("dir", src.dir); b.set("dst_place", todo[i].disk);
    b.set("how", src.pkg && dep_console_ ? "console" : "mount"); b.set("as", src.pkg ? (dep_console_ ? "console" : "pkg") : "image");
    b.set("size", static_cast<std::int64_t>(src.bytes)); b.set("title", src.title);
    model_.request("POST", "/api/v2/install/from", b.dump(), [this, step, mu, todo, i](const std::string& e, const pbc::Json&) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, todo, i] {
            if (!e.empty()) dep_refused_.push_back(trf("%s : %s", todo[i].name.c_str(), e.c_str()));
            deploy_launch(todo, i + 1);
        };
    });
}

void Ui::deploy_poll() {
    dep_busy_ = true;
    auto step = pending_step_;
    auto mu = pending_mu_;
    const bool legacy = dep_legacy_;
    model_.request("GET", legacy ? "/api/v2/tasks?brief=1" : "/api/v2/deploy", "", [this, step, mu, legacy, n = dep_serial_](const std::string& e, const pbc::Json& j) {
        pbc::Json jobs = pbc::Json::array();
        if (!legacy) { if (j["jobs"].is_array()) jobs = j["jobs"]; }
        else for (const auto& t : j["tasks"].items()) {  // une installation = un envoi d'une seule PS5
            if (t["type"].as_string() != "install_job") continue;
            pbc::Json o = pbc::Json::object(), x = pbc::Json::object(), ts = pbc::Json::array();
            const std::string st = t["state"].as_string();
            x.set("name", t["target"]); x.set("state", st == "running" ? t["step"].as_string() : st == "queued" ? std::string("waiting") : st); x.set("confirmed", true);
            x.set("error", t["error"]); x.set("bytes_done", t["progress"]["bytes_done"]); x.set("bytes_total", t["progress"]["bytes_total"]);
            ts.push(x);
            o.set("id", t["id"]); o.set("title", t["title"]); o.set("targets", ts); o.set("finished", st == "running" || st == "queued" ? 0 : 1);
            jobs.push(o);
        }
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, jobs, n] {
            if (!dep_ || n != dep_serial_) return;
            dep_busy_ = false;
            bool live = false;
            for (const auto& x : jobs.items()) live = live || !x["finished"].as_int();
            dep_next_ = now_ + (live ? 3000 : 15000);  // 3 s pendant un envoi, 15 s sinon
            if (e.empty()) dep_jobs_ = jobs; else if (!dep_jobs_.is_array()) dep_jobs_ = pbc::Json::array();
        };
    });
}

// Le suivi à plat : une ligne par PS5 de chaque envoi.
std::vector<std::pair<int, int>> Ui::deploy_lines() const {
    std::vector<std::pair<int, int>> r;
    for (int i = 0; i < static_cast<int>(dep_jobs_.size()); ++i)
        for (int k = 0; k < static_cast<int>(dep_jobs_[static_cast<std::size_t>(i)]["targets"].size()); ++k) r.push_back({i, k});
    return r;
}

void Ui::deploy_act(const pbc::Json& job, const pbc::Json& t) {
    const std::string id = job["id"].as_string(), st = t["state"].as_string(), title = job["title"].as_string();
    const bool live = !deploy_over(st), again = st == "failed" || st == "cancelled" || st == "refused";
    pbc::Json b = pbc::Json::object();
    if (dep_legacy_) {
        if (!live) return;
        b.set("id", id);
        const std::string body = b.dump();
        open_dialog(trf("Arrêter l'installation de « %s » ?", title.c_str()), t["name"].as_string(),
                    {{tr("Arrêter"), [this, body] { run("POST", "/api/v2/installs/cancel", body, tr("Arrêt demandé")); dep_next_ = 0; }, true}, {tr("Annuler"), nullptr}});
        return;
    }
    b.set("instance", t["instance"]);
    const std::string body = b.dump(), base = "/api/v2/deploy/" + id, name = deploy_name(t);
    std::vector<Choice> ch;
    if (live) ch.push_back({trf("Arrêter sur %s", name.c_str()), [this, base, body] { run("POST", base + "/cancel", body, tr("Arrêt demandé")); dep_next_ = 0; }, true});
    if (again) ch.push_back({trf("Relancer sur %s", name.c_str()), [this, base, body] { run("POST", base + "/retry", body, tr("Relance demandée")); dep_next_ = 0; }});
    if (!job["finished"].as_int() && job["targets"].size() > 1) ch.push_back({tr("Tout arrêter"), [this, base] { run("POST", base + "/cancel", "{}", tr("Arrêt demandé")); dep_next_ = 0; }, true});
    if (job["finished"].as_int()) ch.push_back({tr("Retirer du rapport"), [this, base] { run("POST", base + "/remove", "{}", tr("Retiré du rapport")); dep_next_ = 0; }});
    ch.push_back({tr("Annuler"), nullptr});
    const std::string err = center_detail::engine_error(t, "error");
    open_dialog(title, again ? (err.empty() ? std::string() : err + "\n") + tr("Relancer recommence la copie du début.") : err, std::move(ch));  // une confirmation : « Annuler » d'abord
}

std::string Ui::deploy_name(const pbc::Json& t) const {
    const std::string inst = t["instance"].as_string();
    if (!inst.empty()) for (const auto& c : snap_->consoles) if ((c.here ? std::string("here") : c.id) == inst) return console_name(c);
    return t["name"].as_string();
}

void Ui::input_deploy(std::uint32_t k) {
    if (k & key::circle) {
        if (dep_busy_ && dep_step_ == 1 && !dep_dst_.empty()) return;
        if (dep_step_ == 1 && !dep_game_) { ++dep_serial_; dep_busy_ = false; dep_error_.clear(); dep_step_ = 0; dep_sel_ = dep_pick_; }
        else { ++dep_serial_; dep_busy_ = false; dep_ = false; }
        return;
    }
    if (!dep_loaded_) return;
    const auto lines = dep_step_ == 2 ? deploy_lines() : std::vector<std::pair<int, int>>();
    const int n = static_cast<int>(dep_step_ == 0 ? dep_src_.size() : dep_step_ == 1 ? dep_dst_.size() : lines.size());
    if (k & key::down) dep_sel_ = std::max(0, std::min(n - 1, dep_sel_ + 1));
    if (k & key::up) dep_sel_ = std::max(0, dep_sel_ - 1);
    if (dep_step_ < 2 && (k & key::options)) { dep_step_ = 2; dep_sel_ = 0; dep_next_ = 0; dep_game_ = false; return; }
    if (dep_step_ == 1 && n == 0 && !dep_busy_ && (k & key::cross) && dep_game_ && dep_send_) { dep_send_(); return; }
    if (!n) return;
    if (dep_step_ == 0 && (k & key::cross)) { dep_pick_ = dep_sel_; dep_step_ = 1; dep_sel_ = 0; dep_console_ = false; dep_first_error_.clear(); deploy_plan(); return; }
    if (dep_step_ == 1 && !dep_busy_) {
        const deploy::Source& src = dep_src_[static_cast<std::size_t>(dep_pick_)];
        if (k & key::cross) {
            auto& t = dep_dst_[static_cast<std::size_t>(dep_sel_)];
            if (t.possible) t.on = !t.on; else toast(trf("%s : %s", t.name.c_str(), t.why.c_str()));
        }
        if ((k & (key::left | key::right)) && !dep_legacy_) { deploy_next_disk(k & key::right ? 1 : -1); return; }
        if ((k & key::l2) && src.pkg && !dep_only_console_) dep_console_ = !dep_console_;
        if (k & key::r2) {  // R2 : groupe suivant — ses consoles possibles cochées, puis toutes, puis aucune (□ : jamais une action)
            const auto& views = group_views();
            const int groups = views.size() > 1 ? static_cast<int>(views.size()) : 0;
            dep_group_ = dep_group_ + 1 > groups + 1 ? 0 : dep_group_ + 1;
            for (auto& t : dep_dst_) {
                bool in = dep_group_ == groups;
                if (dep_group_ < groups) for (int i : views[static_cast<std::size_t>(dep_group_)].idx) in = in || i == t.console;
                t.on = in && t.possible;
            }
            toast(dep_group_ < groups ? views[static_cast<std::size_t>(dep_group_)].name : dep_group_ == groups ? std::string(tr("Toutes les PS5 possibles")) : std::string(tr("Aucune")));
        }
        if (k & key::triangle) {
            std::vector<deploy::Target> todo;
            std::string names;
            for (const auto& t : dep_dst_) if (t.on) { names += (names.empty() ? "" : ", ") + t.name; todo.push_back(t); }
            if (todo.empty()) { toast(tr("Cochez au moins une PS5.")); return; }
            const std::string total = size_text(src.bytes * todo.size());
            open_dialog(trf("Installer « %s » sur %d PS5 ?", src.title.c_str(), static_cast<int>(todo.size())),
                        trf("%s · %s à copier en tout. Chaque copie est vérifiée, puis le jeu est installé. Rien n'est supprimé ici.", names.c_str(), total.c_str()),
                        {{tr("Installer"), [this, todo] { dep_busy_ = true; dep_refused_.clear(); deploy_launch(todo, 0); }}, {tr("Annuler"), nullptr}});
        }
    }
    if (dep_step_ == 2 && (k & key::cross)) {
        const auto [a, b] = lines[static_cast<std::size_t>(std::clamp(dep_sel_, 0, n - 1))];
        const pbc::Json& job = dep_jobs_[static_cast<std::size_t>(a)];
        deploy_act(job, job["targets"][static_cast<std::size_t>(b)]);
    }
}

void Ui::draw_deploy(Surface& s) {
    const int w = 1920 - margin * 2, y0 = 236;
    if (dep_step_ < 2 && !dep_loaded_) {
        draw_title(s, dep_step_ == 1 && dep_game_ ? trf("Installer « %s »", dep_title_.c_str()) : std::string(tr("Installer un jeu")), tr("Lecture…"));
        draw_footer(s, {{1, tr("Retour")}});
        return;
    }
    if (dep_step_ == 0) {
        const int n = static_cast<int>(dep_src_.size());
        draw_title(s, tr("Installer un jeu"), dep_error_.empty() ? (n ? trf("%d jeux, .pkg ou homebrews", n) : std::string()) : dep_error_);
        dep_sel_ = std::clamp(dep_sel_, 0, std::max(0, n - 1));
        if (!n && dep_error_.empty()) para(s, margin, y0, bc_missing() ? tr("Rien à déployer : installez Backup Center pour ajouter une bibliothèque de jeux, ou mettez un .pkg ou une image sur cette PS5.") : tr("Rien à déployer : ajoutez une bibliothèque de jeux dans Backup Center, ou mettez un .pkg ou une image sur cette PS5."), app::body, col::muted, w, 3);
        int y = y0;
        for (int i = std::max(0, dep_sel_ - 6); i < n && y < 920; ++i) {
            const auto& x = dep_src_[static_cast<std::size_t>(i)];
            card(s, margin, y, w, 88, i == dep_sel_);
            game_cover(s, margin + 14, y + 12, 64, x.tid, x.title);
            s.text(font_, margin + 96, y + 12, x.title, app::body, col::text, 1100);
            s.text(font_, margin + 96, y + 52, (x.tid.empty() ? std::string() : x.tid + " · ") + (x.bytes ? size_text(x.bytes) : std::string(tr("taille inconnue"))) + " · " + x.place_label, app::small, col::muted, 1100);
            pill(s, margin + w - 28, y + 44, x.pkg ? std::string(".pkg") : x.dir ? std::string(tr("dossier")) : std::string(tr("image")), col::light);
            y += 100;
        }
        draw_footer(s, {{n ? 0 : -1, n ? tr("Installer sur…") : ""}, {-1, "OPTIONS " + std::string(tr("Suivi"))}, {1, tr("Retour")}});
        return;
    }
    if (dep_step_ == 1) {
        const bool any = dep_pick_ < static_cast<int>(dep_src_.size());
        const std::string title = dep_game_ ? dep_title_ : any ? dep_src_[static_cast<std::size_t>(dep_pick_)].title : std::string();
        draw_title(s, trf("Installer « %s »", title.c_str()), "");
        if (dep_dst_.empty()) {
            if (dep_busy_) s.text(font_, margin, y0, tr("Le moteur vérifie chaque PS5…"), app::body, col::muted);
            else {
                const int ey = y0 + para(s, margin, y0, dep_error_, app::body, col::warn, w, 4) + 20;  // para rend la hauteur
                if (dep_game_ && dep_send_) para(s, margin, ey, tr("Vous pouvez encore l'envoyer par une copie : « Mettre aussi sur… »."), app::body, col::muted, w, 2);
            }
            if (!dep_busy_ && dep_game_ && dep_send_) draw_footer(s, {{0, tr("Mettre aussi sur…")}, {1, tr("Retour")}, {-1, "OPTIONS " + std::string(tr("Suivi"))}});
            else draw_footer(s, {{1, tr("Retour")}, {-1, "OPTIONS " + std::string(tr("Suivi"))}});
            return;
        }
        const auto& src = dep_src_[static_cast<std::size_t>(dep_pick_)];
        int on = 0;
        for (const auto& t : dep_dst_) on += t.on;
        // Le jeu, en tête : jaquette, taille, d'où il part.
        game_cover(s, margin, y0 - 20, 132, src.tid, src.title);
        s.text(font_, margin + 160, y0 - 12, dep_busy_ ? std::string(tr("Le moteur vérifie chaque PS5…")) : on ? trf("Sur %d PS5 · %s à copier", on, size_text(src.bytes * static_cast<std::uint64_t>(on)).c_str()) : std::string(tr("Sur quelles PS5 ?")), app::large, col::text, w - 160);
        s.text(font_, margin + 160, y0 + 44, size_text(src.bytes) + (dep_version_.empty() ? std::string() : " · " + trf("Version %s", dep_version_.c_str())) + (src.place_label.empty() ? std::string() : " · " + trf("depuis %s", src.place_label.c_str())), app::small, col::muted, w - 160);
        if (src.pkg) s.text(font_, margin + 160, y0 + 80, trf("Façon : %s", dep_console_ ? tr("installé par la console") : tr("lancé depuis son .pkg")) + (dep_only_console_ ? "" : " (L2)"), app::small, col::light, w - 160);
        dep_sel_ = std::clamp(dep_sel_, 0, std::max(0, static_cast<int>(dep_dst_.size()) - 1));
        int y = y0 + 144;
        for (int i = std::max(0, dep_sel_ - 4); i < static_cast<int>(dep_dst_.size()) && y < 900; ++i) {
            const auto& t = dep_dst_[static_cast<std::size_t>(i)];
            card(s, margin, y, w, 100, i == dep_sel_, !t.possible);
            s.rect(margin + 28, y + 36, 28, 28, t.on ? col::accent : rgb(255, 255, 255, 26), 8);
            if (t.on) s.text(font_, margin + 33, y + 32, "✓", app::body, rgb(20, 10, 46));
            s.text(font_, margin + 84, y + 16, t.name, app::body, t.possible ? col::text : col::muted, 700);
            s.text(font_, margin + 84, y + 58, t.disk_label.empty() ? std::string() : t.disk_label + " · " + trf("%s libres", size_text(t.free).c_str()), app::small, col::muted, 700);
            const std::string p = t.why.empty() ? std::string(tr("prête")) : t.why;
            pill(s, margin + w - 28, y + 50, p, !t.possible ? col::warn : t.why.empty() ? col::ok : col::light);
            y += 112;
        }
        if (dep_legacy_) draw_footer(s, {{0, tr("Cocher")}, {3, tr("Installer…")}, {-1, "R2 " + std::string(tr("Groupe suivant"))}, {1, tr("Retour")}});
        else draw_footer(s, {{0, tr("Cocher")}, {3, tr("Installer…")}, {-1, "R2 " + std::string(tr("Groupe suivant"))}, {-1, "←→ " + std::string(tr("Disque"))}, {1, tr("Retour")}});
        return;
    }
    const auto lines = deploy_lines();
    const int n = static_cast<int>(lines.size());
    draw_title(s, tr("Installations"), !dep_jobs_.is_array() ? std::string(tr("Lecture…")) : trf("Jeux envoyés : %d", static_cast<int>(dep_jobs_.size())));
    dep_sel_ = std::clamp(dep_sel_, 0, std::max(0, n - 1));
    int y = y0;
    for (const auto& r : dep_refused_) { s.text(font_, margin, y, trf("Refusé : %s", r.c_str()), app::small, col::bad, w); y += 34; }
    if (dep_jobs_.is_array() && !n && dep_refused_.empty()) s.text(font_, margin, y, tr("Aucune installation."), app::body, col::muted);
    int first = std::max(0, dep_sel_ - 4), last = -1;
    while (first > 0 && lines[static_cast<std::size_t>(first)].second != 0 && dep_sel_ - first < 5) --first;  // commence par l'en-tête de son jeu si possible
    for (int i = first; i < n; ++i) {
        const auto [a, b] = lines[static_cast<std::size_t>(i)];
        const pbc::Json& job = dep_jobs_[static_cast<std::size_t>(a)];
        const bool head = a != last;
        if (y + (head ? 100 : 0) + 84 > 1000) break;
        if (head) {
            if (last >= 0) y += 16;
            const std::string title = job["title"].as_string(), from = job["source_label"].as_string();
            game_cover(s, margin, y, 64, job["title_id"].as_string(), title);
            s.text(font_, margin + 84, y + 2, title, app::body, col::text, 900);
            std::string sub = job["created"].as_int() ? ago(job["created"].as_int()) : std::string();
            if (!from.empty()) sub += (sub.empty() ? "" : " · ") + trf("depuis %s", from.c_str());
            s.text(font_, margin + 84, y + 38, sub, app::small, col::muted, 900);
            y += 84;
            last = a;
        }
        const pbc::Json& t = job["targets"][static_cast<std::size_t>(b)];
        const std::string st = t["state"].as_string(), err = center_detail::engine_error(t, "error");
        const double all = t["bytes_total"].as_number(), got = t["bytes_done"].as_number();
        const bool moving = st == "copy" || st == "verify";
        std::string where = t["place_label"].as_string();
        if (const std::string n = t["name"].as_string() + " · "; where.rfind(n, 0) == 0) where.erase(0, n.size());
        card(s, margin + 84, y, w - 84, 76, i == dep_sel_);
        s.text(font_, margin + 112, y + (err.empty() ? 22 : 8), deploy_name(t), app::body, col::text, 560);
        if (!err.empty()) s.text(font_, margin + 112, y + 44, err, app::small, col::bad, 1100);
        else s.text(font_, margin + 690, y + 24, moving && t["bps"].as_number() > 0 ? size_text(static_cast<std::uint64_t>(t["bps"].as_number())) + "/s" + (t["eta"].as_int() > 0 ? " · " + trf("reste %s", minutes_text(std::max<std::int64_t>(1, t["eta"].as_int() / 60)).c_str()) : std::string()) : where, app::small, col::muted, 330);
        if (moving && all > 0) {
            s.rect(margin + w - 660, y + 32, 320, 12, rgb(255, 255, 255, 26), 6);
            s.rect(margin + w - 660, y + 32, std::max(8, static_cast<int>(320 * std::min(1.0, got / all))), 12, col::accent, 6);
        }
        const bool good = st == "done" || st == "already";
        pill(s, margin + w - 24, y + 38, deploy_state(t), good ? col::ok : st == "failed" || st == "refused" ? col::bad : st == "cancelled" ? col::warn : col::light);
        y += 84;
    }
    if (n) draw_footer(s, {{0, tr("Arrêter, relancer, retirer…")}, {1, tr("Retour")}});
    else draw_footer(s, {{1, tr("Retour")}});
}

// 2/12 : la fenêtre de Backup Center (window_kit.hpp), en violet. Titre (deux lignes au plus) dans le bandeau, la phrase
// en dessous, les choix en groupes séparés d'un filet (ce qui efface en rouge, « Fermer » en dernier), la ligne choisie
// remplie et entourée, l'aide ✕ Choisir · ○ Fermer dans la fenêtre ; la hauteur suit le contenu.
void Ui::draw_dialog(Surface& s) {
    const auto& d = *dialog_;
    if (!d.news.empty()) { draw_whats_new(s); return; }
    namespace win = app::win;
    const auto& P = window_palette();
    app::win::veil(s, rgb(12, 8, 30), rgb(0, 0, 0, 140));  // 2/12 : tout l'écran, bande de l'aide du bas comprise
    const int total = static_cast<int>(d.choices.size());
    int widest = Surface::measure(d.title, app::large) + 96;  // assez large pour le titre et chaque ligne, entre 760 et 1760
    for (const auto& c : d.choices) widest = std::max(widest, Surface::measure(c.label, app::body) + 116);
    const int w = std::max(d.note.empty() ? 760 : 1000, std::min(1760, widest));
    auto note = win::wrap<Surface>(d.note, app::small, w - 80);
    if (note.size() > 12) note.resize(12);
    auto title = win::wrap<Surface>(d.title, app::large, w - 80);
    if (title.size() > 2) title.resize(2);
    if (title.empty()) title.emplace_back();
    const int tlh = Surface::line_height(app::large) + 6, extra = static_cast<int>(title.size() - 1) * tlh;
    const int note_h = note.empty() ? 0 : static_cast<int>(note.size()) * 36 + 16;
    const int room = (app::screen_h - 80 - 150 - extra - note_h - 44) / win::row_h;  // ce qui tient dans l'écran
    const int shown = std::min(total, std::max(3, std::min(9, room))), first = std::max(0, std::min(d.sel - shown / 2, total - shown));
    int seps = 0;
    for (int i = first + 1; i < first + shown; ++i) {
        const Choice &p = d.choices[static_cast<std::size_t>(i - 1)], &c = d.choices[static_cast<std::size_t>(i)];
        const int a = choice_kind(p), b = choice_kind(c);
        if ((a != b || p.group != c.group) && !(i == 1 && a == 2)) ++seps;  // « Annuler » en tête d'une confirmation : pas de filet
    }
    const int h = 150 + extra + note_h + shown * win::row_h + 44 + seps * 14, x = (app::screen_w - w) / 2, y = (app::screen_h - h) / 2;
    win::frame(s, x, y, w, h, P, win::band_h + extra);
    for (std::size_t i = 0; i < title.size(); ++i) s.text(font_, x + 40, y + 30 + static_cast<int>(i) * tlh, title[i], app::large, col::text, w - 80);
    for (std::size_t i = 0; i < note.size(); ++i) s.text(font_, x + 40, y + 96 + extra + static_cast<int>(i) * 36, note[i], app::small, col::muted, w - 80);
    const int top = y + 104 + extra + note_h;
    if (first > 0) s.text(font_, x + w - 64, top - 34, "▲", app::small, col::muted);
    int gap = 0;
    for (int i = 0; i < shown; ++i) {
        const int idx = first + i;
        const Choice& c = d.choices[static_cast<std::size_t>(idx)];
        const int kd = choice_kind(c);
        if (i > 0) {
            const Choice& pc = d.choices[static_cast<std::size_t>(idx - 1)];
            const int prev = choice_kind(pc);
            if ((prev != kd || pc.group != c.group) && !(idx == 1 && prev == 2)) { gap += 14; win::separator(s, x, top + i * win::row_h + gap - 10, w, P); }
        }
        const int yy = top + i * win::row_h + gap;
        const bool f = idx == d.sel;
        if (f) win::selected(s, x, yy, w, P, kd == 1);
        const std::uint32_t tc = kd == 1 ? col::bad : f ? col::text : col::muted;
        const int lw = w - 104;
        if (Surface::measure(c.label, app::body) <= lw) s.text(font_, x + 52, yy + 11, c.label, app::body, tc, lw);
        else s.text(font_, x + 52, yy + 14, c.label, app::small, tc, lw);  // les langues longues : plus petit plutôt que coupé
    }
    if (first + shown < total) s.text(font_, x + w - 64, y + h - win::legend_h - 40, "▼", app::small, col::muted);
    win::legend(s, font_, x, y, w, h, tr("Choisir"), tr("Fermer"), P);
}

// « Quoi de neuf » : la fenêtre de Backup Center à l'identique (bandeau, versions, ligne de soutien, aide dans la fenêtre).
void Ui::draw_whats_new(Surface& s) {
    namespace win = app::win;
    const auto& P = window_palette();
    app::win::veil(s, rgb(12, 8, 30), rgb(0, 0, 0, 140));  // 2/12 : tout l'écran, bande de l'aide du bas comprise
    const int x = 300, w = 1320, top = 110, h = 860;
    win::frame(s, x, top, w, h, P);
    s.text(font_, x + 48, top + 28, tr("Quoi de neuf"), app::large, col::text);
    int cy = top + 120;
    win::changelog(s, font_, dialog_->news, x + 48, cy, w - 96, top + h - 64 - 96, P);
    // Une seule ligne, jamais une fenêtre de plus : le soutien est dans Paramètres.
    const int sy = top + h - 64 - 84;
    s.rect(x + 24, sy - 14, w - 48, 2, col::line, 1);
    s.text(font_, x + 48, sy, "\xE2\x99\xA5", app::small, rgb(255, 94, 91));
    const auto lines = win::wrap<Surface>(tr("PS5 Center reste gratuit. Si l'appli vous aide, vous pouvez soutenir son développement : Paramètres › Soutenir le projet."), app::small, w - 130);
    for (std::size_t i = 0; i < lines.size() && i < 2; ++i) s.text(font_, x + 82, sy + static_cast<int>(i) * 30, lines[i], app::small, col::muted, w - 130);
    win::legend(s, font_, x, top, w, h, tr("Compris"), tr("Fermer"), P);
}

void Ui::draw_toast(Surface& s) {
    const int w = std::min(1400, Surface::measure(toast_, app::body) + 64), x = (app::screen_w - w) / 2, y = 920;
    s.rect(x, y, w, 64, rgb(40, 30, 88), 32);
    s.outline(x, y, w, 64, col::accent, 32, 2);
    s.text(font_, x + 32, y + 14, toast_, app::body, col::text, w - 64);
}

void Ui::draw_engine_wait(Surface& s) {
    const int w = 1100, h = 300, x = (app::screen_w - w) / 2, y = 330;
    card(s, x, y, w, h, false);
    const bool old = snap_->too_old();
    const char* title = old ? tr("Mettez à jour Backup Center (moteur trop ancien)")
                        : engine_ == Engine::missing ? tr("Aucun moteur trouvé")
                        : engine_ == Engine::no_loader ? tr("Le chargeur d'ELF ne répond pas")
                        : engine_ == Engine::disabled ? tr("Démarrage du moteur coupé")
                        : engine_ == Engine::failed ? tr("Le moteur ne démarre pas")
                        : snap_->ever_connected ? tr("Moteur en cours de redémarrage…") : tr("Démarrage du moteur…");
    const char* text = old ? tr("Ce PS5 Center a besoin d'un Backup Center plus récent. Mettez Backup Center à jour (Paramètres › Mises à jour), puis revenez ici.")
                       : engine_ == Engine::missing ? tr("Le moteur de PS5 Center est introuvable. Réinstallez PS5 Center (ou Backup Center), puis revenez ici.")
                       : engine_ == Engine::no_loader ? tr("Le port 9021 de cette PS5 est muet : lancez d'abord votre débridage. PS5 Center réessaie tout seul toutes les 15 secondes.")
                       : engine_ == Engine::disabled ? tr("« Démarrage du moteur » est réglé sur « aucun » dans Backup Center : PS5 Center le respecte. Lancez le moteur vous-même ; il sera retrouvé tout seul.")
                       : engine_ == Engine::failed ? tr("Lancé 3 fois sans suite : il ne répond pas, ou il s'arrête aussitôt. Son journal : /data/pbc-backup-center/logs/engine.log. Vous pouvez réessayer.")
                       : snap_->ever_connected ? tr("Le moteur s'est arrêté. Après une mise à jour, il revient tout seul ; sinon PS5 Center le relance, 3 fois au plus.")
                       : tr("PS5 Center démarre son moteur (le même que Backup Center).");
    s.text(font_, x + 40, y + 40, title, app::large, !old && engine_ != Engine::starting ? col::warn : col::text);
    para(s, x + 40, y + 100, text, app::body, col::muted, w - 80, 4);
}

void Ui::draw(app::Surface& out) {
    Surface s(out);  // rtl_layout coupé : chaque appel passe tel quel
    if (backdrop_theme_ != theme::current) { backdrop_.clear(); backdrop_theme_ = theme::current; }
    if (s.mirrored() != backdrop_mirrored_) { backdrop_.clear(); backdrop_mirrored_ = s.mirrored(); }  // le fond gardé suit le sens
    draw_all(s);
}

void Ui::draw_all(Surface& s) {
    if (showcase_) { draw_showcase(s); return; }  // 0.3 : la vitrine prend tout l'écran
    if (watch_) { draw_watch(s); if (dialog_) draw_dialog(s); return; }  // C22 : plein écran
    // C27 : sur l'Accueil, le fond prend la grande image floue du jeu mis en avant (sinon le fond habituel).
    const bool hero = tab_ == home && hub_ == Hub::none && !settings_ && !engine_wait() && !welcome_on();
    if (!hero || !draw_hero_bg(s, featured_tid(), false)) draw_backdrop(s);
    draw_header(s);
    // C34 : les pastilles des vues sur la ligne du titre, seulement pour les écrans principaux (pas une fiche, un sous-écran,
    // les Paramètres, la recherche).
    title_views_ = !engine_wait() && !welcome_on() && (!settings_ || in_general(set_sec_)) && !dep_ && !sess_ && !sheet_ && !from_settings_ && !journal_
                   && hub_ != Hub::search && !(tab_ == shop && !shop_id_.empty());
    if (engine_wait()) {
        draw_engine_wait(s);
        if (engine_ != Engine::starting && !snap_->too_old()) draw_footer(s, {{0, tr("Réessayer")}});
        else draw_footer(s, {});
    } else if (settings_) {
        draw_settings(s);
    } else if (hub_ != Hub::none) draw_hub(s);
    else if (dep_) draw_deploy(s);
    else if (sess_) draw_sessions(s);
    else if (sheet_ && hist_) draw_history(s);
    else if (sheet_ && auto_) draw_autos(s);
    else if (sheet_ && rp_) draw_remote(s);
    else if (sheet_ && ev_) draw_rules(s);
    else if (sheet_ && play_) draw_playtime(s);
    else if (sheet_ && log_) draw_log(s);
    else if (sheet_ && files_) draw_files(s);  // C40
    else if (sheet_ && diag_) draw_diag(s);
    else if (sheet_ && lib_) draw_library(s);
    else if (sheet_) draw_sheet(s);
    else if (tab_ == home) draw_home(s);
    else if (tab_ == consoles) draw_consoles(s);
    else if (tab_ == updates) draw_updates(s);
    else if (tab_ == games) draw_games(s);
    else if (tab_ == friends) { if (journal_) draw_journal(s); else if (offer_view_ == 1) draw_queue(s); else if (offer_view_ == 2) draw_send(s); else draw_friends(s); }
    else if (tab_ == shop) { if (!shop_id_.empty()) draw_shop_app(s); else if (shop_src_) draw_store(s); else draw_shop(s); }
    else if (proc_payloads_) draw_payloads(s);
    else draw_processes(s);
    title_views_ = false;
    if (menus_open_) draw_menus(s);
    if (first_shown()) draw_first(s);  // 2/12 : l'écran de départ, sous les fenêtres qu'il ouvre
    if (dialog_) draw_dialog(s);
    if (inv_card_.is_object() && !dialog_) draw_invite_card(s);
    if (kb_open_) draw_keyboard(s);
    if (quit_ > 0) draw_quit(s);
    if (!toast_.empty()) draw_toast(s);
}

// Rond maintenu : la même petite carte « Quitter » que Backup Center (anneau qui se remplit, secondes qui restent).
void Ui::draw_quit(Surface& s) {
    const int w = 360, h = 96, x = (1920 - w) / 2, y = 900;
    s.rect(x + 6, y + 8, w, h, rgb(0, 0, 0, 120), 24);
    s.rect(x, y, w, h, col::panel2, 24);
    s.outline(x, y, w, h, rgb(255, 123, 123, 120), 24, 2);
    const int cx = x + 52, cy = y + h / 2;
    static const int dx[16] = {0, 12, 22, 29, 31, 29, 22, 12, 0, -12, -22, -29, -31, -29, -22, -12};
    static const int dy[16] = {-31, -29, -22, -12, 0, 12, 22, 29, 31, 29, 22, 12, 0, -12, -22, -29};
    const unsigned q = std::min(1000u, static_cast<unsigned>(quit_));
    const int lit = static_cast<int>(16 * q / 1000);
    for (int i = 0; i < 16; ++i) s.rect(cx + dx[i] - 4, cy + dy[i] - 4, 8, 8, i < lit ? col::bad : rgb(255, 255, 255, 40), 4);
    glyph(s, 1, cx - 13, cy - 13);
    const unsigned left = (1000 - q) * 2;  // millisecondes restantes (2 s en tout)
    char secs[96];
    std::snprintf(secs, sizeof secs, tr("Quitter dans %u,%u s"), left / 1000, (left % 1000) / 100);
    s.text(font_, x + 104, y + 18, secs, app::body, col::text);
    s.rect(x + 104, y + 62, w - 128, 6, rgb(255, 255, 255, 30), 3);
    s.rect(x + 104, y + 62, static_cast<int>((w - 128) * q / 1000), 6, col::bad, 3);
}

// ---- C14 : Boutique en trois vues, filtres, bibliothèques Orbit et BlackBox ----------------------------------------------
// Les catégories du catalogue, dans l'ordre de leur nom affiché.
std::vector<std::string> Ui::shop_cats() const {
    std::vector<std::string> cats;
    for (const auto& a : shop_apps_["apps"].items()) { const std::string c = a["category"].as_string(); if (*shop_category(c) && std::find(cats.begin(), cats.end(), c) == cats.end()) cats.push_back(c); }
    std::sort(cats.begin(), cats.end(), [](const std::string& a, const std::string& b) { return std::string(shop_category(a)) < shop_category(b); });
    return cats;
}

// Applis : Toutes · Installées · Mises à jour · chaque catégorie. Orbit, BlackBox : Tous · Installés · Sur le disque ·
// Introuvables · le disque (« Tous les disques », puis chacun sur ✕).
std::vector<std::string> Ui::shop_pills() const {
    std::vector<std::string> p;
    if (!shop_src_) {
        p = {tr("Toutes"), tr("Installées"), tr("Mises à jour")};
        for (const auto& c : shop_cats()) p.push_back(shop_category(c));
        return p;
    }
    p = {tr("Tous"), tr("Installés"), tr("Sur le disque"), tr("Introuvables")};
    p.push_back(store_place_.empty() ? std::string(tr("Tous les disques")) : std::string(tr(store_place_.c_str())));
    return p;
}

void Ui::shop_pill_apply() {
    shop_filter_ = shop_pill_;
    if (shop_src_) { store_dirty_ = true; store_sel_ = 0; return; }
    const auto cats = shop_cats();
    shop_installed_ = shop_filter_ == 1;
    shop_updates_ = shop_filter_ == 2;
    shop_cat_ = shop_filter_ >= 3 && shop_filter_ - 3 < static_cast<int>(cats.size()) ? cats[static_cast<std::size_t>(shop_filter_ - 3)] : std::string();
    shop_dirty_ = true; shop_sel_ = 0;
}

// Une rangée de pastilles, comme Jeux : pleine pour le filtre appliqué, entourée quand on est dessus (↑).
void Ui::draw_shop_pills(Surface& s) {
    const auto p = shop_pills();
    const int disk = shop_src_ ? static_cast<int>(p.size()) - 1 : -1;
    int first = 0, vx = margin;
    if (shop_pills_) {  // la pastille choisie toujours visible : on commence plus loin si la rangée déborde
        int wsum = 0;
        for (int i = shop_pill_; i >= 0; --i) { wsum += Surface::measure(p[static_cast<std::size_t>(i)], app::small) + 52; if (wsum > 1920 - margin * 2 - 60) { first = i + 1; break; } }
    }
    if (first > 0) { s.text(font_, vx, 222, "‹", app::small, col::accent); vx += 30; }
    for (int i = first; i < static_cast<int>(p.size()); ++i) {
        const std::string& t = p[static_cast<std::size_t>(i)];
        const int w = Surface::measure(t, app::small) + 40;
        if (vx + w > 1920 - margin) { s.text(font_, 1920 - margin - 20, 222, "›", app::small, col::accent); break; }
        const bool on = i == disk ? !store_place_.empty() : i == shop_filter_;
        vx += view_pill(s, vx, 214, t, on, shop_pills_ && i == shop_pill_) + 12;
    }
    if (!shop_pills_ && !shop_src_) {  // la recherche, à droite des pastilles s'il reste la place
        const std::string keys = "R2 " + std::string(tr("Rechercher"));
        const int kw = keyed_text(s, 0, 222, keys, col::muted, false);
        if (vx + kw < 1920 - margin) keyed_text(s, 1920 - margin - kw, 222, keys, col::muted);
    }
}

// Ce qu'Orbit et BlackBox ont téléchargé ici (notre passerelle, en lecture) : à l'ouverture de la Boutique, puis sur △.
void Ui::shop_dl_load(bool fresh) {
    shop_dl_loading_ = true;
    const unsigned n = ++shop_dl_serial_;
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", std::string("/api/v2/apps-downloads") + (fresh ? "?fresh=1" : ""), "", [this, step, mu, n](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, n] {
            if (n != shop_dl_serial_) return;
            shop_dl_loading_ = false;
            shop_dl_ = e.empty() && j.is_object() ? j : pbc::Json::object();  // moteur trop ancien : pas de vue Orbit ni BlackBox
            store_dirty_ = true;
            bool still = !shop_src_;
            for (const auto& a : shop_dl_["apps"].items()) if (a["present"].as_bool() && (a["id"].as_string() == "orbit" ? 1 : 2) == shop_src_) still = true;
            if (!still) { shop_src_ = 0; shop_pill_ = shop_filter_ = 0; shop_pills_ = false; }  // l'appli n'est plus là
        };
    });
}

const std::vector<int>& Ui::store_rows() {
    if (!store_dirty_) return store_rows_;
    store_dirty_ = false;
    store_rows_.clear();
    const std::string app = shop_src_ == 1 ? "orbit" : "blackbox";
    const pbc::Json& items = shop_dl_["items"];
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        const pbc::Json& x = items[static_cast<std::size_t>(i)];
        if (x["app"].as_string() != app) continue;
        if (!store_place_.empty() && x["place_label"].as_string() != store_place_) continue;
        const std::string st = x["state"].as_string();
        const bool inst = x["installed"].as_bool() || !x["shadow_mount"].as_string().empty();
        if (shop_filter_ == 1 && !inst) continue;
        if (shop_filter_ == 2 && (st != "done" || inst)) continue;
        if (shop_filter_ == 3 && st != "missing") continue;
        store_rows_.push_back(i);
    }
    return store_rows_;
}

namespace {
// Leur téléchargement, dans les mots de Backup Center (mêmes traductions) : apps_dl_state de app/src/ui_downloads.cpp.
std::string store_state(const pbc::Json& x) {
    const std::string st = x["state"].as_string();
    const std::int64_t r = x["received"].as_int(), t = x["total"].as_int(), er = x["extracted"].as_int(), et = x["extract_total"].as_int();
    if (st == "done") {
        std::string out = tr("terminé");
        if (x["installed"].as_bool()) out += std::string(" · ") + tr("installé");
        const std::string sm = x["shadow_mount"].as_string();
        if (sm == "confirmed") out += std::string(" · ") + tr("image montée");
        else if (!sm.empty()) out += std::string(" · ") + tr("image pas encore montée");
        return out;
    }
    if (st == "missing") return tr("fichier introuvable");
    if (st == "extracting") return trf("extraction %d %%", et > 0 ? static_cast<int>(er * 100 / et) : 0);
    if (st == "queued") return tr("en attente");
    if (st == "paused") return trf("en pause · %s sur %s", size_text(static_cast<std::uint64_t>(r)).c_str(), size_text(static_cast<std::uint64_t>(t)).c_str());
    if (st == "error") return x["error"].as_string().empty() ? std::string(tr("en échec")) : x["error"].as_string();
    return trf("téléchargement %d %%", t > 0 ? static_cast<int>(r * 100 / t) : 0);
}
// La pastille sur la jaquette : l'essentiel, en un mot.
std::string store_badge(const pbc::Json& x) {
    const std::string st = x["state"].as_string();
    if (st == "missing") return tr("fichier introuvable");
    if (st != "done") return store_state(x);
    if (x["installed"].as_bool()) return tr("installé");
    if (x["shadow_mount"].as_string() == "confirmed") return tr("image montée");
    return "";
}
}  // namespace

void Ui::input_store(std::uint32_t k) {
    const auto& rows = store_rows();
    const int n = static_cast<int>(rows.size());
    if ((k & key::up) && store_sel_ < grid_cols) { shop_pills_ = true; shop_pill_ = shop_filter_; return; }
    if (!n) return;
    if (k & key::right) store_sel_ = std::min(n - 1, store_sel_ + 1);
    if (k & key::left) store_sel_ = std::max(0, store_sel_ - 1);
    if ((k & key::down) && store_sel_ / grid_cols < (n - 1) / grid_cols) store_sel_ = std::min(n - 1, store_sel_ + grid_cols);
    if ((k & key::up) && store_sel_ >= grid_cols) store_sel_ -= grid_cols;
    if (k & key::cross) store_open(shop_dl_["items"][static_cast<std::size_t>(rows[static_cast<std::size_t>(store_sel_)])]);
}

// Les disques de cette console (pour Déplacer et Sauvegarder), lus quand on en a besoin.
void Ui::store_places(std::function<void(const pbc::Json&)> done) {
    auto step = pending_step_;
    auto mu = pending_mu_;
    model_.request("GET", "/api/v2/places", "", [this, step, mu, done](const std::string& e, const pbc::Json& j) {
        std::lock_guard<std::mutex> l(*mu);
        *step = [this, e, j, done] { if (!e.empty()) { toast(e); return; } done(j); };
    });
}

// La fiche d'un jeu amené : les gestes déjà faits pour Backup Center (passerelle, étapes 2 et 3), mêmes routes, mêmes mots.
void Ui::store_open(const pbc::Json& x) {
    const std::string title = x["title"].as_string(), st = x["state"].as_string(), path = x["path"].as_string(), tid = x["title_id"].as_string();
    std::string note = x["app_name"].as_string() + " · " + store_state(x) + " · " + tr(x["place_label"].as_string().c_str());
    if (x["bytes"].as_int() > 0) note += " · " + size_text(static_cast<std::uint64_t>(x["bytes"].as_int()));
    if (!path.empty()) note += "\n" + trf("Fichier : %s", path.c_str());
    std::vector<Choice> ch;
    if (st == "done" && tid.size() == 9) ch.push_back({tr("Sauvegarder…"), [this, tid] {
        store_places([this, tid](const pbc::Json& places) {
            auto go = [this, tid](const std::string& place) {
                pbc::Json b = pbc::Json::object(), ids = pbc::Json::array();
                ids.push(tid);
                b.set("title_ids", ids); b.set("place", place);
                run("POST", "/api/v2/arrivals/backup", b.dump(), tr("Ajouté aux tâches"));
            };
            std::vector<Choice> dests;
            dests.push_back({tr("Endroit habituel"), [go] { go(""); }});  // celui des Paramètres (vide : le moteur choisit)
            for (const auto& p : places.items()) {
                if (p["readonly"].as_bool()) continue;
                const std::string id = p["id"].as_string();
                dests.push_back({p["label"].as_string(), [go, id] { go(id); }});
            }
            dests.push_back({tr("Annuler"), nullptr});
            open_dialog(tr("Sauvegarder vers…"), tr("Un jeu installé se sauvegarde comme les autres ; un .pkg pas installé est copié tel quel vers un NAS, le nuage ou une autre PS5."), std::move(dests), true);
        });
    }});
    if (st == "done") ch.push_back({tr("Déplacer vers…"), [this, x] {
        store_places([this, x](const pbc::Json& places) {
            std::vector<Choice> dests;
            for (const auto& p : places.items()) {
                const std::string type = p["type"].as_string();
                if ((type != "internal" && type != "usb") || p["id"].as_string() == x["place"].as_string()) continue;
                const std::string pid = p["id"].as_string(), plabel = p["label"].as_string();
                dests.push_back({plabel + " · " + trf("%s libres", size_text(static_cast<std::uint64_t>(std::max<std::int64_t>(0, p["free"].as_int()))).c_str()), [this, x, pid, plabel] {
                    pbc::Json b = pbc::Json::object();
                    b.set("app", x["app"]); b.set("id", x["id"]); b.set("place", pid);
                    const std::string body = b.dump();
                    open_dialog(trf("Déplacer « %s » vers %s ?", x["title"].as_string().c_str(), plabel.c_str()),
                                trf("%s ne le retrouvera plus à son ancien endroit ; Backup Center le montre à sa nouvelle place.", x["app_name"].as_string().c_str()),
                                {{tr("Annuler"), nullptr}, {tr("Oui, déplacer (copie vérifiée, puis l'original retiré)"), [this, body] { run("POST", "/api/v2/apps-downloads/move", body, tr("Déplacement lancé : il suit dans Tâches")); shop_dl_load(true); }}});
                }});
            }
            if (dests.empty()) { toast(tr("Aucun autre disque sur cette console")); return; }
            dests.push_back({tr("Annuler"), nullptr});
            open_dialog(tr("Déplacer vers…"), "", std::move(dests), true);
        });
    }});
    if (st == "done" && path.size() > 6 && path.compare(path.size() - 6, 6, ".exfat") == 0) {  // une image : la compresser à côté
        auto compress = [this](const std::string& body) {
            auto step = pending_step_;
            auto mu = pending_mu_;
            model_.request("POST", "/api/v2/images/plan", body, [this, step, mu, body](const std::string& e, const pbc::Json& pl) {
                std::lock_guard<std::mutex> l(*mu);
                *step = [this, e, pl, body] {
                    if (!e.empty()) { toast(e); return; }
                    if (!pl["ok"].as_bool(true)) { toast(pl["error"].as_string()); return; }
                    run("POST", "/api/v2/tasks", body, tr("Ajouté aux tâches : suivez-le dans Transferts › Transferts en cours"));
                };
            });
        };
        ch.push_back({tr("Compresser en .pkg (Kraken)"), [compress, path] { pbc::Json b = pbc::Json::object(); b.set("type", "make_pkg"); b.set("source", path); b.set("pkg_level", 1); compress(b.dump()); }});
    }
    for (const auto& t : shop_dl_["temps"].items()) {  // son archive gardée : libérer la place
        if (t["app"].as_string() != x["app"].as_string() || t["title"].as_string() != title || t["kind"].as_string() == "partial") continue;
        const pbc::Json tt = t;
        ch.push_back({tr("Libérer la place…"), [this, tt] {
            const std::string p = tt["path"].as_string(), name = p.substr(p.rfind('/') + 1);
            pbc::Json b = pbc::Json::object();
            b.set("path", tt["path"]); b.set("confirm", "SUPPRIMER");
            const std::string body = b.dump();
            open_dialog(trf("Supprimer « %s » ?", name.c_str()), tr("Un fichier de passage : le jeu n'en a plus besoin. Il ne passe pas par la corbeille."),
                        {{tr("Annuler"), nullptr}, {trf("Oui, supprimer pour de bon (%s libérés)", size_text(static_cast<std::uint64_t>(tt["bytes"].as_int())).c_str()), [this, body] { run("POST", "/api/v2/apps-downloads/free", body, tr("Suppression lancée : elle suit dans Tâches")); shop_dl_load(true); }, true}});
        }});
    }
    ch.push_back({tr("Fermer"), nullptr});
    open_dialog(title, note, std::move(ch), true);  // un menu : le curseur sur le premier choix
}

void Ui::draw_store(Surface& s) {
    const bool orbit = shop_src_ == 1;
    const auto& rows = store_rows();
    const pbc::Json& items = shop_dl_["items"];
    const int n = static_cast<int>(rows.size());
    store_sel_ = std::clamp(store_sel_, 0, std::max(0, n - 1));
    draw_title(s, orbit ? "Orbit" : "BlackBox", shop_dl_loading_ && !n ? std::string(tr("Lecture…")) : trf("%d téléchargement(s)", n));
    draw_shop_pills(s);
    if (!shop_dl_loading_ && !n) para(s, margin, 300, tr("Ce qu'Orbit et BlackBox ont téléchargé sur cette console, lu dans leurs fichiers : rien n'est changé chez eux."), app::body, col::muted, 1920 - margin * 2, 3);
    constexpr int sz = grid_tile, pitch = sz + 92, y0 = 290;
    const int top = std::max(0, store_sel_ / grid_cols - 1);
    for (int i = top * grid_cols; i < n && i < (top + 2) * grid_cols; ++i) {
        const pbc::Json& x = items[static_cast<std::size_t>(rows[static_cast<std::size_t>(i)])];
        const int gx = margin + (i % grid_cols) * (sz + grid_gap), gy = y0 + (i / grid_cols - top) * pitch;
        if (i == store_sel_ && !shop_pills_) {
            for (int g = 3; g >= 1; --g) s.outline(gx - 4 - g * 4, gy - 4 - g * 4, sz + 8 + g * 8, sz + 8 + g * 8, rgb(167, 123, 255, 40), 20 + g * 4, 4);
            s.outline(gx - 5, gy - 5, sz + 10, sz + 10, col::accent, 20, 5);
        }
        const std::string tid = x["title_id"].as_string();
        game_cover(s, gx, gy, sz, tid.size() == 9 ? tid : std::string(), x["title"].as_string());  // jaquette officielle (comme BlackBox), sinon la carte au titre
        if (const std::string b = store_badge(x); !b.empty()) {
            const int pw = std::min(sz - 24, Surface::measure(b, app::small) + 32);
            s.rect(gx + 12, gy + sz - 46, pw, 34, x["state"].as_string() == "missing" ? rgb(120, 24, 32, 235) : rgb(10, 8, 24, 230), 17);
            s.text(font_, gx + 28, gy + sz - 43, b, app::small, rgb(255, 255, 255), pw - 32);
        }
        s.text(font_, gx, gy + sz + 10, x["title"].as_string(), app::body, col::text, sz);
        std::string sub = tr(x["place_label"].as_string().c_str());
        if (x["bytes"].as_int() > 0) sub += " · " + size_text(static_cast<std::uint64_t>(x["bytes"].as_int()));
        s.text(font_, gx, gy + sz + 46, sub, app::small, col::muted, sz);
    }
    if (shop_pills_) draw_footer(s, {{-1, "← → " + std::string(tr("Filtrer"))}, {1, tr("Retour")}});
    else draw_footer(s, {{n ? 0 : -1, n ? tr("Voir la fiche") : ""}, {3, tr("Actualiser")}, {2, hub_next_name()}});
}

}  // namespace center
