// Coffre (docs/CONCEPTION-coffre.md) : le parcours à la télé, le même dans Backup Center et dans PS5 Center. Inclus par
// ui.cpp et par center_ui.cpp (jamais compilé seul) : chaque appli prête ses fenêtres, son clavier et ses appels (Host).
// Rien n'est dessiné ni calculé ici ; le moteur travaille dans son fil, ce parcours relit l'état toutes les 0,7 s.
// Le mot de passe et le code ne vont qu'au moteur de cette console (boucle locale) et ne sont pas gardés.
#pragma once
#include <algorithm>
#include <cstdint>
#include <ctime>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "core/json.hpp"
#include "i18n.hpp"

namespace vaultui {
using pbc::Json;
using app::tr;
using app::trf;

struct Choice { std::string label; std::function<void()> fn; };
struct Host {
    // Fenêtre de choix ; `sel` : la ligne sous le curseur. Appelée depuis le fil de l'écran.
    std::function<void(std::string title, std::string note, std::vector<Choice> items, int sel)> menu;
    std::function<void(std::string title, std::function<void(std::string)> done)> ask;  // clavier à l'écran
    // Appel du moteur ; la réponse arrive dans le fil de l'écran.
    std::function<void(std::string method, std::string path, std::string body, std::function<void(std::string err, Json j)> done)> call;
    std::function<void(std::string)> toast;
    std::function<void()> dismiss;  // ferme la fenêtre d'attente
    std::function<void()> start;    // « Commencer » d'une console neuve : la liste des étapes (Backup Center), sinon rien
};

class Flow {
public:
    void set_host(Host h) { h_ = std::move(h); }
    bool ready() const { return static_cast<bool>(h_.menu); }

    // Paramètres › Coffre, et « Joindre le coffre » de la sauvegarde complète.
    void open() {
        h_.call("GET", "/api/v2/vault", "", [this](std::string e, Json j) { if (!e.empty()) { h_.toast(e); return; } st_ = std::move(j); root(); });
    }
    void restore() { h_.call("GET", "/api/v2/vault", "", [this](std::string e, Json j) { if (!e.empty()) { h_.toast(e); return; } st_ = std::move(j); find(""); }); }
    // Le coffre joint à une sauvegarde complète.
    void restore_bundle(const std::string& place, const std::string& bundle) {
        src_ = Json::object();
        src_.set("place", place);
        src_.set("bundle", bundle);
        how();
    }

    // À chaque image : suit la demande en cours ; `idle` : aucune fenêtre ouverte, moteur joignable.
    void tick(std::uint64_t now, bool idle) {
        if (!ready()) return;
        if (idle && !asked_fresh_) {  // une fois par ouverture : console neuve ?
            asked_fresh_ = true;
            h_.call("GET", "/api/v2/vault", "", [this](std::string e, Json j) {
                if (e.empty() && j["interrupted"].as_int()) { st_ = std::move(j); cut(); return; }  // une remise coupée : à dire, une fois
                if (!e.empty() || !j["fresh"].as_bool() || j["exists"].as_bool() || j["start_seen"].as_bool()) return;
                st_ = std::move(j);
                h_.menu(tr("Console neuve"), tr("Aucun appareil, aucune PS5 jumelée, aucun plan ici. Si un coffre a été fait avant la réinitialisation, vos NAS, Switch, nuages et réglages peuvent revenir sans rien retaper."),
                        {{tr("Reprendre mes réglages…"), [this] { find(""); }},
                         {tr("Commencer"), [this] { h_.call("POST", "/api/v2/vault/seen", "{}", [](std::string, Json) {}); if (h_.start) h_.start(); }},
                         {tr("Plus tard"), [this] { h_.call("POST", "/api/v2/vault/seen", "{}", [](std::string, Json) {}); }}}, 0);
            });
        }
        if (!job_.empty() && !polling_ && now >= next_) {
            polling_ = true;
            next_ = now + 700;
            h_.call("GET", "/api/v2/vault", "", [this](std::string e, Json j) {
                polling_ = false;
                if (!e.empty()) return;  // moteur occupé : on redemande
                st_ = std::move(j);
                const Json jb = st_["job"];
                if (jb["id"].as_string() != job_) { job_.clear(); h_.dismiss(); return; }  // moteur redémarré : la demande est perdue
                const std::string state = jb["state"].as_string();
                if (state != "done" && state != "failed") return;
                job_.clear();
                h_.dismiss();
                auto next = std::move(after_);
                after_ = nullptr;
                if (next) next(state == "failed" ? engine_text(jb["error"].as_string()) : std::string(), jb["out"]);
            });
        }
    }

private:
    Host h_;
    Json st_, src_;
    std::string job_;
    std::function<void(std::string, Json)> after_;
    bool polling_ = false, asked_fresh_ = false, keep_mega_ = true, new_key_ = false;
    std::uint64_t next_ = 0;
    std::string pass_;
    std::set<std::string> places_;
    Json place_list_;
    std::set<std::string> groups_;
    bool same_ = false, replace_ = false;

