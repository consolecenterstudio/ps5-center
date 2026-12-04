// Jeu dans la page web (prototype) : voir play.hpp. https par BearSSL (déjà dans le moteur), WebSocket écrit ici.
#include "play/play.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <map>
#include <thread>
#include <vector>

#include "bearssl.h"
#include "core/fs.hpp"
#include "core/util.hpp"
#include "http/web_assets.hpp"

namespace pbc::play {

namespace {
using Clock = std::chrono::steady_clock;

// ---- DER (juste ce qu'il faut pour un certificat) ----
std::string der_len(std::size_t n) {
    if (n < 0x80) return std::string(1, static_cast<char>(n));
    std::string b;
    while (n) { b.insert(b.begin(), static_cast<char>(n & 0xff)); n >>= 8; }
    return std::string(1, static_cast<char>(0x80 | b.size())) + b;
}
std::string tlv(unsigned char tag, const std::string& v) { return std::string(1, static_cast<char>(tag)) + der_len(v.size()) + v; }
std::string seq(const std::string& v) { return tlv(0x30, v); }
std::string oid(std::initializer_list<unsigned char> b) { return tlv(0x06, std::string(b.begin(), b.end())); }
std::string name_cn(const std::string& cn) { return seq(tlv(0x31, seq(oid({0x55, 0x04, 0x03}) + tlv(0x0c, cn)))); }
std::string utc(std::time_t t) {
    std::tm g{};
    ::gmtime_r(&t, &g);
    char b[16];
    std::snprintf(b, sizeof b, "%02d%02d%02d%02d%02d%02dZ", g.tm_year % 100, g.tm_mon + 1, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec);
    return tlv(0x17, b);
}

struct Rng {
    br_hmac_drbg_context d;
    bool ok = false;
    Rng() {
        unsigned char seed[32];
        arc4random_buf(seed, sizeof seed);
        br_hmac_drbg_init(&d, &br_sha256_vtable, seed, sizeof seed);
        ok = true;
    }
};

std::string b64(const unsigned char* p, std::size_t n) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (std::size_t i = 0; i < n; i += 3) {
        const unsigned v = (p[i] << 16) | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
        o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63];
        o += i + 1 < n ? t[(v >> 6) & 63] : '='; o += i + 2 < n ? t[v & 63] : '=';
    }
    return o;
}

// Annex B → unités d'accès : une nouvelle commence à chaque SPS (type 7).
std::vector<std::string> split_units(const std::string& s) {
    std::vector<std::string> out;
    std::size_t start = 0;
    for (std::size_t i = 4; i + 4 < s.size(); ++i)
        if (s[i] == 0 && s[i + 1] == 0 && s[i + 2] == 0 && s[i + 3] == 1 && (s[i + 4] & 0x1f) == 7) { out.push_back(s.substr(start, i - start)); start = i; }
    if (start < s.size()) out.push_back(s.substr(start));
    return out;
}
}  // namespace

bool make_cert(const std::string& ip, std::string& key32, std::string& der) {
    Rng rng;
    const br_ec_impl* ec = br_ec_get_default();
    unsigned char kbuf[BR_EC_KBUF_PRIV_MAX_SIZE], pbuf[BR_EC_KBUF_PUB_MAX_SIZE];
    br_ec_private_key sk;
    if (br_ec_keygen(&rng.d.vtable, ec, &sk, kbuf, BR_EC_secp256r1) != 32) return false;
    br_ec_public_key pk;
    if (br_ec_compute_pub(ec, &pk, pbuf, &sk) != 65) return false;
    // Entier DER minimal et positif : premier octet entre 0x40 et 0x7f (jamais un 0x00 de tête inutile, que les
    // navigateurs et OpenSSL refusent une fois sur deux).
    unsigned char serial[8];
    arc4random_buf(serial, 8);
    serial[0] = static_cast<unsigned char>((serial[0] & 0x3f) | 0x40);
    const std::string alg = seq(oid({0x2a, 0x86, 0x48, 0xce, 0x3d, 0x04, 0x03, 0x02}));  // ecdsa-with-SHA256
    const std::string spki = seq(seq(oid({0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02, 0x01}) + oid({0x2a, 0x86, 0x48, 0xce, 0x3d, 0x03, 0x01, 0x07})) + tlv(0x03, std::string(1, '\0') + std::string(reinterpret_cast<char*>(pk.q), pk.qlen)));
    std::string san;
    in_addr a{};
    if (::inet_pton(AF_INET, ip.c_str(), &a) == 1) san = tlv(0x87, std::string(reinterpret_cast<char*>(&a), 4));
    const std::time_t now = std::time(nullptr);
    std::string ext = seq(oid({0x55, 0x1d, 0x13}) + tlv(0x04, seq("")));  // basicConstraints : pas une autorité
    if (!san.empty()) ext += seq(oid({0x55, 0x1d, 0x11}) + tlv(0x04, seq(san)));
    const std::string tbs = seq(tlv(0xa0, tlv(0x02, std::string(1, '\x02'))) + tlv(0x02, std::string(reinterpret_cast<char*>(serial), 8)) + alg + name_cn("PS5 Center") +
                                seq(utc(now - 86400) + utc(now + 365 * 86400)) + name_cn("PS5 Center") + spki + tlv(0xa3, seq(ext)));
    unsigned char hash[32], sig[80];
    br_sha256_context h;
    br_sha256_init(&h);
    br_sha256_update(&h, tbs.data(), tbs.size());
    br_sha256_out(&h, hash);
    const std::size_t sl = br_ecdsa_i31_sign_asn1(ec, &br_sha256_vtable, hash, &sk, sig);
    if (!sl) return false;
    der = seq(tbs + alg + tlv(0x03, std::string(1, '\0') + std::string(reinterpret_cast<char*>(sig), sl)));
    key32.assign(reinterpret_cast<char*>(sk.x), sk.xlen);
    std::memset(kbuf, 0, sizeof kbuf);
    return true;
}

