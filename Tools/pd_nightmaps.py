import unreal, traceback, math, time

# Builds two night city maps:
#   /Game/PD/Maps/PD_ManhattanNight  Manhattan avenue at night (tall towers, lit windows, neon, taxis, steam)
#   /Game/PD/Maps/PD_HarborNight     harbor promenade at night (river, bridge, skyline, brick warehouses)
# Run with the editor closed:
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=Tools\pd_nightmaps.py -unattended -nosplash -nopause
# Report goes to %TEMP%\pd_nightmaps_out.txt.

OUT = r'C:\Users\Dcimi\AppData\Local\Temp\pd_nightmaps_out.txt'
LINES = []
T0 = time.time()
def log(*a):
    LINES.append(' '.join(str(x) for x in a))

EAS = None
MATERIALS = {}
MESHES = {}
COUNTS = {}
MAP_PATH = ''

# Existing textured material names from pd_battlemap.py / pd_textures_import.py.
TEX_MATS = ['Asphalt', 'Sidewalk', 'Concrete', 'Metal', 'MetalDark', 'ContainerBlue', 'ContainerRed',
            'ContainerGreen', 'ContainerOrange', 'Wood', 'WoodDark', 'Glass', 'Rubber', 'Grass', 'Sand',
            'PaintYellow', 'PaintRed', 'PaintWhite', 'CarRed', 'CarBlue', 'CarWhite', 'Water',
            'LampGlow', 'BinGreen', 'CarBlack', 'CarGreen', 'CarSilver']

# New flat night materials saved as /Game/PD/Materials/M_N_<Name> (BasicShapeMaterial: Color + Roughness).
FLAT_MATS = {
    'TowerStone': ((0.16, 0.15, 0.14), 0.82),
    'TowerDark': ((0.055, 0.06, 0.07), 0.70),
    'TowerGlass': ((0.02, 0.03, 0.05), 0.12),
    'TowerBrick': ((0.14, 0.065, 0.05), 0.85),
    'TaxiYellow': ((0.82, 0.58, 0.03), 0.35),
    'NightMetal': ((0.09, 0.095, 0.10), 0.45),
    'SignDark': ((0.02, 0.02, 0.025), 0.50),
    'AwningRed': ((0.28, 0.03, 0.03), 0.60),
    'AwningGreen': ((0.03, 0.13, 0.06), 0.60),
    'SteamWhite': ((0.55, 0.57, 0.60), 0.95),
    'BridgeStone': ((0.16, 0.15, 0.13), 0.85),
    'BridgeSteel': ((0.10, 0.11, 0.13), 0.50),
}

# New glowing materials saved as /Game/PD/Materials/M_NE_<Name> (M_PD_Surface: Tint + EmissiveColor/Strength).
EMISSIVE_MATS = {
    'LitWarm': ((0.32, 0.26, 0.18), (1.0, 0.72, 0.38), 3.2),
    'LitCool': ((0.20, 0.26, 0.34), (0.62, 0.80, 1.0), 2.4),
    'NeonPink': ((0.03, 0.01, 0.02), (1.0, 0.10, 0.55), 9.0),
    'NeonCyan': ((0.01, 0.03, 0.03), (0.08, 0.80, 1.0), 9.0),
    'NeonAmber': ((0.03, 0.02, 0.01), (1.0, 0.55, 0.08), 8.0),
    'NeonRed': ((0.03, 0.01, 0.01), (1.0, 0.12, 0.08), 8.0),
    'TailLight': ((0.03, 0.005, 0.005), (1.0, 0.06, 0.03), 5.0),
    'HeadLight': ((0.04, 0.04, 0.03), (1.0, 0.95, 0.80), 8.0),
    'BeaconRed': ((0.04, 0.005, 0.005), (1.0, 0.05, 0.02), 12.0),
}

