"""UE editor Python: import the generated textures and build the textured materials.

Run (editor closed):
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<abs path>\\Tools\\pd_textures_import.py" -unattended -nosplash -nopause

Creates:
  /Game/PD/Textures/T_*            (Texture2D, from Tools/tex_src)
  /Game/PD/Materials/M_PD_Surface  (master material, world-aligned triplanar sampling)
  /Game/PD/Materials/M_T_<Name>    (30 material instances, one per MAT_DEFS key)

The script writes its own report to %TEMP%\\pd_teximp_out.txt (prints do not reach the log).
"""
import os
import time
import traceback
import unreal

PROJ = r'C:\Users\Dcimi\Project Destruction'
SRC_DIR = os.path.join(PROJ, 'Tools', 'tex_src')
OUT = r'C:\Users\Dcimi\AppData\Local\Temp\pd_teximp_out.txt'
TEX_PATH = '/Game/PD/Textures'
MAT_PATH = '/Game/PD/Materials'
MASTER_NAME = 'M_PD_Surface'

LINES = []
T0 = time.time()


def log(*a):
    LINES.append(' '.join(str(x) for x in a))


def finish():
    LINES.append('elapsed=%.1fs' % (time.time() - T0))
    try:
        open(OUT, 'w').write('\n'.join(LINES))
    except Exception:
        pass


MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary


def tint(rgb, boost):
    return (min(1.0, rgb[0] * boost), min(1.0, rgb[1] * boost), min(1.0, rgb[2] * boost))


# key: (texture, tint rgb (linear), world size cm per tile, roughness, metallic, emissive rgb or None, emissive strength)
INST = {
    'Asphalt': ('T_Asphalt', (1, 1, 1), 400, 0.92, 0.0, None, 0),
    'Sidewalk': ('T_Sidewalk', (1, 1, 1), 400, 0.88, 0.0, None, 0),
    'Concrete': ('T_Concrete', (1, 1, 1), 360, 0.85, 0.0, None, 0),
    'ConcreteDark': ('T_ConcreteDark', (1, 1, 1), 360, 0.88, 0.0, None, 0),
    'BrickRed': ('T_BrickRed', (1, 1, 1), 180, 0.90, 0.0, None, 0),
    'BrickBrown': ('T_BrickBrown', (1, 1, 1), 180, 0.90, 0.0, None, 0),
    'Plaster': ('T_Plaster', (1, 1, 1), 300, 0.88, 0.0, None, 0),
    'PlasterGrey': ('T_PlasterGrey', (1, 1, 1), 300, 0.86, 0.0, None, 0),
    'Metal': ('T_MetalBrushed', tint((0.30, 0.32, 0.34), 1.3), 160, 0.45, 0.85, None, 0),
    'MetalDark': ('T_MetalBrushed', tint((0.07, 0.075, 0.08), 1.3), 160, 0.50, 0.85, None, 0),
    'ContainerBlue': ('T_Corrugated', tint((0.03, 0.12, 0.32), 1.4), 300, 0.55, 0.35, None, 0),
    'ContainerRed': ('T_Corrugated', tint((0.33, 0.05, 0.04), 1.4), 300, 0.55, 0.35, None, 0),
    'ContainerGreen': ('T_Corrugated', tint((0.04, 0.18, 0.09), 1.4), 300, 0.55, 0.35, None, 0),
    'ContainerOrange': ('T_Corrugated', tint((0.50, 0.21, 0.03), 1.4), 300, 0.55, 0.35, None, 0),
    'Wood': ('T_Wood', (1, 1, 1), 200, 0.82, 0.0, None, 0),
    'WoodDark': ('T_WoodDark', (1, 1, 1), 200, 0.85, 0.0, None, 0),
    'Glass': ('T_Glass', tint((0.10, 0.15, 0.22), 1.0), 200, 0.08, 0.5, None, 0),
    'Rubber': ('T_Rubber', tint((0.015, 0.015, 0.016), 1.6), 120, 0.95, 0.0, None, 0),
    'Grass': ('T_Grass', (1, 1, 1), 256, 0.95, 0.0, None, 0),
    'Sand': ('T_Sand', (1, 1, 1), 256, 0.95, 0.0, None, 0),
    'PaintYellow': ('T_Paint', tint((0.62, 0.45, 0.03), 1.5), 200, 0.60, 0.15, None, 0),
    'PaintRed': ('T_Paint', tint((0.40, 0.05, 0.04), 1.5), 200, 0.60, 0.15, None, 0),
    'PaintWhite': ('T_Paint', tint((0.62, 0.62, 0.60), 1.35), 200, 0.60, 0.15, None, 0),
    'ConeOrange': ('T_Paint', tint((0.85, 0.22, 0.02), 1.35), 200, 0.60, 0.10, None, 0),
    'CarRed': ('T_Paint', tint((0.25, 0.03, 0.03), 1.7), 220, 0.30, 0.50, None, 0),
    'CarBlue': ('T_Paint', tint((0.04, 0.07, 0.20), 1.7), 220, 0.30, 0.50, None, 0),
    'CarWhite': ('T_Paint', tint((0.55, 0.56, 0.56), 1.4), 220, 0.30, 0.50, None, 0),
    'Water': ('T_Water', tint((0.03, 0.07, 0.09), 1.8), 180, 0.05, 0.30, None, 0),
    'LampGlow': ('T_LampGlow', (1, 1, 1), 100, 0.30, 0.0, (1.0, 0.70, 0.38), 14.0),
    'Rust': ('T_Rust', (1, 1, 1), 220, 0.90, 0.0, None, 0),
    'BinGreen': ('T_Paint', tint((0.04, 0.10, 0.05), 1.6), 200, 0.60, 0.20, None, 0),
}


