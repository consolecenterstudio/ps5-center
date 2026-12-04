// C41 (1/12, propriétaire : « historique aussi, consommation du CPU, peut-être de la mémoire, des fans, de la chaleur ») :
// un relevé léger, d'après docs/ETUDE-C41-lectures-sante.md.
// - Une mesure par minute, dans un seul fil à part, chaque mesure bornée (2 s au plus) ; seulement si « Lire les capteurs »
//   est allumé (Dépannage), le ventilateur seulement si « Lire le ventilateur » l'est aussi.
// - Ce qui est lu : la chaleur du processeur (sceKernelGetCpuTemperature), le ventilateur (la lecture gardée de body.cpp),
//   la mémoire flexible libre du système (pas celle du jeu), la charge du processeur (compteurs kern.cp_time : 1 − Δrepos /
//   Δtotal ; « non disponible » si le système ne les donne pas), et si une partie est en cours.
// - Jamais la chaleur du SoC (sa lecture fige un instant l'interface : elle reste lue à l'ouverture de Santé seulement).
// - Gardé : 24 h point par point en mémoire (écrites toutes les 10 min), 7 jours en moyennes horaires.
// - GET /api/v2/health/history?range=1h|24h|7d : des points déjà calculés, rien n'est lu à la demande.
#include "engine.hpp"

#include <atomic>
#include <algorithm>
#include <cstring>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <cerrno>
#include <mutex>
#include <vector>

#include <unistd.h>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/memory.hpp"

#if defined(PBCK_PS5)
#include <sys/types.h>
#include <sys/sysctl.h>
extern "C" int sceKernelGetCpuTemperature(int*) __attribute__((weak));
// 1/12 : la charge par les fils « SceIdleCpuN » (un par cœur). Faits d'interopérabilité lus dans des projets publics
// (PrefBar, onionHEN, GPL-3.0 : aucune ligne reprise) : une entrée de 0x28 octets par fil — 0x04 identifiant du fil,
// 0x08 temps utilisateur {s, ns}, 0x18 temps système {s, ns} ; le second argument donne la place et reçoit le nombre.
struct PbcProcStat { std::int32_t lo; std::uint32_t tid; std::int64_t user_s, user_ns, sys_s, sys_ns; };
static_assert(sizeof(PbcProcStat) == 0x28, "taille d'une entrée");
extern "C" int sceKernelGetCpuUsage(PbcProcStat*, std::int32_t*) __attribute__((weak));
extern "C" int sceKernelGetThreadName(std::uint32_t, char*) __attribute__((weak));
#endif