    static std::string engine_text(const std::string& m) { return m.empty() ? std::string() : std::string(tr(m.c_str())); }
    static std::string when(std::int64_t t) {
        if (t <= 0) return "—";
        const std::time_t x = static_cast<std::time_t>(t);
        char b[40];
        std::strftime(b, sizeof b, "%d/%m/%Y %H:%M", std::localtime(&x));
        return b;
    }
    static void wipe(std::string& s) { for (auto& c : s) { volatile char* p = &c; *p = 0; } s.clear(); }
    Choice cancel() { return {tr("Annuler"), [this] { wipe(pass_); }}; }

    void job(const std::string& kind, const Json& body, const std::string& title, const std::string& note, std::function<void(std::string, Json)> after) {
        std::string text = body.dump();
        h_.call("POST", "/api/v2/vault/" + kind, text, [this, title, note, after](std::string e, Json j) {
            if (!e.empty()) { after(e, Json()); return; }
            job_ = j["job"].as_string();
            after_ = after;
            next_ = 0;
            h_.menu(title, note, {{tr("Fermer"), [] {}}}, 0);
        });
        wipe(text);
    }

    static std::string contents(const Json& c) {
        std::string s = trf("%d appareil(s)", static_cast<int>(c["devices"].as_int())) + " · " + trf("%d nuage(s)", static_cast<int>(c["clouds"].as_int()));
        s += std::string(" · ") + (c["mega"].as_int() ? trf("MEGA : %d compte(s), mot de passe compris", static_cast<int>(c["mega"].as_int())) : std::string(tr("MEGA : non")));
        s += " · " + trf("%d PS5 jumelée(s)", static_cast<int>(c["peers"].as_int())) + " · " + trf("%d appareil(s) associé(s)", static_cast<int>(c["paired_devices"].as_int()));
        if (c["friends"].as_int()) s += " · " + trf("%d ami(s), avec la fin de leur accès", static_cast<int>(c["friends"].as_int()));
        s += " · " + trf("%d plan(s)", static_cast<int>(c["plans"].as_int()));
        if (c["app_files"].as_int()) s += " · " + trf("Connexions des applis : %d fichier(s)", static_cast<int>(c["app_files"].as_int()));
        return s;
    }

