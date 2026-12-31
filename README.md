# Project Destruction

A fast first-person arena shooter built in **Unreal Engine 5.5** with **C++**.
You fight waves of AI bots in a city street map. The game has 17 weapons, throwables, air support (MOAB), physics debris, destructible props and a custom HUD.
All gameplay code is in C++ (`Source/ProjectDestruction`); Blueprints are thin wrappers that only hold assets and component setup.

![Unreal Engine 5.5](https://img.shields.io/badge/Unreal%20Engine-5.5-black) ![C++](https://img.shields.io/badge/C%2B%2B-20-blue) ![Platform](https://img.shields.io/badge/platform-Windows-lightgrey)

## Features

- **17 weapons** in one loadout, all firing travelling bullets with tracers, casings and recoil:
  M4A1, MP5, M870 Pump Shotgun, Mk14 Marksman Rifle, M9 Service Pistol, AKM, M16A4 Burst Rifle, Vector, P90, M249 LMG, AWM Sniper Rifle, AA-12 Auto Shotgun, Desert Eagle .50, .357 Revolver, Glock 18 Machine Pistol, plus the RPG-7 Rocket Launcher and M32 Grenade Launcher with explosive rounds.
- **Damage model**: body hit zones and range falloff. A hit on the top 24 % of the body capsule is a head hit (x2 damage), a hit on the bottom 38 % is a limb hit (x0.65), the rest is torso (x1). The zones come from the skeleton bone when there is one; for the shape-built bots and the player (no skeleton bones) the impact height on the capsule decides. Every weapon loses energy with distance: full damage up to its falloff start, then a linear drop to its minimum fraction at falloff end (shotguns 5 m to 32 m at 12 %, SMGs 12 m to 65 m at 35 %, pistols 10 m to 65 m at 40 %, magnums 18-20 m to 85-90 m at 50-55 %, rifles 30-40 m to 120-130 m at 55-60 %, Mk14 50 m to 150 m at 75 %, AWM 120 m to 250 m at 90 %). Bot bullets also fall off (15 m to 50 m at 55 %). Explosive rounds keep their radial falloff.
- **First-person view models** built in C++ for each weapon: distinct detailed silhouettes (37-52 basic-shape parts each, built only for the equipped weapon) with gloved hands and sleeves, plus hip and aim-down-sights fields of view, spread bloom, reload, weapon switching with wheel or number keys.
- **Movement**: sprint, slide, dive, prone, mantle and jump with a custom `UPDCharacterMovementComponent`.
- **Throwables**: frag grenade (`G`) and sticky mine (`Q`), with fuse, bounce, stick-on-hit and blast damage.
- **MOAB air support** (`B`): a bomber crosses the map and drops one bomb that destroys most of the city block, with a 30 s cooldown.
- **Start screen**: a map load with no URL options (or `?Start=1`) opens the start screen first: Play, Map, Game Mode, Settings, Quit. In a packaged Shipping build the engine always adds `Name=Player` to the fixed map URL, so the match starts directly and the start screen does not open. `Play` closes the screen and lets the match start; `Settings` opens the pause/settings menu; Map and Game Mode apply to the match that starts. A map change from the menu loads the selected map and starts playing at once. The start screen has a large title, a gold divider, a tagline, a version line and a dark backing with top and bottom gradient bands (text only, no title image).
- **Match loop**: reach the kill target (20 kills by default) before the bots, see your time and stats on the end screen and restart with `R`. Best kills, best time, best wave, best score and total kills are saved between sessions, in one slot per difficulty (Easy / Normal / Hard).
- **Hold Zone mode** (pause menu row `Game Mode` = Hold Zone, or `?Mode=2`): a zone (radius 4.2 m) sits on the map floor near the first bot start. Stand inside it to score 5 points per second; 150 points ends the match (30 s inside). The HUD shows `HOLD THE ZONE`, the distance to the zone, the score and a diamond marker on the zone; the end screen shows `ZONE HELD`, the zone score and kills.
- **Campaign mode** (pause menu row `Game Mode` = Campaign, or `?Mode=3`): one match runs 5 chained missions: eliminate 3 bots, destroy 6 props, hold the zone for 10 s, eliminate 5 bots, and defeat the boss. The HUD shows `MISSION n/5: <objective>` (on mission 3 it also shows the zone distance and the diamond zone marker, like Hold Zone) and the end screen shows `CAMPAIGN COMPLETE`. Progress is logged as `PDCampaign: ...`.
- **Weapons unlock with total kills**: M4A1, MP5 and M870 are free; each later weapon in the catalog order unlocks after 20 more total kills (Mk14 at 20 kills, then one weapon every 20 kills, M32 at 280). The pause menu row `Start Weapon` picks any unlocked weapon as the gun you spawn with (saved under `[PD.Game] StartWeapon`); the mouse wheel and slots `1`-`0` still switch guns. The stats page shows the unlocked count and the next unlock.
- **Survival mode** (pause menu row `Game Mode` = Survival, or `?Mode=1`): the HUD shows the wave number. When all bots are dead, the wave clears and the next wave starts 3 s later. Each wave adds one bot (up to 8), rotates the archetypes (more Rushers and Snipers mix in) and picks random bot starts the player cannot see. Your death ends the match; the end screen shows `SURVIVAL OVER`, wave, score, best wave and best score. Every 5th wave adds one boss bot (4x health, 1.25x body scale, LMG archetype); the HUD shows a `BOSS` health bar while it lives, the log shows `PDBoss: boss spawned wave=N` and `PDBoss: boss defeated`.
- **Health pickups**: every bot you kill drops a green health pickup where it fell (at most 6 on the ground, 25 s lifetime). Walk over it to heal 40 HP; it stays until you need it. Bot health also regenerates after 5 s without damage.
- **Destruction score**: each kill gives 100 points, each destroyed prop 10 and each destroyed vehicle 250. Destroying things within 3 s builds a combo (up to x10) that multiplies the prop and vehicle points. The score shows on the HUD and on the end screen; a `COMBO xN` label with a 3 s bar appears when the combo is x2 or more, and floating `+points` popups show at the hit location.
- **Vehicles**: drivable car, flyable plane and a tank with a cannon (`F` to enter), with health, engine sound, crash and run-over damage, and an explosion wreck when destroyed. Hit them with bullets, the tank cannon or your own blast. The tank cannon fires along the hull forward with a 0.9 s cooldown and 80 damage. The shot starts at torso height, so a flat shot hits bots on flat ground. While you drive the tank, move the mouse up or down to aim the cannon from -12° to +25°; the barrel follows the aim and the HUD shows a cannon reticle (circle, pitch tick, `CANNON %+d deg LMB FIRE`).
- **Vehicle blast and wreck**: explosive rounds, frag grenades, sticky mines, the MOAB and the tank cannon blast also hurt other vehicles in range (75% of the blast damage). A short hit marker shows on the HUD when a vehicle is hit. When a vehicle is destroyed, its driver takes 40 damage. Bots shoot at a driven vehicle and ignore the hidden driver character.
- **Budgeted destruction**: a blast queues all destructible actors in range and a pump destroys at most 16 per frame, so a MOAB never freezes the game.
- **Explosion FX**: layered fireballs, smoke, flash light, shockwave ring, camera shake, explosion sound and physical debris chunks (capped at 24 live chunks). When the MOAB bomb goes off, two GPU particle systems (Niagara) also play at the blast centre: a fire burst `NS_PD_MOABBurst` (orange/yellow fire puffs with smoke, scale = radius / 95, 23.7 for the MOAB) a lingering smoke cloud `NS_PD_MOABSmoke` (3 offset layers, scale = radius / 330, 6.8 for the MOAB) and a ground dust ring of 6 dust bursts around the blast.
- **Tone mapping and color grading**: `FPDPostProcess::ApplyToWorld` spawns one unbound `PostProcessVolume` at runtime on every map (priority 10, above the map volume, so it wins where both set a value). Tone mapping: filmic film curve (slope 0.88, toe 0.55, shoulder 0.26, black clip 0.00, white clip 0.04, tone curve amount 1.0, expand gamut 1.0). Color grading: white balance, global contrast / saturation / gain / offset, and separate shadows / midtones / highlights saturation, contrast and gain. Day maps get a warm grade (6700 K, gain 1.03 / 1.00 / 0.96, contrast 1.06, saturation 1.05); night maps get a cool grade (6350 K, gain 0.97 / 1.00 / 1.08, contrast 1.08, saturation 1.04, blue shadows and warm highlights). The map volumes keep bloom, AO, vignette, film grain, sharpen and exposure.
- **GPU hit particles**: every bullet hit plays GPU particle sparks (Niagara, `NS_PD_ImpactBurst`) and soft dust puffs (`NS_PD_ImpactSmoke`) at the impact point, thrown out along the surface normal; each hit spawns 1 spark burst (thin orange streak sprites, 20 cm) and 1 smaller dust burst (light grey puffs, 42 cm), placed 12 cm off the surface so the dust depth fade does not cut it at the wall. The surface picks the mix: vehicles count as metal (1.25x sparks, 0.7x dust, a very short warm flash light, and grazing hits throw the sparks along the surface in the reflected direction), small destructible props count as wood (0.3x sparks, 1.3x dust), everything else is concrete (1x / 1x). The size follows the weapon hit scale (tracer scale of the gun, 0.3-3x clamped, shotgun pellets 0.6x of it). At most 48 live GPU hit burst components run at once; extra hits skip particles but keep the decal, sound and mesh FX. A car crash adds 1 dust burst at the point of impact (bigger for faster crashes). Bullet tracers are additive cubes whose length follows the bullet speed (faster rounds draw a longer streak). All four particle systems are engine Niagara template copies under `Content/PD/FX` with every emitter set to GPU compute simulation, ribbon/trail emitters and the mesh arrow emitter switched off. The sprite materials (`M_PD_Particle_Fire_Burst`, `M_PD_Particle_Smoke_Burst`, `M_PD_Particle_Spark_Hit`, `M_PD_Particle_Dust_Hit`) use project particle textures with baked colour ramps (fire, smoke, spark), DepthFade soft particles on smoke and dust, and a World Position Offset `Grow` graph that enlarges the small template sprites (300-360 cm for the MOAB fire/smoke, 20 cm for hit sparks, 42 cm for hit dust). The smoke/dust texture is a light grey soft puff; dust brightness is 1.2 and smoke brightness 0.85, so both read on dark and night surfaces without glowing.
- **Small props** break after 8 bullet hits. Shell casings bounce off the ground and come from a pooled actor set.
- **Bots** (`APDBotAIController`): skull-cyborg enemies built in C++ from engine basic shapes (pale bone skull, glowing amber eyes in brass rings, a forehead gear, a dark metal cap, ribbed brass hoses down to the shoulders and dark shoulder armor; legs, arms and olive-yellow shoulder skin complete the body). Their head sways and their eyes pulse. Runtime-built behavior tree (strafe, fire burst, pause), five combat archetypes (Rifle, SMG, LMG, Sniper, Rusher), aim spread, seek when no target, flee from short-fuse throwables and incoming MOABs, dodge sideways when hit, take cover from the target and flank on their own side. Dead bots respawn after 8 s (not in Survival) at a random `Bot` start the player cannot see, with 0.5 s of spawn protection; each kill gives 100 score and refills your ammo. When a bot is hit, its body flashes white-hot for 0.26 s, flinches and keeps a glowing ember impact mark on the side that faces the shot (up to 10 marks per bot, then the oldest is reused); its parts also get darker as its health drops. Bots stop firing when the match ends. Squad updates: bots claim strafe points so they do not stack on the same spot, push together when the player is hurt (<= 40 % health) or reloading, retreat to hidden cover at <= 30 % health (shooters do not fire while retreating) and dodge sideways from the incoming shot line (`PD bots: ...` in the log).
- **HUD** (custom paint in C++): a procedural film grain overlay covers the whole screen under the HUD marks (a 256x256 tileable noise texture built at runtime in C++: two lattice-noise octaves plus white grain, 6% opacity, tiles move to a new random offset 12.5 times a second), health bar, ammo, weapon name and slot number `[n/17]`, kills / target (or wave in Survival), score, combo label with timer bar, match clock, floating score popups, hit markers (also for vehicles), red arcs that point to the damage source, crosshair that opens with spread, tank cannon reticle, control hint line for the first 12 s of a match (uses the current key bindings), death and match-end screens (time, kills, bests, score, wave, accuracy, damage dealt and taken, props and vehicles destroyed), pause menu with the controls and stats pages, throwable and MOAB status. The HUD also draws a top-right kill feed (last 4 kills, 4.5 s fade), the Campaign objective banner and the Survival boss health bar, plus a 20 s `TRAINING` checklist for new players that ticks off move, fire, reload, throw, call MOAB and enter a vehicle as they are done.
- **Pause and settings menu** (`Esc`): 18 rows, mouse, keyboard or gamepad (Up/Down select, Left/Right change, Enter/click confirm, Esc resume): Resume, Mouse Sensitivity, Invert Y, Field of View (70-120, step 5), Master Volume (0-100%, step 10%), Render Scale (50-100%, step 10%), FPS Limit (Off / 30 / 60 / 90 / 120 / 144 / 240), Game Mode (next match: Kill Target / Survival / Hold Zone / Campaign), Map (next match: Battle Street / Manhattan Night / Harbor Night), Bots (next match), Difficulty (Easy / Normal / Hard), Start Weapon (unlocked weapons only), Developer Mode (Off / On (player takes no damage)), Controls (key bindings page), Show Stats (per-difficulty best kills / best time / best wave / best score, totals, total score and damage taken, unlocked weapons), Reset Settings (returns all saved settings and key bindings to their defaults), Restart Match, Quit Game. Difficulty scales bot reaction time, spread, damage and burst pauses. Settings are saved.
- **Key bindings** (pause menu `Controls`): Up/Down select, Enter starts key capture, the next key you press is bound (Esc cancels), Esc on the page goes back to the menu. Rebindable: Enter / exit vehicle (F), MOAB (B), Frag grenade (G), Sticky mine (Q), Prone (Z), Dive (C), Slide (Ctrl), Reload (R). If another action already uses the new key, the two actions swap keys. Keys are saved under `[PD.Input]` (`Key_Vehicle`, `Key_MOAB`, `Key_Frag`, `Key_Sticky`, `Key_Prone`, `Key_Dive`, `Key_Slide`, `Key_Reload`).
- **Developer mode** (pause menu row `Developer Mode: Off/On`, saved under `[PD.Game] DeveloperMode`): while On the player starts with the M32 Grenade Launcher (it is equipped again each time the mode is turned on or the player respawns; you can still switch to the other weapons), has unlimited ammo (the magazine never goes down, reload is not needed, the HUD shows `/ INF` and `xINF` for equipment) and cannot die (all damage is ignored). The HUD shows `DEV MODE: UNLIMITED AMMO + NO DEATH` in amber. Toggle it off to return to normal play.
- **Audio**: 44.1 kHz sound waves for reload, slide, mantle, shell casing, footstep, land, headshot chime and explosions. Gunfire has its own layered gunshot wave per weapon class (synthesized blast, crack, low pressure boom, action clack and outdoor slap-back echoes): pistol (M9, Glock 18), magnum (Desert Eagle, .357 Revolver), SMG (MP5, Vector, P90), shotgun (M870 with pump action, AA-12), rifle (M4A1, AKM, M16A4, Mk14), LMG (M249), sniper (AWM with bolt action) and launcher (RPG-7, M32, no sharp crack, exhaust whoosh). Bots' shots also play the rifle gunshot in 3D with distance falloff. Every bullet that lands plays an impact sound in 3D through the shooter's audio manager: `ImpactWall` (sharp tick, grit and a short ricochet ping) on walls, props and vehicles, or `ImpactFlesh` (dull thump and smack) on a pawn. Every map plays a quiet looping `AmbientAir` procedural noise wave (soft wind, low rumble and a faint airy hiss, 2D at 22% volume); night maps (`PD_ManhattanNight`, `PD_HarborNight`) also play `AmbientNight` (low city hum, distant traffic and wind). Alert cues: a low-health beep (once a second under 35% health), wave start and wave clear tones in Survival, and a pickup blip when you take a health pickup. Dynamic music: a quiet calm loop plays on the start screen, a calm loop plays in quiet moments, a combat loop rises when a live bot is near or the player fires, deals or takes damage, and a short sting plays when a match ends; the pause menu keeps the current music (`PDAudio: music ...` in the log).
- **Maps**: `PD_BattleMap` (Battle Street: city street arena with destructible props, containers, vehicles, bots), `PD_ManhattanNight` (Manhattan Night: a tall avenue at night with lit tower windows, neon shop signs and blade signs, taxis, a neon billboard plaza, steam vents and street lamps), `PD_HarborNight` (Harbor Night: a waterfront promenade with a river, a bridge and skyline backdrop, brick warehouses, a dockside crane, containers and warm lamps) and `PD_FiringRange` (greybox test range). Pick the map for the next match in the pause menu row `Map (next match)` (saved under `[PD.Game] Map`); `Restart Match`, or `R` after the end screen, loads it. The tall tower bodies, ground, water and skyline in the night maps have the `PDEnduring` tag, so a MOAB does not erase them.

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
| Pause / settings menu | `Esc` (mouse click, or Up/Down select, Left/Right change, Enter confirm; Esc resume) |
| Restart after the end screen | `R` |
| Frag grenade (lethal) | `G` (rebindable) |
| Sticky mine (tactical) | `Q` (rebindable) |
| Next weapon | Mouse wheel up |
| Pick weapon slot | `1` `2` `3` `4` `5` `6` `7` `8` `9` `0` (slots 1 to 10) |
| MOAB air support | `B` (30 s cooldown, rebindable) |
| Enter / exit a vehicle (car, plane, tank) | `F` near a vehicle (rebindable) |
| Drive a car or tank | `W`/`S` throttle and brake, `A`/`D` steer |
| Fire the tank cannon | Left mouse button (move the mouse up/down to aim the cannon, -12° to +25°) |
| Fly a plane | `W`/`S` throttle, `A`/`D` turn, `Space` up, `Ctrl` down (land to exit) |

**Gamepad** (Xbox layout, works together with keyboard and mouse; no extra asset, the mapping context is built in C++ by `APDCharacter::AddGamepadMappingContext`): left stick move, right stick look, `RT` fire, `LT` aim, `A` jump, `B` slide, `X` reload, `Y` switch weapon, `RB` frag grenade, `LB` sticky mine, `L3` sprint, D-pad Right dive, Down prone, Left enter / exit vehicle, View (Back) MOAB. In the start screen and the pause menu the D-pad moves and changes values, `A` confirms and `B` goes back.

Console commands (open the console with `~`): `PDSensitivity <0.1..5>` sets mouse sensitivity, `PDInvertY` toggles inverted look, `PDFOV <70..120>` sets the field of view.
These are saved in `GameUserSettings.ini` under `[PD.Input]` (`MouseSensitivity`, `InvertLookY`, `FieldOfView`, `Volume`) together with the key bindings (`Key_Vehicle`, `Key_MOAB`, `Key_Frag`, `Key_Sticky`, `Key_Prone`, `Key_Dive`, `Key_Slide`, `Key_Reload`). Render scale and FPS limit are saved under `[PD.Video]` (`RenderScale`, `FPSLimit`; `FPSLimit=0` is Off). Bot count, difficulty, game mode, map, start weapon and developer mode are saved under `[PD.Game]` (`BotCount`, `Difficulty`, `GameMode`, `Map`, `StartWeapon`, `DeveloperMode`). `Reset Settings` in the pause menu returns all of them plus the input, video and key binding values to their defaults. Weapon unlocks come from the saved total kills. The pause menu changes the same settings without the console.

## Bot archetypes

| Index | Name | Damage | Burst | Interval | Max range |
| --- | --- | --- | --- | --- | --- |
| 0 | Rifle | 8 | 3 | 0.22 s | 3200 cm |
| 1 | SMG | 5 | 4 | 0.12 s | 1900 cm |
| 2 | LMG | 6 | 5 | 0.16 s | 3600 cm |
| 3 | Sniper | 16 | 1 | 1.00 s | 6000 cm |
| 4 | Rusher (melee) | 12 per hit | 1 hit | 0.80 s | 200 cm |

The bot count picks archetypes in order (bot 1 = index 0, bot 5 = index 4, bot 6 = index 0 again). Aim spread is 0.6 degrees for the Sniper, 2.8 for Rifle, 3.6 for SMG and 3.2 for LMG. Bots wait about 1.1 s before their first shot, fire bursts with a 1.5 s ± 0.6 s pause, and at most 2 bots can shoot in the same 1.2 s. Default bot count is 4, respawn delay 8 s.

The Rusher runs at 440 cm/s straight for the player (nav path when a wall blocks it), never fires, hits for 12 damage at up to 200 cm (x2 to a vehicle) and scales with difficulty like the other bots. Shooting bots pick strafe points on their own flank side and prefer points without line of sight from the target (cover).

All bots share the skull-cyborg look (`Combat/PDBotAppearance.h/.cpp`, `PDBotSkull.h/.cpp`, `PDBotBody.h/.cpp`): a bone skull with glowing amber eyes in brass rings, a brass forehead gear, a dark metal cap with pipes, ribbed hoses to the shoulders and dark armor over olive-yellow shoulder skin. The four archetypes share the same body and differ in combat stats plus small accents: eye glow tint, eye ring size and jaw plate size (0 Rifle, 1 SMG, 2 LMG, 3 Sniper, 4 Rusher). When a bot takes damage it flashes white-hot for 0.26 s, flinches back, gets darker as its health drops and keeps glowing ember impact marks on the body where shots landed (up to 10 per bot, placed on the side that faces the shooter).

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
| `?Mode=0/1/2/3` | Game mode for this run: 0 Kill Target, 1 Survival, 2 Hold Zone, 3 Campaign (does not change the saved value). |
| `?Start=1` | Open the start screen on this map load (normally it opens only when the map URL has no options; any option suppresses it, and map changes from the menu pass `Start=0`). A packaged Shipping build ignores map URL options, so this hook works only in the editor and in a Development package. |
| `?RestartTest=1` | Call `RestartMatch` 2 s after start and log `PDGameMode: RestartTest ok bots=N` (or `FAIL`): checks that a restart keeps the saved bot count and does not use `?Bots=`. |
| `?Difficulty=0/1/2` | Bot difficulty for this run: 0 Easy, 1 Normal, 2 Hard. |
| `?KillTest=1` | Kill one bot for the player 2 s after start (ends a `?Kills=1` match). |
| `?VehicleTest=1` | Run the scripted car, plane and tank cannon self-test (drive, a melee Rusher bot and a Rifle bot spawned beside the car must hurt it while the player drives it, plane take-off/land/exit height above ground, flat shot at a standing dummy, raised shot with up/down aim, blast damage to the test car parked beside the dummy; logs `PDVehicle: SELFTEST PASS` or `FAIL: reason`). Also saves two HUD screenshots: `Saved/Screenshots/PDVehicleTank.png` (tank cannon reticle) and `PDVehicleBlast.png` (vehicle hit marker). Run it without other player hooks. |
| `?ReviewTest=1` | Check the review fixes: (1) Restart from the pause menu (with the stats page open) closes the menu, the stats page, the mouse cursor and the pause; (2) one blast destroys a vehicle, gives 250 score once and adds 1 to vehicles destroyed, and a second blast on the wreck gives nothing; (3) key rebinding Reload R -> T -> R; (4) the controls page opens, saves `Saved/Screenshots/PDUIControls.png` and closes. Logs `PDReview: SELFTEST PASS` or `PDReview: SELFTEST FAIL: menu=.. score=.. rebind=.. controls=..`, then `PDReview: test done`. Use with `?Mode=0`. |
| `?UITest=1` | Walk through the UI and save screenshots with the HUD: `Saved/Screenshots/PDUIHud.png` (HUD), `PDUIMenu.png` (pause menu), `PDUIStats.png` (stats page), then closes the menu, ends the match and saves `PDUIEnd.png` (end screen). Logs `PDUITest: done.`. Use with `?Mode=1` for the Survival end screen; with `?KillTest=1` the score includes the test kill. |
| `?DevMode=1` | Turn developer mode on for this run only (not saved to the settings file). |
| `?DevTest=1` | Run the developer mode self-test 2 s after start: enable (check that the M32 Grenade Launcher is equipped), take 500 damage, fire slot 0, check ammo, disable, take 10 damage (logs `PDDev: SELFTEST PASS` or `PDDev: SELFTEST FAIL: <detail>`). Run it without other player hooks. |
| `?BotShowcase=1` | Spawn a lineup of 4 showcase bots in front of the player, save two screenshots: `Saved/Screenshots/PDBotShowcase.png` (lineup) and `PDBotShowcaseClose.png` (close-up of the skull), then hit bot 0 three times for 25 damage (health 100 -> 25), save `PDBotDamage.png` (hit flash, scorch and impact marks) and remove the showcase bots. Logs `PDBotAppearance: hit visual on ...` and `PDBotShowcase: damage screenshot requested ...`. Use with `?Bots=0`. |
| `?MapTest=1` | Select Manhattan Night in the pause menu Map row 2.5 s after start and restart through the menu restart path. Logs `PDMapTest: map selection 1 (Manhattan Night), restart requested.` and `PDMatch: loading map PD_ManhattanNight (was ...)`. The new map loads with `?AutoQuit=6`. |

## Tools

| File | Purpose |
| --- | --- |
| `Tools/pd_smoke_test.sh` | Automated smoke test: runs a main session (bots, weapons test, sticky test, MOAB), a match run, a vehicle self-test run, a developer mode self-test run, a showcase bot run (lineup, close-up, damage visual), a survival run (wave 2 must have 2 bots), a RestartTest run, a Rusher melee run, a UI test run, a review self-test run, a map switch run (loads `PD_ManhattanNight`), a start screen run (`?Start=1`) and a Hold Zone run (`?Mode=2`), then checks the logs (95 checks, including hit zones/falloff, per-class gunshots, the 21-entry sound cue table, the chosen start weapon, the ambient noise wave on every map, the procedural screen grain, the GPU particle systems on MOAB (fire and smoke) and bullet hits (sparks and dust), the tone mapping and day / night color grade, the night ambient wave, the start screen and the Hold Zone picking; `RESULT: PASS/FAIL`). Usage: `bash Tools/pd_smoke_test.sh 45`. |
| `Tools/pd_battlemap.py` | Builds `PD_BattleMap` with the Unreal Python commandlet. |
| `Tools/pd_nightmaps.py` | Builds `PD_ManhattanNight` and `PD_HarborNight` with the Unreal Python commandlet; also creates the night materials `M_N_*` (flat colors) and `M_NE_*` (emissive windows, neon, lamps). |
| `Tools/pd_textures.py`, `pd_textures_import.py`, `Tools/tex_src/` | Generates and imports the material textures. |
| `Tools/pd_fx_textures.py`, `pd_fx_import.py`, `Tools/fx_src/` | Generates and imports FX textures (decals, `T_FX_ParticleFire/Smoke/Spark`) and builds the FX and Niagara particle materials (`M_PD_Particle_Fire_Burst`, `M_PD_Particle_Smoke_Burst`, `M_PD_Particle_Spark_Hit`, `M_PD_Particle_Dust_Hit`, with `UPDFXEditorLibrary::SetParticleMaterialGrow` for the sprite size). |
| `Tools/pd_fx_particles.py` | Copies the engine Niagara templates into `Content/PD/FX` (`NS_PD_MOABBurst`, `NS_PD_MOABSmoke`, `NS_PD_ImpactBurst`, `NS_PD_ImpactSmoke`), switches every emitter to GPU compute simulation with `UPDFXEditorLibrary::SetNiagaraSystemGpuSim`, disables ribbon/trail/mesh emitters with `SetNiagaraEmitterEnabled` and assigns the particle materials with `SetNiagaraSystemSpriteMaterial`. |
| `Tools/pd_audio.py`, `pd_audio_import.py`, `Tools/audio_src/` | Synthesizes the sound waves (including the `AmbientAir` and `AmbientNight` loops and the stereo `MusicCalm`, `MusicCombat`, `MusicSting` tracks) and imports them as assets. |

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
  Combat/                        Health, health pickup, equipment, throwables, bot AI controller, BT tasks, hit reaction, bot look (PDBotAppearance, PDBotSkull, PDBotBody)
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

Package a standalone Windows build (Shipping):

```
"<UE>/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun -project="<repo>/Project Destruction.uproject" -noP4 -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -archive -archivedirectory="<repo>/Packaged" -AdditionalCookerOptions="-noxgecontroller" -utf8output -unattended -nocompileeditor
```

- `-AdditionalCookerOptions="-noxgecontroller"` makes shader compilation run locally if Incredibuild is installed. Without it the cook can wait forever for XGE shader workers.
- `Config/DefaultGame.ini` has `[/Script/UnrealEd.ProjectPackagingSettings]` with `+DirectoriesToAlwaysCook=(Path="/Game/PD")` and the 4 maps in `+MapsToCook`. C++ loads many assets by path at run time (audio waves, materials, FX, AI blackboard), so the cook must include all project content.
- Output: `Packaged/Windows/ProjectDestruction.exe` (launcher) and `Packaged/Windows/Project Destruction/` (game files, about 576 MB). Start the launcher to play. `Packaged/` is in `.gitignore`.
- A Shipping build ignores command-line map URL options (the engine drops them). It loads the default map with `Name=Player`, so the match starts directly. Test hooks such as `?Bots=4`, `?AutoQuit=14` and `?UITest=1` work only in the editor or in a Development package: use `-clientconfig=Development` and `-archivedirectory="<repo>/Saved/DevBuild"`. In a packaged game, screenshots from `?UITest=1` go to `Saved/Screenshots` next to the game files.

## Notes

- The game uses a greybox / simple-shape art style: meshes and materials are generated in C++ from engine basic shapes and project textures. The skull-cyborg bots are the most detailed model and are built from many basic-shape parts with per-bot dynamic materials.
- Navigation uses a runtime dynamic navmesh; moving visual meshes call `SetCanEverAffectNavigation(false)` to keep pathfinding stable after destruction.
- Rendering uses FXAA (`[/Script/Engine.RendererSettings] r.AntiAliasingMethod=1` in `Config/DefaultEngine.ini`). The default TSR anti-aliasing was the main frame cost: measured on the test PC at 1280x720 offscreen with 4 bots, 36 fps with TSR and 86-98 fps with FXAA; 640x360 gave 90 fps, so the game is pixel-bound, not bot-bound.
- `knowledge.md` is the single source of truth for decisions, API contracts and verification rounds.

## License

This project uses the MIT License. See the [LICENSE](LICENSE) file for details.
