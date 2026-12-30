import unreal, traceback, math, time

OUT = r'C:\Users\Dcimi\AppData\Local\Temp\pd_mapgen_out.txt'
LINES = []
T0 = time.time()
def log(*a):
    LINES.append(' '.join(str(x) for x in a))

COUNTS = {}
EAS = None
MESHES = {}
MATERIALS = {}
MAP_PATH = '/Game/PD/Maps/PD_BattleMap'

MAT_DEFS = {
    'Asphalt': ((0.045, 0.047, 0.050), 0.92),
    'Sidewalk': ((0.33, 0.32, 0.30), 0.88),
    'Concrete': ((0.42, 0.41, 0.39), 0.85),
    'ConcreteDark': ((0.13, 0.13, 0.14), 0.88),
    'BrickRed': ((0.28, 0.095, 0.07), 0.90),
    'BrickBrown': ((0.20, 0.12, 0.085), 0.90),
    'Plaster': ((0.50, 0.43, 0.33), 0.88),
    'PlasterGrey': ((0.34, 0.35, 0.36), 0.86),
    'Metal': ((0.30, 0.32, 0.34), 0.45),
    'MetalDark': ((0.07, 0.075, 0.08), 0.50),
    'ContainerBlue': ((0.03, 0.12, 0.32), 0.55),
    'ContainerRed': ((0.33, 0.05, 0.04), 0.55),
    'ContainerGreen': ((0.04, 0.18, 0.09), 0.55),
    'ContainerOrange': ((0.50, 0.21, 0.03), 0.55),
    'Wood': ((0.32, 0.20, 0.10), 0.82),
    'WoodDark': ((0.16, 0.10, 0.055), 0.85),
    'Glass': ((0.02, 0.035, 0.05), 0.08),
    'Rubber': ((0.015, 0.015, 0.016), 0.95),
    'Grass': ((0.06, 0.16, 0.05), 0.95),
    'Sand': ((0.50, 0.42, 0.28), 0.95),
    'PaintYellow': ((0.62, 0.45, 0.03), 0.60),
    'PaintRed': ((0.40, 0.05, 0.04), 0.60),
    'PaintWhite': ((0.62, 0.62, 0.60), 0.60),
    'ConeOrange': ((0.85, 0.22, 0.02), 0.60),
    'CarRed': ((0.25, 0.03, 0.03), 0.35),
    'CarBlue': ((0.04, 0.07, 0.20), 0.35),
    'CarWhite': ((0.55, 0.56, 0.56), 0.35),
    'Water': ((0.03, 0.07, 0.09), 0.05),
    'LampGlow': ((0.95, 0.85, 0.60), 0.30),
    'Rust': ((0.20, 0.10, 0.05), 0.90),
    'BinGreen': ((0.04, 0.10, 0.05), 0.60),
    'CarBlack': ((0.02, 0.02, 0.025), 0.30),
    'CarYellow': ((0.60, 0.42, 0.02), 0.35),
    'CarGreen': ((0.04, 0.12, 0.06), 0.35),
    'CarSilver': ((0.35, 0.36, 0.38), 0.28),
    'Military': ((0.09, 0.11, 0.05), 0.62),
    'Forklift': ((0.62, 0.33, 0.02), 0.55),
}

def finish():
    LINES.append('elapsed=%.1fs' % (time.time() - T0))
    try:
        open(OUT, 'w').write('\n'.join(LINES))
    except Exception:
        pass

def make_materials():
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mel = unreal.MaterialEditingLibrary
    parent = unreal.load_asset('/Engine/BasicShapes/BasicShapeMaterial')
    try:
        unreal.EditorAssetLibrary.make_directory('/Game/PD/Materials')
    except Exception as e:
        log('make_directory err', e)
    for name, (rgb, rough) in MAT_DEFS.items():
        path = '/Game/PD/Materials/M_' + name
        mi = None
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(path):
                mi = unreal.load_asset(path)
            else:
                fac = unreal.MaterialInstanceConstantFactoryNew()
                mi = tools.create_asset('M_' + name, '/Game/PD/Materials', unreal.MaterialInstanceConstant, fac)
                if mi:
                    mel.set_material_instance_parent(mi, parent)
                    mel.set_material_instance_vector_parameter_value(mi, 'Color', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
                    mel.set_material_instance_scalar_parameter_value(mi, 'Roughness', rough)
                    unreal.EditorAssetLibrary.save_asset(path)
        except Exception as e:
            log('mat ERR', name, e)
        if mi:
            MATERIALS[name] = mi
        else:
            log('mat MISSING', name)

def resolve_materials():
    # Prefer the textured instances M_T_<Name> when the textures agent has produced them.
    n = 0
    missing = []
    for name in MAT_DEFS:
        tpath = '/Game/PD/Materials/M_T_' + name
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(tpath):
                m = unreal.load_asset(tpath)
                if m:
                    MATERIALS[name] = m
                    n += 1
                    continue
        except Exception as e:
            log('tex mat ERR', name, e)
        missing.append(name)
    log('textured materials in use: %d/%d' % (n, len(MAT_DEFS)))
    if missing:
        log('flat fallback materials:', ', '.join(missing))
    return n

def pset(obj, prop, value, tag='pset'):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:
        log(tag, 'ERR', prop, e)
        return False

def spawn(mesh_name, label, folder, x, y, z, sx, sy, sz, mat, yaw=0.0, pitch=0.0, roll=0.0, coll=True):
    a = EAS.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z), unreal.Rotator(pitch=pitch, yaw=yaw, roll=roll))
    c = a.static_mesh_component
    c.set_static_mesh(MESHES[mesh_name])
    m = MATERIALS.get(mat)
    if m:
        c.set_material(0, m)
    a.set_actor_scale3d(unreal.Vector(sx / 100.0, sy / 100.0, sz / 100.0))
    if not coll:
        try:
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        except Exception:
            c.set_editor_property('collision_enabled', unreal.CollisionEnabled.NO_COLLISION)
    try:
        a.set_actor_label(label)
    except Exception:
        pass
    try:
        a.set_folder_path(folder)
    except Exception:
        pass
    # Destruction tags: Env/Ground and Block_* geometry endure explosions, everything else can be destroyed.
    # Vehicle parts also carry PDDestructible + PDVehicle so the MOAB can spawn wreck debris per vehicle.
    try:
        if folder == 'Env/Ground' or label.startswith('Block_'):
            a.set_editor_property('tags', [unreal.Name('PDEnduring')])
        elif folder == 'Cover/Vehicles':
            a.set_editor_property('tags', [unreal.Name('PDDestructible'), unreal.Name('PDVehicle')])
        else:
            a.set_editor_property('tags', [unreal.Name('PDDestructible')])
    except Exception as e:
        log('tag ERR', label, e)
    COUNTS[folder] = COUNTS.get(folder, 0) + 1
    return a

def box(label, folder, x, y, bottom, sx, sy, sz, mat, yaw=0.0, roll=0.0, pitch=0.0, coll=True):
    return spawn('Cube', label, folder, x, y, bottom + sz * 0.5, sx, sy, sz, mat, yaw, pitch, roll, coll)

def cyl(label, folder, x, y, bottom, dia, h, mat, yaw=0.0, roll=0.0, pitch=0.0, coll=True):
    return spawn('Cylinder', label, folder, x, y, bottom + h * 0.5, dia, dia, h, mat, yaw, pitch, roll, coll)

def sph(label, folder, x, y, bottom, dia, mat, sz_frac=1.0, yaw=0.0, coll=True):
    return spawn('Sphere', label, folder, x, y, bottom + dia * sz_frac * 0.5, dia, dia, dia * sz_frac, mat, yaw, 0.0, 0.0, coll)

def cone(label, folder, x, y, bottom, dia, h, mat, coll=True):
    return spawn('Cone', label, folder, x, y, bottom + h * 0.5, dia, dia, h, mat, 0.0, 0.0, 0.0, coll)

def yrot(dx, dy, yaw_deg):
    a = math.radians(yaw_deg)
    return (dx * math.cos(a) - dy * math.sin(a), dx * math.sin(a) + dy * math.cos(a))

def road_markings():
    folder = 'Env/Ground'
    # zebra crossings (stripes long along the travel direction X, repeated across Y)
    for ci, cx0 in enumerate([-1350.0, 2300.0]):
        for i in range(11):
            box('Zebra_%d_%d' % (ci, i), folder, cx0, -500.0 + i * 100.0, 0.6, 300.0, 48.0, 1.4, 'PaintWhite', coll=False)
    # stop lines before each crossing (one per lane, centre line at y = 0)
    for si, sx0 in enumerate([-1560.0, 2520.0]):
        box('StopLine_N_%d' % si, folder, sx0, 300.0, 0.6, 34.0, 560.0, 1.4, 'PaintWhite', coll=False)
        box('StopLine_S_%d' % si, folder, sx0, -300.0, 0.6, 34.0, 560.0, 1.4, 'PaintWhite', coll=False)
    # parking bay ticks along the south curb
    for i, px in enumerate([-4050.0, -3800.0, -3550.0, 2750.0, 3000.0, 3250.0, 3600.0]):
        box('ParkTick_%d' % i, folder, px, -460.0, 0.6, 12.0, 280.0, 1.4, 'PaintWhite', coll=False)
    # worn road patches
    for i, (px, py, pw, pd) in enumerate([(-2400.0, 210.0, 420.0, 190.0), (-620.0, -330.0, 310.0, 140.0), (880.0, 260.0, 380.0, 160.0), (2700.0, -250.0, 340.0, 150.0)]):
        box('RoadPatch_%d' % i, folder, px, py, 0.4, pw, pd, 0.8, 'Asphalt', yaw=(i * 13.0) - 15.0, coll=False)

