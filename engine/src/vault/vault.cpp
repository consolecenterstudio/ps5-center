#include "vault/vault.hpp"

#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <unistd.h>

#include "bearssl.h"
#include "store/mega_crypto.hpp"

namespace pbc::vault {

namespace {

constexpr char kMagic[] = "PBCVAULT";
constexpr std::size_t kWrap = 12 + 32 + 16;

void be(Bytes& o, std::uint32_t v, int n) { for (int i = n - 1; i >= 0; --i) o += static_cast<char>(v >> (8 * i)); }
std::uint32_t rd(std::string_view s, std::size_t at, int n) {
    std::uint32_t v = 0;
    for (int i = 0; i < n; ++i) v = v << 8 | static_cast<unsigned char>(s[at + static_cast<std::size_t>(i)]);
    return v;
}

// Ce qui est lié à une enveloppe : format, coffre, laquelle des deux.
Bytes wrap_aad(const Bytes& id, char which) { return Bytes(kMagic, 8) + Bytes("\x00\x01", 2) + id + which; }

bool wrap(const Bytes& kek, const Bytes& id, char which, const Bytes& key, Bytes& out) {
    Bytes nonce;
    if (!random_bytes(12, nonce)) return false;
    out = nonce + seal(kek, nonce, wrap_aad(id, which), key);
    return out.size() == kWrap;
}
bool unwrap(const Bytes& kek, const Bytes& id, char which, const Bytes& w, Bytes& key) {
    return w.size() == kWrap && open(kek, w.substr(0, 12), wrap_aad(id, which), std::string_view(w).substr(12), key);
}
Bytes password_key(std::string_view password, const Bytes& salt, std::uint32_t rounds) { return store::mega::pbkdf2_sha512(password, salt, rounds, 32); }
Bytes code_key(const Bytes& code, const Bytes& salt) { return hkdf_sha256(code, salt, "pbc-vault 1 code", 32); }

Key header_key(std::string_view f) {
    auto at = [&](std::size_t p, std::size_t n) { return Bytes(f.substr(p, n)); };
    Key k;
    k.rounds = rd(f, 12, 4);
    k.id = at(16, 16);
    k.pw_salt = at(32, 16);
    k.pw_wrap = at(48, kWrap);
    k.rec_salt = at(108, 16);
    k.rec_wrap = at(124, kWrap);
    return k;
}

Err body(std::string_view f, const Bytes& key, Bytes& json) {
    Bytes fk = hkdf_sha256(key, Bytes(f.substr(184, 32)), "pbc-vault 1 file", 32);
    const bool ok = open(fk, Bytes(f.substr(216, 12)), f.substr(0, kHeader), f.substr(kHeader), json);
    wipe(fk);
    return ok ? Err::ok : Err::damaged;
}

}  // namespace

void wipe(Bytes& b) {
    if (b.empty()) return;  // rien à effacer (et jamais d'écriture dans une chaîne vide partagée)
    volatile char* p = &b[0];
    for (std::size_t i = 0; i < b.size(); ++i) p[i] = 0;
    b.clear();
}

bool random_bytes(std::size_t n, Bytes& out) {
    out.assign(n, '\0');
    const int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    std::size_t got = 0;
    while (fd >= 0 && got < n) {
        const ssize_t r = ::read(fd, &out[got], n - got);
        if (r <= 0) break;
        got += static_cast<std::size_t>(r);
    }
    if (fd >= 0) ::close(fd);
    if (got != n) out.clear();
    return got == n;
}

Bytes hkdf_sha256(const Bytes& key, const Bytes& salt, std::string_view info, std::size_t len) {
    br_hkdf_context hc;
    br_hkdf_init(&hc, &br_sha256_vtable, salt.data(), salt.size());
    br_hkdf_inject(&hc, key.data(), key.size());
    br_hkdf_flip(&hc);
    Bytes out(len, '\0');
    br_hkdf_produce(&hc, info.data(), info.size(), &out[0], len);
    return out;
}

Bytes seal(const Bytes& key, const Bytes& nonce, std::string_view aad, std::string_view plain) {
    Bytes out(plain);
    out.resize(plain.size() + kTag);
    br_poly1305_ctmul_run(key.data(), nonce.data(), &out[0], plain.size(), aad.data(), aad.size(), &out[plain.size()], br_chacha20_ct_run, 1);
    return out;
}

bool open(const Bytes& key, const Bytes& nonce, std::string_view aad, std::string_view sealed, Bytes& plain) {
    plain.clear();
    if (key.size() != 32 || nonce.size() != 12 || sealed.size() < kTag) return false;
    const std::size_t n = sealed.size() - kTag;
    Bytes data(sealed.substr(0, n));
    unsigned char tag[kTag];
    br_poly1305_ctmul_run(key.data(), nonce.data(), n ? &data[0] : nullptr, n, aad.data(), aad.size(), tag, br_chacha20_ct_run, 0);
    unsigned diff = 0;
    for (std::size_t i = 0; i < kTag; ++i) diff |= tag[i] ^ static_cast<unsigned char>(sealed[n + i]);
    if (diff) { wipe(data); return false; }  // rien de non vérifié n'est rendu
    plain = std::move(data);
    return true;
}

bool create(std::string_view password, std::uint32_t rounds, Key& out, std::string& recovery) {
    Key k;
    Bytes code;
    k.rounds = rounds;
    if (!password_ok(password) || rounds < kMinRounds || rounds > kMaxRounds || !random_bytes(32, k.key) || !random_bytes(16, k.id) || !random_bytes(16, k.rec_salt) || !random_bytes(20, code)) return false;
    Bytes rk = code_key(code, k.rec_salt);
    const bool ok = wrap(rk, k.id, 'R', k.key, k.rec_wrap) && rewrap(password, rounds, k);
    wipe(rk);
    if (ok) { recovery = code_text(code); out = k; }
    wipe(code);
    wipe(k.key);
    return ok;
}

bool rewrap(std::string_view password, std::uint32_t rounds, Key& k) {
    Bytes salt, w;
    if (!password_ok(password) || rounds < kMinRounds || rounds > kMaxRounds || !random_bytes(16, salt)) return false;
    Bytes pk = password_key(password, salt, rounds);
    const bool ok = wrap(pk, k.id, 'P', k.key, w);
    wipe(pk);
    if (ok) { k.rounds = rounds; k.pw_salt = salt; k.pw_wrap = w; }
    return ok;
}

bool password_opens(const Key& k, std::string_view password) {
    if (password.empty() || password.size() > kMaxPassword) return false;
    Bytes kek = password_key(password, k.pw_salt, k.rounds), key;
    const bool ok = unwrap(kek, k.id, 'P', k.pw_wrap, key) && key == k.key;
    wipe(kek);
    wipe(key);
    return ok;
}

bool new_code(Key& k, std::string& recovery) {
    Bytes code, salt, w;
    if (!random_bytes(20, code) || !random_bytes(16, salt)) return false;
    Bytes rk = code_key(code, salt);
    const bool ok = wrap(rk, k.id, 'R', k.key, w);
    wipe(rk);
    if (ok) { k.rec_salt = salt; k.rec_wrap = w; recovery = code_text(code); }
    wipe(code);
    return ok;
}

bool write(const Key& k, std::string_view json, Bytes& file) {
    Bytes salt, nonce;
    if (!k.valid() || json.empty() || json.size() > kMaxFile - kHeader - kTag || !random_bytes(32, salt) || !random_bytes(12, nonce)) return false;
    Bytes h(kMagic, 8);
    be(h, kFormat, 2);
    h += '\x01';
    h += '\0';
    be(h, k.rounds, 4);
    h += k.id + k.pw_salt + k.pw_wrap + k.rec_salt + k.rec_wrap + salt + nonce;
    be(h, static_cast<std::uint32_t>(json.size()), 4);
    if (h.size() != kHeader) return false;
    Bytes fk = hkdf_sha256(k.key, salt, "pbc-vault 1 file", 32);
    file = h + seal(fk, nonce, h, json);
    wipe(fk);
    return true;
}

Err check(std::string_view f) {
    if (f.size() > kMaxFile) return Err::too_big;
    if (f.size() < 12 || f.substr(0, 8) != std::string_view(kMagic, 8)) return Err::not_vault;
    if (rd(f, 8, 2) > kFormat) return Err::newer;
    if (rd(f, 8, 2) == 0 || f.size() < kHeader + kTag) return Err::not_vault;
    if (f[10] != 1 || f[11] != 0) return Err::newer;
    const std::uint32_t n = rd(f, 12, 4);
    if (n < kMinRounds || n > kMaxRounds) return Err::rounds;
    if (static_cast<std::uint64_t>(rd(f, 228, 4)) + kHeader + kTag != f.size()) return Err::not_vault;
    return Err::ok;
}

Err read(std::string_view f, std::string_view secret, bool is_code, Key& out, Bytes& json) {
    if (const Err e = check(f); e != Err::ok) return e;
    Key k = header_key(f);
    Bytes kek, code;
    if (is_code) {
        if (!code_parse(secret, code)) return Err::secret;
        kek = code_key(code, k.rec_salt);
        wipe(code);
    } else {
        if (secret.empty() || secret.size() > kMaxPassword) return Err::secret;
        kek = password_key(secret, k.pw_salt, k.rounds);
    }
    const bool ok = unwrap(kek, k.id, is_code ? 'R' : 'P', is_code ? k.rec_wrap : k.pw_wrap, k.key);
    wipe(kek);
    if (!ok) return Err::secret;
    const Err e = body(f, k.key, json);
    if (e == Err::ok) out = k;
    wipe(k.key);
    return e;
}

Err read_with_key(std::string_view f, const Bytes& key, Bytes& json) {
    const Err e = check(f);
    return e != Err::ok ? e : body(f, key, json);
}

std::uint32_t calibrate(int target_ms) {
    auto ms = [] { timespec t{}; ::clock_gettime(CLOCK_MONOTONIC, &t); return static_cast<std::int64_t>(t.tv_sec) * 1000 + t.tv_nsec / 1000000; };
    constexpr std::uint32_t probe = 40000;
    const std::int64_t t0 = ms();
    Bytes k = password_key("calibrage du coffre", Bytes(16, '\x5a'), probe);
    const std::int64_t took = ms() - t0 < 1 ? 1 : ms() - t0;
    wipe(k);
    const std::int64_t n = static_cast<std::int64_t>(probe) * target_ms / took / 10000 * 10000;
    return static_cast<std::uint32_t>(n < kMinRounds ? kMinRounds : n > 2000000 ? 2000000 : n);
}

bool password_ok(std::string_view p) {
    if (p.size() > kMaxPassword) return false;
    std::size_t n = 0;
    for (unsigned char c : p) n += (c & 0xC0) != 0x80;  // caractères, pas octets
    return n >= kMinPassword;
}

std::string propose_phrase() {
    // Deux syllabes simples par mot (70 × 70) : se lit et se tape dans toutes les langues, aucune liste à traduire.
    static const char cons[] = "bdfgklmnprstvz", vow[] = "aeiou";
    auto pick = [](unsigned n, unsigned& out) {
        for (Bytes b;;) {
            if (!random_bytes(1, b)) return false;
            const unsigned v = static_cast<unsigned char>(b[0]);
            if (v < 256 / n * n) { out = v % n; return true; }  // sans biais
        }
    };
    std::string s;
    for (int w = 0; w < 6;) {
        std::string word;
        for (int i = 0; i < 2; ++i) {
            unsigned c = 0, v = 0;
            if (!pick(14, c) || !pick(5, v)) return {};
            word += cons[c];
            word += vow[v];
        }
        bool bad = false;
        for (const char* x : {"kaka", "pipi", "nazi", "puta", "zizi", "fodi", "kuku", "nega", "mada", "pede", "bite", "teta", "popo", "kona"}) bad = bad || word == x;
        if (bad) continue;
        s += (w++ ? " " : "") + word;
    }
    return s;
}

namespace { constexpr char kB32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"; }

std::string code_text(const Bytes& c) {
    std::string out;
    std::uint32_t acc = 0;
    int bits = 0, n = 0;
    for (unsigned char b : c) {
        acc = acc << 8 | b;
        bits += 8;
        while (bits >= 5) { if (n && n % 4 == 0) out += '-'; out += kB32[acc >> (bits - 5) & 31]; bits -= 5; ++n; }
        acc &= (1u << bits) - 1;
    }
    return out;
}

bool code_parse(std::string_view t, Bytes& out) {
    out.clear();
    std::uint32_t acc = 0;
    int bits = 0, n = 0;
    for (char c : t) {
        if (c == '-' || c == ' ') continue;
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
        if (c == 'O') c = '0';
        if (c == 'I' || c == 'L') c = '1';
        const char* p = c ? std::strchr(kB32, c) : nullptr;
        if (!p || ++n > 32) { wipe(out); return false; }
        acc = acc << 5 | static_cast<std::uint32_t>(p - kB32);
        bits += 5;
        if (bits >= 8) { out += static_cast<char>(acc >> (bits - 8)); bits -= 8; acc &= (1u << bits) - 1; }
    }
    if (n != 32) { wipe(out); return false; }
    return true;
}

Bytes to_hex(const Bytes& b) {
    static const char x[] = "0123456789abcdef";
    Bytes o;
    for (unsigned char c : b) { o += x[c >> 4]; o += x[c & 15]; }
    return o;
}

bool from_hex(std::string_view h, Bytes& out) {
    out.clear();
    if (h.size() % 2) return false;
    auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (std::size_t i = 0; i < h.size(); i += 2) {
        if (v(h[i]) < 0 || v(h[i + 1]) < 0) { out.clear(); return false; }
        out += static_cast<char>(v(h[i]) << 4 | v(h[i + 1]));
    }
    return true;
}

}  // namespace pbc::vault
