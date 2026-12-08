#!/usr/bin/env bash
# Runs harness/grab-crowd.txt or harness/grab-people.txt (4.25, 4.26) on
# OBVR's harness in a slot of its own (--parallel: a mirror of the Linux game
# and its own prefix - the player's game is not touched, no busy/free): the
# built DLL and a copy of the player's plugin INI, with the scenario's [Grab]
# keys put at the top of its section (the first of a key is the one read),
# go into the slot's plugin folder. Then prints the grab's and the rise's
# lines of the slot's OblivionWalkers.log, and keeps the log beside the run.
#
#   tools/grab-together-harness.sh crowd    four walkers hold the player
#   tools/grab-together-harness.sh people   a walker grabs a bandit
#   tools/grab-together-harness.sh torso    one walker holds the player's torso, the stick pulled
#   tools/grab-together-harness.sh town     eight walkers and three bandits fight, real hits, the grab's defaults
#   tools/grab-together-harness.sh essential  a walker grabs a bandit made essential: the last bite lets go
#   tools/grab-together-harness.sh fight    a walker grabs a bandit who fights (the combat AI on), traced
#   WALKERS_GRAB_KEYS="HandsOn=0" tools/grab-together-harness.sh people   the same without the hands laid on
#
# WALKERS_RUNNER_ARGS: more for the runner, e.g. "--record 2 --clothed".
# WALKERS_DLL: the DLL under test (default build-linux/OblivionWalkers.dll) -
# a copy kept elsewhere for a run before a change; it must be named
# OblivionWalkers.dll (the runner copies it by its name).
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
obvr="${OBVR_DIR:-$root/../OBVR}"
game="${WALKERS_LINUX_GAME:-$HOME/.local/share/Steam/steamapps/common/Oblivion}"
ini="$game/Data/OBSE/Plugins/OblivionWalkers.ini"
case "${1:-}" in
	crowd) keys='TestGrabSeconds=6\nTestGrabHolders=4\nChancePercent=100\nBitesToDie=8' ;;
	people) keys='Enabled=0\nTestPeopleGrabSeconds=0.5\nChancePercent=100\nStruggleHits=99' ;;
	torso) keys='TestGrabSeconds=6\nTestGrabHolders=1\nTestGrabTorso=1\nChancePercent=100\nStruggleHits=99\nBitesToDie=8' ;;
	town) keys='Enabled=0' ;;
	essential) keys='Enabled=0\nTestPeopleGrabSeconds=0.5\nChancePercent=100\nStruggleHits=99' ;;
	fight) keys='Enabled=0\nTestPeopleGrabSeconds=0.5\nChancePercent=100\nStruggleHits=99\nBitesToDie=8\nTraceHeld=1' ;;
	*) echo "usage: $0 crowd|people|torso|town|essential|fight" >&2; exit 2 ;;
esac
# WALKERS_GRAB_KEYS: more [Grab] keys for the run, before the scenario's own
# (the first of a key is the one read) - "HandsOn=0" films the same scene
# without the hands laid on.
if [[ -n "${WALKERS_GRAB_KEYS-}" ]]; then
	keys="$WALKERS_GRAB_KEYS\\n$keys"
fi
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
cp "$ini" "$work/OblivionWalkers.ini"
ini="$work/OblivionWalkers.ini"
source "$root/tools/walkers-ini-mode.sh"
walkers_apocalypse "$ini"  # 4.24: walkers and the rise need the apocalypse
if grep -q '^\[Grab\]' "$ini"; then
	sed -i "s/^\[Grab\]\r\?$/[Grab]\n$keys/" "$ini"
else
	printf "\n[Grab]\n$keys\n" >> "$ini"
fi
# The runner's report names the run's folder and the slot's game folder; the
# slot's log is read from there (the newest log under the slots can be another
# session's run).
# shellcheck disable=SC2086
(cd "$obvr" && python3 tools/hand-script-run.py "$root/harness/grab-$1.txt" --headless --no-steamvr --parallel \
	--plugin "${WALKERS_DLL:-$root/build-linux/OblivionWalkers.dll}" --plugin "$ini" ${WALKERS_RUNNER_ARGS-} \
	--artifact-root "$root/artifacts/hand-script" 2>&1 | tee "$work/runner.txt") || true
run="$(sed -n 's/^Run: //p' "$work/runner.txt" | tail -n 1)"
game="$(sed -n 's/^- parallel: slot [0-9]* - its own game folder \([^ ]*\) .*/\1/p' "$work/runner.txt" | tail -n 1)"
log="$game/OblivionWalkers.log"
if [[ -z "$game" || ! -f "$log" ]]; then
	echo "no slot named by the runner, or no OblivionWalkers.log in it ($log)" >&2
	exit 1
fi
if [[ -n "$run" && -d "$run" ]]; then
	cp "$log" "$run/OblivionWalkers.log"
fi
echo "log: $log (kept in ${run:-nowhere})"
grep -E '^(Grab:|Grip:|Death:|Rise:)' "$log" | head -120 || true
# OBVR's side of the grab: what it heard and whether it locked the stick.
if [[ -n "$run" && -f "$run/OBVR.log" ]]; then
	grep -E 'Walkers( shake)?: ' "$run/OBVR.log" | head -40 || true
fi
