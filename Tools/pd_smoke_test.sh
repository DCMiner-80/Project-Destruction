#!/usr/bin/env bash
# PD smoke test: runs an automated game session on PD_BattleMap and checks the log for key events,
# then a short match session (kill target 1, test kill at 2 s), a vehicle self-test session, a developer
# mode self-test session, a showcase bot session, a survival mode session, a RestartTest session, a
# melee Rusher session, a UI test session (HUD, pause menu, stats page and end screen screenshots) and a
# map switch session (the Map row loads PD_ManhattanNight), a start screen session (?Start=1) and a
# Hold Zone session (?Mode=2).
# 91 checks in total (34 main, 3 match, 9 vehicle, 5 dev, 6 showcase, 5 survival, 3 restart, 3 melee, 5 ui, 5 review, 8 map, 2 start, 3 zone).
# Main run hooks: ?Bots=4 ?WeaponsTest=1 ?StickyTest=1 ?MOAB=8 ?AutoQuit=<sec>.
# Match run hooks: ?Bots=4 ?Kills=1 ?KillTest=1 ?AutoQuit=10.
# Vehicle run hooks: ?Bots=4 ?VehicleTest=1 ?AutoQuit=14 (the self-test needs the player pawn, so it runs alone; includes a flat tank cannon shot at a standing dummy and a raised shot with up/down aim).
# Dev run hooks: ?Bots=2 ?DevTest=1 ?AutoQuit=16 (enables developer mode, checks the M32 Grenade Launcher is equipped, tests damage immunity and infinite ammo, then disables it).
# Showcase run hooks: ?Bots=0 ?BotShowcase=1 ?AutoQuit=12 (spawns 4 showcase bots, saves two screenshots, damages bot 0 three times to check the hit visual and saves PDBotDamage.png, removes them).
# Survival run hooks: ?Bots=1 ?Mode=1 ?KillTest=1 ?AutoQuit=14 (kill 1 bot at 2 s, wave 1 clears, wave 2 starts after the 3 s break).
# Restart run hooks: ?Bots=0 ?RestartTest=1 ?AutoQuit=8 (RestartMatch at 2 s must use the saved bot count, not ?Bots=0).
# Melee run hooks: ?Bots=5 ?AutoQuit=18 (archetype 4 = Rusher: bot 4 reaches the idle player and lands a melee hit).
# UI run hooks: ?Bots=1 ?Mode=1 ?KillTest=1 ?UITest=1 ?AutoQuit=16 (saves Saved/Screenshots/PDUIHud.png, PDUIMenu.png, PDUIStats.png and PDUIEnd.png, then ends the survival match).
# Review run hooks: ?Bots=2 ?Mode=0 ?ReviewTest=1 ?AutoQuit=10 (Restart from the pause menu closes menu, stats page, cursor and pause; one blast destroys a vehicle and scores 250 once; Reload R -> T -> R; controls page opens and closes; logs PDReview: SELFTEST PASS/FAIL).
# Map run hooks: /Game/PD/Maps/PD_BattleMap?Bots=0?MapTest=1?AutoQuit=15 (selects Manhattan Night in the Map row at 2.5 s and restarts; the new map loads with ?AutoQuit=6).
# Start screen run hooks: /Game/PD/Maps/PD_BattleMap?Start=1 (the map load opens the start screen and pauses; the script stops the game after 8 s).
# Hold Zone run hooks: /Game/PD/Maps/PD_BattleMap?Bots=1?Mode=2?AutoQuit=8 (Hold Zone mode picks the zone center on the map).
# Usage: Tools/pd_smoke_test.sh [seconds]   (default 45)
# Exit code 0 = all checks passed, 1 = at least one check failed.
set -u

UE="${UE_EDITOR:-/c/Users/Dcimi/Epic Games/UE_5.5/Engine/Binaries/Win64/UnrealEditor-Cmd.exe}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJ="$(cygpath -m "$SCRIPT_DIR/../Project Destruction.uproject")"
DUR="${1:-45}"
LOG="$(cygpath -u "$TEMP")/pd_smoke.log"
rm -f "$LOG"

MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=4?WeaponsTest=1?StickyTest=1?MOAB=8?AutoQuit=$DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$LOG")" >/dev/null 2>&1 &
GPID=$!

waited=0
while kill -0 "$GPID" 2>/dev/null && [ "$waited" -lt $((DUR + 60)) ]; do sleep 1; waited=$((waited + 1)); done
if kill -0 "$GPID" 2>/dev/null; then kill -9 "$GPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; fi

TOTAL=0
PASSED=0
FAIL=0
check() {
  local name="$1" pattern="$2" log="${3:-$LOG}"
  TOTAL=$((TOTAL + 1))
  if grep -Eq "$pattern" "$log"; then echo "PASS  $name"; PASSED=$((PASSED + 1)); else echo "FAIL  $name"; FAIL=1; fi
}
check_not() {
  local name="$1" pattern="$2" log="${3:-$LOG}"
  TOTAL=$((TOTAL + 1))
  if grep -Eq "$pattern" "$log"; then echo "FAIL  $name"; FAIL=1; else echo "PASS  $name"; PASSED=$((PASSED + 1)); fi
}

echo "Log: $LOG ($(wc -l < "$LOG" 2>/dev/null || echo 0) lines, ran ${waited}s)"
check     "HUD painting"            "PDHUDWidget native paint active"
check     "procedural screen grain" "PDHUDWidget: procedural grain texture built 256x256"
check     "ambient noise on all maps" "PDGameMode: ambient noise started on PD_BattleMap"
check     "tone mapping and grade"   "PDPostProcess: tone mapping and color grade applied on PD_BattleMap \\(grade=day"
check     "weapons test all 17"     "PDGameMode: WeaponsTest done, fired all 17 slots"
check     "weapon 17/17 equipped"   "PDWeapon equipped .* \[17/17\]"
check     "bullets hit"             "PDBullet: hit "
check     "hit zones and falloff"   "PDBullet: hit .* zone=(head|torso|limb|none) falloff=[0-9.]+ dmg="
check     "gunshots per sound class" "PDAudio: gunfire class=[0-7] firstPerson=[01]"
check     "sound cue table loaded"  "PDAudio: default cue table entries=21"
check     "start weapon unlocked"   "PDGameMode: start weapon slot=[0-9]+ \\(([3-9]|1[0-7])/17 unlocked\\)"
check     "impact particles on GPU"  "PDFX: impact particles emitter 0 sim=GPU"
check     "impact particles spawned"  "PDFX: impact GPU particles spawned"
check     "impact dust on GPU"        "PDFX: impact dust particles emitter 1 sim=GPU"
check     "impact dust spawned"       "PDFX: impact dust GPU particles spawned"
check     "MOAB particles on GPU"     "PDFX: MOAB particles emitter 0 sim=GPU"
check     "MOAB particles spawned"    "PDFX: MOAB GPU particles spawned"
check     "MOAB smoke on GPU"         "PDFX: MOAB smoke particles emitter 1 sim=GPU"
check     "MOAB smoke spawned"        "PDFX: MOAB smoke GPU particles spawned"
check     "explosive bullet"        "PDBullet: explosive hit"
check     "bots seek player"        "PDBotAIController: .* seeking player"
check     "bots fire"               "BTTask_PDFireAtTarget: .* fired a bullet"
check     "bot archetypes"          "PDBotAIController: .* archetype [0-3]"
check     "bot appearance built"    "PDBotAppearance: attached [0-9]+ parts"
check     "player kill counted"     "PDGameMode: player kill #1"
check     "ammo refilled"           "PDWeapon: ammo refilled"
check     "health pickup spawned"   "PDGameMode: health pickup spawned"
check     "bot wave respawn"        "PDGameMode: bot respawned at slot"
check     "sticky mine spawned"     "PDGameMode: StickyTest spawned sticky"
check     "sticky mine stuck"       "PDThrowable: sticky mine stuck to"
check     "sticky mine exploded"    "PDThrowable: sticky_mine exploded"
check     "MOAB released"           "PDMOAB: released at "
check     "MOAB exploded"           "PDMOAB: .*exploded"
check     "destruction pump"        "PDDestructionPump: queue empty"
check     "explosion debris"        "PDFX: debris spawned="
check     "perf report"             "PDPerf: window="
check     "auto quit"               "PDGameMode: AutoQuit timer fired"
check_not "no engine errors"        "Error: "

