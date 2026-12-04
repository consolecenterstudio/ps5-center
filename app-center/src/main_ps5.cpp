// SPDX-License-Identifier: AGPL-3.0-or-later
// PS5 Center sur la console : affichage, manette, son, et le moteur partagé.
// Les deux paquets (Backup Center, PS5 Center) embarquent le même moteur ; un seul tourne. S'il ne répond pas à
// l'ouverture, on lance LE PLUS RÉCENT des moteurs installés (version.json de chaque paquet, clé « engine »), jamais
// quand un moteur répond déjà ; côté moteur, un moteur ne remplace celui qui tourne que s'il est plus récent.
#include <arpa/inet.h>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "audio.hpp"
#include "core/json.hpp"
#include "core/ours.hpp"
#include "center_model.hpp"
#include "center_ui.hpp"
#include "demo_renderer.hpp"
#include "elf_send.hpp"
#include "fonts.hpp"
#include "heap.hpp"
#include "i18n.hpp"
#include "center_launch.hpp"
#include "center_start.hpp"
#include "pbck_language.hpp"
#include "pbck_ui_memory.hpp"

extern "C" {
int sceKernelDebugOutText(int, const char*);
std::uint64_t sceKernelGetProcessTime();
int sceUserServiceInitialize(const void*);
int sceUserServiceGetInitialUser(int*);
int scePadInit();
int scePadOpen(int, int, int, const void*);
int scePadClose(int);
struct PbcPadLightBar { std::uint8_t r, g, b, reserved; };
int scePadSetLightBar(int, const PbcPadLightBar*);  // 0.6.15 : barre lumineuse (essai « lightbar »)
int scePadResetLightBar(int);
int sceSystemServiceLoadExec(const char*, char* const*);
}

bool boot();  // phase 1 du démarrage (après le logo affiché), plus bas

