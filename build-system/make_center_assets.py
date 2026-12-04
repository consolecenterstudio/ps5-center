#!/usr/bin/env python3
"""Images et sons de l'appli PS5 Center (assets/), au même format que ceux de Backup Center :
  logo.rgba          128×128, l'icône A4 détourée (le fond bleu nuit devient transparent), en-tête « P5IM »
  device-ps5.rgba    256×256, la PS5 de l'illustration de Backup Center (cartes des consoles)
  sound-*.wav        effets d'interface : les mêmes que Backup Center (make_sounds.py)
  music.wav          « Néon », la musique retenue le 23/11 (make_center_music.py), mono 24 kHz

Usage : make_center_assets.py <dossier de sortie>
"""
import shutil, struct, subprocess, sys
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
BS = ROOT / "build-system"


def rgba(img, path):
    path.write_bytes(struct.pack("<4I", 0x4d493550, img.width, img.height, 1) + img.tobytes())


def logo(out):
    src = Image.open(ROOT / "app-center/artwork/icon-A4.png").convert("RGB")
    # Recadré sur les plaques (avec leur lueur), carré.
    l, t, r, b = 150, 90, 1070, 1170
    c = max(r - l, b - t)
    cx, cy = (l + r) // 2, (t + b) // 2
    src = src.crop((cx - c // 2, cy - c // 2, cx + c // 2, cy + c // 2)).resize((128, 128), Image.LANCZOS)
    bg = (1, 1, 48)  # fond de l'icône
    px = []
    for r_, g_, b_ in (src.get_flattened_data() if hasattr(src, "get_flattened_data") else src.getdata()):
        a = max(0.0, min(1.0, (max(r_, g_, b_) - 60) / 150.0))
        k = 1.0 / a if a > 0.02 else 0.0
        px.append((min(255, int((r_ - bg[0]) * k + bg[0])) if a else 0, min(255, int((g_ - bg[1]) * k + bg[1])) if a else 0,
                   min(255, int((b_ - bg[2]) * k + bg[2])) if a else 0, int(a * 255)))
    img = Image.new("RGBA", (128, 128))
    img.putdata(px)
    rgba(img, out / "logo.rgba")


def ps5(out):
    im = Image.open(ROOT / "app/artwork/devices/storage-internal.png").convert("RGBA")
    im = im.crop(im.getbbox())
    k = 256 / max(im.width, im.height)
    im = im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS)
    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    canvas.alpha_composite(im, ((256 - im.width) // 2, (256 - im.height) // 2))
    rgba(canvas, out / "device-ps5.rgba")


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    logo(out)
    ps5(out)
    subprocess.run([sys.executable, str(BS / "make_sounds.py"), str(out / "sons-bc")], check=True, stdout=subprocess.DEVNULL)
    for p in sorted((out / "sons-bc").glob("sound-*.wav")):
        (out / p.name).write_bytes(p.read_bytes())
    shutil.rmtree(out / "sons-bc")
    subprocess.run([sys.executable, str(BS / "make_center_music.py"), str(out / "music.wav")], check=True)
    for p in sorted(out.glob("*")):
        if p.is_file():
            print(f"[center-assets] {p.name} {p.stat().st_size}")


if __name__ == "__main__":
    main()