# Second short run: the match ends when the kill target is reached (Kills=1, KillTest kills one bot at 2 s).
MATCH_DUR=10
MLOG="$(cygpath -u "$TEMP")/pd_smoke_match.log"
rm -f "$MLOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=4?Kills=1?KillTest=1?AutoQuit=$MATCH_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$MLOG")" >/dev/null 2>&1 &
MPID=$!
mwaited=0
while kill -0 "$MPID" 2>/dev/null && [ "$mwaited" -lt $((MATCH_DUR + 60)) ]; do sleep 1; mwaited=$((mwaited + 1)); done
mkilled=0
if kill -0 "$MPID" 2>/dev/null; then kill -9 "$MPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; mkilled=1; fi

echo "Match log: $MLOG ($(wc -l < "$MLOG" 2>/dev/null || echo 0) lines, ran ${mwaited}s)"
check     "match ended"             "PDGameMode: match ended" "$MLOG"
TOTAL=$((TOTAL + 1))
if [ "$mkilled" -eq 0 ] && grep -Eq "PDGameMode: AutoQuit timer fired" "$MLOG"; then
  echo "PASS  match run exits by AutoQuit"; PASSED=$((PASSED + 1))
else
  echo "FAIL  match run exits by AutoQuit"; FAIL=1
fi
check_not "match run no errors"     "Error: " "$MLOG"

# Third short run: scripted vehicle self-test (enter/drive/exit car, enter/climb/refuse high exit/land/exit plane, enter tank and hit a dummy with the cannon).
# It runs alone because it moves the player in and out of vehicles.
VEH_DUR=14
VLOG="$(cygpath -u "$TEMP")/pd_smoke_vehicle.log"
rm -f "$VLOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=4?VehicleTest=1?AutoQuit=$VEH_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$VLOG")" >/dev/null 2>&1 &
VPID=$!
vwaited=0
while kill -0 "$VPID" 2>/dev/null && [ "$vwaited" -lt $((VEH_DUR + 60)) ]; do sleep 1; vwaited=$((vwaited + 1)); done
vkilled=0
if kill -0 "$VPID" 2>/dev/null; then kill -9 "$VPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; vkilled=1; fi

echo "Vehicle log: $VLOG ($(wc -l < "$VLOG" 2>/dev/null || echo 0) lines, ran ${vwaited}s)"
TOTAL=$((TOTAL + 1))
if grep -Eq "PDVehicle: SELFTEST PASS" "$VLOG" && ! grep -Eq "PDVehicle: SELFTEST FAIL" "$VLOG"; then
  echo "PASS  vehicle self-test"; PASSED=$((PASSED + 1))
else
  echo "FAIL  vehicle self-test"; FAIL=1
fi
check     "melee bot hurts driven car"   "PDVehicle: self-test melee bot hurt the driven car" "$VLOG"
check     "shooter bot hurts driven car" "PDVehicle: self-test shooter bot hurt the driven car" "$VLOG"
check     "car exit height ok"      "PDVehicle: self-test car exit height ok" "$VLOG"
check     "tank cannon flat hit"    "PDVehicle: self-test tank cannon hit " "$VLOG"
check     "tank cannon aim hit"     "PDVehicle: self-test tank cannon aim hit " "$VLOG"
check     "tank blast hurts car"    "PDVehicle: self-test tank blast hurt the car" "$VLOG"
TOTAL=$((TOTAL + 1))
if [ "$vkilled" -eq 0 ] && grep -Eq "PDGameMode: AutoQuit timer fired" "$VLOG"; then
  echo "PASS  vehicle run exits by AutoQuit"; PASSED=$((PASSED + 1))
else
  echo "FAIL  vehicle run exits by AutoQuit"; FAIL=1
fi
check_not "vehicle run no errors"   "Error: " "$VLOG"