NEON_LIGHT_COLORS = {
    'NeonPink': (1.0, 0.15, 0.6),
    'NeonCyan': (0.15, 0.8, 1.0),
    'NeonAmber': (1.0, 0.6, 0.15),
    'NeonRed': (1.0, 0.15, 0.1),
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
    basic = unreal.load_asset('/Engine/BasicShapes/BasicShapeMaterial')
    surface = unreal.load_asset('/Game/PD/Materials/M_PD_Surface')
    try:
        unreal.EditorAssetLibrary.make_directory('/Game/PD/Materials')
    except Exception as e:
        log('make_directory err', e)
    for name, (rgb, rough) in FLAT_MATS.items():
        path = '/Game/PD/Materials/M_N_' + name
        mi = None
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(path):
                mi = unreal.load_asset(path)
            else:
                fac = unreal.MaterialInstanceConstantFactoryNew()
                mi = tools.create_asset('M_N_' + name, '/Game/PD/Materials', unreal.MaterialInstanceConstant, fac)
            if mi:
                mel.set_material_instance_parent(mi, basic)
                mel.set_material_instance_vector_parameter_value(mi, 'Color', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
                mel.set_material_instance_scalar_parameter_value(mi, 'Roughness', rough)
                unreal.EditorAssetLibrary.save_asset(path)
        except Exception as e:
            log('flat mat ERR', name, e)
        if mi:
            MATERIALS[name] = mi
        else:
            log('flat mat MISSING', name)
    for name, (tint, em, strength) in EMISSIVE_MATS.items():
        path = '/Game/PD/Materials/M_NE_' + name
        mi = None
        try:
            if unreal.EditorAssetLibrary.does_asset_exist(path):
                mi = unreal.load_asset(path)
            else:
                fac = unreal.MaterialInstanceConstantFactoryNew()
                mi = tools.create_asset('M_NE_' + name, '/Game/PD/Materials', unreal.MaterialInstanceConstant, fac)
            if mi and surface:
                mel.set_material_instance_parent(mi, surface)
                mel.set_material_instance_scalar_parameter_value(mi, 'WorldSizeCm', 100.0)
                mel.set_material_instance_vector_parameter_value(mi, 'Tint', unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
                mel.set_material_instance_scalar_parameter_value(mi, 'Roughness', 0.4)
                mel.set_material_instance_scalar_parameter_value(mi, 'Metallic', 0.0)
                mel.set_material_instance_scalar_parameter_value(mi, 'Specular', 0.5)
                mel.set_material_instance_vector_parameter_value(mi, 'EmissiveColor', unreal.LinearColor(em[0], em[1], em[2], 1.0))
                mel.set_material_instance_scalar_parameter_value(mi, 'EmissiveStrength', float(strength))
                try:
                    mel.update_material_instance(mi)
                except Exception as e:
                    log('emissive update ERR', name, e)
                unreal.EditorAssetLibrary.save_asset(path)
        except Exception as e:
            log('emissive mat ERR', name, e)
        if mi:
            MATERIALS[name] = mi
        else:
            log('emissive mat MISSING', name)

def resolve_existing():
    n = 0
    missing = []
    for name in TEX_MATS:
        done = False
        for prefix in ('M_T_', 'M_'):
            path = '/Game/PD/Materials/' + prefix + name
            try:
                if unreal.EditorAssetLibrary.does_asset_exist(path):
                    m = unreal.load_asset(path)
                    if m:
                        MATERIALS[name] = m
                        n += 1
                        done = True
                        break
            except Exception as e:
                log('tex mat ERR', name, e)
        if not done:
            missing.append(name)
    log('existing materials in use: %d/%d' % (n, len(TEX_MATS)))
    if missing:
        log('missing existing materials:', ', '.join(missing))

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

def cyl(label, folder, x, y, bottom, dia, h, mat, yaw=0.0, roll=0.0, coll=True):
    return spawn('Cylinder', label, folder, x, y, bottom + h * 0.5, dia, dia, h, mat, yaw, 0.0, roll, coll)

def sph(label, folder, x, y, bottom, dia, mat, sz_frac=1.0, yaw=0.0, coll=True):
    return spawn('Sphere', label, folder, x, y, bottom + dia * sz_frac * 0.5, dia, dia, dia * sz_frac, mat, yaw, 0.0, 0.0, coll)

def cone(label, folder, x, y, bottom, dia, h, mat, coll=True):
    return spawn('Cone', label, folder, x, y, bottom + h * 0.5, dia, dia, h, mat, 0.0, 0.0, 0.0, coll)

def yrot(dx, dy, yaw_deg):
    a = math.radians(yaw_deg)
    return (dx * math.cos(a) - dy * math.sin(a), dx * math.sin(a) + dy * math.cos(a))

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

# ------------------------------------------------------------------ buildings

def tower(name, x0, x1, front_y, dirn, floors, body_mat, seed):
    folder = 'Env/Buildings'
    cx = (x0 + x1) * 0.5
    w = x1 - x0
    fh = 320.0
    H = floors * fh
    depth = 1000.0
    # Body and parapet: Block_ label = PDEnduring, so the skyline and the arena walls stay after a MOAB.
    box('Block_%s_Body' % name, folder, cx, front_y + dirn * depth * 0.5, 0.0, w, depth, H, body_mat)
    box('Block_%s_Parapet' % name, folder, cx, front_y + dirn * depth * 0.5, H, w + 40.0, depth + 40.0, 70.0, 'TowerDark')
    # Corner pilasters (destructible trim).
    for i, px in enumerate((x0 + 34.0, x1 - 34.0)):
        box('%s_Pilaster_%d' % (name, i), folder, px, front_y - dirn * 8.0, 0.0, 48.0, 22.0, H, body_mat, coll=False)
    # Ground-floor storefront band, glowing shop windows, awning and sign.
    box('%s_ShopBand' % name, folder, cx, front_y - dirn * 5.0, 0.0, w - 40.0, 14.0, 300.0, 'SignDark', coll=False)
    shop_n = max(2, int((w - 140.0) / 320.0))
    for k in range(shop_n):
        sx = x0 + 100.0 + (w - 200.0) * (k + 0.5) / shop_n
        smat = 'LitWarm' if ((seed + k) % 3) != 1 else 'LitCool'
        box('%s_ShopWin_%d' % (name, k), folder, sx, front_y - dirn * 14.0, 46.0, 230.0, 8.0, 190.0, smat, coll=False)
    box('%s_Awning' % name, folder, cx, front_y - dirn * 62.0, 256.0, min(w * 0.55, 520.0), 118.0, 8.0,
        'AwningRed' if seed % 2 == 0 else 'AwningGreen', roll=dirn * 12.0, coll=False)
    neon = ['NeonPink', 'NeonCyan', 'NeonAmber', 'NeonRed'][seed % 4]
    ncol = NEON_LIGHT_COLORS[neon]
    sign_x = cx + (-w * 0.12 if seed % 2 == 0 else w * 0.12)
    sign_w = min(w * 0.5, 480.0)
    box('%s_SignPanel' % name, folder, sign_x, front_y - dirn * 16.0, 316.0, sign_w, 14.0, 96.0, 'SignDark', coll=False)
    for b in range(3):
        bw = sign_w * (0.62 - 0.10 * b)
        box('%s_Neon_%d' % (name, b), folder, sign_x, front_y - dirn * 25.0, 334.0 + b * 24.0, bw, 6.0, 12.0, neon, coll=False)
    add_point_light('%s_SignLight' % name, sign_x, front_y - dirn * 140.0, 360.0, 1500.0, 1100.0, ncol)
    # Upper-floor windows: a grid of dark glass and lit warm / cool windows.
    usable = w - 240.0
    n = max(2, int(usable / 210.0))
    spacing = usable / n
    win_w = min(132.0, spacing - 70.0)
    for f in range(1, floors):
        wb = f * fh + 105.0
        for k in range(n):
            wx = x0 + 120.0 + spacing * (k + 0.5)
            r = (seed * 17 + f * 7 + k * 13 + (k * f) % 5) % 20
            if r < 6:
                mat = 'Glass'
            elif r < 14:
                mat = 'LitWarm'
            else:
                mat = 'LitCool'
            box('%s_Win_%d_%d' % (name, f, k), folder, wx, front_y - dirn * 3.0, wb, win_w, 8.0, 150.0, mat, coll=False)
    # Vertical blade neon sign on some facades.
    if seed % 3 == 0:
        vx = x1 - 90.0
        box('%s_BladeSign' % name, folder, vx, front_y - dirn * 74.0, 520.0, 74.0, 16.0, 680.0, 'SignDark', coll=False)
        for b in range(6):
            box('%s_BladeNeon_%d' % (name, b), folder, vx, front_y - dirn * 86.0, 560.0 + b * 100.0, 46.0, 8.0, 56.0, neon, coll=False)
        add_point_light('%s_BladeLight' % name, vx - 40.0, front_y - dirn * 170.0, 800.0, 1300.0, 1200.0, ncol)
    # Rooftop: wooden water tower on every other roof, AC units, antenna and red beacon on tall towers.
    if seed % 2 == 0:
        tx = cx - w * 0.25
        ty = front_y + dirn * 520.0
        for i, (lx, ly) in enumerate([(-55.0, -55.0), (55.0, -55.0), (-55.0, 55.0), (55.0, 55.0)]):
            box('%s_TankLeg_%d' % (name, i), folder, tx + lx, ty + ly, H + 70.0, 12.0, 12.0, 110.0, 'NightMetal', coll=False)
        cyl('%s_WaterTank' % name, folder, tx, ty, H + 180.0, 190.0, 210.0, 'WoodDark', coll=False)
        cone('%s_WaterTankCap' % name, folder, tx, ty, H + 390.0, 215.0, 90.0, 'TowerDark', coll=False)
    for i in range(2):
        box('%s_RoofUnit_%d' % (name, i), folder, cx + w * 0.12 + i * 130.0, front_y + dirn * (430.0 + i * 90.0), H + 70.0, 140.0, 110.0, 70.0, 'NightMetal', coll=False)
    if floors >= 12:
        cyl('%s_Antenna' % name, folder, cx, front_y + dirn * 420.0, H + 70.0, 14.0, 420.0, 'NightMetal', coll=False)
        sph('%s_Beacon' % name, folder, cx, front_y + dirn * 420.0, H + 490.0, 40.0, 'BeaconRed', coll=False)
        add_point_light('%s_BeaconLight' % name, cx, front_y + dirn * 420.0, H + 520.0, 900.0, 1000.0, (1.0, 0.08, 0.04))

# ------------------------------------------------------------------ vehicles (destructible cover, same shapes as the battle map)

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

def sedan(name, x, y, yaw, paint):
    P = [
        (0.0, 0.0, 28.0, 450.0, 182.0, 58.0, paint, True),
        (-22.0, 0.0, 86.0, 220.0, 162.0, 50.0, paint, True),
        (-22.0, 0.0, 136.0, 190.0, 150.0, 4.0, paint, False),
        (228.0, 0.0, 30.0, 12.0, 176.0, 22.0, 'MetalDark', False),
        (-228.0, 0.0, 30.0, 12.0, 176.0, 22.0, 'MetalDark', False),
        (224.0, 62.0, 58.0, 6.0, 34.0, 14.0, 'HeadLight', False),
        (224.0, -62.0, 58.0, 6.0, 34.0, 14.0, 'HeadLight', False),
        (-226.0, 62.0, 64.0, 5.0, 34.0, 12.0, 'TailLight', False),
        (-226.0, -62.0, 64.0, 5.0, 34.0, 12.0, 'TailLight', False),
        (88.0, 0.0, 92.0, 8.0, 150.0, 42.0, 'Glass', False),
        (-132.0, 0.0, 92.0, 8.0, 150.0, 42.0, 'Glass', False),
        (-22.0, 83.0, 92.0, 180.0, 4.0, 40.0, 'Glass', False),
        (-22.0, -83.0, 92.0, 180.0, 4.0, 40.0, 'Glass', False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (-140.0, 140.0), 86.0, 62.0, 22.0)

def taxi(name, x, y, yaw):
    sedan(name, x, y, yaw, 'TaxiYellow')
    box(name + '_RoofLight', 'Props/Street', x, y, 140.0, 80.0, 26.0, 16.0, 'LitWarm', coll=False)

def van(name, x, y, yaw, paint):
    P = [
        (-65.0, 0.0, 36.0, 410.0, 200.0, 190.0, paint, True),
        (185.0, 0.0, 36.0, 140.0, 194.0, 130.0, paint, True),
        (270.0, 0.0, 36.0, 64.0, 188.0, 84.0, paint, True),
        (280.0, 0.0, 34.0, 12.0, 190.0, 26.0, 'MetalDark', False),
        (-272.0, 0.0, 34.0, 12.0, 196.0, 26.0, 'MetalDark', False),
        (300.0, 66.0, 78.0, 6.0, 36.0, 16.0, 'HeadLight', False),
        (300.0, -66.0, 78.0, 6.0, 36.0, 16.0, 'HeadLight', False),
        (-272.0, 78.0, 86.0, 5.0, 26.0, 30.0, 'TailLight', False),
        (-272.0, -78.0, 86.0, 5.0, 26.0, 30.0, 'TailLight', False),
        (254.0, 0.0, 118.0, 8.0, 178.0, 44.0, 'Glass', False),
        (252.0, 97.5, 126.0, 96.0, 4.0, 34.0, 'Glass', False),
        (252.0, -97.5, 126.0, 96.0, 4.0, 34.0, 'Glass', False),
        (-270.0, 0.0, 84.0, 5.0, 150.0, 54.0, 'Glass', False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (-185.0, 180.0), 98.0, 72.0, 26.0)

def suv(name, x, y, yaw, paint):
    P = [
        (0.0, 0.0, 36.0, 470.0, 190.0, 84.0, paint, True),
        (-32.0, 0.0, 120.0, 290.0, 176.0, 64.0, paint, True),
        (-32.0, 0.0, 184.0, 260.0, 162.0, 5.0, paint, False),
        (238.0, 0.0, 38.0, 12.0, 184.0, 26.0, 'MetalDark', False),
        (-238.0, 0.0, 38.0, 12.0, 184.0, 26.0, 'MetalDark', False),
        (234.0, 66.0, 84.0, 6.0, 36.0, 16.0, 'HeadLight', False),
        (234.0, -66.0, 84.0, 6.0, 36.0, 16.0, 'HeadLight', False),
        (-236.0, 66.0, 90.0, 5.0, 34.0, 18.0, 'TailLight', False),
        (-236.0, -66.0, 90.0, 5.0, 34.0, 18.0, 'TailLight', False),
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
        (262.0, 0.0, 34.0, 12.0, 190.0, 26.0, 'MetalDark', False),
        (-262.0, 0.0, 34.0, 12.0, 190.0, 26.0, 'MetalDark', False),
        (258.0, 68.0, 72.0, 6.0, 36.0, 16.0, 'HeadLight', False),
        (258.0, -68.0, 72.0, 6.0, 36.0, 16.0, 'HeadLight', False),
        (-262.0, 74.0, 104.0, 5.0, 30.0, 14.0, 'TailLight', False),
        (-262.0, -74.0, 104.0, 5.0, 30.0, 14.0, 'TailLight', False),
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
        (370.0, 84.0, 92.0, 6.0, 34.0, 16.0, 'HeadLight', False),
        (370.0, -84.0, 92.0, 6.0, 34.0, 16.0, 'HeadLight', False),
        (366.0, 0.0, 44.0, 14.0, 220.0, 26.0, 'MetalDark', False),
        (-108.0, 0.0, 52.0, 500.0, 240.0, 262.0, 'PaintWhite', True),
        (-108.0, 0.0, 314.0, 510.0, 250.0, 8.0, 'Metal', False),
        (-108.0, 121.5, 52.0, 506.0, 5.0, 262.0, 'Metal', False),
        (-108.0, -121.5, 52.0, 506.0, 5.0, 262.0, 'Metal', False),
        (-258.0, 0.0, 60.0, 6.0, 210.0, 230.0, 'MetalDark', False),
        (-360.0, 96.0, 84.0, 6.0, 30.0, 14.0, 'TailLight', False),
        (-360.0, -96.0, 84.0, 6.0, 30.0, 14.0, 'TailLight', False),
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
        (528.0, 88.0, 74.0, 6.0, 36.0, 18.0, 'HeadLight', False),
        (528.0, -88.0, 74.0, 6.0, 36.0, 18.0, 'HeadLight', False),
        (-526.0, 88.0, 80.0, 5.0, 32.0, 20.0, 'TailLight', False),
        (-526.0, -88.0, 80.0, 5.0, 32.0, 20.0, 'TailLight', False),
    ]
    _vbuild(name, x, y, yaw, P)
    _vwheels(name, x, y, yaw, (-330.0, 340.0), 112.0, 100.0, 34.0)

# ------------------------------------------------------------------ cover props

def container(name, x, y, yaw_deg, mat, bottom=0.0):
    box(name, 'Cover/Containers', x, y, bottom, 605.0, 244.0, 259.0, mat, yaw=yaw_deg)
    for i, off in enumerate((-240.0, -80.0, 80.0, 240.0)):
        for side in (-124.0, 124.0):
            px, py = yrot(off, side, yaw_deg)
            box('%s_Rib_%d_%d' % (name, i, int(side)), 'Cover/Containers', x + px, y + py, bottom + 8.0, 12.0, 8.0, 243.0, mat, yaw=yaw_deg, coll=False)

def barrier(name, x, y, yaw_deg, mat='Concrete'):
    box(name, 'Cover/Barriers', x, y, 0.0, 260.0, 62.0, 42.0, mat, yaw=yaw_deg)
    box(name + '_Top', 'Cover/Barriers', x, y, 42.0, 260.0, 34.0, 50.0, mat, yaw=yaw_deg)

def sandbag_wall(name, x, y, yaw_deg, rows=3, bags=4, bottom=0.0):
    bag_len, bag_h = 72.0, 25.0
    for r in range(rows):
        n = bags - (r % 2 if rows > 2 else 0)
        off_x = (r % 2) * (bag_len * 0.5) - (bag_len * 0.25)
        for i in range(n):
            lx = off_x + (i - (n - 1) * 0.5) * bag_len
            ly = ((r % 2) * 2 - 1) * 2.0
            px, py = yrot(lx, ly, yaw_deg)
            sph('%s_b%d_%d' % (name, r, i), 'Cover/Sandbags', x + px, y + py, bottom + r * (bag_h - 3.0), 76.0, 'Sand', sz_frac=0.62, yaw=yaw_deg)

def crate(name, x, y, bottom, size, yaw=0.0):
    box(name, 'Cover/Crates', x, y, bottom, size, size, size, 'Wood', yaw=yaw)
    box(name + '_Band', 'Cover/Crates', x, y, bottom + size * 0.44, size + 4.0, size + 4.0, size * 0.10, 'WoodDark', yaw=yaw, coll=False)

def barrel(name, x, y, mat, bottom=0.0):
    cyl(name, 'Cover/Props', x, y, bottom, 60.0, 92.0, mat)

def dumpster(name, x, y, yaw_deg, bottom=0.0):
    box(name, 'Cover/Props', x, y, bottom, 220.0, 125.0, 125.0, 'BinGreen', yaw=yaw_deg)
    box(name + '_Lid', 'Cover/Props', x, y, bottom + 125.0, 226.0, 131.0, 10.0, 'MetalDark', yaw=yaw_deg, coll=False)

def street_lamp(name, x, y, side, color=(1.0, 0.72, 0.42), intensity=2600.0, radius=1500.0):
    # side = -1: north sidewalk, arm points to -Y; +1: south sidewalk, arm points to +Y.
    folder = 'Props/Street'
    bottom = 15.0  # both sidewalks and the promenade are 15 cm high
    cyl(name + '_Pole', folder, x, y, bottom, 16.0, 640.0, 'NightMetal')
    cyl(name + '_Base', folder, x, y, bottom, 34.0, 44.0, 'NightMetal')
    hx, hy = x, y + side * 100.0
    box(name + '_Arm', folder, x, y + side * 50.0, 630.0, 12.0, 104.0, 12.0, 'NightMetal', coll=False)
    box(name + '_Head', folder, hx, hy, 614.0, 32.0, 58.0, 18.0, 'NightMetal', coll=False)
    box(name + '_Glow', folder, hx, hy, 608.0, 24.0, 44.0, 5.0, 'LampGlow', coll=False)
    add_point_light(name + '_Light', hx, hy, 570.0, intensity, radius, color)

def steam_vent(name, x, y):
    folder = 'Props/Street'
    cyl(name + '_Grate', folder, x, y, 0.4, 130.0, 3.0, 'NightMetal', coll=False)
    for i, (dz, dia) in enumerate([(20.0, 95.0), (90.0, 130.0), (180.0, 165.0)]):
        sph('%s_Puff_%d' % (name, i), folder, x + (i * 14.0), y - (i * 8.0), dz, dia, 'SteamWhite', sz_frac=0.9, coll=False)
    add_point_light(name + '_Light', x, y, 160.0, 900.0, 800.0, (1.0, 0.75, 0.5))

def hydrant(name, x, y):
    cyl(name, 'Props/Street', x, y, 15.0, 26.0, 58.0, 'PaintRed')
    cyl(name + '_Cap', 'Props/Street', x, y, 73.0, 34.0, 10.0, 'PaintRed', coll=False)

def traffic_light(name, x, y, yaw_deg=0.0, green=True):
    folder = 'Props/Street'
    cyl(name + '_Pole', folder, x, y, 15.0, 14.0, 520.0, 'NightMetal')
    box(name + '_Arm', folder, x, y, 500.0, 260.0, 12.0, 12.0, 'NightMetal', yaw=yaw_deg, coll=False)
    ax, ay = yrot(110.0, 0.0, yaw_deg)
    box(name + '_Box', folder, x + ax, y + ay, 380.0, 34.0, 34.0, 110.0, 'SignDark', yaw=yaw_deg, coll=False)
    mat = 'NeonCyan' if green else 'NeonRed'
    box(name + '_Lamp', folder, x + ax, y + ay - 18.0, 440.0 if green else 392.0, 24.0, 6.0, 24.0, mat, yaw=yaw_deg, coll=False)
    add_point_light(name + '_Light', x + ax, y + ay, 420.0, 700.0, 700.0, (0.2, 1.0, 0.5) if green else (1.0, 0.15, 0.1))

def newsstand(name, x, y, yaw_deg):
    folder = 'Props/Street'
    box(name + '_Body', folder, x, y, 15.0, 220.0, 130.0, 190.0, 'AwningGreen', yaw=yaw_deg)
    box(name + '_Roof', folder, x, y, 205.0, 250.0, 160.0, 14.0, 'SignDark', yaw=yaw_deg, coll=False)
    box(name + '_Glow', folder, x, y, 60.0, 224.0, 6.0, 90.0, 'LitWarm', yaw=yaw_deg, coll=False)

def trash_bag(name, x, y, bottom, size=50.0):
    sph(name, 'Props/Street', x, y, bottom, size, 'Rubber', sz_frac=0.8, coll=False)

def crate_stack(name, x, y, base, yaw=0.0):
    crate(name, x, y, base, 100.0, yaw)
    crate(name + '_Top', x, y, base + 100.0, 80.0, yaw + 12.0)

# ------------------------------------------------------------------ shared map parts

def setup_level(path):
    global EAS, MAP_PATH, COUNTS
    MAP_PATH = path
    COUNTS = {}
    EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
            unreal.EditorAssetLibrary.delete_asset(MAP_PATH)
            log('deleted old map', MAP_PATH)
    except Exception as e:
        log('delete old map err', e)
    ok = unreal.EditorLevelLibrary.new_level(MAP_PATH)
    log('new_level', MAP_PATH, '->', ok)

def add_spawns(player_xy, bot_spawns):
    ps = EAS.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(player_xy[0], player_xy[1], 100.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
    ps.set_actor_label('PlayerStart')
    ps.set_folder_path('Spawns')
    COUNTS['Spawns'] = COUNTS.get('Spawns', 0) + 1
    for i, (bx, by) in enumerate(bot_spawns):
        b = EAS.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(bx, by, 110.0), unreal.Rotator(pitch=0.0, yaw=180.0, roll=0.0))
        try:
            b.set_editor_property('player_start_tag', unreal.Name('Bot'))
        except Exception as e:
            log('tag err', e)
        b.set_actor_label('BotStart_%d' % i)
        b.set_folder_path('Spawns')
        COUNTS['Spawns'] = COUNTS.get('Spawns', 0) + 1

def add_nav(center_y, half_y):
    try:
        nav = EAS.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(0.0, center_y, 300.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
        origin, extent = nav.get_actor_bounds(False)
        log('nav default extent', extent)
        if extent.x > 1.0 and extent.y > 1.0 and extent.z > 1.0:
            nav.set_actor_scale3d(unreal.Vector(4500.0 / extent.x, half_y / extent.y, 320.0 / extent.z))
        o2, e2 = nav.get_actor_bounds(False)
        log('nav final bounds origin', o2, 'extent', e2)
        nav.set_actor_label('NavMeshBounds')
        nav.set_folder_path('Navigation')
        COUNTS['Navigation'] = COUNTS.get('Navigation', 0) + 1
    except Exception as e:
        log('nav ERR', e)

def add_night_lighting(fog_density=0.006, exposure_bias=-0.35, moon_intensity=0.55, city_glow=0.5):
    # Moon: weak bluish key light with shadows.
    try:
        moon = EAS.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 2000.0), unreal.Rotator(pitch=-42.0, yaw=28.0, roll=0.0))
        c = moon.get_component_by_class(unreal.DirectionalLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_editor_property('intensity', moon_intensity)
        c.set_editor_property('light_color', unreal.Color(r=150, g=180, b=255, a=255))
        pset(c, 'atmosphere_sun_light', False, 'moon')
        pset(c, 'dynamic_shadow_distance_movable_light', 9000.0, 'moon')
        moon.set_actor_label('Moon')
        moon.set_folder_path('Lighting')
        COUNTS['Lighting'] = COUNTS.get('Lighting', 0) + 1
    except Exception as e:
        log('moon ERR', e)
    # City glow: shadowless blue fill from above so shadowed streets stay readable.
    try:
        glow = EAS.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 2100.0), unreal.Rotator(pitch=-78.0, yaw=5.0, roll=0.0))
        c = glow.get_component_by_class(unreal.DirectionalLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_editor_property('intensity', city_glow)
        c.set_editor_property('light_color', unreal.Color(r=120, g=140, b=210, a=255))
        pset(c, 'atmosphere_sun_light', False, 'glow')
        pset(c, 'cast_shadows', False, 'glow')
        glow.set_actor_label('CityGlow')
        glow.set_folder_path('Lighting')
        COUNTS['Lighting'] = COUNTS.get('Lighting', 0) + 1
    except Exception as e:
        log('city glow ERR', e)
    # Height fog for depth in the neon light.
    try:
        fog = EAS.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0.0, 0.0, 300.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
        c = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        pset(c, 'fog_density', fog_density, 'fog')
        pset(c, 'start_distance', 1800.0, 'fog')
        pset(c, 'fog_height_falloff', 0.18, 'fog')
        pset(c, 'fog_max_opacity', 0.85, 'fog')
        fog.set_actor_label('HeightFog')
        fog.set_folder_path('Lighting')
        COUNTS['Lighting'] = COUNTS.get('Lighting', 0) + 1
    except Exception as e:
        log('fog ERR', e)
    # Unbound post process: night exposure, strong bloom for the neon and lamps.
    try:
        ppv = EAS.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0))
        ppv.set_editor_property('unbound', True)
        s = ppv.get_editor_property('settings')
        def ps(name, value):
            try:
                s.set_editor_property('override_' + name, True)
                s.set_editor_property(name, value)
            except Exception as e:
                log('ppv setting ERR', name, e)
        ps('auto_exposure_bias', exposure_bias)
        ps('bloom_intensity', 0.65)
        ps('ambient_occlusion_intensity', 0.85)
        ps('ambient_occlusion_radius', 140.0)
        ps('color_contrast', unreal.Vector4(1.06, 1.06, 1.06, 1.0))
        ps('color_saturation', unreal.Vector4(1.02, 1.02, 1.02, 1.0))
        ps('color_gain', unreal.Vector4(0.98, 1.0, 1.06, 1.0))
        ps('vignette_intensity', 0.42)
        ps('film_grain_intensity', 0.15)
        ps('sharpen', 0.45)
        ppv.set_editor_property('settings', s)
        ppv.set_actor_label('PostProcess')
        ppv.set_folder_path('Lighting')
        COUNTS['Lighting'] = COUNTS.get('Lighting', 0) + 1
    except Exception as e:
        log('ppv ERR', e)

def save_level():
    # World settings game mode.
    gm_set = None
    try:
        ws = unreal.EditorLevelLibrary.get_editor_world().get_world_settings()
        ws.set_editor_property('default_game_mode', unreal.PDGameMode.static_class())
        gm_set = str(ws.get_editor_property('default_game_mode'))
    except Exception as e:
        log('worldsettings ERR', e)
    log('worldsettings gamemode =', gm_set)
    saved = False
    try:
        saved = unreal.EditorLevelLibrary.save_current_level()
    except Exception as e:
        log('save err', e)
    total = 0
    for k in sorted(COUNTS.keys()):
        total += COUNTS[k]
        log('  %-22s %d' % (k, COUNTS[k]))
    log('total actors =', total)
    log('asset exists =', unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH))
    log('STATUS', 'SAVED' if (saved and unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH)) else 'FAILED')