def rain_water():
    for i, (px, py, pw, pd) in enumerate([(-2250.0, -260.0, 230.0, 120.0), (-520.0, 380.0, 180.0, 95.0), (760.0, -420.0, 260.0, 130.0), (1980.0, 230.0, 170.0, 90.0), (3260.0, -300.0, 200.0, 105.0), (-3700.0, 180.0, 190.0, 100.0)]):
        box('Puddle_%d' % i, 'Env/Ground', px, py, 0.3, pw, pd, 1.0, 'Water', yaw=(i * 23.0) - 30.0, coll=False)
    for i, (mx, my) in enumerate([(-2900.0, 250.0), (-400.0, -220.0), (1550.0, 300.0), (2800.0, -150.0)]):
        cyl('Manhole_%d' % i, 'Env/Ground', mx, my, 0.5, 76.0, 1.6, 'MetalDark', coll=False)

def curbs():
    for i, (a, b) in enumerate([(-4300.0, -2400.0), (-1600.0, 1800.0), (2600.0, 4300.0)]):
        box('Curb_N_%d' % i, 'Env/Ground', (a + b) * 0.5, 603.0, 0.0, b - a, 14.0, 17.0, 'Concrete', coll=False)
        box('Curb_S_%d' % i, 'Env/Ground', (a + b) * 0.5, -603.0, 0.0, b - a, 14.0, 17.0, 'Concrete', coll=False)

def power_poles():
    folder = 'Props/Street'
    xs = [-2500.0, 200.0, 3500.0]
    for side, y in (('N', 640.0), ('S', -640.0)):
        for i, px in enumerate(xs):
            cyl('PowerPole_%s_%d' % (side, i), folder, px, y, 0.0, 24.0, 800.0, 'WoodDark')
            box('PowerPole_%s_%d_Arm' % (side, i), folder, px, y, 744.0, 12.0, 170.0, 12.0, 'WoodDark', coll=False)
            for ci in (-70.0, 0.0, 70.0):
                cyl('PowerPole_%s_%d_Ins_%d' % (side, i, int(ci)), folder, px, y + ci, 756.0, 8.0, 14.0, 'Glass', coll=False)
        for i in range(len(xs) - 1):
            x0, x1 = xs[i], xs[i + 1]
            for ci in (-70.0, 70.0):
                box('Cable_%s_%d_%d' % (side, i, int(ci)), folder, (x0 + x1) * 0.5, y + ci, 768.0, x1 - x0, 1.6, 1.6, 'MetalDark', coll=False)

def trash_bags():
    bags = [(-1400.0, 760.0, 15.0), (-1362.0, 792.0, 15.0), (2740.0, -770.0, 15.0), (1110.0, 2420.0, 4.0), (1790.0, -800.0, 15.0), (2830.0, 792.0, 15.0)]
    for i, (tx, ty, tb) in enumerate(bags):
        sph('TrashBag_%d' % i, 'Props/Street', tx, ty, tb, 46.0 + (i % 3) * 8.0, 'Rubber', sz_frac=0.8, coll=False)

def graffiti_panels():
    # flat paint panels low on the facades (below the ground-floor window sills)
    panels = [(-1250.0, 895.5, 22.0, 180.0, 70.0, 'ContainerBlue'), (-700.0, 895.5, 22.0, 140.0, 62.0, 'PaintRed'),
              (900.0, 895.5, 22.0, 200.0, 68.0, 'PaintWhite'), (-800.0, -895.5, 22.0, 190.0, 70.0, 'PaintYellow'),
              (1400.0, -895.5, 22.0, 150.0, 64.0, 'PaintRed'), (-3650.0, -895.5, 22.0, 170.0, 68.0, 'ContainerBlue')]
    for i, (gx, gy, gb, gw, gh, gm) in enumerate(panels):
        box('Graffiti_%d' % i, 'Props/Street', gx, gy, gb, gw, 5.0, gh, gm, coll=False)
        box('Graffiti_%d_B' % i, 'Props/Street', gx + 18.0, gy + (1.0 if gy > 0 else -1.0), gb + 12.0, gw * 0.55, 4.0, gh * 0.55, 'PaintWhite', coll=False)

def warehouse_extra():
    folder = 'Env/Warehouse'
    racks = [(2920.0, 1620.0), (2920.0, 2050.0), (4050.0, 1500.0)]
    for ri, (rx, ry) in enumerate(racks):
        for pi, poff in enumerate((-88.0, 88.0)):
            box('WH_Rack_%d_Post_%d' % (ri, pi), folder, rx, ry + poff, 8.0, 12.0, 12.0, 240.0, 'Metal')
        for si in range(3):
            box('WH_Rack_%d_Shelf_%d' % (ri, si), folder, rx, ry, 48.0 + si * 80.0, 190.0, 188.0, 8.0, 'WoodDark', coll=False)
        box('WH_Rack_%d_Box_0' % ri, folder, rx, ry - 44.0, 56.0, 70.0, 70.0, 58.0, 'Wood', coll=False)
        box('WH_Rack_%d_Box_1' % ri, folder, rx, ry + 44.0, 136.0, 60.0, 60.0, 48.0, 'ContainerOrange' if ri % 2 else 'ContainerGreen', coll=False)
    for li, lx in enumerate((2950.0, 3400.0, 3850.0)):
        box('WH_CeilingLight_%d' % li, folder, lx, 1600.0, 647.0, 260.0, 34.0, 5.0, 'LampGlow', coll=False)


# ------------------------------------------------------------------ buildings
def building(name, x0, x1, front_y, dirn, floors, body_mat, trim_mat, has_awning, door_off, seed):
    folder = 'Env/Buildings'
    cx = (x0 + x1) * 0.5
    w = x1 - x0
    fh = 320.0
    h = floors * fh
    box(name + '_Body', folder, cx, front_y + dirn * 500.0, 0.0, w, 1000.0, h, body_mat)
    box(name + '_Parapet', folder, cx, front_y + dirn * 500.0, h, w + 40.0, 1040.0, 70.0, trim_mat)
    box(name + '_Plinth', folder, cx, front_y - dirn * 6.0, 0.0, w, 12.0, 30.0, 'ConcreteDark', coll=False)
    try:
        box(name + '_RoofUnit', folder, cx + w * 0.2, front_y + dirn * 650.0, h + 70.0, 260.0, 220.0, 130.0, 'Metal', coll=False)
    except Exception:
        pass
    # roof clutter: vent or water tank on the left side, plus a flue pipe
    try:
        if seed % 3 == 0:
            tx = cx - w * 0.31
            for li, (lx, ly) in enumerate([(-50.0, -50.0), (50.0, -50.0), (-50.0, 50.0), (50.0, 50.0)]):
                box('%s_TankLeg_%d' % (name, li), folder, tx + lx, front_y + dirn * 610.0 + ly, h + 70.0, 10.0, 10.0, 82.0, 'MetalDark', coll=False)
            cyl(name + '_WaterTank', folder, tx, front_y + dirn * 610.0, h + 152.0, 148.0, 170.0, 'Rust', coll=False)
            cyl(name + '_WaterTankCap', folder, tx, front_y + dirn * 610.0, h + 322.0, 60.0, 22.0, 'MetalDark', coll=False)
        else:
            box(name + '_RoofVent', folder, cx - w * 0.28, front_y + dirn * 590.0, h + 70.0, 74.0, 74.0, 58.0, 'Metal', coll=False)
            box(name + '_RoofVentTop', folder, cx - w * 0.28, front_y + dirn * 590.0, h + 128.0, 92.0, 92.0, 8.0, 'MetalDark', coll=False)
        cyl(name + '_RoofFlue', folder, cx - w * 0.08, front_y + dirn * 730.0, h + 70.0, 26.0, 100.0, 'MetalDark', coll=False)
        cyl(name + '_RoofFlueCap', folder, cx - w * 0.08, front_y + dirn * 730.0, h + 170.0, 38.0, 10.0, 'Metal', coll=False)
    except Exception as e:
        log('roof detail ERR', name, e)
    # door
    dx = cx + door_off
    box(name + '_Door', folder, dx, front_y - dirn * 2.0, 15.0, 140.0, 9.0, 232.0, 'WoodDark' if seed % 2 == 0 else 'MetalDark', coll=False)
    box(name + '_JambL', folder, dx - 79.0, front_y - dirn * 5.0, 15.0, 18.0, 14.0, 252.0, trim_mat, coll=False)
    box(name + '_JambR', folder, dx + 79.0, front_y - dirn * 5.0, 15.0, 18.0, 14.0, 252.0, trim_mat, coll=False)
    box(name + '_Lintel', folder, dx, front_y - dirn * 5.0, 267.0, 176.0, 14.0, 20.0, trim_mat, coll=False)
    # window rows
    ac_done = 0
    usable = w - 280.0
    n = max(2, int(usable / 225.0))
    spacing = usable / n
    win_w = min(150.0, spacing - 70.0)
    for f in range(floors):
        wb = f * fh + (100.0 if f == 0 else 95.0)
        for k in range(n):
            wx = x0 + 140.0 + spacing * (k + 0.5)
            if f == 0 and abs(wx - dx) < (win_w * 0.5 + 105.0):
                continue
            box('%s_Win_g%d_%d' % (name, f, k), folder, wx, front_y - dirn * 2.0, wb, win_w, 8.0, 150.0, 'Glass', coll=False)
            box('%s_Sill_g%d_%d' % (name, f, k), folder, wx, front_y - dirn * 8.0, wb - 9.0, win_w + 16.0, 16.0, 9.0, trim_mat, coll=False)
            box('%s_Lintel_g%d_%d' % (name, f, k), folder, wx, front_y - dirn * 8.0, wb + 150.0, win_w + 22.0, 16.0, 12.0, trim_mat, coll=False)
            box('%s_Mull_g%d_%d' % (name, f, k), folder, wx, front_y - dirn * 6.0, wb, 6.0, 8.0, 150.0, trim_mat, coll=False)
            if f > 0 and ac_done < 2 and ((k + f + seed) % 5 == 0):
                ac_done += 1
                box('%s_AC_%d' % (name, ac_done), folder, wx, front_y - dirn * 17.0, wb - 62.0, 74.0, 34.0, 48.0, 'Metal', coll=False)
    if has_awning:
        for i in range(2):
            m = 'PaintRed' if (i + seed) % 2 == 0 else 'PaintWhite'
            box('%s_Awning_%d' % (name, i), folder, dx - 65.0 + i * 130.0, front_y - dirn * 46.0, 300.0, 130.0, 96.0, 6.0, m, roll=dirn * 14.0, coll=False)
    if seed % 2 == 0:
        box(name + '_Sign', folder, dx + (0.0 if has_awning else 140.0), front_y - dirn * 4.0, 372.0, 190.0, 8.0, 48.0, 'PaintYellow' if seed % 4 == 0 else 'PaintBlue' if 'PaintBlue' in MAT_DEFS else 'Metal', coll=False)
    # drain pipe on the right corner and two posters beside the door
    try:
        cyl(name + '_Drain', folder, x1 - 30.0, front_y - dirn * 12.0, 0.0, 12.0, h - 40.0, 'MetalDark', coll=False)
        box('%s_Poster_0' % name, folder, dx - 155.0, front_y - dirn * 3.5, 125.0, 66.0, 6.0, 92.0, 'PaintYellow' if seed % 3 else 'PaintWhite', coll=False)
        box('%s_Poster_1' % name, folder, dx + 155.0, front_y - dirn * 3.5, 140.0, 54.0, 6.0, 78.0, 'PaintWhite' if seed % 3 else 'PaintRed', coll=False)
    except Exception as e:
        log('facade detail ERR', name, e)

