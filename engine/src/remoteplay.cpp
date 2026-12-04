// Assistant « Jouer à distance » (PS5 Center, docs/CONCEPTION-jeu-a-distance.md, R1) : ce que le moteur sait lire, rien d'autre.
// Il n'active rien, ne produit aucun code PIN et ne lit pas le registre. Aucun identifiant de compte dans la réponse : les écrans
// le lisent à part (/accounts), sur cette PS5 seulement. Lu à la demande ; jamais dans la boucle du moteur.
#include "engine.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "accounts/accounts.hpp"
#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "link/link.hpp"

namespace pbc {

namespace {
Gate rp_gate{"remoteplay"};
constexpr int kRemotePort = 9295;  // TCP, celui de l'association et de l'ouverture d'une session

// « open » : la PS5 répond sur ce port de sa propre adresse ; « closed » : refusé ; « unknown » : pas mesuré, ou pas de réponse.
// Le pare-feu de la console ou de la box n'est pas vu d'ici.
const char* port_state(const std::string& ip, int port) {
    const int s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return "unknown";
    ::fcntl(s, F_SETFL, ::fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<std::uint16_t>(port));
    const char* out = "unknown";
    if (::inet_pton(AF_INET, ip.c_str(), &a.sin_addr) == 1) {
        int err = ::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 ? 0 : errno;
        if (err == EINPROGRESS) {
            pollfd p{s, POLLOUT, 0};
            socklen_t n = sizeof err;
            if (::poll(&p, 1, 1500) <= 0 || ::getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &n) != 0) err = ETIMEDOUT;
        }
        out = err == 0 ? "open" : err == ECONNREFUSED ? "closed" : "unknown";
    }
    ::close(s);
    return out;
}

struct Read { std::string ip, user, port = "unknown"; std::vector<accounts::Account> accs; };
}  // namespace

Json Engine::remoteplay() {
    Json o = Json::object();
    if (!center_feature("remoteplay")) { if (!bounded::missed()) o.set("off", true); return o; }
    auto box = std::make_shared<Read>();
    if (!run_bounded(rp_gate, 5000, [box] {
            box->ip = link::local_ipv4();
            box->accs = accounts::list();
            box->user = foreground_user_hex();
            int port = kRemotePort;
#if !defined(PBCK_PS5)
            std::string t;  // Mac (essais) : le port essayé et qui est au premier plan
            port = fs::read(fs::host("/data/pbc-test-remoteplay-port"), t, 16) ? std::atoi(t.c_str()) : 0;
            (void)fs::read(fs::host("/data/pbc-test-user"), box->user, 64);
            if (port) box->port = port_state("127.0.0.1", port);
#else
            if (!box->ip.empty()) box->port = port_state(box->ip, port);
#endif
        })) { log("jouer à distance : pas de réponse"); return Json(); }
    Json accs = Json::array();
    for (const auto& a : box->accs) {
        Json x = Json::object();
        const bool on = a.account_id.size() > 2 && a.account_id.find_first_not_of("0x") != std::string::npos;
        x.set("name", a.name); x.set("activated", on); x.set("offline", on && a.account_source == "offline"); x.set("front", !box->user.empty() && a.user_id == box->user);
        accs.push(x);
    }
    o.set("address", box->ip == "127.0.0.1" ? std::string() : box->ip);
    o.set("accounts", accs);
    o.set("enabled", Json());  // activée ou non : clé inconnue de nous, on ne devine pas
    o.set("port", box->port);
    return o;
}

}  // namespace pbc
