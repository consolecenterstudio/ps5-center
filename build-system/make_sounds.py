#!/usr/bin/env python3
"""Sons de l'app télé (assets/sound-*.wav, assets/music.wav), synthétisés ici, sans aucun échantillon tiers.

Usage : python3 build-system/make_sounds.py <dossier de sortie>

Tout est calculé (sinusoïdes, enveloppes, écho) avec la bibliothèque standard et un tirage fixe :
mêmes fichiers à chaque construction. Œuvre du projet, GPL-3.0-or-later comme le reste.
- interface : WAV 16 bits mono 48 kHz, courts (60 à 600 ms) ;
- musique d'ambiance : boucle de 32 s, WAV 16 bits mono 24 kHz (l'app la double à 48 kHz en lisant).
Les fichiers s'écoutent directement sur le Mac (out/package/sounds/).
"""
from __future__ import annotations

import math
import struct
import sys
import wave
from pathlib import Path

TAU = 2 * math.pi


def note(n: str) -> float:
    """« A4 » → 440 Hz (tempérament égal)."""
    names = {"C": -9, "D": -7, "E": -5, "F": -4, "G": -2, "A": 0, "B": 2}
    semis = names[n[0]] + (1 if "#" in n else -1 if n[1] == "b" else 0)
    octave = int(n[-1])
    return 440.0 * 2 ** ((semis + 12 * (octave - 4)) / 12)


def write(path: Path, data: list[float], rate: int, peak: float) -> None:
    top = max(1e-9, max(abs(x) for x in data))
    k = peak / top
    pcm = b"".join(struct.pack("<h", max(-32767, min(32767, round(x * k * 32767)))) for x in data)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm)


def blip(buf: list[float], rate: int, start: float, f: float, tau: float, amp: float = 1.0,
         harmonics: tuple[tuple[float, float], ...] = ((2.0, 0.2),), attack: float = 0.003) -> None:
    """Note percussive douce : attaque courte, décroissance exponentielle, quelques harmoniques."""
    i0 = int(start * rate)
    n = min(len(buf) - i0, int(tau * 7 * rate))
    for i in range(max(0, n)):
        t = i / rate
        env = amp * min(1.0, t / attack) * math.exp(-t / tau)
        if t > attack and env < 1e-5:
            break
        s = math.sin(TAU * f * t)
        for mult, a in harmonics:
            s += a * math.sin(TAU * f * mult * t) * math.exp(-t / (tau * 0.5))
        buf[i0 + i] += env * s


def fade_out(buf: list[float], rate: int, ms: float) -> list[float]:
    n = min(len(buf), int(ms / 1000 * rate))
    for i in range(n):
        buf[len(buf) - n + i] *= (n - i) / n
    return buf


def ui_sounds(out: Path) -> None:
    r = 48000

    def make(seconds: float) -> list[float]:
        return [0.0] * int(seconds * r)

    # Déplacement : petit « tic » feutré, très court (on l'entend à chaque pas).
    b = make(0.07)
    blip(b, r, 0, 1480, 0.012, harmonics=((2.0, 0.12),), attack=0.0015)
    write(out / "sound-move.wav", fade_out(b, r, 10), r, 0.20)
    # Valider : deux notes montantes (mi → la).
    b = make(0.24)
    blip(b, r, 0.0, note("E6"), 0.045)
    blip(b, r, 0.045, note("A6"), 0.06)
    write(out / "sound-select.wav", fade_out(b, r, 20), r, 0.40)
    # Retour : deux notes descendantes, un peu plus graves et douces.
    b = make(0.2)
    blip(b, r, 0.0, note("A5"), 0.04)
    blip(b, r, 0.045, note("E5"), 0.055)
    write(out / "sound-back.wav", fade_out(b, r, 20), r, 0.32)
    # Message (toast) : cloche douce, deux notes légèrement décalées.
    bell = ((2.0, 0.18), (2.76, 0.08))
    b = make(0.6)
    blip(b, r, 0.0, note("C6"), 0.14, harmonics=bell)
    blip(b, r, 0.06, note("G6"), 0.16, amp=0.8, harmonics=bell)
    write(out / "sound-notify.wav", fade_out(b, r, 60), r, 0.34)
    # Terminé (sauvegarde, restauration…) : arpège majeur montant do-mi-sol-do.
    b = make(0.75)
    for i, n in enumerate(["C6", "E6", "G6", "C7"]):
        blip(b, r, i * 0.07, note(n), 0.16 if i < 3 else 0.26, amp=0.75 if i < 3 else 0.9, harmonics=bell)
    write(out / "sound-success.wav", fade_out(b, r, 80), r, 0.38)
    # Erreur : deux impulsions graves descendantes, rondes (pas de buzzer).
    b = make(0.32)
    low = ((3.0, 0.28), (2.0, 0.1))
    blip(b, r, 0.0, note("D#4"), 0.06, harmonics=low, attack=0.004)
    blip(b, r, 0.11, note("A#3"), 0.08, harmonics=low, attack=0.004)
    write(out / "sound-error.wav", fade_out(b, r, 30), r, 0.42)


