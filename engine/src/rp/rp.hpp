// Lecture à distance (Remote Play) d'une PS5 : l'association par code PIN (« enregistrement »), côté client.
// Porté de chiaki-ng (lib/src/regist.c, lib/src/rpcrypt.c), AGPL-3.0 : https://github.com/streetpea/chiaki-ng
// Copyright (C) chiaki-ng et Chiaki (Florian Märkl et les contributeurs) ; licence dans licenses/chiaki-ng-LICENSE.txt.
// PS5 seulement (pas de PS4). Rien ici ne parle au reste du moteur : des octets, une adresse, un délai borné.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace pbc::rp {

constexpr int kPort = 9295;  // UDP (recherche) et TCP (enregistrement)

struct Crypt { std::uint8_t bright[16]{}, ambassador[16]{}; };

// Clé de l'enregistrement : la table PS5 à `key0_off` (< 0x20), puis le PIN mêlé aux 4 derniers octets.
bool init_regist(Crypt& c, const std::uint8_t ambassador[16], std::size_t key0_off, std::uint32_t pin);
// Ce que la PS5 reçoit pour retrouver l'« ambassadeur » (et son inverse, pour les essais).
bool aeropause(std::size_t key1_off, std::uint8_t out[16], const std::uint8_t ambassador[16]);
bool ambassador_from_aeropause(std::size_t key1_off, const std::uint8_t aeropause[16], std::uint8_t ambassador[16]);
bool make_iv(const Crypt& c, std::uint64_t counter, std::uint8_t iv[16]);  // HMAC-SHA256(ambassadeur ‖ compteur)[0..16]
// AES-128-CFB, clé `bright`, vecteur make_iv(counter), sur place.
bool crypt(const Crypt& c, std::uint64_t counter, std::uint8_t* buf, std::size_t n, bool encrypt);
void aes_cfb128(const std::uint8_t key[16], const std::uint8_t iv[16], std::uint8_t* buf, std::size_t n, bool encrypt);  // essais

// Le corps de la demande : 0x1e0 octets de remplissage (`pad`, au hasard), l'aeropause aux places prévues, puis l'en-tête
// intérieur chiffré (Client-Type, Np-AccountId en Base64 de 8 octets petit-boutistes).
std::string payload(const std::uint8_t ambassador[16], const std::uint8_t pad[0x1e0], const std::uint8_t account_id[8], std::uint32_t pin, Crypt& c);
std::string request_head(std::size_t payload_size);  // l'en-tête HTTP de la demande (comme les clients de Sony, défaut compris)

struct Registered {
    std::string regist_key, rp_key, mac, nickname;  // hexadécimal tel que la PS5 l'envoie, sauf le nom
    int key_type = 0;
};
struct Result {
    bool ok = false;
    // no_answer (rien ne répond à la recherche : écran « Associer un appareil » fermé, ou mauvaise adresse), refused (la PS5
    // refuse : mauvais PIN, compte, ou session), timeout, network, bad_response.
    std::string why;
    unsigned reason = 0;  // RP-Application-Reason de la PS5 (0x80108b..), 0 si absent
    Registered host;
};
// Recherche (SRC3/RES3, 3 s), demande (TCP, 3 s par étape) puis réponse déchiffrée. Bloquant : 10 s au plus en tout.
Result regist(const std::string& ip, int port, std::uint32_t pin, const std::uint8_t account_id[8]);

// ---- Session (0.4, lot A) : demande de session puis canal de contrôle (chiaki-ng : session.c, ctrl.c). ----
// Clés de session tirées du nonce de la PS5 et de la RP-Key (« morning ») : session_keys.cpp.
void init_auth(Crypt& c, const std::uint8_t nonce[16], const std::uint8_t morning[16]);

struct SessionIn {
    std::string ip;
    int port = kPort;
    std::string regist_key;  // hexadécimal, comme reçu à l'association
    std::string rp_key;      // 32 caractères hexadécimaux
    int codec = 1;           // RP-StreamingType : 1 H.264, 2 H.265, 3 H.265 HDR (et la launchspec du flux)
    int width = 1280, height = 720, fps = 30, kbps = 10000;  // C16 : la qualité demandée par la page (bornée par play)
};
// Le canal de contrôle ouvert : messages [taille u32][type u16][0 u16] puis la charge chiffrée (compteurs séparés).
class Ctrl {
public:
    Ctrl() = default;
    Ctrl(const Ctrl&) = delete;
    Ctrl& operator=(const Ctrl&) = delete;
    ~Ctrl() { close(); }
    bool send(std::uint16_t type, const std::string& payload);
    // Un message, `ms` au plus ; faux : rien dans le délai (`timeout`) ou canal fermé.
    bool recv(std::uint16_t& type, std::string& payload, int ms, bool& timeout);
    void close();
    int fd = -1;
    Crypt c;
    std::uint64_t local = 0, remote = 0;
};
struct SessionResult {
    bool ok = false;
    std::string why;  // refused (raison de la PS5), in_use, no_answer, timeout, network, bad_response, keys
    unsigned reason = 0;
    int server_type = -1;   // 2 : PS5
    std::string session_id; // donné par la PS5 sur le canal de contrôle
};
// Demande de session (3 s), puis canal de contrôle (3 s) ; attend l'identifiant de session (10 s au plus) en répondant aux
// battements de cœur. Bloquant ; `ctrl` reste ouvert si `ok`.
SessionResult open_session(const SessionIn& in, Ctrl& ctrl);
constexpr std::uint16_t kCtrlSessionId = 0x33, kCtrlHeartbeatReq = 0xfe, kCtrlHeartbeatRep = 0x1fe;

std::string b64(const std::uint8_t* p, std::size_t n);
bool unb64(const std::string& s, std::string& out);
bool account_bytes(const std::string& hex0x, std::uint8_t out[8]);  // « 0x0123… » → 8 octets petit-boutistes

}  // namespace pbc::rp
