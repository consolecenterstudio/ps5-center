// Lecture à distance : correction d'erreurs des images (FEC). La PS5 ajoute à chaque image `m` unités de parité, calculées
// comme jerasure (cauchy_original_coding_matrix, w = 8, GF(2^8) de polynôme 0x11d), voir chiaki-ng lib/src/fec.c (AGPL-3.0).
// Écrit ici sans jerasure : la matrice de Cauchy, puis l'inversion d'une matrice k×k dans GF(2^8).
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "rp/takion.hpp"

namespace pbc::rp {

namespace {
struct Gf {
    std::uint8_t exp[512], log[256];
    Gf() {
        unsigned x = 1;
        for (int i = 0; i < 255; ++i) {
            exp[i] = static_cast<std::uint8_t>(x);
            log[x] = static_cast<std::uint8_t>(i);
            x <<= 1;
            if (x & 0x100) x ^= 0x11d;
        }
        for (int i = 255; i < 512; ++i) exp[i] = exp[i - 255];
        log[0] = 0;
    }
    std::uint8_t mul(std::uint8_t a, std::uint8_t b) const { return a && b ? exp[log[a] + log[b]] : 0; }
    std::uint8_t inv(std::uint8_t a) const { return exp[255 - log[a]]; }  // a ≠ 0
};
const Gf& gf() { static const Gf g; return g; }
}  // namespace

std::uint8_t fec_coef(unsigned i, unsigned j, unsigned m) { return gf().inv(static_cast<std::uint8_t>(i ^ (m + j))); }  // 1 / (i ⊕ (m+j))

void fec_encode(const std::vector<std::string>& data, unsigned m, std::vector<std::string>& parity) {
    const unsigned k = static_cast<unsigned>(data.size());
    const std::size_t n = data.empty() ? 0 : data[0].size();
    parity.assign(m, std::string(n, '\0'));
    for (unsigned i = 0; i < m; ++i)
        for (unsigned j = 0; j < k; ++j) {
            const std::uint8_t c = fec_coef(i, j, m);
            for (std::size_t b = 0; b < n; ++b) parity[i][b] = static_cast<char>(parity[i][b] ^ gf().mul(c, static_cast<std::uint8_t>(data[j][b])));
        }
}

bool fec_decode(std::vector<std::string>& units, const std::vector<bool>& have, unsigned k, unsigned m) {
    // units : k données puis m parités, toutes de la même taille ; have[i] : reçue. Rend les données manquantes.
    if (units.size() != k + m || have.size() != k + m) return false;
    std::vector<unsigned> rows;
    for (unsigned i = 0; i < k + m && rows.size() < k; ++i) if (have[i]) rows.push_back(i);
    if (rows.size() < k) return false;
    bool missing = false;
    for (unsigned j = 0; j < k; ++j) missing = missing || !have[j];
    if (!missing) return true;
    const Gf& g = gf();
    // A (k×k) : la ligne de chaque unité reçue (identité pour une donnée, Cauchy pour une parité) ; on l'inverse.
    std::vector<std::uint8_t> a(k * k, 0), inv(k * k, 0);
    for (unsigned r = 0; r < k; ++r) {
        for (unsigned c = 0; c < k; ++c) a[r * k + c] = rows[r] < k ? (rows[r] == c ? 1 : 0) : fec_coef(rows[r] - k, c, m);
        inv[r * k + r] = 1;
    }
    for (unsigned c = 0; c < k; ++c) {  // Gauss-Jordan
        unsigned p = c;
        while (p < k && !a[p * k + c]) ++p;
        if (p == k) return false;
        if (p != c) for (unsigned x = 0; x < k; ++x) { std::swap(a[p * k + x], a[c * k + x]); std::swap(inv[p * k + x], inv[c * k + x]); }
        const std::uint8_t iv = g.inv(a[c * k + c]);
        for (unsigned x = 0; x < k; ++x) { a[c * k + x] = g.mul(a[c * k + x], iv); inv[c * k + x] = g.mul(inv[c * k + x], iv); }
        for (unsigned r = 0; r < k; ++r) {
            if (r == c || !a[r * k + c]) continue;
            const std::uint8_t f = a[r * k + c];
            for (unsigned x = 0; x < k; ++x) { a[r * k + x] ^= g.mul(f, a[c * k + x]); inv[r * k + x] ^= g.mul(f, inv[c * k + x]); }
        }
    }
    const std::size_t n = units[rows[0]].size();
    for (unsigned j = 0; j < k; ++j) {
        if (have[j]) continue;
        std::string out(n, '\0');
        for (unsigned r = 0; r < k; ++r) {
            const std::uint8_t c = inv[j * k + r];
            if (!c) continue;
            const std::string& src = units[rows[r]];
            for (std::size_t b = 0; b < n; ++b) out[b] = static_cast<char>(out[b] ^ g.mul(c, static_cast<std::uint8_t>(src[b])));
        }
        units[j] = std::move(out);
    }
    return true;
}

}  // namespace pbc::rp
