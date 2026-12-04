#pragma once
// Ouverture du port de la liaison par Internet sur la box (C29a, docs/ETUDE-ps5upload-play-28-11.md idée n° 3) :
// UPnP (IGD, WANIPConnection / WANPPPConnection) d'abord, NAT-PMP ensuite, sans bibliothèque de plus. Et l'état de la
// box dit simplement : port ouvert, box derrière une autre box, adresse partagée par l'opérateur, ou rien à faire.
//
// Lecture : SSDP en multidiffusion (239.255.255.250:1900), description de la box en HTTP, SOAP pour l'adresse publique
// et la redirection ; NAT-PMP (RFC 6886) vers la passerelle, port 5351. Tout passe par le réseau de la maison : rien
// n'est demandé à un service extérieur. Rien n'est jamais ouvert d'autre que le port demandé, en TCP, vers cette PS5.
//
// Sur le Mac (essais), rien ne part sur le réseau réel : il faut donner une fausse box par PBC_PORTMAP_SSDP
// (« hôte:port » qui reçoit la recherche SSDP) ou PBC_PORTMAP_NATPMP (« hôte:port » de la passerelle NAT-PMP).
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <condition_variable>

#include "core/json.hpp"

namespace pbc::link::portmap {

struct State {
    std::string method;        // "upnp", "natpmp" ou vide (aucune box n'a répondu)
    bool mapped = false;       // le port est redirigé vers cette PS5
    std::uint16_t port = 0;
    std::string external_ip;   // adresse donnée par la box (peut être privée : box derrière une autre box)
    std::string box;           // nom de la box (UPnP : modèle), ou adresse de la passerelle
    std::string verdict;       // open, double_nat, cgnat, refused, no_box, off
    std::string error;
    std::string ipv6;          // une adresse IPv6 publique de cette PS5, s'il y en a (joignable sans box)
    std::int64_t at = 0;       // dernière tentative (Unix)
    Json to_json() const;
};

// Une tentative, bloquante (quelques secondes au plus) : ouvre `port` vers `local_ip` pour `lease_s` secondes.
State open(std::uint16_t port, const std::string& local_ip, int lease_s = 3600);
// Retire la redirection faite par `open` (même méthode).
void close(const State& s, std::uint16_t port);

// Ce que dit une adresse rendue par la box : privée (une autre box devant), partagée par l'opérateur (100.64/10).
std::string classify(const std::string& external_ip);
// Une adresse IPv6 publique (2000::/3) de cette machine, ou vide.
std::string public_ipv6();

// Fil de fond : rouvre le port toutes les 25 minutes tant que la liaison par Internet est activée. Léger : une
// tentative au démarrage, puis une par période ; rien pendant le rendu ni à chaque appel d'API (état gardé).
class Keeper {
public:
    ~Keeper() { stop(); }
    void configure(bool enabled, std::uint16_t port);
    void retry();              // à la demande (bouton « Réessayer »)
    State state() const;
    void stop();
private:
    void loop();
    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::thread th_;
    bool enabled_ = false, wake_ = false, quit_ = false;
    std::uint16_t port_ = 0;
    State st_;
};

}  // namespace pbc::link::portmap