# Fourth short run: developer mode self-test (unlimited ammo, no death; enables at 2 s, disables after checks).
# It runs alone so the damage and ammo checks act on the player pawn only.
DEV_DUR=16
DLOG="$(cygpath -u "$TEMP")/pd_smoke_dev.log"
rm -f "$DLOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=2?DevTest=1?AutoQuit=$DEV_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$DLOG")" >/dev/null 2>&1 &
DPID=$!
dwaited=0
while kill -0 "$DPID" 2>/dev/null && [ "$dwaited" -lt $((DEV_DUR + 60)) ]; do sleep 1; dwaited=$((dwaited + 1)); done
dkilled=0
if kill -0 "$DPID" 2>/dev/null; then kill -9 "$DPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; dkilled=1; fi

echo "Dev log: $DLOG ($(wc -l < "$DLOG" 2>/dev/null || echo 0) lines, ran ${dwaited}s)"
TOTAL=$((TOTAL + 1))
if grep -Eq "PDDev: SELFTEST PASS" "$DLOG" && ! grep -Eq "PDDev: SELFTEST FAIL" "$DLOG"; then
  echo "PASS  dev selftest pass"; PASSED=$((PASSED + 1))
else
  echo "FAIL  dev selftest pass"; FAIL=1
fi
check     "developer mode on"      "PDGameMode: developer mode=1" "$DLOG"
check     "dev starts with grenade launcher" "PDDev: equipped M32 Grenade Launcher" "$DLOG"
TOTAL=$((TOTAL + 1))
if [ "$dkilled" -eq 0 ] && grep -Eq "PDGameMode: AutoQuit timer fired" "$DLOG"; then
  echo "PASS  dev run exits by AutoQuit"; PASSED=$((PASSED + 1))
else
  echo "FAIL  dev run exits by AutoQuit"; FAIL=1
fi
check_not "dev run no errors"       "Error: " "$DLOG"

# Fifth short run: showcase bots (spawn 4, two screenshots, remove them 0.6 s after the close-up).
SHOW_DUR=12
SLOG="$(cygpath -u "$TEMP")/pd_smoke_showcase.log"
rm -f "$SLOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=0?BotShowcase=1?AutoQuit=$SHOW_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$SLOG")" >/dev/null 2>&1 &
SPID=$!
swaited=0
while kill -0 "$SPID" 2>/dev/null && [ "$swaited" -lt $((SHOW_DUR + 60)) ]; do sleep 1; swaited=$((swaited + 1)); done
skilled=0
if kill -0 "$SPID" 2>/dev/null; then kill -9 "$SPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; skilled=1; fi

echo "Showcase log: $SLOG ($(wc -l < "$SLOG" 2>/dev/null || echo 0) lines, ran ${swaited}s)"
check     "showcase bots spawned"  "PDBotShowcase: spawned [1-9]" "$SLOG"
check     "bot hit visual"         "PDBotAppearance: hit visual on " "$SLOG"
check     "bot damage screenshot"  "PDBotShowcase: damage screenshot requested" "$SLOG"
check     "showcase bots removed"  "PDBotShowcase: showcase bots removed" "$SLOG"
TOTAL=$((TOTAL + 1))
if [ "$skilled" -eq 0 ] && grep -Eq "PDGameMode: AutoQuit timer fired" "$SLOG"; then
  echo "PASS  showcase run exits by AutoQuit"; PASSED=$((PASSED + 1))
else
  echo "FAIL  showcase run exits by AutoQuit"; FAIL=1
fi
check_not "showcase run no errors"  "Error: " "$SLOG"

# Sixth short run: survival mode (1 bot, KillTest kills it at 2 s, wave 2 starts after the 3 s break).
SURV_DUR=14
SURLOG="$(cygpath -u "$TEMP")/pd_smoke_survival.log"
rm -f "$SURLOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=1?Mode=1?KillTest=1?AutoQuit=$SURV_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$SURLOG")" >/dev/null 2>&1 &
SUPID=$!
suwaited=0
while kill -0 "$SUPID" 2>/dev/null && [ "$suwaited" -lt $((SURV_DUR + 60)) ]; do sleep 1; suwaited=$((suwaited + 1)); done
sukilled=0
if kill -0 "$SUPID" 2>/dev/null; then kill -9 "$SUPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; sukilled=1; fi

