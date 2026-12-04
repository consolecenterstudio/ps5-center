// Coffre (docs/CONCEPTION-coffre.md) : le même bloc dans Backup Center (Paramètres › Coffre) et dans PS5 Center. La page
// montre l'état, choisit où le coffre est rangé, télécharge ou envoie le fichier chiffré. Mot de passe et code de secours :
// à la télé seulement (cette page est en HTTP, un mot de passe n'y passe jamais).
// Chargé avant app.js / page.js : api, post, ask, toast, esc, state ne servent qu'à l'affichage.
const VAULT = { st: null, places: null, box: null, timer: 0 };

function vaultContents(c) {
  c = c || {};
  return [T("%d appareil(s)", c.devices || 0), T("%d nuage(s)", c.clouds || 0), c.mega ? T("MEGA : %d compte(s), mot de passe compris", c.mega) : T("MEGA : non"), T("%d PS5 jumelée(s)", c.peers || 0),
    T("%d appareil(s) associé(s)", c.paired_devices || 0), c.friends ? T("%d ami(s), avec la fin de leur accès", c.friends) : "", T("%d plan(s)", c.plans || 0),
    c.app_files ? T("Connexions des applis : %d fichier(s)", c.app_files) : ""].filter(Boolean).join(" · ");
}
const vaultDate = (t) => {  // jj/mm/aaaa hh:mm, comme la télé
  if (!t) return "—";
  const d = new Date(t * 1000), p = (n) => String(n).padStart(2, "0");
  return `${p(d.getDate())}/${p(d.getMonth() + 1)}/${d.getFullYear()} ${p(d.getHours())}:${p(d.getMinutes())}`;
};
const vaultRow = (title, hint, ctl) => `<div class="setting-row"><div class="grow"><b>${esc(title)}</b>${hint ? `<div class="hint">${esc(hint)}</div>` : ""}</div>${ctl || ""}</div>`;

