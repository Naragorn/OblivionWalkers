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
#
# WALKERS_RUNNER_ARGS: more for the runner, e.g. "--record 2 --clothed".
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
obvr="${OBVR_DIR:-$root/../OBVR}"
game="${WALKERS_LINUX_GAME:-$HOME/.local/share/Steam/steamapps/common/Oblivion}"
ini="$game/Data/OBSE/Plugins/OblivionWalkers.ini"
case "${1:-}" in
	crowd) keys='TestGrabSeconds=6\nTestGrabHolders=4\nChancePercent=100\nBitesToDie=8' ;;
	people) keys='Enabled=0\nTestPeopleGrabSeconds=0.5\nChancePercent=100\nStruggleHits=99' ;;
	*) echo "usage: $0 crowd|people" >&2; exit 2 ;;
esac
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
started="$(date +%s)"
# shellcheck disable=SC2086
(cd "$obvr" && python3 tools/hand-script-run.py "$root/harness/grab-$1.txt" --headless --no-steamvr --parallel \
	--plugin "$root/build-linux/OblivionWalkers.dll" --plugin "$ini" ${WALKERS_RUNNER_ARGS-} \
	--artifact-root "$root/artifacts/hand-script") || true
# The slot's log: the newest OblivionWalkers.log written since the start.
log=""
for candidate in "$HOME"/.local/share/obvr-harness/slot-*/*/OblivionWalkers.log "$HOME"/.local/share/obvr-harness/slot-*/OblivionWalkers.log; do
	[[ -f "$candidate" && "$(stat -c %Y "$candidate")" -ge "$started" ]] || continue
	[[ -z "$log" || "$candidate" -nt "$log" ]] && log="$candidate"
done
if [[ -z "$log" ]]; then
	echo "no OblivionWalkers.log written by this run under ~/.local/share/obvr-harness" >&2
	exit 1
fi
run="$(ls -dt "$root"/artifacts/hand-script/*/ 2>/dev/null | head -n 1)"
[[ -n "$run" ]] && cp "$log" "$run/OblivionWalkers.log"
echo "log: $log (kept in $run)"
grep -E '^(Grab:|Grip:|Death:|Rise:)' "$log" | head -120 || true
