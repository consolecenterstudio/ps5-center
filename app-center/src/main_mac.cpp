// SPDX-License-Identifier: AGPL-3.0-or-later
// Aperçu de PS5 Center sur le Mac : la même interface que sur la télé, branchée sur un moteur (la console de
// démonstration qa/demo_console.py, jamais une vraie console), pilotée par une suite de touches, chaque écran en PNG.
//   center-preview --host 127.0.0.1 --token <jeton> --font font.rgba --assets dossier --out dossier --keys "r1,cross"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>
#include <sys/resource.h>

#include "center_model.hpp"
#include "center_start.hpp"
#include "center_ui.hpp"
#include "core/image.hpp"
#include "fonts.hpp"
#include "i18n.hpp"

using namespace app;

namespace {
std::vector<char> read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
Image rgba_image(const std::vector<char>& raw) {
    if (raw.size() <= 16) return {};
    std::uint32_t h[4];
    std::memcpy(h, raw.data(), 16);
    return {static_cast<int>(h[1]), static_cast<int>(h[2]), reinterpret_cast<const std::uint32_t*>(raw.data() + 16)};
}
std::uint32_t parse_key(const std::string& k) {
    struct { const char* n; std::uint32_t v; } map[] = {{"up", center::key::up}, {"down", center::key::down}, {"left", center::key::left}, {"right", center::key::right},
        {"cross", center::key::cross}, {"circle", center::key::circle}, {"square", center::key::square}, {"triangle", center::key::triangle},
        {"l1", center::key::l1}, {"r1", center::key::r1}, {"l2", center::key::l2}, {"r2", center::key::r2}, {"r3", center::key::r3}, {"l3", center::key::l3}, {"touchpad", center::key::touchpad}, {"options", center::key::options}};
    for (const auto& m : map) if (k == m.n) return m.v;
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    // --measure-start : temps de l'ouverture au premier écran rempli, et mémoire lue avant lui.
    const auto t_start = std::chrono::steady_clock::now();
    auto ms_since = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_start).count(); };
    std::size_t loaded_bytes = 0;  // ce qui est lu des fichiers avant le premier écran
    center::Endpoint ep;
    int measure = 0;  // --measure <secondes> : temps de dessin et appels au moteur, écran par écran
    bool ignore_api = false;
    pbc::Json preview_groups;  // --groups '{"groups":[…],"members":{…}}' : aperçu des groupes
    std::string font_path, out = "preview", keys, assets_dir, fonts_dir = "app/assets/fonts", i18n_dir = "engine/web/i18n", lang = "fr";
    for (int i = 1; i + 1 < argc; ++i) {
        if (!std::strcmp(argv[i], "--host")) ep.host = argv[++i];
        else if (!std::strcmp(argv[i], "--port")) ep.port = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--token")) ep.token = argv[++i];
        else if (!std::strcmp(argv[i], "--font")) font_path = argv[++i];
        else if (!std::strcmp(argv[i], "--out")) out = argv[++i];
        else if (!std::strcmp(argv[i], "--keys")) keys = argv[++i];
        else if (!std::strcmp(argv[i], "--assets")) assets_dir = argv[++i];
        else if (!std::strcmp(argv[i], "--fonts")) fonts_dir = argv[++i];
        else if (!std::strcmp(argv[i], "--i18n")) i18n_dir = argv[++i];
        else if (!std::strcmp(argv[i], "--lang")) lang = argv[++i];
        else if (!std::strcmp(argv[i], "--measure")) measure = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--groups")) { pbc::Json g; if (pbc::Json::parse(argv[++i], g)) preview_groups = g; }
    }
    bool measure_start = false;
    for (int i = 1; i < argc; ++i) if (!std::strcmp(argv[i], "--contrast")) {  // lot 79 : contraste des couleurs de texte, thème par thème
        using app::rgb;
        const struct { const char* n; std::uint32_t c; } txt[] = {{"texte", rgb(242, 238, 252)}, {"atténué", rgb(167, 160, 196)}, {"clair", rgb(217, 200, 255)}, {"ok", rgb(95, 211, 154)},
            {"alerte", rgb(240, 184, 103)}, {"erreur", rgb(255, 123, 138)}, {"note", rgb(214, 206, 236)}, {"onglet", rgb(190, 180, 220)}};
        double worst = 99;
        for (int t = 0; t < app::theme::count(); ++t) {
            center::theme::set(app::theme::at(t).id);
            using center::theme::map;
            const std::uint32_t p2 = map(rgb(37, 28, 80));
            for (const auto& x : txt) {
                const std::uint32_t c = map(x.c);
                const std::uint32_t bg[] = {map(rgb(26, 20, 58)), p2, t ? center::theme::top : rgb(15, 10, 44), t ? center::theme::bottom : rgb(7, 5, 26), center::theme::mix(p2, c, 20)};
                double m = 99;
                for (int b = 0; b < 5; ++b) if (b < 4 || (x.c != rgb(167, 160, 196) && x.c != rgb(242, 238, 252))) m = std::min(m, center::theme::contrast(c, bg[b]));
                if (m < 4.5) std::printf("%s / %s : %.2f\n", app::theme::at(t).id, x.n, m);
                worst = std::min(worst, m);
            }
            const double a = center::theme::contrast(map(rgb(20, 10, 46)), map(rgb(167, 123, 255)));
            if (a < 4.5) std::printf("%s / bouton : %.2f\n", app::theme::at(t).id, a);
            worst = std::min(worst, a);
        }
        std::printf("pire contraste : %.2f\n", worst);
        return 0;
    }
    for (int i = 1; i < argc; ++i) if (!std::strcmp(argv[i], "--ignore-api")) ignore_api = true;
    for (int i = 1; i < argc; ++i) if (!std::strcmp(argv[i], "--rtl-layout")) center::layout::rtl_layout = true;  // essai de la mise en page en miroir (arabe)
    for (int i = 1; i < argc; ++i) if (!std::strcmp(argv[i], "--measure-start")) measure_start = true;
    bool eager_fonts = false;  // mesure « avant » : toutes les polices avant le premier écran, comme en 0.1.0
    for (int i = 1; i < argc; ++i) if (!std::strcmp(argv[i], "--eager-fonts")) eager_fonts = true;
    // Premier affichage, comme sur la PS5 (lot 61) : le logo seul, avant l'atlas de texte et les polices.
    double t_shown = 0, mb_shown = 0;
    if (measure_start) {
        const std::vector<char> logo0 = read_file(assets_dir + "/logo.rgba");
        std::vector<std::uint32_t> splash(screen_w * screen_h);
        Surface s(splash.data());
        center::draw_splash(s, rgba_image(logo0));
        t_shown = ms_since(); mb_shown = logo0.size() / 1e6;
        loaded_bytes += logo0.size();
    }
    const std::vector<char> font_raw = read_file(font_path);
    if (font_raw.size() < 16) { std::fprintf(stderr, "police introuvable\n"); return 1; }
    Font font{rgba_image(font_raw)};
    loaded_bytes += font_raw.size();
    const double t_atlas = ms_since();
    const std::string code = lang;  // la langue voulue dit quelle police lire tout de suite (les polices avant le catalogue : voir center_start.hpp)
    static std::vector<unsigned char> font_cache(fonts::cache_bytes);
    static std::vector<std::vector<unsigned char>> font_data(fonts::slot_count);
    fonts::set_cache(font_cache.data(), font_cache.size());
    auto load_font = [&](unsigned i) {
        font_data[i] = [&] { auto r = read_file(fonts_dir + "/" + fonts::file_names[i]); return std::vector<unsigned char>(r.begin(), r.end()); }();
        if (!fonts::add(static_cast<fonts::Slot>(i), font_data[i].data(), font_data[i].size()))
            std::fprintf(stderr, "police de secours absente : %s\n", fonts::file_names[i]);
        return font_data[i].size();
    };
    unsigned next_font = 0;  // les autres polices : après le premier écran rempli, une par image
    for (unsigned i = 0; i < fonts::slot_count; ++i) if (eager_fonts || center::start::needed_first(static_cast<fonts::Slot>(i), code)) loaded_bytes += load_font(i);
    const fonts::Slot heavy = eager_fonts ? fonts::slot_count : center::start::heavy_slot(code);  // idéogrammes : après le premier affichage
    if (heavy != fonts::slot_count) fonts::expect(heavy);
    auto load_rest = [&] {
        while (next_font < fonts::slot_count && (center::start::needed_first(static_cast<fonts::Slot>(next_font), code) || !font_data[next_font].empty())) ++next_font;
        if (next_font < fonts::slot_count) { (void)load_font(next_font); ++next_font; return true; }
        return false;
    };
    const double t_fonts = ms_since();
    i18n::init(i18n_dir, lang);
    if (lang != "auto") i18n::force(i18n::resolve(lang));
    fonts::set_language(i18n::current().code);
    const double t_i18n_first = ms_since();

    const double t_i18n = t_i18n_first;
    const std::vector<char> logo_raw = read_file(assets_dir + "/logo.rgba"), ps5_raw = read_file(assets_dir + "/device-ps5.rgba");
    loaded_bytes += logo_raw.size() + ps5_raw.size();
    center::Model model(ep);
    center::Ui ui(model, font);
    ui.set_logo(rgba_image(logo_raw));
    ui.set_ps5(rgba_image(ps5_raw));
    for (int i = 1; i + 1 < argc; ++i) if (!std::strcmp(argv[i], "--engine-state")) ui.set_engine(static_cast<center::Ui::Engine>(std::atoi(argv[i + 1])));  // aperçu : écran « pas de moteur »
    if (ignore_api) model.ignore_api();
    if (preview_groups.is_object()) model.preview_groups(preview_groups);
    model.start();

    std::vector<std::uint32_t> frame(screen_w * screen_h);
    using clock = std::chrono::steady_clock;
    const auto t0 = clock::now();
    auto now = [&] { return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(clock::now() - t0).count()) + 1; };
    auto settle = [&](int ms) {
        const auto end = clock::now() + std::chrono::milliseconds(ms);
        // Comme sur la console : on redessine quand l'interface le demande (une jaquette n'est demandée qu'au dessin).
        while (clock::now() < end) { if (ui.update({}, now())) { Surface s(frame.data()); ui.draw(s); } std::this_thread::sleep_for(std::chrono::milliseconds(60)); }
    };
    int shot = 0;
    auto snap = [&](const std::string& name) {
        Surface s(frame.data());
        ui.draw(s);
        std::string png;
        pbc::image::encode_png(frame.data(), screen_w, screen_h, png);
        char path[512];
        std::snprintf(path, sizeof path, "%s/%02d-%s.png", out.c_str(), shot++, name.c_str());
        std::ofstream(path, std::ios::binary).write(png.data(), static_cast<std::streamsize>(png.size()));
        std::printf("%s\n", path);
    };
    if (measure_start) {  // jusqu'au premier écran rempli (consoles relevées), dessin compris
        const double t_images = ms_since();
        if (heavy != fonts::slot_count) loaded_bytes += load_font(heavy);  // comme sur la PS5 : juste après le démarrage
        while (!model.snapshot()->consoles_loaded && ms_since() < 20000) { (void)ui.update({}, now()); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        (void)ui.update({}, now());
        Surface s(frame.data());
        ui.draw(s);
        const double t_first = ms_since();
        rusage ru{};
        getrusage(RUSAGE_SELF, &ru);
        std::printf("atlas %.1f ms · polices %.1f ms · langue %.1f ms · images %.1f ms · premier écran rempli %.1f ms\n", t_atlas, t_fonts, t_i18n, t_images, t_first);
        std::printf("lu avant le premier écran : %.1f Mo · mémoire au plus haut (RSS) : %.1f Mo\n", loaded_bytes / 1e6, ru.ru_maxrss / 1e6);
        std::printf("premier écran affiché %.1f ms · lu avant le premier affichage : %.1f Mo\n", t_shown, mb_shown);
        int n = 0;
        while (load_rest()) ++n;
        std::printf("puis %d polices de plus, chargées après (une par image) : tout est là à %.1f ms\n", n, ms_since());
        model.stop();
        return 0;
    }
    while (load_rest()) {}  // aperçu : tout de suite après (les captures montrent toutes les écritures)
    settle(5000);  // premier relevé du moteur et des consoles jumelées
    if (measure > 0) {  // Consoles, Jeux, Mises à jour, Processus : dessin (moyenne et pire sur 40 images) et appels par minute
        const char* names[] = {"Consoles", "Jeux", "Boutique", "Mises à jour", "Processus"};
        std::printf("| Écran | Dessin moyen | Dessin pire | Appels au moteur / min |\n|---|---|---|---|\n");
        for (int t = 0; t < 5; ++t) {
            if (t) { center::Input in; in.pressed = center::key::r1; (void)ui.update(in, now()); }
            settle(3000);  // l'ouverture de l'écran (relevés à l'ouverture) n'entre pas dans le compte
            double sum = 0, worst = 0;
            for (int f = 0; f < 40; ++f) {
                Surface s(frame.data());
                const auto a = clock::now();
                ui.draw(s);
                const double ms = std::chrono::duration<double, std::milli>(clock::now() - a).count();
                sum += ms; worst = std::max(worst, ms);
            }
            const unsigned c0 = center::http_calls();
            settle(measure * 1000);
            const double per_min = (center::http_calls() - c0) * 60.0 / measure;
            std::printf("| %s | %.1f ms | %.1f ms | %.0f |\n", names[t], sum / 40, worst, per_min);
        }
        model.stop();
        return 0;
    }
    snap("depart");
    std::size_t pos = 0;
    while (pos < keys.size()) {
        const auto comma = keys.find(',', pos);
        const std::string k = keys.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        pos = comma == std::string::npos ? keys.size() : comma + 1;
        if (k.rfind("wait", 0) == 0) { settle(std::atoi(k.c_str() + 4)); continue; }
        if (k == "shot") { snap(k); continue; }  // une image sans touche (la vitrine se ferme à la première touche)
        center::Input in;
        in.pressed = parse_key(k);
        (void)ui.update(in, now());
        settle(k == "l1" || k == "r1" ? 2500 : 700);  // un onglet relève ses données
        snap(k);
    }
    model.stop();
    return 0;
}
