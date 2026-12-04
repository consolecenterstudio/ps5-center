// C22, étape 1 : regarder une autre PS5 depuis la télé, SANS décodeur. Deux côtés :
// - la PS5 regardée (B) : une demande « X veut regarder » (POST /watch/ask, d'une PS5 jumelée), montrée dans sa salle (Jouer à
//   distance › Accepter ou Refuser, télé et web) et en notification ; personne n'est regardé sans le savoir ;
// - la PS5 qui regarde (A) : la demande, l'attente de la réponse (30 s), puis la session de jeu dans la page vers B, ouverte
//   comme pour la page web, et un client spectateur du moteur lui-même qui COMPTE les images (il ne les décode pas : C29e).
// L'appli télé lit l'état (GET /watch) tant que son écran « Regarder » est ouvert. Coupé par défaut (Dépannage, « tvwatch ») ;
// rien au démarrage du moteur ni dans sa boucle ; chaque attente est bornée, et « Arrêter » ferme tout.
#include "engine.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <ctime>
#include <thread>

extern "C" {
#include "bearssl.h"
}

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/notify.hpp"
#include "core/tls.hpp"
#include "core/util.hpp"
#include "link/link.hpp"
#include "play/play.hpp"
#include "vault/vault.hpp"

namespace pbc {

namespace {
std::int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
constexpr std::int64_t kAskLife = 60;  // une demande vit 60 s
Gate watch_note_gate{"watch-notify"};

// N2 : après « Arrêter », la session ouverte pour regarder se ferme tout de suite si personne d'autre n'y est (sinon : la
// fermeture habituelle du serveur, 2 min sans personne). Attente bornée : 2 s, dans le fil de l'appelant.
}  // namespace

void Engine::watch_close_if_alone(const std::shared_ptr<WatchState>& w, const std::shared_ptr<std::atomic<bool>>& stop) {
    for (int i = 0; i < 20; ++i) {
        ::usleep(100 * 1000);
        { std::lock_guard<std::mutex> l(w->mu); if (w->stop != stop) return; }  // une nouvelle demande a pris la suite
        const Json s = play_state();
        if (!s["running"].as_bool(false)) return;
        if (s["clients"].as_int(0) == 0 && s["watchers"].as_int(0) == 0) { play_stop(); log("regarder : session fermée après « Arrêter »"); return; }
    }
}

namespace {
}  // namespace

// ---- La PS5 regardée ----------------------------------------------------------------------------------------------
bool Engine::watch_ask(const Json& b, Json& out, std::string& error) {
    std::string from = b["from"].as_string();
    if (from.size() > 64) { std::size_t n = 64; while (n > 0 && (static_cast<unsigned char>(from[n]) & 0xC0) == 0x80) --n; from.resize(n); }  // jamais au milieu d'un caractère
    if (from.empty()) from = "PS5";
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    std::lock_guard<std::mutex> l(watch_asks_->mu);
    Json keep = Json::array();
    int pending = 0;
    for (const auto& a : watch_asks_->list.items()) {
        if (now - a["at"].as_int(0) > kAskLife) continue;
        pending += a["state"].as_string() == "pending" ? 1 : 0;
        keep.push(a);
    }
    if (pending >= 3) { error = "trop de demandes en attente : réessayez plus tard"; return false; }
    Json a = Json::object();
    const std::string id = random_id(6);
    a.set("id", id); a.set("name", from); a.set("at", now); a.set("state", "pending");
    keep.push(a);
    watch_asks_->list = keep;
    out = Json::object();
    out.set("id", id);
    const std::string msg = ui_text("%s veut regarder", from), sub = ui_text("PS5 Center › Jouer à distance : Accepter ou Refuser");
    (void)bounded::start(watch_note_gate, [msg, sub] { notify::send(msg, sub); });  // jamais attendu
    log("regarder : demande de %s", from.c_str());
    return true;
}

Json Engine::watch_ask_state(const std::string& id) {
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    std::lock_guard<std::mutex> l(watch_asks_->mu);
    Json out = Json::object();
    out.set("state", "unknown");
    for (const auto& a : watch_asks_->list.items())
        if (a["id"].as_string() == id) out.set("state", now - a["at"].as_int(0) > kAskLife && a["state"].as_string() == "pending" ? std::string("expired") : a["state"].as_string());
    return out;
}

// Les demandes en attente, pour la salle (requests, id « tv-… »).
Json Engine::watch_asks_pending() {
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    std::lock_guard<std::mutex> l(watch_asks_->mu);
    Json out = Json::array();
    for (const auto& a : watch_asks_->list.items()) {
        if (a["state"].as_string() != "pending" || now - a["at"].as_int(0) > kAskLife) continue;
        Json r = Json::object();
        r.set("id", "tv-" + a["id"].as_string()); r.set("name", a["name"]); r.set("role", "watch"); r.set("at", a["at"]); r.set("tv", true);
        out.push(r);
    }
    return out;
}

bool Engine::watch_ask_act(const std::string& id, const std::string& action) {  // id sans « tv- » ; accept | refuse
    std::lock_guard<std::mutex> l(watch_asks_->mu);
    Json list = watch_asks_->list, keep = Json::array();
    bool found = false;
    for (const auto& a : list.items()) {
        Json x = a;
        if (a["id"].as_string() == id && a["state"].as_string() == "pending") { x.set("state", action == "accept" ? "accepted" : "refused"); found = true; }
        keep.push(x);
    }
    watch_asks_->list = keep;
    return found;
}

// ---- La PS5 qui regarde -------------------------------------------------------------------------------------------
bool Engine::watch_page(Json& out, std::string& error) {
    std::string st;
    { const auto w = watch_; std::lock_guard<std::mutex> l(w->mu); st = w->state; }
    if (st != "live" && st != "ready") { error = "pas encore en direct"; return false; }
    // C29e : l'empreinte (SHA-256) du certificat de notre serveur de jeu : l'appli télé ne parle qu'à lui (épinglé).
    std::string fp;
    {
        std::string t, der;
        Json c;
        if (fs::read(fs::host(fs::join(dir_, "play-tls.json")), t, 64u << 10) && Json::parse(t, c) && vault::from_hex(c["der"].as_string(), der) && !der.empty()) {
            br_sha256_context h;
            br_sha256_init(&h);
            br_sha256_update(&h, der.data(), der.size());
            unsigned char d[32];
            br_sha256_out(&h, d);
            fp = vault::to_hex(std::string(reinterpret_cast<const char*>(d), sizeof d));
        }
    }
    std::string ip = link::local_ipv4();
    if (ip.empty()) ip = "127.0.0.1";
    std::lock_guard<std::mutex> l(play_mu_);
    if (!play_ || !play_->running()) { error = "pas encore en direct"; return false; }
    out = Json::object();
    const std::string ticket = play_->ticket(60, "watch");
    out.set("url", "https://" + ip + ":" + std::to_string(play_->port()) + "/play#" + ticket);
    out.set("port", static_cast<std::int64_t>(play_->port())); out.set("ticket", ticket); out.set("fp", fp);  // C29e : l'appli télé
    return true;
}

Json Engine::watch_state() {
    const auto w = watch_;
    std::lock_guard<std::mutex> l(w->mu);
    Json j = Json::object();
    std::string st = w->state;
    if (st == "live" && w->last_frame && now_ms() - w->last_frame > 2000) st = "slow";  // plus d'image depuis 2 s
    j.set("state", st);
    j.set("reason", w->reason);
    j.set("instance", w->instance);
    j.set("name", w->name);
    j.set("frames", w->frames);
    j.set("since", w->since);
    j.set("q", static_cast<std::int64_t>(w->q));
    j.set("tv", w->tv);
    return j;
}

void Engine::watch_stop() {
    const auto w = watch_;
    std::shared_ptr<std::atomic<bool>> stop;
    int fd = -1;
    bool tv_opened = false;
    {
        std::lock_guard<std::mutex> l(w->mu);
        stop = w->stop;
        fd = w->fd;
        tv_opened = w->opened;  // la session ouverte pour regarder (télé ou client du moteur, en cours ou déjà fini)
        w->state = "idle"; w->reason.clear(); w->frames = 0; w->fd = -1; w->opened = false;
    }
    if (stop) stop->store(true);
    if (fd >= 0) ::shutdown(fd, SHUT_RDWR);  // le client se réveille et se ferme
    // N2 : la session ouverte pour regarder se ferme ici, dans un fil à part, borné (aussi quand le client s'est déjà arrêté
    // seul : fin de partie, liaison perdue).
    if (tv_opened && stop) std::thread([this, w, stop] { watch_close_if_alone(w, stop); }).detach();
}

bool Engine::watch_start(const Json& b, std::string& error) {
    if (!center_feature("tvwatch")) { error = "regarder depuis la télé : essai à faire (Dépannage)"; return false; }
    const std::string inst = b["instance"].as_string();
    const int q = b["q"].as_int(720) == 1080 ? 1080 : b["q"].as_int(720) == 540 ? 540 : 720;
    const bool tv = b["client"].as_string() == "tv";  // C29e : l'appli télé reçoit les images elle-même (pas de client ici)
    if (!link()) { error = "liaison indisponible"; return false; }
    std::string name;
    bool online = false;
    const Json peers = link()->peers();
    for (const auto& p : peers.items())
        if (p["instance"].as_string() == inst && p["paired"].as_bool()) { name = p["name"].as_string(); online = p["online"].as_bool(); }
    if (name.empty()) { error = "PS5 inconnue ou pas jumelée"; return false; }
    if (!online) { error = "autre PS5 injoignable"; return false; }
    watch_stop();  // une seule à la fois
    Json ask = Json::object(), got;
    ask.set("from", console_name());
    std::string err;
    if (!link()->call(inst, "POST", "/api/v2/watch/ask", ask, got, err, 8) || got["id"].as_string().empty()) {
        if (err.empty() || err.find("404") != std::string::npos) err = "PS5 Center à mettre à jour là-bas";
        error = err;
        return false;
    }
    const auto w = watch_;
    const auto stop = std::make_shared<std::atomic<bool>>(false);
    {
        std::lock_guard<std::mutex> l(w->mu);
        w->state = "waiting"; w->reason.clear(); w->instance = inst; w->name = name; w->frames = 0; w->last_frame = 0;
        w->since = static_cast<std::int64_t>(std::time(nullptr)); w->q = q; w->stop = stop; w->fd = -1; w->tv = tv; w->opened = false;
    }
    const std::string ask_id = got["id"].as_string();
    // Un fil à part, borné : la réponse (30 s), la session, le client spectateur ; « Arrêter » le ferme à tout moment.
    std::thread([this, w, stop, inst, name, ask_id, q, tv] {
        auto set = [&](const char* st, const std::string& why) { std::lock_guard<std::mutex> l(w->mu); if (!stop->load()) { w->state = st; w->reason = why; } };
        // 1. La réponse du joueur regardé.
        std::string answer;
        for (int i = 0; i < 30 && !stop->load(); ++i) {
            Json r;
            std::string e;
            if (link() && link()->call(inst, "GET", "/api/v2/watch/ask?id=" + ask_id, Json::object(), r, e, 5)) answer = r["state"].as_string();
            if (answer == "accepted" || answer == "refused" || answer == "expired") break;
            for (int k = 0; k < 10 && !stop->load(); ++k) ::usleep(100 * 1000);
        }
        if (stop->load()) return;
        if (answer == "refused") { set("refused", ui_text("%s a refusé", name)); return; }
        if (answer != "accepted") { set("refused", ui_text("Pas de réponse : réessayez plus tard")); return; }
        // 2. La session de jeu dans la page vers cette PS5, comme pour la page web, puis un ticket de spectateur.
        set("connecting", "");
        Json body = Json::object(), started;
        body.set("instance", inst);
        std::string e;
        bool was_running = false;  // N2 : une session déjà ouverte (la page web) n'est jamais fermée par « Arrêter »
        { std::lock_guard<std::mutex> l(play_mu_); was_running = play_ && play_->running(); }
        if (!play_start(body, started, e)) { set("refused", e); return; }
        { std::lock_guard<std::mutex> l(w->mu); if (!stop->load()) w->opened = !was_running; }
        if (tv) {  // C29e : prête ; la télé demande son ticket (/watch/page) et reçoit les images elle-même
            std::lock_guard<std::mutex> l(w->mu);
            if (!stop->load()) { w->state = "ready"; w->reason.clear(); }
            return;
        }
        std::string ticket;
        std::uint16_t port = 0;
        {
            std::lock_guard<std::mutex> l(play_mu_);
            if (play_ && play_->running()) { ticket = play_->ticket(60, "watch"); port = play_->port(); }
        }
        if (ticket.empty() || !port) { set("refused", ui_text("La liaison est perdue")); return; }
        // 3. Le client spectateur : TLS vers notre propre port (certificat de cette console, auto-signé), WebSocket, images
        // comptées (jamais décodées ici).
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) { set("refused", ui_text("La liaison est perdue")); return; }
        sockaddr_in a{};
        a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        timeval tv{5, 0};
        ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        if (::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) { ::close(fd); set("refused", ui_text("La liaison est perdue")); return; }
        { std::lock_guard<std::mutex> l(w->mu); if (stop->load()) { ::close(fd); return; } w->fd = fd; }
        // Le gardien : plus d'image depuis 15 s (ou « Arrêter ») : la socket se ferme et le client s'arrête.
        const auto lost = std::make_shared<std::atomic<bool>>(false);
        std::thread([w, stop, fd, lost] {
            const std::int64_t t0 = now_ms();
            while (!stop->load()) {
                ::usleep(250 * 1000);
                std::int64_t last;
                { std::lock_guard<std::mutex> l(w->mu); last = w->last_frame ? w->last_frame : t0; if (w->fd != fd) return; }
                if (now_ms() - last > 15000) { lost->store(true); ::shutdown(fd, SHUT_RDWR); return; }
            }
        }).detach();
        std::string terr;
        tls::Options opt;
        opt.verify = false;
        tls::Session* ts = tls::open(fd, "127.0.0.1", terr, opt);
        bool ok = ts != nullptr;
        if (ok) {
            const std::string req = "GET /play/ws?t=" + ticket + "&q=" + std::to_string(q) + " HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " +
                                    "cGJjLXdhdGNoLWtleS0xMg==\r\nSec-WebSocket-Version: 13\r\n\r\n";
            ok = tls::write_all(ts, req.data(), req.size());
        }
        std::string buf;
        char chunk[65536];
        auto need = [&](std::size_t n) {  // lit jusqu'à avoir n octets ; faux : fin ou erreur
            while (buf.size() < n) { const ssize_t r = tls::read(ts, chunk, sizeof chunk); if (r <= 0) return false; buf.append(chunk, static_cast<std::size_t>(r)); }
            return true;
        };
        if (ok) {  // la réponse 101
            ok = false;
            while (!stop->load()) {
                const auto end = buf.find("\r\n\r\n");
                if (end != std::string::npos) { ok = buf.rfind("HTTP/1.1 101", 0) == 0; buf.erase(0, end + 4); break; }
                const ssize_t r = tls::read(ts, chunk, sizeof chunk);
                if (r <= 0) break;
                buf.append(chunk, static_cast<std::size_t>(r));
            }
        }
        if (ok) set("live", "");
        // 1/12 : le serveur de jeu ferme un client muet depuis 15 s (« plus rien du navigateur ») : comme la page, un ping
        // toutes les 5 s (trame masquée), envoyé dans ce fil entre deux lectures, jamais d'un autre fil (une session TLS).
        std::int64_t pinged = 0;
        auto ping = [&] {
            const std::string p = "{\"ping\":" + std::to_string(now_ms()) + "}";
            unsigned char mk[4];
            arc4random_buf(mk, sizeof mk);
            std::string f;
            f += static_cast<char>(0x81);
            f += static_cast<char>(0x80 | p.size());
            f.append(reinterpret_cast<const char*>(mk), 4);
            for (std::size_t i = 0; i < p.size(); ++i) f += static_cast<char>(p[i] ^ mk[i % 4]);
            return tls::write_all(ts, f.data(), f.size());
        };
        bool full = false;
        while (ok && !stop->load()) {
            if (now_ms() - pinged >= 5000) { if (!ping()) break; pinged = now_ms(); }
            if (!need(2)) break;
            const int op = static_cast<unsigned char>(buf[0]) & 0x0f;
            std::uint64_t n = static_cast<unsigned char>(buf[1]) & 0x7f;
            std::size_t hl = 2;
            if (n == 126) { if (!need(4)) break; n = (static_cast<unsigned char>(buf[2]) << 8) | static_cast<unsigned char>(buf[3]); hl = 4; }
            else if (n == 127) { if (!need(10)) break; n = 0; for (int i = 0; i < 8; ++i) n = (n << 8) | static_cast<unsigned char>(buf[2 + i]); hl = 10; }
            if (n > (32u << 20)) break;  // jamais si gros
            if (!need(hl + n)) break;
            if (op == 8) break;  // fin
            if (op == 2 && n >= 1 && (buf[hl] == '\0' || buf[hl] == '\1')) {  // une image (1er octet : clé ou non) ; le son (2) ignoré
                std::lock_guard<std::mutex> l(w->mu);
                ++w->frames;
                w->last_frame = now_ms();
            }
            if (op == 1 && buf.substr(hl, n).find("no_session") != std::string::npos) break;  // pas de session là-bas
            if (op == 1 && buf.substr(hl, n).find("\"error\":\"full\"") != std::string::npos) { full = true; break; }  // 1/12 : déjà 4 spectateurs
            buf.erase(0, hl + n);
        }
        if (ts) tls::abort(ts);
        {
            std::lock_guard<std::mutex> l(w->mu);
            if (w->fd == fd) w->fd = -1;
            // 1/12 : déjà 4 spectateurs : refusé, avec la raison ; plus d'image depuis 15 s : la liaison, pas la partie.
            if (!stop->load() && full) { w->state = "refused"; w->reason = ui_text("Déjà 4 spectateurs : réessayez plus tard."); }
            else if (!stop->load()) {  // fermée juste après une image : la partie ; plus d'image depuis 5 s (ou le gardien) : la liaison
                const bool stale = lost->load() || !w->last_frame || now_ms() - w->last_frame > 5000;
                w->state = "ended"; w->reason = w->frames && !stale ? ui_text("La partie est finie sur %s", name) : ui_text("La liaison est perdue");
            }
        }
        ::close(fd);
        // N2 : après « Arrêter », la session ouverte pour regarder se ferme tout de suite si personne d'autre n'y est
        // (sinon : la fermeture habituelle du serveur, 2 min sans personne). Attente bornée : 2 s, dans ce fil.
        // N2 : « Arrêter » (watch_stop) ferme la session ouverte pour regarder, ce fil fini ou non.
    }).detach();
    log("regarder : demande envoyée à %s", name.c_str());
    return true;
}

}  // namespace pbc
