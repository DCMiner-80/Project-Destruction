"""Host Python (numpy + PIL): generate the FX textures used by the combat FX materials.

Writes RGBA PNGs to Tools/fx_src/:
  T_FX_BulletHole.png  256x256  dark hole with a chipped rim and hairline cracks
  T_FX_Scorch.png      512x512  soft irregular burn mark with a radial alpha fade
  T_FX_ParticleFire.png  256x256 billowy fire puff (white-yellow core, orange-red edge; alpha shape)
  T_FX_ParticleSmoke.png 256x256 billowy smoke puff (grey-brown RGB, alpha shape)
  T_FX_ParticleSpark.png 128x128 elongated hot spark glow (white-yellow core, orange glow; alpha falloff)
Run:  python Tools/pd_fx_textures.py
"""
import os
import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'fx_src')
os.makedirs(OUT, exist_ok=True)
RNG = np.random.default_rng(20261230)


def periodic_noise(n, power=1.6):
    fx = np.fft.fftfreq(n)[:, None]
    fy = np.fft.fftfreq(n)[None, :]
    f = np.sqrt(fx * fx + fy * fy)
    spec = RNG.normal(size=(n, n)) + 1j * RNG.normal(size=(n, n))
    spec *= 1.0 / np.power(f + 1e-3, power)
    spec[0, 0] = 0.0
    img = np.real(np.fft.ifft2(spec))
    img -= img.min()
    img /= max(img.max(), 1e-9)
    return img


def smooth_clamp(v, lo=0.0, hi=1.0):
    return np.clip(v, lo, hi)


def make_bullet_hole():
    n = 256
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    cx = cy = (n - 1) * 0.5
    dx = (xx - cx) / (n * 0.5)
    dy = (yy - cy) / (n * 0.5)
    r = np.sqrt(dx * dx + dy * dy)
    ang = np.arctan2(dy, dx)

    n1 = periodic_noise(n, 1.4)
    n2 = periodic_noise(n, 1.9)

    # Angular perturbation of the hole edge (8 lobes + noise) so it is not a perfect circle.
    edge = 0.36 + 0.05 * np.sin(ang * 3.0 + 0.7) + 0.035 * np.sin(ang * 5.0 - 1.1) + 0.07 * (n1 - 0.5)
    hole = smooth_clamp((edge - r) / 0.045)          # 1 inside the hole
    rim_r = edge + 0.10 + 0.07 * (n2 - 0.5)
    rim = smooth_clamp((rim_r - r) / 0.05) * (1.0 - hole)

    # Cracks: a few thin dark radial lines from the hole outwards.
    cracks = np.zeros_like(r)
    for i in range(9):
        ca = RNG.uniform(0.0, 2.0 * np.pi)
        length = RNG.uniform(0.55, 0.92)
        width = RNG.uniform(0.018, 0.035)
        da = np.abs(np.arctan2(np.sin(ang - ca), np.cos(ang - ca)))
        line = smooth_clamp(1.0 - da / (width * (1.25 - r)))
        span = smooth_clamp((length - r) / 0.12) * smooth_clamp((r - edge * 0.8) / 0.05)
        cracks = np.maximum(cracks, line * span)

    # Colours (sRGB 0..1)
    hole_col = np.stack([0.035 + 0.02 * n2, 0.032 + 0.018 * n2, 0.030 + 0.015 * n2], axis=-1)
    rim_col = np.stack([0.56 + 0.16 * (n1 - 0.5), 0.54 + 0.15 * (n1 - 0.5), 0.50 + 0.14 * (n1 - 0.5)], axis=-1)
    crack_col = np.array([0.10, 0.09, 0.085], dtype=np.float32)

    rgb = rim_col * rim[..., None] + hole_col * hole[..., None]
    alpha = smooth_clamp(hole * 1.0 + rim * 0.92)
    rgb = rgb * (1.0 - cracks[..., None] * 0.85) + crack_col * (cracks[..., None] * 0.85)
    alpha = np.maximum(alpha, cracks * 0.80)
    # Soft outer fade to zero.
    far = smooth_clamp((1.0 - r) / 0.10)
    alpha *= far

    rgba = np.concatenate([smooth_clamp(rgb), smooth_clamp(alpha)[..., None]], axis=-1)
    img = Image.fromarray((rgba * 255.0 + 0.5).astype(np.uint8), 'RGBA')
    path = os.path.join(OUT, 'T_FX_BulletHole.png')
    img.save(path)
    return path


