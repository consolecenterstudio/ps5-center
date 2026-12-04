// Galerie (PS5 Center) : les captures et les clips de cette console (/user/av_contents), en LECTURE SEULE. Liste gardée une
// minute, vignettes réduites et gardées comme celles des jaquettes, copie vers un disque ou un NAS par files_copy (jamais un
// déplacement, jamais une suppression).
// 30/11 : « Éditer » ne touche jamais l'original : renommer n'agit que sur nos copies (/data/Captures PS5, « Mes copies »),
// recadrer écrit une NOUVELLE image PNG dans ce même dossier.
// Le format exact du dossier n'est pas documenté : on prend les images et vidéos qu'on reconnaît à leur extension, et le numéro
// de jeu quand il est dans le chemin.
#include "engine.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <ctime>
#include <deque>
#include <fcntl.h>
#include <sys/stat.h>
#include <map>
#include <mutex>
#include <unistd.h>

#include "core/bounded.hpp"
#include "core/fs.hpp"
#include "core/image.hpp"
#include "core/util.hpp"
#include "files/files.hpp"

namespace pbc {

namespace {
constexpr const char* root = "/user/av_contents";
constexpr const char* copies_root = "/data/Captures PS5";  // 30/11 : nos copies (« Copier vers… » sur cette PS5, et les recadrages)
constexpr const char* copies_tag = "copies/";              // l'identifiant d'une de nos copies : « copies/<chemin sous le dossier> »
constexpr std::size_t max_items = 8000;

std::string ext_of(const std::string& n) {
    const auto d = n.rfind('.');
    std::string e = d == std::string::npos ? std::string() : n.substr(d + 1);
    for (auto& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return e;
}
const char* kind_of(const std::string& e) {
    if (e == "jpg" || e == "jpeg" || e == "png" || e == "jxr") return "photo";
    if (e == "mp4" || e == "webm") return "video";
    return nullptr;
}
std::string title_in(const std::string& s) {
    for (const char* k : {"PPSA", "CUSA"})
        for (std::size_t p = s.find(k); p != std::string::npos; p = s.find(k, p + 1)) {
            bool ok = p + 9 <= s.size();
            for (std::size_t i = p + 4; ok && i < p + 9; ++i) ok = s[i] >= '0' && s[i] <= '9';
            if (ok) return s.substr(p, 9);
        }
    return "";
}
// Un identifiant = le chemin sous la galerie. Jamais « .. », jamais un chemin absolu.
bool safe_rel(const std::string& r) {
    if (r.empty() || r[0] == '/' || r.size() > 400 || r.find('\0') != std::string::npos || r.find('\\') != std::string::npos) return false;
    std::size_t s = 0;
    while (s <= r.size()) {
        const auto e = std::min(r.find('/', s), r.size());
        const std::string part = r.substr(s, e - s);
        if (part.empty() || part[0] == '.') return false;
        s = e + 1;
    }
    return kind_of(ext_of(r)) != nullptr;
}
bool thumbs_dir(const std::string& rel) { return rel.find("thumbnail") != std::string::npos; }
bool is_copy(const std::string& id) { return id.rfind(copies_tag, 0) == 0; }
// 30/11 : le chemin sur la console d'un identifiant (galerie ou nos copies) ; vide : refusé.
std::string console_path(const std::string& id) {
    if (is_copy(id)) { const std::string r = id.substr(std::strlen(copies_tag)); return safe_rel(r) ? fs::join(copies_root, r) : std::string(); }
    return safe_rel(id) ? fs::join(root, id) : std::string();
}

// 29/11 : la durée d'un clip .webm, en secondes (0 : inconnue), lue dans son en-tête (64 Ko au plus) : Info › TimecodeScale
// (2A D7 B1, entier, 1 000 000 par défaut) et Duration (44 89, flottant de 4 ou 8 octets). Gardée par fichier (chemin, date,
// taille) : la liste, relue chaque minute, ne relit pas les en-têtes.
std::int64_t webm_seconds(const std::string& head) {
    const auto* b = reinterpret_cast<const unsigned char*>(head.data());
    const std::size_t n = head.size();
    double scale = 1000000.0, dur = -1;
    for (std::size_t i = 0; i + 4 < n; ++i) {
        if (b[i] == 0x2A && i + 4 < n && b[i + 1] == 0xD7 && b[i + 2] == 0xB1 && (b[i + 3] & 0xF8) == 0x80) {
            const std::size_t len = b[i + 3] & 0x07;
            if (len >= 1 && i + 4 + len <= n) { std::uint64_t v = 0; for (std::size_t k = 0; k < len; ++k) v = v << 8 | b[i + 4 + k]; if (v) scale = static_cast<double>(v); }
        }
        if (b[i] == 0x44 && b[i + 1] == 0x89 && (b[i + 2] == 0x84 || b[i + 2] == 0x88) && dur < 0) {
            const std::size_t len = b[i + 2] == 0x84 ? 4 : 8;
            if (i + 3 + len > n) continue;
            std::uint64_t v = 0;
            for (std::size_t k = 0; k < len; ++k) v = v << 8 | b[i + 3 + k];
            if (len == 4) { std::uint32_t u = static_cast<std::uint32_t>(v); float f; std::memcpy(&f, &u, 4); dur = f; }
            else { double f; std::memcpy(&f, &v, 8); dur = f; }
        }
    }
    if (!(dur > 0) || dur * scale / 1e9 > 24 * 3600.0) return 0;
    return static_cast<std::int64_t>(dur * scale / 1e9 + 0.5);
}
std::int64_t clip_seconds(const std::string& rel, const std::string& path, const fs::Entry& e) {
    static std::mutex mu;
    static std::map<std::string, std::int64_t> known;
    const std::string k = rel + "|" + std::to_string(e.mtime) + "|" + std::to_string(e.size);
    { std::lock_guard<std::mutex> l(mu); if (const auto f = known.find(k); f != known.end()) return f->second; }
    std::string head;
    std::int64_t s = 0;
    if (const int fd = ::open(fs::host(path).c_str(), O_RDONLY); fd >= 0) {  // l'en-tête seul (64 Ko), dans le fil de la liste
        head.resize(64 * 1024);
        const ssize_t r = ::pread(fd, head.data(), head.size(), 0);
        head.resize(r > 0 ? static_cast<std::size_t>(r) : 0);
        ::close(fd);
        s = webm_seconds(head);
    }
    std::lock_guard<std::mutex> l(mu);
    if (known.size() > 4000) known.clear();
    known[k] = s;
    return s;
}

void walk(const std::string& rel, int depth, std::vector<Json>& out, std::map<std::string, std::string>& thumbs, const char* base = root, const char* prefix = "") {
    if (depth > 8 || out.size() >= max_items) return;
    std::vector<fs::Entry> es;
    if (!fs::list(fs::host(rel.empty() ? std::string(base) : fs::join(base, rel)), es)) return;
    for (const auto& e : es) {
        if (e.name.empty() || e.name[0] == '.') continue;
        const std::string p = rel.empty() ? e.name : rel + "/" + e.name;
        if (e.dir) { walk(p, depth + 1, out, thumbs, base, prefix); continue; }
        const std::string ext = ext_of(e.name);
        const char* k = kind_of(ext);
        if (!k || e.size == 0) continue;
        if (!*prefix && thumbs_dir(p)) { if (ext != "mp4" && ext != "webm") thumbs[e.name.substr(0, e.name.rfind('.'))] = p; continue; }  // C28 : .jxr compris
        if (out.size() >= max_items) return;
        Json j = Json::object();
        j.set("id", prefix + p); j.set("kind", k); j.set("name", e.name); j.set("ext", ext); j.set("size", static_cast<std::int64_t>(e.size)); j.set("at", e.mtime);
        j.set("title_id", title_in(p));
        if (*prefix) j.set("copy", true);  // 30/11 : une de nos copies (renommable)
        if (ext == "webm") if (const std::int64_t s = clip_seconds(prefix + p, fs::join(base, p), e)) j.set("duration", s);  // 29/11 : la durée d'un clip
        out.push_back(std::move(j));
    }
}
// 29/11 : une vignette qui manque est dite au journal (une ligne par minute au plus) : pourquoi la télé n'en montre pas.
// 29/11 (suite) : et gardée en mémoire (500 au plus) : /center/gallery dit combien n'ont pas d'aperçu, et pourquoi.
std::mutex no_thumb_mu;
std::map<std::string, std::string>& no_thumb() { static auto* m = new std::map<std::string, std::string>; return *m; }
void note_no_thumb(const std::string& id, const std::string& why) {
    {
        std::lock_guard<std::mutex> l(no_thumb_mu);
        auto& m = no_thumb();
        if (m.size() < 500 || m.count(id)) m[id] = why;
    }
    static std::atomic<std::int64_t> last{0};
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    if (now - last.load() < 60) return;
    last = now;
    log("galerie : pas d'aperçu pour %s (%s)", id.c_str(), why.c_str());
}
void thumb_ok(const std::string& id) { std::lock_guard<std::mutex> l(no_thumb_mu); no_thumb().erase(id); }
Gate list_gate{"gallery-list"}, thumb_gate{"gallery-thumb", 2}, file_gate{"gallery-file", 2}, copy_gate{"gallery-copy"}, stream_gate{"gallery-stream", 2}, edit_gate{"gallery-edit"};

// C28 : le cache des vignettes ne dépasse pas 300 Mo : après une écriture sur 32, les plus anciennes partent (jamais au
// défilement : seulement dans le fil qui vient d'écrire).
void prune_cache(const std::string& dir) {
    static std::atomic<unsigned> writes{0};
    if (++writes % 32 != 0) return;
    std::vector<fs::Entry> es;
    if (!fs::list(dir, es)) return;
    std::uint64_t total = 0;
    for (const auto& e : es) total += e.size;
    if (total <= (300ull << 20)) return;
    std::sort(es.begin(), es.end(), [](const fs::Entry& a, const fs::Entry& b) { return a.mtime < b.mtime; });
    for (const auto& e : es) {
        if (total <= (250ull << 20)) break;
        if (e.dir || e.name.size() < 5 || e.name.compare(e.name.size() - 4, 4, ".png") != 0) continue;
        if (::unlink(fs::join(dir, e.name).c_str()) == 0) total -= e.size;
    }
}

// Tout dans le fil à part : la date du fichier, le cache, le décodage.
std::mutex& decode_one() { static std::mutex one; return one; }  // une seule image décodée à la fois (vignettes, recadrages)
bool make_thumb(const std::string& rel, const std::string& cache_dir, int max, std::string& png, std::string* why = nullptr) {
    std::mutex& one = decode_one();
    const std::string src = fs::host(console_path(rel));
    fs::Entry e;
    auto fail = [&](const char* w) { if (why) *why = std::string(w) + " : " + std::string(fs::basename(rel)); return false; };  // 29/11 : la vraie raison
    if (!fs::stat(src, e) || e.dir) return fail("vignette absente");
    const std::string cache = fs::join(cache_dir, sha256_hex("g|" + rel + "|" + std::to_string(e.mtime) + "|" + std::to_string(e.size) + "|" + std::to_string(max)).substr(0, 32) + ".png");
    if (fs::read(cache, png, 8u << 20)) return true;
    std::lock_guard<std::mutex> l(one);
    if (fs::read(cache, png, 8u << 20)) return true;
    std::string data;
    std::vector<std::uint32_t> rgba, small;
    int w = 0, h = 0, sw = 0, sh = 0;
    if (!fs::read(src, data, 48u << 20)) return fail("lecture impossible");
    if (image::is_jxr(data)) { if (!image::decode_jxr(data, max, small, sw, sh)) return fail("JPEG XR non décodé"); }  // C28 : JPEG XR de la PS5
    else {
        if (data.size() > (24u << 20)) return fail("image trop grande");
        if (!image::decode(data, rgba, w, h)) return fail(data.size() < 16 ? "fichier vide" : "format d'image inconnu");
        image::fit(rgba, w, h, max, small, sw, sh);
    }
    image::encode_png(small.data(), static_cast<unsigned>(sw), static_cast<unsigned>(sh), png);
    fs::write_atomic(cache, png);
    prune_cache(cache_dir);
    return true;
}
}  // namespace

// Faux : coupée, ou le disque ne répond pas (fil à part, 6 s au plus).
bool Engine::gallery_read_locked() {
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    if (gallery_at_ && now - gallery_at_ < 60) return true;
    struct Box { std::vector<Json> v; std::map<std::string, std::string> thumbs; bool present = false; };
    auto box = std::make_shared<Box>();
    if (!run_bounded(list_gate, 6000, [box] { box->present = fs::is_dir(fs::host(root)); walk("", 0, box->v, box->thumbs); })) { log("galerie : le disque n'a pas répondu"); return false; }
    std::vector<Json>& v = box->v;
    std::map<std::string, std::string>& thumbs = box->thumbs;
    std::sort(v.begin(), v.end(), [](const Json& a, const Json& b) { return a["at"].as_int() > b["at"].as_int(); });
    Json a = Json::array(), t = Json::object();
    for (auto& x : v) a.push(std::move(x));
    for (const auto& [k, p] : thumbs) t.set(k, p);
    gallery_items_ = a; gallery_thumbs_ = t; gallery_at_ = now; gallery_present_ = box->present;
    return true;
}

// ?kind=photo|video&title=…&from=0&count=60 : la plus récente d'abord. `games` : ce qui existe, pour le filtre.
Json Engine::gallery(const std::string& kind, const std::string& title, std::size_t from, std::size_t count, const std::string& source) {
    Json items;
    bool present = false;
    if (!center_feature("gallery")) { Json o = Json::object(); o.set("off", true); o.set("items", Json::array()); o.set("total", 0); o.set("photos", 0); o.set("videos", 0); o.set("bytes", 0); o.set("games", Json::array()); return o; }
    if (source == "copies") {  // 30/11 : « Mes copies » : lu à chaque demande (un petit dossier à nous), fil à part, 6 s au plus
        struct Box { std::vector<Json> v; std::map<std::string, std::string> thumbs; bool present = false; };
        auto box = std::make_shared<Box>();
        if (!run_bounded(list_gate, 6000, [box] { box->present = fs::is_dir(fs::host(copies_root)); walk("", 0, box->v, box->thumbs, copies_root, copies_tag); })) { log("galerie : le disque n'a pas répondu (mes copies)"); return Json(); }
        std::sort(box->v.begin(), box->v.end(), [](const Json& a, const Json& b) { return a["at"].as_int() > b["at"].as_int(); });
        items = Json::array();
        for (auto& x : box->v) items.push(std::move(x));
        present = box->present;
    } else { std::lock_guard<std::mutex> l(gallery_mu_); if (!gallery_read_locked()) return Json(); items = gallery_items_; present = gallery_present_; }
    std::map<std::string, std::string> names;
    { MuGuard l(mu_, __FILE__, __LINE__); for (const auto& it : items_) if (!it.title_id.empty() && !it.title.empty()) names.emplace(it.title_id, it.title); }
    std::map<std::string, std::int64_t> games;
    std::int64_t photos = 0, videos = 0, bytes = 0;
    std::size_t total = 0;
    Json page = Json::array();
    count = std::clamp<std::size_t>(count, 1, 200);
    for (const auto& x : items.items()) {
        (x["kind"].as_string() == "video" ? videos : photos) += 1;
        bytes += x["size"].as_int();
        const std::string tid = x["title_id"].as_string();
        games[tid] += 1;
        if ((!kind.empty() && x["kind"].as_string() != kind) || (!title.empty() && tid != title)) continue;
        if (total >= from && page.size() < count) {
            Json y = x;
            const auto n = names.find(tid);
            y.set("game", n != names.end() ? n->second : tid);
            page.push(y);
        }
        ++total;
    }
    Json gs = Json::array();
    for (const auto& [tid, n] : games) {
        if (tid.empty()) continue;
        Json g = Json::object();
        const auto nm = names.find(tid);
        g.set("title_id", tid); g.set("name", nm != names.end() ? nm->second : tid); g.set("count", n);
        gs.push(g);
    }
    Json out = Json::object();
    out.set("present", present);
    if (source == "copies") { out.set("source", "copies"); out.set("dir", copies_root); }
    out.set("items", page); out.set("total", static_cast<std::int64_t>(total)); out.set("photos", photos); out.set("videos", videos); out.set("bytes", bytes); out.set("games", gs);
    {   // 29/11 : les éléments sans aperçu vus jusqu'ici (demandés par la télé ou le web), et pourquoi
        Json np = Json::object(), why = Json::object();
        std::lock_guard<std::mutex> l(no_thumb_mu);
        for (const auto& [id, w] : no_thumb()) { const std::string k = w.substr(0, w.find(" : ")); why.set(k, why[k].as_int(0) + 1); }
        np.set("count", static_cast<std::int64_t>(no_thumb().size())); np.set("why", why);
        out.set("no_preview", np);
    }
    return out;
}

// La vignette d'une capture (elle-même réduite) ou d'un clip (celle que la console garde, si on la trouve).
bool Engine::gallery_thumb(const std::string& id, int max, std::string& png) {
    if (!center_feature("gallery") || console_path(id).empty()) return false;
    std::string rel = id;
    if (const std::string e = ext_of(id); e == "mp4" || e == "webm" || e == "jxr") {
        const std::string name(fs::basename(id));
        std::lock_guard<std::mutex> l(gallery_mu_);
        if (!gallery_read_locked()) return false;
        rel = gallery_thumbs_[name].as_string();  // C28 : celle de la PS5 (« <nom>.jxr.jxr », « <nom>.webm.jxr »)
        if (rel.empty()) rel = gallery_thumbs_[name.substr(0, name.rfind('.'))].as_string();
        if (rel.empty() && e == "jxr") rel = id;  // une capture sans vignette : la capture elle-même, réduite à la source
        if (rel.empty()) { note_no_thumb(id, "pas de vignette de la console"); return false; }
    }
    struct Box { std::string png, why; bool ok = false; };
    auto box = std::make_shared<Box>();
    const std::string dir = fs::host(fs::join(dir_, "vignettes"));
    if (!run_bounded(thumb_gate, 10000, [box, rel, dir, max] { box->ok = make_thumb(rel, dir, max, box->png, &box->why); })) { note_no_thumb(id, "trop longue ou occupée"); return false; }
    if (!box->ok) { note_no_thumb(id, box->why.empty() ? std::string("illisible") : box->why); return false; }
    thumb_ok(id);
    png = box->png;
    return true;
}

// C28 : l'image en grand (1920 au plus) : une capture elle-même ; un clip, la vignette que la console garde.
bool Engine::gallery_view(const std::string& id, int max, std::string& png) {
    if (!center_feature("gallery") || console_path(id).empty()) return false;
    std::string rel = id;
    if (const std::string e = ext_of(id); e == "mp4" || e == "webm") {
        const std::string name(fs::basename(id));
        std::lock_guard<std::mutex> l(gallery_mu_);
        if (!gallery_read_locked()) return false;
        rel = gallery_thumbs_[name].as_string();
        if (rel.empty()) rel = gallery_thumbs_[name.substr(0, name.rfind('.'))].as_string();
        if (rel.empty()) return false;
    }
    struct Box { std::string png; bool ok = false; };
    auto box = std::make_shared<Box>();
    const std::string dir = fs::host(fs::join(dir_, "vignettes"));
    if (!run_bounded(thumb_gate, 15000, [box, rel, dir, max] { box->ok = make_thumb(rel, dir, max, box->png); }) || !box->ok) return false;
    png = box->png;
    return true;
}

// Le fichier lui-même : son chemin sur l'hôte, sa taille et son type (le serveur l'envoie par morceaux).
bool Engine::gallery_file(const std::string& id, std::string& path, std::uint64_t& size, std::string& type) {
    if (!center_feature("gallery") || console_path(id).empty()) return false;
    path = fs::host(console_path(id));
    struct Box { fs::Entry e; bool ok = false; };
    auto box = std::make_shared<Box>();
    if (!run_bounded(file_gate, 3000, [box, path] { box->ok = fs::stat(path, box->e) && !box->e.dir; }) || !box->ok) return false;
    size = box->e.size;
    const std::string x = ext_of(id);
    type = x == "png" ? "image/png" : x == "jxr" ? "image/jxr" : x == "mp4" ? "video/mp4" : x == "webm" ? "video/webm" : "image/jpeg";
    return true;
}

// Envoyer un fichier par morceaux : un fil à part lit (au plus 2 morceaux d'avance), celui-ci envoie. Le disque se tait 10 s, le
// client s'en va ou le moteur s'arrête : on arrête, et le fil de lecture s'arrête de lui-même dès qu'il revient.
bool Engine::gallery_stream(const std::string& path, std::uint64_t from, std::uint64_t to, const std::function<bool()>& stopping, const std::function<bool(const char*, std::size_t)>& out) {
    struct Pipe { std::mutex mu; std::condition_variable cv; std::deque<std::string> q; bool end = false, bad = false, quit = false; };
    auto p = std::make_shared<Pipe>();
    const auto ticket = bounded::start(stream_gate, [p, path, from, to] {
        const int in = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        bool bad = in < 0;
        for (std::uint64_t at = from; !bad && at <= to;) {
            std::string b(static_cast<std::size_t>(std::min<std::uint64_t>(256 * 1024, to - at + 1)), '\0');
            const ssize_t n = ::pread(in, b.data(), b.size(), static_cast<off_t>(at));
            if (n <= 0) { bad = true; break; }
            b.resize(static_cast<std::size_t>(n));
            at += static_cast<std::uint64_t>(n);
            std::unique_lock<std::mutex> l(p->mu);
            p->cv.wait(l, [&] { return p->quit || p->q.size() < 2; });
            if (p->quit) break;
            p->q.push_back(std::move(b));
            p->cv.notify_all();
        }
        if (in >= 0) ::close(in);
        std::lock_guard<std::mutex> l(p->mu);
        p->end = true;
        p->bad = bad;
        p->cv.notify_all();
    });
    if (!ticket) { bounded::missed() = true; return false; }
    bool ok = true;
    for (int quiet = 0;;) {
        std::string b;
        {
            std::unique_lock<std::mutex> l(p->mu);
            p->cv.wait_for(l, std::chrono::milliseconds(200), [&] { return !p->q.empty() || p->end; });
            if (!p->q.empty()) { b = std::move(p->q.front()); p->q.pop_front(); p->cv.notify_all(); quiet = 0; }
            else if (p->end) { ok = !p->bad; break; }
        }
        if (stopping()) { ok = false; break; }
        if (b.empty()) { if (++quiet >= 50) { ok = false; break; } continue; }  // 10 s sans un octet
        if (!out(b.data(), b.size())) { ok = false; break; }
    }
    { std::lock_guard<std::mutex> l(p->mu); p->quit = true; p->cv.notify_all(); }
    if (!bounded::wait(ticket, stream_gate, ok ? 1000 : 50)) log("galerie : la lecture d'un fichier ne revient pas");
    return ok;
}

// {ids:[…], dst_place, dst_dir?} → une tâche de copie par dossier de départ. La galerie n'est jamais modifiée.
Json Engine::gallery_copy(const Json& b, std::string& error) {
    const Json& ids = b["ids"];
    if (!ids.is_array() || ids.size() == 0 || ids.size() > 500) { error = "rien de choisi"; return Json(); }
    std::map<std::string, Json> by;
    for (const auto& i : ids.items()) {
        const std::string id = i.as_string();
        const std::string full = console_path(id);  // 30/11 : nos copies aussi
        if (full.empty()) { error = "chemin invalide"; return Json(); }
        Json& names = by.emplace(std::string(fs::dirname(full)), Json::array()).first->second;
        names.push(std::string(fs::basename(full)));
    }
    const std::string dst = b["dst_place"].as_string();
    std::string dir = b["dst_dir"].as_string();
    if (dir.empty()) {
        std::string base;
        const Json places = files_places();
        for (const auto& p : places.items()) if (p["id"].as_string() == dst) base = p["root"].as_string() == "/user" ? std::string("/data") : p["root"].as_string();
        if (base.empty()) { error = "destination introuvable (disque débranché ?)"; return Json(); }
        while (base.size() > 1 && base.back() == '/') base.pop_back();
        dir = (base == "/" ? std::string() : base) + "/Captures PS5";
    }
    if (dir == root || dir.rfind(std::string(root) + "/", 0) == 0) { error = "la galerie de la console n'est jamais modifiée"; return Json(); }
    if ((dst == "internal" || dst.empty()) && by.count(dir)) { error = "déjà dans ce dossier"; return Json(); }  // 30/11 : une copie vers son propre dossier
    // Un disque d'ici : présent ? (fil à part, 3 s). En retard, rien n'est lancé. Un NAS ou une autre PS5 : la tâche s'y connecte
    // elle-même et dit « injoignable » ; ce fil n'attend jamais le réseau.
    if (dst.rfind("remote:", 0) != 0 && dst.rfind("peerfiles:", 0) != 0) {
        Place p;
        if (!resolve_place(dst, p, error)) return Json();
        const std::string mount = fs::host(p.mount);
        auto there = std::make_shared<bool>(false);
        if (!run_bounded(copy_gate, 3000, [there, mount] { *there = fs::is_dir(mount); })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return Json(); }
        if (!*there) { error = "destination introuvable (disque débranché ?)"; return Json(); }
    } else {
        bool known = false;
        const Json places = files_places();
        for (const auto& x : places.items()) known = known || x["id"].as_string() == dst;
        if (!known) { error = "destination introuvable (disque débranché ?)"; return Json(); }
    }
    Json tasks = Json::array();
    for (const auto& [src, names] : by) {
        Json c = Json::object();
        c.set("src_place", "internal"); c.set("src_dir", src); c.set("dst_place", dst); c.set("dst_dir", dir); c.set("names", names); c.set("move", false);
        const std::string t = files_copy(c, error, false);
        if (t.empty()) return tasks.size() ? tasks : Json();
        tasks.push(t);
    }
    Json out = Json::object();
    out.set("tasks", tasks);
    out.set("dir", dir);
    return out;
}

std::string Engine::gallery_path(const std::string& id) { return console_path(id); }

// 30/11 : Éditer › Renommer : seulement une de nos copies (jamais la galerie de la console). {id, name} → {id} ; l'extension
// reste celle du fichier.
Json Engine::gallery_rename(const Json& b, std::string& error) {
    if (!center_feature("gallery")) { error = "galerie coupée"; return Json(); }
    const std::string id = b["id"].as_string();
    if (!is_copy(id)) { error = "seules nos copies se renomment : la galerie de la console n'est jamais modifiée"; return Json(); }
    const std::string src = console_path(id);
    if (src.empty()) { error = "chemin invalide"; return Json(); }
    const std::string base(fs::basename(src)), ext = base.substr(base.rfind('.'));
    std::string name = b["name"].as_string();
    while (!name.empty() && (name.back() == ' ' || name.back() == '.')) name.pop_back();
    while (!name.empty() && name.front() == ' ') name.erase(0, 1);
    if (name.size() > ext.size() && ext_of(name) == ext_of(base)) name.resize(name.size() - ext.size());  // l'extension tapée en plus
    bool bad = name.empty() || name.size() > 120 || name[0] == '.';
    for (const char c : name) bad = bad || static_cast<unsigned char>(c) < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|';
    if (bad) { error = "nom invalide : 120 caractères au plus, sans / : * ? \" < > |"; return Json(); }
    if (name + ext == base) { error = "c'est déjà son nom"; return Json(); }
    const std::string dst = fs::join(std::string(fs::dirname(src)), name + ext);
    struct Box { bool taken = false, ok = false; };
    auto box = std::make_shared<Box>();
    const std::string hs = fs::host(src), hd = fs::host(dst);
    if (!run_bounded(edit_gate, 3000, [box, hs, hd] { box->taken = fs::exists(hd); if (!box->taken) box->ok = ::rename(hs.c_str(), hd.c_str()) == 0; })) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return Json(); }
    if (box->taken) { error = "ce nom est déjà pris"; return Json(); }
    if (!box->ok) { error = "renommage impossible"; return Json(); }
    log("galerie : copie renommée : %s → %s", base.c_str(), (name + ext).c_str());
    Json out = Json::object();
    out.set("id", id.substr(0, id.rfind('/') + 1) + name + ext);
    return out;
}

// 30/11 : Éditer › Recadrer : une NOUVELLE image PNG dans « Mes copies », jamais l'original. {id, format: 1:1|4:3|9:16|16:9,
// zoom: 1 à 3, cx, cy: le centre (0 à 1)} → {id, w, h}. Le plus grand cadre de ce format dans l'image, divisé par le zoom.
Json Engine::gallery_crop(const Json& b, std::string& error) {
    if (!center_feature("gallery")) { error = "galerie coupée"; return Json(); }
    const std::string id = b["id"].as_string(), src = console_path(id);
    if (src.empty()) { error = "chemin invalide"; return Json(); }
    if (std::strcmp(kind_of(ext_of(id)), "photo") != 0) { error = "seules les captures se recadrent"; return Json(); }
    const std::string f = b["format"].as_string();
    int aw = 0, ah = 0;
    if (f == "1:1") { aw = 1; ah = 1; } else if (f == "4:3") { aw = 4; ah = 3; } else if (f == "9:16") { aw = 9; ah = 16; } else if (f == "16:9") { aw = 16; ah = 9; }
    if (!aw) { error = "format inconnu"; return Json(); }
    const double zoom = std::clamp(b["zoom"].as_number(1), 1.0, 3.0), cx = std::clamp(b["cx"].as_number(0.5), 0.0, 1.0), cy = std::clamp(b["cy"].as_number(0.5), 0.0, 1.0);
    std::string stem(fs::basename(src));
    stem.resize(stem.rfind('.'));
    char tag[32];
    std::snprintf(tag, sizeof tag, zoom > 1.01 ? " %dx%d x%.3g" : " %dx%d", aw, ah, zoom);
    struct Box { std::string name, why; int w = 0, h = 0; };
    auto box = std::make_shared<Box>();
    const std::string hs = fs::host(src), dir = fs::host(copies_root), want = stem + tag;
    const bool ok = run_bounded(edit_gate, 30000, [box, hs, dir, want, aw, ah, zoom, cx, cy] {
        std::lock_guard<std::mutex> l(decode_one());
        std::string data;
        std::vector<std::uint32_t> px;
        int w = 0, h = 0;
        if (!fs::read(hs, data, 48u << 20)) { box->why = "lecture impossible"; return; }
        if (image::is_jxr(data) ? !image::decode_jxr(data, 0, px, w, h) : (data.size() > (24u << 20) || !image::decode(data, px, w, h))) { box->why = "image illisible"; return; }
        data.clear();
        int cw = w, ch = h;
        if (static_cast<long long>(w) * ah > static_cast<long long>(h) * aw) cw = static_cast<int>(static_cast<long long>(h) * aw / ah); else ch = static_cast<int>(static_cast<long long>(w) * ah / aw);
        cw = std::max(16, static_cast<int>(cw / zoom)); ch = std::max(16, static_cast<int>(ch / zoom));
        cw = std::min(cw, w); ch = std::min(ch, h);
        const int x0 = std::clamp(static_cast<int>(cx * w - cw / 2.0), 0, w - cw), y0 = std::clamp(static_cast<int>(cy * h - ch / 2.0), 0, h - ch);
        std::vector<std::uint32_t> out(static_cast<std::size_t>(cw) * static_cast<std::size_t>(ch));
        for (int y = 0; y < ch; ++y) std::memcpy(&out[static_cast<std::size_t>(y) * cw], &px[static_cast<std::size_t>(y0 + y) * w + x0], static_cast<std::size_t>(cw) * 4);
        px.clear(); px.shrink_to_fit();
        std::string png;
        image::encode_png(out.data(), static_cast<unsigned>(cw), static_cast<unsigned>(ch), png);
        if (!fs::mkdirs(dir)) { box->why = "dossier « Captures PS5 » impossible à créer"; return; }
        std::string name = want + ".png";
        for (int i = 2; fs::exists(fs::join(dir, name)) && i < 100; ++i) name = want + " (" + std::to_string(i) + ").png";
        if (!fs::write_atomic(fs::join(dir, name), png)) { box->why = "écriture impossible (disque plein ?)"; return; }
        box->name = name; box->w = cw; box->h = ch;
    });
    if (!ok) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return Json(); }
    if (box->name.empty()) { error = box->why.empty() ? std::string("recadrage impossible") : box->why; return Json(); }
    log("galerie : recadrée en copie : %s (%dx%d)", box->name.c_str(), box->w, box->h);
    Json out = Json::object();
    out.set("id", std::string(copies_tag) + box->name); out.set("w", box->w); out.set("h", box->h); out.set("dir", copies_root);
    return out;
}

