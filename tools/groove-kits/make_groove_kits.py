#!/usr/bin/env python3
"""
make_groove_kits.py - synthesises the Music OS "Groove Kits" drum one-shots,
renders swung demo loops and writes matching LMMS beat templates.

Every sound is generated from scratch with oscillators, noise and filters in
this script. No third-party recordings are used, so the output is original
work released under CC0 1.0 (public domain), which is compatible with the
GPL-licensed LMMS code base.

Usage:  python3 make_groove_kits.py <lmms-repo-root>
Needs:  numpy, scipy, and ffmpeg (with libvorbis) on PATH.
"""

import os
import subprocess
import sys
import tempfile
import wave

import numpy as np
from scipy import signal

SR = 44100
RNG = np.random.default_rng(20261216)  # fixed seed: output is reproducible


# --------------------------------------------------------------------------
# Building blocks
# --------------------------------------------------------------------------

def t_axis(seconds):
    return np.arange(int(seconds * SR)) / SR


def env_exp(seconds, decay, attack=0.0005):
    t = t_axis(seconds)
    e = np.exp(-t / max(decay, 1e-5))
    a = int(attack * SR)
    if a > 0:
        e[:a] *= np.linspace(0, 1, a)
    return e


def noise(seconds):
    return RNG.uniform(-1, 1, int(seconds * SR))


def sweep_sine(seconds, f_start, f_end, sweep_time, phase=0.0):
    t = t_axis(seconds)
    f = f_end + (f_start - f_end) * np.exp(-t / sweep_time)
    return np.sin(2 * np.pi * np.cumsum(f) / SR + phase)


def filt(x, kind, freq, order=2, q=None):
    nyq = SR / 2
    if kind == "bp":
        lo, hi = freq
        sos = signal.butter(order, [lo / nyq, min(hi / nyq, 0.99)], btype="band", output="sos")
    else:
        sos = signal.butter(order, min(freq / nyq, 0.99), btype=kind, output="sos")
    return signal.sosfilt(sos, x)


def peak(x, freq, gain_db, q=1.0):
    """Simple peaking EQ (RBJ cookbook)."""
    a = 10 ** (gain_db / 40)
    w0 = 2 * np.pi * freq / SR
    alpha = np.sin(w0) / (2 * q)
    b = [1 + alpha * a, -2 * np.cos(w0), 1 - alpha * a]
    den = [1 + alpha / a, -2 * np.cos(w0), 1 - alpha / a]
    return signal.lfilter(b, den, x)


def drive(x, amount):
    if amount <= 0:
        return x
    return np.tanh(x * (1 + amount)) / np.tanh(1 + amount)


def crush(x, bits=12, down=2):
    """Lo-fi: sample-and-hold downsampling plus bit reduction."""
    y = np.repeat(x[::down], down)[: len(x)]
    q = 2 ** (bits - 1)
    return np.round(y * q) / q


def fade_out(x, ms=6):
    n = min(len(x), int(ms / 1000 * SR))
    x = x.copy()
    x[-n:] *= np.linspace(1, 0, n)
    return x


def trim(x, threshold_db=-70):
    thr = 10 ** (threshold_db / 20) * np.max(np.abs(x))
    idx = np.nonzero(np.abs(x) > thr)[0]
    end = idx[-1] + int(0.01 * SR) if len(idx) else len(x)
    return fade_out(x[: min(end, len(x))])


def normalize(x, db=-1.0):
    m = np.max(np.abs(x))
    return x if m == 0 else x / m * 10 ** (db / 20)


def metal(seconds, base=1.0):
    """808-style metallic source: six detuned square waves."""
    t = t_axis(seconds)
    freqs = np.array([205.3, 304.4, 369.6, 522.7, 540.0, 800.0]) * base
    return sum(signal.square(2 * np.pi * f * t + RNG.uniform(0, 6.28)) for f in freqs) / 6


# --------------------------------------------------------------------------
# Instruments
# --------------------------------------------------------------------------

