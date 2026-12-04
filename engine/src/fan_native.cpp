// C39 (30/11, propriétaire : « si on peut les mettre nativement dans nos affaires sans ça, ça serait top ») : le seuil des
// ventilateurs écrit par NOTRE moteur, sans onionHEN. Notre code ; seuls des faits d'interopérabilité viennent d'un
// document public (drakmor/fan_target, ps5_fan_control_technical_reference.md) :
//   - le périphérique /dev/icc_fan, ouvert en lecture-écriture ;
//   - GET 0xC01C8F08 et SET 0xC01C8F07, un objet de 28 octets ; octet 2 = sélecteur (0 = profil par défaut) ;
//   - octet 5 = la température cible, en °C entiers ;
//   - au SET, tout l'objet part au contrôleur : on relit d'abord, on ne change que l'octet 5, puis on relit pour vérifier ;
//   - le système remet sa propre cible quand il passe de l'accueil à un jeu (et inversement) : on vérifie toutes les 2 s.
// Garde-fous :
//   - coupé par défaut (Dépannage, « fan_native ») ; seuil 60 à 80 °C seulement ;
//   - jamais deux maîtres : si onionHEN règle déjà les ventilateurs (son config.ini, fan_control=temperature_threshold), on
//     n'écrit rien ;
//   - trois échecs de suite (ouverture, appel, relecture différente) : on s'arrête jusqu'au prochain démarrage du moteur ;
//   - plus de 85 °C au processeur deux minutes de suite : on remet la cible d'origine et on s'arrête (notification) ;
//   - aucun fil si rien n'est demandé ; un appel toutes les 2 s sinon (pas de lecture du SoC : elle fige l'interface).
#include "engine.hpp"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/notify.hpp"

#if defined(PBCK_PS5)
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>
extern "C" int sceKernelGetCpuTemperature(int*) __attribute__((weak));
#endif

