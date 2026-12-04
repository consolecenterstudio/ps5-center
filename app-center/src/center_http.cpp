// SPDX-License-Identifier: AGPL-3.0-or-later
#include "center_http.hpp"

#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef CENTER_VERSION
#define CENTER_VERSION "0.0.0"
#endif

namespace center {

namespace { std::atomic<unsigned> g_calls{0}; }
unsigned http_calls() { return g_calls.load(); }

int http(const Endpoint& ep, const std::string& method, const std::string& path, const std::string& body, std::string& out, int timeout_ms) {
    out.clear();
    ++g_calls;
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return 0;
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<std::uint16_t>(ep.port));
    ::inet_pton(AF_INET, ep.host.c_str(), &a.sin_addr);
    auto wait = [&](short ev) { pollfd p{fd, ev, 0}; return ::poll(&p, 1, timeout_ms) > 0; };
    if (::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        int e = 0;
        socklen_t n = sizeof e;
        if (errno != EINPROGRESS || !wait(POLLOUT) || ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &n) != 0 || e) { ::close(fd); return 0; }
    }
    std::string req = method + " " + path + " HTTP/1.1\r\nHost: " + ep.host + "\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
    if (!ep.token.empty()) req += "X-PBC-Token: " + ep.token + "\r\n";
    req += "X-PBC-Client: center/" CENTER_VERSION "\r\n";  // PS5 Center (et pas l'appli télé de Backup Center, « tv/… »)
    if (!body.empty()) req += "Content-Type: application/json\r\n";
    req += "\r\n" + body;
    // Jamais de boucle à vide : socket en erreur que poll annonce prête sans rien donner → pause, et 200 essais au plus.
    int empty = 0;
    auto again = [&] { if ((errno != EAGAIN && errno != EINTR) || ++empty > 200) return false; ::usleep(5000); return true; };
    for (std::size_t sent = 0; sent < req.size();) {
        if (!wait(POLLOUT)) { ::close(fd); return 0; }
        const ssize_t w = ::send(fd, req.data() + sent, req.size() - sent, 0);
        if (w <= 0) { if (w < 0 && again()) continue; ::close(fd); return 0; }
        sent += static_cast<std::size_t>(w);
    }
    std::string resp;
    char buf[16384];
    for (;;) {
        if (!wait(POLLIN)) break;
        const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
        if (n < 0 && again()) continue;
        if (n <= 0) break;
        resp.append(buf, static_cast<std::size_t>(n));
        if (resp.size() > (8u << 20)) break;
    }
    ::close(fd);
    const auto sp = resp.find(' '), end = resp.find("\r\n\r\n");
    if (sp == std::string::npos || end == std::string::npos) return 0;
    out = resp.substr(end + 4);
    return std::atoi(resp.c_str() + sp + 1);
}

}  // namespace center