def kick(f0=160, f1=48, sweep=0.035, decay=0.32, click=0.5, sat=1.5, length=0.6, sub=0.0):
    body = sweep_sine(length, f0, f1, sweep) * env_exp(length, decay)
    if sub:
        body += sub * np.sin(2 * np.pi * f1 * t_axis(length)) * env_exp(length, decay * 1.4, 0.01)
    c = filt(noise(length), "bp", (1500, 6000)) * env_exp(length, 0.004) * click
    return drive(body + c, sat)


def bass_808(note_hz=49.0, decay=1.4, glide_from=None, sat=0.8, length=2.2):
    f0 = glide_from if glide_from else note_hz * 2.6
    x = sweep_sine(length, f0, note_hz, 0.018) * env_exp(length, decay, 0.001)
    x = drive(x, sat)
    x += filt(noise(length), "bp", (2000, 7000)) * env_exp(length, 0.003) * 0.25
    return x


def snare(tone=190, tone_decay=0.07, noise_decay=0.16, bright=7000, body=0.6, snap=1.0,
          sat=0.8, length=0.5):
    t = t_axis(length)
    shell = (np.sin(2 * np.pi * tone * t) + 0.5 * np.sin(2 * np.pi * tone * 1.6 * t)) \
        * env_exp(length, tone_decay) * body
    wires = filt(noise(length), "bp", (1200, bright)) * env_exp(length, noise_decay, 0.001) * snap
    crack = filt(noise(length), "hp", 3000) * env_exp(length, 0.006) * 0.6
    return drive(shell + wires + crack, sat)


def clap(spread=0.011, bursts=4, tail=0.18, centre=1300, length=0.55):
    n = noise(length)
    e = np.zeros(int(length * SR))
    for i in range(bursts):
        start = int(i * spread * SR * RNG.uniform(0.8, 1.2))
        seg = env_exp(length, 0.006 if i < bursts - 1 else tail, 0.0003)
        e[start:] += seg[: len(e) - start] * (0.8 if i < bursts - 1 else 1.0)
    x = filt(n * e, "bp", (centre * 0.6, centre * 3.2))
    return peak(x, centre, 4, 1.2)


def hat(open_=False, decay=None, tone=1.0, length=None, brightness=7000):
    decay = decay or (0.32 if open_ else 0.045)
    length = length or (0.9 if open_ else 0.25)
    src = metal(length, tone) * 0.7 + noise(length) * 0.3
    x = filt(filt(src, "bp", (brightness * 0.9, 16000), 2), "hp", 6500, 2)
    return x * env_exp(length, decay, 0.0004)


def shaker(length=0.22, decay=0.05, attack=0.012):
    x = filt(noise(length), "bp", (4500, 14000), 3)
    return x * env_exp(length, decay, attack)


def rim(freq=1700, length=0.12):
    t = t_axis(length)
    x = np.sin(2 * np.pi * freq * t) * env_exp(length, 0.012)
    x += signal.sawtooth(2 * np.pi * freq * 0.53 * t) * env_exp(length, 0.008) * 0.4
    x += filt(noise(length), "hp", 4000) * env_exp(length, 0.003) * 0.7
    return filt(x, "hp", 300)


def clave(freq=2450, length=0.15):
    t = t_axis(length)
    return np.sin(2 * np.pi * freq * t) * env_exp(length, 0.025, 0.0002)


def cowbell(length=0.5, decay=0.12):
    t = t_axis(length)
    x = signal.square(2 * np.pi * 540 * t) + signal.square(2 * np.pi * 800 * t)
    x = filt(x, "bp", (450, 3500), 2)
    return x * (0.6 * env_exp(length, 0.02) + 0.4 * env_exp(length, decay))


def tom(freq=120, decay=0.22, length=0.7):
    x = sweep_sine(length, freq * 1.6, freq, 0.04) * env_exp(length, decay)
    x += filt(noise(length), "bp", (200, 2500)) * env_exp(length, 0.02) * 0.25
    return drive(x, 0.6)


