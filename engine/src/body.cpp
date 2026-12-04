// PS5 Center 0.7 « Le corps », en LECTURE SEULE : la vitesse du ventilateur et le joueur au premier plan. Lu seulement à
// l'ouverture de Santé (GET /api/v2/body), coupé par défaut (fonction « body »), jamais au démarrage ni sur un tic.
// Une seule fonction système neuve, en lecture : sceKernelGetCurrentFanDuty. Sa signature n'est pas publiée par Sony ; elle
// est prise ici de drakmor/fan_target, ps5_fan_control_technical_reference.md, « 6. Temperature and status APIs » :
//     int sceKernelGetCurrentFanDuty(uint16_t *out_duty, uint64_t *out_chassis_info);
// et l'unité de « 2. Units and basic data formats › Fan duty » : Q10, 0 = 0 %, 1024 = 100 %.
// Garde-fou contre une signature fausse : les deux sorties au milieu d'un tampon de 256 octets rempli d'un motif témoin,
// vérifié après l'appel ; motif abîmé ou valeur hors de 0…1024 → « non disponible » et la lecture coupée jusqu'au prochain
// démarrage du moteur. Batterie des manettes, consommation, alertes, démarrages, heures, sortie audio : signatures non
// publiées, donc « non disponible » (rien n'est deviné).
#include "engine.hpp"

#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <memory>
#include <mutex>
#include <array>
#include <cstdint>
#include <cstring>

#include "accounts/accounts.hpp"
#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/ours.hpp"
#include "images/images.hpp"
#include "tasks/tasks.hpp"

#if defined(PBCK_PS5)
extern "C" int sceKernelGetCurrentFanDuty(std::uint16_t* out_duty, std::uint64_t* out_chassis_info) __attribute__((weak));
#endif

