"""Generate seamless procedural textures for PD_BattleMap (host python, PIL + numpy).

Run:  python Tools/pd_textures.py
Writes 512x512 PNG files to Tools/tex_src/.  Import them with Tools/pd_textures_import.py
(UE editor commandlet).  All noise is FFT based and therefore tileable.
"""
import os
import numpy as np
from PIL import Image

N = 512
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'tex_src')


def norm(a):
    a = a - a.min()
    m = a.max()
    return a / m if m > 1e-12 else a * 0.0


def fnoise(seed, beta=2.0, lo=0.0, hi=1e9, aniso=(1.0, 1.0)):
    """Periodic multi-octave noise (1/f^beta spectrum, band lo..hi, anisotropy on x/y)."""
    rng = np.random.default_rng(seed)
    f = np.fft.fft2(rng.standard_normal((N, N)))
    fy = np.fft.fftfreq(N)[:, None] * N * aniso[1]
    fx = np.fft.fftfreq(N)[None, :] * N * aniso[0]
    r = np.sqrt(fx * fx + fy * fy)
    r[0, 0] = 1e-6
    g = np.where((r >= lo) & (r <= hi), 1.0 / (r ** beta), 0.0)
    return norm(np.real(np.fft.ifft2(f * g)))


def grid():
    y, x = np.mgrid[0:N, 0:N].astype(np.float64)
    return x, y


def save(name, rgb):
    arr = np.clip(rgb, 0.0, 1.0)
    if arr.ndim == 2:
        arr = np.dstack([arr, arr, arr])
    Image.fromarray((arr * 255.0 + 0.5).astype(np.uint8), 'RGB').save(os.path.join(OUT_DIR, name + '.png'))


# ------------------------------------------------------------------ coloured albedo textures

def tex_asphalt():
    low = fnoise(101, 2.4, 0.0, 5)
    mid = fnoise(102, 1.6, 4, 24)
    fine = fnoise(103, 0.6, 30, 160)
    stones = (fnoise(104, 0.2, 60, 220) > 0.735).astype(np.float64)
    crack = np.exp(-((fnoise(105, 2.0, 2, 9) - 0.5) / 0.008) ** 2)
    v = 0.215 + 0.075 * (low - 0.5) + 0.055 * (mid - 0.5) + 0.05 * (fine - 0.5)
    v = v + 0.16 * stones * (0.5 + 0.5 * fnoise(106, 0.4, 40, 200))
    v = v * (1.0 - 0.30 * crack)
    return np.dstack([v * 0.97, v * 0.985, v * 1.03])


