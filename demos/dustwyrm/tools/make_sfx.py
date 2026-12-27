#!/usr/bin/env python3
"""Generates every sound of the demo from scratch (noise, sines, envelopes).
Nothing is sampled or copied from anywhere. Needs numpy and ffmpeg (libvorbis).

    python3 tools/make_sfx.py   # writes sfx/*.ogg
"""
import os
import subprocess
import sys
import tempfile
import wave

import numpy as np

SR = 32000
rng = np.random.default_rng(7)
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "sfx")


def t_of(sec):
    return np.arange(int(SR * sec)) / SR


def noise(sec):
    return rng.standard_normal(int(SR * sec))


def fft_filter(x, lo=None, hi=None, slope=4.0):
    """Smooth band filter in the frequency domain (circular, so loops stay seamless)."""
    n = len(x)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    spec = np.fft.rfft(x)
    g = np.ones_like(f)
    if lo:
        g *= 1.0 / (1.0 + (lo / np.maximum(f, 1e-3)) ** slope)
    if hi:
        g *= 1.0 / (1.0 + (np.maximum(f, 1e-3) / hi) ** slope)
    return np.fft.irfft(spec * g, n)


def norm(x, peak=0.9):
    m = np.max(np.abs(x))
    return x / m * peak if m > 0 else x


def env_ad(n, a, d):
    t = np.arange(n) / SR
    e = np.minimum(t / max(a, 1e-4), 1.0) * np.exp(-t / d)
    return e


def fade(x, ms=8):
    k = int(SR * ms / 1000)
    x = x.copy()
    x[:k] *= np.linspace(0, 1, k)
    x[-k:] *= np.linspace(1, 0, k)
    return x


