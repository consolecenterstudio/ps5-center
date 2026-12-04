// PS5 Center, accueil : joueurs, galerie, trophées, santé (mêmes écrans que la télé). Lus à l'ouverture et sur « Actualiser »,
// jamais en boucle. Moteur plus ancien (404) : « Attend le moteur ».
"use strict";
const HUB = { open: "", loading: false, waits: false, error: "", data: [], kind: "", player: null, ptrp: null, tsort: 0, tplayer: "", tshow: 0, items: [], info: {}, marked: new Set(), view: "", set: null, serial: 0 };

const hubNames = () => ({ players: T("Joueurs"), recap: T("Bilan"), moments: T("Moments"), gallery: T("Galerie"), trophies: T("Trophées"), health: T("Santé"), switch: T("Switch"), tasks: T("Tâches"), organize: T("Organiser"), notices: T("Notifications"), help: T("Dépannage"), night: T("Soirée jeu"), onion: T("Réglages d'onionHEN"), ingame: T("En jeu") });
// C26 : plus de rangée de menus ; chaque menu est une vue d'un onglet (pcViews, center.js), « m » : la suivante.
async function hubGet(path) {
  const r = await fetch("/api/v2" + path, { headers: { "X-PBC-Token": state.token } });
  if (r.status === 404) return { waits: true };
  const j = await r.json().catch(() => null);
  if (!r.ok) throw new Error(pcErr(j) || T("erreur %d", r.status));
  return { j };
}
// 29/11 : les fonctions en essai (comme la télé, kEssais) : chacune réglée à côté de sa fonction ; une action qui en demande
// une coupée pose la question sur place (« … est en essai : l'activer ? », Annuler d'abord). tests/test_essais_table.py
// vérifie qu'aucune n'est perdue (télé, web, moteur).
const HUB_ESSAIS = () => [
  { key: "launch", name: T("Lancer un jeu"), use: T("« Reprendre » et « Lancer » démarrent le jeu sur cette PS5."), where: T("Joueurs et Jeux"), refused: "lancer est coupé (Dépannage)" },
  { key: "foldercopy", name: T("Copier un dossier"), use: T("Un dossier de cette PS5 vers une clé ou un NAS, en copie seulement."), where: T("Maison › Stockage et dossiers"), refused: "copier un dossier est coupé (Dépannage)" },
  { key: "multipad", name: T("Joueurs 2 à 4"), use: T("Un ami invité à jouer a sa propre manette, joueur 2, 3 ou 4."), where: T("Jouer à distance"), refused: "" },
  { key: "tvwatch", name: T("Regarder depuis la télé"), use: T("Voir la partie qui se joue sur une autre PS5."), where: T("Maison, une PS5 en jeu"), refused: "regarder depuis la télé : essai à faire (Dépannage)" },
  { key: "sensors", name: T("Lire les capteurs"), use: T("Température et modèle de la console, lus à l'ouverture de Santé, 2 secondes au plus."), where: T("Maison › Santé"), refused: "" },
  { key: "body", name: T("Lire le ventilateur"), use: T("La vitesse du ventilateur de cette PS5."), where: T("Maison › Santé"), refused: "" },
  { key: "trophies", name: T("Lire les trophées"), use: T("Les trophées de chaque joueur."), where: T("Joueurs › Trophées"), refused: "" },
  { key: "gallery", name: T("Lire la galerie"), use: T("Captures et vidéos de la console."), where: T("Joueurs › Galerie"), refused: "" },
  { key: "remoteplay", name: T("Vérifier pour jouer à distance"), use: T("L'état de la Lecture à distance, avant de jouer d'une autre PS5."), where: T("Maison, fiche de la console"), refused: "jouer à distance est coupé (Dépannage)" },
  { key: "webplay", name: T("Jouer dans la page web"), use: T("Jouer depuis un navigateur du même réseau."), where: T("Maison, fiche de la console"), refused: "jouer dans la page est coupé (Dépannage)" },
  { key: "parental_close", name: T("Fermeture douce"), use: T("À la fin du temps : un message, puis le jeu se ferme."), where: T("Joueurs, contrôle parental"), refused: "la fermeture douce est coupée (Dépannage)" },
  { key: "overlay_toggle", name: T("Barre d'infos en jeu"), use: T("Images par seconde et chaleur pendant une partie, par onionHEN."), where: T("Paramètres › Affichage"), refused: "réglage de la barre en jeu coupé (Dépannage) : essai à faire avec l'accord du propriétaire" },
  { key: "fps_native", name: T("Images par seconde par PS5 Center"), use: T("Le rythme de l'image à l'écran, lu par PS5 Center lui-même pendant une partie, sans onionHEN ; seulement quand En jeu ou un bandeau le demande."), where: T("Maison › En jeu"), refused: "" },
  { key: "wake", name: T("Réveiller une PS5"), use: T("Sort de repos une PS5 associée, par la lecture à distance."), where: T("Maison › une PS5 en repos"), refused: "réveil à distance coupé (Dépannage) : essai à faire avec l'accord du propriétaire" },
  { key: "lightbar", name: T("Barre lumineuse"), use: T("La barre de la manette prend la couleur de PS5 Center tant que l'appli est ouverte, puis reprend la sienne."), where: T("Paramètres › Affichage"), refused: "" },
  { key: "led", name: T("LED de la console"), use: T("Une seule couleur sur la LED de cette PS5, puis remise d'origine ; seulement sur la console armée par son nom."), where: T("Santé › cette PS5 (web)"), refused: "LED de la console coupée (Dépannage) : essai à faire avec l'accord du propriétaire" },
  { key: "trophy_write", name: T("Trophées en écriture"), use: T("Débloquer un seul trophée bronze d'un jeu de test, avec une copie avant et un retour en arrière ; seulement sur la console armée, hors PSN."), where: T("Trophées › la liste d'un jeu (web)"), refused: "trophées en écriture coupés (Dépannage) : essai à faire avec l'accord du propriétaire" },
  { key: "fan_native", name: T("Seuil des ventilateurs"), use: T("Les ventilateurs accélèrent plus tôt, réglé par PS5 Center lui-même, sans onionHEN."), where: T("Maison › Santé"), refused: "seuil des ventilateurs coupé (Dépannage) : essai à faire avec l'accord du propriétaire" },
];
function hubEssaisLoad() { return api("/center/features").then((f) => { HUB.features = f || {}; }).catch(() => {}); }
async function hubEssaiSet(key, on) {
  const x = HUB_ESSAIS().find((e) => e.key === key);
  if (!x) return false;
  try { HUB.features = await hubWithPin((pin) => post("/center/features", { [key]: on, ...(pin ? { pin } : {}) })); } catch (e) { toast(e.message); return false; }  // C21 P1
  toast(on ? T("%s : activé", x.name) : T("%s : désactivé", x.name));
  return true;
}
async function hubEssaiAsk(key) {  // la question sur place ; vrai si la fonction est maintenant allumée
  const x = HUB_ESSAIS().find((e) => e.key === key);
  if (!x || !(await ask(T("%s est en essai : l'activer ?", x.name), `<p>${esc(x.use + " " + T("Vous pourrez la désactiver ici, ou dans Dépannage › Fonctions en essai."))}</p>`, T("Activer"), T("Annuler")))) return false;
  return hubEssaiSet(key, true);
}
async function hubEssaiCatch(e, retry) {  // un refus « fonction coupée » : la question, puis l'action redemandée ; vrai si reconnu
  const m = (e && e.message) || "";
  const x = HUB_ESSAIS().find((y) => y.refused && (m === y.refused || m === T(y.refused)));
  if (!x) return false;
  if ((await hubEssaiAsk(x.key)) && retry) await retry();
  return true;
}
function hubEssaiBtn(key) {  // « … (essai) : activer / désactiver », à côté de sa fonction
  const x = HUB_ESSAIS().find((e) => e.key === key), on = !!(HUB.features || {})[key];
  return x ? `<button class="secondary small" data-hub-essai="${esc(key)}" data-on="${on ? 1 : 0}">${esc(on ? T("%s (essai) : désactiver", x.name) : T("%s (essai) : activer", x.name))}</button>` : "";
}
document.addEventListener("click", async (ev) => {  // un seul écouteur pour tous les boutons de fonction en essai
  const b = ev.target && ev.target.closest ? ev.target.closest("[data-hub-essai]") : null;
  if (!b) return;
  const key = b.dataset.hubEssai, on = b.dataset.on === "1";
  const done = on ? await hubEssaiSet(key, false) : await hubEssaiAsk(key);
  if (!done) return;
  if (HUB.open) hubOpen(HUB.open, true); else { PC.at = 0; pcLoad().then(() => centerDraw()); }
});

