// C21 (contrôle parental) : les petites règles pures, sans état ni appel système, essayées seules (tests/test_family_rules.cpp).
#pragma once

#include <cstdint>
#include <string>

namespace pbc::family_rules {

// P5 : un saut de l'heure de la console. L'heure murale attendue = la dernière vue + le temps écoulé sur une horloge qui ne
// recule pas. Rend l'écart en secondes (0 si rien à comparer, ou s'il reste sous `tolerance`).
inline std::int64_t clock_jump(std::int64_t last_wall, std::int64_t last_steady, std::int64_t wall, std::int64_t steady, std::int64_t tolerance = 120) {
    if (!last_wall || !last_steady || steady < last_steady) return 0;
    const std::int64_t jump = wall - (last_wall + (steady - last_steady));
    return jump > tolerance || jump < -tolerance ? jump : 0;
}

// P5 : au démarrage du moteur, l'heure ne peut pas être plus tôt que la dernière heure sûre notée (un recul pendant l'arrêt).
// Rend la correction à ajouter (0 si rien).
inline std::int64_t clock_back_at_start(std::int64_t last_trusted, std::int64_t trusted, std::int64_t tolerance = 120) {
    return last_trusted && trusted < last_trusted - tolerance ? last_trusted - trusted : 0;
}

// P5 : le temps joué aujourd'hui, mesuré par le moteur : il ne grandit que du temps écoulé entre deux relevés (au plus `step`,
// le relevé suivant manqué ne compte pas double), jamais d'un saut de l'heure.
inline std::int64_t played_step(std::int64_t last_steady, std::int64_t steady, std::int64_t step = 45) {
    if (!last_steady || steady <= last_steady) return 0;
    const std::int64_t d = steady - last_steady;
    return d > step ? step : d;
}

// P7 : une copie ou une installation en cours retarde la fermeture, `max_wait` secondes au plus.
inline bool close_wait_over(std::int64_t now, std::int64_t wait_since, std::int64_t max_wait = 15 * 60) {
    return wait_since && now - wait_since >= max_wait;
}

// P8 : la fin est passée et le jeu a déjà été fermé aujourd'hui pour ce joueur : le jeu relancé se ferme sans nouveau délai.
inline bool close_without_delay(std::int64_t now, std::int64_t deadline, std::int64_t closed_day, std::int64_t today) {
    return deadline && now >= deadline && closed_day == today;
}

// Lancer (29/11) : la tâche en cours touche-t-elle CE jeu ? Son numéro (ex. PPSA01234) dans sa demande (élément, chemins…),
// mot entier, ou son titre égal à celui du jeu. Une autre tâche (autre jeu, NAS, suppression, synchro…) ne bloque pas.
inline bool task_touches_game(const std::string& request, const std::string& task_title, const std::string& tid, const std::string& game) {
    const auto word = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
    if (tid.size() >= 4)
        for (std::size_t p = request.find(tid); p != std::string::npos; p = request.find(tid, p + 1)) {
            const std::size_t e = p + tid.size();
            if ((p == 0 || !word(request[p - 1])) && (e >= request.size() || !word(request[e]))) return true;
        }
    return !game.empty() && task_title == game;
}

// C29g G6 : « Sauvegarder avant de jouer » : faire la copie (0), ou lancer directement parce que la dernière copie de ce jeu
// et de ce joueur a moins de `recent` secondes (1), ou parce qu'il y en a déjà `max` (2 : rien n'est supprimé tout seul).
inline int save_before_choice(std::int64_t now, std::int64_t last_at, std::int64_t count, std::int64_t recent = 30 * 60, std::int64_t max = 5) {
    if (last_at && now >= last_at && now - last_at < recent) return 1;
    return count >= max ? 2 : 0;
}

// P4 : « Code oublié » demandé à la télé : le code est effacé `delay` secondes plus tard, jamais avant.
inline bool reset_due(std::int64_t reset_at, std::int64_t now) { return reset_at > 0 && now >= reset_at; }

}  // namespace pbc::family_rules
