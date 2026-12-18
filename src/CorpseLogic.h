#pragma once

// Ended walkers' bodies taken out of the world (Nadi, 2026-11-14: "viele
// walker leichen ... liegen ewig, kostet performance", "go A + B"). Nothing
// took them away before: a walker made by the corpse swap is a PlaceAtMe
// reference, which the engine never removes (CS wiki PlaceAtMe; DeleteReference
// refuses actors); a spawned one goes only when its cell resets. A body
// ended for good is disabled once the player is CorpseUnits away - out of
// his sight, so none vanishes before his eyes; one that carries the fallen's
// things (a risen walker) only at CorpseLootUnits. Only references made in
// the game (FF...) - the ones nothing else removes: a placed spawn goes at
// its cell's reset (a disabled placed reference might stay disabled through
// it - not read, so not touched), and the pools' walkers (sieges, camps,
// held dungeons - the ESP's references) are put back by their own
// bookkeeping. Walkers that will get up again are left alone.

#include "Types.h"

namespace walkers {

// [Corpses] in OblivionWalkers.ini.
struct CorpseSettings {
	bool enabled = true;            // Enabled
	float units = 4000.0f;          // CorpseUnits
	float lootUnits = 8000.0f;      // CorpseLootUnits
	float countSeconds = 60.0f;     // LogSeconds: how often the count is logged (A)
	// MostLying (Nadi, 2026-12-18: "ja 30"): with more ended bodies lying
	// around the player the farthest go, in his sight too. Measured the same
	// day (docs/walkers-spec.md, Performance): a horde's frame goes with the
	// bodies lying in its heap - 99 ms with 176 of them. 0: no limit - the
	// default since the measurement of the same day refuted that reading
	// (30 against 143 bodies lying: 50.4 against 49.0 ms; Nadi: "go").
	UInt32 mostLying = 0;
};

// The bodies taken out in one look (a console line each).
inline constexpr UInt32 kCorpsesALook = 5;

struct CorpseFacts {
	bool dead = false;
	bool disabled = false;
	bool waiting = false;     // on the list to get up again
	bool made = false;        // made in the game (an FF... reference)
	bool carriesLoot = false; // risen from someone: his things on it
	float distance = -1.0f;   // from the player, -1 not known (another worldspace, no 3D)
	float lyingSeconds = 0.0f; // seen lying ended for this long (LyingAges)
};

// How long each body has been seen lying ended, look by look. A walker that
// will get up again lies "ended" for its first looks, until the death's
// handling has put it on the waiting list (harness cap-crowd, 2026-12-18:
// ten of sixty just killed were taken before they could rise): only a body
// lying kCorpseSettledSeconds may go for MostLying.
inline constexpr UInt32 kLyingAgesMost = 256;
inline constexpr float kCorpseSettledSeconds = 10.0f;
struct LyingAges {
	UInt32 ids[kLyingAgesMost] = {};
	float seconds[kLyingAgesMost] = {};
	UInt32 count = 0;
};

// A body lying at this look, `dt` after the last: its time in `last` plus
// dt, 0 when it was not there; noted in `next` (a full table notes no more,
// such a body stays at 0).
inline float NoteLying(LyingAges& next, const LyingAges& last, UInt32 id, float dt) {
	float seconds = 0.0f;
	for (UInt32 i = 0; i < last.count; ++i) {
		if (last.ids[i] == id) {
			seconds = last.seconds[i] + dt;
			break;
		}
	}
	if (next.count >= kLyingAgesMost) {
		return 0.0f;
	}
	next.ids[next.count] = id;
	next.seconds[next.count++] = seconds;
	return seconds;
}

// A reference made in the game (PlaceAtMe): its ID's load index is FF.
inline bool MadeInGame(UInt32 refId) { return (refId >> 24) == 0xFF; }

// Whether the body goes now.
inline bool CorpseGoes(const CorpseSettings& s, const CorpseFacts& f) {
	if (!s.enabled || !f.made || !f.dead || f.disabled || f.waiting || f.distance < 0.0f) {
		return false;
	}
	return f.distance >= (f.carriesLoot ? s.lootUnits : s.units);
}

// Whether the body counts among those lying (the log's count): ended, in
// the world.
inline bool CorpseLies(const CorpseFacts& f) { return f.dead && !f.disabled && !f.waiting; }

// The bodies above MostLying that go now, in sight too: of the ones lying in
// the player's space (their distance known) the ones lying longest, of two
// as long the farther, that nothing else keeps - made in the game, lying
// kCorpseSettledSeconds, not carrying the fallen's things (those stay to be
// looted; they count). Their indices into `out`, at most `outMost` and
// kCorpsesALook.
inline UInt32 PickCorpsesOver(const CorpseSettings& s, const CorpseFacts* facts, UInt32 n, UInt32* out,
                              UInt32 outMost) {
	if (!s.enabled || s.mostLying == 0) {
		return 0;
	}
	UInt32 lying = 0;
	for (UInt32 i = 0; i < n; ++i) {
		lying += CorpseLies(facts[i]) && facts[i].distance >= 0.0f ? 1u : 0u;
	}
	UInt32 want = lying > s.mostLying ? lying - s.mostLying : 0;
	want = want > kCorpsesALook ? kCorpsesALook : want;
	want = want > outMost ? outMost : want;
	UInt32 picked = 0;
	while (picked < want) {
		int best = -1;
		for (UInt32 i = 0; i < n; ++i) {
			const CorpseFacts& f = facts[i];
			if (!CorpseLies(f) || !f.made || f.carriesLoot || f.distance < 0.0f ||
			    f.lyingSeconds < kCorpseSettledSeconds) {
				continue;
			}
			bool taken = false;
			for (UInt32 k = 0; k < picked && !taken; ++k) {
				taken = out[k] == i;
			}
			const bool sooner = best < 0 || f.lyingSeconds > facts[best].lyingSeconds ||
			                    (f.lyingSeconds == facts[best].lyingSeconds && f.distance > facts[best].distance);
			if (!taken && sooner) {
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

}  // namespace walkers
