"""Host Python (numpy + wave): synthesize the gameplay sounds for Project Destruction.

Writes 44.1 kHz, 16-bit mono WAVs to Tools/audio_src/SW_<Name>.wav, one per SoundWave asset
under /Game/PD/Audio. Gunfire has one layered gunshot wave per weapon sound class:
GunfirePistol, GunfireMagnum, GunfireSMG, GunfireShotgun, GunfireRifle, GunfireLMG,
GunfireSniper, GunfireLauncher. Bullet impacts (ImpactWall, ImpactFlesh) and the night background
loops (AmbientNight, AmbientAir) are direct waves too. AmbientAir is the procedural open-air noise loop
played on every map; AmbientNight adds city night air on the night maps. Dynamic music is synthesized as
stereo waves: MusicCalm (8.0 s seamless exploration loop), MusicCombat (8.0 s seamless combat loop that
rises in its second half) and MusicSting (3.8 s one-shot match-end sting). The other waves (Footstep, Land, ShellCasing, Reload,
Slide, Mantle, HeadshotChime, CarEngine, PlaneEngine) are unchanged in name. Run
Tools/pd_audio_import.py afterwards to import them over the existing waves; the existing
SoundCues (SC_*) keep pointing at the same wave paths.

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

def fft_band(x, lo, hi, order=2):
    """Zero-phase band filter: smooth Butterworth-shaped magnitude in the frequency domain (Hz)."""
    n = len(x)
    spec = np.fft.rfft(x)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    g = np.ones_like(f)
    if lo > 0.0:
        g *= 1.0 / np.sqrt(1.0 + (lo / np.maximum(f, 1e-3)) ** (2 * order))
    if hi > 0.0:
        g *= 1.0 / np.sqrt(1.0 + (f / hi) ** (2 * order))
    return np.fft.irfft(spec * g, n)


def add_noise(mix, rng, at, lo, hi, tau, gain, attack=0.0):
    """Adds a band-limited noise burst at 'at' seconds: fast attack, exponential decay tau."""
    i = int(at * SR)
    m = len(mix) - i
    if m <= 0 or gain <= 0.0:
        return
    tt = t_axis(m)
    sig = fft_band(rng.standard_normal(m), lo, hi) * np.exp(-tt / tau)
    if attack > 0.0:
        sig *= np.clip(tt / attack, 0.0, 1.0)
    mix[i:] += sig * gain


def add_tone(mix, at, f0, f1, sweep_tau, tau, gain, attack=0.002):
    """Adds a falling low-frequency pressure wave (sine sweep f0 -> f1) at 'at' seconds."""
    i = int(at * SR)
    m = len(mix) - i
    if m <= 0 or gain <= 0.0:
        return
    tt = t_axis(m)
    sig = sweep(tt, f0, f1, sweep_tau) * np.exp(-tt / tau)
    sig *= np.clip(tt / attack, 0.0, 1.0)
    mix[i:] += sig * gain


# Real-gunfire layer model: supersonic crack (bright noise, a few ms), muzzle blast (broadband
# noise, a few tens of ms), pressure boom (falling low sine), mechanical action (delayed clack),
# and outdoor slap-back echoes (delayed low-passed copies of the blast that get duller over time).
GUNSHOT_PROFILES = {
    'Pistol': dict(
        seed=101, dur=0.42, drive=1.8,
        crack=(2400.0, 9000.0, 0.0035, 0.9),
        blast=(180.0, 1900.0, 0.020, 0.75, 0.0008),
        boom=(165.0, 72.0, 0.030, 0.045, 0.75),
        extras=[('noise', 0.040, 900.0, 3600.0, 0.010, 0.40), ('tone', 0.040, 480.0, 260.0, 0.015, 0.015, 0.30)],
        tail=[(0.060, 60.0, 1200.0, 0.080, 0.22), (0.130, 50.0, 800.0, 0.090, 0.12)]),
    'Magnum': dict(
        seed=103, dur=0.62, drive=2.4,
        crack=(2000.0, 8500.0, 0.0045, 1.0),
        blast=(130.0, 1700.0, 0.035, 1.0, 0.0008),
        boom=(130.0, 48.0, 0.050, 0.085, 1.25),
        extras=[('noise', 0.055, 800.0, 3200.0, 0.012, 0.45), ('tone', 0.055, 430.0, 210.0, 0.020, 0.020, 0.35)],
        tail=[(0.075, 55.0, 1000.0, 0.120, 0.30), (0.170, 45.0, 700.0, 0.140, 0.18), (0.300, 40.0, 500.0, 0.150, 0.09)]),
    'SMG': dict(
        seed=107, dur=0.36, drive=1.7,
        crack=(2600.0, 9500.0, 0.0030, 0.85),
        blast=(190.0, 2000.0, 0.016, 0.65, 0.0008),
        boom=(180.0, 82.0, 0.024, 0.035, 0.60),
        extras=[('noise', 0.032, 1100.0, 4200.0, 0.008, 0.55), ('tone', 0.032, 520.0, 300.0, 0.012, 0.012, 0.35)],
        tail=[(0.050, 70.0, 1300.0, 0.060, 0.18), (0.105, 60.0, 900.0, 0.070, 0.09)]),
    'Shotgun': dict(
        seed=109, dur=0.86, drive=2.6,
        crack=(1600.0, 7000.0, 0.0060, 0.8),
        blast=(110.0, 1600.0, 0.048, 1.25, 0.0008),
        boom=(112.0, 38.0, 0.070, 0.105, 1.60),
        # Pump action after the shot: two mechanical clacks (back, forward).
        extras=[('noise', 0.300, 700.0, 2800.0, 0.010, 0.40), ('tone', 0.300, 380.0, 220.0, 0.015, 0.015, 0.30),
                ('noise', 0.420, 800.0, 3200.0, 0.012, 0.50), ('tone', 0.420, 420.0, 240.0, 0.015, 0.018, 0.35)],
        tail=[(0.080, 50.0, 950.0, 0.160, 0.35), (0.190, 42.0, 650.0, 0.180, 0.20), (0.330, 38.0, 450.0, 0.200, 0.10)]),
    'Rifle': dict(
        seed=113, dur=0.58, drive=2.2,
        crack=(2200.0, 9000.0, 0.0050, 1.0),
        blast=(140.0, 1800.0, 0.027, 0.95, 0.0008),
        boom=(145.0, 52.0, 0.045, 0.060, 1.05),
        extras=[('noise', 0.048, 950.0, 3600.0, 0.011, 0.42), ('tone', 0.048, 470.0, 250.0, 0.016, 0.016, 0.32)],
        tail=[(0.070, 55.0, 1100.0, 0.120, 0.30), (0.160, 45.0, 750.0, 0.140, 0.17), (0.280, 40.0, 500.0, 0.150, 0.08)]),
    'LMG': dict(
        seed=127, dur=0.68, drive=2.3,
        crack=(2000.0, 8500.0, 0.0055, 1.0),
        blast=(125.0, 1700.0, 0.031, 1.05, 0.0008),
        boom=(128.0, 45.0, 0.055, 0.075, 1.30),
        extras=[('noise', 0.056, 900.0, 3400.0, 0.013, 0.48), ('tone', 0.056, 440.0, 230.0, 0.018, 0.018, 0.36)],
        tail=[(0.080, 52.0, 1000.0, 0.150, 0.32), (0.180, 44.0, 700.0, 0.160, 0.19), (0.310, 38.0, 480.0, 0.180, 0.09)]),
    'Sniper': dict(
        seed=131, dur=1.10, drive=2.8,
        crack=(1900.0, 9500.0, 0.0070, 1.2),
        blast=(105.0, 1600.0, 0.040, 1.15, 0.0008),
        boom=(108.0, 40.0, 0.085, 0.110, 1.70),
        # Bolt action cycled after the shot: two clacks.
        extras=[('noise', 0.400, 750.0, 2600.0, 0.012, 0.35), ('tone', 0.400, 390.0, 220.0, 0.018, 0.018, 0.28),
                ('noise', 0.520, 850.0, 3000.0, 0.014, 0.42), ('tone', 0.520, 430.0, 250.0, 0.018, 0.020, 0.32)],
        tail=[(0.085, 48.0, 950.0, 0.240, 0.42), (0.210, 40.0, 650.0, 0.280, 0.25), (0.380, 35.0, 420.0, 0.300, 0.13)]),
    'Launcher': dict(
        seed=137, dur=0.82, drive=1.6,
        # No supersonic crack: exhaust whoosh with a slow attack, deep thoomp and a metal clank.
        crack=(0.0, 0.0, 0.0, 0.0),
        blast=(220.0, 2400.0, 0.110, 1.0, 0.025),
        boom=(152.0, 46.0, 0.060, 0.095, 1.50),
        extras=[('noise', 0.090, 500.0, 2200.0, 0.020, 0.35), ('tone', 0.090, 360.0, 200.0, 0.020, 0.030, 0.40)],
        tail=[(0.140, 45.0, 700.0, 0.200, 0.22), (0.300, 38.0, 450.0, 0.220, 0.10)]),
}


def gunshot(profile):
    """Layered gunshot for one weapon class, soft-clipped for punch."""
    n = int(SR * profile['dur'])
    rng = np.random.default_rng(profile['seed'])
    mix = np.zeros(n)

    c_lo, c_hi, c_tau, c_gain = profile['crack']
    add_noise(mix, rng, 0.0, c_lo, c_hi, c_tau, c_gain)

    b_lo, b_hi, b_tau, b_gain, b_attack = profile['blast']
    add_noise(mix, rng, 0.0, b_lo, b_hi, b_tau, b_gain, attack=b_attack)

    f0, f1, sw_tau, bm_tau, bm_gain = profile['boom']
    add_tone(mix, 0.0, f0, f1, sw_tau, bm_tau, bm_gain)

    for ev in profile.get('extras', []):
        if ev[0] == 'noise':
            _, at, lo, hi, tau, gain = ev
            add_noise(mix, rng, at, lo, hi, tau, gain)
        else:
            _, at, ef0, ef1, esw, etau, gain = ev
            add_tone(mix, at, ef0, ef1, esw, etau, gain)

    for at, lo, hi, tau, gain in profile.get('tail', []):
        add_noise(mix, rng, at, lo, hi, tau, gain)

    # Soft saturation: adds harmonics and keeps the transient punchy after normalization.
    top = float(np.max(np.abs(mix)))
    if top > 0.0:
        mix = np.tanh(mix * (profile['drive'] / top))
    return mix


def make_gunshot(name):
    profile = GUNSHOT_PROFILES[name]
    return lambda: gunshot(profile)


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


def impact_wall():
    """Bullet on concrete or metal: sharp tick, short gritty noise tail and a small ricochet ping."""
    n = int(SR * 0.22)
    t = t_axis(n)
    rng = np.random.default_rng(151)
    tick = click(rng, n, 0.0025, 4) * 1.0
    grit = fft_band(rng.standard_normal(n), 900.0, 5200.0) * np.exp(-t / 0.022) * 0.75
    ping = np.sin(2.0 * np.pi * sweep(t, 2900.0, 1750.0, 0.045)) * np.exp(-t / 0.055) * 0.28
    return tick + grit + ping


def impact_flesh():
    """Bullet entering a body: dull low thump with a short wet smack."""
    n = int(SR * 0.20)
    t = t_axis(n)
    rng = np.random.default_rng(157)
    thump = sweep(t, 165.0, 62.0, 0.022) * np.exp(-t / 0.048) * 1.0
    smack = lowpass(rng.standard_normal(n), 18) * np.exp(-t / 0.016) * 0.9
    slap = fft_band(rng.standard_normal(n), 350.0, 1400.0) * np.exp(-t / 0.012) * 0.35
    return thump + smack + slap


def ambient_night():
    """Loopable city night air: low hum, distant traffic rumble and soft wind (4.0 s seamless loop)."""
    n = int(SR * 4.0)
    t = t_axis(n)
    rng = np.random.default_rng(163)
    hum = periodic_noise(rng, t, 20, 40.0, 180.0, 0.5) * 0.9
    traffic = periodic_noise(rng, t, 16, 90.0, 420.0, 0.6) * 0.5
    traffic *= 0.75 + 0.25 * np.sin(2.0 * np.pi * 0.25 * t)
    wind = periodic_noise(rng, t, 18, 500.0, 1800.0, 0.8) * 0.22
    return hum + traffic + wind


def ambient_air():
    """Loopable open-air noise: soft wind, low room rumble and a faint airy hiss (4.0 s seamless loop)."""
    n = int(SR * 4.0)
    t = t_axis(n)
    rng = np.random.default_rng(173)
    wind = periodic_noise(rng, t, 22, 120.0, 700.0, 0.8) * 0.9
    wind *= 0.70 + 0.30 * np.sin(2.0 * np.pi * 0.25 * t)
    rumble = periodic_noise(rng, t, 14, 35.0, 140.0, 0.5) * 0.55
    hiss = periodic_noise(rng, t, 20, 1400.0, 3600.0, 0.9) * 0.16
    return wind + rumble + hiss


# ------------------------------------------------------------------ music (stereo)

def add_linear(mix, sig, at, gain=1.0, pan=0.0):
    """Adds a mono (panned) or stereo signal into a stereo buffer at 'at' seconds (no wrap)."""
    i = int(round(at * SR))
    if i >= len(mix):
        return
    if sig.ndim == 1:
        ang = (pan + 1.0) * np.pi * 0.25
        st = np.stack([sig * np.cos(ang), sig * np.sin(ang)], axis=1) * gain
    else:
        st = sig * gain
    m = min(len(st), len(mix) - i)
    if m > 0:
        mix[i:i + m] += st[:m]


def add_wrapped(mix, sig, at, gain=1.0, pan=0.0):
    """Adds a mono (panned) or stereo signal into a seamless loop; tails wrap to the start."""
    if sig.ndim == 1:
        ang = (pan + 1.0) * np.pi * 0.25
        st = np.stack([sig * np.cos(ang), sig * np.sin(ang)], axis=1) * gain
    else:
        st = sig * gain
    n = len(mix)
    i = int(round(at * SR)) % n
    first = min(len(st), n - i)
    mix[i:i + first] += st[:first]
    rest = st[first:]
    j = 0
    while len(rest) - j > 0:
        chunk = min(len(rest) - j, n)
        mix[:chunk] += rest[j:j + chunk]
        j += chunk


def midi_hz(m):
    return 440.0 * 2.0 ** ((m - 69) / 12.0)


def synth_note(freq, dur, attack=0.01, release=0.05, decay_tau=0.0, harmonics=6, detune_cents=0.0, phase=0.0):
    """Additive synth note (harmonics 1..k at 1/k amplitude), optional exponential decay."""
    n = max(1, int(SR * dur))
    t = t_axis(n)
    f = freq * 2.0 ** (detune_cents / 1200.0)
    sig = np.zeros(n)
    for k in range(1, harmonics + 1):
        fk = f * k
        if fk > 9000.0:
            break
        sig += np.sin(2.0 * np.pi * fk * t + phase * k) / k
    env = np.exp(-t / decay_tau) if decay_tau > 0.0 else np.ones(n)
    a = min(n, int(SR * attack))
    if a > 1:
        env[:a] *= np.linspace(0.0, 1.0, a)
    r = min(n, int(SR * release))
    if r > 1:
        env[-r:] *= np.linspace(1.0, 0.0, r)
    return sig * env


def kick_hit(dur=0.28, f0=140.0, f1=45.0, sweep_tau=0.035, decay=0.09, drive=1.6):
    """Punchy kick: falling sine body with a short click, soft-clipped."""
    n = int(SR * dur)
    t = t_axis(n)
    body = sweep(t, f0, f1, sweep_tau) * np.exp(-t / decay)
    click_sig = np.exp(-t / 0.004) * 0.25
    sig = np.tanh((body + click_sig) * drive)
    sig *= smooth_gate(n, rise=0.001, fall=0.02)
    return sig


def noise_hit(seed, dur, lo, hi, tau, attack=0.001):
    """Band-limited noise burst with a fast attack and exponential decay."""
    n = int(SR * dur)
    t = t_axis(n)
    rng = np.random.default_rng(seed)
    sig = fft_band(rng.standard_normal(n), lo, hi) * np.exp(-t / tau)
    a = max(1, int(SR * attack))
    sig[:a] *= np.linspace(0.0, 1.0, a)
    sig *= smooth_gate(n, rise=0.0, fall=0.01)
    return sig


def riser(seed, dur, lo=800.0, hi=6000.0):
    """Rising band-noise swell used to lead into a new section."""
    n = int(SR * dur)
    t = t_axis(n)
    rng = np.random.default_rng(seed)
    sig = fft_band(rng.standard_normal(n), lo, hi)
    env = (t / dur) ** 2.2
    return sig * env * smooth_gate(n, rise=0.0, fall=0.01)


def music_calm():
    """Calm exploration loop: 8.0 s, 90 BPM, A minor (Am - F - G), soft pads, sub bass, sparse arp."""
    n = int(SR * 8.0)
    mix = np.zeros((n, 2))
    rng = np.random.default_rng(211)
    beat = 60.0 / 90.0
    bar = 4.0 * beat
    chords = [
        ([45, 57, 60, 64, 69], 33),   # Am: A2 A3 C4 E4 A4, bass A1
        ([41, 53, 57, 60, 65], 29),   # F:  F2 F3 A3 C4 F4, bass F1
        ([43, 55, 59, 62, 67], 31),   # G:  G2 G3 B3 D4 G4, bass G1
    ]

    # Ambient air bed (wide, very quiet).
    t = t_axis(n)
    mix[:, 0] += periodic_noise(rng, t, 20, 200.0, 900.0, 0.8) * 0.05
    mix[:, 1] += periodic_noise(rng, t, 20, 200.0, 900.0, 0.8) * 0.05

    for bar_idx, (tones, bass_m) in enumerate(chords):
        start = bar_idx * bar
        # Pad: two detuned layers panned left / right.
        for m in tones[1:]:
            f = midi_hz(m)
            for det, pan in ((6.0, -0.55), (-6.0, 0.55)):
                sig = synth_note(f, bar + 0.35, attack=0.55, release=0.65, harmonics=5, detune_cents=det, phase=m * 0.7)
                add_wrapped(mix, sig, start, 0.085, pan)
        # Sub bass: one soft pulse per beat, octave pop on the last beat.
        for b in range(4):
            bm = bass_m + (12 if b == 3 else 0)
            sig = synth_note(midi_hz(bm), 0.62, attack=0.012, release=0.08, decay_tau=0.30, harmonics=2)
            add_wrapped(mix, sig, start + b * beat, 0.32, 0.0)
        # Soft kick on beats 1 and 3.
        for b in (0, 2):
            add_wrapped(mix, kick_hit(0.24, 88.0, 44.0, 0.03, 0.10, 1.2), start + b * beat, 0.26, 0.0)
        # Sparse arpeggio on chord tones (eighth notes, light plucks, alternating pan).
        arp = [tones[1], tones[2], tones[3], tones[2], tones[4], tones[3], tones[2], tones[1]]
        for k in range(8):
            at = start + k * 0.5 * beat
            sig = synth_note(midi_hz(arp[k] + 12), 0.40, attack=0.004, release=0.06, decay_tau=0.14, harmonics=2)
            add_wrapped(mix, sig, at, 0.075, -0.35 if k % 2 == 0 else 0.35)
        # Soft off-beat hats.
        for k in range(4):
            sig = noise_hit(220 + bar_idx * 4 + k, 0.06, 6000.0, 12000.0, 0.014)
            add_wrapped(mix, sig, start + (k + 0.5) * beat, 0.05, 0.3 if k % 2 == 0 else -0.3)
    return mix


def music_combat():
    """Rising combat loop: 8.0 s, 120 BPM, D minor (Dm - Bb - C - A). Drums, bass ostinato, stabs; a lead motif enters in the second half."""
    n = int(SR * 8.0)
    mix = np.zeros((n, 2))
    beat = 0.5
    bar = 2.0
    roots = [38, 34, 36, 33]                          # D2, Bb1, C2, A1
    chords = [
        [50, 53, 57, 62],                             # Dm: D3 F3 A3 D4
        [46, 50, 53, 58],                             # Bb: Bb2 D3 F3 Bb3
        [48, 52, 55, 60],                             # C:  C3 E3 G3 C4
        [45, 49, 52, 57],                             # A:  A2 C#3 E3 A3
    ]

    # Crash at the top of bar 1 and bar 3; risers into bar 3 and into the loop start.
    for at, gain in ((0.0, 0.13), (4.0, 0.17)):
        add_wrapped(mix, noise_hit(230 + int(at), 1.2, 3000.0, 10000.0, 0.45), at, gain, 0.0)
    add_wrapped(mix, riser(233, 1.0), 3.0, 0.10, -0.3)
    add_wrapped(mix, riser(235, 1.0), 7.0, 0.14, 0.3)

    for bar_idx in range(4):
        start = bar_idx * bar
        root = roots[bar_idx]
        tones = chords[bar_idx]
        loud = 1.0 if bar_idx < 2 else 1.12
        # Four-on-the-floor kick.
        for b in range(4):
            add_wrapped(mix, kick_hit(0.28, 150.0, 44.0, 0.032, 0.085, 1.8), start + b * beat, 0.50, 0.0)
        # Snare on beats 2 and 4.
        for b in (1, 3):
            snare = noise_hit(240 + bar_idx * 7 + b, 0.20, 180.0, 5500.0, 0.075) * 0.36
            add_wrapped(mix, snare, start + b * beat, loud, 0.08)
            body = synth_note(190.0, 0.12, attack=0.001, release=0.02, decay_tau=0.045, harmonics=2) * 0.22
            add_wrapped(mix, body, start + b * beat, 1.0, 0.0)
        # Eighth-note hats (accented off-beats).
        for k in range(8):
            acc = 0.15 if k % 2 == 1 else 0.085
            hat = noise_hit(260 + bar_idx * 11 + k, 0.07, 6500.0, 13000.0, 0.013 if k % 2 == 0 else 0.03)
            add_wrapped(mix, hat, start + k * 0.5 * beat, acc * loud, -0.35 if k % 2 == 0 else 0.35)
        # Bass ostinato: root, root, octave, root, root, root, octave, fifth.
        bass_pat = [0, 0, 12, 0, 0, 0, 12, 7]
        for k, off in enumerate(bass_pat):
            note = synth_note(midi_hz(root + off), 0.26, attack=0.004, release=0.03, decay_tau=0.10, harmonics=4)
            add_wrapped(mix, note, start + k * 0.5 * beat, 0.28 * loud, 0.0)
        # Chord stabs on beats 1 and 3 (detuned layers panned wide).
        for b in (0, 2):
            for m in tones:
                f = midi_hz(m)
                for det, pan in ((7.0, -0.6), (-7.0, 0.6)):
                    sig = synth_note(f, 0.9, attack=0.02, release=0.25, decay_tau=0.55, harmonics=4, detune_cents=det, phase=m * 0.5)
                    add_wrapped(mix, sig, start + b * beat, 0.075 * loud, pan)

    # Lead motif in the second half (beats 8-16): the loop rises as it plays.
    lead = [74, 77, 76, 74, 72, 74, 69, 72, 76, 81, 79, 76, 77, 76, 74, 72]
    for k, m in enumerate(lead):
        at = 4.0 + k * 0.25
        sig = synth_note(midi_hz(m), 0.28, attack=0.01, release=0.05, decay_tau=0.16, harmonics=5, detune_cents=3.0)
        add_wrapped(mix, sig, at, 0.13, 0.12 if k % 2 == 0 else -0.12)
        add_wrapped(mix, sig, at + 0.375, 0.045, -0.35 if k % 2 == 0 else 0.35)
    return mix


def music_sting():
    """Match-end sting: sub drop, crash and a brassy D minor swell (3.8 s, stereo, one shot)."""
    n = int(SR * 3.8)
    mix = np.zeros((n, 2))
    t = t_axis(n)
    # Sub drop and low impact.
    sub = sweep(t, 96.0, 38.0, 0.22) * np.exp(-t / 0.55) * 0.95
    add_linear(mix, sub, 0.0, 1.0, 0.0)
    add_linear(mix, noise_hit(271, 0.9, 50.0, 320.0, 0.30), 0.0, 0.55, 0.0)
    add_linear(mix, noise_hit(273, 2.2, 2400.0, 9000.0, 0.80), 0.0, 0.22, -0.15)
    add_linear(mix, noise_hit(275, 2.2, 2400.0, 9000.0, 0.80), 0.0, 0.22, 0.15)
    # Brassy chord: D3 A3 D4 F4 A4, saw-like with warm detune.
    for m in (50, 57, 62, 65, 69):
        f = midi_hz(m)
        for det, pan in ((8.0, -0.55), (-8.0, 0.55)):
            sig = synth_note(f, 3.2, attack=0.05, release=0.9, decay_tau=1.5, harmonics=7, detune_cents=det, phase=m * 0.3)
            add_linear(mix, sig, 0.02, 0.085, pan)
    # High octave swell.
    for m in (74, 81):
        sig = synth_note(midi_hz(m), 2.8, attack=0.55, release=0.9, decay_tau=1.2, harmonics=4, detune_cents=4.0)
        add_linear(mix, sig, 0.15, 0.05, 0.25)
    return mix


SOUNDS = {
    'GunfirePistol': make_gunshot('Pistol'),
    'GunfireMagnum': make_gunshot('Magnum'),
    'GunfireSMG': make_gunshot('SMG'),
    'GunfireShotgun': make_gunshot('Shotgun'),
    'GunfireRifle': make_gunshot('Rifle'),
    'GunfireLMG': make_gunshot('LMG'),
    'GunfireSniper': make_gunshot('Sniper'),
    'GunfireLauncher': make_gunshot('Launcher'),
    'Reload': reload,
    'Slide': slide,
    'Mantle': mantle,
    'ShellCasing': shell_casing,
    'Footstep': footstep,
    'Land': land,
    'HeadshotChime': headshot_chime,
    'CarEngine': car_engine,
    'PlaneEngine': plane_engine,
    'ImpactWall': impact_wall,
    'ImpactFlesh': impact_flesh,
    'AmbientNight': ambient_night,
    'AmbientAir': ambient_air,
    'MusicCalm': music_calm,
    'MusicCombat': music_combat,
    'MusicSting': music_sting,
}


def finish(sig, peak=0.9, fade=True):
    """Remove DC, fade in/out (skipped for seamless loops), normalize to the target peak. Works on mono (n,) or stereo (n, 2)."""
    sig = np.asarray(sig, dtype=np.float64)
    if sig.ndim == 2:
        sig = sig - np.mean(sig, axis=0, keepdims=True)
    else:
        sig = sig - np.mean(sig)
    n = len(sig)
    if fade:
        fi = min(n, int(SR * 0.0015))
        fo = min(n, int(SR * 0.008))
        if sig.ndim == 2:
            if fi > 0:
                sig[:fi] *= np.linspace(0.0, 1.0, fi)[:, None]
            if fo > 0:
                sig[-fo:] *= np.linspace(1.0, 0.0, fo)[:, None]
        else:
            if fi > 0:
                sig[:fi] *= np.linspace(0.0, 1.0, fi)
            if fo > 0:
                sig[-fo:] *= np.linspace(1.0, 0.0, fo)
    top = float(np.max(np.abs(sig)))
    if top > 0.0:
        sig *= peak / top
    return sig


def write_wav(path, sig):
    sig = np.asarray(sig, dtype=np.float64)
    data = np.clip(np.round(sig * 32767.0), -32768, 32767).astype('<i2')
    channels = 1
    if data.ndim == 2:
        channels = int(data.shape[1])
        data = data.reshape(-1)
    with wave.open(path, 'wb') as f:
        f.setnchannels(channels)
        f.setsampwidth(2)
        f.setframerate(SR)
        f.writeframes(data.tobytes())


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    print('%-16s %8s %8s %8s' % ('sound', 'dur_s', 'peak', 'rms_dB'))
    loop_names = ('CarEngine', 'PlaneEngine', 'AmbientNight', 'AmbientAir', 'MusicCalm', 'MusicCombat')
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