    void root() {
        if (st_["interrupted"].as_int()) { cut(); return; }
        if (const std::string p = st_["pending"].as_string(); !p.empty()) {  // fenêtre refermée avant « Je l'ai noté »
            const bool create = p == "create";
            h_.menu(tr("Code de secours à noter"), create ? tr("Le coffre n'est créé qu'une fois ce code noté.") : tr("Ce code remplace l'ancien pour les prochains coffres ; ceux déjà faits s'ouvrent toujours avec l'ancien code."),
                    {{tr("Voir le code"), [this, create] { show_code(create); }},
                     {tr("Abandonner"), [this] { h_.call("POST", "/api/v2/vault/cancel", "{}", [this](std::string, Json) { open(); }); }}, {tr("Fermer"), [] {}}}, 0);
            return;
        }
        if (!st_["exists"].as_bool()) {
            h_.menu(tr("Coffre"), tr("Un fichier chiffré avec vos connexions (NAS, Switch, nuages), vos PS5 jumelées, vos plans et vos réglages. Après une réinitialisation, un mot de passe suffit : rien à retaper. Aujourd'hui, aucun coffre : ces connexions ne sont gardées nulle part ailleurs."),
                    {{tr("Créer le coffre…"), [this] { new_key_ = false; create(); }}, {tr("Reprendre mes réglages…"), [this] { find(""); }}, {tr("Fermer"), [] {}}}, 0);
            return;
        }
        std::string note = trf("Dernier coffre : %s.", when(st_["at"].as_int()).c_str()) + " " + contents(st_["counts"]) + ".";
        if (st_["stale"].as_bool()) note += std::string(" ") + tr("Des changements seront ajoutés dans une minute ou deux.");
        if (const std::string e = st_["error"].as_string(); !e.empty()) note += " " + engine_text(e) + ".";
        const Json pl = st_["places"];
        if (!pl.size()) note += std::string(" ") + tr("Il n'est rangé que sur cette console : choisissez une clé USB, un NAS ou une autre PS5.");
        for (const auto& p : pl.items())
            note += "\n" + p["label"].as_string() + " : " + (p["ok"].as_bool() ? std::string(tr("à jour")) : p["error"].as_string().empty() ? std::string(tr("pas encore copié")) : engine_text(p["error"].as_string()));
        h_.menu(tr("Coffre"), note,
                {{tr("Où le ranger…"), [this] { pick_places([this] { save_places(); }); }},
                 {tr("Refaire maintenant"), [this] { job("refresh", Json::object(), tr("Coffre"), tr("Le coffre est refait et copié…"), [this](std::string e, Json) { if (!e.empty()) h_.toast(e); open(); }); }},
                 {tr("Reprendre mes réglages…"), [this] { find(""); }},
                 {tr("Autres actions…"), [this] { more(); }},
                 {tr("Fermer"), [] {}}}, 0);
    }

    void more() {
        const bool mega = st_["mega"].as_bool();
        h_.menu(tr("Coffre"), tr("Mot de passe oublié ? Cette console garde ses connexions : choisissez un nouveau mot de passe ici. Les coffres déjà faits s'ouvrent toujours avec l'ancien ; en cas de fuite, faites une nouvelle clé, supprimez les anciens fichiers et changez les mots de passe de vos NAS."),
                {{tr("Changer le mot de passe…"), [this] { password([this] { change(); }); }},
                 {tr("Refaire un code de secours…"), [this] { new_code(); }},
                 {mega ? tr("MEGA : compris (adresse et mot de passe du compte)") : tr("MEGA : pas dans le coffre"), [this, mega] { ask_mega(mega); }},
                 {tr("Nouvelle clé de coffre…"), [this] { new_key_ = true; create(); }},
                 {tr("Retirer le coffre…"), [this] { remove(); }},
                 {tr("Annuler"), [] {}}}, 5);
    }

    void ask_mega(bool now_in) {
        h_.menu(tr("Compte MEGA"), tr("MEGA n'a pas de jeton : le coffre contient l'adresse et le mot de passe de votre compte MEGA, chiffrés comme le reste. Vous pouvez l'exclure : il faudra alors vous reconnecter à MEGA après une réinitialisation."),
                {{tr("Annuler"), [] {}},
                 {tr("Compris dans le coffre"), [this] { set_mega(true); }},
                 {tr("Exclu du coffre"), [this] { set_mega(false); }}}, now_in ? 1 : 2);
    }
    void set_mega(bool on) {
        Json b = Json::object();
        b.set("mega", on);
        h_.call("POST", "/api/v2/vault/options", b.dump(), [this](std::string e, Json) { h_.toast(e.empty() ? std::string(tr("Réglage gardé : le coffre est refait")) : e); if (e.empty()) open(); });
    }

