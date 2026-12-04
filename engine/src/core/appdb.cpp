#include "core/appdb.hpp"

#include <cstdlib>
#include <mutex>

#include "core/fs.hpp"
#include "core/util.hpp"
#include "sqlite3.h"

namespace pbc::appdb {

std::map<std::string, Info> read(const std::string& console_path) {
    std::map<std::string, Info> out;
    const std::string path = fs::host(console_path);
    // 2/12 (passe de performance) : relue à chaque relevé (toutes les minutes), la base entière passait par SQLite et
    // écrivait une ligne de journal. Gardée en mémoire tant que le fichier garde la même date et la même taille
    // (immutable=1 ne lit que ce fichier, jamais le journal WAL : c'est donc bien lui qui dit si quelque chose a changé).
    static std::mutex mu;
    static std::string c_path;
    static std::int64_t c_mtime = -1;
    static std::uint64_t c_size = 0;
    static std::map<std::string, Info> c_out;
    fs::Entry e;
    if (!fs::stat(path, e)) return out;
    {
        std::lock_guard<std::mutex> l(mu);
        if (c_path == path && c_mtime == e.mtime && c_size == e.size) return c_out;
    }
    // immutable=1 : aucun verrou, aucune écriture, même si le système l'utilise en même temps.
    const std::string uri = "file:" + path + "?immutable=1";
    sqlite3* db = nullptr;
    int rc = sqlite3_open_v2(uri.c_str(), &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr);
    if (rc != SQLITE_OK) { log("appdb open failed rc=%d", rc); sqlite3_close(db); return out; }
    sqlite3_stmt* st = nullptr;
    rc = sqlite3_prepare_v2(db, "SELECT titleId, key, val FROM tbl_appinfo WHERE key IN ('TITLE','CATEGORY_TYPE','APP_TYPE')", -1, &st, nullptr);
    if (rc == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            const auto* tid = reinterpret_cast<const char*>(sqlite3_column_text(st, 0));
            const auto* key = reinterpret_cast<const char*>(sqlite3_column_text(st, 1));
            const auto* val = reinterpret_cast<const char*>(sqlite3_column_text(st, 2));
            if (!tid || !key || !val) continue;
            Info& i = out[tid];
            if (std::string(key) == "TITLE") i.title = val;
            else if (std::string(key) == "APP_TYPE") i.app_type = std::strtol(val, nullptr, 10);
            else i.category = std::strtol(val, nullptr, 10);
        }
    } else log("appdb query failed rc=%d", rc);
    sqlite3_finalize(st);
    sqlite3_close(db);
    log("appdb titles=%zu", out.size());
    // Un fichier modifié il y a moins de 3 s n'est pas gardé : une écriture dans la même seconde, à taille égale, passerait inaperçue.
    if (rc == SQLITE_OK && now_unix() - e.mtime >= 3) { std::lock_guard<std::mutex> l(mu); c_path = path; c_mtime = e.mtime; c_size = e.size; c_out = out; }
    return out;
}

}  // namespace pbc::appdb
