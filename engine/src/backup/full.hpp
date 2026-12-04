// Sauvegarde complète de la console : ce qui appartient à l'utilisateur, par catégorie
// (comptes, sauvegardes, inscriptions des jeux, images restées sur l'interne, homebrews et
// leurs données, réglages de démarrage, captures, système en lecture seule « expert »).
// Chaque catégorie devient un composant d'un élément « Cette PS5 » : la sauvegarde passe par
// la même mécanique que les autres (empreintes, journal, reprise, NAS).
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "core/json.hpp"
#include "model/model.hpp"

namespace pbc::full {

// Identifiants des catégories, dans l'ordre de restauration.
const std::vector<std::string>& categories();

// Tailles par catégorie : {"categories": {id: {bytes, files, detail}}}. Parcourt les dossiers
// (sans suivre les liens) : à appeler hors du fil HTTP.
Json plan(const std::vector<Item>& items);

// Élément synthétique à sauvegarder (une composante par catégorie cochée). Faux si rien à copier.
// `exclude` : dossiers de /data écartés à la demande (Détails › « Homebrews » : gros téléchargements…).
bool make_item(const std::vector<std::string>& cats, const std::vector<Item>& items, Item& out, std::string& error,
               const std::vector<std::string>& exclude = {});

// Catégorie d'un fichier du manifeste (« config/<catégorie>/… ») ; vide si inconnue.
std::string category_of(const std::string& rel);

// Bilan d'une sauvegarde complète, depuis son manifeste : par catégorie (fichiers, octets, vérifiés),
// et ce qui revient « si le SSD est intact » / « si le SSD est perdu » (jeux restés seulement sur
// l'interne, gestes à refaire). `items` : les jeux connus maintenant (où sont leurs images).
Json report(const Json& manifest, const std::vector<Item>& items);

// Plan de restauration en lecture seule : chaque fichier comparé à la console (taille, heure).
// Par catégorie, dans l'ordre de restauration : same (identique), restore (à remettre),
// newer_here (plus récent ici : gardé), manual (comptes, système : guidés plus tard).
// `same_console` : l'archive vient de cette PS5 (sinon parties et inscriptions ne se remettent pas).
Json restore_plan(const Json& manifest, bool same_console);

// Détails d'une catégorie, ligne par ligne (un jeu, une appli, un compte, un dossier) : {entries: [{id, label, bytes,
// files, state?, place?}]}. Avant la sauvegarde : ce qui sera copié (images : « déjà ailleurs » ou copiée). Parcourt
// les dossiers : hors du fil HTTP.
Json details(const std::string& cat, const std::vector<Item>& items);

// Les mêmes lignes dans un plan de restauration : par ligne, fichiers identiques / à remettre / plus récents ici.
Json restore_details(const Json& manifest, const std::string& cat, bool same_console, const std::vector<Item>& items);

// Parties d'une archive : (profil, jeu) trouvés dans « user/home/<profil>/savedata_prospero/<jeu>/ ».
std::vector<std::pair<std::string, std::string>> save_games(const Json& manifest);

// Jamais copié dans une sauvegarde complète : les identifiants (nom de fichier en « token », « password », « secret »… :
// à ressaisir après restauration), les verrous d'un programme en marche (*.lock) et les liens de montage des jeux
// (/user/app/<n°>/*.lnk : ils désignent un disque à un moment donné ; recalculés par la réinscription des jeux).
bool skip_file(const std::string& console_path);
bool secret_file(const std::string& console_path);  // la première raison seule (listée dans le bilan)

// Ce que l'assistant de restauration fait d'un fichier de l'archive : 0 le remet ; 1 l'écarte (liens de montage et
// verrous d'anciennes archives ; réglages de Backup Center, appliqués par le moteur) ; 2 à remettre à la main (chaîne
// de démarrage sur une clé USB : son numéro de port a pu changer).
int restore_rule(const Json& file);

// Réglages de Backup Center dans l'archive (catégorie « Démarrage et réglages »), sans mot de passe ni jeton.
constexpr const char* pbc_settings_rel = "settings/backup-center/reglages.json";
bool is_pbc_settings(const std::string& manifest_path);
// Le coffre joint à l'archive (chiffré) : jamais remis tel quel, ouvert depuis l'écran Coffre.
constexpr const char* pbc_vault_rel = "settings/backup-center/coffre.pbcvault";
bool is_pbc_vault(const std::string& manifest_path);

// Parties à voir : (profil, jeu) dont l'archive n'a pas d'image principale (sdimg_*), une image vide ou non vérifiée.
// [{uid, title_id, why: "no_image" | "empty" | "unverified"}]. Gardées telles quelles ; leur remise peut échouer.
Json saves_to_check(const Json& manifest);

// Un fichier de l'archive face à cette console (`here` : son chemin ici, la source par défaut) : 0 identique (même
// taille, même date) ; 1 à remettre (absent ou différent) ; 2 plus récent ici (gardé, sauf demande).
int compare_here(const Json& file, const std::string& here = {});

// Parties : la copie de secours que la PS5 tient elle-même (sdimg_sce_bu_*, sce_bu_*) n'est jamais remise (l'import
// remet l'image principale, la console refait sa copie) ; elle ne compte pas dans « à remettre ».
bool save_extra(const std::string& console_path);
// Numéro de jeu (« CUSA12345 », « PPSA01325 ») : quatre majuscules et cinq chiffres.
bool looks_title_id(const std::string& s);

// Parties à importer : (profil de l'archive, jeu) dont un fichier manque ou diffère sur le profil d'arrivée
// (`dst_of(profil)`, vide = pas remise) ; plus récent ici : seulement si `force`. Les parties identiques ne sont pas
// réimportées. PS5 (savedata_prospero) et PS4 (savedata : image et clé .bin).
std::vector<std::pair<std::string, std::string>> saves_to_import(const Json& manifest, const std::function<std::string(const std::string&)>& dst_of, bool force);

// Catégories qu'une restauration sait remettre (sur la même PS5, ou venant d'une autre).
bool restorable(const std::string& cat, bool same_console);

// Système (expert) › Licences des jeux (/user/license/*.rif|*.idx) : 0 pas une licence ; 1 déjà là ; 2 à ajouter
// (jamais remplacée) ; 3 écartée (licence PSN d'une autre PS5 : attachée à sa console et à son compte). Une licence
// « fake » (paquets maison) vaut sur toute PS5. act.dat et le reste du système ne sont jamais des licences ici.
int license_rule(const Json& file, bool same_console);

}  // namespace pbc::full
