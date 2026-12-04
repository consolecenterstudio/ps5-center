#pragma once
// Fenêtres communes (2/12, le propriétaire : « si on a des pop-up de notifications d'un côté et de l'autre complètement
// différents, ça fait chelou ») : Backup Center et PS5 Center dessinent leurs fenêtres avec CE code. Seule la palette
// change : bleu pour Backup Center, violet pour PS5 Center. Les six règles (docs/maquettes « Fenêtres communes ») :
//   1. le titre dit sur quoi on agit (l'appelant) ;
//   2. la ligne choisie est remplie d'une teinte légère ET entourée de la couleur de l'appli (selected) ;
//   3. des groupes séparés par un filet, « Fermer » seul en dernier (separator) ;
//   4. ce qui efface est en rouge, juste avant « Fermer » (l'appelant, palette.bad) ;
//   5. la légende ✕ · ○ est dans la fenêtre, la hauteur suit le contenu (legend, legend_h) ;
//   6. le même cadre : bandeau de titre, coins, ombre, marges, taille de texte (frame).
// Gabarit sur la surface : app::Surface (Backup Center) ou center::Surface (PS5 Center, qui traduit ses couleurs dans
// le thème choisi). Rien n'est alloué ici en dehors du retour à la ligne de « Quoi de neuf » (une fenêtre à la fois).
#include <cstdint>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "gfx.hpp"
#include "i18n.hpp"