// 2/12 : Éditer › Couper une vidéo : une NOUVELLE copie .webm dans « Mes copies », jamais l'original. Sans réencodage : notre
// propre lecture du format (EBML / Matroska) ; on garde l'en-tête, Info (la durée réécrite) et Tracks, puis les grappes
// (Cluster) de la coupe, à partir de la dernière image clé avant le début demandé ; leurs temps repartent de zéro. Les index
// (SeekHead, Cues) ne sont pas recopiés : un lecteur lit la copie du début à la fin.
namespace {
struct WebmReader {
    int fd = -1;
    std::uint64_t size = 0;
    bool read_at(std::uint64_t off, void* buf, std::size_t n) const {
        if (off + n > size) return false;
        return ::pread(fd, buf, n, static_cast<off_t>(off)) == static_cast<ssize_t>(n);
    }
    // Un en-tête d'élément : identifiant (avec ses bits de longueur), taille (~0 : inconnue), longueur de l'en-tête.
    bool head(std::uint64_t off, std::uint32_t& id, std::uint64_t& len, std::size_t& hl) const {
        unsigned char b[12] = {};
        const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(12, size > off ? size - off : 0));
        if (n < 2 || !read_at(off, b, n)) return false;
        int il = 1;
        while (il <= 4 && !(b[0] & (0x80 >> (il - 1)))) ++il;
        if (il > 4 || static_cast<std::size_t>(il) >= n) return false;
        id = 0;
        for (int i = 0; i < il; ++i) id = id << 8 | b[i];
        const unsigned char s0 = b[il];
        int sl = 1;
        while (sl <= 8 && !(s0 & (0x80 >> (sl - 1)))) ++sl;
        if (sl > 8 || static_cast<std::size_t>(il + sl) > n) return false;
        std::uint64_t v = s0 & (0xFF >> sl);
        bool all = v == (0xFFu >> sl);
        for (int i = 1; i < sl; ++i) { v = v << 8 | b[il + i]; all = all && b[il + i] == 0xFF; }
        len = all ? ~0ull : v;
        hl = static_cast<std::size_t>(il + sl);
        return true;
    }
};
bool segment_level(std::uint32_t id) {  // un élément de premier niveau du segment : la fin d'une grappe de taille inconnue
    return id == 0x1F43B675 || id == 0x1C53BB6B || id == 0x1254C367 || id == 0x1941A469 || id == 0x1043A770 || id == 0x114D9B74 || id == 0x1549A966 || id == 0x1654AE6B;
}
std::uint64_t uint_be(const unsigned char* p, std::size_t n) { std::uint64_t v = 0; for (std::size_t i = 0; i < n; ++i) v = v << 8 | p[i]; return v; }
void put_id(std::string& o, std::uint32_t id) {  // l'identifiant tel quel (ses bits de longueur compris), 1 à 4 octets
    const int n = id > 0xFFFFFF ? 4 : id > 0xFFFF ? 3 : id > 0xFF ? 2 : 1;
    for (int i = n - 1; i >= 0; --i) o += static_cast<char>((id >> (8 * i)) & 0xFF);
}
void put_size8(std::string& o, std::uint64_t v) { o += static_cast<char>(0x01); for (int s = 48; s >= 0; s -= 8) o += static_cast<char>((v >> s) & 0xFF); }
void put_uint(std::string& o, std::uint32_t id, std::uint64_t v) {
    std::string d;
    do { d.insert(d.begin(), static_cast<char>(v & 0xFF)); v >>= 8; } while (v);
    put_id(o, id); o += static_cast<char>(0x80 | d.size()); o += d;
}
void put_double(std::string& o, std::uint32_t id, double f) {
    std::uint64_t v;
    std::memcpy(&v, &f, 8);
    put_id(o, id); o += static_cast<char>(0x88);
    for (int s = 56; s >= 0; s -= 8) o += static_cast<char>((v >> s) & 0xFF);
}
// Les enfants d'un élément lu en entier : (identifiant, début des données, taille, début de l'élément).
struct Child { std::uint32_t id; std::size_t data, len, at; };
std::vector<Child> children(const std::string& b) {
    std::vector<Child> out;
    for (std::size_t o = 0; o + 2 <= b.size();) {
        const auto* p = reinterpret_cast<const unsigned char*>(b.data()) + o;
        int il = 1;
        while (il <= 4 && !(p[0] & (0x80 >> (il - 1)))) ++il;
        if (il > 4 || o + il >= b.size()) break;
        std::uint32_t id = 0;
        for (int i = 0; i < il; ++i) id = id << 8 | p[i];
        int sl = 1;
        while (sl <= 8 && !(p[il] & (0x80 >> (sl - 1)))) ++sl;
        if (sl > 8 || o + il + sl > b.size()) break;
        std::uint64_t v = p[il] & (0xFF >> sl);
        for (int i = 1; i < sl; ++i) v = v << 8 | p[il + i];
        const std::size_t data = o + il + sl;
        if (v > b.size() - data) break;
        out.push_back({id, data, static_cast<std::size_t>(v), o});
        o = data + static_cast<std::size_t>(v);
    }
    return out;
}
struct ClusterAt { std::uint64_t off, len; std::size_t hl; std::uint64_t tc; bool key; };