struct Server::Shared {
    std::uint16_t port = 0;
    std::string key, der, test_file;
    std::atomic<bool> quit{false}, up{false};
    std::atomic<int> conns{0}, players{0}, watchers{0}, guests{0};  // C29d : guests, les invités 2 à 4 qui jouent
    int lfd = -1;
    struct Ticket { Clock::time_point until; std::string role, invite, name, who; };
    // Étape 3 : les invitations (lien réutilisable jusqu'à son heure de fin, retirable) ; heure murale, gardées par le moteur.
    struct Invite { std::string role; std::int64_t until = 0, uses = 0; };
    std::map<std::string, Invite> invites;  // sous mu
    // C29b : la salle (sous mu). Demande : 0 attend, 1 acceptée (ticket donné une fois), 2 refusée ; gardée 3 min.
    struct Request { std::string name, role, invite, who, ticket; std::int64_t at = 0; int state = 0; };
    std::map<std::string, Request> requests;
    std::map<std::string, std::string> codes;  // code court → invitation
    struct Blocked { std::string name; std::int64_t at = 0; };
    std::map<std::string, Blocked> blocked;    // empreinte de l'appareil → son nom
    bool locked = false;
    int bad_codes = 0;
    std::int64_t codes_shut = 0;               // 5 codes faux : plus de code jusqu'à cette heure (10 min)
    struct Live { std::string name, role, who; std::shared_ptr<std::atomic<bool>> stop; int slot = 0; };  // slot : C29d, 2…4
    std::map<std::string, Live> people;        // qui est connecté (joueur, spectateurs)
    std::function<void(const std::string&, const std::string&)> on_request;
    mutable std::mutex mu;  // tickets, last
    std::map<std::string, Ticket> tickets;
    Clock::time_point last = Clock::now();
    // Les images : un seul fil les produit, chaque joueur ou spectateur envoie la dernière (jamais une file qui grossit).
    std::mutex fmu;
    std::condition_variable fcv;
    std::string frame;
    std::uint64_t seq = 0;
    bool producing = false, frame_key = true;
    // Lot C : la vraie PS5 (session Takion du moteur) pousse ses images ici ; `header` : SPS/PPS donnés par STREAMINFO.
    std::deque<std::pair<std::uint64_t, std::string>> audio;  // le son : une file courte (64 trames, ~1 s), pas la dernière seule
    std::uint64_t aseq = 0, rseq = 0;
    int achannels = 0, arate = 0, rleft = 0, rright = 0;
    bool live = false, live_wait = false;  // live_wait : la session démarre (la page attend 15 s au plus)
    std::string header, codec = "avc1.42C01E";
    std::function<void(int, Quality)> starter;  // sous fmu
    mutable Stats st;
    mutable std::mutex pmu;  // la manette du joueur
    PadIn pad;
    std::uint64_t pad_seq = 0;
    bool guests_on = false;              // C29d (sous pmu) : l'essai « multipad »
    std::map<int, GuestPad> gslots;      // C29d (sous pmu) : places 2…4
};

namespace {
std::int64_t mono_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}  // namespace

