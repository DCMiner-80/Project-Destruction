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
- **MOAB air support** (`B`): a bomber crosses the map and drops one bomb that destroys most of the city block, with a 30 s cooldown.
- **Match loop**: reach the kill target (20 kills by default) before the bots, see your time and stats on the end screen and restart with `R`. Best kills, best time and total kills are saved between sessions.
- **Vehicles**: drivable car, flyable plane and a tank with a cannon (`F` to enter), with health, engine sound, crash and run-over damage, and an explosion wreck when destroyed. Hit them with bullets, the tank cannon or your own blast. The tank cannon fires along the hull forward with a 0.9 s cooldown and 80 damage. The shot starts at torso height, so a flat shot hits bots on flat ground. While you drive the tank, move the mouse up or down to aim the cannon from -12° to +25°; the barrel follows the aim.
- **Budgeted destruction**: a blast queues all destructible actors in range and a pump destroys at most 16 per frame, so a MOAB never freezes the game.
- **Explosion FX**: layered fireballs, smoke, flash light, shockwave ring, camera shake, explosion sound and physical debris chunks (capped at 24 live chunks).
- **Small props** break after 8 bullet hits. Shell casings bounce off the ground and come from a pooled actor set.
- **Bots** (`APDBotAIController`): skull-cyborg enemies built in C++ from engine basic shapes (pale bone skull, glowing amber eyes in brass rings, a forehead gear, a dark metal cap, ribbed brass hoses down to the shoulders and dark shoulder armor; legs, arms and olive-yellow shoulder skin complete the body). Their head sways and their eyes pulse. Runtime-built behavior tree (strafe, fire burst, pause), four combat archetypes (Rifle, SMG, LMG, Sniper), aim spread, seek when no target, flee from short-fuse throwables and incoming MOABs, dodge sideways when hit. Dead bots respawn at the same spot after 8 s; each kill counts on the HUD and refills your ammo. Bots stop firing when the match ends.
- **HUD** (custom paint in C++): health bar, ammo, weapon name and slot number `[n/17]`, kills / target and match clock, hit markers, red arcs that point to the damage source, crosshair that opens with spread, death and match-end screens, pause menu, throwable and MOAB status.
- **Pause and settings menu** (`Esc`): resume, mouse sensitivity, invert Y, bot count (next match), difficulty (Easy / Normal / Hard), developer mode (Off / On), restart match, quit. Difficulty scales bot reaction time, spread, damage and burst pauses. Settings are saved.
- **Developer mode** (pause menu row `Developer Mode: Off/On`, saved under `[PD.Game] DeveloperMode`): while On the player starts with the M32 Grenade Launcher (it is equipped again each time the mode is turned on or the player respawns; you can still switch to the other weapons), has unlimited ammo (the magazine never goes down, reload is not needed, the HUD shows `/ INF` and `xINF` for equipment) and cannot die (all damage is ignored). The HUD shows `DEV MODE: UNLIMITED AMMO + NO DEATH` in amber. Toggle it off to return to normal play.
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
| Pause / settings menu | `Esc` (Up/Down select, Left/Right change, Enter confirm, Esc resume) |
| Restart after the end screen | `R` |
| Frag grenade (lethal) | `G` |
| Sticky mine (tactical) | `Q` |
| Next weapon | Mouse wheel up |
| Pick weapon slot | `1` `2` `3` `4` `5` `6` `7` `8` `9` `0` (slots 1 to 10) |
| MOAB air support | `B` (30 s cooldown) |
| Enter / exit a vehicle (car, plane, tank) | `F` near a vehicle |
| Drive a car or tank | `W`/`S` throttle and brake, `A`/`D` steer |
| Fire the tank cannon | Left mouse button (move the mouse up/down to aim the cannon, -12° to +25°) |
| Fly a plane | `W`/`S` throttle, `A`/`D` turn, `Space` up, `Ctrl` down (land to exit) |

Console commands (open the console with `~`): `PDSensitivity <0.1..5>` sets mouse sensitivity, `PDInvertY` toggles inverted look.
Both are saved in `GameUserSettings.ini` under `[PD.Input]`. Bot count, difficulty and developer mode are saved under `[PD.Game]`. The pause menu changes the same settings without the console.

## Bot archetypes

| Index | Name | Damage | Burst | Interval | Max range |
| --- | --- | --- | --- | --- | --- |
| 0 | Rifle | 8 | 3 | 0.22 s | 3200 cm |
| 1 | SMG | 5 | 4 | 0.12 s | 1900 cm |
| 2 | LMG | 6 | 5 | 0.16 s | 3600 cm |
| 3 | Sniper | 16 | 1 | 1.00 s | 6000 cm |

