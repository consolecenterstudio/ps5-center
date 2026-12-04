// PS5 Center 0.3 « Vivant » : un message vers la télé (POST /api/v2/notify) et lancer un jeu ou une appli de cette PS5
// (POST /api/v2/launch-app, cachée : pas de bouton tant que l'essai sur une console n'est pas fait).
// Message : 80 caractères, une notification du système par notify::send (aucun appel système de plus), donc les règles
// « Silencieux » de la PS5 qui reçoit s'appliquent (notices.cpp) ; 1 message par 10 s au plus.
// Lancer : coupé par défaut (fonction « launch », /center/features) ; seulement un titre de /items (jeu PS5, PS4 ou appli,
// jamais nos applis), jamais quand un jeu est ouvert ; une tâche en cours ne l'empêche que si elle touche CE jeu (copie,
// restauration, déplacement…) : la télé demande alors « mettre en pause et lancer ? » ; l'appel au système (le même que
// tools.cpp) dans un fil à part, 5 s au plus ; puis l'application au premier plan est relue toutes les 500 ms, 15 s au plus.
// C29g, « sauvegarder avant de jouer » (réglage du joueur au premier plan, désactivé par défaut) : la partie de ce joueur
// pour ce jeu est d'abord copiée, comme « Sauvegarder sa partie » (même tâche, endroit de Backup Center) ; la boucle du
// moteur regarde la tâche (mémoire seule, une fois par seconde au plus) et lance le jeu à la fin, 10 min au plus. Copie
// impossible ou trop longue : le jeu se lance quand même, et une notification le dit.
#include "engine.hpp"

#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <ctime>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/notify.hpp"
#include "core/ours.hpp"
#include "core/util.hpp"
#include "family_rules.hpp"
#include "images/images.hpp"
#include "tasks/tasks.hpp"

#if defined(PBCK_PS5)
extern "C" {
struct PbcVivantLaunchParam {
    std::uint32_t size;
    std::int32_t user_id;
    std::int32_t app_opt;
    std::uint64_t crash_report;
    std::uint64_t check_flag;
};
int sceSystemServiceLaunchApp(const char* title_id, char** argv, PbcVivantLaunchParam* param);
int sceUserServiceInitialize(const void*);
int sceUserServiceGetForegroundUser(int*);
}
#endif

namespace pbc {

namespace {
Gate notify_gate{"notify-text"}, launch_gate{"launch-app"}, launch_watch_gate{"launch-watch"}, launch_user_gate{"launch-user"},
    launch_after_gate{"launch-after-save"};
constexpr std::int64_t kSaveWait = 600;  // C29g : 10 min au plus pour la copie d'avant le lancement

std::int64_t steady_now() { return static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
std::atomic<std::int64_t> g_notify_at{0};

// Nombre de caractères (UTF-8), et rien d'invisible : pas de retour à la ligne ni de caractère de contrôle.
bool clean_text(const std::string& t, std::size_t& chars) {
    chars = 0;
    for (std::size_t i = 0; i < t.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(t[i]);
        if (c < 0x20 || c == 0x7f) return false;
        if ((c & 0xC0) != 0x80) ++chars;
    }
    return true;
}

std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && s[a] == ' ') ++a;
    while (b > a && s[b - 1] == ' ') --b;
    return s.substr(a, b - a);
}
}  // namespace

bool Engine::notify_text(const Json& b, std::string& error) {
    const std::string text = trim(b["text"].as_string());
    std::size_t n = 0;
    if (text.empty()) { error = "écrivez un message"; return false; }
    if (!clean_text(text, n) || n > 80) { error = "message trop long (80 caractères au plus)"; return false; }
    std::string from = trim(b["from"].as_string());
    std::size_t fn = 0;
    if (!clean_text(from, fn) || fn > 40) from.clear();
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr)), last = g_notify_at.load();
    if (last && now - last < 10) { error = "un message vient de partir : attendez 10 secondes"; return false; }
    g_notify_at = now;
    const std::string detail = from.empty() ? std::string("PS5 Center") : "PS5 Center · " + from;
    log("message vers la télé (%zu caractères)", n);
    if (!bounded::start(notify_gate, [text, detail] { notify::send(text, detail); })) { g_notify_at = last; error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
    return true;
}