namespace {
// L'empreinte d'un appareil : son adresse passée au SHA-256 avec la clé de ce serveur (gardée 300 jours : un appareil
// bloqué le reste après un redémarrage) ; l'adresse elle-même n'est jamais gardée ni montrée.
std::string fingerprint(const std::string& key, const std::string& ip) {
    br_sha256_context h;
    br_sha256_init(&h);
    br_sha256_update(&h, key.data(), key.size());
    br_sha256_update(&h, ip.data(), ip.size());
    unsigned char d[32];
    br_sha256_out(&h, d);
    std::string out;
    for (int i = 0; i < 8; ++i) { char b[3]; std::snprintf(b, sizeof b, "%02x", d[i]); out += b; }
    return out;
}
std::string random_hex(int bytes) {
    unsigned char r[32];
    arc4random_buf(r, static_cast<std::size_t>(bytes));
    std::string t;
    for (int i = 0; i < bytes; ++i) { char b[3]; std::snprintf(b, sizeof b, "%02x", r[i]); t += b; }
    return t;
}
// Un paramètre de l'adresse, décodé (%XX, +) ; borné.
std::string param(const std::string& query, const char* k, std::size_t max) {
    const std::string key = std::string(k) + "=";
    for (std::size_t p = 0; p < query.size();) {
        const std::size_t e = std::min(query.find('&', p), query.size());
        if (query.compare(p, key.size(), key) == 0) {
            std::string out;
            for (std::size_t i = p + key.size(); i < e && out.size() < max; ++i) {
                if (query[i] == '+') out += ' ';
                else if (query[i] == '%' && i + 2 < e) { out += static_cast<char>(std::strtol(query.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; }
                else out += query[i];
            }
            return out;
        }
        p = e + 1;
    }
    return {};
}
// Le nom qu'une personne donne : lettres, chiffres, espaces et ponctuation simple ; 32 octets UTF-8 au plus.
std::string clean_name(const std::string& n) {
    std::string out;
    for (unsigned char c : n) if (c >= 0x80 || std::isalnum(c) || c == ' ' || c == '-' || c == '_' || c == '\'' || c == '.') out += static_cast<char>(c);
    if (out.size() > 32) {  // coupé sans casser un caractère : on recule jusqu'au début d'un caractère
        std::size_t n2 = 32;
        while (n2 > 0 && (static_cast<unsigned char>(out[n2]) & 0xC0) == 0x80) --n2;
        out.resize(n2);
    }
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out.empty() ? std::string("?") : out;
}

std::string make_ticket(Server::Shared& s, int seconds, const std::string& role) {
    unsigned char r[16];
    arc4random_buf(r, sizeof r);
    std::string t;
    for (unsigned char c : r) { char b[3]; std::snprintf(b, sizeof b, "%02x", c); t += b; }
    std::lock_guard<std::mutex> l(s.mu);
    for (auto it = s.tickets.begin(); it != s.tickets.end();) it = it->second.until < Clock::now() ? s.tickets.erase(it) : std::next(it);
    s.tickets[t] = Server::Shared::Ticket{Clock::now() + std::chrono::seconds(seconds), role == "watch" ? "watch" : "play", "", "", ""};
    s.last = Clock::now();
    return t;
}

void* produce_main(void* p) {
    std::shared_ptr<Server::Shared> s(*static_cast<std::shared_ptr<Server::Shared>*>(p));
    delete static_cast<std::shared_ptr<Server::Shared>*>(p);
    std::string all;
    std::vector<std::string> units;
    if (fs::read(s->test_file, all, 64u << 20)) units = split_units(all);
    auto next = Clock::now();
    bool paused = false;  // Mac : la mire en pause (« <mire>.pause » posé) pour essayer la liaison lente ; jamais sur la PS5
#if !defined(PBCK_PS5)
    auto look = Clock::now();
#endif
    for (std::size_t i = 0;; ++i) {
#if !defined(PBCK_PS5)
        if (Clock::now() >= look) { paused = fs::exists(s->test_file + ".pause"); look = Clock::now() + std::chrono::seconds(1); }  // une fois par seconde
#endif
        {
            std::lock_guard<std::mutex> l(s->fmu);  // la décision de s'arrêter, sous le verrou : un nouveau venu relance
            if (units.empty() || s->quit.load() || s->players.load() + s->watchers.load() + s->guests.load() == 0) { s->producing = false; break; }
            if (!paused) {
                s->frame = units[i % units.size()];
                s->frame_key = true;  // la mire : que des images IDR
                ++s->seq;
            }
        }
        if (!paused) s->fcv.notify_all();
        next += std::chrono::milliseconds(33);
        std::this_thread::sleep_until(next);
    }
    return nullptr;
}
}  // namespace

namespace {
struct Io { int fd; Clock::time_point end; };
int low_read(void* ctx, unsigned char* buf, std::size_t len) {
    auto* io = static_cast<Io*>(ctx);
    for (;;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(io->end - Clock::now()).count();
        if (left <= 0) return -1;
        pollfd p{io->fd, POLLIN, 0};
        const int r = ::poll(&p, 1, static_cast<int>(left > 1000 ? 1000 : left));
        if (r < 0 && errno != EINTR) return -1;
        if (r <= 0) continue;
        const ssize_t n = ::recv(io->fd, buf, len, 0);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        return n > 0 ? static_cast<int>(n) : -1;
    }
}
int low_write(void* ctx, const unsigned char* buf, std::size_t len) {
    auto* io = static_cast<Io*>(ctx);
    for (;;) {
        pollfd p{io->fd, POLLOUT, 0};
        if (Clock::now() > io->end) return -1;
        const int r = ::poll(&p, 1, 1000);
        if (r < 0 && errno != EINTR) return -1;
        if (r <= 0) continue;
        const ssize_t n = ::send(io->fd, buf, len, 0);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        return n > 0 ? static_cast<int>(n) : -1;
    }
}

struct Conn {
    std::shared_ptr<Server::Shared> s;
    int fd;
    std::string who;  // C29b : l'empreinte de l'appareil
    Io io{};
    br_ssl_server_context sc{};
    br_sslio_context ioc{};
    std::vector<unsigned char> buf = std::vector<unsigned char>(BR_SSL_BUFSIZE_BIDI);
    br_x509_certificate chain{};
    br_ec_private_key sk{};

    bool write(const std::string& d) { return br_sslio_write_all(&ioc, d.data(), d.size()) == 0 && br_sslio_flush(&ioc) == 0; }
    void respond(int code, const char* type, const std::string& body) {
        char h[256];
        std::snprintf(h, sizeof h, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", code, code == 200 ? "OK" : "Error", type, body.size());
        (void)write(std::string(h) + body);
    }
    bool ws_send(unsigned char op, const std::string& d) {
        std::string f(1, static_cast<char>(0x80 | op));
        if (d.size() < 126) f += static_cast<char>(d.size());
        else if (d.size() < 65536) { f += static_cast<char>(126); f += static_cast<char>(d.size() >> 8); f += static_cast<char>(d.size() & 0xff); }
        else { f += static_cast<char>(127); for (int i = 7; i >= 0; --i) f += static_cast<char>((static_cast<std::uint64_t>(d.size()) >> (8 * i)) & 0xff); }
        return write(f + d);
    }
    // Une trame du navigateur (masquée) : texte de la manette, ping, ou fin.
    bool ws_read(unsigned char& op, std::string& out) {
        unsigned char h[2];
        if (br_sslio_read_all(&ioc, h, 2) != 0) return false;
        op = h[0] & 0x0f;
        std::uint64_t n = h[1] & 0x7f;
        if (n == 126) { unsigned char e[2]; if (br_sslio_read_all(&ioc, e, 2) != 0) return false; n = (e[0] << 8) | e[1]; }
        else if (n == 127) return false;  // jamais si gros
        if (!(h[1] & 0x80) || n > 4096) return false;
        unsigned char m[4];
        if (br_sslio_read_all(&ioc, m, 4) != 0) return false;
        out.assign(n, '\0');
        if (n && br_sslio_read_all(&ioc, out.data(), n) != 0) return false;
        for (std::size_t i = 0; i < n; ++i) out[i] = static_cast<char>(out[i] ^ m[i % 4]);
        return true;
    }
    bool pending() {  // une trame du navigateur attend-elle ?
        if (br_ssl_engine_current_state(&sc.eng) & BR_SSL_RECVAPP) return true;
        pollfd p{fd, POLLIN, 0};
        return ::poll(&p, 1, 0) > 0;
    }

    // « play » : la manette compte (un seul à la fois) ; « watch » : spectateur, sa manette est ignorée (4 au plus).
    void stream(const std::string& role, int want_codec, Quality want_quality = Quality(), const std::string& name = std::string()) {
        Stats& st = s->st;
        const bool player = role == "play";
        std::atomic<int>& count = player ? s->players : s->watchers;
        int slot = 0;  // C29d : 2…4 pour un invité qui joue (essai « multipad ») ; 0 : l'hôte, ou un spectateur
        if (count.fetch_add(1) >= (player ? 1 : 4)) {
            count.fetch_sub(1);
            if (player) slot = take_guest(name);
            if (!slot) { (void)ws_send(1, player ? "{\"error\":\"busy\"}" : "{\"error\":\"full\"}"); (void)ws_send(8, ""); return; }
            ++s->guests;
        }
        const bool guest = slot > 0;
        { std::lock_guard<std::mutex> l(st.mu); ++(player ? st.clients : st.watchers); }
        const std::string me = random_hex(8);  // C29b : rangé dans « people » (retirer, bloquer) ; l'hôte lui-même : sans nom
        const auto stop = std::make_shared<std::atomic<bool>>(false);
        { std::lock_guard<std::mutex> l(s->mu); s->people[me] = Server::Shared::Live{name.empty() ? std::string() : name, player ? "play" : "watch", who, stop, slot}; }
        bool live = false;
        std::string codec;
        {   // le premier joueur démarre la session de la PS5, avec son codec (les spectateurs attendent)
            std::function<void(int, Quality)> go;
            {
                std::lock_guard<std::mutex> l(s->fmu);
                if (player && !guest && s->starter && !s->live && !s->live_wait) {
                    go = s->starter;
                    s->live_wait = true;
                    s->codec = want_codec == 3 ? "hev1.2.4.L120.B0" : want_codec == 2 ? "hev1.1.6.L120.B0" : "avc1.42C01E";
                }
            }
            if (go) go(want_codec, want_quality);
        }
        {
            std::unique_lock<std::mutex> l(s->fmu);
            s->fcv.wait_for(l, std::chrono::seconds(15), [&] { return s->live || !s->live_wait || s->quit.load(); });
            live = s->live;
            codec = s->codec;
        }
        const bool source = live || (!s->test_file.empty() && fs::exists(s->test_file));
        if (!source) {
            { std::lock_guard<std::mutex> l(st.mu); st.issue = "no_session"; }
            (void)ws_send(1, "{\"error\":\"no_session\"}");
        } else {
            {
                std::lock_guard<std::mutex> l(s->fmu);
                if (!s->live && !s->producing) {
                    s->producing = true;
                    pthread_t th;
                    auto* arg = new std::shared_ptr<Server::Shared>(s);
                    if (pthread_create(&th, nullptr, produce_main, arg) != 0) { delete arg; s->producing = false; }
                    else pthread_detach(th);
                }
            }
            (void)ws_send(1, "{\"codec\":\"" + codec + "\",\"source\":\"" + (live ? "ps5" : "test") + "\",\"role\":\"" + (player ? "play" : "watch") + "\"}");
            std::uint64_t last = 0, last_a = 0, last_r = 0;
            bool started = false, audio_said = false;  // le navigateur commence par une image IDR (précédée du SPS/PPS de la PS5)
            auto heard = Clock::now();
            while (!s->quit.load() && !stop->load()) {  // stop : retiré par l'hôte (C29b)
                std::string f, sound, buzz;
                std::vector<std::string> opus;
                bool key = false;
                {
                    std::unique_lock<std::mutex> l(s->fmu);
                    s->fcv.wait_for(l, std::chrono::milliseconds(100), [&] { return s->seq != last || s->aseq != last_a || (player && s->rseq != last_r) || s->quit.load(); });
                    if (s->seq != last) { f = s->frame; key = s->frame_key; last = s->seq; if (key && !started) f = s->header + f; }
                    if (s->achannels && !audio_said) {
                        audio_said = true;
                        sound = "{\"audio\":{\"codec\":\"opus\",\"rate\":" + std::to_string(s->arate) + ",\"channels\":" + std::to_string(s->achannels) + "}}";
                    }
                    for (const auto& [q, pkt] : s->audio) if (q > last_a) { opus.push_back(pkt); last_a = q; }
                    if (player && s->rseq != last_r) { last_r = s->rseq; buzz = "{\"rumble\":[" + std::to_string(s->rleft) + "," + std::to_string(s->rright) + "]}"; }
                }
                if (!sound.empty() && !ws_send(1, sound)) break;
                if (!buzz.empty() && !ws_send(1, buzz)) break;
                sound.clear();
                bool ok_a = true;
                for (const auto& pkt : opus) ok_a = ok_a && ws_send(2, std::string(1, '\2') + pkt);  // 1er octet 2 : une trame Opus
                opus.clear();
                if (!ok_a) break;
                if (!started && !key) f.clear();
                io.end = Clock::now() + std::chrono::seconds(5);
                if (!f.empty()) {
                    started = true;
                    if (!ws_send(2, std::string(1, key ? '\1' : '\0') + f)) break;  // 1er octet : 1 = image clé
                    std::lock_guard<std::mutex> l(st.mu);
                    ++st.frames;
                }
                bool closed = false;
                while (!closed && pending()) {
                    unsigned char op = 0;
                    std::string msg;
                    if (!ws_read(op, msg) || op == 8) { closed = true; break; }
                    heard = Clock::now();
                    if (op == 1 && msg.rfind("{\"ping\":", 0) == 0) {  // C16 : latence mesurée par la page (aller-retour), joueur ou spectateur
                        Json j;
                        if (Json::parse(msg, j) && j.is_object()) (void)ws_send(1, "{\"pong\":" + std::to_string(j["ping"].as_int(0)) + "}");
                        continue;
                    }
                    if (op == 1 && player) {
                        { std::lock_guard<std::mutex> l(st.mu); ++st.inputs; st.last_input = msg.substr(0, 120); }
                        Json j;
                        if (Json::parse(msg, j) && j.is_object()) {  // {b, lx, ly, rx, ry, l2, r2, t : [[id, x, y]…]}
                            auto num = [&](const char* k, int lo, int hi) { return static_cast<int>(std::min<std::int64_t>(hi, std::max<std::int64_t>(lo, j[k].as_int(0)))); };
                            PadIn p;
                            p.buttons = static_cast<std::uint32_t>(num("b", 0, 0x3ffff));
                            p.lx = num("lx", -32768, 32767); p.ly = num("ly", -32768, 32767); p.rx = num("rx", -32768, 32767); p.ry = num("ry", -32768, 32767);
                            p.l2 = num("l2", 0, 255); p.r2 = num("r2", 0, 255);
                            const Json& tl = j["t"];  // C16 : le pavé tactile, deux doigts au plus
                            for (std::size_t i = 0; i < 2 && i < tl.size(); ++i) {
                                const Json& one = tl[i];
                                if (!one.is_array() || one.size() < 3) continue;
                                p.touch[i][0] = static_cast<int>(std::min<std::int64_t>(127, std::max<std::int64_t>(-1, one[0].as_int(-1))));
                                p.touch[i][1] = static_cast<int>(std::min<std::int64_t>(1919, std::max<std::int64_t>(0, one[1].as_int(0))));
                                p.touch[i][2] = static_cast<int>(std::min<std::int64_t>(1079, std::max<std::int64_t>(0, one[2].as_int(0))));
                            }
                            if (j.has("gx")) {  // le mouvement du téléphone
                                p.motion = true;
                                p.gx = num("gx", -30000, 30000); p.gy = num("gy", -30000, 30000); p.gz = num("gz", -30000, 30000);
                                p.ax = num("ax", -5000, 5000); p.ay = num("ay", -5000, 5000); p.az = num("az", -5000, 5000);
                                p.ox = num("ox", -10000, 10000); p.oy = num("oy", -10000, 10000); p.oz = num("oz", -10000, 10000); p.ow = num("ow", -10000, 10000);
                            }
                            std::lock_guard<std::mutex> l(s->pmu);
                            if (guest) {  // C29d : la manette de l'invité, pour sa place (jamais celle de l'hôte)
                                auto g = s->gslots.find(slot);
                                if (g != s->gslots.end()) { g->second.pad = p; g->second.at_ms = mono_ms(); }
                            } else {
                                s->pad = p;
                                ++s->pad_seq;
                            }
                        }
                    }
                    if (op == 9) (void)ws_send(10, msg);
                }
                if (closed || Clock::now() - heard > std::chrono::seconds(15)) break;  // plus rien du navigateur : fini
            }
        }
        if (stop->load()) (void)ws_send(1, "{\"error\":\"removed\"}");
        (void)ws_send(8, "");
        { std::lock_guard<std::mutex> l(s->mu); s->people.erase(me); }
        { std::lock_guard<std::mutex> l(st.mu); --(player ? st.clients : st.watchers); }
        if (guest) {  // C29d : la place est gardée pour lui (le moteur la rend après 30 s sans nouvelles)
            { std::lock_guard<std::mutex> l(s->pmu); auto g = s->gslots.find(slot); if (g != s->gslots.end()) { g->second.connected = false; g->second.at_ms = mono_ms(); } }
            --s->guests;
        } else count.fetch_sub(1);
    }
    // C29d : une place 2…4 pour un invité qui joue (l'essai allumé) : la sienne s'il revient (même appareil, page fermée),
    // sinon la première libre ; 0 : aucune.
    int take_guest(const std::string& name) {
        std::lock_guard<std::mutex> l(s->pmu);
        if (!s->guests_on) return 0;
        for (auto& [n, g] : s->gslots)
            if (g.who == who && !g.connected) { g.connected = true; g.name = name; g.at_ms = mono_ms(); g.pad = PadIn(); return n; }
        for (int n = 2; n <= 4; ++n)
            if (!s->gslots.count(n)) { GuestPad g; g.slot = n; g.who = who; g.name = name; g.at_ms = mono_ms(); g.connected = true; s->gslots[n] = g; return n; }
        return 0;
    }

    void run() {
        io.fd = fd;
        io.end = Clock::now() + std::chrono::seconds(15);
        chain.data = reinterpret_cast<unsigned char*>(s->der.data());
        chain.data_len = s->der.size();
        sk.curve = BR_EC_secp256r1;
        sk.x = reinterpret_cast<unsigned char*>(s->key.data());
        sk.xlen = s->key.size();
        br_ssl_server_init_full_ec(&sc, &chain, 1, BR_KEYTYPE_EC, &sk);
        br_ssl_engine_set_buffer(&sc.eng, buf.data(), buf.size(), 1);
        unsigned char seed[32];
        arc4random_buf(seed, sizeof seed);
        br_ssl_engine_inject_entropy(&sc.eng, seed, sizeof seed);
        if (!br_ssl_server_reset(&sc)) return;
        br_sslio_init(&ioc, &sc.eng, low_read, &io, low_write, &io);
        std::string req;
        while (req.find("\r\n\r\n") == std::string::npos && req.size() < 8192) {
            unsigned char b[1024];
            const int n = br_sslio_read(&ioc, b, sizeof b);
            if (n <= 0) return;
            req.append(reinterpret_cast<char*>(b), static_cast<std::size_t>(n));
        }
        const std::size_t sp = req.find(' '), sp2 = req.find(' ', sp + 1);
        if (sp == std::string::npos || sp2 == std::string::npos || req.compare(0, sp, "GET") != 0) { respond(405, "text/plain", "GET"); return; }
        std::string path = req.substr(sp + 1, sp2 - sp - 1), query;
        if (const std::size_t q = path.find('?'); q != std::string::npos) { query = path.substr(q + 1); path.resize(q); }
        auto header = [&](const char* k) {
            const std::string key = std::string("\r\n") + k + ":";
            std::size_t p = 0;
            for (std::size_t i = 0; i + key.size() < req.size(); ++i)
                if (::strncasecmp(req.c_str() + i, key.c_str(), key.size()) == 0) { p = i + key.size(); break; }
            if (!p) return std::string();
            const std::size_t e = req.find("\r\n", p);
            std::string v = req.substr(p, e - p);
            while (!v.empty() && v.front() == ' ') v.erase(v.begin());
            return v;
        };
        auto asset = [&](const std::string& want) {
            for (unsigned i = 0; i < web::asset_count; ++i)
                if (want == web::assets[i].path) { respond(200, web::assets[i].type, std::string(reinterpret_cast<const char*>(web::assets[i].data), web::assets[i].size)); return true; }
            return false;
        };
        if (path == "/play" || path == "/play/") { if (!asset(kPage)) respond(404, "text/plain", "page"); return; }
        if (path == "/play/play.js") { if (!asset("/center/play.js")) respond(404, "text/plain", "js"); return; }
        if (path.rfind("/play/i18n/", 0) == 0) {
            const std::string code = path.substr(11);
            if (code.size() > 16 || code.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-.") != std::string::npos || code.find("..") != std::string::npos || !asset("/i18n/" + code)) respond(404, "text/plain", "i18n");
            return;
        }
        if (path == "/play/join") {  // C29b : une invitation (lien i= ou code court c=) → une demande que l'hôte accepte
            std::string id = param(query, "i", 64), code = param(query, "c", 12), refusal, rid, role;
            const std::string name = clean_name(param(query, "n", 96));
            for (auto& ch : code) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
            std::function<void(const std::string&, const std::string&)> tell;
            {
                std::lock_guard<std::mutex> l(s->mu);
                for (auto it = s->requests.begin(); it != s->requests.end();) it = now - it->second.at > 180 ? s->requests.erase(it) : std::next(it);
                if (s->locked) refusal = "locked";
                else if (s->blocked.count(who)) refusal = "refused";  // bloqué : comme un refus, sans déranger l'hôte
                else if (id.empty() && !code.empty()) {
                    if (s->codes_shut > now) refusal = "wait";
                    else if (const auto c = s->codes.find(code); c != s->codes.end()) { id = c->second; s->bad_codes = 0; }
                    else { refusal = "code"; if (++s->bad_codes >= 5) { s->bad_codes = 0; s->codes_shut = now + 600; } }
                }
                if (refusal.empty()) {
                    const auto it = s->invites.find(id);
                    if (it == s->invites.end() || it->second.until <= now) refusal = "invite";
                    else if (s->requests.size() >= 16) refusal = "busy";
                    else {
                        role = it->second.role;
                        ++it->second.uses;
                        rid = random_hex(16);
                        s->requests[rid] = Server::Shared::Request{name, role, id, who, "", now, 0};
                        tell = s->on_request;
                    }
                }
            }
            if (!refusal.empty()) { respond(refusal == "code" || refusal == "wait" ? 429 : 403, "application/json", "{\"error\":\"" + refusal + "\"}"); return; }
            if (tell) tell(name, role);  // hors verrou : le moteur prévient la télé
            respond(200, "application/json", "{\"wait\":\"" + rid + "\",\"role\":\"" + role + "\"}");
            return;
        }
        if (path == "/play/join/wait") {  // la page demande où en est sa demande (toutes les 2 s)
            const std::string rid = param(query, "r", 64);
            std::string body;
            {
                std::lock_guard<std::mutex> l(s->mu);
                const auto it = s->requests.find(rid);
                if (it == s->requests.end() || it->second.who != who || it->second.state == 2) { if (it != s->requests.end() && it->second.who == who) s->requests.erase(it); body = "{\"error\":\"refused\"}"; }
                else if (it->second.state == 1) { body = "{\"ticket\":\"" + it->second.ticket + "\",\"role\":\"" + it->second.role + "\"}"; s->requests.erase(it); }
                else body = s->locked ? "{\"error\":\"locked\"}" : "{\"wait\":true}";
            }
            respond(body.find("error") == std::string::npos ? 200 : 403, "application/json", body);
            return;
        }
        if (path == "/play/ws") {
            std::string t, want;  // t : le ticket ; v : avc, hevc ou hdr (ce que le navigateur sait décoder)
            Quality qual;  // C16 : q, fps, kbps (bornés) ; sans eux : 720p, 30 images/s, 10 Mb/s comme avant
            bool kbps_given = false;
            for (std::size_t p = 0; p < query.size();) {
                const std::size_t e = std::min(query.find('&', p), query.size());
                const std::string kv = query.substr(p, e - p);
                if (kv.rfind("t=", 0) == 0) t = kv.substr(2, 64);
                if (kv.rfind("v=", 0) == 0) want = kv.substr(2, 8);
                if (kv.rfind("q=", 0) == 0) { const int h = std::atoi(kv.c_str() + 2); if (h == 360 || h == 540 || h == 720 || h == 1080) qual.height = h; }
                if (kv.rfind("fps=", 0) == 0) qual.fps = std::atoi(kv.c_str() + 4) == 60 ? 60 : 30;
                if (kv.rfind("kbps=", 0) == 0) { qual.kbps = std::min(50000, std::max(2000, std::atoi(kv.c_str() + 5))); kbps_given = true; }
                p = e + 1;
            }
            const std::string key = header("Sec-WebSocket-Key");
            bool good = false;
            std::string role, tname;
            {
                std::lock_guard<std::mutex> l(s->mu);
                auto it = s->tickets.find(t);
                if (it != s->tickets.end()) { good = it->second.until > Clock::now() && !s->blocked.count(who); role = it->second.role; tname = it->second.name; s->tickets.erase(it); }  // une seule fois
            }
            if (!good || key.empty() || key.size() > 64) { respond(403, "text/plain", "ticket"); return; }
            br_sha1_context h;
            br_sha1_init(&h);
            const std::string k = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
            br_sha1_update(&h, k.data(), k.size());
            unsigned char d[20];
            br_sha1_out(&h, d);
            if (!write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + b64(d, 20) + "\r\n\r\n")) return;
            if (!kbps_given) qual.kbps = qual.height == 360 ? 2000 : qual.height == 540 ? 6000 : qual.height == 1080 ? 15000 : 10000;
            stream(role, want == "hdr" ? 3 : want == "hevc" ? 2 : 1, qual, tname);
            return;
        }
        respond(404, "text/plain", "?");
    }
    static constexpr const char* kPage = "/center/play.html";
};

void* conn_main(void* p) {
    std::unique_ptr<Conn> c(static_cast<Conn*>(p));
    c->run();
    if (c->ioc.engine) br_sslio_close(&c->ioc);
    ::close(c->fd);
    { std::lock_guard<std::mutex> l(c->s->mu); c->s->last = Clock::now(); }
    c->s->conns.fetch_sub(1);
    return nullptr;
}

void* accept_main(void* p) {
    std::shared_ptr<Server::Shared> s(*static_cast<std::shared_ptr<Server::Shared>*>(p));
    delete static_cast<std::shared_ptr<Server::Shared>*>(p);
    while (!s->quit.load()) {
        pollfd pf{s->lfd, POLLIN, 0};
        const int r = ::poll(&pf, 1, 500);
        // Plus personne depuis 2 minutes et aucun ticket valable : le port se ferme tout seul.
        bool idle = false;
        {
            std::lock_guard<std::mutex> l(s->mu);
            bool tickets = false;
            for (const auto& [k, v] : s->tickets) tickets = tickets || v.until > Clock::now();
            const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
            for (const auto& [k, v] : s->invites) tickets = tickets || v.until > now;  // une invitation valable garde le port ouvert
            idle = !tickets && Clock::now() - s->last > std::chrono::minutes(2);
        }
        if (s->conns.load() == 0 && idle) break;
        if (r <= 0) continue;
        sockaddr_storage from{};
        socklen_t fl = sizeof from;
        const int fd = ::accept(s->lfd, reinterpret_cast<sockaddr*>(&from), &fl);
        if (fd < 0) continue;
        char ip[INET6_ADDRSTRLEN] = "";
        if (from.ss_family == AF_INET) ::inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(&from)->sin_addr, ip, sizeof ip);
        else if (from.ss_family == AF_INET6) ::inet_ntop(AF_INET6, &reinterpret_cast<sockaddr_in6*>(&from)->sin6_addr, ip, sizeof ip);
        if (s->conns.load() >= 8) { ::close(fd); continue; }  // 1 joueur, 4 spectateurs, et la page
        ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
        s->conns.fetch_add(1);
        { std::lock_guard<std::mutex> l(s->mu); s->last = Clock::now(); }
        auto* c = new Conn();
        c->s = s;
        c->fd = fd;
        c->who = fingerprint(s->key, ip);
        pthread_attr_t at;
        pthread_attr_init(&at);
        pthread_attr_setstacksize(&at, 1024 * 1024);
        pthread_t th;
        if (pthread_create(&th, &at, conn_main, c) != 0) { ::close(fd); s->conns.fetch_sub(1); delete c; }
        else pthread_detach(th);
        pthread_attr_destroy(&at);
    }
    ::close(s->lfd);
    s->lfd = -1;
    s->up = false;
    return nullptr;
}
}  // namespace

Server::Server(std::uint16_t port, std::string key32, std::string der, std::string test_file) : port_(port), s_(std::make_shared<Shared>()) {
    s_->port = port; s_->key = std::move(key32); s_->der = std::move(der); s_->test_file = std::move(test_file);
    s_->st.source = s_->test_file.empty() ? "ps5" : "test";  // Mac : la mire (si le fichier existe au moment de jouer)
}
Server::~Server() { stop(); }

bool Server::start(std::string& error) {
    if (s_->up.load()) return true;
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { error.assign("port"); return false; }
    int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port_);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(fd, 8) != 0) { ::close(fd); error.assign("port"); return false; }
    s_->lfd = fd;
    s_->quit = false;
    s_->up = true;
    { std::lock_guard<std::mutex> l(s_->mu); s_->last = Clock::now(); }
    pthread_t th;
    auto* arg = new std::shared_ptr<Shared>(s_);
    if (pthread_create(&th, nullptr, accept_main, arg) != 0) { delete arg; ::close(fd); s_->lfd = -1; s_->up = false; error.assign("port"); return false; }
    pthread_detach(th);
    return true;
}

