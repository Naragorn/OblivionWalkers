#!/usr/bin/env bash
# Runs harness/grab-crowd.txt or harness/grab-people.txt (4.25) on OBVR's
# harness (the Linux game, headless) with the scenario's [Grab] keys put at
# the top of the live plugin INI's section (the first of a key is the one
# read). Puts the INI back whatever happens, then prints the grab's and the
# rise's lines of OblivionWalkers.log.
#
#   tools/grab-together-harness.sh crowd    four walkers hold the player
#   tools/grab-together-harness.sh people   a walker grabs a bandit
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
backup="$(mktemp)"
cp "$ini" "$backup"
trap 'cp "$backup" "$ini"; rm -f "$backup"' EXIT
source "$root/tools/walkers-ini-mode.sh"
walkers_apocalypse "$ini"  # 4.24: walkers and the rise need the apocalypse
if grep -q '^\[Grab\]' "$ini"; then
	sed -i "s/^\[Grab\]\r\?$/[Grab]\n$keys/" "$ini"
else
	printf "\n[Grab]\n$keys\n" >> "$ini"
fi
(cd "$obvr" && python3 tools/hand-script-run.py "$root/harness/grab-$1.txt" --headless ${WALKERS_RUNNER_ARGS---no-steamvr} \
	--artifact-root "$root/artifacts/hand-script") || true
grep -E '^(Grab:|Death:|Rise:)' "$game/OblivionWalkers.log" | head -80 || true
