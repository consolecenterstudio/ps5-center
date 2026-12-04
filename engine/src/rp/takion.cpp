// Lecture à distance, lot B : Takion, BIG/BANG, ECDH, gkcrypt. Porté de chiaki-ng (AGPL-3.0) ; voir takion.hpp.
#include "rp/takion.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <vector>

#include "bearssl.h"
#include "mbedtls/ecdh.h"
#include "mbedtls/ecp.h"

namespace pbc::rp {

namespace {
using Clock = std::chrono::steady_clock;
constexpr std::uint8_t kControl = 0, kInit = 1, kInitAck = 2, kData = 0, kDataAck = 3, kCookie = 0xa, kCookieAck = 0xb;
constexpr std::uint32_t kRwnd = 0x19000;

void be32(std::uint8_t* p, std::uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
void be16(std::uint8_t* p, std::uint16_t v) { p[0] = v >> 8; p[1] = v & 0xff; }
std::uint32_t rd32(const std::uint8_t* p) { return (std::uint32_t(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
std::uint16_t rd16(const std::uint8_t* p) { return static_cast<std::uint16_t>((p[0] << 8) | p[1]); }

void counter_add(std::uint8_t out[16], const std::uint8_t base[16], std::uint64_t v) {  // petit-boutiste, comme chiaki-ng
    std::size_t i = 0;
    do {
        const std::uint64_t r = base[i] + v;
        out[i] = static_cast<std::uint8_t>(r & 0xff);
        v = r >> 8;
        ++i;
    } while (i < 16 && v);
    if (i < 16) std::memcpy(out + i, base + i, 16 - i);
}

void gmac_key(std::uint64_t index, const std::uint8_t key_base[16], const std::uint8_t iv[16], std::uint8_t out[16]) {
    std::uint8_t data[32], md[32];
    std::memcpy(data, key_base, 16);
    counter_add(data + 16, iv, index * 44910);
    br_sha256_context h;
    br_sha256_init(&h);
    br_sha256_update(&h, data, 32);
    br_sha256_out(&h, md);
    for (int i = 0; i < 16; ++i) out[i] = md[i] ^ md[16 + i];
}

int rng(void*, unsigned char* out, std::size_t n) { arc4random_buf(out, n); return 0; }

std::string hmac256(const std::uint8_t* key, std::size_t kn, const std::uint8_t* d, std::size_t n) {
    br_hmac_key_context kc;
    br_hmac_key_init(&kc, &br_sha256_vtable, key, kn);
    br_hmac_context c;
    br_hmac_init(&c, &kc, 0);
    br_hmac_update(&c, d, n);
    std::uint8_t out[32];
    br_hmac_out(&c, out);
    return std::string(reinterpret_cast<char*>(out), 32);
}

// La partie UDP de Takion : un « association » à la SCTP, messages de contrôle et morceaux de données.
struct Link {
    int fd = -1;
    std::uint32_t tag_local = 0, tag_remote = 0, seq_local = 0;
    Gk* local = nullptr;
    std::uint64_t key_pos = 0;
    std::function<void(std::uint8_t*, std::size_t)> av;  // paquets audio et vidéo reçus (lot C)
    ~Link() { if (fd >= 0) ::close(fd); }

    bool open(const std::string& ip, int port) {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(static_cast<std::uint16_t>(port));
        if (::inet_pton(AF_INET, ip.c_str(), &a.sin_addr) != 1) return false;
        fd = ::socket(AF_INET, SOCK_DGRAM, 0);
        return fd >= 0 && ::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0;
    }
    std::uint64_t advance(std::size_t n) {  // comme chiaki-ng : taille += taille % 16 (ce n'est pas un arrondi)
        if (!local) return 0;
        n += n % 16;
        const std::uint64_t k = key_pos;
        key_pos += n;
        return k;
    }
    bool send_msg(std::uint8_t chunk, std::uint8_t flags, const std::string& payload, std::uint64_t kp) {
        std::string b(1 + 16 + payload.size(), '\0');
        auto* u = reinterpret_cast<std::uint8_t*>(b.data());
        u[0] = kControl;
        be32(u + 1, tag_remote);
        be32(u + 9, static_cast<std::uint32_t>(kp));
        u[13] = chunk;
        u[14] = flags;
        be16(u + 15, static_cast<std::uint16_t>(payload.size() + 4));
        std::memcpy(u + 17, payload.data(), payload.size());
        if (local) {  // GMAC : clé de position à zéro pendant le calcul, puis remise
            std::uint8_t mac[4];
            const std::string keep = b.substr(9, 4);
            std::memset(u + 9, 0, 4);
            gk_gmac(*local, kp, u, b.size(), mac);
            std::memcpy(u + 9, keep.data(), 4);
            std::memcpy(u + 5, mac, 4);
        }
        return ::send(fd, b.data(), b.size(), 0) == static_cast<ssize_t>(b.size());
    }
    // Un message de contrôle reçu pour nous : type de morceau, drapeaux, charge.
    bool recv_msg(std::uint8_t& chunk, std::uint8_t& flags, std::string& payload, int ms) {
        const auto end = Clock::now() + std::chrono::milliseconds(ms);
        for (;;) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
            if (left <= 0) return false;
            pollfd p{fd, POLLIN, 0};
            const int r = ::poll(&p, 1, static_cast<int>(left));
            if (r <= 0) { if (r < 0 && errno == EINTR) continue; return false; }
            std::uint8_t b[2048];
            const ssize_t n = ::recv(fd, b, sizeof b, 0);
            if (n > 0 && (b[0] & 0x0f) != kControl) { if (av) av(b, static_cast<std::size_t>(n)); continue; }  // l'AV : à part
            if (n < 17) continue;
            if (rd32(b + 1) != tag_local || static_cast<std::size_t>(n - 1) != rd16(b + 15) + 0xcu) continue;
            chunk = b[13];
            flags = b[14];
            payload.assign(reinterpret_cast<char*>(b + 17), static_cast<std::size_t>(n - 17));
            return true;
        }
    }
    bool handshake() {
        arc4random_buf(&tag_local, sizeof tag_local);
        tag_local |= 1;
        seq_local = tag_local;
        std::string init(16, '\0');
        auto* u = reinterpret_cast<std::uint8_t*>(init.data());
        be32(u, tag_local); be32(u + 4, kRwnd); be16(u + 8, 0x64); be16(u + 10, 0x64); be32(u + 12, seq_local);
        std::string cookie;
        for (int t = 0; t < 3 && cookie.empty(); ++t) {
            tag_remote = 0;
            if (!send_msg(kInit, 0, init, 0)) return false;
            std::uint8_t ch = 0, fl = 0;
            std::string pl;
            if (recv_msg(ch, fl, pl, 5000) && ch == kInitAck && pl.size() == 0x30) {
                const auto* q = reinterpret_cast<const std::uint8_t*>(pl.data());
                if (!rd32(q) || !rd16(q + 8) || rd16(q + 8) > 0x64 || rd16(q + 10) < 0x64) return false;
                tag_remote = rd32(q);
                cookie = pl.substr(16, 0x20);
            }
        }
        if (cookie.empty()) return false;
        for (int t = 0; t < 3; ++t) {
            if (!send_msg(kCookie, 0, cookie, 0)) return false;
            std::uint8_t ch = 0, fl = 0;
            std::string pl;
            const auto end = Clock::now() + std::chrono::seconds(5);
            while (Clock::now() < end && recv_msg(ch, fl, pl, 5000)) if (ch == kCookieAck) return true;
        }
        return false;
    }
    bool send_data(std::uint8_t flags, std::uint16_t channel, const std::string& data) {
        std::string pl(9, '\0');
        auto* u = reinterpret_cast<std::uint8_t*>(pl.data());
        be32(u, seq_local++);
        be16(u + 4, channel);
        pl += data;
        const std::uint64_t kp = advance(1 + 16 + pl.size());
        return send_msg(kData, flags, pl, kp);
    }
    // Lot D : paquet de manette (6 : état, 1 : historique des boutons) : charge chiffrée à key_pos + 16, GMAC sur tout.
    bool send_feedback(std::uint8_t type, std::uint16_t seq, std::uint8_t count, const std::string& payload) {
        if (!local) return false;
        std::string b(12, '\0');
        auto* u = reinterpret_cast<std::uint8_t*>(b.data());
        u[0] = type;
        be16(u + 1, seq);
        u[3] = count ? count - 1 : 0;
        const std::uint64_t kp = advance(payload.size() + 16);
        std::string enc = payload;
        gk_xor(*local, kp + 16, reinterpret_cast<std::uint8_t*>(enc.data()), enc.size());
        b += enc;
        u = reinterpret_cast<std::uint8_t*>(b.data());
        be32(u + 4, static_cast<std::uint32_t>(kp));
        std::uint8_t mac[4];
        gk_gmac(*local, kp, u, b.size(), mac);
        std::memcpy(u + 8, mac, 4);
        return ::send(fd, b.data(), b.size(), 0) == static_cast<ssize_t>(b.size());
    }
    bool ack(std::uint32_t tsn) {
        std::string pl(12, '\0');
        auto* u = reinterpret_cast<std::uint8_t*>(pl.data());
        be32(u, tsn); be32(u + 4, kRwnd);
        const std::uint64_t kp = advance(1 + 16 + 12);
        return send_msg(kDataAck, 0, pl, kp);
    }
    // Les données du prochain morceau DATA (accusé envoyé). La PS5 ne découpe pas ses messages (chiaki-ng ne recolle rien).
    bool recv_data(std::string& out, int ms, std::uint8_t* type = nullptr) {
        out.clear();
        const auto end = Clock::now() + std::chrono::milliseconds(ms);
        while (Clock::now() < end) {
            std::uint8_t ch = 0, fl = 0;
            std::string pl;
            const int left = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count());
            if (!recv_msg(ch, fl, pl, std::max(1, left))) return false;
            if (ch != kData || pl.size() < 9) continue;
            if (!ack(rd32(reinterpret_cast<const std::uint8_t*>(pl.data())))) return false;
            if (type) *type = static_cast<std::uint8_t>(pl[8]);  // 0 : protobuf, 7 : vibrations, 9 : manette, 11 : gâchettes
            out = pl.substr(9);  // un morceau = un message, quel que soit le drapeau (comme chiaki-ng, takion_flush_data_queue)
            (void)fl;
            return true;
        }
        return false;
    }
};
}  // namespace

namespace {
std::uint32_t compress_quat(const float q[4]) {  // comme chiaki-ng (feedback.c)
    std::size_t big = 0;
    for (std::size_t i = 1; i < 4; ++i) if (std::fabs(q[i]) > std::fabs(q[big])) big = i;
    std::uint32_t r = (q[big] < 0 ? 1u : 0u) | static_cast<std::uint32_t>(big << 1);
    const float h = 0.70710678f;
    for (std::size_t i = 0; i < 3; ++i) {
        float v = q[i < big ? i : i + 1];
        v = std::min(h, std::max(-h, v)) + h;
        v *= 511.0f / (2.0f * h);
        r |= static_cast<std::uint32_t>(v) << (3 + i * 9);
    }
    return r;
}
}  // namespace

void pad_state_v12(const Pad& p, std::uint8_t b[0x1c]) {
    std::memset(b, 0, 0x1c);
    b[0] = 0xa0;
    auto scale = [](float v, float lo, float hi) {  // comme chiaki-ng : 0…0xffff sur l'échelle, petit-boutiste
        const float t = std::min(1.0f, std::max(0.0f, (v - lo) / (hi - lo)));
        return static_cast<std::uint16_t>(65535.0f * t);
    };
    for (int i = 0; i < 3; ++i) {
        const std::uint16_t g = scale(p.gyro[i], -30.0f, 30.0f), a = scale(p.accel[i], -5.0f, 5.0f);
        b[1 + 2 * i] = g & 0xff; b[2 + 2 * i] = g >> 8;
        b[7 + 2 * i] = a & 0xff; b[8 + 2 * i] = a >> 8;
    }
    const std::uint32_t qc = compress_quat(p.orient);
    b[0xd] = qc & 0xff; b[0xe] = (qc >> 8) & 0xff; b[0xf] = (qc >> 16) & 0xff; b[0x10] = qc >> 24;
    auto clamp16 = [](int v) { return static_cast<std::uint16_t>(static_cast<std::int16_t>(std::min(32767, std::max(-32768, v)))); };
    be16(b + 0x11, clamp16(p.lx)); be16(b + 0x13, clamp16(p.ly)); be16(b + 0x15, clamp16(p.rx)); be16(b + 0x17, clamp16(p.ry));
    b[0x1b] = 1;
}

std::vector<std::string> pad_events(const Pad& a, const Pad& n) {
    // Gamepad API → codes de chiaki-ng : 3 octets (80 code valeur) ou 2 octets (80 code, l'état dans le code).
    // Ordre de chiaki-ng (feedback.c) : boutons relâchés, puis le pavé tactile, puis boutons appuyés, puis L2 / R2 — un clic du
    // pavé et son doigt relâchés ensemble : le doigt ne se lève jamais pendant que le clic est encore tenu.
    static const std::uint8_t three[] = {0x88, 0x89, 0x8a, 0x8b, 0x84, 0x85, 0, 0, 0, 0, 0, 0, 0x80, 0x81, 0x82, 0x83};
    std::vector<std::string> out;
    auto touches = [&] {  // 5 octets : D0 (posé, ou déplacé) / C0 (levé), identifiant, x sur 12 bits, y sur 12 bits
        auto ev = [&](bool down, const Pad::Touch& t) {
            const int x = std::min(1919, std::max(0, t.x)), y = std::min(1079, std::max(0, t.y));
            out.push_back(std::string{static_cast<char>(down ? 0xd0 : 0xc0), static_cast<char>(t.id & 0x7f), static_cast<char>(x >> 4),
                                      static_cast<char>(((x & 0xf) << 4) | (y >> 8)), static_cast<char>(y & 0xff)});
        };
        for (int i = 0; i < 2; ++i) {
            const Pad::Touch& was = a.touch[i];
            const Pad::Touch& now = n.touch[i];
            if (was.id != now.id && was.id >= 0) ev(false, was);
            else if (now.id >= 0 && (was.id != now.id || was.x != now.x || was.y != now.y)) ev(true, now);
        }
    };
    for (int pass = 0; pass < 2; ++pass) {  // 0 : les relâchés ; 1 : les appuyés (après le pavé tactile)
    if (pass == 1) touches();
    for (int i = 0; i < 18; ++i) {
        const bool was = a.buttons >> i & 1, is = n.buttons >> i & 1;
        if (was == is || i == 6 || i == 7 || is != (pass == 1)) continue;
        std::uint8_t code = 0;
        switch (i) {
            case 8: code = is ? 0xad : 0x8d; break;   // Create / Share
            case 9: code = is ? 0xac : 0x8c; break;   // Options
            case 10: code = is ? 0xaf : 0x8f; break;  // L3
            case 11: code = is ? 0xb0 : 0x90; break;  // R3
            case 16: code = is ? 0xae : 0x8e; break;  // PS
            case 17: code = is ? 0xb1 : 0x91; break;  // pavé tactile (clic)
            default: break;
        }
        if (code) out.push_back(std::string{'\x80', static_cast<char>(code)});
        else if (i < 16 && three[i]) out.push_back(std::string{'\x80', static_cast<char>(three[i]), static_cast<char>(is ? 0xff : 0)});
    }
    }
    auto analog = [&](int before, int now, std::uint8_t code) {
        if (before == now) return;
        out.push_back(std::string{'\x80', static_cast<char>(code), static_cast<char>(std::min(255, std::max(0, now)))});
    };
    analog(a.l2, n.l2, 0x86);
    analog(a.r2, n.r2, 0x87);
    return out;
}

void gk_init(Gk& g, std::uint8_t index, const std::uint8_t handshake_key[16], const std::uint8_t secret[32]) {
    std::uint8_t data[21];
    data[0] = 1; data[1] = index; data[2] = 0;
    std::memcpy(data + 3, handshake_key, 16);
    data[19] = 1; data[20] = 0;
    const std::string h = hmac256(secret, 32, data, sizeof data);
    std::memcpy(g.key_base, h.data(), 16);
    std::memcpy(g.iv, h.data() + 16, 16);
    gmac_key(0, g.key_base, g.iv, g.gmac_base);
    std::memcpy(g.gmac_cur, g.gmac_base, 16);
    g.gmac_index = 0;
}

void gk_gmac(Gk& g, std::uint64_t key_pos, const std::uint8_t* buf, std::size_t n, std::uint8_t out[4]) {
    std::uint8_t iv[16], tmp[16];
    counter_add(iv, g.iv, key_pos / 16);
    const std::uint64_t index = (key_pos > 0 ? key_pos - 1 : 0) / 45000;
    const std::uint8_t* key = g.gmac_cur;
    if (index > g.gmac_index) { gmac_key(index, g.gmac_base, g.iv, g.gmac_cur); g.gmac_index = index; }
    else if (index < g.gmac_index) { if (index) gmac_key(index, g.gmac_base, g.iv, tmp); else std::memcpy(tmp, g.gmac_base, 16); key = tmp; }
    br_aes_ct64_ctr_keys ac;
    br_aes_ct64_ctr_init(&ac, key, 16);
    br_gcm_context gc;
    br_gcm_init(&gc, &ac.vtable, br_ghash_ctmul64);
    br_gcm_reset(&gc, iv, 16);
    br_gcm_aad_inject(&gc, buf, n);
    br_gcm_flip(&gc);
    std::uint8_t tag[16];
    br_gcm_get_tag(&gc, tag);
    std::memcpy(out, tag, 4);
}

void gk_xor(const Gk& g, std::uint64_t key_pos, std::uint8_t* buf, std::size_t n) {
    br_aes_ct64_cbcenc_keys k;
    br_aes_ct64_cbcenc_init(&k, g.key_base, 16);
    const std::uint64_t first = key_pos / 16;
    std::size_t skip = key_pos % 16, done = 0;
    for (std::uint64_t blk = first; done < n; ++blk) {
        std::uint8_t ks[16], zero[16] = {0};
        counter_add(ks, g.iv, blk);
        br_aes_ct64_cbcenc_run(&k, zero, ks, 16);
        for (std::size_t i = skip; i < 16 && done < n; ++i) buf[done++] ^= ks[i];
        skip = 0;
    }
}

namespace pb {
void varint(std::string& o, std::uint64_t v) {
    do { std::uint8_t b = v & 0x7f; v >>= 7; if (v) b |= 0x80; o += static_cast<char>(b); } while (v);
}
void field_varint(std::string& o, int f, std::uint64_t v) { varint(o, static_cast<std::uint64_t>(f) << 3); varint(o, v); }
void field_bytes(std::string& o, int f, const std::string& v) { varint(o, (static_cast<std::uint64_t>(f) << 3) | 2); varint(o, v.size()); o += v; }
bool parse(const std::string& in, std::vector<Field>& out) {
    std::size_t i = 0;
    auto rv = [&](std::uint64_t& v) {
        v = 0;
        for (int s = 0; s < 64; s += 7) {
            if (i >= in.size()) return false;
            const std::uint8_t b = static_cast<std::uint8_t>(in[i++]);
            v |= static_cast<std::uint64_t>(b & 0x7f) << s;
            if (!(b & 0x80)) return true;
        }
        return false;
    };
    while (i < in.size()) {
        std::uint64_t key = 0;
        if (!rv(key)) return false;
        Field f;
        f.num = static_cast<int>(key >> 3);
        f.wire = static_cast<int>(key & 7);
        if (f.wire == 0) { if (!rv(f.v)) return false; }
        else if (f.wire == 2) { std::uint64_t n = 0; if (!rv(n) || n > in.size() - i) return false; f.bytes = in.substr(i, n); i += n; }
        else if (f.wire == 5) { if (i + 4 > in.size()) return false; i += 4; }
        else if (f.wire == 1) { if (i + 8 > in.size()) return false; i += 8; }
        else return false;
        out.push_back(std::move(f));
    }
    return true;
}
}  // namespace pb

std::string launch_spec(const std::uint8_t hk[16], int width, int height, int fps, int kbps, int mtu, int rtt, int codec) {
    char b[2048];
    std::snprintf(b, sizeof b,
                  "{\"sessionId\":\"sessionId4321\",\"streamResolutions\":[{\"resolution\":{\"width\":%d,\"height\":%d},\"maxFps\":%d,\"score\":10}],"
                  "\"network\":{\"bwKbpsSent\":%d,\"bwLoss\":0.001000,\"mtu\":%d,\"rtt\":%d,\"ports\":[53,2053]},\"slotId\":1,"
                  "\"appSpecification\":{\"minFps\":30,\"minBandwidth\":0,\"extTitleId\":\"ps3\",\"version\":1,\"timeLimit\":1,\"startTimeout\":100,\"afkTimeout\":100,\"afkTimeoutDisconnect\":100},"
                  "\"konan\":{\"ps3AccessToken\":\"accessToken\",\"ps3RefreshToken\":\"refreshToken\"},\"requestGameSpecification\":{\"model\":\"bravia_tv\",\"platform\":\"android\","
                  "\"audioChannels\":\"5.1\",\"language\":\"sp\",\"acceptButton\":\"X\",\"connectedControllers\":[\"xinput\",\"ds3\",\"ds4\"],\"yuvCoefficient\":\"bt601\","
                  "\"videoEncoderProfile\":\"hw4.1\",\"audioEncoderProfile\":\"audio1\",\"adaptiveStreamMode\": \"resize\"},"
                  "\"userProfile\":{\"onlineId\":\"psnId\",\"npId\":\"npId\",\"region\":\"US\",\"languagesUsed\":[\"en\",\"jp\"]},"
                  "\"videoCodec\":\"%s\",\"dynamicRange\":\"%s\",\"handshakeKey\":\"%s\"}",
                  width, height, fps, kbps, mtu, rtt, codec >= 2 ? "hevc" : "avc", codec == 3 ? "HDR" : "SDR", b64(hk, 16).c_str());
    return b;
}

StreamResult open_stream(const std::string& ip, int port, const std::string& session_id, const Crypt& auth, Gk& local, Gk& remote, const Sink& sink, StreamStats* stats, int codec, Quality quality) {
    StreamResult r;
    Link l;
    if (!l.open(ip, port) || !l.handshake()) { r.why = "no_answer"; return r; }
    // Clés : ECDH secp256k1, clé publique signée par HMAC(clé de poignée de main).
    std::uint8_t hk[16];
    arc4random_buf(hk, sizeof hk);
    mbedtls_ecp_group grp;
    mbedtls_mpi d, z;
    mbedtls_ecp_point q, qp;
    mbedtls_ecp_group_init(&grp); mbedtls_mpi_init(&d); mbedtls_mpi_init(&z); mbedtls_ecp_point_init(&q); mbedtls_ecp_point_init(&qp);
    struct Free { mbedtls_ecp_group* g; mbedtls_mpi *d, *z; mbedtls_ecp_point *q, *qp;
        ~Free() { mbedtls_ecp_group_free(g); mbedtls_mpi_free(d); mbedtls_mpi_free(z); mbedtls_ecp_point_free(q); mbedtls_ecp_point_free(qp); } } fr{&grp, &d, &z, &q, &qp};
    std::uint8_t pub[65];
    std::size_t pl = 0;
    if (mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_SECP256K1) || mbedtls_ecp_gen_keypair(&grp, &d, &q, rng, nullptr) ||
        mbedtls_ecp_point_write_binary(&grp, &q, MBEDTLS_ECP_PF_UNCOMPRESSED, &pl, pub, sizeof pub) || pl != 65) { r.why = "keys"; return r; }
    const std::string sig = hmac256(hk, 16, pub, 65);
    // launchspec : JSON + zéro final, XOR le flux rpcrypt du compteur 0, en Base64.
    std::string spec = launch_spec(hk, quality.width, quality.height, quality.fps, quality.kbps, 1454, 1, codec);
    spec += '\0';
    std::string mask(spec.size(), '\0');
    (void)crypt(auth, 0, reinterpret_cast<std::uint8_t*>(mask.data()), mask.size(), true);
    for (std::size_t i = 0; i < spec.size(); ++i) spec[i] = static_cast<char>(spec[i] ^ mask[i]);
    std::string big;
    pb::field_varint(big, 1, kTakionVersion);
    pb::field_bytes(big, 2, session_id);
    pb::field_bytes(big, 3, b64(reinterpret_cast<const std::uint8_t*>(spec.data()), spec.size()));
    pb::field_bytes(big, 4, std::string(4, '\0'));
    pb::field_bytes(big, 5, std::string(reinterpret_cast<char*>(pub), 65));
    pb::field_bytes(big, 6, sig);
    std::string msg;
    pb::field_varint(msg, 1, 0);  // BIG
    pb::field_bytes(msg, 2, big);
    // En morceaux sous le MTU (1454 - 50) : premier mtu-26, suivants mtu-25 ; drapeau 1 sur le dernier.
    const std::size_t mtu = 1454 - 50;
    std::size_t pos = 0;
    bool first = true;
    while (pos < msg.size()) {
        const std::size_t room = first ? mtu - 26 : mtu - 25, n = std::min(room, msg.size() - pos);
        if (!l.send_data(pos + n == msg.size() ? 1 : 0, 1, msg.substr(pos, n))) { r.why = "network"; return r; }
        pos += n;
        first = false;
    }
    // BANG.
    std::string in;
    if (!l.recv_data(in, 5000)) { r.why = "timeout"; return r; }
    std::vector<pb::Field> top, bang;
    if (!pb::parse(in, top)) { r.why = "bad_response"; return r; }
    std::uint64_t type = 99;
    for (const auto& f : top) { if (f.num == 1 && f.wire == 0) type = f.v; if (f.num == 3 && f.wire == 2 && !pb::parse(f.bytes, bang)) { r.why = "bad_response"; return r; } }
    if (type != 1) { r.why = "bad_response"; return r; }
    std::string rpub, rsig;
    bool key_ok = false;
    for (const auto& f : bang) {
        if (f.num == 1) r.server_version = static_cast<std::uint32_t>(f.v);
        if (f.num == 3) key_ok = f.v != 0;
        if (f.num == 4) r.version_accepted = f.v != 0;
        if (f.num == 8) rpub = f.bytes;
        if (f.num == 9) rsig = f.bytes;
    }
    if (!r.version_accepted || !key_ok) { r.why = "refused"; return r; }
    if (rpub.size() != 65 || rsig != hmac256(hk, 16, reinterpret_cast<const std::uint8_t*>(rpub.data()), rpub.size())) { r.why = "bad_sig"; return r; }
    std::uint8_t secret[32];
    if (mbedtls_ecp_point_read_binary(&grp, &qp, reinterpret_cast<const unsigned char*>(rpub.data()), rpub.size()) || mbedtls_ecdh_compute_shared(&grp, &z, &qp, &d, rng, nullptr) ||
        mbedtls_mpi_write_binary(&z, secret, sizeof secret)) { r.why = "keys"; return r; }
    gk_init(local, 2, hk, secret);
    gk_init(remote, 3, hk, secret);
    std::memset(secret, 0, sizeof secret);
    std::memset(hk, 0, sizeof hk);
    // Désormais chaque message porte son GMAC : un battement de cœur Takion (type 3) le montre à la PS5, comme chiaki-ng.
    l.local = &local;
    std::string hb;
    pb::field_varint(hb, 1, 3);
    if (!l.send_data(1, 1, hb)) { r.why = "network"; return r; }
    r.ok = true;
    if (sink.max_ms <= 0) return r;
    // Lot C : STREAMINFO (SPS/PPS), accusé, puis les paquets vidéo déchiffrés et réunis en images.
    StreamStats st;
    struct Frame { int index = -1; std::uint16_t total = 0, fec = 0; std::vector<std::string> units; std::size_t got = 0, got_fec = 0, unit_size = 0; } cur;
    auto flush = [&] {
        if (cur.index < 0 || cur.units.empty()) { cur = Frame(); return; }  // rien, ou déjà rendue
        const std::size_t source = cur.total - cur.fec;
        std::vector<std::string> parts(source);
        if (cur.got < source) {
            // Correction d'erreurs : toutes les unités à la même taille (zéros à la fin), puis Reed-Solomon de Cauchy.
            if (cur.got + cur.got_fec < source || !cur.unit_size) { ++st.skipped; cur = Frame(); return; }
            std::vector<bool> have(cur.total);
            for (std::size_t i = 0; i < cur.total; ++i) { have[i] = !cur.units[i].empty(); cur.units[i].resize(cur.unit_size, '\0'); }
            if (!fec_decode(cur.units, have, static_cast<unsigned>(source), cur.fec)) { ++st.skipped; cur = Frame(); return; }
            for (std::size_t i = 0; i < source; ++i) {  // longueur utile : la taille d'unité moins le bourrage annoncé en tête
                const std::size_t pad = (static_cast<std::uint8_t>(cur.units[i][0]) << 8) | static_cast<std::uint8_t>(cur.units[i][1]);
                if (pad >= cur.unit_size) { ++st.skipped; cur = Frame(); return; }
                parts[i] = cur.units[i].substr(0, cur.unit_size - pad);
            }
            ++st.fec_fixed;
        } else {
            for (std::size_t i = 0; i < source; ++i) parts[i] = cur.units[i];
        }
        std::string out;
        bool key = false;
        for (std::size_t i = 0; i < source; ++i) if (parts[i].size() > 2) out += parts[i].substr(2);
        for (std::size_t i = 0; i + 4 < out.size(); ++i) {  // image clé : IDR en H.264 (type 5), IRAP en H.265 (types 16 à 21)
            if (out[i] != 0 || out[i + 1] != 0 || out[i + 2] != 1) continue;
            const std::uint8_t t = static_cast<std::uint8_t>(out[i + 3]);
            if (codec >= 2 ? (((t >> 1) & 0x3f) >= 16 && ((t >> 1) & 0x3f) <= 21) : (t & 0x1f) == 5) { key = true; break; }
        }
        ++st.frames;
        if (sink.on_frame) sink.on_frame(out, key);
        cur = Frame();
    };
    bool have_info = false;
    int audio_last = -1;  // dernière trame Opus rendue (16 bits)
    l.av = [&](std::uint8_t* b, std::size_t n) {
        const std::uint8_t base = b[0] & 0x0f;
        if ((base != 2 && base != 3) || n < 0x16 || !have_info) return;
        ++st.packets;
        std::uint8_t mac[4], want[4];
        std::memcpy(want, b + 0xa, 4);
        std::memset(b + 0xa, 0, 4);
        const std::uint64_t kp = rd32(b + 0xe);
        gk_gmac(remote, kp, b, n, mac);
        if (std::memcmp(mac, want, 4) != 0) { ++st.bad_mac; return; }
        if (base == 3) {  // le son : trames Opus de taille fixe, puis des copies des trames précédentes (FEC du son)
            const std::uint8_t* av = b + 1;
            const std::uint32_t dw = rd32(av + 4);
            const unsigned total = ((dw >> 16) & 0xff) + 1, field = dw & 0xffff, unit_size = field >> 8, src = field & 0xf, fecn = (field >> 4) & 0xf;
            const std::size_t off = 0x14 + (((b[0] >> 4) & 1) ? 3 : 0);
            if (av[8] != 5 || off > n || b[off - 1] == 0x02 || src + fecn != total || n - off != static_cast<std::size_t>(unit_size) * total) return;  // Opus seulement, pas les vibrations
            std::string data(reinterpret_cast<char*>(b + off), n - off);
            gk_xor(remote, kp + 16, reinterpret_cast<std::uint8_t*>(data.data()), data.size());
            const int frame = rd16(av + 2);
            struct One { int index; std::size_t at; };
            std::vector<One> all;
            for (unsigned i = 0; i < total; ++i) all.push_back({(i < src ? frame + static_cast<int>(i) : frame - static_cast<int>(fecn) + static_cast<int>(i - src)) & 0xffff, i * unit_size});
            std::sort(all.begin(), all.end(), [&](const One& x, const One& y) { return static_cast<std::int16_t>(x.index - y.index) < 0; });
            for (const auto& o : all) {
                if (audio_last >= 0 && static_cast<std::int16_t>(o.index - audio_last) <= 0) continue;  // déjà rendue
                audio_last = o.index;
                ++st.audio;
                if (sink.on_audio) sink.on_audio(data.substr(o.at, unit_size));
            }
            return;
        }
        const std::uint8_t* av = b + 1;
        const int frame = rd16(av + 2);
        const std::uint32_t dw = rd32(av + 4);
        const std::uint16_t unit = (dw >> 21) & 0x7ff, total = static_cast<std::uint16_t>(((dw >> 10) & 0x7ff) + 1), fec = dw & 0x3ff;
        std::size_t off = 0x15 + (((b[0] >> 4) & 1) ? 3 : 0);
        if (off >= n || unit >= total || fec >= total) return;
        std::string data(reinterpret_cast<char*>(b + off), n - off);
        gk_xor(remote, kp + 16, reinterpret_cast<std::uint8_t*>(data.data()), data.size());
        if (frame != cur.index) { flush(); cur.index = frame; cur.total = total; cur.fec = fec; cur.units.assign(total, std::string()); }
        if (unit >= cur.units.size()) return;  // image déjà rendue : un double en retard
        if (cur.units[unit].empty()) {
            if (!cur.unit_size)  // taille d'unité : une parité telle quelle, une donnée avec son bourrage annoncé
                cur.unit_size = unit < total - fec ? (data.size() >= 2 ? data.size() + ((static_cast<std::uint8_t>(data[0]) << 8) | static_cast<std::uint8_t>(data[1])) : 0) : data.size();
            if (unit < total - fec) ++cur.got; else ++cur.got_fec;
            cur.units[unit] = std::move(data);
        }
        if (cur.got == static_cast<std::size_t>(cur.total - cur.fec)) { const int done = cur.index; flush(); cur.index = done; cur.got = SIZE_MAX; }  // complète : tout de suite
    };
    const auto end = Clock::now() + std::chrono::milliseconds(sink.max_ms);
    auto beat = Clock::now(), pad_at = Clock::now();
    Pad pad_now, pad_sent;
    std::uint16_t state_seq = 0, hist_seq = 0;
    std::vector<std::string> history;  // les derniers événements, le plus récent d'abord (16 au plus, comme chiaki-ng)
    while (Clock::now() < end && !(sink.stop && sink.stop->load()) && !(sink.stop2 && sink.stop2->load())) {
        // Lot D : la manette. L'état au plus toutes les 8 ms quand il change, au moins toutes les 200 ms ; les boutons en historique.
        Pad p;
        const bool fresh = have_info && sink.pad && sink.pad(p);
        if (fresh) {
            const std::vector<std::string> ev = pad_events(pad_now, p);
            if (!ev.empty()) {
                for (const auto& e : ev) history.insert(history.begin(), e);
                if (history.size() > 16) history.resize(16);
                std::string payload;
                for (const auto& e : history) payload += e;
                if (!l.send_feedback(1, hist_seq++, static_cast<std::uint8_t>(history.size()), payload)) break;
                st.pad_events += static_cast<std::int64_t>(ev.size());
            }
            pad_now = p;
        }
        const auto since = Clock::now() - pad_at;
        bool moved = pad_now.lx != pad_sent.lx || pad_now.ly != pad_sent.ly || pad_now.rx != pad_sent.rx || pad_now.ry != pad_sent.ry;
        for (int i = 0; i < 3; ++i) moved = moved || pad_now.gyro[i] != pad_sent.gyro[i] || pad_now.accel[i] != pad_sent.accel[i];
        if (have_info && ((moved && since > std::chrono::milliseconds(8)) || since > std::chrono::milliseconds(200))) {
            std::uint8_t sb[0x1c];
            pad_state_v12(pad_now, sb);
            if (!l.send_feedback(6, state_seq++, 1, std::string(reinterpret_cast<char*>(sb), sizeof sb))) break;
            pad_sent = pad_now;
            pad_at = Clock::now();
            ++st.pad_states;
        }
        if (Clock::now() - beat > std::chrono::seconds(1)) {  // battement de cœur Takion, chaque seconde (comme chiaki-ng)
            beat = Clock::now();
            if (!l.send_data(1, 1, hb)) break;
        }
        std::string m;
        std::uint8_t dtype = 0;
        if (!l.recv_data(m, have_info ? 8 : 500, &dtype)) continue;
        if (dtype == 7) { if (m.size() >= 3 && sink.on_rumble) sink.on_rumble(static_cast<std::uint8_t>(m[1]), static_cast<std::uint8_t>(m[2])); continue; }
        if (dtype != 0) continue;  // effets des gâchettes, infos de manette : plus tard
        std::vector<pb::Field> f;
        if (!pb::parse(m, f)) continue;
        std::uint64_t type = 99;
        for (const auto& x : f) if (x.num == 1 && x.wire == 0) type = x.v;
        if (type != 13) continue;  // STREAMINFO ; le reste (qualité, temps…) : ignoré pour l'instant
        for (const auto& x : f) {
            if (x.num != 15) continue;
            std::vector<pb::Field> info;
            if (!pb::parse(x.bytes, info)) continue;
            for (const auto& y : info)  // en-tête du son : voies, bits, fréquence, taille de trame
                if (y.num == 2 && y.wire == 2 && y.bytes.size() >= 10 && sink.on_audio_header)
                    sink.on_audio_header(static_cast<std::uint8_t>(y.bytes[0]), static_cast<int>(rd32(reinterpret_cast<const std::uint8_t*>(y.bytes.data()) + 2)));
            for (const auto& y : info) {
                if (y.num != 1 || have_info) continue;
                std::vector<pb::Field> res;
                if (!pb::parse(y.bytes, res)) continue;
                int w = 0, h = 0;
                std::string header;
                for (const auto& z : res) { if (z.num == 1) w = static_cast<int>(z.v); if (z.num == 2) h = static_cast<int>(z.v); if (z.num == 3) header = z.bytes; }
                if (sink.on_header) sink.on_header(header, w, h);
                have_info = true;
            }
        }
        std::string ackm;
        pb::field_varint(ackm, 1, 14);  // STREAMINFOACK
        if (!l.send_data(1, 1, ackm)) break;
    }
    flush();
    {   // fin propre : la PS5 sait que le client part (comme chiaki-ng)
        std::string reason, bye;
        pb::field_bytes(reason, 1, "Client Disconnecting");
        pb::field_varint(bye, 1, 8);
        pb::field_bytes(bye, 10, reason);
        (void)l.send_data(1, 1, bye);
    }
    if (stats) *stats = st;
    return r;
}

}  // namespace pbc::rp
