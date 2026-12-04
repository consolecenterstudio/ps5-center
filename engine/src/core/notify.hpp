// Notification système de la PS5 (le bandeau en haut à droite), envoyée par le moteur : utile quand l'appli est
// fermée ou qu'un jeu tourne. Sur le Mac (tests), seulement écrite dans le journal.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace pbc::notify {

// `title` sur la première ligne, `detail` (facultatif) sur la seconde.
void send(const std::string& title, const std::string& detail = "");
// Même chose avec une icône donnée par son adresse (vide : icône du système).
void send_with_icon(const std::string& title, const std::string& detail, const std::string& icon_uri);

// Une alerte grave (disque plein, tâche échouée, chaleur) : elle passe le silencieux et les heures calmes si la règle
// « alertes graves » le permet (oui par défaut). `urgent()` : vrai pendant cet envoi, pour le filtre.
void send_urgent(const std::string& title, const std::string& detail = "");
bool urgent();

// Vu avant chaque envoi (journal et règles, notices.cpp) : faux = notée mais pas montrée.
void set_filter(std::function<bool(const std::string& title, const std::string& detail)> f);

}  // namespace pbc::notify
