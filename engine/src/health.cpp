// Infos et santé de la console (PS5 Center) : ce qui se lit sans risque, à la demande seulement. Températures et modèle par les
// fonctions de l'exemple « hwinfo » du SDK libre (ps5-payload-sdk, John Törnblom, GPL-3.0 ou plus : prototypes seulement).
// Jamais lu ni montré : le numéro de série, l'identifiant de compte, une adresse publique. Ventilateur et nombre de démarrages :
// aucune lecture sûre connue, dits « inconnus ». Une valeur hors de toute vraisemblance est dite inconnue.
#include "engine.hpp"

#include <sys/stat.h>

#include <array>
#include <cstring>
#include <ctime>
#include <memory>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/notify.hpp"
#include "core/util.hpp"
#include "link/link.hpp"

#if defined(PBCK_PS5)
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/time.h>
extern "C" {
// Liens faibles : si une fonction manque sur un système, la valeur est « inconnue » ; le moteur se charge quand même.
int sceKernelGetHwModelName(char*) __attribute__((weak));
long sceKernelGetCpuFrequency(void) __attribute__((weak));
int sceKernelGetCpuTemperature(int*) __attribute__((weak));
int sceKernelGetSocSensorTemperature(int, int*) __attribute__((weak));
}
#endif

namespace pbc {

namespace {
// 0 : inconnu.
struct Sensors { std::string model; std::int64_t cpu = 0, soc = 0, mhz = 0, boot = 0; };

Sensors read_sensors() {
    Sensors s;
#if defined(PBCK_PS5)
    char name[1024] = {0};  // l'exemple du SDK donne 1000 octets
    if (sceKernelGetHwModelName && sceKernelGetHwModelName(name) == 0) { name[sizeof name - 1] = 0; s.model = name; }
    int t = 0;
    if (sceKernelGetCpuTemperature && sceKernelGetCpuTemperature(&t) == 0 && t > 0 && t < 130) s.cpu = t;
    t = 0;
    if (sceKernelGetSocSensorTemperature && sceKernelGetSocSensorTemperature(0, &t) == 0 && t > 0 && t < 130) s.soc = t;
    const long hz = sceKernelGetCpuFrequency ? sceKernelGetCpuFrequency() : 0;
    if (hz > 100000000L && hz < 10000000000L) s.mhz = hz / 1000000;
#else
    // Mac (tests) : /data/pbc-test-health.json = {model, cpu, soc, mhz, boot}.
    std::string t;
    Json j;
    if (fs::read(fs::host("/data/pbc-test-health.json"), t, 1u << 16) && Json::parse(t, j)) {
        s.model = j["model"].as_string(); s.cpu = j["cpu"].as_int(0); s.soc = j["soc"].as_int(0); s.mhz = j["mhz"].as_int(0);
    }
#endif
    // Un nom de modèle lisible, rien d'autre.
    std::string m;
    for (char c : s.model) if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == ' ') m += c;
    s.model = m.substr(0, 32);
    return s;
}

// L'heure du démarrage (kern.boottime) : une lecture sans risque, faite même capteurs coupés (« allumée depuis »).
std::int64_t read_boot() {
#if defined(PBCK_PS5)
    timeval tv{};
    std::size_t n = sizeof tv;
    if (sysctlbyname("kern.boottime", &tv, &n, nullptr, 0) == 0 && n == sizeof tv && tv.tv_sec > 0) return tv.tv_sec;
    return 0;
#else
    std::string t;  // Mac (tests) : « boot » de /data/pbc-test-health.json
    Json j;
    return fs::read(fs::host("/data/pbc-test-health.json"), t, 1u << 16) && Json::parse(t, j) ? j["boot"].as_int(0) : 0;
#endif
}

std::string csv_cell(std::string v) {
    if (!v.empty() && (v[0] == '=' || v[0] == '+' || v[0] == '-' || v[0] == '@')) v = "'" + v;  // jamais une formule dans un tableur
    if (v.find_first_of(",\"\n;") == std::string::npos) return v;
    std::string o = "\"";
    for (char c : v) { if (c == '"') o += '"'; o += c; }
    return o + "\"";
}
}  // namespace

// Les disques de cette PS5 pour les cartes de la Maison (lecture seule) : interne et USB (déjà relevés), stockage étendu
// (/mnt/ext0) et M.2 (/mnt/ext1) s'ils sont montés, avec l'espace libre et total. 2 s au plus pour les deux derniers.
Json Engine::storage_json() {
    Json out = Json::array();
    std::vector<Place> ps;
    { MuGuard l(mu_, __FILE__, __LINE__); ps = places_; }
    for (const auto& p : ps) {
        Json d = Json::object();
        d.set("kind", p.type == Place::Type::usb ? "usb" : "internal");
        d.set("label", p.label); d.set("free", p.free); d.set("total", p.total);
        out.push(d);
    }
    struct Ext { std::uint64_t free = 0, total = 0; bool on = false; };
    auto ext = std::make_shared<std::array<Ext, 2>>();
    static Gate storage_gate{"storage"};
    if (run_bounded(storage_gate, 2000, [ext] {
            const char* mounts[2] = {"/mnt/ext0", "/mnt/ext1"};
            for (int i = 0; i < 2; ++i) {
                const std::string m = fs::host(mounts[i]);
                if (!fs::is_dir(m)) continue;
                struct ::stat parent {}, self {};  // pas monté : même périphérique que /mnt (comme les clés USB)
                if (fs::host("").empty() && ::stat(fs::host("/mnt").c_str(), &parent) == 0 && ::stat(m.c_str(), &self) == 0 && parent.st_dev == self.st_dev) continue;
                fs::Space sp;
                if (fs::space(m, sp) && sp.total > 0) (*ext)[static_cast<std::size_t>(i)] = {sp.free, sp.total, true};
            }
        })) {
        const char* kinds[2] = {"ext", "m2"};
        for (int i = 0; i < 2; ++i) {
            const Ext& e = (*ext)[static_cast<std::size_t>(i)];
            if (!e.on) continue;
            Json d = Json::object();
            d.set("kind", kinds[i]); d.set("label", ""); d.set("free", e.free); d.set("total", e.total);
            out.push(d);
        }
    }
    return out;
}

