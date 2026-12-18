#pragma once

// The rise's decisions, process-free: who waits after a death, how the
// waiting clocks run while their cells are loaded, and the co-save image of
// the list (docs/walkers-spec.md, 4.1). Rise.cpp reads the engine and calls
// in here; the tests run every flow without a game.

#include <algorithm>
#include <cstring>

#include "AggressionLogic.h"
#include "BandLogic.h"
#include "BanishLogic.h"
#include "Bytes.h"
#include "CampLogic.h"
#include "CorpseLogic.h"
#include "DaedricDisguiseLogic.h"
#include "DisguiseLogic.h"
#include "CapLogic.h"
#include "CrowdLogic.h"
#include "MarchWeatherLogic.h"
#include "DungeonSiteLogic.h"
#include "EndLogic.h"
#include "GrabLogic.h"
#include "GuardLogic.h"
#include "HeadshotLogic.h"
#include "HordeLogic.h"
#include "KindLogic.h"
#include "MissingLogic.h"
#include "NewsLogic.h"
#include "NecroLogic.h"
#include "OnboardingLogic.h"
#include "NightLogic.h"
#include "SafeguardLogic.h"
#include "SiegeLogic.h"
#include "Types.h"
#include "WalkerLooks.h"

namespace walkers {

// [Rise] in OblivionWalkers.ini.
struct RiseSettings {
	bool enabled = true;
	float afterSeconds = 20.0f;
	float jitterSeconds = 10.0f;
	UInt32 chancePercent = 100;
	bool onlyGeneric = true;
	// Only people of a playable race (men, mer and the beast folk): a Dremora
	// or a Golden Saint is a person to the engine too, and no zombie.
	bool onlyPlayableRaces = true;
	// Narrower still: only the four human races (Imperial, Breton, Nord,
	// Redguard). Nadi, 2026-10-23: an extra option, off by default.
	bool onlyHumans = false;
	// [Rise] NoRiseInCities (Nadi, 2026-11-04: the gap of 7a, "keine Walker in
	// Städten", built off by default): nobody killed in a city's streets
	// rises - the safeguard raises them instead once it is safe.
	bool noRiseInCities = false;
	// The risen one gets a clone of his base record before he gets up (the
	// record that will carry the zombie race, 4.1 step 3) - a proof switch
	// until the race exists, so default off.
	bool cloneBase = false;
	// With the clone: its race becomes the ESP's Walker race
	// (OblivionWalkers.esp, tools/esp-write.py), when the ESP is loaded.
	bool zombieRace = true;
	// Seconds after the raise before the risen one's 3D is built anew from
	// the clone (xOBSE's Update3D) so the race shows - after the get-up,
	// which Resurrect plays on the old model. 0: at once.
	float lookAfterSeconds = 3.0f;
	// The fallen rises as the game's own zombie (Nadi, 2026-10-23 evening):
	// a Walker creature of the ESP placed on the corpse, the corpse hidden,
	// the zombie dropped, the items moved over, the zombie raised at the
	// spot. 0: the person himself gets up (the clone and race paths above).
	bool asCreature = true;
	// Seconds between dropping the placed zombie and raising it: its ragdoll
	// settles where the man lay, and the get-up starts from there.
	float dropSeconds = 1.5f;
	// Seconds the walker lies in the corpse's place, seen, before it gets up
	// (Nadi, 2026-10-24: it should take the corpse's place, then get up).
	float lieSeconds = 1.0f;
	// [Rise] MatchCorpse (PoseLogic.h): 0 the walker lies where it fell, 1
	// moved and turned onto the corpse's spot, 2 every bone in the corpse's
	// pose, settled, then placed. Nadi, 2026-10-25: both, the pose by
	// default; the place (1) by default while the pose alone did not hold;
	// the settled pose (2) again once settle-then-place held (13:31); the
	// place (1) again after the settling pose and the corpse pushed each
	// other (13:48) - until the two ragdolls cannot collide; the settled pose
	// (2) once they could not (KeepCorpseApart, the runs of 18:06 and 18:09:
	// 4 units off the corpse's spot both times).
	UInt8 matchCorpse = 2;
	// [Rise] SettleSeconds: with MatchCorpse=2, how long the walker lies
	// unseen in the corpse's pose before it is moved onto the corpse's place.
	// 0: shown the frame after its pose, no second placement - but the
	// freshly laid pose can still slide while it is seen (25 units in one
	// run of four, 2026-10-25 19:54). 1.5, the default again (Nadi: no gap,
	// "keine Luecke"): the corpse lies seen all the while, and the two change
	// places in one frame.
	float settleSeconds = 1.5f;
	// [Rise] HideCorpseAtPose: a test switch, off - the corpse disabled when
	// the walker is laid into its place rather than at the reveal, so the two
	// ragdolls cannot collide while the walker settles (the suspect for its
	// drift, 2026-10-25). The picture then shows neither for a moment.
	bool hideCorpseAtPose = false;
	// [Rise] KeepCorpseApart: the corpse's ragdoll bodies moved into the
	// walker's collision group the moment the walker's model exists, so the
	// unseen walker falls and settles through the corpse instead of being
	// pushed off it (ApartLogic.h). On since the runs of 2026-10-25 18:04 to
	// 18:09 (Nadi: go).
	bool keepCorpseApart = true;
	// [Rise] SoundAtGetUpPercent: the walker dies unseen without its death
	// sound (SoundLogic.h); this often in 100 the sound it would have made
	// plays as it gets up (Nadi, 2026-10-26: "der sound kann kommen aber erst
	// wenn sie daliegen und aufstehen", then "percentage chance ... 60").
	// 0: it always gets up silent.
	UInt32 soundAtGetUpPercent = 60;
	// [Rise] HoldDeathSound: a test switch, on - the unseen kill's death sound
	// held back (SoundLogic.h). Off: the engine plays it, as before 2026-10-26
	// (the control of the sound recording).
	bool holdDeathSound = true;
	// [Horde] (4.11, HordeLogic.h): the walkers out of combat drift in
	// groups. On since the runs of 2026-10-26 09:24 and 09:28 held.
	HordeSettings horde = [] {
		HordeSettings on;
		on.enabled = true;
		return on;
	}();
	// [Guards] (4.11b, GuardLogic.h): guards out of a city's gate against the
	// walkers there - Nadi, 2026-10-26: no extra stats, HealthFactor times a
	// walker's health, one for every ZombiesPerGuard walkers.
	GuardSettings guards;
	// [Safeguard] (4.11b, SafeguardLogic.h): whoever the walkers kill gets up
	// again once it is safe - on by default (Nadi, 2026-10-26).
	SafeguardSettings safeguard;
	// [News] (4.9, NewsLogic.h): the Black Horse Courier's broadsheets in the
	// inns and the Courier's office carry the walkers' news - Nadi,
	// 2026-10-26: the vanilla broadsheets only, "attacked" = guards out at
	// the gate.
	NewsSettings news;
	// [Siege] (4.12, SiegeLogic.h): a city besieged before one gate, its
	// doors locked until it is over.
	SiegeSettings siege;
	// [Grab] (4.19, GrabLogic.h): a walker's hit may grab an arm - Nadi,
	// 2026-10-28: the bites the player takes settable, 3 by default.
	GrabSettings grab;
	// [Zombies] Walk: the walkers never run (4.4) - a run their AI asks for
	// becomes a walk, every frame, on the HighProcess movement flags.
	bool walkOnly = true;
	// [Zombies] HealthPercent: 1 to 100 percent of the walker records'
	// health, written on the records in memory at the start (4.5) - never
	// per reference, so no save carries a scaled value.
	UInt32 healthPercent = 15;
	// [Zombies] NoLoot: a dead walker cannot be activated - no container
	// opens (Nadi, 2026-10-24; the engine's SetDestroyed on the corpse, which
	// the CS wiki gives as "prevents the actor from being activated for
	// conversation, looting, or pick pocketing"). Never a risen one
	// (BlocksLoot).
	bool noLoot = true;
	// [Zombies] BlockMooResurrect: a dead walker loses the token and the brain
	// Maskar's Oblivion Overhaul gives zombies, so MOO does not raise it again
	// (MooLogic.h) - MOO's own ini_zombie_resurrect can stay as it is.
	bool blockMooResurrect = true;
	// [Zombies] NoLevelingXP: a walker's death gives Maskar's Ultimate
	// Leveling no experience (LevelingLogic.h).
	bool noLevelingXp = true;
	// [Zombies] NoSkillGain: blows on and from walkers train no skill
	// (SkillLogic.h, 4.3) - on by default (Nadi, 2026-10-23).
	bool noSkillGain = true;
	// [Zombies] SpeedMultiplier and SpeedRandomPercent: the walkers' pace,
	// spread over the walker records (ReplaceLogic.h WalkerSpeed).
	float speedMultiplier = 1.0f;
	UInt32 speedRandomPercent = 30;
	// [Zombies] FamePerKills: a point of fame for every this many walkers
	// the player cuts down (28 Days gave one per 50). 0, the default (Nadi,
	// 2026-10-24 evening): no fame.
	UInt32 famePerKills = 0;
	// [Zombies] AvoidChapels (4.7): nobody rises in a chapel - 28 Days' safe
	// zones (IsChapelCell).
	bool avoidChapels = true;
	// [Zombies] RenameToWalker and Name (4.2): the walkers' name - written on
	// the ESP's walker records at the start; 0: the game's "Zombie".
	// RenameVanilla: the game's and the mods' zombies too, every "Zombie" in a
	// creature's name becomes Name (RenamedZombie). In memory only.
	bool renameToWalker = true;
	char walkerName[32] = "Walker";
	bool renameVanilla = false;
	// [Zombies] DieOnlyBeheaded, RiseAgainSeconds, RiseAgainJitterSeconds
	// (4.17, EndLogic.h): a walker gets up again until its head is off.
	EndSettings end;
	// [Headshots] (4.17b, HeadshotLogic.h): arrows in the head, spell bolts at
	// it, a spell's overkill and fire end a walker as a lost head does.
	HeadshotSettings headshots;
	// [Corpses] (CorpseLogic.h): ended walkers' bodies taken out of the world
	// out of the player's sight, and how many lie counted in the log.
	CorpseSettings corpses;
	// [Night] (4.20.5, NightLogic.h): nights are worse.
	NightSettings night;
	// [Daedra] (4.22, KindLogic.h): who comes - the spawn replacement and
	// the rise follow it.
	InvaderSettings invaders;
	// [Daedra] Mode and the bands out of the gates (4.22 step 3, 4.24;
	// BandLogic.h).
	BandSettings bands;
	// [Daedra] BanishSeconds, BanishShader (4.22a step 5b, BanishLogic.h):
	// the plugin's dead Daedra back to Oblivion.
	BanishSettings banish;
	// [Survivors] (4.20.6, CampLogic.h): the survivors' camps.
	CampSettings camps;
	// [Zombies] SlowAggression, SlowAggressionLevel, SlowAggressionSecondsMin, SlowAggressionSecondsMax, SlowAggressionUnits
	// (4.21, AggressionLogic.h).
	SlowAggressionSettings slowAggression;
	// 4.20.1 walker blood as a disguise.
	DisguiseSettings disguise;
	// 4.22 idea 7: the Daedric disguise ([Disguise] Daedric...).
	DaedricSettings daedric;
	// 4.22 idea 9: the marching weather ([Daedra] MarchWeather...).
	MarchWeatherSettings march;
	// [Crowd] (CrowdLogic.h): a crowd tells the game its scene is complex.
	CrowdSettings crowd;
	// [Walkers] MostAtOnce (CapLogic.h): the most walkers around the player.
	CapSettings cap;
	// [Dungeons] OnlyChosen (4.20.7; Nadi, 2026-11-13: the player chooses,
	// all candidates the default): 1 keeps the chosen dungeons only.
	bool dungeonsOnlyChosen = false;
	// [Dungeons] the held places' situation (4.20.7, DungeonSiteLogic.h).
	DungeonSiteSettings dungeons;
	// [Dungeons] TestSite (INI only, a test switch; harness/dungeon-refuge.txt):
	// the candidate named so is the first site, a refuge of PeopleMax.
	char dungeonsTestSite[48] = {};
	// [Dungeons] TestSiteState (INI only): 1 a refuge, 2 besieged, 3 to clear, 4 a walker dungeon.
	UInt32 dungeonsTestSiteState = 1;
	// [Debug] StepTiming (INI only, a test switch; TimingLogic.h): each step
	// of the tick timed, the means logged every 10 s.
	bool stepTiming = false;
	// [Debug] CombatTrace (INI only, a test switch; CombatTraceLogic.h): whom
	// the actors within 4000 units of the player fight, logged as it changes.
	bool combatTrace = false;
	// [Debug] PoolProbe (INI only, a test switch; PoolProbeLogic.h): every
	// frame pool 12's free-list head and its next checked under the heap's
	// lock; the first broken link logged with the plugin's last console lines.
	bool poolProbe = false;
	// [Debug] CombatGuardFrames (INI only; CombatGuardLogic.h): a StopCombat
	// this many frames after a StartCombat on the same actor is held back;
	// 0 the guard off. The gaps are logged (measured 2026-11-24).
	UInt32 combatGuardFrames = 10;
	// [Debug] TestLinkPage (INI only, a test switch; LinkLogic.h LinkPageTest):
	// seconds after a load at which LINK's page of the plugin is shown, 0 never.
	float testLinkPage = 0.0f;
	// [Debug] SampleLine (INI only): the verb of the console lines looked
	// inside (SamplerLogic.h), e.g. SetStage; empty: none. Needs StepTiming=1.
	char sampleLine[24] = {};
	// [Onboarding] Show and TestAnswers (4.24a, OnboardingLogic.h).
	OnboardingSettings onboarding;
	// [Necromancers] but Mode (4.23 B, NecroLogic.h; Mode is invaders.necromancers).
	NecroSettings necro;
	char necroTestHome[48] = {};  // [Necromancers] TestHome (INI only, a test switch; Necro.h)
	float necroTestBandsSeconds = 0.0f;  // [Necromancers] TestBandsSeconds (INI only, a test switch; Necro.cpp)
	char necroTestFight[16] = {};  // [Necromancers] TestFight (INI only, a test switch; NecroLogic.h)
	// [Disguise] Test (harness/disguise.txt): the dialog offered 25 s after the load, the probes logged.
	bool disguiseTest = false;
};

// HighProcess movement flags (+0x1FC; xOBSE GameProcess.h kMovement_Walk
// 0x100, kMovement_Run 0x200; the actor's speed follows them - OBVR's slow
// approach reads the same, 2026-10-09): a run turned into a walk, anything
// else kept.
inline constexpr UInt16 kMovementWalk = 0x0100;
inline constexpr UInt16 kMovementRun = 0x0200;

inline UInt16 WalkInsteadOfRun(UInt16 flags) {
	return (flags & kMovementRun) != 0 ? static_cast<UInt16>((flags & ~kMovementRun) | kMovementWalk) : flags;
}

// The creature path's one swap in flight, stepped by the frame tick:
// placed (the walker asked for, its reference not yet seen), loading (the
// reference is there, its model still on the way - Nadi's game of
// 2026-10-23 20:57 took more than two seconds for a zombie's first load),
// dropped (the model is there and the walker made unseen and killed in that
// very frame, before its AI takes a step; its ragdoll settles unseen beside
// the corpse, which still lies there), posed (laid into the corpse's place
// and pose, still unseen - PoseLogic.h), lying (the two changed places: the
// corpse hidden, the walker shown where it lay, LieSeconds before it gets
// up - Nadi, 2026-10-24: the walker fell onto the spot from above, it should
// take the corpse's place instead), done. A kill before the model exists leaves a "dead" walker sliding at
// walking speed (the trace of 2026-10-24 07:10: 400 units/s in a line), so
// the kill waits for the model.
enum class SwapStage : UInt8 { Placed, Loading, Dropped, Posed, Lying, Done };

struct Swap {
	bool active = false;
	SwapStage stage = SwapStage::Placed;
	UInt32 corpseId = 0;
	UInt32 zombieId = 0;
	UInt32 walkerBase = 0;
	float x = 0.0f;  // where the man lay
	float y = 0.0f;
	float z = 0.0f;
	float seconds = 0.0f;  // in the stage
	// The walkers of this base that existed before the PlaceAtMe: the new one
	// is the first not among them. Identity, not distance - the engine puts a
	// placed creature where it likes in an exterior (Nadi's game, 2026-10-23
	// 21:23: a few metres off, outside any radius).
	UInt32 known[16] = {};
	UInt32 knownCount = 0;
};

inline constexpr UInt32 kSwapKnownMost = 16;

// The walkers among the actors of one walk of the process lists: those whose
// base is one of `bases`, each once (an actor may stand on two lists), at
// most `most`, in reference order. Every kind at once - a walk of its own per
// kind, 16 each, missed the rest of a horde (2026-10-26).
inline constexpr UInt32 kKeepWalkersMost = 1024;

inline UInt32 KeepWalkers(const UInt32* ids, const UInt32* baseIds, UInt32 n, const UInt32* bases, UInt32 baseCount,
                          UInt32* out, UInt32 most) {
	UInt32 found[kKeepWalkersMost];
	UInt32 count = 0;
	for (UInt32 i = 0; i < n && count < kKeepWalkersMost; ++i) {
		for (UInt32 b = 0; b < baseCount; ++b) {
			if (baseIds[i] == bases[b]) {
				found[count++] = ids[i];
				break;
			}
		}
	}
	std::sort(found, found + count);
	const UInt32 unique = static_cast<UInt32>(std::unique(found, found + count) - found);
	const UInt32 kept = unique < most ? unique : most;
	for (UInt32 i = 0; i < kept; ++i) {
		out[i] = found[i];
	}
	return kept;
}

// Whether `baseId` is one of the walker bases, `sorted` ascending (a binary
// search: every actor of the high process list asks each frame).
inline bool IsWalkerBase(const UInt32* sorted, UInt32 count, UInt32 baseId) {
	return std::binary_search(sorted, sorted + count, baseId);
}

inline void NoteKnownWalkers(Swap& swap, const UInt32* refs, UInt32 count) {
	swap.knownCount = 0;
	for (UInt32 i = 0; i < count && swap.knownCount < kSwapKnownMost; ++i) {
		swap.known[swap.knownCount++] = refs[i];
	}
}

inline bool IsKnownWalker(const Swap& swap, UInt32 ref) {
	for (UInt32 i = 0; i < swap.knownCount; ++i) {
		if (swap.known[i] == ref) {
			return true;
		}
	}
	return false;
}

// The first of `refs` not known before the placement; 0 when all are.
inline UInt32 NewWalkerAmong(const Swap& swap, const UInt32* refs, UInt32 count) {
	for (UInt32 i = 0; i < count; ++i) {
		if (refs[i] != 0 && !IsKnownWalker(swap, refs[i])) {
			return refs[i];
		}
	}
	return 0;
}

enum : UInt32 {
	kSwapWait = 0,      // nothing this frame
	kSwapFound = 1,        // the walker's reference is there, its model on the way
	kSwapDropUnseen = 2,   // its model is there: make it unseen and kill it this frame, the corpse stays
	kSwapPose = 64,        // the ragdoll settled: lay the unseen walker into the corpse's place or pose (MatchCorpse)
	kSwapPlace = 128,      // SettleSeconds after the pose: the settled walker onto the corpse's place, and the reveal
	kSwapReveal = 32,      // a frame on, its bones moved: hide the corpse, show the walker, move the items over
	kSwapGaveUp = 4,    // no reference appeared in time: the man gets up as himself
	kSwapRaise = 8,     // it lay long enough in the corpse's place: raise it
	kSwapAbandon = 16,  // the model never came: hide the walker, the man gets up as himself
};
inline constexpr float kSwapFindSeconds = 2.0f;
inline constexpr float kSwapLoadSeconds = 15.0f;

// One frame of `dt` seconds; `zombieFound` is the new walker's reference ID
// near the corpse (0 while none exists), `zombieHas3D` whether the walker's
// model is in the world. The swap ends with kSwapRaise, kSwapGaveUp or
// kSwapAbandon.
inline UInt32 StepSwap(Swap& swap, float dt, UInt32 zombieFound, bool zombieHas3D, float dropSeconds,
                       float settleSeconds, float lieSeconds) {
	if (!swap.active) {
		return kSwapWait;
	}
	swap.seconds += dt;
	if (swap.stage == SwapStage::Placed) {
		if (zombieFound != 0) {
			swap.zombieId = zombieFound;
			swap.stage = SwapStage::Loading;
			swap.seconds = 0.0f;
			return kSwapFound;
		}
		if (swap.seconds >= kSwapFindSeconds) {
			swap.active = false;
			swap.stage = SwapStage::Done;
			return kSwapGaveUp;
		}
		return kSwapWait;
	}
	if (swap.stage == SwapStage::Loading) {
		if (zombieHas3D) {
			swap.stage = SwapStage::Dropped;
			swap.seconds = 0.0f;
			return kSwapDropUnseen;
		}
		if (swap.seconds >= kSwapLoadSeconds) {
			swap.active = false;
			swap.stage = SwapStage::Done;
			return kSwapAbandon;
		}
		return kSwapWait;
	}
	if (swap.stage == SwapStage::Dropped && swap.seconds >= dropSeconds) {
		swap.stage = SwapStage::Posed;
		swap.seconds = 0.0f;
		return kSwapPose;
	}
	// With SettleSeconds (MatchCorpse=2) the posed walker is left unseen that
	// long for its joints to settle the corpse's pose into one they hold (the
	// pose alone turned 46 to 83 degrees within three seconds), then moved and
	// turned whole onto the corpse's place - and the two change places in
	// that frame, so the corpse is gone before the next physics step could
	// push the walker off (harness 2026-10-25 13:31: 1 unit off with the
	// corpse gone, 9 to 46 with it lying on). The walker moves little then,
	// so its nodes catching up a step later is not seen. Without a settle,
	// one frame between the place and the reveal: the walker moves from where
	// it fell, and its nodes follow with the next physics step.
	if (swap.stage == SwapStage::Posed) {
		if (settleSeconds > 0.0f) {
			if (swap.seconds < settleSeconds) {
				return kSwapWait;
			}
			swap.stage = SwapStage::Lying;
			swap.seconds = 0.0f;
			return kSwapPlace;
		}
		swap.stage = SwapStage::Lying;
		swap.seconds = 0.0f;
		return kSwapReveal;
	}
	if (swap.stage == SwapStage::Lying && swap.seconds >= lieSeconds) {
		swap.active = false;
		swap.stage = SwapStage::Done;
		return kSwapRaise;
	}
	return kSwapWait;
}

// [Rise] KeepCorpseApart: the corpse's ragdoll is moved out of the walker's
// way (ApartLogic.h) from the frame the walker's model exists - before it
// is dropped onto the corpse - until it takes, while the two have not yet
// changed places. Tried again each frame until done: the walker's bodies
// may not be in the world the first frame.
inline bool ApartDue(bool enabled, SwapStage stage, bool done) {
	return enabled && !done && (stage == SwapStage::Dropped || stage == SwapStage::Posed);
}

// One of the ESP's walkers by the caller's random number; 0 without any.
inline UInt32 PickWalker(const UInt32* bases, UInt32 count, UInt32 random) {
	return count == 0 ? 0u : bases[random % count];
}

// The ESP's records sit at local IDs from 0x800 (tools/esp-write.py): the
// race first, then the Walker creatures (WalkerLooks.h kWalkerLooks). The
// mod index is the ESP's load index at runtime.
inline constexpr UInt32 kZombieRaceLocalId = 0x800;
//
// Since 2026-10-28 (Nadi: "esl als erstes ... und als esp") the ESP may be
// ESL-flagged and loaded by OblivionESL as a light plugin: its forms are
// then 0xFE000000 | light index << 12 | local ID (OblivionESL's
// ESLInterface.h, read on GitHub googlepox/OblivionESL 2026-10-28). So the
// plugin keeps the ESP's place as the base its IDs build on: index << 24
// regular, OblivionESL's ESL_GetFormIDBase light, kNoEsp without the ESP.
// Every local ID the ESP uses lies in 0x800..0xFFF, the range a light
// plugin has (tools/esp-write.py checks it), so one mask of 0xFFF serves
// both ways - also for a regular plugin at index 0xFE.
inline constexpr UInt32 kNoEsp = 0xFFFFFFFF;
inline constexpr UInt32 kMaxEspLocalId = 0x952;  // the last grab idle (tools/esp-write.py)
inline constexpr UInt32 kEspLocalMask = 0x00000FFF;

inline UInt32 EspBaseOfIndex(UInt32 index) { return index > 0xFE ? kNoEsp : index << 24; }
inline UInt32 EspFormId(UInt32 base, UInt32 localId) {
	return base == kNoEsp ? 0u : base | (localId & kEspLocalMask);
}
inline bool IsEspForm(UInt32 base, UInt32 formId) {
	return base != kNoEsp && (formId & ~kEspLocalMask) == base;
}
inline UInt32 EspLocalOf(UInt32 /*base*/, UInt32 formId) { return formId & kEspLocalMask; }
inline UInt32 ZombieRaceFormId(UInt32 base) { return EspFormId(base, kZombieRaceLocalId); }

// Mod file names compare without case, as the engine's own list does; a
// name longer than a Windows path is no name.
inline bool SameModName(const char* a, const char* b) {
	for (UInt32 i = 0; i < 260; ++i) {
		char x = a[i];
		char y = b[i];
		if (x >= 'A' && x <= 'Z') {
			x = static_cast<char>(x - 'A' + 'a');
		}
		if (y >= 'A' && y <= 'Z') {
			y = static_cast<char>(y - 'A' + 'a');
		}
		if (x != y) {
			return false;
		}
		if (x == '\0') {
			return true;
		}
	}
	return false;
}

// A fallen actor as the death callback read him off the engine.
struct Fallen {
	UInt32 refId = 0;
	UInt32 baseId = 0;
	bool character = false;     // a Character reference: a person in the world, not a creature
	bool essential = false;     // the base's essential flag: he only fell unconscious
	bool generic = false;       // the base's no-low-level-processing flag, which the leveled
	                            // lists' people carry (719 of Oblivion.esm's 2482, the bandits
	                            // among them) and most named people do not
	bool racePlayable = false;  // his race's playable byte (TESRace+0x70)
	bool raceHuman = false;     // one of Oblivion.esm's four human races (IsHumanRace)
	bool inChapel = false;      // he fell in a chapel (IsChapelCell of his cell)
	bool headOff = false;       // OBVR cut his head off before the death (EndLogic.h HeadNotes)
	bool inCity = false;        // he fell in a city's streets (IsCityWorldspace)
	bool daedra = false;        // a Dremora (IsDremoraRace): never a walker, whatever the kind (4.22)
	bool nearNecro = false;     // near a necromancer's place or killed by his walkers (4.23 B step 6)
};

// Oblivion.esm's Dremora race (00038010, RACE "Dremora", read 2026-11-16;
// 4.22). Until 2026-11-16 this read 0003E9A6 - DremoraFaction's ID, no race:
// no Dremora was ever told by its race.
inline constexpr UInt32 kDremoraRace = 0x00038010;
inline bool IsDremoraRace(UInt32 raceId) { return raceId == kDremoraRace; }

// A chapel (4.7): a cell the Nine Divines own (Oblivion.esm's NineDivines
// faction, 000223BC - the city chapels, their halls and undercrofts), or one
// whose editor ID says "chapel" (Kvatch's, owned by nobody; Weynon Priory's,
// the Blades'; a mod's). Read off Oblivion.esm on 2026-10-24: 29 cells say
// chapel, 24 of them the Nine's or Kvatch's or Weynon's; the others are
// Cadlew Chapel (a crypt), the Brethren's chapel at Hackdirt, Newt Cave
// Chapels of Light and a dummy - no rise there either, except Cadlew
// Chapel: a crypt full of the dead, no chapel (Nadi, 2026-10-24 evening:
// "Cadlew Chapel ist eine Ausnahme"). A cell keeps its editor ID in the game
// (ExtraEditorID; xOBSE TESForm::GetEditorID).
inline constexpr UInt32 kNineDivinesFaction = 0x000223BC;

// `word` (lower case) somewhere in `text`, the case of `text` aside.
inline bool HasWord(const char* text, const char* word) {
	for (const char* p = text; *p != '\0'; ++p) {
		UInt32 i = 0;
		for (; word[i] != '\0'; ++i) {
			const char c = p[i];
			if ((c >= 'A' && c <= 'Z' ? c + 32 : c) != word[i]) {
				break;
			}
		}
		if (word[i] == '\0') {
			return true;
		}
	}
	return false;
}

// A city's streets: the worldspaces Oblivion.esm puts under Tamriel (WNAM
// 0000003C, read 2026-11-04) for the eight cities - the Imperial City's
// districts, its palace and the main quest's versions of two, Anvil's castle
// courtyard - not ruined Kvatch, the empty world nor the Thieves Guild's.
// An interior (a house) has no worldspace and is no street.
inline bool IsCityWorldspace(UInt32 worldFormId) {
	static constexpr UInt32 kCities[] = {
		0x0001C318, 0x0001C319, 0x0001C31A, 0x0001C31B, 0x0001C31C, 0x0001C31D, 0x0003633E, 0x00038D48,
		0x0002C107, 0x0002C108, 0x0002C109, 0x0002C10A, 0x0002C10B, 0x0002C10C, 0x0002C10D, 0x0002C10E,
		0x0002C10F, 0x0004A250, 0x0004A251,
	};
	for (UInt32 id : kCities) {
		if (id == worldFormId) {
			return true;
		}
	}
	return false;
}

inline bool IsChapelCell(const char* editorId, UInt32 ownerFormId) {
	if (ownerFormId == kNineDivinesFaction) {
		return true;
	}
	return editorId != nullptr && HasWord(editorId, "chapel") && !HasWord(editorId, "cadlew");
}

// None of ours spawns in a chapel (Nadi, 2026-10-24 evening: "nur keine von
// unser mod spawnen oder aufstehen lassen"): a live walker the frame tick
// first meets in a chapel - a spawn of a mod's list there, one a script
// placed - was made there and is taken out of the world, once. One met
// outside before walked in (after the player, through the door) and stays.
// Met is per session: one that walked in, saved and loaded in the chapel,
// counts as made there.
inline bool SpawnedInChapel(bool avoidChapels, bool inChapel, bool seenOutside, bool banishedAlready) {
	return avoidChapels && inChapel && !seenOutside && !banishedAlready;
}

// Oblivion.esm's human races: Imperial, Breton, Nord, Redguard (read off the
// RACE records on 2026-10-23). A mod's own human race does not count.
inline bool IsHumanRace(UInt32 raceId) {
	return raceId == 0x00000907 || raceId == 0x000224FC || raceId == 0x000224FD || raceId == 0x00000D43;
}

enum class DeathVerdict : UInt8 {
	Waits,            // on the list, the clock set
	Disabled,         // [Rise] Enabled=0
	NotAPerson,       // a creature, or no actor at all
	Essential,        // unconscious, not dead
	NotGeneric,       // OnlyGeneric=1 and the base is a named or quest person
	NotPlayableRace,  // OnlyPlayableRaces=1 and his race is not one a player can be
	NotHuman,         // OnlyHumans=1 and his race is not one of the four human ones
	AlreadyWaiting,   // the same reference died again before rising
	ChanceMissed,     // the ChancePercent roll
	InChapel,         // AvoidChapels=1 and he fell in a chapel
	HeadOff,          // OBVR cut his head off: no walker with a head from him
	InCity,           // NoRiseInCities=1 and he fell in a city's streets
	ListFull,         // kWaitingMost references wait already
	NotForInvaders,   // [Walkers] Mode 0: no walkers, or a Daedra fell (4.22, 4.24 MayRise)
	ZombiesOnly,          // [Walkers] Mode 1: the game's zombies only - the dead do not rise (4.24)
	FarFromNecromancers,  // 4.23 B step 6: no apocalypse, the necromancers on, far from them
};

inline const char* VerdictText(DeathVerdict verdict) {
	switch (verdict) {
		case DeathVerdict::Waits:
			return "waits to rise";
		case DeathVerdict::Disabled:
			return "stays down (Rise Enabled=0)";
		case DeathVerdict::NotAPerson:
			return "stays down (not a person)";
		case DeathVerdict::Essential:
			return "stays down (essential, only unconscious)";
		case DeathVerdict::NotGeneric:
			return "stays down (a named person, OnlyGeneric=1)";
		case DeathVerdict::NotPlayableRace:
			return "stays down (not of a playable race, OnlyPlayableRaces=1)";
		case DeathVerdict::NotHuman:
			return "stays down (not human, OnlyHumans=1)";
		case DeathVerdict::AlreadyWaiting:
			return "waits already";
		case DeathVerdict::ChanceMissed:
			return "stays down (the chance roll)";
		case DeathVerdict::InChapel:
			return "stays down (in a chapel, AvoidChapels=1)";
		case DeathVerdict::HeadOff:
			return "stays down (his head is off)";
		case DeathVerdict::InCity:
			return "stays down (in a city, NoRiseInCities=1 - the safeguard raises him)";
		case DeathVerdict::ListFull:
			return "stays down (the waiting list is full)";
		case DeathVerdict::NotForInvaders:
			return "stays down (Walkers Mode 0: no walkers, or a Daedra fell)";
		case DeathVerdict::ZombiesOnly:
			return "stays down (Walkers Mode 1: the game's zombies only)";
		case DeathVerdict::FarFromNecromancers:
			return "stays down (no apocalypse: the dead rise only near the necromancers, RiseWithin)";
	}
	return "?";
}

struct Waiting {
	UInt32 refId;
	UInt32 baseId;
	float secondsLeft;
	float missingSince = -1.0f;  // the game day it was first not found, -1 held (MissingLogic.h)
};

inline constexpr UInt32 kWaitingMost = 128;

struct WaitingList {
	Waiting entries[kWaitingMost] = {};
	UInt32 count = 0;
};

inline int FindWaiting(const WaitingList& list, UInt32 refId) {
	for (UInt32 i = 0; i < list.count; ++i) {
		if (list.entries[i].refId == refId) {
			return static_cast<int>(i);
		}
	}
	return -1;
}

// A death. `chanceRoll` is the caller's random number in 0..99, `jitterUnit`
// one in 0..1: the clock is AfterSeconds plus that share of JitterSeconds.
// A due rise put back for `seconds` (a swap already in flight takes one
// corpse at a time - the outdoor run of 2026-10-24 08:09 had a second man
// get up as himself instead). False when the list is full or he waits already.
inline bool Requeue(WaitingList& list, UInt32 refId, UInt32 baseId, float seconds) {
	if (list.count >= kWaitingMost || FindWaiting(list, refId) >= 0) {
		return false;
	}
	list.entries[list.count++] = Waiting{refId, baseId, seconds};
	return true;
}

// A waiting reference taken off the list (4.17: its head is off); false
// when it is not on it. The others keep their order.
inline bool Unlist(WaitingList& list, UInt32 refId) {
	const int at = FindWaiting(list, refId);
	if (at < 0) {
		return false;
	}
	for (UInt32 i = static_cast<UInt32>(at) + 1; i < list.count; ++i) {
		list.entries[i - 1] = list.entries[i];
	}
	--list.count;
	return true;
}

inline DeathVerdict NoteDeath(WaitingList& list, const RiseSettings& settings, const Fallen& fallen,
                              UInt32 chanceRoll, float jitterUnit) {
	if (!settings.enabled) {
		return DeathVerdict::Disabled;
	}
	if (!fallen.character) {
		return DeathVerdict::NotAPerson;
	}
	if (fallen.essential) {
		return DeathVerdict::Essential;
	}
	if (!MayRise(settings.invaders, fallen.daedra, fallen.nearNecro)) {
		// A Daedra never rises; with the necromancers the dead far from them stay down;
		// otherwise it is the walkers' switch: 0 none, 1 only the zombies.
		if (!fallen.daedra && settings.invaders.necromancers) {
			return DeathVerdict::FarFromNecromancers;
		}
		return fallen.daedra || settings.invaders.walkers == WalkersMode::Off ? DeathVerdict::NotForInvaders
		                                                                     : DeathVerdict::ZombiesOnly;
	}
	if (fallen.headOff) {
		return DeathVerdict::HeadOff;
	}
	if (settings.onlyGeneric && !fallen.generic) {
		return DeathVerdict::NotGeneric;
	}
	if (settings.onlyPlayableRaces && !fallen.racePlayable) {
		return DeathVerdict::NotPlayableRace;
	}
	if (settings.onlyHumans && !fallen.raceHuman) {
		return DeathVerdict::NotHuman;
	}
	if (settings.avoidChapels && fallen.inChapel) {
		return DeathVerdict::InChapel;
	}
	if (settings.noRiseInCities && fallen.inCity) {
		return DeathVerdict::InCity;
	}
	if (FindWaiting(list, fallen.refId) >= 0) {
		return DeathVerdict::AlreadyWaiting;
	}
	if (chanceRoll >= settings.chancePercent) {
		return DeathVerdict::ChanceMissed;
	}
	if (list.count >= kWaitingMost) {
		return DeathVerdict::ListFull;
	}
	const float unit = jitterUnit < 0.0f ? 0.0f : (jitterUnit > 1.0f ? 1.0f : jitterUnit);
	list.entries[list.count++] =
		Waiting{fallen.refId, fallen.baseId, settings.afterSeconds + settings.jitterSeconds * unit};
	return DeathVerdict::Waits;
}

// What the engine says of a waiting reference each frame.
enum class Presence : UInt8 {
	Gone,     // the ID is no actor any more: leaves the list, nobody rises
	Missing,  // not found right now - its cell freed (MissingLogic.h): kept, the clock stands
	Absent,   // held, but no 3D or not where the player is: the clock stands
	Present,  // in the world: the clock runs
};

// Where a reference stands, as the presence reads it: its cell, whether that
// is an interior (the cell's flag bit 0), an exterior's worldspace and the
// position on the ground.
struct Place {
	bool known = false;  // false: no cell read
	bool interior = false;
	UInt32 cell = 0;
	UInt32 world = 0;  // exteriors only
	float x = 0.0f;
	float y = 0.0f;
};

inline constexpr float kExteriorCellUnits = 4096.0f;

inline int ExteriorCellIndex(float units) {
	const float cells = units / kExteriorCellUnits;
	const int index = static_cast<int>(cells);
	return (cells < 0.0f && static_cast<float>(index) != cells) ? index - 1 : index;
}

// Whether `at` is in the cells the game runs around `player`: an interior
// only with the player in that very cell (the game keeps a left interior's
// 3D in its cell buffer - rise-after-away.txt 2026-10-27), an exterior in the
// player's worldspace within uGridsToLoad / 2 cells on both axes (5: two).
inline bool InPlayersCells(const Place& at, const Place& player, UInt32 gridsToLoad) {
	if (!at.known || !player.known || at.interior != player.interior) {
		return false;
	}
	if (at.interior) {
		return at.cell == player.cell;
	}
	if (at.world != player.world) {
		return false;
	}
	const int reach = static_cast<int>(gridsToLoad / 2);
	const int dx = ExteriorCellIndex(at.x) - ExteriorCellIndex(player.x);
	const int dy = ExteriorCellIndex(at.y) - ExteriorCellIndex(player.y);
	return dx <= reach && dx >= -reach && dy <= reach && dy >= -reach;
}

// A waiting reference's presence: missing without the reference; present with
// its 3D and in the player's cells; absent otherwise - its clock stands, so
// nothing is swapped or raised where the player is not.
inline Presence PresenceAt(bool exists, bool has3D, const Place& at, const Place& player, UInt32 gridsToLoad) {
	if (!exists) {
		return Presence::Missing;
	}
	return has3D && InPlayersCells(at, player, gridsToLoad) ? Presence::Present : Presence::Absent;
}

// One frame of `dt` seconds. The references whose clock ran out go to `due`
// (at most dueMost; any beyond that keep a clock of zero for the next frame)
// and leave the list; returns how many are due. The list keeps its order. A
// missing one stays until kForgetMissingDays have passed on `nowDays` (the
// game's clock in days, -1 not read).
template <typename PresentFn>
UInt32 TickWaiting(WaitingList& list, float dt, PresentFn present, UInt32* due, UInt32 dueMost,
                   float nowDays = -1.0f) {
	UInt32 dueCount = 0;
	UInt32 kept = 0;
	for (UInt32 i = 0; i < list.count; ++i) {
		Waiting entry = list.entries[i];
		const Presence where = present(entry.refId);
		if (where == Presence::Gone) {
			continue;
		}
		if (where == Presence::Missing) {
			if (KeepMissing(entry.missingSince, nowDays)) {
				list.entries[kept++] = entry;
			}
			continue;
		}
		entry.missingSince = -1.0f;
		if (where == Presence::Present) {
			entry.secondsLeft -= dt;
			if (entry.secondsLeft <= 0.0f) {
				if (dueCount < dueMost) {
					due[dueCount++] = entry.refId;
					continue;
				}
				entry.secondsLeft = 0.0f;
			}
		}
		list.entries[kept++] = entry;
	}
	list.count = kept;
	return dueCount;
}

// After the engine's Resurrect: when the engine counts him alive again and
// when he first moves off the spot where he lay - the get-up animation's
// length, read off the game (harness/rise-getup.txt). One watch at a time.
struct RisenWatch {
	UInt32 refId = 0;
	UInt32 startMs = 0;
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	bool aliveSeen = false;
	bool moveSeen = false;
	bool lookWanted = false;  // his base changed under him: build his 3D anew
	bool lookDone = false;
};

enum : UInt32 {
	kRisenAlive = 1,  // counted alive now
	kRisenMoved = 2,  // first off the spot now
	kRisenDone = 4,   // everything seen and done, or the watch's time is up
	kRisenLook = 8,   // now: build his 3D anew (LookAfterSeconds are over)
};
inline constexpr float kRisenMoveUnits = 8.0f;
inline constexpr UInt32 kRisenWatchMs = 15000;

inline UInt32 StepRisenWatch(RisenWatch& watch, bool dead, float x, float y, float z, UInt32 nowMs,
                             UInt32 lookAfterMs) {
	UInt32 events = 0;
	if (!watch.aliveSeen && !dead) {
		watch.aliveSeen = true;
		events |= kRisenAlive;
	}
	if (!watch.moveSeen) {
		const float dx = x - watch.x;
		const float dy = y - watch.y;
		const float dz = z - watch.z;
		if (dx * dx + dy * dy + dz * dz > kRisenMoveUnits * kRisenMoveUnits) {
			watch.moveSeen = true;
			events |= kRisenMoved;
		}
	}
	if (watch.lookWanted && !watch.lookDone && nowMs - watch.startMs >= lookAfterMs) {
		watch.lookDone = true;
		events |= kRisenLook;
	}
	const bool lookSettled = !watch.lookWanted || watch.lookDone;
	if ((watch.aliveSeen && watch.moveSeen && lookSettled) || nowMs - watch.startMs >= kRisenWatchMs) {
		events |= kRisenDone;
	}
	return events;
}

// Every raise - the rise again, the siege pool's, the safeguard's - watched
// until it walks off the spot where it lay (Nadi, 2026-11-10, Windows: risen
// walkers lay on the ground, twitched and did not get up; which raise it was
// is not known). One still on its spot after kStandWatchMs is told once in
// the log with what the game says of it then.
inline constexpr UInt32 kStandWatchMost = 32;
inline constexpr UInt32 kStandWatchMs = 20000;
inline constexpr float kStandMoveUnits = 16.0f;
// Its spot read this long after the raise - after a MoveTo (the siege
// pool's) has taken and the get-up's first shift is over.
inline constexpr UInt32 kStandSettleMs = 2000;

struct StandEntry {
	UInt32 refId = 0;
	const char* how = "";
	UInt32 startMs = 0;
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	bool placed = false;  // its spot read (kStandSettleMs after the raise)
	bool moved = false;   // off its spot since
	// The get-up's trail (NoteKnocked): the last knocked state seen, the
	// tries at the get-up (into 5), the falls back to down (5 to 3), and the
	// frames the walk rule rewrote its flags while it was down.
	int lastKnocked = -1;
	UInt16 tries = 0;
	UInt16 fallBacks = 0;
	UInt16 flipsDown = 0;
};

struct StandWatch {
	StandEntry entries[kStandWatchMost];
	UInt32 count = 0;
};

inline void DropStand(StandWatch& w, UInt32 i) {
	if (i >= w.count) {
		return;
	}
	for (UInt32 j = i + 1; j < w.count; ++j) {
		w.entries[j - 1] = w.entries[j];
	}
	--w.count;
}

inline void WatchStand(StandWatch& w, UInt32 refId, const char* how, UInt32 nowMs) {
	for (UInt32 i = 0; i < w.count; ++i) {
		if (w.entries[i].refId == refId) {
			DropStand(w, i);
			break;
		}
	}
	if (w.count == kStandWatchMost) {
		DropStand(w, 0);
	}
	StandEntry& e = w.entries[w.count++];
	e.refId = refId;
	e.how = how;
	e.startMs = nowMs;
	e.placed = false;
	e.moved = false;
	e.lastKnocked = -1;
	e.tries = 0;
	e.fallBacks = 0;
	e.flipsDown = 0;
}

inline StandEntry* FindStand(StandWatch& w, UInt32 refId) {
	for (UInt32 i = 0; i < w.count; ++i) {
		if (w.entries[i].refId == refId) {
			return &w.entries[i];
		}
	}
	return nullptr;
}

// The engine's knocked states (MiddleHighProcess +0x11C, its update
// 0x006545E0, read off the EXE 2026-11-11): 4 thrown, 3 down (the get-up
// idle looked for: "No 'GetUp' animation found for actor" when none), 5 the
// get-up playing (back to 3 when it stops before its end), 6 its blend out,
// 0 standing.
inline void NoteKnocked(StandEntry& e, int knocked) {
	if (knocked == 5 && e.lastKnocked != 5) {
		++e.tries;
	}
	if (knocked == 3 && e.lastKnocked == 5) {
		++e.fallBacks;
	}
	e.lastKnocked = knocked;
}

enum class StandVerdict : UInt8 { Waiting, Done };

// Watched the whole kStandWatchMs: a walker that moves may still lie - its
// body dragged or turned by the AI while the get-up is broken off (Nadi,
// 2026-11-10: "am boden liegen ... drehten sich"); whether it moved is kept.
inline StandVerdict StandStep(StandEntry& e, float x, float y, float z, UInt32 nowMs) {
	if (!e.placed) {
		if (nowMs - e.startMs >= kStandSettleMs) {
			e.placed = true;
			e.x = x;
			e.y = y;
			e.z = z;
		}
		return StandVerdict::Waiting;
	}
	const float dx = x - e.x;
	const float dy = y - e.y;
	const float dz = z - e.z;
	if (dx * dx + dy * dy + dz * dz > kStandMoveUnits * kStandMoveUnits) {
		e.moved = true;
	}
	return nowMs - e.startMs >= kStandWatchMs ? StandVerdict::Done : StandVerdict::Waiting;
}

// At the watch's end: stuck when it never left its spot, or the engine still
// holds it knocked (MiddleHighProcess::knockedState, 0 standing; -1 unread).
inline bool StandStuck(bool moved, int knocked) { return !moved || (knocked != 0 && knocked != -1); }

// A raise's get-up is left alone this long (rise-getup.txt measured the
// get-up some 2 to 3 s), however the knocked state reads.
inline constexpr UInt32 kGetUpGraceMs = 6000;

inline bool RaisedWithin(const StandWatch& w, UInt32 refId, UInt32 nowMs, UInt32 ms) {
	for (UInt32 i = 0; i < w.count; ++i) {
		if (w.entries[i].refId == refId && nowMs - w.entries[i].startMs < ms) {
			return true;
		}
	}
	return false;
}

// Getting up: raised lately, or knocked (any state but 0; -1 unread).
inline bool GettingUp(int knocked, bool raisedLately) { return raisedLately || (knocked != 0 && knocked != -1); }

// The walk rule (4.3: a run turned into a walk every frame) leaves a walker
// that gets up alone - its movement flags rewritten each frame while the
// get-up plays may be what stops it (2026-11-11, 13 walkers down at
// Whitmond Farm in Nadi's Windows log, knocked 3 and 6).
inline bool WalkRuleApplies(bool walkOnly, bool gettingUp) { return walkOnly && !gettingUp; }

// The co-save record: type "WAIT", version 2 - the count, then reference,
// base, seconds left and the missing day (version 1, before 2026-10-27:
// without it) per entry, little-endian like the engine's own.
inline constexpr UInt32 kWaitingRecordType = 0x57414954;
inline constexpr UInt32 kWaitingRecordVersion = 2;
inline constexpr UInt32 kWaitingEntryBytesV1 = 12;
inline constexpr UInt32 kWaitingEntryBytes = 16;
inline constexpr UInt32 kWaitingImageMost = 4 + kWaitingMost * kWaitingEntryBytes;

// Returns the bytes written, 0 when the image does not fit.
inline UInt32 WaitingImage(const WaitingList& list, UInt8* out, UInt32 capacity) {
	const UInt32 needed = 4 + list.count * kWaitingEntryBytes;
	if (capacity < needed) {
		return 0;
	}
	Put32(out, list.count);
	UInt32 at = 4;
	for (UInt32 i = 0; i < list.count; ++i) {
		const Waiting& entry = list.entries[i];
		UInt32 seconds = 0;
		UInt32 missing = 0;
		std::memcpy(&seconds, &entry.secondsLeft, sizeof(seconds));
		std::memcpy(&missing, &entry.missingSince, sizeof(missing));
		Put32(out + at, entry.refId);
		Put32(out + at + 4, entry.baseId);
		Put32(out + at + 8, seconds);
		Put32(out + at + 12, missing);
		at += kWaitingEntryBytes;
	}
	return at;
}

// Reads an image into `list` (emptied first). `resolve(id, out)` maps a saved
// reference ID to the loaded game's (xOBSE's ResolveRefID); an entry whose
// reference cannot be resolved is dropped. False when the image is cut short
// or claims more entries than the list holds; what was read before stays.
// `version` 1: twelve bytes an entry, nobody missing.
template <typename ResolveFn>
bool ReadWaitingImage(WaitingList& list, const UInt8* in, UInt32 length, ResolveFn resolve,
                      UInt32 version = kWaitingRecordVersion) {
	list.count = 0;
	if (length < 4) {
		return false;
	}
	const UInt32 entryBytes = version == 1 ? kWaitingEntryBytesV1 : kWaitingEntryBytes;
	const UInt32 count = Get32(in);
	if (count > kWaitingMost) {
		return false;
	}
	const bool whole = length >= 4 + count * entryBytes;
	const UInt32 readable = whole ? count : (length - 4) / entryBytes;
	UInt32 at = 4;
	for (UInt32 i = 0; i < readable; ++i, at += entryBytes) {
		UInt32 refId = 0;
		if (!resolve(Get32(in + at), refId)) {
			continue;
		}
		const UInt32 bits = Get32(in + at + 8);
		float seconds = 0.0f;
		std::memcpy(&seconds, &bits, sizeof(seconds));
		float missing = -1.0f;
		if (version != 1) {
			const UInt32 missingBits = Get32(in + at + 12);
			std::memcpy(&missing, &missingBits, sizeof(missing));
		}
		list.entries[list.count++] = Waiting{refId, Get32(in + at + 4), seconds, missing};
	}
	return whole;
}

// The walkers risen from a corpse. Nadi, 2026-10-24: they stay lootable
// whatever NoLoot says - the fallen's gear and quest items went over to them.
// Noted when the swap finds its placed walker, before the kill that drops it.
inline constexpr UInt32 kRisenMost = 256;

struct RisenSet {
	UInt32 ids[kRisenMost] = {};
	UInt32 count = 0;
};

inline bool IsRisen(const RisenSet& set, UInt32 refId) {
	for (UInt32 i = 0; i < set.count; ++i) {
		if (set.ids[i] == refId) {
			return true;
		}
	}
	return false;
}

// Full, the oldest goes: the likeliest to be gone from the world.
inline void NoteRisen(RisenSet& set, UInt32 refId) {
	if (refId == 0 || IsRisen(set, refId)) {
		return;
	}
	if (set.count == kRisenMost) {
		std::memmove(set.ids, set.ids + 1, (kRisenMost - 1) * sizeof(set.ids[0]));
		--set.count;
	}
	set.ids[set.count++] = refId;
}

// NoLoot takes a dead walker, never a risen one.
inline bool BlocksLoot(bool noLoot, bool isWalker, bool risen) { return noLoot && isWalker && !risen; }

// Drops those `exists(id)` no longer finds, the order of the rest kept;
// returns how many went.
template <typename ExistsFn>
UInt32 KeepRisen(RisenSet& set, ExistsFn exists) {
	UInt32 kept = 0;
	for (UInt32 i = 0; i < set.count; ++i) {
		if (exists(set.ids[i])) {
			set.ids[kept++] = set.ids[i];
		}
	}
	const UInt32 gone = set.count - kept;
	set.count = kept;
	return gone;
}

// The co-save record of the risen: the count, then each reference ID.
inline constexpr UInt32 kRisenRecordType = 0x5249534E;  // 'RISN'
inline constexpr UInt32 kRisenRecordVersion = 1;
inline constexpr UInt32 kRisenImageMost = 4 + kRisenMost * 4;

// Returns the bytes written, 0 when the image does not fit.
inline UInt32 RisenImage(const RisenSet& set, UInt8* out, UInt32 capacity) {
	const UInt32 needed = 4 + set.count * 4;
	if (capacity < needed) {
		return 0;
	}
	Put32(out, set.count);
	for (UInt32 i = 0; i < set.count; ++i) {
		Put32(out + 4 + i * 4, set.ids[i]);
	}
	return needed;
}

// As ReadWaitingImage: `set` emptied first, an unresolved reference dropped,
// false when cut short or claiming more than the set holds.
template <typename ResolveFn>
bool ReadRisenImage(RisenSet& set, const UInt8* in, UInt32 length, ResolveFn resolve) {
	set.count = 0;
	if (length < 4) {
		return false;
	}
	const UInt32 count = Get32(in);
	if (count > kRisenMost) {
		return false;
	}
	const bool whole = length >= 4 + count * 4;
	const UInt32 readable = whole ? count : (length - 4) / 4;
	for (UInt32 i = 0; i < readable; ++i) {
		UInt32 refId = 0;
		if (resolve(Get32(in + 4 + i * 4), refId)) {
			set.ids[set.count++] = refId;
		}
	}
	return whole;
}

// Fame for walkers cut down (4.8): a walker's death counts when the player
// is its killer (xOBSE's OnDeath hands the killer over; the console's Kill
// without one hands none).
inline bool FameKill(bool walker, bool killedByPlayer) { return walker && killedByPlayer; }

struct FameCount {
	UInt32 kills = 0;  // toward the next point
};

// One walker more: true when it completes `perKills` - a point of fame, the
// count starts over. A count already at or past the threshold (FamePerKills
// lowered between two sessions) earns one point, not the lot. 0: off.
inline bool CountWalkerKill(FameCount& count, UInt32 perKills) {
	if (perKills == 0) {
		return false;
	}
	++count.kills;
	if (count.kills < perKills) {
		return false;
	}
	count.kills = 0;
	return true;
}

// The count in the co-save, record 'FAME' version 1: four bytes.
inline constexpr UInt32 kFameRecordType = 0x46414D45;  // 'FAME'
inline constexpr UInt32 kFameRecordVersion = 1;
inline constexpr UInt32 kFameImageBytes = 4;

inline UInt32 FameImage(const FameCount& count, UInt8* out, UInt32 capacity) {
	if (capacity < kFameImageBytes) {
		return 0;
	}
	Put32(out, count.kills);
	return kFameImageBytes;
}

// False when cut short; the count then starts at 0.
inline bool ReadFameImage(FameCount& count, const UInt8* in, UInt32 length) {
	count.kills = length >= kFameImageBytes ? Get32(in) : 0;
	return length >= kFameImageBytes;
}

}  // namespace walkers