def make_scorch():
    n = 512
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    cx = cy = (n - 1) * 0.5
    dx = (xx - cx) / (n * 0.5)
    dy = (yy - cy) / (n * 0.5)
    r = np.sqrt(dx * dx + dy * dy)
    ang = np.arctan2(dy, dx)

    n1 = periodic_noise(n, 1.5)
    n2 = periodic_noise(n, 1.9)
    n3 = periodic_noise(n, 1.2)

    edge = 0.80 + 0.10 * np.sin(ang * 5.0 + 0.4) + 0.06 * np.sin(ang * 9.0 - 0.8) + 0.22 * (n1 - 0.5)
    fall = smooth_clamp((edge - r) / np.maximum(edge, 0.25))
    alpha = np.power(fall, 1.35) * (0.72 + 0.24 * n2)
    alpha *= smooth_clamp((1.0 - r) / 0.06)

    core = smooth_clamp(1.0 - r / 0.55)
    soot = np.stack([
        0.085 + 0.10 * (n3 - 0.5) - 0.035 * core,
        0.070 + 0.08 * (n3 - 0.5) - 0.03 * core,
        0.055 + 0.065 * (n3 - 0.5) - 0.025 * core,
    ], axis=-1)
    ash = np.stack([0.30 + 0.10 * (n2 - 0.5)] * 3, axis=-1) * 0.35
    rgb = smooth_clamp(soot + ash * (1.0 - fall[..., None]) * 0.55)

    rgba = np.concatenate([rgb, smooth_clamp(alpha)[..., None]], axis=-1)
    img = Image.fromarray((rgba * 255.0 + 0.5).astype(np.uint8), 'RGBA')
    path = os.path.join(OUT, 'T_FX_Scorch.png')
    img.save(path)
    return path


def make_particle_puff():
    """Billowy smoke or fire puff: bright grey RGB with soft detail, alpha is the puff shape (0 at the edges)."""
    n = 256
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    cx = cy = (n - 1) * 0.5
    dx = (xx - cx) / (n * 0.5)
    dy = (yy - cy) / (n * 0.5)
    r = np.sqrt(dx * dx + dy * dy)
    ang = np.arctan2(dy, dx)

    n1 = periodic_noise(n, 1.7)   # big billows
    n2 = periodic_noise(n, 1.2)   # fine detail

    # Irregular round edge (lobes + big noise), then a soft noisy interior so the puff is not a flat disc.
    edge = 0.80 + 0.06 * np.sin(ang * 3.0 + 0.9) + 0.04 * np.sin(ang * 5.0 - 0.4) + 0.26 * (n1 - 0.5)
    fall = smooth_clamp((edge - r) / np.maximum(edge, 0.3))
    alpha = np.power(fall, 1.25) * (0.62 + 0.38 * n2)
    alpha *= smooth_clamp((1.0 - r) / 0.10)

    # Fire colour ramp in RGB: white-yellow hot core, orange middle, deep red-orange edge, with noise modulation.
    # The template particle colour is plain white, so the colour must come from the texture.
    hot = smooth_clamp(1.0 - r / 0.85)
    noise = 0.82 + 0.26 * (n1 - 0.5) + 0.16 * (n2 - 0.5)
    ramp = smooth_clamp(hot * noise)
    rgb = np.stack([
        0.62 + 0.38 * np.power(ramp, 0.55),
        0.10 + 0.72 * np.power(ramp, 1.25),
        0.015 + 0.42 * np.power(ramp, 2.4),
    ], axis=-1)

    rgba = np.concatenate([smooth_clamp(rgb), smooth_clamp(alpha)[..., None]], axis=-1)
    img = Image.fromarray((rgba * 255.0 + 0.5).astype(np.uint8), 'RGBA')
    path = os.path.join(OUT, 'T_FX_ParticleFire.png')
    img.save(path)
    return path


