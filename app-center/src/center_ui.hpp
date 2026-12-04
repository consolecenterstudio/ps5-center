// SPDX-License-Identifier: AGPL-3.0-or-later
// Interface télé de PS5 Center : même famille que Backup Center (même barre du haut, mêmes cartes, mêmes aides en bas,
// charte docs/CHARTE-COHERENCE.md), accent violet. Onglets : Consoles · Jeux · Mises à jour · Processus.
// Croix ouvre / valide, Rond revient (maintenu 2 s : quitter), Triangle = action principale de l'écran,
// L1 / R1 changent d'onglet. Les actions sans retour (éteindre, redémarrer…) passent par une confirmation
// où « Annuler » est sous le curseur.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "center_covers.hpp"
#include "center_stream.hpp"
#include "center_deploy.hpp"
#include "center_model.hpp"
#include "gfx.hpp"
#include "center_surface.hpp"
#include "window_kit.hpp"  // fenêtres communes avec Backup Center (2/12) : seule la couleur change

namespace vaultui { class Flow; }
namespace center {

namespace key {
inline constexpr std::uint32_t up = 0x10, right = 0x20, down = 0x40, left = 0x80, l1 = 0x400, r1 = 0x800,
                               l2 = 0x100, r2 = 0x200,
                               triangle = 0x1000, circle = 0x2000, cross = 0x4000, square = 0x8000, options = 0x8,
                               l3 = 0x2, r3 = 0x4,      // clics des sticks : L3 = la barre sur deux rangées, R3 = Paramètres (comme Backup Center)
                               touchpad = 0x100000;     // clic du pavé tactile : l'Accueil, d'où qu'on soit
}

struct Input {
    std::uint32_t pressed = 0;     // touches pressées depuis la dernière image (répétition incluse)
    unsigned quit_progress = 0;    // 0..1000 : Rond maintenu (2 s = quitter)
};

// Premier affichage (lot 61) : le fond et le logo, rien d'autre — dessiné avant de lire l'atlas de texte (4 Mo) et les
// polices ; l'appli suit dès les images suivantes.
void draw_splash(app::Surface& s, const app::Image& logo);

class Ui {
public:
    Ui(Model& model, app::Font font) : model_(model), font_(font), covers_(model.endpoint()), tiles_(model.endpoint(), grid_tile, grid_cols * 3), view_(model.endpoint(), 1280, 1, true) {}  // C28 : l'image en grand ; 29/11 : une seule (6,5 Mo), la réserve de l'appli est petite
    // Vrai si l'écran doit être redessiné.
    bool update(const Input& in, std::uint64_t now_ms);
    void draw(app::Surface& s);  // rtl_layout (center_surface.hpp) : en miroir pour l'arabe, coupé par défaut
    void set_logo(app::Image img) { logo_ = img; }
    void set_ps5(app::Image img) { ps5_ = img; }
    // Démarrage du moteur par la console : en cours, introuvable, chargeur d'ELF muet, lancement coupé, ou 3 essais sans suite.
    enum class Engine { starting, missing, no_loader, disabled, failed };
    void set_engine(Engine e) { engine_ = e; }
    Engine engine() const { return engine_; }
    bool retry_requested() { const bool r = retry_; retry_ = false; return r; }  // ✕ « Réessayer »
    bool exit_requested() const { return exit_.load(); }
    // 0.6.15 (essai « lightbar », coupé par défaut) : la barre lumineuse de la manette à la couleur de PS5 Center, tant que
    // l'appli est ouverte ; la boucle de l'appli la règle (manette ouverte par elle seule) et la rend en sortant.
    bool lightbar_wanted() const { return hub_features_["lightbar"].as_bool(); }  // « Ouvrir PS5 Backup Center » : PS5 Center se ferme, l'autre s'ouvre
    void reapply_sound() { sound_key_ = -1; }  // les sons viennent de démarrer : leur réglage est réappliqué

private:
    // C26 : les onglets de la barre (L1 / R1), comme Backup Center. Processus n'est plus un onglet : c'est une vue de
    // Maison (et Payloads une vue de Mises à jour) ; la valeur reste pour l'écran lui-même, hors de la barre.
    enum Tab { home, consoles, games, players, shop, updates, friends, tab_count, processes };
    // Une vue d'un onglet (□ passe à la suivante) : l'écran de l'onglet, un menu (Hub), une vue de Jeux, Processus,
    // Payloads, ou les propositions reçues (Amis).
    enum class ViewKind { native, hub, game, procs, payloads, offers, store, setsec };  // setsec : une section des Paramètres (29/11)
    struct View { const char* name; ViewKind kind; int arg; };  // arg : la vue de Jeux, ou le Hub (entier)
    std::vector<View> views_of(Tab t) const;
    int view_index() const;      // la vue où l'on est, dans views_of(bar_tab())
    // C34 : les vues de l'onglet en pastilles sur la ligne du titre (écrans principaux seulement) ; leur nom affiché.
    bool title_views_ = false;
    std::string view_label(const View& v) const;
    // C35 : LA pastille (vues, filtres), partout : verre ; l'active plus claire, trait d'accent dessous ; rend sa largeur.
    int view_pill(Surface& s, int x, int y, const std::string& t, bool on, bool focus = false);
    Tab bar_tab() const;         // l'onglet allumé dans la barre (Processus : Maison ; Payloads : Mises à jour)
    void go_tab(Tab t);          // aller à un onglet (sa vue courante ; Joueurs : la vue Joueurs)
    void go_view(Tab t, int i, bool lazy);  // aller à une vue ; lazy : un menu n'est lu que si l'on s'y arrête (□ □ □)
    void view_next();            // □ : la vue suivante de l'onglet (la Boutique : la catégorie suivante)
    void open_language();  // 3.2.63 : la liste des langues (Paramètres › Général, écran de départ)
    void close_overlays();       // pavé tactile, L3, R3 : ce qui est ouvert par-dessus se referme (rien n'est annulé)
    void input_menus(std::uint32_t k);
    void draw_menus(Surface& s);
    void input_home(std::uint32_t k);
    void draw_home(Surface& s);
    void home_load();            // Accueil : les 3 dernières notifications, à l'ouverture seulement
    std::vector<std::string> shop_pills() const;  // C14 : les filtres de la vue de la Boutique
    void shop_pill_apply();
    bool menus_open_ = false;    // L3 : la barre sur deux rangées
    int menus_sel_ = 0;  // E7 (C25) : la case choisie dans la grille de L3 (les onglets, puis Paramètres)
    int menus_row_ = 0, menus_view_ = 0;  // C34 : 0 la grille, 1 la rangée des vues de l'onglet choisi (les mêmes que □)
    int hdr_first_ = 0;          // premier onglet visible (la barre défile, ‹ › disent qu'il y en a d'autres)
    int hdr_px0_ = 0, hdr_px1_ = 0;
    bool from_settings_ = false; // un écran ouvert depuis Paramètres (Switch, Dépannage, Commencer) : ○ y ramène
    int home_zone_ = 0, home_sel_ = 0;  // Accueil : 0 « À faire », 1 notifications, 2 « Reprendre » (C17), 3 la tuile de l'appli sœur
    // L'appli sœur (29/11) : « Activer PS5 Backup Center » (installation en un geste, son avancement relu chaque seconde,
    // seulement pendant l'installation) ou « Ouvrir ».
    pbc::Json sister_suite_;
    std::uint64_t sister_poll_at_ = 0, sister_since_ = 0;
    bool sister_busy_ = false;
    std::atomic<bool> exit_{false};
    void sister_act();
    void sister_poll();
    std::string sister_line() const;
    // C17 : le dernier jeu de chaque joueur de cette PS5 (/family, lu avec les notifications, une fois par minute au plus).
    pbc::Json home_family_;
    // C18 : la Soirée jeu (Jeux › □ « Soirée jeu ») : choisir un jeu, préparer (une lecture par PS5 à l'ouverture), lancer
    // partout, récap. home_night_ : la soirée en cours (lue avec les notifications), une carte « À faire ».
    pbc::Json home_night_, night_prep_;
    // E5 (C25) : Paramètres › Soutenir le projet (/api/v2/support, lu une fois) ; ♥ dans l'en-tête.
    pbc::Json support_;
    // C30 (voie A) : la barre d'infos en jeu de PrefBar ou d'onionHEN (/api/v2/overlay, lu à l'ouverture de Santé et de
    // Paramètres › Affichage). hub_overlay_ : par PS5 (vide : cette PS5) ; set_overlay_ : cette PS5.
    std::map<std::string, pbc::Json> hub_overlay_;
    pbc::Json set_overlay_;
    std::string overlay_text(const pbc::Json& j) const;
    void overlay_menu();
    // C22 étape 1 : regarder une autre PS5 (sans décodeur : l'état et les images comptées, /api/v2/watch, lu chaque seconde
    // tant que l'écran est ouvert, jamais ailleurs).
    bool watch_ = false, watch_wait_ = false;  // watch_wait_ : une lecture de l'état à la fois (jamais empilées si le moteur traîne)
    pbc::Json watch_json_;
    std::string watch_tid_, watch_game_;
    std::uint64_t watch_poll_at_ = 0, watch_band_until_ = 0;
    // C29e : la télé reçoit elle-même les images (client du serveur de jeu, file de 2 ; le décodeur viendra après l'essai).
    WatchStream watch_stream_;
    bool watch_stream_on_ = false, watch_page_asked_ = false, watch_closed_ = false;
    void watch_open_stream();
    void watch_leave();
    std::string watch_view(std::string& reason, std::int64_t& frames);  // l'état montré : le moteur, puis le client de la télé
    void ask_watch(const Console& c);
    // 1/12 : « PS5 Center X est installé » (comme « Quoi de neuf » de Backup Center), une fois par version.
    bool whats_new_done_ = false, whats_new_asked_ = false;
    void whats_new_tick();
    void watch_poll();
    void draw_watch(Surface& s);
    void input_watch(std::uint32_t k);
    int hdr_icon_ = 0;  // E3 : 1 ♥ (Soutenir), 2 la loupe, posés par L1 / R1 au bout des onglets (comme Backup Center)
    void open_settings(int sec);
    // E12 (C25) : « Commencer » (comme Backup Center) : 5 étapes, faites ou pas, d'après ce qui est déjà lu ; aucune lecture de plus.
    std::vector<std::pair<const char*, bool>> start_list() const;
    void start_go(int i);
    void open_start();
    bool support_asked_ = false;
    void support_load();
    std::string night_tid_, night_game_;
    std::set<std::string> night_off_;  // PS5 décochées
    struct NightGame { std::string tid, title; int consoles = 0; };
    std::vector<NightGame> night_list_;  // calculée à l'ouverture, jamais à chaque image
    void draw_night(Surface& s);
    void input_night(std::uint32_t k);
    void night_launch();
    int home_rsel_ = 0;
    struct Resume { std::string tid, game, player; std::int64_t last = 0; std::string console; };  // console : vide ici, sinon l'instance de la PS5 jumelée (C17)
    std::map<std::string, pbc::Json> home_family_peers_;  // C17 : les joueurs des autres PS5 (relus une fois par minute au plus)
    std::uint64_t home_fam_peers_at_ = 0;
    std::vector<Resume> resume_list() const;
    void resume_game(const std::string& tid, const std::string& game, const std::string& console = "");
    pbc::Json home_notices_;     // Accueil : /notices, lu à l'ouverture
    std::uint64_t home_read_at_ = 0;
    struct Choice { std::string label; std::function<void()> fn; bool danger = false; int group = 0; };  // group : un filet entre deux groupes (2/12, règle 3)
    // « Quoi de neuf » (2/12) : une version de nouveautes.json, comme une entrée du journal de Backup Center.
    struct NewsEntry { std::string version, date, title; std::vector<std::string> added, improved, fixed; };
    struct Dialog { std::string title, note; std::vector<Choice> choices; int sel = 0; std::function<void()> on_circle;  // on_circle : ○ (sinon : fermer)
                    std::vector<NewsEntry> news; };  // news : « Quoi de neuf » (✕ Compris, ○ Fermer)
    static int choice_kind(const Choice& c);  // 0 : faire ; 1 : ce qui efface (rouge) ; 2 : Fermer, Annuler, Plus tard, Retour
    static const app::win::Palette& window_palette();

