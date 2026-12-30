"""Host Python (numpy + wave): synthesize the 8 gameplay placeholder sounds for Project Destruction.

Writes 44.1 kHz, 16-bit mono WAVs to Tools/audio_src/SW_<Name>.wav, one per existing SoundWave
asset under /Game/PD/Audio (SW_Footstep, SW_Land, SW_Gunfire, SW_Reload, SW_Slide, SW_Mantle,
SW_ShellCasing, SW_HeadshotChime). Run Tools/pd_audio_import.py afterwards to import them over
the existing waves; the existing SoundCues (SC_*) keep pointing at the same wave paths.

    python Tools/pd_audio.py
"""
import os
import wave

import numpy as np

SR = 44100
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'audio_src')


def t_axis(n):
    return np.arange(n, dtype=np.float64) / SR


def lowpass(x, k):
    """Moving-average low pass, k samples (odd-ish kernel, 'same' length)."""
    k = max(1, int(k))
    if k <= 1:
        return x
    return np.convolve(x, np.ones(k) / k, mode='same')


def highpass(x, k):
    return x - lowpass(x, k)


def bandpass(x, lo_k, hi_k):
    """Low pass at hi_k samples then high pass at lo_k samples."""
    return highpass(lowpass(x, hi_k), lo_k)


def sweep(t, f0, f1, tau):
    """Sine whose frequency falls from f0 to f1 with time constant tau."""
    f = f1 + (f0 - f1) * np.exp(-t / tau)
    ph = 2.0 * np.pi * np.cumsum(f) / SR
    return np.sin(ph)


def click(rng, n, tau, hp_k=4):
    t = t_axis(n)
    return highpass(rng.standard_normal(n), hp_k) * np.exp(-t / tau)


def smooth_gate(n, sr=SR, rise=0.003, fall=0.01):
    e = np.ones(n)
    r = int(sr * rise)
    f = int(sr * fall)
    if r > 0:
        e[:r] = np.linspace(0.0, 1.0, r)
    if f > 0:
        e[-f:] = np.linspace(1.0, 0.0, f)
    return e


# ------------------------------------------------------------------ sounds

def gunfire():
    """Punchy rifle shot: sharp crack, low thump, mid punch and a short noisy room tail."""
    n = int(SR * 0.45)
    t = t_axis(n)
    rng = np.random.default_rng(7)
    w = rng.standard_normal(n)
    crack = highpass(w, 5) * np.exp(-t / 0.010) * 0.95
    punch = bandpass(rng.standard_normal(n), 12, 60) * np.exp(-t / 0.045) * 2.6
    thump = sweep(t, 165.0, 50.0, 0.032) * np.exp(-t / 0.075) * 1.0
    tail = lowpass(rng.standard_normal(n), 110) * np.exp(-np.maximum(t - 0.012, 0.0) / 0.13)
    tail *= (t >= 0.012) * 0.38
    return crack + punch * 0.7 + thump + tail


def reload():
    """Magazine out, magazine in: two mechanical clicks with a slide between them."""
    n = int(SR * 0.62)
    t = t_axis(n)
    rng = np.random.default_rng(11)
    mix = np.zeros(n)

    def add(at, sig, gain=1.0):
        i = int(at * SR)
        m = min(len(sig), n - i)
        if m > 0:
            mix[i:i + m] += sig[:m] * gain

    # 1) magazine release click + small metal body
    c1 = click(rng, int(SR * 0.05), 0.006)
    add(0.02, c1, 0.85)
    add(0.02, bandpass(rng.standard_normal(int(SR * 0.06)), 6, 30) * np.exp(-t_axis(int(SR * 0.06)) / 0.012), 0.6)
    # 2) magazine slides out (short gritty slide 0.10 -> 0.22 s)
    ns = int(SR * 0.12)
    ts = t_axis(ns)
    slide = bandpass(rng.standard_normal(ns), 14, 45) * np.sin(np.pi * ts / 0.12) ** 1.5
    add(0.10, slide, 0.5)
    # 3) new magazine seats: clunk + click
    add(0.34, click(rng, int(SR * 0.05), 0.005), 0.7)
    nc = int(SR * 0.09)
    add(0.34, sweep(t_axis(nc), 150.0, 80.0, 0.02) * np.exp(-t_axis(nc) / 0.03), 0.85)
    # 4) bolt/slide rack: two-stage chk-chk
    add(0.46, click(rng, int(SR * 0.04), 0.004), 0.6)
    add(0.50, click(rng, int(SR * 0.06), 0.006), 0.8)
    return mix