namespace {

using namespace app;

Image splash_logo;

// Version du moteur d'un paquet (dossier) : « engine » de son version.json (PS5 Center ; Backup Center, dont le moteur porte
// son propre numéro : « engine », sinon « version »). Vide si le paquet ou son moteur manque.
std::string engine_version_of(const std::string& dir) {
    struct stat st{};
    if (::stat((dir + "/pbc-engine2.elf").c_str(), &st) != 0) return {};
    std::string text;
    if (FILE* f = std::fopen((dir + "/version.json").c_str(), "r")) {
        char buf[2048];
        const std::size_t n = std::fread(buf, 1, sizeof buf, f);
        text.assign(buf, n);
        std::fclose(f);
    }
    pbc::Json j;
    if (!pbc::Json::parse(text, j)) return "0";
    const std::string e = j["engine"].as_string();
    return !e.empty() ? e : j["version"].as_string().empty() ? std::string("0") : j["version"].as_string();
}
int cmp_versions(const std::string& a, const std::string& b) {
    int x[3] = {0, 0, 0}, y[3] = {0, 0, 0};
    std::sscanf(a.c_str(), "%d.%d.%d", &x[0], &x[1], &x[2]);
    std::sscanf(b.c_str(), "%d.%d.%d", &y[0], &y[1], &y[2]);
    for (int i = 0; i < 3; ++i) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}
// Le moteur à lancer : le plus récent de Backup Center, de PS5 Center et de notre propre paquet (/app0 : PS5 Center installé
// ailleurs que dans /data/homebrew). À égalité, le premier de la liste. Vide : aucun moteur.
std::string newest_engine() {
    const std::string home = "/data/homebrew/";
    std::string best, version;
    for (const std::string& dir : {home + pbc::kBackupCenterTid, home + pbc::kPs5CenterTid, std::string("/app0")}) {
        const std::string v = engine_version_of(dir);
        if (!v.empty() && (version.empty() || cmp_versions(v, version) > 0)) { best = dir + "/pbc-engine2.elf"; version = v; }
    }
    return best;
}

void klog(const char* fmt, const char* a = "", long b = 0) {
    char line[256];
    std::snprintf(line, sizeof line, fmt, a, b);
    sceKernelDebugOutText(0, line);
}

struct PadSample {
    std::uint32_t buttons;
    struct Stick { std::uint8_t x, y; } left_stick, right_stick;
    std::uint8_t triggers[2];
    std::uint8_t reserved0[66];
    std::int32_t connected;
    std::uint64_t timestamp_us;
    std::uint8_t reserved1[16];
    std::uint8_t connection_generation;
    std::uint8_t reserved2[15];
};
static_assert(sizeof(PadSample) == 120);
extern "C" int scePadRead(int, PadSample*, int);

// Manette : mêmes règles que Backup Center (croix et sticks équivalents, répétition 350 ms puis 140 ms,
// Rond court = retour, maintenu 2 s = quitter).
class Pad {
public:
    center::Input read(std::uint64_t now_us) {
        center::Input in;
        if (handle_ < 0 && now_us >= next_open_) {
            next_open_ = now_us + 1000000;
            int user = 0;
            (void)sceUserServiceInitialize(nullptr);
            if (sceUserServiceGetInitialUser(&user) == 0 && scePadInit() >= 0) handle_ = scePadOpen(user, 0, 0, nullptr);
        }
        if (handle_ < 0) return in;
        std::array<PadSample, 16> s{};
        const int n = scePadRead(handle_, s.data(), static_cast<int>(s.size()));
        if (n < 0) { scePadClose(handle_); handle_ = -1; return in; }
        std::uint32_t buttons = held_;
        bool connected = connected_;
        int sx = 128, sy = 128;
        for (int i = 0; i < n; ++i) {
            const auto& p = s[static_cast<std::size_t>(i)];
            connected = p.connected != 0 && !(p.buttons & 0x80000000u);
            buttons = connected ? p.buttons : 0;
            const bool lc = std::abs(p.left_stick.x - 128) < 40 && std::abs(p.left_stick.y - 128) < 40;
            sx = lc ? p.right_stick.x : p.left_stick.x;
            sy = lc ? p.right_stick.y : p.left_stick.y;
        }
        if (!connected) {
            if (!lost_since_) lost_since_ = now_us;
            else if (now_us - lost_since_ > 1000000) { scePadClose(handle_); handle_ = -1; lost_since_ = 0; }
            held_ = 0; dir_ = 0; connected_ = false;
            return in;
        }
        lost_since_ = 0;
        if (!connected_) { held_ = buttons; connected_ = true; return in; }  // pas d'appui fantôme à la reconnexion
        std::uint32_t stick = 0;
        const int dx = sx - 128, dy = sy - 128;
        if (std::abs(dx) > 76 || std::abs(dy) > 76) stick = std::abs(dx) > std::abs(dy) ? (dx < 0 ? center::key::left : center::key::right) : (dy < 0 ? center::key::up : center::key::down);
        const std::uint32_t dirs = center::key::up | center::key::down | center::key::left | center::key::right;
        const std::uint32_t dir = (buttons & dirs) ? (buttons & dirs) : stick;
        std::uint32_t pressed = buttons & ~held_ & ~dirs & ~center::key::circle;
        if (dir != dir_) { dir_ = dir; if (dir) { pressed |= dir; next_repeat_ = now_us + 350000; } }
        else if (dir && now_us >= next_repeat_) { pressed |= dir; next_repeat_ = now_us + 140000; }
        if ((buttons & center::key::circle) && !(held_ & center::key::circle)) circle_since_ = now_us;
        if (buttons & center::key::circle) {
            const auto t = now_us - circle_since_;
            if (t > 350000) in.quit_progress = static_cast<unsigned>(std::min<std::uint64_t>(1000, t / 2000));
        } else if ((held_ & center::key::circle) && now_us - circle_since_ < 350000) pressed |= center::key::circle;
        held_ = buttons;
        in.pressed = pressed;
        return in;
    }
    // 0.6.15 (essai « lightbar ») : la couleur de PS5 Center sur la barre de la manette que l'appli a ouverte, posée une fois ;
    // rendue (couleur du système) quand l'essai est coupé ou que l'appli se ferme.
    void light(bool want) {
        if (handle_ < 0) { lit_ = false; return; }
        if (want && !lit_) { const PbcPadLightBar p{140, 90, 255, 0}; lit_ = scePadSetLightBar(handle_, &p) == 0; }
        else if (!want && lit_) { (void)scePadResetLightBar(handle_); lit_ = false; }
    }
private:
    bool lit_ = false;
    int handle_ = -1;
    std::uint64_t next_open_ = 0, next_repeat_ = 0, circle_since_ = 0, lost_since_ = 0;
    std::uint32_t held_ = 0, dir_ = 0;
    bool connected_ = false;
};

int connect_local(std::uint16_t port, int timeout_ms) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    const int fl = ::fcntl(fd, F_GETFL, 0);
    ::fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        if (errno != EINPROGRESS) { ::close(fd); return -1; }
        pollfd pf{fd, POLLOUT, 0};
        int err = 0;
        socklen_t el = sizeof err;
        if (::poll(&pf, 1, timeout_ms) != 1 || ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el) != 0 || err != 0) { ::close(fd); return -1; }
    }
    ::fcntl(fd, F_SETFL, fl);
    timeval tv{20, 0};
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    return fd;
}

