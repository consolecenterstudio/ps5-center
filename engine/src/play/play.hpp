// PS5 Center 0.4 « Jouer », étape 2 (prototype) : le jeu dans la page web. Un petit serveur https du moteur (port 52374,
// certificat fait sur la console, signé par elle-même), ouvert seulement quand on lance une partie et fermé 2 min après le
// dernier joueur ; la page décode la vidéo H.264 dans le navigateur (WebCodecs) et renvoie la manette (Gamepad API).
// La vidéo d'une vraie PS5 n'arrive pas encore : la session Remote Play (Takion) n'est pas portée. Sur le Mac, une mire
// (/data/pbc-test-play.h264) la remplace. Coupé par défaut (fonction « webplay »).
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <functional>
#include <string>
#include <vector>

#include "core/json.hpp"

namespace pbc::play {

// Certificat auto-signé ECDSA P-256 pour cette adresse (nom « PS5 Center », adresse IP dans subjectAltName), un an.
// `key32` : clé privée (32 octets), `der` : le certificat. Faux si le hasard du système manque.
bool make_cert(const std::string& ip, std::string& key32, std::string& der);

// Lot D : la manette du joueur (pas d'un spectateur), telle que la page l'envoie.
struct PadIn {
    std::uint32_t buttons = 0;
    int lx = 0, ly = 0, rx = 0, ry = 0, l2 = 0, r2 = 0;
    bool motion = false;                                  // la page envoie le mouvement du téléphone
    int gx = 0, gy = 0, gz = 0, ax = 0, ay = 1000, az = 0;  // milliradians/s, milli-g
    int ox = 0, oy = 0, oz = 0, ow = 10000;                // quaternion × 10 000
    int touch[2][3] = {{-1, 0, 0}, {-1, 0, 0}};           // C16 : pavé tactile, [identifiant (-1 : levé), x 0…1919, y 0…1079]
};
// C16 : la qualité que la page demande (adresse de la WebSocket : q=360|540|720|1080, fps=30|60, kbps=2000…50000).
struct Quality { int height = 720, fps = 30, kbps = 10000; };

// C29d : un invité qui joue (essai « multipad ») : une place 2…4, la même pour le même appareil (empreinte) tant qu'elle
// n'est pas rendue ; sa manette reste ici (jamais envoyée à la session de la PS5) ; le moteur la donne à sa manette virtuelle.
struct GuestPad {
    int slot = 0;
    std::string who, name;
    PadIn pad;
    std::int64_t at_ms = 0;   // dernière nouvelle (horloge monotone, ms)
    bool connected = false;   // sa page est ouverte
};

struct Stats {
    std::mutex mu;
    std::int64_t frames = 0, inputs = 0, clients = 0, watchers = 0;
    std::string last_input, issue, source;  // dernière manette (texte court), erreur de session, « test » ou « ps5 »
};

class Server {
public:
    // `test_file` : flux H.264 Annex B (Mac) ; vide sur la PS5 (pas encore de session).
    Server(std::uint16_t port, std::string key32, std::string der, std::string test_file);
    ~Server();
    bool start(std::string& error);  // ouvre le port (fil à part) ; faux : port occupé
    void stop();
    bool running() const;
    bool stopping() const;  // « Couper » demandé ; le port se ferme dans la demi-seconde
    // Un ticket à usage unique pour la page (adresse#ticket) ; « play » (la manette compte) ou « watch » (spectateur).
    std::string ticket(int seconds, const std::string& role = "play");
    Json state() const;
    // Étape 3 : les invitations valables ({id, role, until}) ; le moteur les garde sur le disque et les redonne ici.
    void set_invites(const Json& list);
    std::int64_t uses(const std::string& id) const;
    // C29b : la salle. Une invitation ouverte (lien ou code court) devient une demande avec le nom que la personne donne ;
    // l'hôte l'accepte ou la refuse (télé, web). room() : {locked, requests:[{id,name,role,at}], people:[{id,name,role}],
    // blocked:[{id,name,at}]} — jamais une adresse (un appareil est une empreinte). act : accept, refuse, block (une demande
    // ou quelqu'un de connecté), kick, unblock, lock, unlock. on_request : appelé hors verrou à chaque nouvelle demande.
    Json room() const;
    bool room_act(const std::string& action, const std::string& id, std::string& error);
    void set_room(bool locked, const Json& blocked);  // gardés par le moteur (play-room.json), redonnés à l'ouverture
    Json room_saved() const;                          // {locked, blocked:[{id,name,at}]} : ce que le moteur garde
    void set_on_request(std::function<void(const std::string& name, const std::string& role)> f);
    // Lot C : images de la vraie PS5. set_live une fois (SPS/PPS), push à chaque image ; set_issue : pourquoi ça s'arrête.
    void set_live(const std::string& header);
    void push(const std::string& frame, bool key);
    void set_audio(int channels, int rate);    // le son : l'en-tête de STREAMINFO
    void push_audio(const std::string& opus);  // une trame Opus
    void rumble(int left, int right);          // vibrations : envoyées au seul joueur
    void set_issue(const std::string& why);
    void expect_live();
    // H.265/HDR : la session démarre au premier joueur, avec le codec que son navigateur sait décoder (1 H.264, 2 H.265,
    // 3 H.265 HDR). `start` est appelé hors de tout verrou ; set_ended : la session est finie (un autre joueur la relance).
    void set_starter(std::function<void(int codec, Quality quality)> start);
    void set_ended();
    bool pad(PadIn& out, std::uint64_t& seen) const;
    // C29d : les invités 2 à 4 (essai « multipad », donné à l'ouverture) ; release_guest : la place est rendue (« Retirer »,
    // ou 30 s sans nouvelles, décidé par le moteur).
    void set_guests(bool on);
    std::vector<GuestPad> guests() const;
    void release_guest(int slot);  // une manette plus récente que `seen` ?  // une session démarre : la page l'attend (15 s) avant de dire « pas encore »  // pages ouvertes avec cette invitation depuis le démarrage
    std::uint16_t port() const { return port_; }

    struct Shared;  // l'état partagé avec les fils (jamais l'objet lui-même)

private:
    std::uint16_t port_;
    std::shared_ptr<Shared> s_;
};

}  // namespace pbc::play
