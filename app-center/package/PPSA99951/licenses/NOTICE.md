# PS5 Center — notices

PS5 Center is free software, GPL-3.0-or-later (GPL-3.0.txt). It is the sister app of PS5 Backup Center and uses the
same engine (the one installed with PS5 Backup Center); this package contains no engine.

- `sce_sys/icon0.png`, `sce_sys/pic0.dds`, `sce_sys/pic1.dds`: artwork of the project (icon « A4 »), GPL-3.0-or-later.
  The DDS files are encoded by the project's own BC7 encoder (build-system/make_center_pic0.py).
- `assets/music.wav` (« Néon ») and `assets/sound-*.wav` are synthesized by the project (build-system/make_center_music.py,
  build-system/make_sounds.py), no third-party samples; GPL-3.0-or-later.
- `assets/font.rgba`: glyph atlas of the Inter typeface (SIL Open Font License, Inter-OFL.txt); `assets/fonts/*.ttf`:
  fallback fonts listed with their licenses in the same folder.
- The TV app statically links parts of LLVM libc++, libc++abi and libunwind from the public PS5 payload SDK
  (Apache-2.0 WITH LLVM-exception, LLVM-Apache-2.0-with-exceptions.txt) and the SDK's assert (SDK-assert-BSD.txt).
- stb_truetype and stb_image (public domain / MIT, stb-LICENSE.txt).
