#pragma once

// The most walkers around the player at once, process-free
// (docs/walkers-spec.md, Performance; Nadi, 2026-12-18: a cap, 100 by
// default). Measured 2026-12-14: a horde's frame grows faster than its
// number - 22 ms at 50 walkers in high process, 23 to 42 at 100, 34 to 58
// at 200 - and no cut of the game's complex scene moves it; the number is
// the lever.
//
// Counted are the living, enabled walkers in high process (the ones the
// game simulates in full around the player). Above MostAtOnce the farthest
// are taken out of the world (Disable) and remembered; when one around the
// player falls, a remembered one comes back (Enable) where it stood. Only
// walkers made in the game (the risen, the spawns of the leveled lists)
// are taken out: the pools of the sieges, camps and held dungeons and the
// war bands' members have their owners, which enable and count their own -
// they count against the cap and are left alone. While the cap is full
// nobody new rises either.
//
// Out of the player's sight first (Nadi, 2026-12-18: "go 1"): a walker is
// taken out and brought back where he does not look - more than
// kCapSightDegrees off the camera's forward, flat on the ground. The camera
// and not the body's heading: in VR the head turns freely over a standing
// body, up to 180 degrees off it (the OBVR session, read in its code,
// 2026-12-18), and the first build's 100 degrees off the heading was no
// test of sight there. 80 degrees: an eye of the Dream Air sees about 105
// across, so 53 to a side, and the rest is room for a quick turn. Only
// when none stands out of sight is one in sight taken out (the frame comes
// first), the farthest; one in sight comes back only after the cap has had
// room for kCapSeenAfterSeconds with nobody out of sight to bring.

#include <cmath>

#include "Types.h"

namespace walkers {

// [Walkers] MostAtOnce: 0 no limit.
struct CapSettings {
	UInt32 most = 100;
};

inline constexpr UInt32 kCapHeldMost = 512;
// A look every tenth of a second takes at most three out (a console line
// each), one comes back every half second - and the next only once the last
// is seen around the player or three seconds have passed, so the count the
// cap goes by has caught up.
inline constexpr float kCapLookSeconds = 0.1f;
inline constexpr UInt32 kCapHoldsALook = 3;
inline constexpr float kCapBackSeconds = 0.5f;
inline constexpr float kCapAwaitSeconds = 3.0f;
inline constexpr float kCapSightDegrees = 80.0f;
inline constexpr float kCapSeenAfterSeconds = 15.0f;

// How far a place dx, dy from the player lies off the view's forward fx, fy
// (both flat on the ground, any length), degrees 0 to 180; -1 when either
// has no direction (the view straight up or down, the place on his spot).
inline float OffViewDegrees(float fx, float fy, float dx, float dy) {
	const float f = fx * fx + fy * fy;
	const float d = dx * dx + dy * dy;
	if (!(f >= 1.0e-4f) || !(d >= 1.0f)) {
		return -1.0f;
	}
	float c = (fx * dx + fy * dy) / std::sqrt(f * d);
	c = c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c);
	return std::acos(c) * 57.29578f;
}

// In the player's sight: within kCapSightDegrees of the view's forward, and
// whenever it cannot be told.
inline bool CapSeen(float offViewDegrees) { return offViewDegrees <= kCapSightDegrees; }

// A walker around the player, or a remembered one: `free` it may be taken
// out (made in the game, of no owner, not getting up, not holding anyone).
struct CapOne {
	UInt32 refId = 0;
	float distance = 0.0f;  // from the player; under 0 not comparable
	bool free = false;
	bool seen = true;  // in the player's sight (CapSeen)
};

struct CapState {
	UInt32 held[kCapHeldMost] = {};  // taken out, the oldest first
	UInt32 count = 0;
	UInt32 awaited = 0;  // brought back, not yet seen around the player
	float awaitedSeconds = 0.0f;
	float lookClock = 0.0f;
	float backClock = 0.0f;
	float seenWait = 0.0f;  // room, and only ones in sight to bring back, for this long
};

inline int FindHeld(const CapState& s, UInt32 refId) {
	for (UInt32 i = 0; i < s.count; ++i) {
		if (s.held[i] == refId) {
			return static_cast<int>(i);
		}
	}
	return -1;
}

inline bool DropHeld(CapState& s, UInt32 refId) {
	const int at = FindHeld(s, refId);
	if (at < 0) {
		return false;
	}
	for (UInt32 i = static_cast<UInt32>(at); i + 1 < s.count; ++i) {
		s.held[i] = s.held[i + 1];
	}
	--s.count;
	return true;
}

