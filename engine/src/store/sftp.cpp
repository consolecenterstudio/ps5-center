// SPDX-License-Identifier: GPL-3.0-or-later
// Connecteur SFTP : libssh2 1.11.1 (BSD-3, third_party/libssh2) sur mbedTLS 3.6.8 (Apache-2.0, third_party/mbedtls).
// Chemins vus par le moteur = chemins du NAS (« /volume1/Jeux/PBC Backup/… »), comme le FTP.
// Écriture : <fichier>.part, rendu visible par un renommage — jamais de fichier à moitié écrit. Reprise : à la suite du .part.
// Sécurité : la clé du NAS est vérifiée à chaque connexion contre l'empreinte SHA-256 retenue au premier ajout (cfg.pin).
// Une session SSH sert un seul fil à la fois (comme libsmb2) : chaque Store a la sienne.
#include "store/sftp.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <mutex>

#include "core/fs.hpp"
#include "core/util.hpp"

extern "C" {
#include <libssh2.h>
#include <libssh2_sftp.h>
}

namespace pbc::store {

namespace {

constexpr long kTimeoutMs = 30000;

void ssh_init_once() {
    static std::once_flag once;
    std::call_once(once, [] { libssh2_init(0); });
}

int dial(const std::string& host, std::uint16_t port, std::string& err) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    if (::inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1) {
        addrinfo hints{}, *res = nullptr;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        if (::getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) { err = msgf("adresse introuvable : %s", host); return -1; }
        a.sin_addr = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr;
        ::freeaddrinfo(res);
    }
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { err = "socket impossible"; return -1; }
    const int flags = ::fcntl(fd, F_GETFL, 0);
    ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    int rc = ::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a);
    if (rc != 0 && errno == EINPROGRESS) {
        pollfd p{fd, POLLOUT, 0};
        rc = ::poll(&p, 1, 5000) == 1 ? 0 : -1;
        int e = 0;
        socklen_t len = sizeof e;
        if (rc == 0 && (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &len) != 0 || e != 0)) rc = -1;
    }
    ::fcntl(fd, F_SETFL, flags);
    if (rc != 0) { ::close(fd); err = msgf("connexion impossible à %s:%d", host, port); return -1; }
    return fd;
}

std::string hex(const unsigned char* p, std::size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (std::size_t i = 0; i < n; ++i) { s += d[p[i] >> 4]; s += d[p[i] & 15]; }
    return s;
}

bool is_private_key(const std::string& s) { return s.find("-----BEGIN") != std::string::npos && s.find("PRIVATE KEY-----") != std::string::npos; }

// Clé collée dans un champ d'une ligne (web, télé) : les retours à la ligne ont disparu. On la remet en forme PEM
// (en-tête, base64 en lignes de 64, pied), ce que demandent mbedTLS et libssh2.
std::string pem_lines(const std::string& in) {
    const auto b = in.find("-----BEGIN");
    const auto he = b == std::string::npos ? b : in.find("-----", b + 10);
    const auto e = he == std::string::npos ? he : in.find("-----END", he + 5);
    const auto fe = e == std::string::npos ? e : in.find("-----", e + 8);
    if (fe == std::string::npos) return in;
    const std::string head = in.substr(b, he + 5 - b), foot = in.substr(e, fe + 5 - e);
    std::string body;
    for (std::size_t i = he + 5; i < e; ++i) if (!std::isspace(static_cast<unsigned char>(in[i]))) body += in[i];
    std::string out = head + "\n";
    for (std::size_t i = 0; i < body.size(); i += 64) out += body.substr(i, 64) + "\n";
    return out + foot + "\n";
}

class Sftp final : public Store {
public:
    explicit Sftp(FtpConfig cfg) : cfg_(std::move(cfg)) {}
    ~Sftp() override {
        if (sftp_) libssh2_sftp_shutdown(sftp_);
        if (ssh_) { libssh2_session_disconnect(ssh_, "fin"); libssh2_session_free(ssh_); }
        if (fd_ >= 0) ::close(fd_);
    }