def music(out: Path) -> None:
    """Ambiance calme en boucle : nappe de quatre accords (8 s chacun), basse ronde, arpège clair avec écho."""
    r, length, chord_s = 24000, 32.0, 8.0
    total = int(length * r)
    tail = int(6 * r)
    buf = [0.0] * (total + tail)
    chords = [  # la mineur 9 – fa majeur 7 – do majeur 7 – sol 6 (sus)
        (["A3", "C4", "E4", "B4"], "A2", ["A4", "C5", "E5", "B5", "E5", "C5"]),
        (["F3", "A3", "C4", "E4"], "F2", ["A4", "C5", "E5", "F5", "E5", "C5"]),
        (["C3", "G3", "B3", "E4"], "C3", ["G4", "B4", "E5", "G5", "E5", "B4"]),
        (["G3", "B3", "D4", "E4"], "G2", ["G4", "B4", "D5", "E5", "D5", "B4"]),
    ]
    attack, release = 2.0, 2.5
    for ci, (pad, bass, arp) in enumerate(chords):
        t0 = ci * chord_s
        span = chord_s + release
        n = int(span * r)
        i0 = int(t0 * r)
        # Nappe : chaque note = trois sinusoïdes très légèrement désaccordées (largeur, pas de hauteur flottante).
        for nn in pad:
            f = note(nn)
            for det, a in ((1.0, 0.5), (1.0016, 0.3), (0.9984, 0.3)):
                w = TAU * f * det / r
                ph = (sum(map(ord, nn)) * 37 % 97) / 97 * TAU + det  # phases fixes mais différentes
                for i in range(n):
                    t = i / r
                    env = min(1.0, t / attack) if t < chord_s else max(0.0, 1 - (t - chord_s) / release)
                    env *= 0.85 + 0.15 * math.sin(TAU * 0.11 * t + ph)  # respiration lente
                    buf[i0 + i] += 0.05 * a * env * (math.sin(w * i + ph) + 0.12 * math.sin(2 * w * i))
        # Basse : sinusoïde ronde qui suit l'accord.
        fb = note(bass)
        wb = TAU * fb / r
        for i in range(n):
            t = i / r
            env = min(1.0, t / 0.8) if t < chord_s else max(0.0, 1 - (t - chord_s) / 1.2)
            buf[i0 + i] += 0.11 * env * math.sin(wb * i)
        # Arpège : une note par demi-seconde, parfois laissée silencieuse (respiration).
        rest = {3, 7, 10, 14} if ci % 2 else {5, 9, 13, 15}
        for k in range(16):
            if k in rest:
                continue
            blip(buf, r, t0 + k * 0.5, note(arp[k % len(arp)]), 0.35, amp=0.07,
                 harmonics=((2.0, 0.1), (3.0, 0.04)), attack=0.008)
    # Écho (0,75 s, 35 %) pour l'espace.
    d = int(0.75 * r)
    for i in range(d, len(buf)):
        buf[i] += 0.32 * buf[i - d]
    # Boucle sans raccord : la queue (fin de la dernière nappe, échos) revient sur le début.
    for i in range(tail):
        buf[i] += buf[total + i]
    write(out / "music.wav", buf[:total], r, 0.55)


def main() -> None:
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "sounds")
    out.mkdir(parents=True, exist_ok=True)
    ui_sounds(out)
    music(out)
    for p in sorted(out.glob("*.wav")):
        print(f"[sons] {p.name} {p.stat().st_size} octets")


if __name__ == "__main__":
    main()