def conga(freq=330, decay=0.16, slap=0.3, length=0.5):
    t = t_axis(length)
    x = sweep_sine(length, freq * 1.25, freq, 0.012) * env_exp(length, decay)
    x += 0.3 * np.sin(2 * np.pi * freq * 2.3 * t) * env_exp(length, decay * 0.3)
    x += filt(noise(length), "bp", (1500, 6000)) * env_exp(length, 0.005) * slap
    return x


def log_drum(freq=98, length=0.9):
    t = t_axis(length)
    x = sweep_sine(length, freq * 1.08, freq, 0.03) * env_exp(length, 0.32, 0.002)
    x += 0.35 * np.sin(2 * np.pi * freq * 3.01 * t) * env_exp(length, 0.08)
    return drive(x, 1.2)


def tambourine(length=0.35):
    jingles = metal(length, 2.6) * 0.5 + noise(length) * 0.5
    x = filt(jingles, "bp", (6000, 15000), 2)
    return x * env_exp(length, 0.09, 0.003)


def vinyl_crackle(seconds=8.0):
    n = int(seconds * SR)
    x = filt(RNG.normal(0, 0.012, n), "bp", (300, 6000))   # hiss
    for pos in RNG.integers(0, n - 200, int(seconds * 22)):
        amp = RNG.uniform(0.05, 0.6)
        click = RNG.uniform(-1, 1, 40) * np.exp(-np.arange(40) / 6) * amp
        x[pos:pos + 40] += click
    x = filt(x, "lp", 9000)
    rumble = np.sin(2 * np.pi * 0.55 * np.arange(n) / SR) * 0.004
    return x + rumble


def lofi(x, cutoff=4200, bits=11, down=2, sat=1.2):
    return filt(crush(drive(x, sat), bits, down), "lp", cutoff, 2)


# --------------------------------------------------------------------------
# Kits  (kit folder -> {file stem: (render function, vibe tags)})
# --------------------------------------------------------------------------

