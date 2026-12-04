// Ed25519 d'après TweetNaCl (domaine public : Bernstein, van Gastel, Janssen, Lange, Schwabe, Smetsers). Vérification seule ;
// essais : vecteurs de la RFC 8032 (tests/test_main.cpp). S hors de [0, L) est refusé (signature malléable).
#include "core/ed25519.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace pbc::ed25519 {
namespace {

using u8 = std::uint8_t;
using u64 = std::uint64_t;
using i64 = std::int64_t;
using gf = std::array<i64, 16>;

constexpr gf gf0{}, gf1{1};
constexpr gf D{0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070, 0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
constexpr gf D2{0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0, 0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
constexpr gf X{0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c, 0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
constexpr gf Y{0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
constexpr gf I{0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43, 0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};
constexpr u8 L[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};

// --- SHA-512 ---
constexpr u64 K[80] = {
    0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f, 0xe9b5dba58189dbbc, 0x3956c25bf348b538, 0x59f111f1b605d019, 0x923f82a4af194f9b, 0xab1c5ed5da6d8118,
    0xd807aa98a3030242, 0x12835b0145706fbe, 0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2, 0x72be5d74f27b896f, 0x80deb1fe3b1696b1, 0x9bdc06a725c71235, 0xc19bf174cf692694,
    0xe49b69c19ef14ad2, 0xefbe4786384f25e3, 0x0fc19dc68b8cd5b5, 0x240ca1cc77ac9c65, 0x2de92c6f592b0275, 0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5,
    0x983e5152ee66dfab, 0xa831c66d2db43210, 0xb00327c898fb213f, 0xbf597fc7beef0ee4, 0xc6e00bf33da88fc2, 0xd5a79147930aa725, 0x06ca6351e003826f, 0x142929670a0e6e70,
    0x27b70a8546d22ffc, 0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed, 0x53380d139d95b3df, 0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6, 0x92722c851482353b,
    0xa2bfe8a14cf10364, 0xa81a664bbc423001, 0xc24b8b70d0f89791, 0xc76c51a30654be30, 0xd192e819d6ef5218, 0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8,
    0x19a4c116b8d2d0c8, 0x1e376c085141ab53, 0x2748774cdf8eeb99, 0x34b0bcb5e19b48a8, 0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb, 0x5b9cca4f7763e373, 0x682e6ff3d6b2b8a3,
    0x748f82ee5defb2fc, 0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec, 0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915, 0xc67178f2e372532b,
    0xca273eceea26619c, 0xd186b8c721c0c207, 0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178, 0x06f067aa72176fba, 0x0a637dc5a2c898a6, 0x113f9804bef90dae, 0x1b710b35131c471b,
    0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc, 0x431d67c49c100d4c, 0x4cc5d4becb3e42b6, 0x597f299cfc657e2a, 0x5fcb6fab3ad6faec, 0x6c44198c4a475817};

u64 rot(u64 x, int n) { return (x >> n) | (x << (64 - n)); }

void sha512(u8 out[64], const std::string& in) {
    u64 h[8] = {0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1, 0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179};
    std::string m = in;
    const u64 bits = static_cast<u64>(in.size()) * 8;
    m += static_cast<char>(0x80);
    while (m.size() % 128 != 112) m += '\0';
    m.append(8, '\0');
    for (int i = 7; i >= 0; --i) m += static_cast<char>((bits >> (8 * i)) & 0xff);
    for (std::size_t p = 0; p < m.size(); p += 128) {
        u64 w[80];
        for (int i = 0; i < 16; ++i) {
            w[i] = 0;
            for (int k = 0; k < 8; ++k) w[i] = w[i] << 8 | static_cast<u8>(m[p + static_cast<std::size_t>(i * 8 + k)]);
        }
        for (int i = 16; i < 80; ++i)
            w[i] = (rot(w[i - 2], 19) ^ rot(w[i - 2], 61) ^ (w[i - 2] >> 6)) + w[i - 7] + (rot(w[i - 15], 1) ^ rot(w[i - 15], 8) ^ (w[i - 15] >> 7)) + w[i - 16];
        u64 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], x = h[7];
        for (int i = 0; i < 80; ++i) {
            const u64 t1 = x + (rot(e, 14) ^ rot(e, 18) ^ rot(e, 41)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
            const u64 t2 = (rot(a, 28) ^ rot(a, 34) ^ rot(a, 39)) + ((a & b) ^ (a & c) ^ (b & c));
            x = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += x;
    }
    for (int i = 0; i < 8; ++i)
        for (int k = 0; k < 8; ++k) out[i * 8 + k] = static_cast<u8>(h[i] >> (56 - 8 * k));
}

// --- corps GF(2^255 - 19) ---
void car(gf& o) {
    for (std::size_t i = 0; i < 16; ++i) {
        o[i] += i64{1} << 16;
        const i64 c = o[i] >> 16;
        if (i < 15) o[i + 1] += c - 1; else o[0] += 38 * (c - 1);
        o[i] -= c * 65536;
    }
}
void sel(gf& p, gf& q, int b) {
    const i64 c = ~(static_cast<i64>(b) - 1);
    for (std::size_t i = 0; i < 16; ++i) { const i64 t = c & (p[i] ^ q[i]); p[i] ^= t; q[i] ^= t; }
}
void pack(u8* o, const gf& n) {
    gf m, t = n;
    car(t); car(t); car(t);
    for (int j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (std::size_t i = 1; i < 15; ++i) { m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1); m[i - 1] &= 0xffff; }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        const int b = static_cast<int>((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        sel(t, m, 1 - b);
    }
    for (std::size_t i = 0; i < 16; ++i) { o[2 * i] = static_cast<u8>(t[i] & 0xff); o[2 * i + 1] = static_cast<u8>((t[i] >> 8) & 0xff); }
}
bool neq(const gf& a, const gf& b) { u8 c[32], d[32]; pack(c, a); pack(d, b); return std::memcmp(c, d, 32) != 0; }
int par(const gf& a) { u8 d[32]; pack(d, a); return d[0] & 1; }
void unpack(gf& o, const u8* n) {
    for (std::size_t i = 0; i < 16; ++i) o[i] = n[2 * i] + (static_cast<i64>(n[2 * i + 1]) << 8);
    o[15] &= 0x7fff;
}
gf add(const gf& a, const gf& b) { gf o; for (std::size_t i = 0; i < 16; ++i) o[i] = a[i] + b[i]; return o; }
gf sub(const gf& a, const gf& b) { gf o; for (std::size_t i = 0; i < 16; ++i) o[i] = a[i] - b[i]; return o; }
gf mul(const gf& a, const gf& b) {
    i64 t[31] = {0};
    for (std::size_t i = 0; i < 16; ++i) for (std::size_t j = 0; j < 16; ++j) t[i + j] += a[i] * b[j];
    for (std::size_t i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
    gf o;
    for (std::size_t i = 0; i < 16; ++i) o[i] = t[i];
    car(o); car(o);
    return o;
}
gf inv(const gf& i) { gf c = i; for (int a = 253; a >= 0; --a) { c = mul(c, c); if (a != 2 && a != 4) c = mul(c, i); } return c; }
gf pow2523(const gf& i) { gf c = i; for (int a = 250; a >= 0; --a) { c = mul(c, c); if (a != 1) c = mul(c, i); } return c; }

struct Pt { gf x, y, z, t; };
Pt plus(const Pt& p, const Pt& q) {
    const gf a = mul(sub(p.y, p.x), sub(q.y, q.x)), b = mul(add(p.x, p.y), add(q.x, q.y)), c = mul(mul(p.t, q.t), D2);
    gf d = mul(p.z, q.z);
    d = add(d, d);
    const gf e = sub(b, a), f = sub(d, c), g = add(d, c), h = add(b, a);
    return {mul(e, f), mul(h, g), mul(g, f), mul(e, h)};
}
void swap(Pt& p, Pt& q, int b) { sel(p.x, q.x, b); sel(p.y, q.y, b); sel(p.z, q.z, b); sel(p.t, q.t, b); }
Pt scalar(Pt q, const u8* s) {
    Pt p{gf0, gf1, gf1, gf0};
    for (int i = 255; i >= 0; --i) {
        const int b = (s[i / 8] >> (i & 7)) & 1;
        swap(p, q, b);
        q = plus(q, p);
        p = plus(p, p);
        swap(p, q, b);
    }
    return p;
}
void pack_pt(u8* r, const Pt& p) {
    const gf zi = inv(p.z), tx = mul(p.x, zi), ty = mul(p.y, zi);
    pack(r, ty);
    r[31] = static_cast<u8>(r[31] ^ (par(tx) << 7));
}
bool unpack_neg(Pt& r, const u8* p) {
    r.z = gf1;
    unpack(r.y, p);
    const gf y2 = mul(r.y, r.y), num = sub(y2, r.z), den = add(r.z, mul(y2, D)), den2 = mul(den, den), den4 = mul(den2, den2), den6 = mul(den4, den2);
    gf t = mul(mul(den6, num), den);
    t = pow2523(t);
    t = mul(mul(mul(t, num), den), den);
    r.x = mul(t, den);
    if (neq(mul(mul(r.x, r.x), den), num)) r.x = mul(r.x, I);
    if (neq(mul(mul(r.x, r.x), den), num)) return false;
    if (par(r.x) == (p[31] >> 7)) r.x = sub(gf0, r.x);
    r.t = mul(r.x, r.y);
    return true;
}
void reduce(u8* r) {  // 64 octets modulo L
    i64 x[64];
    for (int i = 0; i < 64; ++i) x[i] = r[i];
    for (int i = 0; i < 64; ++i) r[i] = 0;
    for (int i = 63; i >= 32; --i) {
        i64 carry = 0;
        int j = i - 32;
        for (; j < i - 12; ++j) {
            x[j] += carry - 16 * x[i] * L[j - (i - 32)];
            carry = (x[j] + 128) >> 8;
            x[j] -= carry * 256;
        }
        x[j] += carry;
        x[i] = 0;
    }
    i64 carry = 0;
    for (int j = 0; j < 32; ++j) { x[j] += carry - (x[31] >> 4) * L[j]; carry = x[j] >> 8; x[j] &= 255; }
    for (int j = 0; j < 32; ++j) x[j] -= carry * L[j];
    for (int i = 0; i < 32; ++i) { x[i + 1] += x[i] >> 8; r[i] = static_cast<u8>(x[i] & 255); }
}
}  // namespace

bool verify(const std::string& sig, const std::string& message, const std::string& key) {
    if (sig.size() != 64 || key.size() != 32) return false;
    const u8* s = reinterpret_cast<const u8*>(sig.data());
    const u8* k = reinterpret_cast<const u8*>(key.data());
    bool less = false;  // S < L
    for (int i = 31; i >= 0 && !less; --i) {
        if (s[32 + i] > L[i]) return false;
        if (s[32 + i] < L[i]) less = true;
    }
    if (!less) return false;
    Pt q;
    if (!unpack_neg(q, k)) return false;
    u8 h[64], t[32];
    sha512(h, sig.substr(0, 32) + key + message);
    reduce(h);
    Pt p = scalar(q, h);
    const Pt b = scalar(Pt{X, Y, gf1, mul(X, Y)}, s + 32);
    p = plus(p, b);
    pack_pt(t, p);
    return std::memcmp(t, s, 32) == 0;
}

}  // namespace pbc::ed25519
