// Lecture à distance, lot B : Takion (UDP 9296), BIG/BANG avec échange de clés ECDH secp256k1, puis gkcrypt.
// Porté de chiaki-ng (lib/src/takion.c, streamconnection.c, ecdh.c, gkcrypt.c, launchspec.c), AGPL-3.0 ; voir rp.hpp.
// Notes du protocole : docs/ESSAIS-ps5-center-0.4.md (§ 2 ter). Bloquant, délais bornés ; jamais sur un tic du moteur.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <atomic>
#include <functional>

#include "rp/rp.hpp"

namespace pbc::rp {

constexpr int kStreamPort = 9296;
constexpr std::uint32_t kTakionVersion = 12;  // PS5

// gkcrypt : clé de base et vecteur tirés du secret ECDH et de la clé de poignée de main ; GMAC de 4 octets par paquet.
struct Gk {
    std::uint8_t key_base[16]{}, iv[16]{}, gmac_base[16]{}, gmac_cur[16]{};
    std::uint64_t gmac_index = 0;
};
void gk_init(Gk& g, std::uint8_t index, const std::uint8_t handshake_key[16], const std::uint8_t secret[32]);
void gk_gmac(Gk& g, std::uint64_t key_pos, const std::uint8_t* buf, std::size_t n, std::uint8_t out[4]);
void gk_xor(const Gk& g, std::uint64_t key_pos, std::uint8_t* buf, std::size_t n);  // flux AES-CTR maison (déchiffrer l'AV)

// Protobuf minimal (TakionMessage) : ce que BIG, BANG et STREAMINFO demandent.
namespace pb {
void varint(std::string& o, std::uint64_t v);
void field_varint(std::string& o, int f, std::uint64_t v);
void field_bytes(std::string& o, int f, const std::string& v);
// Champs de premier niveau : `f` → valeur (varint) ou octets (longueur) ; faux si le message est abîmé.
struct Field { int num = 0, wire = 0; std::uint64_t v = 0; std::string bytes; };
bool parse(const std::string& in, std::vector<Field>& out);
}  // namespace pb

std::string launch_spec(const std::uint8_t handshake_key[16], int width, int height, int fps, int kbps, int mtu, int rtt, int codec = 1);

struct StreamResult {
    bool ok = false;
    std::string why;  // no_answer (pas de poignée de main), timeout, refused (BANG refuse), bad_sig, bad_response, keys
    bool version_accepted = false;
    std::uint32_t server_version = 0;
};
// Correction d'erreurs (fec.cpp) : Reed-Solomon de Cauchy, comme jerasure dans chiaki-ng. `units` : k données puis m parités
// de même taille ; fec_decode rend les données manquantes (faux : trop de pertes).
std::uint8_t fec_coef(unsigned i, unsigned j, unsigned m);
void fec_encode(const std::vector<std::string>& data, unsigned m, std::vector<std::string>& parity);
bool fec_decode(std::vector<std::string>& units, const std::vector<bool>& have, unsigned k, unsigned m);

// Lot D : la manette de la page (Gamepad API, ordre standard des boutons), envoyée à la PS5 comme une DualShock.
struct Pad {
    std::uint32_t buttons = 0;              // bit i : bouton i de la Gamepad API (0 croix, 1 rond, 2 carré, 3 triangle…)
    int lx = 0, ly = 0, rx = 0, ry = 0;     // -32768…32767 (haut = négatif)
    int l2 = 0, r2 = 0;                     // gâchettes, 0…255
    // Mouvement (téléphone : DeviceMotion/DeviceOrientation) : gyroscope en rad/s (±30), accélération en g (±5),
    // orientation en quaternion. Au repos : la gravité sur y, orientation neutre (comme chiaki-ng).
    float gyro[3] = {0, 0, 0}, accel[3] = {0, 1, 0}, orient[4] = {0, 0, 0, 1};
    // C16 : le pavé tactile, deux doigts au plus (comme chiaki-ng) : identifiant 0…127 (-1 : levé), x 0…1919, y 0…1079.
    struct Touch { int id = -1, x = 0, y = 0; } touch[2];
};
void pad_state_v12(const Pad& p, std::uint8_t out[0x1c]);           // le paquet d'état (sticks, capteurs au repos)
std::vector<std::string> pad_events(const Pad& before, const Pad& now);  // un événement par bouton qui a changé

// Lot C : ce que le flux donne. `on_header` une fois (SPS/PPS de STREAMINFO), puis `on_frame` par image complète (Annex B,
// `key` si elle contient une image IDR). Une image à qui manque une unité est sautée (correction d'erreurs : plus tard).
struct Sink {
    std::function<void(const std::string& header, int width, int height)> on_header;
    std::function<void(const std::string& frame, bool key)> on_frame;
    const std::atomic<bool>* stop = nullptr;  // vrai : on ferme tout
    const std::atomic<bool>* stop2 = nullptr; // un second arrêt (« Couper » dans le moteur)
    std::function<bool(Pad&)> pad;            // lot D : nouvelle manette ? (vrai : `Pad` rempli)
    // Le son : l'en-tête de STREAMINFO (voies, fréquence), puis chaque trame Opus nouvelle, dans l'ordre (doublons écartés).
    std::function<void(int channels, int rate)> on_audio_header;
    std::function<void(const std::string& opus)> on_audio;
    std::function<void(int left, int right)> on_rumble;  // vibrations de la PS5 (0…255 chacune)
    int max_ms = 0;                           // 0 : rien après l'échange de clés (lot B)
};
struct StreamStats { std::int64_t frames = 0, skipped = 0, bad_mac = 0, packets = 0, pad_states = 0, pad_events = 0, fec_fixed = 0, audio = 0; };

// Après open_session : poignée de main Takion, BIG (launchspec chiffrée par `ctrl.c`, clé ECDH signée), BANG vérifié,
// gkcrypt local (2) et distant (3) prêts. 15 s au plus. `local`, `remote` remplis si ok.
struct Quality { int width = 1280, height = 720, fps = 30, kbps = 10000; };  // C16 : ce que la launchspec demande
StreamResult open_stream(const std::string& ip, int port, const std::string& session_id, const Crypt& auth, Gk& local, Gk& remote, const Sink& sink = Sink(), StreamStats* stats = nullptr, int codec = 1, Quality quality = Quality());

}  // namespace pbc::rp