KITS = {
    "boom-bap": {
        "description": "Dusty, punchy 90s hip-hop kit. Hard knocking kick, cracking snare.",
        "sounds": {
            "kick_knock": lambda: lofi(kick(150, 52, 0.03, 0.30, 0.7, 2.2), 7000, 13, 1, 0.8),
            "kick_dusty": lambda: lofi(kick(130, 47, 0.04, 0.38, 0.4, 1.6), 3800, 11, 2, 1.0),
            "snare_crack": lambda: lofi(snare(200, 0.06, 0.15, 8000, 0.7, 1.0, 1.4), 8000, 12, 1, 0.6),
            "snare_fat": lambda: lofi(snare(165, 0.09, 0.22, 6000, 0.9, 0.8, 1.0), 6000, 12, 2, 0.8),
            "snare_ghost": lambda: lofi(snare(210, 0.04, 0.07, 6500, 0.4, 0.5, 0.4), 6000, 12, 2) * 0.5,
            "rim_wood": lambda: lofi(rim(1600), 7000, 12, 1),
            "hat_closed": lambda: lofi(hat(False, 0.04, 0.95), 9000, 12, 1, 0.5),
            "hat_open": lambda: lofi(hat(True, 0.22, 0.95), 9000, 12, 1, 0.5),
            "shaker": lambda: lofi(shaker(), 9000, 12, 1),
        },
    },
    "lofi": {
        "description": "Soft, warm and dusty. Muffled kicks and snares for chill beats.",
        "sounds": {
            "kick_pillow": lambda: lofi(kick(110, 45, 0.05, 0.30, 0.15, 0.8), 2200, 10, 3, 0.8),
            "kick_tape": lambda: lofi(kick(125, 50, 0.04, 0.26, 0.3, 1.4), 3000, 11, 2, 1.2),
            "snare_soft": lambda: lofi(snare(185, 0.07, 0.18, 4500, 0.6, 0.6, 0.5), 3200, 10, 3, 0.6),
            "snare_brush": lambda: lofi(shaker(0.5, 0.16, 0.02) * 0.7 + snare(180, 0.05, 0.1, 4000, 0.4, 0.3, 0.3, 0.5) * 0.6, 3600, 10, 2),
            "rim_click": lambda: lofi(rim(1450), 3500, 10, 3),
            "hat_muted": lambda: lofi(hat(False, 0.03, 0.9, brightness=6000), 5200, 10, 2),
            "hat_open_soft": lambda: lofi(hat(True, 0.18, 0.9, brightness=6000), 5200, 10, 2),
            "shaker_soft": lambda: lofi(shaker(0.25, 0.06, 0.02), 5000, 10, 2),
            "vinyl_crackle_loop": lambda: vinyl_crackle(8.0) * 3.0,
        },
    },
    "trap-808": {
        "description": "Modern trap: long 808s in several keys, crisp claps and hats for rolls.",
        "sounds": {
            "808_C": lambda: bass_808(65.41, 1.5),
            "808_D#": lambda: bass_808(38.89, 1.5),
            "808_F": lambda: bass_808(43.65, 1.4),
            "808_G": lambda: bass_808(49.00, 1.3),
            "808_A#_distorted": lambda: bass_808(58.27, 1.1, sat=4.0),
            "kick_punch": lambda: kick(190, 55, 0.022, 0.20, 0.9, 2.5, 0.45),
            "snare_trap": lambda: snare(230, 0.05, 0.14, 11000, 0.6, 1.1, 1.8),
            "clap_wide": lambda: clap(0.010, 4, 0.20, 1400),
            "hat_tick": lambda: hat(False, 0.025, 1.1, brightness=8500),
            "hat_closed": lambda: hat(False, 0.05, 1.05, brightness=8000),
            "hat_open": lambda: hat(True, 0.28, 1.05),
            "rim_snap": lambda: rim(1900),
        },
    },
    "house": {
        "description": "Four-on-the-floor house and disco kit with a solid, warm low end.",
        "sounds": {
            "kick_909ish": lambda: kick(220, 50, 0.025, 0.35, 0.8, 1.8, 0.7, sub=0.2),
            "kick_deep": lambda: kick(160, 44, 0.04, 0.45, 0.4, 1.0, 0.8, sub=0.35),
            "clap_house": lambda: clap(0.012, 4, 0.25, 1200),
            "snare_tight": lambda: snare(220, 0.04, 0.1, 9000, 0.5, 1.0, 0.8),
            "hat_closed": lambda: hat(False, 0.05, 1.0),
            "hat_open": lambda: hat(True, 0.38, 1.0),
            "ride": lambda: hat(True, 0.9, 0.78, 1.8, 5000) * 0.8,
            "shaker": lambda: shaker(0.25, 0.055, 0.015),
            "tambourine": lambda: tambourine(),
        },
    },
    "funk": {
        "description": "Tight, dry live-style kit for funk, neo-soul and R&B grooves.",
        "sounds": {
            "kick_tight": lambda: kick(140, 58, 0.02, 0.16, 0.6, 1.2, 0.4),
            "kick_round": lambda: kick(120, 52, 0.03, 0.24, 0.35, 0.9, 0.5),
            "snare_crisp": lambda: peak(snare(240, 0.05, 0.13, 10000, 0.7, 1.0, 0.7), 900, 3),
            "snare_ghost": lambda: snare(240, 0.03, 0.06, 8000, 0.3, 0.5, 0.3) * 0.45,
            "sidestick": lambda: rim(1750),
            "hat_closed": lambda: hat(False, 0.05, 0.85, brightness=6500),
            "hat_half_open": lambda: hat(True, 0.11, 0.85, 0.5, 6500),
            "hat_open": lambda: hat(True, 0.26, 0.85, brightness=6500),
            "tom_high": lambda: tom(190, 0.18),
            "tom_low": lambda: tom(105, 0.26),
            "cowbell": lambda: cowbell(),
            "tambourine": lambda: tambourine(),
        },
    },
    "afro-latin": {
        "description": "Hand percussion for afrobeats, amapiano, reggaeton and latin grooves.",
        "sounds": {
            "conga_high": lambda: conga(340, 0.15, 0.35),
            "conga_low": lambda: conga(220, 0.2, 0.25),
            "conga_slap": lambda: conga(360, 0.06, 0.9),
            "bongo_high": lambda: conga(520, 0.09, 0.4),
            "bongo_low": lambda: conga(400, 0.11, 0.35),
            "clave": lambda: clave(),
            "cowbell": lambda: cowbell(0.4, 0.09),
            "shaker": lambda: shaker(0.2, 0.045, 0.01),
            "log_drum": lambda: log_drum(98),
            "kick_soft": lambda: kick(120, 50, 0.04, 0.25, 0.25, 0.8, 0.5),
            "rim": lambda: rim(1650),
        },
    },
}

