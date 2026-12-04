#include "arsenal.hpp"

#include <cstdio>
#include <cstdlib>

#include "core/fs.hpp"
#include "core/http_client.hpp"

namespace pbc::arsenal {

namespace {
// L'adresse de l'API ; vide sur le Mac sans faux Arsenal (essais : son port dans /data/pbc-test-arsenal-port, sur ce Mac).
std::string base(const std::string& ip) {
#if !defined(PBCK_PS5)
    (void)ip;
    std::string t;
    if (!fs::read(fs::host("/data/pbc-test-arsenal-port"), t, 16)) return {};
    return "http://127.0.0.1:" + std::to_string(std::atoi(t.c_str())) + "/api/remoteplay/";
#else
    return "http://" + ip + ":6969/api/remoteplay/";
#endif
}
}  // namespace

int open(const std::string& ip) {
    const std::string b = base(ip);
    if (b.empty() || ip.empty()) return 0;
    std::string out;
    const http::Response r = http::request("POST", b + "pin", "", "{}", out, 5);
    if (r.status == 0) return 0;
    return r.status == 200 ? 1 : -1;
}

bool status(const std::string& ip, Status& out) {
    out = {};
    const std::string b = base(ip);
    if (b.empty() || ip.empty()) return false;
    std::string body;
    Json j;
    if (http::request("GET", b + "status", "", "", body, 5).status != 200 || !Json::parse(body, j) || !j.is_object()) return false;
    out.state = j["state"].as_string();
    std::string p = j["pin"].as_string();
    if (j["pin"].is_number()) { char buf[24]; std::snprintf(buf, sizeof buf, "%08lld", static_cast<long long>(j["pin"].as_int(0))); p = buf; }
    if (out.state == "waiting" && p.size() == 8 && p.find_first_not_of("0123456789") == std::string::npos) out.pin = p;
    out.seconds_left = static_cast<int>(j["seconds_left"].as_int(0));
    return true;
}

}  // namespace pbc::arsenal