Aim spread is 0.6 degrees for the Sniper, 2.8 for Rifle, 3.6 for SMG and 3.2 for LMG. Bots wait about 1.1 s before their first shot, fire bursts with a 1.5 s ± 0.6 s pause, and at most 2 bots can shoot in the same 1.2 s. Default bot count is 4, respawn delay 8 s.

All bots share the skull-cyborg look (`Combat/PDBotAppearance.h/.cpp`, `PDBotSkull.h/.cpp`, `PDBotBody.h/.cpp`): a bone skull with glowing amber eyes in brass rings, a brass forehead gear, a dark metal cap with pipes, ribbed hoses to the shoulders and dark armor over olive-yellow shoulder skin. The four archetypes share the same body and differ in combat stats plus small accents: eye glow tint, eye ring size and jaw plate size (0 Rifle, 1 SMG, 2 LMG, 3 Sniper).

## Test hooks (map URL options)

Add these to the map URL, separated by `?`, for example
`/Game/PD/Maps/PD_BattleMap?Bots=4?WeaponsTest=1?AutoQuit=45`:

| Option | Effect |
| --- | --- |
| `?Bots=N` | Spawn `N` bots at the `Bot` PlayerStarts for this session only (0 = no bots). The saved menu value does not change. |
| `?WeaponsTest=1` | Fire every weapon slot once, 0.55 s per slot. |
| `?StickyTest=1` | Throw one sticky mine with lead at the first bot 4 s after start. |
| `?MOAB=sec` | Request a MOAB on the player `sec` seconds after start (waits while the player is dead). |
| `?AutoQuit=sec` | Quit the game after `sec` seconds. |
| `?Kills=N` | Kill target for this run (1 to 999, default 20). |
| `?Difficulty=0/1/2` | Bot difficulty for this run: 0 Easy, 1 Normal, 2 Hard. |
| `?KillTest=1` | Kill one bot for the player 2 s after start (ends a `?Kills=1` match). |
| `?VehicleTest=1` | Run the scripted car, plane and tank cannon self-test (flat shot at a standing dummy and a raised shot with up/down aim; logs `PDVehicle: SELFTEST PASS` or `FAIL: reason`). Run it without other player hooks. |
| `?DevMode=1` | Turn developer mode on for this run only (not saved to the settings file). |
| `?DevTest=1` | Run the developer mode self-test 2 s after start: enable (check that the M32 Grenade Launcher is equipped), take 500 damage, fire slot 0, check ammo, disable, take 10 damage (logs `PDDev: SELFTEST PASS` or `PDDev: SELFTEST FAIL: <detail>`). Run it without other player hooks. |
| `?BotShowcase=1` | Spawn a lineup of 4 showcase bots in front of the player and save two screenshots: `Saved/Screenshots/PDBotShowcase.png` (lineup) and `PDBotShowcaseClose.png` (close-up of the skull), then removes the showcase bots. Use with `?Bots=0`. |

## Tools

| File | Purpose |
| --- | --- |
| `Tools/pd_smoke_test.sh` | Automated smoke test: runs a main session (bots, weapons test, sticky test, MOAB), a short match run, a vehicle self-test run and a developer mode self-test run, then checks the logs (35 checks, `RESULT: PASS/FAIL`). Usage: `bash Tools/pd_smoke_test.sh 45`. |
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
  PDGameMode.*                   Game mode: bot waves, kills, MOAB request/cooldown, developer mode setting, test hooks (incl. ?DevTest, ?BotShowcase), perf log
  PDPlayerController.*           HUD binding, input options, pause and settings menu
  PDGameSave.*                   Save game: best kills, best time, total kills, matches played
  Vehicles/                      APDVehicle: car, plane, tank; health, engine sound, self-test
  Movement/                      APDCharacter, custom movement component, camera shake, input
  Weapons/                       Weapon component, catalog (17 weapons), types, first-person view models
  Combat/                        Health, equipment, throwables, bot AI controller, BT tasks, hit reaction, bot look (PDBotAppearance, PDBotSkull, PDBotBody)
  FX/                            Bullet, muzzle/impact/explosion FX, shell casing pool, debris, destruction pump
  Air/                           MOAB bomber (PDAirSupport) and MOAB bomb (PDMOAB)
  UI/                            HUD widget (NativePaint): match clock, end screen, pause overlay, damage arcs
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

- The game uses a greybox / simple-shape art style: meshes and materials are generated in C++ from engine basic shapes and project textures. The skull-cyborg bots are the most detailed model and are built from many basic-shape parts with per-bot dynamic materials.
- Navigation uses a runtime dynamic navmesh; moving visual meshes call `SetCanEverAffectNavigation(false)` to keep pathfinding stable after destruction.
- `knowledge.md` is the single source of truth for decisions, API contracts and verification rounds.

## License

This project uses the MIT License. See the [LICENSE](LICENSE) file for details.