# Vibe tags for each kit folder (written to data/vibes/factory.vibes)
KIT_VIBES = {
    "boom-bap": "groovy, punchy, dusty, hip-hop, retro, warm",
    "lofi": "lofi, warm, soft, dusty, chill, mellow",
    "trap-808": "hard, punchy, dark, trap, modern, heavy",
    "house": "groovy, bouncy, dance, bright, energetic, house",
    "funk": "groovy, funky, tight, live, dry, bright",
    "afro-latin": "groovy, bouncy, organic, latin, afro, percussion",
}


# --------------------------------------------------------------------------
# Grooves: 16-step patterns with velocities (0 = off). Swing delays every
# second 16th note by a fraction of a 16th when rendering audio loops.
# --------------------------------------------------------------------------

def p(s):
    """'x' = 100, 'X' = 127 accent, 'o' = 60 soft, 'g' = 35 ghost, '.' = rest."""
    table = {"X": 127, "x": 100, "o": 60, "g": 35, ".": 0}
    s = s.replace(" ", "")
    assert len(s) == 16, s
    return [table[c] for c in s]


GROOVES = [
    {
        "name": "Boom Bap", "kit": "boom-bap", "bpm": 90, "swing": 0.58, "bars": 2,
        "notes": "Classic head-nod beat. Kick on 1 and the 'and' of 3, ghost snares fill the gaps.",
        "tracks": [
            ("kick_knock", [p("X... .... x.x. ...."), p("X... .... x... ..o.")]),
            ("snare_crack", [p(".... X... .... X..."), p(".... X... .... X...")]),
            ("snare_ghost", [p(".... ...g .g.. ...."), p(".... ...g .... .g.g")]),
            ("hat_closed", [p("x.o. x.o. x.o. x.o."), p("x.o. x.o. x.o. x.x.")]),
            ("hat_open", [p(".... .... .... ...."), p(".... .... .... ..x.")]),
        ],
    },
    {
        "name": "Lo-fi Chill", "kit": "lofi", "bpm": 78, "swing": 0.62, "bars": 2,
        "notes": "Lazy, swung and soft. Pair it with a warm keys or pad preset.",
        "tracks": [
            ("kick_pillow", [p("x... .... ..x. ...."), p("x... ...o ..x. ....")]),
            ("snare_soft", [p(".... x... .... x..."), p(".... x... .... x...")]),
            ("rim_click", [p(".... .... .... ..o."), p(".... .... ...o ....")]),
            ("hat_muted", [p("x.o. x.o. x.o. xoo."), p("x.o. x.o. x.o. x.o.")]),
            ("shaker_soft", [p("..g. ..g. ..g. ..g."), p("..g. ..g. ..g. ..g.")]),
        ],
    },
    {
        "name": "Trap Bounce", "kit": "trap-808", "bpm": 140, "swing": 0.5, "bars": 2,
        "notes": "Half-time trap: clap on 3, 808 carries the low end, hats roll into the turnaround.",
        "tracks": [
            ("808_F", [p("X... .... ..x. ...."), p("X... ...x .... x...")]),
            ("kick_punch", [p("x... .... ..x. ...."), p("x... ...x .... x...")]),
            ("clap_wide", [p(".... .... X... ...."), p(".... .... X... ....")]),
            ("hat_closed", [p("x.x. x.x. x.x. x.x."), p("x.x. x.x. x.xx xxxx")]),
            ("hat_open", [p(".... .... .... ..x."), p(".... .... .... ....")]),
        ],
    },
    {
        "name": "House Groove", "kit": "house", "bpm": 124, "swing": 0.54, "bars": 2,
        "notes": "Four on the floor with off-beat open hats and a shuffled shaker.",
        "tracks": [
            ("kick_909ish", [p("X... x... X... x..."), p("X... x... X... x...")]),
            ("clap_house", [p(".... X... .... X..."), p(".... X... .... X...")]),
            ("hat_open", [p("..x. ..x. ..x. ..x."), p("..x. ..x. ..x. ..x.")]),
            ("hat_closed", [p("o... o... o... o..."), p("o... o... o... o.o.")]),
            ("shaker", [p("gogo gogo gogo gogo"), p("gogo gogo gogo gogo")]),
        ],
    },
    {
        "name": "Funk Pocket", "kit": "funk", "bpm": 102, "swing": 0.56, "bars": 2,
        "notes": "Syncopated kick, busy ghost notes and 16th hats that breathe.",
        "tracks": [
            ("kick_tight", [p("X..x ..x. .x.. ...."), p("X..x ..x. ..x. .x..")]),
            ("snare_crisp", [p(".... X... .... X..."), p(".... X... .... X...")]),
            ("snare_ghost", [p(".g.. ..g. g..g .g.g"), p(".g.. ..g. g... .ggg")]),
            ("hat_closed", [p("xoxo xoxo xoxo xo.o"), p("xoxo xoxo xoxo xoxo")]),
            ("hat_open", [p(".... .... .... ..x."), p(".... .... .... ....")]),
        ],
    },
    {
        "name": "Afro Bounce", "kit": "afro-latin", "bpm": 106, "swing": 0.55, "bars": 2,
        "notes": "Afrobeats-style bounce: 3-3-2 kick, clave lock, congas talking back.",
        "tracks": [
            ("kick_soft", [p("x..x ..x. x..x ..x."), p("x..x ..x. x..x ..x.")]),
            ("rim", [p(".... x... .... x..."), p(".... x... .... x..x")]),
            ("clave", [p("x..x ..x. ..x. x..."), p("x..x ..x. ..x. x...")]),
            ("conga_high", [p("..o. .o.. ..o. .oo."), p("..o. .o.. ..o. .o..")]),
            ("conga_low", [p(".... ...o .... ...o"), p(".... ...o .... o..o")]),
            ("shaker", [p("xoox xoox xoox xoox"), p("xoox xoox xoox xoox")]),
            ("log_drum", [p(".... .... .... ...."), p("..x. .... x... ....")]),
        ],
    },
]


