// Le coffre (.pbcvault) : un JSON chiffré et authentifié, ouvert par un mot de passe ou par un code de secours.
// Conception : docs/CONCEPTION-coffre.md. Rien ici ne parle au reste du moteur : octets en entrée, octets en sortie.
//
// Format 1 (tout en gros-boutiste) :
//   0   « PBCVAULT »                    8
//   8   version du format               2
//   10  dérivation (1 : PBKDF2-HMAC-SHA512)  1
//   11  réservé (0)                     1
//   12  nombre de tours                 4
//   16  identifiant du coffre          16
//   32  sel du mot de passe            16
//   48  nonce, clé de coffre, étiquette  12 + 32 + 16   (enveloppe du mot de passe)
//   108 sel du code de secours         16
//   124 nonce, clé de coffre, étiquette  12 + 32 + 16   (enveloppe du code de secours)
//   184 sel du fichier                 32
//   216 nonce du contenu               12
//   228 longueur du contenu             4
//   232 contenu chiffré, puis étiquette 16
// L'en-tête entier (232 octets) est authentifié avec le contenu : un octet changé, rien n'est rendu.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace pbc::vault {

using Bytes = std::string;  // octets bruts

inline constexpr unsigned kFormat = 1;
inline constexpr std::size_t kHeader = 232, kTag = 16, kMaxFile = 4u << 20;
inline constexpr std::uint32_t kMinRounds = 210000, kMaxRounds = 5000000;
inline constexpr std::size_t kMinPassword = 12, kMaxPassword = 1024;  // caractères, puis octets

void wipe(Bytes& b);  // efface le contenu avant de le rendre (au mieux : le compilateur ne l'enlève pas)
bool random_bytes(std::size_t n, Bytes& out);  // système seulement ; faux plutôt qu'un hasard faible

Bytes hkdf_sha256(const Bytes& key, const Bytes& salt, std::string_view info, std::size_t len);
// ChaCha20-Poly1305 (RFC 8439). seal rend chiffré + étiquette ; open compare en temps constant.
Bytes seal(const Bytes& key32, const Bytes& nonce12, std::string_view aad, std::string_view plain);
bool open(const Bytes& key32, const Bytes& nonce12, std::string_view aad, std::string_view sealed, Bytes& plain);

// Ce qui reste le même d'un coffre à l'autre : la clé de coffre et ses deux enveloppes. Gardé sur la console (vault.key).
struct Key {
    Bytes key;    // 32 octets
    Bytes id;     // 16 octets
    std::uint32_t rounds = 0;
    Bytes pw_salt, pw_wrap;    // 16 et 60 octets
    Bytes rec_salt, rec_wrap;  // 16 et 60 octets
    bool valid() const { return key.size() == 32 && id.size() == 16 && rounds >= kMinRounds && rounds <= kMaxRounds && pw_salt.size() == 16 && pw_wrap.size() == 60 && rec_salt.size() == 16 && rec_wrap.size() == 60; }
};

// Nouvelle clé de coffre, enveloppée par le mot de passe et par un code de secours tiré au hasard (rendu une fois).
// LENT (dérivation) : jamais dans le fil HTTP.
bool create(std::string_view password, std::uint32_t rounds, Key& out, std::string& recovery);
bool rewrap(std::string_view password, std::uint32_t rounds, Key& k);  // changer le mot de passe : la clé reste (LENT)

bool password_opens(const Key& k, std::string_view password);  // le mot de passe ouvre-t-il cette clé ? (LENT)
bool new_code(Key& k, std::string& recovery);  // autre code de secours, même clé : les anciens fichiers gardent l'ancien code

bool write(const Key& k, std::string_view json, Bytes& file);

// Raisons d'un refus (codes, traduits par l'appelant) : not_vault (pas un coffre ou coupé), newer (format plus récent),
// rounds (nombre de tours hors bornes), too_big, secret (mot de passe ou code refusé), damaged (contenu modifié).
enum class Err { ok, not_vault, newer, rounds, too_big, secret, damaged };
Err check(std::string_view file);  // en-tête et tailles seulement, rapide
// Ouvrir avec le mot de passe (LENT) ou avec le code de secours (rapide). `k` : la clé et ses enveloppes.
Err read(std::string_view file, std::string_view secret, bool is_code, Key& k, Bytes& json);
Err read_with_key(std::string_view file, const Bytes& key, Bytes& json);  // sur la console qui l'a fait : vérification

std::uint32_t calibrate(int target_ms);  // tours pour environ ce temps ici, entre kMinRounds et 2 000 000

// Mot de passe assez long (en caractères) ? Phrase proposée : six mots prononçables tirés au hasard (73 bits environ).
bool password_ok(std::string_view p);
std::string propose_phrase();

// Code de secours : 32 signes (base 32 de Crockford) par groupes de 4. normalize accepte minuscules, espaces et tirets.
std::string code_text(const Bytes& code20);
bool code_parse(std::string_view text, Bytes& code20);

Bytes to_hex(const Bytes& b);
bool from_hex(std::string_view h, Bytes& out);

}  // namespace pbc::vault