// Réglage « Démarrage du moteur » de Backup Center (écrit par le moteur) : « none » seul = ne rien lancer.
bool launch_disabled() {
    std::string only;
    int n = 0;
    if (FILE* lf = std::fopen("/data/pbc-backup-center/launchers.txt", "r")) {
        char line[64];
        while (std::fgets(line, sizeof line, lf)) {
            line[std::strcspn(line, "\r\n ")] = 0;
            if (line[0]) { only = line; ++n; }
        }
        std::fclose(lf);
    }
    return n == 1 && only == "none";
}

// Lance le moteur par le chargeur d'ELF du débridage (elfldr, 9021), seulement si aucun moteur ne répond, et jamais pendant
// une relance (marqueur posé par le moteur lui-même). Le moment : center_launch.hpp.
center::launch::Result launch_engine() {
    using center::launch::Result;
    struct stat mk{};
    if (::stat("/data/pbc-backup-center/takeover-request", &mk) == 0 && center::launch::marker_fresh(::time(nullptr), mk.st_mtime)) {
        klog("PS5CENTER engine launch skipped: restart in progress%s%ld\n");
        return Result::restarting;
    }
    if (launch_disabled()) { klog("PS5CENTER engine launch: disabled in settings%s%ld\n"); return Result::disabled; }
    const std::string engine_elf = newest_engine();
    const int f = engine_elf.empty() ? -1 : ::open(engine_elf.c_str(), O_RDONLY);
    if (f < 0) { klog("PS5CENTER no engine installed (%s) errno=%ld\n", engine_elf.c_str(), errno); return Result::missing; }
    const int fd = connect_local(9021, 700);
    if (fd < 0) { ::close(f); klog("PS5CENTER no ELF loader on 9021%s%ld\n"); return Result::no_loader; }
    const long sent = app::send_file(f, fd);  // par morceaux : le moteur dépasse 32 Mo, jamais en entier en mémoire
    ::close(fd);
    ::close(f);
    klog("PS5CENTER engine launch (le plus récent) %s bytes=%ld\n", engine_elf.c_str(), sent);
    return Result::sent;  // même coupé en route : compté (3 au plus), pour ne pas renvoyer 34 Mo toutes les 15 s
}

pbck::UiMemory memory;
std::uint32_t* frame = nullptr;
center::Model* model = nullptr;
center::Ui* ui = nullptr;
Pad pad;
bool dirty = true;
center::launch::Policy launcher;

// Polices de secours : la place de toutes est réservée d'un coup (une seule arène) ; seules celles de la langue de
// l'interface sont lues avant le premier écran, les autres ensuite, une par image (center_start.hpp).
std::size_t font_sizes[fonts::slot_count] = {};
unsigned char* font_mem[fonts::slot_count] = {};
bool font_loaded[fonts::slot_count] = {};
std::string ui_code;

void load_font(unsigned i) {
    font_loaded[i] = true;
    if (!font_sizes[i] || !font_mem[i]) return;
    const std::string path = std::string("/app0/assets/fonts/") + fonts::file_names[i];
    const int f = ::open(path.c_str(), O_RDONLY);
    std::size_t got = 0;
    while (f >= 0 && got < font_sizes[i]) { const ssize_t n = ::read(f, font_mem[i] + got, font_sizes[i] - got); if (n <= 0) break; got += static_cast<std::size_t>(n); }
    if (f >= 0) ::close(f);
    (void)(got == font_sizes[i] && fonts::add(static_cast<fonts::Slot>(i), font_mem[i], got));
}

