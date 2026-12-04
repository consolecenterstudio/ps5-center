// Appareils réseau enregistrés (FTP, SMB, WebDAV, Switch) : nom, réglages, mot de passe gardé
// uniquement sur la console (<état>/remotes.json). Les backups vont dans <racine>/PBC Backup.
#pragma once
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/json.hpp"
#include "core/util.hpp"
#include "store/ftp.hpp"

namespace pbc::store {

// Lien de partage reçu (type « share », lecture seule) : password = le lien complet (il porte la clé), host = le
// service (« mega »), expires = date de retrait. share_probe : ce que contient le lien, sans rien enregistrer.
std::string share_service(const std::string& url);
std::unique_ptr<Store> share_store(const FtpConfig& cfg, std::string& err);
bool share_probe(const std::string& url, Json& out, std::string& err);
void share_forget(const std::string& url);

// Ouvre un appareil réseau selon son type : « ftp », « smb », « webdav » ou « switch » (FTP ou SMB selon cfg.proto).
std::unique_ptr<Store> connect(const std::string& type, const FtpConfig& cfg, std::string& err);

struct Remote {
    std::string id, type = "ftp", name;
    std::string use;  // à quoi il sert : vide (Sauvegardes et Synchro), « backups » ou « sync » seulement
    FtpConfig ftp;
    bool for_backups() const { return use != "sync"; }
    bool for_sync() const { return use != "backups" && type != "share"; }
    bool read_only() const { return type == "share"; }  // lien de partage reçu
    bool expired() const { return type == "share" && ftp.expires && ftp.expires <= now_unix(); }
    Json to_json(bool with_secret) const;
    static Remote from_json(const Json&);
    std::string folder() const;   // dossier des backups sur l'appareil
    std::string address() const;  // ftp://hôte:port/racine (affichage)
    std::string tagged() const;   // nom + moyen, pour savoir qui est quoi : « NAS (FTP) », « NAS (WebDAV) »
};

class Remotes {
public:
    explicit Remotes(std::string host_path) : path_(std::move(host_path)) {}
    void load();
    std::vector<Remote> list() const;  // sans les partages expirés
    std::vector<Remote> purge_expired();  // retire les partages arrivés à échéance ; renvoie ceux retirés
    bool find(const std::string& id, Remote& out) const;
    // Teste la connexion (écriture d'un fichier témoin) puis enregistre ; renvoie l'id.
    bool add(Remote r, std::string& id, std::string& err);
    // Modifie un appareil (mot de passe gardé s'il n'est pas redonné), après un test de connexion.
    bool update(const std::string& id, Remote r, std::string& err);
    bool remove(const std::string& id);
    // Le même NAS déjà enregistré par un autre protocole (même adresse, même dossier) : son id, sinon vide. Ses
    // sauvegardes sont alors les mêmes fichiers : comptées une seule fois (copies, résumé, synchro).
    // purpose « backups » ou « sync » : seuls les appareils qui servent à cela comptent (vide : tous).
    std::string same_as(const std::string& id, const std::string& purpose = "") const;
    // 3.2.65 : le repère écrit dans « PBC Backup » (.pbc-folder-id) lu par cet appareil. Deux appareils qui lisent le même
    // repère mènent au même dossier, quels que soient l'hôte et le chemin (FTP, WebDAV, NFS d'un même NAS) : same_as les
    // reconnaît. Gardé à part (<état>/remotes-folders.json), oublié si l'adresse ou le dossier de l'appareil change.
    // Renvoie les autres accès qui lisent ce même repère (pour le journal).
    std::vector<std::string> set_folder_id(const std::string& id, const std::string& folder_id);
    std::string folder_id(const std::string& id) const;
    std::vector<std::string> same_folder_ids(const std::string& id) const;  // tous les accès à ce dossier (lui compris), dans l'ordre
    // Un autre appareil fait déjà la synchro dans ce même dossier du même NAS : son nom (« NAS (WebDAV) »), sinon vide.
    std::string sync_taken(const Remote& r) const;
    // Un appareil d'ici qui sert aux sauvegardes et pointe sur ce dossier de ce NAS (ou nuage) : son id, sinon vide.
    std::string find_folder(const std::string& type, const std::string& host, const std::string& bucket, const std::string& root) const;
    std::unique_ptr<Store> open(const std::string& id, std::string& err) const;
    // Coffre : appareils remis sans connexion (vérifiés après). Déjà là (même service, adresse, compte, dossier) : gardé, ou
    // réglé d'après le coffre si `replace`. ids : identifiant du coffre → identifiant d'ici. Tout ou rien.
    bool restore(const std::vector<Remote>& in, bool replace, std::vector<std::pair<std::string, std::string>>& ids, int& added, int& replaced, int& kept);
    bool set_all(const std::vector<Remote>& all);  // retour à l'état d'avant
    // Google Drive, OneDrive : le service a renouvelé le jeton de connexion d'un compte, on garde le nouveau.
    void rotate_secret(const std::string& old_secret, const std::string& new_secret);
    // Connexion + écriture/lecture/suppression d'un témoin dans le dossier des backups.
    static bool test(const Remote& r, std::string& err);

private:
    bool save() const;
    std::string path_;
    mutable std::mutex mu_;
    std::vector<Remote> list_;
    std::map<std::string, std::pair<std::string, std::string>> folders_;  // id → {signature de l'adresse, repère}
    bool same_marker(const Remote& a, const Remote& b) const;
};

}  // namespace pbc::store
