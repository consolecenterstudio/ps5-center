// SPDX-License-Identifier: GPL-3.0-or-later
// Découverte des appareils du réseau local (voir discover.hpp). Aucune bibliothèque : une requête DNS multicast (RFC 6762,
// réponses en unicast demandées) pour chaque sorte de service, et une recherche SSDP ; on lit les réponses quelques
// secondes, on regroupe par adresse. Rien n'est enregistré : l'utilisateur choisit ensuite, l'ajout reste celui d'avant.
#include "store/discover.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/util.hpp"

namespace pbc::store {

namespace {

struct Kind { const char* name; const char* type; };
constexpr Kind kKinds[] = {
    {"_smb._tcp.local", "smb"},       {"_sftp-ssh._tcp.local", "sftp"}, {"_ssh._tcp.local", "sftp"},
    {"_nfs._tcp.local", "nfs"},       {"_webdav._tcp.local", "webdav"}, {"_webdavs._tcp.local", "webdav"},
    {"_ftp._tcp.local", "ftp"},       {"_device-info._tcp.local", ""},
};

void put_name(std::string& out, const std::string& name) {
    std::size_t p = 0;
    while (p < name.size()) {
        const auto dot = name.find('.', p);
        const std::string label = name.substr(p, dot == std::string::npos ? std::string::npos : dot - p);
        out += static_cast<char>(label.size());
        out += label;
        if (dot == std::string::npos) break;
        p = dot + 1;
    }
    out += '\0';
}

std::string query_packet() {
    std::string q(12, '\0');
    q[5] = static_cast<char>(sizeof kKinds / sizeof kKinds[0]);  // nombre de questions
    for (const auto& k : kKinds) {
        put_name(q, k.name);
        q += '\0'; q += '\x0c';           // PTR
        q += '\x80'; q += '\x01';         // IN, réponse en unicast demandée (QU)
    }
    return q;
}

// Nom DNS à `p` (pointeurs de compression suivis, 20 au plus) ; `p` avance après le nom.
bool read_name(const std::string& m, std::size_t& p, std::string& out) {
    out.clear();
    std::size_t at = p;
    bool jumped = false;
    for (int hops = 0; hops < 20; ++hops) {
        if (at >= m.size()) return false;
        const unsigned char len = static_cast<unsigned char>(m[at]);
        if (len == 0) { if (!jumped) p = at + 1; return true; }
        if ((len & 0xC0) == 0xC0) {
            if (at + 1 >= m.size()) return false;
            const std::size_t to = ((len & 0x3F) << 8) | static_cast<unsigned char>(m[at + 1]);
            if (!jumped) p = at + 2;
            jumped = true;
            at = to;
            continue;
        }
        if (at + 1 + len > m.size()) return false;
        if (!out.empty()) out += '.';
        out.append(m, at + 1, len);
        at += 1 + len;
        if (!jumped) p = at;
    }
    return false;
}

struct Found {
    std::string name, model;
    std::map<std::string, int> services;  // sorte → port
};

std::string kind_of(const std::string& service_name) {
    for (const auto& k : kKinds) {
        const std::string n = k.name;
        if (service_name.size() >= n.size() && service_name.compare(service_name.size() - n.size(), n.size(), n) == 0) return k.type;
    }
    return "";
}

// Une réponse mDNS : instance (PTR) → sorte ; SRV : instance → cible + port ; A : cible → adresse ; TXT de
// _device-info : « model=… ». Ce qui n'a pas d'adresse A prend celle de l'expéditeur.
void parse_mdns(const std::string& m, const std::string& from, std::map<std::string, Found>& out) {
    if (m.size() < 12) return;
    auto u16 = [&](std::size_t p) { return (static_cast<unsigned char>(m[p]) << 8) | static_cast<unsigned char>(m[p + 1]); };
    const int qd = u16(4), records = u16(6) + u16(8) + u16(10);
    std::size_t p = 12;
    std::string name;
    for (int i = 0; i < qd; ++i) { if (!read_name(m, p, name)) return; p += 4; }
    std::map<std::string, std::string> inst_kind;              // instance → sorte
    std::map<std::string, std::pair<std::string, int>> srv;     // instance → (cible, port)
    std::map<std::string, std::string> addr;                    // cible → IPv4
    std::string model;
    for (int i = 0; i < records && p < m.size(); ++i) {
        if (!read_name(m, p, name) || p + 10 > m.size()) return;
        const int type = u16(p), rdlen = u16(p + 8);
        const std::size_t rd = p + 10;
        p = rd + static_cast<std::size_t>(rdlen);
        if (p > m.size()) return;
        if (type == 12) {  // PTR
            std::size_t q = rd;
            std::string inst;
            if (read_name(m, q, inst)) { const std::string k = kind_of(name); if (!k.empty() || name.find("_device-info") != std::string::npos) inst_kind[inst] = k; }
        } else if (type == 33 && rdlen > 6) {  // SRV
            std::size_t q = rd + 6;
            std::string target;
            if (read_name(m, q, target)) srv[name] = {target, u16(rd + 4)};
        } else if (type == 1 && rdlen == 4) {  // A
            char ip[INET_ADDRSTRLEN] = {0};
            ::inet_ntop(AF_INET, m.data() + rd, ip, sizeof ip);
            addr[name] = ip;
        } else if (type == 16 && name.find("_device-info") != std::string::npos) {  // TXT : model=…
            for (std::size_t q = rd; q < rd + static_cast<std::size_t>(rdlen);) {
                const std::size_t n = static_cast<unsigned char>(m[q]);
                const std::string kv = m.substr(q + 1, n);
                if (kv.rfind("model=", 0) == 0) model = kv.substr(6, 60);
                q += 1 + n;
            }
        }
    }
    for (const auto& [inst, kind] : inst_kind) {
        std::string ip = from;
        int port = 0;
        if (const auto s = srv.find(inst); s != srv.end()) {
            port = s->second.second;
            if (const auto a = addr.find(s->second.first); a != addr.end()) ip = a->second;
        }
        Found& f = out[ip];
        if (f.name.empty()) f.name = inst.substr(0, inst.find('.')).substr(0, 64);
        if (!kind.empty()) f.services[kind] = port;
    }
    if (!model.empty()) out[from].model = model;
}

// SSDP : « SERVER: Synology/DSM/… » ou un modèle dans l'en-tête ; seulement pour nommer un appareil déjà vu.
void parse_ssdp(const std::string& m, const std::string& from, std::map<std::string, std::string>& models) {
    std::size_t p = 0;
    while (p < m.size()) {
        const auto e = m.find("\r\n", p);
        const std::string line = m.substr(p, e == std::string::npos ? std::string::npos : e - p);
        std::string low = line;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (low.rfind("server:", 0) == 0) {
            const std::string v = line.substr(7);
            if (low.find("synology") != std::string::npos) models[from] = "Synology";
            else if (low.find("qnap") != std::string::npos) models[from] = "QNAP";
            else if (low.find("truenas") != std::string::npos || low.find("freenas") != std::string::npos) models[from] = "TrueNAS";
            else if (low.find("asustor") != std::string::npos) models[from] = "ASUSTOR";
            (void)v;
        }
        if (e == std::string::npos) break;
        p = e + 2;
    }
}

}  // namespace

Json discover_devices(int wait_ms) {
    std::map<std::string, Found> found;
    std::map<std::string, std::string> brands;
    const int md = ::socket(AF_INET, SOCK_DGRAM, 0), sd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (md >= 0) {
        const unsigned char ttl = 255;
        ::setsockopt(md, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(5353);
        ::inet_pton(AF_INET, "224.0.0.251", &to.sin_addr);
        const std::string q = query_packet();
        for (int i = 0; i < 2; ++i) ::sendto(md, q.data(), q.size(), 0, reinterpret_cast<sockaddr*>(&to), sizeof to);  // deux fois : UDP
    }
    if (sd >= 0) {
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(1900);
        ::inet_pton(AF_INET, "239.255.255.250", &to.sin_addr);
        const std::string q = "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: upnp:rootdevice\r\n\r\n";
        ::sendto(sd, q.data(), q.size(), 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
    }
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::clamp(wait_ms, 300, 8000));
    char buf[9000];
    while (true) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
        if (left <= 0) break;
        pollfd pf[2] = {{md, POLLIN, 0}, {sd, POLLIN, 0}};
        if (::poll(pf, 2, static_cast<int>(left)) <= 0) continue;
        for (int i = 0; i < 2; ++i) {
            if (pf[i].fd < 0 || !(pf[i].revents & POLLIN)) continue;
            sockaddr_in from{};
            socklen_t fl = sizeof from;
            const ssize_t n = ::recvfrom(pf[i].fd, buf, sizeof buf, 0, reinterpret_cast<sockaddr*>(&from), &fl);
            if (n <= 0) continue;
            char ip[INET_ADDRSTRLEN] = {0};
            ::inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
            const std::string msg(buf, static_cast<std::size_t>(n));
            if (i == 0) parse_mdns(msg, ip, found);
            else parse_ssdp(msg, ip, brands);
        }
    }
    if (md >= 0) ::close(md);
    if (sd >= 0) ::close(sd);
    Json out = Json::array();
    std::vector<std::pair<std::string, const Found*>> sorted;
    for (const auto& [ip, f] : found) if (!f.services.empty()) sorted.push_back({f.name.empty() ? ip : f.name, &f});
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [label, f] : sorted) {
        std::string ip;
        for (const auto& [k, v] : found) if (&v == f) ip = k;
        Json x = Json::object();
        x.set("host", ip);
        x.set("name", label);
        const auto b = brands.find(ip);
        x.set("model", !f->model.empty() ? f->model : b != brands.end() ? b->second : std::string());
        Json s = Json::array();
        for (const auto& [kind, port] : f->services) { Json y = Json::object(); y.set("type", kind); y.set("port", static_cast<std::int64_t>(port)); s.push(y); }
        x.set("services", s);
        out.push(x);
    }
    log("discover devices found=%zu", out.size());
    return out;
}

}  // namespace pbc::store
