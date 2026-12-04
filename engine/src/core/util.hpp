// Journal, empreintes, identifiants, temps.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

extern "C" {
#include "self_update_sha256.h"
}

namespace pbc {

// Message d'erreur à partie variable, traduisible par les applis (docs/MESSAGES-MOTEUR-A-REVOIR.md) :
// msgf("pas assez de place sur %s", label) donne le français rempli (journal, anciennes applis), puis, après \x1f, le
// texte fixe et ses paramètres séparés par \x1e. Le serveur le renvoie en "error" / "error_key" / "error_args".
// %s : texte ; %d : nombre (entier). i18n.py relève msgf("…") pour les catalogues.
inline void msgf_arg(std::string& filled, std::string& tail, const std::string& v) { filled += v; tail += '\x1e'; tail += v; }
inline void msgf_arg(std::string& filled, std::string& tail, const char* v) { msgf_arg(filled, tail, std::string(v ? v : "")); }
template <class N, class = decltype(static_cast<long long>(N{}))>
inline void msgf_arg(std::string& filled, std::string& tail, N v) { msgf_arg(filled, tail, std::to_string(static_cast<long long>(v))); }
inline void msgf_fill(const char*& f, std::string& filled) {
    while (*f) {
        if (f[0] == '%' && f[1] == '%') { filled += '%'; f += 2; continue; }
        if (f[0] == '%' && (f[1] == 's' || f[1] == 'd')) return;
        filled += *f++;
    }
}
inline std::string msgf(const char* fmt) { std::string out; const char* f = fmt; while (*f) { if (f[0] == '%' && f[1] == '%') { out += '%'; f += 2; } else out += *f++; } return out; }
template <class A, class... R>
std::string msgf(const char* fmt, const A& a, const R&... rest) {
    std::string filled, tail;
    const char* f = fmt;
    msgf_fill(f, filled);
    if (*f) { f += 2; msgf_arg(filled, tail, a); }
    ((msgf_fill(f, filled), (*f ? (f += 2, msgf_arg(filled, tail, rest)) : void())), ...);
    msgf_fill(f, filled);
    return filled + '\x1f' + fmt + tail;
}
// Le français seul d'un message (sans clé ni paramètres) : pour le journal et les comparaisons.
inline std::string msg_text(const std::string& m) { const auto p = m.find('\x1f'); return p == std::string::npos ? m : m.substr(0, p); }

// Une ligne « PBC2 … » : sur la console vers le journal système, sur le Mac vers stderr.
void log_line(const char* line);
// Journal aussi dans ce fichier (chemin hôte ; vide : arrêté). Appelé par le moteur une fois démarré pour de bon.
void set_log_file(const std::string& host_path);
// Chemin du journal sur fichier (vide si aucun) ; le précédent est ce chemin + « .1 ».
std::string log_file_path();
void log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

class Sha256 {
public:
    Sha256() { self_update_sha256_start(&h_); }
    void add(const void* p, std::size_t n) { self_update_sha256_add(&h_, p, n); }
    std::string hex() { unsigned char d[32]; char t[65]; self_update_sha256_finish(&h_, d); self_update_sha256_hex(d, t); return t; }
    // État du calcul en cours, pour reprendre une empreinte après un arrêt (même programme, même console).
    std::string state() const {
        static const char x[] = "0123456789abcdef";
        const unsigned char* p = reinterpret_cast<const unsigned char*>(&h_);
        std::string s;
        for (std::size_t i = 0; i < sizeof h_; ++i) { s += x[p[i] >> 4]; s += x[p[i] & 15]; }
        return s;
    }
    bool restore(const std::string& s) {
        if (s.size() != 2 * sizeof h_) return false;
        unsigned char* p = reinterpret_cast<unsigned char*>(&h_);
        auto v = [](char c) { return c >= 'a' ? c - 'a' + 10 : c - '0'; };
        for (std::size_t i = 0; i < sizeof h_; ++i) p[i] = static_cast<unsigned char>(v(s[2 * i]) << 4 | v(s[2 * i + 1]));
        return true;
    }
private:
    self_update_sha256 h_{};
};
std::string sha256_hex(std::string_view data);

std::string random_id(unsigned bytes = 8);  // hexadécimal
// Version du système de la console (« 3.21 », « 12.40 ») ; vide si inconnue. PBC_FIRMWARE la remplace (tests).
std::string firmware();
// Version système « 11.20 » → 1120 (comparaisons) ; 0 si illisible.
int firmware_number(const std::string& v);
std::int64_t now_unix();
std::string iso_time(std::int64_t unix_seconds);
// Nom de fichier sûr (sans '/', sans caractères de contrôle), pour les dossiers de sauvegarde.
std::string safe_name(std::string_view s, std::size_t max = 80);

// Compare deux versions « a.b.c » (« 01.000.039 ») : <0, 0, >0 — même règle que les mises à jour de l'app.
int compare_versions(const std::string& a, const std::string& b);

}  // namespace pbc
