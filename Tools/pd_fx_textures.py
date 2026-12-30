"""Host Python (numpy + PIL): generate the decal textures used by the combat FX materials.

Writes RGBA PNGs to Tools/fx_src/:
  T_FX_BulletHole.png  256x256  dark hole with a chipped rim and hairline cracks
  T_FX_Scorch.png      512x512  soft irregular burn mark with a radial alpha fade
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


if __name__ == '__main__':
    p1 = make_bullet_hole()
    p2 = make_scorch()
    print('wrote', p1)
    print('wrote', p2)
