#include "core/unzip.hpp"

#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

#include "core/fs.hpp"
#include "core/util.hpp"
#include "zlib.h"

namespace pbc::unzip {
namespace {

std::uint32_t u16(const unsigned char* p) { return static_cast<std::uint32_t>(p[0] | p[1] << 8); }
std::uint32_t u32(const unsigned char* p) { return u16(p) | u16(p + 2) << 16; }

std::uint32_t crc_step(std::uint32_t c, const unsigned char* p, std::size_t n) {
    static const std::vector<std::uint32_t> table = [] {
        std::vector<std::uint32_t> t(256);
        for (std::uint32_t i = 0; i < 256; ++i) { std::uint32_t x = i; for (int k = 0; k < 8; ++k) x = x & 1 ? 0xEDB88320u ^ (x >> 1) : x >> 1; t[i] = x; }
        return t;
    }();
    for (std::size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c;
}

struct File {
    FILE* f = nullptr;
    explicit File(const std::string& p, const char* mode) : f(std::fopen(p.c_str(), mode)) {}
    ~File() { if (f) std::fclose(f); }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
};

// Un nom sans piège : relatif, des « / » seulement, ni « . » ni « .. », ni caractère de contrôle, ni « : ».
bool safe_path(const std::string& n) {
    if (n.empty() || n.size() > 512 || n[0] == '/') return false;
    for (unsigned char c : n) if (c < 0x20 || c == 0x7f || c == '\\' || c == ':') return false;
    std::size_t p = 0;
    while (p < n.size()) {
        const auto s = n.find('/', p);
        const std::string part = n.substr(p, s == std::string::npos ? std::string::npos : s - p);
        if (part.empty() || part == "." || part == ".." || part.size() > 200) return false;
        if (s == std::string::npos) break;
        p = s + 1;
    }
    return true;
}

}  // namespace

bool list(const std::string& path, const std::string& root, const Limits& lim, std::vector<zip::Entry>& out, std::string& error) {
    out.clear();
    error = "archive refusée : illisible ou abîmée";
    File in(path, "rb");
    if (!in.f) return false;
    ::fseeko(in.f, 0, SEEK_END);
    const std::int64_t size = ::ftello(in.f);
    if (size < 22) return false;
    const std::int64_t tail = size < 65557 ? size : 65557;
    std::vector<unsigned char> t(static_cast<std::size_t>(tail));
    ::fseeko(in.f, size - tail, SEEK_SET);
    if (std::fread(t.data(), 1, t.size(), in.f) != t.size()) return false;
    std::int64_t at = -1;
    for (std::int64_t i = tail - 22; i >= 0; --i) if (u32(&t[static_cast<std::size_t>(i)]) == 0x06054b50) { at = i; break; }
    if (at < 0) return false;
    const unsigned char* e = &t[static_cast<std::size_t>(at)];
    const std::uint64_t count = u16(e + 10), cd_size = u32(e + 12), cd_off = u32(e + 16);
    if (u16(e + 4) != 0 || u16(e + 8) != count || count == 0xFFFF || cd_off == 0xFFFFFFFFu || cd_size > lim.central || count > lim.entries ||
        cd_off + cd_size > static_cast<std::uint64_t>(size) || cd_size < count * 46) return false;
    std::vector<unsigned char> cd(static_cast<std::size_t>(cd_size));
    ::fseeko(in.f, static_cast<off_t>(cd_off), SEEK_SET);
    if (std::fread(cd.data(), 1, cd.size(), in.f) != cd.size()) return false;
    std::set<std::string> seen;
    std::uint64_t total = 0;
    std::size_t p = 0;
    for (std::uint64_t i = 0; i < count; ++i) {
        if (p + 46 > cd.size() || u32(&cd[p]) != 0x02014b50) return false;
        zip::Entry en;
        const std::uint32_t made = u16(&cd[p + 4]), flags = u16(&cd[p + 8]), attr = u32(&cd[p + 38]);
        en.method = static_cast<std::uint16_t>(u16(&cd[p + 10]));
        en.crc = u32(&cd[p + 16]);
        en.packed = u32(&cd[p + 20]);
        en.size = u32(&cd[p + 24]);
        const std::uint32_t nlen = u16(&cd[p + 28]), xlen = u16(&cd[p + 30]), clen = u16(&cd[p + 32]);
        en.header = u32(&cd[p + 42]);
        if (p + 46 + nlen > cd.size()) return false;
        en.name.assign(reinterpret_cast<const char*>(&cd[p + 46]), nlen);
        p += 46 + nlen + xlen + clen;
        if (flags & 1u) { error = "archive refusée : elle est chiffrée"; return false; }
        if (en.packed == 0xFFFFFFFFu || en.size == 0xFFFFFFFFu || en.header == 0xFFFFFFFFu) { error = "archive refusée : trop grosse"; return false; }
        if ((made >> 8) == 3) {  // écrite par Unix : le type est dans les attributs ; ni lien ni fichier spécial
            const std::uint32_t kind = (attr >> 28) & 0xF;
            if (kind != 0 && kind != 8 && kind != 4) { error = "archive refusée : elle contient un lien ou un fichier spécial"; return false; }
        }
        const bool dir = en.dir();
        const std::string bare = dir ? en.name.substr(0, en.name.size() - 1) : en.name;
        if (!safe_path(bare) || (bare != root && bare.rfind(root + "/", 0) != 0) || (bare == root && !dir)) { error = msgf("archive refusée : chemin inattendu (%s)", bare.substr(0, 80)); return false; }
        if (en.method != 0 && en.method != 8) { error = "archive refusée : compression inconnue"; return false; }
        if (dir && en.size) return false;
        std::string low = bare;
        for (auto& c : low) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        if (!seen.insert(low).second) { error = "archive refusée : deux fichiers ont le même nom"; return false; }
        total += en.size;
        if (total > lim.total) { error = "archive refusée : trop grosse une fois dépliée"; return false; }
        out.push_back(std::move(en));
    }
    if (out.empty()) return false;
    error.clear();
    return true;
}

bool extract(const std::string& path, const std::vector<zip::Entry>& entries, const std::string& strip, const std::string& dir,
             const std::function<bool(std::uint64_t)>& step, std::string& error) {
    File in(path, "rb");
    if (!in.f) { error = "archive refusée : illisible ou abîmée"; return false; }
    if (fs::exists(dir) || !fs::mkdirs(dir)) { error = "dossier d'attente impossible à créer"; return false; }
    std::uint64_t written = 0;
    std::vector<unsigned char> ib(1u << 16), ob(1u << 18);
    auto fail = [&](const std::string& why) { error = why; fs::remove_tree(dir); return false; };
    for (const auto& en : entries) {
        const std::string rel = en.name.size() > strip.size() + 1 ? en.name.substr(strip.size() + 1) : std::string();
        if (rel.empty()) continue;
        if (en.dir()) { fs::mkdirs(fs::join(dir, rel.substr(0, rel.size() - 1))); continue; }
        unsigned char lh[30];
        ::fseeko(in.f, static_cast<off_t>(en.header), SEEK_SET);
        if (std::fread(lh, 1, 30, in.f) != 30 || u32(lh) != 0x04034b50 || u16(lh + 8) != en.method || u16(lh + 26) != en.name.size()) return fail(msgf("archive refusée : illisible ou abîmée"));
        std::string local(en.name.size(), '\0');  // le nom du fichier doit être le même qu'au sommaire
        if (std::fread(local.data(), 1, local.size(), in.f) != local.size() || local != en.name) return fail(msgf("archive refusée : illisible ou abîmée"));
        ::fseeko(in.f, static_cast<off_t>(u16(lh + 28)), SEEK_CUR);
        const std::string file = fs::join(dir, rel);
        fs::mkdirs(std::string(fs::dirname(file)));
        const int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
        if (fd < 0) return fail(msgf("fichier impossible à écrire"));
        z_stream zs{};
        bool inflating = en.method == 8, ok = true, ended = en.method == 0;
        if (inflating) {
            zs.zalloc = [](voidpf, uInt n, uInt sz) -> voidpf { return std::calloc(n, sz); };
            zs.zfree = [](voidpf, voidpf q) { std::free(q); };
            if (inflateInit2(&zs, -15) != Z_OK) { ::close(fd); return fail(msgf("décompression impossible")); }
        }
        std::uint64_t left = en.packed, got = 0;
        std::uint32_t crc = 0xFFFFFFFFu;
        std::string why;
        auto put = [&](const unsigned char* d, std::size_t n) {
            if (got + n > en.size) { why = msgf("archive refusée : illisible ou abîmée"); return false; }  // plus que promis : bombe
            for (std::size_t off = 0; off < n;) {
                const ssize_t w = ::write(fd, d + off, n - off);
                if (w <= 0) { why = msgf("fichier impossible à écrire"); return false; }
                off += static_cast<std::size_t>(w);
            }
            crc = crc_step(crc, d, n);
            got += n;
            written += n;
            if (step && !step(written)) { why = msgf("annulée"); return false; }
            return true;
        };
        while (ok && left) {
            const std::size_t want = left < ib.size() ? static_cast<std::size_t>(left) : ib.size(), n = std::fread(ib.data(), 1, want, in.f);
            if (n != want) { ok = false; why = msgf("archive refusée : illisible ou abîmée"); break; }
            left -= n;
            if (!inflating) { ok = put(ib.data(), n); continue; }
            zs.next_in = ib.data();
            zs.avail_in = static_cast<uInt>(n);
            while (ok && !ended) {
                zs.next_out = ob.data();
                zs.avail_out = static_cast<uInt>(ob.size());
                const int rc = inflate(&zs, Z_NO_FLUSH);
                if (rc != Z_OK && rc != Z_STREAM_END && rc != Z_BUF_ERROR) { ok = false; why = msgf("archive refusée : illisible ou abîmée"); break; }
                const std::size_t made = ob.size() - zs.avail_out;
                if (made) ok = put(ob.data(), made);
                if (rc == Z_STREAM_END) ended = true;
                if (zs.avail_out) break;  // il faut lire la suite
            }
        }
        if (inflating) inflateEnd(&zs);
        if (::close(fd) != 0 && ok) { ok = false; why = msgf("fichier impossible à écrire"); }
        if (ok && (!ended || got != en.size || (crc ^ 0xFFFFFFFFu) != en.crc)) { ok = false; why = msgf("archive refusée : illisible ou abîmée"); }
        if (!ok) return fail(why);
    }
    return true;
}

}  // namespace pbc::unzip
