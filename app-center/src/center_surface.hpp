#pragma once
// Surface de dessin de PS5 Center (lot 67) : la même que celle de Backup Center (app::Surface), avec en plus une mise en
// page en miroir pour l'arabe, prête mais COUPÉE (rtl_layout = false) en attendant la décision du propriétaire
// (docs/maquettes/arabe-tele-A-ou-C). Coupée, chaque appel passe tel quel (un test de booléen, rien d'autre).
// Allumée, et seulement quand l'interface est de droite à gauche, chaque rectangle, contour, image, voile, texte et
// découpe est placé à W - x - largeur ; le texte et les images gardent leur sens. Le code des écrans reste écrit « de
// gauche à droite » : rien à changer ailleurs, sauf les touches (◀ ▶, L1 / R1 des onglets : center_ui.cpp).
#include <cstdint>
#include <string_view>

#include "center_theme.hpp"
#include "gfx.hpp"

namespace center {

namespace layout {
// LE réglage : faux tant que le propriétaire n'a pas choisi « C » (aperçu Mac : --rtl-layout pour essayer).
inline bool rtl_layout = false;
// Miroir actif maintenant : réglage allumé ET interface de droite à gauche (arabe).
inline bool mirrored() { return rtl_layout && app::Surface::rtl(); }
}  // namespace layout

class Surface {
public:
    explicit Surface(app::Surface& s) : s_(s), m_(layout::mirrored()) {}
    std::uint32_t* pixels() const { return s_.pixels(); }
    bool mirrored() const { return m_; }

    void rect(int x, int y, int w, int h, std::uint32_t c, int radius = 0) { s_.rect(m_ ? W - x - w : x, y, w, h, exact_ ? c : theme::map(c), radius); }
    void outline(int x, int y, int w, int h, std::uint32_t c, int radius, int thickness) { s_.outline(m_ ? W - x - w : x, y, w, h, exact_ ? c : theme::map(c), radius, thickness); }
    // 2/12 : les vignettes du choix du thème, à leurs vraies couleurs (comme Backup Center) : rien n'est traduit.
    void exact_colors(bool on) { exact_ = on; s_.exact_colors(on); }
    void image(const app::Image& img, int x, int y, int w, int h, int radius = 0, unsigned alpha = 255) { s_.image(img, m_ ? W - x - w : x, y, w, h, radius, alpha); }
    void image_soft(const app::Image& img, int x, int y, int w, int h, unsigned alpha = 255) { s_.image_soft(img, m_ ? W - x - w : x, y, w, h, alpha); }
    void fade(int x, int y, int w, int h, std::uint32_t c, bool horizontal, bool opaque_first) {
        c = theme::map(c);
        if (!m_) { s_.fade(x, y, w, h, c, horizontal, opaque_first); return; }
        s_.fade(W - x - w, y, w, h, c, horizontal, horizontal ? !opaque_first : opaque_first);
    }
    int text(const app::Font& f, int x, int y, std::string_view s, app::FontSize size, std::uint32_t c, int max_w = 0) {
        if (!exact_) c = theme::map(c);
        if (rtl() && s.find(" · ") != std::string_view::npos) if (const int w = rtl_parts(f, x, y, s, size, c, max_w)) return w;
        if (!m_) return s_.text(f, x, y, s, size, c, max_w);
        s_.push_clip(0, 0, 0, 0);  // la largeur dessinée (troncature « … » comprise), sans rien dessiner
        const int w = s_.text(f, x, y, s, size, c, max_w);
        s_.pop_clip();
        s_.text(f, W - x - w, y, s, size, c, max_w);
        return w;
    }
    void push_clip(int x, int y, int w, int h) { s_.push_clip(m_ ? W - x - w : x, y, w, h); }
    void pop_clip() { s_.pop_clip(); }
    static int measure(std::string_view s, app::FontSize size) { return app::Surface::measure(s, size); }
    static int line_height(app::FontSize size) { return app::Surface::line_height(size); }
    static void set_rtl(bool rtl) { app::Surface::set_rtl(rtl); }
    static bool rtl() { return app::Surface::rtl(); }

private:
    bool exact_ = false;
    // Lot 79 : en arabe, un texte en morceaux (« 3 PS5 · 2 allumées · 1 à mettre à jour ») dont le premier commence par une
    // lettre latine était pris pour un texte de gauche à droite : les nombres passaient au voisin. Ici chaque morceau est
    // écrit seul et les morceaux vont de droite à gauche, dans la même largeur, au même endroit (rien n'est en miroir).
    // Rend 0 (texte écrit comme avant) sans lettre arabe, ou si le texte ne tient pas dans max_w.
    int rtl_parts(const app::Font& f, int x, int y, std::string_view s, app::FontSize size, std::uint32_t c, int max_w) {
        bool arabic = false;
        for (std::size_t i = 0; i + 1 < s.size() && !arabic; ++i) { const auto b = static_cast<unsigned char>(s[i]); arabic = b >= 0xD8 && b <= 0xDB; }
        if (!arabic) return 0;
        // Largeurs gardées (les mêmes textes reviennent à chaque image) : clé FNV-1a du texte et de sa taille.
        struct Kept { std::uint64_t key = 0; int w[8]; };
        static Kept kept[64];
        std::uint64_t key = 1469598103934665603ull + static_cast<std::uint64_t>(size);
        for (char ch : s) { key ^= static_cast<unsigned char>(ch); key *= 1099511628211ull; }
        Kept& k = kept[key & 63];
        const bool known = k.key == key;
        std::string_view part[8];
        int w[8], n = 0, total = 0;
        const int gap = measure(" · ", size);
        for (std::size_t from = 0; n < 8;) {
            const auto to = s.find(" · ", from);
            part[n] = s.substr(from, to == std::string_view::npos ? to : to - from);
            if (known) w[n] = k.w[n];
            else {
                s_.push_clip(0, 0, 0, 0);  // la largeur vraiment dessinée (formes arabes), sans rien dessiner
                w[n] = s_.text(f, x, y, part[n], size, c);
                s_.pop_clip();
            }
            total += w[n++];
            if (to == std::string_view::npos) break;
            from = to + 4;  // « · » : deux octets, entre deux espaces
            if (n == 8) return 0;
        }
        if (!known) { k.key = key; for (int i = 0; i < n; ++i) k.w[i] = w[i]; }
        total += gap * (n - 1);
        if (max_w && total > max_w) return 0;
        int right = (m_ ? W - x : x + total);
        for (int i = 0; i < n; ++i) {
            s_.text(f, right - w[i], y, part[i], size, c);
            right -= w[i];
            if (i + 1 < n) { s_.text(f, right - gap, y, " · ", size, c); right -= gap; }
        }
        return total;
    }
    static constexpr int W = app::screen_w;
    app::Surface& s_;
    const bool m_;
};

}  // namespace center