# --------------------------------------------------------------------------
# Output helpers
# --------------------------------------------------------------------------

def write_ogg(path, x, quality=7):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    pcm = (np.clip(x, -1, 1) * 32767).astype(np.int16)
    if pcm.ndim == 1:
        pcm = np.stack([pcm, pcm], axis=1)
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tmp:
        wav_path = tmp.name
    with wave.open(wav_path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wav_path, "-c:a", "libvorbis",
                    "-q:a", str(quality), "-map_metadata", "-1", "-fflags", "+bitexact",
                    "-flags:a", "+bitexact", path], check=True)
    os.unlink(wav_path)


def render_loop(groove, sounds):
    step = 60.0 / groove["bpm"] / 4
    bars = groove["bars"]
    total = int((bars * 16 * step + 2.0) * SR)
    out = np.zeros((total, 2))
    pans = {}
    for i, (name, _) in enumerate(groove["tracks"]):
        pans[name] = 0.0 if any(k in name for k in ("kick", "808", "snare", "clap", "log")) \
            else [-0.35, 0.3, -0.2, 0.25, 0.15][i % 5]
    for name, bar_patterns in groove["tracks"]:
        smp = sounds[name]
        pan = pans[name]
        gains = (np.cos((pan + 1) * np.pi / 4), np.sin((pan + 1) * np.pi / 4))
        for b in range(bars):
            for s, vel in enumerate(bar_patterns[b % len(bar_patterns)]):
                if not vel:
                    continue
                pos = (b * 16 + s) * step
                if s % 2 == 1:
                    pos += (groove["swing"] - 0.5) * 2 * step
                pos += RNG.normal(0, 0.003) if "hat" in name or "shaker" in name else 0
                start = max(0, int(pos * SR))
                gain = (vel / 127) ** 1.6
                seg = smp[: total - start] * gain
                out[start:start + len(seg), 0] += seg * gains[0]
                out[start:start + len(seg), 1] += seg * gains[1]
    # loop-wrap: fold the tail after the last bar back to the start so it loops cleanly
    loop_len = int(bars * 16 * step * SR)
    tail = out[loop_len:]
    out = out[:loop_len]
    out[: len(tail)] += tail[: loop_len]
    out = np.tanh(out * 1.3) / np.tanh(1.3)  # gentle bus glue
    return normalize(out, -1.0)


