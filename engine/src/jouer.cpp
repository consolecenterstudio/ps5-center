// PS5 Center 0.4 « Jouer », étape 1 : associer ce moteur à une PS5 par son code PIN (Lecture à distance), pour jouer plus tard
// dans la page web. Le moteur est le client : il parle au port 9295 de la PS5 choisie (cette PS5 ou une de MES PS5, jamais un
// ami), avec le compte choisi de cette PS5-là. Les clés reçues (RegistKey, RP-Key) restent dans remoteplay-hosts.json (0600)
// et dans le coffre ; aucune route ne les rend, aucun journal ne les écrit, le PIN non plus.
// Protocole porté de chiaki-ng (AGPL-3.0), voir rp/rp.hpp. Rien au démarrage, rien sur un tic : seulement sur demande.
#include "engine.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "accounts/accounts.hpp"
#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/notify.hpp"
#include "core/util.hpp"
#include "link/link.hpp"
#include "play/play.hpp"
#include "rp/rp.hpp"
#include "rp/takion.hpp"
#include "vault/vault.hpp"

namespace pbc {

namespace {
Gate rp_pair_gate{"remoteplay-pair"}, rp_accounts_gate{"remoteplay-accounts"}, rp_session_gate{"remoteplay-session"}, play_live_gate{"play-live"}, play_ctrl_gate{"play-ctrl"};

bool write_secret(const std::string& host, const std::string& data) {
    if (!fs::mkdirs(std::string(fs::dirname(host)))) return false;
    const std::string tmp = host + ".part";
    ::unlink(tmp.c_str());
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return false;
    std::size_t done = 0;
    while (done < data.size()) {
        const ssize_t n = ::write(fd, data.data() + done, data.size() - done);
        if (n <= 0) break;
        done += static_cast<std::size_t>(n);
    }
    const bool ok = done == data.size() && ::fsync(fd) == 0;
    ::close(fd);
    if (!ok || ::rename(tmp.c_str(), host.c_str()) != 0) { ::unlink(tmp.c_str()); return false; }
    return true;
}

Json read_hosts(const std::string& file) {
    std::string t;
    Json j;
    if (!fs::read(file, t, 1u << 20) || !Json::parse(t, j)) return Json::array();
    return j["hosts"].is_array() ? j["hosts"] : Json::array();
}

bool save_hosts(const std::string& file, const Json& hosts) {
    Json j = Json::object();
    j.set("format", "pbc-remoteplay-hosts");
    j.set("hosts", hosts);
    return write_secret(file, j.dump(true) + "\n");
}

bool hex8(const std::string& s) { return s.size() == 8 && s.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos; }
}  // namespace

std::string Engine::rp_hosts_file() const { return fs::host(fs::join(dir_, "remoteplay-hosts.json")); }

Json Engine::rp_pair_state() const {
    Json j = Json::object();
    std::lock_guard<std::mutex> l(rp_pair_s_->mu);
    j.set("state", rp_pair_s_->state);  // idle, running, done, failed
    j.set("why", rp_pair_s_->why);
    if (rp_pair_s_->reason) { char b[16]; std::snprintf(b, sizeof b, "0x%08x", rp_pair_s_->reason); j.set("reason", std::string(b)); }
    j.set("instance", rp_pair_s_->instance);
    j.set("console", rp_pair_s_->console);
    j.set("user", rp_pair_s_->user);
    j.set("at", rp_pair_s_->at);
    return j;
}

// Les associations de ce moteur, sans aucune clé : quelle PS5, quel compte, quand.
Json Engine::rp_hosts() const {
    Json out = Json::array();
    std::lock_guard<std::mutex> l(rp_store_->mu);
    const Json all = read_hosts(rp_hosts_file());
    for (const auto& h : all.items()) {
        Json x = Json::object();
        x.set("instance", h["instance"]);
        x.set("here", h["instance"].as_string() == link_id_);
        x.set("console", h["console"]);
        x.set("user_id", h["user_id"]);
        x.set("user", h["user_name"]);
        x.set("at", h["at"]);
        out.push(x);
    }
    return out;
}

bool Engine::rp_forget(const Json& b, std::string& error) {
    const std::string inst = b["instance"].as_string(), user = b["user_id"].as_string();
    std::lock_guard<std::mutex> l(rp_store_->mu);
    const Json all = read_hosts(rp_hosts_file());
    Json keep = Json::array();
    bool found = false;
    for (const auto& h : all.items()) {
        if (h["instance"].as_string() == inst && h["user_id"].as_string() == user) { found = true; continue; }
        keep.push(h);
    }
    if (!found) { error = "association inconnue"; return false; }
    if (!save_hosts(rp_hosts_file(), keep)) { error = "le disque de la console n'a pas pu l'écrire"; return false; }
    log("lecture à distance : association oubliée");
    return true;
}

// {instance ("" : cette PS5), user_id (compte de cette PS5-là), pin (8 chiffres)}. Répond tout de suite ; l'état se lit à part.
bool Engine::rp_pair_start(const Json& b, std::string& error) {
    if (!center_feature("remoteplay")) { error = "jouer à distance est coupé (Dépannage)"; return false; }
    std::string pin = b["pin"].as_string();
    std::string digits;
    for (char c : pin) if (c != ' ' && c != '-') digits += c;
    if (digits.size() != 8 || digits.find_first_not_of("0123456789") != std::string::npos) { error = "le code PIN a 8 chiffres"; return false; }
    // Le compte : son dossier (user_id) ici, ou son nom (une autre PS5 ne donne pas ses dossiers à l'assistant).
    const std::string inst = b["instance"].as_string(), want_id = b["user_id"].as_string(), want_name = b["user"].as_string();
    if (want_id.empty() ? want_name.empty() || want_name.size() > 64 : !hex8(want_id)) { error = "choisissez un compte"; return false; }
    std::string user;
    {
        std::lock_guard<std::mutex> l(rp_pair_s_->mu);
        if (rp_pair_s_->state == "running") { error = "une association est déjà en cours"; return false; }
    }
    // La PS5 visée : celle-ci, ou une de MES PS5 (jumelée, jamais une amie) ; son adresse sur le réseau de la maison.
    std::string ip, console = console_name(), account, user_name;
    const bool here = inst.empty() || inst == link_id_;
    if (here) {
        auto box = std::make_shared<std::vector<accounts::Account>>();
        auto addr = std::make_shared<std::string>();
        if (!run_bounded(rp_accounts_gate, 5000, [box, addr] { *box = accounts::list(); *addr = link::local_ipv4(); })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
        for (const auto& a : *box) if (want_id.empty() ? a.name == want_name : a.user_id == want_id) { account = a.account_id; user_name = a.name; user = a.user_id; }
        ip = *addr;
    } else {
        bool mine = false;
        const Json peers = link() ? link()->peers() : Json::array();  // gardée : jamais une boucle sur un Json temporaire
        for (const auto& p : peers.items())
            if (p["instance"].as_string() == inst && p["paired"].as_bool() && p["scope"].as_string().empty()) {
                mine = true;
                console = p["name"].as_string();
                ip = p["lan_ip"].as_string().empty() ? p["host"].as_string() : p["lan_ip"].as_string();
            }
        if (!mine) { error = "PS5 inconnue ou pas jumelée"; return false; }
        Json out;
        std::string err;
        if (!link()->call(inst, "GET", "/api/v2/accounts", Json(), out, err, 8)) { error = err.empty() ? "autre PS5 injoignable" : err; return false; }
        for (const auto& a : out.items())
            if (want_id.empty() ? a["name"].as_string() == want_name : a["user_id"].as_string() == want_id) { account = a["account_id"].as_string(); user_name = a["name"].as_string(); user = a["user_id"].as_string(); }
    }
    std::uint8_t id[8];
    if (user_name.empty() || !hex8(user)) { error = "compte introuvable sur cette PS5"; return false; }
    if (!rp::account_bytes(account, id)) { error = "ce compte n'est pas activé : activez-le d'abord (PSN ou hors ligne)"; return false; }
    int port = rp::kPort;
#if !defined(PBCK_PS5)
    // Mac (essais) : une fausse PS5 sur 127.0.0.1, au port écrit dans ce fichier.
    std::string t;
    if (!fs::read(fs::host("/data/pbc-test-rp-port"), t, 16)) { error = "PS5 injoignable"; return false; }
    port = std::atoi(t.c_str());
    ip = "127.0.0.1";
#endif
    if (ip.empty()) { error = "adresse de la PS5 inconnue"; return false; }
    const std::uint32_t pin_v = static_cast<std::uint32_t>(std::strtoul(digits.c_str(), nullptr, 10));
    const auto s = rp_pair_s_;
    const auto store = rp_store_;
    const std::string file = rp_hosts_file(), target = here ? link_id_ : inst;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    {
        std::lock_guard<std::mutex> l(s->mu);
        s->state = "running"; s->why.clear(); s->reason = 0; s->instance = target; s->console = console; s->user = user_name; s->at = now;
    }
    log("lecture à distance : association avec %s", console.c_str());
    std::array<std::uint8_t, 8> idv;
    std::memcpy(idv.data(), id, 8);
    const bool started = static_cast<bool>(bounded::start(rp_pair_gate, [s, store, file, target, console, user, user_name, ip, port, pin_v, idv] {
        const rp::Result r = rp::regist(ip, port, pin_v, idv.data());
        bool saved = false;
        if (r.ok) {
            std::lock_guard<std::mutex> l(store->mu);
            const Json all = read_hosts(file);
            Json hosts = Json::array();
            for (const auto& h : all.items()) if (!(h["instance"].as_string() == target && h["user_id"].as_string() == user)) hosts.push(h);
            Json h = Json::object();
            h.set("instance", target);
            h.set("console", console);
            h.set("user_id", user);
            h.set("user_name", user_name);
            h.set("regist_key", r.host.regist_key);
            h.set("rp_key", r.host.rp_key);
            h.set("key_type", static_cast<std::int64_t>(r.host.key_type));
            h.set("mac", r.host.mac);
            h.set("nickname", r.host.nickname);
            h.set("at", static_cast<std::int64_t>(std::time(nullptr)));
            hosts.push(h);
            saved = save_hosts(file, hosts);
        }
        std::lock_guard<std::mutex> l(s->mu);
        s->state = r.ok && saved ? "done" : "failed";
        s->why = r.ok ? (saved ? "" : "disk") : r.why;
        s->reason = r.reason;
        s->at = static_cast<std::int64_t>(std::time(nullptr));
    }));
    if (!started) {
        std::lock_guard<std::mutex> l(s->mu);
        s->state = "failed"; s->why = "busy";
        error = "la console n'a pas répondu à temps : réessayez plus tard";
        return false;
    }
    return true;
}

namespace {
Json read_invites(const std::string& file) {
    std::string t;
    Json j;
    if (!fs::read(file, t, 256u << 10) || !Json::parse(t, j) || !j["invites"].is_array()) return Json::array();
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    Json out = Json::array();
    for (const auto& x : j["invites"].items()) if (x["until"].as_int(0) > now) out.push(x);  // les échues disparaissent
    return out;
}
bool save_invites(const std::string& file, const Json& list) {
    Json j = Json::object();
    j.set("format", "pbc-play-invites");
    j.set("invites", list);
    return write_secret(file, j.dump(true) + "\n");
}
}  // namespace

// ---- Étape 2 (prototype) : le jeu dans la page web (play/play.hpp). Coupé par défaut (« webplay ») ; rien au démarrage. ----
bool Engine::play_start(const Json& b, Json& out, std::string& error) {
    const int play_q = settings().center_play_q;  // lu avant tout verrou (jamais settings() sous un verrou)
    if (!center_feature("webplay")) { error = "jouer dans la page est coupé (Dépannage)"; return false; }
    const bool multipad = center_feature("multipad");  // C29d : les invités 2 à 4 (lu avant tout verrou)
    const std::string inst = b["instance"].as_string().empty() ? link_id_ : b["instance"].as_string();
    bool paired = false;
    {
        std::lock_guard<std::mutex> l(rp_store_->mu);
        const Json all = read_hosts(rp_hosts_file());
        for (const auto& h : all.items()) paired = paired || (h["instance"].as_string() == inst && !h["rp_key"].as_string().empty());
    }
    if (!paired) { error = "associez d'abord PS5 Center à cette PS5 (code PIN)"; return false; }
    std::string ip = link::local_ipv4();
    if (ip.empty()) ip = "127.0.0.1";
    // Lot C : la PS5 à jouer, résolue avant le verrou de la page (ordre des verrous : rp_store_ puis play_mu_).
    Json live_host;
    rp::SessionIn live_in;
    std::string live_err;
    bool live = true;
#if !defined(PBCK_PS5)
    live = !fs::exists(fs::host("/data/pbc-test-play.h264"));  // Mac : la mire posée = pas de session
#endif
    live = live && rp_target(inst, b["user_id"].as_string(), live_host, live_in.ip, live_in.port, live_err);
    live_in.regist_key = live_host["regist_key"].as_string();
    live_in.rp_key = live_host["rp_key"].as_string();
    std::lock_guard<std::mutex> l(play_mu_);
    if (play_ && play_->stopping())  // juste coupé : on attend que son port se ferme (1 s au plus) avant d'en rouvrir un
        for (int i = 0; i < 20 && play_->running(); ++i) ::usleep(50 * 1000);
    if (!play_ || !play_->running() || play_->stopping()) {
        // Le certificat de cette console, pour son adresse ; refait si l'adresse change ou après 300 jours.
        const std::string file = fs::host(fs::join(dir_, "play-tls.json"));
        std::string t, key, der;
        Json c;
        const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
        if (fs::read(file, t, 64u << 10) && Json::parse(t, c) && c["ip"].as_string() == ip && now - c["at"].as_int(0) < 300 * 86400) {
            if (!vault::from_hex(c["key"].as_string(), key) || !vault::from_hex(c["der"].as_string(), der)) key.clear();
        }
        if (key.size() != 32 || der.empty()) {
            if (!play::make_cert(ip, key, der)) { error = "le certificat n'a pas pu être fait"; return false; }
            Json n = Json::object();
            n.set("ip", ip); n.set("at", now); n.set("key", vault::to_hex(key)); n.set("der", vault::to_hex(der));
            (void)write_secret(file, n.dump());
        }
        std::uint16_t port = 52374;
        if (const char* p = std::getenv("PBC_PLAY_PORT")) port = static_cast<std::uint16_t>(std::atoi(p));
        std::string test;
#if !defined(PBCK_PS5)
        test = fs::host("/data/pbc-test-play.h264");  // Mac : la mire, lue à chaque partie si elle existe
#endif
        play_ = std::make_shared<play::Server>(port, key, der, test);
        play_->set_invites(read_invites(play_invites_file()));  // fichier remplacé d'un coup : lu sans verrou (ordre des verrous)
        {   // C29b : le verrou et les appareils bloqués, gardés ; une demande prévient la télé (hors de tout verrou du moteur)
            std::string rt;
            Json room;
            if (fs::read(fs::host(fs::join(dir_, "play-room.json")), rt, 64u << 10) && Json::parse(rt, room)) play_->set_room(room["locked"].as_bool(false), room["blocked"]);
            play_->set_on_request([this](const std::string& name, const std::string& role) {
                notify::send(ui_text(role == "watch" ? "%s demande à regarder" : "%s demande à jouer", name), ui_text("PS5 Center › Jouer à distance : Accepter ou Refuser"));
            });
        }
        std::string e2;
        if (!play_->start(e2)) { play_.reset(); error = "le port du jeu dans la page est occupé"; return false; }
        log("jeu dans la page : port %u ouvert", static_cast<unsigned>(port));
        if (multipad) { play_->set_guests(true); vpad_start(play_); }  // C29d : un fil pour cette session, rien sinon
        // Lot C : la vraie PS5 (sur le Mac : la fausse PS5 des essais, quand la mire n'est pas posée).
        if (live) {
            {
                const rp::SessionIn in = live_in;
                if (play_live_stop_) play_live_stop_->store(true);
                play_live_stop_ = std::make_shared<std::atomic<bool>>(false);
                const std::weak_ptr<play::Server> weak = play_;  // le démarreur vit dans le serveur : jamais un shared_ptr (cycle)
                const auto quit = play_live_stop_;  // « Couper » dans le moteur
                const int stream_port = in.port == rp::kPort ? rp::kStreamPort : in.port + 1;
                // H.265/HDR : la session démarre au premier joueur, avec le codec que son navigateur décode (repli H.264).
                play_->set_starter([weak, quit, in, stream_port](int codec, play::Quality quality) {
                    const auto srv = weak.lock();
                    if (!srv || quit->load()) return;
                    rp::SessionIn in2 = in;
                    in2.codec = codec;
                    in2.height = quality.height; in2.width = quality.height * 16 / 9; in2.fps = quality.fps; in2.kbps = quality.kbps;
                    if (!bounded::start(play_live_gate, [srv, quit, in = in2, stream_port] {
                        const auto stop = std::make_shared<std::atomic<bool>>(false);  // la fin de cette session-ci
                        auto ctrl = std::make_shared<rp::Ctrl>();
                        const rp::SessionResult r = rp::open_session(in, *ctrl);
                        if (!r.ok) { srv->set_issue(r.why); srv->set_ended(); return; }
                        // Le canal de contrôle répond aux battements de cœur pendant toute la partie (fil à part).
                        (void)bounded::start(play_ctrl_gate, [ctrl, stop, quit] {
                            while (!stop->load() && !quit->load()) {
                                std::uint16_t type = 0;
                                std::string p;
                                bool to = false;
                                if (!ctrl->recv(type, p, 500, to)) { if (to) continue; break; }
                                if (type == rp::kCtrlHeartbeatReq && !ctrl->send(rp::kCtrlHeartbeatRep, "")) break;
                            }
                        });
                        rp::Gk local, remote;
                        rp::Sink sink;
                        sink.stop = stop.get();
                        sink.stop2 = quit.get();
                        sink.max_ms = 4 * 3600 * 1000;  // 4 h au plus, puis la page dit « Déconnecté »
                        sink.on_header = [srv](const std::string& h, int, int) { srv->set_live(h); };
                        sink.on_frame = [srv, stop](const std::string& f, bool key) { if (!srv->running()) stop->store(true); else srv->push(f, key); };
                        sink.on_audio_header = [srv](int ch, int rate) { srv->set_audio(ch, rate); };
                        sink.on_audio = [srv](const std::string& o) { srv->push_audio(o); };
                        sink.on_rumble = [srv](int left, int right) { srv->rumble(left, right); };
                        auto seen = std::make_shared<std::uint64_t>(0);
                        sink.pad = [srv, seen](rp::Pad& p) {  // lot D : la manette du joueur de la page
                            play::PadIn in;
                            if (!srv->pad(in, *seen)) return false;
                            p.buttons = in.buttons; p.lx = in.lx; p.ly = in.ly; p.rx = in.rx; p.ry = in.ry; p.l2 = in.l2; p.r2 = in.r2;
                            for (int i = 0; i < 2; ++i) { p.touch[i].id = in.touch[i][0]; p.touch[i].x = in.touch[i][1]; p.touch[i].y = in.touch[i][2]; }
                            if (in.motion) {
                                p.gyro[0] = in.gx / 1000.0f; p.gyro[1] = in.gy / 1000.0f; p.gyro[2] = in.gz / 1000.0f;
                                p.accel[0] = in.ax / 1000.0f; p.accel[1] = in.ay / 1000.0f; p.accel[2] = in.az / 1000.0f;
                                p.orient[0] = in.ox / 10000.0f; p.orient[1] = in.oy / 10000.0f; p.orient[2] = in.oz / 10000.0f; p.orient[3] = in.ow / 10000.0f;
                            }
                            return true;
                        };
                        rp::Quality q;
                        q.width = in.width; q.height = in.height; q.fps = in.fps; q.kbps = in.kbps;
                        const rp::StreamResult t = rp::open_stream(in.ip, stream_port, r.session_id, ctrl->c, local, remote, sink, nullptr, in.codec, q);
                        if (!t.ok) srv->set_issue(t.why);
                        stop->store(true);
                        srv->set_ended();
                    })) srv->set_issue("busy");
                });
            }
        }
    }
    std::string lang = b["lang"].as_string();
    if (lang.size() > 8 || lang.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-") != std::string::npos) lang.clear();
    std::string query = lang.empty() ? std::string() : "lang=" + lang;
    if (play_q != 720) query += (query.empty() ? "" : "&") + std::string("q=") + std::to_string(play_q);  // C29c : la qualité choisie
    const std::string url = "https://" + ip + ":" + std::to_string(play_->port()) + "/play" + (query.empty() ? "" : "?" + query) + "#" + play_->ticket(60, b["role"].as_string() == "watch" ? "watch" : "play");
    out = Json::object();
    out.set("url", url);
    out.set("expires", static_cast<std::int64_t>(60));
    return true;
}

Json Engine::play_state() {
    std::lock_guard<std::mutex> l(play_mu_);
    if (!play_) { Json j = Json::object(); j.set("running", false); return j; }
    return play_->state();
}

void Engine::play_stop() {
    std::lock_guard<std::mutex> l(play_mu_);
    if (play_live_stop_) play_live_stop_->store(true);
    if (play_) play_->stop();
}

std::string Engine::play_invites_file() const { return fs::host(fs::join(dir_, "play-invites.json")); }

bool Engine::play_invite(const Json& b, Json& out, std::string& error) {
    const std::string role = b["role"].as_string();
    const std::int64_t minutes = b["minutes"].as_int(0);
    if (role != "play" && role != "watch") { error = "choisissez : jouer ou regarder"; return false; }
    if (minutes != 15 && minutes != 60 && minutes != 240 && minutes != 1440) { error = "choisissez une durée"; return false; }
    Json started;
    if (!play_start(b, started, error)) return false;  // même contrôle : fonction allumée, PS5 à moi associée ; ouvre le port
    std::lock_guard<std::mutex> l(rp_store_->mu);
    Json list = read_invites(play_invites_file());
    if (list.size() >= 5) { error = "5 invitations au plus : retirez-en une"; return false; }
    unsigned char r[16];
    arc4random_buf(r, sizeof r);
    std::string id;
    for (unsigned char c : r) { char h[3]; std::snprintf(h, sizeof h, "%02x", c); id += h; }
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    // C29b : le code court, à taper dans la page de jeu (« J'ai un code ») : 6 caractères, sans 0/O ni 1/I.
    static constexpr char kCodeChars[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    std::string code;
    for (int tries = 0; tries < 8; ++tries) {
        unsigned char cr[6];
        arc4random_buf(cr, sizeof cr);
        code.clear();
        for (unsigned char c : cr) code += kCodeChars[c % (sizeof kCodeChars - 1)];
        bool taken = false;
        for (const auto& y : list.items()) taken = taken || y["code"].as_string() == code;
        if (!taken) break;
    }
    Json x = Json::object();
    x.set("id", id); x.set("role", role); x.set("until", now + minutes * 60); x.set("created", now); x.set("code", code);
    {
        std::string base = started["url"].as_string();
        base = base.substr(0, base.find('#'));
        x.set("url", base + (base.find('?') == std::string::npos ? "?i=" : "&i=") + id);
    }
    list.push(x);
    if (!save_invites(play_invites_file(), list)) { error = "le disque de la console n'a pas pu l'écrire"; return false; }
    {
        std::lock_guard<std::mutex> pl(play_mu_);
        if (play_) play_->set_invites(list);
    }
    std::string url = started["url"].as_string();
    url = url.substr(0, url.find('#'));
    url += (url.find('?') == std::string::npos ? "?i=" : "&i=") + id;
    out = Json::object();
    out.set("url", url); out.set("id", id); out.set("role", role); out.set("until", now + minutes * 60);
    out.set("code", code); out.set("qr", qr_code(url));  // C29b : le code court et le code QR du lien
    log("jeu dans la page : invitation (%s, %lld min)", role.c_str(), static_cast<long long>(minutes));
    return true;
}

Json Engine::play_invites() {
    Json list;
    { std::lock_guard<std::mutex> l(rp_store_->mu); list = read_invites(play_invites_file()); }
    Json out = Json::array();
    std::lock_guard<std::mutex> pl(play_mu_);
    for (const auto& x : list.items()) {
        Json y = x;
        y.set("uses", play_ ? play_->uses(x["id"].as_string()) : 0);
        out.push(y);
    }
    return out;
}

// ---- C29b : la salle ------------------------------------------------------------------------------------------------
int Engine::play_friends() {
    std::lock_guard<std::mutex> l(play_mu_);
    if (!play_ || !play_->running()) return 0;
    int n = 0;
    const Json room = play_->room();
    for (const auto& p : room["people"].items()) n += p["host"].as_bool() ? 0 : 1;
    return n;
}

Json Engine::play_room() {
    const Json tv = watch_asks_pending();  // C22 : « X veut regarder » depuis la télé d'une autre PS5 (hors du verrou de la page)
    auto with_tv = [&tv](Json r) {
        Json req = r["requests"].is_array() ? r["requests"] : Json::array();
        for (const auto& x : tv.items()) req.push(x);
        r.set("requests", req);
        return r;
    };
    {
        std::lock_guard<std::mutex> l(play_mu_);
        if (play_ && play_->running()) { Json r = with_tv(play_->room()); r.set("pads", vpad_state()); return r; }  // C29d : les manettes des invités
    }
    std::string rt;  // page fermée : le verrou et les bloqués gardés, personne en attente
    Json room, out = Json::object();
    if (!fs::read(fs::host(fs::join(dir_, "play-room.json")), rt, 64u << 10) || !Json::parse(rt, room)) room = Json::object();
    out.set("locked", room["locked"].as_bool(false));
    out.set("requests", Json::array()); out.set("people", Json::array());
    out.set("blocked", room["blocked"].is_array() ? room["blocked"] : Json::array());
    return with_tv(out);
}

bool Engine::play_room_act(const Json& b, std::string& error) {
    const std::string action = b["action"].as_string(), id = b["id"].as_string();
    if (id.rfind("tv-", 0) == 0) {  // C22 : une demande de la télé d'une autre PS5 : accepter, ou tout le reste = refuser
        if (!watch_ask_act(id.substr(3), action == "accept" ? "accept" : "refuse")) { error = "demande inconnue ou déjà répondue"; return false; }
        return true;
    }
    const std::string file = fs::host(fs::join(dir_, "play-room.json"));
    Json saved;
    {
        std::lock_guard<std::mutex> l(play_mu_);
        if (play_ && play_->running()) {
            if (!play_->room_act(action, id, error)) return false;
            saved = play_->room_saved();
        }
    }
    if (saved.is_null()) {  // page fermée : seulement le verrou et les bloqués (gardés)
        std::string rt;
        Json room;
        if (!fs::read(file, rt, 64u << 10) || !Json::parse(rt, room) || !room.is_object()) room = Json::object();
        Json blocked = Json::array();
        bool found = false;
        for (const auto& x : room["blocked"].items()) { if (x["id"].as_string() == id) found = true; else blocked.push(x); }
        if (action == "lock" || action == "unlock") { room.set("locked", action == "lock"); blocked = room["blocked"].is_array() ? room["blocked"] : Json::array(); }
        else if (action == "unblock") { if (!found) { error = "appareil inconnu"; return false; } }
        else { error = "personne en attente : la page de jeu est fermée"; return false; }
        room.set("blocked", blocked);
        saved = room;
    }
    if (action == "lock" || action == "unlock" || action == "block" || action == "unblock") {
        if (!write_secret(file, saved.dump() + "\n")) { error = "le disque de la console n'a pas pu l'écrire"; return false; }
    }
    log("jeu dans la page : salle, %s", action.c_str());  // jamais le nom ni l'empreinte au journal
    return true;
}

bool Engine::play_qr(const std::string& id, Json& out) {
    Json list;
    { std::lock_guard<std::mutex> l(rp_store_->mu); list = read_invites(play_invites_file()); }
    for (const auto& x : list.items()) {
        if (x["id"].as_string() != id || x["url"].as_string().empty()) continue;
        out = Json::object();
        out.set("url", x["url"]); out.set("code", x["code"]); out.set("role", x["role"]); out.set("until", x["until"]);
        out.set("qr", qr_code(x["url"].as_string()));
        return true;
    }
    return false;
}

bool Engine::play_revoke(const Json& b, std::string& error) {
    const std::string id = b["id"].as_string();
    std::lock_guard<std::mutex> l(rp_store_->mu);
    const Json list = read_invites(play_invites_file());
    Json keep = Json::array();
    bool found = false;
    for (const auto& x : list.items()) { if (x["id"].as_string() == id) found = true; else keep.push(x); }
    if (!found) { error = "invitation inconnue"; return false; }
    if (!save_invites(play_invites_file(), keep)) { error = "le disque de la console n'a pas pu l'écrire"; return false; }
    std::lock_guard<std::mutex> pl(play_mu_);
    if (play_) play_->set_invites(keep);
    return true;
}

// ---- Session, lot A : un essai avec une PS5 associée (demande de session, canal de contrôle, identifiant de session),
// puis tout est fermé. Rien de la vidéo encore. Derrière « webplay » (coupé par défaut) ; un seul essai à la fois.
Json Engine::rp_session_state() const {
    Json j = Json::object();
    std::lock_guard<std::mutex> l(rp_test_s_->mu);
    j.set("state", rp_test_s_->state);
    j.set("why", rp_test_s_->why);
    if (rp_test_s_->reason) { char b[16]; std::snprintf(b, sizeof b, "0x%08x", rp_test_s_->reason); j.set("reason", std::string(b)); }
    j.set("server_type", static_cast<std::int64_t>(rp_test_s_->server_type));
    j.set("stream", rp_test_s_->stream);  // lot B : « keys » quand Takion et l'échange de clés ont réussi
    j.set("console", rp_test_s_->console);
    j.set("user", rp_test_s_->user);
    j.set("at", rp_test_s_->at);
    return j;
}

// L'association de ce moteur avec la PS5 `inst` (compte `uid`, ou le premier), et son adresse sur le réseau de la maison.
bool Engine::rp_target(const std::string& inst, const std::string& uid, Json& host, std::string& ip, int& port, std::string& error) {
    {
        std::lock_guard<std::mutex> l(rp_store_->mu);
        const Json all = read_hosts(rp_hosts_file());
        for (const auto& h : all.items())
            if (h["instance"].as_string() == inst && (uid.empty() || h["user_id"].as_string() == uid) && !h["rp_key"].as_string().empty()) { host = h; break; }
    }
    if (!host.is_object()) { error = "associez d'abord PS5 Center à cette PS5 (code PIN)"; return false; }
    port = rp::kPort;
    if (inst == link_id_) ip = link::local_ipv4();
    else {
        const Json peers = link() ? link()->peers() : Json::array();  // gardée : jamais une boucle sur un Json temporaire
        for (const auto& p : peers.items())
            if (p["instance"].as_string() == inst && p["paired"].as_bool() && p["scope"].as_string().empty()) ip = p["lan_ip"].as_string().empty() ? p["host"].as_string() : p["lan_ip"].as_string();
    }
#if !defined(PBCK_PS5)
    std::string t;  // Mac (essais) : la fausse PS5 de l'association, sur 127.0.0.1
    if (!fs::read(fs::host("/data/pbc-test-rp-port"), t, 16)) { error = "PS5 injoignable"; return false; }
    port = std::atoi(t.c_str());
    ip = "127.0.0.1";
#endif
    if (ip.empty()) { error = "adresse de la PS5 inconnue"; return false; }
    return true;
}

// 0.6.15 (vision 24/11, réveil autorisé ; essai à faire avec l'accord du propriétaire) : réveiller une PS5 associée qui est
// en repos. Le message « WAKEUP » du protocole Remote Play (idée du protocole, pas de code repris), envoyé en UDP au port de
// découverte de la PS5 (9302), avec la clé reçue à l'association. Trois envois, 0,2 s d'écart ; rien d'autre n'est touché.
// Coupé par défaut (« wake »).
bool Engine::rp_wake(const Json& b, std::string& error) {
    if (!center_feature("wake")) { error = "réveil à distance coupé (Dépannage) : essai à faire avec l'accord du propriétaire"; return false; }
    const std::string inst = b["instance"].as_string();
    if (inst.empty() || inst == link_id_) { error = "cette PS5 est déjà allumée"; return false; }
    Json host;
    std::string ip;
    int port = 0;
    if (!rp_target(inst, b["user_id"].as_string(), host, ip, port, error)) return false;
    // La clé : 32 chiffres hexadécimaux, eux-mêmes le texte d'un nombre hexadécimal (comme la PS5 l'envoie).
    const std::string hexkey = host["regist_key"].as_string();
    std::string text;
    for (std::size_t i = 0; i + 1 < hexkey.size(); i += 2) {
        const char c = static_cast<char>(std::strtol(hexkey.substr(i, 2).c_str(), nullptr, 16));
        if (!c) break;
        text.push_back(c);
    }
    const unsigned long long cred = std::strtoull(text.c_str(), nullptr, 16);
    if (!cred) { error = "clé d'association illisible : associez de nouveau PS5 Center à cette PS5"; return false; }
    int wport = 9302;
#if !defined(PBCK_PS5)
    std::string t;  // Mac (essais) : le port de la fausse PS5
    if (fs::read(fs::host("/data/pbc-test-wake-port"), t, 16)) wport = std::atoi(t.c_str());
#endif
    char msg[256];
    std::snprintf(msg, sizeof msg, "WAKEUP * HTTP/1.1\nclient-type:vr\nauth-type:R\nmodel:w\napp-type:r\nuser-credential:%llu\ndevice-discovery-protocol-version:00030010\n", cred);
    const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { error = "réveil impossible : pas de réseau"; return false; }
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(static_cast<std::uint16_t>(wport));
    if (::inet_pton(AF_INET, ip.c_str(), &to.sin_addr) != 1) { ::close(fd); error = "adresse de la PS5 inconnue"; return false; }
    int sent = 0;
    for (int i = 0; i < 3; ++i) {
        if (::sendto(fd, msg, std::strlen(msg), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to) > 0) ++sent;
        if (i < 2) ::usleep(200 * 1000);
    }
    ::close(fd);
    log("réveil : %s (%s) %d/3 envoi(s)", inst.c_str(), ip.c_str(), sent);
    if (!sent) { error = "réveil impossible : la PS5 n'est pas joignable sur le réseau"; return false; }
    return true;
}

bool Engine::rp_session_test(const Json& b, std::string& error) {
    if (!center_feature("webplay")) { error = "jouer dans la page est coupé (Dépannage)"; return false; }
    const std::string inst = b["instance"].as_string().empty() ? link_id_ : b["instance"].as_string(), uid = b["user_id"].as_string();
    Json host;
    rp::SessionIn in;
    if (!rp_target(inst, uid, host, in.ip, in.port, error)) return false;
    {
        std::lock_guard<std::mutex> l(rp_test_s_->mu);
        if (rp_test_s_->state == "running") { error = "un essai de session est déjà en cours"; return false; }
    }
    in.regist_key = host["regist_key"].as_string();
    in.rp_key = host["rp_key"].as_string();
    const auto s = rp_test_s_;
    {
        std::lock_guard<std::mutex> l(s->mu);
        s->state = "running"; s->why.clear(); s->reason = 0; s->server_type = -1; s->stream.clear(); s->console = host["console"].as_string(); s->user = host["user_name"].as_string();
        s->at = static_cast<std::int64_t>(std::time(nullptr));
    }
    log("lecture à distance : essai de session avec %s", host["console"].as_string().c_str());
    const int stream_port = in.port == rp::kPort ? rp::kStreamPort : in.port + 1;  // Mac : la fausse PS5 juste au-dessus
    const bool started = static_cast<bool>(bounded::start(rp_session_gate, [s, in, stream_port] {
        rp::Ctrl ctrl;
        const rp::SessionResult r = rp::open_session(in, ctrl);
        std::string stream;
        if (r.ok) {  // lot B : Takion, BIG/BANG, clés ECDH ; le canal de contrôle reste ouvert pendant ce temps
            rp::Gk local, remote;
            const rp::StreamResult t = rp::open_stream(in.ip, stream_port, r.session_id, ctrl.c, local, remote);
            stream = t.ok ? "keys" : t.why;
        }
        if (r.ok) {  // tenir le canal 3 s (battements de cœur), pour voir que la PS5 le garde ouvert
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (std::chrono::steady_clock::now() < end) {
                std::uint16_t type = 0;
                std::string p;
                bool to = false;
                if (!ctrl.recv(type, p, 500, to)) { if (to) continue; break; }
                if (type == rp::kCtrlHeartbeatReq && !ctrl.send(rp::kCtrlHeartbeatRep, "")) break;
            }
        }
        ctrl.close();
        std::lock_guard<std::mutex> l(s->mu);
        s->state = r.ok ? "done" : "failed";
        s->why = r.why;
        s->reason = r.reason;
        s->server_type = r.server_type;
        s->stream = stream;
        s->at = static_cast<std::int64_t>(std::time(nullptr));
    }));
    if (!started) { std::lock_guard<std::mutex> l(s->mu); s->state = "failed"; s->why = "busy"; error = "la console n'a pas répondu à temps : réessayez plus tard"; return false; }
    return true;
}

}  // namespace pbc