// Remembered; a full list forgets its oldest (returned, 0 none) - one whose
// cell was reset is never found again and would hold its place for good.
inline UInt32 NoteHeld(CapState& s, UInt32 refId) {
	if (refId == 0 || FindHeld(s, refId) >= 0) {
		return 0;
	}
	UInt32 forgotten = 0;
	if (s.count >= kCapHeldMost) {
		forgotten = s.held[0];
		DropHeld(s, forgotten);
	}
	s.held[s.count++] = refId;
	return forgotten;
}

// How many of `around` are too many.
inline UInt32 CapSurplus(const CapSettings& c, UInt32 around) {
	return c.most != 0 && around > c.most ? around - c.most : 0;
}

// No room for one more: the one brought back and not yet seen counts.
inline bool CapFull(const CapSettings& c, UInt32 around, bool awaited) {
	return c.most != 0 && around + (awaited ? 1u : 0u) >= c.most;
}

// The `want` free ones of `ones` to take out: the ones out of sight before
// the ones in it, of each the farthest first; their indices into `out`
// (room for `want`). One whose distance is not comparable is left.
inline UInt32 PickToHold(const CapOne* ones, UInt32 n, UInt32 want, UInt32* out) {
	UInt32 picked = 0;
	while (picked < want) {
		int best = -1;
		for (UInt32 i = 0; i < n; ++i) {
			if (!ones[i].free || ones[i].distance < 0.0f) {
				continue;
			}
			bool taken = false;
			for (UInt32 k = 0; k < picked && !taken; ++k) {
				taken = out[k] == i;
			}
			if (taken) {
				continue;
			}
			const bool sooner = best < 0 || (!ones[i].seen && ones[best].seen) ||
			                    (ones[i].seen == ones[best].seen && ones[i].distance > ones[best].distance);
			if (sooner) {
				best = static_cast<int>(i);
			}
		}
		if (best < 0) {
			break;
		}
		out[picked++] = static_cast<UInt32>(best);
	}
	return picked;
}

// The remembered one to bring back: the farthest, one not comparable (in
// another space) before all; with `seenToo` false only one out of sight (or
// in another space); -1 when none.
inline int PickBack(const CapOne* ones, UInt32 n, bool seenToo = true) {
	int best = -1;
	for (UInt32 i = 0; i < n; ++i) {
		if (!seenToo && ones[i].seen && ones[i].distance >= 0.0f) {
			continue;
		}
		if (best < 0) {
			best = static_cast<int>(i);
			continue;
		}
		const bool farther = ones[best].distance >= 0.0f &&
		                     (ones[i].distance < 0.0f || ones[i].distance > ones[best].distance);
		if (farther) {
			best = static_cast<int>(i);
		}
	}
	return best;
}

// The co-save record 'WCAP': the remembered ones, four bytes each.
inline constexpr UInt32 kCapRecordType = 0x57434150;  // 'WCAP'
inline constexpr UInt32 kCapRecordVersion = 1;
inline constexpr UInt32 kCapImageMost = 4 * kCapHeldMost;

inline UInt32 CapImage(const CapState& s, UInt8* out, UInt32 capacity) {
	UInt32 n = 0;
	for (UInt32 i = 0; i < s.count && 4 * (n + 1) <= capacity; ++i, ++n) {
		const UInt32 id = s.held[i];
		out[4 * n] = static_cast<UInt8>(id);
		out[4 * n + 1] = static_cast<UInt8>(id >> 8);
		out[4 * n + 2] = static_cast<UInt8>(id >> 16);
		out[4 * n + 3] = static_cast<UInt8>(id >> 24);
	}
	return 4 * n;
}

// The remembered ones of a save, each ID as the load order has it now; one
// that does not resolve is left out. Returns how many were read.
inline UInt32 ReadCapImage(CapState& s, const UInt8* in, UInt32 length, bool (*resolve)(UInt32, UInt32&)) {
	s = CapState{};
	for (UInt32 at = 0; at + 4 <= length && s.count < kCapHeldMost; at += 4) {
		const UInt32 saved = static_cast<UInt32>(in[at]) | (static_cast<UInt32>(in[at + 1]) << 8) |
		                     (static_cast<UInt32>(in[at + 2]) << 16) | (static_cast<UInt32>(in[at + 3]) << 24);
		UInt32 id = 0;
		if (resolve(saved, id)) {
			NoteHeld(s, id);
		}
	}
	return s.count;
}

}  // namespace walkers
