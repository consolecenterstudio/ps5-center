// PS5 Center 0.4 « Jouer » (prototype) : la page servie en https par le moteur (port 52374) ; voir engine/src/play/play.hpp.
"use strict";
let L = {};
const T = (k, ...a) => { let s = L[k] || k, i = 0; return s.replace(/%[sd]/g, () => String(a[i++] ?? "")); };
const $ = (id) => document.getElementById(id);
const say = (text) => { $("st").textContent = text; };
const warn = (text) => { $("msg").textContent = text; };
async function lang() {
  const want = (new URLSearchParams(location.search).get("lang") || navigator.language || "fr").replace("_", "-");
  for (const c of [want, want.split("-")[0]]) {
    if (!c || c.startsWith("fr")) return;
    try { const r = await fetch("/play/i18n/" + encodeURIComponent(c) + ".json"); if (r.ok) { L = await r.json(); document.documentElement.lang = c; return; } } catch (e) {}
  }
}
// Le mouvement du téléphone (quand il en a) : gyroscope (mrad/s), accélération avec la gravité (milli-g), orientation
// (quaternion × 10 000). Vide sur un ordinateur : la PS5 garde alors une manette immobile.
const MOTION = {};
let motionOn = false;
const onMotion = (e) => {
  const r = e.rotationRate || {}, a = e.accelerationIncludingGravity || {}, rad = (d) => Math.round(((d || 0) * Math.PI / 180) * 1000), g = (v) => Math.round(((v || 0) / 9.81) * 1000);
  Object.assign(MOTION, { gx: rad(r.beta), gy: rad(r.gamma), gz: rad(r.alpha), ax: g(a.x), ay: g(a.y), az: g(a.z) });
};
const onOrient = (e) => {
  if (e.alpha === null) return;
  const [x, y, z] = [e.beta, e.gamma, e.alpha].map((d) => (d || 0) * Math.PI / 360);  // demi-angles, ordre Z-X-Y
  const cx = Math.cos(x), sx = Math.sin(x), cy = Math.cos(y), sy = Math.sin(y), cz = Math.cos(z), sz = Math.sin(z);
  const q = [sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz, cx * cy * sz + sx * sy * cz, cx * cy * cz - sx * sy * sz];
  Object.assign(MOTION, { ox: Math.round(q[0] * 1e4), oy: Math.round(q[1] * 1e4), oz: Math.round(q[2] * 1e4), ow: Math.round(q[3] * 1e4) });
};
// Seulement pendant une partie de joueur, onglet visible : arrêtés à « Couper », à la fermeture et en arrière-plan.
function motionStop() {
  if (!motionOn) return;
  motionOn = false;
  removeEventListener("devicemotion", onMotion);
  removeEventListener("deviceorientation", onOrient);
  for (const k of Object.keys(MOTION)) delete MOTION[k];
}
function motionGo() {
  if (motionOn || document.hidden) return;
  motionOn = true;
  addEventListener("devicemotion", onMotion);
  addEventListener("deviceorientation", onOrient);
}
function motionStart() {
  // iOS demande la permission, après un geste ; ailleurs, les événements arrivent seuls.
  if (window.DeviceMotionEvent && typeof DeviceMotionEvent.requestPermission === "function") DeviceMotionEvent.requestPermission().then((r) => { if (r === "granted") motionGo(); }, () => {});
  else if (window.DeviceMotionEvent) motionGo();
}
// Les vibrations de la PS5, sur la manette du navigateur (Chrome, Edge) : la PS5 ne dit que les changements ; la page
// rejoue l'effet toutes les 150 ms tant qu'il n'est pas à zéro.
const RUMBLE = { left: 0, right: 0, timer: 0 };
function rumbleNow() {
  const g = (navigator.getGamepads ? [...navigator.getGamepads()] : []).find((x) => x && x.vibrationActuator);
  if (g) g.vibrationActuator.playEffect("dual-rumble", { duration: 200, strongMagnitude: RUMBLE.left / 255, weakMagnitude: RUMBLE.right / 255 }).catch(() => {});
}
function rumbleStop() { clearInterval(RUMBLE.timer); RUMBLE.timer = 0; RUMBLE.left = RUMBLE.right = 0; }
function buzz(left, right) {  // le rejeu ne tourne que tant que la vibration n'est pas à zéro, onglet visible
  RUMBLE.left = left; RUMBLE.right = right;
  if (!left && !right) { rumbleStop(); return; }
  rumbleNow();
  if (!RUMBLE.timer && !document.hidden) RUMBLE.timer = setInterval(rumbleNow, 150);
}
function pad() {  // la première manette : boutons (masque), deux sticks (−32768…32767), gâchettes (0…255)
  const g = (navigator.getGamepads ? [...navigator.getGamepads()] : []).find((x) => x);
  if (!g) return null;
  let b = 0;
  g.buttons.forEach((x, i) => { if (x.pressed && i < 31) b |= 1 << i; });
  const ax = g.axes.map((v) => Math.round(v * 32767)), trig = (i) => Math.round(((g.buttons[i] || {}).value || 0) * 255);
  return { b, lx: ax[0] || 0, ly: ax[1] || 0, rx: ax[2] || 0, ry: ax[3] || 0, l2: trig(6), r2: trig(7), ...MOTION };
}
// C16 : les réglages gardés sur cet appareil (la qualité de la prochaine partie, les chiffres, le pavé tactile).
const esc = (s) => String(s).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
const PHONE = !!(window.matchMedia && matchMedia("(pointer: coarse)").matches);
function prefs() { try { return JSON.parse(localStorage.getItem("pc_play") || "{}") || {}; } catch (e) { return {}; } }
function savePrefs(x) { try { localStorage.setItem("pc_play", JSON.stringify(x)); } catch (e) {} }
const QUAL = { q: [540, 720, 1080], fps: [30, 60], kbps: [0, 5000, 10000, 15000, 25000] };
function quality() {  // celle choisie ici, sinon celle de PS5 Center (?q=), sinon 720p · 30 (le moteur borne tout)
  const x = prefs(), u = new URLSearchParams(location.search).get("q");
  const q = QUAL.q.includes(x.q) ? x.q : /^(1080|720|540)$/.test(u || "") ? Number(u) : 720;
  return { q, fps: x.fps === 60 ? 60 : 30, kbps: QUAL.kbps.includes(x.kbps) ? x.kbps : 0 };
}
const qualText = (x) => x.q + "p · " + x.fps;
function qualityPanel(now) {
  const cur = quality(), box = $("qp");
  const row = (label, key, vals, fmt) => `<div class="row" role="group" aria-label="${esc(label)}"><span class="k">${esc(label)}</span>${vals.map((v) => `<button type="button" data-k="${key}" data-v="${v}" aria-pressed="${cur[key] === v}">${esc(fmt(v))}</button>`).join("")}</div>`;
  box.innerHTML = row(T("Définition"), "q", QUAL.q, (v) => v + "p") + row(T("Images par seconde"), "fps", QUAL.fps, String)
    + row(T("Débit"), "kbps", QUAL.kbps, (v) => (v ? T("%s Mb/s", String(v / 1000)) : T("Auto")))
    + `<small>${esc(T("Gardé sur cet appareil ; vaut pour la prochaine partie."))}</small>` + (now ? `<small>${esc(T("Cette partie : %s", qualText(now)))}</small>` : "");
  box.querySelectorAll("[data-k]").forEach((b) => b.onclick = () => { const x = prefs(); x[b.dataset.k] = Number(b.dataset.v); savePrefs(x); qualityPanel(now); });
}
// C16 : le pavé tactile, comme sur la DualSense : deux doigts au plus (identifiant, x 0…1919, y 0…1079) ; toucher sans
// glisser = le clic du pavé (bouton 17 de la Gamepad API), envoyé 120 ms.
const TOUCH = { list: new Map(), next: 0, click: 0 };
const touchList = () => [...TOUCH.list.values()].slice(0, 2).map((x) => [x.id, x.x, x.y]);
function touchClear(el) { TOUCH.list.clear(); TOUCH.click = 0; if (el) el.classList.remove("on"); }
function touchpad(el) {
  const at = (e) => { const r = el.getBoundingClientRect(), f = (v) => Math.min(1, Math.max(0, v)); return [Math.round(f((e.clientX - r.left) / r.width) * 1919), Math.round(f((e.clientY - r.top) / r.height) * 1079)]; };
  el.onpointerdown = (e) => {
    e.preventDefault();
    if (TOUCH.list.size >= 2) return;
    try { el.setPointerCapture(e.pointerId); } catch (err) {}
    const [x, y] = at(e);
    TOUCH.list.set(e.pointerId, { id: TOUCH.next, x, y, x0: e.clientX, y0: e.clientY, t0: performance.now() });
    TOUCH.next = (TOUCH.next + 1) % 128;
    el.classList.add("on");
  };
  el.onpointermove = (e) => { const f = TOUCH.list.get(e.pointerId); if (f) [f.x, f.y] = at(e); };
  const up = (e) => {
    const f = TOUCH.list.get(e.pointerId);
    if (!f) return;
    TOUCH.list.delete(e.pointerId);
    if (e.type === "pointerup" && performance.now() - f.t0 < 250 && Math.hypot(e.clientX - f.x0, e.clientY - f.y0) < 12) TOUCH.click = performance.now() + 120;
    if (!TOUCH.list.size) el.classList.remove("on");
  };
  el.onpointerup = up;
  el.onpointercancel = up;
}
// C16 : la liaison en mots (aller-retour : Excellente ≤ 20 ms, Bonne ≤ 40, Jouable ≤ 80, Faible au-delà).
const level = (ms) => (!ms ? ["", T("Mesure…")] : ms <= 20 ? ["ok", T("Excellente liaison")] : ms <= 40 ? ["ok", T("Bonne liaison")] : ms <= 80 ? ["mid", T("Liaison jouable")] : ["bad", T("Liaison faible")]);
// C29b : un petit formulaire sous le titre (nom, code court) ; rend la valeur tapée.
function form(label, value, okText, upper) {
  return new Promise((resolve) => {
    const f = $("ask");
    f.innerHTML = "";
    const l = document.createElement("label"), i = document.createElement("input"), b = document.createElement("button");
    l.textContent = label; i.value = value || ""; i.maxLength = upper ? 6 : 32; i.autocomplete = "off"; b.textContent = okText; b.type = "submit";
    if (upper) { i.style.textTransform = "uppercase"; i.style.letterSpacing = "0.2em"; }
    l.htmlFor = i.id = "ask-in";
    f.append(l, i, b);
    i.focus();
    f.onsubmit = (e) => { e.preventDefault(); const v = i.value.trim(); if (!v) return; f.innerHTML = ""; resolve(upper ? v.toUpperCase() : v); };
  });
}
const JOIN_ERR = () => ({ locked: T("La salle est fermée pour l'instant."), refused: T("L'hôte n'a pas accepté."), code: T("Code inconnu : vérifiez-le."),
  wait: T("Trop de codes faux : réessayez dans 10 minutes."), invite: T("Cette invitation a expiré ou a été retirée."), busy: T("Trop de demandes en même temps : réessayez plus tard.") });
