// C29e, étape 2 (avant le décodeur) : l'appli télé reçoit elle-même les images du serveur de jeu de SA console (127.0.0.1),
// comme la page web en spectateur : WebSocket sur TLS (BearSSL), certificat épinglé (empreinte donnée par le moteur),
// ping toutes les 5 s, plus d'image depuis 15 s = liaison perdue. Les images ne sont PAS décodées ici : elles attendent le
// décodeur dans une file de 2 au plus (la plus ancienne est jetée). Un fil à part, jamais dans le rendu ; chaque attente est
// bornée et stop() rend la main en moins d'une seconde. Seulement pendant « Regarder » (essai « tvwatch »).
#pragma once
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace center {

class WatchStream {
public:
    enum class State { idle, connecting, live, ended, full, lost, error };
    struct Stats { State state = State::idle; std::int64_t frames = 0, keys = 0, last_ms = 0, bytes = 0; std::string codec; };

    ~WatchStream() { stop(); }
    // Port et ticket : POST /api/v2/watch/page ; fp : l'empreinte SHA-256 (hex) du certificat du serveur de jeu.
    void start(int port, std::string ticket, std::string fp, int q);
    void stop();
    Stats stats() const;
    bool pop(std::string& frame, bool& key);  // pour le décodeur (C29e) : la plus récente d'abord servie dans l'ordre
    static std::int64_t now_ms();

private:
    struct Shared {
        mutable std::mutex mu;
        Stats st;
        std::deque<std::pair<std::string, bool>> q;  // 2 au plus
        std::atomic<bool> quit{false};
    };
    std::shared_ptr<Shared> s_;
    std::thread th_;
    static void run(std::shared_ptr<Shared> s, int port, std::string ticket, std::string fp, int q);
};

}  // namespace center