function vaultHtml() {
  const v = VAULT.st;
  if (!v) return `<p class="muted">${esc(T("Lecture…"))}</p>`;
  if (v.failed) return `<p class="muted">${esc(v.failed)}</p>`;
  const cut = v.interrupted ? `<div class="card">${vaultRow(T("Remise interrompue"), T("La remise du %s a été coupée en route : tout est revenu comme avant, rien n'est perdu. Vous pouvez recommencer.", vaultDate(v.interrupted)))}</div>` : "";
  const waiting = v.pending ? `<div class="card">${vaultRow(T("Code de secours à noter"), T("À confirmer à la télé.") + (v.pending === "create" ? " " + T("Le coffre n'est créé qu'une fois ce code noté.") : ""))}</div>` : "";
  const opened = cut + waiting + (v.opened ? `<div class="card">${vaultRow(T("Coffre ouvert à la télé"), T("À confirmer à la télé."))}</div>` : "");
  const rep = v.report || null, again = rep ? [...(rep.reconnect || []), ...(v.checks || []).filter((x) => x.state === "reconnect").map((x) => x.name)] : [];
  const report = rep ? `<div class="card">${vaultRow(T("Réglages repris"), T("Appareils ajoutés : %d, remplacés : %d, déjà là : %d.", rep.remotes_added || 0, rep.remotes_replaced || 0, rep.remotes_kept || 0) + " " + T("Plans : %d.", rep.plans || 0) + (rep.app_files ? " " + T("Connexions des applis remises : %d.", rep.app_files) : ""))}${
    again.length ? vaultRow(T("À reconnecter (éteint, mot de passe changé ou accès retiré) : %s.", again.join(", ")), "") : ""}${rep.restart ? vaultRow(T("Redémarrez la PS5 pour que la console reprenne son identité."), "") : ""}</div>` : "";
  const send = `<div class="card">${vaultRow(T("Envoyer un coffre à cette console"), T("Le fichier .pbcvault, chiffré. Il s'ouvre ensuite à la télé, avec son mot de passe."), `<label class="secondary small button">${esc(T("Choisir le fichier…"))}<input type="file" id="vault-up" accept=".pbcvault" hidden></label>`)}</div>`;
  const tv = `<div class="card">${vaultRow(T("À la télé seulement"), T("Créer le coffre, l'ouvrir, changer le mot de passe, refaire un code de secours, faire une nouvelle clé ou retirer le coffre : le mot de passe ne passe jamais par le réseau."))}</div>`;
  if (!v.exists) return `<p class="sub">${esc(T("Un fichier chiffré avec vos connexions (NAS, Switch, nuages), vos PS5 jumelées, vos plans et vos réglages. Après une réinitialisation, un mot de passe suffit : rien à retaper. Aujourd'hui, aucun coffre : ces connexions ne sont gardées nulle part ailleurs."))}</p>
    <div class="card">${vaultRow(T("Créer le coffre"), T("À la télé : Paramètres › Coffre."))}${v.fresh ? vaultRow(T("Console neuve"), T("Aucun appareil, aucune PS5 jumelée, aucun plan ici. Si un coffre a été fait avant la réinitialisation, vos NAS, Switch, nuages et réglages peuvent revenir sans rien retaper.")) : ""}</div>${opened}${report}${send}${tv}`;
  const chosen = new Map((v.places || []).map((p) => [p.id, p]));
  const list = (VAULT.places || []).filter((p) => (p.type !== "internal" || p.id.startsWith("peer:")) && p.type !== "switch" && !p.readonly && p.use !== "sync" && !p.same_backups_as);
  for (const p of v.places || []) if (!list.some((x) => x.id === p.id)) list.push(p);
  const places = list.map((p) => {
    const c = chosen.get(p.id), hint = !c ? "" : c.ok ? T("à jour") : c.error ? T(c.error) : T("pas encore copié");
    return vaultRow(p.label || p.id, hint, `<input type="checkbox" data-vault-place="${esc(p.id)}" ${c ? "checked" : ""}>`);
  }).join("");
  return `<p class="sub">${esc(T("Un mot de passe, et vos connexions reviennent après une réinitialisation."))}</p>
    <div class="card">${vaultRow(T("Dernier coffre : %s.", vaultDate(v.at)), vaultContents(v.counts) + (v.stale ? " · " + T("Des changements seront ajoutés dans une minute ou deux.") : "") + (v.error ? " · " + T(v.error) : ""),
      `<button class="secondary small" id="vault-get">${esc(T("Télécharger"))}</button> <button class="secondary small" id="vault-redo">${esc(T("Refaire maintenant"))}</button>`)}</div>
    <div class="tr-label">${esc(T("OÙ LE RANGER"))}</div>
    <p class="sub">${esc(T("Le fichier est chiffré : l'autre PS5 ou le NAS ne peut pas l'ouvrir. Les trois derniers sont gardés, et chaque changement est copié de lui-même. Choisissez au moins un endroit qui survit à une réinitialisation."))}</p>
    ${chosen.size ? "" : `<p class="sub warn">${esc(T("Il n'est rangé que sur cette console : choisissez une clé USB, un NAS ou une autre PS5."))}</p>`}
    <div class="card">${places || vaultRow(T("Aucun endroit pour l'instant"), T("Branchez une clé USB, ajoutez un NAS ou jumelez une autre PS5."))}</div>
    <div class="card">${vaultRow(T("Compte MEGA"), T("MEGA n'a pas de jeton : le coffre contient l'adresse et le mot de passe de votre compte MEGA, chiffrés comme le reste. Vous pouvez l'exclure : il faudra alors vous reconnecter à MEGA après une réinitialisation."), `<input type="checkbox" id="vault-mega" ${v.mega ? "checked" : ""}>`)}</div>
    ${opened}${report}${send}${tv}`;
}

async function vaultLoad(places = true) {
  try {
    VAULT.st = await api("/vault");
    if (places || !VAULT.places) VAULT.places = await api("/places");
  } catch (e) { VAULT.st = { failed: e.status === 404 ? T("Mettez à jour Backup Center (moteur trop ancien)") : e.message }; }
  vaultDraw();
}

