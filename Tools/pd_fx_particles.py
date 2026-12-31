"""UE editor Python: create and tune the GPU particle (Niagara) systems for the MOAB blast and bullet hits.

Run (editor closed):
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<abs path>\\Tools\\pd_fx_particles.py" -unattended -nosplash -nopause

For each system the engine Niagara template is copied to /Game/PD/FX, every emitter is switched to GPU
compute simulation, the sprite renderers get the project particle materials (Tools/pd_fx_import.py)
and the asset is saved through UPDFXEditorLibrary (C++ editor helper):

  NS_PD_MOABBurst   <- /Niagara/DefaultAssets/Templates/Systems/SimpleExplosion   (MOAB blast)
  NS_PD_MOABSmoke   <- /Niagara/DefaultAssets/Templates/Systems/SimpleExplosion   (MOAB smoke cloud)
  NS_PD_ImpactBurst <- /Niagara/DefaultAssets/Templates/Systems/SimpleExplosion   (bullet hit sparks)
  NS_PD_ImpactSmoke <- /Niagara/DefaultAssets/Templates/Systems/SimpleExplosion   (bullet hit dust)

Writes its report to %TEMP%\\pd_fx_particles_out.txt.
"""
import os
import time
import traceback
import unreal

OUT = r'C:\Users\Dcimi\AppData\Local\Temp\pd_fx_particles_out.txt'
DEST_PATH = '/Game/PD/FX'
MAT_PATH = '/Game/PD/Materials'
SYSTEMS = [
    ('NS_PD_MOABBurst', '/Niagara/DefaultAssets/Templates/Systems/SimpleExplosion'),
    ('NS_PD_MOABSmoke', '/Niagara/DefaultAssets/Templates/Systems/SimpleExplosion'),
    ('NS_PD_ImpactBurst', '/Niagara/DefaultAssets/Templates/Systems/SimpleExplosion'),
    ('NS_PD_ImpactSmoke', '/Niagara/DefaultAssets/Templates/Systems/SimpleExplosion'),
]
# Sprite material per system and emitter name part: (material asset name, emitter name substring, '' = every emitter).
MATERIALS = {
    'NS_PD_MOABBurst': [
        ('M_PD_Particle_Fire_Burst', 'OmnidirectionalBurst'),
        ('M_PD_Particle_Smoke_Burst', 'SimpleSpriteBurst'),
    ],
    'NS_PD_MOABSmoke': [
        ('M_PD_Particle_Smoke_Burst', ''),
    ],
    'NS_PD_ImpactBurst': [
        ('M_PD_Particle_Spark_Hit', ''),
    ],
    'NS_PD_ImpactSmoke': [
        ('M_PD_Particle_Dust_Hit', ''),
    ],
}
# Template emitters switched off: ribbon / trail emitters and the white mesh arrows do not fit the effects.
DISABLED_EMITTERS = {
    'NS_PD_MOABBurst': ['UpwardMeshBurst'],
    'NS_PD_MOABSmoke': ['UpwardMeshBurst'],
    'NS_PD_ImpactBurst': ['UpwardMeshBurst'],
    'NS_PD_ImpactSmoke': ['UpwardMeshBurst'],
}

LINES = []
T0 = time.time()
EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()


def log(*a):
    LINES.append(' '.join(str(x) for x in a))


def finish():
    LINES.append('elapsed=%.1fs' % (time.time() - T0))
    try:
        open(OUT, 'w').write('\n'.join(LINES))
    except Exception:
        pass


def ensure_system(name, template):
    dst = DEST_PATH + '/' + name
    if not EAL.does_asset_exist(dst):
        src_obj = unreal.load_asset(template)
        if src_obj is None:
            log(name, 'TEMPLATE MISSING', template)
            return None
        dup = AT.duplicate_asset(name, DEST_PATH, src_obj)
        if dup is None:
            log(name, 'DUPLICATE FAILED from', template)
            return None
        EAL.save_asset(dst)
        log(name, 'copied from', template)
    return unreal.load_asset(dst)


def main():
    ok = 0
    missing = []
    for name, template in SYSTEMS:
        system = ensure_system(name, template)
        if system is None:
            missing.append(name)
            continue
        changed = unreal.PDFXEditorLibrary.set_niagara_system_gpu_sim(system, True)
        log(name, 'gpu sim emitters changed=%d' % changed)
        for emitter_filter in DISABLED_EMITTERS.get(name, []):
            count = unreal.PDFXEditorLibrary.set_niagara_emitter_enabled(system, emitter_filter, False, True)
            log(name, 'disable emitter "%s" -> emitters changed=%d' % (emitter_filter, count))
        for mat_name, filter_text in MATERIALS.get(name, []):
            mat = unreal.load_asset(MAT_PATH + '/' + mat_name)
            if mat is None:
                log(name, 'MATERIAL MISSING', mat_name)
                missing.append(name)
                continue
            count = unreal.PDFXEditorLibrary.set_niagara_system_sprite_material(system, mat, filter_text, True)
            log(name, 'sprite material %s (emitter filter "%s") -> renderers changed=%d' % (mat_name, filter_text, count))
        log(name, 'DESC', unreal.PDFXEditorLibrary.describe_niagara_system(system))
        ok += 1
    log('systems ok: %d / %d, missing: %s' % (ok, len(SYSTEMS), missing if missing else 'none'))
    log('STATUS', 'OK' if (ok == len(SYSTEMS) and not missing) else 'PARTIAL')


try:
    main()
except Exception:
    log('EXCEPTION')
    log(traceback.format_exc())
    log('STATUS FAILED')
finish()