namespace pbc {

namespace {
struct Point { std::int64_t t = 0; double cpu = -1, fan = -1, load = -1, mem = -1; bool game = false; int n = 1; };
struct History {
    std::mutex mu;
    std::deque<Point> day;    // 24 h, une mesure par minute
    std::deque<Point> week;   // 7 jours, une moyenne par heure
    Point hour;               // l'heure en cours (somme), versée dans week à l'heure suivante
    std::int64_t hour_key = 0;
    bool load_seen = false;   // la charge a déjà été lue au moins une fois
};
History g_hist;
Gate hist_gate{"health-history"};

std::string hist_file(const std::string& dir) { return fs::host(fs::join(dir, "health-history.json")); }

Json point_json(const Point& p) {
    Json x = Json::object();
    x.set("t", p.t);
    auto put = [&](const char* k, double v) { if (v >= 0) x.set(k, static_cast<std::int64_t>(v + 0.5)); };
    put("cpu", p.cpu); put("fan", p.fan); put("load", p.load); put("mem", p.mem);
    if (p.game) x.set("game", true);
    return x;
}

Point point_from(const Json& x) {
    Point p;
    p.t = x["t"].as_int();
    auto get = [&](const char* k) { return x.has(k) ? static_cast<double>(x[k].as_int()) : -1.0; };
    p.cpu = get("cpu"); p.fan = get("fan"); p.load = get("load"); p.mem = get("mem");
    p.game = x["game"].as_bool();
    return p;
}

// La charge du processeur (en %) depuis la mesure précédente ; -1 si le système ne la donne pas.
// 1/12 : kern.cp_time ne répond pas sur la PS5 (load_available faux sur les deux consoles). On essaie, dans l'ordre :
// kern.cp_time (5 compteurs), kern.cp_times (5 compteurs par cœur, additionnés), puis vm.loadavg (charge moyenne sur 1 min,
// ramenée au nombre de cœurs). Chaque échec est noté une seule fois au journal (errno, taille rendue).
#if defined(PBCK_PS5)
namespace {
bool counters(std::vector<long>& out) {
    static bool said = false;
    long cp[5] = {0};
    std::size_t len = sizeof cp;
    if (::sysctlbyname("kern.cp_time", cp, &len, nullptr, 0) == 0 && len == sizeof cp) { out.assign(cp, cp + 5); return true; }
    const int e1 = errno; const std::size_t l1 = len;
    long many[5 * 64] = {0};
    len = sizeof many;
    if (::sysctlbyname("kern.cp_times", many, &len, nullptr, 0) == 0 && len >= sizeof cp && len % sizeof cp == 0) {
        out.assign(5, 0);
        for (std::size_t c = 0; c < len / sizeof cp; ++c) for (int i = 0; i < 5; ++i) out[static_cast<std::size_t>(i)] += many[c * 5 + static_cast<std::size_t>(i)];
        return true;
    }
    if (!said) { said = true; log("santé : charge — kern.cp_time indisponible (errno %d, %zu octets), kern.cp_times aussi (errno %d, %zu octets)", e1, l1, errno, len); }
    return false;
}

double loadavg_pct() {
    static bool said = false;
    struct { std::uint32_t ld[3]; long fscale; } la{};
    std::size_t len = sizeof la;
    int ncpu = 0;
    std::size_t nl = sizeof ncpu;
    // 1/12 : sur la PS5, la recherche par nom (sysctlbyname) répond errno 2 pour tous ces compteurs. vm.loadavg et hw.ncpu
    // ont des numéros fixes de FreeBSD ({CTL_VM, VM_LOADAVG} = {2, 2}, {CTL_HW, HW_NCPU} = {6, 3}) : lus par numéro d'abord.
    int mib_la[2] = {2, 2}, mib_cpu[2] = {6, 3};
    bool ok = ::sysctl(mib_la, 2, &la, &len, nullptr, 0) == 0 && la.fscale > 0;
    if (!ok) { len = sizeof la; ok = ::sysctlbyname("vm.loadavg", &la, &len, nullptr, 0) == 0 && la.fscale > 0; }
    bool cpus = ok && ::sysctl(mib_cpu, 2, &ncpu, &nl, nullptr, 0) == 0 && ncpu > 0;
    if (ok && !cpus) { nl = sizeof ncpu; cpus = ::sysctlbyname("hw.ncpu", &ncpu, &nl, nullptr, 0) == 0 && ncpu > 0; }
    if (ok && !cpus) { const long n = ::sysconf(_SC_NPROCESSORS_ONLN); if (n > 0) { ncpu = static_cast<int>(n); cpus = true; } }
    if (!ok || !cpus) {
        if (!said) { said = true; log("santé : charge — vm.loadavg (%s) ou nombre de cœurs (%s) indisponible (errno %d)", ok ? "lu" : "non", cpus ? "lu" : "non", errno); }
        return -1;
    }
    { static bool told = false; if (!told) { told = true; log("santé : charge lue par vm.loadavg (%d cœurs)", ncpu); } }
    const double pct = 100.0 * (static_cast<double>(la.ld[0]) / static_cast<double>(la.fscale)) / ncpu;
    return pct < 0 ? -1 : pct > 100 ? 100 : pct;
}
}  // namespace
#endif

#if defined(PBCK_PS5)
namespace {
// Charge = 100 % − la part du temps passée par les fils d'attente de chaque cœur depuis la mesure d'avant. -1 : indisponible.
double idle_threads_pct() {
    static bool said = false, told = false;
    if (!sceKernelGetCpuUsage || !sceKernelGetThreadName) {
        if (!said) { said = true; log("santé : charge — sceKernelGetCpuUsage absente"); }
        return -1;
    }
    constexpr std::int32_t kMax = 3072;
    constexpr int kCores = 16;
    static std::vector<PbcProcStat> buf(static_cast<std::size_t>(kMax));
    static std::uint32_t tids[kCores] = {0};
    static double prev_idle[kCores] = {0};
    static bool have_prev = false;
    static std::chrono::steady_clock::time_point prev_t;
    std::int32_t n = kMax;
    if (sceKernelGetCpuUsage(buf.data(), &n) != 0 || n <= 0 || n > kMax) {
        if (!said) { said = true; log("santé : charge — sceKernelGetCpuUsage refusée (%d)", static_cast<int>(n)); }
        return -1;
    }
    double idle[kCores] = {0};
    bool seen[kCores] = {false};
    int cores = 0;
    for (std::int32_t i = 0; i < n; ++i) {
        const PbcProcStat& e = buf[static_cast<std::size_t>(i)];
        int core = -1;
        for (int c = 0; c < kCores; ++c) if (tids[c] && tids[c] == e.tid) { core = c; break; }
        if (core < 0) {  // nom du fil, une fois : « SceIdleCpu<N> »
            char name[64] = {0};
            if (sceKernelGetThreadName(e.tid, name) != 0) continue;
            name[sizeof name - 1] = 0;
            if (std::strncmp(name, "SceIdleCpu", 10) != 0) continue;
            const int c = std::atoi(name + 10);
            if (c < 0 || c >= kCores) continue;
            tids[c] = e.tid;
            core = c;
        }
        idle[core] = static_cast<double>(e.user_s + e.sys_s) + static_cast<double>(e.user_ns + e.sys_ns) / 1e9;
        if (!seen[core]) { seen[core] = true; ++cores; }
    }
    const auto now = std::chrono::steady_clock::now();
    if (!cores) {
        if (!said) { said = true; log("santé : charge — aucun fil SceIdleCpu trouvé (%d fils)", static_cast<int>(n)); }
        return -1;
    }
    double out = -1;
    if (have_prev) {
        const double dt = std::chrono::duration<double>(now - prev_t).count();
        double busy = 0;
        int counted = 0;
        for (int c = 0; c < kCores; ++c) {
            if (!seen[c]) continue;
            const double share = dt > 0 ? (idle[c] - prev_idle[c]) / dt : -1;
            if (share < 0) continue;
            busy += 100.0 * (1.0 - std::min(1.0, share));
            ++counted;
        }
        if (counted) out = busy / counted;
        if (out >= 0 && !told) { told = true; log("santé : charge lue par les fils d'attente (%d cœurs)", cores); }
    }
    for (int c = 0; c < kCores; ++c) if (seen[c]) prev_idle[c] = idle[c];
    prev_t = now;
    have_prev = true;
    return out;
}
}  // namespace
#endif

double cpu_load() {
    static std::vector<long> prev;
    std::vector<long> now;
#if defined(PBCK_PS5)
    {   // la voie de PrefBar et onionHEN d'abord (les compteurs FreeBSD répondent errno 2 sur la PS5)
        static bool idle_ok = true;
        if (idle_ok) {
            const double v = idle_threads_pct();
            if (v >= 0) return v;
            if (!sceKernelGetCpuUsage) idle_ok = false;
            else { static int first = 0; if (++first <= 1) return -1; }  // la 1re mesure sert de point de départ
        }
    }
    if (!counters(now)) return loadavg_pct();
#else
    // Mac (essais) : /data/pbc-test-health.json {"cp_time": [user, nice, sys, intr, idle]}
    std::string t; Json j;
    if (!fs::read(fs::host("/data/pbc-test-health.json"), t, 1u << 16) || !Json::parse(t, j) || j["cp_time"].items().size() != 5) return -1;
    for (const auto& v : j["cp_time"].items()) now.push_back(static_cast<long>(v.as_int()));
#endif
    double out = -1;
    if (prev.size() == 5) {
        long total = 0;
        for (int i = 0; i < 5; ++i) total += now[static_cast<std::size_t>(i)] - prev[static_cast<std::size_t>(i)];
        const long idle = now[4] - prev[4];
        if (total > 0 && idle >= 0 && idle <= total) out = 100.0 * (1.0 - static_cast<double>(idle) / static_cast<double>(total));
    }
    prev = now;
    return out;
}

double cpu_temp() {
#if defined(PBCK_PS5)
    int t = 0;
    return sceKernelGetCpuTemperature && sceKernelGetCpuTemperature(&t) == 0 && t > 0 && t < 130 ? t : -1;
#else
    std::string t; Json j;
    if (!fs::read(fs::host("/data/pbc-test-health.json"), t, 1u << 16) || !Json::parse(t, j)) return -1;
    const std::int64_t c = j["cpu"].as_int(0);
    return c > 0 && c < 130 ? static_cast<double>(c) : -1;
#endif
}
}  // namespace

void Engine::health_history_load() {
    std::string t; Json j;
    if (!fs::read(hist_file(dir_), t, 1u << 22) || !Json::parse(t, j)) return;
    const std::int64_t now = now_unix();
    std::lock_guard<std::mutex> l(g_hist.mu);
    for (const auto& x : j["day"].items()) { Point p = point_from(x); if (now - p.t <= 24 * 3600) g_hist.day.push_back(p); }
    for (const auto& x : j["week"].items()) { Point p = point_from(x); if (now - p.t <= 7 * 86400) g_hist.week.push_back(p); }
}

void Engine::health_history_save() {
    Json j = Json::object(), d = Json::array(), w = Json::array();
    {
        std::lock_guard<std::mutex> l(g_hist.mu);
        for (const auto& p : g_hist.day) d.push(point_json(p));
        for (const auto& p : g_hist.week) w.push(point_json(p));
    }
    j.set("day", d); j.set("week", w);
    (void)writer_->put(hist_file(dir_), j.dump(false));
}

// Une mesure (appelée par le fil du relevé).
void Engine::health_history_sample(std::int64_t now) {
    if (!center_feature_now("sensors")) return;
    const bool fan_on = center_feature_now("body");
    auto box = std::make_shared<Point>();
    box->t = now;
    if (!run_bounded(hist_gate, 2000, [this, box, fan_on] {
            box->cpu = cpu_temp();
            if (fan_on) box->fan = static_cast<double>(fan_pct_now());
            box->load = cpu_load();
            const Json m = memory::stats();
            if (m.has("flexible_free_mb")) box->mem = static_cast<double>(m["flexible_free_mb"].as_int());
        })) return;  // la console n'a pas répondu à temps : rien de noté
    box->game = game_running_.load();
    std::lock_guard<std::mutex> l(g_hist.mu);
    if (box->load >= 0) g_hist.load_seen = true;
    g_hist.day.push_back(*box);
    while (!g_hist.day.empty() && now - g_hist.day.front().t > 24 * 3600) g_hist.day.pop_front();
    const std::int64_t hk = now / 3600;
    if (g_hist.hour_key && hk != g_hist.hour_key && g_hist.hour.n > 0) {  // l'heure finie : sa moyenne
        Point a = g_hist.hour;
        auto avg = [&](double s) { return s < 0 ? -1.0 : s / a.n; };
        a.t = g_hist.hour_key * 3600; a.cpu = avg(a.cpu); a.fan = avg(a.fan); a.load = avg(a.load); a.mem = avg(a.mem);
        g_hist.week.push_back(a);
        while (!g_hist.week.empty() && now - g_hist.week.front().t > 7 * 86400) g_hist.week.pop_front();
        g_hist.hour = Point();
        g_hist.hour.n = 0;
    }
    if (hk != g_hist.hour_key) { g_hist.hour_key = hk; g_hist.hour = Point(); g_hist.hour.n = 0; g_hist.hour.cpu = g_hist.hour.fan = g_hist.hour.load = g_hist.hour.mem = -1; }
    auto add = [](double& s, double v) { if (v < 0) return; s = s < 0 ? v : s + v; };
    add(g_hist.hour.cpu, box->cpu); add(g_hist.hour.fan, box->fan); add(g_hist.hour.load, box->load); add(g_hist.hour.mem, box->mem);
    g_hist.hour.game = g_hist.hour.game || box->game;
    ++g_hist.hour.n;
}

// Le fil du relevé : une mesure par minute (Mac : PBC_HEALTH_PERIOD secondes, pour les essais), écrit toutes les 10 min.
void Engine::health_history_start() {
    health_history_load();
    std::thread([this] {
        const char* env = std::getenv("PBC_HEALTH_PERIOD");
        const int period = env && std::atoi(env) > 0 ? std::atoi(env) : 60;
        std::int64_t last_save = now_unix();
        while (!quit_) {
            for (int i = 0; i < period * 10 && !quit_; ++i) ::usleep(100 * 1000);
            if (quit_ || quiet_) continue;  // console en veille : rien
            const std::int64_t now = now_unix();
            health_history_sample(now);
            if (now - last_save >= 600 || period < 60) { last_save = now; health_history_save(); }
        }
    }).detach();
}

// {range, sensors_on, fan_on, load_available, points: [{t, cpu?, fan?, load?, mem?, game?}]}
Json Engine::health_history(const std::string& range) {
    const std::string r = range == "1h" || range == "7d" ? range : "24h";
    const std::int64_t now = now_unix();
    Json out = Json::object(), pts = Json::array();
    out.set("range", r);
    out.set("sensors_on", center_feature_now("sensors"));
    out.set("fan_on", center_feature_now("body"));
    std::lock_guard<std::mutex> l(g_hist.mu);
    out.set("load_available", g_hist.load_seen);
    if (r == "7d") { for (const auto& p : g_hist.week) pts.push(point_json(p)); }
    else for (const auto& p : g_hist.day) if (r == "24h" || now - p.t <= 3600) pts.push(point_json(p));
    out.set("points", pts);
    return out;
}

}  // namespace pbc