void Server::stop() { s_->quit = true; s_->fcv.notify_all(); }

void Server::set_live(const std::string& header) {
    std::lock_guard<std::mutex> l(s_->fmu);
    s_->live = true;
    s_->live_wait = false;
    s_->header = header;
    // avc1.PPCCLL d'après le SPS (00 00 00 01 67 PP CC LL) ; en H.265, la chaîne choisie au démarrage reste
    const std::size_t p = header.find(std::string("\0\0\1\x67", 4));
    if (p != std::string::npos && p + 7 <= header.size()) {
        char b[24];
        std::snprintf(b, sizeof b, "avc1.%02X%02X%02X", static_cast<unsigned char>(header[p + 4]), static_cast<unsigned char>(header[p + 5]), static_cast<unsigned char>(header[p + 6]));
        s_->codec = b;
    }
    { std::lock_guard<std::mutex> m(s_->st.mu); s_->st.source = "ps5"; s_->st.issue.clear(); }
    s_->fcv.notify_all();
}

void Server::push(const std::string& frame, bool key) {
    {
        std::lock_guard<std::mutex> l(s_->fmu);
        s_->frame = frame;
        s_->frame_key = key;
        ++s_->seq;
    }
    s_->fcv.notify_all();
}

void Server::set_audio(int channels, int rate) {
    std::lock_guard<std::mutex> l(s_->fmu);
    s_->achannels = std::max(1, std::min(8, channels));
    s_->arate = rate > 0 && rate <= 192000 ? rate : 48000;
}

