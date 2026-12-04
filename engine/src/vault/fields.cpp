#include "vault/fields.hpp"

namespace pbc::vault {

namespace {

struct Rule { const char* name; std::vector<std::string> in, out; };  // permis, exclus

const Rule& rule(Kind k) {
    static const Rule rules[] = {
        {"remote", {"id", "type", "name", "use", "config"}, {"address"}},  // adresse : refaite depuis config
        {"config", {"host", "port", "user", "password", "root", "tls", "layout", "domain", "proto", "pin", "bucket", "region", "service", "expires"}, {}},
        // Dates d'exécution et derniers résultats : un historique, pas un réglage.
        {"plan", {"id", "name", "enabled", "timing", "minute_of_day", "weekdays", "once_at", "items", "rule", "rule_arg", "parts", "place", "keep", "after_game", "kind", "action"},
         {"last_run", "next_run", "last_result", "retry_at", "tries", "stage"}},
        {"peer", {"instance", "app", "name", "token", "scope", "rights", "expires", "wan", "wan_host", "wan_port", "wan_dir", "host", "port"}, {"version", "seen_ip", "lan_ip"}},
        {"device", {"id", "name", "token", "created", "console", "scope", "rights", "expires"}, {}},
        {"settings",
         {"default_place", "send_place", "ask_where", "transfers_expert", "custom_folder", "update_auto_check", "update_auto_install", "center_start_tab", "center_show_offline", "center_covers", "center_compact",
          "center_games_list", "center_refresh", "center_task_toast", "center_showcase", "center_play_q", "center_ingame_alerts", "center_ingame_heat", "center_ingame_fan", "center_ingame_minutes", "suite_suggest_off", "covers_online", "theme", "sound_ui", "music", "volume", "language", "ignored", "my_accounts", "account_names", "wan_enabled",
          "wan_port", "wan_public_host", "wan_upnp", "bt_proto", "bt_port_from", "bt_port_to", "bt_incoming", "bt_accept_in", "bt_upnp", "bt_dht", "bt_rate_max", "bt_rate_game", "bt_upload_max", "bt_active",
          "bt_connections", "bt_seed_ratio", "bt_seed_hours", "bt_prealloc", "bt_space_check", "bt_night", "bt_night_from", "bt_night_to", "bt_done_copy", "bt_done_move", "bt_watch", "bt_encrypt",
          "bt_blocklist", "dl_place", "pkg_mount", "img_mount", "launchers", "center_console_names", "center_console_groups"},
         // Propres à l'installation ou vus à l'écran : source des mises à jour, langue de la console, cartes déjà vues.
         {"update_source", "update_channel", "tv_seen_version", "system_language", "home_ack", "center_welcome_seen", "center_seen_version", "first_screen", "first_seen"}},
        // 29/11 : le code parent (empreinte salée) et ses essais faux reviennent avec le coffre (sinon une remise à zéro désarme
        // le contrôle parental) ; l'heure sûre, le verrou des 15 min, le rapport et le temps joué : propres à la console.
        {"family", {"rules", "pin", "pin_fail", "save_before"},
         {"sent", "asks", "bonus", "clock_fix", "clock_last", "clock_events", "pin_reset_at", "pin_until", "played", "events", "closed", "save_before_log", "save_before_full"}},
        // Lancer et les autres essais : propres à cette console. La fermeture douce du contrôle parental revient avec le coffre
        // (sinon une remise à zéro affaiblirait le contrôle parental).
        {"features", {"sensors", "gallery", "trophies", "remoteplay", "parental_close"}, {"launch", "webplay", "body", "overlay_toggle", "tvwatch", "fan_native", "multipad", "foldercopy"}},
        {"notices", {"rules"}, {"items", "last", "early"}},
        {"lib", {"place", "path"}, {"games", "scanned_at", "rescan", "error", "dirs", "backports", "scanning", "pkg", "took_ms", "seen"}},
        // Lecture à distance (0.4) : ce moteur associé à une PS5 par PIN ; les clés ne quittent la console que chiffrées ici.
        {"rphost", {"instance", "console", "user_id", "user_name", "regist_key", "rp_key", "key_type", "mac", "nickname", "at"}, {}},
    };
    return rules[static_cast<int>(k)];
}

bool has(const std::vector<std::string>& v, const std::string& x) {
    for (const auto& y : v) if (x == y) return true;
    return false;
}

std::string root_of(const Json& c) {
    std::string r = c["root"].as_string();
    while (!r.empty() && r.back() == '/') r.pop_back();
    if (r.size() >= 11 && r.compare(r.size() - 11, 11, "/PBC Backup") == 0) r.resize(r.size() - 11);
    return r;
}

}  // namespace

Json keep(Kind k, const Json& in, std::set<std::string>& unclassified) {
    const Rule& r = rule(k);
    Json out = Json::object();
    for (const auto& [key, v] : in.members()) {
        if (has(r.in, key)) out.set(key, v);
        else if (!has(r.out, key)) unclassified.insert(std::string(r.name) + "." + key);
    }
    return out;
}

bool classified(Kind k, const std::string& f) { return has(rule(k).in, f) || has(rule(k).out, f); }

bool same_console_setting(const std::string& k) { return k == "my_accounts" || k == "account_names"; }

std::string remote_group(const std::string& t) {
    if (t == "mega") return "mega";
    return t == "gdrive" || t == "dropbox" || t == "onedrive" ? "clouds" : "devices";
}

bool same_remote(const Json& a, const Json& b) {
    if (a["type"].as_string() != b["type"].as_string()) return false;
    const Json x = a["config"], y = b["config"];
    if (a["type"].as_string() == "share") return x["password"].as_string() == y["password"].as_string();  // le lien
    return x["host"].as_string() == y["host"].as_string() && x["port"].as_int() == y["port"].as_int() && x["user"].as_string() == y["user"].as_string() &&
           x["bucket"].as_string() == y["bucket"].as_string() && root_of(x) == root_of(y);
}

Json remap(const Json& in, const std::vector<std::pair<std::string, std::string>>& ids) {
    auto one = [&](const std::string& s) { for (const auto& [a, b] : ids) if (a == s) return b; return s; };
    if (in.is_string()) return one(in.as_string());
    if (in.is_array()) { Json a = Json::array(); for (const auto& x : in.items()) a.push(remap(x, ids)); return a; }
    if (in.is_object()) { Json o = Json::object(); for (const auto& [k, v] : in.members()) o.set(one(k), remap(v, ids)); return o; }
    return in;
}

}  // namespace pbc::vault