namespace pbc {

namespace {
constexpr int kMin = 60, kMax = 80, kHot = 85;
constexpr std::size_t kObj = 28, kTargetAt = 5;
#if defined(PBCK_PS5)
constexpr unsigned long kGet = 0xC01C8F08UL, kSet = 0xC01C8F07UL;
#endif

struct FanState {
    std::mutex mu;
    int target = 0;           // demandé (0 = rien)
    int origin = 0;           // cible lue avant notre première écriture (depuis ce démarrage)
    int current = 0;          // dernière cible lue
    int fails = 0;
    bool stopped = false;     // arrêté jusqu'au prochain démarrage du moteur
    std::string why;          // raison de l'arrêt ou de l'attente
    std::int64_t applied_at = 0;
    bool running = false;     // le fil tourne
};
FanState g_fan;
std::mutex g_apply;  // une écriture à la fois (le fil et « réglage d'usine »)

std::string fan_file(const std::string& dir) { return fs::host(fs::join(dir, "fan-native.json")); }

// Lecture et écriture de l'objet de 28 octets. Mac (essais) : /data/pbc-test-fan.json = {obj: [28 octets], fail?}.
bool icc_get(unsigned char (&o)[kObj]) {
    std::memset(o, 0, kObj);  // octet 2 = 0 : profil par défaut
#if defined(PBCK_PS5)
    const int fd = ::open("/dev/icc_fan", O_RDWR);
    if (fd < 0) return false;
    const int rc = ::ioctl(fd, kGet, o);
    ::close(fd);
    return rc == 0;
#else
    std::string t; Json j;
    if (!fs::read(fs::host("/data/pbc-test-fan.json"), t, 1u << 16) || !Json::parse(t, j) || j["fail"].as_bool() || j["obj"].items().size() != kObj) return false;
    for (std::size_t i = 0; i < kObj; ++i) o[i] = static_cast<unsigned char>(j["obj"].items()[i].as_int(0));
    return true;
#endif
}

bool icc_set(const unsigned char (&o)[kObj]) {
#if defined(PBCK_PS5)
    unsigned char b[kObj];
    std::memcpy(b, o, kObj);
    const int fd = ::open("/dev/icc_fan", O_RDWR);
    if (fd < 0) return false;
    const int rc = ::ioctl(fd, kSet, b);
    ::close(fd);
    return rc == 0;
#else
    std::string t; Json j;
    if (!fs::read(fs::host("/data/pbc-test-fan.json"), t, 1u << 16) || !Json::parse(t, j) || j["fail"].as_bool()) return false;
    Json a = Json::array();
    for (std::size_t i = 0; i < kObj; ++i) a.push(static_cast<std::int64_t>(o[i]));
    j.set("obj", a);
    j.set("sets", j["sets"].as_int(0) + 1);
    return fs::write_atomic(fs::host("/data/pbc-test-fan.json"), j.dump(false));
#endif
}

int cpu_temp() {
#if defined(PBCK_PS5)
    int t = 0;
    return sceKernelGetCpuTemperature && sceKernelGetCpuTemperature(&t) == 0 && t > 0 && t < 130 ? t : 0;
#else
    std::string t; Json j;
    return fs::read(fs::host("/data/pbc-test-fan.json"), t, 1u << 16) && Json::parse(t, j) ? static_cast<int>(j["cpu"].as_int(0)) : 0;
#endif
}

// onionHEN règle déjà les ventilateurs : son fichier dit fan_control=temperature_threshold.
bool onion_manages_fans() {
    for (const char* p : {"/data/OnionHEN/config.ini", "/user/data/OnionHEN/config.ini"}) {
        std::string t;
        if (!fs::read(fs::host(p), t, 1u << 20)) continue;
        std::size_t at = 0;
        bool cooling = false;
        while (at < t.size()) {
            std::size_t end = t.find('\n', at);
            if (end == std::string::npos) end = t.size();
            std::string l = t.substr(at, end - at);
            at = end + 1;
            while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
            if (!l.empty() && l[0] == '[') { cooling = l == "[cooling]"; continue; }
            if (cooling && l == "fan_control=temperature_threshold") return true;
        }
    }
    return false;
}

// Un passage : lire, changer l'octet 5 si besoin, réécrire tout l'objet, relire. Faux : échec.
bool apply_once(int want, int& now_target) {
    unsigned char o[kObj];
    if (!icc_get(o)) return false;
    now_target = o[kTargetAt];
    if (now_target == want) return true;
    o[kTargetAt] = static_cast<unsigned char>(want);
    if (!icc_set(o)) return false;
    unsigned char back[kObj];
    if (!icc_get(back) || back[kTargetAt] != want) return false;
    now_target = want;
    return true;
}
}  // namespace

void Engine::fan_native_loop() {
    int hot = 0;
    std::int64_t last_temp = 0;
    while (!quit_) {
        for (int i = 0; i < 20 && !quit_; ++i) ::usleep(100 * 1000);  // toutes les 2 s
        if (quit_) break;
        int want = 0;
        { std::lock_guard<std::mutex> l(g_fan.mu); if (g_fan.stopped || !g_fan.target) { g_fan.running = false; return; } want = g_fan.target; }
        if (!center_feature_now("fan_native")) { std::lock_guard<std::mutex> l(g_fan.mu); g_fan.why = "trial"; continue; }
        if (onion_manages_fans()) { std::lock_guard<std::mutex> l(g_fan.mu); g_fan.why = "onionhen"; continue; }
        const std::int64_t now = now_unix();
        if (now - last_temp >= 60) {  // la chaleur : une fois par minute
            last_temp = now;
            const int c = cpu_temp();
            hot = c >= kHot ? hot + 1 : 0;
            if (hot >= 2) {
                int origin = 0;
                { std::lock_guard<std::mutex> l(g_fan.mu); origin = g_fan.origin; }
                int cur = 0;
                if (origin) (void)apply_once(origin, cur);
                { std::lock_guard<std::mutex> l(g_fan.mu); g_fan.stopped = true; g_fan.why = "hot"; g_fan.running = false; }
                log("ventilateurs : %d °C deux minutes de suite, cible d'origine remise (%d °C), réglage arrêté", c, origin);
                static Gate g{"fan-hot"};
                const std::string t = ui_text("La console chauffe"), d = ui_text("Seuil des ventilateurs remis d'origine (%s °C)", std::to_string(c));
                (void)bounded::start(g, [t, d] { notify::send_urgent(t, d); });
                return;
            }
        }
        {   // la cible d'origine : lue une fois, avant notre première écriture
            std::lock_guard<std::mutex> l(g_fan.mu);
            if (!g_fan.origin) { unsigned char o[kObj]; if (icc_get(o)) g_fan.origin = o[kTargetAt]; }
        }
        int cur = 0;
        std::lock_guard<std::mutex> a(g_apply);
        { std::lock_guard<std::mutex> l(g_fan.mu); if (g_fan.target != want) continue; }  // changé entre-temps
        const bool ok = apply_once(want, cur);
        std::lock_guard<std::mutex> l(g_fan.mu);
        if (ok) {
            if (g_fan.current != want) { g_fan.applied_at = now; log("ventilateurs : cible %d °C (était %d °C)", want, cur == want ? g_fan.current : cur); }
            g_fan.current = want; g_fan.fails = 0; g_fan.why.clear();
        } else if (++g_fan.fails >= 3) {
            g_fan.stopped = true; g_fan.why = "failed"; g_fan.running = false;
            log("ventilateurs : trois échecs de suite, réglage arrêté jusqu'au prochain démarrage du moteur");
            return;
        }
    }
    std::lock_guard<std::mutex> l(g_fan.mu);
    g_fan.running = false;
}

void Engine::fan_native_kick() {
    std::lock_guard<std::mutex> l(g_fan.mu);
    if (g_fan.running || g_fan.stopped || !g_fan.target) return;
    g_fan.running = true;
    std::thread([this] { fan_native_loop(); }).detach();
}

// Au démarrage du moteur : seulement si un seuil a été choisi (sinon aucun fil).
void Engine::fan_native_start() {
    std::string t; Json j;
    if (!fs::read(fan_file(dir_), t, 4096) || !Json::parse(t, j)) return;
    const int v = static_cast<int>(j["target"].as_int(0));
    if (v < kMin || v > kMax) return;
    { std::lock_guard<std::mutex> l(g_fan.mu); g_fan.target = v; }
    fan_native_kick();
}

// {feature_on, onionhen, target, current?, origin?, stopped, why, min, max, applied_at}
Json Engine::fan_native() {
    Json o = Json::object();
    o.set("feature_on", center_feature_now("fan_native"));
    o.set("onionhen", onion_manages_fans());
    o.set("min", static_cast<std::int64_t>(kMin));
    o.set("max", static_cast<std::int64_t>(kMax));
    std::lock_guard<std::mutex> l(g_fan.mu);
    o.set("target", static_cast<std::int64_t>(g_fan.target));
    if (g_fan.current) o.set("current", static_cast<std::int64_t>(g_fan.current));
    if (g_fan.origin) o.set("origin", static_cast<std::int64_t>(g_fan.origin));
    o.set("stopped", g_fan.stopped);
    o.set("why", g_fan.why);
    o.set("applied_at", g_fan.applied_at);
    return o;
}

// {target: 0 (réglage d'usine) ou 60…80}
bool Engine::fan_native_set(const Json& b, std::string& error) {
    if (!center_feature("fan_native")) { error = "seuil des ventilateurs coupé (Dépannage) : essai à faire avec l'accord du propriétaire"; return false; }
    if (!b["target"].is_number()) { error = "seuil manquant"; return false; }
    const int v = static_cast<int>(b["target"].as_int(-1));
    if (v != 0 && (v < kMin || v > kMax)) { error = "seuil hors bornes (60 à 80 °C)"; return false; }
    if (v && onion_manages_fans()) { error = "onionHEN règle déjà les ventilateurs : réglez-les dans ses réglages"; return false; }
    { std::lock_guard<std::mutex> l(g_fan.mu); if (g_fan.stopped && v) { error = "réglage arrêté après un incident : redémarrez le moteur"; return false; } }
    Json j = Json::object();
    j.set("target", static_cast<std::int64_t>(v));
    if (!fs::write_atomic(fan_file(dir_), j.dump(false) + "\n")) { error = "réglage non enregistré"; return false; }
    int origin = 0;
    {
        std::lock_guard<std::mutex> l(g_fan.mu);
        g_fan.target = v;
        origin = g_fan.origin;
    }
    if (!v) {  // réglage d'usine : on remet la cible lue avant nous
        int cur = 0;
        std::lock_guard<std::mutex> a(g_apply);
        if (origin && !apply_once(origin, cur)) log("ventilateurs : cible d'origine non remise (%d °C)", origin);
        std::lock_guard<std::mutex> l(g_fan.mu);
        g_fan.current = 0; g_fan.why.clear();
        log("ventilateurs : réglage d'usine");
        return true;
    }
    fan_native_kick();
    return true;
}

}  // namespace pbc
