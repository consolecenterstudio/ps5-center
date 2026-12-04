// C29d : les joueurs 2 à 4 — une manette virtuelle par invité qui joue (essai « multipad », coupé par défaut).
// Le serveur de jeu donne à chaque invité accepté une place 2…4 (la même s'il revient) et garde sa manette ; ce fil la donne
// à un « pilote » de manette virtuelle, 60 fois par seconde :
// - une manette créée à la première nouvelle de l'invité ;
// - neutre (rien d'appuyé) après 2 s sans nouvelles ;
// - retirée après 30 s sans nouvelles, tout de suite avec « Retirer », et toutes à la fin de la session.
// Le pilote de la PS5 passe par /dev/hid (trois ioctl : ajouter une manette, lui donner son état, la retirer). Faits
// d'interface seulement (codes, tailles, place des champs), relevés dans AnyController (github.com/BallerIsLeet/AnyController)
// et YetAnotherControllerEnabler (github.com/MegaCadeDev/YetAnotherControllerEnabler), GPL-3.0, eux-mêmes d'après FGG-XSense ;
// réécrits ici, aucune ligne de leur code (décision du propriétaire, 1/12 : « fais comme onionHEN »). Jamais essayé sur une
// console : l'essai reste coupé par défaut, et l'essai jetable se fait sur la PS5-01 avec le propriétaire. Ouverture, ajout et
// retrait sont bornés (2 s) ; un envoi d'état qui traîne (plus de 0,5 s) arrête le pilote pour la session.
// Sur le Mac, un pilote de labo écrit l'état des manettes dans /data/pbc-test-vpad.json (avec les mêmes conversions).
// Jamais le bouton PS ni Créer pour un invité : il ne prend pas la main sur le système de l'hôte.
// Rien au démarrage du moteur : le fil naît à l'ouverture d'une session (play_start) quand l'essai est allumé, et s'arrête
// avec elle.
#include "engine.hpp"

#include <unistd.h>

#include <array>
#include <chrono>
#include <cstring>
#include <map>
#include <memory>
#include <thread>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "play/play.hpp"

#if defined(PBCK_PS5)
#include <fcntl.h>
#include <sys/ioctl.h>
#endif

