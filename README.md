<p align="center">
  <img src="docs/assets/banner-ps5-center.svg" alt="PS5 Center — every PS5 in your home" width="100%">
</p>

English · [Français](docs/readme/README.fr.md) · [Français (Canada)](docs/readme/README.fr-CA.md) · [Español](docs/readme/README.es.md) · [Español (Latinoamérica)](docs/readme/README.es-419.md) · [Português (Brasil)](docs/readme/README.pt-BR.md) · [Português (Portugal)](docs/readme/README.pt-PT.md) · [Deutsch](docs/readme/README.de.md) · [Italiano](docs/readme/README.it.md) · [Nederlands](docs/readme/README.nl.md) · [Polski](docs/readme/README.pl.md) · [Türkçe](docs/readme/README.tr.md) · [Русский](docs/readme/README.ru.md) · [简体中文](docs/readme/README.zh-Hans.md) · [繁體中文](docs/readme/README.zh-Hant.md) · [日本語](docs/readme/README.ja.md) · [한국어](docs/readme/README.ko.md) · [Tiếng Việt](docs/readme/README.vi.md) · [العربية](docs/readme/README.ar.md)

<p align="center">
  <a href="CHANGELOG.md"><img alt="Version" src="https://img.shields.io/badge/version-1.0.0-7cc4ff?style=flat-square&labelColor=0a1729"></a>
  <a href="LICENSE"><img alt="License: AGPL-3.0-or-later" src="https://img.shields.io/badge/license-AGPL--3.0--or--later-3d8bff?style=flat-square&labelColor=0a1729"></a>
  <img alt="Platform: PS5" src="https://img.shields.io/badge/platform-PS5%20(homebrew)-e8f1fb?style=flat-square&labelColor=0a1729">
  <img alt="19 languages" src="https://img.shields.io/badge/languages-19-f0b867?style=flat-square&labelColor=0a1729">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-7cc4ff?style=flat-square&labelColor=0a1729">
</p>

<p align="center">
  <b>Every PS5 in your home from any one of them: remote play, parental controls, installs on several consoles, games, players and health.</b><br>
  One engine on the console, a TV app for the controller, the same interface in any browser. No PC, no extra tool.
</p>

<p align="center">
  <a href="#highlights">Highlights</a> ·
  <a href="#install">Install</a> ·
  <a href="#features">Features</a> ·
  <a href="#how-it-works">How it works</a> ·
  <a href="#compatibility">Compatibility</a> ·
  <a href="#roadmap">Roadmap</a> ·
  <a href="#faq">FAQ</a> ·
  <a href="docs/guides/README.md">Guides</a>
</p>

---

## Your consoles. Your players. One place.

PS5 Center brings all your PS5 consoles together: what each one is playing, every game you own across them, installs on several consoles at once, players and parental controls, a store, a gallery and console health — from your TV or browser. Free software, without a subscription.

## Highlights

- **Remote play** — invite a friend to play on your PS5 with a link, a QR code or a short code: they ask to join, you
  accept, the room locks, and no address is ever shown. And play a PS5 in your browser, with a touchpad under your finger
  on the phone (*Available, turn on in Troubleshooting*).
- **Parental controls that hold** — per player: time per day, time slots, blocked games, parent code. A blocked game is
  closed even when started from the PS5 menu. Extra time is asked for on the TV and granted from a phone.
- **Install on several PS5s at once** — a game or a `.pkg`, tick the consoles, follow every install; a console that is
  off gets it when it comes back.
- **The whole house on one screen** — what each PS5 is playing, by whom, since when, and each one's storage and health.
- **The house recap** — the month or the year of all your PS5s: play time, players, trophies, highlights.
- **The gallery** — crop a capture, trim a clip, never touching the original.

## Why

A home with two or three PS5s quickly becomes a puzzle. Which console has which game? Who played what this week? Is there room for the next install, and on which drive? Is the other console even on? The answers are spread over menus on each console.

PS5 Center answers them from any one of them. It sees the other consoles on your network, lists their games, disks and players, installs a game or a `.pkg` on several at once, and keeps an eye on play time and parental rules — without touching a running game.

