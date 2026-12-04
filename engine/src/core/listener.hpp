// SPDX-License-Identifier: GPL-3.0-or-later
// Une socket d'écoute qui survit à une coupure du réseau. Sur la PS5, quand le réseau tombe (câble, routeur, veille), toutes
// les sockets deviennent inutilisables pour de bon : poll() rend aussitôt, accept() échoue (errno 163), sans fin. Sans pause,
// le fil tourne à 100 % ; sans nouvelle socket, le service ne répond plus jamais (PS5-01, 2026-11-25).
#pragma once
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstdint>

namespace pbc {

// Erreur passagère d'une socket saine : on recommence sur la même.
inline bool net_transient(int e) {
    return e == EINTR || e == EAGAIN || e == EWOULDBLOCK || e == ECONNABORTED || e == EMFILE || e == ENFILE || e == ENOBUFS || e == ENOMEM;
}

// Le réseau vient de changer (coupure finie, autre adresse, Wi-Fi ↔ câble) : ceux qui gardent des sockets ouvertes le regardent
// de loin en loin et rouvrent les leurs.
inline std::atomic<unsigned>& net_epoch() { static std::atomic<unsigned> e{0}; return e; }

class Listener {
public:
    ~Listener() { close(); }
    bool open(std::uint16_t port, int backlog, bool reuse_port, int* err = nullptr) {
        port_ = port; backlog_ = backlog; reuse_port_ = reuse_port;
        const int fd = make(err);
        if (fd < 0) return false;
        closed_ = false;
        fd_ = fd;
        return true;
    }
    void close() {  // d'un autre fil que celui de wait() ; wait() rend -1 et ne rouvre plus
        closed_ = true;
        const int fd = fd_.exchange(-1);
        if (fd >= 0) { ::shutdown(fd, SHUT_RDWR); ::close(fd); }
    }
    bool is_open() const { return !closed_.load(); }
    int fd() const { return fd_.load(); }
    std::uint16_t port() const { return port_; }
    unsigned reopened() const { return reopened_.load(); }

    // Une connexion, ou -1 après `timeout_ms` au plus. Ne tourne jamais à vide : tout échec coûte une pause.
    int wait(sockaddr_in& peer, int timeout_ms) {
        const int fd = fd_.load();
        if (closed_) return -1;
        if (fd < 0) { pause(); reopen(); return -1; }
        pollfd p{fd, POLLIN, 0};
        const int r = ::poll(&p, 1, timeout_ms);
        if (r == 0) return -1;
        if (r < 0) { if (errno != EINTR) pause(); return -1; }
        socklen_t len = sizeof peer;
        const int c = ::accept(fd, reinterpret_cast<sockaddr*>(&peer), &len);
        if (c >= 0) return c;
        const int e = errno;
        if (closed_ || e == EINTR) return -1;
        pause();  // toujours : accept() qui échoue en boucle ne doit rien coûter
        if (!net_transient(e) || (p.revents & (POLLERR | POLLNVAL | POLLHUP))) { drop(fd); reopen(); }
        return -1;
    }

private:
    int make(int* err) {
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) { if (err) *err = errno; return -1; }
        int one = 1;
        ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#ifdef SO_REUSEPORT
        // Une socket orpheline d'un ancien moteur (arrêté brutalement) ne doit jamais empêcher le suivant d'écouter.
        if (reuse_port_) ::setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one);
#endif
        ::fcntl(fd, F_SETFD, FD_CLOEXEC);  // jamais transmise à un autre programme
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port_);
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        if (::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(fd, backlog_) != 0) {
            if (err) *err = errno;
            ::close(fd);
            return -1;
        }
        if (!port_) { socklen_t l = sizeof a; ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &l); port_ = ntohs(a.sin_port); }
        return fd;
    }
    void drop(int fd) { int want = fd; if (fd_.compare_exchange_strong(want, -1)) ::close(fd); }  // close() l'a peut-être déjà fait
    void reopen() {
        if (closed_) return;
        const int fd = make(nullptr);
        if (fd < 0) return;  // réseau toujours absent : au prochain wait()
        fd_ = fd;
        if (closed_) { const int x = fd_.exchange(-1); if (x >= 0) ::close(x); return; }
        ++reopened_;
        ++net_epoch();
    }
    static void pause() { ::usleep(250 * 1000); }
    std::atomic<int> fd_{-1};
    std::atomic<bool> closed_{true};
    std::atomic<unsigned> reopened_{0};
    std::uint16_t port_ = 0;
    int backlog_ = 16;
    bool reuse_port_ = false;
};

}  // namespace pbc