namespace pbc {

namespace {
std::int64_t mono_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// Les boutons de la page (manette standard du navigateur, bit = numéro du bouton) vers ceux d'une manette PS5. Ni PS (16) ni
// Créer (8) : un invité ne prend pas la main sur le système.
std::uint32_t sce_buttons(std::uint32_t b) {
    static constexpr std::uint32_t kMap[18] = {0x4000, 0x2000, 0x8000, 0x1000, 0x0400, 0x0800, 0x0100, 0x0200, 0,
                                                0x0008, 0x0002, 0x0004, 0x0010, 0x0040, 0x0080, 0x0020, 0, 0x100000};
    std::uint32_t out = 0;
    for (int i = 0; i < 18; ++i) if (b & (1u << i)) out |= kMap[i];
    return out;
}
// Un stick de la page (−32768…32767) vers celui d'une manette PS5 (0…255, 128 au centre, y vers le bas comme la page).
std::uint8_t sce_stick(int v) { return static_cast<std::uint8_t>(std::clamp((std::clamp(v, -32768, 32767) + 32768) >> 8, 0, 255)); }

struct Backend {  // une manette virtuelle par place 2…4
    virtual ~Backend() = default;
    virtual bool create(int slot) = 0;
    virtual void push(int slot, const play::PadIn& p, bool neutral) = 0;
    virtual void remove(int slot) = 0;
    virtual void flush() {}
    bool broken = false;  // arrêté pour la session (en retard, trop lent) : l'état le dit
};

#if !defined(PBCK_PS5)
// Labo (Mac) : l'état de chaque manette, écrit au plus 10 fois par seconde et seulement s'il a changé.
struct FileBackend : Backend {
    std::string path;
    Json slots = Json::object();
    bool dirty = true;
    std::int64_t written = 0;
    explicit FileBackend(std::string p) : path(std::move(p)) {}
    bool create(int slot) override { Json x = Json::object(); x.set("neutral", true); slots.set(std::to_string(slot), x); dirty = true; return true; }
    void push(int slot, const play::PadIn& p, bool neutral) override {
        Json x = Json::object();
        x.set("buttons", static_cast<std::int64_t>(neutral ? 0 : p.buttons));
        x.set("lx", static_cast<std::int64_t>(neutral ? 0 : p.lx)); x.set("ly", static_cast<std::int64_t>(neutral ? 0 : p.ly));
        x.set("sce", static_cast<std::int64_t>(neutral ? 0 : sce_buttons(p.buttons)));  // ce que le pilote de la PS5 enverrait
        x.set("slx", static_cast<std::int64_t>(sce_stick(neutral ? 0 : p.lx)));
        x.set("neutral", neutral);
        const std::string k = std::to_string(slot);
        if (slots[k].dump() != x.dump()) { slots.set(k, x); dirty = true; }
    }
    void remove(int slot) override {
        Json keep = Json::object();
        for (const auto& [k, v] : slots.members()) if (k != std::to_string(slot)) keep.set(k, v);
        slots = keep;
        dirty = true;
    }
    void flush() override {
        if (!dirty || mono_ms() - written < 100) return;
        Json j = Json::object();
        j.set("slots", slots);
        (void)fs::write_atomic(path, j.dump());
        dirty = false;
        written = mono_ms();
    }
};
#endif

#if defined(PBCK_PS5)
Gate vpad_gate{"vpad-hid"};
constexpr unsigned long kHidAdd = 0xC018482AUL;     // ajouter une manette (lecture-écriture, 24 octets)
constexpr unsigned long kHidInsert = 0x8018482CUL;  // son état (écriture, 24 octets)
constexpr unsigned long kHidDel = 0x80104850UL;     // la retirer (écriture, 16 octets)
struct HidReq { std::uint32_t cmd = 0, zero = 0; void* data = nullptr; void* out = nullptr; };  // ajout : cmd 3 ; état : cmd = la manette
struct HidDel { std::uint8_t cmd = 5, pad[7] = {}; std::uint32_t handle = 0, pad2 = 0; };
static_assert(sizeof(HidReq) == 24 && sizeof(HidDel) == 16, "tailles fixées par le noyau");

struct HidBackend : Backend {
    struct Dev { int fd = -1; };
    std::shared_ptr<Dev> dev = std::make_shared<Dev>();
    std::map<int, std::int32_t> handles;
    std::array<std::uint8_t, 0xA0> report{};  // l'état lu par le noyau : 0xA0 octets
    bool open() {
        auto d = dev;
        return run_bounded(vpad_gate, 2000, [d] { d->fd = ::open("/dev/hid", O_RDWR); }) && dev->fd >= 0;
    }
    bool create(int slot) override {
        if (broken) return false;
        auto d = dev;
        auto h = std::make_shared<std::int32_t>(-1);
        auto ok = std::make_shared<bool>(false);
        const bool done = run_bounded(vpad_gate, 2000, [d, h, ok] {
            std::array<std::uint8_t, 168> desc{};  // la description : protocole 3, compte 1 (à 0x1C), classe « manette » 1 (à 0x20)
            desc[0x00] = 3;
            const std::uint32_t user = 1;
            std::memcpy(desc.data() + 0x1C, &user, sizeof user);
            desc[0x20] = 1;
            HidReq r;
            r.cmd = 3; r.data = desc.data(); r.out = h.get();
            *ok = ::ioctl(d->fd, kHidAdd, &r) == 0 && *h >= 0;
        });
        if (!done) { broken = true; return false; }  // en retard : plus rien pour cette session
        if (*ok) handles[slot] = *h;
        return *ok;
    }
    void push(int slot, const play::PadIn& p, bool neutral) override {
        const auto it = handles.find(slot);
        if (broken || it == handles.end()) return;
        report.fill(0);
        const std::uint32_t b = neutral ? 0 : sce_buttons(p.buttons);
        std::memcpy(report.data() + 0x0C, &b, sizeof b);
        report[0x10] = sce_stick(neutral ? 0 : p.lx); report[0x11] = sce_stick(neutral ? 0 : p.ly);
        report[0x12] = sce_stick(neutral ? 0 : p.rx); report[0x13] = sce_stick(neutral ? 0 : p.ry);
        report[0x14] = static_cast<std::uint8_t>(neutral ? 0 : std::clamp(p.l2, 0, 255));
        report[0x15] = static_cast<std::uint8_t>(neutral ? 0 : std::clamp(p.r2, 0, 255));
        report[0x17] = 1;  // toujours 1
        const float w = 1.0f;  // orientation au repos (quaternion unité : w à 0x84)
        std::memcpy(report.data() + 0x84, &w, sizeof w);
        HidReq r;
        r.cmd = static_cast<std::uint32_t>(it->second); r.data = report.data();
        const std::int64_t t0 = mono_ms();
        (void)::ioctl(dev->fd, kHidInsert, &r);
        if (mono_ms() - t0 > 500) broken = true;  // trop lent : le pilote s'arrête pour cette session
    }
    void remove(int slot) override {
        const auto it = handles.find(slot);
        if (it == handles.end()) return;
        auto d = dev;
        const std::uint32_t h = static_cast<std::uint32_t>(it->second);
        handles.erase(it);
        (void)run_bounded(vpad_gate, 2000, [d, h] { HidDel x; x.handle = h; (void)::ioctl(d->fd, kHidDel, &x); });
    }
    ~HidBackend() override {
        for (auto it = handles.begin(); it != handles.end();) remove((it++)->first);
        auto d = dev;
        if (d->fd >= 0) (void)run_bounded(vpad_gate, 2000, [d] { ::close(d->fd); d->fd = -1; });
    }
};
#endif

std::unique_ptr<Backend> make_backend(std::string& status) {
#if defined(PBCK_PS5)
    auto be = std::make_unique<HidBackend>();
    if (!be->open()) { status = "error"; return nullptr; }  // /dev/hid introuvable ou en retard : rien pour cette session
    status = "on";
    return be;
#else
    status = "on";
    return std::make_unique<FileBackend>(fs::host("/data/pbc-test-vpad.json"));
#endif
}
}  // namespace

void Engine::vpad_start(const std::shared_ptr<play::Server>& srv) {
    const auto v = vpad_;
    std::shared_ptr<std::atomic<bool>> quit = std::make_shared<std::atomic<bool>>(false);
    {
        std::lock_guard<std::mutex> l(v->mu);
        if (v->quit) v->quit->store(true);  // une seule à la fois : l'ancienne s'arrête seule
        v->quit = quit;
        v->slots.clear();
    }
    const std::weak_ptr<play::Server> weak = srv;
    std::thread([v, quit, weak] {
        std::string status;
        auto be = make_backend(status);
        { std::lock_guard<std::mutex> l(v->mu); if (v->quit == quit) v->status = status; }
        std::map<int, bool> made;
        for (;;) {
            const auto s = weak.lock();
            if (quit->load() || !s || !s->running()) break;
            const std::int64_t now = mono_ms();
            const auto gs = s->guests();
            std::map<int, bool> seen;
            for (const auto& g : gs) {
                seen[g.slot] = true;
                if (!made.count(g.slot)) {
                    if (!be || !be->create(g.slot)) continue;
                    made[g.slot] = true;
                }
                if (!g.connected && now - g.at_ms > 30000) {  // 30 s sans nouvelles : la place est rendue
                    be->remove(g.slot);
                    made.erase(g.slot);
                    s->release_guest(g.slot);
                    continue;
                }
                be->push(g.slot, g.pad, now - g.at_ms > 2000);  // neutre après 2 s sans nouvelles
            }
            for (auto it = made.begin(); it != made.end();) {  // « Retirer » : la place a disparu
                if (seen.count(it->first)) { ++it; continue; }
                be->remove(it->first);
                it = made.erase(it);
            }
            if (be) be->flush();
            {
                std::lock_guard<std::mutex> l(v->mu);
                if (v->quit == quit) {
                    v->slots.clear();
                    for (const auto& [n, b] : made) v->slots.push_back(n);
                    if (be && be->broken) v->status = "error";  // le pilote s'est arrêté pour cette session
                }
            }
            ::usleep(16 * 1000);
        }
        if (be) {  // la session est finie : toutes retirées
            for (const auto& [n, b] : made) be->remove(n);
            be->flush();
            ::usleep(120 * 1000);
            be->flush();
        }
        std::lock_guard<std::mutex> l(v->mu);
        if (v->quit == quit) { v->status = "off"; v->slots.clear(); }
    }).detach();
}

Json Engine::vpad_state() {
    const auto v = vpad_;
    std::lock_guard<std::mutex> l(v->mu);
    Json j = Json::object(), sl = Json::array();
    for (const int n : v->slots) sl.push(static_cast<std::int64_t>(n));
    j.set("status", v->status);  // off · on · error (pilote introuvable, ou arrêté pour cette session)
    j.set("slots", sl);
    return j;
}

}  // namespace pbc