// La coupe elle-même : faux et `why` si le fichier ne se lit pas comme un WebM.
bool webm_trim(const std::string& src, const std::string& dst, double from_s, double to_s, double& kept_s, std::string& why) {
    WebmReader r;
    r.fd = ::open(src.c_str(), O_RDONLY);
    if (r.fd < 0) { why = "lecture impossible"; return false; }
    struct stat st{};
    if (::fstat(r.fd, &st) != 0) { ::close(r.fd); why = "lecture impossible"; return false; }
    r.size = static_cast<std::uint64_t>(st.st_size);
    auto fail = [&](const char* w) { ::close(r.fd); why = w; return false; };
    std::uint32_t id; std::uint64_t len; std::size_t hl;
    if (!r.head(0, id, len, hl) || id != 0x1A45DFA3 || len > 4096) return fail("ce n'est pas une vidéo WebM");
    std::string ebml(static_cast<std::size_t>(hl + len), '\0');
    if (!r.read_at(0, ebml.data(), ebml.size())) return fail("lecture impossible");
    const std::uint64_t seg_at = hl + len;
    if (!r.head(seg_at, id, len, hl) || id != 0x18538067) return fail("ce n'est pas une vidéo WebM");
    const std::uint64_t seg_data = seg_at + hl, seg_end = len == ~0ull ? r.size : std::min(r.size, seg_data + len);
    std::string info, tracks;
    std::uint64_t scale = 1000000;
    std::uint64_t video = 0;
    std::vector<ClusterAt> clusters;
    for (std::uint64_t o = seg_data; o < seg_end;) {
        if (!r.head(o, id, len, hl)) break;
        std::uint64_t end;
        if (len == ~0ull) {  // taille inconnue (enregistrement en direct) : jusqu'au prochain élément de premier niveau
            if (id != 0x1F43B675) break;
            std::uint64_t c = o + hl;
            for (std::uint32_t cid; c < seg_end;) {
                std::uint64_t cl; std::size_t chl;
                if (!r.head(c, cid, cl, chl) || segment_level(cid) || cl == ~0ull) break;
                c += chl + cl;
            }
            end = std::min(c, seg_end);
            len = end - o - hl;
        } else end = std::min(seg_end, o + hl + len);
        if (id == 0x1549A966 || id == 0x1654AE6B) {  // Info, Tracks : petits, lus en entier
            if (len > (1u << 20)) return fail("en-tête de vidéo trop grand");
            std::string b(static_cast<std::size_t>(len), '\0');
            if (!r.read_at(o + hl, b.data(), b.size())) return fail("lecture impossible");
            if (id == 0x1549A966) {
                info = b;
                for (const auto& c : children(b)) if (c.id == 0x2AD7B1 && c.len >= 1 && c.len <= 8) scale = std::max<std::uint64_t>(1, uint_be(reinterpret_cast<const unsigned char*>(b.data()) + c.data, c.len));
            } else {
                tracks = b;
                for (const auto& e : children(b)) {
                    if (e.id != 0xAE) continue;
                    const std::string te = b.substr(e.data, e.len);
                    std::uint64_t num = 0, type = 0;
                    for (const auto& c : children(te)) {
                        const auto* p = reinterpret_cast<const unsigned char*>(te.data()) + c.data;
                        if (c.id == 0xD7 && c.len <= 8) num = uint_be(p, c.len);
                        if (c.id == 0x83 && c.len <= 8) type = uint_be(p, c.len);
                    }
                    if (type == 1 && !video) video = num;
                }
            }
        } else if (id == 0x1F43B675) {  // une grappe : son temps et si elle commence par une image clé (le début d'en-tête suffit)
            std::string b(static_cast<std::size_t>(std::min<std::uint64_t>(len, 256 * 1024)), '\0');
            if (!r.read_at(o + hl, b.data(), b.size())) return fail("lecture impossible");
            ClusterAt ca{o, len, hl, 0, false};
            bool seen_video = false;
            for (const auto& c : children(b)) {
                const auto* p = reinterpret_cast<const unsigned char*>(b.data()) + c.data;
                if (c.id == 0xE7 && c.len <= 8) ca.tc = uint_be(p, c.len);
                if (c.id == 0xA3 && c.len >= 4 && !seen_video) {  // SimpleBlock : piste (vint), temps (2), drapeaux (0x80 : clé)
                    int tl = 1;
                    while (tl <= 8 && !(p[0] & (0x80 >> (tl - 1)))) ++tl;
                    if (tl > 4 || c.len < static_cast<std::size_t>(tl) + 3) continue;
                    std::uint64_t tn = p[0] & (0xFF >> tl);
                    for (int i = 1; i < tl; ++i) tn = tn << 8 | p[i];
                    if (video && tn != video) continue;
                    seen_video = true;
                    ca.key = (p[tl + 2] & 0x80) != 0;
                }
            }
            clusters.push_back(ca);
        }
        o = end;
    }
    if (info.empty() || tracks.empty() || clusters.empty()) return fail("ce n'est pas une vidéo WebM lisible");
    const double unit = static_cast<double>(scale) / 1e9;  // secondes par tic
    const std::uint64_t from_tc = static_cast<std::uint64_t>(std::max(0.0, from_s) / unit), to_tc = static_cast<std::uint64_t>(std::max(0.0, to_s) / unit);
    std::size_t first = 0;
    for (std::size_t i = 0; i < clusters.size(); ++i) if (clusters[i].tc <= from_tc && (clusters[i].key || i == 0)) first = i;  // la dernière image clé avant le début
    std::size_t last = first;
    while (last + 1 < clusters.size() && clusters[last + 1].tc < to_tc) ++last;
    const std::uint64_t base = clusters[first].tc;
    const std::uint64_t end_tc = last + 1 < clusters.size() ? clusters[last + 1].tc : std::max(to_tc, clusters[last].tc + 1);
    kept_s = static_cast<double>(end_tc - base) * unit;
    // L'écriture : un fichier temporaire, renommé à la fin (jamais une copie à moitié écrite sous son nom).
    const std::string tmp = dst + ".part";
    const int out = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) return fail("écriture impossible");
    auto put = [&](const std::string& s) { return ::write(out, s.data(), s.size()) == static_cast<ssize_t>(s.size()); };
    std::string h = ebml;
    put_id(h, 0x18538067);
    const std::size_t seg_size_at = h.size();
    put_size8(h, 0);
    const std::uint64_t seg_start = h.size();
    std::string inf;
    for (const auto& c : children(info)) if (c.id != 0x4489) inf += info.substr(c.at, c.data + c.len - c.at);  // tout sauf la durée
    put_double(inf, 0x4489, static_cast<double>(end_tc - base));
    put_id(h, 0x1549A966); put_size8(h, inf.size()); h += inf;
    put_id(h, 0x1654AE6B); put_size8(h, tracks.size()); h += tracks;
    bool ok = put(h);
    std::uint64_t written = h.size();
    for (std::size_t i = first; ok && i <= last; ++i) {
        const ClusterAt& ca = clusters[i];
        if (ca.len > (64u << 20)) { ok = false; why = "grappe de vidéo trop grande"; break; }
        std::string b(static_cast<std::size_t>(ca.len), '\0');
        if (!r.read_at(ca.off + ca.hl, b.data(), b.size())) { ok = false; why = "lecture impossible"; break; }
        std::string body;
        put_uint(body, 0xE7, ca.tc - base);  // le temps de la grappe, depuis le début de la copie
        for (const auto& c : children(b)) if (c.id != 0xE7 && c.id != 0xAB && c.id != 0xA7) body += b.substr(c.at, c.data + c.len - c.at);  // sans PrevSize ni Position
        std::string cl;
        put_id(cl, 0x1F43B675); put_size8(cl, body.size()); cl += body;
        ok = put(cl);
        written += cl.size();
    }
    if (ok) {  // la taille du segment, maintenant connue
        std::string sz;
        put_size8(sz, written - seg_start);
        ok = ::pwrite(out, sz.data(), sz.size(), static_cast<off_t>(seg_size_at)) == static_cast<ssize_t>(sz.size()) && ::fsync(out) == 0;
    }
    ::close(out);
    ::close(r.fd);
    if (!ok || ::rename(tmp.c_str(), dst.c_str()) != 0) { ::unlink(tmp.c_str()); if (why.empty()) why = "écriture impossible (disque plein ?)"; return false; }
    return true;
}
std::string mmss(double s) { const int t = static_cast<int>(s); char b[16]; std::snprintf(b, sizeof b, "%dm%02d", t / 60, t % 60); return b; }
}  // namespace