void load_fallback_fonts() {
    std::size_t total = fonts::cache_bytes;
    for (unsigned i = 0; i < fonts::slot_count; ++i) {
        const std::string path = std::string("/app0/assets/fonts/") + fonts::file_names[i];
        struct stat st {};
        if (::stat(path.c_str(), &st) == 0 && st.st_size > 0) font_sizes[i] = static_cast<std::size_t>(st.st_size);
        total += (font_sizes[i] + 63) & ~std::size_t{63};
    }
    static pbck::UiMemory arena(total);
    if (!arena.initialize()) { klog("PS5CENTER fonts memory failed op=%s status=%ld\n", arena.operation(), arena.status()); return; }
    auto* cache = reinterpret_cast<unsigned char*>(arena.pixels(fonts::cache_bytes / 4));
    fonts::set_cache(cache, cache ? fonts::cache_bytes : 0);
    for (unsigned i = 0; i < fonts::slot_count; ++i)
        if (font_sizes[i]) font_mem[i] = reinterpret_cast<unsigned char*>(arena.pixels((font_sizes[i] + 3) / 4));
    for (unsigned i = 0; i < fonts::slot_count; ++i)
        if (center::start::needed_first(static_cast<fonts::Slot>(i), ui_code)) load_font(i);
    // La police lourde de la langue (idéogrammes, ~2 Mo) : lue juste après le premier affichage (draw) ; la langue reste choisie.
    const fonts::Slot heavy = center::start::heavy_slot(ui_code);
    if (heavy != fonts::slot_count && font_sizes[heavy] && font_mem[heavy]) fonts::expect(heavy);
}

// Après le premier écran rempli : une police de plus par image, puis les sons. Vrai tant qu'il reste quelque chose.
bool startup_rest_done = false;
void load_rest_step() {
    for (unsigned i = 0; i < fonts::slot_count; ++i)
        if (!font_loaded[i]) { load_font(i); return; }
    {   // son : effets de Backup Center et la musique « Néon » (mono 24 kHz, ~1,8 Mo)
        std::size_t px = 720 * 1024;
        std::uint32_t* snd = memory.pixels(px);
        if (!snd) snd = memory.pixels(px = 64 * 1024);
        app::audio::start("/app0/assets", snd, snd ? px * 4 : 0);
        if (ui) ui->reapply_sound();  // réglages du moteur (comme Backup Center : musique non par défaut)
    }
    startup_rest_done = true;
}

// Image « P5IM » (police, logo, PS5) dans l'arène.
Image load_rgba(const char* path, unsigned max_side) {
    Image img;
    const int f = ::open(path, O_RDONLY);
    std::uint32_t hdr[4] = {0, 0, 0, 0};
    if (f >= 0 && ::read(f, hdr, 16) == 16 && hdr[0] == 0x4d493550 && hdr[1] > 0 && hdr[1] <= max_side && hdr[2] > 0 && hdr[2] <= max_side) {
        std::uint32_t* px = memory.pixels(static_cast<std::size_t>(hdr[1]) * hdr[2]);
        const std::size_t bytes = static_cast<std::size_t>(hdr[1]) * hdr[2] * 4;
        std::size_t got = 0;
        while (px && got < bytes) { const ssize_t n = ::read(f, reinterpret_cast<char*>(px) + got, bytes - got); if (n <= 0) break; got += static_cast<std::size_t>(n); }
        if (got == bytes) img = {static_cast<int>(hdr[1]), static_cast<int>(hdr[2]), px};
    }
    if (f >= 0) ::close(f);
    return img;
}

// Lot 61 : temps du démarrage dans le journal (µs depuis le lancement du processus → ms).
bool shown_logged = false, filled_logged = false;
void klog_ms(const char* what) { klog("PS5CENTER start %s ms=%ld\n", what, static_cast<long>(sceKernelGetProcessTime() / 1000)); }


