#include "link/portmap.hpp"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "core/http_client.hpp"
#include "core/util.hpp"
#include "link/link.hpp"

namespace pbc::link::portmap {

namespace {

constexpr const char* kDesc = "PS5 Center";

bool split_hostport(const std::string& v, std::string& host, std::uint16_t& port) {
    const auto c = v.rfind(':');
    if (c == std::string::npos) return false;
    host = v.substr(0, c);
    const long p = std::strtol(v.c_str() + c + 1, nullptr, 10);
    if (host.empty() || p <= 0 || p > 65535) return false;
    port = static_cast<std::uint16_t>(p);
    return true;
}

// Essais sur le Mac : seulement vers une fausse box donnée ; sur la PS5 : le vrai réseau de la maison.
bool ssdp_target(std::string& host, std::uint16_t& port, bool& multicast) {
    multicast = false;
    if (const char* e = std::getenv("PBC_PORTMAP_SSDP")) return split_hostport(e, host, port);
#if defined(PBCK_PS5)
    host = "239.255.255.250"; port = 1900; multicast = true;
    return true;
#else
    return false;
#endif
}

std::string tag(const std::string& xml, const std::string& name, std::size_t from = 0, std::size_t* end = nullptr) {
    // <name> ou <ns:name> ; le premier trouvé après `from`.
    std::size_t p = from;
    for (;;) {
        p = xml.find(name + ">", p);
        if (p == std::string::npos) return {};
        const std::size_t lt = xml.rfind('<', p);
        if (lt != std::string::npos && xml[lt + 1] != '/' && xml.find('>', lt) >= p) {
            const std::size_t start = p + name.size() + 1;
            const std::size_t close = xml.find("</", start);
            if (close == std::string::npos) return {};
            if (end) *end = close;
            std::string v = xml.substr(start, close - start);
            while (!v.empty() && std::isspace(static_cast<unsigned char>(v.back()))) v.pop_back();
            while (!v.empty() && std::isspace(static_cast<unsigned char>(v.front()))) v.erase(v.begin());
            return v;
        }
        p += name.size();
    }
}

// Recherche SSDP : l'adresse (LOCATION) de la description de la box, ou vide.
std::string ssdp_find(std::string& error) {
    std::string host;
    std::uint16_t port = 0;
    bool mc = false;
    if (!ssdp_target(host, port, mc)) { error.assign("test without fake router"); return {}; }  // code interne (Mac), jamais montré
    const int s = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) { error.assign("socket"); return {}; }  // code interne
    if (mc) { unsigned char ttl = 2; ::setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl); }
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    ::inet_pton(AF_INET, host.c_str(), &to.sin_addr);
    std::string location;
    for (const char* st : {"urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:service:WANIPConnection:1",
                           "urn:schemas-upnp-org:service:WANPPPConnection:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2"}) {
        const std::string msg = std::string("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: ") + st + "\r\n\r\n";
        ::sendto(s, msg.data(), msg.size(), 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
    }
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(2500);
    while (location.empty()) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count();
        if (left <= 0) break;
        pollfd p{s, POLLIN, 0};
        if (::poll(&p, 1, static_cast<int>(left)) <= 0) break;
        char buf[2048];
        const ssize_t n = ::recv(s, buf, sizeof buf - 1, 0);
        if (n <= 0) continue;
        std::string r(buf, static_cast<std::size_t>(n));
        std::string low = r;
        for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const auto l = low.find("\nlocation:");
        if (l == std::string::npos) continue;
        std::size_t a = l + 10, b = r.find('\r', a);
        if (b == std::string::npos) b = r.find('\n', a);
        std::string v = r.substr(a, b == std::string::npos ? std::string::npos : b - a);
        while (!v.empty() && v.front() == ' ') v.erase(v.begin());
        if (v.rfind("http://", 0) == 0) location = v;  // une box du réseau local, jamais en https ni ailleurs
    }
    ::close(s);
    if (location.empty()) error = "aucune box UPnP n'a répondu";
    return location;
}

std::string base_of(const std::string& url) {  // http://hôte:port
    const auto p = url.find('/', 7);
    return p == std::string::npos ? url : url.substr(0, p);
}