echo "Survival log: $SURLOG ($(wc -l < "$SURLOG" 2>/dev/null || echo 0) lines, ran ${suwaited}s)"
check     "survival wave cleared" "PDGameMode: survival wave 1 cleared" "$SURLOG"
check     "survival wave 2 started" "PDGameMode: survival wave 2 started" "$SURLOG"
check     "survival wave 2 scales to 2 bots" "PDGameMode: survival wave 2 started \(2 bots\)" "$SURLOG"
TOTAL=$((TOTAL + 1))
if [ "$sukilled" -eq 0 ] && grep -Eq "PDGameMode: AutoQuit timer fired" "$SURLOG"; then
  echo "PASS  survival run exits by AutoQuit"; PASSED=$((PASSED + 1))
else
  echo "FAIL  survival run exits by AutoQuit"; FAIL=1
fi
check_not "survival run no errors"  "Error: " "$SURLOG"

# Seventh short run: RestartTest checks that RestartMatch uses the saved bot count, not ?Bots=0.
RESTART_DUR=8
RLOG="$(cygpath -u "$TEMP")/pd_smoke_restart.log"
rm -f "$RLOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=0?RestartTest=1?AutoQuit=$RESTART_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$RLOG")" >/dev/null 2>&1 &
RPID=$!
rwaited=0
while kill -0 "$RPID" 2>/dev/null && [ "$rwaited" -lt $((RESTART_DUR + 60)) ]; do sleep 1; rwaited=$((rwaited + 1)); done
rkilled=0
if kill -0 "$RPID" 2>/dev/null; then kill -9 "$RPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; rkilled=1; fi

echo "Restart log: $RLOG ($(wc -l < "$RLOG" 2>/dev/null || echo 0) lines, ran ${rwaited}s)"
check     "restart uses saved bot count" "PDGameMode: RestartTest ok" "$RLOG"
TOTAL=$((TOTAL + 1))
if [ "$rkilled" -eq 0 ] && grep -Eq "PDGameMode: AutoQuit timer fired" "$RLOG"; then
  echo "PASS  restart run exits by AutoQuit"; PASSED=$((PASSED + 1))
else
  echo "FAIL  restart run exits by AutoQuit"; FAIL=1
fi
check_not "restart run no errors"  "Error: " "$RLOG"

# Eighth short run: melee Rusher (6 bots would include one, 5 bots: archetype 4 falls on bot 4).
MELEE_DUR=18
MELEELOG="$(cygpath -u "$TEMP")/pd_smoke_melee.log"
rm -f "$MELEELOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=5?AutoQuit=$MELEE_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$MELEELOG")" >/dev/null 2>&1 &
MPID=$!
mwaited=0
while kill -0 "$MPID" 2>/dev/null && [ "$mwaited" -lt $((MELEE_DUR + 60)) ]; do sleep 1; mwaited=$((mwaited + 1)); done
mkilled=0
if kill -0 "$MPID" 2>/dev/null; then kill -9 "$MPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; mkilled=1; fi

echo "Melee log: $MELEELOG ($(wc -l < "$MELEELOG" 2>/dev/null || echo 0) lines, ran ${mwaited}s)"
check     "rusher melee hit"      "PDBotAIController_4 melee hit on" "$MELEELOG"
TOTAL=$((TOTAL + 1))
if [ "$mkilled" -eq 0 ] && grep -Eq "PDGameMode: AutoQuit timer fired" "$MELEELOG"; then
  echo "PASS  melee run exits by AutoQuit"; PASSED=$((PASSED + 1))
else
  echo "FAIL  melee run exits by AutoQuit"; FAIL=1
fi
check_not "melee run no errors"    "Error: " "$MELEELOG"

# Ninth short run: UI test (HUD, pause menu, stats page and survival end screen screenshots, then EndMatch).
UI_DUR=16
UILOG="$(cygpath -u "$TEMP")/pd_smoke_ui.log"
rm -f "$UILOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=1?Mode=1?KillTest=1?UITest=1?AutoQuit=$UI_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$UILOG")" >/dev/null 2>&1 &
UPID=$!
uwaited=0
while kill -0 "$UPID" 2>/dev/null && [ "$uwaited" -lt $((UI_DUR + 60)) ]; do sleep 1; uwaited=$((uwaited + 1)); done
ukilled=0
if kill -0 "$UPID" 2>/dev/null; then kill -9 "$UPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; ukilled=1; fi

