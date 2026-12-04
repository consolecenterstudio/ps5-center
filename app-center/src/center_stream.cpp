// SPDX-License-Identifier: AGPL-3.0-or-later
// C29e, étape 2 (avant le décodeur) : voir center_stream.hpp.
#include "center_stream.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

extern "C" {
#include "bearssl.h"
}

namespace center {

std::int64_t WatchStream::now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

namespace {

// Le certificat de notre propre serveur de jeu (auto-signé) : sa clé est acceptée seulement si l'empreinte SHA-256 du
// certificat est celle que le moteur a donnée (épinglé).
struct PinX509 {
    const br_x509_class* vtable;
    br_x509_decoder_context dc;
    br_sha256_context sha;
    unsigned char fp[32];
    unsigned char want[32];
    int depth;
    bool ok;
};
void px_start_chain(const br_x509_class** ctx, const char*) { auto* x = reinterpret_cast<PinX509*>(ctx); x->depth = 0; x->ok = false; }
void px_start_cert(const br_x509_class** ctx, std::uint32_t) {
    auto* x = reinterpret_cast<PinX509*>(ctx);
    if (x->depth == 0) { br_x509_decoder_init(&x->dc, nullptr, nullptr); br_sha256_init(&x->sha); }
}
void px_append(const br_x509_class** ctx, const unsigned char* buf, std::size_t len) {
    auto* x = reinterpret_cast<PinX509*>(ctx);
    if (x->depth == 0) { br_x509_decoder_push(&x->dc, buf, len); br_sha256_update(&x->sha, buf, len); }
}
void px_end_cert(const br_x509_class** ctx) {
    auto* x = reinterpret_cast<PinX509*>(ctx);
    if (x->depth == 0) {
        br_sha256_out(&x->sha, x->fp);
        x->ok = br_x509_decoder_last_error(&x->dc) == 0 && br_x509_decoder_get_pkey(&x->dc) && std::memcmp(x->fp, x->want, 32) == 0;
    }
    ++x->depth;
}
unsigned px_end_chain(const br_x509_class** ctx) { return reinterpret_cast<PinX509*>(ctx)->ok ? 0 : BR_ERR_X509_NOT_TRUSTED; }
const br_x509_pkey* px_get_pkey(const br_x509_class* const* ctx, unsigned* usages) {
    auto* x = reinterpret_cast<PinX509*>(const_cast<br_x509_class**>(ctx));
    if (usages) *usages = BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN;
    return x->ok ? br_x509_decoder_get_pkey(&x->dc) : nullptr;
}
const br_x509_class pin_vtable = {sizeof(PinX509), px_start_chain, px_start_cert, px_append, px_end_cert, px_end_chain, px_get_pkey};

bool unhex(const std::string& h, unsigned char out[32]) {
    if (h.size() != 64) return false;
    auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for (int i = 0; i < 32; ++i) {
        const int a = v(h[2 * i]), b = v(h[2 * i + 1]);
        if (a < 0 || b < 0) return false;
        out[i] = static_cast<unsigned char>(a * 16 + b);
    }
    return true;
}

// Les entrées et sorties de BearSSL : par tranches de 250 ms, jusqu'à l'échéance (rien depuis 15 s, 5 s pour la poignée
// de main) ou stop().
struct Io {
    int fd = -1;
    const std::atomic<bool>* quit = nullptr;
    std::int64_t deadline = 0;
};
int io_wait(Io* io, short ev) {
    for (;;) {
        if (io->quit->load() || WatchStream::now_ms() > io->deadline) return -1;
        pollfd p{io->fd, ev, 0};
        const int r = ::poll(&p, 1, 250);
        if (r < 0 && errno != EINTR) return -1;
        if (r > 0) return 0;
    }
}
int io_read(void* ctx, unsigned char* buf, std::size_t len) {
    auto* io = static_cast<Io*>(ctx);
    for (int empty = 0; empty < 200; ++empty) {
        if (io_wait(io, POLLIN) != 0) return -1;
        const ssize_t n = ::recv(io->fd, buf, len, 0);
        if (n > 0) return static_cast<int>(n);
        if (n == 0 || (errno != EAGAIN && errno != EINTR)) return -1;
    }
    return -1;
}
int io_write(void* ctx, const unsigned char* buf, std::size_t len) {
    auto* io = static_cast<Io*>(ctx);
    for (int empty = 0; empty < 200; ++empty) {
        if (io_wait(io, POLLOUT) != 0) return -1;
        const ssize_t n = ::send(io->fd, buf, len, 0);
        if (n > 0) return static_cast<int>(n);
        if (n == 0 || (errno != EAGAIN && errno != EINTR)) return -1;
    }
    return -1;
}

struct Tls {  // gros (tampon de BearSSL) : jamais sur la pile
    br_ssl_client_context cc;
    br_x509_minimal_context xc;
    PinX509 pin;
    br_sslio_context io;
    unsigned char buf[BR_SSL_BUFSIZE_BIDI];
};

void seed(br_ssl_engine_context* eng) {
    unsigned char s[48] = {};
    const int f = ::open("/dev/urandom", O_RDONLY);
    if (f >= 0) { (void)::read(f, s, 32); ::close(f); }
    const auto t = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    const auto sys = std::chrono::system_clock::now().time_since_epoch().count();
    const auto addr = reinterpret_cast<std::uintptr_t>(eng);
    std::memcpy(s + 32, &t, 8);
    std::memcpy(s + 40, &sys, 8);
    for (std::size_t i = 0; i < 8; ++i) s[i] ^= static_cast<unsigned char>(addr >> (i * 8));
    br_ssl_engine_inject_entropy(eng, s, sizeof s);
}

}  // namespace

void WatchStream::start(int port, std::string ticket, std::string fp, int q) {
    stop();
    s_ = std::make_shared<Shared>();
    { std::lock_guard<std::mutex> l(s_->mu); s_->st.state = State::connecting; }
    th_ = std::thread(run, s_, port, std::move(ticket), std::move(fp), q);
}

void WatchStream::stop() {  // jamais d'attente pour l'écran : le fil s'arrête seul (250 ms au plus) et rend tout
    if (s_) s_->quit = true;
    if (th_.joinable()) th_.detach();
    s_.reset();
}

WatchStream::Stats WatchStream::stats() const {
    if (!s_) return {};
    std::lock_guard<std::mutex> l(s_->mu);
    return s_->st;
}

bool WatchStream::pop(std::string& frame, bool& key) {
    if (!s_) return false;
    std::lock_guard<std::mutex> l(s_->mu);
    if (s_->q.empty()) return false;
    frame = std::move(s_->q.front().first);
    key = s_->q.front().second;
    s_->q.pop_front();
    return true;
}

void WatchStream::run(std::shared_ptr<Shared> s, int port, std::string ticket, std::string fp, int q) {
    auto finish = [&](State st) { std::lock_guard<std::mutex> l(s->mu); s->st.state = st; s->q.clear(); };
    auto tls = std::make_unique<Tls>();
    if (!unhex(fp, tls->pin.want) || ticket.empty() || ticket.size() > 64 || port <= 0 || port > 65535) { finish(State::error); return; }
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { finish(State::error); return; }
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    Io io{fd, &s->quit, now_ms() + 5000};
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<std::uint16_t>(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // seulement le serveur de jeu de cette console
    bool ok = ::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0;
    if (!ok && errno == EINPROGRESS && io_wait(&io, POLLOUT) == 0) {
        int e = 0;
        socklen_t n = sizeof e;
        ok = ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &n) == 0 && e == 0;
    }
    if (ok) {
        br_ssl_client_init_full(&tls->cc, &tls->xc, nullptr, 0);
        tls->pin.vtable = &pin_vtable;
        br_ssl_engine_set_x509(&tls->cc.eng, &tls->pin.vtable);
        br_ssl_engine_set_buffer(&tls->cc.eng, tls->buf, sizeof tls->buf, 1);
        seed(&tls->cc.eng);
        ok = br_ssl_client_reset(&tls->cc, nullptr, 0) != 0;
    }
    if (ok) {
        br_sslio_init(&tls->io, &tls->cc.eng, io_read, &io, io_write, &io);
        const std::string req = "GET /play/ws?t=" + ticket + "&q=" + std::to_string(q == 1080 || q == 540 ? q : 720) + " HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\n"
                                "Connection: Upgrade\r\nSec-WebSocket-Key: Y2VudGVyLXR2LXdhdGNoLTE=\r\nSec-WebSocket-Version: 13\r\n\r\n";
        ok = br_sslio_write_all(&tls->io, req.data(), req.size()) == 0 && br_sslio_flush(&tls->io) == 0;
    }
    std::string buf;
    char chunk[65536];
    auto more = [&] {  // un morceau de plus ; faux : fin, erreur, échéance ou stop()
        const int r = br_sslio_read(&tls->io, chunk, sizeof chunk);
        if (r <= 0) return false;
        buf.append(chunk, static_cast<std::size_t>(r));
        if (buf.size() > (40u << 20)) return false;  // jamais si gros
        return true;
    };
    if (ok) {  // la réponse 101
        ok = false;
        while (buf.find("\r\n\r\n") == std::string::npos && buf.size() < 8192 && more()) {}
        const auto end = buf.find("\r\n\r\n");
        if (end != std::string::npos) { ok = buf.rfind("HTTP/1.1 101", 0) == 0; buf.erase(0, end + 4); }
    }
    if (!ok) { finish(s->quit ? State::idle : State::error); ::close(fd); return; }
    { std::lock_guard<std::mutex> l(s->mu); s->st.state = State::live; s->st.last_ms = now_ms(); }
    std::int64_t pinged = 0, last = now_ms();
    State end = State::lost;
    auto need = [&](std::size_t n) { io.deadline = last + 15000; while (buf.size() < n) if (!more()) return false; return true; };
    for (;;) {
        if (now_ms() - pinged >= 5000) {  // comme la page : le serveur garde un client qui se signale (trame masquée)
            const std::string p = "{\"ping\":" + std::to_string(now_ms()) + "}";
            const std::uint32_t m = static_cast<std::uint32_t>(now_ms() * 2654435761u);
            const unsigned char mk[4] = {static_cast<unsigned char>(m), static_cast<unsigned char>(m >> 8), static_cast<unsigned char>(m >> 16), static_cast<unsigned char>(m >> 24)};
            std::string f;
            f += static_cast<char>(0x81);
            f += static_cast<char>(0x80 | p.size());
            f.append(reinterpret_cast<const char*>(mk), 4);
            for (std::size_t i = 0; i < p.size(); ++i) f += static_cast<char>(p[i] ^ mk[i % 4]);
            io.deadline = now_ms() + 5000;
            if (br_sslio_write_all(&tls->io, f.data(), f.size()) != 0 || br_sslio_flush(&tls->io) != 0) break;
            pinged = now_ms();
        }
        if (!need(2)) break;
        const int op = static_cast<unsigned char>(buf[0]) & 0x0f;
        std::uint64_t n = static_cast<unsigned char>(buf[1]) & 0x7f;
        std::size_t hl = 2;
        if (n == 126) { if (!need(4)) break; n = (static_cast<unsigned char>(buf[2]) << 8) | static_cast<unsigned char>(buf[3]); hl = 4; }
        else if (n == 127) { if (!need(10)) break; n = 0; for (int i = 0; i < 8; ++i) n = (n << 8) | static_cast<unsigned char>(buf[2 + i]); hl = 10; }
        if (n > (32u << 20)) { end = State::error; break; }
        if (!need(hl + n)) break;
        if (op == 8) { end = State::ended; break; }  // le serveur a fermé : la partie est finie
        if (op == 1) {
            const std::string t = buf.substr(hl, n);
            if (t.find("\"error\":\"full\"") != std::string::npos) { end = State::full; break; }
            if (t.find("\"error\"") != std::string::npos) { end = State::ended; break; }  // pas de session là-bas, retiré…
            const auto c = t.find("\"codec\":\"");
            if (c != std::string::npos) { std::lock_guard<std::mutex> l(s->mu); s->st.codec = t.substr(c + 9, std::min<std::size_t>(40, t.find('"', c + 9) - c - 9)); }
        }
        if (op == 2 && n >= 1 && (buf[hl] == '\0' || buf[hl] == '\1')) {  // une image (1er octet : clé ou non) ; le son (2) attend l'étape 3
            last = now_ms();
            const bool key = buf[hl] == '\1';
            std::lock_guard<std::mutex> l(s->mu);
            ++s->st.frames;
            s->st.keys += key ? 1 : 0;
            s->st.bytes += static_cast<std::int64_t>(n - 1);
            s->st.last_ms = last;
            if (s->q.size() >= 2) s->q.pop_front();  // 2 au plus : la plus ancienne est jetée
            s->q.emplace_back(buf.substr(hl + 1, n - 1), key);
        }
        buf.erase(0, hl + n);
    }
    // Fermée juste après une image : la partie ; plus d'image depuis 5 s : la liaison (comme le moteur), même si le serveur
    // a fermé proprement (il ferme lui-même un client resté sans nouvelles 15 s).
    if (end == State::lost || end == State::ended) end = now_ms() - last < 5000 ? State::ended : State::lost;
    finish(s->quit ? State::idle : end);
    ::close(fd);
}

}  // namespace center
