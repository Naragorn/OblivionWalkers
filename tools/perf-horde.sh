#!/usr/bin/env bash
# One measuring run of a horde with OBVR, OBNG and Walkers together, in a harness slot (the player's game is
# not touched): OBNG's scenario of the horde at Anvil's gate (105 walkers placed, the guards come out and
# fight, the single pass at the Dream Air's eye size, OBVR's capture and sampler over the fight) with Nadi's
# Windows OBNG.ini - the routes as played - as OBNG-test.ini.
#
#   tools/perf-horde.sh <name> [Section.Key=Value ...]     the keys go over the as-played OBNG.ini
#
#   HZ=<rate>            the stand-in headset's rate (90, as Nadi plays)
#   SCENARIO=<file>      another hand script (../OBNG/tools/hand-scripts/obng-profile-gate-guards.txt)
#   SAVE=<name>          its save (OBVRHarness)
#   WALKERS_DLL=<file>   a Walkers build under test instead of the deployed one
#   WALKERS_INI=<file>   an OblivionWalkers.ini under test instead of the deployed one
#   OBNG_DLL=<file>      an OBNG build under test instead of the deployed one
#   OBVR_DLL=<file>      an OBVR build under test instead of the deployed one
#   SOUND=0              the game's sound off for the run (Oblivion.ini's bSoundEnabled): under Proton the main
#                        thread waits in Wine's DirectSound when a horde's sounds play, and the frame's profile
#                        is the sound's (../OBNG/knowledge/voice-lines.md). The frame without that wait.
#   GAME_INI="Section:Key=Value ..."   more lines of the slot's Oblivion.ini for the run
#   DSOAL=<folder>       DSOAL instead of Wine's DirectSound for the run: the folder's dsound.dll and
#                        dsoal-aldrv.dll (32 bit) beside the slot's Oblivion.exe, dsound taken native
#   RUNNER_ARGS="..."    more arguments for OBVR's runner
#
# The run is exclusive by itself (the scenario turns OBVR's profiler on): announce it to the other sessions
# before and send FREE after. Prints the run's folder as its last line; read it with
#   python3 ../OBVR/tools/perf-phases.py <run folder> ...
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
obvr="${WALKERS_OBVR_DIR:-$root/../OBVR}"
obng="${WALKERS_OBNG_DIR:-$root/../OBNG}"
name="${1:?usage: $0 <name> [Section.Key=Value ...]}"; shift
scenario="$(readlink -f "${SCENARIO:-$obng/tools/hand-scripts/obng-profile-gate-guards.txt}")"
[[ -f "$scenario" ]] || { echo "no scenario at $scenario" >&2; exit 2; }
work="$root/artifacts/perf-horde/$name"; mkdir -p "$work"
ini="$work/OBNG-test.ini"
python3 "$obng/tools/as-played-ini.py" "$ini" "$@" > /dev/null || exit 2
plugins=(--plugin "$ini")
for f in "${WALKERS_DLL:-}" "${WALKERS_INI:-}" "${OBNG_DLL:-}" "${OBVR_DLL:-}"; do
	[[ -n "$f" ]] && plugins+=(--plugin "$(readlink -f "$f")")
done
[[ "${SOUND:-1}" == 0 ]] && plugins+=(--game-ini Audio:bSoundEnabled=0)
if [[ -n "${DSOAL:-}" ]]; then
	plugins+=(--game-file "$DSOAL/dsound.dll" --game-file "$DSOAL/dsoal-aldrv.dll" --env "WINEDLLOVERRIDES=version=n,b;dsound=n,b")
fi
for line in ${GAME_INI:-}; do plugins+=(--game-ini "$line"); done
(cd "$obvr" && python3 tools/hand-script-run.py "$scenario" --headless --no-steamvr --parallel \
	--hz "${HZ:-90}" --save "${SAVE:-OBVRHarness}" --run-timeout 480 "${plugins[@]}" ${RUNNER_ARGS:-} \
	--artifact-root "$work") 2>&1 | tee "$work/runner.txt"
status=${PIPESTATUS[0]}
run="$(ls -td "$work"/*/*/ 2>/dev/null | head -1)"
echo "perf-horde: exit $status"
echo "$run"
exit "$status"
