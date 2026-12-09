#!/usr/bin/env bash
# Cuts the Nexus page's pictures and clips (docs/nexus.md, "Media") out of
# the films of tools/nexus-shoot.sh into artifacts/nexus/. The list of cuts
# is below; each names the newest run of its shot unless NEXUS_RUN_<shot>
# gives a run folder.
#
#   still NAME SHOT MARK AT        a 1920x1080 picture, AT = 0..1 through the film
#   clip  NAME SHOT MARK [MARK..]  a 1280x720 mp4 and a 640 wide gif at the speed it was played
#   menu  NAME SHOT MARK X Y W H   a menu cut out of the mark's screenshot, twice its size
#
# A film holds every picture the game drew, played at the headset's rate, so
# a scene that ran slower plays too fast: each clip is stretched back to the
# seconds it was filmed over (NEXUS_RECORD, 8). NEXUS_EQ before a cut: one
# more ffmpeg filter for it (the cave's light); NEXUS_CROP before a still:
# its own cut out of the film's picture.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
out="$root/artifacts/nexus"
seconds="${NEXUS_RECORD:-8}"
mkdir -p "$out"

run_of() {
	local name="NEXUS_RUN_$1"
	if [[ -n "${!name:-}" ]]; then echo "${!name}"; else ls -td "$root"/artifacts/hand-script/nexus-"$1"/*/ | head -1; fi
}
crop="crop=iw:iw*9/16:0:ih*0.19"

still() {
	local crop="${NEXUS_CROP:-$crop}"
	local film; film="$(run_of "$2")rec-$3.mp4"
	local d; d="$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$film")"
	ffmpeg -v error -y -ss "$(awk -v d="$d" -v a="$4" 'BEGIN{printf "%.3f", d*a*0.98}')" -i "$film" -frames:v 1 \
		-vf "$crop,scale=1920:1080:flags=lanczos${NEXUS_EQ:+,$NEXUS_EQ}" -q:v 2 -pix_fmt yuvj420p "$out/$1.jpg"
	echo "still $1.jpg"
}

clip() {
	local name="$1" shot="$2"; shift 2
	local run; run="$(run_of "$shot")"
	local parts=() n=0 filter=""
	for mark in "$@"; do
		local film="${run}rec-$mark.mp4"
		local d; d="$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$film")"
		parts+=(-i "$film")
		filter+="[$n:v]setpts=PTS*$(awk -v d="$d" -v s="$seconds" 'BEGIN{printf "%.4f", s/d}'),fps=30,$crop,scale=1280:720${NEXUS_EQ:+,$NEXUS_EQ}[v$n];"
		n=$((n + 1))
	done
	for ((i = 0; i < n; i++)); do filter+="[v$i]"; done
	filter+="concat=n=$n:v=1[v]"
	ffmpeg -v error -y "${parts[@]}" -filter_complex "$filter" -map "[v]" -c:v libx264 -crf 20 -pix_fmt yuv420p \
		-movflags +faststart "$out/$name.mp4"
	ffmpeg -v error -y -i "$out/$name.mp4" -t 6 \
		-vf "fps=12,scale=640:-1:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse" "$out/$name.gif"
	echo "clip $name.mp4 $name.gif"
}

menu() {
	local shot; shot="$(ls "$(run_of "$2")"*-"$3"-game.png | head -1)"
	ffmpeg -v error -y -i "$shot" -vf "crop=$6:$7:$4:$5,scale=iw*2:ih*2:flags=lanczos" "$out/$1.png"
	echo "menu $1.png"
}

# The walker siege before Anvil (rain; the guards out).
still siege-horde siege a180 0.62
still siege-bridge siege a180 0.30
still siege-gate siege b0 0.95
still siege-guards siege b0 0.05
still siege-archer siege b90 0.60
clip siege siege a180 b0 b90

# The first start's box and the settings in LINK.
menu onboarding onboard box 205 167 390 272
menu link-settings link page 215 63 370 480


# The Daedra siege there (storm atronachs and a Daedroth at the player's
# level 20), the guards out, then walkers among them.
still daedra-gate daedra a0 0.30
still daedra-atronachs daedra a90 0.62
still daedra-walkers daedra walkers 0.60
still daedra-threeway daedra b0 0.70
still daedra-daedroth daedra b180 0.0
clip daedra daedra a0 walkers b0

# The necromancer's cave (Toadstool Hollow, lit by the console's tlb and a
# torch, so the contrast is put back), the player unseen among his walkers.
cave="eq=contrast=1.3:brightness=-0.08:saturation=1.15"
NEXUS_EQ="$cave" still necro-hall necro b270 0.30
NEXUS_EQ="$cave" NEXUS_CROP="crop=640:360:0:440" still necro-necromancer necro b270 0.30
NEXUS_EQ="$cave" still necro-walkers necro b0 0.30
NEXUS_EQ="$cave" still necro-cave necro a270 0.10
NEXUS_EQ="$cave" clip necro necro b0 b270

# A survivors' camp at noon, after its attack.
still camp-refugees camp c0 0.50
still camp-tent camp c90 0.20
clip camp camp c90 c0
