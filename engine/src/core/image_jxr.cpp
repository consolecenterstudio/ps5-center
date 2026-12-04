// C28 : JPEG XR (captures .jxr de la PS5 et leurs vignettes) → RGBA 8 bits. Décodé par jxrlib (third_party/jxrlib, BSD-2)
// à travers notre pont C (pbc_jxr.c), réduit à la source puis au plus juste ; une image HDR (scRGB linéaire) passe en SDR.
#include "core/image.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "jxrlib/pbc_jxr.h"

namespace pbc::image {
namespace {
float half_f(std::uint16_t h) {
    const int s = h >> 15, e = (h >> 10) & 31, m = h & 1023;
    const float v = e == 0 ? std::ldexp(static_cast<float>(m), -24) : e == 31 ? (m ? 0.0f : 65504.0f) : std::ldexp(static_cast<float>(m | 1024), e - 25);
    return s ? -v : v;
}
std::uint16_t u16(const unsigned char* p) { std::uint16_t v; std::memcpy(&v, p, 2); return v; }
float f32(const unsigned char* p) { float v; std::memcpy(&v, p, 4); return v; }
std::uint32_t byte(float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }
// Linéaire (0…1) → sRGB 8 bits.
std::uint32_t srgb8(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return byte(v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f);
}
// HDR → SDR. scRGB : 1,0 = 80 nits ; le blanc d'une page (203 nits) devient le blanc de l'écran. Reinhard étendu sur la
// luminance (blanc à 4 fois le papier : rien n'est écrasé d'un coup), la teinte gardée ; négatifs (hors Rec.709) à zéro.
std::uint32_t tone(float r, float g, float b, float a) {
    constexpr float k = 80.0f / 203.0f, white2 = 16.0f;
    r = std::max(0.0f, r) * k; g = std::max(0.0f, g) * k; b = std::max(0.0f, b) * k;
    const float l = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    if (l > 0.0f) { const float s = (1.0f + l / white2) / (1.0f + l); r *= s; g *= s; b *= s; }
    return srgb8(r) | (srgb8(g) << 8) | (srgb8(b) << 16) | (byte(a) << 24);
}
std::uint32_t lin(float r, float g, float b, float a) { return srgb8(r) | (srgb8(g) << 8) | (srgb8(b) << 16) | (byte(a) << 24); }
std::uint32_t rgba8(unsigned r, unsigned g, unsigned b, unsigned a) { return r | (g << 8) | (b << 16) | (a << 24); }
}  // namespace

bool is_jxr(std::string_view d) {
    return d.size() > 4 && static_cast<unsigned char>(d[0]) == 0x49 && static_cast<unsigned char>(d[1]) == 0x49 && static_cast<unsigned char>(d[2]) == 0xBC;
}

bool decode_jxr(std::string_view data, int max, std::vector<std::uint32_t>& rgba, int& width, int& height) {
    if (!is_jxr(data)) return false;
    pbc_jxr_image im;
    if (pbc_jxr_decode(data.data(), data.size(), max, &im) != 0) return false;
    std::vector<std::uint32_t> px(static_cast<std::size_t>(im.w) * static_cast<std::size_t>(im.h));
    bool ok = true;
    for (int y = 0; y < im.h && ok; ++y) {
        const unsigned char* row = im.px + static_cast<std::size_t>(y) * im.stride;
        std::uint32_t* o = px.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(im.w);
        for (int x = 0; x < im.w; ++x) {
            switch (im.kind) {
            case PBC_JXR_RGB8: { const unsigned char* p = row + x * 3; o[x] = rgba8(p[0], p[1], p[2], 255); break; }
            case PBC_JXR_BGR8: { const unsigned char* p = row + x * 3; o[x] = rgba8(p[2], p[1], p[0], 255); break; }
            case PBC_JXR_BGRX8: { const unsigned char* p = row + x * 4; o[x] = rgba8(p[2], p[1], p[0], 255); break; }
            case PBC_JXR_BGRA8: { const unsigned char* p = row + x * 4; o[x] = rgba8(p[2], p[1], p[0], p[3]); break; }
            case PBC_JXR_RGBA8: { const unsigned char* p = row + x * 4; o[x] = rgba8(p[0], p[1], p[2], p[3]); break; }
            case PBC_JXR_GRAY8: { const unsigned v = row[x]; o[x] = rgba8(v, v, v, 255); break; }
            case PBC_JXR_RGB16: { const unsigned char* p = row + x * 6; o[x] = lin(u16(p) / 65535.0f, u16(p + 2) / 65535.0f, u16(p + 4) / 65535.0f, 1.0f); break; }
            case PBC_JXR_RGBA16: { const unsigned char* p = row + x * 8; o[x] = lin(u16(p) / 65535.0f, u16(p + 2) / 65535.0f, u16(p + 4) / 65535.0f, u16(p + 6) / 65535.0f); break; }
            case PBC_JXR_RGB_HALF: { const unsigned char* p = row + x * 6; o[x] = tone(half_f(u16(p)), half_f(u16(p + 2)), half_f(u16(p + 4)), 1.0f); break; }
            case PBC_JXR_RGBX_HALF: { const unsigned char* p = row + x * 8; o[x] = tone(half_f(u16(p)), half_f(u16(p + 2)), half_f(u16(p + 4)), 1.0f); break; }
            case PBC_JXR_RGBA_HALF: { const unsigned char* p = row + x * 8; o[x] = tone(half_f(u16(p)), half_f(u16(p + 2)), half_f(u16(p + 4)), half_f(u16(p + 6))); break; }
            case PBC_JXR_RGB_FLOAT: { const unsigned char* p = row + x * 12; o[x] = tone(f32(p), f32(p + 4), f32(p + 8), 1.0f); break; }
            case PBC_JXR_RGBX_FLOAT: { const unsigned char* p = row + x * 16; o[x] = tone(f32(p), f32(p + 4), f32(p + 8), 1.0f); break; }
            case PBC_JXR_RGBA_FLOAT: { const unsigned char* p = row + x * 16; o[x] = tone(f32(p), f32(p + 4), f32(p + 8), f32(p + 12)); break; }
            default: ok = false; break;
            }
            if (!ok) break;
        }
    }
    const int w = im.w, h = im.h;
    pbc_jxr_free(&im);
    if (!ok) return false;
    if (max > 0 && std::max(w, h) > max) fit(px, w, h, max, rgba, width, height);
    else { rgba.swap(px); width = w; height = h; }
    return true;
}
}  // namespace pbc::image