void Server::push_audio(const std::string& opus) {
    {
        std::lock_guard<std::mutex> l(s_->fmu);
        s_->audio.emplace_back(++s_->aseq, opus);
        while (s_->audio.size() > 64) s_->audio.pop_front();
    }
    s_->fcv.notify_all();
}

void Server::rumble(int left, int right) {
    {
        std::lock_guard<std::mutex> l(s_->fmu);
        s_->rleft = std::max(0, std::min(255, left));
        s_->rright = std::max(0, std::min(255, right));
        ++s_->rseq;
    }
    s_->fcv.notify_all();
}

void Server::set_issue(const std::string& why) {
    { std::lock_guard<std::mutex> l(s_->st.mu); s_->st.issue = why; }
    { std::lock_guard<std::mutex> l(s_->fmu); s_->live_wait = false; }
    s_->fcv.notify_all();
}

void Server::set_guests(bool on) { std::lock_guard<std::mutex> l(s_->pmu); s_->guests_on = on; }

std::vector<GuestPad> Server::guests() const {
    std::lock_guard<std::mutex> l(s_->pmu);
    std::vector<GuestPad> out;
    for (const auto& [n, g] : s_->gslots) out.push_back(g);
    return out;
}

void Server::release_guest(int slot) { std::lock_guard<std::mutex> l(s_->pmu); s_->gslots.erase(slot); }