# ------------------------------------------------------------------ textures

def import_textures():
    files = sorted(f for f in os.listdir(SRC_DIR) if f.lower().endswith('.png'))
    tasks = []
    for f in files:
        name = os.path.splitext(f)[0]
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', os.path.join(SRC_DIR, f))
        t.set_editor_property('destination_path', TEX_PATH)
        t.set_editor_property('destination_name', name)
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', True)
        tasks.append(t)
    EAL.make_directory(TEX_PATH)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    ok = 0
    out = {}
    for f in files:
        name = os.path.splitext(f)[0]
        path = TEX_PATH + '/' + name
        tex = unreal.load_asset(path)
        if tex is None:
            log('TEX MISSING', path)
            continue
        try:
            tex.set_editor_property('srgb', True)
            tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_DEFAULT)
            EAL.save_asset(path)
        except Exception as e:
            log('tex prop ERR', name, e)
        out[name] = tex
        ok += 1
    log('textures imported: %d / %d' % (ok, len(files)))
    return out


# ------------------------------------------------------------------ material graph helpers

class Graph(object):
    def __init__(self, mat):
        self.mat = mat
        self.x = -1800
        self.y = -600

    def node(self, cls, **props):
        e = MEL.create_material_expression(self.mat, cls, self.x, self.y)
        self.y += 140
        if self.y > 1400:
            self.y = -600
            self.x += 260
        for k, v in props.items():
            try:
                e.set_editor_property(k, v)
            except Exception as ex:
                log('prop ERR', cls.__name__, k, ex)
        return e

    def _inputs(self, e):
        try:
            return [str(n) for n in MEL.get_material_expression_input_names(e)]
        except Exception:
            return []

    def link(self, a, b, prefer=None):
        names = self._inputs(b)
        order = []
        if prefer:
            order.extend([prefer] if isinstance(prefer, str) else list(prefer))
        for n in names:
            if n not in order:
                order.append(n)
        if not names:
            order.append('')
        for inp in order:
            if inp not in names and names:
                continue
            for out_name in ('RGB', '', 'RGBA', 'XYZ'):
                try:
                    if MEL.connect_material_expressions(a, out_name, b, inp):
                        return True
                except Exception:
                    pass
        log('LINK FAIL', type(a).__name__, '->', type(b).__name__, 'ins=', names)
        return False