echo "UI log: $UILOG ($(wc -l < "$UILOG" 2>/dev/null || echo 0) lines, ran ${uwaited}s)"
check     "ui stats page open"    "PDUITest: stats page open" "$UILOG"
check     "ui test done"          "PDUITest: done" "$UILOG"
check     "survival end screen"   "PDGameMode: match ended mode=survival" "$UILOG"
TOTAL=$((TOTAL + 1))
if [ "$ukilled" -eq 0 ] && grep -Eq "PDGameMode: AutoQuit timer fired" "$UILOG"; then
  echo "PASS  ui run exits by AutoQuit"; PASSED=$((PASSED + 1))
else
  echo "FAIL  ui run exits by AutoQuit"; FAIL=1
fi
check_not "ui run no errors"       "Error: " "$UILOG"

# Tenth short run: review self-test (menu restart closes everything, a destroyed vehicle scores 250 once, key rebinding, controls page).
REVIEW_DUR=10
RVLOG="$(cygpath -u "$TEMP")/pd_smoke_review.log"
rm -f "$RVLOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=2?Mode=0?ReviewTest=1?AutoQuit=$REVIEW_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$RVLOG")" >/dev/null 2>&1 &
RVPID=$!
rvwaited=0
while kill -0 "$RVPID" 2>/dev/null && [ "$rvwaited" -lt $((REVIEW_DUR + 60)) ]; do sleep 1; rvwaited=$((rvwaited + 1)); done
rvkilled=0
if kill -0 "$RVPID" 2>/dev/null; then kill -9 "$RVPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; rvkilled=1; fi

echo "Review log: $RVLOG ($(wc -l < "$RVLOG" 2>/dev/null || echo 0) lines, ran ${rvwaited}s)"
TOTAL=$((TOTAL + 1))
if grep -Eq "PDReview: SELFTEST PASS" "$RVLOG" && ! grep -Eq "PDReview: SELFTEST FAIL" "$RVLOG"; then
  echo "PASS  review selftest pass"; PASSED=$((PASSED + 1))
else
  echo "FAIL  review selftest pass"; FAIL=1
fi
check     "review test done"       "PDReview: test done" "$RVLOG"
check     "review key rebind"      "PDCharacter: rebound action Reload from R to T" "$RVLOG"
TOTAL=$((TOTAL + 1))
if [ "$rvkilled" -eq 0 ] && grep -Eq "PDGameMode: AutoQuit timer fired" "$RVLOG"; then
  echo "PASS  review run exits by AutoQuit"; PASSED=$((PASSED + 1))
else
  echo "FAIL  review run exits by AutoQuit"; FAIL=1
fi
check_not "review run no errors"    "Error: " "$RVLOG"

# Eleventh short run: map switch (the Map row selection loads PD_ManhattanNight through OpenLevel).
MAP_DUR=15
MAPLOG="$(cygpath -u "$TEMP")/pd_smoke_map.log"
rm -f "$MAPLOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=0?MapTest=1?AutoQuit=$MAP_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$MAPLOG")" >/dev/null 2>&1 &
MPID2=$!
mpwaited=0
while kill -0 "$MPID2" 2>/dev/null && [ "$mpwaited" -lt $((MAP_DUR + 60)) ]; do sleep 1; mpwaited=$((mpwaited + 1)); done
mpkilled=0
if kill -0 "$MPID2" 2>/dev/null; then kill -9 "$MPID2" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; mpkilled=1; fi