    void input_consoles(std::uint32_t k);
    void input_sheet(std::uint32_t k);
    void input_updates(std::uint32_t k);
    void input_processes(std::uint32_t k);
    void input_games(std::uint32_t k);
    void input_dialog(std::uint32_t k);
    void input_friends(std::uint32_t k);

    void draw_backdrop(Surface& s);
    void draw_all(Surface& s);
    void draw_header(Surface& s);
    void draw_title(Surface& s, const std::string& title, const std::string& sub);
    void draw_footer(Surface& s, std::initializer_list<std::pair<int, std::string>> hints);
    void draw_consoles(Surface& s);
    void draw_sheet(Surface& s);
    void draw_updates(Surface& s);
    void draw_processes(Surface& s);
    void draw_games(Surface& s);
    void draw_library(Surface& s);
    void draw_diag(Surface& s);
    void draw_playtime(Surface& s);
    void draw_friends(Surface& s);
    void draw_autos(Surface& s);
    void draw_history(Surface& s);
    // Lot 62 : sessions de jeu d'une PS5 (id « here » ou instance), d'un jeu (tid) ou de tous ; depuis le temps de jeu ou
    // la fiche d'un jeu (Jeux). Lecture seule.
    void open_sessions(const std::string& id, const std::string& tid, std::string title, std::string who);
    void input_sessions(std::uint32_t k);
    void draw_sessions(Surface& s);
    void draw_log(Surface& s);  // lot 59 : fiche › « Journal du moteur » (lecture seule)
    std::vector<int> log_rows() const;
    void ltr_text(Surface& s, int x, int y, const std::string& text, app::FontSize sz, std::uint32_t c);  // les lignes qui contiennent la recherche
    // Clavier à l'écran (comme celui de Backup Center) : la recherche du journal. `apply` à chaque frappe.
    void open_keyboard(std::string title, std::string text, std::function<void(const std::string&)> apply);
    void input_keyboard(std::uint32_t k);
    void draw_keyboard(Surface& s);
    // Automatisations de cette PS5 (plans « maintenance » du moteur) : activer (confirmé), heure, jours.
    void edit_auto(const Snapshot::Auto& a);
    void save_auto(Snapshot::Auto a, std::string done);
    void draw_journal(Surface& s);
    // Amis : inviter (droits, durée, puis le code), changer ses droits, prolonger, journal, retirer l'accès.
    void invite_friend();
    void open_friend(const Snapshot::Friend& f);
    void pick_rights(std::string title, std::function<void(std::vector<std::string>)> then);
    void pick_days(std::string title, std::function<void(int)> then);
    std::string rights_text(const std::vector<std::string>& rights) const;
    std::string until_text(std::int64_t expires) const;
    const std::vector<const Game*>& game_rows() const;  // lot 70 : gardés (derived_), recalculés au changement
    std::vector<const Game*> game_rows_calc() const;
    void draw_dialog(Surface& s);
    void draw_whats_new(Surface& s);
    void draw_toast(Surface& s);
    void draw_engine_wait(Surface& s);
    // Paramètres (R3, d'où qu'on soit ; ○ ramène où on était).
    void input_settings(std::uint32_t k);
    void draw_settings(Surface& s);
    void save_sound(bool ui, bool music, int volume);
    // Lot 77 : 7 rubriques (Général, Sons, Affichage, Comportement, Mises à jour, Réseau, À propos et crédits).
    pbc::Json set_notices_;  // Paramètres › Notifications : les règles du moteur (/notices), lues à l'ouverture de la rubrique
    void notices_rule(const char* key, pbc::Json value);
    void tailscale_help();
    bool ntc_grave_ = false;
    pbc::Json sheet_full_;        // fiche d'une console : /start › « full » (dernière sauvegarde complète), lue une fois par fiche
    std::string sheet_full_of_;  // Notifications : les alertes graves seulement (L2)
    std::vector<int> notice_rows() const;
    void save_setting(const char* key, pbc::Json value);
    void update_app(bool center_app);
    int settings_rows() const;
    void draw_news(Surface& s, int x, int y0, int w);
    // 0.3 « Vivant » : message vers une télé (△ sur la Maison, fiche › « Message… ») ; vitrine (télé seulement).
    void open_message(std::vector<std::string> ids);  // ids : instances ("" : cette PS5) ; vide : choisir
    void message_text(std::vector<std::string> ids);
    void send_message(const std::string& text, std::vector<std::string> ids);
    std::string vitals_line(const Console& c) const;
    std::string week_name(const Snapshot::WeekGame& g) const;  // le nom connu, sinon « Jeu <numéro> » (jamais le numéro seul)
    std::uint64_t msg_at_ = 0;          // dernier message envoyé d'ici (1 par 10 s)
    bool showcase_ = false;             // vitrine à l'écran
    std::uint64_t last_key_at_ = 0, showcase_at_ = 0;
    std::uint64_t showcase_key_ = 0;    // image et minute affichées (redessiner seulement quand elles changent)
    void draw_showcase(Surface& s);
    bool news_open_ = false;   // Mises à jour › Nouveautés
    int news_top_ = 0;
    bool start_applied_ = false;          // « Onglet à l'ouverture » appliqué une fois
    std::uint64_t seen_task_note_ = 0;    // dernier « Terminé : … » montré
    bool welcome_on() const;  // première ouverture : réglages lus, accueil pas encore vu
    bool welcome_done_ = false;
    void welcome_tick();
    void notices_rules_load();             // 3.2.61 : Paramètres › Notifications, lu quel que soit le chemin
    std::uint64_t notices_asked_at_ = 0;
    static std::uint64_t saves_only(const Game& g);  // 3.2.60 : un jeu dont il ne reste que les parties (taille de celles-ci)
    // 2/12 : l'écran de départ commun aux deux applis (app/src/window_kit.hpp), première installation seulement ; son état
    // (ouvert, écrans passés) est dans le moteur commun : Backup Center ne repose pas ce qui est passé ici.
    pbc::Json first_ = pbc::Json::object();
    bool first_asked_ = false, first_on_ = false, first_auto_ = true, first_review_ = false;
    std::vector<std::string> first_list_;  // les écrans de cette fois : welcome, essentials, sister, phone
    int first_i_ = 0, first_row_ = 0;
    bool first_shown() const;
    void first_tick();
    void open_first(bool review);
    void first_next();
    void first_close();  // 3.2.60 : ○ « Plus tard » ferme (le reste se revoit dans Paramètres › Commencer)
    std::vector<app::win::FirstRow> first_rows(std::vector<std::function<void()>>& acts);
    void draw_first(Surface& s);
    void input_first(std::uint32_t k);
    void reopen_tick();
    std::string reopen_asked_;  // 3.2.57 : la version installée déjà proposée à la réouverture
    const char* start_why(int i) const;
    int set_scroll_ = 0;              // 2/12 : Paramètres, la page défile jusqu'à la carte choisie (jamais sous l'aide du bas)
    bool set_tail_ = false;           // 3.2.63 : ↓ sur la dernière carte : la page descend jusqu'à la fin
    bool settings_redraw_ = false;
    int sound_key_ = -1;  // réglage des sons appliqué (sons, musique, volume), -1 : pas encore
    bool settings_ = false;    // Paramètres ouverts
    int set_sec_ = 1, set_row_ = 0, set_zone_ = 0;  // section, ligne, zone (0 : sections, 1 : réglages)
    std::uint64_t sound_local_at_ = 0;  // réglage des sons changé ici : gardé 3 s avant de relire le moteur
    bool sound_ui_l_ = true, music_l_ = false;
    int volume_l_ = 70;
    std::string seen_language_;

