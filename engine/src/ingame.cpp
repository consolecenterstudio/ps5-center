// PS5 Center « En jeu » (C39b, paliers P1 à P3, 30/11) : sans injection dans ShellUI.
//   - l'état de la partie (jeu, durée, chaleur du processeur, ventilateur, seuil C39, images/s publiées par onionHEN) ;
//   - P1 : un bandeau système à la demande (tout de suite, ou après quelques secondes pour revenir au jeu) ;
//   - P2 : des alertes (chaleur, seuil des ventilateurs arrêté, durée), coupées par défaut, avec des limites prudentes tant
//     que l'essai des bandeaux n'est pas fait : une par sorte toutes les 15 min, jamais deux à moins d'une minute, 4 par heure.
// Les lectures (capteurs, ventilateur, fichier d'onionHEN) se font dans un fil à part, 2 s au plus, une fois toutes les
// 10 s au plus quand on les demande, une fois par minute au plus pour les alertes. Jamais la chaleur du SoC (elle fige un
// instant l'interface pendant une partie). Rien au démarrage du moteur.
// C30 étape 1 (4/12, propriétaire : notre propre barre, palier B0) :
//   - l'heure et la date en tête du bandeau ;
//   - nos images/s (« fps_native », coupé par défaut, Dépannage). Notre code ; seuls des faits d'interopérabilité viennent
//     de descriptions publiques de projets communautaires (README, aucune ligne reprise) : le pilote d'affichage /dev/dce,
//     la demande 0x80308217, une réponse de champs de 64 bits dont l'un compte les images envoyées à l'écran (+8, ou +0x10
//     sur d'anciens systèmes). On lit deux fois à une seconde d'écart ; seul un champ qui avance de 10 à 250 par seconde
//     compte, sinon rien (jamais de devinette). C'est le rythme de l'image à l'écran, pas celui du moteur du jeu.
//     Garde-fous : seulement pendant une partie et quand l'écran En jeu ou un bandeau le demande (jamais pour les
//     alertes) ; une mesure à la fois, dans un fil à part, jamais attendue (la dernière valeur sert) ; trois échecs de
//     suite : plus rien jusqu'au prochain démarrage du moteur.
#include "engine.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/notify.hpp"
#include "core/ours.hpp"
#include "core/util.hpp"

#if defined(PBCK_PS5)
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vector>
#endif

