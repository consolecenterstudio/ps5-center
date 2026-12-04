// Lecture à distance, lot A : la demande de session et le canal de contrôle. Porté de chiaki-ng (lib/src/session.c,
// lib/src/ctrl.c), AGPL-3.0 ; voir rp.hpp. Seulement en TCP sur le réseau de la maison (pas de passage par le PSN).
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "rp/rp.hpp"

namespace pbc::rp {

namespace {
using Clock = std::chrono::steady_clock;

int connect_to(const std::string& ip, int port, int ms) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<std::uint16_t>(port));
    if (::inet_pton(AF_INET, ip.c_str(), &a.sin_addr) != 1) return -1;
    const int s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    ::fcntl(s, F_SETFL, ::fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    int err = ::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 ? 0 : errno;
    if (err == EINPROGRESS) {
        pollfd p{s, POLLOUT, 0};
        socklen_t n = sizeof err;
        if (::poll(&p, 1, ms) <= 0 || ::getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &n) != 0) err = ETIMEDOUT;
    }
    if (err) { ::close(s); return -1; }
    return s;
}

bool send_all(int fd, const std::string& d, Clock::time_point end) {
    std::size_t done = 0;
    while (done < d.size()) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
        if (left <= 0) return false;
        pollfd p{fd, POLLOUT, 0};
        if (::poll(&p, 1, static_cast<int>(left)) <= 0) return false;
        const ssize_t n = ::send(fd, d.data() + done, d.size() - done, 0);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) continue;
        if (n <= 0) return false;
        done += static_cast<std::size_t>(n);
    }
    return true;
}

// Lit exactement n octets (faux : délai ou fermeture ; `timeout` dit lequel).
bool read_n(int fd, std::string& out, std::size_t n, Clock::time_point end, bool& timeout) {
    timeout = false;
    while (out.size() < n) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
        if (left <= 0) { timeout = true; return false; }
        pollfd p{fd, POLLIN, 0};
        const int r = ::poll(&p, 1, static_cast<int>(left));
        if (r == 0) { timeout = true; return false; }
        if (r < 0) { if (errno == EINTR) continue; return false; }
        char b[2048];
        const ssize_t k = ::recv(fd, b, std::min(sizeof b, n - out.size()), 0);
        if (k < 0 && (errno == EAGAIN || errno == EINTR)) continue;
        if (k <= 0) return false;
        out.append(b, static_cast<std::size_t>(k));
    }
    return true;
}

// En-tête HTTP de la réponse (jusqu'à la ligne vide), code et champs.
bool read_head(int fd, Clock::time_point end, int& code, std::string& head, std::string& rest) {
    std::string in;
    while (in.find("\r\n\r\n") == std::string::npos) {
        if (in.size() > 8192) return false;
        bool to = false;
        std::string one;
        if (!read_n(fd, one, 1, end, to)) return false;
        in += one;
    }
    const std::size_t e = in.find("\r\n\r\n");
    head = in.substr(0, e + 2);
    rest = in.substr(e + 4);
    const std::size_t sp = head.find(' ');
    code = sp == std::string::npos ? 0 : std::atoi(head.c_str() + sp + 1);
    return true;
}

std::string field(const std::string& head, const char* key) {
    const std::string k = std::string("\r\n") + key + ":";
    std::size_t p = 0;
    for (std::size_t i = 0; i + k.size() <= head.size(); ++i)
        if (::strncasecmp(head.c_str() + i, k.c_str(), k.size()) == 0) { p = i + k.size(); break; }
    if (!p) return {};
    const std::size_t e = head.find("\r\n", p);
    std::string v = head.substr(p, e - p);
    while (!v.empty() && v.front() == ' ') v.erase(v.begin());
    return v;
}

bool unhex(const std::string& h, std::string& out) {
    if (h.size() % 2) return false;
    out.clear();
    for (std::size_t i = 0; i < h.size(); i += 2) {
        char b[3] = {h[i], h[i + 1], 0};
        char* e = nullptr;
        const long v = std::strtol(b, &e, 16);
        if (e != b + 2) return false;
        out += static_cast<char>(v);
    }
    return true;
}

std::string enc_b64(Crypt& c, std::uint64_t counter, std::string d) {
    (void)crypt(c, counter, reinterpret_cast<std::uint8_t*>(d.data()), d.size(), true);
    return b64(reinterpret_cast<const std::uint8_t*>(d.data()), d.size());
}
}  // namespace