    void card(Surface& s, int x, int y, int w, int h, bool focus, bool dim = false);
    void glyph(Surface& s, int which, int x, int y);
    void draw_quit(Surface& s);
    // Les touches en pastilles, comme Backup Center (charte §2) : « L2 Texte », « R2 … », « L1 / R1 … », « L3 / R3 … » et
    // « OPTIONS … » (≡) deviennent une pastille suivie du verbe ; plusieurs aides séparées par « · ». Rend la largeur.
    int keyed_text(Surface& s, int x, int y, const std::string& t, std::uint32_t color, bool draw = true);  // la carte « Quitter » de Backup Center, pendant l'appui maintenu sur rond
    void pill(Surface& s, int right, int cy, const std::string& text, std::uint32_t c);
    int para(Surface& s, int x, int y, const std::string& text, app::FontSize sz, std::uint32_t c, int w, int max_lines);
    // Étiquette d'un bouton dans (x, y, w, h) : en entier si possible (texte normal, sinon plus petit, sinon sur deux lignes).
    void fit_label(Surface& s, int x, int y, int w, int h, const std::string& text, std::uint32_t c);
    // Une ligne : à sa taille si elle tient, sinon un cran plus petit (rien de coupé dans les langues longues).
    void fit_text(Surface& s, int x, int y, int w, const std::string& text, app::FontSize sz, std::uint32_t c);