    void remove() {
        h_.menu(tr("Retirer le coffre ?"), tr("La clé et la copie de cette console sont effacées. Les fichiers déjà rangés ailleurs restent, et s'ouvrent toujours avec leur mot de passe."),
                {{tr("Annuler"), [] {}},
                 {tr("Retirer le coffre"), [this] { h_.call("POST", "/api/v2/vault/forget", "{\"confirm\":true}", [this](std::string e, Json) { h_.toast(e.empty() ? std::string(tr("Coffre retiré de cette console")) : e); }); }}}, 0);
    }

    // ---- Créer ----
    void create() {
        password([this] {
            keep_mega_ = true;
            if (!st_["has_mega"].as_bool()) { create_places(); return; }
            h_.menu(tr("Compte MEGA"), tr("MEGA n'a pas de jeton : le coffre contient l'adresse et le mot de passe de votre compte MEGA, chiffrés comme le reste. Vous pouvez l'exclure : il faudra alors vous reconnecter à MEGA après une réinitialisation."),
                    {{tr("Compris dans le coffre"), [this] { keep_mega_ = true; create_places(); }}, {tr("Exclu du coffre"), [this] { keep_mega_ = false; create_places(); }}, cancel()}, 0);
        });
    }

    void create_places() {
        places_.clear();
        pick_places([this] {
            Json b = Json::object(), p = Json::array();
            for (const auto& x : places_) p.push(x);
            b.set("password", pass_);
            b.set("places", p);
            b.set("mega", keep_mega_);
            if (new_key_) b.set("replace", true);
            job("create", b, tr("Création du coffre…"), tr("Le mot de passe est transformé en clé (quelques secondes), puis le coffre est écrit et relu."), [this](std::string e, Json) {
                if (!e.empty()) { h_.menu(tr("Coffre"), e, {{tr("Réessayer"), [this] { create_places(); }}, cancel()}, 0); return; }
                wipe(pass_);
                show_code(true);
            });
        });
    }

    // Le code de secours, montré tant qu'il n'est pas confirmé. Le coffre n'existe qu'après « Je l'ai noté ».
    void show_code(bool create) {
        h_.call("POST", "/api/v2/vault/recovery", "{}", [this, create](std::string e, Json j) {
            if (!e.empty()) { h_.toast(e); open(); return; }
            std::string note = j["code"].as_string() + "\n \n" + tr("Notez-le maintenant, loin de la console : il n'est montré qu'une fois. Il ouvre le coffre si le mot de passe est oublié. Sans l'un ni l'autre, personne ne peut l'ouvrir, pas même nous.");
            note += std::string(" ") + (create ? tr("Le coffre n'est créé qu'une fois ce code noté.") : tr("Ce code remplace l'ancien pour les prochains coffres ; ceux déjà faits s'ouvrent toujours avec l'ancien code."));
            h_.menu(tr("Code de secours"), note,
                    {{tr("Annuler"), [this, create] { h_.call("POST", "/api/v2/vault/cancel", "{}", [this, create](std::string, Json) { h_.toast(create ? tr("Aucun coffre n'a été créé") : tr("L'ancien code de secours reste le bon")); }); }},
                     {tr("Je l'ai noté"), [this] { confirm_code(); }}}, 0);
        });
    }
    void confirm_code() {
        job("confirm", Json::object(), tr("Coffre"), tr("Le coffre est refait et copié…"), [this](std::string e, Json) { if (!e.empty()) h_.toast(e); open(); });
    }
    void new_code() {
        h_.ask(tr("Mot de passe du coffre"), [this](std::string t) {
            if (t.empty()) return;
            Json b = Json::object();
            b.set("password", t);
            wipe(t);
            job("new-code", b, tr("Nouveau code de secours…"), tr("Le mot de passe est vérifié (quelques secondes)."), [this](std::string e, Json) {
                if (!e.empty()) { h_.toast(e); return; }
                show_code(false);
            });
        });
    }
    void cut() {
        h_.menu(tr("Remise interrompue"), trf("La remise du %s a été coupée en route : tout est revenu comme avant, rien n'est perdu. Vous pouvez recommencer.", when(st_["interrupted"].as_int()).c_str()),
                {{tr("Reprendre mes réglages…"), [this] { h_.call("POST", "/api/v2/vault/close", "{}", [](std::string, Json) {}); find(""); }},
                 {tr("Fermer"), [this] { h_.call("POST", "/api/v2/vault/close", "{}", [](std::string, Json) {}); }}}, 0);
    }