    // seen : empreinte présentée par le NAS (pour la retenir au premier ajout).
    bool open(std::string& err, std::string* seen = nullptr) {
        ssh_init_once();
        if (cfg_.host.empty()) { err = "adresse manquante"; return false; }
        fd_ = dial(cfg_.host, cfg_.port ? cfg_.port : 22, err);
        if (fd_ < 0) return false;
        ssh_ = libssh2_session_init();
        if (!ssh_) { err = "mémoire insuffisante (SSH)"; return false; }
        libssh2_session_set_blocking(ssh_, 1);
        libssh2_session_set_timeout(ssh_, kTimeoutMs);
        if (libssh2_session_handshake(ssh_, fd_) != 0) { err = msgf("le NAS ne répond pas en SSH sur le port %d (SFTP activé ?) : %s", cfg_.port ? cfg_.port : 22, msg_text(last_error())); return false; }
        const char* fp = libssh2_hostkey_hash(ssh_, LIBSSH2_HOSTKEY_HASH_SHA256);
        if (!fp) { err = "clé du NAS illisible"; return false; }
        const std::string pin = hex(reinterpret_cast<const unsigned char*>(fp), 32);
        if (seen) *seen = pin;
        if (!cfg_.pin.empty() && cfg_.pin != pin) {
            err = "la clé du NAS a changé (empreinte différente) : vérifiez l'appareil puis reconnectez-le";
            return false;
        }
        if (!auth(err)) return false;
        sftp_ = libssh2_sftp_init(ssh_);
        if (!sftp_) { err = msgf("le NAS refuse SFTP pour ce compte : %s", msg_text(last_error())); return false; }
        return true;
    }

    std::string label() const override { return "sftp://" + cfg_.host + (cfg_.port && cfg_.port != 22 ? ":" + std::to_string(cfg_.port) : std::string()); }

    bool mkdirs(const std::string& dir) override {
        const std::string p = norm(dir);
        if (p.empty() || p == "/") return true;
        std::string cur;
        for (std::size_t i = 0; i <= p.size(); ++i) {
            if (i == p.size() || (p[i] == '/' && i > 0)) {
                LIBSSH2_SFTP_ATTRIBUTES a{};
                if (!cur.empty() && libssh2_sftp_stat_ex(sftp_, cur.c_str(), static_cast<unsigned>(cur.size()), LIBSSH2_SFTP_STAT, &a) != 0) {
                    if (libssh2_sftp_mkdir_ex(sftp_, cur.c_str(), static_cast<unsigned>(cur.size()), 0755) != 0 &&
                        libssh2_sftp_stat_ex(sftp_, cur.c_str(), static_cast<unsigned>(cur.size()), LIBSSH2_SFTP_STAT, &a) != 0) return false;
                }
            }
            if (i < p.size()) cur += p[i];
        }
        return true;
    }

    struct W final : Writer {
        Sftp& s;
        std::string path, part;
        LIBSSH2_SFTP_HANDLE* h = nullptr;
        bool ok = true;
        W(Sftp& st, std::string p) : s(st), path(std::move(p)), part(path + ".part") {}
        ~W() override { if (h) abort(); }
        bool write(const char* p, std::size_t n) override {
            while (ok && n) {
                const ssize_t w = libssh2_sftp_write(h, p, n);
                if (w <= 0) { ok = false; break; }
                p += w; n -= static_cast<std::size_t>(w);
            }
            return ok;
        }
        bool commit(std::string& err) override {
            if (!h) { err = "fichier fermé"; return false; }
            const bool closed = libssh2_sftp_close_handle(h) == 0;
            h = nullptr;
            if (!ok || !closed) { s.unlink(part); err = msgf("écriture SFTP interrompue : %s", s.last_error()); return false; }
            s.unlink(path);  // remplacement (SFTP v3 ne renomme pas par-dessus un fichier existant)
            if (libssh2_sftp_rename_ex(s.sftp_, part.c_str(), static_cast<unsigned>(part.size()), path.c_str(), static_cast<unsigned>(path.size()),
                                       LIBSSH2_SFTP_RENAME_OVERWRITE | LIBSSH2_SFTP_RENAME_ATOMIC | LIBSSH2_SFTP_RENAME_NATIVE) != 0) {
                err = msgf("renommage SFTP impossible : %s", s.last_error());
                return false;
            }
            return true;
        }
        void abort() override {
            if (h) { libssh2_sftp_close_handle(h); h = nullptr; }
            s.unlink(part);
        }
        bool keep() override {  // arrêt : le .part reste sur le NAS, la reprise écrit à la suite
            if (!h) return false;
            libssh2_sftp_close_handle(h);
            h = nullptr;
            return true;
        }
    };

