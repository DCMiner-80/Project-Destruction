#!/usr/bin/env bash
# PD smoke test: runs an automated game session on PD_BattleMap and checks the log for key events,
# then a short match session (kill target 1, test kill at 2 s), a short vehicle self-test session
# and a developer mode self-test session. 35 checks in total (22 main, 3 match, 5 vehicle, 5 dev).
# Main run hooks: ?Bots=4 ?WeaponsTest=1 ?StickyTest=1 ?MOAB=8 ?AutoQuit=<sec>.
# Match run hooks: ?Bots=4 ?Kills=1 ?KillTest=1 ?AutoQuit=10.
# Vehicle run hooks: ?Bots=4 ?VehicleTest=1 ?AutoQuit=14 (the self-test needs the player pawn, so it runs alone; includes a flat tank cannon shot at a standing dummy and a raised shot with up/down aim).
# Dev run hooks: ?Bots=2 ?DevTest=1 ?AutoQuit=16 (enables developer mode, checks the M32 Grenade Launcher is equipped, tests damage immunity and infinite ammo, then disables it).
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
check     "weapons test all 17"     "PDGameMode: WeaponsTest done, fired all 17 slots"
check     "weapon 17/17 equipped"   "PDWeapon equipped .* \[17/17\]"
check     "bullets hit"             "PDBullet: hit "
check     "explosive bullet"        "PDBullet: explosive hit"
check     "bots seek player"        "PDBotAIController: .* seeking player"
check     "bots fire"               "BTTask_PDFireAtTarget: .* fired a bullet"
check     "bot archetypes"          "PDBotAIController: .* archetype [0-3]"
check     "bot appearance built"    "PDBotAppearance: attached [0-9]+ parts"
check     "player kill counted"     "PDGameMode: player kill #1"
check     "ammo refilled"           "PDWeapon: ammo refilled"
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
check     "tank cannon flat hit"    "PDVehicle: self-test tank cannon hit " "$VLOG"
check     "tank cannon aim hit"     "PDVehicle: self-test tank cannon aim hit " "$VLOG"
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

echo "Checks passed: $PASSED/$TOTAL"
if [ "$FAIL" -eq 0 ]; then
  echo "RESULT: PASS"
else
  echo "RESULT: FAIL"
  echo "Main log: $LOG"
  echo "Match log: $MLOG"
  echo "Vehicle log: $VLOG"
  echo "Dev log: $DLOG"
fi
exit "$FAIL"