def warehouse():
    folder = 'Env/Warehouse'
    x0, x1, y0, y1 = 2650.0, 4300.0, 900.0, 2300.0
    t = 50.0
    H = 700.0
    cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    w, d = x1 - x0, y1 - y0
    # wall color: concrete panels
    wall = 'PlasterGrey'
    # south wall (street side) with doorway x 3200..3600
    d0, d1, dh = 3200.0, 3600.0, 360.0
    box('WH_South_L', folder, (x0 + d0) * 0.5, y0 + t * 0.5, 0.0, d0 - x0, t, H, wall)
    box('WH_South_R', folder, (d1 + x1) * 0.5, y0 + t * 0.5, 0.0, x1 - d1, t, H, wall)
    box('WH_South_Top', folder, (d0 + d1) * 0.5, y0 + t * 0.5, dh, d1 - d0, t, H - dh, wall)
    # north wall with doorway x 2900..3300
    n0, n1 = 2900.0, 3300.0
    box('WH_North_L', folder, (x0 + n0) * 0.5, y1 - t * 0.5, 0.0, n0 - x0, t, H, wall)
    box('WH_North_R', folder, (n1 + x1) * 0.5, y1 - t * 0.5, 0.0, x1 - n1, t, H, wall)
    box('WH_North_Top', folder, (n0 + n1) * 0.5, y1 - t * 0.5, dh, n1 - n0, t, H - dh, wall)
    # west wall and east wall
    box('WH_West', folder, x0 + t * 0.5, cy, 0.0, t, d - 2 * t, H, wall)
    box('WH_East', folder, x1 - t * 0.5, cy, 0.0, t, d - 2 * t, H, wall)
    # roof slab
    box('WH_Roof', folder, cx, cy, H - 45.0, w + 60.0, d + 60.0, 45.0, 'ConcreteDark')
    # interior floor
    box('WH_Floor', folder, cx, cy, 0.0, w - 2 * t, d - 2 * t, 8.0, 'Concrete', coll=True)
    # interior pillars
    for i, (px, py) in enumerate([(3000.0, 1350.0), (3000.0, 1850.0), (3800.0, 1350.0), (3800.0, 1850.0)]):
        box('WH_Pillar_%d' % i, folder, px, py, 8.0, 46.0, 46.0, H - 53.0, 'Metal')
    # doorway frames
    box('WH_DoorS_L', folder, d0 - 8.0, y0 + t * 0.5, 0.0, 16.0, t + 16.0, dh, 'Metal', coll=False)
    box('WH_DoorS_R', folder, d1 + 8.0, y0 + t * 0.5, 0.0, 16.0, t + 16.0, dh, 'Metal', coll=False)
    box('WH_DoorS_T', folder, (d0 + d1) * 0.5, y0 + t * 0.5, dh - 6.0, d1 - d0 + 44.0, t + 16.0, 18.0, 'Metal', coll=False)
    box('WH_DoorN_L', folder, n0 - 8.0, y1 - t * 0.5, 0.0, 16.0, t + 16.0, dh, 'Metal', coll=False)
    box('WH_DoorN_R', folder, n1 + 8.0, y1 - t * 0.5, 0.0, 16.0, t + 16.0, dh, 'Metal', coll=False)
    box('WH_DoorN_T', folder, (n0 + n1) * 0.5, y1 - t * 0.5, dh - 6.0, n1 - n0 + 44.0, t + 16.0, 18.0, 'Metal', coll=False)
    # facade windows (high strip windows, decorative)
    for i in range(4):
        box('WH_Win_%d' % i, folder, 2850.0 + i * 360.0, y0 - 2.0, 470.0, 220.0, 8.0, 90.0, 'Glass', coll=False)
    # interior props
    box('WH_CR_1', folder, 2760.0, 1280.0, 8.0, 110.0, 110.0, 110.0, 'Wood')
    box('WH_CR_2', folder, 2760.0, 1405.0, 8.0, 95.0, 95.0, 95.0, 'Wood')
    box('WH_CR_3', folder, 2760.0, 1405.0, 103.0, 80.0, 80.0, 80.0, 'Wood')
    box('WH_CR_4', folder, 4150.0, 2100.0, 8.0, 110.0, 110.0, 110.0, 'Wood')
    box('WH_CR_5', folder, 4150.0, 1970.0, 8.0, 100.0, 100.0, 100.0, 'Wood', yaw=8.0)
    box('WH_CR_6', folder, 4150.0, 2100.0, 118.0, 85.0, 85.0, 85.0, 'Wood', yaw=-6.0)
    cyl('WH_Barrel_1', folder, 2790.0, 1160.0, 8.0, 60.0, 92.0, 'ContainerBlue')
    cyl('WH_Barrel_2', folder, 2790.0, 1090.0, 8.0, 60.0, 92.0, 'PaintRed')
    box('WH_Pallet_1', folder, 3860.0, 2150.0, 8.0, 120.0, 100.0, 14.0, 'WoodDark', yaw=5.0)
    box('WH_Pallet_2', folder, 3860.0, 2150.0, 22.0, 120.0, 100.0, 14.0, 'WoodDark', yaw=5.0)
    box('WH_Pallet_3', folder, 3860.0, 2150.0, 36.0, 120.0, 100.0, 14.0, 'WoodDark', yaw=5.0)

# ------------------------------------------------------------------ cover builders
def car(name, x, y, yaw_deg, paint):
    folder = 'Cover/Vehicles'
    L, W, H = 440.0, 185.0, 72.0
    bz = 32.0
    box(name + '_Body', folder, x, y, bz, L, W, H, paint, yaw=yaw_deg)
    ox, oy = yrot(-25.0, 0.0, yaw_deg)
    box(name + '_Cabin', folder, x + ox, y + oy, bz + H, 220.0, 168.0, 62.0, paint, yaw=yaw_deg)
    for sx_off in (-135.0, 135.0):
        for sy_off in (-93.0, 93.0):
            wx, wy = yrot(sx_off, sy_off, yaw_deg)
            cyl('%s_Wheel_%d_%d' % (name, int(sx_off), int(sy_off)), folder, x + wx, y + wy, 0.0, 62.0, 24.0, 'Rubber', yaw=yaw_deg, roll=90.0)
    # side windows (decorative)
    for sy_off in (-84.0, 84.0):
        gx, gy = yrot(-25.0, sy_off, yaw_deg)
        box('%s_Glass_%d' % (name, int(sy_off)), folder, x + gx, y + gy, bz + H + 14.0, 160.0, 4.0, 36.0, 'Glass', yaw=yaw_deg, coll=False)
    # bumpers / lights hint
    fx, fy = yrot(220.0, 0.0, yaw_deg)
    box(name + '_BumperF', folder, x + fx, y + fy, bz + 8.0, 10.0, 170.0, 22.0, 'MetalDark', yaw=yaw_deg, coll=False)
    bx, by = yrot(-220.0, 0.0, yaw_deg)
    box(name + '_BumperR', folder, x + bx, y + by, bz + 8.0, 10.0, 170.0, 22.0, 'MetalDark', yaw=yaw_deg, coll=False)