    // Le mot de passe : une phrase proposée (conseillé) ou le vôtre, montré avant de continuer pour être noté.
    void password(std::function<void()> next) {
        h_.menu(tr("Mot de passe du coffre"), tr("12 caractères au moins. Plus il est long, mieux il protège : celui qui aurait le fichier pourrait essayer autant qu'il veut. Une phrase de six mots au hasard est conseillée."),
                {{tr("Proposer une phrase (conseillé)"), [this, next] { phrase(next); }},
                 {tr("Taper mon mot de passe…"), [this, next] { h_.ask(tr("Mot de passe du coffre (12 caractères au moins)"), [this, next](std::string t) { pass_ = std::move(t); show_password(next); }); }},
                 cancel()}, 0);
    }
    void phrase(std::function<void()> next) {
        h_.call("POST", "/api/v2/vault/phrase", "{}", [this, next](std::string e, Json j) {
            if (!e.empty()) { h_.toast(e); return; }
            pass_ = j["phrase"].as_string();
            show_password(next);
        });
    }
    void show_password(std::function<void()> next) {
        if (pass_.empty()) return;
        std::size_t n = 0;
        for (unsigned char c : pass_) n += (c & 0xC0) != 0x80;
        if (n < 12) { wipe(pass_); h_.toast(tr("mot de passe trop court : 12 caractères au moins")); password(next); return; }
        h_.menu(tr("Notez ce mot de passe"), pass_ + "\n \n" + tr("Il n'est gardé nulle part : notez-le loin de la console, exactement comme ici."),
                {{tr("Je l'ai noté, continuer"), next}, {tr("Un autre mot de passe…"), [this, next] { wipe(pass_); password(next); }}, cancel()}, 0);
    }
    void change() {
        Json b = Json::object();
        b.set("password", pass_);
        job("change", b, tr("Changement du mot de passe…"), tr("Le mot de passe est transformé en clé (quelques secondes), puis le coffre est écrit et relu."), [this](std::string e, Json) {
            wipe(pass_);
            h_.toast(e.empty() ? std::string(tr("Mot de passe changé ; le code de secours reste le même")) : e);
            if (e.empty()) open();
        });
    }

