// La page de PS5 Center (son service : http://<PS5>:52372) : ce que app.js fournit à la page de Backup Center, en petit — appel de l'API avec le
// jeton de cet appareil, fenêtres de confirmation, messages, thème du moteur. Le jeton : le navigateur range à part ce
// qui vient de :52372 et de :52370, donc PS5 Center s'associe lui-même, avec le même code à 6 chiffres que Backup Center
// (affiché à la télé dans PS5 Center › Paramètres › Réseau et dans Backup Center › Paramètres → Appareils) ; jamais de jeton dans une adresse. Lien croisé :
// Backup Center sur :52370.
"use strict";
const $ = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => [...r.querySelectorAll(s)];
const esc = (s) => String(s ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
const BC_URL = `${location.protocol}//${location.hostname}:52370/`;
let token = "";
try { token = localStorage.getItem("pbc-token") || ""; } catch (e) {}
const state = { tab: "center", token };

// Flèches dans une langue de droite à gauche (arabe) : le navigateur ne retourne pas « → ». Les textes disent « → »
// (dans le sens de lecture) ; ici, une fois affichés, → ← ⇒ ⇐ sont retournés, sauf dans une paire de versions
// isolée de gauche à droite (pcVer : « 3.2.15 → 3.2.20 » se lit toujours ainsi). Même règle que la télé (fonts.cpp).
const PC_FLIP = { "→": "←", "←": "→", "⇒": "⇐", "⇐": "⇒", "⟶": "⟵", "⟵": "⟶" };
function pcBidi(root) {
  if (!root || typeof I18N === "undefined" || !I18N.rtl) return;
  const w = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
  for (let n = w.nextNode(); n; n = w.nextNode()) {
    if (!/[→←⇒⇐⟶⟵]/.test(n.nodeValue) || (n.parentElement && n.parentElement.closest("[dir=ltr]"))) continue;
    n.nodeValue = n.nodeValue.replace(/\u2066[^\u2069]*\u2069|[→←⇒⇐⟶⟵]/g, (m) => PC_FLIP[m] || m);
  }
}
const pcVer = (a, b) => `\u2066${a} → ${b}\u2069`;  // deux versions : toujours de gauche à droite, l'ancienne d'abord

function toast(msg) {
  const t = $("#toast"); t.textContent = msg; pcBidi(t); t.classList.remove("hidden");
  clearTimeout(toast.timer); toast.timer = setTimeout(() => t.classList.add("hidden"), 3500);
}

// Association de cet appareil : le code à 6 chiffres de la télé (comme la page de Backup Center).
function needPair() {
  $("#view").innerHTML = `<section class="pair"><div class="pair-card">
    <img class="pc-logo big" src="/center/logo.png" alt="">
    <h1>${esc(T("Associer cet appareil"))}</h1>
    <p>${esc(T("Saisissez le code à 6 chiffres affiché sur la télé dans"))} <b>PS5 Center › ${esc(T("Paramètres"))} › ${esc(T("Réseau"))}</b> · <b>Backup Center › ${esc(T("Paramètres → Appareils"))}</b></p>
    <input id="pair-code" inputmode="numeric" maxlength="6" autocomplete="one-time-code" placeholder="000 000">
    <input id="pair-name" maxlength="40" placeholder="${esc(T("Nom de cet appareil (facultatif)"))}">
    <button class="primary" id="pair-go">${esc(T("Associer"))}</button>
    <p class="error" id="pair-error"></p></div></section>`;
  $("#pair-code").focus();
  $("#pair-code").addEventListener("keydown", (e) => { if (e.key === "Enter") $("#pair-name").focus(); });
  $("#pair-name").addEventListener("keydown", (e) => { if (e.key === "Enter") $("#pair-go").click(); });
  $("#pair-go").onclick = async () => {
    const code = $("#pair-code").value.replace(/\D/g, ""), name = $("#pair-name").value.trim() || navigator.platform || T("Navigateur");
    if (code.length !== 6) { $("#pair-error").textContent = T("Le code a 6 chiffres."); $("#pair-code").focus(); return; }
    $("#pair-go").disabled = true;
    try {
      const r = await fetch("/api/v2/pair", { method: "POST", headers: { "X-PBC-Client": "center-web/1" }, body: JSON.stringify({ code, name: "PS5 Center · " + name }) });
      const d = await r.json();
      if (!r.ok) throw new Error(d.error || T("erreur %d", r.status));
      state.token = d.token;
      try { localStorage.setItem("pbc-token", d.token); } catch (e) {}
      start();
    } catch (e) { $("#pair-error").textContent = e.message; $("#pair-go").disabled = false; }
  };
}

async function api(path, opts = {}) {
  const ctl = typeof AbortController !== "undefined" ? new AbortController() : null;
  const timer = ctl ? setTimeout(() => ctl.abort(), 60000) : 0;
  let r;
  try { r = await fetch("/api/v2" + path, { ...opts, ...(ctl ? { signal: ctl.signal } : {}), headers: { "X-PBC-Token": state.token, "X-PBC-Client": "center-web/1", ...(opts.body ? { "Content-Type": "application/json" } : {}) } }); }
  catch (e) { throw new Error(T("l'appareil ne répond pas (délai dépassé)")); }
  finally { clearTimeout(timer); }
  if (r.status === 401) { needPair(); throw new Error(T("non associé")); }
  let data = null;
  if ((r.headers.get("Content-Type") || "").includes("json")) { try { data = await r.json(); } catch (e) { if (r.ok) throw new Error(T("Réponse illisible")); } }
  if (!r.ok) { const e = new Error(pcErr(data) || T("erreur %d", r.status)); e.status = r.status; throw e; }  // message du moteur (error_key + error_args, sinon error), traduit ; status : route absente d'un vieux moteur (lot 59)
  return data;
}
// La liste des jeux de la console (/images), la seule voie de cette page (règle 3.2.62, comme imagesList() d'app.js) :
// le moteur répond en 4 s au plus, « busy » quand il lit encore ; on redemande toutes les 1,5 s, `tries` fois au plus.
// Un seul essai (« Installer un jeu ») : la réponse telle quelle, « busy » compris, la fenêtre relit d'elle-même.
// 4/12 : manquait ici depuis le 3.2.62 (la page de PS5 Center ne charge pas app.js) : « Installer un jeu » restait à « Lecture… ».
async function imagesList(quiet = false, tries = 30) {
  let told = quiet;
  for (let i = 0; i < tries; i++) {
    const r = await api("/images?measure=0");
    if (!(r && r.busy && !(r.images || []).length) || tries === 1) return r || {};
    if (!told) { told = true; toast(T("Lecture des jeux de la console…")); }
    await new Promise((ok) => setTimeout(ok, 1500));
  }
  throw new Error(T("La console met trop de temps à lister ses jeux : réessayez dans un moment."));
}
// Message du moteur, traduit : « error_key » (texte fixe à %s / %d, msgf du moteur) rempli avec « error_args » (chacun traduit
// s'il est lui-même un message) ; sans error_key, « error » (texte fixe ou ancien moteur), traduit s'il l'est.
function pcErr(o, field = "error") {
  if (!o) return "";
  let key = o[field + "_key"], args = Array.isArray(o[field + "_args"]) ? o[field + "_args"] : [];
  const raw = typeof o[field] === "string" ? o[field] : "";
  if (!key && raw.includes("\u001f")) { const parts = raw.split("\u001f")[1].split("\u001e"); key = parts[0]; args = parts.slice(1); }  // msgf brut (réponse hors error())
  if (key) return T(key, ...args.map((a) => (typeof a === "string" ? T(a) : String(a))), "");
  return o[field] ? T(o[field]) : "";
}
const post = (path, body = {}) => api(path, { method: "POST", body: JSON.stringify(body) });

// Fenêtre de confirmation (comme Backup Center) : jamais confirm() du navigateur ; Échap = Annuler.
function ask(title, html, ok = T("Continuer"), cancel = T("Annuler")) {
  return new Promise((resolve) => {
    const box = document.createElement("div");
    box.className = "modal";
    box.innerHTML = `<div class="dialog"><h2>${esc(title)}</h2>${html}<div class="actions">${cancel ? `<button class="secondary" data-r="0">${esc(cancel)}</button>` : ""}<button class="primary" data-r="1">${esc(ok)}</button></div></div>`;
    box.setAttribute("role", "dialog"); box.setAttribute("aria-modal", "true"); box.setAttribute("aria-label", title);
    const done = (v) => { resolve(v); setTimeout(() => box.remove(), 0); };
    box.cancel = () => done(false);
    document.body.appendChild(box);
    pcBidi(box);
    box.querySelectorAll("[data-r]").forEach((b) => b.onclick = () => done(b.dataset.r === "1"));
    box.onclick = (e) => { if (e.target === box) done(false); };
    const no = box.querySelector("[data-r='0']");
    if (no) no.focus({ preventScroll: true });  // « Annuler » d'abord, comme à la télé
  });
}
document.addEventListener("keydown", (e) => { if (e.key === "Escape") { const m = $$(".modal").pop(); if (m && m.cancel) m.cancel(); } });

// État du moteur en haut (point + version de Backup Center) et thème choisi dans Backup Center.
async function engineState() {
  const el = $("#engine-state");
  try {
    const st = await api("/status");
    el.classList.remove("bad"); el.classList.add("ok");
    $(".label", el).textContent = typeof pcBcApp === "function" && pcBcApp(st) === "" ? T("Moteur %s", st.version || "") : "Backup Center " + (st.version || "");
  } catch (e) { el.classList.remove("ok"); el.classList.add("bad"); $(".label", el).textContent = T("Moteur en cours de redémarrage…"); }
}

// Paramètres (roue dentée, comme Backup Center) : retour à l'écran d'où l'on vient.
document.addEventListener("click", (e) => {
  if (!e.target.closest || !e.target.closest("#pc-gear") || typeof centerView !== "function") return;
  if (PC.view !== "settings") PC.prevView = PC.view;
  PC.view = "settings"; PC.sheet = null; centerDraw();
  pcLoadSettings().then(() => { if (PC.view === "settings") centerDraw(); });
});

async function start() {
  try { const s = await api("/settings"); if (s && s.theme) document.documentElement.dataset.theme = s.theme; } catch (e) {}
  engineState();
  if (!start.timer) start.timer = setInterval(() => { if (document.visibilityState === "visible") engineState(); }, 15000);
  centerView();
}

// Lot 78 : la barre du navigateur (ou de la page ajoutée à l'écran d'accueil) prend le fond du thème choisi.
function pcThemeColor() {
  const m = $('meta[name="theme-color"]'), bg = getComputedStyle(document.documentElement).getPropertyValue("--bg").trim();
  if (m && bg) m.content = bg;
}
new MutationObserver(pcThemeColor).observe(document.documentElement, { attributes: true, attributeFilter: ["data-theme"] });
pcThemeColor();

(() => {
  const to = $("#to-bc"); if (to) to.href = BC_URL;
  if (!state.token) { needPair(); return; }
  start();
})();