def _vbuild(name, x, y, yaw, parts):
    folder = 'Cover/Vehicles'
    for i, p in enumerate(parts):
        dx, dy, dz, L, W, H, mat, coll = p
        px, py = yrot(dx, dy, yaw)
        box('%s_P%d' % (name, i), folder, x + px, y + py, dz, L, W, H, mat, yaw=yaw, coll=coll)


def _vwheels(name, x, y, yaw, xs, track, dia, width, quad_rear=False):
    folder = 'Cover/Vehicles'
    for sx_off in xs:
        sides = [-track, track]
        if quad_rear and sx_off < 0:
            sides = [-track, -track + 36.0, track - 36.0, track]
        for sy_off in sides:
            wx, wy = yrot(sx_off, sy_off, yaw)
            cyl('%s_Wheel_%d_%d' % (name, int(sx_off), int(sy_off)), folder, x + wx, y + wy, 0.0, dia, width, 'Rubber', yaw=yaw, roll=90.0)


def van(name, x, y, yaw, paint):
    # Delivery van: cargo box + cab + short hood.
    P = [
        (-65.0, 0.0, 36.0, 410.0, 200.0, 190.0, paint, True),
        (185.0, 0.0, 36.0, 140.0, 194.0, 130.0, paint, True),
        (270.0, 0.0, 36.0, 64.0, 188.0, 84.0, paint, True),
        (280.0, 0.0, 34.0, 12.0, 190.0, 26.0, 'MetalDark', False),
        (-272.0, 0.0, 34.0, 12.0, 196.0, 26.0, 'MetalDark', False),
        (300.0, 0.0, 66.0, 5.0, 100.0, 20.0, 'MetalDark', False),
        (300.0, 66.0, 78.0, 6.0, 36.0, 16.0, 'LampGlow', False),
        (300.0, -66.0, 78.0, 6.0, 36.0, 16.0, 'LampGlow', False),
        (-272.0, 78.0, 86.0, 5.0, 26.0, 30.0, 'PaintRed', False),
        (-272.0, -78.0, 86.0, 5.0, 26.0, 30.0, 'PaintRed', False),
        (254.0, 0.0, 118.0, 8.0, 178.0, 44.0, 'Glass', False),
        (252.0, 97.5, 126.0, 96.0, 4.0, 34.0, 'Glass', False),
        (252.0, -97.5, 126.0, 96.0, 4.0, 34.0, 'Glass', False),
        (-270.0, 0.0, 84.0, 5.0, 150.0, 54.0, 'Glass', False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (-185.0, 180.0), 98.0, 72.0, 26.0)


def sedan(name, x, y, yaw, paint):
    P = [
        (0.0, 0.0, 28.0, 450.0, 182.0, 58.0, paint, True),
        (-22.0, 0.0, 86.0, 220.0, 162.0, 50.0, paint, True),
        (-22.0, 0.0, 136.0, 190.0, 150.0, 4.0, paint, False),
        (228.0, 0.0, 30.0, 12.0, 176.0, 22.0, 'MetalDark', False),
        (-228.0, 0.0, 30.0, 12.0, 176.0, 22.0, 'MetalDark', False),
        (226.0, 0.0, 54.0, 5.0, 76.0, 16.0, 'MetalDark', False),
        (224.0, 62.0, 58.0, 6.0, 34.0, 14.0, 'LampGlow', False),
        (224.0, -62.0, 58.0, 6.0, 34.0, 14.0, 'LampGlow', False),
        (-226.0, 62.0, 64.0, 5.0, 34.0, 12.0, 'PaintRed', False),
        (-226.0, -62.0, 64.0, 5.0, 34.0, 12.0, 'PaintRed', False),
        (88.0, 0.0, 92.0, 8.0, 150.0, 42.0, 'Glass', False),
        (-132.0, 0.0, 92.0, 8.0, 150.0, 42.0, 'Glass', False),
        (-22.0, 83.0, 92.0, 180.0, 4.0, 40.0, 'Glass', False),
        (-22.0, -83.0, 92.0, 180.0, 4.0, 40.0, 'Glass', False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (-140.0, 140.0), 86.0, 62.0, 22.0)


def suv(name, x, y, yaw, paint):
    P = [
        (0.0, 0.0, 36.0, 470.0, 190.0, 84.0, paint, True),
        (-32.0, 0.0, 120.0, 290.0, 176.0, 64.0, paint, True),
        (-32.0, 0.0, 184.0, 260.0, 162.0, 5.0, paint, False),
        (-32.0, 50.0, 189.0, 180.0, 5.0, 5.0, 'MetalDark', False),
        (-32.0, -50.0, 189.0, 180.0, 5.0, 5.0, 'MetalDark', False),
        (238.0, 0.0, 38.0, 12.0, 184.0, 26.0, 'MetalDark', False),
        (-238.0, 0.0, 38.0, 12.0, 184.0, 26.0, 'MetalDark', False),
        (236.0, 0.0, 72.0, 5.0, 96.0, 22.0, 'MetalDark', False),
        (234.0, 66.0, 84.0, 6.0, 36.0, 16.0, 'LampGlow', False),
        (234.0, -66.0, 84.0, 6.0, 36.0, 16.0, 'LampGlow', False),
        (-236.0, 66.0, 90.0, 5.0, 34.0, 18.0, 'PaintRed', False),
        (-236.0, -66.0, 90.0, 5.0, 34.0, 18.0, 'PaintRed', False),
        (113.0, 0.0, 128.0, 8.0, 160.0, 48.0, 'Glass', False),
        (-178.0, 0.0, 128.0, 8.0, 160.0, 48.0, 'Glass', False),
        (-32.0, 90.0, 128.0, 250.0, 4.0, 46.0, 'Glass', False),
        (-32.0, -90.0, 128.0, 250.0, 4.0, 46.0, 'Glass', False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (-150.0, 150.0), 90.0, 74.0, 26.0)


def pickup(name, x, y, yaw, paint):
    P = [
        (0.0, 0.0, 36.0, 520.0, 196.0, 62.0, paint, True),
        (36.0, 0.0, 98.0, 170.0, 182.0, 72.0, paint, True),
        (36.0, 0.0, 170.0, 140.0, 168.0, 4.0, paint, False),
        (182.0, 0.0, 98.0, 114.0, 186.0, 16.0, paint, True),
        (-160.0, 92.0, 98.0, 230.0, 8.0, 32.0, paint, True),
        (-160.0, -92.0, 98.0, 230.0, 8.0, 32.0, paint, True),
        (-271.0, 0.0, 98.0, 8.0, 192.0, 32.0, paint, True),
        (-160.0, 0.0, 98.0, 222.0, 176.0, 4.0, 'WoodDark', False),
        (262.0, 0.0, 34.0, 12.0, 190.0, 26.0, 'MetalDark', False),
        (-262.0, 0.0, 34.0, 12.0, 190.0, 26.0, 'MetalDark', False),
        (260.0, 0.0, 62.0, 5.0, 104.0, 22.0, 'MetalDark', False),
        (258.0, 68.0, 72.0, 6.0, 36.0, 16.0, 'LampGlow', False),
        (258.0, -68.0, 72.0, 6.0, 36.0, 16.0, 'LampGlow', False),
        (-262.0, 74.0, 104.0, 5.0, 30.0, 14.0, 'PaintRed', False),
        (-262.0, -74.0, 104.0, 5.0, 30.0, 14.0, 'PaintRed', False),
        (121.0, 0.0, 106.0, 8.0, 166.0, 46.0, 'Glass', False),
        (-49.0, 0.0, 106.0, 8.0, 166.0, 44.0, 'Glass', False),
        (36.0, 91.0, 106.0, 130.0, 4.0, 42.0, 'Glass', False),
        (36.0, -91.0, 106.0, 130.0, 4.0, 42.0, 'Glass', False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (-165.0, 165.0), 94.0, 78.0, 28.0)


def box_truck(name, x, y, yaw, cab_paint):
    P = [
        (0.0, 0.0, 38.0, 720.0, 130.0, 14.0, 'MetalDark', True),
        (278.0, 0.0, 52.0, 176.0, 226.0, 168.0, cab_paint, True),
        (278.0, 0.0, 220.0, 150.0, 214.0, 6.0, cab_paint, False),
        (366.0, 0.0, 142.0, 8.0, 196.0, 52.0, 'Glass', False),
        (286.0, 113.5, 150.0, 110.0, 4.0, 44.0, 'Glass', False),
        (286.0, -113.5, 150.0, 110.0, 4.0, 44.0, 'Glass', False),
        (368.0, 0.0, 74.0, 6.0, 140.0, 34.0, 'MetalDark', False),
        (370.0, 84.0, 92.0, 6.0, 34.0, 16.0, 'LampGlow', False),
        (370.0, -84.0, 92.0, 6.0, 34.0, 16.0, 'LampGlow', False),
        (366.0, 0.0, 44.0, 14.0, 220.0, 26.0, 'MetalDark', False),
        (-108.0, 0.0, 52.0, 500.0, 240.0, 262.0, 'PaintWhite', True),
        (-108.0, 0.0, 314.0, 510.0, 250.0, 8.0, 'Metal', False),
        (-108.0, 121.5, 52.0, 506.0, 5.0, 262.0, 'Metal', False),
        (-108.0, -121.5, 52.0, 506.0, 5.0, 262.0, 'Metal', False),
        (-258.0, 0.0, 60.0, 6.0, 210.0, 230.0, 'MetalDark', False),
        (-360.0, 0.0, 44.0, 12.0, 236.0, 26.0, 'MetalDark', False),
        (-360.0, 96.0, 84.0, 6.0, 30.0, 14.0, 'PaintRed', False),
        (-360.0, -96.0, 84.0, 6.0, 30.0, 14.0, 'PaintRed', False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (285.0, -150.0, -280.0), 104.0, 96.0, 34.0, quad_rear=True)


def city_bus(name, x, y, yaw, paint):
    P = [
        (0.0, 0.0, 40.0, 1050.0, 250.0, 260.0, paint, True),
        (0.0, 0.0, 300.0, 320.0, 160.0, 26.0, 'PaintWhite', False),
        (0.0, 125.5, 150.0, 950.0, 4.0, 86.0, 'Glass', False),
        (0.0, -125.5, 150.0, 950.0, 4.0, 86.0, 'Glass', False),
        (526.0, 0.0, 120.0, 8.0, 222.0, 110.0, 'Glass', False),
        (-526.0, 0.0, 120.0, 8.0, 222.0, 110.0, 'Glass', False),
        (527.0, 0.0, 252.0, 5.0, 170.0, 30.0, 'LampGlow', False),
        (528.0, 0.0, 52.0, 14.0, 240.0, 28.0, 'MetalDark', False),
        (-528.0, 0.0, 52.0, 14.0, 240.0, 28.0, 'MetalDark', False),
        (528.0, 88.0, 74.0, 6.0, 36.0, 18.0, 'LampGlow', False),
        (528.0, -88.0, 74.0, 6.0, 36.0, 18.0, 'LampGlow', False),
        (-526.0, 88.0, 80.0, 5.0, 32.0, 20.0, 'PaintRed', False),
        (-526.0, -88.0, 80.0, 5.0, 32.0, 20.0, 'PaintRed', False),
        (300.0, 126.0, 44.0, 110.0, 4.0, 200.0, 'MetalDark', False),
        (300.0, -126.0, 44.0, 110.0, 4.0, 200.0, 'MetalDark', False),
        (-60.0, 126.0, 44.0, 100.0, 4.0, 180.0, 'PaintWhite', False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (-330.0, 340.0), 112.0, 100.0, 34.0)


def apc(name, x, y, yaw, paint='Military'):
    P = [
        (0.0, 0.0, 58.0, 660.0, 270.0, 116.0, paint, True),
        (0.0, 0.0, 174.0, 420.0, 220.0, 26.0, paint, True),
        (40.0, 0.0, 200.0, 220.0, 170.0, 62.0, paint, True),
        (40.0, 0.0, 262.0, 90.0, 90.0, 10.0, 'MetalDark', False),
        (310.0, 0.0, 66.0, 54.0, 250.0, 84.0, paint, True),
        (334.0, 0.0, 104.0, 10.0, 160.0, 26.0, 'Glass', False),
        (336.0, 92.0, 96.0, 6.0, 30.0, 14.0, 'LampGlow', False),
        (336.0, -92.0, 96.0, 6.0, 30.0, 14.0, 'LampGlow', False),
        (-334.0, 0.0, 50.0, 12.0, 250.0, 26.0, 'MetalDark', False),
        (-334.0, 80.0, 90.0, 5.0, 24.0, 14.0, 'PaintRed', False),
        (-334.0, -80.0, 90.0, 5.0, 24.0, 14.0, 'PaintRed', False),
        (0.0, 136.0, 96.0, 500.0, 4.0, 40.0, paint, False),
        (0.0, -136.0, 96.0, 500.0, 4.0, 40.0, paint, False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (232.0, 84.0, -100.0, -252.0), 126.0, 104.0, 44.0)
    folder = 'Cover/Vehicles'
    px, py = yrot(250.0, 0.0, yaw)
    cyl(name + '_Gun', folder, x + px, y + py, 110.0, 15.0, 230.0, 'MetalDark', yaw=yaw, pitch=90.0)


def forklift(name, x, y, yaw, paint='Forklift'):
    P = [
        (0.0, 0.0, 22.0, 210.0, 130.0, 72.0, paint, True),
        (-78.0, 0.0, 22.0, 64.0, 132.0, 104.0, 'MetalDark', True),
        (112.0, 42.0, 8.0, 14.0, 14.0, 264.0, 'MetalDark', True),
        (112.0, -42.0, 8.0, 14.0, 14.0, 264.0, 'MetalDark', True),
        (112.0, 0.0, 200.0, 10.0, 96.0, 12.0, 'MetalDark', False),
        (130.0, 0.0, 40.0, 8.0, 96.0, 60.0, 'MetalDark', False),
        (186.0, 44.0, 8.0, 110.0, 14.0, 5.0, 'Metal', True),
        (186.0, -44.0, 8.0, 110.0, 14.0, 5.0, 'Metal', True),
        (4.0, 38.0, 94.0, 8.0, 8.0, 100.0, 'MetalDark', False),
        (4.0, -38.0, 94.0, 8.0, 8.0, 100.0, 'MetalDark', False),
        (-52.0, 38.0, 94.0, 8.0, 8.0, 100.0, 'MetalDark', False),
        (-52.0, -38.0, 94.0, 8.0, 8.0, 100.0, 'MetalDark', False),
        (-24.0, 0.0, 192.0, 110.0, 96.0, 8.0, 'MetalDark', False),
        (-28.0, 0.0, 94.0, 58.0, 62.0, 16.0, 'Rubber', False),
        (-30.0, 0.0, 146.0, 8.0, 44.0, 46.0, 'Rubber', False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (-62.0, 68.0), 62.0, 50.0, 22.0)
    folder = 'Cover/Vehicles'
    px, py = yrot(-62.0, 0.0, yaw)
    cyl(name + '_Tank', folder, x + px, y + py, 126.0, 30.0, 46.0, 'PaintWhite', yaw=yaw, pitch=90.0)

def container(name, x, y, yaw_deg, mat, bottom=0.0):
    box(name, 'Cover/Containers', x, y, bottom, 605.0, 244.0, 259.0, mat, yaw=yaw_deg)
    # corner posts / ribs as decorative thin boxes on the long sides
    for i, off in enumerate((-240.0, -80.0, 80.0, 240.0)):
        for side in (-124.0, 124.0):
            px, py = yrot(off, side, yaw_deg)
            box('%s_Rib_%d_%d' % (name, i, int(side)), 'Cover/Containers', x + px, y + py, bottom + 8.0, 12.0, 8.0, 243.0, mat, yaw=yaw_deg, coll=False)

def barrier(name, x, y, yaw_deg, mat='Concrete'):
    box(name, 'Cover/Barriers', x, y, 0.0, 260.0, 62.0, 42.0, mat, yaw=yaw_deg)
    box(name + '_Top', 'Cover/Barriers', x, y, 42.0, 260.0, 34.0, 50.0, mat, yaw=yaw_deg)

def sandbag_wall(name, x, y, yaw_deg, rows=3, bags=4, bottom=0.0):
    bag_len, bag_dep, bag_h = 72.0, 48.0, 25.0
    for r in range(rows):
        n = bags - (r % 2 if rows > 2 else 0)
        off_x = (r % 2) * (bag_len * 0.5) - (bag_len * 0.25)
        for i in range(n):
            lx = off_x + (i - (n - 1) * 0.5) * bag_len
            ly = ((r % 2) * 2 - 1) * 2.0
            px, py = yrot(lx, ly, yaw_deg)
            sph('%s_b%d_%d' % (name, r, i), 'Cover/Sandbags', x + px, y + py, bottom + r * (bag_h - 3.0), 76.0, 'Sand', sz_frac=0.62, yaw=yaw_deg)
    # make bags narrower in depth
    pass

def crate(name, x, y, bottom, size, yaw=0.0):
    box(name, 'Cover/Crates', x, y, bottom, size, size, size, 'Wood', yaw=yaw)
    # metal corner straps decoration
    box(name + '_Band', 'Cover/Crates', x, y, bottom + size * 0.44, size + 4.0, size + 4.0, size * 0.10, 'WoodDark', yaw=yaw, coll=False)

def barrel(name, x, y, mat, bottom=0.0):
    cyl(name, 'Cover/Props', x, y, bottom, 60.0, 92.0, mat)

def dumpster(name, x, y, yaw_deg, bottom=0.0):
    box(name, 'Cover/Props', x, y, bottom, 220.0, 125.0, 125.0, 'BinGreen', yaw=yaw_deg)
    box(name + '_Lid', 'Cover/Props', x, y, bottom + 125.0, 226.0, 131.0, 10.0, 'MetalDark', yaw=yaw_deg, coll=False)

def street_lamp(name, x, y, side):
    # side = -1: lamp on north sidewalk, arm points to -Y (street); +1: south sidewalk, arm to +Y
    folder = 'Props/Street'
    bottom = 0.15
    cyl(name + '_Pole', folder, x, y, bottom, 16.0, 560.0, 'MetalDark')
    cyl(name + '_Base', folder, x, y, bottom, 34.0, 40.0, 'MetalDark')
    hx, hy = x, y + side * 95.0
    box(name + '_Arm', folder, x, y + side * 48.0, 552.0, 12.0, 100.0, 12.0, 'MetalDark', coll=False)
    box(name + '_Head', folder, hx, hy, 538.0, 30.0, 54.0, 16.0, 'MetalDark', coll=False)
    box(name + '_Glow', folder, hx, hy, 534.0, 22.0, 42.0, 4.0, 'LampGlow', coll=False)
    add_point_light(name + '_Light', hx, hy, 512.0, 1500.0, 1150.0, (1.0, 0.82, 0.58))

def add_point_light(name, x, y, z, intensity, radius, color):
    try:
        a = EAS.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, z), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
        c = a.get_component_by_class(unreal.PointLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_editor_property('intensity', intensity)
        c.set_editor_property('attenuation_radius', radius)
        c.set_editor_property('cast_shadows', False)
        c.set_editor_property('light_color', unreal.Color(r=int(color[0] * 255), g=int(color[1] * 255), b=int(color[2] * 255), a=255))
        a.set_actor_label(name)
        a.set_folder_path('Lighting')
        try:
            a.set_editor_property('tags', [unreal.Name('PDDestructible')])
        except Exception as e:
            log('light tag ERR', name, e)
        COUNTS['Lighting'] = COUNTS.get('Lighting', 0) + 1
    except Exception as e:
        log('pointlight ERR', name, e)

def stall(name, x, y, yaw_deg):
    folder = 'Props/Street'
    bottom = 0.15
    box(name + '_Table', folder, x, y, bottom, 240.0, 95.0, 85.0, 'Wood', yaw=yaw_deg)
    box(name + '_Cloth', folder, x, y, bottom + 85.0, 244.0, 99.0, 3.0, 'PaintRed', yaw=yaw_deg, coll=False)
    for i in range(4):
        m = 'PaintRed' if i % 2 == 0 else 'PaintWhite'
        lx = -90.0 + i * 60.0
        px, py = yrot(lx, 0.0, yaw_deg)
        box('%s_Awning_%d' % (name, i), folder, x + px, y + py, 245.0, 60.0, 180.0, 5.0, m, yaw=yaw_deg, roll=10.0, coll=False)
    for sx_off in (-112.0, 112.0):
        px, py = yrot(sx_off, 78.0, yaw_deg)
        cyl('%s_Pole_%d' % (name, int(sx_off)), folder, x + px, y + py, bottom, 6.0, 250.0, 'MetalDark', coll=False)
    # goods on the table
    for i, (lx, m) in enumerate([(-80.0, 'Wood'), (-25.0, 'ContainerOrange'), (30.0, 'Wood'), (82.0, 'ContainerGreen')]):
        px, py = yrot(lx, 5.0, yaw_deg)
        box('%s_Goods_%d' % (name, i), folder, x + px, y + py, bottom + 88.0, 40.0, 50.0, 28.0, m, yaw=yaw_deg, coll=False)

def pallet_stack(name, x, y, yaw_deg, n=3, bottom=0.0):
    for i in range(n):
        box('%s_%d' % (name, i), 'Props/Street', x, y, bottom + i * 15.0, 120.0, 100.0, 12.0, 'WoodDark', yaw=yaw_deg + (i * 2.0 - 3.0))

def rubble(name, x, y, seed):
    folder = 'Props/Street'
    offsets = [(0.0, 0.0, 52.0, 30.0), (62.0, 28.0, 38.0, 50.0), (-55.0, 35.0, 44.0, -20.0), (18.0, -54.0, 30.0, 66.0), (-40.0, -30.0, 26.0, 10.0)]
    for i, (ox, oy, s, yw) in enumerate(offsets[:4 + (seed % 2)]):
        box('%s_%d' % (name, i), folder, x + ox, y + oy, 0.0, s, s * 0.85, s * 0.6, 'Concrete', yaw=yw, pitch=(seed * 7 + i * 11) % 17 - 8.0, roll=(seed * 5 + i * 7) % 13 - 6.0)

# ------------------------------------------------------------------ main build
def build():
    global EAS
    log('START')
    make_materials()
    log('materials ok=%d missing=%d' % (len(MATERIALS), len(MAT_DEFS) - len(MATERIALS)))
    tex_n = resolve_materials()
    for mname in ('Cube', 'Sphere', 'Cylinder', 'Cone', 'Plane'):
        MESHES[mname] = unreal.load_asset('/Engine/BasicShapes/' + mname)
    EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if EAS is None:
        log('EditorActorSubsystem missing; abort')
        return
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
            unreal.EditorAssetLibrary.delete_asset(MAP_PATH)
            log('deleted old map')
    except Exception as e:
        log('delete old map err', e)
    ok = unreal.EditorLevelLibrary.new_level(MAP_PATH)
    log('new_level ->', ok)

    # ---------------- ground
    box('Ground_Asphalt', 'Env/Ground', 0.0, 0.0, -50.0, 9000.0, 7000.0, 50.0, 'Asphalt')
    # sidewalks (0.15 m high concrete)
    for i, (a, b) in enumerate([(-4300.0, -2400.0), (-1600.0, 1800.0), (2600.0, 4300.0)]):
        box('Sidewalk_N_%d' % i, 'Env/Ground', (a + b) * 0.5, 750.0, 0.0, b - a, 300.0, 15.0, 'Sidewalk')
        box('Sidewalk_S_%d' % i, 'Env/Ground', (a + b) * 0.5, -750.0, 0.0, b - a, 300.0, 15.0, 'Sidewalk')
    # alley strips slightly lighter (worn concrete) north/south back alleys
    box('Alley_N', 'Env/Ground', 0.0, 2300.0, 0.0, 8600.0, 800.0, 4.0, 'Sidewalk', coll=True)
    box('Alley_S', 'Env/Ground', 0.0, -2300.0, 0.0, 8600.0, 800.0, 4.0, 'Sidewalk', coll=True)
    # cross streets are plain asphalt (base). Add lane markings on main street
    for i in range(14):
        lx = -3900.0 + i * 600.0
        if -1150.0 < lx < 1150.0:
            continue
        box('LaneMark_%d' % i, 'Env/Ground', lx, 0.0, 0.5, 180.0, 14.0, 2.0, 'PaintYellow', coll=False)
    curbs()
    road_markings()
    rain_water()

    # ---------------- boundary blocks
    box('Block_North', 'Env/Blockout', 0.0, 3100.0, 0.0, 9000.0, 800.0, 1200.0, 'ConcreteDark')
    box('Block_South', 'Env/Blockout', 0.0, -3100.0, 0.0, 9000.0, 800.0, 1200.0, 'ConcreteDark')
    box('Block_West', 'Env/Blockout', -4400.0, 0.0, 0.0, 200.0, 7000.0, 1250.0, 'ConcreteDark')
    box('Block_East', 'Env/Blockout', 4400.0, 0.0, 0.0, 200.0, 7000.0, 1250.0, 'ConcreteDark')

    # ---------------- buildings
    building('N1', -4280.0, -3350.0, 900.0, 1, 3, 'BrickRed', 'Concrete', True, -120.0, 1)
    building('N2', -3350.0, -2450.0, 900.0, 1, 4, 'Concrete', 'PlasterGrey', False, 90.0, 2)
    building('N3', -1550.0, -450.0, 900.0, 1, 4, 'BrickBrown', 'Concrete', True, 60.0, 3)
    building('N4', -450.0, 550.0, 900.0, 1, 3, 'Plaster', 'Concrete', True, -80.0, 4)
    building('N5', 550.0, 1750.0, 900.0, 1, 3, 'BrickRed', 'Concrete', False, 140.0, 5)
    building('S1', -4280.0, -3400.0, -900.0, -1, 3, 'PlasterGrey', 'Concrete', False, -90.0, 6)
    building('S2', -3400.0, -2450.0, -900.0, -1, 4, 'BrickRed', 'Concrete', True, 110.0, 7)
    building('S3', -1550.0, -500.0, -900.0, -1, 3, 'BrickBrown', 'Concrete', False, -40.0, 8)
    building('S4', -500.0, 700.0, -900.0, -1, 4, 'Concrete', 'PlasterGrey', True, 50.0, 9)
    building('S5', 700.0, 1750.0, -900.0, -1, 3, 'Plaster', 'Concrete', False, -130.0, 10)
    building('S6', 2650.0, 3450.0, -900.0, -1, 3, 'BrickRed', 'Concrete', True, 80.0, 11)
    building('S7', 3450.0, 4280.0, -900.0, -1, 2, 'PlasterGrey', 'Concrete', False, -60.0, 12)
    warehouse()

    # ---------------- plaza island
    box('Plaza_Island', 'Env/Ground', 0.0, 0.0, 0.0, 1800.0, 520.0, 15.0, 'Sidewalk')
    cyl('Fountain_Rim', 'Props/Plaza', 0.0, 0.0, 15.0, 340.0, 55.0, 'Concrete')
    cyl('Fountain_Water', 'Props/Plaza', 0.0, 0.0, 62.0, 300.0, 8.0, 'Water', coll=False)
    cyl('Fountain_Pedestal', 'Props/Plaza', 0.0, 0.0, 60.0, 110.0, 165.0, 'Concrete')
    cyl('Fountain_Bowl', 'Props/Plaza', 0.0, 0.0, 225.0, 220.0, 30.0, 'Concrete')
    sph('Fountain_Top', 'Props/Plaza', 0.0, 0.0, 255.0, 80.0, 'Concrete')
    for px in (-760.0, 760.0):
        for sy in (-1.0, 1.0):
            py = sy * 150.0
            box('Planter_%d_%d' % (int(px), int(sy)), 'Props/Plaza', px, py, 15.0, 140.0, 140.0, 55.0, 'Concrete')
            sph('Bush_%d_%d' % (int(px), int(sy)), 'Props/Plaza', px, py, 70.0, 120.0, 'Grass', sz_frac=0.8, coll=False)
    for bx in (-420.0, 420.0):
        box('Bench_%d' % int(bx), 'Props/Plaza', bx, 0.0, 15.0, 55.0, 170.0, 42.0, 'Wood')
        box('BenchBack_%d' % int(bx), 'Props/Plaza', bx + (22.0 if bx < 0 else -22.0), 0.0, 57.0, 8.0, 170.0, 42.0, 'Wood', coll=False)
    for i, (bx, by) in enumerate([(-880.0, 285.0), (-440.0, 285.0), (440.0, 285.0), (880.0, 285.0), (-880.0, -285.0), (-440.0, -285.0), (440.0, -285.0), (880.0, -285.0)]):
        cyl('Bollard_%d' % i, 'Props/Plaza', bx, by, 15.0, 16.0, 75.0, 'PaintYellow')

    # ---------------- vehicles
    # Main street around the player start (-3900, -200 facing +X): red sedan and blue van are in
    # clear view from spawn, white sedan further down the road; bus and APC sit near the plaza.
    sedan('Car_Red_Start', -3450.0, 230.0, 12.0, 'CarRed')
    van('Van_Blue_Start', -3350.0, -300.0, 0.0, 'CarBlue')
    sedan('Car_Red_SW', -1300.0, 430.0, 15.0, 'CarRed')
    van('Van_White_E', 1250.0, -440.0, -12.0, 'CarWhite')
    sedan('Car_Blue_E', 3000.0, 440.0, 8.0, 'CarBlue')
    sedan('Sedan_Black_W', -2200.0, -480.0, 172.0, 'CarBlack')
    sedan('Sedan_Silver_E', 430.0, 470.0, 168.0, 'CarSilver')
    pickup('Pickup_Green_W', -2250.0, 480.0, 4.0, 'CarGreen')
    box_truck('BoxTruck_NW', -3750.0, 470.0, 0.0, 'CarRed')
    pickup('Pickup_E_Mid', 3200.0, -420.0, 174.0, 'CarGreen')
    suv('SUV_Black_E', 1950.0, -430.0, -6.0, 'CarBlack')
    suv('SUV_Center_E', 1500.0, -200.0, 176.0, 'CarSilver')
    sedan('Car_White_Mid', -1700.0, -250.0, 6.0, 'CarWhite')
    city_bus('CityBus_E', 2520.0, 460.0, 180.0, 'CarYellow')
    apc('APC_Centre', 2200.0, 120.0, -8.0, 'Military')
    forklift('Forklift_Warehouse', 3420.0, 1780.0, 180.0, 'Forklift')
    van('Van_AlleyN', -500.0, 2300.0, 0.0, 'CarSilver')
    pickup('Pickup_AlleyS', 2850.0, -2380.0, 4.0, 'CarBlue')

    # ---------------- containers
    container('Container_Blue_W1', -2900.0, 380.0, 8.0, 'ContainerBlue')
    container('Container_Red_W2', -2900.0, -380.0, 0.0, 'ContainerRed')
    container('Container_Orange_Mid', 1650.0, 420.0, 0.0, 'ContainerOrange')
    container('Container_Green_StackLow', 3700.0, -120.0, 90.0, 'ContainerGreen', 0.0)
    container('Container_Blue_StackTop', 3700.0, -120.0, 90.0, 'ContainerBlue', 259.0)
    container('Container_Red_AlleyN', -2000.0, 2300.0, 90.0, 'ContainerRed')
    container('Container_Orange_AlleySE', 2200.0, -2300.0, 0.0, 'ContainerOrange')
    container('Container_Green_AlleySW', 550.0, -2300.0, 0.0, 'ContainerGreen')

    # ---------------- barriers
    barrier('Barrier_W', -3300.0, 0.0, 0.0, 'PaintYellow')
    barrier('Barrier_W_Island', -1060.0, 0.0, 0.0, 'Concrete')
    barrier('Barrier_E_Island', 1060.0, 0.0, 0.0, 'Concrete')
    barrier('Barrier_CrossE', 2600.0, 0.0, 90.0, 'Concrete')
    barrier('Barrier_E_End', 3900.0, 330.0, 90.0, 'PaintYellow')
    barrier('Barrier_S_Curb', 200.0, -650.0, 5.0, 'Concrete')
    barrier('Barrier_NE_Alley', 2150.0, 2050.0, 0.0, 'PaintYellow')
    barrier('Barrier_Warehouse_Front', 3300.0, 60.0, 0.0, 'Concrete')

    # ---------------- sandbags
    sandbag_wall('Sandbags_N_Sidewalk', -600.0, 720.0, 0.0, 3, 4, 0.15)
    sandbag_wall('Sandbags_S_Sidewalk', 950.0, -720.0, 0.0, 3, 4, 0.15)
    sandbag_wall('Sandbags_AlleyN', 250.0, 2100.0, 0.0, 3, 4, 0.0)
    sandbag_wall('Sandbags_AlleyS', -1500.0, -2250.0, 0.0, 3, 4, 0.0)

    # ---------------- crates
    crates = [
        ('Crate_Start_N', -3850.0, 800.0, 0.0, 100.0, 0.0),
        ('Crate_Start_N_Top', -3850.0, 800.0, 100.0, 78.0, 12.0),
        ('Crate_SidewalkS', 590.0, -800.0, 15.0, 108.0, 0.0),
        ('Crate_SidewalkS_Top', 590.0, -800.0, 123.0, 80.0, -14.0),
        ('Crate_N_Corner', 1830.0, 650.0, 0.0, 100.0, 5.0),
        ('Crate_AlleyN_W', -1020.0, 2300.0, 4.0, 100.0, 0.0),
        ('Crate_AlleyN_W_Top', -1020.0, 2300.0, 104.0, 82.0, 20.0),
        ('Crate_AlleyS_W', -800.0, -2300.0, 4.0, 100.0, 0.0),
        ('Crate_AlleyS_W_Top', -800.0, -2300.0, 104.0, 85.0, -18.0),
        ('Crate_AlleyS_E', 3200.0, -2250.0, 4.0, 105.0, 0.0),
        ('Crate_AlleyN_E', 3500.0, 2350.0, 4.0, 100.0, 8.0),
    ]
    for c in crates:
        crate(c[0], c[1], c[2], c[3], c[4], c[5])

    # ---------------- barrels
    barrels = [
        (-2560.0, 800.0, 'ContainerBlue', 0.15), (-2680.0, 820.0, 'PaintRed', 0.15),
        (1480.0, 770.0, 'Metal', 0.15), (1585.0, 800.0, 'PaintRed', 0.15),
        (4180.0, 480.0, 'ContainerBlue', 0.0),
        (-2110.0, 2560.0, 'PaintRed', 0.0), (-2110.0, 2490.0, 'Metal', 0.0),
        (-3300.0, -810.0, 'Metal', 0.15),
        (4090.0, 1000.0, 'ContainerBlue', 0.08), (4160.0, 1010.0, 'PaintRed', 0.08),
        (2620.0, -2110.0, 'ContainerBlue', 0.0),
        (-1500.0, 650.0, 'PaintRed', 0.0),
    ]
    for i, (bx, by, bm, bb) in enumerate(barrels):
        barrel('Barrel_%d' % i, bx, by, bm, bb)

    # ---------------- dumpsters, pallets, rubble, cones, bins
    dumpster('Dumpster_NW', -1480.0, 800.0, 0.0, 0.15)
    dumpster('Dumpster_SE', 2700.0, -800.0, 0.0, 0.15)
    dumpster('Dumpster_AlleyN', 1050.0, 2450.0, 90.0, 4.0)
    pallet_stack('Pallet_W', -1390.0, 830.0, 4.0, 3, 0.15)
    pallet_stack('Pallet_AlleyN', 1200.0, 2300.0, -8.0, 3, 4.0)
    pallet_stack('Pallet_E', 4250.0, 520.0, 86.0, 2, 0.0)
    rubble('Rubble_NW', -1600.0, 640.0, 1)
    rubble('Rubble_SE', 1830.0, -640.0, 2)
    rubble('Rubble_AlleyS', -2250.0, -2600.0, 3)
    rubble('Rubble_AlleyN', 2950.0, 2550.0, 4)
    rubble('Rubble_E', 4240.0, -400.0, 5)
    rubble('Rubble_N_mid', 2040.0, 790.0, 6)
    rubble('Rubble_SW', -3460.0, -800.0, 7)
    rubble('Rubble_plaza_W', -1010.0, 240.0, 8)
    cones = [(-3200.0, 85.0), (-3185.0, -95.0), (-3420.0, 70.0), (980.0, 80.0), (1115.0, -75.0), (3540.0, -330.0), (3855.0, 255.0)]
    for i, (cx, cy) in enumerate(cones):
        cone('Cone_%d' % i, 'Props/Street', cx, cy, 0.0, 36.0, 56.0, 'ConeOrange', coll=False)
    bins = [(-3050.0, 820.0, 'MetalDark', 0.15), (1720.0, 820.0, 'BinGreen', 0.15), (845.0, -820.0, 'MetalDark', 0.15), (2880.0, 800.0, 'BinGreen', 0.15)]
    for i, (bx, by, bm, bb) in enumerate(bins):
        cyl('Bin_%d' % i, 'Props/Street', bx, by, bb, 50.0, 95.0, bm)

    # ---------------- street lamps
    lamps = [(-3600.0, -720.0, 1), (-1000.0, -720.0, 1), (1200.0, -720.0, 1), (3900.0, -720.0, 1),
             (-3000.0, 720.0, -1), (-200.0, 720.0, -1), (1500.0, 720.0, -1), (3300.0, 720.0, -1)]
    for i, (lx, ly, ls) in enumerate(lamps):
        street_lamp('Lamp_%d' % i, lx, ly, ls)
    power_poles()
    graffiti_panels()
    trash_bags()

    # ---------------- market stalls
    stall('Stall_SW', -3050.0, -780.0, 0.0)
    stall('Stall_N', 880.0, 770.0, 180.0)

    # ---------------- bushes at building bases (decorative)
    for i, (bx, by) in enumerate([(-2300.0, 870.0), (-800.0, 865.0), (450.0, 868.0), (1500.0, 865.0), (-2800.0, -865.0), (-200.0, -868.0), (1100.0, -865.0), (3000.0, -870.0)]):
        sph('Bush_Base_%d' % i, 'Props/Street', bx, by, 15.0, 70.0, 'Grass', sz_frac=0.75, coll=False)

    # ---------------- warehouse interior lights
    add_point_light('WH_Light_1', 3150.0, 1550.0, 620.0, 2600.0, 1300.0, (1.0, 0.86, 0.66))
    add_point_light('WH_Light_2', 3950.0, 1900.0, 620.0, 2200.0, 1100.0, (1.0, 0.86, 0.66))
    add_point_light('WH_Light_3', 3300.0, 1050.0, 470.0, 1300.0, 1000.0, (1.0, 0.82, 0.62))
    add_point_light('WH_DoorN', 3100.0, 2210.0, 330.0, 900.0, 900.0, (1.0, 0.84, 0.66))
    warehouse_extra()

    # ---------------- spawns
    ps = EAS.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-3900.0, -200.0, 100.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
    ps.set_actor_label('PlayerStart')
    ps.set_folder_path('Spawns')
    COUNTS['Spawns'] = COUNTS.get('Spawns', 0) + 1
    bot_spawns = [(3300.0, 540.0), (3450.0, 1600.0), (-1700.0, 2250.0), (2150.0, 2250.0), (-2000.0, -2250.0), (2250.0, -2050.0), (-2000.0, 0.0), (1250.0, 60.0)]
    for i, (bx, by) in enumerate(bot_spawns):
        b = EAS.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(bx, by, 110.0), unreal.Rotator(pitch=0.0, yaw=180.0, roll=0.0))
        try:
            b.set_editor_property('player_start_tag', unreal.Name('Bot'))
        except Exception as e:
            log('tag err', e)
        b.set_actor_label('BotStart_%d' % i)
        b.set_folder_path('Spawns')
        COUNTS['Spawns'] = COUNTS.get('Spawns', 0) + 1

    # ---------------- navmesh bounds
    try:
        nav = EAS.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(0.0, 0.0, 250.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
        origin, extent = nav.get_actor_bounds(False)
        log('nav default extent', extent)
        if extent.x > 1.0 and extent.y > 1.0 and extent.z > 1.0:
            nav.set_actor_scale3d(unreal.Vector(4500.0 / extent.x, 3500.0 / extent.y, 250.0 / extent.z))
        o2, e2 = nav.get_actor_bounds(False)
        log('nav final bounds origin', o2, 'extent', e2)
        nav.set_actor_label('NavMeshBounds')
        nav.set_folder_path('Navigation')
        COUNTS['Navigation'] = COUNTS.get('Navigation', 0) + 1
    except Exception as e:
        log('nav ERR', e)

    # ---------------- lighting
    try:
        sun = EAS.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 2000.0), unreal.Rotator(pitch=-34.0, yaw=32.0, roll=0.0))
        c = sun.get_component_by_class(unreal.DirectionalLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_editor_property('intensity', 11.5)
        c.set_editor_property('atmosphere_sun_light', True)
        c.set_editor_property('light_color', unreal.Color(r=255, g=235, b=208, a=255))
        try:
            c.set_editor_property('dynamic_shadow_distance_movable_light', 9000.0)
        except Exception as e:
            log('sun shadow dist err', e)
        sun.set_actor_label('Sun')
        sun.set_folder_path('Lighting')
        COUNTS['Lighting'] = COUNTS.get('Lighting', 0) + 1
    except Exception as e:
        log('sun ERR', e)
    try:
        sky = EAS.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0.0, 0.0, 1200.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
        c = sky.get_component_by_class(unreal.SkyLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        try:
            c.set_editor_property('real_time_capture', True)
        except Exception as e:
            log('skylight rtc err', e)
        c.set_editor_property('intensity', 0.95)
        sky.set_actor_label('SkyLight')
        sky.set_folder_path('Lighting')
        COUNTS['Lighting'] = COUNTS.get('Lighting', 0) + 1
    except Exception as e:
        log('skylight ERR', e)
    try:
        atm = EAS.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
        c = atm.get_component_by_class(unreal.SkyAtmosphereComponent)
        pset(c, 'mie_scattering_scale', 0.006, 'atmosphere')
        pset(c, 'mie_absorption_scale', 0.0006, 'atmosphere')
        pset(c, 'rayleigh_scattering_scale', 0.038, 'atmosphere')
        pset(c, 'aerial_pespective_view_distance_scale', 1.4, 'atmosphere')
        atm.set_actor_label('SkyAtmosphere')
        atm.set_folder_path('Lighting')
        COUNTS['Lighting'] = COUNTS.get('Lighting', 0) + 1
    except Exception as e:
        log('atmosphere ERR', e)
    try:
        fog = EAS.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0.0, 0.0, 300.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
        c = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        c.set_editor_property('fog_density', 0.0042)
        c.set_editor_property('start_distance', 2600.0)
        c.set_editor_property('fog_height_falloff', 0.22)
        pset(c, 'fog_max_opacity', 0.85, 'fog')
        fog.set_actor_label('HeightFog')
        fog.set_folder_path('Lighting')
        COUNTS['Lighting'] = COUNTS.get('Lighting', 0) + 1
    except Exception as e:
        log('fog ERR', e)
    try:
        ppv = EAS.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
        ppv.set_editor_property('unbound', True)
        try:
            s = ppv.get_editor_property('settings')
            def ps(name, value):
                try:
                    s.set_editor_property('override_' + name, True)
                    s.set_editor_property(name, value)
                except Exception as e:
                    log('ppv setting ERR', name, e)
            # -0.55 EV: slightly darker than neutral so textures keep depth without going to night
            ps('auto_exposure_bias', -0.55)
            ps('bloom_intensity', 0.28)
            ps('ambient_occlusion_intensity', 0.80)
            ps('ambient_occlusion_radius', 130.0)
            try:
                s.set_editor_property('override_color_contrast', True)
                s.set_editor_property('color_contrast', unreal.Vector4(1.07, 1.07, 1.07, 1.0))
            except Exception as e:
                log('ppv contrast ERR', e)
            ps('color_saturation', unreal.Vector4(0.94, 0.94, 0.94, 1.0))
            ps('color_gain', unreal.Vector4(1.03, 1.0, 0.955, 1.0))
            ps('vignette_intensity', 0.35)
            ps('film_grain_intensity', 0.12)
            ps('sharpen', 0.45)
            ppv.set_editor_property('settings', s)
            log('ppv settings applied')
        except Exception as e:
            log('ppv exposure ERR', e)
        ppv.set_actor_label('PostProcess')
        ppv.set_folder_path('Lighting')
        COUNTS['Lighting'] = COUNTS.get('Lighting', 0) + 1
    except Exception as e:
        log('ppv ERR', e)

    # ---------------- world settings game mode
    gm_set = None
    try:
        ws = None
        for a in unreal.EditorLevelLibrary.get_all_level_actors():
            if isinstance(a, unreal.WorldSettings):
                ws = a
                break
        if ws is None:
            world = unreal.EditorLevelLibrary.get_editor_world()
            ws = world.get_world_settings()
        gm_class = unreal.load_class(None, '/Script/ProjectDestruction.PDGameMode')
        if gm_class is None:
            gm_class = unreal.PDGameMode.static_class()
        ws.set_editor_property('default_game_mode', gm_class)
        gm_set = str(ws.get_editor_property('default_game_mode'))
    except Exception as e:
        log('worldsettings ERR', e)
    log('worldsettings gamemode =', gm_set)

    # ---------------- save
    saved = False
    try:
        saved = unreal.EditorLevelLibrary.save_current_level()
    except Exception as e:
        log('save err', e)
    log('saved =', saved)
    total = 0
    for k in sorted(COUNTS.keys()):
        total += COUNTS[k]
        log('  %-22s %d' % (k, COUNTS[k]))
    log('total actors =', total)
    log('textured materials = %d/%d' % (tex_n, len(MAT_DEFS)))
    log('asset exists =', unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH))
    log('STATUS', 'SAVED' if (saved and unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH)) else 'FAILED')

try:
    build()
except Exception:
    log('EXCEPTION')
    log(traceback.format_exc())
finish()