It is a sister app of **[PS5 Backup Center](https://github.com/consolecenterstudio/ps5-backup-center)**, part of a small family of free, open-source tools built on the same engine (see the [organisation profile](https://github.com/consolecenterstudio)). The two are distinct apps: each can install the other in one step, and they share the engine underneath.

> [!NOTE]
> **Status: first public release.** The app is used every day on the developer's consoles. Everything listed under *Available* below works today; items marked *Available, turn on in Troubleshooting* work too, once turned on; items marked *Trial* are off by default and turned on in **Troubleshooting**; items marked *Planned* are not in the app yet.

## Features

<table>
<tr>
<td width="50%" valign="top">

### Your PS5 consoles
- **Every console on one screen** — each card shows what is being played, by whom, its storage (internal, USB, extended, M.2) with free and total space, and a *Details* button.
- **Versions at a glance** — the PS5 Backup Center and PS5 Center versions installed on each other console.
- **Health, for each PS5** — temperatures, fan, load and memory with *Read the sensors* and *Read the fan* — *Available, turn on in Troubleshooting* (a plain « sensors off » otherwise), with their curves over 1 h, 24 h or 7 days; time switched on, disks with a space bar.
- **Fans** — the fan threshold (60 to 80 °C), set by PS5 Center itself (*Trial*); turning it off puts the factory setting back.
- **Storage and folders** — every drive of a console with its space, and its folders to browse, read only.
- **In game** — during a game: the game, how long it has run, heat, fan and the frames per second measured by PS5 Center (*Trial*); a banner on the TV on request, with the time and date, and careful alerts, off by default.
- **Engine log** — the last lines of a console's engine, newest first, with search; read only.

</td>
<td width="50%" valign="top">

### Games
- **All your games together** — the games of every PS5, with play time and last backup; search, sort, or one console only.
- **Cover grid** — large covers with the consoles that have each game; the list is still there.
- **Views always visible** — Library, To back up, Organize, Game night, as pills next to the title; □ moves to the next.
- **Move a game to another drive** — space checked first, optional save backup first; the original is removed only after a checked copy.

</td>
</tr>
<tr>
<td valign="top">

### Install anywhere
- **Install on several PS5s** — pick a game, tick your consoles, follow each install on one screen; a console that is off gets the game when it comes back. Stop, restart, saved report.
- **Install a `.pkg` on another PS5** — packages from this console, largest first, with the free space over there; the copy is checked, then the other console installs it. Never during a game over there.
- **Store** — the catalogue, with *Install here* greyed out and the reason when a title came from elsewhere; *Manage this title* hands it to the Store with a simple receipt, nothing changed in the app.
- **Orbit and BlackBox tabs** — the games they downloaded, with covers and filters: back up, move, compress, free up space. Nothing changed on their side.

</td>
<td valign="top">

### Players and family
- **Players** — play sessions by day with times, length and account; totals over 7 and 30 days; *Played this week* on Home with large covers.
- **Parental controls** — per player: time per day, time slots, blocked games, an on-screen reminder, and a parent code asked for every change. A blocked game is closed even when started from the PS5 menu, after a 60-second warning. Changing the console clock does not fool the counter.
- **Back up before playing** — per player, off by default: the save is copied to Backup Center's place before the game starts; at most one copy per 30 minutes and 5 per game and player.
- **Resume, on every PS5** — each player's last game, the PS5 they played on and the state of their save; *Resume…* starts it here or over there. Games only, never an app.
- **Game night** — pick a game and your consoles, see what is missing, start everywhere, then a recap. Starting a game is a *Trial*.
- **House recap** — the month or year of all your PS5s: play time, sessions, games, each player and their favourite game, the record evening, trophies and platinums; on top, the last session (game, length, trophies earned during it).
- **Highlights** — a timeline of first times, platinums and big play-time milestones, all PS5s together.
- **Extra time** — a player asks for it from the TV, a parent grants or refuses it from their phone.

</td>
</tr>
<tr>
<td valign="top">

### Play together
- **Invite to play** — a link, a QR code or a short code; each guest asks to come in, you accept, refuse, remove or block; the room can be locked and no address is ever shown.
- **Play in the page** — *Available, turn on in Troubleshooting*: the PS5 in your browser: *Quality* (540p, 720p or 1080p, 30 or 60 fps, bitrate), *Numbers* (delay, fps, bitrate, lost frames) and a touchpad under your finger on a phone.
- **Link quality** — Excellent, Good, Playable or Weak for each console, and a question before ending your friends' game.
- **Watch another PS5's game** — *Trial*: the player accepts or declines and their controller is never taken; 4 watchers at most; on a weak link, *Watch in 540p*. On the web the game page shows the game; on the TV the picture will come with the PS5's decoder.

</td>
<td valign="top">

### Home, gallery, interface
- **A Home page** — what is being played now, what is left to do, the latest notifications; the touchpad brings you back from anywhere. Each tile can be hidden until it changes.
- **Notifications** — pop-ups, an unread count in the L3 bar, a *To do* card when a serious alert waits; each one can be marked seen or cleared, one by one. Backup Center is suggested once if it is missing.
- **What's new** — after each update, a window shows what it brought, once; a newer version is announced on Home and by a notification.
- **Gallery on the TV** — thumbnails of captures and clips, full-size images with ← →, HDR brought down to SDR; clips show their length and play on the web.
- **Gallery › Edit** — crop a capture into a new image (1:1, 4:3, 9:16, 16:9, zoom), trim a clip into a new video (while it plays on the web, on a timeline with the controller on the TV) and rename your copies; the original is never changed.
- **Get started and Settings** — a first screen shared by both apps on first install, a *Get started* page that says the next step; Settings › General in the natural order (Language, Theme, Sounds, Notifications), themes as thumbnails.
- **Same controls as Backup Center** — L1 / R1 change tab, L3 opens the whole bar, □ next view, R3 Settings; *Cancel* first in every confirmation.
- **TV and web at parity** — phone or computer, right-to-left for Arabic; **19 languages**, 8 themes, sounds.

</td>
</tr>
</table>

## Your notification centre, right on Home

Home shows what each console is playing, what is left to do, the latest notifications and the games played this week. Open a card to see the console or game concerned; hide a tile until something changes.

## Find your way around

- **Home** — What is being played, to-do cards and notifications.
- **House** — Your PS5 consoles only: storage, versions, health, details.
- **Games** — Every game on every console; library, to back up, organize, game night.
- **Players** — Play time, sessions and parental controls.
- **Store** — Catalogue, Orbit and BlackBox.
- **Updates** — Updates of your titles.
- **Friends** — Invitations and playing together.
- **Settings** (R3) — General, sounds, display, behaviour, updates, network, troubleshooting and about.

## Screenshots

| Home | House | Games |
|---|---|---|
| ![Home on the TV](docs/assets/screenshots/en/tv-home.png) | ![House on the TV](docs/assets/screenshots/en/tv-house.png) | ![Games on the TV](docs/assets/screenshots/en/tv-games.png) |
| **Remote play** | **Parental controls** | **Install on several PS5s** |
| ![Invite by link](docs/assets/screenshots/en/web-remote-play-invite.png) | ![A player's rules](docs/assets/screenshots/en/web-parental-controls.png) | ![Install a game](docs/assets/screenshots/en/web-install-several-step2.png) |
| **Players** | **In the browser** | **On a phone** |
| ![Players on the TV](docs/assets/screenshots/en/tv-players.png) | ![Home in the browser](docs/assets/screenshots/en/web-home.png) | ![Home on a phone](docs/assets/screenshots/en/web-phone-home.png) |

More in [Media](docs/media.md) and in the [guides](docs/guides/README.md).

## How it works

```
             ┌──────────────────────────── PS5 ───────────────────────────────┐
  TV app ───►│  Engine (payload, keeps running when the app is closed)        │◄─── Browser
 (PPSA99951) │   ├─ Consoles: discovery, cards, versions, health, disks       │     phone / PC
             │   ├─ Games and players: library, sessions, parental rules      │     port 52372
             │   ├─ Installs: multi-console jobs, .pkg, moves (verified)      │
             │   ├─ Store, gallery, notifications                             │
             │   └─ Same engine as PS5 Backup Center                          │
             └───────────────────┬────────────────────────┬────────────────────┘
                                 ▼                        ▼
                         Other PS5 consoles         USB · extended storage
```

- **The engine is the server.** It serves both the API and the web pages on one fixed port (52372). The TV app is just a client, like your browser: closing it stops neither the web UI nor a running install.
- **Same engine as PS5 Backup Center.** Both apps run on it; each one can install the other, and backups made before playing go to Backup Center's place.
- **Installed stores are detected.** Orbit and BlackBox are recognised when present; nothing is changed on their side.
- **Never touches a running game.** Installs, moves and copies wait, or ask first.

## Install

> [!IMPORTANT]
> PS5 Center is homebrew. It needs a PS5 that can already run homebrew apps and payloads. This project does not provide, document or support any way to get there.

### From ProsperoStore — *planned*
Once the first public release is tagged, PS5 Center (`PPSA99951`) will be submitted to the community [ps5-homebrew-catalog](https://github.com/darkxex/ps5-homebrew-catalog) used by ProsperoStore. Updates will then follow each GitHub release.

### Manual install — *with the first public release*
1. Download `PPSA99951.zip` from the [latest release](https://github.com/consolecenterstudio/ps5-center/releases/latest) and check its SHA-256 (published with the release).
2. Copy the `PPSA99951` folder to your console's homebrew folder and register it with your usual homebrew installer.
3. Launch **PS5 Center** from the home screen. The app starts its engine on its own.
4. On a phone or computer on the same network, open `http://<your-ps5-ip>:52372` and enter the 6-digit pairing code shown on the TV.

### Updates
**Settings › Updates** checks for a new version and installs it. The public update channel opens with the first GitHub release.

## Compatibility

| Area | Status | Notes |
|---|---|---|
| **PS5** | ✅ Available | Requires a compatible native-homebrew environment. The app never patches the system. |
| Other PS5 consoles on the network | ✅ Available | Cards, games, disks, players, installs; a console that is off is served when it returns. |
| Games and `.pkg` installs | ✅ Available | Several consoles at once; moves between drives with a checked copy. |
| Orbit · BlackBox | ✅ Available | Read only on their side; back up, move, compress from PS5 Center. |
| Parental controls | ✅ Available | Time per day, time slots, blocked games, parent code. |
| Health, history, storage and folders | ✅ Available | Curves over 1 h, 24 h or 7 days; folders read only. |
| Sensors and fan (Health) | ✅ Available, turn on in Troubleshooting | Off by default: *Read the sensors*, *Read the fan*. |
| Fan threshold | 🧪 Trial | Off by default; set by PS5 Center itself; turning it off puts the factory setting back. |
| In-game frames per second | 🧪 Trial | Off by default; measured by PS5 Center itself. |
| Play in the page | ✅ Available, turn on in Troubleshooting | Off by default; quality, link numbers, touchpad. |
| Starting a game · Watching another PS5 | 🧪 Trial | Off by default, turned on in Troubleshooting. |
| Switch | ✅ Configuration shown | Its setup and a direct link to adjust it. |

### Works alongside

| Tool | What PS5 Center does with it |
|---|---|
| PS5 Backup Center | Suggested when missing, installed in one step; same engine; backs up saves before playing |
| Orbit · BlackBox | Store tabs showing what they downloaded |

## Tech stack

| Layer | Technology |
|---|---|
| Engine | C++20, PS5 Payload SDK, LLVM/Clang. Runs as a background payload; HTTP API and static web on port 52372. Shared with PS5 Backup Center. |
| TV app | C++20 native PS5 app (`PPSA99951`), based on ps5-native-app-boilerplate; own renderer, Inter font. |
| Web UI | Vanilla JavaScript, HTML and CSS — no framework, no build step, served by the engine. |
| Network | BearSSL (HTTPS), Remote Play stack from chiaki-ng. |
| Images | libwebp, stb_image, zlib. |

## Roadmap

**New in 1.0**: everything from the 0.x versions — consoles, games, installs on several PS5s, players and parental controls, store, gallery, notifications, playing together.

**Coming next**: the public update channel; the *Watch* picture on the TV, with the PS5's decoder, once tested; more of what is in *Trial* today.

**Product family**: PS5 Center and PS5 Backup Center are two distinct apps with their own repositories and versions, built on the same engine.

The 19 languages, eight themes and sounds are already part of PS5 Center.

## Credits and licences

PS5 Center is free software under **AGPL-3.0-or-later**, because in-page play and Remote Play pairing build on chiaki-ng (AGPL-3.0); its sister app PS5 Backup Center stays under GPL-3.0-or-later. It stands on the work of these projects — thank you. The same list is in the app under **Settings › About**.

| Project | Licence | Used for |
|---|---|---|
| [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) | GPL-3.0-or-later | Base of the TV app |
| [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) | GPL-3.0 | Libraries, headers and toolchain |
| [SharpProspero](https://github.com/SvenGDK/SharpProspero) | GPL-3.0 | ELF conversion and app signing |
| [garlic-worker](https://github.com/earthonion/garlic-worker) | GPL-3.0 | Save handling (shared engine) |
| [PS5 Game Compressor](https://github.com/juma-sayeh/PS5-Game-Compressor) | GPL-3.0 | Game compression and moves (shared engine) |
| [chiaki-ng](https://github.com/streetpea/chiaki-ng) | AGPL-3.0 | Remote Play pairing and in-page play |
| [PS5-Suite](https://github.com/manos555555/PS5-Suite) | GPL-3.0 | The idea for the console LED (/dev/icc_indicator); no code reused |
| [BearSSL](https://bearssl.org) | MIT | HTTPS |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | BSD-3-Clause | WebP covers |
| [zlib](https://zlib.net) | zlib | Thumbnail compression |
| [stb_image](https://github.com/nothings/stb) | MIT / public domain | Cover decoding |
| [Inter](https://rsms.me/inter) | SIL OFL 1.1 | Interface font |
| [LLVM / Clang](https://llvm.org) | Apache-2.0 with LLVM exceptions | Compiler |
| [PlayStation-Titles](https://github.com/andshrew/PlayStation-Titles) | MIT | PS4 / PS5 game names |
| [Prospero Patches](https://prosperopatches.com) | Public service | Official icons |

**Thanks also to** Orbit and BlackBox (store ergonomics) and the PS5 homebrew community.

## Contributing

Bug reports, translations and tested setups (how many consoles, which drives) are the most useful contributions right now. Read [CONTRIBUTING.md](CONTRIBUTING.md), then open an [issue](https://github.com/consolecenterstudio/ps5-center/issues/new/choose). Security problems: see [SECURITY.md](SECURITY.md) — please don't open a public issue.

## FAQ

<details><summary><b>Can it damage a game that is being played?</b></summary>

No. Installs, moves and copies never run against a game in progress; a `.pkg` is never installed on a console while it is playing. Moves remove the original only after the copy has been checked.
</details>

<details><summary><b>Do I need PS5 Backup Center too?</b></summary>

No, PS5 Center works on its own. If Backup Center is missing, PS5 Center suggests it once and installs it in one step; it is needed only for *Back up before playing*.
</details>

<details><summary><b>Can a child get around parental controls?</b></summary>

The parent code is asked for every change, Troubleshooting included; *Forgot the code* only works on the TV and erases the code 24 hours later; changing the console clock does not reset the counter; a blocked game is closed even when started from the PS5 menu.
</details>

<details><summary><b>Does it show my address to friends I invite?</b></summary>

No. Invitations use a link, a QR code or a short code, and no address is ever shown. You accept, refuse, remove or block each guest.
</details>

<details><summary><b>Is it really free?</b></summary>

Yes, and open source (AGPL-3.0-or-later). Nothing is locked behind a payment.
</details>

## Changelog

Every version and what it brought: [CHANGELOG.md](CHANGELOG.md) — the same history as **Settings › What's new** in the app.

## Support the developer

PS5 Center is free and will stay free: nothing is locked, everyone gets the same features and updates. It is made by one independent developer, in spare time and on personal consoles. If it helps your home, you can help cover test consoles, drives and tools. Thank you! In the app: the ♥ at the top right, or Settings › Support the project.

### Crypto

| Coin | Network | Address |
|---|---|---|
| BTC | Bitcoin | `16J2KqxzzAwqrbdtsBAXLcfXySH3WEqvas` |
| ETH | Ethereum (ERC20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| BNB | BNB Smart Chain (BEP20) | `0xc8bdccce6d52570e059f58f0f4c5c6199bee298d` |
| SOL | Solana | `EyiGLmxw1b1AZxhVmpfP4cXYGTDuYJaWXonvKww2hDaD` |

Send only on the network listed for each address, otherwise the transfer is lost. Ko-fi and Patreon are coming soon.

### Gifts

Rather give something else? Gift cards (PlayStation Store, Amazon, Steam), a gifted subscription (AI tools, API credits, services) or test hardware are welcome. Send gift codes, gifted subscriptions or a wishlist link to the studio: **consolecenterstudio@gmail.com**. Please never share an account: it is often against the service's rules and risky for you.

### Projects to fund

The next projects, **PS5 Connector** (connectors for NAS, shares and cloud) and more of what is in *Trial* today, will get their own goals and progress gauge, shown here and in the app (Settings › Projects to fund).

### Report a problem

Bugs and ideas: [Issues](https://github.com/consolecenterstudio/ps5-center/issues/new/choose) · questions and thanks: [Discussions](https://github.com/consolecenterstudio/ps5-center/discussions). A ⭐ on the repository helps too.

---

<p align="center">
  <sub>PS5 Center is an independent community project by Console Center Studio, not affiliated with or endorsed by Sony Interactive Entertainment or Nintendo.<br>
  “PlayStation”, “PS5”, “PS4” and “Nintendo Switch” are trademarks of their respective owners.</sub>
</p>