namespace app::win {

struct Palette {
    std::uint32_t panel, line, text, muted, accent, fill, bad, ok, warn, band, pad;  // pad : pastille des touches ✕ ○
    // Cartes des pages (Paramètres, Commencer : 2/12, la mise en page de PS5 Center) : fond, fond choisi, halo du choix,
    // titre de rubrique (petites capitales à la couleur de l'appli).
    std::uint32_t card = 0, card_focus = 0, halo = 0, head = 0;
};

inline constexpr int radius = 28, band_h = 96, legend_h = 64, row_h = 64, side = 40;

// Une carte opaque couvre ses lignes [y + r, y + h - r) : ce qui est dessiné dessous (ombre) ne l'est qu'autour de ce
// trou, en bandes ; le contour, vide à l'intérieur, seulement sur ses bandes. Même image au pixel près, moins de travail.
template <class S> void rect_around(S& s, int x, int y, int w, int h, std::uint32_t c, int r, int hx0, int hy0, int hx1, int hy1) {
    const int x1 = x + w, y1 = y + h;
    if (hy0 > y) { s.push_clip(x, y, w, hy0 - y); s.rect(x, y, w, h, c, r); s.pop_clip(); }
    if (y1 > hy1) { s.push_clip(x, hy1, w, y1 - hy1); s.rect(x, y, w, h, c, r); s.pop_clip(); }
    if (hx0 > x) { s.push_clip(x, hy0, hx0 - x, hy1 - hy0); s.rect(x, y, w, h, c, r); s.pop_clip(); }
    if (x1 > hx1) { s.push_clip(hx1, hy0, x1 - hx1, hy1 - hy0); s.rect(x, y, w, h, c, r); s.pop_clip(); }
}
template <class S> void outline_bands(S& s, int x, int y, int w, int h, std::uint32_t c, int r, int t) {
    if (h < 2 * r + 2 || w < 2 * r || t > r) { s.outline(x, y, w, h, c, r, t); return; }
    s.push_clip(x, y, w, r); s.outline(x, y, w, h, c, r, t); s.pop_clip();
    s.push_clip(x, y + h - r, w, r); s.outline(x, y, w, h, c, r, t); s.pop_clip();
    s.push_clip(x, y + r, t, h - 2 * r); s.outline(x, y, w, h, c, r, t); s.pop_clip();
    s.push_clip(x + w - t, y + r, t, h - 2 * r); s.outline(x, y, w, h, c, r, t); s.pop_clip();
}

// Règle 6 : panneau arrondi, ombre douce en quatre couches, bandeau du titre (band px), contour fin (rouge : danger).
template <class S> void frame(S& s, int x, int y, int w, int h, const Palette& p, int band = band_h, bool danger = false) {
    const bool holed = w >= 56 && h >= 58;
    for (int g = 4; g >= 1; --g) {
        if (holed) rect_around(s, x - g * 6, y - g * 6 + 10, w + g * 12, h + g * 12, rgb(0, 0, 0, 22), 34 + g * 6, x, y + 28, x + w, y + h - 28);
        else s.rect(x - g * 6, y - g * 6 + 10, w + g * 12, h + g * 12, rgb(0, 0, 0, 22), 34 + g * 6);
    }
    s.rect(x, y, w, h, p.panel, radius);
    if (band > 0) s.rect(x, y, w, band, danger ? rgb(255, 94, 91, 18) : p.band, radius);
    outline_bands(s, x, y, w, h, danger ? p.bad : p.line, radius, danger ? 3 : 2);
}

// Règle 2 : la ligne choisie d'une liste (x, w : la fenêtre ; y : le haut de la ligne, row_h - 10 de haut).
template <class S> void selected(S& s, int x, int y, int w, const Palette& p, bool danger) {
    s.rect(x + 24, y, w - 48, row_h - 10, p.fill, (row_h - 10) / 2);
    s.outline(x + 20, y - 4, w - 40, row_h - 2, danger ? p.bad : p.accent, (row_h - 2) / 2, 3);
}

// Règle 3 : le filet entre deux groupes.
template <class S> void separator(S& s, int x, int y, int w, const Palette& p) { s.rect(x + side, y, w - 2 * side, 2, p.line, 1); }

// 2/12 : le voile sous une fenêtre couvre TOUT l'écran. La bande de l'aide du bas (y >= 990) est d'abord effacée (band :
// le fond de l'écran), puis voilée comme le reste : avant, elle était repeinte par-dessus le voile, claire.
inline constexpr int help_band_y = 990;
template <class S> void veil(S& s, std::uint32_t band, std::uint32_t shade) {
    s.rect(0, help_band_y, screen_w, screen_h - help_band_y, band);
    s.rect(0, 0, screen_w, screen_h, shade);
}

// Une pastille de touche : la même dans les deux applis, en couleurs exactes (jamais traduites par un thème).
inline constexpr std::uint32_t key_pad = rgb(14, 18, 32), key_ring = rgb(120, 130, 160), key_text = rgb(240, 244, 255);

// Touches de la manette, à leurs vraies couleurs, sur une pastille : 0 croix, 1 rond, 2 carré, 3 triangle. pad : gardé pour
// les appelants ; 2/12, une seule forme dans les deux applis (key_pad).
template <class S> void glyph(S& s, int which, int x, int y, std::uint32_t pad) {
    (void)pad;
    static const std::uint32_t tone[4] = {rgb(122, 180, 255), rgb(255, 107, 107), rgb(243, 154, 215), rgb(63, 213, 176)};
    const std::uint32_t c = tone[which & 3];
    s.exact_colors(true);
    s.rect(x - 4, y - 4, 34, 34, key_pad, 17);
    s.outline(x - 4, y - 4, 34, 34, key_ring, 17, 1);
    if (which == 0) for (int i = 0; i < 14; ++i) { s.rect(x + 5 + i, y + 5 + i, 3, 3, c); s.rect(x + 18 - i, y + 5 + i, 3, 3, c); }
    if (which == 1) s.outline(x + 4, y + 4, 18, 18, c, 9, 3);
    if (which == 2) s.outline(x + 5, y + 5, 16, 16, c, 2, 3);
    if (which == 3) { for (int i = 0; i < 15; ++i) { s.rect(x + 12 - i / 2, y + 4 + i, 3, 3, c); s.rect(x + 12 + i / 2, y + 4 + i, 3, 3, c); } s.rect(x + 5, y + 17, 17, 3, c); }
    s.exact_colors(false);
}

// Règle 5 : la légende en bas de la fenêtre, sous un filet : ✕ ok · ○ close (ok vide : seulement ○).
template <class S> void legend(S& s, const Font& f, int x, int y, int w, int h, const std::string& ok, const std::string& close, const Palette& p) {
    s.rect(x + 24, y + h - legend_h, w - 48, 2, p.line, 1);
    int lx = x + side;
    if (!ok.empty()) {
        glyph(s, 0, lx, y + h - 46, p.pad);
        lx += 36 + s.text(f, lx + 36, y + h - 48, ok, small, p.muted) + 40;
    }
    glyph(s, 1, lx, y + h - 46, p.pad);
    s.text(f, lx + 36, y + h - 48, close, small, p.muted);
}

// ---- Pages (2/12) : la mise en page des Paramètres de PS5 Center, pour les deux applis ---------------------------------
inline constexpr int card_r = 22, page_bottom = 972;  // page_bottom : rien ne passe sous l'aide du bas

// Une carte : ombre, halo quand elle est choisie, fond, contour (le fond opaque couvre ses lignes [y + 22, y + h - 22) :
// ombre et halo ne sont calculés qu'autour, en bandes ; le contour, seulement sur ses bandes).
template <class S> void card(S& s, int x, int y, int w, int h, bool focus, const Palette& p, std::uint32_t bg_other = 0) {  // bg_other : un autre fond (carte éteinte…)
    const int t = focus ? 4 : 2;
    const std::uint32_t bg = focus ? p.card_focus : bg_other ? bg_other : p.card, oc = focus ? p.accent : p.line;
    if (w < 2 * card_r || h < 2 * card_r + 2) {
        if (focus) for (int g = 3; g >= 1; --g) s.rect(x - g * 5, y - g * 5, w + g * 10, h + g * 10, p.halo, 22 + g * 5);
        s.rect(x + 6, y + 10, w, h, rgb(0, 0, 0, 70), card_r);
        s.rect(x, y, w, h, bg, card_r);
        s.outline(x, y, w, h, oc, card_r, t);
        return;
    }
    const int hx0 = x, hy0 = y + card_r, hx1 = x + w, hy1 = y + h - card_r;
    if (focus) for (int g = 3; g >= 1; --g) rect_around(s, x - g * 5, y - g * 5, w + g * 10, h + g * 10, p.halo, 22 + g * 5, hx0, hy0, hx1, hy1);
    rect_around(s, x + 6, y + 10, w, h, rgb(0, 0, 0, 70), card_r, hx0, hy0, hx1, hy1);
    s.rect(x, y, w, h, bg, card_r);
    s.push_clip(x, y, w, card_r); s.outline(x, y, w, h, oc, card_r, t); s.pop_clip();
    s.push_clip(x, y + h - card_r, w, card_r); s.outline(x, y, w, h, oc, card_r, t); s.pop_clip();
    s.push_clip(x, y + card_r, t, h - 2 * card_r); s.outline(x, y, w, h, oc, card_r, t); s.pop_clip();
    s.push_clip(x + w - t, y + card_r, t, h - 2 * card_r); s.outline(x, y, w, h, oc, card_r, t); s.pop_clip();
}

// Une rubrique de la colonne de gauche : une pastille (carte basse), éclairée quand on est sur la colonne.
template <class S> void rubric(S& s, const Font& f, int x, int y, int w, const std::string& name, bool current, bool focus, const Palette& p) {
    card(s, x, y, w, 48, focus, p);
    s.text(f, x + 30, y + 4, name, body, current ? p.text : p.muted, w - 60);
}

// Les capitales d'un titre de rubrique (« AFFICHAGE »), dans toutes les langues qui en ont : latin (accents compris, et le
// vietnamien), grec, cyrillique ; le turc met un point sur le I. Les autres écritures passent telles quelles.
inline std::string upper(const std::string& in, bool turkish = false) {
    std::string out;
    out.reserve(in.size());
    auto put = [&](unsigned c) {
        if (c < 0x80) out += static_cast<char>(c);
        else if (c < 0x800) { out += static_cast<char>(0xC0 | (c >> 6)); out += static_cast<char>(0x80 | (c & 63)); }
        else { out += static_cast<char>(0xE0 | (c >> 12)); out += static_cast<char>(0x80 | ((c >> 6) & 63)); out += static_cast<char>(0x80 | (c & 63)); }
    };
    for (std::size_t i = 0; i < in.size();) {
        const unsigned char b = static_cast<unsigned char>(in[i]);
        unsigned c = b;
        std::size_t n = 1;
        if (b >= 0xF0) n = 4; else if (b >= 0xE0) { n = 3; c = b & 15; } else if (b >= 0xC0) { n = 2; c = b & 31; }
        if (n == 4 || i + n > in.size()) { out.append(in, i, n); i += n; continue; }
        for (std::size_t k = 1; k < n; ++k) c = (c << 6) | (static_cast<unsigned char>(in[i + k]) & 63);
        i += n;
        if (c == 'i' && turkish) c = 0x130;
        else if (c == 0x131) c = 'I';  // ı turc
        else if (c >= 'a' && c <= 'z') c -= 32;
        else if (c >= 0xE0 && c <= 0xFE && c != 0xF7) c -= 32;
        else if (c == 0xFF) c = 0x178;
        else if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) c &= ~1u;
        else if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) { if (!(c & 1)) c -= 1; }
        else if (c >= 0x1A0 && c <= 0x1B0 && (c == 0x1A1 || c == 0x1B0)) c -= 1;  // ơ ư
        else if (c >= 0x3B1 && c <= 0x3C9) c = c == 0x3C2 ? 0x3A3 : c - 32;
        else if (c >= 0x430 && c <= 0x44F) c -= 32;
        else if (c >= 0x450 && c <= 0x45F) c -= 80;
        else if (c >= 0x1EA0 && c <= 0x1EF9 && (c & 1)) c -= 1;  // vietnamien
        put(c);
    }
    return out;
}