def make_particle_smoke():
    """Billowy smoke puff: grey-brown RGB with noise, alpha is the puff shape (0 at the edges)."""
    n = 256
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    cx = cy = (n - 1) * 0.5
    dx = (xx - cx) / (n * 0.5)
    dy = (yy - cy) / (n * 0.5)
    r = np.sqrt(dx * dx + dy * dy)
    ang = np.arctan2(dy, dx)

    n1 = periodic_noise(n, 1.7)
    n2 = periodic_noise(n, 1.2)

    edge = 0.80 + 0.06 * np.sin(ang * 3.0 + 0.9) + 0.04 * np.sin(ang * 5.0 - 0.4) + 0.26 * (n1 - 0.5)
    fall = smooth_clamp((edge - r) / np.maximum(edge, 0.3))
    alpha = np.power(fall, 1.25) * (0.62 + 0.38 * n2)
    alpha *= smooth_clamp((1.0 - r) / 0.10)

    # Lighter grey in the middle of each puff, darker sooty rim, so overlapping puffs read as volume.
    core = smooth_clamp(1.0 - r / 0.9)
    shade = 0.30 + 0.34 * core + 0.14 * (n1 - 0.5) + 0.09 * (n2 - 0.5)
    rgb = np.stack([shade * 1.03, shade * 1.00, shade * 0.95], axis=-1)

    rgba = np.concatenate([smooth_clamp(rgb), smooth_clamp(alpha)[..., None]], axis=-1)
    img = Image.fromarray((rgba * 255.0 + 0.5).astype(np.uint8), 'RGBA')
    path = os.path.join(OUT, 'T_FX_ParticleSmoke.png')
    img.save(path)
    return path


def make_particle_spark():
    """Elongated hot spark: white core, soft round glow, vertical streak (the sprite is aligned along velocity)."""
    n = 128
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    cx = cy = (n - 1) * 0.5
    dx = (xx - cx) / (n * 0.5)
    dy = (yy - cy) / (n * 0.5)

    # Thin streak: narrow hot line along V with a small halo around it.
    core = smooth_clamp(1.0 - np.sqrt((dx / 0.085) ** 2 + (dy / 0.74) ** 2))
    glow = smooth_clamp(1.0 - np.sqrt((dx / 0.30) ** 2 + (dy / 0.95) ** 2))
    hot = np.exp(-((dx / 0.035) ** 2 + (dy / 0.30) ** 2))

    alpha = smooth_clamp(np.power(core, 1.3) * 1.35 + np.power(glow, 2.4) * 0.40)
    alpha *= smooth_clamp((1.0 - np.sqrt(dx * dx + dy * dy)) / 0.08)
    # Hot white-yellow core, orange glow around it.
    rgb = np.stack([
        np.ones_like(hot),
        0.42 + 0.54 * hot,
        0.06 + 0.76 * hot,
    ], axis=-1)

    rgba = np.concatenate([smooth_clamp(rgb), alpha[..., None]], axis=-1)
    img = Image.fromarray((rgba * 255.0 + 0.5).astype(np.uint8), 'RGBA')
    path = os.path.join(OUT, 'T_FX_ParticleSpark.png')
    img.save(path)
    return path


if __name__ == '__main__':
    p1 = make_bullet_hole()
    p2 = make_scorch()
    p3 = make_particle_puff()
    p4 = make_particle_smoke()
    p5 = make_particle_spark()
    for p in (p1, p2, p3, p4, p5):
        print('wrote', p)