# ------------------------------------------------------------------ map 1: Manhattan at night

def build_manhattan():
    log('=== BUILD PD_ManhattanNight ===')
    setup_level('/Game/PD/Maps/PD_ManhattanNight')

    # Ground, sidewalks (gaps at two cross streets) and dark boundary walls.
    box('Ground_Asphalt', 'Env/Ground', 0.0, 0.0, -50.0, 9000.0, 7000.0, 50.0, 'Asphalt')
    for i, (a, b) in enumerate([(-4300.0, -1500.0), (-900.0, 900.0), (1500.0, 4300.0)]):
        box('Sidewalk_N_%d' % i, 'Env/Ground', (a + b) * 0.5, 750.0, 0.0, b - a, 300.0, 15.0, 'Sidewalk')
        box('Sidewalk_S_%d' % i, 'Env/Ground', (a + b) * 0.5, -750.0, 0.0, b - a, 300.0, 15.0, 'Sidewalk')
        box('Curb_N_%d' % i, 'Env/Ground', (a + b) * 0.5, 603.0, 0.0, b - a, 14.0, 17.0, 'Concrete', coll=False)
        box('Curb_S_%d' % i, 'Env/Ground', (a + b) * 0.5, -603.0, 0.0, b - a, 14.0, 17.0, 'Concrete', coll=False)
    box('Block_North', 'Env/Blockout', 0.0, 3100.0, 0.0, 9000.0, 800.0, 1500.0, 'TowerDark')
    box('Block_South', 'Env/Blockout', 0.0, -3100.0, 0.0, 9000.0, 800.0, 1500.0, 'TowerDark')
    box('Block_West', 'Env/Blockout', -4450.0, 0.0, 0.0, 200.0, 7000.0, 1500.0, 'TowerDark')
    box('Block_East', 'Env/Blockout', 4450.0, 0.0, 0.0, 200.0, 7000.0, 1500.0, 'TowerDark')

    # Lane markings: one-way avenue with white dashed lane lines, crosswalks at the cross streets.
    for i in range(18):
        lx = -4050.0 + i * 470.0
        if (-1620.0 < lx < -780.0) or (780.0 < lx < 1620.0):
            continue
        for ly in (-195.0, 195.0):
            box('LaneMark_%d_%d' % (i, int(ly)), 'Env/Ground', lx, ly, 0.5, 200.0, 13.0, 2.0, 'PaintWhite', coll=False)
    for ci, cx0 in enumerate((-1200.0, 1200.0)):
        for i in range(11):
            box('Zebra_%d_%d' % (ci, i), 'Env/Ground', cx0, -500.0 + i * 100.0, 0.6, 300.0, 48.0, 1.4, 'PaintWhite', coll=False)
        box('StopLine_%d' % ci, 'Env/Ground', cx0 - 260.0, 0.0, 0.6, 34.0, 1120.0, 1.4, 'PaintWhite', coll=False)
    for i, (px, py, pw, pd) in enumerate([(-2300.0, 250.0, 360.0, 160.0), (-500.0, -320.0, 300.0, 140.0), (1900.0, 220.0, 340.0, 150.0), (2900.0, -260.0, 300.0, 130.0)]):
        box('Puddle_%d' % i, 'Env/Ground', px, py, 0.3, pw, pd, 1.0, 'Water', yaw=(i * 21.0) - 18.0, coll=False)
        cyl('Manhole_%d' % i, 'Env/Ground', px + 120.0, py - 80.0, 0.5, 76.0, 1.6, 'MetalDark', coll=False)

    # Towers: north side (front y = 900) and south side (front y = -900), with gaps at the cross streets.
    towers = [
        # name, x0, x1, front_y, dirn, floors, material, seed
        ('N1', -4300.0, -3300.0, 900.0, 1, 13, 'TowerStone', 1),
        ('N2', -3300.0, -2350.0, 900.0, 1, 9, 'TowerGlass', 2),
        ('N3', -2350.0, -1500.0, 900.0, 1, 16, 'TowerDark', 3),
        ('N4', -900.0, -50.0, 900.0, 1, 11, 'TowerBrick', 4),
        ('N5', -50.0, 900.0, 900.0, 1, 20, 'TowerGlass', 5),
        ('N6', 1500.0, 2500.0, 900.0, 1, 10, 'TowerStone', 6),
        ('N7', 2500.0, 3500.0, 900.0, 1, 14, 'TowerBrick', 7),
        ('N8', 3500.0, 4300.0, 900.0, 1, 8, 'TowerDark', 8),
        ('S1', -4300.0, -3400.0, -900.0, -1, 8, 'TowerBrick', 9),
        ('S2', -3400.0, -2400.0, -900.0, -1, 15, 'TowerStone', 10),
        ('S3', -2400.0, -1500.0, -900.0, -1, 11, 'TowerGlass', 11),
        ('S4', -900.0, 150.0, -900.0, -1, 18, 'TowerDark', 12),
        ('S5', 150.0, 900.0, -900.0, -1, 9, 'TowerBrick', 13),
        ('S6', 1500.0, 2550.0, -900.0, -1, 12, 'TowerGlass', 14),
        ('S7', 2550.0, 3500.0, -900.0, -1, 8, 'TowerStone', 15),
        ('S8', 3500.0, 4300.0, -900.0, -1, 12, 'TowerBrick', 16),
    ]
    for (name, x0, x1, fy, dirn, floors, mat, seed) in towers:
        tower(name, x0, x1, fy, dirn, floors, mat, seed)

    # East plaza with a neon billboard pylon (a Times Square style landmark).
    box('Plaza_Island', 'Env/Ground', 3780.0, 0.0, 0.0, 880.0, 900.0, 15.0, 'Sidewalk')
    for i, (px, py) in enumerate([(3480.0, 300.0), (3480.0, -300.0), (4080.0, 300.0), (4080.0, -300.0)]):
        box('BillboardLeg_%d' % i, 'Props/Plaza', px, py, 15.0, 46.0, 46.0, 900.0, 'NightMetal')
    box('Block_Billboard', 'Props/Plaza', 3780.0, 0.0, 900.0, 760.0, 90.0, 420.0, 'SignDark')
    for i, (mat, y0, hh) in enumerate([('NeonPink', 0.0, 130.0), ('NeonCyan', 150.0, 110.0), ('NeonAmber', 280.0, 90.0)]):
        for side in (-1.0, 1.0):
            box('BillboardGlow_%d_%d' % (i, int(side)), 'Props/Plaza', 3780.0, side * 50.0, 930.0 + y0, 660.0 - i * 90.0, 8.0, hh, mat, coll=False)
    add_point_light('Billboard_PinkLight', 3780.0, -260.0, 1250.0, 3200.0, 2200.0, (1.0, 0.2, 0.62))
    add_point_light('Billboard_CyanLight', 3780.0, 260.0, 1250.0, 3000.0, 2200.0, (0.2, 0.82, 1.0))
    for bx in (3500.0, 4060.0):
        for sy in (-320.0, 320.0):
            box('Planter_%d_%d' % (int(bx), int(sy)), 'Props/Plaza', bx, sy, 15.0, 130.0, 130.0, 55.0, 'Concrete')
            sph('Bush_%d_%d' % (int(bx), int(sy)), 'Props/Plaza', bx, sy, 70.0, 110.0, 'Grass', sz_frac=0.8, coll=False)
    for i, (bx, by) in enumerate([(3620.0, 0.0), (3940.0, 0.0)]):
        box('Bench_%d' % i, 'Props/Plaza', bx, by, 15.0, 170.0, 55.0, 42.0, 'Wood', yaw=90.0)
    for i, bx in enumerate((3320.0, 3580.0, 3980.0, 4240.0)):
        for sy in (-530.0, 530.0):
            cyl('Bollard_%d_%d' % (i, int(sy)), 'Props/Plaza', bx, sy, 0.0, 16.0, 75.0, 'PaintYellow')  # y = +-530 is on the road

    # Parked taxis and other night traffic (clear of the player start and the drivable vehicle spawn).
    taxi('Taxi_1', -2750.0, 300.0, 4.0)
    taxi('Taxi_2', -1500.0, -330.0, 176.0)
    taxi('Taxi_3', 650.0, 320.0, -3.0)
    taxi('Taxi_4', 2350.0, -300.0, 172.0)
    van('Van_Delivery', -250.0, -430.0, 0.0, 'CarWhite')
    suv('SUV_Black', 1300.0, 430.0, 8.0, 'CarBlack')
    pickup('Pickup_Blue', 3000.0, 420.0, 174.0, 'CarBlue')
    sedan('Sedan_Silver', 2900.0, -430.0, 6.0, 'CarSilver')
    box_truck('BoxTruck_Night', -950.0, -430.0, 178.0, 'CarWhite')
    city_bus('NightBus', 1750.0, 330.0, 2.0, 'CarBlue')

    # Cover and street clutter.
    container('Container_Red_W', -2650.0, 440.0, 4.0, 'ContainerRed')
    container('Container_Blue_W', -2650.0, -440.0, 0.0, 'ContainerBlue')
    container('Container_Orange_Mid', 1650.0, -450.0, 0.0, 'ContainerOrange')
    container('Container_Green_E', 2100.0, 500.0, 90.0, 'ContainerGreen')
    barrier('Barrier_W', -3080.0, 0.0, 0.0, 'PaintYellow')
    barrier('Barrier_CrossW', -1200.0, 380.0, 0.0, 'Concrete')
    barrier('Barrier_CrossE', 1200.0, -380.0, 0.0, 'Concrete')
    barrier('Barrier_PlazaW', 3300.0, 0.0, 90.0, 'PaintYellow')
    barrier('Barrier_E', 2380.0, 0.0, 90.0, 'Concrete')
    # Sidewalk props sit at z = 15 (sidewalk top); road props sit at z = 0. All x/y stay on sidewalk segments.
    sandbag_wall('Sandbags_N', -600.0, 720.0, 0.0, 3, 4, 15.0)
    sandbag_wall('Sandbags_S', 900.0, -720.0, 0.0, 3, 4, 15.0)
    sandbag_wall('Sandbags_Mid', 2250.0, 150.0, 0.0, 3, 4, 0.0)
    crate_stack('Crates_NW', -3400.0, 800.0, 15.0, 5.0)
    crate_stack('Crates_SW', -3100.0, -820.0, 15.0, -4.0)
    crate_stack('Crates_N_Mid', 1900.0, 815.0, 15.0, 8.0)
    crate_stack('Crates_S_Mid', 1950.0, -810.0, 15.0, -6.0)
    crate('Crate_Plaza', 3980.0, 210.0, 15.0, 100.0, 4.0)
    for i, (bx, by, bm, bb) in enumerate([(-2950.0, 800.0, 'ContainerBlue', 15.0), (-3020.0, 830.0, 'PaintRed', 15.0),
                                           (850.0, -800.0, 'Metal', 15.0), (2250.0, -830.0, 'PaintRed', 15.0),
                                           (3180.0, 780.0, 'ContainerBlue', 15.0), (4240.0, -760.0, 'Metal', 15.0)]):
        barrel('Barrel_%d' % i, bx, by, bm, bb)
    dumpster('Dumpster_N1', -2420.0, 800.0, 0.0, 15.0)
    dumpster('Dumpster_S2', 2480.0, -800.0, 0.0, 15.0)
    newsstand('Newsstand_N', -2150.0, 760.0, 0.0)
    newsstand('Newsstand_S', 2250.0, -770.0, 180.0)
    hydrant('Hydrant_N1', -3500.0, 650.0)
    hydrant('Hydrant_S1', -2550.0, -650.0)
    hydrant('Hydrant_N2', 1650.0, 650.0)
    for i, (tx, ty, tb, ts) in enumerate([(-2350.0, 830.0, 15.0, 52.0), (-2320.0, 860.0, 15.0, 44.0), (1980.0, 850.0, 15.0, 48.0),
                                          (3220.0, -800.0, 15.0, 50.0), (1700.0, 830.0, 15.0, 42.0), (-700.0, -830.0, 15.0, 46.0)]):
        trash_bag('TrashBag_%d' % i, tx, ty, tb, ts)
    # Steam vents in the road (New York steam).
    steam_vent('Steam_W', -2100.0, 60.0)
    steam_vent('Steam_Mid', 350.0, -140.0)
    steam_vent('Steam_E', 2700.0, 80.0)
    # Subway entrance on the north sidewalk.
    box('Subway_Stair', 'Props/Street', -100.0, 790.0, 15.0, 260.0, 150.0, 20.0, 'Concrete', coll=False)
    for sx in (-130.0, -70.0, -10.0, 50.0):
        cyl('Subway_Post_%d' % int(sx), 'Props/Street', sx, 860.0, 15.0, 12.0, 92.0, 'NightMetal')
    box('Subway_Rail', 'Props/Street', -40.0, 860.0, 100.0, 220.0, 8.0, 8.0, 'NightMetal', coll=False)
    sph('Subway_Globe', 'Props/Street', 90.0, 860.0, 105.0, 34.0, 'NeonAmber', coll=False)
    add_point_light('Subway_Light', 90.0, 820.0, 180.0, 900.0, 750.0, (0.2, 1.0, 0.4))
    # Street lamps along both sidewalks.
    lamps = [(-3300.0, 700.0, -1), (-1350.0, -700.0, 1), (700.0, 700.0, -1), (3000.0, 700.0, -1),
             (-2100.0, -700.0, 1), (0.0, -700.0, 1), (2100.0, -700.0, 1), (4200.0, -700.0, 1)]
    for i, (lx, ly, ls) in enumerate(lamps):
        street_lamp('Lamp_%d' % i, lx, ly, ls)
    # Traffic lights at the two cross streets.
    traffic_light('Traffic_1', -1560.0, 640.0, 0.0, True)
    traffic_light('Traffic_2', 1560.0, -640.0, 180.0, False)

    # Bot starts stay clear of every prop and the player start.
    add_spawns((-3900.0, -200.0), [(3250.0, 740.0), (3250.0, -740.0), (-2750.0, 760.0), (-2400.0, -760.0),
                                   (1620.0, 760.0), (1620.0, -760.0), (3900.0, 320.0), (3900.0, -320.0)])
    add_nav(0.0, 3500.0)
    add_night_lighting()
    save_level()

