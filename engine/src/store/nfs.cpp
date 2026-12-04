// SPDX-License-Identifier: GPL-3.0-or-later
// Connecteur NFS v3 : libnfs 6.0.2 (LGPL-2.1, third_party/libnfs), appels synchrones, un contexte par Store (un fil).
// Chemins vus par le moteur = chemins complets du NAS (« /volume1/Jeux/PBC Backup/… ») ; libnfs reçoit le chemin relatif
// au partage monté (« /PBC Backup/… »). Écriture : <fichier>.part, rendu visible par un renommage ; reprise à la suite.
#include "store/nfs.hpp"

#include <fcntl.h>

#include <algorithm>
#include <cerrno>
#include <cstring>

#include "core/fs.hpp"
#include "core/util.hpp"

extern "C" {
#include <nfsc/libnfs.h>
#include <nfsc/libnfs-raw.h>
#include <libnfs-raw-mount.h>  // third_party/libnfs/mount
#include <libnfs-raw-nfs.h>    // third_party/libnfs/nfs
}

namespace pbc::store {

namespace {

std::string clean(std::string p) {
    if (p.empty() || p[0] != '/') p = "/" + p;
    while (p.size() > 1 && p.back() == '/') p.pop_back();
    return p;
}

bool under(const std::string& path, const std::string& dir) {
    return dir == "/" || path == dir || (path.size() > dir.size() && path.compare(0, dir.size(), dir) == 0 && path[dir.size()] == '/');
}

class Nfs final : public Store {
public:
    explicit Nfs(FtpConfig cfg) : cfg_(std::move(cfg)) {}
    ~Nfs() override { if (ctx_) nfs_destroy_context(ctx_); }

    bool open(std::string& err) {
        if (cfg_.host.empty()) { err = "adresse manquante"; return false; }
        const std::string want = clean(cfg_.root);
        // Le partage : le plus long des partages annoncés qui contient le dossier de départ.
        if (exportnode* ex = mount_getexports_timeout(cfg_.host.c_str(), 10000)) {
            for (exportnode* e = ex; e; e = e->ex_next) {
                const std::string d = clean(e->ex_dir ? e->ex_dir : "");
                if (under(want, d) && d.size() > export_.size()) export_ = d;
            }
            mount_free_export_list(ex);
            if (export_.empty()) { err = msgf("aucun partage NFS du NAS ne contient « %s » : choisissez un dossier partagé en NFS", want); return false; }
        } else {
            export_ = want;  // le NAS ne donne pas sa liste : on monte le dossier lui-même
        }
        ctx_ = nfs_init_context();
        if (!ctx_) { err = "mémoire insuffisante (NFS)"; return false; }
        nfs_set_timeout(ctx_, 20000);
        if (const int rc = nfs_mount(ctx_, cfg_.host.c_str(), export_.c_str()); rc != 0) {
            const std::string why = nfs_get_error(ctx_) ? nfs_get_error(ctx_) : "";
            err = rc == -EACCES || why.find("ACCES") != std::string::npos || why.find("permission") != std::string::npos
                      ? "le NAS refuse le partage NFS « " + export_ + " » à cette console : autorisez l'adresse de la PS5 dans les règles NFS du NAS"
                      : "connexion NFS impossible à " + cfg_.host + " (" + export_ + ") : " + why;
            return false;
        }
        return true;
    }

    std::string label() const override { return "nfs://" + cfg_.host + export_; }

    bool mkdirs(const std::string& dir) override {
        const std::string rel = to_rel(dir);
        if (rel == "/") return true;
        std::string cur;
        for (std::size_t i = 1; i <= rel.size(); ++i) {
            if (i == rel.size() || rel[i] == '/') {
                cur = rel.substr(0, i);
                nfs_stat_64 st{};
                if (nfs_stat64(ctx_, cur.c_str(), &st) != 0 && nfs_mkdir(ctx_, cur.c_str()) != 0 && nfs_stat64(ctx_, cur.c_str(), &st) != 0) return false;
            }
        }
        return true;
    }

    struct W final : Writer {
        Nfs& s;
        std::string path, part;
        nfsfh* fh = nullptr;
        std::uint64_t at = 0;
        bool ok = true;
        W(Nfs& st, std::string p) : s(st), path(std::move(p)), part(path + ".part") {}
        ~W() override { if (fh) abort(); }
        bool write(const char* p, std::size_t n) override {
            const std::size_t chunk = std::max<std::size_t>(65536, nfs_get_writemax(s.ctx_));
            while (ok && n) {
                const int w = nfs_pwrite(s.ctx_, fh, p, std::min(n, chunk), at);
                if (w <= 0) { ok = false; break; }
                p += w; n -= static_cast<std::size_t>(w); at += static_cast<std::uint64_t>(w);
            }
            return ok;
        }
        bool commit(std::string& err) override {
            if (!fh) { err = "fichier fermé"; return false; }
            const bool closed = nfs_close(s.ctx_, fh) == 0;
            fh = nullptr;
            if (!ok || !closed) { nfs_unlink(s.ctx_, part.c_str()); err = std::string("écriture NFS interrompue : ") + s.error(); return false; }
            if (nfs_rename(s.ctx_, part.c_str(), path.c_str()) != 0) { err = std::string("renommage NFS impossible : ") + s.error(); return false; }
            return true;
        }
        void abort() override {
            if (fh) { nfs_close(s.ctx_, fh); fh = nullptr; }
            nfs_unlink(s.ctx_, part.c_str());
        }
        bool keep() override {
            if (!fh) return false;
            nfs_close(s.ctx_, fh);
            fh = nullptr;
            return true;
        }
    };