    // pick : une liste de choix (curseur sur le premier) ; sinon une confirmation (curseur sur « Annuler », le dernier).
    void open_dialog(std::string title, std::string note, std::vector<Choice> choices, bool pick = false);
    void toast(std::string text);
    void run(const std::string& method, const std::string& path, const std::string& body, std::string done_text);
    void link_sheet(const Console& c, const std::string& name);  // C29c : « Liaison… » d'une autre PS5
    std::vector<Choice> sheet_actions(const Console& c);
    void install_app(const Console& c, const char* tid, const char* name);
    void send_game(const Game& g);
    void game_actions(const Game& g);
    void save_now(bool on_here, const std::string& inst, const std::string& item, const std::string& who, const std::string& title, bool open);
    void no_place(const std::string& who);
    void backup_place_then(const std::string& who, std::function<void(const std::string&, const std::string&)> then);
    void save_many();
    // Lot 57 : fiche d'une autre PS5 › « Installer un paquet .pkg de cette PS5… » (/images, /packages/send install).
    void pkg_to_peer(const Console& c);
    // Lot 58 : fiche de cette PS5 › « Déplacer un jeu vers un autre disque… » (/images, /places, /images/plan, /tasks).
    void move_game();  // Jeux › ✕ : mettre aussi sur une PS5, ou envoyer sa partie à un ami
    // « Pour faire de la place » : désinstaller ICI un jeu qui existe aussi sur une autre PS5 — d'abord une copie de sa
    // partie (tâche de sauvegarde de Backup Center), attendue jusqu'au bout, puis la désinstallation (mêmes confirmations
    // que « Désinstaller de … »), jamais si le jeu est ouvert. Suivi pas à pas dans update().
    void free_here(const Game& g);
    void free_follow();
    // phase : 0 rien, 2 désinstallation lancée (le moteur copie d'abord les parties : step « backup_saves », puis « unlist », « uninstall »)
    struct FreeJob { std::string tid, title, task, body, step; int phase = 0, pct = -1; bool asked = false; std::uint64_t next = 0; };
    FreeJob free_;
    // Bibliothèque d'une PS5 jumelée : la fiche d'un élément et ses actions, faites là-bas par son moteur.
    void open_lib_item(const LibItem& x);
    void peer_uninstall(const std::string& inst, const std::string& who, const LibItem& x);  // « Mettre aussi sur… » : un jeu de cette PS5 vers une PS5 jumelée
    void style_console(const Console& c);
    // Groupes de consoles (réglage « center_console_groups ») : un groupe = un lieu (Maison, Bureau…). Sans groupe : comme avant.
    struct GroupView { std::string id, name; std::vector<int> idx; };  // id « ~ » : sans groupe
    const std::vector<GroupView>& group_views() const;
    // Alimentation d'un groupe : les PS5 allumées, une à une, cette PS5 en dernier ; un bilan à la fin.
    void group_power(const GroupView& g, const std::string& action);
    // « Comme celle-ci » : les jeux de cette PS5 qu'une autre n'a pas, vérifiés un à un par le moteur (/deploy/plan), puis envoyés.
    struct Like { std::string key, title; std::uint64_t bytes = 0; bool ok = false; std::string why; };
    void like_this(const Console& target);
    void like_step(std::string instance, std::string name, std::vector<Like> todo, std::size_t at);
    void group_power_step(std::vector<std::pair<std::string, std::string>> todo, std::string action, int ok, std::vector<std::string> refused, std::string games);
    std::vector<GroupView> group_views_calc() const;          // dans l'ordre ; un seul, sans nom, s'il n'y a aucun groupe
    std::vector<int> console_order() const;              // les consoles affichées, dans l'ordre (filtre compris)
    struct CardRow { std::string label; std::vector<int> idx; };
    const std::vector<CardRow>& card_rows() const;
    std::vector<CardRow> card_rows_calc() const;               // rangées de trois, avec le titre du groupe sur la première
    void choose_group(const Console& c);
    std::uint32_t console_color(const Console& c) const;  // 0 : pas de couleur choisie
    const Console* console_at(int i) const;
    std::vector<int> update_rows() const;
    std::string console_line(const Console& c, bool uptime = false) const;  // uptime : « allumée depuis environ… » (fiche)
    std::string console_name(const Console& c) const;
    // « À faire » sur Consoles : calculé de ce qui est déjà relevé (aucun appel en plus). Chaque alerte ouvre l'écran
    // qui règle le problème.
    struct Todo { int kind = 0; int console = 0; std::string title, line; bool warn = true; };  // kind : 0 disque, 1 injoignable, 2 moteur, 3 Backup Center, 4 PS5 Center, 5 accès d'un ami qui finit, 7 règles qui n'ont pas pu agir, 8 jeux sans copie, 9 sauvegarde complète ancienne, 10 installer Backup Center ici (C24), 11 notifications graves (C23), 12 soirée en cours (C18), 13 Commencer (E12), 14 PS5 Center : mise à jour ici (1/12)
    const std::vector<Todo>& todos_all() const;  // toutes les cartes « À faire »
    std::vector<Todo> todos() const;               // 29/11 : sans celles masquées jusqu'au prochain changement
    static std::string todo_sig(const Todo& t) { return "t" + std::to_string(t.kind) + "|" + t.title + "|" + t.line; }
    std::vector<Todo> todos_calc() const;
    void open_todo(const Todo& t);
    // Envoi entre amis, à accepter (conception : docs/CONCEPTION-ps5-center-envoi-amis.md ; attend le moteur).
    struct FriendRow { int type = 0, idx = -1; };  // 0 « À accepter », 1 « Inviter un ami… », 2 un ami, 3 un ami chez qui je suis invité
    std::vector<FriendRow> friend_rows() const;
    void open_incoming(const Snapshot::Offer& o);   // « … veut vous envoyer … » : Refuser sous le curseur, ○ = Refuser
    std::vector<const Snapshot::Offer*> waiting_in() const;  // la file « À accepter » (état « waiting »)
    void choose_account(const std::string& id, const std::string& title);
    void offer_act(const std::string& id, const std::string& action, pbc::Json body, std::string done_text);
    void propose(const Snapshot::Host& h, const Snapshot::Sendable& x);
    void input_offers(std::uint32_t k);
    // Lot 80 : Jeux › OPTIONS « Déployer… » : quoi (0), où avec l'aperçu (1), suivi (2).
    // Jouer à distance (lot 85, docs/CONCEPTION-jeu-a-distance.md) : l'assistant, en lecture seule, lu à l'ouverture.
    void remote_load();
    void input_remote(std::uint32_t k);
    void draw_remote(Surface& s);
    const pbc::Json& rp_list() const { return rp_peer_.empty() ? rp_accounts_ : rp_status_["accounts"]; }  // les comptes montrés
    std::string rp_next() const;  // la première chose à faire
    void remote_help();
    std::string rp_peer_, rp_name_;  // vide : cette PS5
    // 0.4 « Jouer » : associer PS5 Center à la PS5 montrée par son code PIN (le moteur garde les clés, jamais montrées).
    void remote_actions();
    void remote_pair();
    void remote_poll();
    void remote_forget();
    void remote_play();
    void remote_invite();
    void remote_invites();
    // C29b : la carte d'une invitation (code QR du lien, code court en grand, lien) ; ○ ou ✕ la ferme.
    pbc::Json inv_card_;
    void draw_invite_card(Surface& s);
    void invite_card(const std::string& id);
    void remote_room();  // « Salle de jeu… » : demandes, présents, verrou, bloqués (GET/POST /api/v2/play/room)
    std::string rp_why(const pbc::Json& st) const;
    std::uint64_t rp_poll_at_ = 0;  // 0 : rien en cours
    // « Associer un téléphone » : relu chaque seconde tant que l'association attend ; la fenêtre suit l'état.
    void phone_pair();
    void phone_poll();
    void phone_show(const pbc::Json& st);
    std::uint64_t phone_poll_at_ = 0;
    bool phone_open_ = false;
    std::string phone_seen_;  // état + code déjà montrés
    pbc::Json rp_hosts_;
    // Règles « Quand… alors… » (docs/CONCEPTION-automatisations-evenement.md) : cette PS5 ; une autre en lecture.
    void rules_load();
    void rules_post(const std::string& path, const std::string& body);
    void rules_new();
    std::vector<std::pair<std::string, std::string>> rule_presets() const;  // 3.2.62 : texte, corps
    void input_rules(std::uint32_t k);
    void draw_rules(Surface& s);
    bool ev_ = false, ev_loading_ = false;
    std::string ev_peer_, ev_name_;
    pbc::Json ev_json_;
    int ev_sel_ = 0;
    unsigned ev_serial_ = 0;
    bool rp_ = false, rp_loading_ = false, rp_waits_ = false;
    int rp_user_ = 0;
    unsigned rp_serial_ = 0;
    pbc::Json rp_accounts_, rp_status_;
    std::string rp_error_;
    // Accueil : joueurs, galerie, trophées, santé (une rangée de boutons sous les cartes). Lus à l'ouverture seulement.
    enum class Hub { none, search, players, recap, moments, gallery, trophies, health, switches, tasks, organize, notices, help, night, onion, ingame };  // onion : ouvert de Paramètres ou de Santé (pas une vue d'onglet)
    static constexpr int hub_count = 13;
    static constexpr Hub hub_all[hub_count] = {Hub::search, Hub::players, Hub::recap, Hub::moments, Hub::gallery, Hub::trophies, Hub::health, Hub::switches, Hub::tasks, Hub::organize, Hub::notices, Hub::help, Hub::night};
    // Les Switch de la maison : une carte par Switch (Akira lue à l'ouverture), ✕ : déployer un .nro (confirmé Switch par
    // Switch) ou associer Akira à une PS5 (code PIN). Suivi des envois toutes les 2 s, seulement pendant un envoi.
    void switch_load();
    void draw_switch(Surface& s);
    void switch_actions();
    void switch_deploy(const std::string& id, const std::string& app);
    void switch_setup(const std::string& id, const pbc::Json& pins);
    void switch_pins(const std::string& id, std::vector<std::pair<std::string, std::string>> left, pbc::Json pins);
    void switch_poll();
    void switch_setup_poll();
    pbc::Json sw_, sw_plan_, sw_jobs_, sw_setup_;  // sw_setup_ : la dernière configuration « jouer à distance » (étapes)
    std::uint64_t sw_poll_at_ = 0, sw_setup_at_ = 0;  // 0 : rien en cours
    // 0.6 « Souvenirs » : le bilan de la maison (mois ou année) ; ←→ la période, L2 mois ou année. Lu à l'ouverture seulement.
    void recap_load();
    void draw_recap(Surface& s);
    std::string rcp_at() const;     // « AAAA-MM » ou « AAAA »
    std::string rcp_label() const;  // « novembre 2026 » ou « 2026 »
    bool rcp_year_ = false;
    int rcp_offset_ = 0;            // 0 : la période en cours, -1 : la précédente…
    pbc::Json rcp_;                 // réuni : cette PS5 et, pour la période en cours, mes PS5 jumelées
    pbc::Json last_sess_;           // 0.6.12 : bilan de la dernière session finie ici (période en cours seulement)
    // La frise des moments forts : toutes mes PS5 réunies, la plus récente d'abord ; lue à l'ouverture seulement.
    void moments_load();
    void draw_moments(Surface& s);
    std::vector<pbc::Json> mom_;
    std::map<std::string, pbc::Json> hub_body_;  // 0.7 « Le corps » : le ventilateur de chaque PS5 (clé : vide ici, sinon son instance), lu à l'ouverture de Santé
    std::string rcp_absent_;        // les PS5 jumelées qui n'ont pas répondu (leurs chiffres manquent)
    void hub_open(Hub h, bool typing = true);
    void hub_reset();
    void hub_close();
    int hub_index() const;                 // le menu ouvert (ou choisi dans la rangée), -1 : aucun
    std::string hub_next_name() const;     // ce que □ ouvrira
    std::uint64_t hub_due_ = 0;            // lecture du menu à faire quand □ ne défile plus
    void hub_fetch(std::vector<std::string> paths, std::vector<pbc::Json> got, std::function<void(const std::vector<pbc::Json>&)> done);
    // 1/12 : toutes les lectures en même temps ; done à chaque réponse (all : la dernière est arrivée), jamais en série.
    void hub_fetch_all(std::vector<std::string> paths, std::function<void(const std::vector<pbc::Json>&, bool all)> done);
    void input_hub(std::uint32_t k);
    void draw_hub(Surface& s);
    void draw_players(Surface& s);
    void draw_gallery(Surface& s);
    void draw_trophies(Surface& s);
    // 29/11 : la jaquette du jeu d'un lot de trophées (le lot ne porte que son NPWR) : son titre comparé aux jeux déjà lus, aux
    // jeux récents des joueurs et à « Joué cette semaine » ; gardé en mémoire (jamais refait à chaque image).
    std::string trp_game_tid(const std::string& title);
    std::map<std::string, std::string> trp_tid_cache_;
    std::size_t trp_tid_sig_ = 0;
    void draw_grades(Surface& s, int x, int y, const pbc::Json& grades);
    void draw_health(Surface& s);
    void draw_notices(Surface& s);
    void draw_help(Surface& s);
    void draw_organize(Surface& s);
    void draw_search(Surface& s);
    void hub_post(const std::string& path, const std::string& body);  // POST, puis la réponse remplace l'écran
    struct Found { std::string title, line; std::function<void()> fn; };
    std::vector<Found> hub_found();
    std::string hub_query_;
    pbc::Json hub_json_, hub_features_, hub_qr_;
    bool features_boot_ = false;  // 0.6.15 : l'état des fonctions lu une fois au démarrage (barre lumineuse)
    void gallery_load(bool more);
    void gallery_copy_to();
    void gallery_menu();       // OPTIONS : copier les captures, ou n'en montrer qu'un jeu
    std::string gal_title_, gal_title_name_;  // un seul jeu (Title ID, nom), vide : tous
    Hub hub_ = Hub::none;
    int hub_focus_ = -1, hub_sel_ = 0, gal_kind_ = 0;
    unsigned hub_serial_ = 0;
    bool hub_loading_ = false, hub_waits_ = false, gal_view_ = false, gal_more_ = false;
    std::string hub_error_, trp_set_, trp_user_, trp_title_;
    std::vector<std::pair<std::string, pbc::Json>> hub_data_;  // console, réponse
    std::vector<std::string> hub_peers_;                       // même ordre : la PS5 (vide : celle-ci)
    // Tâches : toutes les PS5 réunies (/tasks/summary). Relu toutes les 5 s, seulement écran ouvert et quelque chose en cours.
    struct TaskRow { std::size_t c; pbc::Json t; };
    std::vector<TaskRow> tsk_rows_, tsk_all_;  // montrées (filtrées), toutes
    int tsk_ps5_ = -1, tsk_state_ = 0;          // L2 : une PS5 (-1 toutes) ; R2 : tout, en cours, échecs, finies
    void tasks_filter();
    std::uint64_t tsk_next_ = 0;
    void tasks_load(bool silent);
    void draw_tasks(Surface& s);
    // Joueurs : la page d'un joueur (son accueil). Ses trophées sont lus à l'ouverture de la page.
    void player_open();
    struct Merged { int consoles = 0; std::int64_t today = 0, week = 0, month = 0; };
    std::map<std::string, Merged> ply_merged_;  // même nom sur plusieurs PS5 : les totaux réunis (calculés au chargement)
    void players_merge();
    // 0.6.18 : une carte par joueur : ses entrées (PS5, rang dans sa liste), regroupées par nom, dans l'ordre des PS5.
    std::vector<std::vector<std::pair<std::size_t, std::size_t>>> player_groups() const;
    void player_menu(const pbc::Json& p);  // C29g : OPTIONS sur un joueur (sauvegarder avant de jouer, contrôle parental)
    void player_rule(const pbc::Json& p);
    // C21 : le contrôle parental d'un joueur ; le code parent tapé une fois (gardé en mémoire, jamais écrit).
    void parental_menu(const pbc::Json& p, bool locked);
    void parental_set(const pbc::Json& p, pbc::Json fields, const std::string& done);
    std::string parental_pin_;  // C21 P13 ; 29/11 : gardé 2 min au plus après sa saisie, oublié en quittant l'écran ou de joueur
    std::uint64_t pin_at_ = 0;  // 29/11 : l'heure de la dernière saisie acceptée du code parent (ici ou d'une autre PS5)
    std::string pin_who_;       // 29/11 : le joueur (PS5 + compte) pour qui le code a été tapé
    void features_post(pbc::Json b, const std::string& pin = std::string());  // C21 P1 : Dépannage, avec le code parent s'il est demandé
    // 29/11 : les fonctions en essai, chacune réglée à côté de sa fonction ; une action qui en demande une coupée pose la
    // question sur place (« … est en essai : l'activer ? », Annuler d'abord). Dépannage › Fonctions en essai les liste toutes.
    void essais_load();                                       // l'état des fonctions de cette PS5 (/center/features), à l'ouverture d'un écran
    void essai_post(int i, bool on, const std::string& pin, std::function<void()> then);
    void essai_ask(int i, std::function<void()> then);         // la question sur place, puis l'action redemandée
    bool essai_catch(const std::string& err, std::function<void()> retry);  // un refus « fonction coupée » : la question, vrai
    Choice essai_choice(int i);                               // « … (essai) : allumer / couper », pour un menu ≡ ou ✕
    bool help_essais_ = false;                                 // Dépannage : la liste des fonctions en essai ouverte
    // 29/11 : chaque tuile de l'Accueil se masque (△) jusqu'au prochain changement de son contenu : une signature par tuile,
    // gardée dans le moteur (home_ack « pc_home », commune à la télé et au web) ; Paramètres › Notifications les remet.
    std::vector<std::string> home_hidden_local_;
    void home_hide_ask(const std::string& sig, std::function<void()> after);  // 1/12 : △ : jusqu'au prochain changement, ou demain
    std::uint64_t home_hidden_at_ = 0;
    const std::vector<std::string>& home_hidden() const { return home_hidden_at_ && now_ - home_hidden_at_ < 4000 ? home_hidden_local_ : snap_->home_hidden; }
    bool home_is_hidden(const std::string& sig) const;
    void home_hide(const std::string& sig, std::int64_t until = 0);  // until : « signature@<fin> », la carte revient après
    void home_unhide_all();
    std::string notices_sig() const;
    std::vector<const pbc::Json*> home_notice_list() const;
    bool notices_row() const;
    std::string sister_sig() const;
    bool sister_shown() const;                                 // la tuile Backup Center : seulement s'il y a quelque chose à faire
    // 29/11 : les réglages d'un joueur se font depuis n'importe quelle PS5 : la sienne (fam_peer_ vide) ou une PS5 jumelée,
    // par la liaison ; le code parent est celui de SA PS5 (gardé par PS5, jamais vérifié ici).
    std::string fam_peer_, fam_who_;
    std::map<std::string, std::string> fam_pins_;
    std::string& fam_pin() { return fam_peer_.empty() ? parental_pin_ : fam_pins_[fam_peer_]; }
    int fam_index() const;
    void pin_for(const std::string& peer, const std::string& user) {  // 29/11 : un autre joueur : le code parent est redemandé
        const std::string who = peer + "|" + user;
        if (who != pin_who_) { parental_pin_.clear(); fam_pins_.clear(); pin_at_ = 0; pin_who_ = who; }
    }                                      // l'écran Joueurs : la PS5 du joueur choisi
    void family_post(const std::string& op, pbc::Json body, const std::string& done);
    void family_request(const std::string& op, pbc::Json body, std::function<void(const std::string&)> then);
    void parental_forgot();  // C21 P4 : « Code oublié » à la télé (effacé 24 h plus tard)
    void input_player(std::uint32_t k);
    void draw_player(Surface& s);
    bool ply_ = false, ply_trp_ready_ = false;
    std::size_t ply_c_ = 0, ply_i_ = 0;
    int ply_sel_ = 0;
    pbc::Json ply_trp_;
    // Trophées : lignes montrées (console, jeu), refaites seulement quand les données, le tri ou le joueur changent.
    void trophy_rows();
    void trophy_show();
    void trophy_read(const std::string& peer, const std::string& set, const std::string& title, const std::string& user);
    std::vector<std::string> trophy_players() const;
    std::vector<std::pair<std::size_t, std::size_t>> trp_rows_;
    std::vector<int> trp_show_;  // la liste d'un jeu, filtrée
    std::string trp_player_, trp_peer_, trp_query_;  // trp_query_ : un nom de jeu cherché (OPTIONS)
    int trp_sort_ = 0, trp_filter_ = 0;
    std::vector<pbc::Json> gal_items_;
    std::vector<std::string> gal_marked_;
    pbc::Json gal_share_;          // 29/11 : le lien de partage d'une capture (adresse, code QR), affiché par-dessus la Galerie
    void gallery_share();
    void draw_gal_share(Surface& s);
    // 30/11 : Réglages d'onionHEN (son config.ini, liste blanche du moteur) : ventilateurs, barre en jeu, raccourcis, accueil.
    // C39b : « En jeu » (Consoles, après Santé) : l'état de la partie relu toutes les 5 s écran ouvert, le bandeau, les alertes.
    // C41 : Santé › l'historique de chaque PS5 (/health/history, par la liaison what=health-1h|24h|7d), lu à l'ouverture et
    // quand la période change (R2) ; ramené à 96 colonnes à l'arrivée (le dessin ne refait aucun calcul).
    struct HistView { std::vector<int> cpu, fan, load, mem; std::vector<bool> game; int last[4] = {-1, -1, -1, -1}; bool load_ok = false, sensors = false, fan_on = false; };
    std::map<std::string, HistView> hub_hist_;
    int hist_range_ = 1;  // 0 : 1 h, 1 : 24 h, 2 : 7 jours
    void health_hist_load();
    pbc::Json ingame_;
    std::uint64_t ingame_at_ = 0;
    bool ingame_wait_ = false;
    void ingame_load();
    void draw_ingame(Surface& s);
    void input_ingame(std::uint32_t k);
    pbc::Json onion_, fan_;  // fan_ : C39, le seuil réglé par notre moteur (/fan), en tête de la rubrique Ventilateurs
    bool onion_from_health_ = false, onion_from_ingame_ = false;
    void fan_menu(std::function<void()> done);  // 1/12 : le seuil des ventilateurs, le même choix depuis Santé et « En jeu »
    std::vector<int> onion_lines() const;  // -1 : seuil natif ; 0… : réglage d'onionHEN ; 1000 : Boutique ; 1001 : réglage d'origine
    std::string fan_status() const;
    void fan_post(int target);
    void onion_load();
    void onion_post(const pbc::Json& body);
    std::vector<int> onion_rows() const;  // les lignes montrées (index dans la table), dans l'ordre
    std::string onion_value(const pbc::Json& x) const;
    const pbc::Json& onion_item(const std::string& id) const;
    void draw_onion(Surface& s);
    void input_onion(std::uint32_t k);
    // 30/11 : Galerie › Éditer, jamais l'original : « Mes copies » (gal_src_ 1), renommer une copie, recadrer en copie PNG.
    int gal_src_ = 0, crop_fmt_ = 0, crop_zoom_ = 0;
    bool gal_crop_ = false;
    float crop_cx_ = 0.5f, crop_cy_ = 0.5f;
    void gallery_edit(std::vector<Choice>& ch);
    void gallery_rename();
    void gallery_trim();  // 2/12 : Couper une vidéo WebM en copie (début, puis fin, en m:ss)
    void gallery_crop_save();
    void crop_frame(int& x, int& y, int& w, int& h) const;
    void input_gal_crop(std::uint32_t k);
    void draw_gal_crop(Surface& s);
    // 3.2.65 : Couper une vidéo à la manette, sur une barre de temps (début, fin, durée) ; pas de décodeur : l'aperçu de la
    // console reste affiché. Sans durée connue : l'ancienne saisie m:ss.
    bool gal_trim_ = false;
    int trim_a_ = 0, trim_b_ = 0, trim_side_ = 0, trim_dur_ = 0;
    void input_gal_trim(std::uint32_t k);
    void draw_gal_trim(Surface& s);
    void gallery_trim_send(const std::string& id, int from, int to);
    pbc::Json gal_info_, trp_list_;
    std::uint64_t seen_view_ = 0;
    // Boutique (lot 84, docs/CONCEPTION-boutique-payloads.md) : en lecture. Tout vient du moteur (/api/v2/shop/*).
    void input_shop(std::uint32_t k);
    void draw_shop(Surface& s);
    void draw_shop_app(Surface& s);
    void shop_load(bool refresh);
    void shop_open(const std::string& id);
    const std::vector<int>& shop_rows();
    void input_payloads(std::uint32_t k);
    void payload_start(const Payload& p);
    void payload_import();
    void payload_find(std::vector<std::pair<std::string, std::string>> dirs, std::size_t i, std::vector<std::pair<std::string, std::string>> found);
    void draw_payloads(Surface& s);
    bool proc_payloads_ = false;  // Processus › Payloads (□)
    int pay_sel_ = 0;
    enum class ShopState { none, loading, ready, waits, failed };
    ShopState shop_state_ = ShopState::none;
    pbc::Json shop_apps_, shop_app_;
    std::string shop_error_, shop_search_, shop_cat_, shop_id_, shop_app_error_;
    bool shop_credits_ = false, shop_updates_ = false, shop_app_loading_ = false, shop_dirty_ = true;
    int shop_sel_ = 0;
    // C14 : Boutique en trois vues (□) : Applis homebrew, Orbit, BlackBox (ces deux-là seulement si l'appli est sur cette
    // console) ; filtres en pastilles (↑ pour y aller, ← → pour choisir). Orbit et BlackBox : notre passerelle
    // (/api/v2/apps-downloads), lue à l'ouverture de la Boutique et sur △ ; rien n'est changé chez eux.
    int shop_src_ = 0, shop_pill_ = 0, shop_filter_ = 0, store_sel_ = 0;
    bool shop_pills_ = false, shop_installed_ = false, shop_dl_loading_ = false, store_dirty_ = true;
    unsigned shop_dl_serial_ = 0;
    pbc::Json shop_dl_;
    std::string store_place_;  // le disque choisi (son nom) ; vide : tous
    std::vector<int> store_rows_;
    std::vector<std::string> shop_cats() const;
    void shop_dl_load(bool fresh);
    const std::vector<int>& store_rows();
    void input_store(std::uint32_t k);
    void draw_store(Surface& s);
    void store_open(const pbc::Json& x);
    void store_places(std::function<void(const pbc::Json&)> done);
    void draw_shop_pills(Surface& s);
    unsigned shop_serial_ = 0;
    std::uint64_t shop_retry_ = 0, shop_poll_at_ = 0;
    pbc::Json shop_job_, shop_mine_;  // l'installation en cours ; ce qui vient de la Boutique
    void shop_poll();
    bool shop_adoptable() const;  // C13 : la fiche ouverte est installée ici, mais pas par la Boutique (« Gérer ce titre… »)
    bool shop_busy() const { return shop_job_.is_object() && !shop_job_["finished"].as_int(); }
    std::vector<int> shop_rows_;
    void open_deploy(bool follow);
    void install_game(const Game& g);  // « Installer sur… » d'un jeu de la bibliothèque
    void deploy_reset();
    void deploy_read(std::function<void()> done);
    void deploy_fetch(std::vector<std::string> paths, std::vector<pbc::Json> got, std::function<void(const std::vector<pbc::Json>&)> done);
    void deploy_plan();
    void deploy_next_disk(int d);
    void deploy_act(const pbc::Json& job, const pbc::Json& t);
    deploy::Target deploy_row(const pbc::Json& t);
    std::string deploy_name(const pbc::Json& t) const;
    std::vector<std::pair<int, int>> deploy_lines() const;
    void input_deploy(std::uint32_t k);
    void draw_deploy(Surface& s);
    void deploy_targets();
    void deploy_launch(std::vector<deploy::Target> todo, std::size_t i);
    void deploy_poll();
    bool dep_ = false, dep_loaded_ = false, dep_busy_ = false, dep_console_ = false;  // dep_console_ : .pkg installé par la console
    int dep_step_ = 0, dep_sel_ = 0, dep_pick_ = 0, dep_group_ = -1;
    std::uint64_t dep_next_ = 0;
    bool dep_legacy_ = false, dep_game_ = false, dep_only_console_ = false;  // legacy : moteur sans /deploy
    unsigned dep_serial_ = 0;  // une réponse d'un écran fermé ou changé est ignorée
    std::string dep_error_, dep_first_error_, dep_tid_, dep_title_, dep_version_;
    std::function<void()> dep_send_;  // « Mettre aussi sur… », si le moteur refuse ce jeu
    std::vector<deploy::Source> dep_alts_;
    std::vector<std::pair<std::int64_t, deploy::Source>> dep_backups_;
    std::vector<deploy::Source> dep_src_;
    std::vector<deploy::Disk> dep_disks_;
    std::vector<deploy::Target> dep_dst_;
    std::vector<std::string> dep_refused_;
    pbc::Json dep_jobs_;
    void draw_queue(Surface& s);
    void draw_send(Surface& s);