    // ---- Où le ranger : clés USB, NAS et nuages, autres PS5 (une par une) ----
    void pick_places(std::function<void()> done) {
        h_.call("GET", "/api/v2/places", "", [this, done](std::string e, Json j) {
            if (!e.empty()) { h_.toast(e); return; }
            place_list_ = Json::array();
            std::set<std::string> kept;
            const Json cur = st_["places"];
            for (const auto& p : cur.items()) kept.insert(p["id"].as_string());
            const bool first = places_.empty() && kept.empty();
            places_.clear();
            for (const auto& p : j.items()) {
                const std::string id = p["id"].as_string(), type = p["type"].as_string();
                if (type == "internal" && id.rfind("peer:", 0) != 0) continue;  // l'interne de cette console part avec elle
                if (type == "switch" || p["readonly"].as_bool() || p["use"].as_string() == "sync") continue;
                if (!p["same_backups_as"].as_string().empty()) continue;  // le même NAS par un autre protocole
                place_list_.push(p);
                if (kept.count(id) || (first && type == "usb" && id.rfind("peer:", 0) != 0)) places_.insert(id);
                kept.erase(id);
            }
            for (const auto& p : cur.items()) if (kept.count(p["id"].as_string())) { place_list_.push(p); places_.insert(p["id"].as_string()); }  // absent en ce moment : gardé
            show_places(done, 0);
        });
    }
    void show_places(std::function<void()> done, int sel) {
        std::vector<Choice> c;
        for (std::size_t i = 0; i < place_list_.size() && i < 12; ++i) {
            const Json p = place_list_[i];
            const std::string id = p["id"].as_string(), label = p["label"].as_string().empty() ? id : p["label"].as_string();
            c.push_back({std::string(places_.count(id) ? "✓  " : "·   ") + label, [this, done, id, i] { if (!places_.erase(id)) places_.insert(id); show_places(done, static_cast<int>(i)); }});
        }
        c.push_back({tr("Continuer"), done});
        c.push_back(cancel());
        h_.menu(tr("Où ranger le coffre"), tr("Le fichier est chiffré : l'autre PS5 ou le NAS ne peut pas l'ouvrir. Les trois derniers sont gardés, et chaque changement est copié de lui-même. Choisissez au moins un endroit qui survit à une réinitialisation."), std::move(c),
                sel >= 0 ? sel : 0);
    }
    void save_places() {
        Json b = Json::object(), p = Json::array();
        for (const auto& x : places_) p.push(x);
        b.set("places", p);
        h_.call("POST", "/api/v2/vault/options", b.dump(), [this](std::string e, Json) {
            if (!e.empty()) { h_.toast(e); return; }
            h_.toast(tr("Endroits gardés : le coffre y est copié"));
        });
    }

