# Project Destruction

A fast first-person arena shooter built in **Unreal Engine 5.5** with **C++**.
You fight waves of AI bots in a city street map. The game has 17 weapons, throwables, air support (MOAB), physics debris, destructible props and a custom HUD.
All gameplay code is in C++ (`Source/ProjectDestruction`); Blueprints are thin wrappers that only hold assets and component setup.

![Unreal Engine 5.5](https://img.shields.io/badge/Unreal%20Engine-5.5-black) ![C++](https://img.shields.io/badge/C%2B%2B-20-blue) ![Platform](https://img.shields.io/badge/platform-Windows-lightgrey)

## Features

- **17 weapons** in one loadout, all firing travelling bullets with tracers, casings and recoil:
  M4A1, MP5, M870 Pump Shotgun, Mk14 Marksman Rifle, M9 Service Pistol, AKM, M16A4 Burst Rifle, Vector, P90, M249 LMG, AWM Sniper Rifle, AA-12 Auto Shotgun, Desert Eagle .50, .357 Revolver, Glock 18 Machine Pistol, plus the RPG-7 Rocket Launcher and M32 Grenade Launcher with explosive rounds.
- **First-person view models** built in C++ for each weapon (barrel, body, stock, sight, magazine), hip and aim-down-sights fields of view, spread bloom, reload, weapon switching with wheel or number keys.
- **Movement**: sprint, slide, dive, prone, mantle and jump with a custom `UPDCharacterMovementComponent`.
- **Throwables**: frag grenade (`G`) and sticky mine (`Q`), with fuse, bounce, stick-on-hit and blast damage.
- **MOAB air support** (`6` or `B`): a bomber crosses the map and drops one bomb that destroys most of the city block, with a 30 s cooldown.
- **Budgeted destruction**: a blast queues all destructible actors in range and a pump destroys at most 16 per frame, so a MOAB never freezes the game.
- **Explosion FX**: layered fireballs, smoke, flash light, shockwave ring, camera shake, explosion sound and physical debris chunks (capped at 24 live chunks).
- **Small props** break after 8 bullet hits. Shell casings bounce off the ground and come from a pooled actor set.
- **Bots** (`APDBotAIController`): runtime-built behavior tree (strafe, fire burst, pause), four combat archetypes (Rifle, SMG, LMG, Sniper), aim spread, seek when no target, flee from short-fuse throwables and incoming MOABs, dodge sideways when hit. Dead bots respawn at the same spot after 5 s; each kill counts on the HUD and refills your ammo.
- **HUD** (custom paint in C++): health bar, ammo, weapon name and slot number `[n/17]`, kills, hit markers, crosshair that opens with spread, death overlay, throwable and MOAB status.
- **Audio**: 44.1 kHz sound waves for gunfire, reload, slide, mantle, shell casing, footstep, land, headshot chime and explosions.
- **Maps**: `PD_BattleMap` (city street arena with destructible props, containers, vehicles, bots) and `PD_FiringRange` (greybox test range).

## Controls

| Action | Key |
| --- | --- |
| Move | `W` `A` `S` `D` |
| Look | Mouse |
| Jump | `Space` |
| Sprint | `Shift` (hold) |
| Slide | `Ctrl` while moving |
| Dive | `C` |
| Prone | `Z` |
| Fire | Left mouse button |
| Aim down sights | Right mouse button |
| Reload | `R` |
| Frag grenade (lethal) | `G` |
| Sticky mine (tactical) | `Q` |
| Next weapon | Mouse wheel up |
| Pick weapon slot | `1` `2` `3` `4` `5` `7` `8` `9` `0` (slot 6 has no digit key; `6` is the MOAB key) |
| MOAB air support | `6` or `B` (30 s cooldown) |

Console commands (open the console with `~`): `PDSensitivity <0.1..5>` sets mouse sensitivity, `PDInvertY` toggles inverted look.
Both are saved in `GameUserSettings.ini` under `[PD.Input]`.

## Bot archetypes

| Index | Name | Damage | Burst | Interval | Max range |
| --- | --- | --- | --- | --- | --- |
| 0 | Rifle | 12 | 3 | 0.16 s | 5000 cm |
| 1 | SMG | 8 | 5 | 0.09 s | 3800 cm |
| 2 | LMG | 10 | 6 | 0.11 s | 5200 cm |
| 3 | Sniper | 30 | 1 | 0.60 s | 8000 cm |

Aim spread is 0.4 degrees for the Sniper and 1.4 degrees for the other archetypes.

## Test hooks (map URL options)

Add these to the map URL, separated by `?`, for example
`/Game/PD/Maps/PD_BattleMap?Bots=4?WeaponsTest=1?AutoQuit=45`:

| Option | Effect |
| --- | --- |
| `?Bots=N` | Spawn `N` bots at the `Bot` PlayerStarts (0 = no bots). |
| `?WeaponsTest=1` | Fire every weapon slot once, 0.55 s per slot. |
| `?StickyTest=1` | Throw one sticky mine with lead at the first bot 4 s after start. |
| `?MOAB=sec` | Request a MOAB on the player `sec` seconds after start (waits while the player is dead). |
| `?AutoQuit=sec` | Quit the game after `sec` seconds. |

## Tools

| File | Purpose |
| --- | --- |
| `Tools/pd_smoke_test.sh` | Automated smoke test: runs one game session with bots, weapons test, sticky test, MOAB and auto-quit, then checks the log (21 checks, `RESULT: PASS/FAIL`). Usage: `bash Tools/pd_smoke_test.sh 45`. |
| `Tools/pd_battlemap.py` | Builds `PD_BattleMap` with the Unreal Python commandlet. |
| `Tools/pd_textures.py`, `pd_textures_import.py`, `Tools/tex_src/` | Generates and imports the material textures. |
| `Tools/pd_fx_textures.py`, `pd_fx_import.py`, `Tools/fx_src/` | Generates and imports FX textures. |
| `Tools/pd_audio.py`, `pd_audio_import.py`, `Tools/audio_src/` | Synthesizes the sound waves and imports them as assets. |

The Python scripts run in the editor commandlet:

```
UnrealEditor-Cmd.exe "<path>/Project Destruction.uproject" -run=pythonscript -script="<path>/script.py" -unattended -nosplash -nopause
```

## Project layout

```
Project Destruction.uproject     UE 5.5 project file (module ProjectDestruction, EnhancedInput + Python plugins)
Config/                          DefaultEngine.ini, DefaultGame.ini, DefaultInput.ini
Source/ProjectDestruction/
  PDGameMode.*                   Game mode: bot waves, kills, MOAB request/cooldown, test hooks, perf log
  PDPlayerController.*           HUD binding, input options (sensitivity, invert Y)
  Movement/                      APDCharacter, custom movement component, camera shake, input
  Weapons/                       Weapon component, catalog (17 weapons), types, first-person view models
  Combat/                        Health, equipment, throwables, bot AI controller, BT tasks, hit reaction
  FX/                            Bullet, muzzle/impact/explosion FX, shell casing pool, debris, destruction pump
  Air/                           MOAB bomber (PDAirSupport) and MOAB bomb (PDMOAB)
  UI/                            HUD widget (NativePaint)
  Audio/                         Audio manager component and cue enum
Content/PD/                      Maps, Blueprints, Input assets, AI assets, Materials, Textures, Audio, UI (uasset)
Tools/                           Asset generation scripts, smoke test, texture/audio/FX sources
knowledge.md                     Full development log: architecture, conventions, every change and test result
```

## Build and run

Requirements: Unreal Engine 5.5, Visual Studio 2022 (C++ workload) on Windows 64-bit.

Build the editor target:

```
"<UE>/Engine/Build/BatchFiles/Build.bat" ProjectDestructionEditor Win64 Development -project="<repo>/Project Destruction.uproject" -waitmutex
```

Open the project in the editor:

```
"<UE>/Engine/Binaries/Win64/UnrealEditor.exe" "<repo>/Project Destruction.uproject" -nosplash -noxgecontroller
```

`-noxgecontroller` makes shader compilation run locally if Incredibuild is installed.

Run the game straight from the built binaries in a window:

```
"<UE>/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "<repo>/Project Destruction.uproject" "/Game/PD/Maps/PD_BattleMap?Bots=4" -game -windowed -ResX=1280 -ResY=720 -nosplash -unattended '-LogCmds=LogPD Verbose' -abslog="<path>/pd.log"
```

Add `-ExecCmds="slomo 0.25"` to slow time down to watch explosions.

## Notes

- The game uses a greybox / simple-shape art style: meshes and materials are generated in C++ from engine basic shapes and project textures.
- Navigation uses a runtime dynamic navmesh; moving visual meshes call `SetCanEverAffectNavigation(false)` to keep pathfinding stable after destruction.
- `knowledge.md` is the single source of truth for decisions, API contracts and verification rounds.

## License

This project uses the MIT License. See the [LICENSE](LICENSE) file for details.