// Le titre de la rubrique ouverte : petites capitales à la couleur de l'appli ; une phrase d'aide entière dessous (sub).
// Rend la hauteur prise.
template <class S> int heading(S& s, const Font& f, int x, int y, int w, const std::string& upper_title, const std::string& sub, const Palette& p);

// Un réglage, une étape : sa carte (titre, aide entière sur max_lines lignes au plus, valeur ou état à droite, en couleur quand
// c'est allumé ; mark : ✓ • ! devant le titre). y avance de la hauteur prise.
template <class S> void setting(S& s, const Font& f, int x, int& y, int w, bool focus, const Palette& p, const std::string& title, const std::string& help,
                                const std::string& value, std::uint32_t value_col, const std::string& mark = std::string(), std::uint32_t mark_col = 0, int max_lines = 2);

// Le choix du thème en vignettes (Backup Center, Paramètres › Général ; 2/12 : PS5 Center le reprend). Une vignette par
// palette, à ses vraies couleurs (accent : celui de l'appli), la choisie entourée ; le nom dessous. Rend la hauteur prise.
template <class S> std::vector<std::string> wrap(const std::string& text, FontSize sz, int max);  // plus bas
template <class S> int themes(S& s, const Font& f, int x, int y, int w, int chosen, bool use_app_accent, const Palette& p) {
    const int n = theme::count(), gap = 16, sw = std::min(150, (w - 48 - gap * (n - 1)) / n), sh = 112;
    for (int i = 0; i < n; ++i) {
        const Theme& t = theme::at(i);
        const std::uint32_t acc = use_app_accent ? t.app : t.accent, acc2 = use_app_accent ? t.app : t.accent2;
        const int sx = x + 24 + i * (sw + gap), sy = y;
        s.exact_colors(true);
        if (i == chosen) s.outline(sx - 5, sy - 5, sw + 10, sh + 10, acc, 18, 3);
        s.rect(sx, sy, sw, sh, t.bg, 14);
        s.rect(sx, sy, sw, sh / 2, t.top, 14);
        s.rect(sx + 12, sy + 16, sw - 24, 34, t.panel, 8);
        s.rect(sx + 20, sy + 27, sw / 3, 12, t.text, 6);
        s.rect(sx + 12, sy + 62, sw / 2, 34, acc, 17);
        s.rect(sx + 12 + sw / 2 + 10, sy + 70, 18, 18, acc2, 9);
        s.outline(sx, sy, sw, sh, t.line, 14, 1);
        s.exact_colors(false);
        // 3.2.60 (vu à la télé : « Contraste élevé » coupé au bord) : le nom tient sous sa vignette, sur deux lignes au plus.
        const auto nl = wrap<S>(tr(t.name), small, sw + gap - 4);
        for (std::size_t k = 0; k < nl.size() && k < 2; ++k) s.text(f, sx, sy + sh + 10 + static_cast<int>(k) * 28, nl[k], small, i == chosen ? p.text : p.muted, sw + gap - 4);
    }
    return sh + 78;
}

