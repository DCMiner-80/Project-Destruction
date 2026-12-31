"""UE editor Python: import FX decal textures and create the FX materials.

Run (editor closed):
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<abs path>\\Tools\\pd_fx_import.py" -unattended -nosplash -nopause

Before this script, generate the PNGs on the host:  python Tools/pd_fx_textures.py

Creates:
  /Game/PD/Textures/T_FX_BulletHole, T_FX_Scorch
  /Game/PD/Materials/M_PD_FX_Add        unlit additive   (Color, Brightness, Opacity)
  /Game/PD/Materials/M_PD_FX_Trans      unlit translucent(Color, Brightness, Opacity)
  /Game/PD/Materials/M_PD_Decal_Hole    deferred decal   (texture + Opacity)
  /Game/PD/Materials/M_PD_Decal_Scorch  deferred decal   (texture + Opacity)

Writes its own report to %TEMP%\\pd_fx_out.txt.
"""
import os
import time
import traceback
import unreal

PROJ = r'C:\Users\Dcimi\Project Destruction'
SRC_DIR = os.path.join(PROJ, 'Tools', 'fx_src')
OUT = r'C:\Users\Dcimi\AppData\Local\Temp\pd_fx_out.txt'
TEX_PATH = '/Game/PD/Textures'
MAT_PATH = '/Game/PD/Materials'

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


def import_textures():
    names = ['T_FX_BulletHole', 'T_FX_Scorch', 'T_FX_ParticleFire', 'T_FX_ParticleSmoke', 'T_FX_ParticleSpark']
    tasks = []
    for name in names:
        fn = os.path.join(SRC_DIR, name + '.png')
        if not os.path.isfile(fn):
            log('TEX FILE MISSING', fn)
            continue
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', fn)
        t.set_editor_property('destination_path', TEX_PATH)
        t.set_editor_property('destination_name', name)
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', True)
        tasks.append(t)
    if tasks:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    out = {}
    for name in names:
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
    log('textures imported: %d / %d' % (len(out), len(names)))
    return out


class Graph(object):
    def __init__(self, mat):
        self.mat = mat
        self.x = -1500
        self.y = -500

    def node(self, cls, **props):
        e = MEL.create_material_expression(self.mat, cls, self.x, self.y)
        self.y += 150
        if self.y > 900:
            self.y = -500
            self.x += 260
        for k, v in props.items():
            try:
                e.set_editor_property(k, v)
            except Exception as ex:
                log('prop ERR', cls.__name__, k, ex)
        return e

    def link(self, a, b, out_names=('RGB', '', 'RGBA', 'XYZ'), prefer=None, ins=None):
        names = ins or []
        if not names:
            try:
                names = [str(n) for n in MEL.get_material_expression_input_names(b)]
            except Exception:
                names = []
        order = []
        if prefer:
            order.extend([prefer] if isinstance(prefer, str) else list(prefer))
        for n in names:
            if n not in order:
                order.append(n)
        if not names:
            order.append('')
        for inp in order:
            if names and inp not in names:
                continue
            for out_name in out_names:
                try:
                    if MEL.connect_material_expressions(a, out_name, b, inp):
                        return True
                except Exception:
                    pass
        log('LINK FAIL', type(a).__name__, '->', type(b).__name__, 'ins=', names)
        return False


def delete_if_exists(path):
    try:
        if EAL.does_asset_exist(path):
            EAL.delete_asset(path)
    except Exception as e:
        log('delete ERR', path, e)