// Une demande : le nom que la personne donne (gardé dans ce navigateur), puis l'attente de l'accord (3 min au plus).
async function join(q) {
  let name = "";
  try { name = localStorage.getItem("pc-play-name") || ""; } catch (e) {}
  for (;;) {
    if (!q) q = "c=" + encodeURIComponent(await form(T("J'ai un code :"), "", T("Rejoindre"), true));
    name = await form(T("Votre nom (vu par l'hôte) :"), name, T("Demander à rejoindre"), false);
    try { localStorage.setItem("pc-play-name", name); } catch (e) {}
    warn("");
    let j = {};
    try { const r = await fetch("/play/join?" + q + "&n=" + encodeURIComponent(name)); j = await r.json(); } catch (e) { j = { error: "invite" }; }
    if (j.error) { warn(JOIN_ERR()[j.error] || JOIN_ERR().invite); if (j.error === "code") { q = ""; continue; } return ""; }
    say(T("En attente de l'accord de l'hôte…"));
    for (let n = 0; n < 90; n++) {  // toutes les 2 s, 3 min au plus
      await new Promise((r) => setTimeout(r, 2000));
      let w = {};
      try { w = await (await fetch("/play/join/wait?r=" + encodeURIComponent(j.wait))).json(); } catch (e) { continue; }
      if (w.ticket) { say(""); return w.ticket; }
      if (w.error) { say(""); warn(JOIN_ERR()[w.error] || JOIN_ERR().refused); return ""; }
    }
    say(""); warn(T("Pas de réponse de l'hôte : réessayez."));
    return "";
  }
}
async function main() {
  await lang();
  $("ti").textContent = T("Jouer dans la page (essai)");
  $("fs").textContent = T("Plein écran");
  let frames = 0, ts = 0, ready = false, lastPad = "", watch = false, playing = false;
  document.title = "PS5 Center · " + T("Jouer dans la page (essai)");
  $("fs").onclick = () => { const v = $("v"); (v.requestFullscreen || v.webkitRequestFullscreen || (() => {})).call(v); };
  // C16 : la barre : Qualité (la prochaine partie), Chiffres (la ligne de liaison), Pavé tactile (joueur seulement).
  const Q = quality(), pf = prefs();
  let hudOn = typeof pf.hud === "boolean" ? pf.hud : !PHONE, padOn = typeof pf.tp === "boolean" ? pf.tp : PHONE;
  $("qb").textContent = T("Qualité : %s", qualText(Q));
  $("hb").textContent = T("Chiffres");
  $("tb").textContent = T("Pavé tactile");
  $("tp").innerHTML = `<div><b>${esc(T("Pavé tactile"))}</b>${esc(T("glisser : un doigt · deux doigts à la fois"))}<br>${esc(T("toucher sans glisser : clic"))}</div>`;
  const qpOpen = (on) => { $("qp").hidden = !on; $("qb").setAttribute("aria-expanded", String(on)); if (on) qualityPanel(Q); };
  $("qb").onclick = () => qpOpen($("qp").hidden);
  document.addEventListener("pointerdown", (e) => { if (!$("qp").hidden && !e.target.closest("#qp, #qb")) qpOpen(false); });
  document.addEventListener("keydown", (e) => { if (e.key === "Escape" && !$("qp").hidden) { qpOpen(false); $("qb").focus(); } });
  const showHud = () => { $("hb").setAttribute("aria-pressed", String(hudOn)); $("hud").hidden = !hudOn || !ready; };
  const showPad = () => { $("tb").setAttribute("aria-pressed", String(padOn)); $("tb").hidden = !playing; $("tp").hidden = !padOn || !playing; if ($("tp").hidden) touchClear($("tp")); };
  $("hb").onclick = () => { hudOn = !hudOn; const x = prefs(); x.hud = hudOn; savePrefs(x); showHud(); };
  $("tb").onclick = () => { padOn = !padOn; const x = prefs(); x.tp = padOn; savePrefs(x); showPad(); };
  touchpad($("tp"));
  if (!window.VideoDecoder || !window.isSecureContext) { warn(T("Ce navigateur ne sait pas décoder la vidéo ici (WebCodecs) : essayez Chrome, Edge ou Safari récent.")); return; }
  let ticket = location.hash.slice(1);
  const invite = new URLSearchParams(location.search).get("i");
  // C29b : une invitation (lien, ou code court tapé ici) devient une demande ; l'hôte l'accepte ou la refuse sur sa télé.
  if (!ticket) ticket = await join(invite ? "i=" + encodeURIComponent(invite) : "");
  if (!ticket) return;
  history.replaceState(null, "", location.pathname + location.search);  // le ticket ne sert qu'une fois
  const cx = $("c").getContext("2d");
  ts = 0; lastPad = "";
  const LINK = { rtt: 0, got: 0, lost: 0, bytes: 0, seen: 0, wGot: 0, wLost: 0, wAt: performance.now(), asked: false };
  const dec = new VideoDecoder({ output: (f) => { cx.drawImage(f, 0, 0, 1280, 720); f.close(); frames++; }, error: () => warn(T("La vidéo n'a pas pu être décodée.")) });
  // Le son : Opus décodé par le navigateur (AudioDecoder), joué à la suite par Web Audio (le navigateur exige un geste d'abord).
  let adec = null, actx = null, ats = 0, at = 0;
  const sound = (a) => {
    if (!window.AudioDecoder || adec) return;
    actx = new (window.AudioContext || window.webkitAudioContext)({ sampleRate: a.rate });
    const resume = () => { if (actx.state !== "running") actx.resume(); };
    ["pointerdown", "keydown"].forEach((e) => document.addEventListener(e, resume));
    if (actx.state !== "running") $("msg").textContent = T("Cliquez dans la page pour entendre le son.");
    actx.onstatechange = () => { if (actx.state === "running" && $("msg").textContent === T("Cliquez dans la page pour entendre le son.")) $("msg").textContent = ""; };
    adec = new AudioDecoder({ error: () => {}, output: (d) => {
      const buf = actx.createBuffer(d.numberOfChannels, d.numberOfFrames, d.sampleRate);
      for (let c = 0; c < d.numberOfChannels; c++) { const ch = new Float32Array(d.numberOfFrames); d.copyTo(ch, { planeIndex: c, format: "f32-planar" }); buf.copyToChannel(ch, c); }
      d.close();
      if (actx.state !== "running") return;
      const src = actx.createBufferSource();
      src.buffer = buf;
      src.connect(actx.destination);
      at = Math.max(at, actx.currentTime + 0.05);  // 50 ms d'avance : sans trou, sans retard qui grossit
      if (at > actx.currentTime + 0.3) at = actx.currentTime + 0.05;
      src.start(at);
      at += buf.duration;
    } });
    adec.configure({ codec: "opus", sampleRate: a.rate, numberOfChannels: a.channels });
  };
  let motionAsked = false;
  document.addEventListener("pointerdown", () => { if (playing && !motionAsked) { motionAsked = true; motionStart(); } });
  document.addEventListener("visibilitychange", () => {
    if (document.hidden) { motionStop(); rumbleStop(); } else if (playing && motionAsked) motionGo();
  });
  say(T("Connexion…"));
  // Le codec : H.265 HDR si l'écran et le décodeur le permettent, sinon H.265, sinon H.264 (demandé à la PS5 au démarrage).
  const can = async (c) => { try { return (await VideoDecoder.isConfigSupported({ codec: c })).supported; } catch (e) { return false; } };
  const hdr = window.matchMedia && matchMedia("(dynamic-range: high)").matches;
  const v = hdr && (await can("hev1.2.4.L120.B0")) ? "hdr" : (await can("hev1.1.6.L120.B0")) ? "hevc" : "avc";
  // C16 : la qualité de cette partie (choisie dans la page, sinon celle de PS5 Center) ; Auto : le moteur choisit le débit.
  const ws = new WebSocket(`wss://${location.host}/play/ws?t=${encodeURIComponent(ticket)}&v=${v}&q=${Q.q}&fps=${Q.fps}` + (Q.kbps ? "&kbps=" + Q.kbps : ""));
  ws.binaryType = "arraybuffer";
  ws.onmessage = (ev) => {
    if (typeof ev.data === "string") {
      const m = JSON.parse(ev.data);
      if (typeof m.pong === "number") { LINK.rtt = Math.max(1, Math.round(performance.now() - m.pong)); return; }  // C16
      if (m.error === "no_session") warn(T("La vidéo de la PS5 n'arrive pas encore : la session Lecture à distance n'est pas finie dans cette version."));
      else if (m.error === "busy") warn(T("Quelqu'un joue déjà dans la page."));
      else if (m.error === "full") warn(T("Déjà 4 spectateurs : réessayez plus tard."));
      else if (m.error === "removed") warn(T("L'hôte vous a retiré de la partie."));
      else if (m.audio) sound(m.audio);
      else if (m.rumble && playing) buzz(m.rumble[0], m.rumble[1]);
      else if (m.codec) { dec.configure({ codec: m.codec, optimizeForLatency: true }); ready = true; watch = m.role === "watch"; playing = !watch; showHud(); showPad(); say((m.source === "test" ? T("Mire d'essai (pas encore la PS5)") : T("En jeu")) + (watch ? " · " + T("Spectateur : la manette ne compte pas") : "")); }
      return;
    }
    const u = new Uint8Array(ev.data);  // 1er octet : 1 = image clé (le moteur commence toujours par une image clé)
    if (u[0] === 2) { if (adec && adec.state === "configured" && u.length > 1) adec.decode(new EncodedAudioChunk({ type: "key", timestamp: (ats += 10000), data: u.subarray(1) })); return; }
    if (ready && u.length > 1) { LINK.got++; LINK.wGot++; LINK.bytes += u.length; if (u[0] !== 1 && dec.decodeQueueSize >= 4) { LINK.lost++; LINK.wLost++; } }  // C16 : une image sautée = perdue
    if (ready && u.length > 1 && (u[0] === 1 || dec.decodeQueueSize < 4)) dec.decode(new EncodedVideoChunk({ type: u[0] === 1 ? "key" : "delta", timestamp: (ts += 33333), data: u.subarray(1) }));
  };
  ws.onclose = () => { say(T("Déconnecté")); playing = false; ready = false; motionStop(); rumbleStop(); clearInterval(padTimer); clearInterval(beatTimer); clearInterval(linkTimer); showHud(); showPad(); $("lost").hidden = true; };
  // C16 : la manette, plus le pavé tactile (et son clic) quand on y touche.
  const padMsg = () => {
    const o = { ...(pad() || {}) }, tl = playing ? touchList() : [];
    if (tl.length) o.t = tl;
    if (TOUCH.click > performance.now()) o.b = (o.b || 0) | (1 << 17);
    return JSON.stringify(o);
  };
  // C16 : toutes les secondes, la ligne de liaison ; toutes les 2 s, un aller-retour (le moteur répond « pong ») ; toutes les
  // 20 s, plus de 5 % d'images perdues en 720p ou 1080p : une seule proposition de baisser la définition (prochaine partie).
  let beat = 0;
  const linkTimer = setInterval(() => {
    if (ws.readyState !== 1 || document.hidden) return;
    if (++beat % 2 === 0) ws.send(JSON.stringify({ ping: Math.round(performance.now()) }));
    const fps = frames - LINK.seen, mbps = (LINK.bytes * 8 / 1e6).toFixed(1);
    LINK.seen = frames; LINK.bytes = 0;
    const [cls, word] = level(LINK.rtt);
    $("hud").querySelector("i").className = cls;
    $("hud").querySelector("span").textContent = [word, LINK.rtt ? T("%d ms", LINK.rtt) : "", ...(PHONE ? [] : [T("%d images/s", fps), T("%s Mb/s", mbps)]), T("perdues : %d", LINK.lost)].filter(Boolean).join(" · ");
    if (performance.now() - LINK.wAt < 20000) return;
    const bad = LINK.wGot >= 100 && LINK.wLost / LINK.wGot > 0.05;
    LINK.wAt = performance.now(); LINK.wGot = LINK.wLost = 0;
    if (!bad || LINK.asked || Q.q <= 540) return;
    LINK.asked = true;
    const lower = Q.q === 1080 ? 720 : 540, box = $("lost");
    box.innerHTML = `<span>${esc(T("Des images se perdent : passer en %dp la prochaine fois ?", lower))}</span><button type="button" data-a="0">${esc(T("Non"))}</button><button type="button" data-a="1">${esc(T("Oui"))}</button>`;
    box.hidden = false;
    box.querySelectorAll("[data-a]").forEach((b) => b.onclick = () => {
      box.hidden = true;
      if (b.dataset.a === "1") { const x = prefs(); x.q = lower; savePrefs(x); warn(T("Gardé : %dp à la prochaine partie.", lower)); }
    });
  }, 1000);
  const padTimer = setInterval(() => {  // la manette : à chaque changement, et au moins une fois par seconde (sinon le moteur coupe)
    if (ws.readyState !== 1) return;
    const p = pad(), s = padMsg();
    $("pad").textContent = p ? T("Manette branchée") : T("Branchez une manette");
    if (s !== lastPad) { ws.send(s); lastPad = s; }
  }, 16);
  const beatTimer = setInterval(() => { if (ws.readyState === 1) ws.send(padMsg()); }, 1000);
}
main();