    // ---- Reprendre ----
    void find(const std::string& place) {
        Json b = Json::object();
        if (!place.empty()) b.set("place", place);
        job("find", b, tr("Recherche des coffres…"), tr("Clés USB, disque interne, fichiers envoyés depuis la page web."), [this, place](std::string e, Json out) {
            if (!e.empty()) h_.toast(e);
            std::vector<Json> files;
            for (const auto& f : out["files"].items()) files.push_back(f);
            std::stable_sort(files.begin(), files.end(), [](const Json& a, const Json& b2) { return a["mtime"].as_int() > b2["mtime"].as_int(); });
            std::vector<Choice> c;
            for (std::size_t i = 0; i < files.size() && i < 5; ++i) {
                const Json f = files[i];
                std::string n = f["file"].as_string();
                if (n.size() > 9) n.resize(n.size() - 9);  // sans « .pbcvault »
                const std::string at = f["place"].as_string() == "upload" ? std::string(tr("envoyé depuis la page web")) : f["label"].as_string();
                c.push_back({n + "  ·  " + at, [this, f] { src_ = Json::object(); src_.set("place", f["place"]); src_.set("file", f["file"]); how(); }});
            }
            c.push_back({tr("Chercher sur un NAS ou une autre PS5…"), [this] { elsewhere(); }});
            c.push_back({tr("Annuler"), [] {}});
            h_.menu(tr("Reprendre mes réglages"), files.empty() ? tr("Aucun coffre trouvé ici. Branchez la clé USB, envoyez le fichier depuis la page web, ou ajoutez d'abord le NAS (Paramètres › Appareils) ou jumelez l'autre PS5, puis revenez.") : tr("Choisissez le coffre à ouvrir."), std::move(c), 0);
        });
    }
    void elsewhere() {
        h_.call("GET", "/api/v2/places", "", [this](std::string e, Json j) {
            if (!e.empty()) { h_.toast(e); return; }
            std::vector<Choice> c;
            for (const auto& p : j.items()) {
                const std::string id = p["id"].as_string();
                if ((id.rfind("remote:", 0) != 0 && id.rfind("peer:", 0) != 0) || p["type"].as_string() == "switch" || c.size() >= 6) continue;
                c.push_back({p["label"].as_string(), [this, id] { find(id); }});
            }
            if (c.empty()) { h_.toast(tr("Aucun NAS ni autre PS5 ici : ajoutez-en un d'abord")); return; }
            c.push_back({tr("Annuler"), [] {}});
            h_.menu(tr("Chercher sur un NAS ou une autre PS5…"), tr("Pour reprendre le coffre d'un NAS, ajoutez ce NAS une fois : le reste revient avec le coffre."), std::move(c), 0);
        });
    }
    void how() {
        h_.menu(tr("Ouvrir le coffre"), tr("Le mot de passe choisi à la création, ou le code de secours noté ce jour-là."),
                {{tr("Mot de passe…"), [this] { h_.ask(tr("Mot de passe du coffre"), [this](std::string t) { unlock("password", std::move(t)); }); }},
                 {tr("Code de secours…"), [this] { h_.ask(tr("Code de secours (32 signes)"), [this](std::string t) { unlock("code", std::move(t)); }); }},
                 {tr("Annuler"), [] {}}}, 0);
    }
    void unlock(const char* field, std::string secret) {
        if (secret.empty()) return;
        Json b = src_;
        b.set(field, secret);
        wipe(secret);
        job("open", b, tr("Ouverture du coffre…"), tr("Le mot de passe est vérifié (quelques secondes)."), [this](std::string e, Json) {
            if (!e.empty()) { h_.menu(tr("Coffre fermé"), e, {{tr("Réessayer"), [this] { how(); }}, {tr("Annuler"), [] {}}}, 0); return; }
            preview();
        });
    }
    void preview() {
        const Json o = st_["opened"];
        if (!o.is_object()) { h_.toast(tr("ce coffre n'est plus ouvert : recommencez")); return; }
        std::string note = trf("Coffre de « %s », fait le %s.", o["console"].as_string().c_str(), when(o["created"].as_int()).c_str()) + " " + contents(o["counts"]) + ".\n" +
                           tr("Après une réinitialisation, cette console reprend son identité : ses PS5 jumelées et ses appareils associés la reconnaissent sans nouveau code. Sur une autre console, jamais : deux PS5 se mélangeraient.");
        h_.menu(tr("Est-ce la même console ?"), note,
                {{tr("Annuler"), [this] { h_.call("POST", "/api/v2/vault/close", "{}", [](std::string, Json) {}); }},
                 {tr("Cette console a été réinitialisée"), [this] { pick_groups(true); }},
                 {tr("C'est une autre console"), [this] { pick_groups(false); }}}, 0);
    }
    void pick_groups(bool same) {
        same_ = same;
        replace_ = false;
        groups_.clear();
        const Json c = st_["opened"]["counts"];
        for (const char* g : {"devices", "clouds", "mega", "plans"}) if (c[g].as_int()) groups_.insert(g);
        if (st_["fresh"].as_bool()) groups_.insert("settings");  // ici, des réglages existent déjà : à cocher soi-même
        if (same) groups_.insert("identity");
        if (same && c["app_files"].as_int()) groups_.insert("apps");
        show_groups(-1);
    }
    void show_groups(int sel) {
        const Json o = st_["opened"], c = o["counts"];
        std::vector<Choice> list;
        auto row = [&](const char* g, std::string label) {
            const int at = static_cast<int>(list.size());
            list.push_back({std::string(groups_.count(g) ? "✓  " : "·   ") + label, [this, g, at] { if (!groups_.erase(g)) groups_.insert(g); show_groups(at); }});
        };
        if (c["devices"].as_int()) row("devices", trf("%d appareil(s)", static_cast<int>(c["devices"].as_int())));
        if (c["clouds"].as_int()) row("clouds", trf("%d nuage(s)", static_cast<int>(c["clouds"].as_int())));
        if (c["mega"].as_int()) row("mega", trf("MEGA : %d compte(s), mot de passe compris", static_cast<int>(c["mega"].as_int())));
        if (c["plans"].as_int()) row("plans", trf("%d plan(s)", static_cast<int>(c["plans"].as_int())));
        row("settings", tr("Réglages (à la place de ceux d'ici)"));
        if (same_) row("identity", trf("Identité, %d PS5 jumelée(s), %d appareil(s) associé(s)", static_cast<int>(c["peers"].as_int()), static_cast<int>(c["paired_devices"].as_int() + c["friends"].as_int())));
        if (same_ && c["app_files"].as_int()) row("apps", trf("Connexions des applis : %d fichier(s)", static_cast<int>(c["app_files"].as_int())));
        const int at = static_cast<int>(list.size());
        list.push_back({std::string(replace_ ? "✓  " : "·   ") + tr("Remplacer ce qui existe déjà ici"), [this, at] { replace_ = !replace_; show_groups(at); }});
        list.push_back({tr("Reprendre ce qui est coché"), [this] { apply(); }});
        list.push_back({tr("Annuler"), [this] { h_.call("POST", "/api/v2/vault/close", "{}", [](std::string, Json) {}); }});
        const int last = static_cast<int>(list.size()) - 1;
        h_.menu(tr("Que reprendre ?"), tr("Ce qui existe déjà ici reste tel quel, sauf « Remplacer ». L'état d'avant est gardé ; si une étape échoue, tout revient."), std::move(list), sel < 0 ? last : sel);
    }
    void apply() {
        Json b = Json::object(), g = Json::object();
        for (const auto& x : groups_) g.set(x, true);
        b.set("open", st_["opened"]["id"]);
        b.set("mode", same_ ? "same" : "other");
        b.set("groups", g);
        b.set("replace", replace_);
        job("apply", b, tr("Remise en place…"), tr("Vos réglages reviennent, puis chaque appareil est essayé (lecture seule)."), [this](std::string e, Json r) {
            if (!e.empty()) { h_.menu(tr("Rien n'a changé"), e, {{tr("Réessayer"), [this] { preview(); }}, {tr("Fermer"), [] {}}}, 0); return; }
            done(r);
        });
    }
    void done(const Json& r) {
        std::string note = trf("Appareils ajoutés : %d, remplacés : %d, déjà là : %d.", static_cast<int>(r["remotes_added"].as_int()), static_cast<int>(r["remotes_replaced"].as_int()), static_cast<int>(r["remotes_kept"].as_int())) + " " +
                           trf("Plans : %d.", static_cast<int>(r["plans"].as_int()));
        if (r["app_files"].as_int()) note += " " + trf("Connexions des applis remises : %d.", static_cast<int>(r["app_files"].as_int()));
        std::string again;
        auto add = [&](const std::string& n) { again += (again.empty() ? "" : ", ") + n; };
        const Json rc = r["reconnect"], ch = st_["checks"];
        for (const auto& n : rc.items()) add(n.as_string());
        for (const auto& x : ch.items()) if (x["state"].as_string() == "reconnect") add(x["name"].as_string());
        if (!again.empty()) note += "\n" + trf("À reconnecter (éteint, mot de passe changé ou accès retiré) : %s.", again.c_str());
        const bool restart = r["restart"].as_bool(), code = r["by_code"].as_bool() && r["vault_kept"].as_bool();
        if (restart) note += std::string("\n") + tr("Redémarrez la PS5 pour que la console reprenne son identité.");
        std::vector<Choice> c;
        if (code) c.push_back({tr("Choisir un nouveau mot de passe…"), [this] { password([this] { change(); }); }});
        c.push_back({tr("Fermer"), [] {}});
        h_.menu(tr("Réglages repris"), note, std::move(c), 0);
    }
};

}  // namespace vaultui
