#pragma once

// Grabbed by walkers, process-free (docs/walkers-spec.md 4.19; Nadi,
// 2026-10-28: "wenn von zuvielen zombies umzingelt, greifen oder halten die
// einen fest und iwann ist man tot... also so wie Saints and Sinners VR";
// "go a + b", the bites the player takes settable, 3 by default, no third
// walker at the neck, a grab only at a landed hit).
//
// A walker's landed hit on the player becomes, by the chance, a grab of the
// arm on the walker's side - two arms, so two holders at most, as Saints &
// Sinners has it (Skydance's tech blog, 2020-04-24: "by either arm
// (including two Walkers at once)"). A holder roots the player - one already
// (Nadi, 2026-10-30: "griff kommt zwar aber ich kann einfach weg"; slowed to
// a walk, the player walked off). Each holder bites on its own clock; the
// player takes BitesToDie bites, the last one kills (god mode leaves a
// point). A holder lets go when cut down, struck off (StruggleHits of the
// player's blows on it), wrenched off (Block, below), when the player is
// suddenly far from it (a door, a teleport - walking off frees no one), or
// when OBVR asks (the shake of the held arm in VR, through the message
// below). Free for BiteResetSeconds, the bites are forgotten.
//
// 4.25 (Nadi, 2026-12-01: "neuer toggle default an für alle modi ... greifen
// sie auch NPCs ... nicht nur einer kann festhalten: mehrere ... umso mehr umso
// schwerer los zu kommen"; then "1. ok 2. ok erstmal 3. ok 4. ja, ein schlag
// auf einen halter entfernt diesen! aber nur diesen einen 5. ok nein"): up to
// MaxHolders (4) hold one victim - the arms first, then the body; their bites
// add up; a holder counts double in the struggle's crowd. People are grabbed
// as the player is (People, its own switch beside Enabled), each victim with
// a GrabState of its own in a small table; the last bite kills a person, an
// essential one is let go instead. A blow on a holder by anyone but its victim
// (and no walker) frees that holder at once.

#include <cmath>
#include <cstdio>
#include <cstring>

#include "Types.h"

