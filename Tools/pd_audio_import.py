"""UE editor Python: import the synthesized sounds over the existing SoundWave assets.

Run (editor closed):
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<abs path>\\Tools\\pd_audio_import.py" -unattended -nosplash -nopause

Before this script, generate the WAVs on the host:  python Tools/pd_audio.py

Imports Tools/audio_src/SW_<Name>.wav over /Game/PD/Audio/SW_<Name> (replace existing, save).
The existing SoundCues SC_<Name> keep pointing at the same wave paths. Writes its report to
%TEMP%\\pd_audio_out.txt.
"""
import os
import time
import traceback
import unreal

PROJ = r'C:\Users\Dcimi\Project Destruction'
SRC_DIR = os.path.join(PROJ, 'Tools', 'audio_src')
OUT = r'C:\Users\Dcimi\AppData\Local\Temp\pd_audio_out.txt'
AUDIO_PATH = '/Game/PD/Audio'
NAMES = ['Footstep', 'Land', 'ShellCasing', 'HeadshotChime', 'Reload', 'Slide', 'Mantle']
# Per-weapon-class gunshot waves: imported as SoundWaves only (no SoundCue); the C++ audio
# manager loads them directly (SW_GunfirePistol, SW_GunfireMagnum, ...).
GUNFIRE_NAMES = ['GunfirePistol', 'GunfireMagnum', 'GunfireSMG', 'GunfireShotgun',
                 'GunfireRifle', 'GunfireLMG', 'GunfireSniper', 'GunfireLauncher']
# Bullet impact waves: imported as SoundWaves only (no SoundCue), loaded by the C++ audio manager.
EXTRA_NAMES = ['ImpactWall', 'ImpactFlesh']
# Looping background waves: imported as SoundWaves only (no SoundCue), looping flag set.
LOOP_NAMES = ['CarEngine', 'PlaneEngine', 'AmbientNight', 'AmbientAir']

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


EAL = unreal.EditorAssetLibrary


def import_wavs():
    tasks = []
    for name in NAMES + GUNFIRE_NAMES + EXTRA_NAMES + LOOP_NAMES:
        fn = os.path.join(SRC_DIR, 'SW_%s.wav' % name)
        if not os.path.isfile(fn):
            log('WAV MISSING', fn)
            continue
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', fn)
        t.set_editor_property('destination_path', AUDIO_PATH)
        t.set_editor_property('destination_name', 'SW_%s' % name)
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', True)
        tasks.append(t)
    if tasks:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    log('import tasks: %d' % len(tasks))


def verify():
    ok = 0
    missing = []
    for name in NAMES:
        wpath = AUDIO_PATH + '/SW_' + name
        wave = unreal.load_asset(wpath)
        if wave is None:
            missing.append(name)
            log('WAVE MISSING', wpath)
            continue
        dur = None
        sr = None
        for prop in ('duration', 'sample_rate', 'num_channels'):
            try:
                v = wave.get_editor_property(prop)
                if prop == 'duration':
                    dur = v
                elif prop == 'sample_rate':
                    sr = v
            except Exception as e:
                log('  prop ERR', name, prop, e)
        cue = unreal.load_asset(AUDIO_PATH + '/SC_' + name)
        cue_ok = False
        cue_wave = None
        cue_path = None
        if cue is not None:
            try:
                fn = cue.get_editor_property('first_node')
                if fn is not None:
                    cue_wave = fn.get_editor_property('sound_wave')
                    cue_path = cue_wave.get_path_name() if cue_wave else None
                    cue_ok = (cue_path is not None and cue_path.startswith(wpath + '.'))
            except Exception as e:
                log('  cue ERR', name, e)
        log('%-14s exists=1 dur=%.3f sr=%s cue_ok=%s cue_wave=%s' % (
            'SW_' + name, float(dur) if dur is not None else -1.0, sr, cue_ok, cue_path if cue_wave else 'None'))
        if cue_ok:
            ok += 1
    loop_ok = 0
    for name in LOOP_NAMES:
        wpath = AUDIO_PATH + '/SW_' + name
        wave = unreal.load_asset(wpath)
        if wave is None:
            missing.append(name)
            log('LOOP WAVE MISSING', wpath)
            continue
        try:
            wave.set_editor_property('looping', True)
            EAL.save_loaded_asset(wave)
            looping = bool(wave.get_editor_property('looping'))
        except Exception as e:
            looping = False
            log('  loop ERR', name, e)
        log('%-14s exists=1 looping=%s' % ('SW_' + name, looping))
        if looping:
            loop_ok += 1
    gun_ok = 0
    for name in GUNFIRE_NAMES:
        wpath = AUDIO_PATH + '/SW_' + name
        wave = unreal.load_asset(wpath)
        if wave is None:
            missing.append(name)
            log('GUN WAVE MISSING', wpath)
            continue
        dur = None
        try:
            dur = wave.get_editor_property('duration')
        except Exception as e:
            log('  gun prop ERR', name, e)
        log('%-22s exists=1 dur=%.3f' % ('SW_' + name, float(dur) if dur is not None else -1.0))
        gun_ok += 1
    extra_ok = 0
    for name in EXTRA_NAMES:
        wpath = AUDIO_PATH + '/SW_' + name
        wave = unreal.load_asset(wpath)
        if wave is None:
            missing.append(name)
            log('EXTRA WAVE MISSING', wpath)
            continue
        dur = None
        try:
            dur = wave.get_editor_property('duration')
        except Exception as e:
            log('  extra prop ERR', name, e)
        log('%-14s exists=1 dur=%.3f' % ('SW_' + name, float(dur) if dur is not None else -1.0))
        extra_ok += 1
    log('waves+cues ok: %d / %d, gun waves ok: %d / %d, extra waves ok: %d / %d, loops ok: %d / %d, missing: %s' % (
        ok, len(NAMES), gun_ok, len(GUNFIRE_NAMES), extra_ok, len(EXTRA_NAMES), loop_ok, len(LOOP_NAMES), missing if missing else 'none'))
    log('STATUS', 'OK' if (ok == len(NAMES) and gun_ok == len(GUNFIRE_NAMES) and extra_ok == len(EXTRA_NAMES) and loop_ok == len(LOOP_NAMES) and not missing) else 'PARTIAL')


def main():
    import_wavs()
    verify()


try:
    main()
except Exception:
    log('EXCEPTION')
    log(traceback.format_exc())
    log('STATUS FAILED')
finish()