def slide():
    """Body slide: cloth friction sweep and a low rumble."""
    n = int(SR * 0.5)
    t = t_axis(n)
    rng = np.random.default_rng(23)
    env = np.sin(np.pi * np.clip(t / 0.46, 0.0, 1.0)) ** 1.4
    cloth = bandpass(rng.standard_normal(n), 16, 48) * env * 0.9
    rumble = lowpass(rng.standard_normal(n), 220) * env * 1.6
    grit = click(rng, n, 0.05, 10) * 0.10 * env
    return cloth + rumble * 0.55 + grit


def mantle():
    """Climb: cloth rustle with a soft push-off bump."""
    n = int(SR * 0.4)
    t = t_axis(n)
    rng = np.random.default_rng(31)
    env = np.sin(np.pi * np.clip(t / 0.38, 0.0, 1.0)) ** 1.2
    cloth = bandpass(rng.standard_normal(n), 14, 40) * env * 0.8
    bump = sweep(t, 120.0, 60.0, 0.02) * np.exp(-t / 0.045) * 0.8
    return cloth + bump


def shell_casing():
    """Brass tinkle: bright metallic partials with a tiny onset tick."""
    n = int(SR * 0.28)
    t = t_axis(n)
    rng = np.random.default_rng(41)
    mix = np.zeros(n)
    partials = [(3350.0, 0.050, 1.0), (4720.0, 0.034, 0.62), (6410.0, 0.024, 0.42), (8150.0, 0.016, 0.25)]
    for f, tau, amp in partials:
        mix += np.sin(2.0 * np.pi * f * t) * np.exp(-t / tau) * amp
    mix *= 1.0 + 0.22 * np.sin(2.0 * np.pi * 38.0 * t)
    mix += click(rng, n, 0.003, 6) * 0.5
    mix *= smooth_gate(n, rise=0.001, fall=0.02)
    return mix


def footstep():
    """Boot on pavement: low thud and a short scuff."""
    n = int(SR * 0.16)
    t = t_axis(n)
    rng = np.random.default_rng(53)
    thud = sweep(t, 125.0, 68.0, 0.018) * np.exp(-t / 0.038) * 1.0
    scuff = lowpass(rng.standard_normal(n), 26) * np.exp(-t / 0.022) * 1.3
    tick = click(rng, n, 0.004, 4) * 0.18
    return thud + scuff * 0.6 + tick


def land():
    """Landing: heavier thud with a short gear rattle."""
    n = int(SR * 0.32)
    t = t_axis(n)
    rng = np.random.default_rng(61)
    thud = sweep(t, 98.0, 44.0, 0.03) * np.exp(-t / 0.075) * 1.0
    noise = lowpass(rng.standard_normal(n), 40) * np.exp(-t / 0.03) * 1.6
    rattle_env = np.exp(-((t - 0.07) / 0.03) ** 2)
    rattle = bandpass(rng.standard_normal(n), 10, 25) * rattle_env * 0.28
    tick = click(rng, n, 0.004, 4) * 0.2
    return thud + noise * 0.55 + rattle + tick


def headshot_chime():
    """Two-note bright ding for a headshot confirm (played in 2D)."""
    n = int(SR * 0.4)
    t = t_axis(n)
    mix = np.zeros(n)
    notes = [(0.0, 1320.0, 0.10, 1.0), (0.065, 1980.0, 0.13, 0.85)]
    for start, f, tau, amp in notes:
        i = int(start * SR)
        tt = t[: n - i]
        e = np.exp(-tt / tau)
        e[: int(0.002 * SR)] *= np.linspace(0.0, 1.0, int(0.002 * SR))
        tone = (np.sin(2 * np.pi * f * tt) + 0.25 * np.sin(2 * np.pi * 2.0 * f * tt)) * e * amp
        mix[i:] += tone
    mix *= smooth_gate(n, rise=0.001, fall=0.03)
    return mix