bool Server::pad(PadIn& out, std::uint64_t& seen) const {
    std::lock_guard<std::mutex> l(s_->pmu);
    if (s_->pad_seq == seen) return false;
    seen = s_->pad_seq;
    out = s_->pad;
    return true;
}

void Server::set_starter(std::function<void(int codec, Quality quality)> start) { std::lock_guard<std::mutex> l(s_->fmu); s_->starter = std::move(start); }

void Server::set_ended() {
    { std::lock_guard<std::mutex> l(s_->fmu); s_->live = false; s_->live_wait = false; }
    s_->fcv.notify_all();
}

void Server::expect_live() { std::lock_guard<std::mutex> l(s_->fmu); s_->live_wait = true; }
bool Server::running() const { return s_->up.load(); }
bool Server::stopping() const { return s_->quit.load(); }

std::string Server::ticket(int seconds, const std::string& role) { return make_ticket(*s_, seconds, role); }

void Server::set_invites(const Json& list) {
    std::lock_guard<std::mutex> l(s_->mu);
    std::map<std::string, Shared::Invite> next;
    for (const auto& x : list.items()) {
        Shared::Invite v;
        v.role = x["role"].as_string() == "watch" ? "watch" : "play";
        v.until = x["until"].as_int(0);
        const auto old = s_->invites.find(x["id"].as_string());
        if (old != s_->invites.end()) v.uses = old->second.uses;
        next[x["id"].as_string()] = v;
    }
    s_->invites.swap(next);
    s_->codes.clear();  // C29b : le code court de chaque invitation valable
    for (const auto& x : list.items()) if (!x["code"].as_string().empty()) s_->codes[x["code"].as_string()] = x["id"].as_string();
    s_->last = Clock::now();
}

