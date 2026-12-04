#include "accounts/activation.hpp"

#include <cstdio>
#include <cstring>
#include <ctime>

#include "accounts/accounts.hpp"
#include "core/fs.hpp"
#include "core/util.hpp"

#if defined(PBCK_PS5)
extern "C" {
int sceRegMgrGetStr(int, char*, std::size_t);
int sceRegMgrGetBin(int, void*, std::size_t);
int sceRegMgrGetInt(int, int*);
int sceRegMgrSetStr(int, const char*, std::size_t);
int sceRegMgrSetBin(int, const void*, std::size_t);
int sceRegMgrSetInt(int, int);
}
#endif

namespace pbc::activation {

#if defined(PBCK_PS5)
namespace {
constexpr int key_name = 0x07800200, key_id = 0x07800500, key_flags = 0x07800800, key_type = 0x0780B007;  // OffAct
constexpr int activated_flags = 0x1002;

std::string hex(std::uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "%016llX", static_cast<unsigned long long>(v));
    return b;
}
}  // namespace
#endif

std::uint64_t parse_id(const std::string& s) {
    std::string h = s;
    if (h.rfind("0x", 0) == 0 || h.rfind("0X", 0) == 0) h = h.substr(2);
    if (h.empty() || h.size() > 16 || h.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return 0;
    std::uint64_t v = 0;
    for (char c : h) v = (v << 4) | static_cast<std::uint64_t>(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
    return v;
}

bool apply(const std::string& user_id, std::uint64_t account_id, const std::string& snapshot_dir, Json& report, std::string& error) {
    report = Json::object();
    if (!account_id) { error = "identifiant vide"; return false; }
#if !defined(PBCK_PS5)
    (void)user_id; (void)snapshot_dir;
    error = "registre indisponible sur cet appareil (seulement sur la PS5)";
    return false;
#else
    // L'emplacement du profil : celui dont le nom est le sien (comme Garlic et Prospero Manager), un seul.
    const Json slots = accounts::registry_slots();
    int slot = 0, matches = 0;
    for (const auto& s : slots.items()) {
        if (s["user_id"].as_string() == user_id) { slot = static_cast<int>(s["slot"].as_int()); ++matches; }
        if (s["account_id"].as_string() == hex(account_id) && s["user_id"].as_string() != user_id) {
            error = msgf("un autre profil (« %s ») a déjà cet identifiant", s["name"].as_string());
            return false;
        }
    }
    if (matches != 1 || slot < 1 || slot > 16) { error = matches ? "plusieurs emplacements portent ce nom : rien n'est écrit" : "emplacement du profil introuvable"; return false; }
    const int off = (slot - 1) * 0x10000;
    char name[32] = {0}, type[17] = {0};
    std::uint64_t old_id = 0;
    int old_flags = 0;
    if (sceRegMgrGetStr(key_name + off, name, sizeof name) < 0 || sceRegMgrGetBin(key_id + off, &old_id, sizeof old_id) < 0 ||
        sceRegMgrGetInt(key_flags + off, &old_flags) < 0) { error = "lecture du registre impossible"; return false; }
    sceRegMgrGetStr(key_type + off, type, sizeof type);
    // Copie de l'état d'avant : un fichier daté par profil, jamais écrasé.
    Json before = Json::object();
    before.set("slot", static_cast<std::int64_t>(slot));
    before.set("name", std::string(name));
    before.set("user_id", user_id);
    before.set("account_id", hex(old_id));
    before.set("flags", static_cast<std::int64_t>(old_flags));
    before.set("type", std::string(type));
    char stamp[32];
    const std::time_t t = std::time(nullptr);
    std::tm tmv{};
    ::localtime_r(&t, &tmv);
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d-%H%M%S", &tmv);
    const std::string dir = fs::join(snapshot_dir, user_id), file = fs::join(dir, std::string(stamp) + ".json");
    if (!fs::mkdirs(fs::host(dir)) || fs::exists(fs::host(file)) || !fs::write_atomic(fs::host(file), before.dump(true) + "\n")) {
        error = "copie de l'état d'avant impossible : rien n'est écrit";
        return false;
    }
    report.set("slot", static_cast<std::int64_t>(slot));
    report.set("before", before);
    report.set("snapshot", file);
    // Les trois clés d'OffAct, puis relecture.
    const bool w = sceRegMgrSetBin(key_id + off, &account_id, sizeof account_id) >= 0 && sceRegMgrSetStr(key_type + off, "np", 3) >= 0 &&
                   sceRegMgrSetInt(key_flags + off, activated_flags) >= 0;
    std::uint64_t now_id = 0;
    int now_flags = 0;
    char now_type[17] = {0};
    const bool r = sceRegMgrGetBin(key_id + off, &now_id, sizeof now_id) >= 0 && sceRegMgrGetInt(key_flags + off, &now_flags) >= 0 &&
                   sceRegMgrGetStr(key_type + off, now_type, sizeof now_type) >= 0;
    if (!w || !r || now_id != account_id || now_flags != activated_flags || std::strcmp(now_type, "np") != 0) {
        sceRegMgrSetBin(key_id + off, &old_id, sizeof old_id);  // retour à l'état d'avant
        sceRegMgrSetStr(key_type + off, type, std::strlen(type) + 1);
        sceRegMgrSetInt(key_flags + off, old_flags);
        error = "l'écriture n'a pas pris : l'état d'avant est remis";
        log("activation slot=%d user=%s FAILED (rolled back)", slot, user_id.c_str());
        return false;
    }
    Json after = Json::object();
    after.set("account_id", hex(now_id));
    after.set("flags", static_cast<std::int64_t>(now_flags));
    after.set("type", std::string(now_type));
    report.set("after", after);
    report.set("reboot", true);
    log("activation slot=%d user=%s done (snapshot %s)", slot, user_id.c_str(), file.c_str());
    return true;
#endif
}

}  // namespace pbc::activation
