// Elf-Arsenal, s'il est installé sur une PS5 : son API locale (port 6969) donne un code PIN d'association de la Lecture à
// distance, même avec un compte activé hors ligne (le menu de la PS5 ne le peut pas). On ne lui demande que cela :
//   POST /api/remoteplay/pin {}  → {"status":"ok"} : la PS5 ouvre l'association ;
//   GET  /api/remoteplay/status  → {state: starting|waiting|paired|failed|timeout, pin, seconds_left, account_id}.
// Son account_id n'est jamais utilisé (bogue connu : 9 octets) ; le compte vient de nos comptes. Rien n'est journalisé du code.
#pragma once
#include <string>

#include "core/json.hpp"

namespace pbc::arsenal {

// Ouvre l'association : 1 fait ; 0 pas d'Arsenal sur cette PS5 (rien n'écoute) ; -1 Arsenal a refusé ou répondu autre chose.
int open(const std::string& ip);
// L'état d'Arsenal ; faux si pas de réponse lisible. `pin` : 8 chiffres quand state = waiting, sinon vide.
struct Status { std::string state, pin; int seconds_left = 0; };
bool status(const std::string& ip, Status& out);

}  // namespace pbc::arsenal
