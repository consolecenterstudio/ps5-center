// Un travail qui peut ne jamais revenir (appel système, fichier d'un disque malade) : fait dans un fil à part, attendu un temps
// borné. En retard, l'appelant repart. Plafonds : 8 fils au plus pour tout le moteur, jamais dépassé même si tous se bloquent ;
// plus aucun lancement dès 3 en retard ; par porte, `max` en même temps, et plus aucun dès qu'un seul est en retard (jamais un
// second lancement sur ce qui ne répond pas).
// `fn` ne garde que ses propres données (shared_ptr, copies) : jamais l'objet appelant, qui peut disparaître avant lui.
#pragma once
#include <pthread.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>

#if !defined(PBCK_PS5)
#include <unistd.h>

#include "core/fs.hpp"
#endif

namespace pbc {

struct Gate {  // une porte par lecture, de durée de vie statique
    const char* name;
    int max, running = 0, late = 0;  // les deux derniers : sous bounded::state().mu
    explicit Gate(const char* n, int m = 1) : name(n), max(m) {}
};

namespace bounded {
constexpr int kMaxRunning = 8, kMaxLate = 3;
// Gardés pour toute la vie du processus (jamais détruits : un fil bloqué peut revenir pendant l'arrêt).
struct State { std::mutex mu; std::condition_variable cv; int running = 0, late = 0; };
inline State& state() { static State* s = new State; return *s; }
// Le dernier refus ou retard de CE fil : la route répond 503.
inline bool& missed() { thread_local bool m = false; return m; }

// Attentes de CE fil abandonnées dès que ce drapeau passe à vrai (arrêt du moteur) ; nul : on attend jusqu'au bout.
inline const std::atomic<bool>*& cancel() { thread_local const std::atomic<bool>* c = nullptr; return c; }
template <class P> bool wait_until(std::unique_lock<std::mutex>& l, std::chrono::steady_clock::time_point end, P ready) {
    State& st = state();
    if (!cancel()) return st.cv.wait_until(l, end, ready);
    while (!cancel()->load()) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= end) return ready();
        if (st.cv.wait_until(l, std::min(end, now + std::chrono::milliseconds(100)), ready)) return true;
    }
    return ready();
}

struct Ticket { bool done = false, late = false; };  // sous state().mu

struct Start { std::shared_ptr<Ticket> t; Gate* gate; std::function<void()> fn; };

inline void* thread_main(void* p) {
    std::unique_ptr<Start> s(static_cast<Start*>(p));
#if !defined(PBCK_PS5)
    // Essais sur l'hôte seulement : tant que son nom est dans ce fichier, la porte ne répond pas.
    for (std::string h; fs::read(fs::host("/data/pbc-test-hang"), h, 4096) && h.find(s->gate->name) != std::string::npos;) { ::usleep(20000); h.clear(); }
#endif
    s->fn();
    s->fn = nullptr;
    State& st = state();
    std::lock_guard<std::mutex> l(st.mu);
    s->t->done = true;
    if (s->t->late) { --s->gate->late; --st.late; }
    --s->gate->running;
    --st.running;
    st.cv.notify_all();
    return nullptr;
}

inline bool refused(const Gate& g) { return g.late > 0 || state().late >= kMaxLate; }
inline bool full(const Gate& g) { return g.running >= g.max || state().running >= kMaxRunning; }

// Sous state().mu.
inline std::shared_ptr<Ticket> launch(Gate& g, std::function<void()> fn) {
    auto t = std::make_shared<Ticket>();
    auto* s = new Start{t, &g, std::move(fn)};
    ++g.running;
    ++state().running;
    pthread_t th;
    if (pthread_create(&th, nullptr, thread_main, s) != 0) { delete s; --g.running; --state().running; return nullptr; }
    pthread_detach(th);
    return t;
}

// Sans attendre : lancé, ou nul (porte occupée ou bloquée, plafond atteint, fil impossible à créer).
inline std::shared_ptr<Ticket> start(Gate& g, std::function<void()> fn) {
    std::lock_guard<std::mutex> l(state().mu);
    return refused(g) || full(g) ? nullptr : launch(g, std::move(fn));
}

// Fini dans le délai ? Sinon le travail est compté en retard jusqu'à son retour (s'il revient).
inline bool wait(const std::shared_ptr<Ticket>& t, Gate& g, int ms) {
    State& st = state();
    std::unique_lock<std::mutex> l(st.mu);
    if (wait_until(l, std::chrono::steady_clock::now() + std::chrono::milliseconds(ms), [&] { return t->done; })) return true;
    if (!t->late) { t->late = true; ++g.late; ++st.late; st.cv.notify_all(); }
    return false;
}
}  // namespace bounded

// `ms` en tout : attendre une place (si rien n'est bloqué), puis le résultat.
inline bool run_bounded(Gate& g, int ms, std::function<void()> fn) {
    bounded::State& st = bounded::state();
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    std::shared_ptr<bounded::Ticket> t;
    {
        std::unique_lock<std::mutex> l(st.mu);
        if (bounded::wait_until(l, end, [&] { return bounded::refused(g) || !bounded::full(g); }) && !bounded::refused(g)) t = bounded::launch(g, std::move(fn));
    }
    const long left = static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count());
    if (t && bounded::wait(t, g, left > 10 ? static_cast<int>(left) : 10)) return true;
    bounded::missed() = true;
    return false;
}

}  // namespace pbc