namespace pbc {

namespace {
Gate body_gate{"body"};
std::atomic<bool> g_fan_off{false};  // une lecture anormale : plus aucun appel jusqu'au redémarrage du moteur
constexpr unsigned char kWitness = 0xA5;
constexpr std::size_t kBuf = 256, kDutyAt = 96, kChassisAt = 128;  // les deux sorties loin des bords

struct FanRead { int raw = -1; std::string why; };  // why : "" (lu), "unavailable", "disabled"

FanRead read_fan() {
    FanRead r;
    if (g_fan_off.load()) { r.why = "disabled"; return r; }
    alignas(16) unsigned char buf[kBuf];
    std::memset(buf, kWitness, sizeof buf);
    std::memset(buf + kDutyAt, 0, 2);
    std::memset(buf + kChassisAt, 0, 8);
    int rc = -1;
#if defined(PBCK_PS5)
    if (!sceKernelGetCurrentFanDuty) { r.why = "unavailable"; return r; }
    rc = sceKernelGetCurrentFanDuty(reinterpret_cast<std::uint16_t*>(buf + kDutyAt), reinterpret_cast<std::uint64_t*>(buf + kChassisAt));
#else
    // Mac (essais) : /data/pbc-test-body.json = {fan_raw, spill} ; spill : écrire hors des sorties (signature fausse simulée).
    std::string t;
    Json j;
    if (!fs::read(fs::host("/data/pbc-test-body.json"), t, 1u << 16) || !Json::parse(t, j) || !j.has("fan_raw")) { r.why = "unavailable"; return r; }
    const std::uint16_t v = static_cast<std::uint16_t>(j["fan_raw"].as_int(0));
    std::memcpy(buf + kDutyAt, &v, 2);
    if (j["spill"].as_bool()) buf[kDutyAt + 2] = 0;  // un octet de trop : le motif témoin est abîmé
    rc = 0;
#endif
    bool intact = true;
    for (std::size_t i = 0; i < kBuf; ++i) {
        if ((i >= kDutyAt && i < kDutyAt + 2) || (i >= kChassisAt && i < kChassisAt + 8)) continue;
        intact = intact && buf[i] == kWitness;
    }
    std::uint16_t duty = 0;
    std::memcpy(&duty, buf + kDutyAt, 2);
    if (!intact || (rc == 0 && duty > 1024)) {
        g_fan_off = true;
        log("corps : lecture du ventilateur anormale (%s), coupée jusqu'au redémarrage", intact ? "valeur" : "tampon");
        r.why = "disabled";
        return r;
    }
    if (rc != 0) { r.why = "unavailable"; return r; }
    r.raw = duty;
    return r;
}
}  // namespace

int Engine::fan_pct_now() {  // C41 : pour l'historique de Santé, même lecture gardée que Santé
    const FanRead r = read_fan();
    return r.raw < 0 ? -1 : (r.raw * 100 + 512) / 1024;
}

// C39b (En jeu) : la vitesse du ventilateur en %, -1 : non lue. Même lecture gardée que Santé ; fil à part (ingame.cpp).
int body_fan_pct() {
    const FanRead f = read_fan();
    return f.raw >= 0 ? (f.raw * 100 + 512) / 1024 : -1;
}

Json Engine::body() {
    Json o = Json::object();
    if (!center_feature("body")) { o.set("off", true); return o; }
    struct Box { FanRead fan; std::string front; std::vector<accounts::Account> accs; };
    auto box = std::make_shared<Box>();
    if (!run_bounded(body_gate, 2000, [box] {
            box->fan = read_fan();
            box->front = foreground_user_hex();
            box->accs = accounts::list();
#if !defined(PBCK_PS5)
            std::string t;
            Json j;
            if (fs::read(fs::host("/data/pbc-test-body.json"), t, 1u << 16) && Json::parse(t, j) && j.has("front")) box->front = j["front"].as_string();
#endif
        })) { log("corps : pas de réponse en 2 s"); return Json(); }
    Json fan = Json::object();
    if (box->fan.raw >= 0) { fan.set("raw", static_cast<std::int64_t>(box->fan.raw)); fan.set("pct", static_cast<std::int64_t>((box->fan.raw * 100 + 512) / 1024)); }
    else fan.set("why", box->fan.why);
    o.set("fan", fan);
    std::string name;
    for (const auto& a : box->accs) if (!box->front.empty() && a.user_id == box->front) name = a.name;
    o.set("front", name);  // vide : personne, ou inconnu
    for (const char* k : {"battery", "power", "thermal_alert", "boots", "hours", "audio"}) o.set(k, Json());  // non disponibles (signatures non publiées)
    return o;
}

// ---- 0.6.17 : la LED de la console ---------------------------------------------------------------------------------------
// Idée de la méthode publique de PS5-Suite (github.com/manos555555/PS5-Suite, payload/main.c, GPL-3.0 ; aucune ligne reprise) :
// le périphérique /dev/icc_indicator, une lecture de l'état de la LED (ioctl 0x40829505, 130 octets) et son écriture
// (0x80829504). L'état : un en-tête de 4 octets (le nombre de blocs en 2 et 3), puis au plus 3 blocs de 42 octets, un par
// canal (bleu 0x01, blanc 0x11, orange 0x21). Rien n'est écrit dans un processus système.
// Ici : l'état d'origine lu et gardé sur disque avant toute écriture ; UNE écriture d'une seule couleur (pas de boucle) ;
// « remettre d'origine » réécrit les 130 octets gardés. Au premier refus de la console : abandon, noté au journal, et plus
// aucun appel jusqu'au prochain démarrage du moteur.
namespace {
Gate led_gate{"led"};
std::atomic<bool> g_led_off{false};
std::mutex g_led_mu;
std::string g_led_color;  // la couleur posée par l'essai (vide : celle d'origine)
constexpr std::size_t kLedSize = 130, kLedBlock = 42, kLedStart = 4;
#if defined(PBCK_PS5)
constexpr unsigned long kLedGet = 0x40829505UL, kLedSet = 0x80829504UL;
#endif

// 0 si réussi, sinon -errno (ou -1). Sur le Mac (essais) : un fichier de 130 octets tient lieu de périphérique.
int led_io(bool set, std::uint8_t* st) {
#if defined(PBCK_PS5)
    const int fd = ::open("/dev/icc_indicator", O_RDWR);
    if (fd < 0) return -errno;
    const int r = ::ioctl(fd, set ? kLedSet : kLedGet, st);
    const int rc = r ? -errno : 0;
    ::close(fd);
    return rc;
#else
    const std::string p = fs::host("/dev/icc_indicator");
    if (set) return fs::write_atomic(p, std::string(reinterpret_cast<const char*>(st), kLedSize)) ? 0 : -1;
    std::string t;
    if (!fs::read(p, t, 4096) || t.size() != kLedSize) return -1;
    std::memcpy(st, t.data(), kLedSize);
    return 0;
#endif
}

int led_block(const std::uint8_t* st, std::uint8_t id) {  // l'emplacement du bloc de ce canal, -1 s'il n'y en a pas
    const int count = st[2] | (st[3] << 8);
    for (int i = 0; i < count && kLedStart + static_cast<std::size_t>(i + 1) * kLedBlock <= kLedSize; ++i)
        if (st[kLedStart + static_cast<std::size_t>(i) * kLedBlock] == id) return static_cast<int>(kLedStart + static_cast<std::size_t>(i) * kLedBlock);
    return -1;
}
}  // namespace

Json Engine::led_status() {
    Json j = Json::object();
    std::string armed;
    (void)fs::read(fs::host(fs::join(dir_, "led-armed")), armed, 256);
    j.set("armed", !armed.empty() && armed == console_name());
    j.set("original_saved", fs::exists(fs::host(fs::join(dir_, "led-original.bin"))));
    j.set("disabled", g_led_off.load());
    std::lock_guard<std::mutex> l(g_led_mu);
    j.set("color", g_led_color);
    return j;
}

bool Engine::led_arm(const std::string& name, std::string& error) {
    if (!center_feature("led")) { error = "LED de la console coupée (Dépannage) : essai à faire avec l'accord du propriétaire"; return false; }
    if (name.empty() || name != console_name()) { error = "LED : le nom donné n'est pas celui de cette console : rien n'est armé"; return false; }
    if (!fs::write_atomic(fs::host(fs::join(dir_, "led-armed")), name)) { error = "écriture impossible"; return false; }
    log("led : console armée pour l'essai (%s)", name.c_str());
    return true;
}

// 0.6.18 : désarmer (la LED n'est pas touchée ; si une couleur d'essai est posée, « Remettre d'origine » d'abord).
bool Engine::led_disarm(std::string& error) {
    { std::lock_guard<std::mutex> l(g_led_mu); if (!g_led_color.empty()) { error = "LED : remettez d'abord la couleur d'origine"; return false; } }
    (void)::unlink(fs::host(fs::join(dir_, "led-armed")).c_str());
    log("led : console désarmée");
    return true;
}

bool Engine::led_try(const std::string& color, std::string& error) {
    if (!center_feature("led")) { error = "LED de la console coupée (Dépannage) : essai à faire avec l'accord du propriétaire"; return false; }
    if (!led_status()["armed"].as_bool()) { error = "LED : cette console n'est pas armée pour l'essai"; return false; }
    if (g_led_off.load()) { error = "LED : un essai a échoué, plus rien n'est tenté avant le prochain démarrage du moteur"; return false; }
    const std::uint8_t id = color == "blue" ? 0x01 : color == "white" ? 0x11 : color == "amber" ? 0x21 : 0;
    if (!id) { error = "couleur inconnue"; return false; }
    const std::string run = images::running_title_soon();
    if (!run.empty() && run != "?" && !pbc::is_ours(run)) { error = "un jeu est ouvert : fermez-le d'abord"; return false; }
    if (std::string rt, rn; queue_->running(rt, rn)) { error = "une tâche est en cours : attendez la fin"; return false; }
    const std::string orig_file = fs::host(fs::join(dir_, "led-original.bin"));
    auto orig = std::make_shared<std::array<std::uint8_t, kLedSize>>();
    std::string kept;
    if (fs::read(orig_file, kept, 4096) && kept.size() == kLedSize) std::memcpy(orig->data(), kept.data(), kLedSize);  // déjà gardé (un essai précédent)
    else {
        auto rc = std::make_shared<int>(-1);
        if (!run_bounded(led_gate, 3000, [rc, orig] { *rc = led_io(false, orig->data()); }) || *rc != 0) {
            g_led_off = true;
            log("led : lecture de l'état refusée (%d) : essai abandonné jusqu'au prochain démarrage du moteur", *rc);
            error = "LED : la console a refusé la lecture : essai abandonné";
            return false;
        }
        if (!fs::write_atomic(orig_file, std::string(reinterpret_cast<const char*>(orig->data()), kLedSize))) { error = "écriture impossible"; return false; }
        log("led : état d'origine gardé (130 octets)");
    }
    auto st = std::make_shared<std::array<std::uint8_t, kLedSize>>(*orig);
    if (led_block(st->data(), id) < 0) { log("led : canal 0x%02x absent de l'état : rien n'est écrit", id); error = "LED : format de l'état inconnu, rien n'est écrit"; return false; }
    for (const std::uint8_t ch : {std::uint8_t{0x01}, std::uint8_t{0x11}, std::uint8_t{0x21}}) {
        const int at = led_block(st->data(), ch);
        if (at < 0) continue;
        std::memset(st->data() + at, 0, kLedBlock);
        const std::uint8_t prog[7] = {ch, 1, 0x02, static_cast<std::uint8_t>(ch == id ? 255 : 0), 0x05, 0x02, 0x00};  // un pas : ce niveau, fixe
        std::memcpy(st->data() + at, prog, sizeof prog);
    }
    auto rc = std::make_shared<int>(-1);
    if (!run_bounded(led_gate, 3000, [rc, st] { *rc = led_io(true, st->data()); }) || *rc != 0) {
        g_led_off = true;
        log("led : écriture refusée (%d) : essai abandonné jusqu'au prochain démarrage du moteur", *rc);
        error = "LED : la console a refusé l'écriture : essai abandonné";
        return false;
    }
    { std::lock_guard<std::mutex> l(g_led_mu); g_led_color = color; }
    log("led : %s posée (une écriture)", color.c_str());
    return true;
}

bool Engine::led_restore(std::string& error) {
    if (g_led_off.load()) { error = "LED : un essai a échoué, plus rien n'est tenté avant le prochain démarrage du moteur"; return false; }
    const std::string orig_file = fs::host(fs::join(dir_, "led-original.bin"));
    std::string kept;
    if (!fs::read(orig_file, kept, 4096) || kept.size() != kLedSize) { error = "LED : aucun état d'origine gardé : rien à remettre"; return false; }
    auto st = std::make_shared<std::array<std::uint8_t, kLedSize>>();
    std::memcpy(st->data(), kept.data(), kLedSize);
    auto rc = std::make_shared<int>(-1);
    if (!run_bounded(led_gate, 3000, [rc, st] { *rc = led_io(true, st->data()); }) || *rc != 0) {
        g_led_off = true;
        log("led : remise d'origine refusée (%d) : plus rien n'est tenté avant le prochain démarrage du moteur", *rc);
        error = "LED : la console a refusé la remise d'origine";
        return false;
    }
    (void)::unlink(orig_file.c_str());  // remise : le prochain essai relira l'état du moment
    { std::lock_guard<std::mutex> l(g_led_mu); g_led_color.clear(); }
    log("led : état d'origine remis");
    return true;
}

}  // namespace pbc