async function hubOpen(name, silent) {  // silent : relecture (Tâches), l'écran reste tel quel pendant la lecture
  const n = ++HUB.serial;
  if (silent) Object.assign(HUB, { waits: false, error: "" });
  else {
    if (name !== HUB.open) { hubPinForget(); HUB.pinFor = ""; }  // 29/11 : le code parent ne survit pas à la sortie de l'écran
    Object.assign(HUB, { open: name, loading: true, waits: false, error: "", data: [], view: "", set: null, player: null });
    if (name !== "trophies") { HUB.tplayer = ""; HUB.tq = ""; }
    HUB.marked.clear();
    PC.sheet = null; PC.dep = null; PC.sess = null;
    if (name === "gallery") HUB.items = [];
    centerDraw();
  }
  hubEssaisLoad().then(() => { if (n === HUB.serial) centerDraw(); });  // 29/11 : pour les boutons de fonction en essai de l'écran
  try {
    if (name === "gallery") { await hubGallery(false, n); return; }
    if (name === "recap") { await hubRecap(n); return; }
    if (name === "moments") { await hubMoments(n); return; }
    if (name === "switch") { await swLoad(n); return; }
    if (name === "organize") { if (!PC.games) await pcLoadGames(); HUB.loading = false; if (n === HUB.serial) centerDraw(); return; }
    if (name === "night") {  // C18 : la soirée (et son récap), puis la préparation du jeu choisi (une lecture par PS5)
      if (!PC.games) await pcLoadGames();
      const r = await hubGet("/night?recap=1");
      if (n !== HUB.serial) return;
      HUB.waits = !!r.waits; HUB.json = r.j || {}; NIGHT.prep = null;
      if (!r.waits && NIGHT.tid && !HUB.json.active) NIGHT.prep = await api("/night/prepare?title_id=" + encodeURIComponent(NIGHT.tid)).catch((e) => ({ error: e.message }));
      HUB.loading = false;
      if (n === HUB.serial && state.tab === "center") centerDraw();
      return;
    }
    if (name === "ingame") {  // C39b : l'état de la partie, relu toutes les 5 s tant que l'écran est ouvert et visible
      HUB.json = await api("/ingame").catch(() => ({}));
      HUB.fanH = await api("/fan").catch(() => ({}));  // 1/12 : le seuil des ventilateurs, ici aussi
      if (n !== HUB.serial) return;
      HUB.loading = false;
      if (state.tab === "center") centerDraw();
      hubIngamePoll(n);
      return;
    }
    if (name === "onion") {  // 30/11 : les réglages d'onionHEN de cette PS5 (son config.ini, liste blanche du moteur)
      const r = await hubGet("/onionhen");
      if (n !== HUB.serial) return;
      HUB.waits = !!r.waits; HUB.json = r.j || {};
      HUB.fan = r.waits ? {} : await api("/fan").catch(() => ({}));  // C39 : le seuil natif, en tête de la rubrique Ventilateurs
      if (n !== HUB.serial) return;
      HUB.loading = false;
      if (state.tab === "center") centerDraw();
      return;
    }
    if (name === "notices" || name === "help") {
        const r = await hubGet(name === "notices" ? "/notices" : "/help/checks");
        if (n !== HUB.serial) return;
        HUB.waits = !!r.waits; HUB.json = r.j || {};
        if (name === "help" && !r.waits) [HUB.features, HUB.qr] = await Promise.all([api("/center/features").catch(() => ({})), api("/help/qr").catch(() => ({}))]);
        // 1/12 (propriétaire) : ouvrir le journal ne marque plus tout comme vu (une par une, ou « Tout marquer comme vu »).
        HUB.loading = false;
        if (n === HUB.serial && state.tab === "center") centerDraw();
        return;
    }
    if (name === "health") {  // 0.7 : le ventilateur de chaque PS5, à l'ouverture de Santé seulement (ici et par la liaison)
      HUB.body = {};
      api("/fullbackup/archives").catch(() => null);  // « Sauvegarde complète » juste : le moteur reprend la date de la plus récente archive de cette PS5
      const ids = ["", ...(PC.consoles || []).filter((x) => !x.here && x.online).map((x) => x.id)];
      for (const id of ids) api(id ? `/link/peer?instance=${encodeURIComponent(id)}&what=body` : "/body").then((b) => b, () => ({})).then((b) => { if (n !== HUB.serial) return; HUB.body[id] = b && typeof b === "object" ? b : {}; if (state.tab === "center") centerDraw(); });
      hubHistLoad(n, ids);  // C41 : l'historique de chaque PS5
      api("/fan").then((f) => { if (n === HUB.serial) { HUB.fanH = f || {}; if (state.tab === "center") centerDraw(); } }).catch(() => {});  // C39 : le seuil, réglé sur place
      api("/led").then((x) => { if (n === HUB.serial) { HUB.led = x || {}; if (state.tab === "center") centerDraw(); } }).catch(() => {});  // 0.6.17 : LED de la console (essai)
      HUB.overlay = {};  // C30 : la barre d'infos en jeu de l'outil installé, par PS5 (lecture seule)
      for (const id of ids) api(id ? `/link/peer?instance=${encodeURIComponent(id)}&what=overlay` : "/overlay").then((b) => b, () => ({})).then((b) => { if (n !== HUB.serial) return; HUB.overlay[id] = b && typeof b === "object" ? b : {}; if (state.tab === "center") centerDraw(); });
    }
    const what = { players: "family", trophies: "trophies", health: "health", tasks: "tasks-summary" }[name];
    const me = (PC.consoles || []).find((c) => c.here), here = await hubGet(name === "tasks" ? "/tasks/summary" : "/" + what);
    if (n !== HUB.serial) return;
    if (here.waits) HUB.waits = true;
    else {
      const data = [{ who: me ? pcName(me) : T("cette PS5"), j: here.j, here: true, id: "" }];
      for (const c of (PC.consoles || []).filter((x) => !x.here && x.online)) {  // une PS5 plus ancienne n'a pas cette page
        const j = await api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=${what}`).catch(() => null);
        if (j && typeof j === "object") data.push({ who: pcName(c), j, here: false, id: c.id });
      }
      HUB.data = data;
    }
  } catch (e) { HUB.error = e.message; }
  if (n !== HUB.serial) return;
  HUB.loading = false;
  if (state.tab === "center" && HUB.open) centerDraw();
}
async function hubGallery(more, n = HUB.serial) {
  HUB.loading = true;
  try {
    const r = await hubGet(`/gallery?count=60&from=${more ? HUB.items.length : 0}${HUB.kind ? "&kind=" + HUB.kind : ""}${HUB.gtitle ? "&title=" + encodeURIComponent(HUB.gtitle) : ""}${HUB.gsrc ? "&source=copies" : ""}`);
    if (n !== HUB.serial) return;
    if (r.waits) HUB.waits = true;
    else { HUB.info = r.j; HUB.items = more ? HUB.items.concat(r.j.items) : r.j.items; }
  } catch (e) { HUB.error = e.message; }
  HUB.loading = false;
  if (state.tab === "center" && HUB.open === "gallery") centerDraw();
}
const hubUrl = (path) => "/api/v2" + path + (state.token ? `&token=${encodeURIComponent(state.token)}` : "");
const hubMin = (s) => pcMin(Math.floor((s || 0) / 60));

// La page d'un joueur : la même qu'à la télé. Ses trophées sont lus à l'ouverture.
async function hubPlayerOpen(di, user) {
  if (HUB.pinFor !== di + "|" + user) { hubPinForget(); HUB.pinFor = di + "|" + user; }  // 29/11 : un autre joueur : le code est redemandé
  const d = HUB.data[di], n = HUB.serial, P = HUB.player = { di, user };
  HUB.ptrp = null;
  centerDraw(); window.scrollTo(0, 0);
  const j = await api(d.here ? "/trophies" : `/link/peer?instance=${encodeURIComponent(d.id)}&what=trophies`).catch(() => null);
  if (n !== HUB.serial || HUB.player !== P) return;
  HUB.ptrp = ((j && j.players) || []).find((x) => x.user === user) || {};
  centerDraw();
}
const hubGrades = (g) => `<span class="pc-grades">${["P", "G", "S", "B"].map((k) => `<span class="pc-grade g${k}" title="${esc(hubGrade(k))}" aria-label="${esc(hubGrade(k) + " " + ((g || {})[k] || 0))}">${(g || {})[k] || 0}</span>`).join("")}</span>`;
function hubPlayerHtml() {
  const d = HUB.data[HUB.player.di], p = ((d && d.j.players) || []).find((x) => x.user === HUB.player.user);
  if (!p) return "";
  const days = p.days || [], top = Math.max(1, ...days), t = HUB.ptrp;
  const bars = days.map((v, i) => { const l = new Date(((p.first_day || 0) + i * 86400 + 43200) * 1000), lab = String(l.getDate()).padStart(2, "0") + "/" + String(l.getMonth() + 1).padStart(2, "0"); return `<div><small>${v ? esc(hubMin(v)) : ""}</small><i class="${v ? "" : "none"}" style="height:${v ? Math.max(6, Math.round(130 * v / top)) : 4}px"></i><small>${esc(lab)}</small></div>`; }).join("");
  const cur = p.daily_minutes || 0, opts = [0, 60, 90, 120, 180, 240];
  const rule = d.here || d.id ? `<label class="pc-hubrule">${esc(T("Rappel…"))} <select data-hub-rule="${esc(p.user)}">${(opts.includes(cur) ? opts : [...opts, cur]).map((m) => `<option value="${m}" ${m === cur ? "selected" : ""}>${esc(m ? T("Après %s par jour", pcMin(m)) : T("Aucun rappel"))}</option>`).join("")}</select></label>` : `<small>${esc(cur ? T("rappel après %s par jour", pcMin(cur)) : T("aucun rappel de temps de jeu"))}</small>`;
  const won = !t ? `<p class="muted">${esc(T("Lecture…"))}</p>` : !t.user ? `<p class="muted">${esc(T("Aucun trophée PS5 lu pour ce joueur."))}</p>` : `${hubGrades(t.grades)}<div class="pc-list">${(t.recent || []).slice(0, 6).map((x) => `<div class="pc-row"><div><b>${esc(x.name || hubGrade(x.grade))}</b><small>${esc(x.title + " · " + hubGrade(x.grade))}</small></div><div class="pc-right"><small>${esc(pcAgo(x.at))}</small></div></div>`).join("") || `<p class="muted">${esc(T("Aucune date de trophée lue."))}</p>`}</div><p><button class="secondary" data-hub-ptrophies="${esc(p.name)}">${esc(T("Trophées"))}</button></p>`;
  const askState = p.ask ? (p.ask.state === "yes" ? T("Demande de %d min : accordée", p.ask.minutes) : p.ask.state === "no" ? T("Demande de %d min : refusée", p.ask.minutes) : T("Demande de %d min : en attente d'un parent", p.ask.minutes)) : "";
  const extra = [askState, p.bonus_today ? T("Temps en plus aujourd'hui : %s", pcMin(p.bonus_today)) : "", p.mode === "close" ? T("fermeture douce") : "", (p.blocked || []).length ? T("%d jeux bloqués", p.blocked.length) : ""].filter(Boolean).join(" · ");  // C21
  // C29g : sauvegarder avant de jouer (réglage du joueur, sans code parent : une copie ne retire rien).
  const sb = d.here || d.id ? `<label class="pc-hubrule"><input type="checkbox" data-hub-savebefore="${esc(p.user)}" ${p.save_before ? "checked" : ""}> ${esc(T("Sauvegarder avant de jouer"))}</label><small class="muted">${esc(T("Quand ce joueur lance un jeu depuis PS5 Center, sa partie de ce jeu est d'abord copiée à l'endroit choisi dans Backup Center (Où ranger), puis le jeu se lance. Une notification dit quand c'est fait. Copie impossible : le jeu se lance quand même.") + " " + T("Pas de nouvelle copie si la dernière a moins de 30 minutes, et 5 au plus par jeu : faites de la place dans Backup Center."))}</small>`
    : p.save_before ? `<small>${esc(T("copie de sa partie avant de jouer"))}</small>` : "";
  const ask = d.here && cur ? `<p><button class="secondary small" data-hub-ask="${esc(p.user)}">${esc(T("Temps en plus…"))}</button></p>` : "";
  return `<h3 class="pc-h">${esc(p.name || p.user)} <small>${esc(d.who + (p.open ? " · " + T("En jeu : %s", p.open.name) : ""))}</small></h3>
    <div class="pc-remote"><section class="pc-hubcard"><dl class="pc-hubnums"><div><dt>${esc(T("AUJOURD'HUI"))}</dt><dd>${esc(hubMin(p.today))}</dd></div><div><dt>${esc(T("7 JOURS"))}</dt><dd>${esc(hubMin(p.week))}</dd></div><div><dt>${esc(T("30 JOURS"))}</dt><dd>${esc(hubMin(p.month))}</dd></div></dl><div class="pc-days">${bars}</div>${p.last_save ? `<small>${esc(p.last_save.name + " · " + T("partie enregistrée %s", pcAgo(p.last_save.at)))}</small>` : ""}${(() => { const m = hubMerged().get(p.name); return m ? `<small class="pc-allps5">${esc(T("toutes ses PS5 (%d) · 7 jours : %s · 30 jours : %s", m.n, hubMin(m.week), hubMin(m.month)))}</small>` : ""; })()}${rule}${extra ? `<small>${esc(extra)}</small>` : ""}${sb}${ask}</section>
    <section class="pc-hubcard"><h3 class="pc-todo-h">${esc(T("DERNIERS TROPHÉES"))}</h3>${won}</section></div>
    ${d.here ? "" : `<p class="muted">${esc(T("Sur %s, par la liaison : c'est elle qui applique et vérifie le code parent.", d.who))}</p>`}${hubParentalHtml(d, p)}
    <h3 class="pc-todo-h">${esc(T("JEUX RÉCENTS"))}</h3><div class="pc-hubgames pc-plgames">${(p.recent || []).slice(0, 8).map((g) => `<button data-hub-game="${esc(g.name)}" title="${esc(T("Voir dans Jeux"))}">${pcCover(g.title_id, g.name, "", 256)}<small>${esc(g.name)}</small><small class="muted">${esc(hubMin(g.seconds))}</small></button>${d.here && g.title_id ? `<button class="secondary small" data-hub-resume="${esc(g.title_id)}" data-game="${esc(g.name)}">${esc(T("Reprendre (lancer sur cette PS5)"))}</button>` : ""}`).join("") || `<p class="muted">${esc(T("Aucune partie relevée en 30 jours."))}</p>`}</div>`;
}
// Le bilan des joueurs, toutes PS5 réunies (déjà lu : rien de plus n'est demandé). CSV : une ligne par joueur, PS5 et jeu ;
// une cellule qui commencerait par = + - @ est neutralisée (ouverte dans un tableur, elle ne serait pas une formule).
function hubPlayersExport(kind) {
  const rows = [];
  HUB.data.forEach((d) => (d.j.players || []).forEach((p) => {
    rows.push({ ps5: d.who, player: p.name || p.user, game: "", title_id: "", today_s: p.today || 0, week_s: p.week || 0, month_s: p.month || 0, last_save: p.last_save ? p.last_save.name : "" });
    (p.recent || []).forEach((g) => rows.push({ ps5: d.who, player: p.name || p.user, game: g.name || "", title_id: g.title_id || "", today_s: "", week_s: "", month_s: g.seconds || 0, last_save: "" }));
  }));
  const cell = (v) => { let s = String(v ?? ""); if (/^[=+\-@\t\r]/.test(s)) s = "'" + s; return /[",\r\n]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s; };
  const keys = ["ps5", "player", "game", "title_id", "today_s", "week_s", "month_s", "last_save"];
  const text = kind === "csv" ? [keys.join(","), ...rows.map((r) => keys.map((k) => cell(r[k])).join(","))].join("\r\n") + "\r\n" : JSON.stringify({ made: Math.floor(Date.now() / 1000), rows }, null, 1);
  const u = URL.createObjectURL(new Blob([text], { type: kind === "csv" ? "text/csv" : "application/json" })), a = document.createElement("a");
  a.href = u; a.download = "joueurs-ps5." + kind; a.click();
  setTimeout(() => URL.revokeObjectURL(u), 5000);
}
// Le même nom sur plusieurs PS5 : ses totaux réunis (calculés à l'affichage, quelques joueurs seulement).
function hubMerged() {
  const m = new Map();
  HUB.data.forEach((d) => (d.j.players || []).forEach((p) => { const x = m.get(p.name) || { n: 0, today: 0, week: 0, month: 0 }; x.n++; x.today += p.today || 0; x.week += p.week || 0; x.month += p.month || 0; m.set(p.name, x); }));
  for (const [k, x] of m) if (x.n < 2) m.delete(k);
  return m;
}
// C21 : le contrôle parental d'un joueur (cette PS5) et le rapport de sa semaine. Le code parent tapé reste dans la page.
const HUB_DAYS = () => [T("dimanche"), T("lundi"), T("mardi"), T("mercredi"), T("jeudi"), T("vendredi"), T("samedi")];
const hubHm = (m) => String(Math.floor(m / 60)).padStart(2, "0") + ":" + String(m % 60).padStart(2, "0");
// C21 P1, P3, P13 : une action qui demande le code parent s'il y en a un (le moteur le dit) ; le code tapé est oublié après
// 2 minutes sans geste.
// 29/11 : gardé 2 min au plus après sa saisie (jamais prolongé par un geste), oublié en quittant l'écran ou de joueur ; jamais
// gardé d'une séance à l'autre. C'est le moteur qui vérifie à chaque fois.
function hubPinForget() { clearTimeout(HUB.pinT); HUB.pinT = 0; HUB.pin = ""; HUB.pins = {}; $$("[data-hub-ppin]").forEach((el) => { el.value = ""; }); }
function hubPinTouch(typed) {
  if (typed === true) { clearTimeout(HUB.pinT); HUB.pinT = 0; }  // une saisie : les 2 min repartent
  if ((HUB.pin || Object.keys(HUB.pins || {}).length) && !HUB.pinT) HUB.pinT = setTimeout(hubPinForget, 120000);
}
document.addEventListener("pointerdown", hubPinTouch, true);
document.addEventListener("keydown", hubPinTouch, true);
async function hubWithPin(fn) {
  try { return await fn(HUB.pin || ""); } catch (e) {
    const m = e.message || "";
    if (![T("code parent demandé"), T("code parent faux"), "code parent demandé", "code parent faux"].includes(m)) throw e;
    const pin = prompt(T("Code parent")) || "";
    if (!pin) throw e;
    const r = await fn(pin);
    HUB.pin = pin; hubPinTouch(true);
    return r;
  }
}
function hubParentalHtml(d, p) {
  const locked = !!d.j.pin, slots = p.slots || {}, blocked = new Set(p.blocked || []);
  const days = HUB_DAYS().map((n, i) => {
    const r = (slots[String(i)] || [])[0];
    return `<div class="pc-pslot"><label><input type="checkbox" data-hub-pday="${i}" ${r ? "checked" : ""}> ${esc(n)}</label>
      <input type="time" data-hub-pfrom="${i}" value="${r ? hubHm(r[0]) : "08:00"}" aria-label="${esc(T("de"))}"> – <input type="time" data-hub-pto="${i}" value="${r ? hubHm(Math.min(r[1], 1439)) : "20:00"}" aria-label="${esc(T("à"))}"></div>`;
  }).join("");
  const games = (p.recent || []).map((g) => `<label class="pc-pgame"><input type="checkbox" data-hub-pblock="${esc(g.title_id)}" ${blocked.has(g.title_id) ? "checked" : ""}> ${esc(g.name)}</label>`).join("") || `<small class="muted">${esc(T("Aucun jeu relevé pour ce joueur ces 30 derniers jours."))}</small>`;
  const closes = (d.j.closes || []).filter((x) => x.user === p.user), asks = (d.j.asks_week || []).filter((x) => x.user === p.user), clock = d.j.clock || [];
  const why = (w) => (w === "blocked" ? T("jeu bloqué") : w === "slot" ? T("hors plage") : T("temps du jour"));
  const report = `<div class="pc-list">${closes.map((x) => `<div class="pc-row"><div><b>${esc(x.name || x.title_id)}</b><small>${esc(T("fermé : %s", why(x.why)))}</small></div><div class="pc-right"><small>${esc(pcAgo(x.at))}</small></div></div>`).join("")}
    ${asks.map((a) => `<div class="pc-row"><div><b>${esc(T("Temps en plus : %d min", a.minutes))}</b><small>${esc(a.state === "yes" ? T("accordé") : a.state === "no" ? T("refusé") : T("en attente"))}</small></div><div class="pc-right"><small>${esc(pcAgo(a.at))}</small></div></div>`).join("")}
    ${clock.map((x) => `<div class="pc-row"><div><b>${esc(T("L'heure de la console a été changée"))}</b><small>${esc(T("%d min, non pris en compte", Math.round(x.jump / 60)))}</small></div><div class="pc-right"><small>${esc(pcAgo(x.at))}</small></div></div>`).join("")}
    ${closes.length || asks.length || clock.length ? "" : `<p class="muted">${esc(T("Aucune fermeture ni demande cette semaine."))}</p>`}</div>`;
  return `<h3 class="pc-todo-h">${esc(T("CONTRÔLE PARENTAL"))}</h3><section class="pc-hubcard pc-parental"><p class="muted">${esc(T("Les règles suivent le joueur sur vos PS5. Rien n'est changé dans les réglages de Sony."))}</p>
    ${locked ? `<p><label>${esc(T("Code parent"))} <input type="password" inputmode="numeric" autocomplete="off" maxlength="8" data-hub-ppin value="${esc(hubFamPin(d))}"></label> <small class="muted">${esc(T("demandé pour changer ces réglages"))}</small></p>` : ""}
    <p><label>${esc(T("À la fin du temps"))} <select data-hub-pmode="${esc(p.user)}"><option value="remind" ${p.mode !== "close" ? "selected" : ""}>${esc(T("Rappel seul (rien n'est coupé)"))}</option><option value="close" ${p.mode === "close" ? "selected" : ""} ${d.j.close_on ? "" : "disabled"}>${esc(T("Fermeture douce"))}</option></select></label>${d.j.close_on ? "" : d.here ? " " + hubEssaiBtn("parental_close") : `<small class="muted">${esc(T("La fermeture douce est en essai, désactivée sur %s : activez-la à sa télé.", d.who))}</small>`}</p>
    <small class="muted">${esc(T("Fermeture douce : un message 5 minutes avant, puis « pensez à sauvegarder », puis le jeu se ferme une minute après. Jamais pendant une copie ni une installation. Une partie non sauvegardée est perdue."))}</small>
    <h4>${esc(T("Plages horaires"))}</h4><small class="muted">${esc(T("Hors plage : en rappel seul, un message ; en fermeture douce, le jeu se ferme. Le détail jour par jour se règle sur le web."))}</small><div class="pc-pslots">${days}</div><p><button class="secondary small" data-hub-pslots="${esc(p.user)}">${esc(T("Enregistrer les plages"))}</button></p>
    <h4>${esc(T("Jeux bloqués · %d", blocked.size))}</h4><small class="muted">${esc(T("Un jeu bloqué lancé : un message, puis (en fermeture douce) il se ferme une minute après."))}</small><div class="pc-pgames">${games}</div><p><button class="secondary small" data-hub-pblocked="${esc(p.user)}">${esc(T("Enregistrer les jeux bloqués"))}</button></p>
    <h4>${esc(T("Code parent"))}</h4><small class="muted">${esc(T("Il protège ces réglages et Dépannage, à la télé et sur le web. Code oublié : à la télé, après un code faux ; il est effacé 24 heures plus tard."))}</small>
    ${d.here ? "" : `<p class="muted">${esc(T("Code oublié : à la télé de %s.", d.who))}</p>`}${locked && d.j.pin_reset_at ? `<p class="muted">${esc(T("« Code oublié » demandé à la télé : le code sera effacé dans 24 heures, sauf si le bon code est tapé d'ici là."))}</p>` : ""}
    <p><button class="secondary small" data-hub-pinset>${esc(locked ? T("Changer le code") : T("Régler un code parent"))}</button>${locked ? ` <button class="secondary small" data-hub-pinclear>${esc(T("Retirer le code"))}</button>` : ""}</p>
    <h4>${esc(T("Rapport de la semaine"))}</h4>${report}
    <p><button class="secondary small" data-hub-preport="csv">${esc(T("Exporter (CSV)"))}</button> <button class="secondary small" data-hub-preport="json">${esc(T("Exporter (JSON)"))}</button></p></section>`;
}
// Le rapport d'un joueur : par jour, par jeu, fermetures et demandes (rien n'est envoyé hors de la maison).
function hubParentalExport(d, p, kind) {
  const rows = [];
  (p.days || []).forEach((s, i) => rows.push({ kind: "day", date: new Date(((p.first_day || 0) + i * 86400 + 43200) * 1000).toISOString().slice(0, 10), game: "", seconds: s, detail: "" }));
  (p.recent || []).forEach((g) => rows.push({ kind: "game", date: "", game: g.name || g.title_id, seconds: g.seconds || 0, detail: "" }));
  (d.j.closes || []).filter((x) => x.user === p.user).forEach((x) => rows.push({ kind: "close", date: new Date(x.at * 1000).toISOString(), game: x.name || x.title_id, seconds: "", detail: x.why }));
  (d.j.asks_week || []).filter((x) => x.user === p.user).forEach((a) => rows.push({ kind: "ask", date: new Date(a.at * 1000).toISOString(), game: "", seconds: a.minutes * 60, detail: a.state }));
  (d.j.clock || []).forEach((x) => rows.push({ kind: "clock", date: new Date(x.at * 1000).toISOString(), game: "", seconds: x.jump, detail: "" }));  // P5
  const cell = (v) => { let s = String(v ?? ""); if (/^[=+\-@\t\r]/.test(s)) s = "'" + s; return /[",\r\n]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s; };
  const keys = ["kind", "date", "game", "seconds", "detail"];
  const text = kind === "csv" ? [keys.join(","), ...rows.map((r) => keys.map((k) => cell(r[k])).join(","))].join("\r\n") + "\r\n" : JSON.stringify({ player: p.name, made: Math.floor(Date.now() / 1000), rows }, null, 1);
  const u = URL.createObjectURL(new Blob([text], { type: kind === "csv" ? "text/csv" : "application/json" })), a = document.createElement("a");
  a.href = u; a.download = "rapport-" + (p.name || p.user) + "." + kind; a.click();
  setTimeout(() => URL.revokeObjectURL(u), 5000);
}
// 29/11 : les réglages d'un joueur se font depuis n'importe quelle PS5 : la sienne, ou une PS5 jumelée par la liaison ; c'est
// le moteur de SA PS5 qui applique et vérifie le code parent (jamais ici). Le code tapé est gardé par PS5.
function hubFamD() { return (HUB.player && HUB.data[HUB.player.di]) || { here: true, id: "", who: "" }; }
function hubFamPin(d) { d = d || hubFamD(); return d.here ? (HUB.pin || "") : ((HUB.pins || {})[d.id] || ""); }
function hubFamSetPin(pin, d) { d = d || hubFamD(); if (d.here) HUB.pin = pin; else HUB.pins = { ...(HUB.pins || {}), [d.id]: pin }; hubPinTouch(true); }
async function hubFamPost(op, body) {
  const d = hubFamD();
  if (d.here) return post("/family/" + op, body);
  toast(T("Envoi vers %s…", d.who));
  return post("/link/family", { instance: d.id, op, body });
}
async function hubParentalPost(body, done) {
  const pin = hubFamPin();
  try { await hubFamPost("rule", { ...body, ...(pin ? { pin } : {}) }); toast(done); } catch (e) { toast(e.message); }
  hubOpen("players");
}
function hubPlayersHtml() {
  if (HUB.player) return hubPlayerHtml();
  // 0.6.18 (tour télé PS5-01 : le même compte en deux cartes) : une carte par joueur, ses PS5 réunies ; les grands chiffres
  // sont la somme de ses PS5, comme l'en-tête ; le détail par console est dedans.
  const groups = [], at = new Map();
  HUB.data.forEach((d, di) => (d.j.players || []).forEach((p) => {
    const k = p.name || "";
    if (k && at.has(k)) groups[at.get(k)].push({ d, di, p });
    else { if (k) at.set(k, groups.length); groups.push([{ d, di, p }]); }
  }));
  const cards = groups.map((g) => {
    const { d, di, p } = g[0];
    const sum = (key) => g.reduce((a, x) => a + (x.p[key] || 0), 0);
    const open = g.find((x) => x.p.open), last = g.filter((x) => x.p.last_save).sort((x, y) => y.p.last_save.at - x.p.last_save.at)[0];
    const line = open ? `<small class="ok">${esc(T("En jeu : %s", open.p.open.name))}</small>` : last ? `<small>${esc(last.p.last_save.name + " · " + T("partie enregistrée %s", pcAgo(last.p.last_save.at)))}</small>` : "";
    const per = g.length > 1 ? `<small class="pc-allps5">${esc(T("7 jours par PS5 : %s", g.map((x) => x.d.who + " " + hubMin(x.p.week || 0)).join(" · ")))}</small>` : "";
    const opts = [0, 60, 90, 120, 180, 240], cur = p.daily_minutes || 0;
    const rule = d.here ? `<label class="pc-hubrule">${esc(T("Rappel…"))} <select data-hub-rule="${esc(p.user)}">${(opts.includes(cur) ? opts : [...opts, cur]).map((m) => `<option value="${m}" ${m === cur ? "selected" : ""}>${esc(m ? T("Après %s par jour", pcMin(m)) : T("Aucun rappel"))}</option>`).join("")}</select></label>` : cur ? `<small>${esc(T("rappel après %s par jour", pcMin(cur)))}</small>` : "";
    return `<section class="pc-hubcard"><div class="pc-hubhead"><div><h3>${esc(p.name || p.user)}</h3><small>${esc(g.length > 1 ? T("%d PS5", g.length) : d.who)}</small>${line}${per}</div>
      <dl class="pc-hubnums"><div><dt>${esc(T("AUJOURD'HUI"))}</dt><dd>${esc(hubMin(sum("today")))}</dd></div><div><dt>${esc(T("7 JOURS"))}</dt><dd>${esc(hubMin(sum("week")))}</dd></div><div><dt>${esc(T("30 JOURS"))}</dt><dd>${esc(hubMin(sum("month")))}</dd></div></dl></div>
      <div class="pc-hubgames">${(p.recent || []).slice(0, 6).map((x) => `<div>${pcCover(x.title_id, x.name, "", 128)}<small>${esc(x.name)}</small><small class="muted">${esc(hubMin(x.seconds))}</small></div>`).join("")}</div><p class="pc-hubopen"><button class="secondary small" data-hub-player="${di}" data-user="${esc(p.user)}">${esc(T("Ouvrir"))}</button></p>${rule}</section>`;
  }).join("");
  const week = HUB.data.reduce((a, d) => a + (d.j.players || []).reduce((b, p) => b + (p.week || 0), 0), 0), month = HUB.data.reduce((a, d) => a + (d.j.players || []).reduce((b, p) => b + (p.month || 0), 0), 0);
  const tools = cards ? `<p class="pc-gtools"><span>${esc(T("toutes vos PS5 · 7 jours : %s · 30 jours : %s", hubMin(week), hubMin(month)))}</span> <button class="secondary small" data-hub-pexport="csv">${esc(T("Télécharger le bilan (%s)", "CSV"))}</button> <button class="secondary small" data-hub-pexport="json">${esc(T("Télécharger le bilan (%s)", "JSON"))}</button></p>` : "";
  const asks = HUB.data.filter((d) => d.here).flatMap((d) => d.j.asks || []);
  const askBox = asks.length ? `<section class="pc-hubcard pc-asks"><h3 class="pc-todo-h">${esc(T("DEMANDES DE TEMPS EN PLUS"))}</h3>${asks.map((a) => `<div class="pc-row"><div><b>${esc(T("%s demande %d minutes de plus", a.name || a.user, a.minutes))}</b><small>${esc(pcAgo(a.at))}</small></div><div class="pc-right"><button class="primary small" data-hub-answer="${esc(a.id)}" data-yes="1">${esc(T("Accorder"))}</button> <button class="secondary small" data-hub-answer="${esc(a.id)}" data-yes="0">${esc(T("Refuser"))}</button></div></div>`).join("")}</section>` : "";
  return cards ? `${askBox}${tools}<div class="pc-hubgrid">${cards}</div><p class="muted">${esc(T("Un message à l'écran, 15 minutes avant puis à l'heure. Rien n'est coupé."))}</p>` : `<p class="muted">${esc(T("Aucun joueur lu."))}</p>`;
}
function hubGalleryHtml() {
  const i = HUB.info, pills = [["", T("Tout")], ["photo", T("Photos")], ["video", T("Clips")]];
  const tiles = HUB.items.map((x) => `<div class="pc-shot ${HUB.marked.has(x.id) ? "on" : ""}"><button data-hub-view="${esc(x.id)}" aria-label="${esc((x.game || x.name) + " · " + pcAgo(x.at))}"><img loading="lazy" decoding="async" alt="" src="${esc(hubUrl(`/gallery/thumb?size=480&id=${encodeURIComponent(x.id)}`))}" onerror="this.remove()">${x.kind === "video" ? `<span class="pc-on">${esc(T("clip"))}</span>` : ""}</button>
    <label><input type="checkbox" data-hub-mark="${esc(x.id)}" ${HUB.marked.has(x.id) ? "checked" : ""}> <span>${esc(x.game || x.name)}</span></label><small>${esc(pcAgo(x.at) + " · " + pcSize(x.size) + (x.duration > 0 ? " · " + T("clip") + " " + Math.floor(x.duration / 60) + ":" + String(x.duration % 60).padStart(2, "0") : ""))}${x.title_id && x.game && x.game !== x.title_id ? ` · <button class="link" data-hub-game="${esc(x.game)}">${esc(T("Voir le jeu"))}</button>` : ""} · <button class="link" data-hub-share="${esc(x.id)}" data-title="${esc(x.game || x.name)}">${esc(T("Partager (lien 24 h)…"))}</button>${x.kind !== "video" ? ` · <button class="link" data-hub-crop="${esc(x.id)}">${esc(T("Recadrer…"))}</button>` : ""}${x.copy ? ` · <button class="link" data-hub-rename="${esc(x.id)}" data-name="${esc(x.name)}">${esc(T("Renommer…"))}</button>` : ""}</small></div>`).join("");  // 30/11 : Éditer, jamais l'original  // 29/11 : le jeu, dans Jeux  // 29/11 : la durée d'un clip
  const games = [...(i.games || [])].sort((a, b) => b.count - a.count);
  const srcs = [[false, T("Galerie de la console")], [true, T("Mes copies")]];  // 30/11 : nos copies (/data/Captures PS5), renommables
  const bar = `<p class="pc-gtools"><span class="pills">${srcs.map(([v, l]) => `<button data-hub-gsrc="${v ? 1 : 0}" class="${!!HUB.gsrc === v ? "active" : ""}" aria-pressed="${!!HUB.gsrc === v}">${esc(l)}</button>`).join("")}</span> <span class="pills">${pills.map(([k, l]) => `<button data-hub-kind="${k}" class="${HUB.kind === k ? "active" : ""}">${esc(l)}</button>`).join("")}</span>
    <label>${esc(T("Un jeu…"))} <select data-hub-gtitle><option value="">${esc(T("Tous les jeux"))}</option>${games.map((g) => `<option value="${esc(g.title_id)}" ${HUB.gtitle === g.title_id ? "selected" : ""}>${esc(g.name + " · " + g.count)}</option>`).join("")}</select></label>
    <button class="primary small" data-hub-copy ${HUB.marked.size ? "" : "hidden"}>${esc(T("Copier vers…"))} (${HUB.marked.size})</button> ${hubEssaiBtn("gallery")}${i.no_preview && i.no_preview.count ? ` <span class="muted" title="${esc(Object.entries(i.no_preview.why || {}).map(([k, n]) => T("%s : %s", k, n)).join(" · "))}">${esc(T("%d sans aperçu", i.no_preview.count))}</span>` : ""}</p>`;  // 29/11
  const more = HUB.items.length < (i.total || 0) ? `<p><button class="secondary" data-hub-more ${HUB.loading ? "disabled" : ""}>${esc(T("Voir la suite"))}</button></p>` : "";
  return `${bar}${tiles ? `<div class="pc-shots">${tiles}</div>${more}` : HUB.loading ? "" : `<p class="muted">${esc(i.off ? T("Lecture de la galerie en essai, désactivée.") : HUB.gsrc ? T("Aucune copie ici : « Copier vers… » et « Recadrer » en créent dans « Captures PS5 ».") : i.present === false ? T("Aucune capture sur cette PS5 : le dossier des captures n'existe pas encore (rien n'a été capturé, ou console réinitialisée).") : T("Aucune capture ici."))}</p>`}`;
}
// 30/11 : Recadrer en copie PNG : le cadre se fait glisser (ou les flèches) ; le moteur écrit une NOUVELLE image dans « Mes copies ».
const HUB_CROP = [[1, 1], [4, 3], [9, 16], [16, 9]];
function hubCropFrame(c) {
  const [fw, fh] = HUB_CROP[c.f], W = c.iw, H = c.ih;
  let w = W, h = H;
  if (W * fh > H * fw) w = H * fw / fh; else h = W * fh / fw;
  w /= c.z; h /= c.z;
  const x = Math.min(Math.max(c.cx * W - w / 2, 0), W - w), y = Math.min(Math.max(c.cy * H - h / 2, 0), H - h);
  c.cx = (x + w / 2) / W; c.cy = (y + h / 2) / H;
  return { x: x / W, y: y / H, w: w / W, h: h / H };
}
// 2/12 : Couper une vidéo : le libellé dit les bornes choisies ; la copie arrive dans « Mes copies ».
const hubMss = (s) => Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0");
function hubTrimLabel() {
  const a = HUB.trimA, b = HUB.trimB;
  return a !== undefined && b !== undefined ? T("Couper %s → %s", hubMss(a), hubMss(b)) : T("Couper la vidéo en copie…");
}
function hubTrimShow() {  // le libellé seul : la vidéo continue (jamais redessinée)
  const b = document.querySelector("[data-hub-trim]");
  if (b) b.textContent = hubTrimLabel();
}
async function hubTrim(id) {
  const a = HUB.trimA, b = HUB.trimB;
  if (a === undefined || b === undefined || b - a < 1) { toast(T("Choisissez « Début ici » puis « Fin ici » pendant la lecture")); return; }
  try {
    toast(T("Coupe en cours…"));
    const r = await post("/gallery/trim", { id, from: a, to: b });
    HUB.trimA = HUB.trimB = undefined;
    toast(T("Copie coupée : %s, dans Mes copies", hubMss(r.seconds || 0)));
    hubGallery(false);
  } catch (e) { toast(e.message); }
}
async function hubCrop(x) {
  if (!x) return;
  const c = { f: 0, z: 1, cx: 0.5, cy: 0.5, iw: 16, ih: 9 };
  const src = hubUrl(x.ext === "jxr" ? `/gallery/view?id=${encodeURIComponent(x.id)}` : `/gallery/file?id=${encodeURIComponent(x.id)}`);
  const html = `<div class="pc-crop"><img alt="" src="${esc(src)}"><i class="pc-cropbox"></i></div>
    <p class="pc-gtools"><span class="pills">${HUB_CROP.map(([a, b], i) => `<button data-crop-f="${i}" class="${i === 0 ? "active" : ""}">${a}:${b}</button>`).join("")}</span> <span class="pills">${[1, 2, 3].map((z) => `<button data-crop-z="${z}" class="${z === 1 ? "active" : ""}" aria-label="${esc(T("Zoom"))} ×${z}">×${z}</button>`).join("")}</span></p>
    <p class="muted">${esc(T("Faites glisser le cadre (ou les flèches du clavier). L'original n'est pas modifié."))}</p>`;
  const p = ask(T("Recadrer en copie PNG"), html, T("Créer la copie"), T("Annuler"));
  const box = $$(".modal").pop(), wrap = box.querySelector(".pc-crop"), img = wrap.querySelector("img"), frame = wrap.querySelector(".pc-cropbox");
  const draw = () => { const r = hubCropFrame(c); Object.assign(frame.style, { left: r.x * 100 + "%", top: r.y * 100 + "%", width: r.w * 100 + "%", height: r.h * 100 + "%" }); };
  img.onload = () => { c.iw = img.naturalWidth || 16; c.ih = img.naturalHeight || 9; draw(); };
  box.querySelectorAll("[data-crop-f]").forEach((b) => b.onclick = () => { c.f = Number(b.dataset.cropF); box.querySelectorAll("[data-crop-f]").forEach((o) => o.classList.toggle("active", o === b)); draw(); });
  box.querySelectorAll("[data-crop-z]").forEach((b) => b.onclick = () => { c.z = Number(b.dataset.cropZ); box.querySelectorAll("[data-crop-z]").forEach((o) => o.classList.toggle("active", o === b)); draw(); });
  const at = (ev) => { const r = wrap.getBoundingClientRect(); c.cx = (ev.clientX - r.left) / r.width; c.cy = (ev.clientY - r.top) / r.height; draw(); };
  wrap.onpointerdown = (ev) => { wrap.setPointerCapture(ev.pointerId); at(ev); wrap.onpointermove = at; };
  wrap.onpointerup = () => { wrap.onpointermove = null; };
  box.onkeydown = (ev) => { const d = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[ev.key]; if (!d) return; ev.preventDefault(); c.cx += d[0] * 0.04; c.cy += d[1] * 0.04; draw(); };
  draw();
  if (!(await p)) return;
  toast(T("Recadrage…"));
  try {
    const r = await post("/gallery/crop", { id: x.id, format: HUB_CROP[c.f].join(":"), zoom: c.z, cx: c.cx, cy: c.cy });
    toast(T("Copie créée dans « Mes copies » : %s", r.id.slice(r.id.indexOf("/") + 1)));
    if (HUB.gsrc) hubGallery(false);
  } catch (e) { toast(e.message); }
}
// 30/11 : Réglages d'onionHEN : la même table que la télé (center_ui.cpp onion_show), en rubriques ; chaque changement part tout
// de suite et vaut au prochain lancement d'onionHEN ; « Revenir au réglage d'origine » demande d'abord.
const HUB_ONION = () => [
  [T("VENTILATEURS"), "cooling.fan_control", T("Pilotage")], ["", "cooling.temperature_threshold_celsius", T("Seuil de température")],
  [T("BARRE EN JEU"), "overlay.enabled", T("Barre en jeu")], ["", "overlay.show_fps", T("Images par seconde")], ["", "overlay.show_cpu", T("Processeur")],
  ["", "overlay.show_gpu", T("Carte graphique")], ["", "overlay.show_memory", T("Mémoire")], ["", "overlay.show_fan_duty", T("Ventilateur")],
  ["", "overlay.show_ip_address", T("Adresse IP")], ["", "overlay.background", T("Fond")], ["", "overlay.edge", T("Bord")], ["", "overlay.align", T("Alignement")],
  ["", "overlay.font_size", T("Taille")],
  [T("RACCOURCIS"), "shortcuts.toolbox", T("Toolbox")], ["", "shortcuts.cheats_menu", T("Menu des cheats")],
  [T("ÉCRAN D'ACCUEIL"), "home_screen.show_title_ids", T("Identifiants des jeux")], ["", "game_menu.show_onionhen_options", T("Entrées d'onionHEN dans le menu du jeu")],
];
const HUB_ONION_STEPS = [60, 65, 70, 75, 80];
const hubOnionWord = (v) => ({ automatic: T("Automatique"), temperature_threshold: T("Au seuil"), top: T("En haut"), bottom: T("En bas"), left: T("À gauche"), center: T("Au centre"), right: T("À droite"),
  small: T("Petite"), medium: T("Moyenne"), large: T("Grande"), off: T("Coupé"), long_share: T("CREATE maintenu"), long_options: T("OPTIONS maintenu"),
  l2_r3: "L2 + R3", share: "CREATE", r3_l3: "R3 + L3", l2_triangle: "L2 + △" })[v] || v;
// C39b « En jeu » (sans injection) : la partie de cette PS5, un bandeau sur la télé tout de suite (on est au téléphone, la
// télé montre le jeu), et les alertes en jeu (réglages gardés par le moteur, comme à la télé).
function hubIngamePoll(n) {
  setTimeout(async () => {
    if (n !== HUB.serial || HUB.open !== "ingame") return;
    if (!document.hidden) {
      const j = await api("/ingame").catch(() => null);
      if (j && n === HUB.serial) { HUB.json = j; if (state.tab === "center") centerDraw(); }
    }
    hubIngamePoll(n);
  }, 5000);
}
const HUB_HEAT = [0, 80, 85, 90], HUB_MINS = [0, 60, 90, 120, 180];
function hubIngameHtml() {
  const g = HUB.json || {}, r = g.rules || {}, on = !!r.alerts;
  const tile = (label, v, sub, warn) => `<div class="pc-hubcard pc-ingtile"><small class="muted">${esc(label)}</small><b class="${warn ? "pc-warn" : ""}">${esc(v)}</b>${sub ? `<small class="muted">${esc(sub)}</small>` : ""}</div>`;
  const tiles = [
    tile(T("Partie"), g.playing ? T("%d min", g.minutes || 0) : T("aucune"), g.playing ? g.title : ""),
    tile(T("Processeur"), g.cpu ? g.cpu + " °C" : g.sensors_on ? T("inconnu") : T("capteurs coupés"), "", g.cpu >= 85),
    tile(T("Ventilateur"), g.fan >= 0 ? g.fan + " %" : g.body_on ? T("non disponible") : T("lecture coupée"), ""),
    tile(T("Seuil des ventilateurs"), g.fan_onion ? "onionHEN" : g.fan_target ? g.fan_target + " °C" : T("Réglage d'usine"), g.fan_stopped ? T("arrêté") : "", g.fan_stopped),
    tile(T("Images par seconde"), g.fps ? String(g.fps) : g.fps_native && g.playing ? T("Lecture…") : T("avec onionHEN seulement"), g.fps ? (g.fps_from === "ps5center" ? "PS5 Center" : "onionHEN") : ""),
  ].join("");
  const sel = (key, vals, cur, name) => `<select data-hub-ingset="${key}" ${on ? "" : "disabled"}>${vals.map((v) => `<option value="${v}" ${v === cur ? "selected" : ""}>${esc(name(v))}</option>`).join("")}</select>`;
  const row = (title, line, right) => `<div class="pc-row"><div><b>${esc(title)}</b><small>${esc(line)}</small></div><div class="pc-right">${right}</div></div>`;
  return `<div class="pc-ingtiles">${tiles}</div><p class="pc-gtools">${hubEssaiBtn("fps_native")}</p>
    <section class="pc-hubcard"><div class="pc-list">
      ${row(T("Seuil des ventilateurs"), T("Les ventilateurs accélèrent plus tôt, réglé par PS5 Center lui-même, sans onionHEN."), hubFanPick() || esc(T("Lecture…")))}
      ${row(T("Bandeau sur la télé"), g.playing ? T("tout de suite, par-dessus le jeu") : T("Aucune partie en cours"), `<button class="primary small" data-hub-ingbanner ${g.playing && !g.banner_wait ? "" : "disabled"}>${esc(g.banner_wait ? T("dans %d s", g.banner_wait) : T("Envoyer"))}</button>`)}
    </div></section>
    <section class="pc-hubcard"><h3 class="pc-todo-h">${esc(T("ALERTES EN JEU"))}</h3><div class="pc-list">
      ${row(T("Alertes en jeu"), T("une par sorte toutes les 15 min, 4 par heure au plus"), `<label class="pc-radio"><input type="checkbox" data-hub-ingset="center_ingame_alerts" ${on ? "checked" : ""}> ${esc(on ? T("Allumées") : T("Coupées"))}</label>`)}
      ${row(T("Console chaude"), T("processeur au-delà de"), sel("center_ingame_heat", HUB_HEAT, r.heat === undefined ? 85 : r.heat, (v) => (v ? v + " °C" : T("Jamais"))))}
      ${row(T("Seuil des ventilateurs arrêté"), T("réglage d'usine remis par sécurité"), `<label class="pc-radio"><input type="checkbox" data-hub-ingset="center_ingame_fan" ${r.fan !== false ? "checked" : ""} ${on ? "" : "disabled"}> ${esc(T("Oui"))}</label>`)}
      ${row(T("Durée de la partie"), T("un bandeau à chaque palier"), sel("center_ingame_minutes", HUB_MINS, r.minutes || 0, (v) => (v ? T("toutes les %d min", v) : T("Jamais"))))}
    </div></section>`;
}
async function hubIngameBanner(delay) {
  try { await post("/ingame/banner", { delay }); toast(delay ? T("Bandeau dans 5 s : revenez au jeu") : T("Bandeau envoyé sur la télé")); } catch (e) { toast(e.message); }
  if (HUB.open === "ingame") { HUB.json = await api("/ingame").catch(() => HUB.json); centerDraw(); }
}
// C39 : le seuil réglé par PS5 Center lui-même (sans onionHEN) : réglage d'usine, ou 60 à 80 °C par 5.
function hubFanRow() {
  const f = HUB.fan || {};
  if (f.target === undefined) return `<div class="pc-row"><div><b>${esc(T("Seuil des ventilateurs"))}</b><small class="muted">${esc(T("non disponible sur ce moteur"))}</small></div></div>`;
  const why = f.onionhen ? T("onionHEN règle déjà les ventilateurs") : f.why === "trial" ? T("en essai (Dépannage) : le premier changement demande votre accord") : f.why === "hot" ? T("arrêté : la console chauffait trop, réglage d'usine remis") : f.why === "failed" ? T("arrêté : la console a refusé le réglage") : T("réglé par PS5 Center, sans onionHEN");
  const vals = [...new Set([0, ...HUB_ONION_STEPS, f.target])].sort((a, b) => a - b);
  return `<div class="pc-row"><div><b>${esc(T("Seuil des ventilateurs"))}</b><small class="${f.stopped ? "" : "muted"}">${esc(why + (f.current ? " · " + T("actuel : %d °C", f.current) : ""))}</small>${f.feature_on || f.onionhen ? "" : " " + hubEssaiBtn("fan_native")}</div><div class="pc-right"><select data-hub-fan aria-label="${esc(T("Seuil des ventilateurs"))}" ${f.onionhen ? "disabled" : ""}>${vals.map((v) => `<option value="${v}" ${v === f.target ? "selected" : ""}>${esc(v ? v + " °C" : T("Réglage d'usine"))}</option>`).join("")}</select></div></div>`;
}
const hubFanSection = () => `<section class="pc-hubcard"><h3 class="pc-todo-h">${esc(T("VENTILATEURS"))}</h3><div class="pc-list">${hubFanRow()}</div></section>`;
function hubOnionHtml() {
  const j = HUB.json || {};
  if (!j.read) return `${hubFanSection()}<p class="muted">${esc(T("La console n'a pas répondu à temps : actualisez."))}</p>`;
  if (!j.installed) return `${hubFanSection()}<section class="pc-hubcard"><p>${esc(T("onionHEN n'est pas installé sur cette PS5 : ces réglages sont ceux de son fichier config.ini."))}</p><p><button class="primary" data-hub-onionshop>${esc(T("Chercher onionHEN dans la Boutique"))}</button> <small class="muted">${esc(T("Rien ne se télécharge sans votre accord."))}</small></p></section>`;
  const by = Object.fromEntries((j.settings || []).map((x) => [x.id, x])), auto = (by["cooling.fan_control"] || {}).value !== "temperature_threshold";
  let html = j.toggle_on ? "" : `<p class="muted">${esc(T("Réglage en essai (Dépannage) : le premier changement demande votre accord."))} ${hubEssaiBtn("overlay_toggle")}</p>`, open = false;
  for (const [rub, id, label] of HUB_ONION()) {
    const x = by[id];
    if (!x) continue;
    if (rub) { html += `${open ? "</div></section>" : ""}<section class="pc-hubcard"><h3 class="pc-todo-h">${esc(rub)}</h3><div class="pc-list">${id === "cooling.fan_control" ? hubFanRow() : ""}`; open = true; }
    const dflt = x.value === undefined ? `<option value="" selected disabled>${esc(T("par défaut"))}</option>` : "";
    const vals = x.type === "bool" ? ["true", "false"] : x.type === "int" ? [...new Set([...HUB_ONION_STEPS.map(String), ...(x.value ? [x.value] : [])])].sort((a, b) => a - b) : x.choices || [];
    const name = (v) => (x.type === "int" ? v + " °C" : x.type === "bool" ? (v === "true" ? T("Oui") : T("Non")) : hubOnionWord(v));
    const dim = id === "cooling.temperature_threshold_celsius" && auto;
    html += `<div class="pc-row"><div><b>${esc(label)}</b>${dim ? `<small class="muted">${esc(T("utilisé au seuil seulement"))}</small>` : ""}</div><div class="pc-right"><select data-hub-onion="${esc(id)}" aria-label="${esc(label)}">${dflt}${vals.map((v) => `<option value="${esc(v)}" ${x.value === v ? "selected" : ""}>${esc(name(v))}</option>`).join("")}</select></div></div>`;
  }
  if (open) html += "</div></section>";
  html += `<section class="pc-hubcard"><div class="pc-row"><div><b>${esc(T("Revenir au réglage d'origine"))}</b><small>${esc(j.origin ? T("le fichier d'avant notre premier changement") : T("rien n'a encore été changé d'ici"))}</small></div><div class="pc-right"><button class="secondary small" data-hub-onionrestore ${j.origin ? "" : "disabled"}>${esc(T("Revenir"))}</button></div></div></section>`;
  return html;
}
async function hubOnionPost(body) {
  try {
    HUB.json = await post("/onionhen", body);
    toast(body.restore ? T("Réglage d'origine remis : pris en compte au prochain lancement d'onionHEN") : T("Pris en compte au prochain lancement d'onionHEN"));
  } catch (e) { toast(e.message); }
  if (HUB.open === "onion") centerDraw();
}
function hubViewer() {
  const x = HUB.items.find((y) => y.id === HUB.view);
  if (!x) return "";
  const src = esc(hubUrl(`/gallery/file?id=${encodeURIComponent(x.id)}`));
  const body = x.kind === "video" ? `<video controls autoplay playsinline src="${src}" data-hub-video></video>` : x.ext === "jxr" ? `<img alt="" src="${esc(hubUrl(`/gallery/view?id=${encodeURIComponent(x.id)}`))}">` : `<img alt="" src="${src}">`;  // C28 : une capture HDR, passée en SDR par le moteur
  return `<div class="pc-viewer" role="dialog" aria-modal="true" aria-label="${esc(x.game || x.name)}"><div class="pc-viewbar"><b>${esc((x.game || x.name) + " · " + pcAgo(x.at))}</b><button class="secondary small" data-hub-prev aria-label="${esc(T("Précédente"))}">‹</button><button class="secondary small" data-hub-next aria-label="${esc(T("Suivante"))}">›</button>${x.kind !== "video" ? `<button class="secondary small" data-hub-crop="${esc(x.id)}">${esc(T("Recadrer…"))}</button>` : ""}${x.kind === "video" && x.ext === "webm" ? `<button class="secondary small" data-hub-trim-a>${esc(T("Début ici"))}</button><button class="secondary small" data-hub-trim-b>${esc(T("Fin ici"))}</button><button class="secondary small" data-hub-trim="${esc(x.id)}">${esc(hubTrimLabel())}</button>` : ""}<button class="secondary small" data-hub-close>${esc(T("Fermer"))}</button></div>${body}</div>`;
}
const hubGrade = (g) => ({ P: T("platine"), G: T("or"), S: T("argent"), B: T("bronze") }[g] || T("bronze"));
// 29/11 : la jaquette du jeu d'un lot de trophées (le lot ne porte que son NPWR) : son titre comparé aux jeux déjà lus et à
// « Joué cette semaine » (comme la télé) ; gardé en mémoire tant que ces listes ne changent pas.
const hubTitleKey = (s) => String(s || "").normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/[™®]/g, "").toLowerCase().replace(/[^\p{L}\p{N}]/gu, "");
function hubTrpTid(title) {
  const sig = ((PC.games || []).length) + ":" + ((PC.week && PC.week.top) || []).length;
  if (HUB.trpSig !== sig) { HUB.trpSig = sig; HUB.trpTid = new Map(); }
  if (HUB.trpTid.has(title)) return HUB.trpTid.get(title);
  const want = hubTitleKey(title);
  let tid = "";
  if (want) {
    const g = (PC.games || []).find((x) => x.tid && hubTitleKey(x.title) === want);
    const w = !g && ((PC.week && PC.week.top) || []).find((x) => x.tid && hubTitleKey(x.name) === want);
    tid = g ? g.tid : w ? w.tid : "";
  }
  HUB.trpTid.set(title, tid);
  return tid;
}
function hubTrophiesHtml() {
  if (HUB.set) {
    const L = HUB.set, got = L.trophies.filter((t) => t.earned).length, filters = [T("Tous"), T("Gagnés"), T("À gagner")];
    const list = L.trophies.filter((t) => HUB.tshow === 0 || !!t.earned === (HUB.tshow === 1));
    // 0.6.19 : trophées en écriture (essai, cette PS5 seulement) : l'état, armer ou désarmer, revenir en arrière.
    const W = L.here ? HUB.tw : null, tw = W && W.armed, kept = W && (W.backups || []).some((x) => x.user === L.user && x.set === L.id);
    const twBar = !W ? "" : `<p class="pc-gtools">${hubEssaiBtn("trophy_write")} ${tw ? `<small>${esc(T("armée pour l'essai"))}</small> <button class="secondary small" data-hub-tw="disarm">${esc(T("Désarmer"))}</button>` : `<button class="secondary small" data-hub-tw="arm">${esc(T("Armer cette PS5 pour l'essai…"))}</button>`} ${kept ? `<button class="small" data-hub-tw="restore">${esc(T("Revenir en arrière"))}</button>` : ""}</p>`;
    return twBar + `<p class="pc-gtools"><button class="secondary small" data-hub-unset>‹ ${esc(T("Trophées"))}</button> <span class="pills" role="group" aria-label="${esc(T("Filtrer"))}">${filters.map((l, i) => `<button data-hub-tshow="${i}" class="${HUB.tshow === i ? "active" : ""}" aria-pressed="${HUB.tshow === i}">${esc(l)}</button>`).join("")}</span></p><h3>${esc(L.title)} · ${esc(L.player)} <small>${got} / ${L.trophies.length}</small></h3><div class="pc-list">${list.map((t) => {
      const secret = !t.earned && t.hidden;
      const twBtn = tw && !t.earned && String(t.grade).toUpperCase() === "B" ? ` <button class="secondary small" data-hub-twu="${t.id}" data-name="${esc(t.name || "")}">${esc(T("Débloquer (essai)"))}</button>` : "";  // 0.6.19 : bronze seulement
      return `<div class="pc-row ${t.earned ? "" : "dim"}"><div class="pc-game">${t.earned && L.here ? `<img class="pc-trp" loading="lazy" alt="" src="${esc(hubUrl(`/trophies/icon?set=${encodeURIComponent(L.id)}&id=${t.id}`))}" onerror="this.remove()">` : ""}<div><b>${esc(secret ? T("Trophée caché") : t.name)}</b><small>${esc(secret ? "" : t.detail)}</small></div></div><div class="pc-right"><span class="pill">${esc(hubGrade(t.grade))}</span><span class="pill ${t.earned ? "ok" : ""}">${esc(t.earned ? (t.at ? pcAgo(t.at) : T("gagné")) : "—")}</span>${twBtn}</div></div>`;
    }).join("") || `<p class="muted">${esc(T("Rien ici."))}</p>`}</div>`;
  }
  const names = [...new Set(HUB.data.flatMap((d) => (d.j.players || []).map((p) => p.name)))], sel = HUB.tplayer, sorts = [T("Derniers gagnés"), T("Progression"), T("A à Z"), T("Presque finis")];
  const sum = { earned: 0, complete: 0, grades: {} };
  HUB.data.forEach((d) => (d.j.players || []).forEach((p) => { if (sel && p.name !== sel) return; sum.earned += p.earned || 0; sum.complete += p.complete || 0; ["P", "G", "S", "B"].forEach((g) => { sum.grades[g] = (sum.grades[g] || 0) + ((p.grades || {})[g] || 0); }); }));
  const fold = (s) => String(s || "").normalize("NFD").replace(/[\u0300-\u036f]/g, "").toLowerCase(), q = fold(HUB.tq);
  const all = HUB.data.flatMap((d, di) => (d.j.sets || []).map((x) => ({ d, di, x, pl: (x.players || []).filter((p) => !sel || p.name === sel) }))).filter((r) => (!sel || r.pl.length) && (!q || fold(r.x.title || r.x.id).includes(q)));
  const last = (r) => Math.max(0, ...r.pl.map((p) => p.last || 0)), done = (r) => Math.max(0, ...r.pl.map((p) => (p.earned || 0) / Math.max(1, r.x.total || 0))), title = (r) => r.x.title || r.x.id;
  if (HUB.tsort === 3) all.splice(0, all.length, ...all.filter((r) => done(r) >= 0.75 && done(r) < 1));  // presque finis : de 75 % à 99 %
  all.sort((a, b) => HUB.tsort === 0 ? last(b) - last(a) : HUB.tsort === 1 || HUB.tsort === 3 ? done(b) - done(a) : title(a).localeCompare(title(b)));
  const rows = all.map(({ d, di, x, pl }) => `<div class="pc-row pc-trprow"><div class="pc-game">${hubTrpTid(x.title) ? pcCover(hubTrpTid(x.title), x.title, "", 128) : d.here ? `<img class="pc-trp" loading="lazy" alt="" src="${esc(hubUrl(`/trophies/icon?set=${encodeURIComponent(x.id)}`))}" onerror="this.remove()">` : ""}<div><b>${esc(x.title || x.id)}</b><small>${esc(d.who)}</small></div></div>
    <div class="pc-trpplayers">${!x.readable ? `<span class="pill warn">${esc(T("illisible (format inconnu)"))}</span>` : pl.map((p) => `<div><b>${esc(p.name)}</b> ${!p.readable ? `<span class="pill warn">${esc(T("illisible (format inconnu)"))}</span>` : `<span class="pc-mem"><i style="width:${Math.round(100 * p.earned / Math.max(1, x.total))}%"></i></span> ${p.earned} / ${x.total} ${hubGrades(p.grades)} <button class="secondary small" data-hub-set="${di}" data-set="${esc(x.id)}" data-user="${esc(p.user)}" data-player="${esc(p.name)}">${esc(T("Voir la liste"))}</button>`}</div>`).join("")}</div></div>`).join("");
  const tools = HUB.data.some((d) => (d.j.sets || []).length) ? `<p class="pc-gtools"><input type="search" data-hub-tq value="${esc(HUB.tq || "")}" placeholder="${esc(T("Rechercher un jeu"))}" aria-label="${esc(T("Rechercher un jeu"))}"> <label>${esc(T("Joueur"))} <select data-hub-tplayer><option value="">${esc(T("Tous les joueurs"))}</option>${names.map((n) => `<option ${n === sel ? "selected" : ""} value="${esc(n)}">${esc(n)}</option>`).join("")}</select></label> <label>${esc(T("Trier"))} <select data-hub-tsort>${sorts.map((l, i) => `<option value="${i}" ${i === HUB.tsort ? "selected" : ""}>${esc(l)}</option>`).join("")}</select></label> <span>${esc(T("trophées : %d · jeux finis : %d", sum.earned, sum.complete))}</span> ${hubGrades(sum.grades)}</p>` : "";
  const lastWon = sel ? HUB.data.flatMap((d) => (d.j.players || []).filter((p) => p.name === sel).flatMap((p) => (p.recent || []).map((t) => ({ ...t, who: d.who })))).sort((x, y) => y.at - x.at).slice(0, 5) : [];
  const recent = lastWon.length ? `<p class="muted">${esc(T("Dernier trophée : %s (%s, %s) · %s", lastWon[0].name || hubGrade(lastWon[0].grade), lastWon[0].title, lastWon[0].who, pcAgo(lastWon[0].at)))}</p><h3 class="pc-todo-h">${esc(T("DERNIERS TROPHÉES"))}</h3><div class="pc-list">${lastWon.map((t) => `<div class="pc-row"><div><b>${esc(t.name || hubGrade(t.grade))}</b><small>${esc(t.title + " · " + t.who + " · " + hubGrade(t.grade))}</small></div><div class="pc-right"><small>${esc(pcAgo(t.at))}</small></div></div>`).join("")}</div>` : "";
  return `<p class="muted">${esc(T("PS5 seulement, en lecture ; les trophées PS4 sont chiffrés"))}</p>${tools}${recent}${rows ? `<div class="pc-list">${rows}</div>` : `<p class="muted">${esc(HUB.data[0] && HUB.data[0].j.off ? T("Lecture des trophées en essai, désactivée.") : (HUB.data || []).length && !(HUB.data || []).some((d) => d.j && d.j.present !== false) ? T("Aucun trophée lu : pas encore de dossier de trophées sur cette PS5 (aucun trophée gagné, ou console réinitialisée).") : T("Aucun trophée PS5 lu sur ces consoles."))} ${HUB.data[0] && HUB.data[0].j.off ? hubEssaiBtn("trophies") : ""}</p>`}`;
}
// Tâches : toutes les PS5 réunies ; relu toutes les 5 s, seulement page visible, écran ouvert et quelque chose en cours.
const hubLive = (t) => ["running", "queued", "paused"].includes(t.state);
function hubTasksHtml() {
  const live = [], done = [];
  HUB.data.forEach((d) => { (d.j.live || []).forEach((t) => live.push({ d, t })); (d.j.recent || []).forEach((t) => done.push({ d, t })); });
  live.sort((a, b) => (b.t.state === "running") - (a.t.state === "running"));
  done.sort((a, b) => (b.t.finished || 0) - (a.t.finished || 0));
  const st = HUB.tst || 0, who = HUB.tps5 || "", keep = ({ d, t }) => (!who || d.who === who) && (st === 0 || (st === 1 ? hubLive(t) : st === 2 ? t.state === "failed" : t.state === "done" || t.state === "cancelled"));
  const all = [...live, ...done.slice(0, 40)], rows = all.filter(keep);
  const tools = all.length ? `<p class="pc-gtools"><label>${esc(T("PS5"))} <select data-hub-tps5><option value="">${esc(T("Toutes les PS5"))}</option>${HUB.data.map((d) => `<option ${d.who === who ? "selected" : ""} value="${esc(d.who)}">${esc(d.who)}</option>`).join("")}</select></label> <span class="pills" role="group" aria-label="${esc(T("Filtrer"))}">${[T("Tout"), T("En cours"), T("Échecs"), T("Finies")].map((l, i) => `<button data-hub-tst="${i}" class="${st === i ? "active" : ""}" aria-pressed="${st === i}">${esc(l)}</button>`).join("")}</span></p>` : "";
  clearTimeout(HUB.tskTimer);
  if (live.length) HUB.tskTimer = setTimeout(() => { if (HUB.open === "tasks" && !document.hidden && !document.querySelector(".modal")) hubOpen("tasks", true); }, 5000);
  const pill = (t) => t.state === "running" ? (t.pct >= 0 ? Math.round(t.pct) + " %" : T("en cours")) : t.state === "queued" ? T("en attente") : t.state === "paused" ? T("en pause") : t.state === "done" ? T("fini") : t.state === "cancelled" ? T("annulée") : T("échec");
  return `<p class="muted">${esc(T("en cours ou en attente : %d · toutes vos PS5", live.length))}</p>${tools}${rows.length ? `<div class="pc-list">${rows.map(({ d, t }) => {
    const kind = PC_KINDS[t.type] ? T(PC_KINDS[t.type]) : "", at = hubLive(t) ? t.created : t.finished;
    const stop = d.here && hubLive(t) && !/^(send-|uninstall-)/.test(t.id) ? `<button class="secondary small" data-hub-tstop="${esc(t.id)}" data-title="${esc(t.title || kind)}">${esc(T("Arrêter…"))}</button>` : hubLive(t) ? `<small class="muted">${esc(d.here ? T("Elle s'arrête depuis son propre écran.") : T("Elle s'arrête sur la PS5 qui la fait."))}</small>` : "";
    return `<div class="pc-row ${hubLive(t) || t.state === "failed" ? "" : "dim"}"><div><b>${esc(t.title || kind || t.type)}</b><small class="${t.state === "failed" ? "warn" : ""}">${esc([d.who, kind, at ? pcAgo(at) : "", t.state === "failed" ? t.error : ""].filter(Boolean).join(" · "))}</small>${t.state === "running" && t.pct >= 0 ? `<span class="pc-mem"><i style="width:${Math.min(100, Math.round(t.pct))}%"></i></span>` : ""}</div><div class="pc-right">${stop}<span class="pill ${t.state === "done" ? "ok" : t.state === "failed" ? "warn" : ""}">${esc(pill(t))}</span></div></div>`;
  }).join("")}</div>` : `<p class="muted">${esc(all.length ? T("Rien ici.") : T("Aucune tâche depuis 7 jours."))}</p>`}`;
}
// Santé : la dernière sauvegarde complète de cette PS5 (/status › full_at, déjà lu : aucun appel de plus), comme la télé.
function hubFullCell(d) {
  const c = (PC.consoles || []).find((x) => (d.here ? x.here : x.id === d.id)), fa = (c && c.fullAt) || 0;
  const old = fa > 0 && Date.now() / 1000 - fa > 30 * 86400;
  return `<div><dt>${esc(T("Sauvegarde complète"))}</dt><dd class="${!fa || old ? "warn" : ""}">${esc(fa ? pcAgo(fa) : T("jamais faite (Backup Center)"))}</dd></div>`;
}
// Le ventilateur d'une PS5 (/body) : la vitesse, ou pourquoi elle n'est pas lue (jamais « inconnu »), comme la télé.
function hubFan(b) {
  if (b === undefined) return T("Lecture…");
  const f = b.fan || {};
  if (!("fan" in b) && !("off" in b)) return T("non disponible");
  if (b.off) return T("lecture coupée");
  if (f.pct !== undefined) return f.pct + " %";
  return f.why === "disabled" ? T("lecture coupée (anomalie)") : T("non disponible");
}
// C34 : les disques d'une PS5 d'après /storage (déjà lu pour les cartes) : interne, USB, stockage étendu, M.2 ; un disque
// sans taille connue n'est pas montré. Moteur plus ancien : la liste de /health, en repli.
function hubDisks(d, h) {
  const c = (PC.consoles || []).find((x) => (d.here ? x.here : x.id === d.id)) || {};
  const src = Array.isArray(c.disks) && c.disks.length ? c.disks : (h.disks || []);
  return src.filter((x) => x.total > 0).map((x) => ({ name: x.kind === "internal" ? T("Interne") : x.kind === "ext" ? T("Stockage étendu") : x.kind === "m2" ? "M.2" : x.label || T("USB"), free: x.free || 0, total: x.total }));
}
// C41 : l'historique de Santé (1 h, 24 h, 7 jours) : chaleur du processeur, ventilateur, charge, mémoire libre du système ;
// les parties en bandes de fond. Lu à l'ouverture et quand la période change ; rien n'est relu en boucle.
function hubHistLoad(n, ids) {
  const r = HUB.hrange || "24h";
  HUB.hist = {};
  for (const id of ids) api(id ? `/link/peer?instance=${encodeURIComponent(id)}&what=health-${r}` : `/health/history?range=${r}`).then((j) => j, () => null).then((j) => { if (n !== HUB.serial) return; HUB.hist[id] = j || {}; if (state.tab === "center") centerDraw(); });
}
function hubSpark(pts, k, color, low) {
  const vals = pts.map((p) => p[k]).filter((v) => typeof v === "number");
  if (!vals.length) return "";
  const W = 240, H = 56, lo = low ? Math.min(...vals) : 0, hi = Math.max(...vals), n = pts.length;
  const x = (i) => (n > 1 ? (i * W) / (n - 1) : W / 2), y = (v) => H - 4 - ((v - lo) / (hi - lo || 1)) * (H - 8);
  let bands = "", run = -1;
  pts.forEach((p, i) => { if (p.game && run < 0) run = i; if ((!p.game || i === n - 1) && run >= 0) { bands += `<rect x="${x(run).toFixed(1)}" y="0" width="${Math.max(1, x(i) - x(run)).toFixed(1)}" height="${H}" fill="rgb(143 123 255 / 18%)"/>`; run = -1; } });
  const line = pts.map((p, i) => (typeof p[k] === "number" ? `${x(i).toFixed(1)},${y(p[k]).toFixed(1)}` : "")).filter(Boolean).join(" ");
  return `<svg viewBox="0 0 ${W} ${H}" preserveAspectRatio="none" class="pc-spark" aria-hidden="true">${bands}<polyline points="${line}" fill="none" stroke="${color}" stroke-width="2" vector-effect="non-scaling-stroke"/></svg>`;
}
// 1/12 : le seuil des ventilateurs de cette PS5, le même choix dans Santé et « En jeu » (C39 ; onionHEN au seuil : ses réglages).
function hubFanPick() {
  const f = HUB.fanH;
  if (!f || f.target === undefined) return "";
  if (f.onionhen) return `<label>${esc(T("Seuil des ventilateurs"))} <button class="secondary small" data-hub="onion">onionHEN ›</button></label>`;
  return `<label>${esc(T("Seuil des ventilateurs"))} <select data-hub-hfan>${[...new Set([0, 60, 65, 70, 75, 80, f.target])].sort((a, b) => a - b).map((v) => `<option value="${v}" ${v === f.target ? "selected" : ""}>${esc(v ? v + " °C" : T("Réglage d'usine"))}</option>`).join("")}</select></label>${f.feature_on ? "" : " " + hubEssaiBtn("fan_native")}`;
}
function hubHistHtml(d) {
  const j = (HUB.hist || {})[d.here ? "" : d.id];
  const ranges = [["1h", T("1 h")], ["24h", T("24 h")], ["7d", T("7 jours")]], cur = HUB.hrange || "24h";
  const head = `<div class="pc-gtools"><b class="pc-todo-h">${esc(T("HISTORIQUE"))}</b> <span class="pills">${ranges.map(([k, l]) => `<button data-hub-hrange="${k}" class="${cur === k ? "active" : ""}" aria-pressed="${cur === k}">${esc(l)}</button>`).join("")}</span>${d.here ? " " + hubFanPick() : ""}</div>`;
  if (!j) return `${head}<p class="muted">${esc(T("Lecture…"))}</p>`;
  const pts = j.points || [], last = (k) => { for (let i = pts.length - 1; i >= 0; i--) if (typeof pts[i][k] === "number") return pts[i][k]; return null; };
  const box = (label, k, color, unit, off, low) => {
    const v = last(k), svg = off ? "" : hubSpark(pts, k, color, low);
    return `<div class="pc-histbox"><small class="muted">${esc(label)}</small><b>${esc(v === null || off ? "—" : unit(v))}</b>${svg || `<small class="muted">${esc(off || T("Lecture…"))}</small>`}</div>`;
  };
  return `${head}<div class="pc-hist">
    ${box(T("Processeur"), "cpu", "#ffb454", (v) => v + " °C", j.sensors_on ? "" : T("capteurs coupés"))}
    ${box(T("Ventilateur"), "fan", "#7cc4ff", (v) => v + " %", j.fan_on ? "" : T("lecture coupée"))}
    ${box(T("Charge du processeur"), "load", "#8f7bff", (v) => v + " %", j.load_available ? "" : j.sensors_on ? T("non disponible sur cette PS5") : T("capteurs coupés"))}
    ${box(T("Mémoire libre du système"), "mem", "#3ecf8e", (v) => pcSize(v * 1048576), "", true)}
  </div><small class="muted">${esc(T("Bande violette : une partie en cours. La mémoire libre du système, pas celle du jeu."))}</small>`;
}
function hubHealthHtml() {
  const unk = T("inconnu");
  return HUB.data.map((d) => {
    const h = d.j, up = h.uptime ? (h.uptime >= 86400 ? T("%d j", Math.floor(h.uptime / 86400)) + " " + hubMin(h.uptime % 86400) : hubMin(h.uptime)) : unk;
    const num = (k, v, warn) => `<div><dt>${esc(k)}</dt><dd class="${warn ? "warn" : ""}">${esc(v)}</dd></div>`;
    const off = h.sensors === false ? T("capteurs coupés") : unk;  // capteurs coupés (fonction en essai) : on le dit, plutôt qu'« inconnu »
    const notes = (h.notes || []).map((n) => `<span class="pill warn">${esc(n.key === "hot" ? T("chaude : %s °C", n.what) : n.key === "disk" ? T("disque presque plein : %s", n.what) : T("allumée depuis %s jours", n.what))}</span>`).join(" ");
    return `<section class="pc-hubcard"><div class="pc-hubhead"><div><h3>${esc(d.who)}</h3><small>${esc((h.model || (h.sensors === false ? T("modèle : capteurs coupés") : unk)) + " · " + (h.firmware || unk))}</small><small class="muted">${esc((HUB.overlay || {})[d.here ? "" : d.id] ? pcOverlayText(HUB.overlay[d.here ? "" : d.id]) : T("Lecture…"))}</small></div><div>${notes}</div></div>
      <dl class="pc-hubnums">${num(T("Processeur"), h.cpu_temp ? h.cpu_temp + " °C" : off, h.cpu_temp >= 85)}${num(T("Puce"), h.soc_temp ? h.soc_temp + " °C" : off, h.soc_temp >= 85)}${num(T("Ventilateur"), hubFan((HUB.body || {})[d.here ? "" : d.id]))}${num(T("Allumée depuis"), up)}${hubFullCell(d)}${(() => { const ds = hubDisks(d, h); return num(T("Disques"), ds.length ? T("%d · %s libres", ds.length, pcSize(ds.reduce((a, x) => a + x.free, 0))) : T("Lecture…")); })()}</dl>
      <div class="pc-hubdisks">${hubDisks(d, h).map((x) => `<div><small>${esc(x.name)}</small><div class="pc-bar"><i class="${x.free < x.total / 10 ? "low" : ""}" style="width:${Math.round(100 * (1 - x.free / Math.max(1, x.total)))}%"></i></div><small>${esc(T("%s libres sur %s", pcSize(x.free), pcSize(x.total)))}</small></div>`).join("")}</div>
      ${h.sensors === false ? `<p class="muted">${esc(T("Capteurs en essai, désactivés."))}</p>` : ""}${d.here ? `<p>${hubEssaiBtn("sensors")} ${hubEssaiBtn("body")} <button class="secondary small" data-hub="onion">${esc(T("Ventilateurs et réglages d'onionHEN…"))}</button></p>` : ""}${d.here ? `<p><button class="secondary small" data-hub-report="json">${esc(T("Télécharger le bilan (%s)", "JSON"))}</button> <button class="secondary small" data-hub-report="csv">${esc(T("Télécharger le bilan (%s)", "CSV"))}</button></p>` : ""}${hubHistHtml(d)}</section>`;
  }).join("") + hubLedHtml();
}
// 0.6.17 (essai du propriétaire sur la PS5-01) : la LED de cette PS5. Armer demande le nom de la console et une confirmation
// (jamais en silence) ; une seule couleur ; « Remettre d'origine » réécrit l'état gardé avant l'essai.
function hubLedHtml() {
  const L = HUB.led;
  if (!L) return "";
  const st = L.disabled ? T("un essai a échoué : plus rien avant le prochain démarrage du moteur") : !L.armed ? T("cette PS5 n'est pas armée pour l'essai") : (L.color ? T("couleur d'essai posée") : T("couleur d'origine")) + " · " + T("armée pour l'essai");
  const cols = [["blue", T("Bleu")], ["white", T("Blanc")], ["amber", T("Orange")]];
  return `<section class="pc-hubcard"><div class="pc-hubhead"><div><h3>${esc(T("LED de la console"))}</h3><small>${esc(st)}</small></div></div>
    <p class="muted">${esc(T("Une seule couleur sur la LED de cette PS5, puis remise d'origine ; seulement sur la console armée par son nom."))}</p>
    <p>${hubEssaiBtn("led")} ${!L.armed ? `<button class="secondary small" data-hub-led="arm">${esc(T("Armer cette PS5 pour l'essai…"))}</button>` : cols.map(([c, n]) => `<button class="secondary small" data-hub-led="${c}">${esc(T("Essayer : %s", n))}</button>`).join(" ")} ${L.original_saved ? `<button class="small" data-hub-led="restore">${esc(T("Remettre d'origine"))}</button>` : ""} ${L.armed && !L.color ? `<button class="secondary small" data-hub-led="disarm">${esc(T("Désarmer"))}</button>` : ""}</p></section>`;
}
function hubNoticesHtml() {
  const j = HUB.json || {}, ru = j.rules || {}, hours = (k) => `<select data-hub-hour="${k}" aria-label="${esc(T("Heures calmes"))}">${Array.from({ length: 24 }, (_, i) => `<option value="${i}" ${ru[k] === i ? "selected" : ""}>${i} h</option>`).join("")}</select>`;
  const box = (k, l) => `<label class="pc-radio"><input type="checkbox" data-hub-notice="${k}" ${ru[k] ? "checked" : ""}> ${esc(l)}</label>`;
  const rows = (j.items || []).filter((x) => !HUB.graveOnly || x.grave).map((x) => `<div class="pc-row ${x.shown ? "" : "dim"} ${x.read ? "pc-read" : "pc-unread"}"><div><b>${esc(x.title)}</b><small>${esc(x.detail || "")}</small></div><div class="pc-right"><small>${esc(pcAgo(x.at))}</small>${x.read ? "" : ` <button class="secondary small" data-hub-nack="${esc(String(x.id))}">${esc(T("Marquer comme vue"))}</button>`} <button class="secondary small" data-hub-ndel="${esc(String(x.id))}" aria-label="${esc(T("%s : %s", T("Effacer cette notification"), x.title))}">${esc(T("Effacer cette notification"))}</button>${x.why ? `<span class="pill warn">${esc(x.why === "silent" ? T("tue : silencieux") : x.why === "quiet" ? T("tue : heures calmes") : T("tue : partie en cours"))}</span>` : x.grave ? `<span class="pill bad">${esc(T("alerte grave"))}</span>` : ""}</div></div>`).join("");
  const filt = `<div class="pills pc-views">${[[false, T("Toutes")], [true, T("Graves seulement")]].map(([v, l]) => `<button data-hub-grave="${v}" class="${!!HUB.graveOnly === v ? "active" : ""}">${esc(l)}</button>`).join("")}</div>`;
  return `<section class="pc-hubcard"><h3>${esc(T("Règles des notifications"))}</h3><p>${box("silent", T("Silencieux"))}</p><p>${box("quiet", T("Heures calmes"))} ${hours("from")} → ${hours("to")}</p><p>${box("in_game", T("Montrer pendant une partie"))}</p><small>${esc(T("Ce qui est tu reste dans la liste."))}</small>
    <p><button class="secondary small" data-hub-act="read" ${j.unread ? "" : "disabled"}>${esc(T("Tout marquer comme vu"))}</button> <button class="secondary small" data-hub-act="test">${esc(T("Essayer"))}</button> <button class="secondary small" data-hub-act="clear">${esc(T("Vider le journal…"))}</button></p></section>${filt}<div class="pc-list">${rows || `<p class="muted">${esc(HUB.graveOnly ? T("Aucune alerte grave.") : T("Aucune notification."))}</p>`}</div>`;
}
function hubHelpHtml() {
  const names = { engine: T("Moteur"), update: T("Mises à jour"), disk: T("Place sur les disques"), peers: T("Autres PS5"), tasks: T("Tâches"), sensors: T("Capteurs"), blocked: T("Lectures bloquées") };
  const detail = (x) => x.key === "update" && x.state === "todo" ? T("version %s à installer (onglet Mises à jour)", x.what) : x.key === "disk" && x.state === "todo" ? T("presque plein : %s. Voir Jeux › Pour faire de la place.", x.what)
    : x.key === "peers" && x.state === "todo" ? T("%s répondent : vérifiez qu'elles sont allumées et sur le même réseau", x.what) : x.key === "tasks" && x.state === "todo" ? T("échec : %s (voir Historique de la fiche)", x.what) : x.key === "sensors" && x.state !== "ok" ? T("coupés par défaut") : x.key === "tasks" ? T("aucun échec récent") : x.key === "disk" ? T("assez de place partout") : x.what;
  const rows = ((HUB.json || {}).checks || []).map((x) => `<div class="pc-row"><div><b>${esc(names[x.key] || x.key)}</b><small>${esc(detail(x))}</small></div><div class="pc-right"><span class="pill ${x.state === "ok" ? "ok" : x.state === "off" ? "" : "warn"}">${esc(x.state === "ok" ? T("bon") : x.state === "off" ? T("coupé") : T("à voir"))}</span></div></div>`).join("");
  const f = HUB.features || {}, feats = HUB_ESSAIS().map((x) => `<label class="pc-radio"><input type="checkbox" data-hub-feature="${esc(x.key)}" ${f[x.key] ? "checked" : ""}> <span><b>${esc(x.name)}</b><br><small class="muted">${esc(x.use + " · " + x.where)}</small></span></label>`).join("");
  const q = (HUB.qr || {}).qr || [], cells = q.map((r, y) => [...r].map((c, x) => (c === "1" ? `<rect x="${x + 2}" y="${y + 2}" width="1" height="1"/>` : "")).join("")).join("");
  const qr = q.length ? `<section class="pc-hubcard"><h3>${esc(T("Sur votre téléphone"))}</h3><svg class="pc-qr" viewBox="0 0 ${q.length + 4} ${q.length + 4}" role="img" aria-label="${esc(HUB.qr.url)}"><rect width="100%" height="100%" fill="#fff"/><g fill="#0a0818">${cells}</g></svg><p><a href="${esc(HUB.qr.url)}">${esc(HUB.qr.url)}</a></p></section>` : "";
  return `<div class="pc-remote"><div class="pc-list">${rows}</div><div>${qr}<section class="pc-hubcard"><h3>${esc(T("Fonctions en essai"))}</h3><small class="muted">${esc(T("%d activées sur %d · chacune aussi à côté de sa fonction", HUB_ESSAIS().filter((x) => (HUB.features || {})[x.key]).length, HUB_ESSAIS().length))}</small>${feats}</section>
    <section class="pc-hubcard"><h3>${esc(T("Rapport à joindre à un message"))}</h3><p class="muted">${esc(T("Un zip : versions, vérifications, tâches et journal. Noms, adresses et identifiants sont masqués ; relisez-le avant de l'envoyer."))}</p><p><button class="secondary" data-hub-zip>${esc(T("Télécharger le rapport (zip)"))}</button></p></section></div></div>`;
}
function hubOrganizeHtml() {
  const G = PC.games || [], big = (g) => Math.max(0, ...g.where.map((w) => w.bytes));
  const boxes = [[T("Les plus joués"), G.filter((g) => g.played > 0).sort((a, b) => b.played - a.played)], [T("Pas de temps relevé"), G.filter((g) => !(g.played > 0))], [T("Sur plusieurs PS5"), G.filter((g) => g.where.length >= 2)], [T("Les plus gros"), [...G].sort((a, b) => big(b) - big(a))], [T("A à Z"), G]];
  return `<p class="muted">${esc(T("aperçu seulement : rien n'est changé sur l'accueil de la PS5"))}</p><div class="pc-hubgrid pc-org">${boxes.map(([n, l]) => `<section class="pc-hubcard"><h3>${esc(n)} <small>${l.length}</small></h3><div class="pc-hubgames">${l.slice(0, 6).map((g) => `<div>${pcCover(g.tid, g.title, "", 128)}<small>${esc(g.title)}</small></div>`).join("")}</div></section>`).join("")}</div><p class="muted">${esc(T("Écrire ces dossiers sur l'accueil attend une étude : le format n'est pas assez connu pour y toucher."))}</p>`;
}
// ---- Palette (Ctrl+K) : écrans, onglets, jeux et consoles déjà lus ; aucun appel.
function palItems(q) {
  const fold = (s) => String(s || "").normalize("NFD").replace(/[\u0300-\u036f]/g, "").toLowerCase(), f = fold(q), out = [];
  const add = (title, line, fn) => { if (!f || fold(title).includes(f)) out.push({ title, line, fn }); };
  const go = (view) => () => { HUB.open = ""; HUB.view = ""; PC.view = view; PC.sheet = null; PC.dep = null; PC.sess = null; PC.rp = null; centerView(); };
  for (const [k, l] of Object.entries(hubNames())) add(l, T("écran"), () => hubOpen(k));
  for (const [k, l] of [["consoles", T("Consoles")], ["games", T("Jeux")], ["shop", T("Boutique")], ["updates", T("Mises à jour")], ["processes", T("Processus")], ["friends", T("Amis")]]) add(l, T("onglet"), go(k));
  add(T("Paramètres"), T("écran"), () => { HUB.open = ""; const b = document.querySelector("#pc-gear"); if (b) b.click(); });
  add(T("Installer un jeu"), T("écran"), () => { HUB.open = ""; PC.sheet = null; pcDeployOpen(); });
  // Les écrans de la fiche de cette PS5, et la vue « Jamais joués » de Jeux.
  const me = (PC.consoles || []).find((c) => c.here), mine = me ? pcName(me) : T("Cette PS5");
  const sheet = (what) => async () => { HUB.open = ""; PC.view = "consoles"; PC.sheet = ""; centerDraw(); await pcAct(what, ""); };
  add(T("Quand… alors…"), mine, sheet("rules"));
  add(T("Jouer à distance"), mine, sheet("remote"));
  add(T("Historique"), mine, sheet("history"));
  add(T("Jamais joués"), T("Jeux"), () => { HUB.open = ""; PC.gview = 4; go("games")(); });
  add(T("À sauvegarder"), T("Jeux"), () => { HUB.open = ""; PC.gview = 5; go("games")(); });
  for (const c of PC.consoles || []) add(pcName(c), T("console"), () => { go("consoles")(); PC.sheet = c.here ? "" : c.id; centerDraw(); });
  if (f) for (const g of PC.games || []) { if (out.length > 40) break; if (fold(g.title).includes(f) || fold(g.tid).includes(f)) out.push({ title: g.title, line: T("jeu"), fn: () => { PC.gq = g.title; PC.gview = 0; go("games")(); } }); }
  return out.slice(0, 40);
}
function palOpen() {
  if (document.querySelector(".pc-pal") || !$("#view")) return;
  const before = document.activeElement, box = document.createElement("div");
  box.className = "pc-pal"; box.setAttribute("role", "dialog"); box.setAttribute("aria-modal", "true"); box.setAttribute("aria-label", T("Rechercher partout"));
  box.innerHTML = `<div class="pc-palbox"><input type="search" id="pc-pal-q" placeholder="${esc(T("écrans, jeux, consoles"))}" aria-label="${esc(T("Rechercher partout"))}" autocomplete="off"><div id="pc-pal-list" role="listbox"></div></div>`;
  document.body.appendChild(box);
  const input = box.querySelector("input"), list = box.querySelector("#pc-pal-list");
  let items = [], at = 0;
  const close = () => { box.remove(); if (before && before.focus) before.focus({ preventScroll: true }); };
  const draw = () => {
    list.innerHTML = items.map((x, i) => `<button role="option" aria-selected="${i === at}" class="${i === at ? "on" : ""}" data-i="${i}"><b>${esc(x.title)}</b><small>${esc(x.line)}</small></button>`).join("") || `<p class="muted">${esc(T("Rien trouvé."))}</p>`;
    list.querySelectorAll("button").forEach((b) => b.onclick = () => run(Number(b.dataset.i)));
    const on = list.querySelector(".on"); if (on) on.scrollIntoView({ block: "nearest" });
  };
  const run = (i) => { const x = items[i]; if (!x) return; close(); x.fn(); };
  const search = () => { items = palItems(input.value); at = 0; draw(); };
  input.oninput = search;
  box.onclick = (e) => { if (e.target === box) close(); };
  box.onkeydown = (e) => {
    if (e.key === "Escape") close();
    else if (e.key === "ArrowDown") { at = Math.min(items.length - 1, at + 1); draw(); }
    else if (e.key === "ArrowUp") { at = Math.max(0, at - 1); draw(); }
    else if (e.key === "Enter") run(at);
    else { e.stopPropagation(); return; }
    e.preventDefault(); e.stopPropagation();
  };
  search(); input.focus();
}
document.addEventListener("keydown", (e) => {
  if ((e.ctrlKey || e.metaKey) && !e.shiftKey && !e.altKey && e.key.toLowerCase() === "k" && state.tab === "center" && !document.querySelector(".modal")) { e.preventDefault(); palOpen(); }
});
// ---- 0.6 « Souvenirs » : le bilan de la maison (mois ou année), comme à la télé. Lu à l'ouverture et à chaque période.
const RCP = { year: false, offset: 0 };
const rcpMonths = () => [T("janvier"), T("février"), T("mars"), T("avril"), T("mai"), T("juin"), T("juillet"), T("août"), T("septembre"), T("octobre"), T("novembre"), T("décembre")];
function rcpAt() {
  const d = new Date();
  if (RCP.year) return String(d.getFullYear() + RCP.offset);
  const i = d.getFullYear() * 12 + d.getMonth() + RCP.offset;
  return `${Math.floor(i / 12)}-${String(i % 12 + 1).padStart(2, "0")}`;
}
const rcpLabel = () => { const a = rcpAt(); return RCP.year ? a : `${rcpMonths()[Number(a.slice(5)) - 1]} ${a.slice(0, 4)}`; };
async function hubRecap(n) {
  const what = RCP.year ? "year" : "month";
  if (RCP.offset === 0) api("/session/recap").then((x) => { HUB.sess = x; if (n === HUB.serial && state.tab === "center") centerDraw(); }).catch(() => { HUB.sess = null; });  // 0.6.12 : bilan de fin de session
  const here = await hubGet(`/recap?period=${what}&at=${rcpAt()}`);
  if (n !== HUB.serial) return;
  if (here.waits) { HUB.waits = true; HUB.loading = false; centerDraw(); return; }
  const got = [here.j];
  HUB.rcpAbsent = [];
  // 3.2.62 (« plus rapide ») : cette PS5 tout de suite ; mes autres PS5 allumées s'ajoutent au fil de leurs réponses (comme
  // la télé), 6 s au plus chacune ; une absente est dite à la fin.
  const show = () => { if (n === HUB.serial) { HUB.recap = rcpMerge(got); HUB.loading = false; if (state.tab === "center") centerDraw(); } };
  show();
  if (RCP.offset === 0) {  // la période en cours : aussi mes autres PS5 allumées (PC.consoles : mes PS5 seulement)
    const peers = (PC.consoles || []).filter((x) => !x.here && x.online);
    const late = () => new Promise((r) => setTimeout(() => r(null), 6000));
    await Promise.all(peers.map((c) => Promise.race([api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=${RCP.year ? "recap-year" : "recap"}`).catch(() => null), late()])
      .then((j) => { if (j && typeof j === "object") { got.push(j); show(); } else HUB.rcpAbsent.push(pcName(c)); })));
    if (HUB.rcpAbsent.length) show();
  }
}
function rcpMerge(got) {  // les bilans de chaque PS5 réunis : temps additionnés, joueurs et jeux réunis
  const out = { minutes: 0, sessions: 0, players: {}, games: {}, names: {}, record: {}, trophies: 0, platinum: [], shots: (got[0] || {}).shots || [], complete: true, consoles: got.length };
  for (const r of got) {
    out.minutes += r.minutes || 0; out.sessions += r.sessions || 0; out.complete = out.complete && r.complete !== false;
    for (const p of r.players || []) {
      const k = p.name || p.user, x = out.players[k] || (out.players[k] = { name: k, minutes: 0, top: "", topm: 0 });
      x.minutes += p.minutes || 0;
      if (p.top && p.top.minutes > x.topm) { x.top = p.top.name || T("Jeu %s", p.top.title_id); x.topm = p.top.minutes; }
    }
    for (const g of r.games || []) { out.games[g.title_id] = (out.games[g.title_id] || 0) + g.minutes; if (g.name) out.names[g.title_id] = g.name; }
    if ((r.record || {}).minutes > (out.record.minutes || 0)) out.record = r.record;
    out.trophies += (r.trophies || {}).count || 0;
    out.platinum.push(...((r.trophies || {}).platinum || []));
  }
  out.gamesCount = Object.keys(out.games).length;
  out.top = Object.entries(out.games).sort((a, b) => b[1] - a[1]).slice(0, 5).map(([t, m]) => ({ name: out.names[t] || T("Jeu %s", t), minutes: m }));
  out.players = Object.values(out.players).sort((a, b) => b.minutes - a.minutes);
  return out;
}
function hubRecapHtml() {
  const R = HUB.recap || {};
  const nav = `<p class="pc-rcp-nav"><button class="secondary small" data-rcp="-1" aria-label="${esc(T("Période"))} −">‹</button> <b>${esc(rcpLabel())}</b> <button class="secondary small" data-rcp="1" ${RCP.offset >= 0 ? "disabled" : ""} aria-label="${esc(T("Période"))} +">›</button> <button class="secondary small" data-rcp-year>${esc(RCP.year ? T("Voir le mois") : T("Voir l'année"))}</button>${R.consoles > 1 ? ` <small class="muted">${esc(T("%d PS5", R.consoles))}</small>` : ""}${R.complete === false ? ` <small class="muted">${esc(T("depuis le début du suivi"))}</small>` : ""}${(HUB.rcpAbsent || []).length ? ` <small class="pc-warn">${esc(T("absente : %s", HUB.rcpAbsent.join(", ")))}</small>` : ""}</p>`;
  const S = RCP.offset === 0 && HUB.sess && HUB.sess.game && !HUB.sess.none ? HUB.sess : null;  // 0.6.12 : la dernière session finie ici
  const sessHtml = S ? `<p class="pc-line">${esc([T("Dernière session : %s, %s", S.game, pcMin(S.minutes || 0)), S.trophies_count > 0 ? T("%d trophée(s)", S.trophies_count) : "", S.platinum ? T("platine") : ""].filter(Boolean).join(" · "))}</p>` : "";
  if (!R.minutes) return nav + sessHtml + `<p class="muted">${esc(T("Aucune partie pendant cette période."))}</p>`;
  const big = [[T("Temps de jeu"), pcMin(R.minutes)], [T("Parties"), String(R.sessions)], [T("Jeux différents"), String(R.gamesCount)]].map(([l, v]) => `<div class="pc-rcp-big"><small>${esc(l)}</small><b>${esc(v)}</b></div>`).join("");
  const players = R.players.map((p) => `<div class="pc-row"><div><b>${esc(p.name)}</b>${p.top ? `<small>${esc(T("le plus joué : %s", p.top))}</small>` : ""}</div><div class="pc-right">${esc(pcMin(p.minutes))}</div></div>`).join("");
  const games = R.top.map((g, i) => `<div class="pc-row"><div><b>${i + 1}. ${esc(g.name)}</b></div><div class="pc-right">${esc(pcMin(g.minutes))}</div></div>`).join("");
  const d = (R.record || {}).day || "";
  const facts = [d.length === 10 ? T("Soirée record : le %d %s, %s", Number(d.slice(8)), rcpMonths()[Number(d.slice(5, 7)) - 1], pcMin(R.record.minutes)) : "", R.trophies ? T("%d trophées gagnés", R.trophies) : "",
    ...R.platinum.map((x) => T("Platine : %s (%s)", x.game, x.player))].filter(Boolean).map((x) => `<li>${esc(x)}</li>`).join("");
  const shots = (R.shots || []).map((x) => `<img loading="lazy" decoding="async" alt="${esc(x.game || "")}" src="${esc(hubUrl(`/gallery/thumb?size=240&id=${encodeURIComponent(x.id)}`))}" onerror="this.remove()">`).join("");
  return `${nav}${sessHtml}<div class="pc-rcp-bigs">${big}</div><div class="pc-remote"><div><h3 class="pc-todo-h">${esc(T("LES JOUEURS"))}</h3><div class="pc-list">${players}</div></div><div><h3 class="pc-todo-h">${esc(T("LES PLUS JOUÉS"))}</h3><div class="pc-list">${games}</div></div></div>${facts ? `<ul class="pc-rcp-facts">${facts}</ul>` : ""}${shots ? `<div class="pc-rcp-shots">${shots}</div>` : ""}`;
}
// ---- 0.6 « Souvenirs » : la frise des moments forts, toutes mes PS5 réunies (6 s au plus chacune), lue à l'ouverture.
async function hubMoments(n) {
  const here = await hubGet("/moments?limit=60");
  if (n !== HUB.serial) return;
  if (here.waits) { HUB.waits = true; HUB.loading = false; centerDraw(); return; }
  const peers = (PC.consoles || []).filter((x) => !x.here && x.online);  // PC.consoles : mes PS5 seulement
  const late = () => new Promise((r) => setTimeout(() => r(null), 6000));
  const res = await Promise.all(peers.map((c) => Promise.race([api(`/link/peer?instance=${encodeURIComponent(c.id)}&what=moments`).catch(() => null), late()])));
  if (n !== HUB.serial) return;
  const all = [...(Array.isArray(here.j) ? here.j : [])];
  res.forEach((j, i) => { if (Array.isArray(j)) all.push(...j.map((e) => ({ ...e, console: pcName(peers[i]) }))); });
  HUB.moments = all.sort((a, b) => b.at - a.at).slice(0, 100);
  HUB.loading = false;
  if (state.tab === "center") centerDraw();
}
function momentText(e) {
  const who = e.name || T("Un joueur"), game = e.game || T("Jeu %s", e.title_id);
  if (e.kind === "new_game") return T("%s découvre %s", who, game);
  if (e.kind === "hours") return T("%s : %d heures sur %s", who, e.value, game);
  if (e.kind === "platinum") return T("%s : platine sur %s", who, game);
  return T("%s a joué %s à %s", who, pcMin(e.value), game) + (e.trophies ? " · " + T("%d trophées", e.trophies) : "");
}
function hubMomentsHtml() {
  const list = HUB.moments || [];
  if (!list.length) return `<p class="muted">${esc(T("Aucun moment fort pour l'instant : jouez, ils arrivent."))}</p>`;
  let last = "", out = "";
  for (const e of list) {
    const d = new Date(e.at * 1000), day = `${d.getDate()} ${rcpMonths()[d.getMonth()]} ${d.getFullYear()}`;
    if (day !== last) { out += `<h3 class="pc-todo-h">${esc(day)}</h3>`; last = day; }
    out += `<div class="pc-row pc-mom ${esc(e.kind)}"><div><b>${esc(momentText(e))}</b></div>${e.console ? `<div class="pc-right"><small>${esc(e.console)}</small></div>` : ""}</div>`;
  }
  return `<p class="muted">${esc(T("toutes vos PS5, les plus récents d'abord"))}</p><div class="pc-list">${out}</div>`;
}
// ---- Les Switch de la maison : envoyer un .nro vérifié (une Switch par confirmation), associer Akira à une PS5. Lu à
// l'ouverture (la liste sans réseau, puis Akira sur chaque Switch : quelques secondes) ; suivi des envois toutes les 2 s.
const SW_WHY = () => ({ akira: T("jouer à la PS5 depuis la Switch"), ftpd: T("le serveur FTP de la Switch") });
async function swLoad(n) {
  const r = await hubGet("/switch");
  if (n !== HUB.serial) return;
  if (r.waits) { HUB.waits = true; HUB.loading = false; centerDraw(); return; }
  HUB.sw = r.j; HUB.swJobs = await api("/switch/jobs").catch(() => []); HUB.swPlan = null;
  HUB.swSetup = await api("/switch/setup").catch(() => null);
  if (HUB.swSetup && HUB.swSetup.state === "running") swSetupPoll();
  HUB.loading = false;
  if (state.tab === "center") centerDraw();
  const p = await post("/switch/plan", { app: "akira" }).catch((e) => ({ error: e.message }));
  if (n !== HUB.serial) return;
  HUB.swPlan = p;
  if (state.tab === "center" && HUB.open === "switch") centerDraw();
}
const swLive = (j) => ["queued", "download", "send", "verify"].includes(j.state);
function swJobText(j) {
  const pct = j.total ? Math.floor(100 * (j.done || 0) / j.total) : 0;
  if (j.state === "queued") return T("en attente");
  if (j.state === "download") return T("téléchargement de la version publiée…");
  if (j.state === "send") return T("envoi : %s", pct + " %");
  if (j.state === "verify") return T("vérification (relecture complète)…");
  if (j.state === "done") return j.from ? T("mise à jour faite : %s → %s", j.from, j.version || "") : T("installée : %s", j.version || "");
  if (j.state === "uptodate") return T("déjà à jour");
  return T("échec : %s", j.error || "");
}
function hubSwitchHtml() {
  const sw = (HUB.sw && HUB.sw.switches) || [], plan = HUB.swPlan, rows = (plan && plan.switches) || [];
  if (!sw.length) return `<p class="muted">${esc(T("Aucune Switch enregistrée : ajoutez-la dans Backup Center › Appareils › Switch (adresse et port FTP de la Switch)."))}</p>`;
  const cards = sw.map((x) => {
    const r = rows.find((y) => y.id === x.id);
    const akira = !plan ? T("Lecture…") : plan.error ? plan.error : !r ? "" : !r.online ? r.error : r.present ? (r.uptodate ? T("Akira %s (à jour)", r.current || "?") : T("Akira %s · publiée : %s", r.current || "?", plan.version)) : T("Akira absente · publiée : %s", plan.version);
    const warn = r && !r.online && r.code === "anonymous_refused";
    const cfg = T("%s, port %d", x.host, x.port || 0) + " · " + String(x.proto || "ftp").toUpperCase() + " · " + (x.anonymous ? T("connexion anonyme") : T("identifiant : %s", x.user || "")) + (x.root && x.root !== "/" ? " · " + x.root : "");
    return `<section class="pc-hubcard"><h3>${esc(x.name)} <small>${esc(x.host)}</small>${x.anonymous ? ` <span class="pill warn">${esc(T("FTP anonyme"))}</span>` : ""}</h3>
      <p class="${warn ? "pc-warn" : "muted"}">${esc(akira)}</p>
      ${x.anonymous ? `<p class="muted"><small>${esc(T("FTP anonyme : sur le réseau de la maison, n'importe qui peut aussi écrire sur cette Switch. Réglez un identifiant sur la Switch si son serveur FTP le permet."))}</small></p>` : ""}
      <p class="muted"><small>${esc(cfg)}</small> <a class="secondary small" href="${esc(`http://${location.hostname}:52370/#devices`)}" target="_blank" rel="noopener" title="${esc(T("Pour changer son adresse, son port ou son identifiant : Backup Center › Appareils › Switch (ou la page web de Backup Center, onglet Appareils)."))}">${esc(T("Régler dans Backup Center"))}</a></p>
      <p><button class="primary small" data-sw-setup="${esc(x.id)}">${esc(T("Configurer pour jouer à distance"))}</button> <button class="secondary small" data-sw-deploy="${esc(x.id)}">${esc(T("Déployer sur cette Switch…"))}</button></p></section>`;
  }).join("");
  const jobs = (HUB.swJobs || []).slice(0, 10).map((j) => `<div class="pc-row"><div><b>${esc(j.name + " → " + j.switch_name)}</b><small>${esc(swJobText(j))}</small></div><div class="pc-right"><small>${esc(pcAgo(j.at))}</small></div></div>`).join("");
  clearTimeout(HUB.swTimer);
  if ((HUB.swJobs || []).some(swLive)) HUB.swTimer = setTimeout(async () => { if (HUB.open !== "switch" || document.hidden) return; HUB.swJobs = await api("/switch/jobs").catch(() => HUB.swJobs); if (HUB.open === "switch" && !document.querySelector(".modal")) centerDraw(); }, 2000);
  return `${swSetupHtml()}<p class="muted">${esc(T("Par le FTP de chaque Switch ; seulement dans /switch/. Rien n'est envoyé sans votre confirmation, Switch par Switch."))}</p><div class="pc-hubgrid">${cards}</div>${jobs ? `<h3 class="pc-todo-h">${esc(T("ENVOIS"))}</h3><div class="pc-list">${jobs}</div>` : ""}`;
}
async function swDeploy(id) {
  const x = ((HUB.sw && HUB.sw.switches) || []).find((y) => y.id === id), apps = (HUB.sw && HUB.sw.apps) || [];
  if (!x) return;
  const app = await pcChoose(T("Déployer sur %s…", x.name), `<p class="muted">${esc(T("La dernière version publiée sur GitHub, vérifiée avant d'être mise en place."))}</p>${apps.map((a) => `<p><b>${esc(a.name)}</b> · ${esc(SW_WHY()[a.id] || "")} <small class="muted">${esc(a.license)}</small></p>`).join("")}`, [...apps.map((a) => [a.id, T("Déployer %s…", a.name)]), ["no", T("Annuler")]], "no", "no");
  if (!apps.some((a) => a.id === app)) return;
  let p;
  try { p = await post("/switch/plan", { app }); } catch (e) { toast(e.message); return; }
  const r = (p.switches || []).find((y) => y.id === id) || {}, name = p.name || app;
  if (!r.online) { await ask(T("Switch injoignable"), `<p>${esc(r.error || "")}</p>`, T("Fermer"), ""); return; }
  const what = r.uptodate ? T("%s est déjà à jour (%s).", name, r.current) : r.present ? T("Remplace %s par %s.", r.current || "?", p.version) : T("Installe %s %s dans %s.", name, p.version, r.path);
  const html = `<p>${esc(what)}</p><p class="muted">${esc(p.sha256_published ? T("Empreinte publiée vérifiée avant l'envoi.") : T("Empreinte non publiée : le fichier est vérifié par relecture complète sur la Switch."))}</p>
    <p class="muted">${esc(T("Fermez l'appli sur la Switch (revenez au menu) pendant l'envoi. L'ancienne version est gardée en .bak sur la Switch ; en cas d'échec, elle reste en place."))}</p>`;
  const v = await pcChoose(T("Envoyer %s sur %s ?", name, x.name), html, [["go", r.uptodate ? T("Vérifier quand même") : T("Envoyer")], ["no", T("Annuler")]], "no", "no");
  if (v !== "go") return;
  try { await post("/switch/deploy", { app, switch: id, confirm: true }); toast(T("Envoi lancé : suivez-le ici")); } catch (e) { toast(e.message); return; }
  HUB.swJobs = await api("/switch/jobs").catch(() => HUB.swJobs);
  centerDraw();
}
// « Configurer pour jouer à distance » : tout d'un trait ; l'avancement se lit chaque seconde pendant qu'il tourne.
const SW_STEPS = (x) => ({ akira: T("Installer ou mettre à jour Akira"), ftpd: T("Mettre à jour ftpd (s'il est là)"), config: T("Lire les réglages d'Akira"), ps5: T("Associer à %s", x.name), write: T("Écrire akira.toml (copie gardée avant)"), verify: T("Vérifier") })[x.step] || x.step;
function swWhy(w) {
  return ({ refused: T("la PS5 a refusé le code PIN"), no_answer: T("la PS5 n'a pas ouvert l'association"), arsenal: T("Elf-Arsenal n'a pas donné de code"), changed: T("akira.toml a changé pendant la configuration (Akira ouverte ?) : fermez Akira et recommencez"),
    switch: T("la Switch ne répond plus"), backup: T("copie avant impossible : rien n'est remplacé"), write: T("écriture impossible : akira.toml est resté tel quel"), verify: T("relecture différente"), entry: T("entrée d'Akira impossible à compléter"), bad_response: T("réponse inattendue de la PS5") })[w] || w;
}
function swStepState(x) {
  const known = { pending: "", running: T("en cours…"), done: T("fait"), uptodate: T("déjà à jour"), skipped: T("sans objet"), created: T("à créer"), paired: T("associée (compte %s)", x.why), no_pin: T("code PIN à donner (Elf-Arsenal absent)") };
  return x.state in known ? known[x.state] : T("échec : %s", swWhy(x.why));
}
function swSetupHtml() {
  const st = HUB.swSetup;
  if (!st || !st.steps) return "";
  const end = { ready: T("Prête à jouer : ouvrez Akira sur la Switch."), partial: T("Prête pour une partie des PS5 : voyez les étapes."), needs_pin: T("Il manque des codes PIN : donnez-les ci-dessous."), failed: T("Configuration arrêtée : rien n'a été remplacé sans copie avant.") }[st.state] || T("Configuration en cours…");
  const rows = st.steps.map((x) => `<div class="pc-row"><div><b>${esc(SW_STEPS(x))}</b><small class="${x.state === "failed" ? "pc-warn" : ""}">${esc(swStepState(x))}</small></div></div>`).join("");
  const need = st.steps.filter((x) => x.step === "ps5" && (x.state === "no_pin" || (st.state !== "running" && x.state === "failed")));
  const pins = st.state !== "running" && need.length ? `<p class="muted">${esc(T("Sur chaque PS5 : Paramètres › Système › Lecture à distance › Associer un appareil, puis le code affiché."))}</p>${need.map((x) => `<p><label>${esc(x.name)} <input data-sw-pin="${esc(x.instance)}" inputmode="numeric" autocomplete="off" maxlength="9" placeholder="${esc(T("Code PIN de %s (8 chiffres)", x.name))}"></label></p>`).join("")}<p><button class="primary small" data-sw-pins="${esc(st.switch)}">${esc(T("Continuer avec ces codes"))}</button></p>` : "";
  return `<section class="pc-hubcard"><h3>${esc(T("Configurer %s pour jouer à distance", st.switch_name || ""))}</h3><p class="${st.state === "failed" ? "pc-warn" : st.state === "ready" ? "" : "muted"}"><b>${esc(end)}</b></p><div class="pc-list">${rows}</div>${pins}</section>`;
}
async function swSetupPoll() {
  clearTimeout(HUB.swSetupTimer);
  const st = await api("/switch/setup").catch(() => null);
  if (st) HUB.swSetup = st;
  if (HUB.open !== "switch") return;
  if (st && st.state === "running") HUB.swSetupTimer = setTimeout(swSetupPoll, 1000);
  else HUB.swJobs = await api("/switch/jobs").catch(() => HUB.swJobs);
  if (!document.querySelector(".modal")) centerDraw();
}
async function swSetup(id, pins) {
  const x = ((HUB.sw && HUB.sw.switches) || []).find((y) => y.id === id);
  if (!x) return;
  if (!pins) {
    const html = `<p>${esc(T("D'un trait : Akira installée ou mise à jour, ses réglages créés ou complétés, puis une association avec chacune de vos PS5 allumées (code PIN pris dans Elf-Arsenal quand il est là), et une vérification."))}</p>
      <p class="muted">${esc(T("Fermez Akira sur la Switch. akira.toml est copié avant d'être remplacé ; les clés ne sont jamais montrées."))}</p>`;
    if ((await pcChoose(T("Configurer %s pour jouer à distance ?", x.name), html, [["go", T("Configurer")], ["no", T("Annuler")]], "no", "no")) !== "go") return;
  }
  try { HUB.swSetup = await post("/switch/setup", { switch: id, ...(pins ? { pins } : {}) }); } catch (e) { await ask(T("Configuration impossible"), `<p>${esc(e.message)}</p>`, T("Fermer"), ""); return; }
  centerDraw(); window.scrollTo(0, 0);
  swSetupPoll();
}
function hubHtml() {
  const name = HUB.open === "recap" ? T("Bilan de la maison") : HUB.open === "moments" ? T("Moments forts") : hubNames()[HUB.open], sub = HUB.open === "gallery" && HUB.info.total !== undefined ? T("photos : %d · clips : %d", HUB.info.photos, HUB.info.videos) + " · " + pcSize(HUB.info.bytes) : HUB.open === "health" ? T("lu à l'ouverture ; rien n'est changé") : HUB.open === "onion" ? T("prise en compte au prochain lancement d'onionHEN") : HUB.open === "ingame" ? T("relu toutes les 5 s ; rien n'est dessiné dans le jeu") : HUB.open === "switch" ? T("par le FTP de chaque Switch ; seulement dans /switch/") : "";
  const head = `<p><button class="secondary small" data-hub-back>‹ ${esc(T("Retour"))}</button> <button class="secondary small" data-hub="${HUB.open}">${esc(T("Actualiser"))}</button></p><h2 class="pc-h">${esc(name)} <small>${esc(HUB.loading && !HUB.data.length && !HUB.items.length ? T("Lecture…") : sub)}</small></h2>`;
  if (HUB.waits) return `${head}<p class="muted">${esc(T("Attend le moteur"))}</p>`;
  if (HUB.error) return `${head}<p class="pc-warn">${esc(HUB.error)}</p>`;
  if (HUB.loading && HUB.open !== "gallery") return head;
  return head + (HUB.open === "switch" ? hubSwitchHtml() : HUB.open === "moments" ? hubMomentsHtml() : HUB.open === "recap" ? hubRecapHtml() : HUB.open === "players" ? hubPlayersHtml() : HUB.open === "gallery" ? hubGalleryHtml() + hubViewer() : HUB.open === "trophies" ? hubTrophiesHtml() : HUB.open === "notices" ? hubNoticesHtml() : HUB.open === "help" ? hubHelpHtml() : HUB.open === "organize" ? hubOrganizeHtml() : HUB.open === "night" ? hubNightHtml() : HUB.open === "onion" ? hubOnionHtml() : HUB.open === "ingame" ? hubIngameHtml() : HUB.open === "tasks" ? hubTasksHtml() : hubHealthHtml());
}

// ---- C18 : la Soirée jeu (comme la télé : choisir un jeu, préparer, lancer partout, récap) ----
const NIGHT = { tid: "", game: "", off: new Set(), prep: null };
function nightLine(c) {  // ce qui est dit sous une PS5, et si elle peut lancer
  if (!c.online) return [T("En repos ou éteinte : allumez-la (pas de réveil à distance pour l'instant)"), false];
  if (c.error) return [c.error, false];
  if (!c.installed) {
    let t = T("Pas installé : Jeux › Mettre aussi sur… (%s, %s libres)", pcSize(c.size || 0), c.free >= 0 ? pcSize(c.free) : "?");
    if (c.free >= 0 && (c.size || 0) > c.free) t += " · " + T("pas assez de place");
    return [t, false];
  }
  if (c.running === NIGHT.tid) return [T("Le jeu est déjà ouvert"), false];
  if (c.running) return [T("Un jeu est ouvert : fermez-le d'abord"), false];
  if (c.copying) return [c.busy_what ? T("%s est en cours pour ce jeu", T(c.busy_what)) : T("Une copie est en cours"), false];  // 29/11 : une tâche de CE jeu seulement
  if (!c.launch_on) return [T("Lancer est en essai, désactivé sur cette PS5"), false];
  let t = c.version ? T("Prête · version %s", c.version) : T("Prête");
  if (c.update_newer) t += " · " + T("mise à jour %s dans la bibliothèque : à installer d'abord", c.lib_update);
  return [t, true];
}
const nightIds = () => ((NIGHT.prep || {}).consoles || []).filter((c) => nightLine(c)[1] && !NIGHT.off.has(c.instance)).map((c) => c.instance);
function hubNightHtml() {
  const j = HUB.json || {}, act = j.active;
  if (act) {
    const rows = (act.per_console || []).map((c) => `<div class="pc-card"><div class="pc-body"><div class="pc-name">${esc(c.name)}</div><div class="pc-line ${c.unread ? "pc-warn" : ""}">${esc(c.unread ? T("pas lue") : pcMin(Math.floor((c.seconds || 0) / 60)))}</div></div></div>`).join("");
    const pl = (act.per_player || []).map((p) => `<li>${esc(p.name || T("Joueur inconnu"))} · ${esc(pcMin(Math.floor((p.seconds || 0) / 60)))}</li>`).join("");
    return `<p class="muted">${esc(T("%s · commencée il y a %s", act.name || act.title_id, pcMin(Math.floor((Date.now() / 1000 - act.at) / 60))))}</p>
      <h3>${esc(T("PAR PS5"))}</h3><div class="pc-grid">${rows}</div>
      <h3>${esc(T("PAR JOUEUR"))}</h3>${pl ? `<ul>${pl}</ul>` : `<p class="muted">${esc(T("Les parties apparaissent ici dès qu'elles sont relevées (une fois par minute)."))}</p>`}
      <p><button data-night-end>${esc(T("Terminer la soirée…"))}</button></p>`;
  }
  if (!NIGHT.tid) {
    const games = (PC.games || []).filter((g) => !g.app && g.tid && g.where.length).sort((a, b) => b.where.length - a.where.length || String(a.title).localeCompare(String(b.title)));
    const past = (j.past || []).map((p) => `<li>${esc(p.name || p.title_id)} · ${esc(pcAgo(p.at))} · ${esc(pcMin(Math.floor((p.seconds || 0) / 60)))}</li>`).join("");
    return `<p class="muted">${esc(T("Choisissez le jeu de la soirée"))}</p>
      <div class="pc-grid">${games.map((g) => `<button class="pc-card pc-click" data-night-game="${esc(g.tid)}" data-game="${esc(g.title)}">${pcOpt("center_covers", true) !== false ? pcCover(g.tid, g.title, "game_ps5", 64) : ""}<div class="pc-body"><div class="pc-name">${esc(g.title)}</div><div class="pc-line">${esc(T("%s · sur %d PS5", g.tid, g.where.length))}</div></div></button>`).join("") || `<p class="muted">${esc(T("Aucun jeu connu sur vos PS5."))}</p>`}</div>
      <h3>${esc(T("SOIRÉES PASSÉES"))}</h3>${past ? `<ul>${past}</ul>` : `<p class="muted">${esc(T("Aucune soirée pour l'instant."))}</p>`}`;
  }
  const p = NIGHT.prep || {}, cs = p.consoles || [], n = nightIds().length;
  const rows = cs.map((c) => {
    const [line, ready] = nightLine(c);
    return `<label class="pc-card ${ready ? "" : "pc-dim"}"><input type="checkbox" data-night-toggle="${esc(c.instance)}" ${ready && !NIGHT.off.has(c.instance) ? "checked" : ""} ${ready ? "" : "disabled"}><div class="pc-body"><div class="pc-name">${esc(c.name)}</div><div class="pc-line ${ready ? "" : "pc-warn"}">${esc(line)}</div></div></label>`;
  }).join("");
  return `<p><button class="secondary small" data-night-back>‹ ${esc(T("Choisissez le jeu de la soirée"))}</button></p>
    <h3>${esc(T("Soirée : %s", NIGHT.game))}</h3><p class="muted">${esc(T("%d PS5 prêtes et cochées", n))}</p>
    ${p.error ? `<p class="pc-warn">${esc(p.error)}</p>` : ""}<div class="pc-grid">${rows}</div>
    <p><button data-night-go ${n ? "" : "disabled"}>${esc(T("Lancer « %s » sur %d PS5…", NIGHT.game, n))}</button></p>`;
}
function hubNightBind() {
  $$("[data-night-game]").forEach((b) => b.onclick = () => { NIGHT.tid = b.dataset.nightGame; NIGHT.game = b.dataset.game; NIGHT.off.clear(); hubOpen("night"); });
  $$("[data-night-back]").forEach((b) => b.onclick = () => { NIGHT.tid = ""; NIGHT.prep = null; centerDraw(); });
  $$("[data-night-toggle]").forEach((el) => el.onchange = () => { if (el.checked) NIGHT.off.delete(el.dataset.nightToggle); else NIGHT.off.add(el.dataset.nightToggle); centerDraw(); });
  $$("[data-night-go]").forEach((b) => b.onclick = async () => {
    const ids = nightIds();
    if (!ids.length) return;
    if (!(await ask(T("Lancer « %s » sur %d PS5 ?", NIGHT.game, ids.length), `<p>${esc(T("Le jeu se lance sur chaque PS5 cochée. Jamais pendant une partie."))}</p>`, T("Lancer partout"), T("Annuler")))) return;
    await pcRun("/night/start", { title_id: NIGHT.tid, name: NIGHT.game, consoles: ids }, T("« %s » se lance sur %d PS5…", NIGHT.game, ids.length));
    hubOpen("night");
  });
  $$("[data-night-end]").forEach((b) => b.onclick = async () => {
    if (!(await ask(T("Terminer la soirée ?"), `<p>${esc(T("Le récap est figé et gardé avec les 5 dernières soirées. Les jeux restent ouverts."))}</p>`, T("Terminer"), T("Annuler")))) return;
    await pcRun("/night/end", {}, T("Soirée terminée : récap gardé"));
    hubOpen("night");
  });
}
function hubBind() {
  hubNightBind();  // C18
  $$("[data-hub]").forEach((b) => b.onclick = () => hubOpen(b.dataset.hub));
  $$("[data-rcp]").forEach((b) => b.onclick = () => { RCP.offset = Math.min(0, RCP.offset + Number(b.dataset.rcp)); hubOpen("recap"); });
  $$("[data-rcp-year]").forEach((b) => b.onclick = () => { RCP.year = !RCP.year; RCP.offset = 0; hubOpen("recap"); });
  $$("[data-hub-palette]").forEach((b) => b.onclick = palOpen);
  const rules = async (b) => { try { HUB.json = await post("/notices/rules", b); } catch (e) { toast(e.message); } centerDraw(); };
  $$("[data-hub-notice]").forEach((el) => el.onchange = () => rules({ [el.dataset.hubNotice]: el.checked }));
  $$("[data-hub-hour]").forEach((el) => el.onchange = () => rules({ [el.dataset.hubHour]: Number(el.value) }));
  $$("[data-hub-grave]").forEach((b) => b.onclick = () => { HUB.graveOnly = b.dataset.hubGrave === "true"; centerDraw(); });
  $$("[data-hub-act]").forEach((b) => b.onclick = async () => {
    if (b.dataset.hubAct === "clear" && !(await ask(T("Vider le journal des notifications ?"), "", T("Vider"), T("Annuler")))) return;
    try { HUB.json = await post("/notices/" + b.dataset.hubAct); if (b.dataset.hubAct === "read") toast(T("Tout est marqué comme vu")); } catch (e) { toast(e.message); }
    centerDraw();
  });
  // 1/12 (propriétaire) : une notification vue, ou effacée, seule.
  $$("[data-hub-nack]").forEach((b) => b.onclick = async () => { try { HUB.json = await post("/notices/ack", { id: Number(b.dataset.hubNack) }); toast(T("Marquée comme vue")); } catch (e) { toast(e.message); } centerDraw(); });
  $$("[data-hub-ndel]").forEach((b) => b.onclick = async () => { try { HUB.json = await post("/notices/dismiss", { id: Number(b.dataset.hubNdel) }); toast(T("Notification effacée")); } catch (e) { toast(e.message); } centerDraw(); });
  $$("[data-hub-feature]").forEach((el) => el.onchange = async () => {
    const k = el.dataset.hubFeature;
    if (el.checked) await hubEssaiAsk(k); else await hubEssaiSet(k, false);  // 29/11 : la même question qu'à côté de chaque fonction
    centerDraw();
  });
  $$("[data-hub-zip]").forEach((b) => b.onclick = async () => {
    try {
      const r = await fetch("/api/v2/help/report", { headers: { "X-PBC-Token": state.token } });
      if (!r.ok) throw new Error(T("erreur %d", r.status));
      const u = URL.createObjectURL(await r.blob()), a = document.createElement("a");
      a.href = u; a.download = "rapport-ps5-center.zip"; a.click();
      setTimeout(() => URL.revokeObjectURL(u), 5000);
    } catch (e) { toast(e.message); }
  });
  if (!HUB.open) return;
  $$("[data-hub-back]").forEach((b) => b.onclick = () => {
    if (HUB.set) HUB.set = null; else if (HUB.player) HUB.player = null;
    else if (PC_HUB_TAB[HUB.open] === "settings") { HUB.open = ""; HUB.serial++; HUB.items = []; HUB.data = []; PC.view = "settings"; }
    else {  // remonter d'un niveau : la première vue de l'onglet (jamais « retour à Maison »)
      const v = pcViews(pcBarTab());
      if (!v.length || v[0][1] === "h:" + HUB.open) { if (!v.length) { HUB.open = ""; HUB.serial++; HUB.items = []; HUB.data = []; } else return; }
      else { pcGoView(v[0][1]); return; }
    }
    centerDraw();
  });
  $$("[data-sw-deploy]").forEach((b) => b.onclick = () => swDeploy(b.dataset.swDeploy));
  $$("[data-sw-setup]").forEach((b) => b.onclick = () => swSetup(b.dataset.swSetup));
  $$("[data-sw-pins]").forEach((b) => b.onclick = () => {
    const pins = {};
    $$("[data-sw-pin]").forEach((el) => { const v = el.value.replace(/[^0-9]/g, ""); if (v) pins[el.dataset.swPin] = v; });
    if (!Object.keys(pins).length || Object.values(pins).some((v) => v.length !== 8)) { toast(T("le code PIN a 8 chiffres")); return; }
    swSetup(b.dataset.swPins, pins);
  });
  $$("[data-hub-answer]").forEach((b) => b.onclick = async () => {  // le parent décide ; rien n'est envoyé à la console en notification
    try { await hubWithPin((pin) => post("/family/answer", { id: b.dataset.hubAnswer, yes: b.dataset.yes === "1", ...(pin ? { pin } : {}) })); toast(b.dataset.yes === "1" ? T("Temps accordé") : T("Demande refusée")); } catch (e) { toast(e.message); }
    hubOpen("players");
  });
  $$("[data-hub-ask]").forEach((b) => b.onclick = async () => {
    const v = await pcChoose(T("Temps en plus…"), `<p class="muted">${esc(T("La demande attend un parent ; rien n'est accordé tout seul."))}</p>`, [["15", T("%d minutes de plus", 15)], ["30", T("%d minutes de plus", 30)], ["no", T("Annuler")]], "no", "no");
    if (v !== "15" && v !== "30") return;
    try { await post("/family/ask", { user: b.dataset.hubAsk, minutes: Number(v) }); toast(T("Demande envoyée : un parent répond dans PS5 Center (page web).")); } catch (e) { toast(e.message); }
    hubOpen("players");
  });
  $$("[data-hub-savebefore]").forEach((el) => el.onchange = async () => {  // C29g
    try { await hubFamPost("save-before", { user: el.dataset.hubSavebefore, on: el.checked }); toast(el.checked ? T("Sa partie sera copiée avant chaque lancement") : T("Plus de copie avant de jouer")); } catch (e) { toast(e.message); }
    hubOpen("players");
  });
  $$("[data-hub-rule]").forEach((el) => el.onchange = () => hubParentalPost({ user: el.dataset.hubRule, daily_minutes: Number(el.value) }, T("Rappel enregistré")));
  // C21 : contrôle parental.
  $$("[data-hub-ppin]").forEach((el) => el.oninput = () => hubFamSetPin(el.value));
  $$("[data-hub-resume]").forEach((b) => b.onclick = () => pcResume(b.dataset.hubResume, b.dataset.game));  // C17
  $$("[data-hub-pmode]").forEach((el) => el.onchange = () => hubParentalPost({ user: el.dataset.hubPmode, mode: el.value }, T("Contrôle parental enregistré")));
  $$("[data-hub-pslots]").forEach((b) => b.onclick = () => {
    const slots = {}, m = (v) => { const [h, mi] = String(v || "0:0").split(":").map(Number); return h * 60 + mi; };
    $$("[data-hub-pday]").forEach((cb) => { if (!cb.checked) return; const i = cb.dataset.hubPday, a = m(($(`[data-hub-pfrom="${i}"]`) || {}).value), z = m(($(`[data-hub-pto="${i}"]`) || {}).value); slots[i] = a < z ? [[a, z]] : []; });
    hubParentalPost({ user: b.dataset.hubPslots, slots }, T("Contrôle parental enregistré"));
  });
  $$("[data-hub-pblocked]").forEach((b) => b.onclick = async () => {
    const list = $$("[data-hub-pblock]").filter((x) => x.checked).map((x) => x.dataset.hubPblock), d = hubFamD();
    await hubParentalPost({ user: b.dataset.hubPblocked, blocked: list }, T("Contrôle parental enregistré"));
    // 29/11 : un jeu bloqué se ferme quel que soit le chemin, par la fermeture douce : coupée ici, la question sur place
    if (list.length && d.here && !(d.j || {}).close_on && (await hubEssaiAsk("parental_close"))) hubOpen("players");
  });
  $$("[data-hub-pinset]").forEach((b) => b.onclick = async () => {
    const pin = prompt(T("Nouveau code parent (4 à 8 chiffres)")) || "";
    if (!pin) return;
    try { await hubFamPost("pin", { action: "set", pin, old: hubFamPin() }); hubFamSetPin(pin); toast(T("Code parent enregistré")); } catch (e) { toast(e.message); }
    hubOpen("players");
  });
  $$("[data-hub-pinclear]").forEach((b) => b.onclick = async () => {
    if (!(await ask(T("Retirer le code"), `<p>${esc(T("Les réglages du contrôle parental ne seront plus protégés."))}</p>`, T("Retirer le code"), T("Annuler")))) return;
    try { await hubFamPost("pin", { action: "clear", pin: hubFamPin() }); hubFamSetPin(""); toast(T("Code parent retiré")); } catch (e) { toast(e.message); }
    hubOpen("players");
  });
  $$("[data-hub-preport]").forEach((b) => b.onclick = () => { const d = HUB.data[HUB.player.di], p = ((d && d.j.players) || []).find((x) => x.user === HUB.player.user); if (d && p) hubParentalExport(d, p, b.dataset.hubPreport); });
  $$("[data-hub-onion]").forEach((el) => el.onchange = () => hubOnionPost({ set: { [el.dataset.hubOnion]: el.value } }));  // 30/11
  $$("[data-hub-ingbanner]").forEach((b) => b.onclick = () => hubIngameBanner(0));  // C39b
  $$("[data-hub-hrange]").forEach((b) => b.onclick = () => { HUB.hrange = b.dataset.hubHrange; hubHistLoad(HUB.serial, ["", ...(PC.consoles || []).filter((x) => !x.here && x.online).map((x) => x.id)]); centerDraw(); });  // C41
  $$("[data-hub-hfan]").forEach((el) => el.onchange = async () => {
    const v = Number(el.value);
    try { HUB.fanH = await post("/fan", { target: v }); toast(v ? T("Seuil des ventilateurs : %d °C", v) : T("Ventilateurs : réglage d'usine")); } catch (e) { toast(e.message); }
    centerDraw();
  });
  $$("[data-hub-ingset]").forEach((el) => el.onchange = async () => {
    const k = el.dataset.hubIngset, v = el.type === "checkbox" ? el.checked : Number(el.value);
    try { await post("/settings", { [k]: v }); PC.settings = { ...(PC.settings || {}), [k]: v }; } catch (e) { toast(e.message); }
    HUB.json = await api("/ingame").catch(() => HUB.json);
    if (HUB.open === "ingame") centerDraw();
  });
  $$("[data-hub-led]").forEach((b) => b.onclick = async () => {  // 0.6.17 : LED de la console (essai)
    const what = b.dataset.hubLed;
    try {
      if (what === "arm") {
        const name = ((await api("/status")) || {}).name || "";  // le nom que le moteur donne à cette console (vérifié par lui)
        if (!(await ask(T("Armer « %s » pour l'essai de la LED ?", name), `<p>${esc(T("Seule cette console pourra changer la couleur de sa LED, une fois, puis la remettre d'origine. L'état d'origine est gardé avant toute écriture."))}</p>`, T("Armer"), T("Annuler")))) return;
        HUB.led = await post("/led/arm", { console_name: name });
      } else if (what === "restore") HUB.led = await post("/led/restore", {});
      else if (what === "disarm") HUB.led = await post("/led/disarm", {});  // 0.6.18
      else HUB.led = await post("/led/try", { color: what });
      centerDraw();
    } catch (e) { if (!(await hubEssaiCatch(e, () => b.click()))) toast(e.message); }
  });
  $$("[data-hub-fan]").forEach((el) => el.onchange = async () => {  // C39
    const v = Number(el.value);
    try { HUB.fan = await post("/fan", { target: v }); toast(v ? T("Seuil des ventilateurs : %d °C", v) : T("Ventilateurs : réglage d'usine")); } catch (e) { toast(e.message); }
    if (HUB.open === "onion") centerDraw();
  });
  $$("[data-hub-onionrestore]").forEach((b) => b.onclick = async () => {
    if (!(await ask(T("Revenir au réglage d'origine ?"), `<p>${esc(T("onionHEN reprend le fichier d'avant notre premier changement, à son prochain lancement."))}</p>`, T("Revenir"), T("Annuler")))) return;
    hubOnionPost({ restore: true });
  });
  $$("[data-hub-onionshop]").forEach((b) => b.onclick = () => { PC.shopNextQ = "onionHEN"; if (PC.shop) PC.shop.q = "onionHEN"; pcGoView("s:0"); });
  $$("[data-hub-gsrc]").forEach((b) => b.onclick = () => { HUB.gsrc = b.dataset.hubGsrc === "1"; HUB.gtitle = ""; HUB.items = []; HUB.marked.clear(); HUB.view = ""; hubGallery(false); centerDraw(); });
  $$("[data-hub-crop]").forEach((b) => b.onclick = () => hubCrop(HUB.items.find((x) => x.id === b.dataset.hubCrop)));
  // 2/12 : Couper une vidéo WebM en copie : « Début ici », « Fin ici » sur la lecture en cours, puis « Couper » (jamais l'original).
  const vid = document.querySelector("[data-hub-video]");
  $$("[data-hub-trim-a]").forEach((b) => b.onclick = () => { if (vid) { HUB.trimA = Math.floor(vid.currentTime); hubTrimShow(); } });
  $$("[data-hub-trim-b]").forEach((b) => b.onclick = () => { if (vid) { HUB.trimB = Math.ceil(vid.currentTime); hubTrimShow(); } });
  $$("[data-hub-trim]").forEach((b) => b.onclick = () => hubTrim(b.dataset.hubTrim));
  $$("[data-hub-rename]").forEach((b) => b.onclick = async () => {  // 30/11 : seulement nos copies ; l'extension reste
    const stem = b.dataset.name.replace(/\.[^.]*$/, "");
    const p = ask(T("Renommer la copie"), `<p><label>${esc(T("Nouveau nom"))} <input id="hub-newname" maxlength="120" value="${esc(stem)}"></label></p>`, T("Renommer"), T("Annuler"));
    const input = document.querySelector("#hub-newname");
    if (!(await p)) return;
    try { await post("/gallery/rename", { id: b.dataset.hubRename, name: input ? input.value : stem }); toast(T("Copie renommée")); hubGallery(false); } catch (e) { toast(e.message); }
  });
  $$("[data-hub-kind]").forEach((b) => b.onclick = () => { HUB.kind = b.dataset.hubKind; HUB.items = []; HUB.marked.clear(); hubGallery(false); centerDraw(); });
  $$("[data-hub-gtitle]").forEach((el) => el.onchange = () => { HUB.gtitle = el.value; HUB.items = []; HUB.marked.clear(); hubGallery(false); centerDraw(); });
  $$("[data-hub-more]").forEach((b) => b.onclick = () => hubGallery(true));
  $$("[data-hub-mark]").forEach((el) => el.onchange = () => { if (el.checked) HUB.marked.add(el.dataset.hubMark); else HUB.marked.delete(el.dataset.hubMark); centerDraw(); });
  $$("[data-hub-view]").forEach((b) => b.onclick = () => { HUB.view = b.dataset.hubView; centerDraw(); const c = document.querySelector("[data-hub-close]"); if (c) c.focus(); });
  const step = (d) => { const i = HUB.items.findIndex((x) => x.id === HUB.view), y = HUB.items[i + d]; if (y) { HUB.view = y.id; centerDraw(); } };
  $$("[data-hub-prev]").forEach((b) => b.onclick = () => step(-1));
  $$("[data-hub-next]").forEach((b) => b.onclick = () => step(1));
  $$("[data-hub-close]").forEach((b) => b.onclick = () => { HUB.view = ""; centerDraw(); });
  // 29/11 : un lien sur la capture (le moteur la sert en .zip, en lecture seule, 24 h), avec son code QR ; « Arrêter le lien ».
  $$("[data-hub-share]").forEach((b) => b.onclick = async () => {
    let r;
    try { r = await post("/shares/out", { kind: "gallery", id: b.dataset.hubShare, title: b.dataset.title, hours: 24 }); } catch (e) { toast(e.message); return; }
    const q = r.qr || [], cells = q.map((row, y) => [...row].map((ch, x) => (ch === "1" ? `<rect x="${x + 2}" y="${y + 2}" width="1" height="1"/>` : "")).join("")).join("");
    const svg = q.length ? `<svg class="pc-qr" viewBox="0 0 ${q.length + 4} ${q.length + 4}" role="img" aria-label="${esc(T("Partager cette capture"))}"><rect width="100%" height="100%" fill="#fff"/><g fill="#0a0818">${cells}</g></svg>` : "";
    const keep = await ask(T("Partager cette capture"), `${svg}<p><a href="${esc(r.url)}">${esc(r.url)}</a></p><p class="muted">${esc(T("Valable 24 h, sur le même réseau. La galerie de la console n'est pas modifiée."))}</p>`, T("Fermer"), T("Arrêter le lien"));
    if (keep === false) { try { await post("/shares/out/stop", { token: r.token }); toast(T("Lien arrêté")); } catch (e) { toast(e.message); } }
  });
  $$("[data-hub-copy]").forEach((b) => b.onclick = async () => {
    let places = [];
    try { places = await api("/files/places"); } catch (e) { toast(e.message); return; }
    const ids = [...HUB.marked], opts = places.map((p, i) => `<option value="${i}">${esc(p.label)}</option>`).join("");
    const at = { i: 0 };
    document.addEventListener("change", function keep(ev) { if (ev.target && ev.target.id === "hub-dst") at.i = Number(ev.target.value); if (!document.querySelector("#hub-dst")) document.removeEventListener("change", keep); });
    if (!(await ask(T("Copier vers… (éléments : %d)", ids.length), `<p><select id="hub-dst">${opts}</select></p><p>${esc(T("Dans un dossier « Captures PS5 ». La galerie de la console n'est pas modifiée."))}</p>`, T("Copier"), T("Annuler")))) return;
    try { await post("/gallery/copy", { ids, dst_place: places[at.i].id }); HUB.marked.clear(); toast(T("Copie lancée : suivez-la dans les tâches")); } catch (e) { toast(e.message); }
    centerDraw();
  });
  $$("[data-hub-set]").forEach((b) => b.onclick = async () => {
    const d = HUB.data[Number(b.dataset.hubSet)], q = `set=${encodeURIComponent(b.dataset.set)}&user=${encodeURIComponent(b.dataset.user)}`, n = HUB.serial;
    try { const j = await api(d.here ? `/trophies/list?${q}` : `/link/peer?instance=${encodeURIComponent(d.id)}&what=trophy-list&${q}`); if (n !== HUB.serial) return; HUB.set = { ...j, here: d.here, player: b.dataset.player, user: b.dataset.user }; HUB.tshow = 0; if (d.here) HUB.tw = await api("/trophies/write").catch(() => null); } catch (e) { toast(e.message); }  // 0.6.19 : trophées en écriture (essai)
    centerDraw();
  });
  $$("[data-hub-tps5]").forEach((el) => el.onchange = () => { HUB.tps5 = el.value; centerDraw(); });
  $$("[data-hub-tst]").forEach((b) => b.onclick = () => { HUB.tst = Number(b.dataset.hubTst); centerDraw(); });
  $$("[data-hub-tstop]").forEach((b) => b.onclick = async () => {
    if (!(await ask(T("Arrêter « %s » ?", b.dataset.title), `<p>${esc(T("Ce qui est déjà copié peut rester à moitié : la tâche le dit à la fin."))}</p>`, T("Arrêter"), T("Annuler")))) return;
    try { await post(`/tasks/${encodeURIComponent(b.dataset.hubTstop)}/cancel`); toast(T("Arrêt demandé")); } catch (e) { toast(e.message); }
    hubOpen("tasks", true);
  });
  $$("[data-hub-tshow]").forEach((b) => b.onclick = () => { HUB.tshow = Number(b.dataset.hubTshow); centerDraw(); });
  $$("[data-hub-tplayer]").forEach((el) => el.onchange = () => { HUB.tplayer = el.value; centerDraw(); });
  $$("[data-hub-tq]").forEach((el) => el.oninput = () => { HUB.tq = el.value; clearTimeout(HUB.tqTimer); HUB.tqTimer = setTimeout(() => { centerDraw(); const f = document.querySelector("[data-hub-tq]"); if (f) { f.focus(); f.setSelectionRange(f.value.length, f.value.length); } }, 250); });
  $$("[data-hub-tsort]").forEach((el) => el.onchange = () => { HUB.tsort = Number(el.value); centerDraw(); });
  $$("[data-hub-pexport]").forEach((b) => b.onclick = () => hubPlayersExport(b.dataset.hubPexport));
  $$("[data-hub-player]").forEach((b) => b.onclick = () => hubPlayerOpen(Number(b.dataset.hubPlayer), b.dataset.user));
  $$("[data-hub-ptrophies]").forEach((b) => b.onclick = () => { HUB.tplayer = b.dataset.hubPtrophies; hubOpen("trophies"); });
  $$("[data-hub-game]").forEach((b) => b.onclick = () => { HUB.open = ""; HUB.player = null; PC.gq = b.dataset.hubGame; PC.gview = 0; PC.view = "games"; PC.sheet = null; centerView(); });
  $$("[data-hub-unset]").forEach((b) => b.onclick = () => { HUB.set = null; centerDraw(); });
  // 0.6.19 : trophées en écriture (essai) : armer (le nom de la console, hors PSN confirmé), désarmer, débloquer un bronze,
  // revenir en arrière ; chaque geste avec sa confirmation, Annuler d'abord.
  const twRun = async (path, body) => { try { HUB.tw = await post(path, body); if (HUB.set && path.endsWith("/unlock")) { const L = HUB.set; HUB.set = { ...L, trophies: L.trophies.map((t) => (t.id === body.id ? { ...t, earned: true } : t)) }; } centerDraw(); } catch (e) { if (!(await hubEssaiCatch(e, () => twRun(path, body)))) toast(e.message); } };
  $$("[data-hub-tw]").forEach((b) => b.onclick = async () => {
    const what = b.dataset.hubTw, L = HUB.set || {};
    if (what === "arm") {
      const name = ((await api("/status")) || {}).name || "";
      if (!(await ask(T("Armer « %s » pour l'essai des trophées ?", name), `<p>${esc(T("Un seul trophée bronze à la fois, d'un jeu de test, jamais ASTRO's Playroom. Le dossier du jeu est copié avant toute écriture, et « Revenir en arrière » le remet."))}</p><p class="pc-warn">${esc(T("Jamais avec un compte principal connecté au PSN : confirmez que cette console n'est pas connectée au PSN."))}</p>`, T("Armer"), T("Annuler")))) return;
      return twRun("/trophies/write/arm", { console_name: name, offline_confirmed: true });
    }
    if (what === "disarm") return twRun("/trophies/write/disarm", {});
    if (what === "restore") {
      if (!(await ask(T("Revenir en arrière pour « %s » ?", L.title || ""), `<p>${esc(T("La copie du dossier, faite avant l'essai, est remise telle quelle."))}</p>`, T("Revenir en arrière"), T("Annuler")))) return;
      return twRun("/trophies/write/restore", { user: L.user, set: L.id });
    }
  });
  $$("[data-hub-twu]").forEach((b) => b.onclick = async () => {
    const L = HUB.set || {}, id = Number(b.dataset.hubTwu);
    if (!(await ask(T("Débloquer « %s » (essai) ?", b.dataset.name), `<p>${esc(T("Un seul trophée, sur cette console seulement. Le dossier du jeu est copié avant ; « Revenir en arrière » le remet."))}</p>`, T("Débloquer"), T("Annuler")))) return;
    return twRun("/trophies/write/unlock", { user: L.user, set: L.id, id });
  });
  $$("[data-hub-report]").forEach((b) => b.onclick = async () => {  // par fetch : le jeton reste dans l'en-tête, pas dans l'adresse
    try {
      const f = b.dataset.hubReport, r = await fetch("/api/v2/health/report?format=" + f, { headers: { "X-PBC-Token": state.token } });
      if (!r.ok) throw new Error(T("erreur %d", r.status));
      const u = URL.createObjectURL(await r.blob()), a = document.createElement("a");
      a.href = u; a.download = "bilan-ps5." + f; a.click();
      setTimeout(() => URL.revokeObjectURL(u), 5000);
    } catch (e) { toast(e.message); }
  });
}
// La vue suivante de l'onglet (□ à la télé) : touche « m », sauf en train d'écrire ou dans une fenêtre.
document.addEventListener("keydown", (e) => {
  if (e.key !== "m" || e.ctrlKey || e.metaKey || e.altKey || HUB.view || state.tab !== "center" || document.querySelector(".modal")) return;
  if (/^(INPUT|SELECT|TEXTAREA)$/.test((document.activeElement || {}).tagName || "") || !document.querySelector(".pc-tabviews")) return;
  const v = pcViews(pcBarTab()), next = v[(Math.max(0, pcViewAt()) + 1) % v.length];
  if (next) pcGoView(next[1]);
});
// Clavier dans la visionneuse : flèches et Échap (avant la page : la visionneuse est au-dessus).
document.addEventListener("keydown", (e) => {
  if (!HUB.view || document.querySelector(".modal")) return;
  const b = document.querySelector(e.key === "Escape" ? "[data-hub-close]" : e.key === "ArrowLeft" ? "[data-hub-prev]" : e.key === "ArrowRight" ? "[data-hub-next]" : "#hub-none");
  if (b) { e.preventDefault(); e.stopPropagation(); b.click(); }
}, true);