NOTE_ELDATA = (
    '<eldata fwet="0" ftype="0" fres="0.5" fcut="14000">'
    + "".join(
        f'<{e} lspd="0.1" ctlenvamt="0" lpdel="0" pdel="0" amt="0" hold="0.5" syncmode="0" '
        'userwavefile="" latt="0" sustain="0.5" lamt="0" lshp="0" lspd_denominator="4" '
        'lspd_numerator="4" x100="0" rel="0.1" dec="0.5" att="0"/>'
        for e in ("elvol", "elcut", "elres"))
    + "</eldata>")


def xml_escape(s):
    return s.replace("&", "&amp;").replace('"', "&quot;").replace("<", "&lt;").replace(">", "&gt;")


def mix_volume(name):
    """Starting mix level per sound so the beat sits around -6 dBFS without clipping."""
    for key, vol in (("808", 46), ("kick", 72), ("log_drum", 55), ("snare_ghost", 60), ("snare", 60),
                     ("clap", 62), ("rim", 50), ("clave", 40), ("conga", 50), ("hat", 40),
                     ("shaker", 36), ("tambourine", 40), ("cowbell", 35)):
        if key in name:
            return round(vol * 0.7)
    return round(55 * 0.7)


def write_template(path, groove):
    ticks_bar = 192
    tracks_xml = []
    for name, bar_patterns in groove["tracks"]:
        notes = []
        for b in range(groove["bars"]):
            for s, vel in enumerate(bar_patterns[b % len(bar_patterns)]):
                if vel:
                    pos = b * ticks_bar + s * 12
                    notes.append(f'<note len="-192" key="57" vol="{round(vel / 127 * 100)}" pos="{pos}" pan="0"/>')
        src = f"groove-kits/{groove['kit']}/{name}.ogg"
        tracks_xml.append(f"""
            <track type="0" muted="0" name="{xml_escape(name)}" solo="0">
              <instrumenttrack pitch="0" vol="{mix_volume(name)}" mixch="0" pan="0" basenote="57" usemasterpitch="1" pitchrange="1">
                <instrument name="audiofileprocessor">
                  <audiofileprocessor interp="1" reversed="0" looped="0" sframe="0" lframe="0" eframe="1" src="{xml_escape(src)}" amp="100" stutter="0"/>
                </instrument>
                {NOTE_ELDATA}
                <chordcreator chordrange="1" chord="0" chord-enabled="0"/>
                <arpeggiator arpdir="0" arpgate="100" arptime_denominator="4" syncmode="0" arp-enabled="0" arprange="1" arptime_numerator="4" arpmode="0" arp="0" arptime="100"/>
                <midiport inputchannel="0" fixedinputvelocity="-1" outputcontroller="0" outputchannel="1" fixedoutputvelocity="-1" readable="0" fixedoutputnote="-1" outputprogram="1" writable="0" basevelocity="127" inputcontroller="0"/>
                <fxchain numofeffects="0" enabled="0"/>
              </instrumenttrack>
              <pattern type="0" muted="0" steps="{16 * groove['bars']}" name="{xml_escape(name)}" pos="0" len="{ticks_bar * groove['bars']}">
                {''.join(notes)}
              </pattern>
            </track>""")
    loops = 4
    bbtcos = "".join(
        f'<bbtco len="{ticks_bar * groove["bars"]}" muted="0" name="{xml_escape(groove["name"])}" usestyle="1" '
        f'pos="{i * ticks_bar * groove["bars"]}"/>' for i in range(loops))
    doc = f"""<?xml version="1.0"?>
<!DOCTYPE lmms-project>
<lmms-project type="song" version="1.0" creator="LMMS" creatorversion="1.2.0">
  <head timesig_denominator="4" bpm="{groove['bpm']}" masterpitch="0" mastervol="100" timesig_numerator="4"/>
  <song>
    <trackcontainer visible="1" width="600" height="300" type="song" x="6" y="5" maximized="0" minimized="0">
      <track type="1" muted="0" name="{xml_escape(groove['name'])} beat" solo="0">
        <bbtrack>
          <trackcontainer visible="1" width="580" height="300" type="bbtrackcontainer" x="610" y="5" maximized="0" minimized="0">{''.join(tracks_xml)}
          </trackcontainer>
        </bbtrack>
        {bbtcos}
      </track>
    </trackcontainer>
    <mixer visible="1" width="561" height="332" x="10" y="314" maximized="0" minimized="0">
      <mixerchannel num="0" muted="0" volume="1" name="Master" soloed="0">
        <fxchain numofeffects="0" enabled="0"/>
      </mixerchannel>
    </mixer>
    <ControllerRackView visible="0" width="258" height="142" x="608" y="307" maximized="0" minimized="0"/>
    <pianoroll visible="0" width="640" height="480" x="1" y="1" maximized="0" minimized="0"/>
    <automationeditor visible="0" width="640" height="400" x="56" y="255" maximized="0" minimized="0"/>
    <projectnotes visible="0" width="640" height="400" x="1" y="1" maximized="0" minimized="0"><![CDATA[<p><b>{xml_escape(groove['name'])}</b> ({groove['bpm']} BPM, Music OS Groove Kits)</p><p>{xml_escape(groove['notes'])}</p><p>Tip: velocities are already set for accents and ghost notes. Right-click a step to change its volume.</p>]]></projectnotes>
    <timeline lp0pos="0" lp1pos="{ticks_bar * groove['bars']}" lpstate="1"/>
    <controllers/>
  </song>
</lmms-project>
"""
    with open(path, "w", encoding="utf-8") as f:
        f.write(doc)


def main(root):
    sample_root = os.path.join(root, "data", "samples", "groove-kits")
    loop_root = os.path.join(root, "data", "samples", "groove-loops")
    tmpl_root = os.path.join(root, "data", "projects", "templates")
    rendered = {}
    for kit, info in KITS.items():
        rendered[kit] = {}
        for stem, fn in info["sounds"].items():
            x = fn()
            x = filt(x, "hp", 18)  # remove DC / sub-rumble
            x = normalize(trim(x) if "loop" not in stem else x, -1.0)
            rendered[kit][stem] = x
            write_ogg(os.path.join(sample_root, kit, f"{stem}.ogg"), x)
            print(f"  {kit}/{stem}.ogg  {len(x) / SR:.2f}s")
    for g in GROOVES:
        loop = render_loop(g, rendered[g["kit"]])
        slug = g["name"].lower().replace(" ", "_").replace("-", "")
        write_ogg(os.path.join(loop_root, f"{slug} - {g['bpm']} BPM.ogg"), loop)
        write_template(os.path.join(tmpl_root, f"Groove - {g['name']}.mpt"), g)
        print(f"  loop + template: {g['name']}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else ".")