struct Igd { std::string control, service, name; };

bool igd_describe(const std::string& location, Igd& out, std::string& error) {
    http::Call c;
    c.url = location;
    c.timeout_s = 4;
    const http::Reply r = http::call(c, {}, 256u << 10);
    if (!r.ok()) { error = "description de la box illisible"; return false; }
    const std::string& x = r.body;
    out.name = tag(x, "modelName");
    if (out.name.empty()) out.name = tag(x, "friendlyName");
    for (const char* svc : {"WANIPConnection:2", "WANIPConnection:1", "WANPPPConnection:1"}) {
        const std::string want = std::string("urn:schemas-upnp-org:service:") + svc;
        const auto p = x.find(want + "<");
        if (p == std::string::npos) continue;
        std::string ctl = tag(x, "controlURL", p);
        if (ctl.empty()) continue;
        if (ctl.rfind("http://", 0) != 0) {
            std::string base = tag(x, "URLBase");
            if (base.empty()) base = base_of(location);
            while (!base.empty() && base.back() == '/') base.pop_back();
            ctl = base + (ctl.front() == '/' ? "" : "/") + ctl;
        }
        if (base_of(ctl) != base_of(location)) continue;  // la commande va à la même box, nulle part ailleurs
        out.control = ctl;
        out.service = want;
        return true;
    }
    error = "la box ne propose pas l'ouverture de port (UPnP)";
    return false;
}

http::Reply soap(const Igd& g, const std::string& action, const std::string& args) {
    http::Call c;
    c.method = "POST";
    c.url = g.control;
    c.timeout_s = 5;
    c.headers.push_back({"Content-Type", "text/xml; charset=\"utf-8\""});
    c.headers.push_back({"SOAPAction", "\"" + g.service + "#" + action + "\""});
    const std::string body = "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + action + " xmlns:u=\"" + g.service + "\">" + args +
        "</u:" + action + "></s:Body></s:Envelope>\r\n";
    return http::call(c, body, 64u << 10);
}

std::string add_args(std::uint16_t port, const std::string& ip, int lease) {
    const std::string p = std::to_string(port);
    return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + p + "</NewExternalPort><NewProtocol>TCP</NewProtocol>"
           "<NewInternalPort>" + p + "</NewInternalPort><NewInternalClient>" + ip + "</NewInternalClient><NewEnabled>1</NewEnabled>"
           "<NewPortMappingDescription>" + kDesc + "</NewPortMappingDescription><NewLeaseDuration>" + std::to_string(lease) + "</NewLeaseDuration>";
}

bool try_upnp(std::uint16_t port, const std::string& ip, int lease, State& st) {
    std::string err;
    const std::string loc = ssdp_find(err);
    if (loc.empty()) { st.error = err; return false; }
    Igd g;
    if (!igd_describe(loc, g, err)) { st.error = err; return false; }
    st.method = "upnp";
    st.box = g.name.empty() ? base_of(loc).substr(7) : g.name;
    const http::Reply e = soap(g, "GetExternalIPAddress", "");
    if (e.ok()) st.external_ip = tag(e.body, "NewExternalIPAddress");
    http::Reply a = soap(g, "AddPortMapping", add_args(port, ip, lease));
    if (!a.ok() && a.body.find("725") != std::string::npos) a = soap(g, "AddPortMapping", add_args(port, ip, 0));  // baux permanents seulement
    if (!a.ok()) {
        const std::string code = tag(a.body, "errorCode"), desc = tag(a.body, "errorDescription");
        if (code == "718") st.error = "le port est déjà pris par un autre appareil";
        else st.error = "la box refuse : " + (desc.empty() ? (a.error.empty() ? "code " + std::to_string(a.status) : a.error) : desc);
        return true;  // une box a répondu : son refus est l'état à montrer
    }
    st.mapped = true;
    return true;
}