// ---- C29b : la salle ------------------------------------------------------------------------------------------------
Json Server::room() const {
    Json j = Json::object(), req = Json::array(), ppl = Json::array(), blk = Json::array();
    std::lock_guard<std::mutex> l(s_->mu);
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    for (const auto& [id, r] : s_->requests) {
        if (r.state != 0 || now - r.at > 180) continue;
        Json x = Json::object();
        x.set("id", id); x.set("name", r.name); x.set("role", r.role); x.set("at", r.at);
        req.push(x);
    }
    for (const auto& [id, p] : s_->people) {
        Json x = Json::object();
        x.set("id", id); x.set("name", p.name); x.set("role", p.role); x.set("host", p.who.empty() || p.name.empty());
        if (p.slot) x.set("slot", static_cast<std::int64_t>(p.slot));  // C29d : joueur 2, 3 ou 4
        ppl.push(x);
    }
    for (const auto& [who, b] : s_->blocked) { Json x = Json::object(); x.set("id", who); x.set("name", b.name); x.set("at", b.at); blk.push(x); }
    j.set("locked", s_->locked);
    j.set("requests", req); j.set("people", ppl); j.set("blocked", blk);
    return j;
}

bool Server::room_act(const std::string& action, const std::string& id, std::string& error) {
    std::lock_guard<std::mutex> l(s_->mu);
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    if (action == "lock" || action == "unlock") {
        s_->locked = action == "lock";
        if (s_->locked) for (auto& [k, r] : s_->requests) if (r.state == 0) r.state = 2;  // verrouillée : les demandes en attente sont refusées
        return true;
    }
    if (action == "unblock") { if (!s_->blocked.erase(id)) { error = "appareil inconnu"; return false; } return true; }
    if (action == "accept" || action == "refuse" || (action == "block" && s_->requests.count(id))) {
        const auto it = s_->requests.find(id);
        if (it == s_->requests.end() || it->second.state != 0) { error = "demande inconnue ou déjà répondue"; return false; }
        if (action == "accept") {
            const std::string t = random_hex(16);  // un ticket de 2 min, comme make_ticket (déjà sous mu ici)
            s_->tickets[t] = Shared::Ticket{Clock::now() + std::chrono::seconds(120), it->second.role == "watch" ? "watch" : "play", it->second.invite, it->second.name, it->second.who};
            s_->last = Clock::now();
            it->second.ticket = t;
            it->second.state = 1;
        } else it->second.state = 2;
        if (action == "block") s_->blocked[it->second.who] = Shared::Blocked{it->second.name, now};
        return true;
    }
    if (action == "kick" || action == "block") {
        const auto it = s_->people.find(id);
        if (it == s_->people.end()) { error = "appareil inconnu"; return false; }
        if (it->second.name.empty()) { error = "c'est la page de l'hôte : fermez-la sur son appareil"; return false; }
        it->second.stop->store(true);
        if (it->second.slot) { std::lock_guard<std::mutex> pl(s_->pmu); s_->gslots.erase(it->second.slot); }  // C29d : « Retirer » rend sa manette tout de suite
        if (action == "block") s_->blocked[it->second.who] = Shared::Blocked{it->second.name, now};
        return true;
    }
    error = "action inconnue";
    return false;
}