namespace pbc {

namespace {
Gate read_gate{"ingame-read"}, banner_gate{"ingame-banner"}, fps_gate{"ingame-fps"};
constexpr const char* kFps = "/system_tmp/onionhen/fps_sample";  // publié par onionHEN quand sa barre compte les images

struct Reading { int cpu = 0, fan = -1; double fps = 0; bool ours = false; };
struct Live {
    std::mutex mu;
    std::string tid;                   // le jeu de la partie (gardé quand PS5 Center passe devant : le jeu est en arrière-plan)
    std::int64_t since = 0;            // début de la partie
    Reading r;
    std::int64_t read_at = 0;
    std::int64_t banner_at = 0, banner_due = 0;
    std::map<std::string, std::int64_t> alert_at;  // dernière alerte de chaque sorte
    std::deque<std::int64_t> alerts;               // les alertes de la dernière heure
    std::int64_t minutes_sent = 0;                 // alertes de durée déjà envoyées pour cette partie
    bool fan_sent = false;                         // l'alerte « seuil arrêté », une fois par partie
    std::string not_game;                          // 1/12 (C17) : le dernier titre vu qui n'est pas un jeu (pas relu à chaque tour)
    double fps_ours = 0;                           // C30 B0 : notre dernière mesure (0 : aucune)
    std::int64_t fps_at = 0;                       // son heure
};
std::atomic<int> fps_fails{0};
Live& live() { static auto* l = new Live; return *l; }

// Le premier nombre du fichier d'onionHEN, s'il a moins de 5 s (son format n'est pas documenté : un nombre en texte).
double read_fps(std::int64_t now) {
    fs::Entry e;
    const std::string p = fs::host(kFps);
    if (!fs::stat(p, e) || e.dir || now - e.mtime > 5) return 0;
    std::string t;
    if (!fs::read(p, t, 4096)) return 0;
    for (std::size_t i = 0; i < t.size(); ++i)
        if (t[i] >= '0' && t[i] <= '9') { const double v = std::strtod(t.c_str() + i, nullptr); return v > 0 && v < 1000 ? v : 0; }
    return 0;
}

// C30 B0 : nos images/s, une mesure d'une seconde. 0 : rien de sûr (champ immobile, hors de 10 à 250, échec).
double measure_fps() {
#if defined(PBCK_PS5)
    constexpr unsigned long kFlip = 0x80308217UL;
    constexpr std::size_t kFields = 12;  // les 0x60 premiers octets, en champs de 64 bits
    const int fd = ::open("/dev/dce", O_RDWR);
    if (fd < 0) return -1;
    std::vector<unsigned char> buf(4096, 0);  // le pilote peut écrire plus que la taille annoncée (0x80 à 0x100 octets)
    std::uint64_t a[kFields], b[kFields];
    auto snap = [&](std::uint64_t (&out)[kFields]) {
        std::fill(buf.begin(), buf.end(), 0);
        if (::ioctl(fd, kFlip, buf.data()) != 0) return false;
        std::memcpy(out, buf.data(), sizeof out);
        return true;
    };
    const auto t0 = std::chrono::steady_clock::now();
    bool ok = snap(a);
    if (ok) { std::this_thread::sleep_for(std::chrono::milliseconds(1000)); ok = snap(b); }
    const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    ::close(fd);
    if (!ok || dt < 0.5) return -1;
    for (std::size_t i : {std::size_t{1}, std::size_t{2}}) {  // +8, puis +0x10
        if (b[i] < a[i]) continue;
        const double r = static_cast<double>(b[i] - a[i]) / dt;
        if (r >= 10 && r <= 250) return r;
    }
    return 0;
#else
    std::string t; Json j;  // essais sur le Mac : /data/pbc-test-fps.json {"fps": 58} ; {"fps": -1} : un échec
    return fs::read(fs::host("/data/pbc-test-fps.json"), t, 1u << 16) && Json::parse(t, j) ? j["fps"].as_number(0) : -1;
#endif
}

// Lance une mesure dans un fil à part si la dernière a plus de 8 s ; ne l'attend jamais.
void fps_kick(std::int64_t now) {
    if (fps_fails.load() >= 3) return;
    {
        std::lock_guard<std::mutex> l(live().mu);
        if (live().fps_at && now - live().fps_at < 8) return;
        live().fps_at = now;  // une demande à la fois
    }
    (void)bounded::start(fps_gate, [] {
        const double r = measure_fps();
        if (r < 0) { if (fps_fails.fetch_add(1) + 1 == 3) std::fprintf(stderr, "en jeu : images/s de PS5 Center arrêtées (3 échecs)\n"); }
        else fps_fails.store(0);
        std::lock_guard<std::mutex> l(live().mu);
        live().fps_ours = r > 0 ? r : 0;
        live().fps_at = now_unix();
    });
}
}  // namespace

// Les mesures, relues si elles ont plus de `max_age` secondes (fil à part, 2 s au plus ; en retard : les anciennes).
// `fps` : l'écran En jeu ou un bandeau, jamais les alertes. Nos images/s si « fps_native » est allumé et qu'une mesure
// récente existe (moins de 20 s), sinon celles d'onionHEN.
static Reading ingame_read(Engine& e, std::int64_t now, std::int64_t max_age, bool fps = false) {
    const bool native = fps && e.center_feature_now("fps_native");
    bool fresh;
    {
        std::lock_guard<std::mutex> l(live().mu);
        fresh = live().read_at && now - live().read_at < max_age;
    }
    if (native) {
        bool playing;
        { std::lock_guard<std::mutex> l(live().mu); playing = !live().tid.empty(); }
        if (playing) fps_kick(now);
    }
    if (!fresh) {
        const bool sensors = e.center_feature_now("sensors"), body = e.center_feature_now("body");
        auto box = std::make_shared<Reading>();
        if (run_bounded(read_gate, 2000, [box, sensors, body, now] {
                if (sensors) box->cpu = sensors_cpu_temp();
                if (body) box->fan = body_fan_pct();
                box->fps = read_fps(now);
            })) {
            std::lock_guard<std::mutex> l(live().mu);
            live().r = *box;
            live().read_at = now;
        }
    }
    std::lock_guard<std::mutex> l(live().mu);
    Reading r = live().r;
    if (native && live().fps_ours > 0 && now - live().fps_at < 20) { r.fps = live().fps_ours; r.ours = true; }
    return r;
}

void Engine::ingame_tick(const std::string& run, std::int64_t now) {
    std::string tid;
    std::int64_t since = 0;
    // 1/12 (C17) : « En jeu » ne parle que d'un JEU (comme Jeux) : une appli ou un homebrew devant, ce n'est pas une partie.
    bool app = false;
    {
        std::string cur, seen;
        { std::lock_guard<std::mutex> l(live().mu); cur = live().tid; seen = live().not_game; }
        if (!run.empty() && !pbc::is_ours(run) && run != cur) app = run == seen || app_titles().count(run);  // hors de tout verrou
    }
    {
        std::lock_guard<std::mutex> l(live().mu);
        Live& L = live();
        if (app) { L.not_game = run; L.tid.clear(); L.since = 0; }  // une appli devant : pas de partie
        else if (run.empty()) { L.tid.clear(); L.since = 0; }  // plus rien d'ouvert : la partie est finie
        else if (!pbc::is_ours(run) && run != L.tid) { L.tid = run; L.since = now; L.minutes_sent = 0; L.fan_sent = false; }
        tid = L.tid; since = L.since;
    }
    if (tid.empty()) return;
    const Settings s = settings();
    if (!s.center_ingame_alerts) return;
    const Reading r = ingame_read(*this, now, 60);  // une lecture par minute au plus pour les alertes
    std::string kind, msg;
    if (s.center_ingame_heat && r.cpu >= s.center_ingame_heat) { kind = "heat"; msg = ui_text("Console chaude : processeur à %s °C", std::to_string(r.cpu)); }
    else if (s.center_ingame_fan) {
        const Json f = fan_native();
        bool sent;
        { std::lock_guard<std::mutex> l(live().mu); sent = live().fan_sent; }
        if (f["stopped"].as_bool() && f["target"].as_int(0) && !sent) { kind = "fan"; msg = ui_text("Ventilateurs : le seuil de PS5 Center s'est arrêté, réglage d'usine remis"); }
    }
    if (kind.empty() && s.center_ingame_minutes) {
        std::int64_t done;
        { std::lock_guard<std::mutex> l(live().mu); done = live().minutes_sent; }
        const std::int64_t played = (now - since) / 60;
        if (played >= (done + 1) * s.center_ingame_minutes) { kind = "minutes"; msg = ui_text("%s min de jeu", std::to_string(played)); }
    }
    if (kind.empty()) return;
    {
        std::lock_guard<std::mutex> l(live().mu);
        Live& L = live();
        while (!L.alerts.empty() && now - L.alerts.front() >= 3600) L.alerts.pop_front();
        const auto at = L.alert_at.find(kind);
        if ((at != L.alert_at.end() && now - at->second < 15 * 60) || (!L.alerts.empty() && now - L.alerts.back() < 60) || L.alerts.size() >= 4) return;
        L.alert_at[kind] = now;
        L.alerts.push_back(now);
        if (kind == "fan") L.fan_sent = true;
        if (kind == "minutes") L.minutes_sent = (now - since) / 60 / s.center_ingame_minutes;
    }
    std::string title = tid;
    { MuGuard l(mu_, __FILE__, __LINE__); for (const auto& it : items_) if (it.title_id == tid && !it.title.empty()) { title = it.title; break; } }
    log("en jeu : alerte %s (%s)", kind.c_str(), msg.c_str());
    notify::send(title + " · " + msg, ui_text("PS5 Center › En jeu"));
}

Json Engine::ingame_state() {
    const std::int64_t now = now_unix();
    const Reading r = ingame_read(*this, now, 10, true);  // 10 s au plus d'écart : la télé et le web relisent toutes les 5 à 10 s
    std::string tid;
    std::int64_t since = 0, banner_at = 0, due = 0;
    {
        std::lock_guard<std::mutex> l(live().mu);
        tid = live().tid; since = live().since; banner_at = live().banner_at; due = live().banner_due;
    }
    std::string title = tid;
    if (!tid.empty()) { MuGuard l(mu_, __FILE__, __LINE__); for (const auto& it : items_) if (it.title_id == tid && !it.title.empty()) { title = it.title; break; } }
    const Settings s = settings();
    const Json f = fan_native();
    Json o = Json::object();
    o.set("playing", !tid.empty());
    if (!tid.empty()) { o.set("title_id", tid); o.set("title", title); o.set("since", since); o.set("minutes", (now - since) / 60); }
    o.set("sensors_on", center_feature_now("sensors"));
    o.set("body_on", center_feature_now("body"));
    if (r.cpu) o.set("cpu", static_cast<std::int64_t>(r.cpu));
    if (r.fan >= 0) o.set("fan", static_cast<std::int64_t>(r.fan));
    if (r.fps > 0) { o.set("fps", static_cast<std::int64_t>(r.fps + 0.5)); o.set("fps_from", r.ours ? "ps5center" : "onionhen"); }
    o.set("fps_native", center_feature_now("fps_native"));  // C30 B0 : nos images/s (essai, coupé par défaut)
    o.set("fan_target", f["target"].as_int(0));
    o.set("fan_onion", f["onionhen"].as_bool());
    o.set("fan_stopped", f["stopped"].as_bool());
    Json rules = Json::object();
    rules.set("alerts", s.center_ingame_alerts); rules.set("heat", static_cast<std::int64_t>(s.center_ingame_heat));
    rules.set("fan", s.center_ingame_fan); rules.set("minutes", static_cast<std::int64_t>(s.center_ingame_minutes));
    o.set("rules", rules);
    o.set("banner_wait", std::max<std::int64_t>(0, banner_at + 10 - now));
    if (due) o.set("banner_due", due);
    return o;
}

// P1 : {delay: 0 à 15 s}. Un bandeau toutes les 10 s au plus ; sans partie en cours, refusé (tout de suite) ou rien (différé).
bool Engine::ingame_banner(const Json& b, Json& out, std::string& error) {
    const std::int64_t now = now_unix(), delay = std::clamp<std::int64_t>(b["delay"].as_int(0), 0, 15);
    {
        std::lock_guard<std::mutex> l(live().mu);
        Live& L = live();
        if (now - L.banner_at < 10 || L.banner_due) { error = "un bandeau vient de partir : attendez 10 secondes"; return false; }
        if (!delay && L.tid.empty()) { error = "aucune partie en cours"; return false; }
        L.banner_due = now + delay;
    }
    if (!delay) ingame_due(now);
    out = Json::object();
    out.set("due", now + delay);
    return true;
}

void Engine::ingame_due(std::int64_t now) {
    std::string tid;
    std::int64_t since = 0;
    {
        std::lock_guard<std::mutex> l(live().mu);
        Live& L = live();
        if (!L.banner_due || now < L.banner_due) return;
        L.banner_due = 0;
        L.banner_at = now;
        tid = L.tid; since = L.since;
    }
    if (tid.empty()) { log("en jeu : bandeau demandé, aucune partie en cours"); return; }
    // Les lectures et l'envoi dans un fil à part : la boucle du moteur n'attend jamais les capteurs.
    if (!bounded::start(banner_gate, [this, now, tid, since] { ingame_send(now, tid, since); })) log("en jeu : bandeau non envoyé (occupé)");
}

void Engine::ingame_send(std::int64_t now, const std::string& tid, std::int64_t since) {
    Reading r = ingame_read(*this, now, 10, true);
    if (center_feature_now("fps_native") && !r.ours) {  // C30 B0 : une mesure vient d'être lancée : on l'attend 1,5 s au plus
        for (int i = 0; i < 15 && !r.ours; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(100)); r = ingame_read(*this, now, 10, true); }
    }
    std::string title = tid;
    { MuGuard l(mu_, __FILE__, __LINE__); for (const auto& it : items_) if (it.title_id == tid && !it.title.empty()) { title = it.title; break; } }
    const Json f = fan_native();
    std::string d;
    auto add = [&d](const std::string& x) { if (!x.empty()) d += (d.empty() ? "" : " · ") + x; };
    {  // C30 B0 : l'heure et la date de la console, en tête (« 21:14 · 4 décembre »)
        static const char* const months[] = {"janvier", "février", "mars", "avril", "mai", "juin", "juillet", "août", "septembre", "octobre", "novembre", "décembre"};
        const std::int64_t local = now + utc_offset();
        const std::time_t t = static_cast<std::time_t>(local);
        std::tm tmv{};
        gmtime_r(&t, &tmv);
        char hm[8];
        std::snprintf(hm, sizeof hm, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
        add(hm);
        add(std::to_string(tmv.tm_mday) + " " + ui_text(months[tmv.tm_mon]));
    }
    if (r.cpu) add(ui_text("processeur %s °C", std::to_string(r.cpu)));
    if (r.fan >= 0) add(ui_text("ventilateurs %s", std::to_string(r.fan) + " %"));
    if (f["target"].as_int(0) && !f["onionhen"].as_bool()) add(ui_text("seuil %s °C", std::to_string(f["target"].as_int(0))));
    if (r.fps > 0) add(ui_text("%s images/s", std::to_string(static_cast<int>(r.fps + 0.5))));
    if (d.empty()) d = ui_text("PS5 Center › En jeu");
    notify::send(title + " · " + ui_text("%s min", std::to_string((now - since) / 60)), d);
}

}  // namespace pbc
