#!/usr/bin/env bash
# PD smoke test: runs one automated game session on PD_BattleMap and checks the log for key events.
# Uses test hooks: ?Bots=4 ?WeaponsTest=1 ?StickyTest=1 ?MOAB=8 ?AutoQuit=<sec>.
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
  -game -windowed -ResX=1280 -ResY=720 -nosplash -unattended \
  '-LogCmds=LogPD Verbose' -abslog="$(cygpath -w "$LOG")" >/dev/null 2>&1 &
GPID=$!

waited=0
while kill -0 "$GPID" 2>/dev/null && [ "$waited" -lt $((DUR + 30)) ]; do sleep 1; waited=$((waited + 1)); done
if kill -0 "$GPID" 2>/dev/null; then taskkill //PID "$GPID" //F >/dev/null 2>&1; fi

FAIL=0
check() {
  local name="$1" pattern="$2"
  if grep -Eq "$pattern" "$LOG"; then echo "PASS  $name"; else echo "FAIL  $name"; FAIL=1; fi
}
check_not() {
  local name="$1" pattern="$2"
  if grep -Eq "$pattern" "$LOG"; then echo "FAIL  $name"; FAIL=1; else echo "PASS  $name"; fi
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

if [ "$FAIL" -eq 0 ]; then echo "RESULT: PASS"; else echo "RESULT: FAIL"; fi
exit "$FAIL"
