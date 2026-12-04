// Jaquettes des listes de jeux (lot 76) : voir center_covers.hpp. Même lecture que les jaquettes de Backup Center
// (app/src/model.cpp, Covers), en plus petit.
#include "center_covers.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <new>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC  // privé à ce fichier : pas de conflit avec le décodeur du moteur (aperçu Mac)
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 2048
#define STBI_NO_THREAD_LOCALS
#define STBI_ASSERT(x) do { if (!(x)) __builtin_trap(); } while (0)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "stb_image.h"
#pragma clang diagnostic pop

namespace center {

app::Image Covers::get(const std::string& key) {
    if (key.empty()) return {};
    std::lock_guard<std::mutex> l(mu_);
    if (no_memory_) return {};
    if (table_.empty()) {  // première jaquette demandée : la mémoire et le fil de lecture, pas avant
        // 29/11 : la réserve de l'appli est petite (32 Mo) : un refus ici ne doit jamais arrêter l'appli (new nothrow).
        const std::size_t n = static_cast<std::size_t>(slots) * static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
        mem_.reset(new (std::nothrow) std::uint32_t[n]);
        if (!mem_) { no_memory_ = true; ++serial_; return {}; }
        std::fill_n(mem_.get(), n, 0u);
        table_.assign(static_cast<std::size_t>(slots), {});
        thread_ = std::thread([this] { loop(); });
    }
    ++tick_;
    for (std::size_t i = 0; i < table_.size(); ++i)
        if (table_[i].key == key) {
            table_[i].used = tick_;
            if (table_[i].ready) return {size, size, mem_.get() + i * static_cast<std::size_t>(size) * static_cast<std::size_t>(size)};
            // Pas de jaquette (jeu inconnu, moteur sans réseau…) : la tuile de repli ; on redemande bien plus tard.
            if (!table_[i].failed || tick_ - table_[i].at < 30000) return {};
            table_[i].key.clear();
            break;
        }
    if (std::find(wanted_.begin(), wanted_.end(), key) == wanted_.end()) {
        wanted_.push_front(key);  // le plus récent d'abord : ce qui est à l'écran maintenant
        if (wanted_.size() > 24) wanted_.pop_back();
        cv_.notify_all();
    }
    return {};
}

void Covers::stop() {
    if (!thread_.joinable()) return;
    quit_ = true;
    cv_.notify_all();
    thread_.join();
}

void Covers::loop() {
    while (!quit_) {
        std::string key;
        {
            std::unique_lock<std::mutex> l(mu_);
            cv_.wait(l, [&] { return quit_.load() || !wanted_.empty(); });
            if (quit_) return;
            key = wanted_.front();
            wanted_.pop_front();
        }
        std::string enc;
        for (char c : key) {
            const auto u = static_cast<unsigned char>(c);
            if (std::isalnum(u) || c == '-' || c == '_' || c == '.' || c == '/') enc += c;
            else { char b[4]; std::snprintf(b, sizeof b, "%%%02X", u); enc += b; }
        }
        std::string body;
        int w = 0, h = 0, n = 0;
        stbi_uc* px = nullptr;
        // « shop:<id> » (Boutique), « gal:<id> » (galerie), « trp:<jeu>[/<trophée>] » ; enc garde « %3A » : le reste est après.
        std::string path = "/api/v2/cover?key=" + enc;
        if (key.rfind("shop:", 0) == 0) path = "/api/v2/shop/icon?id=" + enc.substr(7);
        else if (key.rfind("gal:", 0) == 0) path = "/api/v2/gallery/thumb?id=" + enc.substr(6);
        else if (key.rfind("galv:", 0) == 0) path = "/api/v2/gallery/view?id=" + enc.substr(7);  // C28 : la visionneuse
        else if (key.rfind("trp:", 0) == 0) { const auto sl = enc.find('/'); path = "/api/v2/trophies/icon?set=" + enc.substr(6, sl == std::string::npos ? std::string::npos : sl - 6) + (sl == std::string::npos ? std::string() : "&id=" + enc.substr(sl + 1)); }
        if (http(ep_, "GET", path + "&size=" + std::to_string(size), "", body, path.rfind("/api/v2/cover", 0) == 0 ? 5000 : 15000) == 200) {
            // 29/11 : la taille annoncée d'abord : jamais plus de deux fois la case (le moteur réduit déjà) ; sinon pas d'image.
            int iw = 0, ih = 0, ic = 0;
            if (stbi_info_from_memory(reinterpret_cast<const stbi_uc*>(body.data()), static_cast<int>(body.size()), &iw, &ih, &ic) && iw > 0 && ih > 0 && iw <= 2 * size && ih <= 2 * size)
                px = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(body.data()), static_cast<int>(body.size()), &w, &h, &n, 4);
        }
        std::lock_guard<std::mutex> l(mu_);
        std::size_t slot = 0;  // libre, sinon la moins récemment affichée
        for (std::size_t i = 0; i < table_.size(); ++i) {
            if (table_[i].key.empty()) { slot = i; break; }
            if (table_[i].used < table_[slot].used) slot = i;
        }
        table_[slot] = {key, px != nullptr, px == nullptr, tick_, tick_};
        if (px) {
            // Toujours un carré plein, comme Backup Center : une boîte en hauteur est recadrée depuis le haut.
            const float ratio = static_cast<float>(w) / static_cast<float>(h);
            std::uint32_t* const dst = mem_.get() + slot * static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
            if (contain) {
                std::fill_n(dst, static_cast<std::size_t>(size) * static_cast<std::size_t>(size), 0u);
                const int cw = std::min(w, size), ch = std::min(h, size), ox = (size - cw) / 2, oy = (size - ch) / 2;
                for (int yy = 0; yy < ch; ++yy) std::copy_n(reinterpret_cast<const std::uint32_t*>(px) + static_cast<std::size_t>(yy) * static_cast<std::size_t>(w), cw, dst + static_cast<std::size_t>(oy + yy) * static_cast<std::size_t>(size) + ox);
            } else
            app::scale_rgba(reinterpret_cast<const std::uint32_t*>(px), w, h, mem_.get() + slot * static_cast<std::size_t>(size) * static_cast<std::size_t>(size), size, size, true, ratio < 0.92f ? 0.08f : 0.5f);
            stbi_image_free(px);
        }
        ++serial_;
    }
}

}  // namespace center