// Retour à la ligne au mot près (jamais de phrase coupée par « … ») ; '\n' : retour voulu.
template <class S> std::vector<std::string> wrap(const std::string& text, FontSize sz, int max) {
    std::vector<std::string> lines;
    std::string line, word;
    auto push_word = [&] {
        if (word.empty()) return;
        const std::string t = line.empty() ? word : line + " " + word;
        if (!line.empty() && S::measure(t, sz) > max) { lines.push_back(line); line = word; } else line = t;
        word.clear();
    };
    for (char c : text) {
        if (c == '\n') { push_word(); lines.push_back(line); line.clear(); continue; }
        if (c == ' ') push_word(); else word += c;
    }
    push_word();
    if (!line.empty()) lines.push_back(line);
    return lines;
}

template <class S> int heading(S& s, const Font& f, int x, int y, int w, const std::string& upper_title, const std::string& sub, const Palette& p) {
    s.text(f, x, y + 2, upper_title, small, p.head, w);
    if (sub.empty()) return 40;
    const auto lines = wrap<S>(sub, small, w);
    for (std::size_t i = 0; i < lines.size() && i < 3; ++i) s.text(f, x, y + 38 + static_cast<int>(i) * 30, lines[i], small, p.muted, w);
    return 40 + static_cast<int>(std::min<std::size_t>(lines.size(), 3)) * 30 + 8;
}