// {id, from, to} en secondes → {id, seconds} : la copie coupée dans « Mes copies ».
Json Engine::gallery_trim(const Json& b, std::string& error) {
    if (!center_feature("gallery")) { error = "galerie coupée"; return Json(); }
    const std::string id = b["id"].as_string(), src = console_path(id);
    if (src.empty()) { error = "chemin invalide"; return Json(); }
    if (ext_of(id) != "webm") { error = "seules les vidéos WebM se coupent pour l'instant"; return Json(); }
    const double from = b["from"].as_number(-1), to = b["to"].as_number(-1);
    if (!(from >= 0) || !(to > from) || to - from < 1 || to > 24 * 3600.0) { error = "choisissez un début et une fin (1 seconde au moins)"; return Json(); }
    std::string stem(fs::basename(src));
    stem.resize(stem.rfind('.'));
    struct Box { std::string name, why; double kept = 0; };
    auto box = std::make_shared<Box>();
    const std::string hs = fs::host(src), dir = fs::host(copies_root), want = stem + " " + mmss(from) + "-" + mmss(to);
    const bool ok = run_bounded(edit_gate, 120000, [box, hs, dir, want, from, to] {
        if (!fs::mkdirs(dir)) { box->why = "dossier « Captures PS5 » impossible à créer"; return; }
        std::string name = want + ".webm";
        for (int i = 2; fs::exists(fs::join(dir, name)) && i < 100; ++i) name = want + " (" + std::to_string(i) + ").webm";
        double kept = 0;
        std::string why;
        if (!webm_trim(hs, fs::join(dir, name), from, to, kept, why)) { box->why = why; return; }
        box->name = name; box->kept = kept;
    });
    if (!ok) { error = "la console n'a pas répondu à temps : réessayez plus tard"; return Json(); }
    if (box->name.empty()) { error = box->why.empty() ? std::string("coupe impossible") : box->why; return Json(); }
    log("galerie : vidéo coupée en copie : %s (%.0f s)", box->name.c_str(), box->kept);
    Json out = Json::object();
    out.set("id", std::string(copies_tag) + box->name); out.set("seconds", static_cast<std::int64_t>(box->kept + 0.5)); out.set("dir", copies_root);
    return out;
}

}  // namespace pbc