    std::unique_ptr<Writer> create(const std::string& path, std::string& err) override {
        const std::string p = norm(path);
        mkdirs(std::string(fs::dirname(p)));
        auto w = std::make_unique<W>(*this, p);
        w->h = libssh2_sftp_open_ex(sftp_, w->part.c_str(), static_cast<unsigned>(w->part.size()),
                                    LIBSSH2_FXF_WRITE | LIBSSH2_FXF_CREAT | LIBSSH2_FXF_TRUNC, 0644, LIBSSH2_SFTP_OPENFILE);
        if (!w->h) { err = msgf("création SFTP impossible : %s", msg_text(last_error())); return nullptr; }
        return w;
    }

    std::unique_ptr<Writer> resume(const std::string& path, std::uint64_t& have, std::string& err) override {
        have = 0;
        const std::string p = norm(path);
        fs::Entry e;
        if (!stat(p + ".part", e) || e.size == 0) return nullptr;
        auto w = std::make_unique<W>(*this, p);
        w->h = libssh2_sftp_open_ex(sftp_, w->part.c_str(), static_cast<unsigned>(w->part.size()), LIBSSH2_FXF_WRITE, 0644, LIBSSH2_SFTP_OPENFILE);
        if (!w->h) { err = msgf("reprise SFTP impossible : %s", msg_text(last_error())); return nullptr; }
        libssh2_sftp_seek64(w->h, e.size);
        have = e.size;
        return w;
    }
    std::unique_ptr<Reader> open_partial(const std::string& path, std::string& err) override { return open_at(path + ".part", 0, err); }

    struct R final : Reader {
        LIBSSH2_SFTP_HANDLE* h = nullptr;
        ~R() override { if (h) libssh2_sftp_close_handle(h); }
        long read(char* p, std::size_t n) override {
            const ssize_t r = libssh2_sftp_read(h, p, n);
            return r < 0 ? -1 : static_cast<long>(r);
        }
    };

    std::unique_ptr<Reader> open(const std::string& path, std::string& err) override { return open_at(path, 0, err); }
    std::unique_ptr<Reader> open_at(const std::string& path, std::uint64_t offset, std::string& err) override {
        const std::string p = norm(path);
        auto r = std::make_unique<R>();
        r->h = libssh2_sftp_open_ex(sftp_, p.c_str(), static_cast<unsigned>(p.size()), LIBSSH2_FXF_READ, 0, LIBSSH2_SFTP_OPENFILE);
        if (!r->h) { err = msgf("lecture SFTP impossible : %s", msg_text(last_error())); return nullptr; }
        if (offset) libssh2_sftp_seek64(r->h, offset);
        return r;
    }

    bool read_small(const std::string& path, std::string& out, std::uint64_t limit) override {
        std::string err;
        auto r = open(path, err);
        if (!r) return false;
        out.clear();
        char buf[65536];
        for (long n; (n = r->read(buf, sizeof buf)) > 0;) {
            out.append(buf, static_cast<std::size_t>(n));
            if (out.size() > limit) return false;
        }
        return true;
    }

    bool write_small(const std::string& path, std::string_view data) override {
        std::string err;
        auto w = create(path, err);
        return w && w->write(data.data(), data.size()) && w->commit(err);
    }