template <class S> void setting(S& s, const Font& f, int x, int& y, int w, bool focus, const Palette& p, const std::string& title, const std::string& help,
                                const std::string& value, std::uint32_t value_col, const std::string& mark, std::uint32_t mark_col, int max_lines) {
    const int vw = value.empty() ? 0 : S::measure(value, body), tx = x + 30 + (mark.empty() ? 0 : 40);
    const int room = std::max(200, x + w - 30 - (vw ? vw + 30 : 0) - tx);
    auto lines = help.empty() ? std::vector<std::string>() : wrap<S>(help, small, room);
    if (static_cast<int>(lines.size()) > max_lines) lines.resize(static_cast<std::size_t>(max_lines));  // la carte grandit avec l'aide
    const int h = lines.empty() ? 80 : 74 + static_cast<int>(lines.size()) * 30;
    card(s, x, y, w, h, focus, p);
    if (!mark.empty()) s.text(f, x + 30, y + (lines.empty() ? 20 : 16), mark, body, mark_col ? mark_col : p.muted);
    s.text(f, tx, y + (lines.empty() ? 20 : 16), title, body, p.text, room);
    for (std::size_t i = 0; i < lines.size(); ++i) s.text(f, tx, y + 58 + static_cast<int>(i) * 30, lines[i], small, p.muted, room);
    if (vw) s.text(f, x + w - 30 - vw, y + (h - 40) / 2, value, body, value_col ? value_col : p.text);
    y += h + 14;
}

// Une étape de Commencer (les deux applis, comme Backup Center) : ✓ • ! devant, le titre, sa ligne d'état en couleur, son
// explication entière (deux lignes au plus) et « Voir » à droite. y avance de la hauteur prise.
template <class S> void step(S& s, const Font& f, int x, int& y, int w, bool focus, const Palette& p, const std::string& mark, std::uint32_t mark_col,
                             const std::string& title, const std::string& state, std::uint32_t state_col, const std::string& why, const std::string& go) {
    const int gw = go.empty() ? 0 : S::measure(go, body), tx = x + 70, room = std::max(200, x + w - 30 - (gw ? gw + 30 : 0) - tx);
    auto lines = why.empty() ? std::vector<std::string>() : wrap<S>(why, small, room);
    if (lines.size() > 2) lines.resize(2);
    const int h = 16 + 42 + (state.empty() ? 0 : 30) + static_cast<int>(lines.size()) * 30 + 16;
    card(s, x, y, w, h, focus, p);
    s.text(f, x + 30, y + 16, mark, body, mark_col ? mark_col : p.muted);
    s.text(f, tx, y + 16, title, body, p.text, room);
    int ly = y + 58;
    if (!state.empty()) { s.text(f, tx, ly, state, small, state_col ? state_col : p.muted, room); ly += 30; }
    for (const auto& l : lines) { s.text(f, tx, ly, l, small, p.muted, room); ly += 30; }
    if (gw) s.text(f, x + w - 30 - gw, y + (h - 40) / 2, go, body, focus ? p.accent : p.muted);
    y += h + 14;
}