// NAT-PMP : la passerelle (donnée pour les essais ; sinon celle de la box UPnP ou x.x.x.1 du réseau).
bool natpmp_gateway(std::string& host, std::uint16_t& port) {
    if (const char* e = std::getenv("PBC_PORTMAP_NATPMP")) return split_hostport(e, host, port);
#if defined(PBCK_PS5)
    const std::string ip = local_ipv4();
    const auto d = ip.rfind('.');
    if (d == std::string::npos) return false;
    host = ip.substr(0, d) + ".1";
    port = 5351;
    return true;
#else
    return false;
#endif
}

bool natpmp_ask(const std::string& host, std::uint16_t port, const unsigned char* req, std::size_t n, unsigned char* resp, std::size_t want) {
    const int s = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return false;
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    ::inet_pton(AF_INET, host.c_str(), &to.sin_addr);
    bool ok = false;
    for (int wait = 250; wait <= 2000 && !ok; wait *= 2) {  // RFC 6886 : 250 ms, doublé (raccourci : 4 essais)
        ::sendto(s, req, n, 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
        pollfd p{s, POLLIN, 0};
        if (::poll(&p, 1, wait) <= 0) continue;
        sockaddr_in from{};
        socklen_t fl = sizeof from;
        const ssize_t got = ::recvfrom(s, resp, want, 0, reinterpret_cast<sockaddr*>(&from), &fl);
        ok = got >= static_cast<ssize_t>(want) && from.sin_addr.s_addr == to.sin_addr.s_addr && resp[1] == (req[1] | 0x80);
    }
    ::close(s);
    return ok;
}

bool try_natpmp(std::uint16_t port, int lease, State& st) {
    std::string host;
    std::uint16_t gp = 0;
    if (!natpmp_gateway(host, gp)) return false;
    unsigned char q0[2] = {0, 0}, r0[12] = {};
    if (!natpmp_ask(host, gp, q0, 2, r0, 12)) return false;
    st.method = "natpmp";
    st.box = host;
    if (r0[2] == 0 && r0[3] == 0) { char ip[INET_ADDRSTRLEN] = {}; ::inet_ntop(AF_INET, r0 + 8, ip, sizeof ip); st.external_ip = ip; }
    unsigned char q[12] = {0, 2, 0, 0}, r[16] = {};
    q[4] = static_cast<unsigned char>(port >> 8); q[5] = static_cast<unsigned char>(port);
    q[6] = q[4]; q[7] = q[5];
    q[8] = static_cast<unsigned char>(lease >> 24); q[9] = static_cast<unsigned char>(lease >> 16);
    q[10] = static_cast<unsigned char>(lease >> 8); q[11] = static_cast<unsigned char>(lease);
    if (!natpmp_ask(host, gp, q, 12, r, 16)) { st.error = "la box ne répond plus"; return true; }
    const unsigned rc = (static_cast<unsigned>(r[2]) << 8) | r[3];
    const unsigned ext = (static_cast<unsigned>(r[10]) << 8) | r[11];
    if (rc != 0) { st.error = "la box refuse (code " + std::to_string(rc) + ")"; return true; }
    if (ext != port) { st.error = "la box a donné un autre port (" + std::to_string(ext) + ")"; return true; }
    st.mapped = true;
    return true;
}

}  // namespace

Json State::to_json() const {
    Json j = Json::object();
    j.set("method", method);
    j.set("mapped", mapped);
    j.set("port", static_cast<std::int64_t>(port));
    j.set("external_ip", external_ip);
    j.set("box", box);
    j.set("verdict", verdict);
    j.set("error", error);
    j.set("ipv6", !ipv6.empty());  // l'adresse elle-même n'est jamais montrée
    j.set("at", at);
    return j;
}

std::string classify(const std::string& ip) {
    in_addr a{};
    if (ip.empty() || ::inet_pton(AF_INET, ip.c_str(), &a) != 1) return {};
    const std::uint32_t v = ntohl(a.s_addr);
    if ((v >> 24) == 10 || (v >> 20) == 0xAC1 || (v >> 16) == 0xC0A8) return "double_nat";  // 10/8, 172.16/12, 192.168/16
    if ((v >> 22) == (0x6440u >> 6)) return "cgnat";                                           // 100.64/10
    return "public";
}

