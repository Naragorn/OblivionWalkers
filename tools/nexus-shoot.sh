#!/usr/bin/env bash
# Films a scene for the Nexus page (docs/nexus.md, "Media"): runs
# harness/nexus-<shot>.txt in one of the harness's slots with the built DLL
# and a copy of the player's plugin INI carrying the shot's keys, the right
# eye filmed from every mark. The player's game and its INI are not touched.
#
#   tools/nexus-shoot.sh siege     a walker siege before Anvil's Castle Gate, the guards out
#   tools/nexus-shoot.sh daedra    a Daedra siege there at the player's level 20, then walkers among them
#   tools/nexus-shoot.sh camp      a survivors' camp attacked at noon, the player set at its fire afterwards
#   tools/nexus-shoot.sh necro     a necromancer's cave, the player unseen among his walkers
#   tools/nexus-shoot.sh onboard   the first start's boxes
#   tools/nexus-shoot.sh link      the settings page in LINK
#
# NEXUS_RECORD (seconds a mark, 8), NEXUS_WIDTH (the film's width, 1280).
# The films land in artifacts/hand-script/nexus-<shot>/<run>/rec-<mark>.mp4;
# tools/nexus-media.sh cuts the page's pictures and clips from them.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
obvr="${OBVR_DIR:-$root/../OBVR}"
game="${WALKERS_LINUX_GAME:-$HOME/.local/share/Steam/steamapps/common/Oblivion}"
shot="${1:?shot}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
ini="$work/OblivionWalkers.ini"
cp "$game/Data/OBSE/Plugins/OblivionWalkers.ini" "$ini"
python3 - "$ini" "$shot" <<'INI'
import re, sys
path, shot = sys.argv[1], sys.argv[2]
text = open(path, encoding="latin-1", newline="").read()
nl = "\r\n" if "\r\n" in text else "\n"

def put(text, section, key, value):
    head = re.search(r"^\[" + section + r"\]\s*$", text, re.M)
    if head is None:
        return text.rstrip("\r\n") + nl + nl + "[" + section + "]" + nl + key + "=" + value + nl
    end = re.search(r"^\[", text[head.end():], re.M)
    stop = head.end() + (end.start() if end else len(text) - head.end())
    body = text[head.end():stop]
    if re.search(r"^" + key + r"=", body, re.M):
        body = re.sub(r"^" + key + r"=.*$", key + "=" + value, body, count=1, flags=re.M)
    else:
        body = nl + key + "=" + value + body
    return text[:head.end()] + body + text[stop:]

keys = [("Onboarding", "Show", "0"), ("Walkers", "Mode", "2"), ("Daedra", "Mode", "0"),
        ("Necromancers", "Mode", "0"), ("Dungeons", "Enabled", "0")]
if shot == "siege":
    keys += [("Siege", "TestGate", "1"), ("Siege", "ChancePerDayPercent", "100"), ("Siege", "WalkersMin", "80"),
             ("Siege", "WalkersMax", "80")]
if shot == "daedra":
    keys += [("Daedra", "Mode", "1"), ("Daedra", "MarchWeather", "1"), ("Daedra", "BanishSeconds", "30"),
             ("Siege", "TestGate", "1"), ("Siege", "TestDaedra", "1"), ("Siege", "DaedraMin", "20"),
             ("Siege", "DaedraMax", "20"), ("Siege", "DaedraAtGate", "8"), ("Siege", "ChancePerDayPercent", "0")]
if shot == "camp":
    keys += [("Survivors", "TestCamp", "7"), ("Survivors", "AttackWalkersMin", "12"),
             ("Survivors", "AttackWalkersMax", "12")]
if shot == "necro":
    keys += [("Walkers", "Mode", "0"), ("Necromancers", "Mode", "1"),
             ("Necromancers", "TestHome", "Toadstool Hollow"), ("Necromancers", "WalkersMin", "12"),
             ("Necromancers", "WalkersMax", "12"), ("Necromancers", "BandsPerDay", "0"),
             ("Necromancers", "NewPlaceEveryDays", "0"), ("Necromancers", "BossesMin", "1"),
             ("Necromancers", "BossesMax", "1"), ("Necromancers", "TestBandsSeconds", "0"),
             ("Necromancers", "TestFight", ""), ("Dungeons", "Enabled", "1"), ("Dungeons", "TestSite", ""),
             ("Dungeons", "ActiveMin", "1"), ("Dungeons", "ActiveMax", "1"), ("Dungeons", "WalkersAtOnce", "12"),
             ("Dungeons", "WalkersOutsidePercent", "0"), ("Dungeons", "MessengerHours", "0")]
if shot == "onboard":
    keys += [("Walkers", "Mode", "1"), ("Onboarding", "Show", "1"), ("Onboarding", "TestAnswers", "")]
if shot == "link":
    keys += [("Debug", "TestLinkPage", "24")]
for section, key, value in keys:
    text = put(text, section, key, value)
open(path, "w", encoding="latin-1", newline="").write(text)
INI
mkdir -p "$root/artifacts"
(cd "$obvr" && python3 tools/hand-script-run.py "$root/harness/nexus-$shot.txt" --headless --no-steamvr --parallel \
	--plugin "${WALKERS_DLL:-$root/build-linux/OblivionWalkers.dll}" --plugin "$ini" \
	--record "${NEXUS_RECORD:-8}" --record-width "${NEXUS_WIDTH:-1280}" --run-timeout 600 \
	--artifact-root "$root/artifacts/hand-script") | tee "$root/artifacts/nexus-$shot-runner.txt"
run="$(ls -td "$root"/artifacts/hand-script/nexus-"$shot"/*/ | head -1)"
echo "nexus-shoot: $run"
grep -h "^Siege:\|^Camps:\|^Necromancers:\|^Onboarding:\|^LINK: test\|^Bands:" "$run"/plugin-logs/OblivionWalkers.log 2>/dev/null | head -30 || true