# ------------------------------------------------------------------ map 2: harbor promenade at night

def build_harbor():
    log('=== BUILD PD_HarborNight ===')
    setup_level('/Game/PD/Maps/PD_HarborNight')

    # Ground (street and plaza), river to the south, skyline backdrop beyond the river.
    box('Ground_Asphalt', 'Env/Ground', 0.0, 400.0, -50.0, 9000.0, 4000.0, 50.0, 'Asphalt')
    box('Water_River', 'Env/Ground', 0.0, -2400.0, -60.0, 9000.0, 1600.0, 50.0, 'Water')
    box('Promenade', 'Env/Ground', -180.0, -1250.0, 0.0, 8640.0, 700.0, 15.0, 'Sidewalk')
    box('Sidewalk_N', 'Env/Ground', 0.0, 1500.0, 0.0, 8640.0, 600.0, 15.0, 'Sidewalk')
    box('Block_Seawall', 'Env/Blockout', 0.0, -1630.0, 0.0, 8700.0, 60.0, 220.0, 'BridgeStone')
    box('Block_North', 'Env/Blockout', 0.0, 2700.0, 0.0, 9000.0, 600.0, 1500.0, 'TowerDark')
    box('Block_West', 'Env/Blockout', -4450.0, 0.0, 0.0, 200.0, 7000.0, 1500.0, 'TowerDark')
    box('Block_East', 'Env/Blockout', 4450.0, 0.0, 0.0, 200.0, 7000.0, 1500.0, 'TowerDark')

    # Seawall railing along the promenade edge.
    box('Rail_South', 'Env/Ground', 0.0, -1596.0, 245.0, 8640.0, 10.0, 10.0, 'NightMetal', coll=False)
    for i in range(-4200, 4250, 400):
        cyl('RailPost_%d' % i, 'Props/Street', float(i), -1596.0, 220.0, 12.0, 60.0, 'NightMetal')
    # Road markings.
    for i in range(18):
        lx = -4050.0 + i * 470.0
        if -3100.0 < lx < -2700.0:
            continue
        for ly in (60.0, 700.0):
            box('LaneMark_%d_%d' % (i, int(ly)), 'Env/Ground', lx, ly, 0.5, 200.0, 13.0, 2.0, 'PaintWhite', coll=False)
    for i in range(11):
        box('Zebra_%d' % i, 'Env/Ground', 900.0, -620.0 + i * 100.0, 0.6, 280.0, 48.0, 1.4, 'PaintWhite', coll=False)
    for i, (px, py, pw, pd) in enumerate([(-2000.0, 380.0, 340.0, 150.0), (200.0, -520.0, 300.0, 120.0), (2500.0, 400.0, 320.0, 140.0)]):
        box('Puddle_%d' % i, 'Env/Ground', px, py, 0.35, pw, pd, 1.0, 'Water', yaw=(i * 19.0) - 12.0, coll=False)

    # Brick waterfront buildings on the north side (front y = 1800).
    buildings = [
        ('H1', -4300.0, -3300.0, 5, 'TowerBrick', 21),
        ('H2', -3300.0, -2400.0, 7, 'TowerBrick', 22),
        ('H3', -2400.0, -1500.0, 4, 'TowerStone', 23),
        ('H4', -1500.0, -700.0, 6, 'TowerBrick', 24),
        ('H5', -700.0, 200.0, 8, 'TowerDark', 25),
        ('H6', 200.0, 1100.0, 5, 'TowerBrick', 26),
        ('H7', 1100.0, 1900.0, 7, 'TowerStone', 27),
        ('H8', 1900.0, 2800.0, 4, 'TowerBrick', 28),
        ('H9', 2800.0, 3500.0, 6, 'TowerBrick', 29),
        ('H10', 3500.0, 4300.0, 9, 'TowerDark', 30),
    ]
    for (name, x0, x1, floors, mat, seed) in buildings:
        tower(name, x0, x1, 1800.0, 1, floors, mat, seed)

    # Manhattan skyline backdrop across the river (enduring towers with glowing floors).
    skyline = [(-3900.0, 520.0, 1700.0, 'TowerDark', 41), (-3200.0, 620.0, 3000.0, 'TowerGlass', 42),
               (-2300.0, 520.0, 2200.0, 'TowerStone', 43), (-1550.0, 600.0, 3800.0, 'TowerDark', 44),
               (-750.0, 560.0, 2600.0, 'TowerGlass', 45), (50.0, 680.0, 4300.0, 'TowerDark', 46),
               (950.0, 560.0, 2900.0, 'TowerStone', 47), (1750.0, 620.0, 3500.0, 'TowerGlass', 48),
               (2550.0, 560.0, 2100.0, 'TowerBrick', 49), (3300.0, 640.0, 3300.0, 'TowerDark', 50),
               (4050.0, 520.0, 2400.0, 'TowerStone', 51)]
    for (sx, sw, sh, smat, seed) in skyline:
        sy = -3300.0
        box('Block_Sky_%d_Body' % seed, 'Env/Skyline', sx, sy, -20.0, sw, 700.0, sh, smat)
        # Glowing floor strips on the face toward the player.
        bands = int(sh / 360.0)
        for f in range(bands):
            if (seed * 5 + f * 3) % 7 == 0:
                continue
            bmat = 'LitWarm' if (seed + f) % 3 else 'LitCool'
            box('Sky_%d_Band_%d' % (seed, f), 'Env/Skyline', sx, sy + 356.0, 60.0 + f * 350.0, sw - 90.0, 8.0, 90.0, bmat, coll=False)
        if seed % 2 == 0:
            sph('Sky_%d_Beacon' % seed, 'Env/Skyline', sx, sy, sh + 40.0, 44.0, 'BeaconRed', coll=False)

    # Bridge across the river on the east side (two stone towers, steel deck, cables, lamps).
    for ti, ty in enumerate((-3150.0, -2450.0)):
        for px in (-260.0, 260.0):
            box('Bridge_Tower_%d_%d' % (ti, int(px)), 'Env/Skyline', 3850.0 + px, ty, -20.0, 150.0, 190.0, 1500.0, 'BridgeStone')
        box('Bridge_Tower_%d_Arch' % ti, 'Env/Skyline', 3850.0, ty, 1100.0, 660.0, 200.0, 120.0, 'BridgeStone')
    box('Bridge_Deck', 'Env/Skyline', 3850.0, -2700.0, 780.0, 520.0, 2400.0, 60.0, 'BridgeSteel')
    for k in range(9):
        cy = -3500.0 + k * 200.0
        for side in (-1.0, 1.0):
            sph('Bridge_CableLight_%d_%d' % (k, int(side)), 'Env/Skyline', 3850.0 + side * 230.0, cy, 850.0, 26.0, 'LampGlow', coll=False)
    add_point_light('Bridge_LightA', 3850.0, -2900.0, 950.0, 2600.0, 2000.0, (1.0, 0.82, 0.55))
    add_point_light('Bridge_LightB', 3850.0, -2100.0, 950.0, 2400.0, 2000.0, (1.0, 0.82, 0.55))

    # Dockside crane landmark at the east end of the promenade (legs span the promenade edge, so they start at the road).
    for i, (px, py) in enumerate([(3900.0, -1100.0), (4200.0, -1100.0), (3900.0, -820.0), (4200.0, -820.0)]):
        box('Crane_Leg_%d' % i, 'Props/Docks', px, py, 0.0, 46.0, 46.0, 1000.0, 'BridgeSteel')
    box('Crane_Top', 'Props/Docks', 4050.0, -960.0, 1000.0, 420.0, 400.0, 70.0, 'BridgeSteel')
    box('Crane_Boom', 'Props/Docks', 4050.0, -1380.0, 1010.0, 130.0, 900.0, 60.0, 'BridgeSteel', pitch=-18.0, coll=False)
    box('Crane_Cable', 'Props/Docks', 4050.0, -1740.0, 720.0, 12.0, 12.0, 360.0, 'NightMetal', coll=False)
    box('Crane_Container', 'Props/Docks', 4050.0, -1740.0, 520.0, 300.0, 180.0, 190.0, 'ContainerOrange', coll=False)
    sph('Crane_Beacon', 'Props/Docks', 4050.0, -960.0, 1070.0, 44.0, 'BeaconRed', coll=False)
    add_point_light('Crane_Light', 4050.0, -960.0, 1120.0, 1200.0, 1200.0, (1.0, 0.1, 0.05))

    # Vehicles on the street (clear of the player start and the drivable vehicle spawn).
    taxi('Taxi_1', -2800.0, 420.0, 3.0)
    sedan('Sedan_Red', -1900.0, 300.0, 177.0, 'CarRed')
    van('Van_White', -700.0, 420.0, 0.0, 'CarWhite')
    pickup('Pickup_Green', 300.0, 350.0, 2.0, 'CarGreen')
    box_truck('BoxTruck_Harbor', 1400.0, 420.0, 178.0, 'CarBlue')
    suv('SUV_Black', 2300.0, 330.0, 5.0, 'CarBlack')
    city_bus('HarborBus', 3000.0, 380.0, 2.0, 'CarBlue')
    taxi('Taxi_2', 3250.0, -380.0, 176.0)

    # Cover: containers, barriers, crates, barrels and dock clutter along the promenade.
    container('Container_Red', -2700.0, -1200.0, 90.0, 'ContainerRed')
    container('Container_Blue', -2700.0, -1200.0, 90.0, 'ContainerBlue', 259.0)
    container('Container_Green', -600.0, -1080.0, 0.0, 'ContainerGreen')
    container('Container_Orange', 1650.0, -1200.0, 90.0, 'ContainerOrange')
    container('Container_Blue2', 1350.0, 1430.0, 0.0, 'ContainerBlue', 15.0)
    barrier('Barrier_W', -3080.0, 150.0, 90.0, 'PaintYellow')
    barrier('Barrier_Mid1', -300.0, 60.0, 0.0, 'Concrete')
    barrier('Barrier_Mid2', 1100.0, 700.0, 0.0, 'Concrete')
    barrier('Barrier_E', 2400.0, -200.0, 90.0, 'PaintYellow')
    sandbag_wall('Sandbags_PromW', -2100.0, -1180.0, 0.0, 3, 4, 15.0)
    sandbag_wall('Sandbags_PromE', 700.0, -1180.0, 0.0, 3, 4, 15.0)
    sandbag_wall('Sandbags_N', -1200.0, 1420.0, 0.0, 3, 4, 15.0)
    crate_stack('Crates_DockW', -2200.0, -960.0, 15.0, 4.0)
    crate_stack('Crates_DockM', 300.0, -1020.0, 15.0, -5.0)
    crate_stack('Crates_StreetN', 800.0, 1260.0, 15.0, 8.0)
    crate_stack('Crates_East', 3500.0, 1320.0, 15.0, -3.0)
    for i, (bx, by, bm, bb) in enumerate([(-2300.0, -1300.0, 'ContainerBlue', 15.0), (-2240.0, -1320.0, 'PaintRed', 15.0),
                                           (250.0, -1320.0, 'Metal', 15.0), (3330.0, 1300.0, 'ContainerBlue', 15.0),
                                           (1800.0, 1300.0, 'PaintRed', 15.0), (-900.0, -1310.0, 'Metal', 15.0)]):
        barrel('Barrel_%d' % i, bx, by, bm, bb)
    dumpster('Dumpster_N1', -2500.0, 1300.0, 0.0, 15.0)
    dumpster('Dumpster_N2', 2050.0, 1300.0, 0.0, 15.0)
    for i, (bx, by) in enumerate([(-2000.0, -1240.0), (-1600.0, -1240.0), (900.0, -1240.0), (2200.0, -1240.0)]):
        box('Bench_%d' % i, 'Props/Street', bx, by, 15.0, 55.0, 170.0, 42.0, 'Wood', yaw=0.0)
        box('BenchBack_%d' % i, 'Props/Street', bx, by - 24.0, 57.0, 170.0, 8.0, 42.0, 'Wood', yaw=0.0, coll=False)
    for i, (tx, ty, ts) in enumerate([(-1850.0, 1320.0, 50.0), (-1820.0, 1350.0, 42.0), (1400.0, 1300.0, 46.0), (3600.0, -960.0, 50.0)]):
        trash_bag('TrashBag_%d' % i, tx, ty, 15.0, ts)
    # Promenade and street lamps (warm harbor lights).
    for i, lx in enumerate((-3300.0, -2100.0, -900.0, 300.0, 1500.0, 2700.0)):
        street_lamp('PromLamp_%d' % i, lx, -1510.0, 1, color=(1.0, 0.76, 0.46), intensity=2400.0, radius=1500.0)
    for i, lx in enumerate((-3400.0, -1200.0, 900.0, 3000.0)):
        street_lamp('StreetLamp_%d' % i, lx, 1420.0, 1, color=(1.0, 0.8, 0.55), intensity=2200.0, radius=1500.0)
    # Neon diner sign on building H5 and a red warehouse sign on H9.
    box('Diner_SignPanel', 'Props/Street', -250.0, 1660.0, 360.0, 520.0, 16.0, 120.0, 'SignDark', coll=False)
    box('Diner_Neon_0', 'Props/Street', -250.0, 1650.0, 392.0, 420.0, 8.0, 22.0, 'NeonCyan', coll=False)
    box('Diner_Neon_1', 'Props/Street', -250.0, 1650.0, 432.0, 300.0, 8.0, 16.0, 'NeonPink', coll=False)
    add_point_light('Diner_Light', -250.0, 1520.0, 420.0, 2000.0, 1300.0, (0.25, 0.85, 1.0))
    box('Warehouse_SignPanel', 'Props/Street', 3150.0, 1660.0, 360.0, 460.0, 16.0, 110.0, 'SignDark', coll=False)
    box('Warehouse_Neon', 'Props/Street', 3150.0, 1650.0, 400.0, 360.0, 8.0, 20.0, 'NeonRed', coll=False)
    add_point_light('Warehouse_Light', 3150.0, 1520.0, 420.0, 1800.0, 1200.0, (1.0, 0.2, 0.12))
    steam_vent('Steam_W', -1400.0, 600.0)
    steam_vent('Steam_E', 2000.0, -700.0)

    add_spawns((-3900.0, 200.0), [(3200.0, 1000.0), (2600.0, -1250.0), (700.0, 1000.0), (-800.0, -1250.0),
                                  (-2400.0, 1000.0), (-2400.0, -1250.0), (1800.0, 0.0), (4000.0, -1250.0)])
    add_nav(90.0, 1700.0)
    add_night_lighting(fog_density=0.005)
    save_level()

def build():
    log('START')
    make_materials()
    resolve_existing()
    for mname in ('Cube', 'Sphere', 'Cylinder', 'Cone'):
        MESHES[mname] = unreal.load_asset('/Engine/BasicShapes/' + mname)
    build_manhattan()
    build_harbor()
    log('ALL DONE')

try:
    build()
except Exception:
    log('EXCEPTION')
    log(traceback.format_exc())
finish()