def periodic_noise(rng, t, count, f_lo, f_hi, decay=0.5):
    """Noise-like sum of sine partials at multiples of 0.5 Hz: loops seamlessly over a 2 s window."""
    out = np.zeros(len(t))
    for _ in range(count):
        f = max(0.5, 0.5 * np.round(rng.uniform(f_lo, f_hi) * 2.0))
        out += rng.uniform(0.5, 1.0) * (f / f_hi) ** (-decay) * np.sin(2.0 * np.pi * f * t + rng.uniform(0.0, 2.0 * np.pi))
    return out / (max(1, count) ** 0.5)


def car_engine():
    """Loopable car engine growl: 2.0 s, firing pulses and low rumble (seamless loop)."""
    n = int(SR * 2.0)
    t = t_axis(n)
    rng = np.random.default_rng(71)
    sig = np.zeros(n)
    for f, amp, ph in [(25.0, 0.45, 0.2), (50.0, 1.0, 0.0), (100.0, 0.5, 0.7), (150.0, 0.3, 1.9), (200.0, 0.18, 2.6)]:
        sig += amp * np.sin(2.0 * np.pi * f * t + ph)
    sig *= 0.72 + 0.28 * np.sin(2.0 * np.pi * 12.5 * t)
    rumble = periodic_noise(rng, t, 24, 30.0, 320.0)
    return sig + rumble * 0.35


def plane_engine():
    """Loopable propeller buzz: 2.0 s, 90 Hz buzz with harmonics and air noise (seamless loop)."""
    n = int(SR * 2.0)
    t = t_axis(n)
    rng = np.random.default_rng(83)
    sig = np.zeros(n)
    for f, amp, ph in [(45.0, 0.3, 0.4), (90.0, 0.8, 0.0), (135.0, 0.4, 1.1), (180.0, 0.35, 0.6), (360.0, 0.2, 2.0), (720.0, 0.1, 0.3)]:
        sig += amp * np.sin(2.0 * np.pi * f * t + ph)
    sig *= 0.7 + 0.3 * np.sin(2.0 * np.pi * 22.5 * t)
    air = periodic_noise(rng, t, 30, 120.0, 900.0, 0.35)
    return sig + air * 0.45


SOUNDS = {
    'Gunfire': gunfire,
    'Reload': reload,
    'Slide': slide,
    'Mantle': mantle,
    'ShellCasing': shell_casing,
    'Footstep': footstep,
    'Land': land,
    'HeadshotChime': headshot_chime,
    'CarEngine': car_engine,
    'PlaneEngine': plane_engine,
}


def finish(sig, peak=0.9, fade=True):
    """Remove DC, fade in/out (skipped for seamless loops), normalize to the target peak."""
    sig = np.asarray(sig, dtype=np.float64)
    sig = sig - np.mean(sig)
    n = len(sig)
    if fade:
        fi = min(n, int(SR * 0.0015))
        fo = min(n, int(SR * 0.008))
        if fi > 0:
            sig[:fi] *= np.linspace(0.0, 1.0, fi)
        if fo > 0:
            sig[-fo:] *= np.linspace(1.0, 0.0, fo)
    top = float(np.max(np.abs(sig)))
    if top > 0.0:
        sig *= peak / top
    return sig


def write_wav(path, sig):
    data = np.clip(np.round(sig * 32767.0), -32768, 32767).astype('<i2')
    with wave.open(path, 'wb') as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(SR)
        f.writeframes(data.tobytes())


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    print('%-16s %8s %8s %8s' % ('sound', 'dur_s', 'peak', 'rms_dB'))
    loop_names = ('CarEngine', 'PlaneEngine')
    for name, fn in SOUNDS.items():
        # Loops must not fade to zero at the ends: a fade makes a click at the loop point.
        sig = finish(fn(), fade=name not in loop_names)
        path = os.path.join(OUT_DIR, 'SW_%s.wav' % name)
        write_wav(path, sig)
        rms = float(np.sqrt(np.mean(sig * sig)))
        print('%-16s %8.3f %8.3f %8.1f' % (name, len(sig) / float(SR), float(np.max(np.abs(sig))), 20.0 * np.log10(max(rms, 1e-9))))
    print('written to', OUT_DIR)


if __name__ == '__main__':
    main()