void draw(ps5::demo::Canvas& canvas) noexcept {
    // Démarrage (lot 61) : 0 le logo seul (avant l'atlas de texte et les polices) ; 1 l'atlas, Inter, la langue, le
    // moteur ; 2 la police d'idéogrammes de la langue s'il en faut une ; puis l'appli.
    static int phase = 0;
    if (phase < 3) {
        const fonts::Slot heavy = center::start::heavy_slot(ui_code);
        if (phase == 0) { Surface s(frame); center::draw_splash(s, splash_logo); phase = 1; }
        else if (phase == 1) {
            if (!boot()) { klog("PS5CENTER assets failed used=%s%ld\n", "", static_cast<long>(memory.used())); sceSystemServiceLoadExec("exit", nullptr); }
            klog_ms("boot");
            phase = heavy != fonts::slot_count ? 2 : 3;
        } else { load_font(heavy); klog_ms(fonts::file_names[heavy]); phase = 3; }
        if (phase < 3) { canvas.image({frame, static_cast<std::size_t>(screen_w * screen_h)}); return; }  // le logo reste affiché
        dirty = true;
    }
    const std::uint64_t now = sceKernelGetProcessTime();
    const center::Input in = pad.read(now);
    if (ui->update(in, now / 1000)) dirty = true;
    pad.light(ui->lightbar_wanted());  // 0.6.15 : rien n'est appelé tant que l'état ne change pas
    if (in.quit_progress >= 1000) { pad.light(false); klog("PS5CENTER quit%s%ld\n"); sceSystemServiceLoadExec("exit", nullptr); }
    if (ui->exit_requested()) { pad.light(false); klog("PS5CENTER open Backup Center%s%ld\n"); sceSystemServiceLoadExec("exit", nullptr); }  // l'appli sœur s'ouvre ensuite
    // Le moteur (un seul, le plus récent) : lancé seulement s'il ne répond pas ; la règle est dans center_launch.hpp.
    // Jamais d'arrêt, jamais de mise à jour du moteur depuis PS5 Center.
    const bool up = model->snapshot()->connected;
    if (up && ui->engine() != center::Ui::Engine::starting) ui->set_engine(center::Ui::Engine::starting);
    if (ui->retry_requested()) launcher.retry(now);
    if (launcher.due(now, up)) {
        using center::launch::Result;
        const Result r = launch_engine();
        launcher.done(now, r);
        ui->set_engine(r == Result::missing ? center::Ui::Engine::missing : r == Result::no_loader ? center::Ui::Engine::no_loader
                       : r == Result::disabled ? center::Ui::Engine::disabled : center::Ui::Engine::starting);
        dirty = true;
    }
    if (launcher.gave_up(now, up) && ui->engine() != center::Ui::Engine::failed) { ui->set_engine(center::Ui::Engine::failed); dirty = true; }
    if (dirty) {
        Surface s(frame); ui->draw(s); dirty = false;
        if (!shown_logged) { shown_logged = true; klog_ms("first-frame"); }
        if (!filled_logged && model->snapshot()->consoles_loaded) { filled_logged = true; klog_ms("first-filled-screen"); }
    }
    else if (!startup_rest_done) {  // le premier écran est là (rempli, ou le moteur ne répond pas) : la suite, une part par image
        const auto sn = model->snapshot();
        if (sn->consoles_loaded || sn->too_old() || now > 4000000) { load_rest_step(); dirty = true; }
    }
    canvas.image({frame, static_cast<std::size_t>(screen_w * screen_h)});
}

}  // namespace

int main() {
    klog_ms("process");
    if (!memory.initialize()) { klog("PS5CENTER memory init failed op=%s status=%ld\n", memory.operation(), memory.status()); return 1; }
    frame = memory.pixels(static_cast<std::size_t>(screen_w) * screen_h);
    {   // réserve de l'appli (le tas système est petit) : 32 Mo suffisent ici
        static pbck::UiMemory r32(32u << 20), r16(16u << 20);
        for (pbck::UiMemory* r : {&r32, &r16}) {
            if (!r->initialize()) continue;
            if (app::heap::init(r->pixels(r->capacity() / 4), r->capacity())) break;
        }
    }
    splash_logo = load_rgba("/app0/assets/logo.rgba", 256);
    if (!frame) { klog("PS5CENTER frame memory failed%s%ld\n"); return 2; }
    klog_ms("splash-ready");
    ps5::demo::run_frames(draw, "PS5 Center", [] () noexcept { klog_ms("first-presented"); });
}

// Phase 1 du démarrage (après le logo affiché) : atlas, polices de la langue, catalogue, modèle et interface.
bool boot() {
    static Font font{load_rgba("/app0/assets/font.rgba", 2048)};
    const auto sys = pbck::read_system_language();  // la langue voulue dit quelle police lire tout de suite
    const std::string want = i18n::from_console(sys.status, sys.code);
    ui_code = want;
    load_fallback_fonts();  // avant le catalogue : i18n vérifie que la langue est affichable (center_start.hpp)
    klog_ms("fonts-first");
    i18n::init("/app0/assets/i18n", want);
    if (!font.atlas.valid()) return false;
    static center::Endpoint ep;  // boucle locale : le moteur partagé, sans jeton
    static center::Model m(ep);
    static center::Ui u(m, font);
    // Thème : la dernière valeur connue (copie écrite par Backup Center, seulement lue ici), avant la première image.
    if (FILE* tf = std::fopen("/data/pbc-backup-center/tv-theme", "r")) {
        char id[64] = {0};
        if (std::fgets(id, sizeof id, tf)) { id[std::strcspn(id, "\r\n")] = 0; center::theme::set(id); }
        std::fclose(tf);
    }
    u.set_logo(splash_logo);
    u.set_ps5(load_rgba("/app0/assets/device-ps5.rgba", 256));
    model = &m; ui = &u;  // les sons : après le premier écran (load_rest_step)
    m.start();
    return true;
}