def save(name, x, q=3):
    x = np.clip(x, -1, 1)
    pcm = (x * 32767).astype("<i2")
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tf:
        path = tf.name
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())
    os.makedirs(OUT, exist_ok=True)
    dst = os.path.join(OUT, name + ".ogg")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", path, "-c:a", "libvorbis", "-q:a", str(q), dst], check=True)
    os.unlink(path)
    print(name, os.path.getsize(dst) // 1024, "KB")


def pickup():
    t = t_of(0.45)
    x = np.sin(2 * np.pi * 1318 * t) * env_ad(len(t), 0.002, 0.11)
    x += 0.6 * np.sin(2 * np.pi * 1976 * t) * env_ad(len(t), 0.002, 0.08)
    x += 0.3 * np.sin(2 * np.pi * 2637 * t) * env_ad(len(t), 0.002, 0.05)
    x += 0.15 * fft_filter(noise(0.45), 5000, 9000) * env_ad(len(t), 0.001, 0.02)
    return fade(norm(x, 0.55))


def surge():
    n = 0.8
    t = t_of(n)
    sweep = np.sin(2 * np.pi * (70 + 120 * t / n) * t)
    w = fft_filter(noise(n), 400, 3500) * (np.sin(np.pi * t / n) ** 1.5)
    x = 0.5 * sweep * np.sin(np.pi * t / n) + 1.2 * w
    return fade(norm(x, 0.7), 20)


def dive():
    n = 1.1
    t = t_of(n)
    thud = np.sin(2 * np.pi * (90 * np.exp(-t * 3.0) + 38) * t) * np.exp(-t * 4.5)
    hiss = fft_filter(noise(n), 800, 6000) * np.exp(-t * 3.2) * np.minimum(t / 0.05, 1)
    x = 1.0 * thud + 0.5 * hiss
    return fade(norm(x, 0.8), 15)


def thud():
    n = 0.7
    t = t_of(n)
    body = np.sin(2 * np.pi * (70 * np.exp(-t * 9.0) + 30) * t) * np.exp(-t * 6.0)
    grit = fft_filter(noise(n), 300, 3500) * np.exp(-t * 9.0) * np.minimum(t / 0.01, 1)
    x = 1.0 * body + 0.45 * grit
    return fade(norm(x, 0.85), 10)


def kill():
    n = 0.7
    t = t_of(n)
    x = np.sin(2 * np.pi * 110 * t) * env_ad(len(t), 0.003, 0.14)
    x += 0.5 * np.sin(2 * np.pi * 165 * t) * env_ad(len(t), 0.003, 0.2)
    x += 0.4 * np.sin(2 * np.pi * 880 * t) * env_ad(len(t), 0.003, 0.3)
    x += 0.2 * np.sin(2 * np.pi * 1320 * t) * env_ad(len(t), 0.003, 0.4)
    x += 0.3 * fft_filter(noise(n), 300, 2500) * env_ad(len(t), 0.002, 0.07)
    return fade(norm(x, 0.7), 10)


def death():
    n = 2.0
    t = t_of(n)
    boom = np.sin(2 * np.pi * (140 * np.exp(-t * 2.2) + 32) * t) * np.exp(-t * 1.6)
    debris = fft_filter(noise(n), 60, 1400) * np.exp(-t * 2.0)
    crack = fft_filter(noise(n), 1200, 7000) * np.exp(-t * 14.0)
    x = 1.0 * boom + 0.9 * debris + 0.4 * crack
    return fade(norm(x, 0.9), 20)


def ui():
    t = t_of(0.12)
    x = np.sin(2 * np.pi * 740 * t) * env_ad(len(t), 0.001, 0.025)
    x += 0.4 * np.sin(2 * np.pi * 1110 * t) * env_ad(len(t), 0.001, 0.02)
    return fade(norm(x, 0.5), 4)


def rumble():
    n = 6.0
    t = t_of(n)
    base = fft_filter(noise(n), 25, 160, 3.0)
    grit = fft_filter(noise(n), 160, 700) * (0.5 + 0.5 * np.sin(2 * np.pi * 3 * t))
    sub = np.sin(2 * np.pi * 36 * t) * (0.6 + 0.4 * np.sin(2 * np.pi * (1 / 6.0) * 2 * t))
    x = 1.0 * norm(base) + 0.25 * norm(grit) + 0.35 * sub
    return norm(x, 0.8)


def wind():
    n = 10.0
    t = t_of(n)
    w = fft_filter(noise(n), 250, 2600, 3.0)
    lfo = 0.55 + 0.45 * np.sin(2 * np.pi * 2 / n * t + 1.0) * np.sin(2 * np.pi * 3 / n * t)
    return norm(w * lfo, 0.7)


def music():
    # Slow pad over four chords, 8 s each, wrapped so the loop is seamless.
    n = 32.0
    total = int(SR * n)
    out = np.zeros(total)
    chords = [(146.83, 220.0, 293.66, 349.23), (116.54, 233.08, 293.66, 349.23), (130.81, 196.0, 261.63, 329.63), (98.0, 196.0, 233.08, 293.66)]
    tt = np.arange(total) / SR
    for ci, ch in enumerate(chords):
        center = (ci * 8.0 + 4.0) * SR
        idx = np.arange(total)
        d = np.minimum(np.abs(idx - center), total - np.abs(idx - center)) / SR
        e = np.exp(-(d / 3.4) ** 2)
        for fi, f in enumerate(ch):
            det = 1.0 + 0.002 * (fi - 1.5)
            for h, a in ((1, 1.0), (2, 0.35), (3, 0.18)):
                out += e * a * np.sin(2 * np.pi * f * det * h * tt + fi) * (0.5 if fi == 0 else 0.3)
    # slow plucked notes on a pentatonic scale
    scale = [293.66, 349.23, 392.0, 440.0, 523.25, 587.33]
    for k in range(10):
        start = int(rng.uniform(0, n - 3.0) * SR)
        f = scale[rng.integers(len(scale))]
        L = int(SR * 2.4)
        tp = np.arange(L) / SR
        pl = np.sin(2 * np.pi * f * tp) * np.exp(-tp / 0.7) + 0.3 * np.sin(2 * np.pi * 2 * f * tp) * np.exp(-tp / 0.3)
        out[start:start + L] += 0.12 * pl[: total - start]
    out = fft_filter(out, 50, 2600, 2.0)
    return norm(out, 0.6)


def storm():
    n = 3.0
    t = t_of(n)
    x = fft_filter(noise(n), 100, 900) * (0.4 + 0.6 * np.sin(np.pi * t / n))
    return fade(norm(x, 0.6), 50)


if __name__ == "__main__":
    for name, fn in [("pickup", pickup), ("surge", surge), ("dive", dive), ("kill", kill), ("death", death), ("ui", ui),
                     ("rumble", rumble), ("wind", wind), ("music", music), ("storm", storm), ("thud", thud)]:
        save(name, fn())
