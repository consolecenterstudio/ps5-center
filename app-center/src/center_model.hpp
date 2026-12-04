// SPDX-License-Identifier: AGPL-3.0-or-later
// Données de PS5 Center : ce que le moteur (celui de Backup Center, partagé) sait de cette PS5 et des PS5 jumelées.
// Un fil à part interroge le moteur ; l'interface lit le dernier instantané et n'attend jamais le réseau.
// Seulement des routes /api/v2 qui existent déjà. Rien n'est relevé quand personne ne regarde (performance) :
//   - les consoles : ce qui tourne toutes les 15 s, l'espace libre et les versions une fois par minute, seulement quand
//     Consoles ou Mises à jour est affiché ; /status (5 s) sert aussi de relevé pour cette PS5 ;
//   - les relevés lourds (processus, jeux de chaque PS5, bibliothèque d'une autre PS5) : à l'ouverture de l'écran
//     et quand on demande « Actualiser » (△), jamais en boucle ;
//   - l'envoi d'une mise à jour : toutes les 2 s tant qu'il est en cours.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <ctime>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "core/json.hpp"
#include "center_http.hpp"  // Endpoint, http() : « X-PBC-Client: center/<version> »

namespace center {

// C29c : la qualité de la liaison avec une autre PS5, en quatre niveaux (Excellent ≤ 20 ms, Bon ≤ 40, Jouable ≤ 80, Faible).
// Médiane des 5 derniers temps de réponse relevés ; le niveau ne change qu'après 3 lectures d'affilée qui donnent le même
// autre niveau (pas de clignotement). Rien de neuf à mesurer : le moteur relève déjà rtt_ms. Aucun calcul au rendu.
inline int link_level_of(int ms) { return ms < 0 ? -1 : ms <= 20 ? 0 : ms <= 40 ? 1 : ms <= 80 ? 2 : 3; }
struct LinkQuality {
    int hist[5] = {0, 0, 0, 0, 0};
    int n = 0, at = 0;            // mesures gardées, prochaine place
    int level = -1;               // 0 Excellent, 1 Bon, 2 Jouable, 3 Faible ; -1 : pas encore mesurée
    int median = -1, lo = -1, hi = -1;
    int pending = -1, streak = 0;  // un autre niveau vu streak fois d'affilée
    void add(int ms) {
        if (ms < 0) { *this = LinkQuality(); return; }  // plus de mesure (injoignable) : on repart de zéro
        hist[at] = ms; at = (at + 1) % 5; if (n < 5) ++n;
        int v[5];
        for (int i = 0; i < n; ++i) v[i] = hist[i];
        for (int i = 1; i < n; ++i) for (int j = i; j > 0 && v[j - 1] > v[j]; --j) { const int t = v[j]; v[j] = v[j - 1]; v[j - 1] = t; }
        median = v[n / 2]; lo = v[0]; hi = v[n - 1];
        const int want = link_level_of(median);
        if (level < 0 || want == level) { level = want; pending = -1; streak = 0; return; }
        if (want == pending) ++streak; else { pending = want; streak = 1; }
        if (streak >= 3) { level = want; pending = -1; streak = 0; }
    }
    bool operator==(const LinkQuality&) const = default;
};

struct Console {
    std::string id;            // vide : cette PS5 ; sinon l'instance de liaison de la PS5 jumelée
    std::string key;           // clé du nom et de la couleur choisis (link_id de cette PS5, ou l'instance de la PS5 jumelée)
    std::string name;          // nom affiché (celui du système, vu par la liaison)
    bool here = false;         // cette PS5
    bool online = false;       // répond en ce moment
    bool paired = false;
    bool remote = false;       // par Internet
    int rtt_ms = -1;           // temps de réponse, -1 inconnu
    LinkQuality link;          // C29c : son niveau (gardé d'un relevé à l'autre)
    std::int64_t last_seen = 0;
    std::string firmware;      // système de la console (« 10.01 »)
    std::string bc_version;    // Backup Center installé là-bas (version de son moteur)
    std::int64_t started = 0;  // démarrage de son moteur (/status « started_at ») : « allumée depuis environ… »
    int rules_refused = 0;     // règles « Quand… alors… » qui n'ont pas pu agir en 24 h (/status)
    std::int64_t full_at = 0;  // dernière sauvegarde complète réussie (/status « full_at »), 0 : aucune ou moteur ancien
    bool suite_known = false;  // le moteur dit quelles applis de la suite sont installées (/status « suite »)
    std::string pc_version;    // PS5 Center installé là-bas (vide : pas installé)
    std::string bc_app;        // l'appli Backup Center installée là-bas (vide : pas installée), d'après « suite »
    bool details = false;      // état, espace et premier plan reçus
    std::uint64_t free = 0, total = 0;   // stockage interne
    struct Disk { std::string kind, label; std::uint64_t free = 0, total = 0; bool operator==(const Disk&) const = default; };  // kind : internal, usb, ext, m2
    std::vector<Disk> disks;             // tous ses disques (/storage), lus une fois par minute ; vide : moteur plus ancien
    std::string fg_title, fg_tid;        // appli au premier plan (vide : menu d'accueil)
    bool fg_game = false, fg_known = true;  // fg_known faux : la console ne dit pas ce qui est ouvert (jamais « Menu d'accueil »)
    std::int64_t fg_at = 0;              // heure (s) de la dernière lecture réussie du premier plan ; 0 : jamais lu
    // 0.3 « Maison » : qui joue et depuis quand (session ouverte de ce jeu), relus avec ce qui tourne ; gardés quand la
    // console s'éteint (« dernière partie »). Santé : relue toutes les 5 s, seulement quand la Maison est à l'écran et
    // que les capteurs sont allumés (Dépannage) ; 0 / -1 : inconnu (affiché « — »). Consommation : aucune lecture connue.
    std::string player;
    std::int64_t play_since = 0;
    int cpu_temp = 0, soc_temp = 0, mhz = 0;
    std::int64_t mem_free_mb = -1;
    int watts = -1;
    bool sensors = false;  // capteurs allumés là-bas
    bool vitals = false;   // santé lue au moins une fois
    bool operator==(const Console&) const = default;
};

// Un payload rangé sur la console (/api/v2/tools) ; version et origine : moteurs récents.
struct Payload { std::vector<std::pair<std::string, std::string>> versions; std::string key, name, file, proc, origin, version, sha256; int pid = 0; bool autoload = false, prot = false; };
struct Proc {
    int pid = 0;
    std::string name;
    int memory_mb = 0;
    bool self = false, prot = false;
};

// Un jeu et les PS5 qui l'ont (« Où est ce jeu ? ») : même Title ID = même jeu.
struct Game {
    std::string title, tid;
    bool app = false;  // lot 81 : une appli (pas un jeu) ; seulement dans la vue « Applications »
    struct Where { int console = 0; std::uint64_t bytes = 0; std::string key; std::uint64_t save = 0; std::string ver; int dlc = -1; std::string item; std::string store; };  // store (lot 81) : internal, usb, ext, m2 ; vide : pas dit (moteur plus ancien)  // item : sa clé sur cette PS5-là (sauvegarder sa partie là-bas)  // index dans Snapshot::consoles ; key : l'élément (ici, pour l'envoyer) ; save : taille de ses parties ; ver, dlc : sa version et ses DLC là-bas (vide, -1 : pas lus)
    std::vector<Where> where;
    std::int64_t played = 0;  // secondes jouées, toutes les PS5 allumées (lot 81)
    std::int64_t saved = 0;   // dernière copie d'une partie, toutes PS5 réunies (heure Unix), 0 : aucune
    std::string saved_at;     // où est cette copie : « NAS (FTP) », « USB (PS5 du salon) »…
    int to_save = -1;         // 3.2.64 : « à sauvegarder » d'après le moteur d'une PS5 allumée (1 oui, 0 non) ; -1 : pas dit (moteur ancien)
    bool versions_differ() const { std::string a; for (const auto& w : where) { if (w.ver.empty()) continue; if (a.empty()) a = w.ver; else if (w.ver != a) return true; } return false; }
    // Bloc 4 : une copie de plus de 30 jours est « ancienne » ; unsaved() : une partie sur une PS5, et aucune copie récente.
    bool old_copy() const { return saved > 0 && static_cast<std::int64_t>(std::time(nullptr)) - saved > 30 * 86400; }
    // 3.2.64 : la même source que Backup Center (le nombre et la liste « À sauvegarder ») ; un moteur ancien : l'ancienne règle.
    bool unsaved() const { if (to_save >= 0) return to_save > 0; if (saved && !old_copy()) return false; for (const auto& w : where) if (w.save) return true; return false; }
    std::uint64_t bytes() const { std::uint64_t b = 0; for (const auto& w : where) b = b > w.bytes ? b : w.bytes; return b; }
};

// Bibliothèque d'une PS5 jumelée (/link/peer-library) : ce qu'elle a, et si c'est aussi ici.
struct LibItem {
    std::string title, tid, kind;
    std::uint64_t bytes = 0;
    std::string here;  // « both » aussi ici, « missing » pas ici, « save_only » seulement une partie
    std::string key, image_type, save;  // save : « there », « here », « same »… (plan des parties déjà calculé)
    bool save_only = false, has_save = false, has_content = false;
};

// Contrat d'API attendu du moteur (/status « api ») : en dessous, PS5 Center demande de mettre Backup Center à jour.
inline constexpr int kNeedApi = 1;

struct Snapshot {
    bool connected = false, ever_connected = false;
    int api = 0;                         // /status « api » (absent : 0, moteur trop ancien)
    bool api_ignored = false;            // aperçu Mac (--ignore-api) : mesures sur un moteur sans « api »
    bool too_old() const { return connected && !api_ignored && api < kNeedApi; }
    std::string version;                 // notre moteur (Backup Center) sur cette PS5
    std::vector<Console> consoles;       // cette PS5 d'abord, puis les PS5 jumelées
    bool consoles_loaded = false;
    std::vector<Payload> payloads;       // payloads de la même console
    std::vector<Proc> procs;             // processus de la console choisie (payloads, outils)
    std::string procs_of;                // la console de ces processus (vide : cette PS5)
    bool procs_loaded = false;
    std::int64_t free_memory_mb = -1;    // mémoire flexible libre du système
    pbc::Json push = pbc::Json();        // état de « mettre à jour une autre PS5 » (/update/push)
    pbc::Json names = pbc::Json::object();  // réglage « center_console_names » : {clé: {name, color}} (affichage seulement)
    // Réglage « center_console_groups » : {groups: [{id, name}] (dans l'ordre), members: {clé de console: id}} ; le moteur
    // le nettoie (16 groupes, noms 1-24 car., 64 consoles, membres orphelins retirés) : c'est sa version relue qui compte.
    pbc::Json groups = pbc::Json::object();
    bool procs_failed = false;               // Processus : la console n'a pas répondu (pas « aucun outil »)
    std::vector<std::string> games_missing;  // Jeux : les PS5 allumées qui n'ont pas répondu
    // Première ouverture : réglage « center_welcome_seen » (une fois par console). settings_loaded : réglages lus au moins
    // une fois (pas d'accueil qui clignote avant). welcome_address : l'adresse de cette PS5 (/status « address »).
    bool settings_loaded = false, welcome_seen = false;
    std::string seen_version;  // 1/12 : réglage « center_seen_version » (« PS5 Center X est installé » déjà montré)
    // Sons, partagés avec Backup Center (même moteur) : comme lui, sons de l'interface oui, musique non par défaut.
    bool sound_ui = true, music = false;
    int volume = 70;
    std::string language = "auto";  // réglage du moteur « language » (partagé avec Backup Center)
    pbc::Json credits;              // /credits.json (Paramètres › À propos), lu à la demande
    // Lot 77 : Paramètres de PS5 Center (moteur : center_*), et les mises à jour automatiques (communes).
    std::string theme = "nuit";     // réglage du moteur « theme », le même que Backup Center (lot 79)
    std::string start_tab = "consoles";
    bool show_offline = true, covers = true, compact = false, games_list = false, task_toast = true;
    int refresh_s = 15;
    int showcase_min = 3;           // 0.3 : vitrine après 3 ou 10 min sans touche, 0 : jamais (center_showcase)
    int play_q = 720;               // C29c : qualité du jeu dans la page (center_play_q : 1080, 720, 540)
    bool suite_suggest_off = false; // C24 : ne plus proposer l'autre appli (réglage commun aux deux applis)
    std::vector<std::string> home_hidden;  // 29/11 : les tuiles de l'Accueil masquées jusqu'au prochain changement (home_ack « pc_home »)
    bool start_off = false;         // E12 (C25) : la carte « Commencer » retirée de l'Accueil (center_start_off)
    int phones = 0;                 // E12 : appareils associés de la famille (pas les amis), d'après /devices
    bool update_auto_check = true, update_auto_install = false;
    pbc::Json news;                 // /center/nouveautes.json (Paramètres › Mises à jour), lu à la demande
    std::set<std::string> has_title;  // « <console>|<titre> » : ce que chaque PS5 a déjà (déploiement)
    std::string task_note;          // « Terminé : … » / « Échec : … » d'une tâche de cette PS5 qui vient de finir
    std::uint64_t task_note_id = 0;
    std::string welcome_address;
    std::string pair_code;  // le code d'association de cette PS5 (/pair-code, boucle locale), relu à chaque reconnexion
    std::vector<Game> games;             // jeux de toutes les PS5 qui répondent, par titre
    std::vector<Game> apps;              // lot 81 : leurs applis (vue « Applications » seulement), par titre
    bool games_loaded = false;
    // Disques des PS5 jumelées vus d'ici (/places, type « peer ») : où envoyer un jeu.
    struct PeerPlace { std::string id, instance, label; std::uint64_t free = 0; };
    std::vector<PeerPlace> peer_places;
    std::string lib_of;                  // la PS5 de cette bibliothèque (instance)
    std::vector<LibItem> lib;
    bool lib_loaded = false;
    std::string lib_error;
    std::string diag_of;                 // diagnostic : « here » (ports de cette PS5) ou l'instance d'une PS5 jumelée
    pbc::Json diag = pbc::Json();        // /network/test (ici) ou /wan/test (PS5 par Internet)
    bool diag_loaded = false;
    // Temps de jeu (historique) d'une console : par jeu, le plus joué d'abord. play_wait : le moteur ne relaie pas encore
    // celui d'une autre PS5 (/link/peer?what=playtime demandé à la session principale).
    struct Played { std::string title, tid; std::int64_t seconds = 0; };
    std::string play_of;
    std::vector<Played> played;
    bool play_loaded = false, play_wait = false;
    // Lot 68 : « Joué cette semaine » (accueil) : le temps de jeu des 7 derniers jours sur toutes les PS5 en ligne
    // (/playtime/sessions ici, /link/peer?what=sessions ailleurs), et les 3 jeux les plus joués. Lu une fois par
    // ouverture de l'accueil (week_load), jamais au fil des relevés.
    struct WeekGame { std::string tid, name; std::int64_t minutes = 0; std::string player; int console = -1; };  // C34 : le joueur qui y a le plus joué, et sa PS5
    bool week_loaded = false;
    std::int64_t week_minutes = 0;
    std::vector<WeekGame> week_top;
    int week_ps5 = 0, week_old = 0;  // PS5 lues ; PS5 dont le moteur ne donne pas encore les sessions
    // Lot 62 : sessions de jeu d'une PS5 (« here » ou une instance), d'un jeu ou de tous, les plus récentes d'abord.
    // sess_state : 0 lues, 1 le moteur de cette PS5 ne les donne pas encore, 2 injoignable.
    struct Session { std::string title, name, account; std::int64_t start = 0, end = 0, minutes = 0; bool open = false; };  // open : en cours
    std::string sess_of, sess_title;
    std::vector<Session> sessions;
    bool sess_loaded = false;
    int sess_state = 0;
    // Lot 59 : journal du moteur d'une PS5 (lignes PBC…, le plus récent d'abord), lecture seule, à la demande.
    // log_state : 0 lu, 1 le moteur de cette PS5 ne le donne pas encore (route absente), 2 injoignable.
    std::string log_of;
    std::vector<std::string> log_lines;
    bool log_loaded = false;
    int log_state = 0;
    // Amis : appareils associés avec des droits limités (/devices, scope « friend »). Droits vérifiés par le moteur.
    struct Friend { std::string id, name; std::vector<std::string> rights; std::int64_t expires = 0, created = 0; bool operator==(const Friend&) const = default; };
    std::vector<Friend> friends;
    bool friends_loaded = false;
    // Journal d'un ami (/link/journal?device=) : le plus récent d'abord, 90 jours.
    struct Entry { std::int64_t t = 0; std::string what, why; bool ok = false; };
    std::string journal_of;
    std::vector<Entry> journal;
    bool journal_loaded = false;
    // Envoi entre amis, à accepter (routes du moteur, étape 1 : propositions ; étape 2 : « Envoyer maintenant » sur une
    // proposition acceptée). offers_wait : le moteur ne les a pas (404), rien n'est affiché ni envoyé.
    // state : waiting, accepted, refused, cancelled, expired ; « sending » (mes envois), « done » (reçus).
    struct Offer { std::string id, peer, peer_name, title, tid, kind, state, user; std::uint64_t bytes = 0; std::int64_t created = 0, expires = 0; bool operator==(const Offer&) const = default; };
    struct Host { std::string id, name; std::vector<std::string> rights; std::int64_t expires = 0; bool online = false, can_send = false; std::int64_t free = -1; bool operator==(const Host&) const = default; };
    std::vector<Host> hosts;                  // amis chez qui je suis invité (/link/guest-of)
    std::vector<Offer> offers_in, offers_out;  // reçues (toutes, 30 jours) ; mes propositions et leur état
    bool offers_loaded = false, offers_wait = false;
    int offers_waiting() const { int n = 0; for (const auto& o : offers_in) if (o.state == "waiting") ++n; return n; }
    // Ce que je peux proposer (/items) : un jeu de cette PS5, ou la partie d'un jeu qui n'est pas installé (« save: »).
    struct Sendable { std::string kind, title, tid, key; std::uint64_t bytes = 0; };
    std::vector<Sendable> sendables;
    bool sendables_loaded = false;
    struct Account { std::string id, name; bool operator==(const Account&) const = default; };
    std::vector<Account> accounts;            // comptes de cette PS5 (/accounts) : où restaurer une partie reçue
    // Automatisations de cette PS5 : plans du moteur de sorte « maintenance » (action reboot, update_self, update_peers),
    // avec le calendrier des plans. Créés désactivés à la première ouverture ; maint_ok faux : le moteur les refuse (trop
    // ancien), l'écran attend le moteur. last_result : un code du moteur (« ok:2 », « remise:jeu », « prevenu »…).
    struct Auto { std::string id, action, timing = "daily", last_result; bool enabled = false; int minute = 4 * 60; unsigned weekdays = 127; std::int64_t last_run = 0, next_run = 0; };
    bool maint_ok = false;
    // Nos applis sur cette PS5 (/apps/suite) : {PPSA99950|PPSA99951: {installed, version, engine, update{state, message, available}}}.
    pbc::Json apps_suite;
    std::vector<Auto> autos;
    bool autos_loaded = false;
    // Historique d'une console (rien de nouveau dans le moteur) : ses tâches (/tasks, cette PS5), les envois vers elle
    // (/link/sends), les mises à jour poussées (/update/push), les automatisations (/plans). Le plus récent d'abord.
    // kind : type de tâche (« backup », « link_send »…) ou « auto:<action> », « push » ; state : done, failed, cancelled, running.
    struct Event { std::int64_t t = 0; std::string kind, title, state, detail, where; };  // where : la destination (disque, NAS, autre PS5)
    std::string hist_of;
    std::vector<Event> hist;
    bool hist_loaded = false;
};

enum class Watch { consoles, procs, games, friends };

// Vitrine : qui joue en ce moment. Seulement une partie lue il y a moins de kPlayFreshS secondes sur une PS5 allumée :
// une partie qui se termine sur B disparaît de A en moins d'une minute, même si les lectures s'arrêtent.
// Pendant la vitrine, les consoles sont relues toutes les kShowcaseRefreshS secondes au plus (quel que soit l'onglet).
constexpr std::int64_t kPlayFreshS = 35;  // + 20 s au plus avant que la vitrine se redessine : moins d'une minute
constexpr int kShowcaseRefreshS = 15;
inline bool playing_now(const Console& c, std::int64_t now) { return c.online && c.fg_game && c.fg_at > 0 && now - c.fg_at <= kPlayFreshS && now >= c.fg_at; }
inline int consoles_refresh_s(int refresh_s, bool showcase) { return showcase && refresh_s > kShowcaseRefreshS ? kShowcaseRefreshS : refresh_s; }

namespace center_detail { std::string engine_error(const pbc::Json& j, const char* field); }  // message du moteur, traduit


class Model {
public:
    explicit Model(Endpoint ep) : ep_(std::move(ep)) {}
    const Endpoint& endpoint() const { return ep_; }  // lot 76 : les jaquettes lisent le même moteur
    ~Model() { stop(); }
    void start();
    void stop();
    std::shared_ptr<const Snapshot> snapshot() const { std::lock_guard<std::mutex> l(mu_); return snap_; }
    std::uint64_t serial() const { return serial_.load(); }
    // Ce que l'écran affiche : seul ce qui est regardé est relevé.
    void watch(Watch w) { watch_ = static_cast<int>(w); }
    void ignore_api() { ignore_api_ = true; }  // aperçu Mac seulement
    void preview_groups(pbc::Json g) { preview_groups_ = std::move(g); }  // aperçu Mac : des groupes tant que le moteur n'en garde pas
    // Processus : de quelle console (vide : cette PS5 ; sinon l'instance d'une PS5 jumelée, par /link/peer?what=tools).
    // Bibliothèque d'une PS5 jumelée : lue une fois à la demande (vide : rien à lire).
    // Diagnostic : « here » = ports de cette PS5 (/network/test) ; une instance = sa liaison par Internet (/wan/test).
    // Nom et couleur d'une console (réglage du moteur « center_console_names ») : enregistré, puis relu.
    void set_console_style(const std::string& key, const std::string& name, const std::string& color);
    void set_console_groups(const pbc::Json& groups);  // enregistré, puis relu (forme propre du moteur)
    void set_welcome_seen();
    void set_seen_version(const std::string& v);  // 1/12 : « Quoi de neuf » montré pour cette version (gardé par le moteur)
    void credits_load() { std::lock_guard<std::mutex> l(mu_); credits_force_ = true; cv_.notify_all(); }
    void news_load() { std::lock_guard<std::mutex> l(mu_); news_force_ = true; cv_.notify_all(); }  // lot 77 : Nouveautés                            // « Commencer » : l'accueil ne revient plus sur cette console
    void playtime_of(const std::string& id) { std::lock_guard<std::mutex> l(mu_); play_id_ = id; cv_.notify_all(); }  // « here » ou une instance
    void week_load() { std::lock_guard<std::mutex> l(mu_); week_force_ = true; cv_.notify_all(); }
    void sessions_of(const std::string& id, const std::string& title) { std::lock_guard<std::mutex> l(mu_); sess_id_ = id; sess_tid_ = title; sess_force_ = true; cv_.notify_all(); }
    void log_of(const std::string& id) { std::lock_guard<std::mutex> l(mu_); log_id_ = id; cv_.notify_all(); }  // « here » ou une instance
    void diagnose(const std::string& id) { std::lock_guard<std::mutex> l(mu_); diag_id_ = id; cv_.notify_all(); }
    void history_of(const std::string& id) { std::lock_guard<std::mutex> l(mu_); hist_id_ = id; hist_force_ = true; cv_.notify_all(); }  // « here » ou une instance
    void autos_load() { std::lock_guard<std::mutex> l(mu_); autos_force_ = true; cv_.notify_all(); }
    // « Lui envoyer… » : ce que je peux proposer, et la place libre chez l'ami s'il m'a donné « voir la console ».
    void sendables_load(const std::string& host) { std::lock_guard<std::mutex> l(mu_); send_host_ = host; send_force_ = true; cv_.notify_all(); }
    void journal_of(const std::string& device) { std::lock_guard<std::mutex> l(mu_); journal_id_ = device; journal_force_ = true; cv_.notify_all(); }
    void library_of(const std::string& id) { std::lock_guard<std::mutex> l(mu_); lib_id_ = id; lib_force_ = true; cv_.notify_all(); }
    void procs_of(const std::string& id) { std::lock_guard<std::mutex> l(mu_); if (procs_id_ != id) { procs_id_ = id; force_ = true; } }
    void showcase(bool on) { if (on && !showcase_) { std::lock_guard<std::mutex> l(mu_); force_ = true; } showcase_ = on; }  // la vitrine s'ouvre : relue tout de suite, puis toutes les 15 s
    void home_live(bool on) { home_live_ = on; }
    void time_unit_ms(int ms) { unit_ms_ = ms > 0 ? ms : 1000; }  // 2/12 : test seulement (avant start) : rythmes accélérés, mêmes rapports  // 0.3 : la Maison est à l'écran (santé toutes les 5 s)
    void refresh_now() { { std::lock_guard<std::mutex> l(mu_); force_ = true; } cv_.notify_all(); }
    // Commande au moteur (asynchrone) ; `done` est appelé sur le fil de relevé avec l'erreur (vide si réussi).
    void command(std::string method, std::string path, std::string body, std::function<void(const std::string& error)> done = nullptr);
    // La même chose, avec la réponse du moteur (JSON) : vérifications avant une action.
    void request(std::string method, std::string path, std::string body, std::function<void(const std::string& error, const pbc::Json& reply)> done);

private:
    void loop();
    // full : aussi ce qui change lentement (espace libre, système, versions), une fois par minute.
    void load_consoles(Snapshot& s, bool full, const pbc::Json& own_status);
    void load_vitals(Snapshot& s);
    void load_procs(Snapshot& s);
    void load_games(Snapshot& s);
    void load_library(Snapshot& s, const std::string& id);
    void load_friends(Snapshot& s);
    void load_autos(Snapshot& s);
    void load_history(Snapshot& s, const std::string& id);
    void load_journal(Snapshot& s, const std::string& device);
    void load_offers(Snapshot& s, bool all);
    void load_sendables(Snapshot& s, const std::string& host);
    void publish(const Snapshot& s);
    bool get(const std::string& path, pbc::Json& out, int timeout_ms = 4000);
    Endpoint ep_;
    mutable std::mutex mu_;
    std::shared_ptr<const Snapshot> snap_ = std::make_shared<Snapshot>();
    std::atomic<std::uint64_t> serial_{1};
    std::atomic<int> watch_{0};
    std::atomic<bool> home_live_{false};
    std::atomic<int> unit_ms_{1000};
    std::atomic<bool> showcase_{false};
    bool ignore_api_ = false;
    pbc::Json preview_groups_;
    std::string procs_id_;  // sous mu_
    std::string lib_id_;    // sous mu_
    std::string journal_id_;  // sous mu_
    bool journal_force_ = false;
    bool send_force_ = false;
    std::string send_host_;  // sous mu_
    bool autos_force_ = false;
    bool welcome_local_ = false;
    bool credits_force_ = false;
    bool news_force_ = false;
    std::string seen_local_;  // 1/12 : la version marquée vue pendant cette session (avant que le moteur ne la relise)
    std::set<std::string> tasks_seen_;  // lot 77 : tâches déjà finies (le premier relevé ne fait aucun message)
    std::int64_t tasks_rev_ = -1;
    bool tasks_primed_ = false;  // « Commencer » appuyé ici (tant que le moteur ne garde pas le réglage)
    std::string hist_id_;     // sous mu_
    bool hist_force_ = false;
    std::string diag_id_;   // sous mu_ (vidé une fois lu)
    std::string log_id_;    // sous mu_ (vidé une fois lu)
    std::string sess_id_, sess_tid_;  // sous mu_
    bool week_force_ = false;  // sous mu_
    bool sess_force_ = false;
    std::string play_id_;   // sous mu_ (vidé une fois lu)
    bool names_read_ = false;
    bool lib_force_ = false;
    bool force_ = true;
    struct Cmd { std::string method, path, body; std::function<void(const std::string&)> done; std::function<void(const std::string&, const pbc::Json&)> reply; };
    std::deque<Cmd> cmds_, reads_;  // 1/12 : les écritures dans l'ordre (un fil), les lectures de l'écran à part (trois fils)
    std::condition_variable cv_, cmd_cv_;
    std::thread thread_;
    std::vector<std::thread> workers_;
    std::atomic<bool> push_soon_{false};  // une écriture vient de passer : le relevé relit vite
    void work(bool writes);
    void run_cmd(Cmd& c);
    std::atomic<bool> quit_{false};
};

}  // namespace center