// C39b (En jeu) : la chaleur du processeur seule, jamais celle du SoC (sa lecture fige un instant l'interface pendant une
// partie, d'après PS5Upload). 0 : inconnue. Appelée dans un fil à part, borné, par ingame.cpp.
int sensors_cpu_temp() {
#if defined(PBCK_PS5)
    int t = 0;
    if (sceKernelGetCpuTemperature && sceKernelGetCpuTemperature(&t) == 0 && t > 0 && t < 130) return t;
    return 0;
#else
    return static_cast<int>(read_sensors().cpu);  // Mac : /data/pbc-test-health.json
#endif
}

Json Engine::health() {
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    Sensors s;
    const bool on = center_feature("sensors");
    bool late = false;
    if (on) {  // appels système neufs : coupés par défaut, dans un fil à part, 2 s au plus
        static Gate gate{"sensors"};
        auto box = std::make_shared<Sensors>();
        if (run_bounded(gate, 2000, [box] { *box = read_sensors(); })) s = *box;
        else { late = true; log("santé : les capteurs n'ont pas répondu"); }
    }
    {   // l'heure du démarrage, capteurs allumés ou non (1 s au plus)
        static Gate boot_gate{"boottime"};
        auto b = std::make_shared<std::int64_t>(0);
        if (run_bounded(boot_gate, 1000, [b] { *b = read_boot(); })) s.boot = *b;
    }
    Json out = Json::object();
    out.set("now", now);
    out.set("name", console_name());
    out.set("firmware", firmware());
    out.set("model", s.model);
    auto num = [&](const char* k, std::int64_t v) { if (v > 0) out.set(k, v); else out.set(k, Json()); };
    num("cpu_temp", s.cpu); num("soc_temp", s.soc); num("cpu_mhz", s.mhz); num("booted", s.boot);
    num("uptime", s.boot > 0 && now > s.boot ? now - s.boot : 0);
    out.set("sensors", on); out.set("sensors_late", late);
    out.set("fan", Json()); out.set("boots", Json());  // pas de lecture sûre connue
    Json disks = Json::array();
    std::vector<Place> ps;
    { MuGuard l(mu_, __FILE__, __LINE__); ps = places_; }
    for (const auto& p : ps) {
        Json d = Json::object();
        d.set("label", p.label); d.set("free", p.free); d.set("total", p.total);
        disks.push(d);
    }
    out.set("disks", disks);
    // Ce qui mérite un regard ; les textes sont faits par les écrans.
    Json notes = Json::array();
    auto note = [&](const char* k, const std::string& what) { Json x = Json::object(); x.set("key", k); x.set("what", what); notes.push(x); };
    if (s.cpu >= 85 || s.soc >= 85) {
        note("hot", std::to_string(std::max(s.cpu, s.soc)));
        if (now - health_hot_at_ >= 6 * 3600) {  // alerte grave : vue à la lecture des capteurs (allumés dans Dépannage), une fois par 6 h
            health_hot_at_ = now;
            static Gate hot_gate{"hot-alert"};
            const std::string t = ui_text("La console chauffe"), d = ui_text("%s °C : vérifiez qu'elle respire bien", std::to_string(std::max(s.cpu, s.soc)));
            (void)bounded::start(hot_gate, [t, d] { notify::send_urgent(t, d); });
        }
    }
    for (const auto& p : ps) if (p.total > 0 && p.free < p.total / 10) note("disk", p.label);
    if (s.boot > 0 && now - s.boot > 14 * 86400) note("uptime", std::to_string((now - s.boot) / 86400));
    out.set("notes", notes);
    return out;
}

// Le bilan à garder : mêmes valeurs, en JSON ou en CSV (clé, valeur).
std::string Engine::health_csv() {
    const Json h = health();
    std::string o = "cle,valeur\r\n";
    auto line = [&](const std::string& k, const std::string& v) { o += csv_cell(k) + "," + csv_cell(v) + "\r\n"; };
    auto val = [](const Json& v) { return v.is_string() ? v.as_string() : v.is_number() ? std::to_string(v.as_int()) : std::string(); };
    for (const char* k : {"now", "name", "model", "firmware", "cpu_temp", "soc_temp", "cpu_mhz", "booted", "uptime", "fan", "boots"}) line(k, val(h[k]));
    for (const auto& d : h["disks"].items()) { line("disque " + d["label"].as_string() + " libre", val(d["free"])); line("disque " + d["label"].as_string() + " total", val(d["total"])); }
    for (const auto& n : h["notes"].items()) line("note " + n["key"].as_string(), n["what"].as_string());
    return o;
}

}  // namespace pbc