def build_fx_material(name, additive, default_color):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    path = MAT_PATH + '/' + name
    delete_if_exists(path)
    mat = tools.create_asset(name, MAT_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        log('MAT CREATE FAILED', name)
        return None
    try:
        mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
        mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE if additive else unreal.BlendMode.BLEND_TRANSLUCENT)
        mat.set_editor_property('two_sided', True)
    except Exception as e:
        log('MAT prop ERR', name, e)
    g = Graph(mat)
    color = g.node(unreal.MaterialExpressionVectorParameter, parameter_name='Color',
                   default_value=unreal.LinearColor(default_color[0], default_color[1], default_color[2], 1.0))
    bright = g.node(unreal.MaterialExpressionScalarParameter, parameter_name='Brightness', default_value=6.0)
    opacity = g.node(unreal.MaterialExpressionScalarParameter, parameter_name='Opacity', default_value=1.0)
    mul1 = g.node(unreal.MaterialExpressionMultiply)
    g.link(color, mul1, prefer='A')
    g.link(bright, mul1, prefer='B')
    mul2 = g.node(unreal.MaterialExpressionMultiply)
    g.link(mul1, mul2, prefer='A')
    g.link(opacity, mul2, prefer='B')
    ok_em = MEL.connect_material_property(mul2, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ok_op = MEL.connect_material_property(opacity, '', unreal.MaterialProperty.MP_OPACITY)
    if not ok_em:
        log('CONNECT FAIL emissive', name)
    if not ok_op:
        log('CONNECT FAIL opacity', name)
    try:
        MEL.recompile_material(mat)
    except Exception as e:
        log('recompile ERR', name, e)
    EAL.save_asset(path)
    log('MAT', name, 'OK' if EAL.does_asset_exist(path) else 'MISSING', 'expr=', MEL.get_num_material_expressions(mat))
    return mat


def build_decal_material(name, tex, tint):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    path = MAT_PATH + '/' + name
    delete_if_exists(path)
    mat = tools.create_asset(name, MAT_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        log('MAT CREATE FAILED', name)
        return None
    try:
        mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_DEFERRED_DECAL)
        mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    except Exception as e:
        log('DECAL prop ERR', name, e)
    g = Graph(mat)
    ts = g.node(unreal.MaterialExpressionTextureSample)
    if tex is not None:
        try:
            ts.set_editor_property('texture', tex)
        except Exception as e:
            log('decal tex ERR', name, e)
    tint_node = g.node(unreal.MaterialExpressionVectorParameter, parameter_name='Tint',
                       default_value=unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
    mul_rgb = g.node(unreal.MaterialExpressionMultiply)
    g.link(ts, mul_rgb, out_names=('RGB',), prefer='A')
    g.link(tint_node, mul_rgb, prefer='B')
    ok_bc = MEL.connect_material_property(mul_rgb, '', unreal.MaterialProperty.MP_BASE_COLOR)
    opacity = g.node(unreal.MaterialExpressionScalarParameter, parameter_name='Opacity', default_value=1.0)
    mul_a = g.node(unreal.MaterialExpressionMultiply)
    if not g.link(ts, mul_a, out_names=('A',), prefer='A'):
        log('decal alpha link FAIL', name)
    g.link(opacity, mul_a, prefer='B')
    ok_op = MEL.connect_material_property(mul_a, '', unreal.MaterialProperty.MP_OPACITY)
    if not ok_bc:
        log('CONNECT FAIL basecolor', name)
    if not ok_op:
        log('CONNECT FAIL opacity', name)
    try:
        MEL.recompile_material(mat)
    except Exception as e:
        log('recompile ERR', name, e)
    EAL.save_asset(path)
    log('MAT', name, 'OK' if EAL.does_asset_exist(path) else 'MISSING', 'expr=', MEL.get_num_material_expressions(mat))
    return mat


def build_particle_material(name, tex, additive, brightness, opacity, fade_distance, grow=0.0):
    """Niagara sprite material. The texture carries the colour; the engine template particle colour is
    plain white, so only its alpha is used for the life fade.
    Emissive = texture RGB * Brightness; Opacity = texture alpha * particle alpha (times Opacity and through
    DepthFade for translucent smoke only). Additive for fire and sparks, translucent for smoke and dust.
    The burst templates use tiny sprites (20-40 cm) and the sprite size does not follow the component scale,
    so the quads are enlarged through a World Position Offset graph built by UPDFXEditorLibrary::SetParticleMaterialGrow."""
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    path = MAT_PATH + '/' + name
    delete_if_exists(path)
    mat = tools.create_asset(name, MAT_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        log('MAT CREATE FAILED', name)
        return None
    try:
        mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
        mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE if additive else unreal.BlendMode.BLEND_TRANSLUCENT)
        mat.set_editor_property('two_sided', True)
    except Exception as e:
        log('PARTICLE MAT prop ERR', name, e)
    try:
        mat.set_editor_property('used_with_niagara_sprites', True)
    except Exception as e:
        log('PARTICLE MAT niagara sprite flag ERR', name, e)
    g = Graph(mat)
    ts = g.node(unreal.MaterialExpressionTextureSample)
    if tex is not None:
        try:
            ts.set_editor_property('texture', tex)
        except Exception as e:
            log('particle tex ERR', name, e)
    pc = g.node(unreal.MaterialExpressionParticleColor)
    bright = g.node(unreal.MaterialExpressionScalarParameter, parameter_name='Brightness', default_value=brightness)
    # Emissive: texture RGB * Brightness (the texture holds the colour ramp).
    mul_em = g.node(unreal.MaterialExpressionMultiply)
    g.link(ts, mul_em, out_names=('RGB',), prefer='A')
    g.link(bright, mul_em, prefer='B')
    ok_em = MEL.connect_material_property(mul_em, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # Opacity: texture alpha * particle alpha.
    mul_a1 = g.node(unreal.MaterialExpressionMultiply)
    g.link(ts, mul_a1, out_names=('A',), prefer='A')
    g.link(pc, mul_a1, out_names=('A', 'A', 'RGBA'), prefer='B')
    opacity_node = mul_a1
    if not additive:
        # Translucent smoke: scale by Opacity and fade into walls with DepthFade (soft particles).
        opac = g.node(unreal.MaterialExpressionScalarParameter, parameter_name='Opacity', default_value=opacity)
        mul_a2 = g.node(unreal.MaterialExpressionMultiply)
        g.link(mul_a1, mul_a2, prefer='A')
        g.link(opac, mul_a2, prefer='B')
        depth = g.node(unreal.MaterialExpressionDepthFade)
        for k, v in (('fade_distance_default', fade_distance), ('opacity_default', 1.0)):
            try:
                depth.set_editor_property(k, v)
            except Exception as e:
                log('depthfade prop ERR', name, k, e)
        g.link(mul_a2, depth, prefer='Opacity')
        opacity_node = depth
    ok_op = MEL.connect_material_property(opacity_node, '', unreal.MaterialProperty.MP_OPACITY)
    if not ok_em:
        log('CONNECT FAIL particle emissive', name)
    if not ok_op:
        log('CONNECT FAIL particle opacity', name)
    if grow > 0.0:
        if not unreal.PDFXEditorLibrary.set_particle_material_grow(mat, grow):
            log('CONNECT FAIL particle wpo', name)
    try:
        MEL.recompile_material(mat)
    except Exception as e:
        log('recompile ERR', name, e)
    EAL.save_asset(path)
    log('PARTICLE MAT', name, 'OK' if EAL.does_asset_exist(path) else 'MISSING', 'expr=', MEL.get_num_material_expressions(mat))
    return mat


def main():
    EAL.make_directory(MAT_PATH)
    tex = import_textures()
    build_fx_material('M_PD_FX_Add', True, (1.0, 0.70, 0.30))
    build_fx_material('M_PD_FX_Trans', False, (0.40, 0.38, 0.35))
    build_decal_material('M_PD_Decal_Hole', tex.get('T_FX_BulletHole'), (1.0, 1.0, 1.0))
    build_decal_material('M_PD_Decal_Scorch', tex.get('T_FX_Scorch'), (1.0, 1.0, 1.0))
    # Niagara sprite materials: big fire and smoke puffs for the MOAB blast, hot streak sparks and small
    # dust puffs for bullet hits. Grow = sprite enlargement in cm (see build_particle_material).
    build_particle_material('M_PD_Particle_Fire_Burst', tex.get('T_FX_ParticleFire'), True, 5.0, 1.0, 0.0, grow=300.0)
    build_particle_material('M_PD_Particle_Smoke_Burst', tex.get('T_FX_ParticleSmoke'), False, 1.0, 0.75, 90.0, grow=360.0)
    build_particle_material('M_PD_Particle_Spark_Hit', tex.get('T_FX_ParticleSpark'), True, 14.0, 1.0, 0.0, grow=20.0)
    build_particle_material('M_PD_Particle_Dust_Hit', tex.get('T_FX_ParticleSmoke'), False, 1.15, 0.62, 45.0, grow=38.0)
    want = ['M_PD_FX_Add', 'M_PD_FX_Trans', 'M_PD_Decal_Hole', 'M_PD_Decal_Scorch',
            'M_PD_Particle_Fire_Burst', 'M_PD_Particle_Smoke_Burst',
            'M_PD_Particle_Spark_Hit', 'M_PD_Particle_Dust_Hit']
    missing = [n for n in want if not EAL.does_asset_exist(MAT_PATH + '/' + n)]
    log('missing:', missing if missing else 'none')
    log('STATUS', 'OK' if (not missing and len(tex) == 5) else 'PARTIAL')


try:
    main()
except Exception:
    log('EXCEPTION')
    log(traceback.format_exc())
    log('STATUS FAILED')
finish()