// « Quoi de neuf », à la façon d'Orbit : « Version X · date », le titre de la version, puis Nouveautés / Améliorations /
// Corrections et leurs points. E : tout type qui a version, date, title, added, improved, fixed (texte à traduire à
// l'affichage : tr() rend le texte tel quel s'il n'est pas au catalogue).
template <class S, class E> void changelog(S& s, const Font& f, const std::vector<E>& list, int x, int& y, int w, int bottom, const Palette& p) {
    auto part = [&](const char* label, std::uint32_t tone, const std::vector<std::string>& items) {
        if (items.empty() || y > bottom - 40) return;
        s.text(f, x, y, label, small, tone);
        y += 34;
        for (const auto& it : items) {
            const auto lines = wrap<S>(tr(it.c_str()), small, w - 60);
            for (std::size_t i = 0; i < lines.size(); ++i) {
                if (y > bottom - 30) return;
                s.text(f, x + 18, y, i == 0 ? "•" : "", small, p.muted);
                s.text(f, x + 44, y, lines[i], small, p.muted, w - 60);
                y += 30;
            }
            y += 4;
        }
        y += 6;
    };
    static const char* const months[] = {N_("janvier"), N_("février"), N_("mars"), N_("avril"), N_("mai"), N_("juin"), N_("juillet"), N_("août"), N_("septembre"), N_("octobre"), N_("novembre"), N_("décembre")};
    for (const auto& v : list) {
        if (y > bottom - 60) break;
        std::string date;
        int yy = 0, mm = 0, dd = 0;
        if (std::sscanf(v.date.c_str(), "%d-%d-%d", &yy, &mm, &dd) == 3 && mm >= 1 && mm <= 12) date = "  ·  " + trf("%d %s %d", dd, tr(months[mm - 1]), yy);
        s.text(f, x, y, trf("Version %s", v.version.c_str()) + date, body, p.accent, w);
        y += 42;
        if (!v.title.empty()) { s.text(f, x, y, tr(v.title.c_str()), body, p.text, w); y += 44; }
        part(tr("Nouveautés"), p.ok, v.added);
        part(tr("Améliorations"), p.accent, v.improved);
        part(tr("Corrections"), p.warn, v.fixed);
        y += 8;
    }
}

// ---- L'écran de départ (2/12) : commun aux deux applis, première installation seulement ----------------------------------
// La forme de « Quoi de neuf » : bandeau (titre, « 3 sur 4 », tirets de progression), une phrase, des lignes (pastille,
// titre, aide entière sur deux lignes au plus, bouton à droite), puis la légende ✕ · ○ · R1 dans la fenêtre. Les lignes
// et leurs actions sont celles de chaque appli ; ici, seulement la forme. La hauteur suit le contenu.
struct FirstRow {
    std::string icon, title, line, button;
    int kind = 0;  // 0 : bouton ; 1 : bouton principal (plein) ; 2 : fait (✓, en vert, sans cadre) ; 3 : aucun bouton
};
inline constexpr int first_w = 1240;

template <class S> int first_row_h(const FirstRow& r, int room) {
    const auto n = r.line.empty() ? std::size_t{0} : std::min<std::size_t>(2, wrap<S>(r.line, small, room).size());
    return std::max(96, 16 + 42 + static_cast<int>(n) * 30 + 16);
}