    bool stat(const std::string& path, fs::Entry& out) override {
        const std::string p = norm(path);
        LIBSSH2_SFTP_ATTRIBUTES a{};
        if (libssh2_sftp_stat_ex(sftp_, p.c_str(), static_cast<unsigned>(p.size()), LIBSSH2_SFTP_STAT, &a) != 0) return false;
        out = {};
        out.name = std::string(fs::basename(p));
        out.dir = (a.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS) && LIBSSH2_SFTP_S_ISDIR(a.permissions);
        out.size = a.flags & LIBSSH2_SFTP_ATTR_SIZE ? a.filesize : 0;
        out.mtime = a.flags & LIBSSH2_SFTP_ATTR_ACMODTIME ? static_cast<std::int64_t>(a.mtime) : 0;
        return true;
    }

    bool list(const std::string& dir, std::vector<fs::Entry>& out) override {
        out.clear();
        const std::string p = norm(dir);
        LIBSSH2_SFTP_HANDLE* d = libssh2_sftp_open_ex(sftp_, p.c_str(), static_cast<unsigned>(p.size()), 0, 0, LIBSSH2_SFTP_OPENDIR);
        if (!d) return false;
        char name[1024];
        LIBSSH2_SFTP_ATTRIBUTES a{};
        for (int n; (n = libssh2_sftp_readdir_ex(d, name, sizeof name, nullptr, 0, &a)) > 0;) {
            const std::string nm(name, static_cast<std::size_t>(n));
            if (nm == "." || nm == "..") continue;
            fs::Entry x;
            x.name = nm;
            x.dir = (a.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS) && LIBSSH2_SFTP_S_ISDIR(a.permissions);
            x.size = a.flags & LIBSSH2_SFTP_ATTR_SIZE ? a.filesize : 0;
            x.mtime = a.flags & LIBSSH2_SFTP_ATTR_ACMODTIME ? static_cast<std::int64_t>(a.mtime) : 0;
            out.push_back(x);
        }
        libssh2_sftp_close_handle(d);
        std::sort(out.begin(), out.end(), [](const fs::Entry& x, const fs::Entry& y) { return x.name < y.name; });
        return true;
    }

    bool space(const std::string& path, fs::Space& out) override {  // extension OpenSSH : faux si le NAS ne la propose pas
        const std::string p = norm(path);
        LIBSSH2_SFTP_STATVFS v{};
        if (libssh2_sftp_statvfs(sftp_, p.c_str(), p.size(), &v) != 0) return false;
        out.free = v.f_bavail * v.f_frsize;
        out.total = v.f_blocks * v.f_frsize;
        return true;
    }

    bool remove(const std::string& path) override {
        const std::string p = norm(path);
        fs::Entry e;
        if (!stat(p, e)) return false;
        if (e.dir) {
            std::vector<fs::Entry> l;
            if (list(p, l)) for (const auto& x : l) remove(p + "/" + x.name);
            return libssh2_sftp_rmdir_ex(sftp_, p.c_str(), static_cast<unsigned>(p.size())) == 0;
        }
        return unlink(p);
    }

    bool rename(const std::string& from, const std::string& to) override {
        const std::string a = norm(from), b = norm(to);
        return libssh2_sftp_rename_ex(sftp_, a.c_str(), static_cast<unsigned>(a.size()), b.c_str(), static_cast<unsigned>(b.size()),
                                      LIBSSH2_SFTP_RENAME_ATOMIC | LIBSSH2_SFTP_RENAME_NATIVE) == 0;
    }

    bool unlink(const std::string& p) { return libssh2_sftp_unlink_ex(sftp_, p.c_str(), static_cast<unsigned>(p.size())) == 0; }