Json Engine::launch_state() const {
    Json j = Json::object();
    std::lock_guard<std::mutex> l(launch_s_->mu);
    j.set("state", launch_s_->state);
    j.set("title_id", launch_s_->title_id);
    j.set("at", launch_s_->at);
    if (!launch_s_->why.empty()) j.set("why", launch_s_->why);  // C29g : copie d'avant échouée (failed, lost) ou trop longue (slow)
    if (launch_s_->already) j.set("already", true);  // 0.6.15 : l'appli était déjà ouverte en fond, elle est passée au premier plan
    return j;
}

namespace {
// Le refus (« %s est en cours pour ce jeu… », msgf) dit ce que fait la tâche, traduit à l'affichage ; la télé et le web
// reconnaissent son texte fixe (error_key) et posent la question.
[[maybe_unused]] const char* const kBusyWhat[] = {"La copie de sa partie", "La copie du jeu", "La restauration", "Le déplacement du jeu",
                                                  "L'opération sur l'image du jeu", "La copie de fichiers", "Une tâche"};
}  // namespace

bool Engine::game_busy(const std::string& title_id, std::string& task_id, std::string& what) {
    std::string rid, rt;
    if (!queue_->running(rid, rt)) return false;
    tasks::Task t;
    if (!queue_->get(rid, t)) return false;
    std::string game;
    {
        MuGuard l(mu_, __FILE__, __LINE__);
        for (const auto& it : items_)
            if (it.title_id == title_id && it.key.rfind("save:", 0) != 0) { game = it.title; break; }
    }
    if (!family_rules::task_touches_game(t.request.dump(), t.title, title_id, game)) return false;
    task_id = rid;
    const Json& parts = t.request["parts"];
    const bool save_only = parts.is_array() && parts.size() == 1 && parts[0].as_string() == "save";
    what = t.type == tasks::Type::backup ? (save_only ? kBusyWhat[0] : kBusyWhat[1])
         : t.type == tasks::Type::restore || t.type == tasks::Type::restore_save ? kBusyWhat[2]
         : t.type == tasks::Type::image ? (t.request["op"].as_string() == "transfer" ? kBusyWhat[3] : kBusyWhat[4])
         : t.type == tasks::Type::files ? kBusyWhat[5] : kBusyWhat[6];
    return true;
}