bool unb64(const std::string& s, std::string& out) {
    out.clear();
    unsigned v = 0;
    int bits = 0;
    for (char ch : s) {
        int d = ch >= 'A' && ch <= 'Z' ? ch - 'A' : ch >= 'a' && ch <= 'z' ? ch - 'a' + 26 : ch >= '0' && ch <= '9' ? ch - '0' + 52 : ch == '+' ? 62 : ch == '/' ? 63 : ch == '=' ? -2 : -1;
        if (d == -2) break;
        if (d < 0) return false;
        v = (v << 6) | static_cast<unsigned>(d);
        bits += 6;
        if (bits >= 8) { bits -= 8; out += static_cast<char>((v >> bits) & 0xff); }
    }
    return true;
}

void Ctrl::close() { if (fd >= 0) { ::close(fd); fd = -1; } }

bool Ctrl::send(std::uint16_t type, const std::string& payload) {
    std::string enc = payload;
    if (!enc.empty()) (void)crypt(c, local++, reinterpret_cast<std::uint8_t*>(enc.data()), enc.size(), true);
    std::string h(8, '\0');
    const std::uint32_t n = static_cast<std::uint32_t>(enc.size());
    h[0] = static_cast<char>(n >> 24); h[1] = static_cast<char>(n >> 16); h[2] = static_cast<char>(n >> 8); h[3] = static_cast<char>(n);
    h[4] = static_cast<char>(type >> 8); h[5] = static_cast<char>(type & 0xff);
    return fd >= 0 && send_all(fd, h + enc, Clock::now() + std::chrono::seconds(3));
}

bool Ctrl::recv(std::uint16_t& type, std::string& payload, int ms, bool& timeout) {
    timeout = false;
    if (fd < 0) return false;
    const auto end = Clock::now() + std::chrono::milliseconds(ms);
    std::string h;
    if (!read_n(fd, h, 8, end, timeout)) return false;
    const auto* u = reinterpret_cast<const unsigned char*>(h.data());
    const std::uint32_t n = (u[0] << 24) | (u[1] << 16) | (u[2] << 8) | u[3];
    type = static_cast<std::uint16_t>((u[4] << 8) | u[5]);
    if (n > 64 * 1024) return false;
    payload.clear();
    bool to2 = false;
    if (n && !read_n(fd, payload, n, Clock::now() + std::chrono::seconds(3), to2)) return false;
    if (!payload.empty()) (void)crypt(c, remote++, reinterpret_cast<std::uint8_t*>(payload.data()), payload.size(), false);
    return true;
}

