// Images et dossiers de jeux : le ShadowMountPlus installé, ou notre version intégrée (images/smp_bridge.c) quand il
// n'est pas là (Paramètres › Montage des jeux, réglage img_mount ; docs/PLAN-integration-shadowmount.md). Jamais les
// deux en même temps : le nôtre ne démarre que si le sien ne tourne pas, et s'arrête (en démontant ce qu'il a monté) si
// le sien apparaît. Vérifié toutes les 30 s (une lecture de la liste des processus), jamais pendant une partie.
#include "engine.hpp"
#include <mutex>
#include <string>
#include <vector>
#include "core/ours.hpp"

#include "core/fs.hpp"
#include "images/images.hpp"
#include "images/kraken_bridge.h"
#include "images/smp_rule.hpp"
#if defined(PBCK_PS5)
#include "images/smp_bridge.h"
#endif

namespace pbc {

#if defined(PBCK_PS5)
namespace {
void smp_log(const char* line) { log("%s", line); }
}  // namespace
#endif

bool Engine::smp_installed_running() {
#if defined(PBCK_PS5)
    return pbc_kraken_process("shadowmountplus.elf") != 0;
#else
    return fs::is_dir(fs::host("/data/shadowmount/running"));  // sur le Mac : simulé par les tests
#endif
}

// « auto » : le ShadowMountPlus installé s'il tourne, sinon le nôtre ; « theirs » : seulement le sien. Pas de « toujours
// le nôtre » : on n'arrête jamais le sien, qui garde donc la main dès qu'il tourne.
std::string Engine::images_uses() {
    const std::string m = settings().img_mount;
    if (m == "theirs") return "theirs";
    if (smp_installed_running()) return "theirs";
    return "ours";
}

std::string Engine::smp_state() {
#if defined(PBCK_PS5)
    switch (pbc_smp_state()) {
        case PBC_SMP_STARTING: return "starting";
        case PBC_SMP_RUNNING: return "running";
        case PBC_SMP_STOPPED: return "stopped";
        case PBC_SMP_FAILED: return "failed";
        default: return "off";
    }
#else
    return "off";
#endif
}

// Certains kstuff (1.6.x) montent eux-mêmes les applis et ne connaissent pas « .kstuff_noautomount » : avec un ShadowMount,
// l'un démonte ce que l'autre remonte, sans fin (PS5-01, 2026-11-25). Cherché dans ce que la console lance au démarrage.
std::string Engine::kstuff_conflict() {
    static std::mutex mu;
    static std::int64_t at = 0;
    static std::string last;
    std::lock_guard<std::mutex> l(mu);
    const std::int64_t now = now_unix();
    if (at && now >= at && now - at < 600) return last;
    at = now;
    last.clear();
    auto bad = [](const std::string& path) {
        std::string d;
        if (!fs::read(fs::host(path), d, 8u << 20)) return false;
        return d.find("Title already mounted") != std::string::npos && d.find("kstuff_noautomount") == std::string::npos;
    };
    auto kstuff_elf = [](const std::string& n) { return n.rfind("kstuff", 0) == 0 && n.size() > 4 && n.compare(n.size() - 4, 4, ".elf") == 0; };
    auto list_of = [](const std::string& path, std::vector<std::string>& out) {
        std::string t, cur;
        if (!fs::read(fs::host(path), t, 64 * 1024)) return;
        for (char c : t + "\n") {
            if (c != '\n' && c != '\r') { cur += c; continue; }
            if (!cur.empty() && cur[0] != '#' && cur[0] != '!') out.push_back(cur);
            cur.clear();
        }
    };
    std::vector<std::string> slots;
    list_of("/data/pldmgr/autoload.txt", slots);
    for (const auto& s : slots) {
        if (s.find("..") != std::string::npos) continue;
        const std::string dir = "/data/pldmgr/payloads/" + s;
        std::vector<fs::Entry> es;
        if (!fs::list(fs::host(dir), es)) continue;
        for (const auto& e : es) if (!e.dir && kstuff_elf(e.name) && bad(fs::join(dir, e.name))) return last = e.name;
    }
    std::vector<std::string> dirs{"/data/ps5_autoloader"};
    for (int n = 0; n < 8; ++n) dirs.push_back("/mnt/usb" + std::to_string(n) + "/ps5_autoloader");
    for (const auto& d : dirs) {
        std::vector<std::string> names;
        list_of(fs::join(d, "autoload.txt"), names);
        for (const auto& n : names) if (kstuff_elf(n) && n.find('/') == std::string::npos && bad(fs::join(d, n))) return last = n;
    }
    return last;
}

void Engine::smp_tick(const std::string& running_title) {
#if defined(PBCK_PS5)
    static SmpRule smp_rule_;  // un seul appelant : la boucle du moteur
    const int st = pbc_smp_state();
    const bool want = images_uses() == "ours";
    if (st == PBC_SMP_RUNNING || st == PBC_SMP_STARTING) {
        // Le sien est apparu (ou le réglage dit « le sien ») : le nôtre s'arrête et démonte ; jamais pendant une partie.
        if (!want && (running_title.empty() || pbc::is_ours(running_title))) {
            log("smp : %s — notre ShadowMount intégré s'arrête", smp_installed_running() ? "ShadowMountPlus installé en marche" : "réglage « ShadowMountPlus installé »");
            pbc_smp_stop();
        }
        return;
    }
    if (smp_rule_.may_start(now_unix(), smp_installed_running()) && want && st == PBC_SMP_OFF && !quiet_) {
        if (const std::string k = kstuff_conflict(); !k.empty()) {
            static bool said = false;
            if (!said) { said = true; log("smp : kstuff monte déjà les applis lui-même (%s) : notre ShadowMount reste arrêté", k.c_str()); }
            return;
        }
        log("smp : ShadowMountPlus installé absent — démarrage de notre ShadowMount intégré");
        if (pbc_smp_start(smp_log) != 0) log("smp : démarrage impossible");
    }
#else
    (void)running_title;
#endif
}

void Engine::smp_scan_now() {
#if defined(PBCK_PS5)
    pbc_smp_scan_now();
#endif
}

void Engine::smp_shutdown() {
#if defined(PBCK_PS5)
    pbc_smp_stop();
#endif
}

}  // namespace pbc