    Model& model_;
    app::Font font_;
    Covers covers_;                    // lot 76 : jaquettes des listes de jeux
    static constexpr int grid_cols = 6, grid_gap = 24, grid_tile = (1920 - 96 * 2 - (grid_cols - 1) * grid_gap) / grid_cols;  // 268 px
    Covers tiles_;                     // lot 82 : grandes jaquettes de la grille de Jeux
    Covers view_;                      // visionneuse : l'image entière
    std::uint64_t seen_covers_ = 0, seen_tiles_ = 0;
    std::int64_t minute_seen_ = 0;  // 2/12 : « depuis… », « vue il y a… » : une image par minute, sans attendre un relevé
    bool games_list() const { return game_view_ == 3 || !snap_->covers || game_list_; }  // « Pour faire de la place » et sans jaquettes : la liste
    void draw_game_grid(Surface& s, const std::vector<const Game*>& rows);
    void game_display();               // L2 : tri, PS5 affichée, grille ou liste
    bool game_list_ = false, game_list_seen_ = false;
    // Jaquette d'un jeu (sz × sz), sinon la tuile de repli de Backup Center (même dessin) avec son titre.
    void game_cover(Surface& s, int x, int y, int sz, const std::string& tid, const std::string& title, const std::string& kind = {});
    struct ListLook { bool covers = true, compact = false; int h = 88, cover = 64, tx = 96, ty1 = 12, ty2 = 52; };
    ListLook list_look() const;
    app::Image logo_, ps5_;
    std::shared_ptr<const Snapshot> snap_ = std::make_shared<Snapshot>();
    std::uint64_t seen_serial_ = 0, now_ = 0, started_ = 0;
    Tab tab_ = home;  // C26 : on arrive sur l'Accueil (Paramètres › Affichage : ou sur Jeux)
    int focus_ = 0;            // carte choisie (Consoles)
    int group_filter_ = 0;     // Consoles : 0 « Tout », puis chaque groupe (rangée de choix)
    bool sheet_ = false;       // fiche d'une console ouverte
    std::string sheet_id_;     // la console de la fiche (vide : cette PS5)
    bool sheet_here_ = true;
    int sheet_sel_ = 0;
    bool lib_ = false;         // fiche › « Voir sa bibliothèque »
    bool diag_ = false;        // fiche › « Diagnostic »
    bool play_ = false;        // fiche › « Temps de jeu »
    bool auto_ = false;        // fiche de cette PS5 › « Automatisations »
    bool hist_ = false;        // fiche › « Historique »
    bool log_ = false;         // fiche › « Journal du moteur »
    // C40 : fiche › « Stockage et dossiers » : les disques de cette PS5 (lieux de Fichiers, ici ou par la liaison), puis leurs
    // dossiers, en lecture seule. files_place_ vide : la liste des disques.
    bool files_ = false, files_wait_ = false, files_all_ = false;
    std::string files_console_, files_place_, files_root_, files_path_, files_label_, files_error_;
    pbc::Json files_places_, files_list_;
    int files_sel_ = 0;
    void files_open(const Console& c);
    void files_load();
    std::vector<pbc::Json> files_rows() const;
    void draw_files(Surface& s);
    void input_files(std::uint32_t k);
    void files_copy_ask(const std::string& path);  // 2/12 : copier ce dossier vers une clé ou un NAS (essai)
    // Lot 70 : ce qui se déduit des données (alertes « À faire », groupes, rangées de cartes, liste de jeux), calculé une
    // fois quand les données, la vue, la langue ou la minute changent, jamais à chaque image.
    struct Derived {
        int sort = 0;
        std::string console, search;
        std::uint64_t serial = 0;  // le numéro de l'instantané du modèle (jamais réutilisé)
        int filter = -1, view = -1, store = -1;
        std::string lang;
        std::int64_t minute = -1;
        std::vector<Todo> todos;
        std::vector<GroupView> views;
        std::vector<CardRow> rows;
        std::vector<const Game*> games;
        int to_back_up = -1;  // jeux « À sauvegarder » (toutes PS5), pour la pastille ; -1 : jeux pas encore lus
    };
    mutable Derived derived_;
    void derive() const;
    int last_tab_ = -1;        // l'onglet de l'image d'avant (« Joué cette semaine » : une lecture par ouverture de l'accueil)
    bool sess_ = false;        // « Sessions de jeu » (temps de jeu, fiche d'un jeu)
    int sess_sel_ = 0;
    std::string sess_id_, sess_tid_, sess_title_, sess_who_;
    int log_sel_ = 0;
    std::string log_search_;
    bool kb_open_ = false, kb_shift_ = false;
    int kb_step_ = 0;  // la page du clavier (R1 : suivante ; kb_layout.hpp, selon la langue)
    int kb_row_ = 0, kb_col_ = 0;
    std::string kb_title_, kb_text_;
    std::function<void()> kb_done_;  // à la fermeture du clavier (mot de passe du coffre)
    std::function<void(const std::string&)> kb_apply_;
    bool kb_entry_ = false;  // 1/12 : saisie validée seulement (open_entry), ○ annule
    void open_entry(std::string title, std::string text, std::function<void(const std::string&)> done);
    int hist_sel_ = 0;
    int auto_sel_ = 0;
    int play_sel_ = 0;
    int lib_sel_ = 0;
    int up_sel_ = 0, proc_sel_ = 0, game_sel_ = 0;
    int proc_console_ = 0;     // Processus : index de la console choisie (◀ ▶)
    int game_view_ = 0;        // Jeux : 0 tous, 1 sur une seule PS5, 2 sur plusieurs
    int game_sort_ = 0;  // lot 81 : tri
    int game_store_ = 0;  // lot 81 : où (0 partout, 1 interne, 2 USB, 3 stockage étendu, 4 M.2)
    std::string game_console_, game_search_;  // une seule PS5 (identifiant, vide : toutes), recherche
    int game_console_index() const;           // -1 : toutes
    int friend_sel_ = 0;       // Amis : 0 « Inviter un ami… », puis les amis
    bool journal_ = false;     // Amis › journal d'un ami
    std::string journal_name_;
    int journal_sel_ = 0;
    int offer_view_ = 0;       // Amis : 0 la liste, 1 « À accepter », 2 « Envoyer à … »
    int offer_sel_ = 0;
    std::string send_host_;    // l'ami chez qui j'envoie (offer_view_ 2)
    std::set<std::string> offers_seen_;  // propositions déjà montrées en fenêtre
    std::unique_ptr<Dialog> dialog_;
    std::string toast_;
    std::uint64_t toast_until_ = 0;
    unsigned quit_ = 0;
    std::vector<std::uint32_t> backdrop_;  // le fond violet, calculé une fois (recopié à chaque dessin)
    // C27 : l'ambiance de Backup Center : la grande image floue du jeu mis en avant, fondue dans le fond ; calculée une fois
    // par jeu, par thème et par sens d'écriture, recopiée ensuite (rien de lourd à chaque image).
    std::vector<std::uint32_t> hero_bg_;
    std::string hero_key_;
    std::vector<std::string> playing_seen_;  // les autres PS5 où une partie était en cours (son à l'arrivée d'une partie)
    bool playing_init_ = false;
    std::string featured_tid() const;
    bool draw_hero_bg(Surface& s, const std::string& tid, bool dark);
    int backdrop_theme_ = 0;               // … dans le thème où il a été calculé
    std::string theme_seen_ = "nuit";
    std::uint64_t theme_local_at_ = 0;     // thème choisi ici : gardé 3 s avant de relire le moteur
    bool backdrop_mirrored_ = false;       // … dans le sens où il a été calculé (rtl_layout)
    Engine engine_ = Engine::starting;
    bool retry_ = false;
    bool engine_wait() const { return (!snap_->connected && now_ - started_ > 2500) || snap_->too_old(); }
    bool bc_missing() const;  // cette PS5 n'a pas l'appli Backup Center
    std::string pair_code() const;
    std::shared_ptr<std::string> pending_toast_ = std::make_shared<std::string>();  // écrit par le fil du modèle
    // Coffre (app/src/vault_flow.cpp) : le parcours commun avec Backup Center. Les réponses attendent leur tour ici.
    struct VaultBox { std::mutex mu; std::vector<std::function<void()>> list; };
    std::shared_ptr<VaultBox> vault_box_ = std::make_shared<VaultBox>();
    std::shared_ptr<vaultui::Flow> vault_;
    std::string vault_title_;
    void vault_setup();
    std::shared_ptr<std::mutex> pending_mu_ = std::make_shared<std::mutex>();
    // Réponse d'une vérification (fil du modèle) : la suite s'ouvre au prochain update(), sur le fil de l'écran.
    // Les réponses du moteur, appliquées dans le fil de l'image : une FILE. Avant, une seule place : deux réponses arrivées
    // entre deux images s'écrasaient (la Boutique, qui lit trois routes à l'ouverture, restait sur « Lecture… »).
    struct StepQueue {
        std::vector<std::function<void()>> q;
        StepQueue& operator=(std::function<void()> f) { if (f) q.push_back(std::move(f)); return *this; }
        StepQueue& operator=(std::nullptr_t) { return *this; }
        explicit operator bool() const { return !q.empty(); }
    };
    std::shared_ptr<StepQueue> pending_step_ = std::make_shared<StepQueue>();
};

}  // namespace center