function vaultDraw() {
  const box = document.getElementById("vault-box");
  if (!box) return;
  box.innerHTML = vaultHtml();
  const on = (id, fn) => { const el = document.getElementById(id); if (el) el.onclick = fn; };
  const opt = async (b) => { try { await post("/vault/options", b); toast(T("Réglage gardé : le coffre est refait")); } catch (e) { toast(e.message); } vaultLoad(); };
  box.querySelectorAll("[data-vault-place]").forEach((el) => el.onchange = () => opt({ places: [...box.querySelectorAll("[data-vault-place]:checked")].map((x) => x.dataset.vaultPlace) }));
  const mega = document.getElementById("vault-mega");
  if (mega) mega.onchange = async () => {
    if (mega.checked && !(await ask(T("Compte MEGA"), `<p>${esc(T("Le coffre contiendra l'adresse et le mot de passe de votre compte MEGA, chiffrés."))}</p>`, T("Compris dans le coffre")))) { mega.checked = false; return; }
    opt({ mega: mega.checked });
  };
  on("vault-get", async () => {  // le jeton reste dans l'en-tête, jamais dans l'adresse
    try {
      const r = await fetch("/api/v2/vault/file", { headers: { "X-PBC-Token": state.token } });
      if (!r.ok) throw new Error(T("erreur %d", r.status));
      const a = document.createElement("a");
      a.href = URL.createObjectURL(await r.blob());
      a.download = VAULT.st.name || "coffre.pbcvault";
      a.click();
      setTimeout(() => URL.revokeObjectURL(a.href), 30000);
    } catch (e) { toast(e.message); }
  });
  on("vault-redo", async () => {
    let j;
    try { j = await post("/vault/refresh", {}); } catch (e) { toast(e.message); return; }
    toast(T("Le coffre est refait et copié…"));
    for (let i = 0; i < 60 && document.getElementById("vault-box"); i++) {
      await new Promise((r) => setTimeout(r, 1000));
      let s;
      try { s = await api("/vault"); } catch (e) { continue; }
      if (!s.job || s.job.id !== j.job || s.job.state === "done" || s.job.state === "failed") { if (s.job && s.job.error) toast(T(s.job.error)); break; }
    }
    vaultLoad();
  });
  const up = document.getElementById("vault-up");
  if (up) up.onchange = async () => {
    const f = up.files[0];
    if (!f) return;
    if (f.size > 4 * 1024 * 1024) { toast(T("ce fichier est trop gros pour un coffre")); return; }
    try {
      const r = await fetch("/api/v2/vault/upload", { method: "PUT", body: f, headers: { "X-PBC-Token": state.token } });
      const j = await r.json().catch(() => ({}));
      if (!r.ok) throw new Error(j.error ? T(j.error) : T("erreur %d", r.status));
      await ask(T("Coffre envoyé"), `<p>${esc(T("Ouvrez-le à la télé : Paramètres › Coffre › Reprendre mes réglages."))}</p>`, T("Fermer"), "");
    } catch (e) { toast(e.message); }
    up.value = "";
  };
}

// Le bloc à poser dans une page de réglages ; l'état se lit à l'affichage.
function vaultView() { setTimeout(() => vaultLoad(), 0); return `<h2>${esc(T("Coffre"))}</h2><div id="vault-box">${vaultHtml()}</div>`; }
// Messages du moteur montrés ici, pour les catalogues ; jamais appelée.
// eslint-disable-next-line no-unused-vars
function vaultTexts() { return [T("à faire à la télé : le mot de passe ne passe jamais par le réseau"), T("une demande du coffre est déjà en cours"), T("un coffre existe déjà"), T("pas encore de coffre"), T("ce coffre n'est plus ouvert : recommencez"), T("dites si c'est la même console ou une autre"), T("le calcul du coffre n'a pas abouti : réessayez"), T("le coffre n'a pas pu être écrit"), T("écriture du coffre impossible"), T("le coffre écrit ne se relit pas"), T("les réglages sont trop gros pour un coffre"), T("ce fichier n'est pas un coffre, ou il est incomplet"), T("ce coffre vient d'une version plus récente : mettez l'appli à jour"), T("ce coffre est refusé : réglage de protection hors limites"), T("mot de passe ou code de secours incorrect"), T("ce coffre a été modifié ou abîmé : rien n'a été remis"), T("mot de passe trop court : 12 caractères au moins"), T("trop d'essais : attendez %d s"), T("cette PS5 est éteinte : le coffre y sera copié à son retour"), T("cet endroit n'est pas là : le coffre y sera copié à son retour"), T("l'endroit n'a pas répondu"), T("relecture différente"), T("endroit inconnu"), T("fichier introuvable"), T("ce code a déjà été confirmé"), T("rien à confirmer : recommencez"), T("hasard indisponible : réessayez"), T("cette sauvegarde complète ne contient pas de coffre"), T("ce coffre n'a pas d'identité de console"), T("la console de ce coffre répond encore sur le réseau : choisissez « C'est une autre console »"), T("les appareils n'ont pas pu être remis : rien n'a changé"), T("les plans n'ont pas pu être remis : rien n'a changé"), T("les réglages n'ont pas pu être remis : rien n'a changé"), T("l'identité de la console n'a pas pu être remise : rien n'a changé"), T("moteur en cours d'arrêt"), T("fichier incomplet"), T("disque en lecture seule ?"), T("écriture impossible"), T("connexion impossible"), T("lecture seule")]; }