bool Engine::launch_app(const std::string& title_id, std::string& error, bool pause_task) {
    if (!center_feature("launch")) { error = "lancer est coupé (Dépannage)"; return false; }
    if (title_id.empty() || title_id.size() > 16) { error = "jeu inconnu"; return false; }
    if (pbc::is_ours(title_id)) { error = "nos applis ne se lancent pas d'ici"; return false; }
    if (family_blocks(title_id, error)) return false;  // C21 P14 : un jeu bloqué par le contrôle parental (ici ou par la Soirée jeu)
    bool known = false;
    {
        MuGuard l(mu_, __FILE__, __LINE__);
        for (const auto& it : items_)
            if (it.title_id == title_id && it.key.rfind("save:", 0) != 0 && (it.kind == Kind::game_ps5 || it.kind == Kind::game_ps4 || it.kind == Kind::app)) { known = true; break; }
    }
    if (!known) { error = "jeu introuvable sur cette PS5"; return false; }
    {
        std::lock_guard<std::mutex> l(launch_s_->mu);
        if (launch_s_->state == "launching" || launch_s_->state == "saving") { error = "un lancement est déjà en cours"; return false; }
    }
    // Une tâche en cours qui touche ce jeu : la question d'abord ; après « Mettre en pause et lancer », elle est mise en pause
    // (reprise à la main dans Tâches). Toute autre tâche continue en fond.
    if (std::string busy, what; game_busy(title_id, busy, what)) {
        if (!pause_task) { error = msgf("%s est en cours pour ce jeu : attendre la fin, ou la mettre en pause et lancer ?", what); return false; }
        if (!queue_->pause(busy)) { error = "la tâche n'a pas pu être mise en pause"; return false; }
        log("lancer : %s, tâche %s mise en pause d'abord", title_id.c_str(), busy.c_str());
    }
    // C29g : qui joue (au premier plan), et veut-il une copie de sa partie d'abord ?
    auto who = std::make_shared<std::string>();
    if (!run_bounded(launch_user_gate, 3000, [who] {
            *who = foreground_user_hex();
#if !defined(PBCK_PS5)
            (void)fs::read(fs::host("/data/pbc-test-user"), *who, 64);  // Mac (essais) : qui est au premier plan
#endif
        })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
    const std::string user = *who;
    if (!user.empty() && family_wants_save(user)) {
        Item save;
        bool has = false;
        {
            MuGuard l(mu_, __FILE__, __LINE__);
            for (const auto& it : items_) {
                if (it.title_id != title_id || (it.kind != Kind::game_ps5 && it.kind != Kind::game_ps4)) continue;
                for (const auto& c : it.components)
                    if (c.part == Part::save && c.meta.is_object() && c.meta["user_id"].as_string() == user) { has = true; break; }
                if (has) { save = it; break; }
            }
        }
        const std::string game = save.title.empty() ? title_id : save.title;
        if (has) {  // rien à copier (jamais joué) : on lance tout de suite
            const std::string run = images::running_title_soon();
            if (run == "?") { error = "la console ne dit pas quelle application est ouverte"; return false; }
            if (!run.empty() && !pbc::is_ours(run)) { error = "un jeu est ouvert : fermez-le d'abord"; return false; }
            std::string task, err;
            if (save_before_check(user, title_id, game) != 0) return launch_now(title_id, error, false);  // G6 : copie récente, ou déjà 5
            if (backup_item(std::move(save), {Part::save}, "", task, err, user)) {
                std::lock_guard<std::mutex> l(launch_s_->mu);
                launch_s_->state = "saving"; launch_s_->title_id = title_id; launch_s_->task = task; launch_s_->game = game; launch_s_->why.clear(); launch_s_->user = user;
                launch_s_->at = static_cast<std::int64_t>(std::time(nullptr)); launch_s_->since = steady_now(); launch_s_->polled = 0;
                log("lancer : %s, la partie est copiée d'abord (tâche %s)", title_id.c_str(), task.c_str());
                // Une autre tâche tourne (autre jeu, NAS…) : la copie de la partie passe juste après elle, avant les autres.
                if (std::string rid, rt; queue_->running(rid, rt) && rid != task) (void)queue_->first_in_line(task);
                return true;
            }
            log("lancer : %s, copie d'avant impossible (%s) : lancé quand même", title_id.c_str(), err.c_str());
            const std::string msg = ui_text("Copie de la partie impossible : %s se lance quand même", game), sub = ui_text("Sauvegarder avant de jouer (PS5 Center)");
            (void)bounded::start(launch_after_gate, [msg, sub] { notify::send(msg, sub); });
        }
    }
    return launch_now(title_id, error, false);
}

// La copie d'avant (C29g) finie, échouée ou trop longue : le jeu se lance, dans un fil à part (la boucle n'attend jamais).
void Engine::launch_save_tick() {
    const auto s = launch_s_;
    std::string tid, task, game, user, bundle, remote;
    {
        std::lock_guard<std::mutex> l(s->mu);
        if (s->state != "saving") return;
        const std::int64_t now = steady_now();
        if (now == s->polled) return;  // une fois par seconde au plus
        s->polled = now;
        tid = s->title_id; task = s->task; game = s->game;
        tasks::Task t;
        const bool known = queue_->get(task, t);
        const bool over = now - s->since >= kSaveWait;
        if (known && !over && t.state != tasks::State::done && t.state != tasks::State::failed && t.state != tasks::State::cancelled) return;  // encore en cours
        s->why = !known ? "lost" : t.state == tasks::State::done ? "" : over ? "slow" : "failed";
        user = s->user;
        if (known && t.state == tasks::State::done) { bundle = t.bundle; remote = t.request["remote"].as_string(); }
        if (over && known) (void)queue_->cancel(task);  // trop longue : arrêtée, le jeu passe d'abord
        s->state = "launching";  // personne d'autre ne lance entre-temps
    }
    std::string why;
    { std::lock_guard<std::mutex> l(s->mu); why = s->why; }
    if (why.empty()) save_before_note(user, tid, bundle, remote);  // G6 : la copie faite est comptée (mémoire, écrite à part)
    const std::string sub = ui_text("Sauvegarder avant de jouer (PS5 Center)");
    const std::string ok_msg = ui_text("Partie copiée : %s se lance", game), bad_msg = ui_text("Copie de la partie impossible : %s se lance quand même", game),
                      slow_msg = ui_text("Copie trop longue, arrêtée : %s se lance quand même", game), no_msg = ui_text("%s ne s'est pas lancé : relancez-le depuis PS5 Center", game);
    const bool started = static_cast<bool>(bounded::start(launch_after_gate, [this, s, tid, task, why, sub, ok_msg, bad_msg, slow_msg, no_msg] {
        notify::send(why.empty() ? ok_msg : why == "slow" ? slow_msg : bad_msg, sub);
        // Notre copie, arrêtée (trop longue) ou tout juste finie, peut encore se dire « en cours » : 10 s au plus, mémoire seule.
        // Une autre tâche qui tourne ne retient pas le jeu.
        for (int i = 0; i < 20; ++i) { std::string rt, rn; if (!queue_->running(rt, rn) || rt != task) break; ::usleep(500 * 1000); }
        std::string err;
        if (!launch_now(tid, err, true)) {
            log("lancer après la copie : %s refusé (%s)", tid.c_str(), err.c_str());
            { std::lock_guard<std::mutex> l(s->mu); if (s->title_id == tid && s->state == "launching") s->state = "refused"; }
            notify::send(no_msg, sub);
        }
    }));
    if (!started) { std::lock_guard<std::mutex> l(s->mu); if (s->title_id == tid) s->state = "refused"; log("lancer après la copie : aucun fil libre"); }
}

bool Engine::launch_now(const std::string& title_id, std::string& error, bool after_save) {
    const std::string run = images::running_title_soon();
    if (run == "?") { error = "la console ne dit pas quelle application est ouverte"; return false; }
    if (!run.empty() && run == title_id) {  // 0.6.16 (essai PS5-01) : déjà celle au premier plan : réussi tout de suite
        const std::int64_t now0 = static_cast<std::int64_t>(std::time(nullptr));
        { std::lock_guard<std::mutex> l(launch_s_->mu); launch_s_->state = "open"; launch_s_->already = true; launch_s_->title_id = title_id; launch_s_->at = now0; }
        launch_remember(title_id, now0);
        log("lancer : %s déjà au premier plan", title_id.c_str());
        return true;
    }
    if (!run.empty() && !pbc::is_ours(run)) {  // 0.6.16 : une appli n'est pas un jeu
        if (app_titles().count(run)) { error = "une autre appli est ouverte : fermez-la d'abord"; return false; }
        error = "un jeu est ouvert : fermez-le d'abord";
        return false;
    }
    if (std::string busy, what; game_busy(title_id, busy, what)) { error = msgf("%s est en cours pour ce jeu : attendre la fin, ou la mettre en pause et lancer ?", what); return false; }  // touche ce jeu seulement
    {
        std::lock_guard<std::mutex> l(launch_s_->mu);
        if (!after_save && (launch_s_->state == "launching" || launch_s_->state == "saving")) { error = "un lancement est déjà en cours"; return false; }
    }
    auto rc = std::make_shared<int>(-1);
#if defined(PBCK_PS5)
    const std::string t = title_id;
    if (!run_bounded(launch_gate, 5000, [rc, t] {
            (void)sceUserServiceInitialize(nullptr);
            int user = -1;
            (void)sceUserServiceGetForegroundUser(&user);
            PbcVivantLaunchParam p{sizeof(PbcVivantLaunchParam), user, 0, 0, 0};
            *rc = sceSystemServiceLaunchApp(t.c_str(), nullptr, &p);
        })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
#else
    // Mac (essais) : le « lancement » écrit le titre dans la sonde du jeu ouvert, sauf si /data/pbc-test-launch-fails existe.
    if (!fs::exists(fs::host("/data/pbc-test-launch-fails"))) (void)fs::write_atomic(fs::host("/data/pbc-test-running"), title_id);
    *rc = 0;
#endif
    log("lancer : %s rc=0x%08x", title_id.c_str(), static_cast<unsigned>(*rc));
    const auto s = launch_s_;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    if (*rc != 0) {
        // 0.6.15 (essai sur la PS5-01 : PS5 Browser, rc=0x80940011, pourtant au premier plan) : la console refuse parfois de
        // lancer une appli déjà ouverte en fond, mais la passe devant. On regarde le premier plan 4 s au plus : si c'est elle,
        // c'est réussi (« déjà ouverte, mise au premier plan ») ; sinon, le refus avec son code.
        bool front = false;
        for (int i = 0; i < 16 && !front; ++i) {
            int app = -1;
            std::string tid;
            front = images::foreground_app(app, tid) && tid == title_id;
            if (!front) ::usleep(250 * 1000);
        }
        if (!front) { char code[16]; std::snprintf(code, sizeof code, "0x%08x", static_cast<unsigned>(*rc)); error = msgf("la console a refusé de lancer ce jeu (code %s)", code); return false; }
        log("lancer : %s déjà ouverte, au premier plan", title_id.c_str());
        { std::lock_guard<std::mutex> l(s->mu); s->state = "open"; s->already = true; s->title_id = title_id; s->at = now; }
        launch_remember(title_id, now);
        return true;
    }
    { std::lock_guard<std::mutex> l(s->mu); s->state = "launching"; s->title_id = title_id; s->at = now; s->already = false; }
    launch_remember(title_id, now);
    // Vérifié : l'application au premier plan, relue 15 s au plus.
    const bool started = static_cast<bool>(bounded::start(launch_watch_gate, [s, title_id] {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        bool open = false;
        while (std::chrono::steady_clock::now() < end) {
            int app = -1;
            std::string tid;
            if (images::foreground_app(app, tid) && tid == title_id) { open = true; break; }
            ::usleep(500 * 1000);
        }
        std::lock_guard<std::mutex> l(s->mu);
        if (s->title_id == title_id) s->state = open ? "open" : "not_seen";
    }));
    if (!started) { std::lock_guard<std::mutex> l(s->mu); s->state = "unchecked"; }
    return true;
}

// 0.6.15 (essai sur la PS5-01 : après Lancer, pas de chemin de retour) : revenir à PS5 Center (ou Backup Center), seulement si
// l'appli au premier plan est celle que nous venons de lancer : jamais par-dessus un jeu lancé par quelqu'un d'autre.
bool Engine::launch_back(const std::string& to, std::string& error) {
    const std::string target = to.empty() ? std::string("PPSA99951") : to;
    if (target != "PPSA99951" && target != "PPSA99950") { error = "appli inconnue"; return false; }
    std::string launched;
    {
        std::lock_guard<std::mutex> l(launch_s_->mu);
        if (launch_s_->state == "open" || launch_s_->state == "launching" || launch_s_->state == "unchecked" || launch_s_->state == "not_seen") launched = launch_s_->title_id;
    }
    if (launched.empty()) {  // 0.6.16 : le moteur relancé depuis : le dernier lancement gardé sur disque (12 h)
        Json j;
        std::string t;
        if (fs::read(fs::host(fs::join(dir_, "last-launch.json")), t, 4096) && Json::parse(t, j) && static_cast<std::int64_t>(std::time(nullptr)) - j["at"].as_int(0) < 12 * 3600)
            launched = j["title_id"].as_string();
    }
    if (launched.empty()) { error = "rien n'a été lancé depuis PS5 Center"; return false; }
    int app = -1;
    std::string front;
    if (!images::foreground_app(app, front)) { error = "la console ne dit pas quelle application est ouverte"; return false; }
    if (front == target) return true;  // déjà revenue
    if (front != launched) { error = "l'appli ouverte n'est pas celle lancée par PS5 Center : rien n'est fait"; return false; }
    auto rc = std::make_shared<int>(-1);
#if defined(PBCK_PS5)
    if (!run_bounded(launch_gate, 5000, [rc, target] {
            (void)sceUserServiceInitialize(nullptr);
            int user = -1;
            (void)sceUserServiceGetForegroundUser(&user);
            PbcVivantLaunchParam p{sizeof(PbcVivantLaunchParam), user, 0, 0, 0};
            *rc = sceSystemServiceLaunchApp(target.c_str(), nullptr, &p);
        })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
#else
    (void)fs::write_atomic(fs::host("/data/pbc-test-running"), target);
    *rc = 0;
#endif
    log("revenir : %s → %s rc=0x%08x", launched.c_str(), target.c_str(), static_cast<unsigned>(*rc));
    if (*rc != 0) {  // comme pour Lancer : déjà ouverte en fond, la console la passe peut-être devant
        for (int i = 0; i < 16; ++i) { std::string tid; if (images::foreground_app(app, tid) && tid == target) return true; ::usleep(250 * 1000); }
        char code[16]; std::snprintf(code, sizeof code, "0x%08x", static_cast<unsigned>(*rc));
        error = msgf("la console a refusé de lancer ce jeu (code %s)", code);
        return false;
    }
    { std::lock_guard<std::mutex> l(launch_s_->mu); launch_s_->state = "idle"; launch_s_->already = false; }
    (void)::unlink(fs::host(fs::join(dir_, "last-launch.json")).c_str());  // revenu : plus rien à quoi revenir
    return true;
}

// 0.6.16 : le dernier lancement (titre, heure), gardé sur disque pour « Revenir » après une relance du moteur (12 h).
void Engine::launch_remember(const std::string& title_id, std::int64_t at) {
    Json j = Json::object();
    j.set("title_id", title_id);
    j.set("at", at);
    (void)fs::write_atomic(fs::host(fs::join(dir_, "last-launch.json")), j.dump() + "\n");
}

}  // namespace pbc

