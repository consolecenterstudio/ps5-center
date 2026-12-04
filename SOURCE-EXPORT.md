Source baseline v1.0.0 (PS5 Center) with the shared engine of PS5 Backup Center 3.3.0. PS5 Center is licensed under AGPL-3.0-or-later; this repository contains the complete corresponding source of the published PPSA99951 package:

- `app-center/` — the PS5 Center TV app (src, package/PPSA99951, artwork);
- `app/` — the TV code shared with PS5 Backup Center that PS5 Center compiles (src, src/generated, assets/fonts, ld, and package/PPSA99950 for the licences and support file it reuses);
- `engine/` — the shared engine (src, web, tools, third_party with their licences);
- `build-system/` — build.py and its data (titles, changelog), and the generators it calls;
- `build.sh`, `BUILDING.md`.

Public differences are build path configuration, public build instructions, and anonymized examples in comments. Official binaries remain the frozen release artifacts. The public build wrapper has syntax validation; a clean cross-build remains to be checked.
