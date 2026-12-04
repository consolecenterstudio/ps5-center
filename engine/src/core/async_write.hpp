// Écrire un petit fichier sans attendre le disque : un seul fil, créé à la première écriture, et une seule écriture en attente
// par fichier (la plus récente remplace la précédente ; 4 fichiers au plus). Un disque qui ne répond pas ne bloque que ce fil.
#pragma once
#include <pthread.h>

#include <chrono>
#include <condition_variable>
#include <map>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>

#include "core/fs.hpp"
#if !defined(PBCK_PS5)
#include <unistd.h>
#endif

namespace pbc {

class AsyncWriter {
public:
    AsyncWriter() : s_(std::make_shared<State>()) {}
    ~AsyncWriter() { stop(); }
    // Faux : plus de place (4 fichiers déjà en attente) ou arrêt en cours.
    bool put(const std::string& path, std::string content) {
#if !defined(PBCK_PS5)
        // Essais sur l'hôte : une attente au hasard avant le rangement ; deux écritures hors verrou s'inverseraient.
        if (std::string h; fs::read(fs::host("/data/pbc-test-hang"), h, 4096) && h.find("putdelay") != std::string::npos) ::usleep(static_cast<unsigned>(std::rand() % 8000));
#endif
        std::lock_guard<std::mutex> l(s_->mu);
        if (s_->quit || (s_->pending.size() >= 4 && !s_->pending.count(path))) return false;
        s_->pending[path] = std::move(content);
        if (!s_->running) {
            auto* p = new std::shared_ptr<State>(s_);
            pthread_t th;
            if (pthread_create(&th, nullptr, loop, p) != 0) { delete p; return false; }
            pthread_detach(th);
            s_->running = true;
        }
        s_->cv.notify_all();
        return true;
    }
    // 2 s pour finir ce qui attend ; au-delà, le fil est laissé (il ne garde que ses propres données).
    void stop() {
        std::unique_lock<std::mutex> l(s_->mu);
        s_->quit = true;
        s_->cv.notify_all();
        s_->cv.wait_for(l, std::chrono::seconds(2), [this] { return !s_->running; });
    }

private:
    struct State {
        std::mutex mu;
        std::condition_variable cv;
        std::map<std::string, std::string> pending;
        bool running = false, quit = false;
    };
    static void* loop(void* arg) {
        std::unique_ptr<std::shared_ptr<State>> keep(static_cast<std::shared_ptr<State>*>(arg));
        const std::shared_ptr<State> s = *keep;
        std::unique_lock<std::mutex> l(s->mu);
        for (;;) {
            s->cv.wait(l, [&] { return s->quit || !s->pending.empty(); });
            if (s->pending.empty()) break;  // arrêt, rien en attente
            auto it = s->pending.begin();
            const std::string path = it->first, content = std::move(it->second);
            s->pending.erase(it);
            l.unlock();
#if !defined(PBCK_PS5)
            for (std::string h; fs::read(fs::host("/data/pbc-test-hang"), h, 4096) && h.find("write") != std::string::npos;) { ::usleep(20000); h.clear(); }
#endif
            fs::write_atomic(path, content);
            l.lock();
        }
        s->running = false;
        s->cv.notify_all();
        return nullptr;
    }
    std::shared_ptr<State> s_;
};

}  // namespace pbc