SessionResult open_session(const SessionIn& in, Ctrl& ctrl) {
    SessionResult r;
    std::string regist, morning;
    if (!unhex(in.regist_key, regist) || regist.empty() || regist.size() > 16 || !unhex(in.rp_key, morning) || morning.size() != 16) { r.why = "keys"; return r; }
    std::string regist_hex;  // comme chiaki-ng : les octets jusqu'au premier zéro, en minuscules
    for (unsigned char ch : regist) { if (!ch) break; char b[3]; std::snprintf(b, sizeof b, "%02x", ch); regist_hex += b; }
    regist.resize(16, '\0');
    // 1. Demande de session : la PS5 rend un nonce (ou une raison de refus).
    int s = connect_to(in.ip, in.port, 3000);
    if (s < 0) { r.why = "no_answer"; return r; }
    char req[512];
    std::snprintf(req, sizeof req, "GET /sie/ps5/rp/sess/init HTTP/1.1\r\nHost: %s:%d\r\nUser-Agent: remoteplay Windows\r\nConnection: close\r\nContent-Length: 0\r\nRP-Registkey: %s\r\nRp-Version: 1.0\r\n\r\n",
                  in.ip.c_str(), in.port, regist_hex.c_str());
    int code = 0;
    std::string head, rest;
    const bool got = send_all(s, req, Clock::now() + std::chrono::seconds(3)) && read_head(s, Clock::now() + std::chrono::seconds(3), code, head, rest);
    ::close(s);
    if (!got) { r.why = "timeout"; return r; }
    if (code != 200) {
        r.reason = static_cast<unsigned>(std::strtoul(field(head, "RP-Application-Reason").c_str(), nullptr, 16));
        r.why = r.reason == 0x80108b10 ? "in_use" : "refused";
        return r;
    }
    std::string nonce;
    if (!unb64(field(head, "RP-Nonce"), nonce) || nonce.size() != 16) { r.why = "bad_response"; return r; }
    init_auth(ctrl.c, reinterpret_cast<const std::uint8_t*>(nonce.data()), reinterpret_cast<const std::uint8_t*>(morning.data()));
    std::memset(morning.data(), 0, morning.size());
    // 2. Canal de contrôle : clé d'association, appareil, système, débit et type de flux, chiffrés dans cet ordre.
    ctrl.local = ctrl.remote = 0;
    std::string did(32, '\0');
    const unsigned char pre[] = {0x00, 0x18, 0x00, 0x00, 0x00, 0x07, 0x00, 0x40, 0x00, 0x80};
    std::memcpy(did.data(), pre, sizeof pre);
    arc4random_buf(did.data() + sizeof pre, 32 - sizeof pre - 6);
    const std::string auth = enc_b64(ctrl.c, ctrl.local++, regist), did_b = enc_b64(ctrl.c, ctrl.local++, did), os = enc_b64(ctrl.c, ctrl.local++, std::string("Win10.0.0", 10)),
                      rate = enc_b64(ctrl.c, ctrl.local++, std::string(4, '\0')), stype = enc_b64(ctrl.c, ctrl.local++, std::string(1, static_cast<char>(in.codec >= 1 && in.codec <= 3 ? in.codec : 1)) + std::string(3, '\0'));  // 1 H.264, 2 H.265, 3 HDR
    ctrl.fd = connect_to(in.ip, in.port, 3000);
    if (ctrl.fd < 0) { r.why = "no_answer"; return r; }
    char creq[1024];
    std::snprintf(creq, sizeof creq,
                  "GET /sie/ps5/rp/sess/ctrl HTTP/1.1\r\nHost: %s:%d\r\nUser-Agent: remoteplay Windows\r\nConnection: keep-alive\r\nContent-Length: 0\r\nRP-Auth: %s\r\nRP-Version: 1.0\r\nRP-Did: %s\r\n"
                  "RP-ControllerType: 3\r\nRP-ClientType: 11\r\nRP-OSType: %s\r\nRP-ConPath: 1\r\nRP-PadProcNo: 3\r\nRP-StartBitrate: %s\r\nRP-StreamingType: %s\r\n\r\n",
                  in.ip.c_str(), in.port, auth.c_str(), did_b.c_str(), os.c_str(), rate.c_str(), stype.c_str());
    if (!send_all(ctrl.fd, creq, Clock::now() + std::chrono::seconds(3)) || !read_head(ctrl.fd, Clock::now() + std::chrono::seconds(3), code, head, rest)) { ctrl.close(); r.why = "timeout"; return r; }
    if (code != 200) {
        r.reason = static_cast<unsigned>(std::strtoul(field(head, "RP-Application-Reason").c_str(), nullptr, 16));
        r.why = r.reason == 0x80108b10 ? "in_use" : "refused";
        ctrl.close();
        return r;
    }
    std::string st;
    if (unb64(field(head, "RP-Server-Type"), st) && st.size() == 16) {
        (void)crypt(ctrl.c, ctrl.remote++, reinterpret_cast<std::uint8_t*>(st.data()), st.size(), false);
        r.server_type = static_cast<unsigned char>(st[0]);
    }
    if (!rest.empty()) { ctrl.close(); r.why = "bad_response"; return r; }  // la PS5 attend notre premier message
    // 3. L'identifiant de session arrive sur le canal ; on répond aux battements de cœur en attendant.
    const auto end = Clock::now() + std::chrono::seconds(10);
    while (Clock::now() < end) {
        std::uint16_t type = 0;
        std::string p;
        bool to = false;
        const int left = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count());
        if (!ctrl.recv(type, p, std::max(1, left), to)) break;
        if (type == kCtrlHeartbeatReq) { if (!ctrl.send(kCtrlHeartbeatRep, "")) break; continue; }
        if (type == kCtrlSessionId && p.size() >= 25) {
            std::string id = p.substr(1);
            bool good = true;
            for (char ch : id) good = good && ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '=' || ch == '+' || ch == '/');
            if (good && id.size() < 80) { r.session_id = id; r.ok = true; return r; }
        }
    }
    ctrl.close();
    r.why = "timeout";
    return r;
}

}  // namespace pbc::rp