def tex_sidewalk():
    x, y = grid()
    s = 128.0
    rng = np.random.default_rng(201)
    tone = rng.uniform(-0.055, 0.055, (4, 4))
    ix = (x // s).astype(int) % 4
    iy = (y // s).astype(int) % 4
    fx = x % s
    fy = y % s
    joint = ((fx < 4) | (fx > s - 3) | (fy < 4) | (fy > s - 3)).astype(np.float64)
    edge = np.minimum(np.minimum(fx, s - fx), np.minimum(fy, s - fy))
    wear = np.exp(-(edge / 10.0))
    fine = fnoise(202, 0.8, 20, 150)
    low = fnoise(203, 2.0, 0, 6)
    v = 0.60 + tone[iy, ix] + 0.05 * (low - 0.5) + 0.06 * (fine - 0.5) + 0.035 * (wear - 0.5)
    v = v * (1.0 - 0.5 * joint)
    return np.dstack([v * 1.0, v * 0.975, v * 0.93])


def tex_concrete(seed, base, warm=1.0):
    low = fnoise(seed, 2.3, 0, 5)
    mid = fnoise(seed + 1, 1.5, 4, 20)
    fine = fnoise(seed + 2, 0.7, 25, 160)
    streak = fnoise(seed + 3, 2.0, 1, 14, aniso=(1.0, 9.0))
    v = base + 0.11 * (low - 0.5) + 0.06 * (mid - 0.5) + 0.03 * (fine - 0.5)
    v = v - 0.07 * np.clip((streak - 0.55) * 3.0, 0.0, 1.0)
    return np.dstack([v, v * (1.0 - 0.015 * warm), v * (1.0 - 0.045 * warm)])


def tex_brick(seed, col_a, col_b, mortar):
    x, y = grid()
    rows, cols = 16, 8
    bh, bw = N / rows, N / cols
    row = (y // bh).astype(int) % rows
    xs = (x + (row % 2) * (bw * 0.5)) % N
    col = (xs // bw).astype(int) % cols
    fx = xs % bw
    fy = y % bh
    m = 2.5
    in_mortar = (fx < m) | (fx > bw - m) | (fy < m) | (fy > bh - m)
    rng = np.random.default_rng(seed)
    tone = rng.uniform(-0.10, 0.10, (rows, cols))
    dark = (rng.uniform(0, 1, (rows, cols)) < 0.12).astype(np.float64)
    mix = rng.uniform(0, 1, (rows, cols))
    ca = np.array(col_a)
    cb = np.array(col_b)
    t = (mix * 0.60)[row, col]
    colmap = ca[None, None, :] * (1.0 - t[..., None]) + cb[None, None, :] * t[..., None]
    colmap = colmap + tone[row, col][..., None]
    colmap = colmap * (1.0 - 0.24 * dark[row, col][..., None])
    fine = fnoise(seed + 1, 0.7, 25, 160)
    low = fnoise(seed + 2, 2.0, 0, 6)
    colmap = colmap * (1.0 + 0.10 * (fine[..., None] - 0.5) + 0.08 * (low[..., None] - 0.5))
    mo = np.array(mortar)[None, None, :] * (0.90 + 0.22 * (fine[..., None] - 0.3))
    return np.clip(np.where(in_mortar[..., None], mo, colmap), 0.0, 1.0)


def tex_plaster(seed, rgb, contrast=1.0):
    low = fnoise(seed, 2.2, 0, 6)
    mid = fnoise(seed + 1, 1.3, 5, 30)
    fine = fnoise(seed + 2, 0.5, 40, 200)
    streak = fnoise(seed + 3, 1.8, 1, 16, aniso=(1.0, 10.0))
    v = 1.0 + contrast * (0.10 * (low - 0.5) + 0.07 * (mid - 0.5) + 0.06 * (fine - 0.5)
                          - 0.12 * np.clip((streak - 0.52) * 3.0, 0.0, 1.0))
    return np.clip(np.array(rgb)[None, None, :] * v[..., None], 0.0, 1.0)


def tex_grass():
    low = fnoise(901, 2.0, 0, 8)
    mid = fnoise(902, 1.2, 8, 50)
    blade = fnoise(903, 0.4, 70, 230, aniso=(1.0, 2.2))
    c1 = np.array((0.20, 0.36, 0.12))
    c2 = np.array((0.40, 0.54, 0.20))
    t = np.clip(0.25 + 0.9 * (mid - 0.35) + 0.5 * (low - 0.5), 0.0, 1.0)
    col = c1[None, None, :] * (1.0 - t[..., None]) + c2[None, None, :] * t[..., None]
    col = col * (0.78 + 0.44 * blade[..., None])
    return np.clip(col, 0.0, 1.0)


def tex_sand():
    low = fnoise(1001, 2.0, 0, 8)
    fine = fnoise(1002, 0.5, 40, 220)
    rip = fnoise(1003, 1.6, 4, 26, aniso=(0.5, 1.8))
    v = 1.0 + 0.10 * (low - 0.5) + 0.08 * (fine - 0.5) + 0.10 * (rip - 0.5)
    return np.clip(np.array((0.74, 0.64, 0.47))[None, None, :] * v[..., None], 0.0, 1.0)


def tex_rust():
    low = fnoise(1301, 2.2, 0, 6)
    mid = fnoise(1302, 1.2, 6, 40)
    fine = fnoise(1303, 0.6, 30, 180)
    c1 = np.array((0.56, 0.29, 0.13))
    c2 = np.array((0.31, 0.15, 0.075))
    c3 = np.array((0.68, 0.39, 0.15))
    t = np.clip(0.55 + 1.1 * (low - 0.5) + 0.6 * (mid - 0.5), 0.0, 1.0)
    col = c1[None, None, :] * (1.0 - t[..., None]) + c2[None, None, :] * t[..., None]
    spots = np.clip((mid - 0.62) * 6.0, 0.0, 1.0)
    col = col * (1.0 - spots[..., None]) + c3[None, None, :] * spots[..., None]
    col = col * (0.84 + 0.32 * fine[..., None])
    return np.clip(col, 0.0, 1.0)


# ------------------------------------------------------------------ neutral detail textures (tinted by material)

def tex_metal_brushed():
    st = fnoise(601, 1.2, 2, 18, aniso=(0.10, 6.0))
    fine = fnoise(602, 0.5, 40, 220)
    low = fnoise(603, 2.0, 0, 5)
    v = 0.76 + 0.14 * (st - 0.5) + 0.07 * (fine - 0.5) + 0.05 * (low - 0.5)
    return np.dstack([v * 0.98, v * 0.99, v * 1.0])


def tex_corrugated():
    x, y = grid()
    ph = (x % 32.0) / 32.0
    prof = np.where(ph < 0.30, 1.0,
                    np.where(ph < 0.50, 1.0 - (ph - 0.30) / 0.20 * 0.8,
                             np.where(ph < 0.80, 0.2, 0.2 + (ph - 0.80) / 0.20 * 0.8)))
    fine = fnoise(701, 0.6, 30, 180)
    low = fnoise(702, 2.0, 0, 6)
    streak = fnoise(703, 1.6, 2, 16, aniso=(1.0, 8.0))
    v = 0.60 + 0.22 * prof + 0.05 * (fine - 0.5) + 0.06 * (low - 0.5) - 0.07 * np.clip((streak - 0.55) * 3.0, 0.0, 1.0)
    return np.dstack([v, v, v])


def tex_wood(seed, col, col_dark, base_tone=1.0):
    x, y = grid()
    planks = 4
    pw = N / planks
    pi = (x // pw).astype(int) % planks
    fx = x % pw
    grain = fnoise(seed, 1.2, 3, 60, aniso=(7.0, 0.35))
    grain2 = fnoise(seed + 1, 1.8, 1, 10, aniso=(10.0, 0.2))
    fine = fnoise(seed + 2, 0.5, 40, 200)
    rng = np.random.default_rng(seed + 5)
    tone = rng.uniform(0.86, 1.10, planks)
    gap = ((fx < 3) | (fx > pw - 3)).astype(np.float64)
    t = tone[pi] * base_tone * (0.82 + 0.30 * (grain - 0.5) + 0.25 * (grain2 - 0.5) + 0.10 * (fine - 0.5))
    mix = np.clip(0.35 * (grain2 - 0.3) + 0.25 * (grain - 0.5), 0.0, 1.0)
    colmap = (np.array(col)[None, None, :] * (1.0 - mix[..., None]) + np.array(col_dark)[None, None, :] * mix[..., None]) * t[..., None]
    colmap = colmap * (1.0 - 0.55 * gap[..., None])
    return np.clip(colmap, 0.0, 1.0)


def tex_rubber():
    fine = fnoise(801, 0.5, 30, 200)
    low = fnoise(802, 2.0, 0, 6)
    v = 0.74 + 0.11 * (fine - 0.5) + 0.06 * (low - 0.5)
    return np.dstack([v * 0.99, v * 0.99, v * 1.0])


def tex_paint():
    low = fnoise(1101, 2.2, 0, 5)
    fine = fnoise(1102, 0.6, 25, 160)
    scuff = fnoise(1103, 1.4, 6, 40, aniso=(5.0, 0.4))
    chips = (fnoise(1104, 0.3, 80, 250) > 0.80).astype(np.float64)
    v = 0.86 + 0.05 * (low - 0.5) + 0.04 * (fine - 0.5) + 0.05 * (scuff - 0.5) - 0.22 * chips
    return np.dstack([v, v, v])


def tex_water():
    rip1 = fnoise(1201, 2.2, 1, 10)
    rip2 = fnoise(1202, 1.6, 6, 30)
    fine = fnoise(1203, 0.6, 30, 150)
    v = 0.66 + 0.26 * (rip1 - 0.5) + 0.14 * (rip2 - 0.5) + 0.05 * (fine - 0.5)
    return np.dstack([v, v, v])


def tex_glass():
    sm = fnoise(1401, 1.8, 1, 12, aniso=(0.6, 4.0))
    fine = fnoise(1402, 0.6, 30, 150)
    low = fnoise(1403, 2.0, 0, 5)
    v = 0.70 + 0.10 * (sm - 0.5) + 0.05 * (fine - 0.5) + 0.05 * (low - 0.5)
    return np.dstack([v, v, v])


def tex_lampglow():
    fine = fnoise(1501, 0.8, 10, 120)
    v = 0.93 + 0.07 * (fine - 0.5) * 2.0
    return np.dstack([v * 1.0, v * 0.88, v * 0.62])


# ------------------------------------------------------------------ normal maps (from luminance)

# name: (strength, height sign).  Sign -1: dark pixels are high (for brick the bright mortar is recessed).
NORMAL_DEFS = {
    'T_Asphalt': (12.0, 1.0),
    'T_Sidewalk': (10.0, 1.0),
    'T_Concrete': (6.0, 1.0),
    'T_ConcreteDark': (6.0, 1.0),
    'T_BrickRed': (8.0, -1.0),
    'T_BrickBrown': (8.0, -1.0),
    'T_Plaster': (5.0, 1.0),
    'T_PlasterGrey': (5.0, 1.0),
    'T_MetalBrushed': (6.0, 1.0),
    'T_Corrugated': (8.0, 1.0),
    'T_Wood': (8.0, 1.0),
    'T_WoodDark': (8.0, 1.0),
    'T_Rubber': (8.0, 1.0),
    'T_Grass': (14.0, 1.0),
    'T_Sand': (10.0, 1.0),
    'T_Paint': (6.0, 1.0),
    'T_Water': (12.0, 1.0),
    'T_Glass': (2.0, 1.0),
    'T_LampGlow': (1.0, 1.0),
    'T_Rust': (10.0, 1.0),
}


def write_normal(name, rgb, strength, sign):
    """Tangent-space normal map from luminance height (periodic Sobel, so it tiles)."""
    lum = rgb[..., 0] * 0.299 + rgb[..., 1] * 0.587 + rgb[..., 2] * 0.114
    h = lum * sign
    # Small blur removes single-pixel noise before the gradient.
    h = (h + np.roll(h, 1, 0) + np.roll(h, -1, 0) + np.roll(h, 1, 1) + np.roll(h, -1, 1)) / 5.0
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * strength
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * strength
    nx, ny, nz = -gx, -gy, np.ones_like(h)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz)
    save(name + '_N', np.dstack([nx * inv, ny * inv, nz * inv]) * 0.5 + 0.5)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    textures = {
        'T_Asphalt': tex_asphalt(),
        'T_Sidewalk': tex_sidewalk(),
        'T_Concrete': tex_concrete(301, 0.60, 1.0),
        'T_ConcreteDark': tex_concrete(321, 0.34, 0.5),
        'T_BrickRed': tex_brick(401, (0.63, 0.28, 0.21), (0.46, 0.22, 0.17), (0.72, 0.70, 0.65)),
        'T_BrickBrown': tex_brick(431, (0.53, 0.35, 0.25), (0.40, 0.27, 0.20), (0.68, 0.65, 0.58)),
        'T_Plaster': tex_plaster(501, (0.78, 0.70, 0.56)),
        'T_PlasterGrey': tex_plaster(531, (0.64, 0.64, 0.62), 0.9),
        'T_MetalBrushed': tex_metal_brushed(),
        'T_Corrugated': tex_corrugated(),
        'T_Wood': tex_wood(700, (0.62, 0.47, 0.31), (0.42, 0.30, 0.18)),
        'T_WoodDark': tex_wood(730, (0.42, 0.30, 0.19), (0.26, 0.17, 0.10), 0.95),
        'T_Rubber': tex_rubber(),
        'T_Grass': tex_grass(),
        'T_Sand': tex_sand(),
        'T_Paint': tex_paint(),
        'T_Water': tex_water(),
        'T_Glass': tex_glass(),
        'T_LampGlow': tex_lampglow(),
        'T_Rust': tex_rust(),
    }
    for name, rgb in textures.items():
        save(name, rgb)
        if name in NORMAL_DEFS:
            s, sign = NORMAL_DEFS[name]
            write_normal(name, np.clip(rgb, 0.0, 1.0), s, sign)
    files = sorted(os.listdir(OUT_DIR))
    print('generated %d files in %s' % (len(files), OUT_DIR))
    for f in files:
        print(' ', f)


if __name__ == '__main__':
    main()