    std::unique_ptr<Writer> create(const std::string& path, std::string& err) override {
        mkdirs(std::string(fs::dirname(clean(path))));
        auto w = std::make_unique<W>(*this, to_rel(path));
        if (nfs_open2(ctx_, w->part.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644, &w->fh) != 0) { err = std::string("création NFS impossible : ") + error(); return nullptr; }
        return w;
    }

    std::unique_ptr<Writer> resume(const std::string& path, std::uint64_t& have, std::string& err) override {
        have = 0;
        const std::string rel = to_rel(path);
        nfs_stat_64 st{};
        if (nfs_stat64(ctx_, (rel + ".part").c_str(), &st) != 0 || st.nfs_size == 0) return nullptr;
        auto w = std::make_unique<W>(*this, rel);
        if (nfs_open(ctx_, w->part.c_str(), O_WRONLY, &w->fh) != 0) { err = std::string("reprise NFS impossible : ") + error(); return nullptr; }
        w->at = have = st.nfs_size;
        return w;
    }
    std::unique_ptr<Reader> open_partial(const std::string& path, std::string& err) override { return open_at(path + ".part", 0, err); }

    struct R final : Reader {
        Nfs& s;
        nfsfh* fh = nullptr;
        std::uint64_t at = 0;
        explicit R(Nfs& st) : s(st) {}
        ~R() override { if (fh) nfs_close(s.ctx_, fh); }
        long read(char* p, std::size_t n) override {
            const int r = nfs_pread(s.ctx_, fh, p, std::min(n, std::max<std::size_t>(65536, nfs_get_readmax(s.ctx_))), at);
            if (r < 0) return -1;
            at += static_cast<std::uint64_t>(r);
            return r;
        }
    };

    std::unique_ptr<Reader> open(const std::string& path, std::string& err) override { return open_at(path, 0, err); }
    std::unique_ptr<Reader> open_at(const std::string& path, std::uint64_t offset, std::string& err) override {
        auto r = std::make_unique<R>(*this);
        if (nfs_open(ctx_, to_rel(path).c_str(), O_RDONLY, &r->fh) != 0) { err = std::string("lecture NFS impossible : ") + error(); return nullptr; }
        r->at = offset;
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
        nfs_stat_64 st{};
        if (nfs_stat64(ctx_, to_rel(path).c_str(), &st) != 0) return false;
        out = {};
        out.name = std::string(fs::basename(clean(path)));
        out.dir = (st.nfs_mode & 0170000) == 0040000;
        out.size = st.nfs_size;
        out.mtime = static_cast<std::int64_t>(st.nfs_mtime);
        return true;
    }

    bool list(const std::string& dir, std::vector<fs::Entry>& out) override {
        out.clear();
        nfsdir* d = nullptr;
        if (nfs_opendir(ctx_, to_rel(dir).c_str(), &d) != 0) return false;
        while (nfsdirent* e = nfs_readdir(ctx_, d)) {
            if (!std::strcmp(e->name, ".") || !std::strcmp(e->name, "..")) continue;
            fs::Entry x;
            x.name = e->name;
            x.dir = e->type == NF3DIR;
            x.size = e->size;
            x.mtime = static_cast<std::int64_t>(e->mtime.tv_sec);
            out.push_back(x);
        }
        nfs_closedir(ctx_, d);
        std::sort(out.begin(), out.end(), [](const fs::Entry& a, const fs::Entry& b) { return a.name < b.name; });
        return true;
    }

    bool space(const std::string& path, fs::Space& out) override {
        nfs_statvfs_64 v{};
        if (nfs_statvfs64(ctx_, to_rel(path).c_str(), &v) != 0) return false;
        out.free = v.f_bavail * v.f_frsize;
        out.total = v.f_blocks * v.f_frsize;
        return true;
    }

    bool remove(const std::string& path) override {
        const std::string rel = to_rel(path);
        nfs_stat_64 st{};
        if (nfs_stat64(ctx_, rel.c_str(), &st) != 0) return false;
        if ((st.nfs_mode & 0170000) == 0040000) {
            std::vector<fs::Entry> l;
            if (list(path, l)) for (const auto& e : l) remove(clean(path) + "/" + e.name);
            return nfs_rmdir(ctx_, rel.c_str()) == 0;
        }
        return nfs_unlink(ctx_, rel.c_str()) == 0;
    }

    bool rename(const std::string& from, const std::string& to) override { return nfs_rename(ctx_, to_rel(from).c_str(), to_rel(to).c_str()) == 0; }

    const char* error() const { const char* e = ctx_ ? nfs_get_error(ctx_) : nullptr; return e ? e : "erreur NFS"; }

private:
    // « /volume1/Jeux/PBC Backup/x » avec le partage « /volume1/Jeux » → « /PBC Backup/x »
    std::string to_rel(const std::string& p) const {
        const std::string c = clean(p);
        if (export_ == "/" ) return c;
        if (c == export_) return "/";
        if (under(c, export_)) return c.substr(export_.size());
        return c;  // déjà relatif au partage
    }

    FtpConfig cfg_;
    std::string export_;
    nfs_context* ctx_ = nullptr;
};

}  // namespace

std::unique_ptr<Store> nfs(const FtpConfig& cfg, std::string& err) {
    auto s = std::make_unique<Nfs>(cfg);
    if (!s->open(err)) { log("nfs open failed host=%s error=%s", cfg.host.c_str(), err.c_str()); return nullptr; }
    return s;
}

}  // namespace pbc::store