echo "Map log: $MAPLOG ($(wc -l < "$MAPLOG" 2>/dev/null || echo 0) lines, ran ${mpwaited}s)"
check     "map test selects Manhattan" "PDMapTest: map selection 1 \(Manhattan Night\), restart requested" "$MAPLOG"
check     "map switch loads new map"   "PDMatch: loading map PD_ManhattanNight" "$MAPLOG"
check     "new map game mode starts"   "APDGameMode: init done, map=PD_ManhattanNight" "$MAPLOG"
check     "night ambient on new map"   "PDGameMode: night ambient started on PD_ManhattanNight" "$MAPLOG"
check     "ambient noise on new map"   "PDGameMode: ambient noise started on PD_ManhattanNight" "$MAPLOG"
check     "night grade on new map"    "PDPostProcess: tone mapping and color grade applied on PD_ManhattanNight \\(grade=night" "$MAPLOG"
TOTAL=$((TOTAL + 1))
if [ "$mpkilled" -eq 0 ] && grep -Eq "PDGameMode: AutoQuit timer fired" "$MAPLOG"; then
  echo "PASS  map run exits by AutoQuit"; PASSED=$((PASSED + 1))
else
  echo "FAIL  map run exits by AutoQuit"; FAIL=1
fi
check_not "map run no errors"       "Error: " "$MAPLOG"

# Twelfth short run: start screen (?Start=1 opens the start menu; the world is paused, so the script waits for the log line and stops the game).
START_DUR=45
STARTLOG="$(cygpath -u "$TEMP")/pd_smoke_start.log"
rm -f "$STARTLOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Start=1" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$STARTLOG")" >/dev/null 2>&1 &
STPID=$!
stwaited=0
while kill -0 "$STPID" 2>/dev/null && [ "$stwaited" -lt $START_DUR ] && ! grep -q "PDStartMenu: start screen open" "$STARTLOG" 2>/dev/null; do sleep 1; stwaited=$((stwaited + 1)); done
sleep 1
if kill -0 "$STPID" 2>/dev/null; then kill -9 "$STPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; fi

echo "Start screen log: $STARTLOG ($(wc -l < "$STARTLOG" 2>/dev/null || echo 0) lines, ran ${stwaited}s)"
check     "start screen open"       "PDStartMenu: start screen open rows=5" "$STARTLOG"
check_not "start run no errors"     "Error: " "$STARTLOG"

# Thirteenth short run: Hold Zone mode (?Mode=2 picks the zone center on the map).
ZONE_DUR=8
ZONELOG="$(cygpath -u "$TEMP")/pd_smoke_zone.log"
rm -f "$ZONELOG"
MSYS2_ARG_CONV_EXCL='*' "$UE" "$PROJ" \
  "/Game/PD/Maps/PD_BattleMap?Bots=1?Mode=2?AutoQuit=$ZONE_DUR" \
  -game -RenderOffscreen -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$ZONELOG")" >/dev/null 2>&1 &
ZPID=$!
zwaited=0
while kill -0 "$ZPID" 2>/dev/null && [ "$zwaited" -lt $((ZONE_DUR + 60)) ]; do sleep 1; zwaited=$((zwaited + 1)); done
zkilled=0
if kill -0 "$ZPID" 2>/dev/null; then kill -9 "$ZPID" 2>/dev/null; taskkill //IM UnrealEditor-Cmd.exe //F >/dev/null 2>&1; zkilled=1; fi

echo "Hold zone log: $ZONELOG ($(wc -l < "$ZONELOG" 2>/dev/null || echo 0) lines, ran ${zwaited}s)"
check     "hold zone mode selected" "APDGameMode: Mode option '2' -> Hold Zone" "$ZONELOG"
check     "hold zone picked"        "PDGameMode: hold zone at \\(" "$ZONELOG"
check_not "zone run no errors"      "Error: " "$ZONELOG"

echo "Checks passed: $PASSED/$TOTAL"
if [ "$FAIL" -eq 0 ]; then
  echo "RESULT: PASS"
else
  echo "RESULT: FAIL"
  echo "Main log: $LOG"
  echo "Match log: $MLOG"
  echo "Vehicle log: $VLOG"
  echo "Dev log: $DLOG"
  echo "Showcase log: $SLOG"
  echo "Survival log: $SURLOG"
  echo "Restart log: $RLOG"
  echo "Melee log: $MELEELOG"
  echo "UI log: $UILOG"
  echo "Review log: $RVLOG"
  echo "Map log: $MAPLOG"
  echo "Start screen log: $STARTLOG"
  echo "Hold zone log: $ZONELOG"
fi
exit "$FAIL"