def build_master(tex):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    EAL.make_directory(MAT_PATH)
    master_path = MAT_PATH + '/' + MASTER_NAME
    mat = tools.create_asset(MASTER_NAME, MAT_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        log('MASTER CREATE FAILED')
        return None
    g = Graph(mat)

    scalar = unreal.MaterialExpressionScalarParameter
    vector = unreal.MaterialExpressionVectorParameter
    const = unreal.MaterialExpressionConstant
    c3 = unreal.MaterialExpressionConstant3Vector
    mul = unreal.MaterialExpressionMultiply
    add = unreal.MaterialExpressionAdd
    div = unreal.MaterialExpressionDivide
    mask = unreal.MaterialExpressionComponentMask

    # world position / world size
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    size_p = g.node(scalar, parameter_name='WorldSizeCm', default_value=256.0)
    one = g.node(const, r=1.0)
    inv = g.node(div)
    g.link(one, inv, 'A')
    g.link(size_p, inv, 'B')
    ps = g.node(mul)
    g.link(wp, ps, 'A')
    g.link(inv, ps, 'B')

    def mask_of(src, r, gg, b, a=False):
        m = g.node(mask)
        m.set_editor_property('r', r)
        m.set_editor_property('g', gg)
        m.set_editor_property('b', b)
        m.set_editor_property('a', a)
        g.link(src, m)
        return m

    uv_x = mask_of(ps, False, True, True)   # ZY  -> walls facing X
    uv_y = mask_of(ps, True, False, True)   # XZ  -> walls facing Y
    uv_z = mask_of(ps, True, True, False)   # XY  -> floors / ceilings

    default_tex = tex.get('T_Concrete')
    ts_cls = unreal.MaterialExpressionTextureSampleParameter2D
    tx = g.node(ts_cls, parameter_name='BaseColorTex')
    ty = g.node(ts_cls, parameter_name='BaseColorTex')
    tz = g.node(ts_cls, parameter_name='BaseColorTex')
    tx.set_editor_property('texture', default_tex)
    ty.set_editor_property('texture', default_tex)
    tz.set_editor_property('texture', default_tex)
    g.link(uv_x, tx, 'UVs')
    g.link(uv_y, ty, 'UVs')
    g.link(uv_z, tz, 'UVs')

    # triplanar weights from |world normal|
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    absn = g.node(unreal.MaterialExpressionAbs)
    g.link(vn, absn)
    wx = mask_of(absn, True, False, False)
    wy = mask_of(absn, False, True, False)
    wz = mask_of(absn, False, False, True)
    ones = g.node(c3, constant=unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    dot = g.node(unreal.MaterialExpressionDotProduct)
    g.link(absn, dot, 'A')
    g.link(ones, dot, 'B')
    wxn = g.node(div)
    g.link(wx, wxn, 'A')
    g.link(dot, wxn, 'B')
    wyn = g.node(div)
    g.link(wy, wyn, 'A')
    g.link(dot, wyn, 'B')
    wzn = g.node(div)
    g.link(wz, wzn, 'A')
    g.link(dot, wzn, 'B')

    mx = g.node(mul)
    g.link(tx, mx, 'A')
    g.link(wxn, mx, 'B')
    my = g.node(mul)
    g.link(ty, my, 'A')
    g.link(wyn, my, 'B')
    mz = g.node(mul)
    g.link(tz, mz, 'A')
    g.link(wzn, mz, 'B')
    s1 = g.node(add)
    g.link(mx, s1, 'A')
    g.link(my, s1, 'B')
    s2 = g.node(add)
    g.link(s1, s2, 'A')
    g.link(mz, s2, 'B')

    tint_p = g.node(vector, parameter_name='Tint', default_value=unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    base = g.node(mul)
    g.link(s2, base, 'A')
    g.link(tint_p, base, 'B')
    if not MEL.connect_material_property(base, '', unreal.MaterialProperty.MP_BASE_COLOR):
        log('CONNECT FAIL base color')

    rough_p = g.node(scalar, parameter_name='Roughness', default_value=0.85)
    if not MEL.connect_material_property(rough_p, '', unreal.MaterialProperty.MP_ROUGHNESS):
        log('CONNECT FAIL roughness')
    metal_p = g.node(scalar, parameter_name='Metallic', default_value=0.0)
    if not MEL.connect_material_property(metal_p, '', unreal.MaterialProperty.MP_METALLIC):
        log('CONNECT FAIL metallic')
    spec_p = g.node(scalar, parameter_name='Specular', default_value=0.5)
    if not MEL.connect_material_property(spec_p, '', unreal.MaterialProperty.MP_SPECULAR):
        log('CONNECT FAIL specular')

    em_col = g.node(vector, parameter_name='EmissiveColor', default_value=unreal.LinearColor(0.0, 0.0, 0.0, 1.0))
    em_str = g.node(scalar, parameter_name='EmissiveStrength', default_value=0.0)
    em_mul = g.node(mul)
    g.link(em_col, em_mul, 'A')
    g.link(em_str, em_mul, 'B')
    if not MEL.connect_material_property(em_mul, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        log('CONNECT FAIL emissive')

    try:
        MEL.recompile_material(mat)
    except Exception as e:
        log('recompile ERR', e)
    try:
        EAL.save_asset(master_path)
    except Exception as e:
        log('save master ERR', e)
    log('master built:', master_path, 'expressions:', MEL.get_num_material_expressions(mat))
    return mat


def build_instances(master, tex):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mel = MEL
    made = 0
    for name, (tex_name, tint_rgb, size, rough, metal, em_rgb, em_strength) in INST.items():
        asset_name = 'M_T_' + name
        path = MAT_PATH + '/' + asset_name
        mi = None
        try:
            if EAL.does_asset_exist(path):
                mi = unreal.load_asset(path)
                mel.set_material_instance_parent(mi, master)
            else:
                fac = unreal.MaterialInstanceConstantFactoryNew()
                mi = tools.create_asset(asset_name, MAT_PATH, unreal.MaterialInstanceConstant, fac)
                mel.set_material_instance_parent(mi, master)
        except Exception as e:
            log('MI create ERR', name, e)
            continue
        if mi is None:
            log('MI MISSING', name)
            continue
        t = tex.get(tex_name)
        if t is not None:
            mel.set_material_instance_texture_parameter_value(mi, 'BaseColorTex', t)
        else:
            log('MI no texture', name, tex_name)
        mel.set_material_instance_scalar_parameter_value(mi, 'WorldSizeCm', float(size))
        mel.set_material_instance_vector_parameter_value(mi, 'Tint', unreal.LinearColor(tint_rgb[0], tint_rgb[1], tint_rgb[2], 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, 'Roughness', float(rough))
        mel.set_material_instance_scalar_parameter_value(mi, 'Metallic', float(metal))
        mel.set_material_instance_scalar_parameter_value(mi, 'Specular', 0.5)
        if em_rgb is not None:
            mel.set_material_instance_vector_parameter_value(mi, 'EmissiveColor', unreal.LinearColor(em_rgb[0], em_rgb[1], em_rgb[2], 1.0))
            mel.set_material_instance_scalar_parameter_value(mi, 'EmissiveStrength', float(em_strength))
        else:
            mel.set_material_instance_vector_parameter_value(mi, 'EmissiveColor', unreal.LinearColor(0.0, 0.0, 0.0, 1.0))
            mel.set_material_instance_scalar_parameter_value(mi, 'EmissiveStrength', 0.0)
        try:
            mel.update_material_instance(mi)
        except Exception as e:
            log('MI update ERR', name, e)
        try:
            EAL.save_asset(path)
        except Exception as e:
            log('MI save ERR', name, e)
        made += 1
    log('instances made: %d / %d' % (made, len(INST)))


def main():
    try:
        EAL.make_directory('/Game/PD')
        tex = import_textures()
        # remove old instances + master so a rebuild is clean
        for name in list(INST.keys()):
            p = MAT_PATH + '/M_T_' + name
            if EAL.does_asset_exist(p):
                EAL.delete_asset(p)
        mp = MAT_PATH + '/' + MASTER_NAME
        if EAL.does_asset_exist(mp):
            EAL.delete_asset(mp)
        master = build_master(tex)
        if master is None:
            log('STATUS FAILED (no master)')
            return
        build_instances(master, tex)
        missing = []
        for name in INST.keys():
            if not EAL.does_asset_exist(MAT_PATH + '/M_T_' + name):
                missing.append(name)
        log('master exists:', EAL.does_asset_exist(mp))
        log('missing instances:', missing if missing else 'none')
        for k in list(tex.keys()):
            log('  tex', k, 'exists:', EAL.does_asset_exist(TEX_PATH + '/' + k))
        log('STATUS', 'OK' if (not missing and EAL.does_asset_exist(mp)) else 'PARTIAL')
    except Exception:
        log('EXCEPTION')
        log(traceback.format_exc())
        log('STATUS FAILED')


main()
finish()
