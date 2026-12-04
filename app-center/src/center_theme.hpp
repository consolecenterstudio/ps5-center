#pragma once
// Thèmes de PS5 Center à la télé (lot 79) : les 8 de Backup Center, même réglage du moteur (« theme »). « Nuit », le
// réglage par défaut, garde l'allure violette de PS5 Center, au pixel près ; les 7 autres prennent les couleurs de la
// palette de Backup Center (app::theme::at), avec leur violet d'appli (« app ») comme accent, comme la page web.
// Les écrans dessinent toujours avec les couleurs violettes : center::Surface les traduit, une fois par appel.
#include <cstdint>
#include <string_view>

#include "gfx.hpp"

namespace center::theme {

struct Pair { std::uint32_t ref, to; };  // couleur violette de référence (sans alpha) → couleur du thème
inline int current = 0;                  // 0 : Nuit (identité)
inline Pair table[24];
inline int count = 0;
inline std::uint32_t veil = 0, shadow = 0;
inline std::uint32_t top = 0, bottom = 0, glow = 0;

inline std::uint32_t rgb_of(std::uint32_t c) { return c & 0xFFFFFFu; }
inline std::uint32_t mix(std::uint32_t a, std::uint32_t b, int pct) {  // pct : part de b
    auto ch = [&](int s) { return (((a >> s) & 255) * (100 - pct) + ((b >> s) & 255) * pct) / 100; };
    return ch(0) | ch(8) << 8 | ch(16) << 16 | 0xFF000000u;
}
inline double luma(std::uint32_t c) {  // luminance relative (WCAG)
    auto f = [](unsigned v) {
        const double x = v / 255.0;
        if (x <= 0.03928) return x / 12.92;
        double y = (x + 0.055) / 1.055, r = 1;  // puissance 2,4 sans libm : y² × y^0,4 (racine 5e de y², Newton)
        const double y2 = y * y;
        for (int i = 0; i < 40; ++i) r = (4 * r + y2 / (r * r * r * r)) / 5;
        return y2 * r;
    };
    return 0.2126 * f(c & 255) + 0.7152 * f((c >> 8) & 255) + 0.0722 * f((c >> 16) & 255);
}
inline double contrast(std::uint32_t a, std::uint32_t b) {
    const double x = luma(a), y = luma(b);
    return (x > y ? x + 0.05 : y + 0.05) / (x > y ? y + 0.05 : x + 0.05);
}
// Plus lisible : rapprochée du texte jusqu'à 4,5:1 sur tous les fonds où elle sert.
inline std::uint32_t readable(std::uint32_t c, std::uint32_t text, const std::uint32_t* bg, int n) {
    for (int p = 0; p <= 100; p += 5) {
        const std::uint32_t m = mix(c, text, p);
        bool ok = true;
        for (int i = 0; i < n; ++i) ok = ok && contrast(m, bg[i]) >= 4.6;
        ok = ok && contrast(m, mix(bg[1], m, 20)) >= 4.55;  // sur sa propre teinte (pastilles, 50/255 sur la carte choisie)
        if (ok) return m;
    }
    return text;
}
inline std::uint32_t map(std::uint32_t c) {
    if (!current) return c;
    const std::uint32_t k = rgb_of(c), a = c & 0xFF000000u;
    if (k == 0xFFFFFFu) return a == 0xFF000000u ? c : (rgb_of(veil) | a);  // blanc plein : gardé ; voile : celui du thème
    if (k == 0) return rgb_of(shadow) | ((c >> 24) * (shadow >> 24) / 140 > 255 ? 255u : (c >> 24) * (shadow >> 24) / 140) << 24;
    for (int i = 0; i < count; ++i) if (table[i].ref == k) return rgb_of(table[i].to) | a;
    return c;
}
inline bool set(std::string_view id) {
    int at = -1;
    for (int i = 0; i < app::theme::count(); ++i) if (id == app::theme::at(i).id) at = i;
    if (at < 0 || at == current) return false;
    current = at;
    count = 0;
    if (!at) return true;
    const app::Theme& t = app::theme::at(at);
    using app::rgb;
    // Fonds où du texte est écrit : cartes, fond (haut et bas) et pastille teintée (couleur à 50/255 sur la carte choisie).
    const std::uint32_t bgs[] = {t.panel, t.panel2, t.top, t.bottom, t.bg};
    auto on_bgs = [&](std::uint32_t c) {
        return readable(c, t.text, bgs, 5);
    };
    auto add = [](std::uint32_t ref, std::uint32_t to) { table[count++] = {rgb_of(ref), to}; };
    const std::uint32_t muted = on_bgs(t.muted), body = mix(t.text, muted, 25), dark = rgb(20, 10, 46), white = rgb(255, 255, 255);
    add(rgb(26, 20, 58), t.panel); add(rgb(37, 28, 80), t.panel2); add(rgb(58, 46, 108), t.line); add(rgb(242, 238, 252), t.text);
    add(rgb(167, 160, 196), muted); add(rgb(110, 104, 136), t.muted); add(rgb(167, 123, 255), t.app);
    add(rgb(217, 200, 255), on_bgs(mix(t.app, t.text, 35))); add(rgb(95, 211, 154), on_bgs(t.ok)); add(rgb(240, 184, 103), on_bgs(t.warn));
    add(rgb(255, 123, 138), on_bgs(t.bad)); add(rgb(255, 190, 196), on_bgs(t.bad)); add(rgb(214, 206, 236), body); add(rgb(190, 180, 220), body);
    add(dark, contrast(dark, t.app) >= contrast(white, t.app) ? dark : white);
    add(rgb(22, 17, 48), mix(t.bg, t.panel, 50)); add(rgb(28, 20, 66), t.panel); add(rgb(40, 30, 88), t.panel2); add(rgb(12, 8, 30), t.bg2);
    veil = t.veil; shadow = t.shadow; top = t.top; bottom = t.bottom; glow = t.glow1;
    return true;
}

}  // namespace center::theme