template <class S> void first_screen(S& s, const Font& f, const std::string& title, const std::string& sub, int index, int total, const std::vector<FirstRow>& rows,
                                     int focus, const std::string& ok, const std::string& later, const std::string& next, const Palette& p) {
    const int w = first_w, x = (screen_w - w) / 2, inner = w - 2 * side;
    auto bw_of = [](const FirstRow& r) { return r.kind == 3 || r.button.empty() ? 0 : S::measure(r.button, small) + 44; };
    auto room_of = [&](const FirstRow& r) { const int bw = bw_of(r); return inner - 30 - 56 - 20 - (bw ? bw + 20 : 0) - 24; };
    const auto sub_l = sub.empty() ? std::vector<std::string>() : wrap<S>(sub, small, inner);
    const int sub_h = sub_l.empty() ? 0 : static_cast<int>(std::min<std::size_t>(2, sub_l.size())) * 30 + 18;
    int rows_h = 0;
    for (const auto& r : rows) rows_h += first_row_h<S>(r, room_of(r)) + 14;
    const int h = band_h + 24 + sub_h + rows_h + 10 + legend_h, y = std::max(40, (screen_h - h) / 2 - 20);
    frame(s, x, y, w, h, p);
    // Le bandeau : le titre ; à droite « 3 sur 4 » et les tirets (le présent à la couleur de l'appli).
    const std::string step = trf("%d sur %d", index + 1, total);
    const int dots_w = total * 38 - 10, sw = S::measure(step, small), right = x + w - side;
    s.text(f, x + side, y + 26, title, large, p.text, w - 2 * side - sw - dots_w - 60);
    for (int i = 0; i < total; ++i) s.rect(right - dots_w + i * 38, y + 46, 28, 8, i == index ? p.accent : p.line, 4);
    s.text(f, right - dots_w - 24 - sw, y + 32, step, small, p.muted);
    int cy = y + band_h + 24;
    for (std::size_t i = 0; i < sub_l.size() && i < 2; ++i) s.text(f, x + side, cy + static_cast<int>(i) * 30, sub_l[i], small, p.muted, inner);
    cy += sub_h;
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const FirstRow& r = rows[static_cast<std::size_t>(i)];
        const int room = room_of(r), rh = first_row_h<S>(r, room), bw = bw_of(r), rx = x + side;
        const bool fo = i == focus;
        card(s, rx, cy, inner, rh, fo, p);
        s.rect(rx + 24, cy + (rh - 56) / 2, 56, 56, p.accent, 16);  // la pastille, à la couleur de l'appli
        s.text(f, rx + 24 + (56 - S::measure(r.icon, body)) / 2, cy + (rh - 56) / 2 + 8, r.icon, body, rgb(255, 255, 255));
        const int tx = rx + 24 + 56 + 20;
        s.text(f, tx, cy + 16, r.title, body, p.text, room);
        auto lines = r.line.empty() ? std::vector<std::string>() : wrap<S>(r.line, small, room);
        if (lines.size() > 2) lines.resize(2);
        for (std::size_t k = 0; k < lines.size(); ++k) s.text(f, tx, cy + 58 + static_cast<int>(k) * 30, lines[k], small, p.muted, room);
        if (bw) {
            const int bx = rx + inner - 24 - bw, by = cy + (rh - 48) / 2;
            if (r.kind == 1) s.rect(bx, by, bw, 48, p.accent, 24);
            else if (r.kind == 0) { s.rect(bx, by, bw, 48, fo ? p.fill : p.panel, 24); s.outline(bx, by, bw, 48, p.accent, 24, 2); }
            const std::string b = r.kind == 2 ? "\xE2\x9C\x93 " + r.button : r.button;
            s.text(f, bx + (bw - S::measure(b, small)) / 2, by + 9, b, small, r.kind == 1 ? rgb(255, 255, 255) : r.kind == 2 ? p.ok : p.accent);
        }
        cy += rh + 14;
    }
    // La légende : ✕ ok · ○ plus tard · R1 suivant (vide : absente).
    s.rect(x + 24, y + h - legend_h, w - 48, 2, p.line, 1);
    int lx = x + side;
    const int ly = y + h - 46;
    if (!ok.empty()) { glyph(s, 0, lx, ly, p.pad); lx += 36 + s.text(f, lx + 36, ly - 2, ok, small, p.muted) + 40; }
    if (!later.empty()) { glyph(s, 1, lx, ly, p.pad); lx += 36 + s.text(f, lx + 36, ly - 2, later, small, p.muted) + 40; }
    if (!next.empty()) {  // R1 : la pastille des touches, son texte clair en couleur exacte (lisible dans tous les thèmes)
        s.exact_colors(true);
        s.rect(lx - 4, ly - 4, 46, 34, key_pad, 17);
        s.outline(lx - 4, ly - 4, 46, 34, key_ring, 17, 1);
        s.text(f, lx + 19 - S::measure("R1", small) / 2, ly - 2, "R1", small, key_text);
        s.exact_colors(false);
        s.text(f, lx + 54, ly - 2, next, small, p.muted);
    }
}

}  // namespace app::win