void Server::set_room(bool locked, const Json& blocked) {
    std::lock_guard<std::mutex> l(s_->mu);
    s_->locked = locked;
    s_->blocked.clear();
    for (const auto& x : blocked.items()) if (!x["id"].as_string().empty()) s_->blocked[x["id"].as_string()] = Shared::Blocked{x["name"].as_string(), x["at"].as_int(0)};
}

Json Server::room_saved() const {
    const Json r = room();
    Json j = Json::object();
    j.set("locked", r["locked"]);
    j.set("blocked", r["blocked"]);
    return j;
}

void Server::set_on_request(std::function<void(const std::string&, const std::string&)> f) { std::lock_guard<std::mutex> l(s_->mu); s_->on_request = std::move(f); }

std::int64_t Server::uses(const std::string& id) const {
    std::lock_guard<std::mutex> l(s_->mu);
    const auto it = s_->invites.find(id);
    return it == s_->invites.end() ? 0 : it->second.uses;
}

Json Server::state() const {
    Json j = Json::object();
    std::lock_guard<std::mutex> l(s_->st.mu);
    j.set("running", s_->up.load());
    j.set("port", static_cast<std::int64_t>(port_));
    j.set("clients", s_->st.clients);
    j.set("watchers", s_->st.watchers);
    j.set("frames", s_->st.frames);
    j.set("inputs", s_->st.inputs);
    j.set("last_input", s_->st.last_input);
    j.set("source", s_->st.source);
    j.set("error", s_->st.issue);
    return j;
}

}  // namespace pbc::play