namespace walkers {

// The most walkers that hold one victim (4.25: MaxHolders is held to 1..4).
inline constexpr UInt32 kGrabMostHolders = 4;

struct GrabSettings {
	bool enabled = true;           // walkers grab the player
	bool people = true;            // walkers grab people (4.25)
	UInt32 maxHolders = 4;         // walkers holding one victim at once (4.25), 1..4
	UInt32 chancePercent = 66;     // of a walker's landed hit on the player (Nadi, 2026-11-04: 66)
	UInt32 bitesToDie = 3;         // the last bite the player takes kills
	float biteSeconds = 4.0f;      // each holder bites this long after it took hold, and again
	UInt32 biteHealthPercent = 20; // of the player's base health, a bite before the last
	UInt32 struggleHits = 2;       // the player's blows on a holder that free the arm (0 counts as 1)
	float tearFreeDistance = 1000.0f;  // units between player and holder that let go (a door, a teleport)
	float biteResetSeconds = 30.0f;   // free this long, the bites are forgotten
	// A test switch (harness/grab-anims.txt): free this long, the nearest
	// walker is moved before the player and grabs as at a hit - so the
	// animations can be looked at. 0 (the default): never.
	float testGrabSeconds = 0.0f;
	// 4.25's test switches (INI only): the test grab brings this many walkers
	// at once (1..4), and free this long the nearest walker is moved before the
	// person nearest the player and grabs it (0: never).
	UInt32 testGrabHolders = 1;
	float testPeopleGrabSeconds = 0.0f;
	// 4.26, a fallback switch (INI only): a holder's hand is laid on what it
	// holds, and a held arm raised to meet it (GripIkLogic.h). Off: the hold
	// idle's arms as before, and the world render's call is left alone.
	bool handsOn = true;
	// 4.27: a walker standing before its victim goes for the torso - both
	// hands on the shoulders - instead of an arm this often, of 100; one
	// behind it always does. 0: the torso only when the arms are taken, as
	// before. Test switches (INI only): the test grab's first walker takes
	// the torso; where the people's test stands its walker, in degrees
	// clockwise off the line from the player through the person (0 behind
	// the person, 90 beside, 180 before).
	UInt32 torsoPercent = 50;
	bool testGrabTorso = false;
	float testPersonDegrees = 90.0f;
	// 4.27, a test switch (INI only): this long into a people's hold its
	// first holder is moved off as if torn away (TestTearDue); 0: never.
	float testTearSeconds = 0.0f;
	// A diagnostic switch (INI only): every frame a held person moved half a
	// unit or more is logged - the step, the AI's movement flags before the
	// rooting clears them, its animation action and knock state, each holder's
	// distance and lunge - and every hit on or by a held person. Off: nothing
	// is read for it.
	bool traceHeld = false;
	// 4.31: how a held person is kept where it was grabbed (GrabHoldLogic.h):
	// 0 as before (it drifts), 1 its own movement taken away in the engine,
	// 2 put back on its spot before the picture is drawn.
	UInt32 holdMode = 1;
	// Flat (Nadi, 2026-10-28, "go A + B"): mashing the Block key wrenches the
	// longest holder off - none more than StruggleGapSeconds apart, each
	// costing StruggleFatigue; how many, StrugglePressesNeeded (0: off).
	// Messages: a line on the screen at a grab, a bite and breaking free.
	UInt32 strugglePresses = 4;         // at the base: one walker, fresh
	float struggleCrowdStep = 0.5f;     // times this more per walker near beyond the first
	float struggleCrowdMost = 3.0f;     // the crowd's factor at most
	float struggleCrowdRadius = 300.0f; // units: the walkers counted
	float struggleGapSeconds = 0.8f;
	UInt32 struggleControl = 6;  // xOBSE GameOSDepend.h MappableControl: kControl_Block
	float struggleFatigue = 5.0f;
	bool messages = true;
	// VR (Nadi, 2026-10-28: "abschütteln in vr. Ähnlich wie saints and
	// sinners"): OBVR sends a stroke at each swing of a held hand; this many
	// (times the crowd and the tiredness, as the presses) shake that arm's
	// holder off, none more than StruggleGapSeconds apart, each costing
	// ShakeFatigue. 0: off.
	UInt32 shakeStrokes = 6;
	float shakeFatigue = 2.0f;
	// VR (Nadi, 2026-11-04: "B" - a walker grabs only when it stands in reach
	// of the arm, no jump; then "go 1. also greifen die quasi normal an aber
	// statt dmg und so halten die einen fest"): OBVR streams both forearms
	// ('WGHP'); a hit that grabs does no damage, and when the walker's
	// nearer shoulder is beyond ReachUnits of the forearm on its side it
	// lunges the units it lacks, over LungeSeconds, up to LungeUnits (real
	// hits land at 69-87 units, OBVR's harness). Beyond: no grab, the hit is a
	// hit. Flat (no forearm known): it holds where it hit. ReachUnits about the
	// zombie's arm (OBVR: ~37); the lunge's 60 and 0.3 s not yet seen.
	float reachUnits = 37.0f;
	float lungeUnits = 100.0f;
	float lungeSeconds = 0.3f;
	// The shock sound at a grab (Nadi, 2026-11-06: "default #1, alle drei in
	// LINK und oder ini" - like Saints & Sinners' sting): which of the three
	// (tools/grab-shock-sounds.py), 0 none.
	UInt32 shockSound = 1;
};

// The shock sounds' SOUN records in the ESP (tools/esp-write.py reads these
// lines), right after the camps' records (CampLogic.h kCampLocalIdEnd).
inline constexpr UInt32 kGrabShockSounds = 3;
inline constexpr UInt32 kGrabShockFirstLocalId = 0xAA4;
// A grab within this of the last one's sound makes none (two walkers at once
// would stack the sting).
inline constexpr float kGrabShockCooldownSeconds = 3.0f;

// The shock sound due at a grab at `now` (seconds): its index (0..2), -1 for
// none - ShockSound 0 or past 3, or within the cooldown of the last
// (`lastAt`, -1 none yet; set when one is due).
inline int ShockSoundDue(UInt32 setting, float now, float& lastAt) {
	if (setting == 0 || setting > kGrabShockSounds) {
		return -1;
	}
	if (lastAt >= 0.0f && now - lastAt < kGrabShockCooldownSeconds) {
		return -1;
	}
	lastAt = now;
	return static_cast<int>(setting) - 1;
}


// Whether a test grab is due after `seconds` (0: never): `clock` runs while
// nobody holds.
inline bool TestDue(float seconds, float& clock, float dt, bool anyoneHolds) {
	if (seconds <= 0.0f || anyoneHolds) {
		clock = 0.0f;
		return false;
	}
	clock += dt;
	if (clock < seconds) {
		return false;
	}
	clock = 0.0f;
	return true;
}

inline bool TestGrabDue(const GrabSettings& s, float& clock, float dt, bool anyoneHolds) {
	return TestDue(s.testGrabSeconds, clock, dt, anyoneHolds);
}

// 4.27's tear test (INI only, TestTearSeconds; 0: never): `seconds` into a
// people's hold its first holder is moved off as if torn away, past the
// farthest reach, so the hand's ease-out (3b0c3b9) and its letting go
// (4.28, kOutOfReachLetGoSeconds later) can be filmed. True in
// the one frame `clock` passes `seconds`; the clock runs while a person is
// held and starts again at 0 with the next hold.
inline bool TestTearDue(float seconds, float& clock, float dt, bool holding) {
	if (!(seconds > 0.0f) || !holding) {
		clock = 0.0f;
		return false;
	}
	const float before = clock;
	clock += dt;
	return before < seconds && clock >= seconds;
}

// Where the tear test moves the holder (person at px, py, holder at hx, hy):
// `units` off the person on the line from him through it, as an offset
// from the person. False, `dx` and `dy` left alone, for a holder on the
// person's spot (under a unit: no line) or a place or distance that is no
// number.
inline bool TestTearOffset(float px, float py, float hx, float hy, float units, float& dx, float& dy) {
	const float x = hx - px;
	const float y = hy - py;
	const float d = std::sqrt(x * x + y * y);
	if (!(d >= 1.0f) || !(units > 0.0f) || !std::isfinite(d) || !std::isfinite(units)) {
		return false;
	}
	dx = x / d * units;
	dy = y / d * units;
	return true;
}

// Where the test grab's `k`-th walker stands (4.25, TestGrabHolders): its
// angle off the player's heading, degrees - before it, then right and left
// of it, then behind.
// 4.27: a player in first person is grabbed only from where he looks
// (TorsoGripLogic.h SeenByPlayer), so four of them (`holders`) all stand
// before him: the first and the fourth 22 degrees to either side of his
// forward. One at 0 and one at 28 degrees stood in each other - the fourth
// ended 92 units off, out of reach (run 2026-12-03 12:51).
inline float TestHolderAngle(UInt32 k, bool thirdPerson = true, UInt32 holders = kGrabMostHolders) {
	constexpr float kAngles[kGrabMostHolders] = {0.0f, 50.0f, -50.0f, 180.0f};
	if (k >= kGrabMostHolders) {
		return 0.0f;
	}
	if (!thirdPerson && holders >= kGrabMostHolders && (k == 0 || k == 3)) {
		return k == 0 ? -22.0f : 22.0f;
	}
	return kAngles[k];
}

// The people's test person's spot: `units` before the player (px, py) along
// his heading (radians; 0 looks along +y, a quarter turn along +x), turned
// back to him - the same picture every run. Before 2026-12-03 he stood where
// the console had placed him and had run 200 to 260 units off by the time
// the test took him (runs 10:43 and 11:01), once behind the walker.
inline constexpr float kTestPersonBeforeUnits = 110.0f;

inline void SpotBefore(float px, float py, float headingRadians, float units, float& x, float& y,
                       float& faceRadians) {
	constexpr float kPi = 3.14159265f;
	x = px + std::sin(headingRadians) * units;
	y = py + std::cos(headingRadians) * units;
	faceRadians = std::fmod(headingRadians + kPi, 2.0f * kPi);
	if (faceRadians < 0.0f) {
		faceRadians += 2.0f * kPi;
	}
}

// The people's test walker's offset from the person (vx, vy): `units`
// beyond him on the line from the player (px, py), turned to face him - so
// the camera sees the walker's face over the person's shoulder (Nadi,
// 2026-12-02: "der npc und walker sind auch viel zu weit weg um was zu
// sehen"). `sideDegrees` turns the spot off that line (clockwise seen from
// above), so the person does not hide the walker (run 2026-12-02 12:52: on
// the line itself the bandit covered it). False when the two stand on one
// spot.
inline bool BeyondVictim(float px, float py, float vx, float vy, float units, float sideDegrees, float& dx,
                         float& dy, float& faceDegrees) {
	const float lx0 = vx - px;
	const float ly0 = vy - py;
	const float length = std::sqrt(lx0 * lx0 + ly0 * ly0);
	if (length < 1.0f) {
		return false;
	}
	// Clockwise by sideDegrees in Oblivion's frame (heading 0 = +y, 90 = +x).
	const float a = sideDegrees / 57.29578f;
	const float lx = (lx0 * std::cos(a) + ly0 * std::sin(a)) / length;
	const float ly = (-lx0 * std::sin(a) + ly0 * std::cos(a)) / length;
	dx = lx * units;
	dy = ly * units;
	// Oblivion's z angle: 0 looks along +y, 90 along +x; the walker looks
	// back along -(lx, ly), at the person.
	float face = std::atan2(-lx, -ly) * 57.29578f;
	faceDegrees = face < 0.0f ? face + 360.0f : face;
	return true;
}

inline UInt32 TestHoldersOf(const GrabSettings& s) {
	return s.testGrabHolders < 1 ? 1u : (s.testGrabHolders > kGrabMostHolders ? kGrabMostHolders : s.testGrabHolders);
}

enum class Arm : UInt8 { None = 0, Left = 1, Right = 2, Body = 3 };

inline UInt32 MaxHoldersOf(const GrabSettings& s) {
	return s.maxHolders < 1 ? 1u : (s.maxHolders > kGrabMostHolders ? kGrabMostHolders : s.maxHolders);
}

// OBVR streams a forearm for the left and the right arm; a body holder has
// none to lunge to - it holds where it stands.
inline bool HasForearm(Arm arm) { return arm == Arm::Left || arm == Arm::Right; }

// From OBVR ('WGHP' in memory), ten a second for both arms while it runs in
// VR: the arm (1 left, 2 right), then that forearm's world position (3
// floats, 5 units up from the wrist) - the player's real arm, wherever the
// body faces (OBVR, 2026-11-04: in the harness the forearm lay 31 units
// behind the feet).
inline constexpr UInt32 kGrabHoldPointMessage = 0x50484757;

inline bool HoldPointOf(const void* data, UInt32 length, Arm& arm, float& x, float& y, float& z) {
	if (data == nullptr || length < 16) {
		return false;
	}
	const UInt32* words = static_cast<const UInt32*>(data);
	if (words[0] != 1 && words[0] != 2) {
		return false;
	}
	arm = words[0] == 1 ? Arm::Left : Arm::Right;
	std::memcpy(&x, &words[1], 4);
	std::memcpy(&y, &words[2], 4);
	std::memcpy(&z, &words[3], 4);
	return true;
}

// Where the test grab puts its walker for the forearm at (ax, ay), the
// player heading `heading`: `standUnits` ahead of the forearm along the
// heading, facing it - in front of the player's eyes (OBVR, 2026-11-04: in
// VR the forearm lies behind the feet, the camera behind the player's root,
// so the line from the feet through it pointed backwards and the walker
// stood out of sight). False for 0 units.
inline bool TestHolderSpot(float ax, float ay, float heading, float standUnits, float& x, float& y,
                           float& faceDegrees) {
	if (standUnits <= 0.0f) {
		return false;
	}
	x = ax + std::sin(heading) * standUnits;
	y = ay + std::cos(heading) * standUnits;
	faceDegrees = heading * 57.29578f + 180.0f;
	return true;
}

enum class Reach : UInt8 { Holds, Lunges, OutOfReach };

// A lunge goes this much past the reach: it moves the walker's root, and its
// shoulder lies off the line to the forearm (OBVR's walker-grip-real.txt,
// 2026-11-04 17:25: after lunges of 11-12 units the wrist stopped 7 and 22
// short). Not measured as the right amount.
inline constexpr float kLungeOvershoot = 15.0f;

// A shoulder `distance` units from the forearm: held as it stands, held with
// the walker lunging `*moveBy` toward it (at most LungeUnits), or out of reach.
inline Reach ReachVerdict(float distance, float reach, float lunge, float* moveBy) {
	*moveBy = 0.0f;
	if (distance <= reach) {
		return Reach::Holds;
	}
	if (lunge > 0.0f && distance <= reach + lunge) {
		*moveBy = distance - reach + kLungeOvershoot;
		return Reach::Lunges;
	}
	return Reach::OutOfReach;
}

// The lunge's seconds for `units`: LungeSeconds up to kLungePaceUnits, then
// longer at that pace - a long lunge is a few quick steps, not a jump.
inline constexpr float kLungePaceUnits = 60.0f;

inline float LungeTime(float units, float lungeSeconds) {
	return units <= kLungePaceUnits ? lungeSeconds : lungeSeconds * units / kLungePaceUnits;
}

// A holder's lunge onto the arm: from where it stood to its target over
// `seconds`, eased out (fast first, then settling), a step each frame.
struct Lunge {
	bool active = false;
	float fromX = 0.0f;
	float fromY = 0.0f;
	float toX = 0.0f;
	float toY = 0.0f;
	float seconds = 0.0f;
	float elapsed = 0.0f;
};

inline void BeginLunge(Lunge& l, float fromX, float fromY, float toX, float toY, float seconds) {
	l = Lunge{true, fromX, fromY, toX, toY, seconds > 0.0f ? seconds : 0.0f, 0.0f};
}

// One frame of `dt`: where the holder stands now; false when no lunge runs.
inline bool StepLunge(Lunge& l, float dt, float& x, float& y) {
	if (!l.active) {
		return false;
	}
	l.elapsed += dt;
	float u = l.seconds > 0.0f ? l.elapsed / l.seconds : 1.0f;
	if (u >= 1.0f) {
		u = 1.0f;
		l.active = false;
	}
	const float eased = 1.0f - (1.0f - u) * (1.0f - u);
	x = l.fromX + (l.toX - l.fromX) * eased;
	y = l.fromY + (l.toY - l.fromY) * eased;
	return true;
}

struct Holder {
	UInt32 refId = 0;
	Arm arm = Arm::None;
	float biteClock = 0.0f;
	UInt32 hitsTaken = 0;
	float outOfReachSeconds = 0.0f;  // 4.28: its hands out of reach, in one stretch
};

struct GrabState {
	Holder holders[kGrabMostHolders];
	UInt32 count = 0;
	UInt32 bites = 0;
	float freeSeconds = 0.0f;
	bool over = false;  // the last bite came: nothing more until a reset
};

inline void ResetGrab(GrabState& g) { g = GrabState{}; }

// The side of the player a walker stands on: `headingRadians` the player's
// heading (Oblivion's z angle: 0 looks along +y, its right is +x), dx and dy
// the walker's place minus the player's.
inline Arm SideOf(float headingRadians, float dx, float dy) {
	// The forward is (sin h, cos h), the right (cos h, -sin h).
	const float s = std::sin(headingRadians);
	const float c = std::cos(headingRadians);
	return dx * c - dy * s >= 0.0f ? Arm::Right : Arm::Left;
}

inline bool Holds(const GrabState& g, UInt32 refId) {
	for (UInt32 i = 0; i < g.count; ++i) {
		if (g.holders[i].refId == refId) {
			return true;
		}
	}
	return false;
}

// The holder on `arm`, 0 if none.
inline UInt32 HolderOn(const GrabState& g, Arm arm) {
	for (UInt32 i = 0; i < g.count && arm != Arm::None; ++i) {
		if (g.holders[i].arm == arm) {
			return g.holders[i].refId;
		}
	}
	return 0;
}

inline bool ArmHeld(const GrabState& g, Arm arm) {
	for (UInt32 i = 0; i < g.count; ++i) {
		if (g.holders[i].arm == arm) {
			return true;
		}
	}
	return false;
}

// The holders of the body (4.27: of the torso, both hands on the shoulders).
inline constexpr UInt32 kTorsoMostHolders = 2;

inline UInt32 BodyHolders(const GrabState& g) {
	UInt32 n = 0;
	for (UInt32 i = 0; i < g.count; ++i) {
		n += g.holders[i].arm == Arm::Body ? 1u : 0u;
	}
	return n;
}

// The arm a walker on `side` takes when at most `most` may hold: its own side
// if free, else the other, else the body while there is room; else none. No
// side known: the right first. `torsoFirst` (4.27, TorsoGripLogic.h
// TorsoFirst - a walker behind its victim, or before it by TorsoPercent):
// the body before any arm, while fewer than kTorsoMostHolders have it.
inline Arm ArmFor(const GrabState& g, Arm side, UInt32 most, bool torsoFirst = false) {
	if (g.count >= most) {
		return Arm::None;
	}
	if (torsoFirst && BodyHolders(g) < kTorsoMostHolders) {
		return Arm::Body;
	}
	const Arm first = side == Arm::Left || side == Arm::Right ? side : Arm::Right;
	const Arm other = first == Arm::Right ? Arm::Left : Arm::Right;
	if (!ArmHeld(g, first)) {
		return first;
	}
	return ArmHeld(g, other) ? Arm::Body : other;
}

enum class GrabRefusal : UInt8 { None, NoWalker, Off, AlreadyHolding, Full, NotRolled };

// A walker's landed hit on the player, or on a person (`person`, 4.25);
// `roll` 0..99. None: it holds `*armOut`.
inline GrabRefusal TryGrab(GrabState& g, const GrabSettings& s, UInt32 refId, Arm side, UInt32 roll, Arm* armOut,
                           bool person = false, bool torsoFirst = false) {
	if (refId == 0) {
		return GrabRefusal::NoWalker;
	}
	if (person ? !s.people : !s.enabled) {
		return GrabRefusal::Off;
	}
	if (Holds(g, refId)) {
		return GrabRefusal::AlreadyHolding;
	}
	const Arm arm = ArmFor(g, side, MaxHoldersOf(s), torsoFirst);
	if (arm == Arm::None) {
		return GrabRefusal::Full;
	}
	if (roll >= s.chancePercent) {
		return GrabRefusal::NotRolled;
	}
	Holder& h = g.holders[g.count++];
	h = Holder{};
	h.refId = refId;
	h.arm = arm;
	g.freeSeconds = 0.0f;
	if (armOut != nullptr) {
		*armOut = arm;
	}
	return GrabRefusal::None;
}

enum class PlayerHold : UInt8 { Free, Rooted };

inline PlayerHold HoldOf(const GrabState& g) { return g.count == 0 ? PlayerHold::Free : PlayerHold::Rooted; }

// HighProcess movement flags (+0x1FC; xOBSE GameProcess.h kMovement_*), as
// the walk of 4.4 writes them (RiseLogic.h kMovementWalk, kMovementRun).
inline constexpr UInt16 kMoveForward = 0x0001;
inline constexpr UInt16 kMoveBackward = 0x0002;
inline constexpr UInt16 kMoveLeft = 0x0004;
inline constexpr UInt16 kMoveRight = 0x0008;
inline constexpr UInt16 kMoveWalk = 0x0100;
inline constexpr UInt16 kMoveRun = 0x0200;
inline constexpr UInt16 kMoveSteps = kMoveForward | kMoveBackward | kMoveLeft | kMoveRight;

// The player's flags under the hold: rooted, no step at all.
inline UInt16 HeldPlayerFlags(UInt16 flags, PlayerHold hold) {
	return hold == PlayerHold::Rooted ? static_cast<UInt16>(flags & ~(kMoveSteps | kMoveWalk | kMoveRun)) : flags;
}

// A holder stands at the arm it holds.
inline UInt16 HolderFlags(UInt16 flags) { return static_cast<UInt16>(flags & ~(kMoveSteps | kMoveWalk | kMoveRun)); }

enum class LetGo : UInt8 {
	Dead,
	TornFree,
	Struck,
	Asked,
	Gone,
	SwitchedOff,
	PlayerDown,
	Struggled,
	Shaken,
	Helped,      // 4.25: a blow by someone else than its victim
	VictimDown,  // 4.25: the person it held died, or was let go at the last bite
	OutOfReach,  // 4.28: its hands out of reach of the person it held, kOutOfReachLetGoSeconds on end
};

// 4.28 (Nadi, 2026-12-03, "ja" to letting go after half a second): a holder
// whose hands stay out of reach this long in one stretch lets go - torn or
// pushed off the person it held, it bit on from 150 units before (spec 4.27,
// batch 5). Out of reach is GripIk's verdict, past the farthest reach
// (GripIkLogic.h kGripMostReach): the arm eases out there over about 0.26 s
// (measured, batch 5), so the walker lets go a quarter second after its
// hands came down. A lunge is past that reach for about 0.13 s at most
// (derived from LungeTime and its easing for an arm of 36 units, not measured).
inline constexpr float kOutOfReachLetGoSeconds = 0.5f;

// A holder as the game has it this frame, in the order of GrabState::holders.
struct HolderView {
	bool found;      // the reference is still there
	bool dead;
	float distance;  // to the player, units
	// 4.28: GripIk found its hands out of reach of the one it holds at the
	// last frame drawn. A person's holders only: the player's never carry it
	// (4.19, walking off - VR's room, a shove - frees no one).
	bool outOfReach;
};

struct GrabEvent {
	enum Kind : UInt8 { Bite, Release };
	Kind kind;
	UInt32 refId;
	Arm arm;
	LetGo why;          // a release's
	bool lethal;        // a bite's: the last the player takes
	UInt32 biteNumber;  // a bite's: counted since the bites were last forgotten
};

namespace grab_detail {

inline void RemoveAt(GrabState& g, UInt32 i) {
	for (UInt32 j = i + 1; j < g.count; ++j) {
		g.holders[j - 1] = g.holders[j];
	}
	--g.count;
	g.holders[g.count] = Holder{};
}

}  // namespace grab_detail

// A frame of `dt` seconds: the holders that let go, then the bites. `views`
// holds one per holder (nullptr when nobody holds). Returns the events
// written to `out`, at most `most`.
inline UInt32 StepGrab(GrabState& g, const GrabSettings& s, float dt, const HolderView* views, GrabEvent* out,
                       UInt32 most) {
	UInt32 n = 0;
	if (g.count == 0) {
		g.freeSeconds += dt;
		if (g.freeSeconds >= s.biteResetSeconds) {
			g.bites = 0;
		}
		return 0;
	}
	g.freeSeconds = 0.0f;
	// Lets go, from the back so the views stay in step with the holders.
	bool letGo[kGrabMostHolders] = {};
	LetGo why[kGrabMostHolders] = {};
	for (UInt32 i = 0; i < g.count; ++i) {
		const HolderView& v = views[i];
		Holder& h = g.holders[i];
		h.outOfReachSeconds = v.found && v.outOfReach ? h.outOfReachSeconds + dt : 0.0f;
		if (!v.found) {
			letGo[i] = true;
			why[i] = LetGo::Gone;
		} else if (v.dead) {
			letGo[i] = true;
			why[i] = LetGo::Dead;
		} else if (v.distance > s.tearFreeDistance) {
			letGo[i] = true;
			why[i] = LetGo::TornFree;
		} else if (h.outOfReachSeconds >= kOutOfReachLetGoSeconds) {
			letGo[i] = true;
			why[i] = LetGo::OutOfReach;
		}
	}
	for (UInt32 k = g.count; k > 0; --k) {
		const UInt32 i = k - 1;
		if (!letGo[i]) {
			continue;
		}
		if (n < most) {
			out[n++] = GrabEvent{GrabEvent::Release, g.holders[i].refId, g.holders[i].arm, why[i], false, 0};
		}
		grab_detail::RemoveAt(g, i);
	}
	if (g.over) {
		return n;
	}
	for (UInt32 i = 0; i < g.count && n < most; ++i) {
		Holder& h = g.holders[i];
		h.biteClock += dt;
		if (h.biteClock < s.biteSeconds) {
			continue;
		}
		h.biteClock -= s.biteSeconds;
		++g.bites;
		const bool lethal = g.bites >= s.bitesToDie;
		out[n++] = GrabEvent{GrabEvent::Bite, h.refId, h.arm, LetGo::Dead, lethal, g.bites};
		if (lethal) {
			g.over = true;
			break;
		}
	}
	return n;
}

// The player's landed blow on `refId`: true when it frees the arm (the
// holder is gone from the state then).
inline bool OnStruck(GrabState& g, const GrabSettings& s, UInt32 refId) {
	const UInt32 needed = s.struggleHits == 0 ? 1 : s.struggleHits;
	for (UInt32 i = 0; i < g.count; ++i) {
		if (g.holders[i].refId != refId) {
			continue;
		}
		if (++g.holders[i].hitsTaken < needed) {
			return false;
		}
		grab_detail::RemoveAt(g, i);
		return true;
	}
	return false;
}

// Lets `refId` go (OBVR's request); false when it held nothing.
inline bool ReleaseHolder(GrabState& g, UInt32 refId) {
	for (UInt32 i = 0; i < g.count; ++i) {
		if (g.holders[i].refId == refId) {
			grab_detail::RemoveAt(g, i);
			return true;
		}
	}
	return false;
}

// What a bite takes off the player's health: BiteHealthPercent of the base,
// never more than is left; the last bite all that is left. `*kills` when it
// leaves nothing. God mode leaves a point. Health not read (below 0, NaN):
// nothing.
inline float BiteDamage(const GrabSettings& s, float baseHealth, float currentHealth, bool lethal, bool godMode,
                        bool* kills) {
	*kills = false;
	if (!(currentHealth > 0.0f)) {
		return 0.0f;
	}
	const float share = baseHealth > 0.0f ? baseHealth * static_cast<float>(s.biteHealthPercent) / 100.0f : 0.0f;
	float take = lethal ? currentHealth : (share < currentHealth ? share : currentHealth);
	bool dies = take >= currentHealth;
	if (godMode && dies) {
		take = currentHealth > 1.0f ? currentHealth - 1.0f : 0.0f;
		dies = false;
	}
	*kills = dies;
	return take;
}

// To OBVR ('WGRB' in memory): the holders, so it can pull the held hand,
// free it at a shake and keep the stick from walking. The words: the count,
// then each holder's reference and arm (1 left, 2 right, 3 the torso). Sent
// whenever a holder takes hold or lets go. The torso's holders go only to an
// OBVR that said it takes them ('WGVR''s second word, kObvrTakesBody): an
// older one knows two forearms and refuses a message of more than two
// holders or another arm whole (WalkersShake.h ParseWalkersHolds, read
// 2026-12-01). Since 4.27 a torso holder can hold alone (from behind always,
// from the front by TorsoPercent); left out, it left the VR player's stick
// free (4.27's bug, fixed 2026-12-03).
inline constexpr UInt32 kGrabStateMessage = 0x42524757;
// From OBVR ('WGFR'): one word, the holder the player shook off.
inline constexpr UInt32 kGrabFreeMessage = 0x52464757;
inline constexpr UInt32 kGrabMessageWords = 1 + 2 * kGrabMostHolders;

// The state message's words; returns its bytes. `bodyToo`: the torso's
// holders as well (arm 3), for an OBVR that said it takes them
// (ObvrTakesBodyOf).
inline UInt32 GrabMessage(const GrabState& g, UInt32* words, bool bodyToo) {
	UInt32 n = 0;
	for (UInt32 i = 0; i < g.count; ++i) {
		if (!HasForearm(g.holders[i].arm) && !(bodyToo && g.holders[i].arm == Arm::Body)) {
			continue;
		}
		words[1 + 2 * n] = g.holders[i].refId;
		words[2 + 2 * n] = static_cast<UInt32>(g.holders[i].arm);
		++n;
	}
	words[0] = n;
	return 4 * (1 + 2 * n);
}

// To OBVR ('WGBT' in memory), at each bite: the arm (1 left, 2 right, 3 the
// body - 4.25; an OBVR that does not take the torso refuses the 3), which
// bite, of how many, and 1 for the last - so it can show the bite on the
// body in VR (a jolt in the hand, a red flash), where no line is said.
inline constexpr UInt32 kGrabBiteMessage = 0x54424757;
inline constexpr UInt32 kGrabBiteWords = 4;

// The bite message's words; returns its bytes.
inline UInt32 GrabBiteMessage(const GrabEvent& bite, const GrabSettings& s, UInt32* words) {
	words[0] = static_cast<UInt32>(bite.arm);
	words[1] = bite.biteNumber;
	words[2] = s.bitesToDie;
	words[3] = bite.lethal ? 1 : 0;
	return 4 * kGrabBiteWords;
}

// OBVR's listener is registered at xOBSE's PostLoad (0), not at the plugin's
// load: xOBSE refuses a sender not yet loaded (PluginManager::RegisterListener,
// "is target loaded?"; PluginAPI.h: "Calling RegisterListener() ... during
// plugin load is not advised"). Found by OBVR, 2026-10-30: "OBVR's messages
// not listened to" in every log, its 'WGVR' and 'WGSK' undelivered.
inline constexpr UInt32 kObseMessagePostLoad = 0;
inline bool ListenToObvrAt(UInt32 obseMessageType) { return obseMessageType == kObseMessagePostLoad; }

// From OBVR ('WGSK'): one word, the arm (1 left, 2 right) whose held hand
// swung once - a stroke of the shake.
inline constexpr UInt32 kGrabShakeMessage = 0x4B534757;
// From OBVR ('WGVR'), once it runs: one word, 1 when the player plays in VR -
// the grab's line then says to shake the arm.
inline constexpr UInt32 kGrabVrMessage = 0x52564757;

inline bool ShakeStrokeOf(const void* data, UInt32 length, Arm& arm) {
	if (data == nullptr || length < 4) {
		return false;
	}
	const UInt32 word = *static_cast<const UInt32*>(data);
	if (word != 1 && word != 2) {
		return false;
	}
	arm = static_cast<Arm>(word);
	return true;
}

inline bool VrHelloOf(const void* data, UInt32 length, bool& vr) {
	if (data == nullptr || length < 4) {
		return false;
	}
	vr = *static_cast<const UInt32*>(data) != 0;
	return true;
}

// 'WGVR''s second word (OBVR since 2026-12-03), bit 0: it takes the torso's
// holders (arm 3) in 'WGRB' and 'WGBT'. An older OBVR sends one word and
// refuses a 'WGRB' with arm 3 whole - its arms' holders would go too.
inline constexpr UInt32 kObvrTakesBody = 1;

inline bool ObvrTakesBodyOf(const void* data, UInt32 length) {
	if (data == nullptr || length < 8) {
		return false;
	}
	return (static_cast<const UInt32*>(data)[1] & kObvrTakesBody) != 0;
}

inline bool FreeRequestOf(const void* data, UInt32 length, UInt32& refId) {
	if (data == nullptr || length < 4) {
		return false;
	}
	refId = *static_cast<const UInt32*>(data);
	return true;
}

// The struggle by the key: `down` the key's state this frame. True when the
// bar is full - the longest holder lets go. `*pressed` when the key went
// down this frame (a press costs fatigue).
struct Struggle {
	UInt32 bar = 0;
	float sinceLast = 0.0f;
	bool wasDown = false;
};

// The presses that wrench a holder off (Nadi, 2026-10-28: "wieviel ausdauer
// man noch hat und wie viele walker einen umzingeln"): StrugglePresses times
// the crowd - one more half per walker within StruggleCrowdRadius beyond the
// first, at most StruggleCrowdMost - times the tiredness, 1 fresh to 2 with
// no fatigue left. The time is the bites': the last kills. 0: off.
// 4.25: each of `holders` beyond the first counts twice - a walker holding
// you is worse than one standing near.
inline UInt32 StruggleNeeded(UInt32 base, const GrabSettings& s, UInt32 walkersNear, float fatigueNow,
                             float fatigueBase, UInt32 holders = 1) {
	if (base == 0) {
		return 0;
	}
	const UInt32 seen = walkersNear > holders ? walkersNear : holders;
	const UInt32 crowd1 = seen + (holders > 1 ? holders - 1 : 0);
	const UInt32 extra = crowd1 > 1 ? crowd1 - 1 : 0;
	float crowd = 1.0f + s.struggleCrowdStep * static_cast<float>(extra);
	crowd = crowd > s.struggleCrowdMost ? s.struggleCrowdMost : crowd;
	float left = fatigueBase > 0.0f ? fatigueNow / fatigueBase : 1.0f;
	left = left < 0.0f ? 0.0f : (left > 1.0f ? 1.0f : left);
	const float tired = 2.0f - left;
	const float n = static_cast<float>(base) * crowd * tired;
	return static_cast<UInt32>(n + 0.5f);
}

inline UInt32 StrugglePressesNeeded(const GrabSettings& s, UInt32 walkersNear, float fatigueNow, float fatigueBase,
                                    UInt32 holders = 1) {
	return StruggleNeeded(s.strugglePresses, s, walkersNear, fatigueNow, fatigueBase, holders);
}

// The strokes that shake one holder off in VR: ShakeStrokes, harder the same
// way as the presses.
inline UInt32 ShakeStrokesNeeded(const GrabSettings& s, UInt32 walkersNear, float fatigueNow, float fatigueBase,
                                 UInt32 holders = 1) {
	return StruggleNeeded(s.shakeStrokes, s, walkersNear, fatigueNow, fatigueBase, holders);
}

inline bool StepStruggle(Struggle& st, const GrabSettings& s, UInt32 needed, bool down, float dt, bool held,
                         bool* pressed) {
	*pressed = false;
	const bool press = down && !st.wasDown;
	st.wasDown = down;
	if (!held || s.strugglePresses == 0 || needed == 0) {
		st.bar = 0;
		st.sinceLast = 0.0f;
		return false;
	}
	st.sinceLast += dt;
	if (!press) {
		return false;
	}
	*pressed = true;
	if (st.sinceLast > s.struggleGapSeconds) {
		st.bar = 0;
	}
	st.sinceLast = 0.0f;
	if (++st.bar < needed) {
		return false;
	}
	st.bar = 0;
	return true;
}

// One arm's shake: `strokes` OBVR's strokes of that hand this frame, `held`
// whether the arm is held. True when the holder is shaken off.
inline bool StepShake(Struggle& st, const GrabSettings& s, UInt32 needed, UInt32 strokes, float dt, bool held) {
	if (!held || needed == 0) {
		st.bar = 0;
		st.sinceLast = 0.0f;
		return false;
	}
	st.sinceLast += dt;
	if (strokes == 0) {
		return false;
	}
	if (st.sinceLast > s.struggleGapSeconds) {
		st.bar = 0;
	}
	st.sinceLast = 0.0f;
	st.bar += strokes;
	if (st.bar < needed) {
		return false;
	}
	st.bar = 0;
	return true;
}

enum class GrabSay : UInt8 { None, Grabbed, Rooted, Bitten, LastBite, Free };

inline GrabSay SayFor(LetGo why) {
	return why == LetGo::Struck || why == LetGo::Struggled || why == LetGo::TornFree || why == LetGo::Asked ||
	               why == LetGo::Shaken || why == LetGo::Helped
	           ? GrabSay::Free
	           : GrabSay::None;
}

// The line on the screen; false when nothing is said (Messages 0, None, and
// `number` is the bite's for Bitten and LastBite, the holders' for Rooted
// (0 or 2 and fewer: "Two"),
// in VR - `vr`: OBVR said the player plays in VR and shows the grab on the
// body; Nadi, 2026-10-30: "die notification zeile bringts auch nicht").
inline bool GrabText(GrabSay say, Arm arm, UInt32 bite, UInt32 needed, const GrabSettings& s, char* out,
                     UInt32 capacity, bool vr = false) {
	if (!s.messages || vr || capacity == 0) {
		return false;
	}
	switch (say) {
		case GrabSay::Grabbed:
			if (arm == Arm::Body) {
				// 4.27: the first holder may have the torso - no arm to name.
				if (s.strugglePresses > 0 && needed > 0) {
					std::snprintf(out, capacity, "A walker grabs you! Strike it or mash Block (%u).", needed);
				} else {
					std::snprintf(out, capacity, "A walker grabs you! Strike it to break free.");
				}
				return true;
			}
			if (s.strugglePresses > 0 && needed > 0) {
				std::snprintf(out, capacity, "A walker grabs your %s arm! Strike it or mash Block (%u).",
				              arm == Arm::Left ? "left" : "right", needed);
			} else {
				std::snprintf(out, capacity, "A walker grabs your %s arm! Strike it to break free.",
				              arm == Arm::Left ? "left" : "right");
			}
			return true;
		case GrabSay::Rooted:
			if (bite > 2) {
				std::snprintf(out, capacity, "%u walkers hold you - you cannot move!", bite);
			} else {
				std::snprintf(out, capacity, "Two walkers hold you - you cannot move!");
			}
			return true;
		case GrabSay::Bitten: std::snprintf(out, capacity, "Bitten! (%u of %u)", bite, s.bitesToDie); return true;
		case GrabSay::LastBite: std::snprintf(out, capacity, "The walkers overwhelm you."); return true;
		case GrabSay::Free: std::snprintf(out, capacity, "You break free."); return true;
		default: return false;
	}
}

inline const char* ArmName(Arm arm) {
	return arm == Arm::Left ? "left" : (arm == Arm::Right ? "right" : (arm == Arm::Body ? "body" : "no"));
}

inline const char* LetGoName(LetGo why) {
	switch (why) {
		case LetGo::Dead: return "cut down";
		case LetGo::TornFree: return "torn free";
		case LetGo::Struck: return "struck off";
		case LetGo::Asked: return "freed by OBVR";
		case LetGo::Shaken: return "shaken off";
		case LetGo::SwitchedOff: return "the grab switched off";
		case LetGo::PlayerDown: return "the player is down";
		case LetGo::Struggled: return "wrenched off";
		case LetGo::Helped: return "struck off by a helper";
		case LetGo::VictimDown: return "the one it held is down";
		case LetGo::OutOfReach: return "its hands out of reach";
		default: return "gone";
	}
}

inline const char* RefusalName(GrabRefusal r) {
	switch (r) {
		case GrabRefusal::None: return "grabbed";
		case GrabRefusal::NoWalker: return "no walker";
		case GrabRefusal::Off: return "off";
		case GrabRefusal::AlreadyHolding: return "holds already";
		case GrabRefusal::Full: return "held by as many as may hold";
		default: return "not rolled";
	}
}

// 4.25: the people held, each with its own holders, bites and clock. A
// small table: hits happen only near the player, where few fight at once.
inline constexpr UInt32 kGrabMostVictims = 8;

struct HeldPerson {
	UInt32 refId = 0;
	bool essential = false;
	GrabState g;
};

struct PeopleGrab {
	HeldPerson victims[kGrabMostVictims];
	UInt32 count = 0;
};

inline HeldPerson* VictimOf(PeopleGrab& p, UInt32 refId) {
	for (UInt32 i = 0; i < p.count; ++i) {
		if (p.victims[i].refId == refId) {
			return &p.victims[i];
		}
	}
	return nullptr;
}

// The victim's entry, a new one if it has none; nullptr when the table is
// full.
inline HeldPerson* AddVictim(PeopleGrab& p, UInt32 refId, bool essential) {
	if (HeldPerson* v = VictimOf(p, refId)) {
		return v;
	}
	if (p.count >= kGrabMostVictims) {
		return nullptr;
	}
	HeldPerson& v = p.victims[p.count++];
	v = HeldPerson{};
	v.refId = refId;
	v.essential = essential;
	return &v;
}

inline void RemoveVictim(PeopleGrab& p, UInt32 refId) {
	for (UInt32 i = 0; i < p.count; ++i) {
		if (p.victims[i].refId != refId) {
			continue;
		}
		for (UInt32 j = i + 1; j < p.count; ++j) {
			p.victims[j - 1] = p.victims[j];
		}
		--p.count;
		p.victims[p.count] = HeldPerson{};
		return;
	}
}

// The person `holder` holds, 0 for none.
inline UInt32 VictimHeldBy(const PeopleGrab& p, UInt32 holder) {
	for (UInt32 i = 0; i < p.count; ++i) {
		if (Holds(p.victims[i].g, holder)) {
			return p.victims[i].refId;
		}
	}
	return 0;
}

// Nobody holds the victim and its bites are forgotten: the entry can go.
inline bool VictimDone(const HeldPerson& v) { return v.g.count == 0 && v.g.bites == 0; }

enum class PersonBite : UInt8 { Damage, Kill, LetGo };

// A bite on a person: damage before the last; the last kills, or lets an
// essential person go (Nadi, 2026-12-01: "3. ok").
inline PersonBite PersonBiteOutcome(bool lethal, bool essential) {
	if (!lethal) {
		return PersonBite::Damage;
	}
	return essential ? PersonBite::LetGo : PersonBite::Kill;
}

enum class Blow : UInt8 { None, Own, Helper };

// A landed blow on a holder: its victim's own counts toward StruggleHits;
// anyone else's frees that holder at once (Nadi, 2026-12-01: "ein schlag auf
// einen halter entfernt diesen! aber nur diesen einen"), a walker's swing
// does nothing.
inline Blow BlowOnHolder(bool byVictim, bool byWalker) {
	if (byVictim) {
		return Blow::Own;
	}
	return byWalker ? Blow::None : Blow::Helper;
}

}  // namespace walkers