    std::string last_error() const {
        if (sftp_) {
            const unsigned long e = libssh2_sftp_last_error(sftp_);
            if (e == LIBSSH2_FX_PERMISSION_DENIED) return "accès refusé";
            if (e == LIBSSH2_FX_NO_SUCH_FILE || e == LIBSSH2_FX_NO_SUCH_PATH) return "introuvable";
            if (e == LIBSSH2_FX_NO_SPACE_ON_FILESYSTEM || e == LIBSSH2_FX_QUOTA_EXCEEDED) return "disque du NAS plein";
        }
        char* msg = nullptr;
        if (ssh_) libssh2_session_last_error(ssh_, &msg, nullptr, 0);
        return msg && *msg ? std::string(msg) : std::string("erreur SSH");
    }

private:
    bool auth(std::string& err) {
        const std::string& user = cfg_.user;
        if (user.empty() || user == "anonymous") { err = "compte manquant"; return false; }
        if (is_private_key(cfg_.password)) {  // clé privée collée (OpenSSH / PEM) à la place du mot de passe
            const std::string key = pem_lines(cfg_.password);
            if (libssh2_userauth_publickey_frommemory(ssh_, user.c_str(), user.size(), nullptr, 0, key.c_str(), key.size(), nullptr) == 0) return true;
            err = msgf("clé refusée par le NAS pour « %s » : %s", user, msg_text(last_error()));
            return false;
        }
        const char* methods = libssh2_userauth_list(ssh_, user.c_str(), static_cast<unsigned>(user.size()));
        if (!methods) { if (libssh2_userauth_authenticated(ssh_)) return true; err = msgf("le NAS refuse ce compte : %s", msg_text(last_error())); return false; }
        const std::string m = methods;
        if (m.find("password") != std::string::npos &&
            libssh2_userauth_password_ex(ssh_, user.c_str(), static_cast<unsigned>(user.size()), cfg_.password.c_str(), static_cast<unsigned>(cfg_.password.size()), nullptr) == 0) return true;
        if (m.find("keyboard-interactive") != std::string::npos) {
            kbd_password() = cfg_.password;
            const int rc = libssh2_userauth_keyboard_interactive_ex(ssh_, user.c_str(), static_cast<unsigned>(user.size()), &Sftp::kbd);
            kbd_password().clear();
            if (rc == 0) return true;
        }
        err = m.find("password") == std::string::npos && m.find("keyboard-interactive") == std::string::npos
                  ? "le NAS n'accepte que les clés pour ce compte : collez votre clé privée à la place du mot de passe"
                  : "identifiant ou mot de passe refusé par le NAS";
        return false;
    }

    // Réponse aux questions « keyboard-interactive » : le mot de passe (une seule connexion à la fois l'utilise).
    static std::string& kbd_password() { thread_local std::string p; return p; }
    static void kbd(const char*, int, const char*, int, int num_prompts, const LIBSSH2_USERAUTH_KBDINT_PROMPT*,
                    LIBSSH2_USERAUTH_KBDINT_RESPONSE* responses, void**) {
        for (int i = 0; i < num_prompts; ++i) {
            const std::string& p = kbd_password();
            responses[i].text = static_cast<char*>(std::malloc(p.size() + 1));
            if (!responses[i].text) { responses[i].length = 0; continue; }
            std::memcpy(responses[i].text, p.c_str(), p.size() + 1);
            responses[i].length = static_cast<unsigned>(p.size());
        }
    }

    static std::string norm(const std::string& p) {
        std::string r = p.empty() ? std::string("/") : p;
        if (r[0] != '/') r = "/" + r;
        while (r.size() > 1 && r.back() == '/') r.pop_back();
        return r;
    }

    FtpConfig cfg_;
    int fd_ = -1;
    LIBSSH2_SESSION* ssh_ = nullptr;
    LIBSSH2_SFTP* sftp_ = nullptr;
};

}  // namespace

std::unique_ptr<Store> sftp(const FtpConfig& cfg, std::string& err) {
    auto s = std::make_unique<Sftp>(cfg);
    if (!s->open(err)) { log("sftp open failed host=%s error=%s", cfg.host.c_str(), err.c_str()); return nullptr; }
    return s;
}

bool sftp_trust(FtpConfig& cfg, std::string& err) {
    FtpConfig probe = cfg;
    probe.pin.clear();
    std::string seen;
    Sftp s(probe);
    if (!s.open(err, &seen)) { log("sftp open failed host=%s error=%s", cfg.host.c_str(), err.c_str()); return false; }
    cfg.pin = seen;
    log("sftp host key accepted host=%s sha256=%s", cfg.host.c_str(), seen.substr(0, 16).c_str());
    return true;
}

}  // namespace pbc::store