std::string public_ipv6() {
    std::string out;
    ifaddrs* ifs = nullptr;
    if (::getifaddrs(&ifs) != 0) return out;
    for (ifaddrs* i = ifs; i && out.empty(); i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET6 || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK)) continue;
        const auto* a = reinterpret_cast<sockaddr_in6*>(i->ifa_addr);
        if ((a->sin6_addr.s6_addr[0] & 0xE0) != 0x20) continue;  // 2000::/3 seulement (ni lien local, ni ULA)
        char ip[INET6_ADDRSTRLEN] = {};
        ::inet_ntop(AF_INET6, &a->sin6_addr, ip, sizeof ip);
        out = ip;
    }
    ::freeifaddrs(ifs);
    return out;
}

State open(std::uint16_t port, const std::string& local_ip, int lease_s) {
    State st;
    st.port = port;
    st.at = now_unix();
    st.ipv6 = public_ipv6();
    if (local_ip.empty()) { st.verdict = "no_box"; st.error = "pas de réseau local"; return st; }
    if (!try_upnp(port, local_ip, lease_s, st) || (!st.mapped && st.method.empty())) {
        State n = st;
        n.error.clear();
        if (try_natpmp(port, lease_s, n)) st = n;
    }
    const std::string kind = classify(st.external_ip);
    if (st.method.empty()) st.verdict = "no_box";
    else if (!st.mapped) st.verdict = "refused";
    else if (kind == "double_nat") st.verdict = "double_nat";
    else if (kind == "cgnat") st.verdict = "cgnat";
    else st.verdict = "open";
    log("portmap port=%u method=%s mapped=%d verdict=%s error=%s", static_cast<unsigned>(port), st.method.c_str(), st.mapped ? 1 : 0, st.verdict.c_str(), st.error.c_str());
    return st;
}

void close(const State& s, std::uint16_t port) {
    if (!s.mapped) return;
    if (s.method == "natpmp") {
        std::string host;
        std::uint16_t gp = 0;
        if (!natpmp_gateway(host, gp)) return;
        unsigned char q[12] = {0, 2, 0, 0, static_cast<unsigned char>(port >> 8), static_cast<unsigned char>(port), 0, 0, 0, 0, 0, 0}, r[16];
        natpmp_ask(host, gp, q, 12, r, 16);  // durée 0 : retirée
        return;
    }
    std::string err;
    const std::string loc = ssdp_find(err);
    Igd g;
    if (loc.empty() || !igd_describe(loc, g, err)) return;
    soap(g, "DeletePortMapping", "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(port) + "</NewExternalPort><NewProtocol>TCP</NewProtocol>");
}

void Keeper::configure(bool enabled, std::uint16_t port) {
    std::unique_lock<std::mutex> l(mu_);
    const bool changed = enabled != enabled_ || port != port_;
    enabled_ = enabled;
    const std::uint16_t old_port = port_;
    port_ = port;
    if (!th_.joinable() && enabled) th_ = std::thread([this] { loop(); });
    if (changed) {
        if (!enabled && st_.mapped) { const State s = st_; l.unlock(); close(s, old_port); l.lock(); }
        if (!enabled) { st_ = State(); st_.verdict = "off"; }
        wake_ = true;
        cv_.notify_all();
    }
}

void Keeper::retry() { std::lock_guard<std::mutex> l(mu_); wake_ = true; cv_.notify_all(); }

State Keeper::state() const { std::lock_guard<std::mutex> l(mu_); return st_; }

void Keeper::stop() {
    { std::lock_guard<std::mutex> l(mu_); quit_ = true; cv_.notify_all(); }
    if (th_.joinable()) th_.join();
}

void Keeper::loop() {
    std::unique_lock<std::mutex> l(mu_);
    for (;;) {
        if (quit_) return;
        if (enabled_) {
            const std::uint16_t port = port_;
            l.unlock();
            const State s = open(port, local_ipv4());
            l.lock();
            if (enabled_ && port_ == port) st_ = s;
        }
        wake_ = false;
        cv_.wait_for(l, std::chrono::minutes(25), [this] { return quit_ || wake_; });
    }
}

}  // namespace pbc::link::portmap
