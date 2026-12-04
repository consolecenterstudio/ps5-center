# Contributing to PS5 Center

Thanks for helping. The project is young and moves fast; the most useful contributions right now are:

1. **Bug reports** with clear steps (use the issue form).
2. **Translations** — 19 languages are supported; native speakers who can review wording are very welcome.
3. **Setup reports** — how many consoles, which drives and storage setups work for you.
4. **Code** — small, focused pull requests. Please open an issue first for anything larger than a fix.

## Principles every change follows

- **Protect first.** Nothing on a console or a disk is deleted or overwritten without an explicit confirmation. Moves remove the original only after a checked copy. A running game is never touched.
- **TV and web together.** Every feature and option ships on both, with the same wording and order.
- **Same controls as PS5 Backup Center.** L1 / R1, L3, □, R3 and the touchpad mean the same thing in both apps.
- **Detected, not hard-coded.** Consoles, disks and installed tools are detected; nothing is assumed about a setup.
- **Plain words.** User-facing text says what happens, in short sentences. No jargon on screen.
- **Credit everything.** Third-party code must be compatible with AGPL-3.0 and listed in the app's acknowledgements.

## Building

Requirements: macOS or Linux, the PS5 Payload SDK and LLVM/Clang (see `toolchain/`), Python 3.

```sh
engine/build-host.sh                  # the official build and test process
```

Preview the TV app on a Mac (reads a console's engine, read-only):

```sh
./app-center/build-preview.sh
```

The web UI is plain HTML/CSS/JS in `engine/web/center/` — no build step.

## Repository layout

| Folder | What |
|---|---|
| `engine/` | The engine shared with PS5 Backup Center: consoles, games, installs, players, web server, API |
| `engine/web/center/` | PS5 Center web UI (served by the engine) and `nouveautes.json` (what's new) |
| `app-center/` | TV app (native PS5 app, `PPSA99951`) |
| `build-system/` | Build scripts |
| `docs/` | Plan, studies, references |

## Pull requests

- One topic per PR; describe the change from the user's side.
- Add your entry to `engine/web/center/nouveautes.json`.
- Attach TV and web screenshots for anything visible.
- By contributing you agree that your work is licensed under AGPL-3.0-or-later.

## Code of conduct

Be kind and specific. See [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md).
