// PS5 Center sur le web : les mêmes écrans que la télé (app-center/src/center_ui.cpp), avec les mêmes mots.
// Consoles (une carte par PS5, ouverte en fiche : fermer l'appli ouverte, mettre à jour Backup Center, redémarrer,
// éteindre), Jeux (« Où est ce jeu ? »), Mises à jour (Backup Center sur chaque PS5 jumelée), Processus (chaque PS5 qui répond ; arrêter un outil : seulement ici).
// Seulement des routes /api/v2 qui existent. Cohabitation avec Backup Center (docs/PS5-CENTER-FEATURES.md) : une requête à
// la fois, rien quand la page est cachée ; consoles toutes les 10 s, l'envoi d'une mise à jour toutes les 2 s tant qu'il
// dure ; les relevés lourds (processus, jeux, bibliothèque) à l'ouverture de l'écran et sur « Actualiser » seulement.
// Chargé avant app.js : les fonctions d'app.js (api, post, ask, toast, esc, state) ne servent qu'à l'affichage.
"use strict";
const PC_NEED_API = 1;  // contrat d'API attendu du moteur (/status « api ») ; en dessous : « Mettez à jour Backup Center »
const PC = { names: {}, play: null, playOf: "", diag: null, diagOf: "", api: 1, view: "home", consoles: null, procs: null, procsOf: "", lib: null, libOf: "", games: null, gview: 0, gsort: 0, gcon: "", gq: "", gsel: "", shop: null, rp: null, pay: false, tools: null, freeMb: -1, version: "", push: {}, sheet: null, timer: 0, at: 0, busy: false };

const pcCmp = (a, b) => {  // versions « 3.2.15 » : -1, 0, 1
  const x = String(a || "").split(".").map(Number), y = String(b || "").split(".").map(Number);
  for (let i = 0; i < 3; i++) if ((x[i] || 0) !== (y[i] || 0)) return (x[i] || 0) < (y[i] || 0) ? -1 : 1;
  return 0;
};
const pcSize = (b) => {
  const u = [T("o"), T("Ko"), T("Mo"), T("Go"), T("To")];
  let v = b || 0, i = 0;
  while (v >= 1000 && i < 4) { v /= 1000; i++; }
  return (i && v < 10 ? v.toFixed(1) : v.toFixed(0)).replace(".", I18N.decimal || ".") + " " + u[i];
};
const pcAgo = (at) => {
  if (!(at > 0)) return T("jamais vue");
  const d = Math.max(0, Date.now() / 1000 - at);
  if (d < 120) return T("à l'instant");
  if (d < 7200) return T("il y a %d min", Math.floor(d / 60));
  if (d < 172800) return T("il y a %d h", Math.floor(d / 3600));
  return T("il y a %d j", Math.floor(d / 86400));
};
// Nom affiché : celui choisi dans PS5 Center (réglage « center_console_names »), sinon le nom du système.
const pcName = (c) => ((PC.names[c.key] || {}).name || (c.here && !c.name ? T("Cette PS5") : c.name));
const PC_COLORS = { violet: "#a77bff", blue: "#7cc4ff", green: "#5fd39a", orange: "#f0b867", pink: "#f39ad7", grey: "#a0a0b0" };
const pcColor = (c) => PC_COLORS[(PC.names[c.key] || {}).color] || "";
// Lot 77 : Paramètres › Affichage et Comportement (réglages center_* du moteur, les mêmes qu'à la télé).
const pcOpt = (k, d) => { const v = (PC.settings || {})[k]; return v === undefined ? d : v; };
function pcOptions(s) {
  if (!s) return;
  PC.settings = { ...(PC.settings || {}), ...s };
  if (!PC.startApplied) {  // « Onglet à l'ouverture » : une fois, à la première lecture
    PC.startApplied = true;
    PC.startGames = s.center_start_tab === "games";  // une fois les consoles relevées (centerView) : la liste des jeux en a besoin
  }
}
// 1/12 (le propriétaire : « je n'ai pas le pop-up des mises à jour ») ; 2/12 : la fenêtre « Quoi de neuf » de Backup Center, à
// l'identique (même feuille de style), une fois par version installée (réglage « center_seen_version », partagé avec la
// télé : le premier qui la montre). Les versions plus récentes que la dernière vue, jusqu'à celle-ci (trois au plus), avec
// leur date et le type de chaque point. Une console neuve (« Bienvenue » pas encore vu) : marquée vue sans rien montrer.
// Rend {mark, show} : marquer, et les versions à montrer ({version, date, new, improved, fixed} : des {title, text}).
function pcWhatsNew(seen, me, welcomeSeen, news, lang) {
  if (!me || seen === me) return { mark: false, show: null };
  if (!welcomeSeen) return { mark: true, show: null };
  const cmp = (a, b) => { const x = String(a).split("."), y = String(b).split("."); for (let i = 0; i < Math.max(x.length, y.length); i++) { const d = (+x[i] || 0) - (+y[i] || 0); if (d) return d > 0 ? 1 : -1; } return 0; };
  const list = [];
  for (const v of (news || {}).versions || []) {
    if (cmp(v.version, me) > 0 || (seen ? cmp(v.version, seen) <= 0 : v.version !== me)) continue;
    const fr = (v.notes || {}).fr || [], notes = (v.notes || {})[lang] || fr, e = { version: v.version, date: v.date || "", new: [], improved: [], fixed: [] };
    notes.forEach((n, i) => { if (!n.title && !n.text) return; const k = n.kind || (fr[i] || {}).kind; (k === "added" ? e.new : k === "fixed" ? e.fixed : e.improved).push({ title: n.title || "", text: n.text || "" }); });
    if (e.new.length + e.improved.length + e.fixed.length) list.push(e);
    if (list.length === 3) break;  // les plus récentes d'abord (nouveautes.json est rangé ainsi)
  }
  return { mark: true, show: list.length ? list : null };
}
// Le journal de Backup Center (changelogHtml), mêmes classes : « Version X » et sa date, puis Nouveautés / Améliorations / Corrections.
function pcChangelogHtml(versions) {
  const day = (d) => (d ? pcDate(new Date(d + "T12:00:00").getTime() / 1000) : "");  // comme Backup Center (mgDate), le format de la télé
  const part = (label, cls, list) => list.length ? `<div class="cl-part"><span class="cl-tag ${cls}">${esc(label)}</span><ul>${list.map((n) => `<li>${n.title ? `<b>${esc(n.title)}</b> ` : ""}${esc(n.text)}</li>`).join("")}</ul></div>` : "";
  return versions.map((v) => `<div class="cl-version"><div class="cl-head"><b>${esc(T("Version %s", v.version))}</b><span class="hint">${esc(day(v.date))}</span></div>
    ${part(T("Nouveautés"), "new", v.new)}${part(T("Améliorations"), "imp", v.improved)}${part(T("Corrections"), "fix", v.fixed)}</div>`).join("");
}
async function pcWhatsNewMaybe() {
  const me = ((PC.suite || {}).PPSA99951 || {}).version || "";
  if (PC.whatsNewDone || PC.seenVersion === undefined || !me) return;
  PC.whatsNewDone = true;
  if (PC.news === undefined && PC.seenVersion !== me) { try { const r = await fetch("/center/nouveautes.json"); PC.news = r.ok ? await r.json() : null; } catch (e) { PC.news = null; } }
  const lang = (typeof I18N !== "undefined" && I18N.code) || "fr";
  const r = pcWhatsNew(PC.seenVersion, me, PC.welcomeSeen, PC.news, lang);
  if (r.mark) { PC.seenVersion = me; post("/settings", { center_seen_version: me }).catch(() => null); }
  if (!r.show) return;
  const box = document.createElement("div");  // la fenêtre de Backup Center (whatsNew, engine/web/app.js), en violet
  box.className = "modal";
  box.innerHTML = `<div class="dialog"><h2>${esc(T("Quoi de neuf"))}</h2>${pcChangelogHtml(r.show)}<p class="hint"><span style="color:#ff5e5b">♥</span> ${esc(T("PS5 Center reste gratuit. Si l'appli vous aide, vous pouvez soutenir son développement : Paramètres › Soutenir le projet."))}</p><div class="actions"><button class="primary" data-wn>${esc(T("Compris"))}</button><button class="secondary" data-wn>${esc(T("Fermer"))}</button></div></div>`;
  box.setAttribute("role", "dialog"); box.setAttribute("aria-modal", "true"); box.setAttribute("aria-label", T("Quoi de neuf"));
  document.body.appendChild(box);
  pcBidi(box);
  box.querySelectorAll("[data-wn]").forEach((b) => b.onclick = () => box.remove());  // comme la télé : Compris, ou Fermer
  box.cancel = () => box.remove();  // Échap ferme aussi
  const f = box.querySelector("[data-wn]");
  if (f) f.focus({ preventScroll: true });
}
// ---- 2/12 : l'écran de départ commun aux deux applis (la télé : app/src/window_kit.hpp, first_screen ; Backup Center :
// engine/web/app.js, firstOpen) ; en violet. Seulement si le moteur est né sans réglage (première installation) ; après une
// mise à jour, c'est « Quoi de neuf ». Ce qui est passé dans Backup Center n'est pas reposé (l'état est dans le moteur).
const PC_FIRST_ALL = ["welcome", "essentials", "sister", "phone"];
async function pcFirstMaybe() {
  if (PC.firstAsked) return;
  PC.firstAsked = true;
  let j;
  try { j = await api("/start/screen?app=PPSA99951&look=1"); } catch (e) { return; }  // moteur d'avant : rien
  if (!j || !j.open || !(j.left || []).length) return;
  PC.first = { data: j, list: j.left, i: 0, review: false, auto: true, hold: false };  // 2/12 (propriétaire) : activé par défaut, décochable
  pcFirstOpen();
}
function pcFirstReview() {
  PC.first = { data: {}, list: PC_FIRST_ALL.slice(), i: 0, review: true, auto: !!pcOpt("update_auto_install", false), hold: false };
  PC.view = "home"; PC.sheet = null; HUB.open = ""; HUB.view = ""; centerView();
  pcFirstOpen();
}
function pcFirstClose() { const b = document.getElementById("pc-first-box"); if (b) b.parentNode.removeChild(b); }
// Une étape qui mène ailleurs : la fenêtre attend (elle revient sur l'Accueil).
function pcFirstHold() { if (PC.first) PC.first.hold = true; pcFirstClose(); }
function pcFirstRows(f) {
  const id = f.list[f.i], rows = [];  // [pastille, titre, aide, bouton, sorte (0 bouton, 1 principal, 2 fait, 3 aucun), action]
  const settingsAt = (k) => { pcFirstHold(); PC.prevView = PC.view; PC.view = "settings"; PC.setSec = PC_SET_KEYS.indexOf(k); PC.sheet = null; HUB.open = ""; HUB.view = ""; centerView(); };
  if (id === "welcome") {
    const v = f.data.vaults || 0, n = f.data.fulls || 0;
    if ((v || n) && !f.review) rows.push(["↺", T("Reprendre mes réglages"), v ? T("Un coffre est sur cette console : NAS, nuages, appareils, plans et réglages reviennent.") : T("Une sauvegarde complète est sur cette console : toute la PS5 peut revenir, dans le bon ordre."), T("Reprendre"), 1,
      () => { if (v) settingsAt("vault"); else ask(T("Reprendre mes réglages"), `<p>${esc(T("La sauvegarde complète se remet en place dans Backup Center (Transferts › Sauvegarde complète), dans le bon ordre."))}</p>`, T("Fermer"), ""); }]);
    const l = (I18N.languages || []).find((x) => x.code === I18N.setting);
    rows.push(["Aa", T("Langue"), I18N.setting === "auto" || !l ? T("Automatique (%s)", langLabel(I18N.languages.find((x) => x.code === I18N.auto) || { name: "English" })) : langLabel(l), T("Changer"), 0, () => settingsAt("general")]);
  } else if (id === "essentials") {
    const found = (PC.consoles || []).filter((c) => !c.here).length;
    rows.push(["◆", T("Les PS5 trouvées sur le réseau"), found ? T("%d PS5 trouvée(s), %d jumelée(s)", found, found) : T("Aucune autre PS5 pour l'instant : allumées, elles apparaissent ici d'elles-mêmes."), T("Voir"), 0,
      () => { pcFirstHold(); PC.view = "consoles"; PC.sheet = null; centerView(); }]);
    rows.push(["♥", T("Ventilateurs et Santé"), T("La chaleur et les ventilateurs de chaque PS5, en direct, et un seuil de ventilation réglable."), T("Voir"), 0, () => { pcFirstHold(); pcGoView("h:health"); }]);
  } else if (id === "sister") {
    const bc = (PC.suite || {}).PPSA99950 || {}, has = !!bc.installed;
    rows.push(["B", has ? "Backup Center " + (bc.version || "") : T("Installer aussi Backup Center"), T("Vos parties gardées toutes seules, sur une clé, un NAS ou un nuage. La sauvegarde complète de la PS5."), has ? T("installé") : T("Installer"), has ? 2 : 1,
      () => pcSuiteOffer((PC.consoles || []).find((c) => c.here) || {})]);
    rows.push(["↻", T("Mettre à jour les deux applis toutes seules"), T("Jamais pendant une partie ni une copie."), f.auto ? T("Activé") : T("Désactivé"), 0, () => { f.auto = !f.auto; pcFirstOpen(); }]);
  } else {
    const h = location.hostname;
    rows.push(["@", T("Adresse de la page"), T("Backup Center : %s · PS5 Center : %s", `http://${h}:52370`, `http://${h}:52372`), "", 3, null]);
    rows.push(["#", T("Code à 6 chiffres"), T("La première fois, la page demande le code à 6 chiffres affiché à la télé. Les appareils associés le restent."), "", 3, null]);
  }
  return rows;
}
// Un écran passé (« Plus tard » compris) : noté dans le moteur pour les deux applis ; sa tuile reste dans Commencer.
// 3.2.60 : « Plus tard » (et Échap) ferme, comme ○ à la télé ; les écrans qui restent sont notés passés (« Revoir l'écran de
// départ » les remontre). La case de mise à jour des deux applis n'est écrite que si son écran est affiché.
async function pcFirstLater() {
  const f = PC.first;
  if (!f) return;
  if (f.list[f.i] === "sister") { try { const s = await post("/settings", { update_auto_install: !!f.auto }); pcOptions(s); } catch (e) { toast(e.message); } }
  if (!f.review) f.list.slice(f.i).forEach((id) => post("/start/screen", { app: "PPSA99951", seen: id }).catch(() => null));
  PC.first = null;
  pcFirstClose();
}
async function pcFirstNext() {
  const f = PC.first;
  if (!f) return;
  const id = f.list[f.i];
  if (id === "sister") { try { const s = await post("/settings", { update_auto_install: !!f.auto }); pcOptions(s); } catch (e) { toast(e.message); } }
  if (!f.review) post("/start/screen", { app: "PPSA99951", seen: id }).catch(() => null);
  if (++f.i >= f.list.length) { PC.first = null; pcFirstClose(); return; }
  pcFirstOpen();
}
function pcFirstOpen() {
  const f = PC.first;
  if (!f) return;
  f.hold = false;
  const id = f.list[f.i], last = f.i + 1 >= f.list.length, rows = pcFirstRows(f);
  const title = id === "welcome" ? T("Bienvenue dans %s", "PS5 Center") : id === "essentials" ? T("L'essentiel") : id === "sister" ? T("L'appli sœur") : T("Sur votre téléphone");
  const sub = id === "welcome" ? T("Toutes vos PS5 sur un écran.") : id === "essentials" ? T("Ce que PS5 Center montre dès aujourd'hui. Ce qui est passé reste dans la tuile « Commencer ».")
    : id === "sister" ? T("Deux applis distinctes, le même moteur : ce qui est réglé ici sert aux deux.") : T("La page s'ouvre dans un navigateur du même réseau, sans rien installer.");
  let box = document.getElementById("pc-first-box");
  if (!box) { box = document.createElement("div"); box.id = "pc-first-box"; box.className = "modal"; box.setAttribute("role", "dialog"); box.setAttribute("aria-modal", "true"); document.body.appendChild(box); }
  box.setAttribute("aria-label", title);
  const btn = (r, i) => r[4] === 3 || !r[3] ? "" : r[4] === 2 ? `<span class="first-done">✓ ${esc(r[3])}</span>` : `<button class="${r[4] === 1 ? "primary" : "secondary"} small" data-first-row="${i}">${esc(r[3])}</button>`;
  box.innerHTML = `<div class="dialog first pc-first"><div class="first-top"><h2>${esc(title)}</h2><span class="hint">${esc(T("%d sur %d", f.i + 1, f.list.length))}</span><span class="first-dots">${f.list.map((x, i) => `<i class="${i === f.i ? "on" : ""}"></i>`).join("")}</span></div>
    <p class="hint">${esc(sub)}</p><div class="first-rows">${rows.map((r, i) => `<div class="first-row"><span class="first-ic">${esc(r[0])}</span><div><b>${esc(r[1])}</b><small>${esc(r[2])}</small></div>${btn(r, i)}</div>`).join("")}</div>
    <div class="actions">${last ? `<button class="primary" data-first="next">${esc(T("Commencer"))}</button>` : `<button class="secondary" data-first="later">${esc(T("Plus tard"))}</button><button class="primary" data-first="next">${esc(T("Suivant"))}</button>`}</div></div>`;
  pcBidi(box);
  box.querySelectorAll("[data-first-row]").forEach((b) => b.onclick = () => { const r = rows[Number(b.dataset.firstRow)]; if (r && r[5]) r[5](); });
  box.querySelectorAll("[data-first]").forEach((b) => b.onclick = () => (b.dataset.first === "later" ? pcFirstLater() : pcFirstNext()));
  box.cancel = () => pcFirstLater();  // Échap : « Plus tard » ferme, comme ○ à la télé
  const fb = box.querySelector("[data-first-row], [data-first]");
  if (fb) fb.focus({ preventScroll: true });
}
async function pcLoadNames() {  // gardés par le moteur (réglage « center_console_names »)
  try { const s = await api("/settings"); PC.settingsAt = Date.now(); if (PC.seenVersion === undefined) PC.seenVersion = (s && s.center_seen_version) || ""; PC.welcomeSeen = !!(PC.welcomeSeen || (s && s.center_welcome_seen) || pcLocal("pc-welcome")); PC.names = (s && s.center_console_names) || {}; PC.groups = (s && s.center_console_groups) || { groups: [], members: {} }; pcOptions(s); } catch (e) {}
}

// Messages du moteur que PS5 Center peut afficher (refus de ses routes), pour les catalogues et la parité ; jamais appelée.
// eslint-disable-next-line no-unused-vars
function pcEngineTexts() { return [T("action manquante"), T("plan inconnu"), T("appli inconnue"), T("une partie est en cours : fermez le jeu d'abord"), T("automatisation inconnue"), T("choisissez au moins un droit"), T("choisissez une durée (0 : sans fin)"), T("trop d'invitations en cours : attendez qu'elles expirent"), T("liaison indisponible"), T("action inconnue"), T("mode repos désactivé : il peut planter une console débridée (redémarrer ou éteindre)"), T("une copie est en cours"), T("un envoi est en cours"), T("un redémarrage ou un arrêt est déjà demandé"), T("donnez un nom au plan"), T("automatisation inconnue (reboot, update_self, update_peers)"), T("choisissez quoi sauvegarder"), T("choisissez au moins un jour"), T("destination invalide"), T("jeu inconnu"), T("cet appareil n'est pas un ami"), T("appareil inconnu"), T("confirmation manquante"), T("numéro de jeu invalide"), T("le jeu est ouvert : fermez-le d'abord"), T("jeu introuvable sur cette PS5"), T("une désinstallation est déjà en cours"), T("PS5 inconnue ou pas jumelée"), T("adresse de cette PS5 introuvable"), T("une mise à jour d'une autre PS5 est déjà en cours"), T("Backup Center ne se désinstalle pas lui-même"), T("PS5 Center ne se désinstalle pas d'ici"), T("autre PS5 injoignable"), T("écrivez un message"), T("message trop long (80 caractères au plus)"), T("un message vient de partir : attendez 10 secondes"), T("lancer est coupé (Dépannage)"), T("nos applis ne se lancent pas d'ici"), T("un lancement est déjà en cours"), T("la console a refusé de lancer ce jeu"), T("jouer à distance est coupé (Dépannage)"), T("le code PIN a 8 chiffres"), T("choisissez un compte"), T("une association est déjà en cours"), T("compte introuvable sur cette PS5"), T("ce compte n'est pas activé : activez-le d'abord (PSN ou hors ligne)"), T("PS5 injoignable"), T("adresse de la PS5 inconnue"), T("association inconnue"), T("le disque de la console n'a pas pu l'écrire"), T("jouer dans la page est coupé (Dépannage)"), T("associez d'abord PS5 Center à cette PS5 (code PIN)"), T("le certificat n'a pas pu être fait"), T("le port du jeu dans la page est occupé"), T("choisissez : jouer ou regarder"), T("choisissez une durée"), T("5 invitations au plus : retirez-en une"), T("invitation inconnue"), T("un essai de session est déjà en cours"), T("demandez 15 ou 30 minutes"), T("une demande attend déjà un parent"), T("4 demandes par jour au plus"), T("demande inconnue ou déjà répondue"), T("période inconnue"), T("%s demande à jouer"), T("%s demande à regarder"), T("PS5 Center › Jouer à distance : Accepter ou Refuser"), T("c'est la page de l'hôte : fermez-la sur son appareil"), T("personne en attente : la page de jeu est fermée"), T("ce titre n'est pas rangé dans /data/homebrew sous son numéro : la Boutique ne peut pas le gérer"), T("déjà gérée par la Boutique"), T("la fermeture douce est coupée (Dépannage)"), T("onionHEN introuvable sur cette PS5"), T("copie de sûreté impossible : rien n'est changé"), T("le fichier d'onionHEN n'a pas pu être écrit"), T("%s est en cours pour ce jeu : attendre la fin, ou la mettre en pause et lancer ?"), T("la tâche n'a pas pu être mise en pause"), T("La copie de sa partie"), T("La copie du jeu"), T("La restauration"), T("Le déplacement du jeu"), T("L'opération sur l'image du jeu"), T("La copie de fichiers"), T("Une tâche")]; }

// ---- Paramètres : les mêmes que Backup Center (même moteur) ; changés ici, ils le sont aussi là-bas ----
// 2/12 (propriétaire : « la partie thème, je l'amènerai aussi dans PS5 Center ») : les vignettes de Backup Center (mêmes
// couleurs que ses palettes), avec l'accent violet de PS5 Center (la couleur « app » de chaque thème, comme la télé).
const PC_THEMES = [["nuit", "Nuit", "#0a1e3a", "#06101d", "#0f1f35", "#e8f1fb", "#a77bff"], ["oled", "Minuit OLED", "#000000", "#000000", "#0d0f15", "#eef1f6", "#a77bff"],
  ["playstation", "PlayStation", "#062a6e", "#020816", "#0c1f45", "#ffffff", "#a77bff"], ["aurore", "Aurore", "#1e1240", "#0a0818", "#1c1638", "#f0ecfc", "#c48cff"],
  ["foret", "Forêt", "#0e2a1e", "#06100c", "#12261e", "#e6f2e8", "#d6b46e"], ["sakura", "Sakura", "#34182e", "#140a12", "#301c2e", "#fcecf4", "#be96ff"],
  ["clair", "Clair", "#f6f9fd", "#dce6f2", "#ffffff", "#101c2e", "#6e46d2"], ["contraste", "Contraste élevé", "#000000", "#000000", "#0e0e0e", "#ffffff", "#c896ff"]];
// Une vignette (le dessin de Backup Center, engine/web/app.js themeSwatch, même feuille de style).
function pcThemeSwatch([id, n, top, bottom, panel, text, acc], cur) {
  return `<button class="theme-pick ${cur === id ? "active" : ""}" data-pc-theme="${id}"><span class="sw" style="background:linear-gradient(${top}, ${bottom})">
    <i style="left:10px;right:10px;top:10px;height:26px;background:${panel}"></i><i style="left:18px;top:19px;width:34%;height:8px;background:${text}"></i>
    <i style="left:10px;bottom:10px;width:46%;height:24px;border-radius:12px;background:${acc}"></i><i style="left:58%;bottom:13px;width:18px;height:18px;border-radius:9px;background:${acc}"></i>
  </span>${esc(id === "playstation" ? n : T(n))}</button>`;
}
async function pcLoadSettings() {
  try { PC.settings = await api("/settings"); } catch (e) { PC.settings = PC.settings || {}; toast(e.message); }
  try { const r = await fetch("/credits.json"); PC.credits = r.ok ? await r.json() : null; } catch (e) { PC.credits = null; }
  try { PC.suite = await api("/apps/suite"); PC.suiteAt = Date.now(); } catch (e) {}
  if (PC.news === undefined) { try { const r = await fetch("/center/nouveautes.json"); PC.news = r.ok ? await r.json() : null; } catch (e) { PC.news = null; } }
  try { await post("/update/check", { auto: true }); } catch (e) {}  // comme Backup Center : une recherche à l'entrée (si « automatiquement »)
}
// C26 : la configuration réunie (comme la télé et Backup Center) : Commencer, Switch, la liaison et Dépannage y entrent.
// E15 (C25) : rangées et nommées comme Backup Center (et comme la télé).
const PC_SET_SECTIONS = ["Commencer", "Notifications", "Général", "Sons", "Affichage", "Comportement", "Switch", "Coffre", "Réseau", "Mises à jour et démarrage", "Dépannage", "Soutenir le projet", "À propos"];
const PC_SET_KEYS = ["start", "notices", "general", "sounds", "display", "behavior", "switch", "vault", "network", "updates", "help", "support", "about"];
// Un choix entre deux valeurs (Affichage, Comportement, Mises à jour) : une liste, enregistrée tout de suite.
function pcPick(key, cur, opts) {
  return `<select data-pc-set="${esc(key)}">${opts.map(([v, l]) => `<option value="${esc(JSON.stringify(v))}" ${v === cur ? "selected" : ""}>${esc(l)}</option>`).join("")}</select>`;
}
function pcSettingsHtml() {
  const st = PC.settings || {}, sui = st.sound_ui !== false, mus = !!st.music, vol = Number.isFinite(st.volume) ? st.volume : 70;
  const langs = (typeof I18N !== "undefined" && I18N.languages) || [];
  const cur = st.language || "auto", theme = document.documentElement.dataset.theme || st.theme || "nuit";
  const sec = PC.setSec === undefined ? 2 : PC.setSec, key = PC_SET_KEYS[sec] || "general", yesNo = [[true, T("Oui")], [false, T("Non")]], shown = [[true, T("Affichées")], [false, T("Masquées")]];
  const row = (title, line, right) => `<div class="pc-row"><div><b>${esc(title)}</b>${line ? `<small>${esc(line)}</small>` : ""}</div><div class="pc-right">${right}</div></div>`;
  let body = "";
  if (key === "start") body = pcStartHtml();  // 2/12 : une carte par étape, puis l'ancien « Bienvenue », comme la télé et Backup Center
  else if (key === "switch" || key === "help") body = `<h3>${esc(key === "switch" ? T("SWITCH") : T("DÉPANNAGE"))}</h3>
      ${row(key === "switch" ? T("Ouvrir Switch") : T("Ouvrir Dépannage"), key === "switch" ? T("les Switch enregistrées, « Configurer pour jouer à distance », Akira") : T("vérifications, fonctions d'essai, rapport"), `<button class="secondary small" data-pc-set-hub="${key === "switch" ? "switch" : "help"}">${esc(T("Ouvrir"))}</button>`)}`;
  else if (key === "general") body = `<h3>${esc(T("LANGUE"))}</h3>
      <select id="pc-lang"><option value="auto" ${cur === "auto" ? "selected" : ""}>${esc(T("Automatique (%s)", langLabel(I18N.languages.find((x) => x.code === I18N.auto) || { name: "English" })))}</option>${langs.map((l) => `<option value="${esc(l.code)}" ${cur === l.code ? "selected" : ""}>${esc(l.name)}</option>`).join("")}</select>
      <h3>${esc(T("THÈME"))}</h3>
      <div class="themes">${PC_THEMES.map((x) => pcThemeSwatch(x, theme)).join("")}</div>`;
  else if (key === "sounds") body = `<h3>${esc(T("SONS"))}</h3>
      <div class="pc-row"><div><b>${esc(T("Sons de l'interface"))}</b><small>${esc(T("clics, déplacements, fin d'une tâche"))}</small></div><label class="pc-radio"><input type="checkbox" data-pc-snd="sound_ui" ${sui ? "checked" : ""}> ${esc(sui ? T("Activés") : T("Coupés"))}</label></div>
      <div class="pc-row"><div><b>${esc(T("Musique d'ambiance"))}</b><small>${esc(T("coupée par défaut, comme dans Backup Center"))}</small></div><label class="pc-radio"><input type="checkbox" data-pc-snd="music" ${mus ? "checked" : ""}> ${esc(mus ? T("Activée") : T("Coupée"))}</label></div>
      <div class="pc-row"><div><b>${esc(T("Volume"))}</b></div><label class="pc-radio"><input type="range" min="0" max="100" step="10" value="${vol}" data-pc-snd="volume"> ${vol} %</label></div>`;
  else if (key === "display") body = `<h3>${esc(T("AFFICHAGE"))}</h3>
      ${row(T("Onglet à l'ouverture"), "", pcPick("center_start_tab", pcOpt("center_start_tab", "consoles"), [["consoles", T("Accueil")], ["games", T("Jeux")]]))}
      ${row(T("Consoles éteintes"), T("sur la page Maison"), pcPick("center_show_offline", pcOpt("center_show_offline", true), shown))}
      ${row(T("Jaquettes dans les listes"), T("Jeux, Bibliothèque, Temps de jeu"), pcPick("center_covers", pcOpt("center_covers", true), shown))}
      ${row(T("Listes"), T("compactes : plus de lignes à l'écran"), pcPick("center_compact", pcOpt("center_compact", false), [[false, T("Normales")], [true, T("Compactes")]]))}
      ${row(T("Onglet Jeux"), T("grille de jaquettes ou liste"), pcPick("center_games_list", pcGamesList(), [[false, T("Grille")], [true, T("Liste")]]))}
      ${row(T("Vitrine"), T("l'heure et ce qui se joue, quand personne ne touche la manette"), pcPick("center_showcase", pcOpt("center_showcase", 3), [[0, T("Jamais")], [3, T("après %d min", 3)], [10, T("après %d min", 10)]]))}
      <p class="muted">${esc(T("La vitrine s'affiche sur la télé seulement."))}</p>
      ${pcOverlayRow()}${pcOnionRow()}
      <div class="pc-row"><div><b>${esc(T("Barre lumineuse"))}</b><small>${esc(T("La barre de la manette prend la couleur de PS5 Center tant que l'appli est ouverte, puis reprend la sienne."))}</small></div><div class="pc-right">${hubEssaiBtn("lightbar")}</div></div>`;  // 0.6.15 (essai)
  else if (key === "behavior") body = `<h3>${esc(T("COMPORTEMENT"))}</h3>
      ${row(T("Relire les consoles"), T("toutes les 60 s : moins d'appels sur le réseau"), pcPick("center_refresh", pcOpt("center_refresh", 15), [[15, T("Toutes les 15 s")], [60, T("Toutes les 60 s")]]))}
      ${row(T("Message à la fin d'une tâche"), T("une copie, une installation… de cette PS5"), pcPick("center_task_toast", pcOpt("center_task_toast", true), yesNo))}
      <p class="muted">${esc(T("Une confirmation est toujours demandée avant d'agir sur une console."))}</p>`;
  else if (key === "notices") {  // les règles des notifications (/notices), lues à l'ouverture de la rubrique
    const r = PC.noticeRules;
    if (!r) { if (!PC.noticeLoading) { PC.noticeLoading = true; api("/notices").then((j) => { PC.noticeRules = (j && j.rules) || {}; }).catch(() => { PC.noticeRules = {}; }).finally(() => { PC.noticeLoading = false; if (PC.view === "settings") centerDraw(); }); } body = `<h3>${esc(T("NOTIFICATIONS"))}</h3><p class="muted">${esc(T("Lecture…"))}</p>`; }
    else {
      const hours = (k, d) => `<select data-pc-nrule="${k}">${Array.from({ length: 24 }, (_, i) => `<option value="${i}" ${(r[k] ?? d) === i ? "selected" : ""}>${String(i).padStart(2, "0")} h</option>`).join("")}</select>`;
      const yn = (k, d) => `<select data-pc-nrule="${k}">${[[true, T("Oui")], [false, T("Non")]].map(([v, l]) => `<option value="${v}" ${(r[k] ?? d) === v ? "selected" : ""}>${esc(l)}</option>`).join("")}</select>`;
      body = `<h3>${esc(T("NOTIFICATIONS"))}</h3>
      ${row(T("Silencieux"), T("rien ne s'affiche à la télé ; tout reste dans l'historique"), yn("silent", false))}
      ${row(T("Heures calmes"), T("rien ne s'affiche entre ces deux heures"), yn("quiet", false))}
      ${row(T("Début"), "", hours("from", 22))}
      ${row(T("Fin"), "", hours("to", 8))}
      ${row(T("Alertes graves"), T("disque plein, tâche échouée, chaleur, sauvegarde incomplète"), `<select data-pc-nrule="grave"><option value="true" ${r.grave !== false ? "selected" : ""}>${esc(T("Toujours"))}</option><option value="false" ${r.grave === false ? "selected" : ""}>${esc(T("Comme les autres"))}</option></select>`)}
      ${row(T("Pendant une partie"), "", `<select data-pc-nrule="in_game"><option value="true" ${r.in_game !== false ? "selected" : ""}>${esc(T("Affichées"))}</option><option value="false" ${r.in_game === false ? "selected" : ""}>${esc(T("Masquées"))}</option></select>`)}
      ${row(T("Remettre les tuiles masquées"), T("Accueil : %d masquée(s) jusqu'au prochain changement", pcHidden().length), `<button class="secondary small" data-pc-unhide>${esc(T("Remettre"))}</button>`)}`;
    }
  }
  else if (key === "updates") {
    const apps = [["PPSA99951", "PS5 Center"], ["PPSA99950", "Backup Center"]].map(([tid, n]) => {
      const su = (PC.suite || {})[tid] || {}, v = pcNewer(tid);
      return `<div class="pc-row"><div><b>${esc(n)}</b><small>${esc(!su.installed ? T("pas installé") : v ? T("%s · %s disponible", su.version || "", v) : su.version || "")}</small></div>
        <div class="pc-right"><span class="pill ${v ? "warn" : su.installed ? "ok" : ""}">${esc(v ? T("à mettre à jour") : su.installed ? T("à jour") : T("pas installé"))}</span>${v ? `<button class="secondary small" data-pc-act="app-update:${tid}" data-id="">${esc(T("Mettre à jour"))}</button>` : ""}</div></div>`;
    }).join("");
    const nv = ((PC.news || {}).versions || [])[0], lang = (typeof I18N !== "undefined" && I18N.code) || "fr";
    const notes = nv ? (nv.notes[lang] || nv.notes.fr || []) : [];
    body = `<h3>${esc(T("MISES À JOUR ET DÉMARRAGE"))}</h3>${apps}
      <p><button class="secondary" data-pc-upcheck>${esc(T("Rechercher des mises à jour"))}</button></p>
      ${row(T("Rechercher automatiquement"), "", pcPick("update_auto_check", st.update_auto_check !== false, yesNo))}
      ${row(T("Installer automatiquement"), T("jamais pendant une partie ni une copie"), pcPick("update_auto_install", !!st.update_auto_install, yesNo))}
      <h3>${esc(T("NOUVEAUTÉS"))}${nv ? " · " + esc(T("Version %s", nv.version)) : ""}</h3>
      ${PC.news === undefined ? `<p class="muted">${esc(T("Lecture…"))}</p>` : `<ul class="pc-news">${notes.map((p) => `<li>${p.title ? `<b>${esc(p.title)}</b> ` : ""}${esc(p.text)}</li>`).join("")}</ul>`}`;
  } else if (key === "network") {
    const ports = (PC.netTest && PC.netTest.ports || []).map((p) => {
      const what = { web: T("Page web et liaison"), center: "PS5 Center", discovery: T("Découverte"), wan: T("PS5 à distance") }[p.what] || "BitTorrent";
      const v = p.state === "open" ? T("répond") : p.state === "closed" ? T("ne répond pas") : T("désactivée");
      return `<div class="pc-row"><div><b>${esc(what)}</b><small>${esc(p.proto + " " + p.port)}</small></div><span class="pill ${p.state === "open" ? "ok" : p.state === "closed" ? "bad" : ""}">${esc(v)}</span></div>`;
    }).join("");
    body = `<h3>${esc(T("RÉSEAU"))}</h3>
      <p class="muted">${esc(T("Page web et liaison · TCP 52370 — PS5 Center · TCP 52372 — Découverte · UDP 52371"))}</p>
      <p><button class="secondary" data-pc-nettest>${esc(T("Tester les ports"))}</button></p>${ports}
      ${PC.netTest && PC.netTest.address ? `<p class="muted">${esc(T("Adresse de cette PS5 : %s", PC.netTest.address))}</p>` : ""}
      ${pcTailscaleHelp()}`;
  } else if (key === "vault") body = vaultView();
  else if (key === "support") {  // E5 (C25) : comme Backup Center › Soutenir le projet (/api/v2/support, lu une fois)
    if (!PC.support && !PC.supportLoading) { PC.supportLoading = true; api("/support").then((j) => { PC.support = j || {}; }).catch(() => { PC.support = {}; }).finally(() => { PC.supportLoading = false; if (PC.view === "settings") centerDraw(); }); }
    const sp = PC.support || {}, links = (sp.links || []).map((l) => `<li><b>${esc(T(l.name || ""))}</b> · ${esc(T(l.detail || ""))}${l.active && l.url ? ` · <a href="${esc(l.url)}" target="_blank" rel="noopener">${esc(l.url)}</a>` : ` · ${esc(T("bientôt"))}`}</li>`).join("");
    const coins = (sp.crypto || []).map((c) => `<li><b>${esc(c.coin || "")}</b> · <span class="pc-warn">${esc(c.network || "")}</span><br><code>${esc(c.address || "")}</code></li>`).join("");
    body = `<h3>${esc(T("SOUTENIR LE PROJET"))}</h3><p class="pc-big">${esc(T("Merci d'utiliser PS5 Center"))}</p>
      <p class="muted">${esc(T("L'appli est gratuite et le restera : rien n'est bloqué, tout le monde a les mêmes fonctions et les mêmes mises à jour. Elle est faite par un développeur indépendant, sur son temps libre et ses propres consoles. Si elle a déjà sauvé une de vos parties, un petit coup de pouce aide à payer les consoles de test, les disques et les outils. Merci, vraiment."))}</p>
      ${PC.support ? `<ul>${links}${coins}</ul>${coins ? `<p class="pc-warn">${esc(T("Crypto : envoyez uniquement sur le réseau indiqué sous chaque code, sinon l'envoi est perdu."))}</p>` : ""}${links || coins ? "" : `<p class="muted">${esc(T("Bientôt."))}</p>`}` : `<p class="muted">${esc(T("Lecture…"))}</p>`}`;
  }
  else {
    const credits = ((PC.credits && PC.credits.used) || []).map((c) => `<li><b>${esc(c.name)}</b> · ${esc(c.license || "")}${c.author ? " · " + esc(c.author) : ""}</li>`).join("");
    body = `<h3>${esc(T("À PROPOS"))}</h3>
      <p class="pc-big">${esc(T("PS5 Center %s", PC.centerVersion || ""))}</p><p class="muted">${esc(T("Moteur %s", PC.version || ""))}</p><p class="muted">${esc(T("Licence : %s", "AGPL-3.0-or-later"))}</p>
      <h3>${esc(T("CRÉDITS"))}</h3><ul class="pc-credits">${credits || `<li class="muted">${esc(T("Lecture…"))}</li>`}</ul>`;
  }
  return `<p><button class="secondary small" data-pc-back-settings>‹ ${esc(T("Retour"))}</button></p>
    <h2 class="pc-h">${esc(T("Paramètres"))} <small>${esc(T("Langue, thème, liaison et le reste."))}</small></h2>
    <div class="pills pc-views">${PC_SET_SECTIONS.map((n, i) => i === 1 || i === 3 ? "" : `<button data-pc-sec="${i}" class="${sec === i || (i === 2 && (sec === 1 || sec === 3)) ? "active" : ""}">${esc(T(n))}</button>`).join("")}</div>
    ${sec >= 1 && sec <= 3 ? `<div class="pills pc-subviews">${[2, 3, 1].map((i) =>  /* 3.2.63 : Général, Sons, Notifications */ `<button data-pc-sec="${i}" class="${sec === i ? "active" : ""}">${esc(T(PC_SET_SECTIONS[i]))}</button>`).join("")}</div>` : ""}
    <div class="pc-setbody">${body}</div>`;  // 29/11 : Notifications et Sons réunies (comme la télé et Backup Center)
}
// eslint-disable-next-line no-unused-vars
function pcSettingsTexts() { return [T("Nuit"), T("Minuit OLED"), T("Aurore"), T("Forêt"), T("Sakura"), T("Clair"), T("Contraste élevé"), T("GÉNÉRAL"), T("Général"), T("Sons"), T("Affichage"), T("Comportement"), T("Notifications"), T("Mises à jour et démarrage"), T("Réseau"), T("Commencer"), T("Switch"), T("Dépannage"), T("Coffre"), T("COFFRE"), T("Soutenir le projet"), T("À propos")]; }

// Mémoire de ce navigateur (secours tant que le moteur ne garde pas « center_welcome_seen ») ; jamais obligatoire.
function pcLocal(k, v) { try { if (v === undefined) return localStorage.getItem(k); localStorage.setItem(k, v); } catch (e) {} return null; }
// Cette PS5 n'a pas l'appli Backup Center (PS5 Center seul).
function pcNoBc() { const me = (PC.consoles || []).find((c) => c.here); return !!me && me.bcApp === ""; }
// 2/12 (propriétaire : « reprendre la façon de Backup Center ») : Paramètres › Commencer, une carte par étape (✓ ou •, titre,
// état, pourquoi, Voir), puis ce que disait l'ancienne page « Bienvenue », en entier (adresse et code du téléphone compris).
function pcStartHtml() {
  const st = pcStartList(), done = st.filter((x) => x[1]).length, off = pcOpt("center_start_off", false), a = location.hostname;
  const step = ([n, d], i) => `<div class="pc-row pc-step"><div><b><span class="${d ? "pc-ok" : "pc-accent"}">${d ? "✓" : "•"}</span> ${esc(T(n))}</b><small class="${d ? "pc-ok" : "pc-warn"}">${esc(d ? T("fait") : T("à faire"))}</small><small>${esc(pcStartWhy(i))}</small></div><div class="pc-right"><button class="secondary small" data-pc-step="s${i}">${esc(T("Voir"))}</button></div></div>`;
  const info = [[T("Toutes vos PS5, réunies"), T("Leur état, leurs jeux, leurs mises à jour et ce qui tourne, sur une seule page. Les sauvegardes restent dans Backup Center."), "maison"],
    [T("Aussi sur votre téléphone"), T("PS5 Center : http://%s:52372 · Backup Center : http://%s:52370. La première fois, entrez le code à 6 chiffres affiché à la télé : PS5 Center › Paramètres › Réseau.", a, a), "s1"],
    [T("Amis et automatisations"), T("L'onglet Amis donne des droits limités à la console d'un ami, jusqu'à une date. Dans la fiche de cette PS5, Automatisations : les tâches de la nuit, désactivées tant que vous ne les activez pas."), "s3"]];
  return `<h3>${esc(T("COMMENCER"))}</h3><p class="muted">${esc(T("%d étapes sur %d", done, st.length) + " · " + T("Chaque étape ouvre son écran. Rien n'est fait sans vous."))}</p>
    <h3 class="pc-caps">${esc(T("Les étapes"))}</h3>${st.map(step).join("")}
    <h3 class="pc-caps">${esc(T("Bienvenue dans PS5 Center"))}</h3>${info.map(([ti, bo, go]) => `<div class="pc-row"><div><b>${esc(ti)}</b><small>${esc(bo)}</small></div><div class="pc-right"><button class="secondary small" data-pc-step="${go}">${esc(T("Voir"))}</button></div></div>`).join("")}
    <div class="pc-row"><div><b>${esc(off ? T("Remettre la carte sur l'Accueil") : T("Ne plus afficher sur l'Accueil"))}</b></div><div class="pc-right"><button class="secondary small" data-pc-step="${off ? "on" : "off"}">${esc(T("Changer"))}</button></div></div>
    <div class="pc-row"><div><b>${esc(T("Revoir l'écran de départ"))}</b><small>${esc(T("Les quatre écrans du premier lancement : langue, l'essentiel, l'appli sœur, le téléphone."))}</small></div><div class="pc-right"><button class="secondary small" data-pc-step="first">${esc(T("Voir"))}</button></div></div>`;
}

// ---- Groupes de consoles (réglage « center_console_groups », nettoyé par le moteur : on relit ce qu'il a gardé) ----
const PC_GROUP_NAMES = ["Maison", "Chez mes parents", "Chez un ami", "Bureau", "Résidence secondaire", "Salle de jeux"];
// eslint-disable-next-line no-unused-vars
function pcGroupTexts() { return [T("Maison"), T("Chez mes parents"), T("Chez un ami"), T("Bureau"), T("Résidence secondaire"), T("Salle de jeux")]; }
// Les groupes dans l'ordre, avec leurs consoles ; un seul ensemble sans nom s'il n'y a aucun groupe (l'écran d'avant).
function pcGroupViews(list) {
  const g = PC.groups || { groups: [], members: {} }, mem = g.members || {}, out = [], placed = new Set();
  if (!(g.groups || []).length) return [{ id: "", name: "", items: list }];
  (g.groups || []).forEach((x) => { const items = list.filter((c) => c.key && mem[c.key] === x.id); items.forEach((c) => placed.add(c)); if (items.length) out.push({ id: x.id, name: x.name, items }); });
  const rest = list.filter((c) => !placed.has(c));
  if (rest.length) out.push({ id: "~", name: T("Sans groupe"), items: rest });
  if (out.length === 1 && out[0].id === "~") return [{ id: "", name: "", items: list }];
  return out;
}
async function pcSaveGroups(next) {
  try { await post("/settings", { center_console_groups: next }); toast(T("Enregistré")); } catch (e) { toast(e.message); }
  await pcLoadNames(); PC.gfilter = 0; centerDraw();
}
// Ranger une console : un groupe existant, un nouveau (nom libre), ou aucun ; un groupe vide disparaît.
async function pcChooseGroup(c) {
  const g = PC.groups || { groups: [], members: {} }, mine = (g.members || {})[c.key] || "";
  const opts = (g.groups || []).map((x) => `<option value="${esc(x.id)}" ${x.id === mine ? "selected" : ""}>${esc(x.name)}</option>`).join("");
  const sugg = PC_GROUP_NAMES.map((n) => `<option value="${esc(T(n))}">`).join("");
  const html = `<p class="muted">${esc(T("Range les cartes par lieu, ici et sur le web ; rien ne change sur la console."))}</p>
    <select id="pc-grp">${opts}<option value="+" ${!opts ? "selected" : ""}>${esc(T("Nouveau groupe…"))}</option><option value="" ${!mine && opts ? "selected" : ""}>${esc(T("Aucun groupe"))}</option></select>
    <input id="pc-grp-name" maxlength="24" list="pc-grp-sugg" placeholder="${esc(T("Nom du groupe"))}"><datalist id="pc-grp-sugg">${sugg}</datalist>`;
  if (!(await ask(T("Groupe de %s", pcName(c)), html, T("Enregistrer"), T("Annuler")))) return;
  let gid = ($("#pc-grp") || {}).value || "";
  const groups = (g.groups || []).slice(), members = { ...(g.members || {}) };
  if (gid === "+") {
    const name = (($("#pc-grp-name") || {}).value || "").trim();
    if (!name) { toast(T("Donnez un nom au groupe.")); return; }
    const next = 1 + Math.max(0, ...groups.map((x) => (/^g\d+$/.test(x.id) ? Number(x.id.slice(1)) : 0)));
    gid = "g" + next; groups.push({ id: gid, name });
  }
  delete members[c.key];
  if (gid) members[c.key] = gid;
  const used = new Set(Object.values(members));
  await pcSaveGroups({ groups: groups.filter((x) => used.has(x.id)), members });
}
// Gérer les groupes : renommer, changer l'ordre, supprimer (ses consoles passent « Sans groupe »).
async function pcManageGroups() {
  const g = PC.groups || { groups: [], members: {} };
  const rows = (g.groups || []).map((x, i) => `<div class="pc-grp-row"><input data-gn="${i}" maxlength="24" value="${esc(x.name)}"><input type="number" data-go="${i}" min="1" max="${g.groups.length}" value="${i + 1}" aria-label="${esc(T("Ordre"))}">
    <label class="pc-radio"><input type="checkbox" data-gd="${i}"> ${esc(T("Supprimer"))}</label></div>`).join("");
  if (!(await ask(T("Gérer les groupes"), `<p class="muted">${esc(T("Un groupe supprimé ne supprime aucune console : elles passent « Sans groupe »."))}</p>${rows}`, T("Enregistrer"), T("Annuler")))) return;
  const keep = [];
  (g.groups || []).forEach((x, i) => {
    if (($(`[data-gd="${i}"]`) || {}).checked) return;
    const name = (($(`[data-gn="${i}"]`) || {}).value || "").trim() || x.name;
    keep.push({ id: x.id, name, o: Number(($(`[data-go="${i}"]`) || {}).value || i + 1) });
  });
  keep.sort((a, b) => a.o - b.o);
  const ids = new Set(keep.map((x) => x.id)), members = {};
  Object.entries(g.members || {}).forEach(([k, v]) => { if (ids.has(v)) members[k] = v; });
  await pcSaveGroups({ groups: keep.map(({ id, name }) => ({ id, name })), members });
}
function pcLine(c) {
  const l = [];
  if (c.firmware) l.push(T("Système %s", c.firmware));
  if (c.here) l.push(T("cette PS5"));
  if ((c.here || c.online) && c.started > 0) {  // le démarrage de son moteur : à peu près celui de la console
    const d = Math.max(0, Date.now() / 1000 - c.started);
    l.push(T("allumée depuis environ %s", d >= 2 * 86400 ? T("%d j", Math.floor(d / 86400)) : pcMin(Math.floor(d / 60))));
  }
  if (c.here) return l.join(" · ");
  if (!c.online) l.push(T("vue %s", pcAgo(c.last_seen)));
  else { l.push(c.remote ? T("par Internet") : T("réseau local")); if (c.link && c.link.level >= 0) l.push(PC_LINK()[c.link.level], T("%d ms", c.link.median)); else if (c.rtt_ms >= 0) l.push(T("%d ms", c.rtt_ms)); }
  return l.join(" · ");
}
const pcInternal = (places) => (places || []).find((p) => p.type === "internal") || null;
// C29c : la liaison avec une autre PS5 en quatre niveaux (Excellent ≤ 20 ms, Bon ≤ 40, Jouable ≤ 80, Faible) : médiane des
// 5 derniers temps de réponse ; un autre niveau seulement après 3 lectures d'affilée (comme la télé, center_model.hpp).
const PC_LINK = () => [T("Excellent"), T("Bon"), T("Jouable"), T("Faible")];
const PC_LINK_HINT = () => [T("comme sur place"), T("tous les jeux"), T("jeux d'aventure, pas de compétition"), T("la partie peut saccader")];
const pcLinkLevel = (ms) => (ms < 0 ? -1 : ms <= 20 ? 0 : ms <= 40 ? 1 : ms <= 80 ? 2 : 3);
function pcLinkAdd(q, ms) {
  if (ms < 0) return { hist: [], level: -1, median: -1, lo: -1, hi: -1, pending: -1, streak: 0 };
  q = q && q.hist ? { ...q, hist: q.hist.slice() } : { hist: [], level: -1, pending: -1, streak: 0 };
  q.hist.push(ms); if (q.hist.length > 5) q.hist.shift();
  const v = q.hist.slice().sort((a, b) => a - b);
  q.median = v[Math.floor(v.length / 2)]; q.lo = v[0]; q.hi = v[v.length - 1];
  const want = pcLinkLevel(q.median);
  if (q.level < 0 || want === q.level) { q.level = want; q.pending = -1; q.streak = 0; return q; }
  if (want === q.pending) q.streak++; else { q.pending = want; q.streak = 1; }
  if (q.streak >= 3) { q.level = want; q.pending = -1; q.streak = 0; }
  return q;
}
// Applis de la suite installées (/status « suite », moteur récent) : null si le moteur ne le dit pas.
const pcSuite = (st) => (st && st.suite && typeof st.suite === "object" ? (st.suite.PPSA99951 || "") : null);
const pcBcApp = (st) => (st && st.suite && typeof st.suite === "object" ? (st.suite.PPSA99950 || "") : null);  // l'appli Backup Center
const pcFg = (fg) => (fg && fg.open && fg.title_id ? { tid: fg.title_id, title: fg.title || fg.title_id, game: !!fg.game } : null);

// Lot 77 : « Message à la fin d'une tâche » (Paramètres › Comportement) : une tâche de cette PS5 qui vient de finir.
// Le premier relevé ne fait aucun message.
async function pcTaskNotes() {
  let r;
  try { r = await api("/tasks"); } catch (e) { return; }
  const seen = PC.tasksSeen || (PC.tasksSeen = new Set()), first = !PC.tasksPrimed;
  for (const x of (r.tasks || r || [])) {
    if ((x.state !== "done" && x.state !== "failed") || !x.id || seen.has(x.id)) continue;
    seen.add(x.id);
    if (!first) toast(x.state === "done" ? T("Terminé : %s", x.title || "") : T("Échec : %s", x.title || ""));
  }
  PC.tasksPrimed = true;
}
// 0.3 « Maison » : le joueur et le début de la partie (session ouverte du jeu au premier plan), comme la télé.
async function pcPlayer(c, get) {
  if (!c.fg || !c.fg.game || !/^[A-Za-z0-9]{1,16}$/.test(c.fg.tid)) return;
  const ss = await get(`title=${c.fg.tid}&limit=1`);
  if (!ss) return;
  const o = (ss.sessions || []).find((x) => x.open);
  c.player = o ? o.account || "" : ""; c.since = o ? o.start || 0 : 0;
}
// La santé de chaque PS5 allumée, toutes les 5 s, seulement Maison à l'écran et page visible (capteurs : Dépannage).
async function pcVitals() {
  for (const c of (PC.consoles || []).filter((x) => x.online)) {
    const q = (w) => api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=${w}`).catch(() => null);
    const h = c.here ? await api("/health").catch(() => null) : await q("health");
    if (!h) continue;
    const v = { sensors: !!h.sensors, cpu: h.cpu_temp || 0, soc: h.soc_temp || 0, mhz: h.cpu_mhz || 0, mem: -1, watts: -1 };
    if (c.here) v.mem = PC.freeMb;
    else if (v.sensors) { const st = await q("status"); v.mem = st && st.memory && st.memory.flexible_free_mb >= 0 ? st.memory.flexible_free_mb : -1; }
    c.vit = v;
  }
}
function pcVitalsTick() {
  clearTimeout(PC.vitTimer);
  if (state.tab !== "center" || PC.view !== "consoles" || PC.sheet !== null || PC.sess) return;
  PC.vitTimer = setTimeout(async () => {
    if (state.tab === "center" && PC.view === "consoles" && PC.sheet === null && document.visibilityState === "visible" && PC.consoles) {
      await pcVitals();
      if (state.tab === "center" && PC.view === "consoles" && PC.sheet === null && !document.querySelector(".modal")) centerDraw();
    }
    pcVitalsTick();
  }, 5000);
}
const pcDeg = (c) => (c > 0 ? `${c} °C` : "—");
function pcVitalsText(c) {  // seulement ce qui est connu : une valeur inconnue disparaît
  const v = c.vit;
  if (!v) return T("Santé : lecture…");
  if (!v.sensors) return T("Santé : capteurs en essai, désactivés");
  const l = [];
  if (v.cpu > 0) l.push(T("CPU %s", pcDeg(v.cpu)));
  if (v.soc > 0) l.push(T("SoC %s", pcDeg(v.soc)));
  if (v.mhz > 0) l.push(T("%d MHz", v.mhz));
  if (v.mem >= 0) l.push(T("mém. libre %s", pcSize(v.mem * 1048576)));
  if (v.watts >= 0) l.push(`${v.watts} W`);
  return l.join(" · ");
}
// Message vers une télé (mes PS5 seulement) : raccourcis ou texte libre (80 caractères), 1 envoi par 10 s.
async function pcMessage(only) {
  const on = (PC.consoles || []).filter((c) => c.online);
  if (!on.length) { toast(T("Aucune PS5 allumée")); return; }
  const others = on.filter((c) => !c.here);
  const pre = (c) => (only !== undefined ? (c.here ? "" : c.id) === only : others.length ? !c.here : true);
  const boxes = on.map((c) => `<p><label class="pc-radio"><input type="checkbox" data-pc-to="${esc(c.here ? "" : c.id)}" ${pre(c) ? "checked" : ""}> ${esc(c.here ? T("%s (cette PS5)", pcName(c)) : pcName(c))}</label></p>`).join("");
  const short = [T("À table !"), T("Encore 10 minutes"), T("On éteint bientôt")];
  const html = `<p class="muted">${esc(T("Il s'affiche en notification du système, même en jeu ; les règles « Silencieux » de la PS5 qui le reçoit s'appliquent."))}</p>${boxes}
    <input id="pc-msg" maxlength="80" placeholder="${esc(T("Votre message (80 caractères au plus)"))}">`;
  const v = await pcChoose(T("Message"), html, [...short.map((s, i) => [`s${i}`, s, i ? "secondary" : "primary"]), ["send", T("Envoyer")], ["no", T("Annuler")]], "no", "no");
  if (!v || v === "no") return;
  const ids = $$("[data-pc-to]").filter((b) => b.checked).map((b) => b.dataset.pcTo);
  const text = v === "send" ? (($("#pc-msg") || {}).value || "").trim() : short[Number(v.slice(1))];
  if (!text) { toast(T("écrivez un message")); return; }
  if (!ids.length) { toast(T("Choisissez au moins une PS5.")); return; }
  if (PC.msgAt && Date.now() - PC.msgAt < 10000) { toast(T("Un message vient de partir : attendez 10 secondes")); return; }
  PC.msgAt = Date.now();
  let sent = 0, err = "";
  for (const id of ids) {
    try { await post(id ? "/link/notify" : "/notify", id ? { instance: id, text } : { text }); sent++; } catch (e) { if (!err) err = e.message; }
  }
  toast(sent ? (err ? T("Envoyé à %d PS5 · %s", sent, err) : T("Envoyé à %d PS5", sent)) : err);
}
async function pcLoad() {
  if (PC.busy) return;
  PC.busy = true;
  try {
    const st = await api("/status");
    PC.api = st.api || 0;
    if (pcOpt("center_task_toast", true) !== false && st.revision !== PC.taskRev && Date.now() - (PC.taskAt || 0) > 15000) { PC.taskAt = Date.now(); PC.taskRev = st.revision; pcTaskNotes(); }
    PC.centerVersion = (st.suite || {}).PPSA99951 || PC.centerVersion || "";  // Paramètres › À propos
    PC.maint = !!st.maintenance;  // le moteur fait les automatisations ; sinon l'écran attend le moteur (rien n'est envoyé)
    if (PC.api < PC_NEED_API) { PC.busy = false; PC.at = Date.now(); return; }  // moteur trop ancien : rien d'autre
    // Comme la télé : ce qui change vite (au premier plan, PS5 qui répondent) à chaque relevé ; ce qui change lentement
    // (espace libre, système et versions des autres PS5, mises à jour poussées) une fois par minute, sauf envoi en cours.
    const full = !PC.fullAt || Date.now() - PC.fullAt > 60000, old = new Map((PC.consoles || []).map((c) => [c.id, c]));
    if (full) PC.fullAt = Date.now();
    const places = full ? await api("/places").catch(() => []) : null, fg = await api("/app/foreground").catch(() => null), peers = await api("/link/peers").catch(() => []);
    PC.ingame = await api("/ingame").catch(() => null);  // C39b : la bande « En jeu » en haut de la page (une lecture par relevé)
    const sto = full ? await api("/storage").catch(() => null) : null;  // tous les disques (interne, USB, étendu, M.2), une fois par minute
    PC.version = st.version || "";
    if (!PC.namesAt) { PC.namesAt = 1; await pcLoadNames(); }
    await pcLoadFriends(false);  // « À faire » : l'accès d'un ami qui se termine (une fois par minute, à la suite)
    await pcLoadOffers(PC.view === "friends");  // la file « À accepter » (sa fenêtre s'ouvre une fois les consoles relevées)
    if (!PC.suiteAt || Date.now() - PC.suiteAt > 60000) { try { PC.suite = await api("/apps/suite"); PC.suiteAt = Date.now(); } catch (e) {} }  // nos applis ici : version plus récente trouvée ?
    if (!PC.whatsNewDone) setTimeout(pcWhatsNewMaybe, 0);  // 1/12 : « PS5 Center X est installé », une fois (hors du relevé)
    if (!PC.firstAsked) setTimeout(pcFirstMaybe, 0);  // 2/12 : l'écran de départ commun (première installation seulement)
    PC.freeMb = st.memory && st.memory.flexible_free_mb >= 0 ? st.memory.flexible_free_mb : -1;
    const was0 = old.get("") || {};
    const me = { player: was0.player || "", since: was0.since || 0, vit: was0.vit || null, id: "", key: st.link_id || "", here: true, online: true, rulesRefused: st.rules_refused || 0, started: st.started_at || 0, fullAt: st.full_at || 0, name: st.name || "", firmware: st.firmware || "", bc: PC.version, pc: pcSuite(st), bcApp: pcBcApp(st), space: places ? pcInternal(places) : (old.get("") || {}).space || null, disks: Array.isArray(sto) ? sto : (old.get("") || {}).disks || null, fgKnown: !!fg, fg: pcFg(fg), rtt_ms: -1 };
    await pcPlayer(me, (q) => api(`/playtime/sessions?${q}`).catch(() => null));
    const list = [me];
    for (const p of (peers || []).filter((x) => x.paired && x.scope !== "friend")) {  // la PS5 d'un ami : dans Amis, pas dans mes consoles
      const c = { id: p.instance, key: p.instance, here: false, online: !!p.online, name: p.name, remote: !!p.remote, rtt_ms: p.rtt_ms >= 0 ? p.rtt_ms : -1, last_seen: p.last_seen || 0,
        bc: p.installed || p.version || "", pc: null, bcApp: null, firmware: "", space: null, fg: null };
      list.push(c);
      const w0 = old.get(c.id);
      c.link = c.online ? pcLinkAdd(w0 && w0.link, c.rtt_ms) : null;  // C29c : une lecture de plus
      if (w0) { c.player = w0.player || ""; c.since = w0.since || 0; c.vit = c.online ? w0.vit || null : null; c.last = w0.fg && w0.fg.game ? w0.fg : w0.last || null; }  // éteinte : sa dernière partie
      if (!c.online) continue;
      const q = (w) => api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=${w}`).catch(() => null);
      const was = old.get(c.id);
      const slow = full || !was || !was.online;  // une PS5 qui revient : tout de suite
      const pst = slow ? await q("status") : null, ppl = slow ? await q("places") : null, pfg = await q("foreground");
      if (pst) { c.started = pst.started_at || 0; c.fullAt = pst.full_at || 0; c.rulesRefused = pst.rules_refused || 0; c.firmware = pst.firmware || ""; if (pst.version) c.bc = pst.version; c.pc = pcSuite(pst); c.bcApp = pcBcApp(pst); }
      else if (was && !slow) { c.started = was.started; c.fullAt = was.fullAt; c.rulesRefused = was.rulesRefused; c.firmware = was.firmware; c.bc = was.bc; c.pc = was.pc; c.bcApp = was.bcApp; }
      c.space = ppl ? pcInternal(ppl) : was && !slow ? was.space : null;
      const psto = slow ? await q("storage") : null;  // moteur plus ancien : rien (seulement l'interne)
      c.disks = Array.isArray(psto) ? psto : was && !slow ? was.disks : null;
      c.fg = pcFg(pfg); c.fgKnown = !!pfg;
      await pcPlayer(c, (qq) => q(`sessions&${qq}`));
    }
    PC.consoles = list;
    setTimeout(pcIncomingCheck, 0);  // une proposition d'ami arrivée : sa fenêtre (place libre ici connue)
    if (full || PC.view === "updates" || (PC.push.state && !PC.push.finished)) PC.push = await api("/update/push").catch(() => ({})) || {};
  } catch (e) { toast(e.message); }
  PC.busy = false;
  PC.at = Date.now();
}
// « Où est ce jeu ? » : les jeux de chaque PS5 qui répond, réunis par Title ID (comme la télé).
async function pcLoadGames() {
  if (!PC.consoles) await pcLoad();
  const by = new Map(), has = new Set(), missing = [];  // les PS5 allumées qui n'ont pas répondu
  for (const [i, c] of (PC.consoles || []).entries()) {
    if (!c.online) continue;
    const items = await (c.here ? api("/items") : api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=items`)).catch(() => null);
    if (!items) missing.push(pcName(c));
    for (const it of items || []) {
      if (it.title_id && !String(it.key || "").startsWith("save:")) has.add(i + "|" + it.title_id);  // jeux et applis (déploiement)
      const app = it.kind === "app";  // lot 81 : les applis aussi (vue « Applications »)
      if (!app && !String(it.kind || "").startsWith("game")) continue;
      const key = (app ? "app:" : "") + (it.title_id || it.title);
      if (!key) continue;
      const bytes = (it.components || []).filter((x) => x.part !== "save").reduce((a, x) => a + (x.bytes || 0), 0);
      const save = (it.components || []).filter((x) => x.part === "save").reduce((a, x) => a + (x.bytes || 0), 0);  // ses parties (envoi à un ami)
      const g = by.get(key) || { title: it.title, tid: it.title_id || "", where: [], app };
      const w0 = g.where.find((w) => w.i === i);
      if (!w0) g.where.push({ i, bytes, save, key: c.here ? it.key : "", ver: "", dlc: -1, item: it.key || "", store: bytes ? it.storage || "" : "" });
      else { if (save && !w0.save) { w0.save = save; w0.item = it.key || ""; } if (bytes && !w0.store) w0.store = it.storage || ""; }
      by.set(key, g);
    }
    // Version et DLC de chaque jeu sur cette PS5 : lus avec les jeux, jamais en boucle (moteur plus ancien : rien)
    const dl = await (c.here ? api("/dlc/list") : api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=dlc`)).catch(() => null);
    if (dl && typeof dl === "object") {
      const count = new Map();
      for (const x of dl.games || []) for (const p of x.parts || []) if (p.part === "dlc") count.set(x.title_id, (count.get(x.title_id) || 0) + 1);
      for (const g of by.values()) for (const w of g.where) if (w.i === i) { w.ver = (dl.versions || {})[g.tid] || ""; w.dlc = count.get(g.tid) || 0; }
    }
  }
  for (const g of by.values()) { g.where.sort((a, b) => a.i - b.i); const v = new Set(g.where.map((w) => w.ver).filter(Boolean)); g.differ = v.size > 1; }  // même ordre que les cartes (cette PS5 d'abord), comme la télé
  try { PC.peerPlaces = ((await api("/places")) || []).filter((p) => p.type === "peer"); } catch (e) { PC.peerPlaces = []; }
  // Lot 81 : temps de jeu (additionné) et dernière copie de partie (vue d'ici) ; lus avec les jeux, jamais en boucle.
  const played = new Map();
  for (const c of (PC.consoles || []).filter((x) => x.online)) {
    const pt = await (c.here ? api("/playtime") : api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=playtime`)).catch(() => null);
    for (const [tid, s] of Object.entries(pt || {})) if (typeof s === "number") played.set(tid, (played.get(tid) || 0) + s);
  }
  // Bloc 4 : la dernière copie de chaque jeu, toutes PS5 réunies (date, endroit), lue dans la vue des parties de chaque
  // PS5 allumée (index déjà gardés par son moteur : le NAS n'est pas parcouru) ; cette PS5 d'abord, comme la télé.
  const saved = new Map(), herePlaces = new Set();
  const ons = (PC.consoles || []).filter((x) => x.online);
  for (const c of [...ons.filter((x) => x.here), ...ons.filter((x) => !x.here)]) {
    const ov = await (c.here ? api("/saves/overview") : api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=overview`)).catch(() => null);
    for (const x of (ov && ov.entries) || []) if ("to_save" in x && by.has(x.title_id)) { const g = by.get(x.title_id); g.toSave = Math.max(g.toSave ?? 0, x.to_save ? 1 : 0); }  // 3.2.64 : la source du moteur
    for (const x of (ov && ov.entries) || []) for (const b of x.backups || []) {
      if (c.here) herePlaces.add(b.place);
      const at = b.created_unix || 0, label = b.place_label || b.place || "";
      if (at > ((saved.get(x.title_id) || {}).at || 0)) saved.set(x.title_id, { at, where: c.here || herePlaces.has(b.place) ? label : `${label} (${pcName(c)})` });
    }
  }
  for (const g of by.values()) { g.played = played.get(g.tid) || 0; const sv = saved.get(g.tid); g.saved = sv ? sv.at : 0; g.savedAt = sv ? sv.where : ""; }
  await pcLoadOffers(true);  // « Envoyer sa partie à un ami… » : les amis chez qui je suis invité
  PC.gamesMissing = missing;
  PC.hasTitle = has;
  const byTitle = (a, b) => (a.title < b.title ? -1 : a.title > b.title ? 1 : 0);
  PC.games = [...by.values()].filter((g) => !g.app).sort(byTitle);
  PC.apps = [...by.values()].filter((g) => g.app).sort(byTitle);  // lot 81 : seulement dans « Applications »
}
const pcGameViews = () => [T("Tout"), T("Sur une seule PS5"), T("Sur plusieurs PS5"), T("Pour faire de la place"), T("Jamais joués"), T("À sauvegarder"), T("Applications")];
// Lot 81 : où est chaque copie (champ « storage » du moteur) et le filtre « Où ».
const PC_STORES = ["", "internal", "usb", "ext", "m2"];
const pcStoreNames = () => [T("Partout"), T("Interne"), T("USB"), T("Stockage étendu"), T("M.2")];
const pcStore = (code) => { const i = PC_STORES.indexOf(code || "-"); return i > 0 ? pcStoreNames()[i] : ""; };
// Bloc 4 : une copie de plus de 30 jours est « ancienne » ; pcUnsaved : une partie sur une PS5, aucune copie récente (comme la télé).
const pcOld = (g) => g.saved > 0 && Date.now() / 1000 - g.saved > 30 * 86400;
const pcUnsaved = (g) => (g.toSave !== undefined ? g.toSave > 0 : (!g.saved || pcOld(g)) && g.where.some((w) => w.save > 0));  // 3.2.64 : comme Backup Center
// Lot 76 : jaquette d'un jeu dans une liste, comme Backup Center : l'image du moteur (/api/v2/cover, mêmes caches que
// Backup Center, en 128 px), sinon la carte bleu-violet avec le titre. Taille fixe (rien ne saute quand l'image arrive),
// chargée seulement quand la ligne est visible (loading="lazy"), une seule lecture par jeu (cache du navigateur).
function pcCover(tid, title, kind, size = 128) {
  if (!tid) return "";
  const key = (kind === "game_ps4" || /^CUSA/.test(tid) ? "tid:ps4:" : "tid:ps5:") + tid;
  const clean = String(title || "?").replace(/\s*[\(\[][^\)\]]*[\)\]]/g, "").trim() || "?";
  const ph = `<div class="placeholder"><span>${esc(clean)}</span></div>`;
  const src = `/api/v2/cover?key=${encodeURIComponent(key)}&size=${size}` + (state.token ? `&token=${encodeURIComponent(state.token)}` : "");
  return `<div class="cover pc-cover" aria-hidden="true"><img loading="lazy" decoding="async" width="56" height="56" alt="" src="${esc(src)}" onerror="this.outerHTML=this.dataset.ph" data-ph="${esc(ph)}"></div>`;
}
const pcGameHead = (tid, title, line, kind, warn) => `<div class="pc-game">${pcOpt("center_covers", true) === false ? "" : pcCover(tid, title, kind)}<div><b>${esc(title)}</b><small>${esc(line)}${warn ? ` · <span class="warn">${esc(warn)}</span>` : ""}</small></div></div>`;
// Bloc 4 : la dernière copie d'un jeu, toutes PS5 réunies, ou « pas sauvegardé » (en orange, à part).
const pcSavedText = (g) => !g.saved ? "" : pcOld(g) ? (g.savedAt ? T("copie ancienne, %s · %s", pcAgo(g.saved), g.savedAt) : T("copie ancienne, %s", pcAgo(g.saved)))
  : (g.savedAt ? T("copie %s · %s", pcAgo(g.saved), g.savedAt) : T("copie %s", pcAgo(g.saved)));

// Grille ou liste : gardé par le moteur, et dans ce navigateur (un moteur plus ancien ne garde pas ce réglage).
function pcGamesList() {
  const v = pcOpt("center_games_list");
  if (v !== undefined) return v === true;
  try { return localStorage.getItem("pc-games-list") === "1"; } catch (e) { return false; }
}
async function pcSetGamesList(v) {
  PC.settings = { ...(PC.settings || {}), center_games_list: v };
  try { localStorage.setItem("pc-games-list", v ? "1" : "0"); } catch (e) {}
  centerDraw();
  try { await post("/settings", { center_games_list: v }); } catch (e) { toast(e.message); }
}
// Le jeu choisi dans la grille : ses actions, dans un panneau collé en bas de l'écran.
const pcVerDlc = (w) => (w.ver ? " · " + T("version %s", w.ver) : "") + (w.dlc > 0 ? " · " + T("DLC : %d", w.dlc) : "") + (pcStore(w.store) ? " · " + pcStore(w.store) : "");  // sa version, ses DLC et où il est sur cette PS5
function pcPickHtml(list) {
  const g = PC.gsel && list.find((x) => x.tid === PC.gsel);
  if (!g) return "";
  const chips = g.where.map((w) => `<span class="pill ${PC.consoles[w.i].here ? "here" : ""}">${esc(pcName(PC.consoles[w.i]) + pcVerDlc(w))}</span>`).join(" ");
  return `<section class="pc-pick" role="region" aria-label="${esc(g.title)}"><div class="pc-row">${pcGameHead(g.tid, g.title, g.line, "", g.warn)}<div class="pc-right">${chips}${g.actions}<button class="secondary small" data-pc-unpick>${esc(T("Fermer"))}</button></div></div>${g.differ ? `<p class="pc-warn">${esc(T("Versions différentes : « Installer sur… » peut mettre la même partout."))}</p>` : ""}</section>`;
}
// Une tuile : sa jaquette (chargée seulement à l'écran), ses PS5 dessus, son titre dessous.
function pcTile(g) {
  const big = Math.max(0, ...g.where.map((w) => w.bytes));
  const chips = g.where.slice(0, 2).map((w) => `<span class="pc-on"><i style="background:${pcColor(PC.consoles[w.i]) || "var(--pc)"}"></i>${esc(pcName(PC.consoles[w.i]))}</span>`).join("");
  const sub = PC.gsort === 2 && g.played > 0 ? T("joué %s", pcMin(Math.floor(g.played / 60))) : PC.gsort === 3 ? pcSavedText(g) : big ? pcSize(big)
    : Math.max(0, ...g.where.map((w) => w.save || 0)) ? T("pas installé · parties : %s", pcSize(Math.max(0, ...g.where.map((w) => w.save || 0)))) : T("taille inconnue");  // 3.2.60 : seulement ses parties
  const subHtml = PC.gsort === 3 && !g.saved ? `<span class="warn">${esc(T("pas sauvegardé"))}</span>` : PC.gsort === 3 && pcOld(g) ? `<span class="warn">${esc(sub)}</span>` : esc(sub);
  return `<button class="pc-tile ${PC.gsel === g.tid ? "on" : ""}" data-pc-tile="${esc(g.tid)}" aria-pressed="${PC.gsel === g.tid}" aria-label="${esc(g.title + " · " + g.where.map((w) => pcName(PC.consoles[w.i])).join(", "))}"><span class="pc-tilecover">${pcCover(g.tid, g.title, "", 360)}<span class="pc-ons">${chips}${g.where.length > 2 ? `<span class="pc-on">+${g.where.length - 2}</span>` : ""}</span></span><b>${esc(g.title)}</b><small>${subHtml}</small></button>`;
}
function pcGamesHtml() {
  const views = pcGameViews(), on = (PC.consoles || []).filter((c) => c.online).length;
  const hereIdx = (PC.consoles || []).findIndex((c) => c.here);
  const hereBytes = (g) => (g.where.find((w) => w.i === hereIdx) || {}).bytes || 0;
  let list = PC.gview === 6 ? (PC.apps || []) : (PC.games || []).filter((g) => PC.gview === 0 || (PC.gview === 1 ? g.where.length === 1 : PC.gview === 2 ? g.where.length >= 2 : PC.gview === 4 ? !(g.played > 0) : PC.gview === 5 ? pcUnsaved(g) : g.where.length >= 2 && g.where.some((w) => w.i === hereIdx)));
  const fold = (s) => String(s || "").normalize("NFD").replace(/[\u0300-\u036f]/g, "").toLowerCase(), q = fold(PC.gq), big = (g) => Math.max(0, ...g.where.map((w) => w.bytes));
  const only = PC.gcon ? (PC.consoles || []).findIndex((c) => c.key === PC.gcon) : -1;
  const st = PC.gstore || 0;  // lot 81 : un seul endroit (interne, USB…), avec la PS5 choisie
  if (only >= 0 || st) list = list.filter((g) => g.where.some((w) => (only < 0 || w.i === only) && (!st || w.store === PC_STORES[st])));
  if (q) list = list.filter((g) => fold(g.title).includes(q) || fold(g.tid).includes(q));
  if (PC.gview === 4) list = [...list].sort((a, b) => big(b) - big(a));  // jamais joués : les plus gros d'abord
  else if (PC.gview === 5) list = [...list].sort((a, b) => b.played - a.played);  // pas sauvegardés : les plus joués d'abord
  else if (PC.gview !== 3 && PC.gsort) list = [...list].sort((a, b) => PC.gsort === 1 ? big(b) - big(a) : PC.gsort === 2 ? b.played - a.played : b.saved - a.saved);
  if (PC.gview === 3) list = list.sort((a, b) => hereBytes(b) - hereBytes(a));  // faire de la place ICI : les plus gros d'abord
  const fj = PC.freeJob;  // « Pour faire de la place » : copie de la partie, puis désinstallation
  const copying = fj && (fj.step === "backup_saves" || fj.step === "start");
  const many = PC.gview === 5 ? pcManyHere(list) : [];
  const room = PC.gview === 5 ? `<p class="muted pc-rule"><span class="pc-oneline">${esc(T("Une partie, aucune copie de moins de 30 jours · les plus joués d'abord"))}</span>${many.length ? ` <button class="secondary small" data-pc-savemany>${esc(T("Sauvegarder les parties de cette PS5 (%d)…", many.length))}</button>` : ""}</p>` : PC.gview === 4 ? `<p class="muted"><b>${esc(T("aucun temps de jeu relevé, les plus gros d'abord"))}</b> · ${esc(T("Aucun temps de jeu relevé sur vos PS5 allumées. Le relevé ne compte que depuis que le moteur tourne : un jeu joué avant peut être ici."))}</p>` : PC.gview !== 3 ? "" : fj ? `<p class="pc-warn">${esc(copying ? (fj.pct >= 0 ? T("« %s » : copie de sa partie en cours (%s), puis désinstallation…", fj.title, fj.pct + " %") : T("« %s » : copie de sa partie en cours, puis désinstallation…", fj.title)) : T("« %s » : désinstallation en cours…", fj.title))}</p>`
    : `<p class="muted">${esc(T("Jusqu'à %s à libérer sur cette PS5 : ces jeux existent aussi sur une autre PS5. Désinstaller d'ici, après une copie de sa partie.", pcSize(list.reduce((a, g) => a + hereBytes(g), 0))))}</p>`;
  const covers = pcOpt("center_covers", true) !== false, grid = !pcGamesList() && PC.gview !== 3 && covers;
  const rows = list.map((g) => {
    const big = Math.max(0, ...g.where.map((w) => w.bytes));
    const chips = g.where.map((w) => { const c = PC.consoles[w.i]; return `<span class="pill ${c.here ? "here" : ""}">${esc(pcName(c) + pcVerDlc(w))}</span>`; }).join(" ");
    if (g.app) {  // lot 81 : une appli, en lecture seule
      g.actions = ""; g.warn = ""; g.line = g.tid + (big ? " · " + pcSize(big) : "");
      return grid ? pcTile(g) : `<div class="pc-row">${pcGameHead(g.tid, g.title, g.line, "", "")}<div class="pc-right">${chips}</div></div>`;
    }
    const mine = g.where.find((w) => w.i === hereIdx && w.key);
    const send = `<button class="primary small" data-pc-inst="${esc(g.tid)}" data-title="${esc(g.title)}">${esc(T("Installer sur…"))}</button>` +
      (pcSaveSrc(g) ? `<button class="secondary small" data-pc-savenow="${esc(g.tid)}">${esc(T("Sauvegarder sa partie (%s)…", pcName(PC.consoles[pcSaveSrc(g).i])))}</button>` : "") +
      (mine && mine.save && (PC.hosts || []).some((h) => h.can_send) ? `<button class="secondary small" data-pc-sendsave="${esc(mine.key)}">${esc(T("Envoyer sa partie à un ami…"))}</button>` : "") +
      (PC.gview === 3 && mine && g.where.length >= 2 ? `<button class="danger small" data-pc-free="${esc(mine.key)}" ${PC.freeJob ? "disabled" : ""}>${esc(T("Désinstaller de cette PS5…"))}</button>` : "") + pcSessBtn(g);
    g.actions = send;
    g.line = g.tid + (big ? " · " + pcSize(big) : "") + (g.played > 0 ? " · " + T("joué %s", pcMin(Math.floor(g.played / 60))) : "") + (g.saved && !pcOld(g) ? " · " + pcSavedText(g) : "") + (g.differ ? " · " + T("versions différentes") : "");
    g.warn = !g.saved ? T("pas sauvegardé") : pcOld(g) ? pcSavedText(g) : "";  // en orange, à part
    if (grid) return pcTile(g);
    return `<div class="pc-row">${pcGameHead(g.tid, g.title, g.line, "", g.warn)}<div class="pc-right">${chips}${send}</div></div>`;
  }).join("");
  return `<h2 class="pc-h">${esc(T("Jeux"))} <button class="secondary small" data-pc-refresh>${esc(T("Actualiser"))}</button> <button class="secondary small" data-pc-deploy>${esc(T("Installer un jeu"))}</button> <small>${esc(PC.games && PC.gview === 5 ? T("À sauvegarder · %d jeu(x)", list.length) : PC.games ? (PC.gview === 6 ? T("%d applis sur %d PS5", (PC.apps || []).length, on) : T("%d jeux sur %d PS5", PC.games.length, on)) + ((PC.gamesMissing || []).length ? " · " + T("%s n'a pas répondu", PC.gamesMissing.join(", ")) : "") : T("Lecture des jeux de vos consoles…"))}</small></h2>
    ${PC.gview === 5 ? room : `<p class="pc-gtools"><label>${esc(T("Filtre"))} <select data-pc-gfilter>${[0, 1, 2, 3, 4, 6].map((i) => `<option value="${i}" ${(PC.gview || 0) === i ? "selected" : ""}>${esc(views[i])}</option>`).join("")}</select></label></p>`}
    <p class="pc-gtools"><input id="pc-gq" type="search" value="${esc(PC.gq || "")}" placeholder="${esc(T("Rechercher un jeu"))}" aria-label="${esc(T("Rechercher un jeu"))}">
      <select data-pc-gsort aria-label="${esc(T("Tri"))}">${[T("titre"), T("taille"), T("temps de jeu"), T("dernière copie")].map((x, i) => `<option value="${i}" ${(PC.gsort || 0) === i ? "selected" : ""}>${esc(T("Tri : %s", x))}</option>`).join("")}</select>
      <select data-pc-gstore aria-label="${esc(T("Où"))}">${pcStoreNames().map((x, i) => `<option value="${i}" ${(PC.gstore || 0) === i ? "selected" : ""}>${esc(T("%s : %s", T("Où"), x))}</option>`).join("")}</select>
      <select data-pc-gcon aria-label="${esc(T("PS5 affichée"))}"><option value="">${esc(T("Toutes les PS5"))}</option>${(PC.consoles || []).map((c) => c.online ? `<option value="${esc(c.key)}" ${PC.gcon === c.key ? "selected" : ""}>${esc(pcName(c))}</option>` : "").join("")}</select>
      ${PC.gview === 3 || !covers ? "" : `<span class="pills pc-layout"><button data-pc-glist="0" class="${grid ? "active" : ""}" aria-pressed="${grid}">${esc(T("Grille"))}</button><button data-pc-glist="1" class="${grid ? "" : "active"}" aria-pressed="${!grid}">${esc(T("Liste"))}</button></span>`}</p>
    <div class="${grid && list.length ? "pc-tiles" : "pc-list"}">${PC.games && !list.length ? `<p class="muted">${esc(PC.gview === 5 && !PC.gq && !PC.gcon && !PC.gstore ? T("Rien à sauvegarder : chaque partie a une copie de moins de 30 jours.") : T("Aucun jeu ici."))}</p>` : rows}</div>${grid ? pcPickHtml(list) : ""}${PC.gview === 5 ? "" : room}`;
}

async function pcLoadProcs() {
  try { const t = PC.tools = await (PC.procsOf ? api(`/link/peer?instance=${encodeURIComponent(PC.procsOf)}&what=tools`) : api("/tools")); PC.procs = t.processes || []; PC.procsFailed = false; const st = await api("/status"); PC.freeMb = st.memory && st.memory.flexible_free_mb >= 0 ? st.memory.flexible_free_mb : -1; }
  catch (e) { PC.procs = []; PC.procsFailed = true; }  // pas « aucun outil » : la console n'a pas répondu
}

// Relève seulement ce qui est affiché, seulement quand la page est visible.
function pcTick() {
  clearTimeout(PC.timer);
  if (state.tab !== "center") return;
  if (PC.view === "processes" || PC.view === "games" || PC.view === "shop" || PC.view === "settings") return;  // sur demande seulement (Paramètres : rien à relire)
  const every = PC.push.state && !PC.push.finished ? 2000 : pcOpt("center_refresh", 15) === 60 ? 60000 : 15000;  // comme la télé : 15 s (ou 60 s, Paramètres › Comportement), 2 s pendant un envoi
  PC.timer = setTimeout(async () => {
    if (state.tab !== "center") return;
    if (document.visibilityState === "visible") {
      if (PC.view === "friends") { await pcLoadFriends(false); await pcLoadOffers(true); setTimeout(pcIncomingCheck, 0); }  // Amis : ses listes seulement
      else await pcLoad();
      if (state.tab === "center" && !document.querySelector(".modal")) centerDraw();
    }
    pcTick();
  }, every);
}

function centerView() {
  centerDraw();
  if (PC.view === "home" && !PC.sheet && PC.first && PC.first.hold) setTimeout(pcFirstOpen, 0);  // 2/12 : l'écran de départ revient sur l'Accueil
  if (PC.view === "shop") { if (!PC.shop) pcShopLoad(false); if (!PC.dl && !PC.dlBusy) pcDlLoad(false); }
  if (PC.view === "processes") { if (!PC.procs) pcLoadProcs().then(() => state.tab === "center" && centerDraw()); }
  else if (PC.view === "games") { if (!PC.games) pcLoadGames().then(() => state.tab === "center" && centerDraw()); }
  else if (PC.view === "friends") pcLoadFriends(true).then(() => pcLoadOffers(true)).then(() => state.tab === "center" && centerDraw());
  else {  // accueil : « Joué cette semaine » lu une fois par ouverture (jamais au fil des relevés)
    const week = PC.view === "home" && !PC.sheet;
    if (week) api("/notices").then((j) => { PC.homeNotices = j || {}; if (state.tab === "center" && PC.view === "home") centerDraw(); }).catch(() => { PC.homeNotices = {}; });
    if (week) api("/family").then((j) => { PC.homeFamily = j || {}; if (state.tab === "center" && PC.view === "home") centerDraw(); }).catch(() => { PC.homeFamily = {}; });  // C17 : reprendre
    if (week) for (const c of (PC.consoles || []).filter((x) => !x.here && x.online)) api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=family`).then((j) => { PC.homeFamilyPeers = { ...(PC.homeFamilyPeers || {}), [c.id]: j || {} }; if (state.tab === "center" && PC.view === "home") centerDraw(); }).catch(() => {});  // C17 : les autres PS5
    if (week) api("/night").then((j) => { PC.homeNight = j || {}; if (state.tab === "center" && PC.view === "home") centerDraw(); }).catch(() => { PC.homeNight = {}; });  // C18 : une soirée en cours
    const ready = !PC.consoles || Date.now() - PC.at > 10000 ? pcLoad() : Promise.resolve();
    ready.then(() => {
      if (!PC.startGames || !PC.consoles) return;
      PC.startGames = false;
      if (PC.view === "consoles" && PC.sheet === null && !PC.sess) { PC.view = "games"; centerView(); }
    }).then(() => (week && PC.view === "home" ? pcLoadWeek() : null)).then(() => state.tab === "center" && centerDraw());
  }
  pcTick();
  pcVitalsTick();
}

// Lot 68 : le temps de jeu des 7 derniers jours sur toutes les PS5 en ligne, et les 3 jeux les plus joués (une PS5 à la fois).
const pcGameName = (tid) => { const g = (PC.games || []).find((x) => x.tid === tid && x.title && x.title !== tid); return g ? g.title : T("Jeu %s", tid); };
async function pcLoadWeek() {
  const since = Date.now() / 1000 - 7 * 86400, games = new Map();
  let total = 0, ok = 0, old = 0;
  for (const c of PC.consoles || []) {
    if (!c.here && (!c.online || !c.id)) continue;
    let r;
    try { r = c.here ? await api("/playtime/sessions?limit=200") : await api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=sessions&limit=200`); }
    catch (e) { if (e.status === 400 || e.status === 404) old++; continue; }
    ok++;
    for (const x of (r && r.sessions) || []) {
      if (x.start < since || x.app) continue;  // 1/12 (C17) : des jeux seulement (une appli ou un homebrew n'y sont pas)
      total += x.minutes || 0;
      const g = games.get(x.title) || { tid: x.title, name: x.name || pcGameName(x.title), m: 0, who: new Map() };  // jamais le numéro seul
      g.m += x.minutes || 0;
      const k = (x.account || "") + "\u0001" + pcName(c);  // C34 : le joueur qui y a le plus joué, et sa PS5
      g.who.set(k, (g.who.get(k) || 0) + (x.minutes || 0));
      games.set(x.title, g);
    }
  }
  for (const g of games.values()) { const best = [...g.who.entries()].sort((a, b) => b[1] - a[1])[0]; if (best) [g.player, g.ps5] = best[0].split("\u0001"); }
  PC.week = { total, ok, old, top: [...games.values()].filter((g) => g.m > 0).sort((a, b) => b.m - a.m).slice(0, 5) };
}
function pcWeekHtml() {
  const W = PC.week;
  const body = !W ? `<p class="muted">${esc(T("Lecture…"))}</p>`
    : !W.ok ? `<p class="muted">${esc(T("Le temps de jeu par session arrive avec un Backup Center à jour sur vos PS5."))}</p>`
    : `<div class="pc-week-in"><div><b class="pc-week-total">${esc(pcMin(W.total))}</b><small class="muted">${esc(T("%d PS5 · 7 derniers jours", W.ok) + (W.old ? " · " + T("%d sans le relevé", W.old) : ""))}</small></div>
       <div class="pc-week-row">${W.top.length ? W.top.map((g) => `<div class="pc-week-tile">${pcOpt("center_covers", true) !== false ? pcCover(g.tid, g.name, "game_ps5", 150) : ""}<b>${esc(g.name)}</b><small class="muted">${esc([pcMin(g.m), g.player || "", W.ok > 1 ? g.ps5 || "" : ""].filter(Boolean).join(" · "))}</small></div>`).join("") : `<p class="muted">${esc(T("Aucune partie ces 7 derniers jours."))}</p>`}</div></div>`;
  return `<section class="pc-week"><h3>${esc(T("JOUÉ CETTE SEMAINE"))}</h3>${body}</section>`;
}

// Lot 72 : avant de reconstruire #view, retenir l'élément qui a le focus (par id, data-* ou rang) et les défilements
// (page et listes) ; la fonction rendue les remet en place après.
function pcKeepPlace(view) {
  const a = document.activeElement, sx = window.scrollX, sy = window.scrollY;
  let sel = null, idx = 0, caret = null;
  if (a && a !== document.body && view.contains(a)) {
    const data = [...a.attributes].filter((x) => x.name.startsWith("data-")).map((x) => `[${x.name}="${CSS.escape(x.value)}"]`).join("");
    sel = a.id ? `#${CSS.escape(a.id)}` : a.tagName.toLowerCase() + data;
    idx = [...view.querySelectorAll(sel)].indexOf(a);
    if (typeof a.selectionStart === "number") caret = [a.selectionStart, a.selectionEnd];
  }
  const scrolls = [...view.querySelectorAll("*")].filter((e) => e.scrollTop || e.scrollLeft).map((e) => {
    const all = [...view.querySelectorAll(e.tagName.toLowerCase() + (e.className && typeof e.className === "string" ? "." + e.className.trim().split(/\s+/).map(CSS.escape).join(".") : ""))];
    return { cls: e.className, tag: e.tagName.toLowerCase(), i: all.indexOf(e), top: e.scrollTop, left: e.scrollLeft };
  });
  return () => {
    if (sel) {
      const b = [...view.querySelectorAll(sel)][Math.max(0, idx)];
      if (b && document.activeElement !== b) { b.focus({ preventScroll: true }); if (caret && typeof b.setSelectionRange === "function") try { b.setSelectionRange(caret[0], caret[1]); } catch (e) {} }
    }
    for (const s of scrolls) {
      const all = [...view.querySelectorAll(s.tag + (s.cls && typeof s.cls === "string" ? "." + s.cls.trim().split(/\s+/).map(CSS.escape).join(".") : ""))];
      const e = all[s.i];
      if (e) { e.scrollTop = s.top; e.scrollLeft = s.left; }
    }
    if (window.scrollX !== sx || window.scrollY !== sy) window.scrollTo(sx, sy);
  };
}

// C26 : la structure de la télé. Les onglets (L1 / R1), puis ⌕ et ⚙ ; chaque onglet a ses vues (□ à la télé).
const PC_HUB_TAB = { players: "players", trophies: "players", recap: "players", moments: "players", gallery: "players", health: "consoles", notices: "home", tasks: "home", organize: "games", night: "games", switch: "settings", help: "settings" };
function pcBarTab() {
  if (PC.view === "settings") return "settings";
  if (HUB.open) return PC_HUB_TAB[HUB.open] || PC.view;
  if (PC.view === "processes") return PC.pay ? "updates" : "consoles";
  return PC.view;
}
// [nom, ce que fait le bouton] : "v:<vue>", "h:<menu>", "p:<0|1>" (Processus / Payloads), "q" (Reçus), "g:<vue de Jeux>"
function pcViews(tab) {
  const h = (n, k) => [n, "h:" + k];
  if (tab === "home") {  // C23 : « Notifications · 3 » tant qu'il y a des non lues (comme la barre L3 de la télé)
    const unread = (PC.homeNotices || {}).unread || 0;
    return [[T("Aperçu"), "v:home"], h(unread ? T("Notifications") + " · " + unread : T("Notifications"), "notices"), h(T("Tâches"), "tasks")];
  }
  if (tab === "consoles") return [[T("Consoles"), "v:consoles"], h(T("Santé"), "health"), h(T("En jeu"), "ingame"), [T("Processus"), "p:0"]];
  if (tab === "games") {  // C34 : 4 vues, ordre fixe (comme la télé) ; les autres filtres : la liste « Filtre » de la Bibliothèque
    const n = PC.games ? PC.games.filter(pcUnsaved).length : 0;
    return [[PC.gview && PC.gview !== 5 ? T("Bibliothèque") + " · " + pcGameViews()[PC.gview] : T("Bibliothèque"), "g:0"], [n ? T("À sauvegarder") + " · " + n : T("À sauvegarder"), "g:5"], h(T("Organiser"), "organize"), h(T("Soirée jeu"), "night")];
  }
  if (tab === "players") return [h(T("Joueurs"), "players"), h(T("Trophées"), "trophies"), h(T("Bilan"), "recap"), h(T("Moments"), "moments"), h(T("Galerie"), "gallery")];
  if (tab === "updates") return [[T("Nos applis"), "v:updates"], [T("Payloads"), "p:1"]];
  if (tab === "friends") return [[T("Amis"), "v:friends"], [T("Reçus"), "q"]];
  if (tab === "shop") return [[T("Applis homebrew"), "s:0"], ...((PC.dl || {}).apps || []).filter((a) => a.present).map((a) => [a.name, a.id === "orbit" ? "s:1" : "s:2"])];  // C14
  return [];
}
function pcViewAt() {
  const tab = pcBarTab(), v = pcViews(tab);
  return v.findIndex(([, a]) => HUB.open ? a === "h:" + HUB.open : tab === "games" ? a === (PC.gview === 5 ? "g:5" : "g:0") : PC.view === "processes" ? a === "p:" + (PC.pay ? 1 : 0) : tab === "friends" && PC.offerView === "queue" ? a === "q" : tab === "shop" ? a === "s:" + (PC.shopSrc || 0) : a === "v:" + PC.view);
}
function pcGoView(a) {
  PC.sheet = null; PC.sess = null; PC.dep = null; PC.rp = null; HUB.view = "";
  if (a.startsWith("h:")) { hubOpen(a.slice(2)); return; }
  HUB.open = ""; HUB.serial++; HUB.items = []; HUB.data = [];
  if (a.startsWith("v:")) { PC.view = a.slice(2); if (PC.view === "friends") { PC.offerView = ""; PC.journalOf = ""; } }
  else if (a.startsWith("p:")) { PC.view = "processes"; PC.pay = a === "p:1"; }
  else if (a === "q") { PC.view = "friends"; PC.journalOf = ""; PC.offerView = "queue"; }
  else if (a.startsWith("g:")) { PC.view = "games"; PC.gview = Number(a.slice(2)); }  // C34
  else if (a.startsWith("s:")) { const n = Number(a.slice(2)); PC.view = "shop"; if (n !== (PC.shopSrc || 0)) { PC.shopSrc = n; PC.dlF = 0; PC.dlPlace = ""; PC.dlId = ""; } }  // C14
  centerView();
}
function pcViewsHtml() {
  const v = pcViews(pcBarTab()), at = pcViewAt();
  if (v.length < 2 || PC.sheet !== null || PC.view === "settings") return "";
  return `<div class="pills pc-views pc-tabviews">${v.map(([n, a], i) => `<button data-pc-view="${esc(a)}" class="${i === at ? "active" : ""}" ${i === at ? `aria-current="page"` : ""}>${esc(n)}</button>`).join("")}</div><small class="muted pc-viewkey">${esc(T("Touche « m » : la vue suivante"))}</small>`;  // sous la rangée, jamais dessus ; masquée au tactile (center.css)
}

// C39b : pendant une partie, une bande en haut de la page (téléphone en second écran) ; rien n'est dessiné dans le jeu.
function pcIngameStrip() {
  const g = PC.ingame;
  if (!g || !g.playing || HUB.open === "ingame") return "";
  const parts = [g.title, T("%d min", g.minutes || 0), g.cpu ? T("processeur %s °C", String(g.cpu)) : "", g.fan >= 0 ? T("ventilateurs %s", g.fan + " %") : "", g.fps ? T("%s images/s", String(g.fps)) : ""].filter(Boolean);
  return `<div class="pc-ingstrip" role="status"><b>${esc(T("En jeu"))}</b><span>${esc(parts.join(" · "))}</span><button class="secondary small" data-hub="ingame">${esc(T("Ouvrir"))}</button></div>`;
}
function centerDraw() {
  const tabs = [["home", T("Accueil")], ["consoles", T("Maison")], ["games", T("Jeux")], ["players", T("Joueurs")], ["shop", T("Boutique")], ["updates", T("Mises à jour")], ["friends", T("Amis")]];
  const bar = pcBarTab();
  const head = `<div class="pc-top"><h1>PS5 Center <small>${esc(T("Vos consoles, réunies."))}</small></h1>
    <div class="pills">${tabs.map(([k, l]) => `<button data-pc="${k}" class="${bar === k && !PC.sheet ? "active" : ""}">${esc(l)}</button>`).join("")}
      <button data-hub-palette title="${esc(T("Tout rechercher"))}" aria-label="${esc(T("Tout rechercher"))}">⌕</button><button data-pc="settings" class="${bar === "settings" ? "active" : ""}" title="${esc(T("Paramètres"))}" aria-label="${esc(T("Paramètres"))}">⚙</button></div>
    <small class="muted pc-vers">${esc(PC.centerVersion ? "v" + PC.centerVersion : "")}</small></div>`;  // C34 : la version de cette appli seulement, comme la télé et Backup Center
  let body = "";
  if (PC.api < PC_NEED_API) body = `<div class="pc-alone"><h2>${esc(T("Mettez à jour Backup Center (moteur trop ancien)"))}</h2><p>${esc(T("Ce PS5 Center a besoin d'un Backup Center plus récent. Mettez Backup Center à jour (Paramètres › Mises à jour), puis revenez ici."))}</p></div>`;
  else if (HUB.open && PC.view !== "settings") body = hubHtml();
  else if (PC.dep && PC.view !== "settings") body = pcDeployHtml();
  else if (PC.sess) body = pcSessHtml();
  else if (PC.view === "settings") body = pcSettingsHtml();
  else if (PC.sheet !== null && PC.histOf) body = pcHistoryHtml();
  else if (PC.sheet !== null && PC.autoOf) body = pcAutosHtml();
  else if (PC.sheet !== null && PC.playOf) body = pcPlayHtml();
  else if (PC.sheet !== null && PC.logOf) body = pcLogHtml();
  else if (PC.sheet !== null && PC.rp) body = pcRemoteHtml();
  else if (PC.sheet !== null && PC.ev) body = pcRulesHtml();
  else if (PC.sheet !== null && PC.diagOf) body = pcDiagHtml();
  else if (PC.sheet !== null && PC.libOf) body = pcLibHtml();
  else if (PC.sheet !== null) body = pcSheetHtml();
  else if (PC.view === "updates") body = pcUpdatesHtml();
  else if (PC.view === "processes") body = pcProcsHtml();
  else if (PC.view === "games") body = pcGamesHtml();
  else if (PC.view === "shop") body = pcShopHtml();
  else if (PC.view === "friends") body = PC.journalOf ? pcJournalHtml() : PC.offerView === "queue" ? pcQueueHtml() : PC.offerView === "send" ? pcSendHtml() : pcFriendsHtml();
  else if (PC.view === "home") body = pcHomeHtml();
  else body = pcConsolesHtml();
  const html = `<div class="pc${pcOpt("center_compact", false) ? " pc-compact" : ""}">${head}${pcIngameStrip()}${pcViewsHtml()}${body}</div>`;
  const view = $("#view");
  // Lot 72 : rien n'a changé (même HTML que celui affiché) : on ne reconstruit rien, les boutons gardent leurs
  // actions, le focus et le défilement ne bougent pas. Le HTML est gardé sur l'élément affiché : si quelqu'un d'autre
  // remplace #view, la prochaine image reconstruit.
  // Un clic ou une saisie dans la vue (bouton désactivé, case cochée…) : on reconstruit toujours, comme avant.
  if (!PC.touchWired) {
    PC.touchWired = true;
    for (const ev of ["click", "input", "change"]) document.addEventListener(ev, (e) => { const v = $("#view"); if (v && v.contains(e.target)) PC.touched = true; }, true);
  }
  if (!PC.touched && view.firstElementChild && view.firstElementChild.__pcHtml === html) { PC.draws = (PC.draws || 0) + 1; PC.skipped = (PC.skipped || 0) + 1; return; }
  PC.touched = false;
  const keep = pcKeepPlace(view);
  view.innerHTML = html;
  view.firstElementChild.__pcHtml = html;
  PC.draws = (PC.draws || 0) + 1;
  pcBidi(view);  // arabe : flèches dans le sens de lecture
  if (PC.logOf) pcLogWire();
  $$("[data-pc]").forEach((b) => b.onclick = () => {
    const k = b.dataset.pc;
    if (k === "players") { PC.view = "players"; pcGoView("h:players"); return; }  // Joueurs n'a que des menus : le premier
    if (k === "settings") PC.prevView = PC.view === "settings" ? PC.prevView : PC.view;
    PC.view = k; PC.sheet = null; PC.sess = null; PC.dep = null; PC.rp = null; HUB.open = ""; HUB.view = ""; centerView();
  });
  $$("[data-pc-view]").forEach((b) => b.onclick = () => pcGoView(b.dataset.pcView));
  $$("[data-pc-start]").forEach((b) => b.onclick = pcStart);  // E12
  $$("[data-pc-overlay]").forEach((b) => b.onclick = async () => {  // C30 : le moteur refuse tant que l'essai n'est pas autorisé
    try { PC.overlay = await post("/overlay", { tool: "onionhen", enabled: b.dataset.pcOverlay === "1" }); toast(T("Pris en compte au prochain lancement d'onionHEN")); } catch (e) { toast(e.message); }
    centerDraw();
  });
  $$("[data-pc-set-hub]").forEach((b) => b.onclick = () => { PC.view = PC.prevView || "home"; hubOpen(b.dataset.pcSetHub); });
  $$("[data-pc-home-notices]").forEach((b) => b.onclick = () => pcGoView("h:notices"));
  $$("[data-pc-resume]").forEach((b) => b.onclick = () => pcResume(b.dataset.pcResume, b.dataset.game, b.dataset.inst));  // C17
  $$("[data-pc-open]").forEach((b) => b.onclick = () => { PC.sheet = b.dataset.pcOpen; centerDraw(); });
  $$("[data-pc-browse]").forEach((b) => b.onclick = () => { const c = pcFind(PC.sheet); PC.browse = { key: c && c.here ? "here" : c ? c.id : "", place: b.dataset.pcBrowse, root: b.dataset.root, path: b.dataset.root, label: b.dataset.label, all: false }; pcBrowseLoad(); });  // C40
  $$("[data-pc-bcopy]").forEach((b) => b.onclick = () => { const B = PC.browse; if (B) pcFolderCopy(B, (B.path.endsWith("/") ? B.path : B.path + "/") + b.dataset.pcBcopy, b.dataset.pcBcopy); });  // 2/12
  $$("[data-pc-bdir]").forEach((b) => b.onclick = () => { const B = PC.browse; if (!B) return; B.path = (B.path.endsWith("/") ? B.path : B.path + "/") + b.dataset.pcBdir; pcBrowseLoad(); });
  $$("[data-pc-bup]").forEach((b) => b.onclick = () => { const B = PC.browse; if (!B) return; if (B.path === B.root) { PC.browse = null; centerDraw(); return; } const i = B.path.lastIndexOf("/"); B.path = i <= 0 ? "/" : B.path.slice(0, i); if (B.path.length < B.root.length) B.path = B.root; pcBrowseLoad(); });
  $$("[data-pc-ball]").forEach((el) => el.onchange = () => { if (PC.browse) { PC.browse.all = el.checked; centerDraw(); } });
  $$("[data-pc-back]").forEach((b) => b.onclick = () => { if (PC.sess) PC.sess = null; else if (PC.rp) PC.rp = null; else if (PC.ev) PC.ev = null; else if (PC.journalOf) PC.journalOf = ""; else if (PC.histOf) PC.histOf = ""; else if (PC.autoOf) PC.autoOf = false; else if (PC.playOf) PC.playOf = ""; else if (PC.logOf) PC.logOf = ""; else if (PC.diagOf) PC.diagOf = ""; else if (PC.libOf) PC.libOf = ""; else if (PC.browse) PC.browse = null; else PC.sheet = null; centerDraw(); });
  $$("[data-pc-report]").forEach((b) => b.onclick = () => pcReport());
  $$("[data-pc-savemany]").forEach((b) => b.onclick = () => pcSaveMany());
  $$("[data-pc-savenow]").forEach((b) => b.onclick = () => { const g = (PC.games || []).find((x) => x.tid === b.dataset.pcSavenow); if (g) pcSaveNow(g); });
  $$("[data-pc-refresh]").forEach((b) => b.onclick = async () => {
    b.disabled = true;
    if (PC.sheet !== null && PC.histOf) await pcLoadHistory(PC.histOf); else if (PC.view === "processes") await pcLoadProcs(); else if (PC.view === "friends") { if (PC.journalOf) await pcLoadJournal(PC.journalOf); else { await pcLoadFriends(true); await pcLoadOffers(true); if (PC.offerView === "send") await pcLoadSendables((PC.hosts || []).find((x) => x.instance === PC.sendHost)); } } else await pcLoadGames();
    if (state.tab === "center") centerDraw();
  });
  $$("[data-pc-todo]").forEach((b) => b.onclick = () => {
    const t = (PC.todos || [])[Number(b.dataset.pcTodo)];
    if (!t) return;
    if (t.kind === 0 && t.c.here) { PC.view = "games"; PC.gview = 3; PC.sheet = null; centerView(); return; }
    if (t.kind === 2 || t.kind === 3) { PC.view = "updates"; PC.sheet = null; centerDraw(); return; }
    if (t.kind === 7) { PC.view = "consoles"; PC.sheet = t.c.here ? "" : t.c.id; pcAct("rules", PC.sheet); return; }
    if (t.kind === 5) { PC.view = "friends"; PC.sheet = null; PC.journalOf = ""; PC.offerView = ""; centerView(); return; }
    if (t.kind === 8) { PC.view = "games"; PC.gview = 5; PC.gcon = ""; PC.gq = ""; PC.sheet = null; centerView(); return; }
    if (t.kind === 6) { PC.view = "friends"; PC.sheet = null; PC.journalOf = ""; PC.offerView = "queue"; centerView(); return; }
    if (t.kind === 11) { pcGoView("h:notices"); return; }  // C23
    if (t.kind === 12) { pcGoView("h:night"); return; }  // C18
    if (t.kind === 13) { pcStart(); return; }  // E12
    if (t.kind === 14) { pcAct("app-update:PPSA99951", ""); return; }  // 1/12
    if (t.kind === 10) { pcSuiteOffer(t.c); return; }  // C24
    PC.sheet = t.c.here ? "" : t.c.id; centerDraw();
  });
  $$("[data-pc-libitem]").forEach((r) => r.onclick = () => { const i = Number(r.dataset.pcLibitem); PC.libOpen = PC.libOpen === i ? -1 : i; centerDraw(); });
  $$("[data-pc-libact]").forEach((b) => b.onclick = () => pcLibAction(b.dataset.pcLibact));
  $$("#pc-gq").forEach((el) => el.oninput = () => {  // la saisie garde le focus et le curseur (pcKeepPlace)
    clearTimeout(PC.gqTimer); PC.gq = el.value; PC.gqTimer = setTimeout(() => { if (PC.view === "games" && !PC.dep) centerDraw(); }, 150);
  });
  $$("[data-pc-gsort]").forEach((el) => el.onchange = () => { PC.gsort = Number(el.value); centerDraw(); });
  $$("[data-pc-gcon]").forEach((el) => el.onchange = () => { PC.gcon = el.value; centerDraw(); });
  $$("[data-pc-gstore]").forEach((el) => el.onchange = () => { PC.gstore = Number(el.value); centerDraw(); });
  $$("[data-pc-deploy]").forEach((b) => b.onclick = pcDeployOpen);
  $$("[data-pc-msg]").forEach((b) => b.onclick = () => pcMessage());
  $$("[data-pc-sister]").forEach((b) => b.onclick = () => pcSister());  // 29/11 : l'appli sœur
  $$("[data-pc-hide]").forEach((b) => b.onclick = (ev) => { ev.stopPropagation(); pcHomeHide(b.dataset.pcHide); });  // 29/11 : masquer jusqu'au prochain changement
  $$("[data-pc-unhide]").forEach((b) => b.onclick = () => pcHomeUnhide());
  $$("[data-pc-glist]").forEach((b) => b.onclick = () => pcSetGamesList(b.dataset.pcGlist === "1"));
  $$("[data-pc-tile]").forEach((b) => b.onclick = () => { PC.gsel = PC.gsel === b.dataset.pcTile ? "" : b.dataset.pcTile; centerDraw(); });
  $$("[data-pc-unpick]").forEach((b) => b.onclick = () => { PC.gsel = ""; centerDraw(); });
  $$("[data-pc-inst]").forEach((b) => b.onclick = () => pcInstallGame(b.dataset.pcInst, b.dataset.title));
  pcDeployBind();
  pcShopBind();
  hubBind();
  $$("[data-pc-rtoggle]").forEach((b) => b.onclick = () => { const r = (PC.ev.j.rules || []).find((x) => x.id === b.dataset.pcRtoggle); if (r) pcRulesPost("/events/rules", { ...r, enabled: r.enabled === false }); });
  $$("[data-pc-rdel]").forEach((b) => b.onclick = async () => { if (await ask(T("Supprimer cette règle ?"), "", T("Supprimer"), T("Annuler"))) pcRulesPost("/events/rules/" + encodeURIComponent(b.dataset.pcRdel) + "/" + "delete"); });
  $$("[data-pc-radd]").forEach((b) => b.onclick = () => { const [action, plan] = $("#pc-r-act").value.split("|"); const event = $("#pc-r-ev").value, vv = $("#pc-r-v").value, unit = event === "long_game" ? "h" : event === "peer_absent" ? "d" : "";
    if (unit && vv[0] !== unit) { toast(T("Choisissez une durée qui va avec cet événement.")); return; }
    pcRulesPost("/events/rules", { event, action, plan, cooldown_h: Number($("#pc-r-h").value), enabled: true, ...(unit ? { value: Number(vv.slice(1)) } : {}) }); });
  $$("[data-pc-rpresets]").forEach((b) => b.onclick = () => pcRulesPresets());
  $$("[data-pc-rpuser]").forEach((el) => el.onchange = () => { if (PC.rp) { PC.rp.user = Number(el.value); centerDraw(); } });
  $$("[data-pc-rppair]").forEach((b) => b.onclick = () => pcRemotePair());
  $$("[data-pc-rpphone]").forEach((b) => b.onclick = () => pcPhonePair());
  $$("[data-pc-rpforget]").forEach((b) => b.onclick = () => pcRemoteForget());
  $$("[data-pc-rpplay]").forEach((b) => b.onclick = () => pcRemotePlay());
  $$("[data-pc-rpinvite]").forEach((b) => b.onclick = () => pcRemoteInvite());
  $$("[data-pc-rpinvites]").forEach((b) => b.onclick = () => pcRemoteInvites());
  $$("[data-pc-rproom]").forEach((b) => b.onclick = () => pcRemoteRoom());  // C29b
  $$("[data-pc-rpid]").forEach((b) => b.onclick = async () => {
    const u = PC.rp && (PC.rp.accounts || [])[PC.rp.user], id = u && pcRemoteId(u.account_id);
    if (!id) { toast(T("Ce compte n'a pas d'identifiant : activez-le d'abord.")); return; }
    await ask(id, `<p>${esc(T("Identifiant de %s pour l'appli cliente (Base64). Ne le montrez pas : il désigne votre compte.", u.name))}</p>`, T("Fermer"), "");
  });
  $$("[data-pc-send]").forEach((b) => b.onclick = () => pcSendGame(b.dataset.pcSend));
  $$("[data-pc-sess]").forEach((b) => b.onclick = () => pcOpenSessions(b.dataset.id, b.dataset.pcSess, b.dataset.title || "", b.dataset.who || ""));
  $$("[data-pc-free]").forEach((b) => b.onclick = () => pcFreeHere(b.dataset.pcFree));
  $$("[data-pc-sendsave]").forEach((b) => b.onclick = () => pcSendSave(b.dataset.pcSendsave));
  $$("[data-pc-auto]").forEach((b) => b.onclick = () => pcEditAuto(Number(b.dataset.pcAuto)));
  $$("[data-pc-autocancel]").forEach((b) => b.onclick = async () => {
    const a = (PC.autos || [])[Number(b.dataset.pcAutocancel)];
    if (!a || !a.id) return;
    try { await post(`/plans/${encodeURIComponent(a.id)}/cancel-tonight`, {}); toast(T("Annulée pour cette fois")); } catch (e) { toast(e.message); }
    await pcLoadAutos(); centerDraw();
  });
  $$("[data-pc-step]").forEach((b) => b.onclick = () => pcStartGo(b.dataset.pcStep));  // 2/12 : Commencer, « Voir »
  if (PC.settingsAt && !PC.welcomeSeen) {  // 2/12 : plus de page « Bienvenue » ; marquée vue une fois (son contenu : Paramètres › Commencer)
    PC.welcomeSeen = true; pcLocal("pc-welcome", "1");
    post("/settings", { center_welcome_seen: true }).catch(() => null);
  }
  $$("[data-pc-back-settings]").forEach((b) => b.onclick = () => { PC.view = PC.prevView || "consoles"; centerView(); });
  $$("[data-pc-snd]").forEach((el) => el.onchange = async () => {
    const st = PC.settings || {}, key = el.dataset.pcSnd, val = key === "volume" ? Number(el.value) : el.checked;
    PC.settings = { ...st, [key]: val };
    try { await post("/settings", { [key]: val }); } catch (e) { toast(e.message); }
    centerDraw();
  });
  $$("#pc-lang").forEach((el) => el.onchange = () => setLanguage(el.value));
  $$("[data-pc-sec]").forEach((b) => b.onclick = () => { PC.setSec = Number(b.dataset.pcSec); centerDraw(); });
  $$("[data-pc-nrule]").forEach((el) => el.onchange = async () => {
    const k = el.dataset.pcNrule, v = k === "from" || k === "to" ? Number(el.value) : el.value === "true";
    try { const j = await post("/notices/rules", { [k]: v }); PC.noticeRules = (j && j.rules) || PC.noticeRules; toast(T("Enregistré")); } catch (e) { toast(e.message); }
    centerDraw();
  });
  $$("[data-pc-set]").forEach((el) => el.onchange = async () => {  // Affichage, Comportement, Mises à jour : enregistré tout de suite
    const key = el.dataset.pcSet, val = JSON.parse(el.value);
    PC.settings = { ...(PC.settings || {}), [key]: val };
    try { await post("/settings", { [key]: val }); } catch (e) { toast(e.message); }
    centerDraw();
  });
  $$("[data-pc-upcheck]").forEach((b) => b.onclick = async () => {
    b.disabled = true; toast(T("Recherche des mises à jour…"));
    try { await post("/update/check", {}); } catch (e) { toast(e.message); }
    setTimeout(async () => { try { PC.suite = await api("/apps/suite"); PC.suiteAt = Date.now(); } catch (e) {} if (PC.view === "settings") centerDraw(); }, 4000);
  });
  $$("[data-pc-theme]").forEach((b) => b.onclick = async () => {
    document.documentElement.dataset.theme = b.dataset.pcTheme;
    try { await post("/settings", { theme: b.dataset.pcTheme }); } catch (e) { toast(e.message); }
    centerDraw();
  });
  $$("[data-pc-nettest]").forEach((b) => b.onclick = async () => {
    b.disabled = true; toast(T("Test en cours…"));
    try { PC.netTest = await api("/network/test"); } catch (e) { toast(e.message); }
    centerDraw();
  });
  $$("[data-pc-gf]").forEach((b) => b.onclick = () => { PC.gfilter = Number(b.dataset.pcGf); centerDraw(); });
  $$("[data-pc-groups]").forEach((b) => b.onclick = pcManageGroups);
  $$("[data-pc-invite]").forEach((b) => b.onclick = pcInvite);
  $$("[data-pc-queue]").forEach((b) => b.onclick = () => { PC.offerView = "queue"; centerDraw(); });
  $$("[data-pc-host]").forEach((b) => b.onclick = () => { const h = (PC.hosts || [])[Number(b.dataset.pcHost)]; if (!h) return; PC.offerView = "send"; PC.sendHost = h.instance; pcLoadSendables(h); });
  $$("[data-pc-oback]").forEach((b) => b.onclick = () => { PC.offerView = ""; centerDraw(); });
  $$("[data-pc-inoffer]").forEach((b) => b.onclick = () => { const o = pcWaitingIn()[Number(b.dataset.pcInoffer)]; if (o) pcIncoming(o); });
  $$("[data-pc-propose]").forEach((b) => b.onclick = () => { const h = (PC.hosts || []).find((x) => x.instance === PC.sendHost), x = (PC.sendables || [])[Number(b.dataset.pcPropose)]; if (h && x) pcPropose(h, x); });
  $$("[data-pc-osend]").forEach((b) => b.onclick = () => { const o = (PC.offersOut || []).find((x) => x.id === b.dataset.pcOsend); if (o) pcOfferSend(o, (PC.hosts || []).find((x) => x.instance === o.instance)); });
  $$("[data-pc-friend]").forEach((r) => r.onclick = () => { const i = Number(r.dataset.pcFriend); PC.friendOpen = PC.friendOpen === i ? -1 : i; centerDraw(); });
  $$("[data-pc-fact]").forEach((b) => b.onclick = (ev) => { ev.stopPropagation(); pcFriendAct(b.dataset.pcFact); });
  $$("[data-pc-gv]").forEach((b) => b.onclick = () => { PC.gview = Number(b.dataset.pcGv); centerDraw(); });
  $$("[data-pc-gfilter]").forEach((el) => el.onchange = () => { PC.gview = Number(el.value); centerDraw(); });  // C34
  $$("[data-pc-act]").forEach((b) => b.onclick = () => pcAct(b.dataset.pcAct, b.dataset.id || ""));
  keep();  // focus et défilement d'avant la reconstruction
}

// « À faire » : calculé de ce qui est déjà relevé (aucun appel en plus) ; chaque alerte ouvre l'écran qui règle le problème.
// C22 étape 1 : regarder une autre PS5 (comme la télé) : la question (« Annuler » d'abord), l'état lu chaque seconde, puis
// la page de jeu en spectateur (le navigateur décode). « Arrêter » ferme la session.
async function pcWatch(c) {
  const name = pcName(c), game = (c.fg && c.fg.title) || "";
  // 1/12 (C22 §3) : liaison faible (C29c) : dit avant, et 540p proposé pour cette fois (comme la télé).
  const weak = !!(c.link && c.link.level === 3), pq = pcOpt("center_play_q", 720);
  const btns = [["no", T("Annuler"), "secondary"]];
  if (weak && pq > 540) btns.push(["low", T("Regarder en 540p"), "secondary"]);
  btns.push(["go", T("Regarder"), "primary"]);
  const v = await pcChoose(T("Regarder « %s » sur %s ?", game, name), `<p>${esc(T("Le joueur sur %s reçoit une demande et l'accepte. Votre manette n'est jamais envoyée.", name))}</p>${weak ? `<p class="warn">${esc(T("Liaison faible : l'image peut saccader"))}</p>` : ""}`, btns, "no", "no");
  if (v !== "go" && v !== "low") return;
  try { await post("/watch/start", { instance: c.id, q: v === "low" ? 540 : pq }); } catch (e) { toast(e.message); return; }
  const say = (w) => {
    if (w.state === "waiting") return T("En attente de l'accord sur %s…", name);
    if (w.state === "connecting") return T("Connexion à %s…", name);
    if (w.state === "live") return T("En direct") + " · " + T("%d images reçues", w.frames || 0);
    if (w.state === "slow") return T("Liaison lente…");
    return w.reason || T("La liaison est perdue");
  };
  let open = true;
  const tick = async () => {
    while (open) {
      const w = await api("/watch").catch(() => ({ state: "ended" }));
      const el = document.querySelector("[data-pc-watch-state]");
      if (el) el.textContent = say(w);
      const go = document.querySelector("[data-pc-watch-page]");
      if (go) go.hidden = !(w.state === "live" || w.state === "slow");
      if (!el || ["refused", "ended", "idle"].includes(w.state)) break;
      await new Promise((r) => setTimeout(r, 1000));
    }
  };
  setTimeout(() => {
    $$("[data-pc-watch-page]").forEach((b) => b.onclick = async () => { try { const r = await post("/watch/page"); window.open(r.url, "_blank", "noopener"); } catch (e) { toast(e.message); } });
    tick();
  }, 0);
  await ask(T("Regarder la partie…"), `<p><b data-pc-watch-state>${esc(T("En attente de l'accord sur %s…", name))}</b></p><p><button class="primary" data-pc-watch-page hidden>${esc(T("Ouvrir la page de jeu (spectateur)"))}</button></p>`, T("Arrêter"), "");
  open = false;
  post("/watch/stop").catch(() => null);
}
// C30 (voie A) : la barre d'infos en jeu des outils installés (PrefBar, onionHEN), en un texte.
function pcOnionRow() {  // 30/11 : Paramètres › Affichage › Réglages d'onionHEN (l'écran, comme à la télé)
  return `<div class="pc-row"><div><b>${esc(T("Réglages d'onionHEN"))}</b><small>${esc(T("ventilateurs, barre en jeu, raccourcis, écran d'accueil"))}</small></div><div class="pc-right"><button class="secondary small" data-hub="onion">${esc(T("Ouvrir"))}</button></div></div>`;
}
function pcOverlayRow() {  // Paramètres › Affichage : ce qui est installé ; onionHEN se règle par son fichier (essai à faire)
  if (PC.overlay === undefined) { hubEssaisLoad(); PC.overlay = null; api("/overlay").then((j) => { PC.overlay = j || {}; }).catch(() => { PC.overlay = {}; }).finally(() => { if (PC.view === "settings") centerDraw(); }); }
  const j = PC.overlay, o = j && Array.isArray(j.tools) ? j.tools.find((t) => t.id === "onionhen" && t.installed) : null, p = j && Array.isArray(j.tools) ? j.tools.find((t) => t.id === "prefbar" && t.installed) : null;
  const btn = o ? `<button class="secondary small" data-pc-overlay="${o.enabled ? "0" : "1"}">${esc(o.enabled ? T("Couper la barre d'onionHEN") : T("Allumer la barre d'onionHEN"))}${j.toggle_on ? "" : " · " + esc(T("essai à faire"))}</button>` : "";
  return `<div class="pc-row"><div><b>${esc(T("Barre d'infos en jeu"))}</b><small>${esc(j === null ? T("Lecture…") : pcOverlayText(j))}</small>${p ? `<small class="muted">${esc(T("PrefBar : triple appui sur le pavé tactile pendant une partie pour la montrer ou la cacher."))}</small>` : ""}${o && !j.toggle_on ? `<small class="muted">${esc(T("Le réglage d'onionHEN est en essai : activez-le ici d'abord."))}</small> ${hubEssaiBtn("overlay_toggle")}` : ""}</div><div class="pc-right">${btn}</div></div>`;
}
function pcOverlayText(j) {
  if (!j || !Array.isArray(j.tools)) return T("Barre d'infos en jeu : à vérifier (moteur plus ancien)");
  const found = j.tools.filter((t) => t.installed).map((t) => T("%s installé", t.name) + (typeof t.enabled === "boolean" ? " · " + (t.enabled ? T("barre allumée") : T("barre coupée")) : ""));
  return found.length ? T("%s : %s", T("Barre d'infos en jeu"), found.join(", ")) : T("Barre d'infos en jeu : aucun outil installé (PrefBar, onionHEN)");
}
// E12 (C25) : les 5 étapes de « Commencer », d'après ce qui est déjà lu (aucune lecture de plus).
function pcStartList() {
  const list = PC.consoles || [], me = list.find((c) => c.here) || {};
  const rules = ((PC.homeFamily || {}).players || []).some((p) => (p.daily_minutes || 0) > 0 || Object.keys(p.slots || {}).length || (p.blocked || []).length);
  return [["Jumeler une autre PS5", list.some((c) => !c.here)], ["Associer un téléphone", (PC.phones || 0) > 0], ["Installer Backup Center", me.bcApp !== ""],
    ["Inviter un ami", (PC.friends || []).length > 0], ["Régler le contrôle parental", rules]];
}
// La tuile « Commencer » de l'Accueil : la page Paramètres › Commencer (2/12, comme la télé et Backup Center).
function pcStart() {
  PC.prevView = PC.view === "settings" ? PC.prevView : PC.view;
  PC.view = "settings"; PC.setSec = 0; PC.sheet = null; PC.sess = null; PC.dep = null; PC.rp = null; HUB.open = ""; HUB.view = ""; centerView();
}
// Pourquoi chaque étape (sa ligne d'aide entière), les mêmes mots que la télé.
const pcStartWhy = (i) => [T("Jumelez vos autres PS5 dans Backup Center (Appareils › PlayStation 5) : elles apparaîtront ici, avec leur espace libre, ce qui tourne et leurs mises à jour."),
  T("Un code QR et un code à 6 chiffres : PS5 Center et Backup Center s'ouvrent sur le téléphone, sans rien installer."),
  T("Backup Center protège vos jeux et vos parties : sauvegardes, copies, restauration. Deux applis distinctes, le même moteur."),
  T("Des droits limités à la console d'un ami, jusqu'à une date choisie."), T("Temps de jeu par jour, plages horaires et jeux bloqués, pour chaque joueur.")][i];
// « Voir » d'une carte de Commencer : l'écran de l'étape (rien n'est fait sans vous).
async function pcStartGo(v) {
  if (v === "maison") { PC.view = "consoles"; PC.sheet = null; centerView(); return; }
  if (v === "first") { pcFirstReview(); return; }  // 2/12 : Revoir l'écran de départ
  if (v === "off" || v === "on") {
    try { await post("/settings", { center_start_off: v === "off" }); PC.settings = { ...(PC.settings || {}), center_start_off: v === "off" }; toast(v === "off" ? T("Retrouvez-la dans Paramètres › Commencer") : T("La carte revient sur l'Accueil")); } catch (e) { toast(e.message); }
    centerDraw(); return;
  }
  const me = (PC.consoles || []).find((c) => c.here) || {};
  if (v === "s0") await ask(T("Jumeler une autre PS5"), `<p>${esc(me.bcApp === "" ? T("Installez d'abord Backup Center (fiche de cette PS5) : c'est lui qui jumelle vos autres PS5 (Appareils › PlayStation 5).") : T("Jumelez vos autres PS5 dans Backup Center (Appareils › PlayStation 5) : elles apparaîtront ici, avec leur espace libre, ce qui tourne et leurs mises à jour."))}</p>`, T("Fermer"), "");
  else if (v === "s1") pcGoView("h:help");
  else if (v === "s2") pcSuiteOffer(me);
  else if (v === "s3") { PC.view = "friends"; PC.sheet = null; centerView(); }
  else if (v === "s4") pcGoView("h:players");
}
// Pour l'extracteur : les noms des étapes (pcStartList les traduit par T(n)).
function pcStartTexts() { return [T("Jumeler une autre PS5"), T("Associer un téléphone"), T("Installer Backup Center"), T("Inviter un ami"), T("Régler le contrôle parental")]; }
function pcTodos(list) {
  const me = list.find((c) => c.here) || {}, out = [], now = Date.now() / 1000;
  const myBc = me.bcApp || "", myPc = me.pc || "";
  list.forEach((c) => {
    const name = pcName(c);
    if (c.online && c.space && c.space.total && (c.space.free < c.space.total / 10 || c.space.free < 20e9))
      out.push({ kind: 0, c, title: T("%s : disque presque plein", name), line: T("%s libres sur %s", pcSize(c.space.free), pcSize(c.space.total)), warn: true });
    if (!c.here && !c.online && c.last_seen > 0 && now - c.last_seen > 3 * 86400)
      out.push({ kind: 1, c, title: T("%s injoignable depuis %d jours", name, Math.floor((now - c.last_seen) / 86400)), line: T("vue %s", pcAgo(c.last_seen)) });
    if (!c.here && c.online && c.bc && pcCmp(c.bc, PC.version) < 0)
      out.push({ kind: 2, c, title: T("Moteur plus ancien sur %s", name), line: pcVer(c.bc, PC.version), warn: true });
    if (!c.here && c.online && c.bcApp && myBc && pcCmp(c.bcApp, myBc) < 0)
      out.push({ kind: 3, c, title: T("Backup Center à mettre à jour sur %s", name), line: pcVer(c.bcApp, myBc), warn: true });
    if (!c.here && c.online && c.pc && myPc && pcCmp(c.pc, myPc) < 0)
      out.push({ kind: 4, c, title: T("PS5 Center à mettre à jour sur %s", name), line: pcVer(c.pc, myPc), warn: true });
    if (c.online && c.rulesRefused > 0)
      out.push({ kind: 7, c, title: T("%s : des règles n'ont pas pu agir", name), line: T("Quand… alors… · %d en 24 h", c.rulesRefused), warn: true });
    if (c.online && c.fullAt > 0 && now - c.fullAt > 30 * 86400)  // ancienne seulement : une console neuve n'est pas harcelée
      out.push({ kind: 9, c, title: T("Sauvegarde complète ancienne sur %s", name), line: T("la dernière : %s", pcAgo(c.fullAt)), warn: true });
    const av = c.here ? pcNewer("PPSA99951") : "";  // 1/12 : PS5 Center, une version plus récente ici (comme la bulle de Backup Center)
    const ie = (((PC.suite || {}).PPSA99951 || {}).update || {}).install_error || "";  // 0.6.18 : l'installation ratée en fond, dite
    if (av) out.push({ kind: 14, c, title: T("PS5 Center : mise à jour %s disponible", av), line: ie ? T("Installation impossible : %s", T(ie)) : pcOpt("update_auto_install", false) ? T("Installation automatique, jamais pendant une partie") : T("Croix : l'installer (jamais pendant une partie)"), warn: true });
  });
  if (!pcOpt("center_start_off", false)) {  // E12 (C25) : « Commencer » tant qu'il reste une étape (comme la télé et Backup Center)
    const st = pcStartList(), left = st.filter((x) => !x[1]);
    if (left.length) out.unshift({ kind: 13, c: {}, title: T("Commencer · Encore %d étapes", left.length), line: T("Prochaine : %s", T(left[0][0])) });
  }
  const night = (PC.homeNight || {}).active;  // C18 : la soirée en cours
  if (night) out.unshift({ kind: 12, c: {}, title: T("Soirée en cours : %s", night.name || night.title_id), line: T("Le récap par PS5 et par joueur") });  // en tête, comme la télé
  const unsaved = (PC.games || []).filter(pcUnsaved).length;  // jeux déjà lus : rien de plus n'est demandé
  if (unsaved) out.push({ kind: 8, c: {}, title: T("%d jeu(x) à sauvegarder", unsaved), line: T("Jeux › À sauvegarder"), warn: true });
  {  // 1/12 (propriétaire, comme Backup Center) : des notifications pas encore vues (la plus récente d'abord), en alerte si grave
    const un = ((PC.homeNotices || {}).items || []).filter((x) => !x.read), graves = un.filter((x) => x.grave).length;
    if (un.length) out.push({ kind: 11, c: {}, title: T("Notifications · %d non lue(s)", un.length), line: graves ? T("dont %d grave(s)", graves) + " · " + un[0].title : un[0].title, warn: graves > 0 });
    // C24 « Installer Backup Center » : plus une carte d'À faire (29/11) : la tuile de l'appli sœur la remplace ; l'étape reste dans Commencer.
  }
  if (pcWaitingIn().length) out.push({ kind: 6, c: {}, title: T("%d propositions d'amis à accepter", pcWaitingIn().length), line: T("Rien n'arrive sans votre accord"), warn: true });
  (PC.friends || []).forEach((f) => {  // l'accès d'un ami finit dans la semaine
    if (f.expires > now && f.expires - now < 7 * 86400)
      out.push({ kind: 5, c: {}, title: T("Accès de %s : fin dans %d jours", f.name || T("Ami"), Math.ceil((f.expires - now) / 86400)), line: pcRights(f.rights) });
  });
  return out;
}

// Jeux › « Sauvegarder sa partie… » (bloc 4), comme la télé : cette PS5 si elle a la partie, sinon la première de nos
// PS5 allumées qui l'a (jamais un ami) ; la même copie que Backup Center, vers l'endroit choisi dans Backup Center.
function pcSaveSrc(g) {
  const ok = (g.where || []).filter((w) => w.save > 0 && w.item && PC.consoles[w.i] && PC.consoles[w.i].online);
  return ok.find((w) => PC.consoles[w.i].here) || ok[0] || null;
}
// L'endroit de Backup Center sur cette PS5 (Où ranger ; « auto » = premier USB, sinon l'interne, comme le moteur), ou
// null : alors on renvoie vers « Où ranger », sans deviner. Lu à la demande.
async function pcBackupPlace() {
  const [st, pl] = await Promise.all([api("/settings"), api("/places")]);
  const want = (st && st.default_place) || "auto", list = pl || [];
  return want === "auto" ? list.find((x) => x.type === "usb") || list.find((x) => x.type === "internal") || null : list.find((x) => x.id === want) || null;
}
const pcNoPlace = (who) => pcChoose(T("Aucun endroit de sauvegarde"), `<p>${esc(T("Choisissez-en un dans Backup Center sur %s : Paramètres › Où ranger. Rien n'a été lancé.", who))}</p>`, [["ok", T("Fermer"), "primary"]], "ok", "ok");
// À sauvegarder : les jeux montrés dont la partie est sur CETTE PS5 (comme la télé).
function pcManyHere(list) {
  const hereIdx = (PC.consoles || []).findIndex((c) => c.here);
  return list.map((g) => ({ g, w: g.where.find((w) => w.i === hereIdx && w.save > 0 && w.item) })).filter((x) => x.w);
}
async function pcSaveMany() {  // une sauvegarde par jeu, l'une après l'autre, vers l'endroit de Backup Center montré avant
  const hereIdx = (PC.consoles || []).findIndex((c) => c.here), me = PC.consoles[hereIdx], who = me ? pcName(me) : T("Cette PS5");
  const todo = pcManyHere((PC.games || []).filter(pcUnsaved));
  if (!todo.length) return;
  let p;
  try { p = await pcBackupPlace(); } catch (e) { toast(e.message); return; }
  if (!p) { pcNoPlace(who); return; }
  const open = todo.find((x) => me && me.fg && me.fg.game && me.fg.tid === x.g.tid);
  const names = todo.slice(0, 6).map((x) => x.g.title).join(", ") + (todo.length > 6 ? ", …" : "");
  const note = (open ? T("« %s » est ouvert : comme dans Backup Center, la copie se fait quand même. Elle prend la partie telle que le jeu l'a enregistrée ; ce qu'il n'a pas encore enregistré n'y sera pas.", open.g.title) + " " : "") + T("Vers %s, l'endroit choisi dans Backup Center (Où ranger). Une sauvegarde par jeu, l'une après l'autre, suivies dans Tâches : %s.", p.label || p.id, names);
  if (await pcChoose(T("Sauvegarder ces parties (%d) ?", todo.length), `<p>${esc(note)}</p>`, [["go", T("Sauvegarder"), "primary"], ["no", T("Annuler")]], "no", "no") !== "go") return;
  let failed = 0;
  for (const x of todo) {
    try { await post("/tasks", { type: "backup", item: x.w.item, parts: ["save"], place: p.id }); }
    catch (e) { if (/destination introuvable/.test(e.message || "")) { pcNoPlace(who); return; } failed++; }
  }
  toast(failed ? T("Sauvegardes lancées : %d, refusées : %d", todo.length - failed, failed) : T("Sauvegardes lancées : %d", todo.length));
}
async function pcSaveNow(g) {  // comme la télé : la destination de Backup Center, le jeu ouvert dit, jamais deviner
  const w = pcSaveSrc(g);
  if (!w) return;
  const c = PC.consoles[w.i], who = pcName(c), open = !!(c.fg && c.fg.game && g.tid && c.fg.tid === g.tid);
  const noPlace = () => pcNoPlace(who);
  let place = "", label = "";
  if (c.here) {
    let p;
    try { p = await pcBackupPlace(); } catch (e) { toast(e.message); return; }
    if (!p) { noPlace(); return; }
    place = p.id; label = p.label || p.id;
  }
  const note = (open ? T("« %s » est ouvert : comme dans Backup Center, la copie se fait quand même. Elle prend la partie telle que le jeu l'a enregistrée ; ce qu'il n'a pas encore enregistré n'y sera pas.", g.title) + " " : "") + (c.here
    ? T("Vers %s, l'endroit choisi dans Backup Center (Où ranger), comme une sauvegarde faite là-bas. Suivi dans Tâches.", label)
    : T("Vers l'endroit choisi dans Backup Center sur %s (Où ranger). Les actions sont faites par %s ; elles apparaissent dans Tâches.", who, who));
  const r = await pcChoose(T("Sauvegarder la partie de « %s » ?", g.title), `<p>${esc(note)}</p>`, [["go", T("Sauvegarder"), "primary"], ["no", T("Annuler")]], "no", "no");
  if (r !== "go") return;
  try {
    if (c.here) await post("/tasks", { type: "backup", item: w.item, parts: ["save"], place });
    else await post("/link/peer-action", { instance: c.id, action: "backup_saves", item: w.item });
    toast(c.here ? T("Sauvegarde de %s lancée", g.title) : T("%s : sauvegarde de %s lancée là-bas", who, g.title));
  } catch (e) { if (/destination introuvable/.test(e.message || "")) noPlace(); else toast(e.message); }
}
// Tour de contrôle (bloc 1) : le rapport de toutes les PS5 (version, place, santé, tâches, dernière sauvegarde complète),
// en JSON ou en texte lisible, enregistré par le navigateur. Lu une fois, sur demande, une PS5 à la fois ; rien qui
// identifie un compte PSN : ni comptes, ni joueurs, ni titres ou erreurs de tâches (ils peuvent porter un nom de profil).
async function pcReport() {
  const kind = await pcChoose(T("Rapport de vos PS5"), `<p>${esc(T("Version, place libre, santé, tâches et dernière sauvegarde complète de chaque PS5. Aucun compte ni joueur n'y figure."))}</p>`,
    [["json", "JSON", "primary"], ["txt", T("Texte")], ["no", T("Annuler")]], "no", "no");
  if (kind !== "json" && kind !== "txt") return;
  PC.reportBusy = true; centerDraw();
  try {
    const out = [];
    if (!PC.games) await pcLoadGames();  // « À sauvegarder » : les jeux déjà lus par l'onglet Jeux, sinon lus une fois ici
    for (const [i, c] of (PC.consoles || []).entries()) {
      const todo = c.online ? (PC.games || []).filter((g) => pcUnsaved(g) && g.where.some((w) => w.i === i && w.save > 0)).map((g) => g.title) : null;  // titres de jeux seulement
      const q = (w, here) => (c.here ? api(here) : api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=${w}`)).catch(() => null);
      const h = c.online ? await q("health", "/health") : null, t = c.online ? await q("tasks-summary", "/tasks/summary") : null;
      const st = c.online ? await q("start", "/start") : null, full = ((st && st.steps) || []).find((x) => x.id === "full") || null;  // notée par cette PS5, gardée en mémoire : rien n'est relu
      const week = Date.now() / 1000 - 7 * 86400, recent = ((t && t.recent) || []).filter((x) => (x.finished || x.created || 0) >= week);
      out.push({
        name: pcName(c), this_ps5: !!c.here, online: !!c.online, last_seen: c.here || c.online ? null : c.last_seen || null,
        system: c.firmware || null, backup_center: c.bc || null, ps5_center: c.pc || null,
        space: c.space && c.space.total ? { free: c.space.free, total: c.space.total } : null,
        disks: h ? (h.disks || []).filter((d) => d.total > 0).map((d) => ({ label: d.label, free: d.free, total: d.total })) : null,
        health: h ? { cpu_temp: h.cpu_temp ?? null, soc_temp: h.soc_temp ?? null, uptime_s: h.uptime ?? null, sensors: !!h.sensors, notes: (h.notes || []).map((n) => ({ key: n.key, what: n.what || "" })) } : null,
        to_back_up: todo ? { count: todo.length, titles: todo } : null,
        tasks: t ? { running: (t.live || []).filter((x) => x.state === "running").length, waiting: (t.live || []).filter((x) => x.state !== "running").length,
          failed_7d: recent.filter((x) => x.state === "failed").length, done_7d: recent.filter((x) => x.state === "done").length } : null,
        last_full_backup: full && full.at ? { at: full.at, place: full.where || null, verified: !!full.verified, old: !!full.old } : full ? { at: null } : null,
      });
    }
    const made = Math.floor(Date.now() / 1000);
    let text;
    if (kind === "json") text = JSON.stringify({ format: "ps5-center-report", made, consoles: out }, null, 1);
    else {
      const L = [T("Rapport de vos PS5"), `${pcDate(made)} ${new Date(made * 1000).toTimeString().slice(0, 5)}`, ""];
      const deg = (v) => (v == null ? "—" : `${v} °C`);
      for (const x of out) {
        L.push(`== ${x.name}${x.this_ps5 ? " (" + T("cette PS5") + ")" : ""} ==`);
        L.push(T("État : %s", x.online ? T("allumée") : x.last_seen ? T("éteinte, vue %s", pcAgo(x.last_seen)) : T("éteinte")));
        L.push(T("Système : %s", x.system || "—") + " · Backup Center " + (x.backup_center || "—") + " · PS5 Center " + (x.ps5_center || "—"));
        if (x.disks && x.disks.length) x.disks.forEach((d) => L.push(T("Place : %s", `${pcPlaceText(d.label)} — ${T("%s libres sur %s", pcSize(d.free), pcSize(d.total))}`)));
        else L.push(T("Place : %s", x.space ? T("%s libres sur %s", pcSize(x.space.free), pcSize(x.space.total)) : "—"));
        if (x.health) L.push(T("Santé : %s", x.health.sensors ? `CPU ${deg(x.health.cpu_temp)} · SoC ${deg(x.health.soc_temp)}` : T("capteurs en essai, désactivés")) + (x.health.notes.length ? " · " + T("à regarder : %s", x.health.notes.map((n) => n.key === "disk" ? T("disque presque plein (%s)", T(n.what)) : n.key === "hot" ? T("chaleur") : n.key === "uptime" ? T("allumée depuis longtemps") : n.key).join(", ")) : ""));
        else L.push(T("Santé : %s", "—"));
        L.push(T("Tâches : %s", x.tasks ? T("%d en cours, %d en attente, %d échouées et %d finies sur 7 jours", x.tasks.running, x.tasks.waiting, x.tasks.failed_7d, x.tasks.done_7d) : "—"));
        if (x.to_back_up) L.push(T("À sauvegarder : %s", !x.to_back_up.count ? T("rien") : x.to_back_up.count + " (" + x.to_back_up.titles.slice(0, 10).join(", ") + (x.to_back_up.count > 10 ? ", …" : "") + ")"));
        const fb = x.last_full_backup;
        L.push(T("Dernière sauvegarde complète : %s", !fb ? "—" : !fb.at ? T("aucune") : [pcDate(fb.at), fb.place, fb.verified ? T("vérifiée") : "", fb.old ? T("ancienne") : ""].filter(Boolean).join(" · ")));
        L.push("");
      }
      text = L.join("\r\n") + "\r\n";
    }
    const u = URL.createObjectURL(new Blob([text], { type: kind === "json" ? "application/json" : "text/plain;charset=utf-8" })), a = document.createElement("a");
    a.href = u; a.download = "rapport-ps5." + kind; a.click();
    setTimeout(() => URL.revokeObjectURL(u), 5000);
    toast(T("Rapport enregistré"));
  } catch (e) { toast(e.message); }
  PC.reportBusy = false; centerDraw();
}
// Paramètres › Réseau : Tailscale « à côté » (docs/ETUDE-tailscale-26-11.md, voie A), comme la télé. Une aide seulement :
// rien n'est installé ni lu sur la PS5 ; l'adresse est celle de cette page.
function pcTailscaleHelp() {
  const host = location.hostname, v4 = /^\d+\.\d+\.\d+\.\d+$/.test(host);
  const net = v4 ? host.replace(/\.\d+$/, ".0/24") : T("le réseau de la maison"), url = v4 ? `http://${host}:52372` : T("l'adresse de PS5 Center");
  const lines = T("Rien n'est installé sur la PS5 : Tailscale tourne sur un appareil de la maison, toujours allumé.\n1. Installez Tailscale sur un ordinateur, un NAS ou un routeur compatible.\n2. Activez-y le routeur de sous-réseau pour %s, puis approuvez-le dans la console d'administration de Tailscale.\n3. Installez Tailscale sur votre téléphone, avec le même compte.\n4. Hors de la maison, ouvrez %s.\nPS5 Center ne voit ni votre compte Tailscale ni ses clés. Entre deux maisons, utilisez plutôt « PS5 à distance ».", net, url).split("\n");
  return `<details class="pc-hubcard"><summary><b>${esc(T("Accéder de partout (Tailscale)"))}</b> · <small>${esc(T("une aide : rien n'est installé sur la PS5"))}</small></summary><h3>${esc(T("Accéder de partout avec Tailscale"))}</h3>${lines.map((l) => `<p>${esc(l)}</p>`).join("")}</details>`;
}
// C26 : l'Accueil (Aperçu) — qui joue, « À faire », les dernières notifications, « Joué cette semaine » (comme la télé).
// C17 : personne ne joue : le dernier jeu de chaque joueur de cette PS5 (3 au plus), « Reprendre » par le lancement existant.
function pcResumeList() {  // 1/12 (C17) : sur toutes les PS5 ; un joueur qui joue quelque part n'a pas de carte ; sa partie la plus récente
  const fams = [["", PC.homeFamily || {}], ...(PC.consoles || []).filter((c) => !c.here && c.online).map((c) => [c.id, (PC.homeFamilyPeers || {})[c.id] || {}])];
  const busy = new Set(fams.flatMap(([, f]) => (f.players || []).filter((p) => p.open).map((p) => p.name)));
  const all = fams.flatMap(([inst, f]) => (f.players || []).filter((p) => !p.open && !busy.has(p.name) && (p.recent || []).length && p.recent[0].title_id && p.recent[0].name)
    .map((p) => ({ tid: p.recent[0].title_id, game: p.recent[0].name, player: p.name, last: p.recent[0].last || 0, inst }))).sort((a, b) => b.last - a.last);
  const seen = new Set();
  return all.filter((r) => !seen.has(r.player) && seen.add(r.player)).slice(0, 3);
}
function pcResumeHtml() {
  const rs = pcResumeList();
  if (!rs.length) return "";
  return rs.map((r) => {
    const c = r.inst ? (PC.consoles || []).find((x) => x.id === r.inst) : null, g = (PC.games || []).find((x) => x.tid === r.tid);
    const where = c ? T("sur %s", pcName(c)) : T("sur cette PS5"), saved = g && g.saved;
    return `<button class="pc-card pc-click" data-pc-resume="${esc(r.tid)}" data-game="${esc(r.game)}" data-inst="${esc(r.inst || "")}">${pcOpt("center_covers", true) !== false ? pcCover(r.tid, r.game, "game_ps5", 96) : ""}<div class="pc-body"><div class="pc-name">${esc(T("Reprendre %s", r.game))}</div><div class="pc-line">${esc(r.player + (r.last ? " · " + pcAgo(r.last) : "") + " · " + where)}</div><div class="pc-line ${saved ? "ok" : "warn"}">${esc(saved ? T("partie copiée %s", pcAgo(saved)) : T("partie jamais copiée"))}</div></div></button>`;
  }).join("");
}
async function pcResume(tid, game, inst) {
  const c = inst ? (PC.consoles || []).find((x) => x.id === inst) : null;
  if (inst) {  // C17 : sur une PS5 jumelée, par la liaison ; elle garde ses règles (Lancer en essai, jamais pendant une partie)
    if (!(await ask(T("Reprendre %s ?", game), `<p>${esc(T("Le jeu se lance sur %s. Jamais pendant une partie.", c ? pcName(c) : inst))}</p>`, T("Lancer"), T("Annuler")))) return;
    await pcRun("/link/launch-app", { instance: inst, title_id: tid }, (r) => { PC.launchedOn = { ...(PC.launchedOn || {}), [inst]: tid };  // 0.6.18 : Revenir, là-bas aussi
      return (r || {}).already ? T("%s était déjà ouverte : elle passe au premier plan.", game) : T("%s se lance…", game); });
    return;
  }
  if (!(await ask(T("Reprendre %s ?", game), `<p>${esc(T("Le jeu se lance sur cette PS5. Jamais pendant une partie."))}</p>`, T("Lancer"), T("Annuler")))) return;
  // C29g : le joueur au premier plan a demandé une copie de sa partie d'abord ; une notification de la PS5 dit la suite.
  await pcRun("/launch-app", { title_id: tid }, (r) => { PC.launched = tid;  // 0.6.15 : « Revenir à PS5 Center » ensuite (seulement pour celle-ci)
    return (r || {}).state === "saving" ? T("Votre partie est copiée d'abord, puis %s se lance.", game) : (r || {}).already ? T("%s était déjà ouverte : elle passe au premier plan.", game) : T("%s se lance…", game); });
}
// 29/11 : la tuile de l'appli sœur, toujours là (comme la télé) : « Activer PS5 Backup Center » (installation en un geste,
// le chemin de C24, avancement relu chaque seconde pendant l'installation seulement) ou « Ouvrir » sa page, avec sa version.
// 29/11 : chaque tuile de l'Accueil se masque jusqu'au prochain changement de son contenu (comme △ à la télé) : une signature
// par tuile, gardée dans le moteur (home_ack « pc_home », commune à la télé et au web) ; Paramètres › Notifications les remet.
function pcHidden() { return PC.hiddenAt && Date.now() - PC.hiddenAt < 4000 ? PC.hiddenLocal : (((PC.settings || {}).home_ack || {}).pc_home || []); }
// 1/12 : masquée si sa signature est dans la liste, ou « signature@T » avec T à venir (commun avec Backup Center).
const pcHideBase = (k) => { const a = k.lastIndexOf("@"); return a < 0 ? k : k.slice(0, a); }, pcHideUntil = (k) => { const a = k.lastIndexOf("@"); return a < 0 ? 0 : Number(k.slice(a + 1)) || 0; };
function pcIsHidden(sig) { const now = Date.now() / 1000; return pcHidden().some((k) => k === sig || (pcHideBase(k) === sig && pcHideUntil(k) > now)); }
const pcTodoSig = (t) => "t" + t.kind + "|" + t.title + "|" + t.line;
function pcNoticesSig() { const N = PC.homeNotices || {}, it = (N.items || [])[0]; return "n|" + ((it && it.at) || 0) + "|" + (N.unread || 0); }
function pcSisterSig() { const me = (PC.consoles || []).find((c) => c.here); return "s|" + ((me && me.bcApp) || "") + "|" + ((((PC.suite || {}).PPSA99950 || {}).update || {}).available || ""); }
function pcSisterShown() {  // absente, en cours d'installation, ou une mise à jour : sinon rien à faire, pas de tuile
  if (PC.sisterBusy) return true;
  const me = (PC.consoles || []).find((c) => c.here);
  if (!me || me.bcApp === null) return false;
  if (me.bcApp === "") return true;
  const up = (((PC.suite || {}).PPSA99950) || {}).update || {};
  return up.state === "available" && !!up.available;
}
async function pcHomeHide(sig) {
  const how = await pcChoose(T("Masquer"), "", [["", T("Annuler")], ["change", T("Masquer jusqu'au prochain changement"), "primary"], ["tomorrow", T("Me le rappeler demain")]], "change", "");
  if (!how) return;
  const now = Math.floor(Date.now() / 1000), live = [pcNoticesSig(), pcSisterSig(), ...(PC.todos || []).map(pcTodoSig)];
  const keys = [...pcHidden().filter((k) => pcHideBase(k) !== sig && live.includes(pcHideBase(k)) && (k === pcHideBase(k) || pcHideUntil(k) > now)), how === "tomorrow" ? sig + "@" + (now + 86400) : sig];
  PC.hiddenLocal = keys; PC.hiddenAt = Date.now();
  PC.settings = { ...(PC.settings || {}), home_ack: { ...((PC.settings || {}).home_ack || {}), pc_home: keys } };
  centerDraw();
  toast(how === "tomorrow" ? T("Revient demain") : T("Masquée jusqu'au prochain changement"));
  try { await post("/home-ack", { card: "pc_home", keys }); } catch (e) { toast(e.message); }
}
async function pcHomeUnhide() {
  PC.hiddenLocal = []; PC.hiddenAt = Date.now();
  PC.settings = { ...(PC.settings || {}), home_ack: { ...((PC.settings || {}).home_ack || {}), pc_home: [] } };
  try { await post("/home-ack", { card: "pc_home", keys: [] }); toast(T("Les tuiles masquées reviennent sur l'Accueil")); } catch (e) { toast(e.message); }
  centerDraw();
}
// 1/12 : « Masquer » sur sa tuile (le cadre prend la taille de la tuile ; avant, il prenait la colonne et le bouton flottait à côté).
const pcHideBtn = (sig) => `<button class="secondary small pc-hide" data-pc-hide="${esc(sig)}" title="${esc(T("Masquer jusqu'au prochain changement"))}" aria-label="${esc(T("Masquer jusqu'au prochain changement"))}">${esc(T("Masquer"))}</button>`;
const pcHideTile = (inner, sig) => `<div class="pc-hidewrap">${inner}${pcHideBtn(sig)}</div>`;
function pcSisterHtml() {
  const me = (PC.consoles || []).find((c) => c.here), have = !!me && !!me.bcApp;
  let line = !me || me.bcApp === null ? T("Lecture…") : have ? T("Ouvrir · version %s", me.bcApp) : T("Activer PS5 Backup Center");
  if (PC.sisterBusy) {
    const up = (((PC.suite || {}).PPSA99950) || {}).update || {};
    line = up.bytes_total > 0 && up.bytes_done > 0 ? T("Installation… %d %%", Math.min(100, Math.floor(100 * up.bytes_done / up.bytes_total))) : T("Installation…");
  }
  return `<button class="pc-todo ${have ? "" : "warn"}" data-pc-sister><b>PS5 Backup Center</b><small>${esc(line)}</small><small class="muted">${esc(have ? T("Vos sauvegardes, copies et restaurations") : T("Il protège vos jeux et vos parties"))}</small></button>`;
}
async function pcSisterPoll() {
  if (!PC.sisterBusy) return;
  if (Date.now() - PC.sisterSince > 600000) { PC.sisterBusy = false; toast(T("L'installation n'a pas fini : réessayez depuis l'Accueil")); centerDraw(); return; }
  try {
    PC.suite = await api("/apps/suite"); PC.suiteAt = Date.now();
    const a = PC.suite.PPSA99950 || {}, st = (a.update || {}).state;
    if (a.installed && (st === "installed" || st === "up_to_date")) { PC.sisterBusy = false; toast(T("PS5 Backup Center est activé")); PC.at = 0; await pcLoad(); }
    else if (st === "error") { PC.sisterBusy = false; toast(T("Activation impossible : %s", (a.update || {}).message || "")); }
  } catch (e) {}
  if (state.tab === "center") centerDraw();
  if (PC.sisterBusy) setTimeout(pcSisterPoll, 1000);
}
async function pcSister() {
  const me = (PC.consoles || []).find((c) => c.here);
  if (!me || me.bcApp === null) { toast(T("Lecture…")); return; }
  if (PC.sisterBusy) { toast(T("Installation…")); return; }
  if (me.bcApp) { window.open(`${location.protocol}//${location.hostname}:52370/`, "_blank", "noopener"); return; }  // la page de Backup Center
  if (!(await ask(T("Activer PS5 Backup Center ?"), `<p>${esc(T("Il est téléchargé, vérifié puis installé sur cette PS5, en un geste. Rien n'est supprimé. L'avancement s'affiche sur la tuile."))}</p>`, T("Activer"), T("Annuler")))) return;
  try { await post("/apps/install", { tid: "PPSA99950" }); } catch (e) { toast(e.message); return; }
  PC.sisterBusy = true; PC.sisterSince = Date.now();
  toast(T("Activation de PS5 Backup Center…"));
  centerDraw();
  setTimeout(pcSisterPoll, 1000);
}
function pcHomeHtml() {
  const list = PC.consoles;
  if (!list) return `<div class="loading"><span class="spinner"></span><span>${esc(T("Recherche de vos consoles…"))}</span></div>`;
  const on = list.filter((c) => c.online).length, play = list.filter((c) => c.online && c.fg && c.fg.game);
  const sub = T("%d PS5 · allumées : %d", list.length, on) + (play.length ? " · " + T("en jeu : %d", play.length) : "");
  const now = play.length ? `<div class="pc-grid">${play.map((c) => {
    const since = c.since > 0 ? T("depuis %s", pcMin(Math.floor(Math.max(0, Date.now() / 1000 - c.since) / 60))) : "";
    return `<div class="pc-card">${pcOpt("center_covers", true) !== false ? pcCover(c.fg.tid, c.fg.title, "game_ps5", 96) : ""}<div class="pc-body"><div class="pc-name">${esc(c.fg.title)}</div>
      <div class="pc-line">${esc(c.player ? T("%s joue sur %s", c.player, pcName(c)) : T("En jeu sur %s", pcName(c)))}</div>${since ? `<div class="pc-line">${esc(since)}</div>` : ""}</div></div>`;
  }).join("")}${pcResumeHtml()}</div>` : pcResumeList().length ? `<div class="pc-grid">${pcResumeHtml()}</div>` : `<p class="muted">${esc(T("Personne ne joue en ce moment"))}</p>`;  // C17 : « Reprendre » derrière
  const tds = pcTodos(list).filter((t) => !pcIsHidden(pcTodoSig(t)));  // 29/11 : sans les cartes masquées
  PC.todos = tds;
  const todo = tds.length ? `<h3 class="pc-todo-h">${esc(T("À FAIRE · %d", tds.length))}</h3><div class="pc-grid">${tds.map((t, i) =>
    pcHideTile(`<button class="pc-todo ${t.warn ? "warn" : ""}" data-pc-todo="${i}"><b>${esc(t.title)}</b><small>${esc(t.line)}</small></button>`, pcTodoSig(t))).join("")}</div>` : "";
  // 1/12 : les 6 plus récentes ; 3.2.57 (propriétaire) : sans les mises à jour déjà vues (« app » : posé par le moteur), que
  // le journal garde ; rien à montrer : la rangée disparaît (comme la télé).
  const N = PC.homeNotices, items = ((N && N.items) || []).filter((x) => !(x.read && x.app)).slice(0, 6), ng = ((N && N.items) || []).filter((x) => x.grave && !x.read).length;
  const notes = `<h3 class="pc-todo-h">${esc(N && N.unread ? T("NOTIFICATIONS · %d non lues", N.unread) + (ng ? " · " + T("dont %d grave(s)", ng) : "") : T("NOTIFICATIONS"))}</h3>
    <div class="pc-hidewrap">${pcHideBtn(pcNoticesSig())}<button class="pc-todo pc-notes6" data-pc-home-notices>${items.length ? items.map((x) => `<span class="pc-line ${x.grave ? "bad" : ""} ${x.read ? "pc-read" : "pc-unread"}"><b>${esc(x.title)}</b> <small class="muted">${esc(pcAgo(x.at))}</small></span>`).join("") : `<small class="muted">${esc(N ? T("Aucune notification.") : T("Lecture…"))}</small>`}</button></div>`;
  // C27 : l'ambiance de Backup Center : la grande image floue du jeu en cours (n'importe quelle PS5, 8 s chacun), derrière la page.
  const feat = play.length && pcOpt("center_covers", true) !== false ? play[Math.floor(Date.now() / 8000) % play.length].fg.tid : "";
  const hero = feat ? `<div class="pc-herobg" aria-hidden="true" style="background-image:url('${esc(`/api/v2/cover?key=${encodeURIComponent((/^CUSA/.test(feat) ? "tid:ps4:" : "tid:ps5:") + feat)}&size=512` + (state.token ? `&token=${encodeURIComponent(state.token)}` : ""))}')"></div>` : "";
  return `${hero}<h2 class="pc-h">${esc(T("Accueil"))} <small>${esc(sub)}</small> <button class="primary small" data-pc-msg>${esc(T("Message…"))}</button></h2>
    <h3 class="pc-todo-h">${esc(T("EN CE MOMENT"))}</h3>${now}${pcSisterShown() && !pcIsHidden(pcSisterSig()) ? `<div class="pc-grid">${pcHideTile(pcSisterHtml(), pcSisterSig())}</div>` : ""}${todo}${pcIsHidden(pcNoticesSig()) || (N && !items.length) ? "" : notes}${pcWeekHtml()}`;
}

function pcConsolesHtml() {
  const list = PC.consoles && pcOpt("center_show_offline", true) === false ? PC.consoles.filter((c) => c.online || c.here) : PC.consoles;
  if (!list) return `<div class="loading"><span class="spinner"></span><span>${esc(T("Recherche de vos consoles…"))}</span></div>`;
  const on = list.filter((c) => c.online).length, hidden = PC.consoles.length - list.length, late = list.filter((c) => !c.here && pcCmp(c.bc, PC.version) < 0).length;
  let sub = hidden ? T("%d PS5 · masquées : %d", list.length, hidden) : T("%d PS5 · allumées : %d", list.length, on);  // masquées : Paramètres › Affichage, comme la télé
  const playing = list.filter((c) => c.online && c.fg && c.fg.game).length;
  if (playing) sub += " · " + T("en jeu : %d", playing);
  if (late) sub += " · " + T("%d à mettre à jour", late);
  const views = pcGroupViews(list), grouped = views.length > 1;
  PC.gfilter = Math.min(PC.gfilter || 0, views.length);
  const shown = grouped && PC.gfilter ? [views[PC.gfilter - 1]] : views;
  const card = (c) => {
    const cmp = c.here ? 0 : pcCmp(c.bc, PC.version), dot = !c.online ? "off" : cmp < 0 ? "warn" : "ok";
    const sp = c.space && c.space.total ? `<div class="pc-free">${esc(T("%s libres sur %s", pcSize(c.space.free), pcSize(c.space.total)))}</div>
      <div class="pc-bar"><i class="${c.space.free < c.space.total / 10 ? "low" : ""}" style="width:${Math.max(2, Math.round((1 - c.space.free / c.space.total) * 100))}%"></i></div>` : !c.online ? `<div class="pc-free muted">${esc(T("Éteinte ou injoignable"))}</div>` : "";
    const since = c.since > 0 ? " · " + T("depuis %s", pcMin(Math.floor(Math.max(0, Date.now() / 1000 - c.since) / 60))) : "";
    const fg = c.online ? `<div class="pc-fg">${esc(c.fg ? (c.fg.game ? c.fg.title : T("Au premier plan : %s", c.fg.title)) : T("Au premier plan : %s", c.fgKnown === false ? T("inconnu") : T("Menu d'accueil")))}</div>`
      + (c.fg && c.fg.game && (c.player || since) ? `<div class="pc-line">${esc(c.player ? c.player + since : since.slice(3))}</div>` : "")  // joueur inconnu : rien + (pcVitalsText(c) ? `<div class="pc-line pc-vit">${esc(pcVitalsText(c))}</div>` : "")
      : c.last ? `<div class="pc-line">${esc(c.player ? T("Dernière partie : %s · %s", c.last.title, c.player) : T("Dernière partie : %s", c.last.title))}</div>` : "";
    const more = (c.disks || []).filter((d) => d.kind !== "internal" && d.total).map((d) => T("%s : %s", d.kind === "ext" ? T("Stockage étendu") : d.kind === "m2" ? "M.2" : d.label || T("USB"), T("%s libres sur %s", pcSize(d.free), pcSize(d.total)))).join("   ");
    const sp2 = c.online && c.fg && c.fg.game ? "" : sp + (more ? `<div class="pc-free muted">${esc(more)}</div>` : "");  // en jeu : le joueur plutôt que l'espace (comme la télé)
    const pic = c.online && c.fg && c.fg.game && pcOpt("center_covers", true) !== false ? pcCover(c.fg.tid, c.fg.title, "game_ps5", 96) : !c.online && c.last && pcOpt("center_covers", true) !== false ? pcCover(c.last.tid, c.last.title, "game_ps5", 96) : `<img src="/center/ps5.png" alt="">`;
    const v = c.bcApp === "" ? T("pas installé") : !c.bc ? "—" : cmp < 0 ? pcVer(c.bc, PC.version) : c.bc;
    const myPc = ((PC.consoles || []).find((x) => x.here) || {}).pc || "";
    const pcv = c.pc === null || c.pc === undefined ? "—" : c.pc === "" ? T("pas installé") : !c.here && myPc && pcCmp(c.pc, myPc) < 0 ? pcVer(c.pc, myPc) : c.pc;
    return `<button class="pc-card ${c.online ? "" : "dim"}" data-pc-open="${esc(c.here ? "" : c.id)}"${pcColor(c) ? ` style="border-inline-start:6px solid ${pcColor(c)}"` : ""}>
      ${pic}
      <div class="pc-body"><div class="pc-name"><span class="pc-dot ${dot}"></span>${esc(pcName(c))}</div><div class="pc-line">${esc(pcLine(c))}</div>${sp2}${fg}
      <div class="pc-bc"><span>Backup Center</span><b class="${!c.bc || c.bcApp === "" ? "" : cmp < 0 ? "warn" : "ok"}">${esc(v)}</b></div>
      <div class="pc-bc"><span>PS5 Center</span><b class="${!c.pc ? "" : pcv.includes("→") ? "warn" : "ok"}">${esc(pcv)}</b></div>
      <span class="pc-det">${esc(T("Détails"))}</span>
</div></button>`;  // Backup Center et PS5 Center, comme la télé
  };
  const chips = grouped ? `<div class="pills pc-views">${[T("Tout"), ...views.map((v) => `${v.name} · ${v.items.length}`)].map((l, i) => `<button data-pc-gf="${i}" class="${PC.gfilter === i ? "active" : ""}">${esc(l)}</button>`).join("")}
    <button class="secondary small" data-pc-groups>${esc(T("Gérer les groupes…"))}</button></div>` : "";
  const cards = shown.map((v) => (grouped && !PC.gfilter ? `</div><h3 class="pc-todo-h">${esc(`${v.name} · ${v.items.length}`)}</h3><div class="pc-grid">` : "") + v.items.map(card).join("")).join("");
  const alone = list.length === 1 ? `<div class="pc-alone"><h2>${esc(T("Aucune autre PS5 jumelée"))}</h2><p>${esc(pcNoBc() ? T("Installez d'abord Backup Center (fiche de cette PS5) : c'est lui qui jumelle vos autres PS5 (Appareils › PlayStation 5).") : T("Jumelez vos autres PS5 dans Backup Center (Appareils › PlayStation 5) : elles apparaîtront ici, avec leur espace libre, ce qui tourne et leurs mises à jour."))}</p></div>` : "";
  const me = list.find((c) => c.here);
  const banner = me && me.bcApp === "" ? `<div class="pc-banner">${esc(T("Backup Center n'est pas installé sur cette PS5. Pour sauvegarder vos jeux et vos parties, installez-le depuis la fiche de cette PS5."))}</div>` : "";
  return `${banner}<h2 class="pc-h">${esc(T("Maison"))} <small>${esc(sub)}</small> <button class="primary small" data-pc-msg>${esc(T("Message…"))}</button> <button class="secondary small" data-pc-deploy>${esc(T("Installer un jeu"))}</button> <button class="secondary small" data-pc-report ${PC.reportBusy ? "disabled" : ""}>${esc(PC.reportBusy ? T("Rapport en cours…") : T("Rapport…"))}</button></h2>${chips}<div class="pc-grid">${cards}${alone}</div>`;
}

// 2/12, règle 3 : redémarrer et éteindre (la console ou son groupe) forment le dernier groupe, après un filet.
const PC_POWER_ACTS = /^(reboot|off|greboot:|goff:)/;
// Les actions d'une console : les mêmes que la télé, dans le même ordre.
function pcActions(c) {
  const a = [];
  if (!c.online) return [...(!c.here ? [["wake", T("Réveiller")]] : []), ["history", T("Historique")], ...(c.key ? [["group", T("Groupe…")]] : [])];  // 0.6.15 : Réveiller (essai)  // éteinte : ce que cette PS5 sait d'elle, et où on la range
  if (c.fg && (c.here ? PC.launched && c.fg.tid === PC.launched : (PC.launchedOn || {})[c.id] === c.fg.tid)) a.push(["back", T("Revenir à PS5 Center")]);  // 0.6.15, 0.6.18 : ici et sur l'autre PS5, seulement après notre Lancer
  if (c.fg && !(c.here && c.fg.tid === "PPSA99951")) a.push(["close", T("Fermer %s…", c.fg.title)]);
  if (!c.here && c.fg && c.fg.game) a.push(["watch", T("Regarder la partie…")]);  // C22
  a.push(["message", T("Message…")]);  // 0.3 : vers la télé de cette PS5
  if (!c.here && c.link && c.link.level >= 0) a.push(["link", T("Liaison…")]);  // C29c
  if (!c.here && pcCmp(c.bc, PC.version) < 0) a.push(["update", T("Mettre à jour Backup Center (%s)…", PC.version)]);
  if (c.bcApp === "") a.push(["install-bc", T("Installer Backup Center…")]);
  if (!c.here && c.pc === "") a.push(["install-pc", T("Installer PS5 Center…")]);
  if (c.here) [["PPSA99950", "Backup Center"], ["PPSA99951", "PS5 Center"]].forEach(([tid, n]) => { const v = pcNewer(tid); if (v) a.unshift([`app-update:${tid}`, T("Mettre à jour %s (%s)…", n, v)]); });
  a.push(["style", T("Nom et couleur…")]);
  if (c.key) a.push(["group", T("Groupe…")]);
  if (c.here || c.online) a.push(["rules", T("Quand… alors…")]);
  if (c.here || c.online) a.push(["remote", T("Jouer à distance…")]);
  a.push(["play", T("Temps de jeu")]);
  if (c.here || c.remote) a.push(["diag", T("Diagnostic")]);
  if (!c.here) a.push(["library", T("Voir sa bibliothèque")]);
  if (!c.here) a.push(["pkgto", T("Installer un paquet .pkg de cette PS5…")]);
  a.push(["logs", T("Journal du moteur")]);
  if (c.here) a.push(["movegame", T("Déplacer un jeu vers un autre disque…")]);
  if (c.here) a.push(["autos", T("Automatisations")]);
  a.push(["history", T("Historique")]);
  if (!c.here && c.online) a.push(["likethis", T("Mettre les jeux de cette PS5 qui lui manquent…")]);
  a.push(["reboot", T("Redémarrer…")], ["off", T("Éteindre…")]);  // 2/12, règle 3 : le dernier groupe, après un filet
  const grp = pcGroupViews(PC.consoles || []).find((g) => g.id && g.id !== "~" && g.items.length >= 2 && g.items.includes(c));
  if (grp) a.push([`greboot:${grp.id}`, T("Redémarrer le groupe « %s »…", grp.name)], [`goff:${grp.id}`, T("Éteindre le groupe « %s »…", grp.name)]);
  return a;
}
// Nos applis sur cette PS5 : la version plus récente trouvée par le moteur (/apps/suite), sinon "".
const pcNewer = (tid) => { const su = (PC.suite || {})[tid] || {}, av = (su.update || {}).available || ""; return su.installed && av && pcCmp(av, su.version || "") > 0 ? av : ""; };
const pcFind = (id) => (PC.consoles || []).find((c) => (id ? c.id === id : c.here));

// C40 : la fiche › Stockage : les disques de cette PS5 (lieux de Fichiers, ici ou par la liaison) et un parcours de leurs
// dossiers, en lecture seule (rien n'est copié, déplacé ni supprimé d'ici).
const PC_SYS_DIRS = new Set(["system", "system_ex", "system_data", "system_tmp", "preinst", "preinst2", "update", "dev", "proc", "mnt", "usr", "sandbox", "adm", "host", "hostapp", "app0", "eap_user", "eap_vsh"]);
function pcStorageHtml(c) {
  const key = c.here ? "here" : c.id;
  if (c.online && PC.placesOf !== key) {
    PC.placesOf = key; PC.places2 = null;
    api("/files/places").then((a) => (Array.isArray(a) ? a : []).filter((p) => (c.here ? p.kind === "here" : p.kind === "peer" && String(p.id).startsWith("peerfiles:" + c.id + ":"))))
      .catch(() => []).then((a) => { if (PC.placesOf === key) { PC.places2 = a; if (PC.sheet !== null) centerDraw(); } });
  }
  const B = PC.browse && PC.browse.key === key ? PC.browse : null;
  if (B) {
    const ents = ((B.list || {}).entries || []).filter((x) => B.all || !(x.name.startsWith(".") || (B.path === B.root && x.dir && PC_SYS_DIRS.has(x.name))))
      .sort((a, b) => (a.dir !== b.dir ? (a.dir ? -1 : 1) : a.name.localeCompare(b.name)));
    const gname = (n) => { const m = /^(PPSA|CUSA)\d{5}/.exec(n), g = m && (PC.games || []).find((x) => x.tid === m[0]); return g ? " — " + g.title : ""; };
    const rel = B.path === B.root ? "" : " › " + B.path.slice(B.root.length > 1 ? B.root.length : 0);
    const rows = B.error ? `<p class="muted">${esc(B.error)}</p>` : !B.list ? `<p class="muted">${esc(T("Lecture…"))}</p>` : ents.length ? ents.map((x) => `<div class="pc-row pc-file">${x.dir ? `<button class="link" data-pc-bdir="${esc(x.name)}"><b>▸ ${esc(x.name)}</b>${esc(gname(x.name))}</button>${c.here ? ` <button class="link" data-pc-bcopy="${esc(x.name)}">${esc(T("Copier vers…"))}</button>` : ""}` : `<span>${esc(x.name)}${esc(gname(x.name))}</span>`}<small class="muted">${esc((x.dir ? "" : pcSize(x.size) + " · ") + (x.mtime ? pcAgo(x.mtime) : ""))}</small></div>`).join("") : `<p class="muted">${esc(T("Dossier vide."))}</p>`;
    return `<h3>${esc(T("STOCKAGE"))}</h3><p class="pc-gtools"><button class="secondary small" data-pc-bup>‹ ${esc(B.path === B.root ? T("Disques") : T("Remonter"))}</button> <b>${esc(B.label + rel)}</b> <span class="pill ok">${esc(T("lecture seule"))}</span>${c.here ? " " + hubEssaiBtn("foldercopy") : ""} <label class="pc-radio"><input type="checkbox" data-pc-ball ${B.all ? "checked" : ""}> ${esc(T("Tout montrer"))}</label></p><div class="pc-list">${rows}</div>`;
  }
  const ps = PC.placesOf === key ? PC.places2 : null;
  const list = !c.online ? `<p class="muted">${esc(T("éteinte : rien de lu"))}</p>` : !ps ? `<p class="muted">${esc(T("Lecture…"))}</p>` : !ps.length ? `<p class="muted">${esc(T("Aucun disque lu pour cette PS5."))}</p>`
    : ps.map((p) => `<div class="pc-row"><div><b>${esc(pcPlaceText(p.label))}</b><small>${esc(p.total ? T("%s libres sur %s", pcSize(p.free), pcSize(p.total)) : "")}</small>${p.total ? `<span class="pc-mem"><i style="width:${Math.round(100 * (1 - p.free / p.total))}%"></i></span>` : ""}</div><div class="pc-right"><button class="secondary small" data-pc-browse="${esc(p.id)}" data-root="${esc(p.root || "/")}" data-label="${esc(p.label)}">${esc(T("Parcourir"))} ›</button></div></div>`).join("");
  return `<h3>${esc(T("STOCKAGE"))}</h3>${list}`;
}
// 2/12 : Stockage › « Copier vers… » (essai « foldercopy ») : une clé ou un NAS ; la question, « Annuler » d'abord ; une copie
// seulement, jamais de suppression ni de déplacement (comme la télé).
async function pcFolderCopy(B, path, name) {
  const all = await api("/files/places").catch(() => []);
  const dests = (Array.isArray(all) ? all : []).filter((p) => p.id !== B.place && (p.kind === "here" || p.kind === "nas"));
  if (!dests.length) { toast(T("Aucune clé ni NAS pour recevoir la copie")); return; }
  const v = await pcChoose(T("Copier « %s » vers…", name), `<p>${esc(T("Une clé (un autre disque de cette PS5) ou un NAS."))}</p>`, [["no", T("Annuler"), "secondary"], ...dests.map((p, i) => [`d${i}`, p.label, "secondary"])], "no", "no");
  if (!v || v === "no") return;
  const d = dests[Number(v.slice(1))];
  if (!(await ask(T("Copier « %s » vers %s ?", name, pcPlaceText(d.label)), `<p>${esc(T("Dans « Copies PS5 Center » là-bas. Une copie seulement : rien n'est supprimé ni déplacé ici."))}</p>`, T("Copier"), T("Annuler")))) return;
  try { await post("/storage/copy", { place: B.place, path, dst_place: d.id }); toast(T("Copie lancée vers %s (Tâches)", pcPlaceText(d.label))); }
  catch (e) { if (!(await hubEssaiCatch(e, () => pcFolderCopy(B, path, name)))) toast(e.message); }
}
async function pcBrowseLoad() {
  const B = PC.browse;
  if (!B) return;
  B.list = null; B.error = "";
  centerDraw();
  try { const j = await api(`/files/list?place=${encodeURIComponent(B.place)}&path=${encodeURIComponent(B.path)}`); if (PC.browse === B) B.list = j; } catch (e) { if (PC.browse === B) B.error = e.message; }
  if (PC.browse === B) centerDraw();
}
function pcSheetHtml() {
  const c = pcFind(PC.sheet);
  if (!c) { PC.sheet = null; return pcConsolesHtml(); }
  const cmp = c.here ? 0 : pcCmp(c.bc, PC.version);
  const fg = !c.online ? `<p class="muted">${esc(T("Éteinte ou injoignable · vue %s", pcAgo(c.last_seen)))}</p>`
    : `<div class="pc-row"><div><b>${esc(c.fg ? c.fg.title : c.fgKnown === false ? T("inconnu") : T("Menu d'accueil"))}</b><small>${esc(c.fg ? (c.fg.game ? T("jeu") : T("appli")) + " · " + c.fg.tid : c.fgKnown === false ? T("la console ne dit pas quelle application est ouverte") : T("aucune appli ouverte"))}</small></div>${c.fg ? `<span class="pill">${esc(c.fg.game ? T("en jeu") : T("ouverte"))}</span>` : ""}</div>`;
  const acts = pcActions(c);
  const bcNew = c.here ? pcNewer("PPSA99950") : "", pcNew = c.here ? pcNewer("PPSA99951") : "";
  const sub = pcLine(c) + (c.space && c.space.total ? " · " + T("%s libres", pcSize(c.space.free)) : "");
  // Dernière sauvegarde complète (bloc 1), comme la télé : /start › « full », lue une fois par fiche ouverte.
  const fkey = c.here ? "here" : c.id;
  if (c.online && PC.fullOf !== fkey) {
    PC.fullOf = fkey; PC.full = null;
    (c.here ? api("/start") : api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=start`))
      .then((j) => ((j && j.steps) || []).find((x) => x.id === "full") || { unknown: true }).catch(() => ({ unknown: true }))
      .then((f) => { if (PC.fullOf === fkey) { PC.full = f; if (PC.sheet !== null) centerDraw(); } });
  }
  const f = PC.fullOf === fkey ? PC.full : null;
  const fullTxt = !c.online ? T("éteinte : rien de lu") : !f ? T("Lecture…") : f.unknown ? T("inconnue (moteur plus ancien ?)") : !f.at ? T("aucune") : pcAgo(f.at) + (f.where ? " · " + f.where : "");
  const fullPill = c.online && f && !f.unknown ? `<span class="pill ${!f.at || f.old ? "warn" : "ok"}">${esc(!f.at ? T("à faire") : f.old ? T("ancienne") : T("récente"))}</span>` : "";
  return `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button></p>
    <h2 class="pc-h">${esc(pcName(c))} <small>${esc(sub)}</small></h2>
    <div class="pc-sheet"><div>
      <h3>${esc(T("AU PREMIER PLAN"))}</h3>${fg}
      <h3>${esc(T("NOS APPLIS"))}</h3>
      <div class="pc-row"><div><b>Backup Center</b><small>${esc(c.bcApp === "" ? T("pas installé") : !c.bc ? T("version inconnue") : cmp < 0 ? T("%s là-bas · %s disponible", c.bc, PC.version) : bcNew ? T("%s · %s disponible", c.bcApp || c.bc, bcNew) : (c.bcApp || c.bc))}</small></div>
        <span class="pill ${c.bcApp === "" ? "warn" : !c.bc ? "" : cmp < 0 || bcNew ? "warn" : "ok"}">${esc(c.bcApp === "" ? T("pas installé") : !c.bc ? T("inconnue") : cmp < 0 || bcNew ? T("à mettre à jour") : T("à jour"))}</span></div>
      ${c.pc === null ? "" : `<div class="pc-row"><div><b>PS5 Center</b><small>${esc(!c.pc ? T("pas installé") : pcNew ? T("%s · %s disponible", c.pc, pcNew) : c.pc)}</small></div><span class="pill ${!c.pc ? "" : pcNew ? "warn" : "ok"}">${esc(!c.pc ? T("pas installé") : pcNew ? T("à mettre à jour") : c.here ? T("à jour") : T("installé"))}</span></div>`}
      <h3>${esc(T("SAUVEGARDE COMPLÈTE"))}</h3>
      <div class="pc-row"><div><b>${esc(fullTxt)}</b><small>${esc(T("la dernière réussie, notée par cette console"))}</small></div>${fullPill}</div>
      ${pcStorageHtml(c)}
    </div><div class="pc-actions"><img src="/center/ps5.png" alt="">
      ${c.online ? "" : `<p class="muted">${esc(T("Cette console ne répond pas : rien ne peut lui être demandé pour l'instant. On ne peut pas l'allumer à distance."))}</p>`}
      ${acts.map(([k, l], i) => `${i && PC_POWER_ACTS.test(k) && !PC_POWER_ACTS.test(acts[i - 1][0]) ? '<hr class="mi-sep">' : ""}<button class="secondary" data-pc-act="${k}" data-id="${esc(c.id)}">${esc(l)}</button>`).join("")}
    </div></div>`;
}

// C29c : la liaison avec une autre PS5 ; si elle est faible, baisser la qualité du jeu dans la page d'un geste.
async function pcLinkSheet(c) {
  const q = c.link, cur = pcOpt("center_play_q", 720), lower = cur === 1080 ? 720 : cur === 720 ? 540 : 0;
  const html = `<p><b>${esc(PC_LINK()[q.level])}</b> · ${esc(T("%d ms", q.median))} · ${esc(PC_LINK_HINT()[q.level])}</p><p>${esc(T("Chemin : %s", c.remote ? T("par Internet") : T("réseau local")))}</p><p class="muted">${esc(T("Dernières mesures : de %d à %d ms", q.lo, q.hi))}</p>`;
  if (q.level === 3 && lower) {
    if (await ask(T("Liaison avec %s", pcName(c)), html, T("Jouer en %dp (moins de données)", lower), T("Fermer"))) {
      try { await post("/settings", { center_play_q: lower }); PC.settings = { ...(PC.settings || {}), center_play_q: lower }; toast(T("Jeu dans la page : %dp", lower)); } catch (e) { toast(e.message); }
    }
  } else await ask(T("Liaison avec %s", pcName(c)), html, T("Fermer"), "");
}
// C24 : installer Backup Center ici (le chemin de la fiche), ou ne plus le proposer (réglage commun aux deux applis).
async function pcSuiteOffer(c) {
  const v = await pcChoose(T("Installer Backup Center ?"), `<p>${esc(T("Backup Center protège vos jeux et vos parties : sauvegardes, copies, restauration. Deux applis distinctes, le même moteur."))}</p>`,
    [["later", T("Plus tard")], ["go", T("Installer…"), "secondary"], ["off", T("Ne plus proposer"), "secondary"]], "later", "later");
  if (v === "go") { PC.sheet = ""; pcAct("install-bc", ""); return; }
  if (v === "off") { try { await post("/settings", { suite_suggest_off: true }); PC.settings = { ...(PC.settings || {}), suite_suggest_off: true }; toast(T("Ne sera plus proposé")); } catch (e) { toast(e.message); } centerDraw(); }
}
async function pcRun(path, body, done) {
  const said = (r) => (typeof done === "function" ? done(r) : done);  // un texte, ou selon la réponse (C29g)
  try { toast(said(await post(path, body))); } catch (e) {
    if (await hubEssaiCatch(e, () => pcRun(path, body, done))) return;  // 29/11 : une fonction en essai coupée : la question sur place
    if (e.key === "%s est en cours pour ce jeu : attendre la fin, ou la mettre en pause et lancer ?") {  // lancer : une tâche touche ce jeu (29/11) : attendre, ou la mettre en pause
      const msg = T(e.key, T(((e.args || [])[0]) || ""));
      if (await ask(T("Une tâche est en cours pour ce jeu"), `<p>${esc(msg)}</p>`, T("Mettre en pause et lancer"), T("Annuler")))
        try { toast(said(await post(path, { ...body, pause_task: true }))); } catch (e2) { toast(e2.message); }
    } else if (e.message !== T("des amis jouent ou regardent sur cette PS5 : leur partie s'arrête")) toast(e.message);
    else if (await ask(T("Couper la partie des amis ?"), `<p>${esc(e.message)}</p>`, T("Couper quand même"), T("Annuler")))  // C29c
      try { toast(said(await post(path, { ...body, cut_play: true }))); } catch (e2) { toast(e2.message); }
  }
  PC.at = 0;
  pcLoad().then(() => state.tab === "center" && centerDraw());
}

// Lot 57 : un .pkg de cette PS5, envoyé (copie vérifiée dans son dossier homebrew) puis installé par l'autre PS5
// (POST /packages/send {install: true}) ; place vérifiée (le .pkg et 5 %), jamais pendant une partie là-bas.
async function pcPkgToPeer(c) {
  const who = pcName(c);
  if (c.fg && c.fg.game) { toast(T("Un jeu est ouvert sur %s : réessayez après la partie.", who)); return; }
  let places, imgs;
  try { places = await api("/places"); imgs = await imagesList(); } catch (e) { toast(e.message); return; }
  const place = (places || []).filter((p) => p.type === "peer" && String(p.id).startsWith(`peer:${c.id}:`) && !p.readonly).sort((a, b) => (b.free || 0) - (a.free || 0))[0];
  if (!place) { toast(T("Aucun disque de %s n'est vu d'ici.", who)); return; }
  const pkgs = ((imgs || {}).images || []).filter((x) => x.container === "pkg").sort((a, b) => (b.size || 0) - (a.size || 0));
  if (!pkgs.length) { toast(T("Aucun paquet .pkg sur cette PS5.")); return; }
  const fits = (x) => !x.size || place.free >= x.size * 1.05;
  const html = `<p class="muted">${esc(T("Les paquets .pkg de cette PS5, les plus gros d'abord. Place libre là-bas : %s.", pcSize(place.free || 0)))}</p>` +
    pkgs.map((x, i) => `<label class="pc-radio"><input type="radio" name="pc-pkg" value="${i}" ${i === 0 ? "checked" : ""} ${fits(x) ? "" : "disabled"}> ${esc((x.title || x.title_id || "").trim() || x.path.split("/").pop())}${x.size ? " · " + esc(pcSize(x.size)) : ""}${fits(x) ? "" : " · " + esc(T("pas assez de place"))}</label>`).join("");
  if (!(await ask(T("Installer sur %s…", who), html, T("Continuer"), T("Annuler")))) return;
  const x = pkgs[Number(($("input[name=pc-pkg]:checked") || {}).value || 0)], title = (x.title || x.title_id || "").trim() || x.path.split("/").pop();
  if (!fits(x)) { toast(T("Pas assez de place sur %s.", who)); return; }
  if (!(await ask(T("Installer « %s » sur %s ?", title, who), `<p>${esc(T("Copie vérifiée vers %s (%s libres), puis sa console l'installe. Jamais pendant une partie là-bas.", place.label, pcSize(place.free || 0)))}</p>`, T("Envoyer et installer"), T("Annuler")))) return;
  try { await post("/packages/send", { path: x.path, place: place.id, install: true }); toast(T("Envoi lancé : l'autre PS5 l'installera une fois la copie vérifiée")); } catch (e) { toast(e.message); }
}
// Lot 58 : déplacer un jeu (image ou dossier de ShadowMount ; un jeu installé par le système, non) vers un autre disque de
// cette PS5 : vérification du moteur (POST /images/plan), puis la tâche « transfer » en mode move ; « Sauvegarder sa partie
// d'abord » proposé ; jamais si le jeu est ouvert.
async function pcMoveGame() {
  let imgs, places;
  try { imgs = await imagesList(); places = await api("/places"); } catch (e) { toast(e.message); return; }
  const games = ((imgs || {}).images || []).filter((x) => x.container !== "pkg" && !String(x.path).startsWith("/user/app/") && x.title_id !== "PPSA99950" && x.title_id !== "PPSA99951");
  if (!games.length) { toast(T("Aucun jeu à déplacer : un jeu installé par le système se déplace depuis les réglages de la console.")); return; }
  const gname = (g) => g.title || g.title_id;
  let html = `<p class="muted">${esc(T("Images et dossiers de jeux (ShadowMount) ; un jeu installé par le système se déplace depuis les réglages de la console."))}</p>` +
    games.map((g, i) => `<label class="pc-radio"><input type="radio" name="pc-mg" value="${i}" ${i === 0 ? "checked" : ""}> ${esc(gname(g) + " · " + T((g.disk || {}).label || "") + (g.size ? " · " + pcSize(g.size) : ""))}</label>`).join("");
  if (!(await ask(T("Déplacer un jeu vers un autre disque…"), html, T("Continuer"), T("Annuler")))) return;
  const g = games[Number(($("input[name=pc-mg]:checked") || {}).value || 0)];
  if (g.running) { toast(T("Le jeu est ouvert : fermez-le d'abord.")); return; }
  const disk = g.disk || {};
  const ds = (places || []).filter((p) => (p.type === "internal" || p.type === "usb") && p.id !== disk.id && p.mount);
  if (!ds.length) { toast(T("Aucun autre disque sur cette console")); return; }
  html = `<p class="muted">${esc(T("Un autre disque de cette console."))}</p>` +
    ds.map((d, i) => `<label class="pc-radio"><input type="radio" name="pc-md" value="${i}" ${i === 0 ? "checked" : ""}> ${esc(pcPlaceText(d.label) + " · " + T("%s libres", pcSize(d.free || 0)))}</label>`).join("");
  if (!(await ask(T("« %s » vers…", gname(g)), html, T("Continuer"), T("Annuler")))) return;
  const d = ds[Number(($("input[name=pc-md]:checked") || {}).value || 0)];
  const body = { type: "transfer", source: g.path, target_dir: (d.mount === "/user" ? "/data" : d.mount) + "/homebrew", mode: "move" };
  let plan;
  try { plan = await post("/images/plan", body); } catch (e) { toast(e.message); return; }
  if (!plan || plan.ok === false) { toast(pcErr(plan) || T("Opération impossible")); return; }
  const btns = [];
  if (g.item) btns.push(["save", T("Sauvegarder sa partie d'abord, puis déplacer"), "primary"]);
  btns.push(["move", T("Déplacer"), g.item ? "secondary" : "primary"], ["no", T("Annuler")]);
  const r = await pcChoose(T("Déplacer « %s » vers %s ?", gname(g), pcPlaceText(d.label)), `<p>${esc(T("%s : copie vérifiée, puis l'original est retiré de %s. Jamais pendant une partie.", pcSize(plan.source_bytes || 0), T(disk.label || "")))}</p>`, btns, "no", "no");
  if (r === "no") return;
  try {
    if (r === "save") await post("/tasks", { type: "backup", item: g.item, parts: ["save"] });  // la partie d'abord : les tâches passent dans l'ordre
    await post("/tasks", body);
    toast(r === "save" ? T("Partie sauvegardée d'abord, puis déplacement : suivis dans l'Historique de cette PS5.") : T("Déplacement ajouté aux tâches : suivi dans l'Historique de cette PS5."));
  } catch (e) { toast(e.message); }
}
async function pcAct(what, id) {
  const c = pcFind(id);
  if (!c) return;
  if (what === "watch") { pcWatch(c); return; }  // C22
  if (what === "install-bc" || what === "install-pc") {  // POST /apps/install → tâche du moteur ; route absente (404) = moteur trop ancien
    const app = what === "install-bc" ? "Backup Center" : "PS5 Center", tid = what === "install-bc" ? "PPSA99950" : "PPSA99951";
    if (!(await ask(T("Installer %s sur %s ?", app, name), `<p>${esc(T("L'appli est téléchargée, vérifiée, puis installée. Rien n'est supprimé."))}</p>`, T("Installer"), T("Annuler")))) return;
    try { await post("/apps/install", c.here ? { tid } : { tid, instance: c.id }); toast(T("Installation de %s lancée", app)); }
    catch (e) { toast(/404/.test(e.message) || e.message === "route inconnue" ? T("Mettez à jour Backup Center (moteur trop ancien)") : e.message); }
    return;
  }
  if (what === "style") {  // nom libre et couleur ; gardés par le moteur (« center_console_names »)
    const cur = PC.names[c.key] || {};
    const opts = Object.keys(PC_COLORS).map((k) => `<option value="${k}" ${cur.color === k ? "selected" : ""}>${esc({ violet: T("Violet"), blue: T("Bleu"), green: T("Vert"), orange: T("Orange"), pink: T("Rose"), grey: T("Gris") }[k])}</option>`).join("");
    const html = `<p class="muted">${esc(T("Seulement l'affichage dans PS5 Center : le nom de la console dans le système ne change pas."))}</p>
      <input id="pc-nm" maxlength="40" value="${esc(cur.name || "")}" placeholder="${esc(c.name || "PS5")}">
      <select id="pc-col"><option value="">—</option>${opts}</select>`;
    if (!(await ask(T("Nom de %s", pcName(c)), html, T("Enregistrer"), T("Annuler")))) return;
    const name = ($("#pc-nm") || {}).value?.trim() || "", color = ($("#pc-col") || {}).value || "";
    const next = { ...PC.names };
    delete next[c.key];
    if (name || color) next[c.key] = { ...(name ? { name } : {}), ...(color ? { color } : {}) };
    try { await post("/settings", { center_console_names: next }); PC.names = next; toast(T("Enregistré")); } catch (e) { toast(e.message); }
    centerDraw();
    return;
  }
  if (what === "play") {  // temps de jeu (historique) : celui d'une autre PS5 attend le relais du moteur (what=playtime)
    PC.playOf = c.here ? "here" : id; PC.play = null; centerDraw();
    let pt = null, items = [];
    try { pt = c.here ? await api("/playtime") : await api(`/link/peer?instance=${encodeURIComponent(id)}&what=playtime`); } catch (e) { pt = null; }
    if (pt) { try { items = (c.here ? await api("/items") : await api(`/link/peer?instance=${encodeURIComponent(id)}&what=items`)) || []; } catch (e) { items = []; } }
    const titles = new Map(items.filter((x) => x.title_id).map((x) => [x.title_id, x.title]));
    PC.play = pt ? { list: Object.entries(pt).filter(([, s]) => s > 0).map(([tid, s]) => ({ tid, s, title: titles.get(tid) || tid })).sort((a, b) => b.s - a.s) } : { wait: !c.here, list: [] };
    if (state.tab === "center" && PC.playOf) centerDraw();
    return;
  }
  if (what === "logs") {  // lot 59 : journal du moteur (lecture seule), le plus récent en haut
    PC.logOf = c.here ? "here" : id; PC.log = null; if (!PC.logQ) PC.logQ = ""; centerDraw();
    try {
      const r = c.here ? await api("/logs/tail") : await api(`/link/peer?instance=${encodeURIComponent(id)}&what=logs`);
      PC.log = { lines: ((r && r.lines) || []).filter((l) => String(l).includes("PBC")).reverse().slice(0, 400) };
    } catch (e) { PC.log = { missing: e.status === 400 || e.status === 404, error: true, lines: [] }; }
    if (state.tab === "center" && PC.logOf) centerDraw();
    return;
  }
  if (what === "remote") { pcRemoteLoad(c); return; }
  if (what === "rules") { pcRulesLoad(c); return; }
  if (what === "likethis") { await pcLikeThis(c); return; }
  if (/^g(reboot|off):/.test(what)) { await pcGroupPower(what.slice(what.indexOf(":") + 1), what.startsWith("goff") ? "off" : "reboot"); return; }
  if (what === "diag") {
    PC.diagOf = c.here ? "here" : id; PC.diag = null; centerDraw();
    try { PC.diag = c.here ? await api("/network/test") : await post("/wan/test", { instance: id }); } catch (e) { PC.diag = { error: e.message }; }
    if (state.tab === "center" && PC.diagOf) centerDraw();
    return;
  }
  if (what.startsWith("app-update:")) {  // nos applis ici : la version plus récente trouvée par le moteur
    const tid = what.slice(11), n = tid === "PPSA99950" ? "Backup Center" : "PS5 Center", v = pcNewer(tid);
    if (!(await ask(T("Mettre à jour %s ?", n), `<p>${esc(T("Version %s : fichiers vérifiés, l'ancienne version est gardée. Jamais pendant une partie.", v))}</p>`, T("Mettre à jour"), T("Annuler")))) return;
    try { await post("/apps/install", { tid }); toast(T("%s : recherche puis installation…", n)); PC.suiteAt = 0; } catch (e) { toast(e.message); }
    return;
  }
  if (what === "group") { await pcChooseGroup(c); return; }
  if (what === "back") {  // 0.6.15 ; 0.6.18 : aussi sur l'autre PS5, par la liaison
    try {
      if (c.here) { await post("/launch-app/back", {}); PC.launched = ""; }
      else { await post("/link/launch-app/back", { instance: c.id }); PC.launchedOn = { ...(PC.launchedOn || {}), [c.id]: "" }; }
      toast(T("PS5 Center revient au premier plan"));
    } catch (e) { toast(e.message); }
    return;
  }
  if (what === "wake") { try { await post("/wake", { instance: id }); toast(T("Réveil demandé : PS5 Center dit quand elle répond")); } catch (e) { if (!(await hubEssaiCatch(e, () => pcAct(what, id)))) toast(e.message); } return; }  // 0.6.15
  if (what === "history") { PC.histOf = c && c.here ? "here" : id; PC.hist = null; centerDraw(); await pcLoadHistory(PC.histOf); if (state.tab === "center") centerDraw(); return; }
  if (what === "pkgto") { await pcPkgToPeer(c); return; }
  if (what === "movegame") { await pcMoveGame(); return; }
  if (what === "autos") { PC.autoOf = true; PC.autos = null; centerDraw(); await pcLoadAutos(); if (state.tab === "center") centerDraw(); return; }
  if (what === "library") {
    PC.libOf = id; PC.lib = null; PC.libOpen = -1; centerDraw();
    try { PC.lib = await api(`/link/peer-library?instance=${encodeURIComponent(id)}&fresh=1`); } catch (e) { PC.lib = { error: e.message, items: [] }; }
    if (state.tab === "center" && PC.libOf === id) centerDraw();
    return;
  }
  const name = c.here ? T("cette PS5") : c.name;
  if (what === "message") { pcMessage(c.here ? "" : c.id); return; }
  if (what === "link") { pcLinkSheet(c); return; }
  if (what === "close") {
    const note = c.fg.game ? T("Sur %s. Une partie non enregistrée est perdue.", name) : T("Sur %s.", name);
    if (await ask(T("Fermer %s ?", c.fg.title), `<p>${esc(note)}</p>`, T("Fermer"), T("Annuler")))
      pcRun(c.here ? "/app/close" : "/link/close-app", c.here ? { title_id: c.fg.tid } : { title_id: c.fg.tid, instance: c.id }, T("Appli fermée"));
  } else if (what === "update") {
    if (await ask(T("Mettre à jour Backup Center sur %s ?", name), `<p>${esc(T("La version de cette PS5 est envoyée et vérifiée là-bas ; l'ancienne version est gardée. Si un jeu est ouvert, fermez-le d'abord."))}</p>`, T("Mettre à jour"), T("Annuler")))
      pcRun("/update/push", { peer: c.id }, T("Mise à jour envoyée"));
  } else {
    const off = what === "off";
    let note = c.fg && c.fg.game ? T("Un jeu est ouvert (%s) : il sera fermé sans enregistrer.", c.fg.title) + " " : "";
    note += off ? T("On ne peut pas la rallumer à distance : il faudra appuyer sur son bouton.") : T("Elle revient seule ; PS5 Center dit quand elle répond, puis quand le moteur est prêt.");
    if (await ask(off ? T("Éteindre %s ?", name) : T("Redémarrer %s ?", name), `<p>${esc(note)}</p>`, off ? T("Éteindre") : T("Redémarrer"), T("Annuler")))
      pcRun(c.here ? "/power" : "/link/power", c.here ? { action: what } : { action: what, instance: c.id }, off ? T("Extinction demandée") : T("Redémarrage demandé"));
  }
}

// « Comme celle-ci » : les jeux de cette PS5 qu'une autre n'a pas, vérifiés un à un par le moteur (/deploy/plan), puis envoyés.
async function pcLikeThis(c) {
  if (!PC.games) { toast(T("Lecture des jeux de vos consoles…")); await pcLoadGames(); }
  const hi = PC.consoles.findIndex((x) => x.here), ti = PC.consoles.indexOf(c), name = pcName(c);
  let todo = (PC.games || []).map((g) => ({ g, mine: g.where.find((w) => w.i === hi && w.key) })).filter((x) => x.mine && !x.g.where.some((w) => w.i === ti) && !["PPSA99950", "PPSA99951"].includes(x.g.tid));
  if (!todo.length) { toast(T("%s a déjà tous les jeux de cette PS5.", name)); return; }
  todo = todo.slice(0, 20);  // 20 au plus par envoi : le reste au tour suivant
  toast(T("Vérification de %d jeux…", todo.length));
  for (const x of todo) {
    try { const j = await post("/deploy/plan", { source: { kind: "item", key: x.mine.key }, targets: [{ instance: c.id, place: "" }] }); const t = (j.targets || [])[0] || {}; x.bytes = j.bytes || 0; x.ok = !!t.ok; x.why = t.ok ? "" : t.why || ""; }
    catch (e) { x.ok = false; x.why = e.message; }
  }
  const ok = todo.filter((x) => x.ok), total = ok.reduce((a, x) => a + x.bytes, 0), refused = todo.filter((x) => !x.ok).map((x) => x.g.title + (x.why ? " (" + x.why + ")" : "")).join(", ");
  let note = ok.length ? T("%d jeux, %s en tout, copiés puis installés sur %s ; vérifiés chacun par le moteur (système, place, partie en cours).", ok.length, pcSize(total), name) : "";
  if (refused) note += (note ? " " : "") + T("Laissés de côté : %s.", refused);
  if (!ok.length) { toast(T("Rien à mettre sur %s", name) + " · " + note); return; }
  if (!(await ask(T("Mettre %d jeux sur %s ?", ok.length, name), `<p>${esc(note)}</p>`, T("Envoyer"), T("Annuler")))) return;
  for (const x of ok) { try { await post("/deploy", { source: { kind: "item", key: x.mine.key }, targets: [{ instance: c.id, place: "" }], wait_offline: false, replace: false }); } catch (e) { toast(e.message); } }
  toast(T("Envoi lancé : suivez-le dans Tâches"));
}

// Alimentation d'un groupe : les PS5 allumées, une à une, cette PS5 en dernier ; un bilan à la fin.
async function pcGroupPower(gid, action) {
  const g = pcGroupViews(PC.consoles || []).find((x) => x.id === gid);
  if (!g) return;
  const off = action === "off", up = g.items.filter((c) => c.online), skipped = g.items.length - up.length;
  const playing = (c) => !!(c.fg && c.fg.game), on = up.filter((c) => !playing(c));  // jamais pendant une partie : pas touchée
  const games = up.filter(playing).map((c) => pcName(c) + " (" + c.fg.title + ")").join(", ");
  const todo = [...on.filter((c) => !c.here), ...on.filter((c) => c.here)];  // cette PS5 en dernier
  if (!todo.length) { toast(games ? T("Jeu ouvert : pas touchée (%s)", games) : T("Aucune PS5 allumée dans ce groupe.")); return; }
  let note = T("PS5 allumées : %s.", on.map(pcName).join(", "));
  if (skipped) note += " " + T("Éteintes, laissées de côté : %d.", skipped);
  if (games) note += " " + T("Jeu ouvert : pas touchée (%s)", games) + ".";
  note += " " + (off ? T("On ne peut pas les rallumer à distance : il faudra appuyer sur leur bouton.") : T("Une PS5 qui copie ou envoie quelque chose refuse : elle est nommée à la fin."));
  if (!(await ask(off ? T("Éteindre le groupe « %s » ?", g.name) : T("Redémarrer le groupe « %s » ?", g.name), `<p>${esc(note)}</p>`, off ? T("Éteindre") : T("Redémarrer"), T("Annuler")))) return;
  let ok = 0;
  const refused = [];
  for (const c of todo) {
    try { await post(c.here ? "/power" : "/link/power", c.here ? { action } : { action, instance: c.id }); ok++; } catch (e) { refused.push(pcName(c) + " (" + e.message + ")"); }
  }
  toast(T("Demandé à %d PS5", ok) + (refused.length ? " · " + T("refusé : %s", refused.join(", ")) : "") + (games ? " · " + T("Jeu ouvert : pas touchée (%s)", games) : ""));
}

// Temps de jeu (historique) d'une console, le plus joué d'abord.
const pcHm = (s) => `${Math.floor(s / 3600)} h ${String(Math.floor(s / 60) % 60).padStart(2, "0")}`;
function pcPlayHtml() {
  const c = pcFind(PC.playOf === "here" ? "" : PC.playOf), P = PC.play, list = (P && P.list) || [];
  const total = list.reduce((a, x) => a + x.s, 0), top = Math.max(1, ...list.map((x) => x.s));
  const sid = PC.playOf === "here" ? "here" : PC.playOf, who = c ? pcName(c) : "";
  const rows = list.map((x) => `<div class="pc-row">${pcGameHead(x.tid, x.title, x.tid)}
    <div class="pc-right"><span class="pc-mem"><i style="width:${Math.max(3, Math.round(100 * x.s / top))}%"></i></span><b>${esc(pcHm(x.s))}</b>
    <button class="secondary small" data-pc-sess="${esc(x.tid)}" data-id="${esc(sid)}" data-title="${esc(T("Sessions de jeu · %s", x.title))}" data-who="${esc(who)}">${esc(T("Ses sessions"))}</button></div></div>`).join("");
  return `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button> <button class="secondary small" data-pc-sess="" data-id="${esc(sid)}" data-title="${esc(T("Consoles › Sessions de jeu · %s", who))}">${esc(T("Sessions de jeu"))}</button></p>
    <h2 class="pc-h">${esc(T("Consoles › Temps de jeu · %s", c ? pcName(c) : ""))} <small>${esc(!P ? T("Lecture des jeux de vos consoles…") : list.length ? T("%s au total", pcHm(total)) : "")}</small></h2>
    ${P && P.wait ? `<p class="muted">${esc(c && !c.online ? T("%s ne répond pas : son temps de jeu s'affichera quand elle sera allumée.", pcName(c)) : T("Lecture impossible : son Backup Center est peut-être trop ancien."))}</p>`
      : P && !list.length ? `<p class="muted">${esc(T("Aucun temps de jeu relevé pour l'instant."))}</p>` : `<div class="pc-list">${rows}</div>`}
    <p class="muted">${esc(T("Compté par notre moteur quand un jeu est au premier plan."))}</p>`;
}

// Lot 62 : sessions de jeu d'une PS5 (« here » ou une instance), d'un jeu ou de toutes ; par jour, total 7 et 30 jours.
const pcMin = (m) => (m < 60 ? T("%d min", m) : T("%d h %s", Math.floor(m / 60), String(m % 60).padStart(2, "0")));  // « 1 h 05 » ; arabe « 1 س 05 د »
const pcSessClock = (t) => { const d = new Date(t * 1000); return `${String(d.getHours()).padStart(2, "0")}:${String(d.getMinutes()).padStart(2, "0")}`; };
// Jeux : sur cette PS5 si le jeu y est, sinon la première PS5 allumée qui l'a (comme la télé).
function pcSessBtn(g) {
  const w = g.where.find((x) => PC.consoles[x.i] && PC.consoles[x.i].here) || g.where.find((x) => PC.consoles[x.i] && PC.consoles[x.i].online);
  if (!w) return "";
  const c = PC.consoles[w.i];
  return `<button class="secondary small" data-pc-sess="${esc(g.tid)}" data-id="${esc(c.here ? "here" : c.id)}" data-title="${esc(T("Sessions de jeu · %s", g.title))}" data-who="${esc(pcName(c))}">${esc(T("Sessions de jeu"))}</button>`;
}
async function pcOpenSessions(id, tid, title, who) {
  PC.sess = { id, tid, title, who, data: null }; centerDraw();
  const q = `limit=200${tid ? "&title=" + encodeURIComponent(tid) : ""}`;
  let data;
  try {
    const r = id === "here" ? await api(`/playtime/sessions?${q}`) : await api(`/link/peer?instance=${encodeURIComponent(id)}&what=sessions&${q}`);
    data = { list: ((r && r.sessions) || []).filter((x) => x.start > 0).sort((a, b) => b.start - a.start) };
  } catch (e) { data = { missing: e.status === 400 || e.status === 404, error: true, list: [] }; }
  if (PC.sess && PC.sess.id === id && PC.sess.tid === tid) { PC.sess.data = data; if (state.tab === "center") centerDraw(); }
}
function pcSessHtml() {
  const S = PC.sess, D = S.data, list = (D && D.list) || [], now = Date.now() / 1000;
  const sum = (days) => list.filter((x) => x.start >= now - days * 86400).reduce((a, x) => a + (x.minutes || 0), 0);
  const totals = !D ? T("Lecture…") : D.error || !list.length ? "" : T("7 jours : %s · 30 jours : %s", pcMin(sum(7)), pcMin(sum(30)));
  const sub = S.who ? (totals ? S.who + " · " + totals : S.who) : totals;
  let html = "", day = "";
  for (const x of list) {
    const d = pcDay(x.start);
    if (d !== day) { day = d; html += `<h3 class="pc-day">${esc(d)} · ${esc(pcMin(list.filter((o) => pcDay(o.start) === d).reduce((a, o) => a + (o.minutes || 0), 0)))}</h3>`; }
    const what = S.tid ? "" : (x.name || x.title || "");
    const line = what ? (x.account ? what + " · " + x.account : what) : (x.account || "");
    html += `<div class="pc-row"><div><b>${esc(line)}</b><small class="pc-ltr">${esc(pcSessClock(x.start) + " – " + (x.open ? "…" : pcSessClock(x.end > 0 ? x.end : x.start + (x.minutes || 0) * 60)))}</small></div><div class="pc-right">${x.open ? `<span class="pill ok">${esc(T("en cours"))}</span>` : ""}<b>${esc(pcMin(x.minutes || 0))}</b></div></div>`;
  }
  const body = !D ? "" : D.missing ? `<p class="warn">${esc(T("Le moteur de cette PS5 ne relève pas encore les sessions de jeu : mettez Backup Center à jour sur cette PS5."))}</p>`
    : D.error ? `<p class="bad">${esc(T("Lecture impossible : la PS5 ne répond pas. Réessayez."))}</p>`
    : !list.length ? `<p class="muted">${esc(T("Aucune session de jeu relevée pour l'instant."))}</p>`
    : `<div class="pc-list">${html}</div><p class="muted">${esc(T("Compté par notre moteur quand un jeu est au premier plan."))}</p>`;
  return `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button> <button class="secondary small" data-pc-sess="${esc(S.tid)}" data-id="${esc(S.id)}" data-title="${esc(S.title)}" data-who="${esc(S.who)}">${esc(T("Actualiser"))}</button></p>
    <h2 class="pc-h">${esc(S.title)} <small>${esc(sub)}</small></h2>${body}`;
}

// Lot 59 : journal du moteur d'une PS5 (lignes PBC…), recherche et « Copier » (lecture seule).
const pcLogSplit = (l) => { const m = /^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d) (.*)$/.exec(String(l).trimEnd()); const when = m ? m[1] : "", what = m ? m[2] : String(l); return { when, what: what.startsWith("PBC2 ") ? what.slice(5) : what }; };
const pcLogShown = () => { const q = (PC.logQ || "").toLowerCase(); return ((PC.log && PC.log.lines) || []).filter((l) => !q || String(l).toLowerCase().includes(q)); };
const pcLogRows = () => pcLogShown().map((l) => { const x = pcLogSplit(l); return `<div class="pc-log-row"><time>${esc(x.when)}</time><span>${esc(x.what)}</span></div>`; }).join("");
const pcLogSub = () => { const n = pcLogShown().length; return !PC.log ? T("Lecture…") : PC.log.error ? "" : PC.logQ ? T("%d lignes contiennent « %s »", n, PC.logQ) : T("%d lignes du moteur, la plus récente en haut · lecture seule", n); };
// Copier : le presse-papiers du navigateur, sinon (page en http) une zone de texte sélectionnée.
async function pcCopy(text) {
  try { if (navigator.clipboard && window.isSecureContext) { await navigator.clipboard.writeText(text); return true; } } catch (e) { /* repli */ }
  const ta = document.createElement("textarea");
  ta.value = text; ta.setAttribute("readonly", ""); ta.style.position = "fixed"; ta.style.opacity = "0";
  document.body.appendChild(ta); ta.select();
  let ok = false;
  try { ok = document.execCommand("copy"); } catch (e) { ok = false; }
  ta.remove();
  return ok;
}
function pcLogHtml() {
  const c = pcFind(PC.logOf === "here" ? "" : PC.logOf), L = PC.log;
  const body = !L ? "" : L.missing ? `<p class="warn">${esc(T("Le moteur de cette PS5 ne donne pas encore son journal : mettez Backup Center à jour sur cette PS5."))}</p>`
    : L.error ? `<p class="bad">${esc(T("Journal illisible : la PS5 ne répond pas. Réessayez."))}</p>`
    : `<p class="pc-log-tools"><input type="search" id="pc-log-q" value="${esc(PC.logQ || "")}" placeholder="${esc(T("Rechercher dans le journal"))}" aria-label="${esc(T("Rechercher dans le journal"))}">
       <button class="secondary small" id="pc-log-copy">${esc(T("Copier"))}</button></p>
       <div class="pc-log" id="pc-log-list">${pcLogRows() || `<p class="muted">${esc(L.lines.length ? T("Aucune ligne ne contient ce texte.") : T("Aucune ligne du moteur pour l'instant."))}</p>`}</div>`;
  return `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button> <button class="secondary small" data-pc-act="logs" data-id="${esc(PC.logOf === "here" ? "" : PC.logOf)}">${esc(T("Relire"))}</button></p>
    <h2 class="pc-h">${esc(T("Consoles › Journal du moteur · %s", c ? pcName(c) : ""))} <small id="pc-log-sub">${esc(pcLogSub())}</small></h2>${body}`;
}
// Après le dessin : la recherche filtre la liste sans tout redessiner (le champ garde la main).
function pcLogWire() {
  const q = $("#pc-log-q");
  if (q) q.oninput = () => {
    PC.logQ = q.value;
    $("#pc-log-list").innerHTML = pcLogRows() || `<p class="muted">${esc(T("Aucune ligne ne contient ce texte."))}</p>`;
    $("#pc-log-sub").textContent = pcLogSub();
  };
  const b = $("#pc-log-copy");
  if (b) b.onclick = async () => {
    const text = pcLogShown().join("\n");
    if (!text) { toast(T("Rien à copier")); return; }
    if (await pcCopy(text)) { toast(T("%d lignes copiées", pcLogShown().length)); return; }
    const sel = window.getSelection(), range = document.createRange();  // sinon : la liste sélectionnée, à copier soi-même
    range.selectNodeContents($("#pc-log-list")); sel.removeAllRanges(); sel.addRange(range);
    toast(T("Copie impossible : le texte est sélectionné, copiez-le à la main"));
  };
}

// Diagnostic : ports de cette PS5 (comme Backup Center › Paramètres › Réseau) ou liaison par Internet d'une PS5 à distance.
const pcFill = (key, args) => { let i = 0; return T(key).replace(/%s/g, () => (args || [])[i++] ?? ""); };
function pcDiagHtml() {
  const c = pcFind(PC.diagOf === "here" ? "" : PC.diagOf), d = PC.diag;
  const ports = ((d && d.ports) || []).map((r) => {
    const what = { web: T("Page web et liaison"), center: "PS5 Center", discovery: T("Découverte"), wan: T("PS5 à distance") }[r.what] || "BitTorrent";
    // 3.2.62 : l'accès par Internet pas activé est un choix (gris), avec l'endroit où l'activer ; jamais un défaut.
    const stt = r.what === "wan" && r.state === "off" ? T("pas activé (Backup Center › Paramètres › Réseau)") : { open: T("répond"), closed: T("ne répond pas"), off: T("désactivée") }[r.state] || T("pas encore dans le moteur");
    return `<div class="pc-row"><div><b>${esc(what)}</b><small>${esc(r.proto + " " + r.port)}</small></div><span class="pill ${r.state === "open" ? "ok" : r.state === "closed" ? "bad" : ""}">${esc(stt)}</span></div>`;
  }).join("");
  const steps = ((d && d.steps) || []).map((st) => `<div class="pc-row"><div><b class="${st.state === "ok" ? "ok" : st.state === "bad" ? "bad" : "warn"}">${st.state === "ok" ? "✓" : st.state === "bad" ? "✗" : "!"} ${esc(pcFill(st.key, st.args))}</b>${st.detail_key ? `<small>${esc(pcFill(st.detail_key, st.detail_args))}</small>` : ""}</div></div>`).join("");
  return `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button> <button class="secondary small" data-pc-act="diag" data-id="${esc(PC.diagOf === "here" ? "" : PC.diagOf)}">${esc(T("Refaire le test"))}</button></p>
    <h2 class="pc-h">${esc(T("Consoles › Diagnostic · %s", c ? pcName(c) : ""))} <small>${esc(!d ? T("Test en cours…") : "")}</small></h2>
    ${d && d.error ? `<p class="bad">${esc(T("Test impossible : moteur injoignable"))}</p>` : ""}<div class="pc-list">${ports}${steps}</div>
    ${d && d.address ? `<p class="muted">${esc(T("Adresse de cette PS5 : %s", d.address))}</p>` : ""}`;
}

// Mettre un jeu de cette PS5 aussi sur une PS5 jumelée : place libre vérifiée, jamais pendant une partie là-bas, puis
// /link/send-check (système trop ancien : confirmation) et /link/send-game, comme Backup Center.
// Jeux › « Envoyer sa partie à un ami… » : choisir l'ami, puis la même proposition que « Lui envoyer… ».
async function pcSendSave(key) {
  const g = (PC.games || []).find((x) => x.where.some((w) => w.key === key)), mine = g && g.where.find((w) => w.key === key);
  const friends = (PC.hosts || []).filter((h) => h.can_send);
  if (!mine || !friends.length) return;
  let h = friends[0];
  if (friends.length > 1) {
    const html = `<p class="muted">${esc(T("Il reçoit une proposition à accepter à sa télé ; sa partie à lui est sauvegardée d'abord."))}</p>` +
      friends.map((f, i) => `<label class="pc-radio"><input type="radio" name="pc-friend-to" value="${i}" ${i === 0 ? "checked" : ""}> ${esc(f.name || T("Ami"))}</label>`).join("");
    if (!(await ask(T("Envoyer la partie de « %s » à…", g.title), html, T("Continuer"), T("Annuler")))) return;
    h = friends[Number(($("input[name=pc-friend-to]:checked") || {}).value || 0)];
  }
  await pcPropose(h, { kind: "save", title: g.title, tid: g.tid, key, bytes: mine.save });
}
// « Pour faire de la place » : désinstaller ICI un jeu présent aussi sur une autre PS5 — d'abord une copie de sa partie
// (tâche de sauvegarde de Backup Center, POST /tasks), attendue jusqu'au bout (GET /tasks), puis la désinstallation
// (mêmes confirmations que « Désinstaller de … », jamais si le jeu est ouvert), suivie (GET /games/uninstall).
const pcWait = (ms) => new Promise((r) => setTimeout(r, ms));
async function pcFreeHere(key) {
  if (PC.freeJob) { toast(T("Une désinstallation est déjà en cours.")); return; }
  const g = (PC.games || []).find((x) => x.where.some((w) => w.key === key)), mine = g && g.where.find((w) => w.key === key);
  if (!g) return;
  const me = (PC.consoles || []).find((c) => c.here) || {};
  if (me.fg && me.fg.tid === g.tid) { toast(T("Le jeu est ouvert : fermez-le d'abord.")); return; }
  const other = g.where.map((w) => PC.consoles[w.i]).find((c) => c && !c.here);
  let info;
  try { info = await api(`/games/uninstall-info?title_id=${encodeURIComponent(g.tid)}`); } catch (e) { toast(e.message); return; }
  const kind = typeof info.kind === "string" ? info.kind : "image", byConsole = info.by === "console";
  const how = kind === "pkg" ? T("Lancé depuis son .pkg (Kraken) : la console le désinstalle elle-même.") : byConsole ? T("Installé par la console : elle le désinstalle elle-même ; rien d'autre à supprimer.") : T("Le jeu est retiré de ShadowMountPlus puis désinstallé.");
  const note = (mine.save ? T("D'abord une copie de sa partie (%s), attendue jusqu'au bout ; puis la désinstallation, qui libère %s. Le jeu reste sur %s.", pcSize(mine.save), pcSize(mine.bytes), other ? pcName(other) : "")
    : T("Aucune partie ici. La désinstallation libère %s ; le jeu reste sur %s.", pcSize(mine.bytes), other ? pcName(other) : "")) + " " + how;
  const head = T("Désinstaller %s de cette PS5 ?", g.title);
  let del = false;
  if (kind === "pkg" || kind === "folder" || kind === "image") {
    const keep = kind === "pkg" ? T("Désinstaller et garder le .pkg") : kind === "folder" ? T("Désinstaller et garder le dossier") : T("Désinstaller et garder l'image");
    const drop = kind === "pkg" ? T("Désinstaller et supprimer le .pkg") : kind === "folder" ? T("Désinstaller et supprimer le dossier") : T("Désinstaller et supprimer l'image");
    const r = await pcChoose(head, `<p>${esc(note)}</p>`, [["keep", keep, "secondary"], ["drop", drop, "danger"], ["no", T("Annuler")]], "no", "no");
    if (r === "no") return;
    if (r === "drop") { if (!(await ask(T("Définitif"), `<p>${esc(T("Définitif : pas de corbeille."))}</p>`, T("Continuer"), T("Annuler")))) return; del = true; }
  } else if (!(await ask(head, `<p>${esc(note)}</p>`, T("Continuer"), T("Annuler")))) return;
  if (!(await ask(T("Dernière confirmation"), `<p>${esc(head)}</p>`, T("Désinstaller"), T("Annuler")))) return;
  PC.freeJob = { title: g.title, step: "start", pct: -1 }; centerDraw();
  const end = (msg) => { PC.freeJob = null; toast(msg); pcLoadGames().then(() => state.tab === "center" && centerDraw()); };
  try {
    await post("/games/uninstall", { title_id: g.tid, delete_source: del, confirm: "DESINSTALLER" });  // le moteur copie d'abord les parties lui-même
    toast(T("Désinstallation de %s lancée : ses parties sont copiées d'abord.", g.title));
    for (;;) {
      await pcWait(2000);
      const st = await api("/games/uninstall");
      if (st.state === "running" || !st.state) {
        PC.freeJob.step = st.step || "start";
        if (st.step === "backup_saves" && st.backup_task) {  // l'avancement de la copie des parties : seulement à cette étape
          try { const l = await api("/tasks"), t = (Array.isArray(l) ? l : l.tasks || []).find((x) => x.id === st.backup_task); PC.freeJob.pct = t && t.progress >= 0 ? Math.round(t.progress <= 1 ? t.progress * 100 : t.progress) : -1; } catch (e) {}
        }
        if (state.tab === "center" && PC.view === "games" && !document.querySelector(".modal")) centerDraw();
        continue;
      }
      end(st.state === "failed" ? T("Désinstallation de %s : %s", g.title, pcErr(st)) : T("%s désinstallé de cette PS5.", g.title));
      return;
    }
  } catch (e) { end(e.message); }
}
// ---- Installer sur… (docs/CONCEPTION-deploiement.md) : comme la télé. L'aperçu, l'envoi, le suivi et le rapport viennent du
// moteur (/deploy) ; la page grise avec la raison du plan et ne devine rien. Moteur sans /deploy (404) : /install/from.
const pcDepNeed = (s) => s.bytes + 512 * 1048576;  // comme le moteur (install/options) : la taille et 512 Mio
// 4/12 : le nom d'un disque tel que le moteur l'écrit, en français (« Interne », « USB 1 », « Stockage étendu », « Stockage M.2 »,
// « Salon · Interne » pour une autre PS5) : traduit à l'affichage, le nom de la console gardé tel quel.
function pcPlaceText(label) {
  const s = String(label || ""), at = s.lastIndexOf(" · ");
  return at >= 0 ? s.slice(0, at + 3) + T(s.slice(at + 3)) : T(s);
}
const pcDepPlace = (t) => { const p = t.place_label || "", n = (t.name || "") + " · "; return pcPlaceText(p.startsWith(n) ? p.slice(n.length) : p); };  // « Salon · Interne » : le nom est déjà sur la ligne
const pcDepOver = (st) => ["done", "already", "refused", "failed", "cancelled"].includes(st);
function pcDepNew(step) {
  return (PC.dep = { step, src: null, disks: [], pick: -1, dst: null, console: false, onlyConsole: false, jobs: null, refused: [], error: "", version: "", legacy: false, game: null, busy: false });
}
async function pcDepRead(D) {
  const [dep, places, libs, items, imgs, ov] = await Promise.all([api("/deploy").catch(() => null), api("/files/places").catch((e) => { D.error = e.message; return []; }), api("/gamelibs/games").catch(() => ({})), api("/items").catch(() => []), imagesList(true, 1).catch(() => ({})),  // 4/12 : une demande (4 s au plus), comme la télé ; jamais la boucle de 45 s
    D.game ? api("/saves/overview?full=1").catch(() => null) : null]);  // 3.2.65 : toutes les copies du jeu
  D.legacy = !(dep && Array.isArray(dep.jobs));
  D.disks = (places || []).filter((p) => p.kind === "here" || p.kind === "peer").map((p) => ({ id: p.id, inst: p.kind === "peer" ? p.id.split(":")[1] || "" : "", label: pcPlaceText(p.label), free: p.free || 0 }));
  const bytes = new Map((items || []).map((it) => [it.key, (it.components || []).filter((x) => x.part !== "save").reduce((a, x) => a + (x.bytes || 0), 0)]));
  const src = (libs.games || []).map((x) => ({ kind: "file", title: x.title || "", tid: x.title_id || "", place: x.place, label: pcPlaceText(x.place_label), path: x.path, bytes: x.size || 0, dir: !!x.dir, pkg: x.container === "pkg" }));
  for (const x of imgs.images || []) {
    const tid = x.title_id || "";
    if (x.path.startsWith("/user/app/") || tid === "PPSA99950" || tid === "PPSA99951" || src.some((y) => y.path === x.path)) continue;  // installé par la console, nos applis, ou déjà listé
    src.push({ kind: "file", title: x.title || tid, tid, place: (x.disk || {}).id || "", label: pcPlaceText((x.disk || {}).label), path: x.path, bytes: x.size || bytes.get(x.item) || 0, dir: x.kind === "folder", pkg: x.container === "pkg" });
  }
  src.sort((a, b) => (a.title < b.title ? -1 : a.title > b.title ? 1 : 0));
  // 4/12 : la console lit encore ses jeux (« busy ») : on montre déjà ce qu'on a, puis on relit toutes les 3 s (20 fois au plus).
  D.imgBusy = !!(imgs && imgs.busy);
  if (D.imgBusy && !D.game && (D.reread || 0) < 20) {
    D.reread = (D.reread || 0) + 1;
    setTimeout(async () => { if (PC.dep === D && D.step === 0 && state.tab === "center") { await pcDepRead(D); if (PC.dep === D && D.step === 0) centerDraw(); } }, 3000);
  }
  if (!D.game) { D.src = src; return; }
  // Un jeu de la bibliothèque : le jeu installé ici, puis ses fichiers connus, puis ses copies (la plus récente d'abord).
  const g = D.game, mine = g.where.find((w) => w.key && (PC.consoles[w.i] || {}).here), list = [];
  if (mine && !D.legacy) list.push({ kind: "item", key: mine.key, title: g.title, tid: g.tid, bytes: mine.bytes, label: pcName(PC.consoles[mine.i]) });
  list.push(...src.filter((x) => x.tid === g.tid));
  if (!D.legacy) for (const x of ((ov && ov.entries) || []).filter((x) => x.title_id === g.tid))
    for (const b of [...(x.backups || [])].sort((p, q) => (q.created_unix || 0) - (p.created_unix || 0)))
      if (b.bundle && !/^(peer|remote:)/.test(b.place || "")) list.push({ kind: "backup", key: b.bundle.split("/").pop(), place: b.place, label: pcPlaceText(b.place_label), title: g.title, tid: g.tid, bytes: 0 });
  D.src = list;
  D.pick = 0;
  if (!list.length) D.error = T("Ce jeu n'est que sur une autre PS5 : ouvrez PS5 Center sur elle pour l'installer ailleurs.");
  else await pcDepPlan(D);
}
const pcDepSource = (s) => (s.kind === "item" ? { kind: "item", key: s.key } : s.kind === "backup" ? { kind: "backup", place: s.place, bundle: s.key } : { kind: "file", place: s.place, path: s.path, dir: s.dir, title: s.title, title_id: s.tid });
function pcDepRow(t) {
  const i = (PC.consoles || []).findIndex((c) => (c.here ? "here" : c.id) === t.instance);
  const r = { i, inst: t.instance, name: i >= 0 ? pcName(PC.consoles[i]) : t.name || "", disk: t.dst || "", label: pcDepPlace(t), free: t.free || 0, ok: !!t.ok, why: pcErr(t, "why"), on: false, wait: false };
  if (!r.ok && t.known && !t.online && !(t.there || {}).present) Object.assign(r, { ok: true, wait: true, why: T("éteinte : partira à son retour"), disk: "", label: "" });
  return r;
}
async function pcDepPlan(D) {
  D.dst = null; D.version = ""; D.error = "";
  if (D.legacy) { pcDeployTargets(D); return; }
  D.busy = true;
  let first = "";
  for (;;) {
    const s = D.src[D.pick];
    try {
      const j = await post("/deploy/plan", { source: pcDepSource(s), targets: (PC.consoles || []).filter((c) => c.here || c.id).map((c) => ({ instance: c.here ? "here" : c.id, place: "" })) });
      s.bytes = j.bytes || 0; s.pkg = j.kind === "pkg"; D.version = j.version || "";
      D.dst = (j.targets || []).map(pcDepRow);
      const as = ((j.targets || [])[0] || {}).as || [];
      D.onlyConsole = s.pkg && as.length === 1;
      D.console = D.onlyConsole;
      break;
    } catch (e) {
      first = first || e.message;
      if (D.game && D.pick + 1 < D.src.length) { D.pick++; continue; }  // la source suivante
      D.error = first;
      D.dst = [];
      break;
    }
  }
  D.busy = false;
}
async function pcDeployOpen() {
  const D = pcDepNew(0);
  centerDraw();
  await pcDepRead(D);
  if (PC.dep === D) centerDraw();
}
async function pcInstallGame(tid, title) {
  const g = (PC.games || []).find((x) => x.tid === tid && x.title === title);
  if (!g) return;
  const D = pcDepNew(1);
  D.game = g; D.busy = true;
  centerDraw();
  await pcDepRead(D);
  D.busy = false;
  if (PC.dep === D) centerDraw();
}
// Moteur sans /deploy : l'aperçu se fait ici, une ligne par console et son disque le plus libre.
function pcDeployTargets(D) {
  const s = D.src[D.pick];
  D.dst = (PC.consoles || []).map((c, i) => {
    const t = { i, inst: c.here ? "here" : c.id, name: pcName(c), disk: "", label: "", free: 0, why: "", on: false, ok: false, wait: false };
    let same = false;
    for (const d of D.disks) {
      if (d.inst !== (c.here ? "" : c.id)) continue;
      if (c.here && d.id === s.place) { same = true; continue; }
      if (!t.disk || d.free > t.free) Object.assign(t, { disk: d.id, label: d.label, free: d.free });
    }
    const there = !!s.tid && !!PC.hasTitle && PC.hasTitle.has(i + "|" + s.tid);
    t.why = !c.online ? T("Éteinte ou injoignable") : there ? T("déjà là") : c.fg && c.fg.game ? T("partie en cours") : !t.disk ? (same ? T("déjà sur ce disque") : T("aucun disque vu d'ici"))
      : !s.bytes ? T("taille inconnue") : t.free < pcDepNeed(s) ? T("pas assez de place") : "";
    t.ok = !t.why;
    return t;
  });
}
function pcDeployHtml() {
  const D = PC.dep, back = `<p><button class="secondary small" data-pc-depback>‹ ${esc(T("Retour"))}</button> ${D.step < 2 ? `<button class="secondary small" data-pc-depfollow>${esc(T("Suivi"))}</button>` : ""}</p>`;
  if (D.step === 0) {
    if (!D.src) return `${back}<h2 class="pc-h">${esc(T("Installer un jeu"))} <small>${esc(T("Lecture…"))}</small></h2>`;
    const rows = D.src.map((x, i) => `<div class="pc-row">${pcGameHead(x.tid, x.title, (x.tid ? x.tid + " · " : "") + (x.bytes ? pcSize(x.bytes) : T("taille inconnue")) + " · " + x.label)}
      <div class="pc-right"><span class="pill">${esc(x.pkg ? ".pkg" : x.dir ? T("dossier") : T("image"))}</span><button class="primary small" data-pc-deppick="${i}">${esc(T("Installer sur…"))}</button></div></div>`).join("");
    return `${back}<h2 class="pc-h">${esc(T("Installer un jeu"))} <small>${esc(D.error || [D.src.length ? T("%d jeux, .pkg ou homebrews", D.src.length) : "", D.imgBusy ? T("Lecture des jeux de la console…") : ""].filter(Boolean).join(" · "))}</small></h2>
      <div class="pc-list">${rows || (D.error ? "" : D.imgBusy ? `<p class="muted">${esc(T("Lecture des jeux de la console…"))}</p>` : `<p class="muted">${esc(pcNoBc() ? T("Rien à déployer : installez Backup Center pour ajouter une bibliothèque de jeux, ou mettez un .pkg ou une image sur cette PS5.") : T("Rien à déployer : ajoutez une bibliothèque de jeux dans Backup Center, ou mettez un .pkg ou une image sur cette PS5."))}</p>`)}</div>`;
  }
  if (D.step === 1) {
    const s = (D.src || [])[D.pick], title = D.game ? D.game.title : s ? s.title : "", head = `${back}<h2 class="pc-h">${esc(T("Installer « %s »", title))}</h2>`;
    if (D.error && !D.busy) return `${head}<p class="pc-warn">${esc(D.error)}</p>${D.game && D.game.where.some((w) => w.key) ? `<p class="muted">${esc(T("Vous pouvez encore l'envoyer par une copie : « Mettre aussi sur… »."))}</p><p><button class="secondary" data-pc-depsend>${esc(T("Mettre aussi sur…"))}</button></p>` : ""}`;
    if (!D.dst || !s) return `${head}<p class="muted">${esc(T("Le moteur vérifie chaque PS5…"))}</p>`;
    const on = D.dst.filter((t) => t.on).length, views = pcGroupViews(PC.consoles || []).filter((v) => v.name);
    const rows = D.dst.map((t, i) => {
      const mine = D.legacy || t.wait ? [] : D.disks.filter((d) => d.inst === (t.inst === "here" ? "" : t.inst));
      const disk = mine.length > 1 ? `<select data-pc-depdisk="${i}" aria-label="${esc(T("Disque") + " · " + t.name)}">${mine.map((d) => `<option value="${esc(d.id)}" ${d.id === t.disk ? "selected" : ""}>${esc(d.label.startsWith(t.name + " · ") ? d.label.slice(t.name.length + 3) : d.label)} · ${esc(T("%s libres", pcSize(d.free)))}</option>`).join("")}</select>` : t.label ? `<small>${esc(t.label + " · " + T("%s libres", pcSize(t.free)))}</small>` : "";
      return `<div class="pc-row ${t.ok ? "" : "dim"}"><label class="pc-radio"><input type="checkbox" data-pc-deptgt="${i}" ${t.on ? "checked" : ""} ${t.ok ? "" : "disabled"}> <b>${esc(t.name)}</b></label>
      <div class="pc-right">${disk}<span class="pill ${!t.ok ? "warn" : t.why ? "" : "ok"}">${esc(t.why || T("prête"))}</span></div></div>`;
    }).join("");
    const grp = views.map((v, i) => `<button class="secondary small" data-pc-depgrp="${i}">${esc(v.name)}</button>`).join(" ");
    const line = pcSize(s.bytes) + (D.version ? " · " + T("Version %s", D.version) : "") + (s.label ? " · " + T("depuis %s", s.label) : "");
    return `${head}<div class="pc-row pc-dephead">${pcGameHead(s.tid, s.title || title, line)}</div>
      <h3 class="pc-todo-h">${esc(on ? T("Sur %d PS5 · %s à copier", on, pcSize(s.bytes * on)) : T("Sur quelles PS5 ?"))}</h3>
      <p><button class="secondary small" data-pc-depgrp="all">${esc(T("Toutes les PS5 possibles"))}</button> <button class="secondary small" data-pc-depgrp="none">${esc(T("Aucune"))}</button> ${grp}</p>
      <div class="pc-list">${rows}</div>
      ${s.pkg ? `<p><label>${esc(T("Façon : %s", "").trim())} <select data-pc-dephow ${D.onlyConsole ? "disabled" : ""}>${D.onlyConsole ? "" : `<option value="0" ${D.console ? "" : "selected"}>${esc(T("lancé depuis son .pkg"))}</option>`}<option value="1" ${D.console ? "selected" : ""}>${esc(T("installé par la console"))}</option></select></label></p>` : ""}
      <p><button class="primary" data-pc-depgo ${D.busy ? "disabled" : ""}>${esc(D.busy ? T("Envoi des demandes…") : T("Installer…"))}</button></p>`;
  }
  const names = { done: T("terminée"), already: T("déjà là"), refused: T("refusée"), failed: T("échec"), cancelled: T("arrêtée"), offline: T("attend son retour"), copy: T("copie"), verify: T("vérification"), install: T("installation") };
  const tone = (st) => (st === "done" || st === "already" ? "ok" : st === "failed" || st === "refused" ? "bad" : st === "cancelled" ? "warn" : "");
  const jobs = (D.jobs || []).map((j) => {
    const lines = j.targets.map((t) => {
      const live = !pcDepOver(t.state), again = !D.legacy && ["failed", "cancelled", "refused"].includes(t.state), moving = t.state === "copy" || t.state === "verify";
      const c = (PC.consoles || []).find((x) => (x.here ? "here" : x.id) === t.instance), name = c ? pcName(c) : t.name || "";
      const sub = t.error ? pcErr(t) : moving && t.bps > 0 ? pcSize(t.bps) + "/s" + (t.eta > 0 ? " · " + T("reste %s", pcMin(Math.max(1, Math.floor(t.eta / 60)))) : "") : pcDepPlace(t);
      const ids = `data-id="${esc(j.id)}" data-inst="${esc(t.instance || "")}" data-name="${esc(name)}"`;
      return `<div class="pc-row pc-depline"><div><b>${esc(name)}</b><small class="${t.error ? "bad" : ""}">${esc(sub)}</small></div>
        <div class="pc-right">${moving && t.bytes_total ? `<span class="pc-mem"><i style="width:${Math.min(100, Math.round(100 * t.bytes_done / t.bytes_total))}%"></i></span>` : ""}<span class="pill ${tone(t.state)}">${esc(t.state === "done" && !t.confirmed ? T("demandée à la console") : names[t.state] || T("en attente"))}</span>${live ? `<button class="danger small" data-pc-depact="cancel" ${ids}>${esc(T("Arrêter…"))}</button>` : ""}${again ? `<button class="secondary small" data-pc-depact="retry" ${ids}>${esc(T("Relancer"))}</button>` : ""}</div></div>`;
    }).join("");
    const ids = `data-id="${esc(j.id)}"`;
    const all = D.legacy ? "" : j.finished ? `<button class="secondary small" data-pc-depact="remove" ${ids}>${esc(T("Retirer du rapport"))}</button>` : j.targets.length > 1 ? `<button class="danger small" data-pc-depact="cancel" ${ids}>${esc(T("Tout arrêter"))}</button>` : "";
    return `<section class="pc-depjob"><div class="pc-row">${pcGameHead(j.title_id || "", j.title, (j.created ? pcAgo(j.created) : "") + (j.source_label ? " · " + T("depuis %s", j.source_label) : ""))}<div class="pc-right">${all}</div></div>${lines}</section>`;
  }).join("");
  return `${back}<h2 class="pc-h">${esc(T("Installations"))} <small>${esc(D.jobs ? T("Jeux envoyés : %d", D.jobs.length) : T("Lecture…"))}</small></h2>
    ${D.refused.map((r) => `<p class="bad">${esc(T("Refusé : %s", r))}</p>`).join("")}${jobs || (D.jobs && !D.refused.length ? `<p class="muted">${esc(T("Aucune installation."))}</p>` : "")}`;
}
// Le suivi : 3 s pendant un envoi, 15 s sinon, seulement sur cet écran et quand la page est visible.
async function pcDeployPoll(D) {
  clearTimeout(PC.depTimer);
  if (PC.dep !== D || D.step !== 2 || state.tab !== "center") return;
  if (document.visibilityState === "visible") {
    try {
      if (!D.legacy) D.jobs = await api("/deploy").then((j) => j.jobs || [], async (e) => { if (D.jobs) throw e; D.legacy = true; return null; });
      if (D.legacy) D.jobs = ((await api("/tasks?brief=1")).tasks || []).filter((t) => t.type === "install_job").map((t) => ({ id: t.id, title: t.title, finished: !["running", "queued"].includes(t.state),
        targets: [{ name: t.target, state: t.state === "running" ? t.step : t.state, confirmed: true, error: t.error, bytes_done: (t.progress || {}).bytes_done, bytes_total: (t.progress || {}).bytes_total }] }));
    } catch (e) { D.jobs = D.jobs || []; }
    if (PC.dep !== D || D.step !== 2) return;
    if (!document.querySelector(".modal")) centerDraw();
  }
  PC.depTimer = setTimeout(() => pcDeployPoll(D), (D.jobs || []).some((j) => !j.finished) ? 3000 : 15000);
}
function pcDeployBind() {
  const D = PC.dep;
  if (!D) return;
  const draw = () => { if (PC.dep === D) centerDraw(); };
  $$("[data-pc-depback]").forEach((b) => b.onclick = () => { if (D.busy && D.dst) return; if (D.step === 1 && !D.game) { D.step = 0; D.error = ""; centerDraw(); } else { PC.dep = null; centerDraw(); } });
  $$("[data-pc-depfollow]").forEach((b) => b.onclick = () => { D.step = 2; D.game = null; centerDraw(); pcDeployPoll(D); });
  $$("[data-pc-depsend]").forEach((b) => b.onclick = () => { const w = D.game.where.find((x) => x.key); PC.dep = null; centerDraw(); pcSendGame(w.key); });
  $$("[data-pc-deppick]").forEach((b) => b.onclick = async () => { D.pick = Number(b.dataset.pcDeppick); D.step = 1; D.busy = true; D.dst = null; centerDraw(); if (D.legacy && !PC.games) await pcLoadGames(); await pcDepPlan(D); D.busy = false; draw(); });
  $$("[data-pc-deptgt]").forEach((el) => el.onchange = () => { D.dst[Number(el.dataset.pcDeptgt)].on = el.checked; centerDraw(); });
  $$("[data-pc-dephow]").forEach((el) => el.onchange = () => { D.console = el.value === "1"; });
  $$("[data-pc-depdisk]").forEach((el) => el.onchange = async () => {
    const n = Number(el.dataset.pcDepdisk), t = D.dst[n];
    try { const j = await post("/deploy/plan", { source: pcDepSource(D.src[D.pick]), targets: [{ instance: t.inst, place: el.value }] }); const r = pcDepRow(j.targets[0]); r.on = t.on && r.ok; D.dst[n] = r; } catch (e) { toast(e.message); }
    draw();
  });
  $$("[data-pc-depgrp]").forEach((b) => b.onclick = () => {
    const g = b.dataset.pcDepgrp, v = pcGroupViews(PC.consoles || []).filter((x) => x.name)[Number(g)];
    for (const t of D.dst) t.on = t.ok && (g === "all" || (g !== "none" && !!v && v.items.includes(PC.consoles[t.i])));
    centerDraw();
  });
  $$("[data-pc-depgo]").forEach((b) => b.onclick = async () => {
    const todo = D.dst.filter((t) => t.on), s = D.src[D.pick];
    if (!todo.length) { toast(T("Cochez au moins une PS5.")); return; }
    if (!(await ask(T("Installer « %s » sur %d PS5 ?", s.title, todo.length), `<p>${esc(T("%s · %s à copier en tout. Chaque copie est vérifiée, puis le jeu est installé. Rien n'est supprimé ici.", todo.map((t) => t.name).join(", "), pcSize(s.bytes * todo.length)))}</p>`, T("Installer"), T("Annuler")))) return;
    D.busy = true; D.refused = []; centerDraw();
    if (!D.legacy) {
      try { await post("/deploy", { source: pcDepSource(s), targets: todo.map((t) => ({ instance: t.inst, place: t.disk, ...(s.pkg ? { as: D.console ? "console" : "pkg" } : {}) })), wait_offline: todo.some((t) => t.wait), replace: false }); }
      catch (e) { D.busy = false; toast(e.message); draw(); return; }
    } else for (const t of todo) {
      try { await post("/install/from", { src_place: s.place, path: s.path, dir: s.dir, dst_place: t.disk, how: s.pkg && D.console ? "console" : "mount", as: s.pkg ? (D.console ? "console" : "pkg") : "image", size: s.bytes, title: s.title }); }
      catch (e) { D.refused.push(T("%s : %s", t.name, e.message)); }
    }
    D.busy = false; D.step = 2; D.jobs = null; draw(); pcDeployPoll(D);
  });
  $$("[data-pc-depact]").forEach((b) => b.onclick = async () => {
    const act = b.dataset.pcDepact, j = (D.jobs || []).find((x) => x.id === b.dataset.id), inst = b.dataset.inst || "";
    if (!j) return;
    if (act === "cancel" && !(await ask(T("Arrêter l'installation de « %s » ?", j.title), `<p>${esc(b.dataset.name || j.targets.map((t) => t.name).join(", "))}</p>`, T("Arrêter"), T("Annuler")))) return;
    if (act === "retry" && !(await ask(T("Relancer sur %s", b.dataset.name), `<p>${esc(T("Relancer recommence la copie du début."))}</p>`, T("Relancer"), T("Annuler")))) return;
    try {
      if (D.legacy) await post("/installs/cancel", { id: j.id });
      else await post(`/deploy/${encodeURIComponent(j.id)}/${act}`, inst ? { instance: inst } : {});
      toast(act === "cancel" ? T("Arrêt demandé") : act === "retry" ? T("Relance demandée") : T("Retiré du rapport"));
    } catch (e) { toast(e.message); }
    pcDeployPoll(D);
  });
}
async function pcSendGame(key) {
  const g = (PC.games || []).find((x) => x.where.some((w) => w.key === key));
  if (!g) return;
  const mine = g.where.find((w) => w.key === key), has = new Set(g.where.map((w) => w.i));
  const opts = (PC.peerPlaces || []).map((p) => {
    const inst = (p.id.split(":")[1] || ""), ci = (PC.consoles || []).findIndex((c) => c.id === inst), c = PC.consoles[ci];
    return c && c.online && !has.has(ci) ? { p, c } : null;
  }).filter(Boolean);
  if (!opts.length) { toast(T("Aucune autre PS5 jumelée et allumée : Appareils › PlayStation 5.")); return; }
  const html = `<p class="muted">${esc(T("Copie vérifiée, puis installation là-bas ; le jeu reste ici. Suivi dans les tâches de Backup Center."))}</p>
    <select id="pc-dest">${opts.map((o, i) => `<option value="${i}">${esc((o.p.label.startsWith(pcName(o.c)) ? o.p.label : pcName(o.c) + " · " + o.p.label) + " · " + T("%s libres", pcSize(o.p.free)))}</option>`).join("")}</select>`;
  if (!(await ask(T("Mettre « %s » aussi sur…", g.title), html, T("Mettre aussi sur…"), T("Annuler")))) return;
  const o = opts[Number(($("#pc-dest") || {}).value || 0)], who = pcName(o.c);
  if (!(o.p.free > mine.bytes * 1.05)) { toast(T("Pas assez de place sur %s.", who)); return; }
  if (o.c.fg && o.c.fg.game) { toast(T("Un jeu est ouvert sur %s : réessayez après la partie.", who)); return; }
  let ck = null;
  try { ck = await post("/link/send-check", { place: o.p.id, item: key }); } catch (e) { ck = null; }
  const old = ck && ck.ok === false;
  const note = old ? T("« %s » demande le système %s ; %s est en %s.", g.title, ck.required || "", who, ck.firmware || "") : T("Copie vérifiée, puis installation là-bas ; le jeu reste ici. Suivi dans les tâches de Backup Center.");
  if (!(await ask(T("Mettre « %s » sur %s ?", g.title, who), `<p>${esc(note)}</p>`, old ? T("Continuer quand même") : T("Mettre aussi sur…"), T("Annuler")))) return;
  try { await post("/link/send-game", { place: o.p.id, item: key, format: "auto", user_id: "", keep_copy: false }); toast(T("« %s » part vers %s : copie vérifiée, puis installation là-bas.", g.title, who)); }
  catch (e) { toast(e.message); }
}

// ---- Automatisations de cette PS5 : plans « maintenance » du moteur, la nuit, jamais pendant une partie ni une copie ----
const PC_AUTOS = [["reboot", "Redémarrer chaque nuit", "Redémarre cette PS5 la nuit : la mémoire des outils est libérée, tout repart propre. Jamais pendant une partie.", 240],
  ["update_self", "Mettre à jour la nuit", "Installe sur cette PS5, la nuit, la version plus récente de nos applis trouvée ici ou sur une PS5 jumelée.", 210],
  ["update_peers", "Mettre à jour les autres PS5", "Envoie nos applis (Backup Center et PS5 Center) aux PS5 jumelées qui ont une version plus ancienne, la nuit, une à la fois.", 225]];
const PC_TIMES = [120, 150, 180, 210, 225, 240, 270, 300];
const pcClock = (m) => `${String(Math.floor(m / 60)).padStart(2, "0")}:${String(m % 60).padStart(2, "0")}`;
const pcDaysOf = (a) => (a.timing === "daily" || a.weekdays === 127 ? T("tous les jours") : a.weekdays === 31 ? T("en semaine") : a.weekdays === 96 ? T("le week-end") : T("certains jours"));
// eslint-disable-next-line no-unused-vars
function pcAutoTexts() { return [T("Redémarrer chaque nuit"), T("Mettre à jour la nuit"), T("Mettre à jour les autres PS5"), T("Redémarre cette PS5 la nuit : la mémoire des outils est libérée, tout repart propre. Jamais pendant une partie."), T("Installe sur cette PS5, la nuit, la version plus récente de nos applis trouvée ici ou sur une PS5 jumelée."), T("Envoie nos applis (Backup Center et PS5 Center) aux PS5 jumelées qui ont une version plus ancienne, la nuit, une à la fois."), T("un jeu était ouvert"), T("une copie était en cours"), T("la console était occupée")]; }
// last_result : un code du moteur, dit en mots.
function pcResult(r) {
  if (!r || r === "ok") return T("faite");
  if (r === "ok:0") return T("faite : rien à faire");
  if (r.startsWith("ok:")) return T("faite : %d mises à jour", Number(r.slice(3)) || 0);
  const why = (w) => (w === "jeu" ? T("un jeu était ouvert") : w === "copie" ? T("une copie était en cours") : w === "eteinte" ? T("la console était éteinte") : T("la console était occupée"));
  if (r.startsWith("remise:")) return T("remise de 30 min : %s", why(r.slice(7)));
  if (r.startsWith("pas_faite:")) return T("pas faite : %s", why(r.slice(10)));
  if (r === "prevenu") return T("redémarrage dans 5 min");
  if (r === "annulee") return T("annulée cette fois");
  if (r.startsWith("erreur:")) return T("erreur : %s", r.slice(7));
  return r;
}
async function pcLoadAutos() {
  const list = PC_AUTOS.map(([action, , , minute]) => ({ action, minute, timing: "daily", weekdays: 127, enabled: false, id: "", last_run: 0, last_result: "" }));
  // La première fois : les trois plans, désactivés (le moteur n'en crée aucun). Rien n'est envoyé sans « maintenance ».
  try { const st = await api("/status"); PC.maint = !!st.maintenance; } catch (e) {}
  if (!PC.maint) { PC.autos = list; return; }
  try {
    let plans = await api("/plans");
    const have = (x) => (Array.isArray(plans) ? plans : []).some((p) => p.kind === "maintenance" && p.action === x);
    let created = false;
    for (const [action, name, , minute] of PC_AUTOS) {
      if (have(action)) continue;
      try { await post("/plans", { name: T(name), kind: "maintenance", action, enabled: false, timing: "daily", minute_of_day: minute, weekdays: 127 }); created = true; }
      catch (e) { toast(e.message); break; }
    }
    if (created) plans = await api("/plans");
    if (PC.maint) {
      (Array.isArray(plans) ? plans : []).filter((p) => p.kind === "maintenance").forEach((p) => {
        const a = list.find((x) => x.action === p.action);
        if (a) Object.assign(a, { id: p.id, enabled: !!p.enabled, timing: p.timing || "daily", minute: p.minute_of_day ?? a.minute, weekdays: (p.weekdays ?? 127) & 127, last_run: p.last_run || 0, next_run: p.next_run || 0, last_result: p.last_result || "" });
      });
    }
  } catch (e) { toast(e.message); }
  PC.autos = list;
}
function pcAutosHtml() {
  const rows = (PC.autos || []).map((a, i) => {
    const [, name] = PC_AUTOS.find(([k]) => k === a.action);
    const now = Date.now() / 1000, missed = a.enabled && a.next_run && a.next_run < now - 3600 && a.last_run < a.next_run;  // éteinte à l'heure dite
    const last = missed ? T("pas faite : %s", T("la console était éteinte")) : !a.last_run && !a.last_result ? T("jamais faite") : T("dernière fois %s · %s", a.last_run ? pcAgo(a.last_run) : T("jamais faite"), pcResult(a.last_result));
    const soon = a.last_result === "prevenu";
    const cancel = a.enabled && a.id ? `<button class="secondary small" data-pc-autocancel="${i}">${esc(T("Annuler cette fois"))}</button>` : "";
    return `<div class="pc-row ${a.enabled ? "" : "dim"}"><div><b>${esc(T(name))}</b><small>${esc(pcClock(a.minute) + " · " + pcDaysOf(a))}</small><small>${esc(last)}</small></div>
      <div class="pc-right"><span class="pill ${soon ? "warn" : a.enabled ? "ok" : ""}">${esc(soon ? T("redémarrage dans 5 min") : a.enabled ? T("activée") : T("désactivée"))}</span>${cancel}<button class="secondary small" data-pc-auto="${i}">${esc(T("Régler"))}</button></div></div>`;
  }).join("");
  const wait = !PC.autos || PC.maint ? "" : `<p class="pc-wait">${esc(T("Ce Backup Center ne fait pas encore les automatisations : mettez-le à jour. Rien n'est enregistré pour l'instant."))}</p>`;
  return `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button></p>
    <h2 class="pc-h">${esc(T("Consoles › Automatisations"))} <small>${esc(!PC.autos ? T("Lecture…") : PC.maint ? T("La nuit, jamais pendant une partie") : T("Attend le moteur"))}</small></h2>
    <div class="pc-sheet"><div>${wait}${PC.autos ? rows : `<p class="muted">${esc(T("Lecture…"))}</p>`}</div>
    <div class="pc-actions"><h3>${esc(T("RÈGLES"))}</h3><p>${esc(T("Jamais pendant une partie ni pendant une copie : remise de 30 minutes, trois fois au plus, puis notée « pas faite ». Jamais de réveil : une PS5 éteinte ou en repos ne fait rien. Une à la fois. Un redémarrage est annoncé par une notification 5 minutes avant ; « Annuler cette fois », ici, l'arrête."))}</p></div></div>`;
}
async function pcEditAuto(i) {
  const a = (PC.autos || [])[i];
  if (!a) return;
  const [, name, what] = PC_AUTOS.find(([k]) => k === a.action);
  const days = [[T("Tous les jours"), "daily", 127], [T("En semaine"), "weekly", 31], [T("Le week-end"), "weekly", 96]];
  const curDay = Math.max(0, days.findIndex(([, t, d]) => (t === "daily" ? a.timing === "daily" || a.weekdays === 127 : a.weekdays === d)));
  const html = `<p class="muted">${esc(T(what))}</p>
    <label class="pc-radio"><input type="checkbox" id="pc-au-on" ${a.enabled ? "checked" : ""}> ${esc(T("Activée"))}</label>
    <label>${esc(T("À quelle heure ?"))} <select id="pc-au-h">${PC_TIMES.map((m) => `<option value="${m}" ${m === a.minute ? "selected" : ""}>${pcClock(m)}</option>`).join("")}</select></label>
    <label>${esc(T("Quels jours ?"))} <select id="pc-au-d">${days.map(([l], j) => `<option value="${j}" ${j === curDay ? "selected" : ""}>${esc(l)}</option>`).join("")}</select></label>
    <p class="muted">${esc(T("Jamais pendant une partie ni pendant une copie ; une PS5 éteinte ou en repos ne fait rien."))}</p>`;
  if (!(await ask(T(name), html, T("Enregistrer"), T("Annuler")))) return;
  if (!PC.maint) { toast(T("Mettez à jour Backup Center (moteur trop ancien)")); return; }
  const [, timing, weekdays] = days[Number(($("#pc-au-d") || {}).value || 0)];
  const body = { name: T(name), kind: "maintenance", action: a.action, enabled: !!($("#pc-au-on") || {}).checked, timing, minute_of_day: Number(($("#pc-au-h") || {}).value || a.minute), weekdays };
  if (a.id) body.id = a.id;
  try { await post("/plans", body); toast(T("Enregistré")); } catch (e) { toast(e.message); }
  await pcLoadAutos(); centerDraw();
}

// ---- Historique d'une console : ce qu'on sait déjà (tâches, envois, mises à jour, automatisations), par jour ----
const PC_KINDS = { backup: "Sauvegarde", full_backup: "Sauvegarde complète", restore: "Restauration", restore_save: "Restauration", link_send: "Envoi vers une autre PS5",
  transfer: "Transfert", compress: "Compression", uncompress: "Décompression", make_image: "Création d'image", make_pkg: "Création d'un paquet .pkg",
  extract_image: "Extraction d'image", validate_image: "Vérification d'image", read_speed_test: "Test de vitesse", import_switch: "Synchro Switch", export_switch: "Synchro Switch",
  files_copy: "Fichiers · copie", files_move: "Fichiers · déplacement", files_delete: "Fichiers · suppression", game_uninstall: "Désinstallation", install_job: "Installation",
  push: "Mise à jour de Backup Center", "auto:reboot": "Redémarrer chaque nuit", "auto:update_self": "Mettre à jour la nuit", "auto:update_peers": "Mettre à jour les autres PS5" };
// eslint-disable-next-line no-unused-vars
function pcHistTexts() { return [T("Sauvegarde"), T("Sauvegarde complète"), T("Restauration"), T("Envoi vers une autre PS5"), T("Transfert"), T("Compression"), T("Décompression"), T("Création d'image"), T("Création d'un paquet .pkg"), T("Extraction d'image"), T("Vérification d'image"), T("Test de vitesse"), T("Synchro Switch"), T("Fichiers · copie"), T("Fichiers · déplacement"), T("Fichiers · suppression"), T("Désinstallation"), T("Installation"), T("Mise à jour de Backup Center")]; }
async function pcLoadHistory(id) {
  const here = id === "here", since = Date.now() / 1000 - 30 * 86400, out = [];
  const st = (x) => (x === "done" ? "done" : x === "failed" ? "failed" : x === "cancelled" ? "cancelled" : "running");
  try {  // une requête à la fois
    const label = {};
    ((await api("/places")) || []).forEach((p) => { label[p.id] = p.label; });
    const tasks = await api("/tasks");
    (Array.isArray(tasks) ? tasks : (tasks && tasks.tasks) || []).forEach((t) => {  // { revision, tasks: […] }
      if (!here && !String(t.place || "").startsWith(`peer:${id}:`)) return;
      const at = t.finished || t.created || 0;
      if (at >= since) out.push({ t: at, kind: t.type, title: t.title || "", state: st(t.state), detail: pcErr(t), where: label[t.place] || "" });
    });
    if (!here) {  // ses propres tâches, si son moteur les relaie (what=tasks ; plus ancien : 400, on garde le reste)
      let pt = null;
      try { pt = await api(`/link/peer?instance=${encodeURIComponent(id)}&what=tasks`); } catch (e) { pt = null; }
      if (pt) {
        const pl = {};
        try { ((await api(`/link/peer?instance=${encodeURIComponent(id)}&what=places`)) || []).forEach((p) => { pl[p.id] = p.label; }); } catch (e) {}
        (Array.isArray(pt) ? pt : pt.tasks || []).forEach((t) => {
          const at = t.finished || t.created || 0;
          if (at >= since) out.push({ t: at, kind: t.type, title: t.title || "", state: st(t.state), detail: pcErr(t), where: pl[t.place] || "" });
        });
      }
      const sends = await api("/link/sends");
      Object.values(sends || {}).forEach((v) => { if (v.instance === id) { const at = v.finished || v.started || 0; if (at >= since) out.push({ t: at, kind: "link_send", title: v.game || "", state: st(v.state), detail: pcErr(v) }); } });
    }
    // Allumée quand : les périodes relevées par son moteur (à 10 min près). Plus ancien : rien.
    const up = await api(here ? "/power/history" : `/link/peer?instance=${encodeURIComponent(id)}&what=uptime`).catch(() => null);
    ((up && up.periods) || []).forEach((x) => { if (x.to >= since) out.push({ t: x.from, kind: "power_on", title: "", state: x.open ? "running" : "done", detail: String(x.to) }); });
    const p = await api("/update/push");
    if (p && p.state && (here || p.peer === id)) { const at = p.finished || p.started || 0; if (at >= since) out.push({ t: at, kind: "push", title: p.name || "", state: p.finished ? (p.state === "failed" ? "failed" : "done") : "running", detail: p.message || "" }); }
    if (here && PC.maint) {
      const plans = await api("/plans");
      (Array.isArray(plans) ? plans : []).filter((x) => x.kind === "maintenance" && x.last_run >= since).forEach((x) => {
        const r = x.last_result || "";
        out.push({ t: x.last_run, kind: "auto:" + x.action, title: "", state: !r || r.startsWith("ok") ? "done" : r.startsWith("pas_faite") || r.startsWith("erreur") ? "failed" : r === "annulee" ? "cancelled" : "running", detail: r });
      });
    }
  } catch (e) { toast(e.message); }
  out.sort((a, b) => b.t - a.t);
  PC.hist = out.slice(0, 200);
}
function pcDay(t) {
  const d = new Date(t * 1000), n = new Date(), y = new Date(Date.now() - 86400000), same = (a, b) => a.toDateString() === b.toDateString();
  return same(d, n) ? T("Aujourd'hui") : same(d, y) ? T("Hier") : `${String(d.getDate()).padStart(2, "0")}/${String(d.getMonth() + 1).padStart(2, "0")}`;
}
function pcHistoryHtml() {
  const c = PC.histOf === "here" ? (PC.consoles || []).find((x) => x.here) : pcFind(PC.histOf), h = PC.hist;
  let day = "", rows = "";
  (h || []).forEach((e) => {
    const d = pcDay(e.t);
    if (d !== day) { day = d; rows += `<h3 class="pc-todo-h">${esc(d)}</h3>`; }
    const what = PC_KINDS[e.kind] ? T(PC_KINDS[e.kind]) : e.kind;
    const stt = e.kind.startsWith("auto:") ? pcResult(e.detail) : e.state === "done" ? T("faite") : e.state === "failed" ? (e.detail ? T("échec : %s", e.detail) : T("échec")) : e.state === "cancelled" ? T("annulée") : T("en cours");
    const cls = e.state === "done" ? "ok" : e.state === "failed" ? "bad" : "";
    const hm = new Date(e.t * 1000).toTimeString().slice(0, 5);
    if (e.kind === "power_on") {  // allumée quand : de… à… (à 10 min près)
      const to = Number(e.detail), dur = pcMin(Math.max(0, Math.floor((to - e.t) / 60))), hm2 = new Date(to * 1000).toTimeString().slice(0, 5);
      rows += `<div class="pc-row"><div><b>${esc(e.state === "running" ? T("Allumée depuis %s (%s)", hm, dur) : T("Allumée de %s à %s environ (%s)", hm, hm2, dur))}</b></div><span class="pill ${e.state === "running" ? "ok" : ""}">${esc(e.state === "running" ? T("allumée") : T("éteinte"))}</span></div>`;
      return;
    }
    rows += `<div class="pc-row"><div><b>${esc((e.title ? what + " · " + e.title : what) + (e.where ? " → " + e.where : ""))}</b><small>${esc(hm)}</small></div><span class="pill ${cls}">${esc(stt)}</span></div>`;
  });
  const who = c ? (c.here ? T("cette PS5") : pcName(c)) : "";
  const empty = PC.histOf === "here" ? T("Rien dans l'historique pour l'instant : les copies, envois et mises à jour s'afficheront ici, par jour.") : T("Rien pour l'instant : ce que cette PS5 a envoyé ou copié vers elle, et ses mises à jour, s'afficheront ici.");
  return `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button> <button class="secondary small" data-pc-refresh>${esc(T("Actualiser"))}</button></p>
    <h2 class="pc-h">${esc(T("Consoles › Historique · %s", who))} <small>${esc(!h ? T("Lecture…") : T("%d événements · 30 derniers jours", h.length))}</small></h2>
    ${h && !h.length ? `<p class="muted">${esc(empty)}</p>` : `<div class="pc-list">${rows}</div>`}`;
}

// ---- Amis : droits limités, vérifiés par le moteur qui reçoit la demande ; jamais rien sur la console elle-même ----
const PC_RIGHTS = [["see", "voir la console"], ["library", "voir sa bibliothèque"], ["send", "envoyer"], ["receive", "recevoir"]];
const PC_PRESETS = [["Voir la console", ["see"]], ["Voir la console et sa bibliothèque", ["see", "library"]], ["Voir, bibliothèque, envoyer et recevoir", ["see", "library", "send", "receive"]]];
const PC_DAYS = [["1 jour", 1], ["1 semaine", 7], ["1 mois", 30], ["Sans fin", 0]];
// Textes des listes ci-dessus et des refus du moteur (journal), pour les catalogues et la parité ; jamais appelée.
// eslint-disable-next-line no-unused-vars
function pcFriendTexts() { return [T("voir la console"), T("voir sa bibliothèque"), T("envoyer"), T("recevoir"), T("Voir la console"), T("Voir la console et sa bibliothèque"), T("Voir, bibliothèque, envoyer et recevoir"), T("1 jour"), T("1 semaine"), T("1 mois"), T("Sans fin"), T("droit manquant"), T("accès d'ami terminé"), T("Renouveler…"), T("Prolonger…")]; }
const pcRights = (r) => { const t = PC_RIGHTS.filter(([k]) => (r || []).includes(k)).map(([, l]) => T(l)); return t.length ? t.join(" · ") : T("aucun droit"); };
const pcDate = (t) => { const d = new Date(t * 1000), p = (n) => String(n).padStart(2, "0"); return `${p(d.getDate())}/${p(d.getMonth() + 1)}/${d.getFullYear()}`; };
const pcTime = (t) => { const d = new Date(t * 1000), p = (n) => String(n).padStart(2, "0"); return `${p(d.getDate())}/${p(d.getMonth() + 1)} ${p(d.getHours())}:${p(d.getMinutes())}`; };  // « 16/11 21:40 » (charte)
const pcUntil = (e) => (!e ? T("sans fin") : e <= Date.now() / 1000 ? T("accès terminé le %s", pcDate(e)) : T("jusqu'au %s", pcDate(e)));
function pcWhat(what) {
  const path = String(what || "").split(" ").slice(1).join(" ") || String(what || "");
  if (path.startsWith("/api/v2/places")) return T("Voir l'espace des disques");
  if (path.startsWith("/api/v2/app/foreground")) return T("Voir ce qui est ouvert");
  if (path.startsWith("/api/v2/items")) return T("Voir la bibliothèque");
  if (path.startsWith("/api/v2/cover")) return T("Voir une jaquette");
  if (path.startsWith("/api/v2/tools")) return T("Voir les processus");
  if (path.startsWith("/api/v2/settings")) return T("Lire les réglages");
  if (path.startsWith("/api/v2/power")) return T("Éteindre ou redémarrer");
  if (path.startsWith("/api/v2/app/close")) return T("Fermer une appli");
  return what;
}
async function pcLoadFriends(force) {
  if (!force && PC.friendsAt && Date.now() - PC.friendsAt < 60000) return;  // une fois par minute au plus (« À faire »)
  try { const d = await api("/devices"); PC.friends = (Array.isArray(d) ? d : []).filter((x) => x.scope === "friend"); PC.phones = (Array.isArray(d) ? d : []).filter((x) => x.scope !== "friend").length; PC.friendsAt = Date.now(); } catch (e) {}
}
async function pcLoadJournal(id) {
  PC.journal = null; centerDraw();
  try { PC.journal = await api(`/link/journal?device=${encodeURIComponent(id)}`); } catch (e) { PC.journal = []; toast(e.message); }
  if (state.tab === "center") centerDraw();
}
// ---- Envoi entre amis, à accepter (routes du moteur ; docs/CONCEPTION-ps5-center-envoi-amis.md) ----
// /link/friend-offers {in, out} en un appel (mes propositions relues chez l'ami), /link/guest-of, /link/friend-offer {instance, item},
// /link/friend-offers/<id>/accept|refuse (chez qui reçoit), …/send (mon envoi, une fois acceptée). Moteur sans ces routes :
// PC.offersWait, rien n'est affiché ni envoyé (relu toutes les 5 minutes).
async function pcLoadOffers(all) {
  if (PC.offersWait && Date.now() - (PC.offersAt || 0) < 300000) return;
  PC.offersAt = Date.now();
  try {
    const j = await api("/link/friend-offers");
    PC.offersIn = (j.in || []).slice().reverse(); PC.offersOut = (j.out || []).slice().reverse();  // la plus récente d'abord
    if (all) { const free = {}; (PC.hosts || []).forEach((h) => { if (h.free >= 0) free[h.instance] = h.free; }); PC.hosts = (await api("/link/guest-of")).map((h) => ({ ...h, free: free[h.instance] >= 0 ? free[h.instance] : -1 })); }
    PC.offersWait = false;
  } catch (e) { PC.offersWait = true; PC.offersIn = []; PC.offersOut = []; PC.hosts = []; }
}
const pcWaitingIn = () => (PC.offersIn || []).filter((o) => o.state === "waiting");
// Ce que je peux proposer (/items) : un jeu de cette PS5, ou la partie d'un jeu qui n'est pas installé (« save: ») ; sa place libre s'il m'a donné « voir la console ».
async function pcLoadSendables(h) {
  PC.sendables = null; centerDraw();
  const out = [];
  try {
    (await api("/items")).filter((x) => x.kind === "game_ps5" || x.kind === "game_ps4").forEach((x) => {
      const save = (x.key || "").startsWith("save:");
      const bytes = (x.components || []).filter((c) => !save || c.part === "save").reduce((a, c) => a + (c.bytes || 0), 0);
      if (!save) {  // la partie seule d'un jeu installé (kind « save »)
        const sb = (x.components || []).filter((c) => c.part === "save").reduce((a, c) => a + (c.bytes || 0), 0);
        if (sb) out.push({ kind: "save", title: x.title || x.title_id, tid: x.title_id, key: x.key, bytes: sb });
      }
      if (bytes) out.push({ kind: save ? "save" : "game", title: x.title || x.title_id, tid: x.title_id, key: x.key, bytes });
    });
  } catch (e) { toast(e.message); }
  out.sort((a, b) => (a.kind !== b.kind ? (a.kind === "game" ? -1 : 1) : a.title.localeCompare(b.title)));
  PC.sendables = out;
  if (h && h.online && (h.rights || []).includes("see")) {
    try { const pl = await api(`/link/peer?instance=${encodeURIComponent(h.instance)}&what=places`); const i = (pl || []).find((p) => p.type === "internal"); if (i) h.free = i.free; } catch (e) {}
  }
  if (state.tab === "center") centerDraw();
}
const pcOfferState = (st) => ({ waiting: T("en attente de sa réponse"), accepted: T("acceptée"), refused: T("refusée"), expired: T("expirée"), cancelled: T("annulée"), sending: T("envoi en cours") })[st] || T("reçue chez lui");
// Fenêtre à plusieurs choix (comme la télé) : le focus sur `focus`, Échap = `escValue`.
function pcChoose(title, html, buttons, focus, escValue) {
  // 2/12, règles 3 et 4 (comme la télé) : dans un menu (« Annuler » ou « Fermer » en dernier), ce qui efface (rouge) vient
  // juste avant lui ; l'ordre est gardé dans chaque groupe. Une confirmation (« Annuler » d'abord) reste telle quelle.
  const closing = (b) => !b[2] || b[2] === "secondary" ? [T("Annuler"), T("Fermer")].includes(b[1]) : false, last = buttons[buttons.length - 1];
  if (buttons.length > 2 && last && closing(last)) buttons = [...buttons.filter((b) => b !== last && b[2] !== "danger"), ...buttons.filter((b) => b !== last && b[2] === "danger"), last];
  return new Promise((resolve) => {
    const box = document.createElement("div");
    box.className = "modal";
    box.innerHTML = `<div class="dialog"><h2>${esc(title)}</h2>${html}<div class="actions">${buttons.map(([v, l, cls, off]) => `<button class="${cls || "secondary"}" data-v="${esc(v)}" ${off ? "disabled" : ""}>${esc(l)}</button>`).join("")}</div></div>`;
    box.setAttribute("role", "dialog"); box.setAttribute("aria-modal", "true"); box.setAttribute("aria-label", title);
    const done = (v) => { resolve(v); setTimeout(() => box.remove(), 0); };
    box.cancel = () => done(escValue);
    document.body.appendChild(box);
    pcBidi(box);
    box.querySelectorAll("[data-v]").forEach((b) => b.onclick = () => done(b.dataset.v));
    const f = box.querySelector(`[data-v="${focus}"]`);
    if (f) f.focus({ preventScroll: true });
  });
}
// « … veut vous envoyer … » : Refuser sous le focus, Échap = Refuser ; une partie : choisir le compte, la sienne est sauvegardée d'abord.
async function pcIncoming(o) {
  const from = o.from || T("Ami"), title = o.title || o.title_id, game = o.kind === "game";
  const me = (PC.consoles || []).find((c) => c.here) || {}, free = me.space ? me.space.free : 0;
  const fits = !game || !free || free >= o.size * 1.05;
  const note = game
    ? T("« %s » · %s · place libre ici : %s", title, pcSize(o.size), free ? pcSize(free) : T("inconnue")) + ". " + (fits ? T("Copie vérifiée, puis installation ; rien n'est remplacé. Un jeu ouvert : l'installation attend la fin de la partie.") : T("Pas assez de place ici : faites de la place dans Jeux, puis acceptez depuis Amis."))
    : T("« %s » · une partie · %s", title, pcSize(o.size)) + ". " + T("La partie actuelle du compte choisi est sauvegardée d'abord (copie restaurable).");
  const r = await pcChoose(game ? T("%s veut vous envoyer un jeu", from) : T("%s veut vous envoyer une partie", from), `<p>${esc(note)}</p>`,
    [["accept", game ? (fits ? T("Accepter") : T("Accepter (pas assez de place)")) : T("Accepter… (choisir le compte)"), "primary", !fits], ["later", T("Plus tard")], ["refuse", T("Refuser"), "danger"]], "refuse", "refuse");
  const act = async (a, body, done) => { try { await post(`/link/friend-offers/${encodeURIComponent(o.id)}/${a}`, body); toast(done); } catch (e) { toast(e.message); } await pcLoadOffers(true); centerDraw(); };
  if (r === "refuse") return act("refuse", {}, T("Proposition refusée"));
  if (r !== "accept") return;
  if (game) return act("accept", {}, T("« %s » acceptée : il peut maintenant vous l'envoyer.", title));
  if (!PC.accounts) { try { PC.accounts = await api("/accounts"); } catch (e) { PC.accounts = []; } }
  if (!PC.accounts.length) { toast(T("Aucun compte trouvé sur cette PS5")); return; }
  const html = `<p class="muted">${esc(T("La partie reçue remplacera celle de ce compte, après une sauvegarde."))}</p>` +
    PC.accounts.map((a, i) => `<label class="pc-radio"><input type="radio" name="pc-acc" value="${i}" ${i === 0 ? "checked" : ""}> ${esc(a.name || a.user_id)}</label>`).join("");
  if (!(await ask(T("Sur quel compte ?"), html, T("Continuer"), T("Annuler")))) return;
  const a = PC.accounts[Number(($("input[name=pc-acc]:checked") || {}).value || 0)], name = a.name || a.user_id;
  if (!(await ask(T("Restaurer la partie reçue sur %s ?", name), `<p>${esc(T("« %s » : la partie actuelle de %s pour ce jeu est sauvegardée d'abord, puis la partie reçue est restaurée, re-signée pour ce compte. Jamais pendant une partie : la restauration attend que le jeu soit fermé.", title, name))}</p>`, T("Accepter"), T("Annuler")))) return;
  return act("accept", { user_id: a.user_id }, T("Acceptée : la partie sera restaurée sur %s.", name));
}
// Une proposition arrive : sa fenêtre s'ouvre une fois (si aucune autre fenêtre n'est ouverte).
function pcIncomingCheck() {
  if (document.querySelector(".modal") || !PC.welcomeSeen) return;
  PC.offersSeen = PC.offersSeen || {};
  const o = pcWaitingIn().find((x) => !PC.offersSeen[x.id]);
  if (!o) return;
  PC.offersSeen[o.id] = 1;
  pcIncoming(o);
}
async function pcPropose(h, x) {
  const name = h.name || T("Ami");
  if (!h.can_send) { toast(T("cet ami ne vous a pas autorisé à lui envoyer des copies")); return; }
  if (!h.online) { toast(T("%s ne répond pas : réessayez quand sa PS5 sera allumée.", name)); return; }
  if (x.kind === "game" && h.free >= 0 && h.free < x.bytes * 1.05) { toast(T("Pas assez de place chez lui")); return; }
  if ((PC.offersOut || []).filter((o) => o.instance === h.instance && o.state === "waiting").length >= 5) { toast(T("5 propositions attendent déjà sa réponse")); return; }
  const what = x.kind === "game" ? T("Jeu · %s · format automatique", pcSize(x.bytes)) : T("Partie · %s", pcSize(x.bytes));
  if (!(await ask(T("Proposer « %s » ?", x.title), `<p>${esc(T("À %s · %s", name, what) + ". " + T("Rien ne part maintenant : il reçoit une proposition à accepter à sa télé (24 h)."))}</p>`, T("Proposer l'envoi"), T("Annuler")))) return;
  try { await post("/link/friend-offer", { instance: h.instance, item: x.key, kind: x.kind }); toast(T("Proposition envoyée : en attente de sa réponse")); } catch (e) { toast(e.message); }
  await pcLoadOffers(true); centerDraw();
}
async function pcOfferSend(o, h) {
  if (!(await ask(T("Envoyer « %s » maintenant ?", o.title), `<p>${esc(T("%s a accepté. La copie part vérifiée ; sa PS5 l'installe ou la restaure ensuite.", (h && h.name) || T("Ami")))}</p>`, T("Envoyer maintenant"), T("Annuler")))) return;
  try { await post(`/link/friend-offers/${encodeURIComponent(o.id)}/send`, {}); toast(T("Envoi en cours : suivi dans l'historique")); } catch (e) { toast(e.message); }
  await pcLoadOffers(true); centerDraw();
}
function pcQueueHtml() {
  const q = pcWaitingIn(), now = Date.now() / 1000;
  const rows = q.map((o, i) => { const h = o.expires > now ? Math.ceil((o.expires - now) / 3600) : 0;
    return `<div class="pc-row pc-click" role="button" tabindex="0" data-pc-inoffer="${i}"><div><b>« ${esc(o.title || o.title_id)} »</b><small>${esc(T("%s · %s · %s", o.from || T("Ami"), o.kind === "game" ? T("un jeu") : T("une partie"), pcSize(o.size)))}</small></div><span class="pill ${h <= 3 ? "warn" : ""}">${esc(T("encore %d h", h))}</span></div>`; }).join("");
  return `<p><button class="secondary small" data-pc-oback>‹ ${esc(T("Retour"))}</button></p>
    <h2 class="pc-h">${esc(T("Amis › À accepter"))} <small>${esc(q.length ? T("%d propositions · chacune attend 24 h", q.length) : "")}</small></h2>
    ${q.length ? `<div class="pc-list">${rows}</div>` : `<p class="muted">${esc(T("Rien à accepter pour l'instant."))}</p>`}`;
}
function pcSendHtml() {
  const h = (PC.hosts || []).find((x) => x.instance === PC.sendHost);
  if (!h) return pcFriendsHtml();
  const name = h.name || T("Ami"), mine = (PC.offersOut || []).filter((o) => o.instance === h.instance), items = PC.sendables;
  const out = mine.map((o) => { const st = o.state || "waiting", cls = st === "waiting" ? "warn" : st === "accepted" || st === "sending" || st === "done" ? "ok" : st === "refused" ? "bad" : "";
    return `<div class="pc-row"><div><b>« ${esc(o.title)} »</b><small>${esc(T("Proposée · %s · %s", o.kind === "game" ? T("un jeu") : T("une partie"), pcSize(o.size)))}</small></div>
      <div class="pc-right"><span class="pill ${cls}">${esc(pcOfferState(st))}</span>${st === "accepted" ? `<button class="primary small" data-pc-osend="${esc(o.id)}">${esc(T("Envoyer maintenant"))}</button>` : ""}</div></div>`; }).join("");
  const list = (items || []).map((x, i) => { const fits = x.kind === "game" && h.free >= 0 ? h.free >= x.bytes * 1.05 : null;
    return `<div class="pc-row"><div><b>${esc(x.title)}</b><small>${esc(x.kind === "game" ? T("Jeu · %s · format automatique", pcSize(x.bytes)) : T("Partie · %s", pcSize(x.bytes)))}</small></div>
      <div class="pc-right">${fits === null ? "" : `<span class="pill ${fits ? "ok" : "bad"}">${esc(fits ? T("ça tient") : T("pas assez de place"))}</span>`}<button class="secondary small" data-pc-propose="${i}" ${h.can_send ? "" : "disabled"}>${esc(T("Proposer l'envoi…"))}</button></div></div>`; }).join("");
  const sees = (h.rights || []).includes("see");
  return `<p><button class="secondary small" data-pc-oback>‹ ${esc(T("Retour"))}</button> <button class="secondary small" data-pc-refresh>${esc(T("Actualiser"))}</button></p>
    <h2 class="pc-h">${esc(T("Amis › Envoyer à %s", name))} <small>${esc(!items ? T("Lecture de vos parties et de vos jeux…") : T("Vos parties et vos jeux : il accepte à sa télé"))}</small></h2>
    <div class="pc-sheet"><div>${out}${items && !items.length ? `<p class="muted">${esc(T("Aucune partie ni aucun jeu à envoyer sur cette PS5."))}</p>` : list}</div>
    <div class="pc-actions"><h3>${esc(T("CHEZ LUI"))}</h3><p class="${h.can_send ? "" : "pc-warn"}">${esc(h.can_send ? T("Vous pouvez lui envoyer") : T("cet ami ne vous a pas autorisé à lui envoyer des copies"))} · <span class="pc-ok">${esc(pcUntil(h.expires))}</span></p>
      <p>${esc(h.free >= 0 ? T("Place libre chez lui : %s", pcSize(h.free)) : T("Place libre chez lui : inconnue"))}</p>
      ${h.free >= 0 || sees ? "" : `<p class="muted">${esc(T("Il ne vous a pas donné « voir la console » : sa PS5 vérifiera la place quand il acceptera."))}</p>`}
      <h3>${esc(T("COMMENT ÇA SE PASSE"))}</h3><p class="muted">${esc(T("Rien ne part avant qu'il accepte à sa télé. Une partie est restaurée sur le compte qu'il choisit, après une sauvegarde de la sienne ; un jeu est copié, vérifié, puis installé. 5 propositions en attente au plus, 24 h chacune."))}</p></div></div>`;
}

function pcFriendsHtml() {
  const list = PC.friends || [], now = Date.now() / 1000;
  const rows = list.map((f, i) => {
    const ended = f.expires && f.expires <= now, soon = f.expires > now && f.expires - now < 7 * 86400;
    const pill = ended ? `<span class="pill bad">${esc(T("accès terminé"))}</span>` : soon ? `<span class="pill warn">${esc(T("fin dans %d j", Math.ceil((f.expires - now) / 86400)))}</span>` : `<span class="pill">${esc(pcUntil(f.expires))}</span>`;
    const open = PC.friendOpen === i ? `<div class="pc-libsheet"><p class="muted">${esc(pcRights(f.rights) + " · " + pcUntil(f.expires))}</p>
      <button class="secondary small" data-pc-fact="rights">${esc(T("Changer ses droits…"))}</button><button class="secondary small" data-pc-fact="days">${esc(T(ended ? "Renouveler…" : "Prolonger…"))}</button>
      <button class="secondary small" data-pc-fact="journal">${esc(T("Journal"))}</button><button class="danger small" data-pc-fact="forget">${esc(T("Retirer l'accès…"))}</button></div>` : "";
    return `<div class="pc-row pc-click ${ended ? "dim" : ""}" data-pc-friend="${i}"><div><b>${esc(f.name || T("Ami"))}</b><small>${esc(pcRights(f.rights))}</small></div>${pill}</div>${open}`;
  }).join("");
  const hosts = (PC.hosts || []).map((h, i) => { const waiting = (PC.offersOut || []).filter((o) => o.instance === h.instance && o.state === "waiting").length;
    return `<div class="pc-row pc-click ${h.online && h.can_send ? "" : "dim"}" role="button" tabindex="0" data-pc-host="${i}"><div><b>${esc(h.name || T("Ami"))}</b><small>${esc(T("Vous êtes invité chez lui · %s", pcUntil(h.expires)))}</small></div><span class="pill ${!h.online || !h.can_send ? "" : waiting ? "warn" : "accent"}">${esc(!h.can_send ? T("envoi non autorisé") : !h.online ? T("hors ligne") : waiting ? T("%d en attente", waiting) : T("Lui envoyer…"))}</span></div>`; }).join("");
  const sub = !PC.friends ? T("Lecture…") : !list.length ? T("Aucun ami pour l'instant") : T("%d amis · leurs droits s'arrêtent seuls", list.length);
  return `<h2 class="pc-h">${esc(T("Amis"))} <small>${esc(sub)}</small></h2>
    <div class="pc-sheet"><div>${pcWaitingIn().length ? `<div class="pc-row pc-click pc-queue" role="button" tabindex="0" data-pc-queue><div><b class="pc-warn">${esc(T("À accepter · %d", pcWaitingIn().length))}</b><small>${esc(T("Des amis veulent vous envoyer une copie : rien n'arrive sans votre accord"))}</small></div></div>` : ""}<button class="pc-row pc-click pc-invite" data-pc-invite><div><b class="pc-accent">${esc(T("Inviter un ami…"))}</b><small>${esc(T("Ses droits, une durée, puis un code à 6 chiffres"))}</small></div></button>${rows}${hosts}</div>
    <div class="pc-actions"><h3>${esc(T("UN AMI PEUT"))}</h3><p>${esc(PC.offersWait ? T("voir la console, sa bibliothèque ; bientôt échanger des copies (acceptées à la télé). Seulement ce que vous cochez, jusqu'à la date choisie.") : T("voir la console, sa bibliothèque, vous proposer des parties et des jeux, acceptés à la télé. Seulement ce que vous cochez, jusqu'à la date choisie."))}</p>
    <h3>${esc(T("JAMAIS"))}</h3><p class="muted">${esc(T("éteindre, redémarrer, ouvrir ou fermer une appli, voir les processus, supprimer. Le moteur de cette PS5 le refuse et le note au journal."))}</p></div></div>`;
}
function pcJournalHtml() {
  const j = PC.journal, f = (PC.friends || []).find((x) => x.id === PC.journalOf) || {};
  const rows = (j || []).map((e) => `<div class="pc-row"><div><b>${esc(pcWhat(e.what))}</b><small>${esc(pcTime(e.t))}</small></div><span class="pill ${e.ok ? "ok" : "warn"}">${esc(e.ok ? T("accepté") : T("refusé : %s", T(e.why || "")))}</span></div>`).join("");
  return `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button> <button class="secondary small" data-pc-refresh>${esc(T("Actualiser"))}</button></p>
    <h2 class="pc-h">${esc(T("Amis › Journal · %s", f.name || T("Ami")))} <small>${esc(!j ? T("Lecture…") : T("%d demandes · 90 jours gardés", j.length))}</small></h2>
    ${j && !j.length ? `<p class="muted">${esc(T("Aucune demande de cet ami pour l'instant."))}</p>` : `<div class="pc-list">${rows}</div>`}`;
}
// Choisir des droits puis une durée (même liste qu'à la télé) ; « Annuler » par défaut.
async function pcPickRights(title) {
  const html = `<p class="muted">${esc(T("Un ami ne peut jamais éteindre ni redémarrer la console, ouvrir ou fermer une appli, voir les processus ni rien supprimer. Envoyer et recevoir des copies : acceptés par le moteur bientôt, avec une acceptation à la télé à chaque envoi."))}</p>
    ${PC_PRESETS.map(([l], i) => `<label class="pc-radio"><input type="radio" name="pc-rights" value="${i}" ${i === 1 ? "checked" : ""}> ${esc(T(l))}</label>`).join("")}`;
  if (!(await ask(title, html, T("Continuer"), T("Annuler")))) return null;
  return PC_PRESETS[Number(($("input[name=pc-rights]:checked") || {}).value || 1)][1];
}
async function pcPickDays(title) {
  const html = `<p class="muted">${esc(T("Les droits s'arrêtent seuls à la fin ; vous pourrez prolonger."))}</p>
    ${PC_DAYS.map(([l, d], i) => `<label class="pc-radio"><input type="radio" name="pc-days" value="${d}" ${i === 1 ? "checked" : ""}> ${esc(T(l))}</label>`).join("")}`;
  if (!(await ask(title, html, T("Continuer"), T("Annuler")))) return null;
  return Number(($("input[name=pc-days]:checked") || {}).value || 7);
}
async function pcInvite() {
  const rights = await pcPickRights(T("Inviter un ami : ses droits"));
  if (!rights) return;
  const days = await pcPickDays(T("Inviter un ami : jusqu'à quand ?"));
  if (days === null) return;
  if (!(await ask(T("Créer un code d'invitation ?"), `<p>${esc(pcRights(rights) + " · " + (days ? T((PC_DAYS.find(([, d]) => d === days) || [])[0] || "%d jours", days) : T("sans fin")))}</p>`, T("Créer le code"), T("Annuler")))) return;
  let r;
  try { r = await post("/link/invite-friend", { rights, days }); } catch (e) { toast(e.message); return; }
  const code = String(r.code || ""), shown = code.length === 6 ? `${code.slice(0, 3)} ${code.slice(3)}` : code;
  await ask(T("Code d'invitation : %s", shown), `<p class="pc-code">${esc(shown)}</p><p>${esc(T("À entrer dans les 10 minutes sur l'appareil de votre ami : PS5 Center ou Backup Center › Paramètres → Appareils."))}</p><p class="muted">${esc(pcRights(r.rights) + " · " + pcUntil(r.until))}</p>`, T("OK"), "");
  await pcLoadFriends(true); centerDraw();
}
async function pcFriendAct(what) {
  const f = (PC.friends || [])[PC.friendOpen];
  if (!f) return;
  const name = f.name || T("Ami");
  const save = async (body) => { try { await post("/link/friend", { device: f.id, ...body }); toast(T("Enregistré")); } catch (e) { toast(e.message); } await pcLoadFriends(true); centerDraw(); };
  if (what === "rights") { const r = await pcPickRights(T("Droits de %s", name)); if (r) await save({ rights: r }); return; }
  if (what === "days") { const d = await pcPickDays(T("Accès de %s : jusqu'à quand ?", name)); if (d !== null) await save({ days: d }); return; }
  if (what === "journal") { PC.journalOf = f.id; pcLoadJournal(f.id); return; }
  if (what === "forget") {
    if (!(await ask(T("Retirer l'accès de %s ?", name), `<p>${esc(T("Immédiat : son appareil ne pourra plus rien demander à cette PS5. Pour revenir, il faudra une nouvelle invitation."))}</p>`, T("Retirer l'accès"), T("Annuler")))) return;
    try { await post(`/devices/${encodeURIComponent(f.id)}/forget`, {}); toast(T("Accès de %s retiré", name)); PC.friendOpen = -1; } catch (e) { toast(e.message); }
    await pcLoadFriends(true); centerDraw();
  }
}

// Ce qu'on peut faire d'un élément d'une PS5 jumelée (désinstaller : jeu ou appli installés, jamais nos applis).
function pcLibFlags(x) {
  const saveOnly = String(x.key || "").startsWith("save:") || x.here === "save_only", comps = x.components || [];
  return {
    hasSave: saveOnly || comps.some((p) => p.part === "save"),
    hasContent: !saveOnly && comps.some((p) => p.part !== "save"),
    uninstall: ["game_ps5", "game_ps4", "app"].includes(x.kind) && !saveOnly && /^(PPSA|CUSA)\d{5}$/.test(x.title_id || "") && !["PPSA99950", "PPSA99951"].includes(x.title_id),
  };
}

// Actions sur un élément d'une PS5 jumelée, faites là-bas par son moteur ; toujours confirmées, « Annuler » par défaut.
async function pcLibAction(action) {
  const c = pcFind(PC.libOf), x = (PC.libItems || [])[PC.libOpen];
  if (!c || !x) return;
  const who = pcName(c);
  if (action === "backup" || action === "backup_saves") {
    const head = action === "backup" ? T("Faire une copie complète là-bas") : T("Sauvegarder sa partie là-bas");
    if (!(await ask(head, `<p>${esc(T("Les actions sont faites par %s ; elles apparaissent dans Tâches.", who))}</p>`, T("Continuer"), T("Annuler")))) return;
    try { await post("/link/peer-action", { instance: c.id, action, item: x.key }); toast(T("%s : sauvegarde de %s lancée là-bas", who, x.title)); } catch (e) { toast(e.message); }
    return;
  }
  if (c.fg && c.fg.tid === x.title_id) { toast(T("Le jeu est ouvert sur %s : fermez-le d'abord.", who)); return; }
  let info = {};
  try { info = await api(`/link/peer-uninstall-info?instance=${encodeURIComponent(c.id)}&title_id=${encodeURIComponent(x.title_id)}`); } catch (e) { toast(e.message); return; }
  const kind = "kind" in info ? info.kind : "image", byConsole = info.by === "console";
  const head = T("Désinstaller %s de %s ?", x.title, who);
  const how = kind === "pkg" ? T("Lancé depuis son .pkg (Kraken) : la console le désinstalle elle-même.")
    : byConsole ? T("Installé par la console : elle le désinstalle elle-même ; rien d'autre à supprimer.") : T("Le jeu est retiré de ShadowMountPlus puis désinstallé.");
  const keep = { pkg: T("Désinstaller et garder le .pkg"), folder: T("Désinstaller et garder le dossier"), image: T("Désinstaller et garder l'image") }[kind];
  const drop = { pkg: T("Désinstaller et supprimer le .pkg"), folder: T("Désinstaller et supprimer le dossier"), image: T("Désinstaller et supprimer l'image") }[kind];
  const html = `<p class="muted">${esc(T("Vos parties sont sauvegardées d'abord (copie restaurable) et restent sur la console."))}<br>${esc(how)}${x.image_type ? "<br>" + esc(x.image_type) : ""}</p>
    ${keep ? `<label><input type="radio" name="pc-un" value="0" checked> ${esc(keep)}</label><br><label><input type="radio" name="pc-un" value="1"> ${esc(drop)}</label>` : ""}`;
  if (!(await ask(head, html, T("Continuer"), T("Annuler")))) return;
  const del = !!keep && (($("input[name=pc-un]:checked") || {}).value === "1");
  if (del && !(await ask(T("Définitif"), `<p>${esc(T("Définitif : pas de corbeille."))}</p>`, T("Continuer"), T("Annuler")))) return;
  if (!(await ask(T("Dernière confirmation"), `<p>${esc(head)}</p>`, T("Désinstaller"), T("Annuler")))) return;
  try { await post("/link/peer-uninstall", { instance: c.id, title_id: x.title_id, delete_source: del, confirm: "DESINSTALLER" }); toast(T("%s : désinstallation de %s lancée", who, x.title)); }
  catch (e) { toast(e.message); }
}

// Bibliothèque d'une PS5 jumelée : ce qu'elle a, si c'est aussi ici ; un clic ouvre la fiche de l'élément.
function pcLibHtml() {
  const c = pcFind(PC.libOf), L = PC.lib;
  const items = ((L && L.items) || []).filter((x) => !["PPSA99950", "PPSA99951"].includes(x.title_id)).sort((a, b) => (a.title < b.title ? -1 : a.title > b.title ? 1 : 0));
  const missing = items.filter((x) => x.here === "missing").length;
  PC.libItems = items;
  const online = !!(c && c.online), who = c ? pcName(c) : "";
  const rows = items.map((x, i) => {
    const bytes = (x.components || []).filter((p) => p.part !== "save").reduce((a, p) => a + (p.bytes || 0), 0);
    const both = x.here === "both", save = x.here === "save_only";
    const open = PC.libOpen === i, f = pcLibFlags(x);
    const acts = !open ? "" : `<div class="pc-libsheet"><p class="muted">${esc(online ? T("Les actions sont faites par %s ; elles apparaissent dans Tâches.", who) : T("%s est hors ligne : dernière liste connue, actions indisponibles.", who))}</p>
      ${online ? `${f.hasSave ? `<button class="secondary small" data-pc-libact="backup_saves">${esc(T("Sauvegarder sa partie là-bas"))}</button>` : ""}${f.hasContent ? `<button class="secondary small" data-pc-libact="backup">${esc(T("Faire une copie complète là-bas"))}</button>` : ""}${f.uninstall ? `<button class="danger small" data-pc-libact="uninstall">${esc(T("Désinstaller de %s…", who))}</button>` : ""}` : ""}</div>`;
    return `<div class="pc-row pc-click" data-pc-libitem="${i}">${pcGameHead(x.title_id, x.title, (x.title_id || "") + (x.image_type ? " · " + x.image_type : "") + (bytes ? " · " + pcSize(bytes) : ""), x.kind)}
      <span class="pill ${both ? "ok" : save ? "" : "warn"}">${esc(both ? T("aussi ici") : save ? T("partie seulement") : T("pas ici"))}</span></div>${acts}`;
  }).join("");
  const err = L && (pcErr(L) || L.read_error);
  return `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button></p>
    <h2 class="pc-h">${esc(T("Consoles › Bibliothèque · %s", c ? pcName(c) : ""))} <small>${esc(!L ? T("Lecture de sa bibliothèque…") : T("%d éléments · %d pas ici", items.length, missing))}</small></h2>
    ${err ? `<p class="bad">${esc(err)}</p>` : L && !items.length ? `<p class="muted">${esc(T("Bibliothèque vide."))}</p>` : `<div class="pc-list">${rows}</div>`}
    <p class="muted">${esc(T("Pour recevoir un jeu ici : Backup Center › Bibliothèque."))}</p>`;
}

function pcUpdatesHtml() {
  const list = (PC.consoles || []).filter((c) => !c.here);
  const pushing = PC.push.state && !PC.push.finished;
  let todo = 0;
  const rows = list.map((c) => {
    const cmp = pcCmp(c.bc, PC.version);
    if (cmp < 0) todo++;
    let st = T("à jour"), cls = "ok";
    if (pushing && PC.push.peer === c.id) { st = T("en cours"); cls = ""; }
    else if (PC.push.peer === c.id && PC.push.state === "failed") { st = T("échec"); cls = "bad"; }
    else if (!c.online) { st = T("en attente"); cls = ""; }
    else if (cmp < 0) { st = T("à mettre à jour"); cls = "warn"; }
    else if (cmp > 0) { st = T("plus récente là-bas"); cls = ""; }
    const line = (!c.bc ? T("version inconnue") : cmp < 0 ? pcVer(c.bc, PC.version) : c.bc) + " · " + (c.online ? (c.remote ? T("par Internet") : T("réseau local")) : T("vue %s", pcAgo(c.last_seen)));
    const btn = c.online && cmp < 0 && !pushing ? `<button class="primary small" data-pc-act="update" data-id="${esc(c.id)}">${esc(T("Mettre à jour"))}</button>` : "";
    return `<div class="pc-row ${c.online ? "" : "dim"}"><div><b>${esc(c.name)} · Backup Center</b><small>${esc(line)}</small></div><div class="pc-right"><span class="pill ${cls}">${esc(st)}</span>${btn}</div></div>`;
  }).join("");
  const p = PC.push;
  const last = p.state ? `<p class="${pushing ? "" : p.state === "failed" ? "bad" : "ok"}"><b>${esc(pushing ? T("En cours : %s", p.name || "") : p.state === "failed" ? T("Échec : %s", p.name || "") : T("Terminé : %s", p.name || ""))}</b></p>${p.message ? `<p class="muted">${esc(p.message)}</p>` : ""}` : "";
  return `<h2 class="pc-h">${esc(T("Mises à jour"))} <small>${esc(pcNoBc() ? T("Moteur %s", PC.version) : T("Backup Center %s sur cette PS5 : la même version pour toutes", PC.version))}</small></h2>
    <div class="pc-sheet"><div><h3>${esc(T("AUTRES PS5"))}</h3>${rows || `<p class="muted">${esc(pcNoBc() ? T("Installez d'abord Backup Center (fiche de cette PS5) : c'est lui qui jumelle vos autres PS5 (Appareils › PlayStation 5).") : T("Aucune autre PS5 jumelée. Jumelez-les dans Backup Center (Appareils › PlayStation 5)."))}</p>`}</div>
    <div class="pc-actions"><h3>${esc(T("RÉSUMÉ"))}</h3><p class="pc-big">${esc(todo ? T("%d PS5 à mettre à jour", todo) : T("Toutes à jour"))}</p>
      <p class="muted">${esc(T("Les fichiers sont envoyés et vérifiés un par un ; l'ancienne version est gardée là-bas. Une PS5 qui ne répond pas sera servie à son retour."))}</p>${last}</div></div>`;
}

function pcProcTable(list, rows) {
  return `${!list ? `<p class="muted">${esc(T("Lecture des processus…"))}</p>` : PC.procsFailed ? `<p class="warn">${esc(T("%s ne répond pas : réessayez avec « Actualiser ».", pcName(pcFind(PC.procsOf) || {}) || T("cette PS5")))}</p>` : !list.length ? `<p class="muted">${esc(T("Aucun outil en marche."))}</p>` :
      `<table class="pc-table"><thead><tr><th>${esc(T("NOM"))}</th><th>${esc(T("TYPE"))}</th><th>${esc(T("MÉMOIRE"))}</th><th></th></tr></thead><tbody>${rows}</tbody></table>`}
    <p class="muted">${esc(T("Arrêter un outil : seulement sur cette PS5 · relevé à l'ouverture et sur △."))}</p>`;
}
// Processus › Payloads (lot 84) : ce que /tools donne aujourd'hui. Lancer et arrêter : cette PS5 seulement.
function pcPayloadsHtml(here) {
  const t = PC.tools, list = (t && t.payloads) || [];
  const who = pcName(pcFind(PC.procsOf) || {}) || T("cette PS5");
  const rows = list.map((p, i) => `<div class="pc-row"><div><span class="pc-dot ${p.pid > 0 ? "ok" : "off"}"></span> <b>${esc(p.name)}</b><small>${esc(p.file + (p.version ? " · " + p.version : "") + (p.autoload ? " · " + T("au démarrage de la console") : ""))}</small></div>
    <div class="pc-right"><span class="pill ${p.protected || p.pid > 0 ? "ok" : ""}">${esc(p.protected ? T("protégé") : p.pid > 0 ? T("en marche") : T("arrêté"))}</span>${!here || p.protected ? "" : p.pid > 0 ? `<button class="danger small" data-pc-payact="stop" data-i="${i}">${esc(T("Arrêter…"))}</button>` : `<button class="secondary small" data-pc-payact="start" data-i="${i}">${esc(T("Lancer…"))}</button>`}${here && p.origin === "ours" && !(p.pid > 0) ? `${(p.versions || []).length ? `<select data-pc-payback="${i}" aria-label="${esc(T("Version d'avant…"))}"><option value="">${esc(T("Version d'avant…"))}</option>${p.versions.map((v) => `<option value="${esc(v.sha256)}">${esc(v.version || v.sha256.slice(0, 8))}</option>`).join("")}</select>` : ""}<button class="secondary small" data-pc-paydel="${i}">${esc(T("Retirer…"))}</button>` : ""}</div></div>`).join("");
  return `${here ? `<p><button class="secondary small" data-pc-payimport>${esc(T("Importer un .elf…"))}</button></p>` : ""}<h3 class="pc-todo-h">${esc(!list.length ? "Payloads" : T("%d payloads, %d en marche", list.length, list.filter((p) => p.pid > 0).length))}</h3>
    ${PC.procsFailed ? `<p class="warn">${esc(T("%s ne répond pas : réessayez avec « Actualiser ».", who))}</p>` : `<div class="pc-list">${rows || (t ? `<p class="muted">${esc(T("Aucun payload rangé sur cette console (Payload Manager absent ou vide)."))}</p>` : `<p class="muted">${esc(T("Lecture des processus…"))}</p>`)}</div>`}
    ${here ? "" : `<p class="muted">${esc(T("Lancer ou arrêter un payload : seulement sur cette PS5."))}</p>`}<p class="muted">${esc(T("Attend le moteur : ordre et démarrage auto."))}</p>`;
}
// ---- Jouer à distance (lot 85, docs/CONCEPTION-jeu-a-distance.md) : l'assistant. Il lit et guide ; il ne change rien.
// L'identifiant tel que les applis clientes le demandent : 8 octets, petit-boutiste, en Base64. Reste dans la page.
function pcRemoteId(hex) {
  if (!/^0x[0-9a-f]{1,16}$/i.test(hex || "")) return "";
  let v = BigInt(hex), s = "";
  if (!v) return "";
  for (let i = 0; i < 8; i++) { s += String.fromCharCode(Number(v & 255n)); v >>= 8n; }
  return btoa(s);
}
async function pcRemoteLoad(c) {
  const peer = c && !c.here ? c.id : "", D = PC.rp = { loading: true, accounts: [], user: 0, st: null, error: "", peer, name: peer ? pcName(c) : "" };
  centerDraw();
  // L'identifiant d'un compte ne se montre que sur sa PS5 : d'une autre, seulement ses vérifications.
  if (!peer) hubEssaisLoad();  // 29/11 : les boutons « Vérifier pour jouer à distance », « Jouer dans la page web » (essai)
  await Promise.all([peer ? null : api("/accounts").then((a) => { D.accounts = a || []; }, (e) => { D.error = e.message; }), api(peer ? `/link/peer?instance=${encodeURIComponent(peer)}&what=remoteplay` : "/remoteplay").then((s) => { D.st = s; }, () => null),
    api("/remoteplay/hosts").then((h) => { D.hosts = Array.isArray(h) ? h : []; }, () => { D.hosts = []; })]);
  const seen = (D.st && D.st.accounts) || [];
  if (peer) D.accounts = seen;
  const front = seen.find((x) => x.front), at = front ? D.accounts.findIndex((x) => x.name === front.name) : -1;  // le joueur connecté d'abord
  if (at >= 0) D.user = at;
  D.loading = false;
  if (PC.rp === D && state.tab === "center") centerDraw();
}
const pcRemoteTopics = () => [
  [T("Le code PIN"), T("Huit chiffres donnés par la PS5 seule : Paramètres › Système › Lecture à distance › Associer un appareil. Il ne dure que quelques minutes ; s'il expire, demandez-en un autre. PS5 Center ne le lit pas et ne le garde pas.")],
  [T("Erreur de réseau PSN en demandant le code"), T("Vu avec des comptes activés hors ligne : ce menu ne donne alors pas de code. Redémarrez la PS5 une fois après l'activation, puis réessayez. Si l'erreur reste, ce menu ne peut pas servir avec ce compte.")],
  [T("Code 0x80108b10"), T("Vu quand une autre session était ouverte : fermez-la sur l'autre appareil, puis réessayez. Ce n'est pas certain : le sens de ce code n'est pas publié.")],
  [T("Code 0x80108b12"), T("Vu quand la Lecture à distance n'était pas activée : Paramètres › Système › Lecture à distance › Activer. Ce n'est pas certain : le sens de ce code n'est pas publié.")],
  [T("Code 0x80108b26"), T("Vu avec une ancienne association refusée : associez de nouveau cet appareil, sans enlever les autres. Ce n'est pas certain : le sens de ce code n'est pas publié.")],
  [T("Jouer hors de la maison"), T("Faites d'abord l'association sur le même réseau. Ensuite, votre box doit laisser passer vers la PS5 les ports 9295 (TCP et UDP), 9296, 9297 et 9302 (UDP), ou passez par votre propre VPN. PS5 Center n'ouvre aucun port.")],
  [T("Image saccadée ou en retard"), T("Reliez la PS5 par câble, rapprochez l'appareil du Wi-Fi, puis baissez la définition dans l'appli cliente.")],
];
function pcRemoteNext(D, on) {
  if (!D.st) return T("Mettez à jour Backup Center (moteur trop ancien)");
  if (D.st.off) return T("En essai, désactivée.");
  if (!D.accounts.length) return T("Créez un utilisateur sur la PS5, puis activez son compte.");
  if (!on) return T("Activez ce compte, puis redémarrez la PS5 une fois.");
  if (D.st.port === "closed") return T("Activez la Lecture à distance : Paramètres › Système › Lecture à distance.");
  return T("Ajoutez cette PS5 dans l'appli cliente, puis demandez le code PIN sur la PS5.");
}
// 0.4 « Jouer » : PS5 Center lui-même associé à cette PS5 (pour jouer dans la page web) ; les clés restent dans le moteur.
function pcRemotePairedRow(D, row) {
  const who = (D.hosts || []).filter((h) => (D.peer ? h.instance === D.peer : h.here)).map((h) => h.user).join(", ");
  return D.pairing ? row(T("PS5 Center associé"), T("Association en cours…"), T("en cours"), "")
    : row(T("PS5 Center associé"), who ? T("comptes : %s", who) : T("pour jouer dans la page web : Associer, puis le code PIN de la PS5"), who ? T("bon") : T("à faire"), who ? "ok" : "");
}
function pcRpWhy(st) {
  const w = st.why || "", code = st.reason || "";
  if (w === "no_answer") return T("La PS5 ne répond pas. Sur elle : Paramètres › Système › Lecture à distance › Associer un appareil, puis saisissez le code tant qu'il est affiché.");
  if (w === "refused") return code ? T("La PS5 a refusé (code %s) : vérifiez le code PIN (il change à chaque fois) et le compte choisi.", code) : T("La PS5 a refusé : vérifiez le code PIN (il change à chaque fois) et le compte choisi.");
  if (w === "disk") return T("Associée, mais le disque de cette PS5 n'a pas pu garder les clés : réessayez.");
  if (w === "bad_response") return T("Réponse inattendue de la PS5 : rien n'a été gardé.");
  return T("La PS5 n'a pas répondu à temps : même réseau ? Réessayez.");
}
async function pcRemotePair() {
  const D = PC.rp, u = D && D.accounts[D.user];
  if (!u || D.pairing) return;
  const html = `<p class="muted">${esc(T("PS5 Center s'associe comme une appli cliente : il servira à jouer dans la page web. Les clés restent sur cette PS5 et dans le coffre ; elles ne sont jamais montrées."))}</p>
    <p>${esc(T("Sur la PS5 : Paramètres › Système › Lecture à distance › Associer un appareil."))}</p><input id="pc-rp-pin" inputmode="numeric" autocomplete="off" maxlength="9" placeholder="${esc(T("Code PIN de la PS5 (8 chiffres)"))}">`;
  const v = await pcChoose(T("Associer PS5 Center avec le code PIN (compte %s)…", u.name), html, [["go", T("Associer")], ["no", T("Annuler")]], "no", "no");
  if (v !== "go") return;
  const pin = (($("#pc-rp-pin") || {}).value || "").replace(/[^0-9]/g, "");
  if (pin.length !== 8) { toast(T("le code PIN a 8 chiffres")); return; }
  try { await post("/remoteplay/pair", D.peer ? { instance: D.peer, user: u.name, pin } : { user_id: u.user_id, pin }); } catch (e) { await ask(T("Association impossible"), `<p>${esc(e.message)}</p>`, T("Fermer"), ""); return; }
  D.pairing = true; centerDraw();
  let st = {};
  for (let i = 0; i < 20 && PC.rp === D; i++) {  // une lecture par seconde, 20 s au plus (10 s côté moteur)
    await new Promise((r) => setTimeout(r, 1000));
    try { st = await api("/remoteplay/pair"); } catch (e) { continue; }
    if (st.state !== "running") break;
  }
  D.pairing = false;
  if (st.state === "done") await ask(T("PS5 Center est associé"), `<p>${esc(T("Avec %s, compte %s. Les clés restent sur cette PS5 et dans le coffre.", st.console || "", st.user || ""))}</p>`, T("Fermer"), "");
  else if (st.state === "failed") await ask(T("Association impossible"), `<p>${esc(pcRpWhy(st))}</p>`, T("Fermer"), "");
  if (PC.rp === D) { D.hosts = await api("/remoteplay/hosts").catch(() => D.hosts); if (state.tab === "center") centerDraw(); }
}
// « Associer un téléphone » : le code PIN vient d'Elf-Arsenal (cette PS5), avec l'adresse et l'identifiant du compte ; l'écran
// se met à jour chaque seconde tant que l'association attend, puis dit « Téléphone associé ».
function pcPhoneHtml(st) {
  const msg = { starting: T("Demande du code à Elf-Arsenal…"), paired: T("Téléphone associé : vous pouvez jouer depuis l'appli."), failed: T("Elf-Arsenal n'a pas pu ouvrir l'association : réessayez dans 20 secondes."), timeout: T("Le code a expiré : demandez-en un autre."),
    no_arsenal: T("Elf-Arsenal n'est pas sur cette PS5 : prenez le code dans Paramètres › Système › Lecture à distance › Associer un appareil (compte PSN seulement).") }[st.state] || "";
  const pin = st.state === "waiting" ? `<p class="pc-code" aria-label="${esc(T("Code PIN : %s", st.pin))}">${esc(st.pin.slice(0, 4) + " " + st.pin.slice(4))}</p><p class="muted">${esc(T("valable encore %d s", st.seconds_left || 0))}</p>` : `<p class="${st.state === "paired" ? "" : st.state === "starting" ? "muted" : "pc-warn"}">${esc(msg)}</p>`;
  const info = st.state === "starting" ? "" : `<p>${esc(T("Adresse de la PS5 : %s", st.address || "?"))}</p><p>${esc(T("Identifiant du compte %s (Base64) : %s", st.user || "", st.account_id || ""))}</p>`;
  const apps = [T("PXPlay : ajoutez une PS5 à la main avec l'adresse, puis saisissez l'identifiant du compte et le code PIN."),
    T("chiaki-ng (Android) : ajoutez la console avec l'adresse, puis « Enregistrer » : identifiant du compte PSN (Base64) et code PIN."),
    T("PS Remote Play (Sony) : connectez-vous avec le compte PSN de ce joueur, puis associez manuellement avec le code PIN. Ne marche pas avec un compte activé hors ligne.")];
  return `${pin}${info}${st.state === "paired" ? "" : apps.map((x) => `<p class="muted"><small>${esc(x)}</small></p>`).join("")}`;
}
async function pcPhonePair() {
  const D = PC.rp, u = D && D.accounts[D.user];
  if (!u || D.peer) return;
  let st;
  try { st = await post("/phone/pair", { user_id: u.user_id }); } catch (e) { await ask(T("Associer un téléphone…"), `<p>${esc(e.message)}</p>`, T("Fermer"), ""); return; }
  let open = true;
  const poll = async () => {
    while (open) {
      await new Promise((r) => setTimeout(r, 1000));
      if (!open) return;
      try { st = await api("/phone/pair"); } catch (e) { continue; }
      const box = document.querySelector("#pc-phone");
      if (box) box.innerHTML = pcPhoneHtml(st);
      if (!["starting", "waiting"].includes(st.state)) return;
    }
  };
  poll();
  const v = await pcChoose(T("Associer un téléphone (compte %s)…", u.name), `<div id="pc-phone" aria-live="polite">${pcPhoneHtml(st)}</div>`, [["again", T("Nouveau code")], ["no", T("Fermer")]], "no", "no");
  open = false;
  if (v === "again") { pcPhonePair(); return; }
  post("/phone/pair/stop").catch(() => null);
}
// 0.4 (prototype) : la page de jeu, en https sur le moteur ; le lien sert une fois, pendant une minute.
async function pcRemotePlay() {
  const D = PC.rp;
  if (!D) return;
  let r;
  try { r = await post("/play/start", { instance: D.peer, lang: (window.I18N && I18N.code) || "" }); } catch (e) { await ask(T("Jouer dans la page web (essai)"), `<p>${esc(e.message)}</p>`, T("Fermer"), ""); return; }
  await ask(T("Jouer dans la page web (essai)"), `<p>${esc(T("Le navigateur prévient d'abord : ce certificat est fait par cette PS5. Le lien sert une fois, pendant une minute. La vidéo de la PS5 n'arrive pas encore dans cette version."))}</p><p><a href="${esc(r.url)}" target="_blank" rel="noopener">${esc(T("Ouvrir la page de jeu"))}</a></p>`, T("Fermer"), "");
}
// 0.4, étapes 3 et 4 : inviter par un lien (jouer, ou regarder en spectateur), pour une durée ; retirable.
async function pcRemoteInvite() {
  const D = PC.rp;
  if (!D) return;
  const html = `<p class="muted">${esc(T("Comme un lien de partage : la personne ouvre la page de jeu de cette PS5. Seulement pour vos PS5 associées ; jamais une autre."))}</p>
    <p><label class="pc-radio"><input type="radio" name="pc-inv-role" value="play" checked> ${esc(T("Pour jouer (la manette compte)"))}</label></p>
    <p><label class="pc-radio"><input type="radio" name="pc-inv-role" value="watch"> ${esc(T("Pour regarder (spectateur)"))}</label></p>
    <p><label>${esc(T("Valable pendant…"))} <select id="pc-inv-min"><option value="15">${esc(T("15 minutes"))}</option><option value="60" selected>${esc(T("1 heure"))}</option><option value="240">${esc(T("4 heures"))}</option><option value="1440">${esc(T("24 heures"))}</option></select></label></p>`;
  const v = await pcChoose(T("Inviter par un lien…"), html, [["go", T("Créer le lien")], ["no", T("Annuler")]], "no", "no");
  if (v !== "go") return;
  const role = (($$("[name=pc-inv-role]").find((x) => x.checked)) || {}).value || "play", minutes = Number(($("#pc-inv-min") || {}).value || 60);
  let r;
  try { r = await post("/play/invite", { instance: D.peer, role, minutes, lang: (window.I18N && I18N.code) || "" }); } catch (e) { await ask(T("Inviter par un lien…"), `<p>${esc(e.message)}</p>`, T("Fermer"), ""); return; }
  if (r.code) { await pcInviteCard(r); return; }  // C29b : code QR, code court, lien
  await ask(role === "play" ? T("Invitation pour jouer") : T("Invitation pour regarder"), `<p>${esc(T("Envoyez cette adresse à la personne invitée (même réseau, ou par votre VPN). Elle marche jusqu'à son heure de fin ; retirez-la quand vous voulez (Invitations en cours)."))}</p><p><input readonly value="${esc(r.url)}" onclick="this.select()"></p>`, T("Fermer"), "");
}
// C29b : le code QR du lien, le code court en grand et le lien ; l'hôte accepte ou refuse chaque personne (Salle de jeu).
async function pcInviteCard(r) {
  const q = r.qr || [], cells = q.map((row, y) => [...row].map((ch, x) => (ch === "1" ? `<rect x="${x + 2}" y="${y + 2}" width="1" height="1"/>` : "")).join("")).join("");
  const svg = q.length ? `<svg class="pc-qr" viewBox="0 0 ${q.length + 4} ${q.length + 4}" role="img" aria-label="${esc(T("Code QR de l'invitation"))}"><rect width="100%" height="100%" fill="#fff"/><g fill="#0a0818">${cells}</g></svg>` : "";
  await ask(r.role === "watch" ? T("Invitation pour regarder") : T("Invitation pour jouer"), `<div class="pc-invcard">${svg}<div><small class="muted">${esc(T("CODE"))}</small><p class="pc-invcode">${esc(r.code || "")}</p><p>${esc(T("Scannez le code QR, ou ouvrez la page de jeu et tapez le code. Vous acceptez ou refusez chaque personne ici."))}</p><p><input readonly value="${esc(r.url || "")}" onclick="this.select()" aria-label="${esc(T("Lien"))}"></p></div></div>`, T("Fermer"), "");
}
// C29b : « Salle de jeu » : demandes en attente, présents, verrou, appareils bloqués. Jamais une adresse.
async function pcRemoteRoom() {
  let room;
  try { room = await api("/play/room"); } catch (e) { toast(e.message); return; }
  await hubEssaisLoad();  // C29d : le bouton de l'essai « Joueurs 2 à 4 », à jour
  const act = async (action, id, done) => { try { await post("/play/room", { action, id }); toast(done); } catch (e) { toast(e.message); } };
  const opts = [];
  (room.requests || []).forEach((r, i) => opts.push([`r${i}`, r.role === "watch" ? T("Demande : %s veut regarder", r.name) : T("Demande : %s veut jouer", r.name), "secondary"]));
  const padsOff = ((room.pads || {}).status) === "error";  // C29d : sa propre manette, joueur 2, 3 ou 4 ; le pilote arrêté : dit
  (room.people || []).filter((p) => !p.host).forEach((p, i) => opts.push([`p${i}`, (p.role === "watch" ? T("%s regarde", p.name) : T("%s joue", p.name)) + (p.slot ? " · " + T("joueur %d", p.slot) + (padsOff ? " · " + T("manette indisponible") : "") : ""), "secondary"]));
  opts.push(["lock", room.locked ? T("Rouvrir la salle") : T("Verrouiller la salle"), "secondary"]);
  if ((room.blocked || []).length) opts.push(["blocked", T("Appareils bloqués · %d", room.blocked.length), "secondary"]);
  opts.push(["no", T("Fermer")]);
  const n = (room.requests || []).length;
  const note = `<p>${esc(room.locked ? T("Verrouillée : plus aucune demande, même avec un code valable.") : n ? T("%d demande(s) en attente", n) : T("Personne n'attend."))} ${esc(T("Jamais d'adresse ici : seulement le nom que chacun donne."))}</p><p>${hubEssaiBtn("multipad")}</p>`;  // C29d : joueurs 2 à 4, réglé ici
  const v = await pcChoose(T("Salle de jeu"), note, opts, "no", "no");
  if (!v || v === "no") return;
  if (v === "lock") { await act(room.locked ? "unlock" : "lock", "", room.locked ? T("Salle rouverte") : T("Salle verrouillée : plus aucune demande")); return; }
  if (v === "blocked") {
    const w = await pcChoose(T("Appareils bloqués"), "", [...room.blocked.map((b, i) => [`b${i}`, T("Débloquer %s", b.name), "secondary"]), ["no", T("Fermer")]], "no", "no");
    if (w && w !== "no") await act("unblock", room.blocked[Number(w.slice(1))].id, T("Appareil débloqué"));
    return;
  }
  if (v[0] === "r") {
    const r = room.requests[Number(v.slice(1))];
    const w = await pcChoose(r.role === "watch" ? T("%s veut regarder", r.name) : T("%s veut jouer", r.name), `<p>${esc(T("Accepter ouvre la partie sur son appareil. Bloquer refuse aussi ses prochaines demandes, sans vous déranger."))}</p>`,
      [["accept", T("Accepter")], ["refuse", T("Refuser"), "secondary"], ["block", T("Bloquer"), "secondary"], ["no", T("Plus tard"), "secondary"]], "no", "no");
    if (w === "accept") await act("accept", r.id, T("%s peut entrer", r.name));
    else if (w === "refuse") await act("refuse", r.id, T("Demande refusée"));
    else if (w === "block") await act("block", r.id, T("Appareil bloqué"));
    return;
  }
  const p = (room.people || []).filter((x) => !x.host)[Number(v.slice(1))];
  const w = await pcChoose(T("Retirer %s ?", p.name), `<p>${esc(T("Sa partie s'arrête tout de suite. Bloquer refuse aussi ses prochaines demandes."))}</p>`, [["no", T("Annuler")], ["kick", T("Retirer"), "secondary"], ["block", T("Retirer et bloquer"), "secondary"]], "no", "no");
  if (w === "kick") await act("kick", p.id, T("Retiré de la partie"));
  else if (w === "block") await act("block", p.id, T("Appareil bloqué"));
}

async function pcRemoteInvites() {
  let list = [];
  try { list = await api("/play/invites"); } catch (e) { toast(e.message); return; }
  if (!list.length) { toast(T("Aucune invitation en cours")); return; }
  const label = (x) => `${x.role === "watch" ? T("Pour regarder (spectateur)") : T("Pour jouer (la manette compte)")} · ${T("encore %d min", Math.max(0, Math.floor((x.until - Date.now() / 1000) / 60)))}`;
  const v = await pcChoose(T("Invitations en cours…"), "", [...list.map((x, i) => [`x${i}`, label(x) + (x.code ? " · " + x.code : ""), "secondary"]), ["no", T("Annuler")]], "no", "no");
  if (!v || v === "no") return;
  const x = list[Number(v.slice(1))];
  if (x.code) {  // C29b : revoir son code QR, ou la retirer
    const w = await pcChoose(label(x) + " · " + x.code, "", [["qr", T("Voir le code QR")], ["del", T("Retirer…"), "secondary"], ["no", T("Annuler"), "secondary"]], "no", "no");
    if (w === "qr") { try { pcInviteCard(await api("/play/qr?id=" + encodeURIComponent(x.id))); } catch (e) { toast(e.message); } return; }
    if (w !== "del") return;
  }
  const sure = await pcChoose(T("Retirer « %s » ?", label(x)), `<p>${esc(T("Le lien ne marchera plus. Une partie déjà ouverte avec lui va jusqu'au bout."))}</p>`, [["no", T("Annuler")], ["yes", T("Retirer"), "secondary"]], "no", "no");
  if (sure !== "yes") return;
  try { await post("/play/invites/revoke", { id: x.id }); toast(T("Invitation retirée")); } catch (e) { toast(e.message); }
}
async function pcRemoteForget() {
  const D = PC.rp;
  if (!D || !(D.hosts || []).length) return;
  const v = await pcChoose(T("Oublier une association de PS5 Center…"), "", [...D.hosts.map((h, i) => [`h${i}`, `${h.console} · ${h.user}`, "secondary"]), ["no", T("Annuler")]], "no", "no");
  if (!v || v === "no") return;
  const h = D.hosts[Number(v.slice(1))];
  const sure = await pcChoose(T("Oublier « %s » ?", `${h.console} · ${h.user}`), `<p>${esc(T("PS5 Center ne pourra plus jouer sur cette PS5 avec ce compte avant une nouvelle association. L'association reste dans la liste de la PS5 : enlevez-la là-bas si vous voulez."))}</p>`, [["no", T("Annuler")], ["yes", T("Oublier"), "secondary"]], "no", "no");
  if (sure !== "yes") return;
  try { D.hosts = await post("/remoteplay/forget", { instance: h.instance, user_id: h.user_id }); toast(T("Association oubliée")); } catch (e) { toast(e.message); }
  centerDraw();
}
function pcRemoteHtml() {
  const D = PC.rp, head = `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button> <button class="secondary small" data-pc-act="remote" data-id="${esc(D.peer)}">${esc(T("Actualiser"))}</button></p>
    <h2 class="pc-h">${esc(T("Jouer à distance") + (D.name ? " · " + D.name : ""))} <small>${esc(D.loading ? T("Lecture…") : T("l'assistant vérifie et guide ; il ne change rien"))}</small></h2>${D.peer ? "" : `<p>${hubEssaiBtn("remoteplay")} ${hubEssaiBtn("webplay")}</p>`}`;  // 29/11 : réglées ici
  if (D.loading) return head;
  const u = D.accounts[D.user], id = u && (D.peer ? u.activated : pcRemoteId(u.account_id)), off = u && (D.peer ? u.offline : u.account_source === "offline"), ip = (D.st && D.st.address) || "", st = D.st || {}, en = st.enabled;
  const row = (what, detail, pill, tone, more = "") => `<div class="pc-row"><div><b>${esc(what)}</b><small>${esc(detail)}</small></div><div class="pc-right">${more}<span class="pill ${tone}">${esc(pill)}</span></div></div>`;
  const pick = D.accounts.length > 1 ? `<select data-pc-rpuser aria-label="${esc(T("Compte"))}">${D.accounts.map((x, i) => `<option value="${i}" ${i === D.user ? "selected" : ""}>${esc(x.name)}</option>`).join("")}</select>` : "";
  const good = T("bon"), todo = T("à faire"), unk = T("inconnu"), waits = T("Attend le moteur");
  const rows = (u ? row(T("Compte : %s", u.name), id ? (off ? T("activé hors ligne") : T("identifiant trouvé")) : T("pas d'identifiant : activez-le d'abord"), id ? good : todo, id ? "ok" : "warn", pick) : row(T("Compte"), T("aucun compte lu"), unk, ""))
    + row(T("Réseau"), ip ? T("adresse à donner à l'appli : %s", ip) : T("adresse inconnue"), ip ? good : unk, ip ? "ok" : "")
    + row(T("Lecture à distance activée"), !D.st ? waits : en === true ? T("activée dans les Paramètres de la PS5") : en === false ? T("Paramètres › Système › Lecture à distance") : st.port === "open" ? T("activée (la PS5 répond)") : T("le moteur ne sait pas le lire"),
      en === true || (en == null && st.port === "open") ? good : en === false ? todo : unk, en === true || (en == null && st.port === "open") ? "ok" : en === false ? "warn" : "")  // 3.2.62 : non lu, mais le port 9295 répond
    + row(T("Port 9295"), !D.st ? waits : st.port === "open" ? T("la PS5 répond") : st.port === "closed" ? T("la PS5 ne répond pas sur ce port") : T("pas mesuré"), st.port === "open" ? good : st.port === "closed" ? todo : unk, st.port === "open" ? "ok" : st.port === "closed" ? "warn" : "")
    + pcRemotePairedRow(D, row);
  const steps = [T("Connectez votre compte sur la PS5. Après une activation hors ligne, redémarrez-la une fois."), T("PS5 : Paramètres › Système › Lecture à distance › Activer."),
    T("Même réseau pour le premier appairage. Dans l'appli cliente, ajoutez la PS5 par son adresse et collez l'identifiant."), T("PS5 : Lecture à distance › Associer un appareil, puis saisissez vite les 8 chiffres dans l'appli."),
    T("Erreur de réseau PSN à cette étape : ce menu ne marche pas avec ce compte hors ligne. Rien d'autre n'est proposé ici."), T("Échec : vérifiez le compte connecté, l'activation, l'identifiant, et qu'aucune autre session n'est ouverte.")];
  const apps = [`PS Remote Play (Sony) · ${T("compte PSN demandé")}`, "chiaki-ng · Linux, Windows, macOS · AGPL", `PXPlay · iOS, Android · ${T("payante")}`, "Chiaki · Switch · AGPL"];
  return `${head}${D.error ? `<p class="pc-warn">${esc(D.error)}</p>` : ""}<div class="pc-remote"><div><h3 class="pc-todo-h">${esc(T("VÉRIFICATIONS"))}</h3><div class="pc-list">${rows}</div><h3 class="pc-todo-h">${esc(T("PROCHAINE ÉTAPE"))}</h3><p>${esc(pcRemoteNext(D, id))}</p>${D.peer ? `<p class="muted">${esc(T("L'identifiant se montre sur la PS5 du joueur."))}</p>` : `<p><button class="secondary" data-pc-rpid>${esc(T("Montrer l'identifiant"))}</button></p>`}<p><button class="primary" data-pc-rppair ${u ? "" : "disabled"}>${esc(u ? T("Associer PS5 Center avec le code PIN (compte %s)…", u.name) : T("Associer"))}</button>${!D.peer && u ? ` <button class="secondary" data-pc-rpphone>${esc(T("Associer un téléphone…"))}</button>` : ""}${(D.hosts || []).some((h) => (D.peer ? h.instance === D.peer : h.here)) ? ` <button class="secondary" data-pc-rpplay>${esc(T("Jouer dans la page web (essai)…"))}</button> <button class="secondary" data-pc-rpinvite>${esc(T("Inviter par un lien…"))}</button> <button class="secondary" data-pc-rpinvites>${esc(T("Invitations en cours…"))}</button> <button class="secondary" data-pc-rproom>${esc(T("Salle de jeu…"))}</button>` : ""}${(D.hosts || []).length ? ` <button class="secondary" data-pc-rpforget>${esc(T("Oublier une association de PS5 Center…"))}</button>` : ""}</p><h3 class="pc-todo-h">${esc(T("Aide : jouer à distance"))}</h3>${pcRemoteTopics().map(([t, x]) => `<details class="pc-help"><summary>${esc(t)}</summary><p>${esc(x)}</p></details>`).join("")}</div>
    <div><h3 class="pc-todo-h">${esc(T("MARCHE À SUIVRE"))}</h3><ol>${steps.map((x) => `<li>${esc(x)}</li>`).join("")}</ol><h3 class="pc-todo-h">${esc(T("APPLIS CLIENTES"))}</h3><ul>${apps.map((x) => `<li>${esc(x)}</li>`).join("")}</ul></div></div>
    <p class="muted">${esc(T("N'enlevez jamais une association existante et ne changez pas l'identifiant d'un compte : ses parties en dépendent."))}</p>`;
}
// ---- Règles « Quand… alors… » (docs/CONCEPTION-automatisations-evenement.md) : cette PS5 ; une autre en lecture.
const pcRuleEvent = (e) => ({ game_closed: T("Un jeu se ferme"), usb_in: T("Une clé USB est branchée"), peer_back: T("Une autre de mes PS5 revient"), disk_low: T("Le disque interne est presque plein"),
  long_game: T("Une partie dure longtemps…"), peer_absent: T("Une de mes PS5 n'est plus vue…") }[e] || T("Une tâche échoue"));
const pcRuleText = (e, v) => (e === "long_game" && v > 0 ? T("Une partie dure depuis %d h", v) : e === "peer_absent" && v > 0 ? T("Une de mes PS5 n'a pas été vue depuis %d jours", v) : pcRuleEvent(e));
async function pcRulesLoad(c) {
  const peer = c && !c.here ? c.id : "", D = PC.ev = { loading: true, peer, name: c ? pcName(c) : "", j: {} };
  centerDraw();
  try { D.j = await api(peer ? `/link/peer?instance=${encodeURIComponent(peer)}&what=events` : "/events/rules"); } catch (e) { D.error = e.message; }
  D.loading = false;
  if (PC.ev === D && state.tab === "center") centerDraw();
}
async function pcRulesPost(path, body) {
  try { PC.ev.j = await post(path, body); } catch (e) { toast(e.message); }
  centerDraw();
}
// 3.2.62 : sans règle, trois règles toutes faites, ajoutées en un geste. Le plan des parties : celui des parties PS5
// (règle ps5_saves) ou un plan qui ne garde que les parties ; sans lui, les deux autres seulement.
const pcSavesPlan = (plans) => (plans || []).find((p) => p.rule === "ps5_saves") || (plans || []).find((p) => Array.isArray(p.parts) && p.parts.length === 1 && p.parts[0] === "save");
function pcRulePresets(plans) {
  const sp = pcSavesPlan(plans), out = [];
  if (sp) out.push({ event: "game_closed", action: "run_plan", plan: sp.id, cooldown_h: 1, enabled: true, text: T("Un jeu se ferme") + " → " + T("lancer le plan « %s »", sp.name) });
  out.push({ event: "disk_low", action: "notify", plan: "", cooldown_h: 24, enabled: true, text: T("Le disque interne est presque plein") + " → " + T("me prévenir") });
  out.push({ event: "task_failed", action: "notify", plan: "", cooldown_h: 6, enabled: true, text: T("Une tâche échoue") + " → " + T("me prévenir") });
  return out;
}
async function pcRulesPresets() {
  for (const { text, ...r } of pcRulePresets((PC.ev.j || {}).plans)) { void text; try { PC.ev.j = await post("/events/rules", r); } catch (e) { toast(e.message); break; } }
  centerDraw();
}
function pcRulesHtml() {
  const D = PC.ev, j = D.j || {}, rules = j.rules || [], plans = j.plans || [], ro = !!D.peer;
  const plan = (id) => (plans.find((p) => p.id === id) || {}).name || id;
  const head = `<p><button class="secondary small" data-pc-back>‹ ${esc(T("Retour"))}</button></p><h2 class="pc-h">${esc(T("Quand… alors…"))} <small>${esc(D.loading ? T("Lecture…") : D.name + " · " + T("règles : %d / 12", rules.length) + (ro ? " · " + T("en lecture") : ""))}</small></h2>`;
  if (D.loading) return head;
  const rows = rules.map((r) => `<div class="pc-row ${r.enabled === false ? "dim" : ""}"><div><b>${esc(pcRuleText(r.event, r.value) + " → " + (r.action === "notify" ? T("me prévenir") : T("lancer le plan « %s »", plan(r.plan))))}</b><small>${esc((Number.isInteger(r.cooldown_h || 6) ? T("Au plus une fois toutes les %d h", r.cooldown_h || 6) : T("au plus une fois toutes les %s", pcMin(Math.round(r.cooldown_h * 60)))) + " · " + (r.last ? T("dernière fois %s", pcAgo(r.last)) : T("jamais déclenchée")))}</small></div>
    <div class="pc-right">${ro ? "" : `<button class="secondary small" data-pc-rtoggle="${esc(r.id)}">${esc(T("Couper ou rallumer"))}</button><button class="danger small" data-pc-rdel="${esc(r.id)}">${esc(T("Supprimer…"))}</button>`}<span class="pill ${r.enabled === false ? "" : "ok"}">${esc(r.enabled === false ? T("coupée") : T("active"))}</span></div></div>`).join("");
  const res = (x) => x === "queued" ? T("plan lancé") : x === "sent" ? T("prévenu") : x === "nothing" ? T("rien à faire") : String(x || "").startsWith("refused:") ? T("refusé : %s", x.slice(8)) : x;
  const journal = (j.journal || []).slice(0, 10).map((x) => `<li>${esc(pcAgo(x.at) + " · " + pcRuleEvent(x.event) + (x.detail ? " (" + x.detail + ")" : "") + " · " + res(x.result))}</li>`).join("");
  const form = ro || rules.length >= 12 ? "" : `<section class="pc-hubcard"><h3>${esc(T("Nouvelle règle…"))}</h3><p class="pc-gtools"><label>${esc(T("Quand…"))} <select id="pc-r-ev">${(j.events || []).map((e) => `<option value="${esc(e)}">${esc(pcRuleEvent(e))}</option>`).join("")}</select></label>
    <label>${esc(T("Durée"))} <select id="pc-r-v">${[1, 2, 3, 4].map((v) => `<option value="h${v}">${esc(pcRuleText("long_game", v))}</option>`).join("")}${[1, 3, 7, 14].map((v) => `<option value="d${v}">${esc(pcRuleText("peer_absent", v))}</option>`).join("")}</select></label>
    <label>${esc(T("Alors…"))} <select id="pc-r-act"><option value="notify|">${esc(T("Me prévenir"))}</option>${plans.map((p) => `<option value="run_plan|${esc(p.id)}">${esc(T("Lancer le plan « %s »", p.name))}</option>`).join("")}</select></label>
    <label>${esc(T("Délai entre deux fois"))} <select id="pc-r-h">${[1, 6, 24].map((h) => `<option value="${h}" ${h === 6 ? "selected" : ""}>${esc(T("Au plus une fois toutes les %d h", h))}</option>`).join("")}</select></label>
    <button class="primary small" data-pc-radd>${esc(T("Ajouter"))}</button></p><small>${esc(plans.length ? T("Jamais pendant une partie : un plan attend la fin de la partie.") : T("Aucun plan : créez-en un dans Backup Center (Plans)."))}</small></section>`;
  return `${head}${D.error ? `<p class="pc-warn">${esc(D.error)}</p>` : ""}${rows ? `<div class="pc-list">${rows}</div>` : (ro ? `<p class="muted">${esc(T("Aucune règle sur cette PS5."))}</p>` : `<section class="pc-hubcard"><h3>${esc(T("Règles toutes faites"))}</h3><ul>${pcRulePresets(plans).map((r) => `<li>${esc(r.text)}</li>`).join("")}</ul>${pcSavesPlan(plans) ? "" : `<p class="muted">${esc(T("Pas de plan des parties : créez-en un dans Backup Center (Plans) pour sauvegarder à la fermeture d'un jeu."))}</p>`}<p><button class="primary small" data-pc-rpresets>${esc(T("Ajouter ces règles"))}</button></p></section>`)}${form}
    <h3 class="pc-todo-h">${esc(T("DERNIÈRES FOIS"))}</h3>${journal ? `<ul>${journal}</ul>` : `<p class="muted">${esc(T("Rien encore."))}</p>`}<p class="muted">${esc(ro ? T("Les règles se règlent sur leur PS5.") : rules.length >= 12 ? T("12 règles au plus") + " · " + T("Une règle agit sur cette PS5 seulement.") : T("Une règle agit sur cette PS5 seulement."))}</p>`;
}
// ---- C14 : Orbit et BlackBox dans la Boutique (notre passerelle /apps-downloads, en lecture ; rien n'est changé chez eux).
// Mêmes vues, mêmes filtres et mêmes gestes qu'à la télé ; les mots sont ceux de Backup Center (mêmes traductions).
async function pcDlLoad(fresh) {
  PC.dlBusy = true;
  try { PC.dl = await api("/apps-downloads" + (fresh ? "?fresh=1" : "")); } catch (e) { PC.dl = { apps: [], items: [], temps: [] }; }
  PC.dlBusy = false;
  if (PC.shopSrc && !(PC.dl.apps || []).some((a) => a.present && (a.id === "orbit" ? 1 : 2) === PC.shopSrc)) PC.shopSrc = 0;  // l'appli n'est plus là
  if (state.tab === "center" && PC.view === "shop" && !document.querySelector(".modal")) centerDraw();
}
function pcDlState(x) {
  const st = x.state, pct = (a, b) => (b > 0 ? Math.floor((a * 100) / b) : 0);
  if (st === "done") {
    let out = T("terminé");
    if (x.installed) out += " · " + T("installé");
    if (x.shadow_mount === "confirmed") out += " · " + T("image montée");
    else if (x.shadow_mount) out += " · " + T("image pas encore montée");
    return out;
  }
  if (st === "missing") return T("fichier introuvable");
  if (st === "extracting") return T("extraction %d %%", pct(x.extracted, x.extract_total));
  if (st === "queued") return T("en attente");
  if (st === "paused") return T("en pause · %s sur %s", pcSize(x.received), pcSize(x.total));
  if (st === "error") return x.error || T("en échec");
  return T("téléchargement %d %%", pct(x.received, x.total));
}
const pcDlBadge = (x) => (x.state === "missing" ? T("fichier introuvable") : x.state !== "done" ? pcDlState(x) : x.installed ? T("installé") : x.shadow_mount === "confirmed" ? T("image montée") : "");
function pcDlRows() {
  const app = PC.shopSrc === 1 ? "orbit" : "blackbox", f = PC.dlF || 0;
  return ((PC.dl || {}).items || []).filter((x) => {
    if (x.app !== app || (PC.dlPlace && x.place_label !== PC.dlPlace)) return false;
    const inst = x.installed || !!x.shadow_mount;
    return f === 1 ? inst : f === 2 ? x.state === "done" && !inst : f === 3 ? x.state === "missing" : true;
  });
}
function pcDlHtml() {
  const name = PC.shopSrc === 1 ? "Orbit" : "BlackBox", app = PC.shopSrc === 1 ? "orbit" : "blackbox";
  const head = (sub) => `<h2 class="pc-h">${esc(name)} <button class="secondary small" data-pc-dlfresh>${esc(T("Actualiser"))}</button> <small>${esc(sub)}</small></h2>`;
  if (!PC.dl) return head(T("Lecture…"));
  const x = PC.dlId && (PC.dl.items || []).find((i) => i.app === app && i.id === PC.dlId);
  if (x) {
    const line = (k, v) => (v ? `<dt>${esc(k)}</dt><dd>${esc(v)}</dd>` : "");
    const temp = (PC.dl.temps || []).find((t) => t.app === x.app && t.title === x.title && t.kind !== "partial");
    const exfat = x.state === "done" && /\.exfat$/.test(x.path || "");
    const acts = [x.state === "done" && (x.title_id || "").length === 9 ? `<button class="primary" data-pc-dlact="backup">${esc(T("Sauvegarder…"))}</button>` : "",
      x.state === "done" ? `<button class="secondary" data-pc-dlact="move">${esc(T("Déplacer vers…"))}</button>` : "",
      exfat ? `<button class="secondary" data-pc-dlact="pkg">${esc(T("Compresser en .pkg (Kraken)"))}</button>` : "",
      temp ? `<button class="danger" data-pc-dlact="free">${esc(T("Libérer la place…"))}</button>` : ""].join(" ");
    return `<p><button class="secondary small" data-pc-dlback>‹ ${esc(T("Retour"))}</button></p><h2 class="pc-h">${esc(x.title)} <small>${esc(x.app_name)}</small></h2>
      <div class="pc-shopapp">${pcCover(x.title_id, x.title, "", 360) || `<div class="cover pc-cover"><div class="placeholder"><span>${esc(x.title)}</span></div></div>`}<div><dl>${line(T("État"), pcDlState(x))}${line(T("Disque"), T(x.place_label || ""))}${line(T("Taille"), x.bytes > 0 ? pcSize(x.bytes) : "")}${line(T("Format"), [x.format, x.compression].filter(Boolean).join(" · "))}${line(T("Fichier"), x.path)}</dl>
      <p>${acts}</p></div></div><p class="muted">${esc(T("Ce qu'Orbit et BlackBox ont téléchargé sur cette console, lu dans leurs fichiers : rien n'est changé chez eux."))}</p>`;
  }
  const list = pcDlRows(), places = [...new Set((PC.dl.items || []).filter((i) => i.app === app).map((i) => i.place_label))];
  const f = PC.dlF || 0, pills = [T("Tous"), T("Installés"), T("Sur le disque"), T("Introuvables")];
  const tiles = list.map((i) => {
    const b = pcDlBadge(i), cover = pcCover(i.title_id, i.title, "", 360) || `<span class="cover pc-cover"><span class="placeholder"><span>${esc(i.title)}</span></span></span>`;
    return `<button class="pc-tile" data-pc-dlid="${esc(i.id)}"><span class="pc-tilecover">${cover}<span class="pc-ons">${b ? `<span class="pc-on${i.state === "missing" ? " warn" : ""}">${esc(b)}</span>` : ""}</span></span><b>${esc(i.title)}</b><small>${esc([T(i.place_label || ""), i.bytes > 0 ? pcSize(i.bytes) : ""].filter(Boolean).join(" · "))}</small></button>`;
  }).join("");
  return `${head(T("%d téléchargement(s)", list.length))}
    <p class="pc-gtools"><span class="pills pc-layout">${pills.map((p, i) => `<button data-pc-dlf="${i}" class="${i === f ? "active" : ""}">${esc(p)}</button>`).join("")}</span>
      <select data-pc-dlplace aria-label="${esc(T("Disque"))}"><option value="">${esc(T("Tous les disques"))}</option>${places.map((p) => `<option value="${esc(p)}" ${PC.dlPlace === p ? "selected" : ""}>${esc(T(p))}</option>`).join("")}</select></p>
    <div class="${list.length ? "pc-tiles" : "pc-list"}">${tiles || `<p class="muted">${esc(T("Ce qu'Orbit et BlackBox ont téléchargé sur cette console, lu dans leurs fichiers : rien n'est changé chez eux."))}</p>`}</div>`;
}
// Choisir un endroit dans une fenêtre (une liste), comme l'import des .elf : rend la valeur choisie, ou null.
async function pcDlPick(title, note, options, okText) {
  const at = { v: options.length ? options[0][0] : "" };
  const keep = (ev) => { if (ev.target && ev.target.id === "pc-dlpick") at.v = ev.target.value; };
  document.addEventListener("change", keep);
  const ok = await ask(title, `<p><select id="pc-dlpick">${options.map(([v, l]) => `<option value="${esc(v)}">${esc(l)}</option>`).join("")}</select></p>${note ? `<p>${esc(note)}</p>` : ""}`, okText, T("Annuler"));
  document.removeEventListener("change", keep);
  return ok ? at.v : null;
}
function pcDlBind() {
  if (PC.view !== "shop" || !PC.shopSrc) return;
  const redraw = () => centerDraw();
  $$("[data-pc-dlfresh]").forEach((b) => b.onclick = () => pcDlLoad(true));
  $$("[data-pc-dlf]").forEach((b) => b.onclick = () => { PC.dlF = Number(b.dataset.pcDlf); redraw(); });
  $$("[data-pc-dlplace]").forEach((el) => el.onchange = () => { PC.dlPlace = el.value; redraw(); });
  $$("[data-pc-dlid]").forEach((b) => b.onclick = () => { PC.dlId = b.dataset.pcDlid; redraw(); });
  $$("[data-pc-dlback]").forEach((b) => b.onclick = () => { PC.dlId = ""; redraw(); });
  $$("[data-pc-dlact]").forEach((b) => b.onclick = async () => {
    const app = PC.shopSrc === 1 ? "orbit" : "blackbox", x = (PC.dl.items || []).find((i) => i.app === app && i.id === PC.dlId);
    if (!x) return;
    const act = b.dataset.pcDlact;
    try {
      if (act === "backup") {
        const places = (await api("/places")).filter((p) => !p.readonly);
        const v = await pcDlPick(T("Sauvegarder vers…"), T("Un jeu installé se sauvegarde comme les autres ; un .pkg pas installé est copié tel quel vers un NAS, le nuage ou une autre PS5."), [["", T("Endroit habituel")], ...places.map((p) => [p.id, p.label])], T("Sauvegarder…"));
        if (v === null) return;
        const r = await post("/arrivals/backup", { title_ids: [x.title_id], place: v });
        toast((r.skipped || []).length ? T("%d pas sauvegardé(s) : %s", r.skipped.length, r.skipped[0].error) : T("Ajouté aux tâches"));
      } else if (act === "move") {
        const places = (await api("/places")).filter((p) => (p.type === "internal" || p.type === "usb") && p.id !== x.place);
        if (!places.length) { toast(T("Aucun autre disque sur cette console")); return; }
        const v = await pcDlPick(T("Déplacer vers…"), T("%s ne le retrouvera plus à son ancien endroit ; Backup Center le montre à sa nouvelle place.", x.app_name), places.map((p) => [p.id, p.label + " · " + T("%s libres", pcSize(Math.max(0, p.free || 0)))]), T("Oui, déplacer (copie vérifiée, puis l'original retiré)"));
        if (v === null) return;
        await post("/apps-downloads/move", { app: x.app, id: x.id, place: v });
        toast(T("Déplacement lancé : il suit dans Tâches"));
        pcDlLoad(true);
      } else if (act === "pkg") {
        const body = { type: "make_pkg", source: x.path, pkg_level: 1 };
        const pl = await post("/images/plan", body);
        if (pl && pl.ok === false) { toast(pl.error || ""); return; }
        await post("/tasks", body);
        toast(T("Ajouté aux tâches : suivez-le dans Transferts › Transferts en cours"));
      } else if (act === "free") {
        const t = (PC.dl.temps || []).find((i) => i.app === x.app && i.title === x.title && i.kind !== "partial");
        if (!t) return;
        if (!(await ask(T("Supprimer « %s » ?", t.path.slice(t.path.lastIndexOf("/") + 1)), `<p>${esc(T("Un fichier de passage : le jeu n'en a plus besoin. Il ne passe pas par la corbeille."))}</p>`, T("Oui, supprimer pour de bon (%s libérés)", pcSize(t.bytes)), T("Annuler")))) return;
        await post("/apps-downloads/free", { path: t.path, confirm: "SUPPRIMER" });
        toast(T("Suppression lancée : elle suit dans Tâches"));
        pcDlLoad(true);
      }
    } catch (e) { toast(e.message); }
  });
}
// ---- Boutique (lot 84, docs/CONCEPTION-boutique-payloads.md) : en lecture. Tout vient du moteur (/shop/*).
async function pcShopLoad(refresh) {
  const D = PC.shop = { state: "loading", data: PC.shop && PC.shop.data, q: (PC.shop && PC.shop.q) || PC.shopNextQ || "", cat: (PC.shop && PC.shop.cat) || "", upd: false, id: "", app: null, error: "" };
  PC.shopNextQ = "";  // 30/11 : « Chercher onionHEN dans la Boutique », une fois
  centerDraw();
  try {
    if (refresh) await post("/shop/refresh").catch(() => null);
    const r = await fetch("/api/v2/shop/apps", { headers: { "X-PBC-Token": state.token } });
    if (r.status === 404) D.state = "waits";
    else {
      const j = await r.json();
      if (!r.ok || !Array.isArray(j.apps)) throw new Error(pcErr(j) || T("erreur %d", r.status));
      if (j.ready === false) {  // le moteur lit encore le catalogue, ou n'a pas pu
        if (j.busy) { setTimeout(() => { if (PC.shop === D && state.tab === "center" && PC.view === "shop") pcShopLoad(false); }, 2000); return; }
        throw new Error(pcErr(j) || T("Catalogue pas encore lu : réessayez avec « Actualiser »."));
      }
      D.data = j; D.state = "ready";
    }
  } catch (e) { D.state = "failed"; D.error = e.message; }
  if (PC.shop === D && state.tab === "center" && PC.view === "shop") centerDraw();
}
const pcShopCats = () => ({ "console-ports": T("Portages consoles"), "pc-ports": T("Portages PC"), "homebrew-games": T("Jeux homebrew"), emulators: T("Émulateurs"), streaming: T("Diffusion"), video: T("Vidéo"), music: T("Musique"), ai: T("IA"), utilities: T("Utilitaires"), tools: T("Outils"), showcases: T("Démos") });
// « Installer ici » : l'état de l'installation vient du moteur (/shop/jobs), relu toutes les 2 s pendant qu'elle tourne.
function pcShopAction(D, a, f) {
  if ((a.installed || {}).version && (a.installed || {}).from_shop === false && !((D.mine || {})[a.titleid])) {  // C13 : installée ailleurs
    return `<p class="muted">${esc(T("installée hors de la Boutique"))}</p><p><button class="primary" data-pc-shopadopt>${esc(T("Gérer ce titre…"))}</button></p>`;
  }
  const j = D.job && D.job.app === a.id ? D.job : null, busy = j && !j.finished, can = f.install_ready && f.installable, prev = ((D.mine || {})[f.titleid] || {}).previous;
  const names = { download: T("téléchargement"), verify: T("vérification"), done: T("terminée"), failed: T("échec"), cancelled: T("arrêtée") }, err = j ? pcErr(j) : "";
  const line = j ? `<p class="${err ? "pc-warn" : ""}">${esc(names[j.state] || T("installation"))}${err ? " · " + esc(err) : ""} ${busy && j.bytes_total ? `<span class="pc-mem"><i style="width:${Math.min(100, Math.round(100 * j.bytes_done / j.bytes_total))}%"></i></span>` : ""}</p>` : "";
  const main = busy ? `<button class="danger" data-pc-shopcancel>${esc(T("Arrêter…"))}</button>` : can ? `<button class="primary" data-pc-shopinstall>${esc(T("Installer ici"))}</button>` : `<button class="secondary" aria-disabled="true" data-pc-shopwait>${esc(T("Installer ici"))} · ${esc(D.loading ? T("Lecture…") : pcErr(f, "why") || T("Attend le moteur"))}</button>`;
  return `${line}<p>${main} ${prev && !busy ? `<button class="secondary" data-pc-shopback2>${esc(T("Version d'avant…"))}</button>` : ""}</p>`;
}
async function pcShopPoll(D) {
  clearTimeout(PC.shopPoll);
  if (PC.shop !== D || PC.view !== "shop" || !D.id || state.tab !== "center") return;
  const was = D.job && !D.job.finished;
  try { D.job = ((await api("/shop/jobs")).jobs || [])[0] || null; } catch (e) { return; }
  if (PC.shop !== D) return;
  if (D.job && !D.job.finished) PC.shopPoll = setTimeout(() => pcShopPoll(D), 2000);
  else if (was) { await pcShopFiche(D, D.id); const j = await api("/shop/apps").catch(() => null); if (j && j.apps && j.ready !== false) D.data = j; }  // finie : relu une fois
  if (PC.shop === D && PC.view === "shop" && !document.querySelector(".modal")) centerDraw();
}
async function pcShopFiche(D, id) {
  try { const j = await api("/shop/app?id=" + encodeURIComponent(id)); if (D.id === id) D.app = j; } catch (e) { if (D.id === id) D.appError = e.message; }
  D.mine = await api("/shop/installed").catch(() => ({}));
}
function pcShopIcon(a, size) {
  const ph = `<div class="placeholder"><span>${esc(a.name)}</span></div>`;
  const src = `/api/v2/shop/icon?id=${encodeURIComponent(a.id)}&size=${size}` + (state.token ? `&token=${encodeURIComponent(state.token)}` : "");
  return `<span class="cover pc-cover" aria-hidden="true"><img loading="lazy" decoding="async" alt="" src="${esc(src)}" onerror="this.outerHTML=this.dataset.ph" data-ph="${esc(ph)}"></span>`;
}
function pcShopHtml() {
  if (PC.shopSrc) return pcDlHtml();  // C14 : Orbit ou BlackBox
  const D = PC.shop || { state: "loading" }, cats = pcShopCats();
  const head = (sub) => `<h2 class="pc-h">${esc(T("Boutique"))} <button class="secondary small" data-pc-shopfresh>${esc(T("Actualiser"))}</button> <small>${esc(sub)}</small></h2>`;
  if (D.state === "waits") return `${head("")}<h3>${esc(T("Attend le moteur"))}</h3><p class="muted">${esc(T("Le catalogue d'applis homebrew arrive avec un prochain moteur : icônes, fiches, licences, fichiers vérifiés. Rien n'est téléchargé pour l'instant."))}</p>`;
  if (D.state === "failed") return `${head("")}<p class="pc-warn">${esc(D.error)}</p>`;
  if (D.state !== "ready") return head(T("Lecture du catalogue…"));
  const apps = D.data.apps, source = D.data.source || "ProsperoStore";
  if (D.credits) {
    const list = Object.values(D.credits).map((x) => `<div class="pc-row"><div><b>${esc(x.name + " · " + (x.version || ""))}</b><small>${esc([x.author, x.license, x.source_repo].filter(Boolean).join(" · "))}</small></div></div>`).join("");
    return `<p><button class="secondary small" data-pc-shopcredits>‹ ${esc(T("Retour"))}</button></p><h2 class="pc-h">${esc(T("Boutique › Crédits"))} <small>${esc(T("les applis installées depuis la Boutique, leurs auteurs et leurs licences"))}</small></h2><p class="muted">ProsperoStore · darkxex/ps5-homebrew-catalog · GPL-3.0</p><div class="pc-list">${list || `<p class="muted">${esc(T("Aucune appli installée depuis la Boutique."))}</p>`}</div>`;
  }
  const a = D.id && apps.find((x) => x.id === D.id);
  if (a) {
    const f = D.app || {}, line = (k, v) => (v ? `<dt>${esc(k)}</dt><dd>${esc(v)}</dd>` : "");
    return `<p><button class="secondary small" data-pc-shopback>‹ ${esc(T("Retour"))}</button></p><h2 class="pc-h">${esc(a.name)} <small>${esc(a.author || "")}</small></h2>
      <div class="pc-shopapp">${pcShopIcon(a, 360)}<div><dl>${line(T("Version"), a.version)}${line(T("Installée ici"), (a.installed || {}).version)}${line(T("Taille"), a.size > 0 ? pcSize(a.size) : "")}${line(T("Catégorie"), cats[a.category])}${line(T("Licence"), f.license || (D.loading ? T("Lecture…") : T("inconnue : pas d'installation")))}${line(T("Code source"), f.source_repo)}${line(T("Catalogue"), source)}</dl>
      ${D.appError ? `<p class="pc-warn">${esc(D.appError)}</p>` : ""}<p>${esc(f.description || a.description || "")}</p></div></div>
      <p class="muted">${esc(T("Le fichier est vérifié avec l'empreinte du catalogue. Cela prouve que c'est le bon fichier, pas qu'il est sans danger."))}</p>
      ${pcShopAction(D, a, f)}`;
  }
  const fold = (s) => String(s || "").normalize("NFD").replace(/[̀-ͯ]/g, "").toLowerCase(), q = fold(D.q);
  const list = apps.filter((x) => (!D.cat || x.category === D.cat) && (!D.upd || x.update) && (!D.inst || (x.installed || {}).version) && (!q || fold(x.name).includes(q) || fold(x.author).includes(q)));
  const used = Object.entries(cats).filter(([k]) => apps.some((x) => x.category === k)).sort((x, y) => (x[1] < y[1] ? -1 : 1));
  const tiles = list.map((x) => `<button class="pc-tile" data-pc-shopid="${esc(x.id)}"><span class="pc-tilecover">${pcShopIcon(x, 360)}<span class="pc-ons">${x.update ? `<span class="pc-on">${esc(T("mise à jour"))}</span>` : (x.installed || {}).version ? `<span class="pc-on">${esc(T("installée"))}</span>` : ""}</span></span><b>${esc(x.name)}</b><small>${esc((x.author || "") + (x.version ? " · " + x.version : ""))}</small></button>`).join("");
  return `${head(T("%d applis homebrew", list.length) + " · " + T("Source : %s", source))}
    <p class="pc-gtools"><input id="pc-shopq" type="search" value="${esc(D.q)}" placeholder="${esc(T("Rechercher une appli"))}" aria-label="${esc(T("Rechercher une appli"))}">
      <select data-pc-shopcat aria-label="${esc(T("Catégorie"))}"><option value="">${esc(T("Toutes les catégories"))}</option>${used.map(([k, l]) => `<option value="${k}" ${D.cat === k ? "selected" : ""}>${esc(l)}</option>`).join("")}</select>
      <span class="pills pc-layout"><button data-pc-shopupd="" class="${D.upd || D.inst ? "" : "active"}">${esc(T("Toutes"))}</button><button data-pc-shopupd="i" class="${D.inst ? "active" : ""}">${esc(T("Installées"))}</button><button data-pc-shopupd="1" class="${D.upd ? "active" : ""}">${esc(T("Mises à jour"))}</button></span> <button class="secondary small" data-pc-shopcredits>${esc(T("Crédits"))}</button></p>
    <div class="${list.length ? "pc-tiles" : "pc-list"}">${tiles || `<p class="muted">${esc(T("Aucune appli ici."))}</p>`}</div>`;
}
function pcShopBind() {
  const D = PC.shop, redraw = () => { if (PC.view === "shop") centerDraw(); };
  $$("[data-pc-pay]").forEach((b) => b.onclick = () => { PC.pay = !!b.dataset.pcPay; centerDraw(); });
  $$("[data-pc-payact]").forEach((b) => b.onclick = async () => {
    const p = ((PC.tools || {}).payloads || [])[Number(b.dataset.i)], stop = b.dataset.pcPayact === "stop";
    if (!p) return;
    const note = stop ? T("L'outil est arrêté proprement, puis de force s'il ne répond pas. Ce qu'il faisait est interrompu.") : T("Le programme rangé sur cette PS5, lancé par notre moteur. Jamais pendant une partie. Un payload peut figer la console : ne lancez que ceux que vous connaissez.");
    if (!(await ask(stop ? T("Arrêter %s ?", p.name) : T("Lancer %s ?", p.name), `<p>${esc(note)}</p>`, stop ? T("Arrêter") : T("Lancer"), T("Annuler")))) return;
    try { await post(stop ? "/tools/stop" : "/tools/start", stop ? { pid: p.pid, name: p.proc || p.file } : { key: p.key, ...(p.sha256 ? { sha256: p.sha256 } : {}) }); toast(stop ? T("%s arrêté", p.name) : T("%s lancé", p.name)); } catch (e) { toast(e.message); }
    await pcLoadProcs(); if (state.tab === "center") centerDraw();
  });
  const again = async () => { await pcLoadProcs(); if (state.tab === "center") centerDraw(); };
  $$("[data-pc-payback]").forEach((el) => el.onchange = async () => {
    const p = PC.tools.payloads[Number(el.dataset.pcPayback)];
    if (el.value) try { await post("/tools/rollback", { key: p.key, sha256: el.value }); toast(T("Version d'avant remise")); } catch (e) { toast(e.message); }
    again();
  });
  $$("[data-pc-paydel]").forEach((b) => b.onclick = async () => {
    const p = PC.tools.payloads[Number(b.dataset.pcPaydel)];
    if (!(await ask(T("Retirer %s ?", p.name), `<p>${esc(T("Le fichier et ses versions gardées sont effacés de cette PS5."))}</p>`, T("Retirer"), T("Annuler")))) return;
    try { await post("/tools/remove", { key: p.key }); toast(T("Payload retiré")); } catch (e) { toast(e.message); }
    again();
  });
  $$("[data-pc-payimport]").forEach((b) => b.onclick = async () => {  // les .elf posés à la racine d'un disque, ou dans « payloads »
    const found = [];
    try {
      for (const p of (await api("/files/places")).filter((x) => x.kind === "here")) {
        const root = (p.root === "/user" ? "/data" : p.root).replace(/(.)\/+$/, "$1");
        for (const dir of [root, (root === "/" ? "" : root) + "/payloads"]) {
          const l = await api(`/files/list?place=${encodeURIComponent(p.id)}&path=${encodeURIComponent(dir)}`).catch(() => null);
          for (const x of (l && l.entries) || []) if (!x.dir && x.name.endsWith(".elf")) found.push({ place: p.id, path: (dir === "/" ? "" : dir) + "/" + x.name });
        }
      }
    } catch (e) { toast(e.message); return; }
    if (!found.length) { toast(T("Aucun .elf à la racine d'un disque ni dans son dossier « payloads ».")); return; }
    const at = { i: 0 };
    const keep = (ev) => { if (ev.target && ev.target.id === "pc-elf") at.i = Number(ev.target.value); };
    document.addEventListener("change", keep);
    const ok = await ask(T("Importer un .elf…"), `<p><select id="pc-elf">${found.map((x, i) => `<option value="${i}">${esc(x.path)}</option>`).join("")}</select></p><p>${esc(T("Copié et gardé par PS5 Center, jamais lancé tout seul. N'importez que des fichiers que vous connaissez."))}</p>`, T("Importer"), T("Annuler"));
    document.removeEventListener("change", keep);
    if (!ok) return;
    try { await post("/tools/import", found[at.i]); toast(T("Payload importé")); } catch (e) { toast(e.message); }
    again();
  });
  pcDlBind();
  if (PC.view !== "shop" || !D) return;
  $$("[data-pc-shopcredits]").forEach((b) => b.onclick = async () => { if (D.credits) D.credits = null; else try { D.credits = await api("/shop/installed"); } catch (e) { toast(e.message); } redraw(); });
  $$("[data-pc-shopfresh]").forEach((b) => b.onclick = () => pcShopLoad(true));
  $$("[data-pc-shopid]").forEach((b) => b.onclick = async () => {
    const id = b.dataset.pcShopid;
    Object.assign(D, { id, app: null, appError: "", loading: true }); redraw();
    await pcShopFiche(D, id);
    if (D.id === id) { D.loading = false; redraw(); pcShopPoll(D); }
  });
  $$("[data-pc-shopinstall]").forEach((b) => b.onclick = async () => {
    if (!(await ask(T("Installer « %s » sur cette PS5 ?", D.app.name), `<p>${esc(T("Téléchargée, vérifiée, puis installée ; la version d'avant est gardée. La vérification prouve que c'est le bon fichier, pas qu'il est sans danger."))}</p>`, T("Installer"), T("Annuler")))) return;
    try { D.job = await post("/shop/install", { id: D.id, acknowledge: true }); } catch (e) { toast(e.message); }
    redraw(); pcShopPoll(D);
  });
  $$("[data-pc-shopcancel]").forEach((b) => b.onclick = async () => {
    if (!(await ask(T("Arrêter l'installation de « %s » ?", D.app ? D.app.name : ""), "", T("Arrêter"), T("Annuler")))) return;
    try { await post("/shop/cancel"); toast(T("Arrêt demandé")); } catch (e) { toast(e.message); }
    pcShopPoll(D);
  });
  $$("[data-pc-shopback2]").forEach((b) => b.onclick = async () => {
    if (!(await ask(T("Revenir à la version d'avant de « %s » ?", D.app.name), `<p>${esc(T("Les deux versions sont échangées : vous pourrez refaire l'inverse. Ses données ne changent pas."))}</p>`, T("Revenir"), T("Annuler")))) return;
    try { await post("/shop/rollback", { title_id: D.app.titleid }); toast(T("Version d'avant remise")); } catch (e) { toast(e.message); }
    await pcShopFiche(D, D.id); redraw();
  });
  $$("[data-pc-shopback]").forEach((b) => b.onclick = () => { D.id = ""; redraw(); });
  $$("[data-pc-shopadopt]").forEach((b) => b.onclick = async () => {  // C13 : seulement notre reçu ; « Annuler » d'abord
    const name = (D.app || {}).name || "";
    if (!(await ask(T("Gérer « %s » depuis la Boutique ?", name), `<p>${esc(T("Installée ailleurs : la Boutique note seulement qu'elle s'en occupe, rien n'est changé dans l'appli ni dans une autre boutique. Ses mises à jour remplaceront ensuite son dossier entier (la version d'avant est gardée, ses données ne changent pas)."))}</p>`, T("Gérer ce titre"), T("Annuler")))) return;
    try { D.mine = await post("/shop/adopt", { id: D.id }); toast(T("Géré par la Boutique")); } catch (e) { toast(e.message); }
    const j = await api("/shop/apps").catch(() => null); if (j && j.apps && j.ready !== false) D.data = j;
    redraw();
  });
  $$("[data-pc-shopwait]").forEach((b) => b.onclick = () => toast(T("Attend le moteur : l'installation depuis la Boutique.")));
  $$("[data-pc-shopupd]").forEach((b) => b.onclick = () => { D.upd = b.dataset.pcShopupd === "1"; D.inst = b.dataset.pcShopupd === "i"; redraw(); });
  $$("[data-pc-shopcat]").forEach((el) => el.onchange = () => { D.cat = el.value; redraw(); });
  $$("#pc-shopq").forEach((el) => el.oninput = () => { clearTimeout(PC.shopTimer); D.q = el.value; PC.shopTimer = setTimeout(redraw, 150); });
}
function pcProcsHtml() {
  const here = !PC.procsOf;
  const sub = here && PC.freeMb >= 0 ? T("mémoire libre du système : %s", pcSize(PC.freeMb * 1048576)) : "";
  const who = (PC.consoles || []).filter((c) => c.online).map((c) => `<button data-pc-of="${esc(c.here ? "" : c.id)}" class="${(c.here ? "" : c.id) === PC.procsOf ? "active" : ""}">${esc(pcName(c))}</button>`).join("");
  const list = PC.procs;
  const max = Math.max(1, ...(list || []).map((p) => p.memory_mb || 0));
  const rows = (list || []).map((p) => {
    const prot = p.protected || p.self, kind = p.name === "pbc-engine2.elf" ? T("notre moteur") : p.protected ? T("système") : T("outil");
    return `<tr><td>${esc(p.name)}</td><td class="muted">${esc(kind)}</td><td><span class="pc-mem"><i style="width:${Math.max(3, Math.round(100 * (p.memory_mb || 0) / max))}%"></i></span> ${esc(T("%d Mo", p.memory_mb || 0))}</td>
      <td>${prot ? `<span class="pill ok">${esc(T("protégé"))}</span>` : !here ? `<span class="pill">${esc(T("lecture seule"))}</span>` : `<button class="secondary small" data-pc-stop="${p.pid}" data-name="${esc(p.name)}">${esc(T("Arrêter…"))}</button>`}</td></tr>`;
  }).join("");
  setTimeout(() => $$("[data-pc-of]").forEach((b) => b.onclick = async () => { PC.procsOf = b.dataset.pcOf; PC.procs = null; centerDraw(); await pcLoadProcs(); if (state.tab === "center") centerDraw(); }), 0);
  setTimeout(() => $$("[data-pc-stop]").forEach((b) => b.onclick = async () => {
    const name = b.dataset.name;
    if (await ask(T("Arrêter %s ?", name), `<p>${esc(T("L'outil est arrêté proprement, puis de force s'il ne répond pas. Ce qu'il faisait est interrompu."))}</p>`, T("Arrêter"), T("Annuler"))) {
      try { await post("/tools/stop", { pid: Number(b.dataset.pcStop), name }); toast(T("%s arrêté", name)); } catch (e) { toast(e.message); }
      await pcLoadProcs(); if (state.tab === "center") centerDraw();
    }
  }), 0);
  return `<h2 class="pc-h">${esc(T("Processus"))} <button class="secondary small" data-pc-refresh>${esc(T("Actualiser"))}</button> <small>${esc(sub)}</small></h2>
    <div class="pills pc-views">${who}</div>
    ${PC.pay ? pcPayloadsHtml(here) : ""}
    ${PC.pay ? "" : pcProcTable(list, rows)}`;
}
