#pragma once

// A walker's hand on what it holds (docs/walkers-spec.md 4.26; Nadi,
// 2026-12-02: "der walker grabt nicht wirklich den arm des npcs", then "ja
// soll er aber auch ohne obvr für flat gamer"). The hold idle
// (WalkersGrabHold.kf) only raises both hands before the walker's chest, so
// its hands closed on air beside a person. Here the holder's nearer arm is
// solved as two bones from its shoulder onto the held arm, after the
// animation and before the world is drawn (GripIk.cpp), and a held arm is
// raised to meet the hand: a walker's shoulder stands about 105 units up, a
// hanging wrist about 62, and its arm is 36 long - it cannot reach a hanging
// forearm from where it stands (derived from the skeleton's lengths, OBVR's
// body check: 21.8 + 14.8 units an arm).
//
// Who lays the hand on: Walkers for every person held and for the player
// played flat; in VR OBVR lays the hand on the player's forearms (its
// game/WalkerGripLogic.h, the controllers' place is OBVR's to know), and
// Walkers only the body holders' (4.25's third and fourth), which OBVR
// leaves alone.
//
// The skeleton: the zombie's and MOO's zombie's carry the human Bip01 names
// (read with pyffi 2026-10-28), each bone along its +x, the elbow a hinge
// about the upper bone's z - the rig OBVR's SolveLimb is written for, taken
// over here without the stretch and the softened reach it has for the
// player's own arms.
//
// The weight eases a grip in and out (kGripEaseSeconds), and it blends the
// solve's inputs, not its rotations: the target goes from the animation's own
// wrist to the grip, the elbow's way from the animation's own elbow to the
// grip's - at a small weight the solve gives back the animation's arm, so
// taking hold does not snap. Pure, over plain values; GripIkLogicTest covers
// every flow.

#include "GrabLogic.h"
#include "PoseLogic.h"

namespace walkers {

namespace grip {

inline Vec3 Add(const Vec3& a, const Vec3& b) { return Vec3{a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 Sub(const Vec3& a, const Vec3& b) { return Vec3{a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 Scale(const Vec3& a, float k) { return Vec3{a.x * k, a.y * k, a.z * k}; }
inline float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline Vec3 Cross(const Vec3& a, const Vec3& b) {
	return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline float Length(const Vec3& a) { return std::sqrt(Dot(a, a)); }

inline bool Finite(float v) { return v == v && v < 3.0e38f && v > -3.0e38f; }
inline bool Finite(const Vec3& p) { return Finite(p.x) && Finite(p.y) && Finite(p.z); }

// The unit along `a`, or false (and `out` untouched) for one too short or
// not a number.
inline bool Unit(const Vec3& a, Vec3& out, float shortest = 1e-5f) {
	const float l = Length(a);
	if (!(l > shortest) || !Finite(l)) {
		return false;
	}
	out = Scale(a, 1.0f / l);
	return true;
}

inline Vec3 Lerp(const Vec3& a, const Vec3& b, float t) { return Add(a, Scale(Sub(b, a), t)); }

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// A rotation from its three columns: where the local x, y and z point in
// the parent's space (Mul(rotation, v) carries a local vector out).
inline Mat3 FromColumns(const Vec3& x, const Vec3& y, const Vec3& z) {
	Mat3 m{};
	m.m[0][0] = x.x;
	m.m[1][0] = x.y;
	m.m[2][0] = x.z;
	m.m[0][1] = y.x;
	m.m[1][1] = y.y;
	m.m[2][1] = y.z;
	m.m[0][2] = z.x;
	m.m[1][2] = z.y;
	m.m[2][2] = z.z;
	return m;
}

inline Vec3 Column(const Mat3& m, int c) { return Vec3{m.m[0][c], m.m[1][c], m.m[2][c]}; }

inline Mat3 Transposed(const Mat3& m) {
	Mat3 t{};
	for (int r = 0; r < 3; ++r) {
		for (int c = 0; c < 3; ++c) {
			t.m[r][c] = m.m[c][r];
		}
	}
	return t;
}

}  // namespace grip

// ------------------------------------------------------------ Two bones
//
// A limb of two bones from `root` (the shoulder) to its end (the wrist)
// through the joint (the elbow), the joint pointing towards `pole` across the
// root-target line. A target too far: the limb points straight at it and
// ends short. A target closer than the bones can fold: folded as far as it
// goes. The joint is never quite straight (0.1 % short), so its hinge stays
// defined.
struct LimbInput {
	Vec3 root{0.0f, 0.0f, 0.0f};
	float upperLength = 0.0f;
	float lowerLength = 0.0f;
	Vec3 target{0.0f, 0.0f, 0.0f};
	Vec3 pole{0.0f, 0.0f, -1.0f};
};

struct LimbSolve {
	bool valid = false;
	Vec3 joint{0.0f, 0.0f, 0.0f};
	Vec3 end{0.0f, 0.0f, 0.0f};        // the target, or short of it
	Mat3 upperRot = IdentityMat();      // world: x to the joint, z the hinge
	Mat3 lowerRot = IdentityMat();      // world: x to the end, z the same hinge
	bool reached = false;               // the end at the target
	float shortUnits = 0.0f;            // how far short of it, when not (negative: folded, past it)
};

inline constexpr float kLimbStraightShare = 0.999f;

inline LimbSolve SolveLimb(const LimbInput& in) {
	using namespace grip;
	LimbSolve s;
	if (!Finite(in.root) || !Finite(in.target) || !Finite(in.pole) || !(in.upperLength > 1e-3f) ||
	    !(in.lowerLength > 1e-3f) || !Finite(in.upperLength) || !Finite(in.lowerLength)) {
		return s;
	}
	const Vec3 toTarget = Sub(in.target, in.root);
	Vec3 u{};
	if (!Unit(toTarget, u, 1e-3f)) {
		return s;  // the target on the root: no direction to reach in
	}
	const float d = Length(toTarget);
	const float a = in.upperLength;
	const float b = in.lowerLength;
	const float maxD = (a + b) * kLimbStraightShare;
	const float folded = a > b ? a - b : b - a;
	const float minD = folded + 0.001f * (a + b);
	const float dc = Clamp(d, minD, maxD);
	// The bend plane: the pole's part across the line, or - a pole on the
	// line - any direction across it.
	Vec3 v{};
	if (!Unit(Sub(in.pole, Scale(u, Dot(in.pole, u))), v, 1e-4f)) {
		const Vec3 helper = (u.z < 0.9f && u.z > -0.9f) ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
		Unit(Cross(u, helper), v);
		v = Cross(v, u);
	}
	const float cosA = Clamp((a * a + dc * dc - b * b) / (2.0f * a * dc), -1.0f, 1.0f);
	const float sinA = std::sqrt(1.0f - cosA * cosA);
	const Vec3 xu = Add(Scale(u, cosA), Scale(v, sinA));
	const Vec3 yu = Sub(Scale(v, cosA), Scale(u, sinA));
	const Vec3 zu = Cross(xu, yu);
	s.joint = Add(in.root, Scale(xu, a));
	s.end = Add(in.root, Scale(u, dc));
	Vec3 xl{};
	if (!Unit(Sub(s.end, s.joint), xl)) {
		return LimbSolve{};
	}
	const Vec3 yl = Cross(zu, xl);
	s.upperRot = FromColumns(xu, yu, zu);
	s.lowerRot = FromColumns(xl, yl, zu);
	s.shortUnits = d - dc;
	s.reached = s.shortUnits < 0.01f && s.shortUnits > -0.01f;
	s.valid = true;
	return s;
}

// ------------------------------------------------------------ Who, and where
//
// What Walkers lays on for one holder: nothing (OBVR's, in VR on the
// player's forearms), the held arm raised with the hand on it, or the hand
// on the victim's upper arm (a body holder).
enum class GripKind : UInt8 { None = 0, HeldArm = 1, OnBody = 2 };

inline GripKind GripFor(bool victimIsPlayer, bool vr, Arm arm) {
	if (arm == Arm::Body) {
		return GripKind::OnBody;
	}
	if (!HasForearm(arm)) {
		return GripKind::None;
	}
	return victimIsPlayer && vr ? GripKind::None : GripKind::HeldArm;
}

inline const char* GripKindName(GripKind kind) {
	return kind == GripKind::HeldArm ? "the held arm" : (kind == GripKind::OnBody ? "the torso" : "none");
}

// An arm's three bones by the skeleton's names.
struct ArmBones {
	const char* upper;
	const char* fore;
	const char* hand;
};

inline ArmBones ArmBoneNames(bool left) {
	return left ? ArmBones{"Bip01 L UpperArm", "Bip01 L Forearm", "Bip01 L Hand"}
	            : ArmBones{"Bip01 R UpperArm", "Bip01 R Forearm", "Bip01 R Hand"};
}

// Which of the victim's arms a holder's hand goes to: the held arm itself;
// for a body holder the arm of the side it stands on.
inline bool VictimArmLeft(Arm arm, Arm standsOn) {
	return arm == Arm::Left || (arm == Arm::Body && standsOn == Arm::Left);
}

// How far up a forearm from the wrist the walker's wrist goes, in game
// units (5 units are 7 cm): around the forearm, not on the hand - OBVR's
// kGripBackUnits.
inline constexpr float kGripBackUnits = 5.0f;

// The point the hand closes on, on the bone from `inner` to `outer`: a held
// arm (the forearm, elbow to wrist) kGripBackUnits back from the wrist - the
// middle of a forearm shorter than twice that; a body holder's the middle
// of the upper arm (shoulder to elbow).
// Where on an upper arm a body holder's hand goes, as a share from the
// shoulder: the first hand the middle, a second a quarter down, a third
// three quarters - two hands on one arm lay on one point and through each
// other before (run 2026-12-03 11:23: two walkers' wrists at 255.4 -1676.4).
inline constexpr UInt32 kBodyPlaces = 3;

inline float BodyGripShare(UInt32 place) {
	constexpr float kShares[kBodyPlaces] = {0.5f, 0.25f, 0.75f};
	return kShares[place % kBodyPlaces];
}

// The first place none of the other hands on that arm has (`taken`, `count`
// of them); all taken: the first again.
inline UInt32 FreeBodyPlace(const UInt8* taken, UInt32 count) {
	for (UInt32 place = 0; place < kBodyPlaces; ++place) {
		bool used = false;
		for (UInt32 i = 0; i < count; ++i) {
			used = used || taken[i] == place;
		}
		if (!used) {
			return place;
		}
	}
	return 0;
}

inline bool GripPointOn(GripKind kind, const Vec3& inner, const Vec3& outer, Vec3& out, float bodyShare = 0.5f) {
	using namespace grip;
	if (kind == GripKind::None || !Finite(inner) || !Finite(outer)) {
		return false;
	}
	Vec3 axis{};
	if (!Unit(Sub(outer, inner), axis, 1e-3f)) {
		return false;
	}
	const float length = Length(Sub(outer, inner));
	if (kind == GripKind::OnBody) {
		out = Lerp(inner, outer, bodyShare);
		return true;
	}
	if (length < 2.0f * kGripBackUnits) {
		out = Lerp(inner, outer, 0.5f);
		return true;
	}
	out = Sub(outer, Scale(axis, kGripBackUnits));
	return true;
}

// ------------------------------------------------------------ The held arm
//
// A held arm comes to meet the hand: its wrist goes out from its shoulder
// towards the holder's shoulder, half the way plus the grip's own back-off -
// so the two wrists meet in the middle and both elbows stay bent - never
// less than kHeldArmLeastShare of the arm's length nor more than
// kHeldArmMostShare, and a little below the line between the shoulders
// (kHeldArmDropShare a unit out): an arm pulled at, not held out level.
// Not measured as the right amounts: looked at in the harness's films.
inline constexpr float kHeldArmLeastShare = 0.45f;
inline constexpr float kHeldArmMostShare = 0.9f;
inline constexpr float kHeldArmDropShare = 0.25f;

inline bool HeldWristPoint(const Vec3& victimShoulder, float victimArmLength, const Vec3& holderShoulder, Vec3& out) {
	using namespace grip;
	if (!Finite(victimShoulder) || !Finite(holderShoulder) || !(victimArmLength > 1.0f) || !Finite(victimArmLength)) {
		return false;
	}
	Vec3 dir{};
	if (!Unit(Sub(holderShoulder, victimShoulder), dir, 1e-3f)) {
		return false;
	}
	const float apart = Length(Sub(holderShoulder, victimShoulder));
	const float outBy = Clamp(apart * 0.5f + kGripBackUnits * 0.5f, victimArmLength * kHeldArmLeastShare,
	                          victimArmLength * kHeldArmMostShare);
	out = Add(victimShoulder, Scale(dir, outBy));
	out.z -= outBy * kHeldArmDropShare;
	return true;
}

// How far a held arm comes to meet the hand at most, in units: what the
// reach of a holder grows by when the arm it takes is raised (the wrist
// kHeldArmMostShare of 36.6 units out, the grip kGripBackUnits back, less
// the drop's loss - derived, not measured).
inline constexpr float kHeldArmMeetsUnits = 23.0f;

// A holder's reach for the hit that grabs (GrabLogic.h ReachVerdict):
// [Grab] ReachUnits to a point that stays where it is, and the held arm's
// way to meet it on top.
inline float HoldReachUnits(const GrabSettings& s, GripKind kind) {
	return kind == GripKind::HeldArm ? s.reachUnits + kHeldArmMeetsUnits : s.reachUnits;
}

// Where a lunge of `by` units ends: from the walker's spot towards the
// point, on the ground. False for no lunge or a point on the walker's spot.
inline bool LungeSpot(float fromX, float fromY, float pointX, float pointY, float by, float& toX, float& toY) {
	const float dx = pointX - fromX;
	const float dy = pointY - fromY;
	const float length = std::sqrt(dx * dx + dy * dy);
	if (!(by > 0.0f) || !(length >= 1.0f) || !grip::Finite(length)) {
		return false;
	}
	toX = fromX + dx / length * by;
	toY = fromY + dy / length * by;
	return true;
}

// Where a test grab stands its walker, units from its victim's spot: 62 as
// before where no hand is laid on here (the hold idle's hands about 45
// ahead of it meet the body), nearer for a held arm - the shoulders within
// its reach - and nearer still for a torso holder, whose points stay where
// they are: 38 since 4.27 (at 45 a walker straight before the player had
// both hands 9 to 10 units short of the shoulders, run 2026-12-03 12:51).
// Not measured as the right amounts: looked at in the films.
inline float TestStandUnits(GripKind kind) {
	return kind == GripKind::HeldArm ? 52.0f : (kind == GripKind::OnBody ? 38.0f : 62.0f);
}

// ------------------------------------------------------------ One arm's plan
//
// The farthest reach laid on, as a share of the arm's two bones: farther and
// the grip does not hold (the holder has not got there yet, or was torn
// away) - GripPlan::tooFar. Between the arm's length and this it points straight at the grip
// and ends short of it: it reaches for what it holds. OBVR's kGripMostReach.
inline constexpr float kGripMostReach = 2.5f;

inline constexpr float kGripEaseSeconds = 0.25f;

struct GripInput {
	Vec3 shoulder{0.0f, 0.0f, 0.0f};   // the upper arm bone, world
	float upperLength = 0.0f;          // upper arm to forearm, units
	float foreLength = 0.0f;           // forearm to hand
	Vec3 bodyRight{1.0f, 0.0f, 0.0f};  // the body's right, world, unit
	float side = 1.0f;                 // +1 its right arm, -1 its left
	Vec3 grip{0.0f, 0.0f, 0.0f};       // where the wrist goes, world
	Vec3 animElbow{0.0f, 0.0f, 0.0f};  // the animation's forearm bone, world
	Vec3 animWrist{0.0f, 0.0f, 0.0f};  // the animation's hand bone, world
	float weight = 1.0f;               // 0 the animation, 1 the grip
};

struct GripPlan {
	bool use = false;
	// Past the farthest reach: the grip does not hold (its weight goes down,
	// GripEntry::reaches), but the arm is still planned - written with the
	// falling weight it eases back to its animation. Left to the animation
	// from one frame to the next, an arm that pointed straight at a holder
	// torn 90 units off snapped back (run 2026-12-03 12:51: refused at
	// weight 1.00).
	bool tooFar = false;
	LimbInput limb;
	const char* why = "";
};

inline GripPlan PlanGrip(const GripInput& in) {
	using namespace grip;
	GripPlan plan;
	if (!(in.weight > 0.0f)) {
		plan.why = "no weight";
		return plan;
	}
	if (!Finite(in.shoulder) || !Finite(in.grip) || !Finite(in.animElbow) || !Finite(in.animWrist) ||
	    !Finite(in.bodyRight) || !(in.upperLength > 1.0f) || !(in.foreLength > 1.0f)) {
		plan.why = "a bone that reads as nothing";
		return plan;
	}
	const float reach = Length(Sub(in.grip, in.shoulder));
	plan.tooFar = !(reach <= (in.upperLength + in.foreLength) * kGripMostReach);
	const float w = Clamp(in.weight, 0.0f, 1.0f);
	// The elbow's way: the grip's down and out to the arm's side; the
	// animation's from its own elbow across the shoulder-wrist line.
	const Vec3 gripPole = Add(Vec3{0.0f, 0.0f, -1.0f}, Scale(in.bodyRight, 0.6f * in.side));
	const Vec3 animPole = Sub(in.animElbow, in.shoulder);
	plan.limb.root = in.shoulder;
	plan.limb.upperLength = in.upperLength;
	plan.limb.lowerLength = in.foreLength;
	plan.limb.target = Lerp(in.animWrist, in.grip, w);
	plan.limb.pole = Lerp(animPole, gripPole, w);
	plan.use = true;
	plan.why = plan.tooFar ? "out of reach" : "laid on";
	return plan;
}

// One frame of the weight: towards 1 while held, towards 0 after.
inline float StepGripWeight(float weight, bool held, float dtSeconds) {
	if (!(dtSeconds >= 0.0f) || !grip::Finite(dtSeconds)) {
		return weight;
	}
	const float step = dtSeconds / kGripEaseSeconds;
	return grip::Clamp(held ? weight + step : weight - step, 0.0f, 1.0f);
}

// Which of the walker's hands takes hold: the one nearer the point as its
// animation has it - the hold idle raises both before it.
enum class WalkerHand : UInt8 { None = 0, Left = 1, Right = 2 };

inline WalkerHand WalkerHandFor(bool leftFound, const Vec3& leftWrist, bool rightFound, const Vec3& rightWrist,
                                const Vec3& point) {
	using namespace grip;
	const bool left = leftFound && Finite(leftWrist);
	const bool right = rightFound && Finite(rightWrist);
	if (!left && !right) {
		return WalkerHand::None;
	}
	if (!left) {
		return WalkerHand::Right;
	}
	if (!right) {
		return WalkerHand::Left;
	}
	const Vec3 l = Sub(leftWrist, point);
	const Vec3 r = Sub(rightWrist, point);
	return Dot(l, l) <= Dot(r, r) ? WalkerHand::Left : WalkerHand::Right;
}

// An arm is written by its two turns alone, never by a place. The first
// build put the forearm's local place where the solve had the elbow and read
// the bones' lengths from the world places of the frame before; with nodes of
// the skeleton's own between the two bones the place written did not land
// where it was meant, the next frame read a longer arm, and within a quarter
// second a bandit's arm was a 105-unit streak (run 2026-12-03 11:15: "the
// held wrist 105.5 out"). A length now comes from the locals, which nobody
// here writes.

// A node's frame in an ancestor's: the locals from the ancestor's child down
// to the node, composed. None: the ancestor's own frame.
inline BoneFrame FrameUnder(const BoneFrame* locals, UInt32 count) {
	BoneFrame frame{IdentityMat(), Vec3{0.0f, 0.0f, 0.0f}, 1.0f};
	for (UInt32 i = 0; i < count; ++i) {
		frame = ChildWorld(frame, locals[i]);
	}
	return frame;
}

// A bone's length in the world: its child's place in its own frame times its
// world scale (0 or less counts as 1).
inline float BoneLength(const Vec3& childInBone, float worldScale) {
	return grip::Length(childInBone) * (worldScale > 0.0f ? worldScale : 1.0f);
}

// The two local turns that put the upper arm at `upperRot` and the forearm at
// `lowerRot` (both world): the upper arm under its parent's world turn, the
// forearm under its own parent's - the upper arm's new turn carried through
// `between`, the forearm's parent's turn in the upper arm's frame (the
// identity when the upper arm is the parent).
struct ArmTurns {
	Mat3 upperLocal;
	Mat3 foreLocal;
};

inline ArmTurns TurnsFor(const Mat3& parentWorldRot, const Mat3& upperRot, const Mat3& between, const Mat3& lowerRot) {
	return ArmTurns{Mul(grip::Transposed(parentWorldRot), upperRot),
	                Mul(grip::Transposed(Mul(upperRot, between)), lowerRot)};
}

// How deep `node` hangs under `ancestor`: 1 its child, 2 its grandchild, at
// most `most`; 0 when it does not. A skeleton may hang a forearm under nodes
// of its own ("ReScale R UpperArm" between the upper arm and the forearm in
// the player's game's human skeleton; the grip refused every person for it,
// run 2026-12-03 11:06) - the arm is one all the same.
inline constexpr UInt32 kArmMostBetween = 3;

template <typename ParentOf>
inline UInt32 DepthUnder(UInt32 node, UInt32 ancestor, UInt32 most, ParentOf parentOf) {
	if (node == 0 || ancestor == 0) {
		return 0;
	}
	UInt32 at = node;
	for (UInt32 depth = 1; depth <= most; ++depth) {
		at = parentOf(at);
		if (at == 0) {
			return 0;
		}
		if (at == ancestor) {
			return depth;
		}
	}
	return 0;
}

// ------------------------------------------------------------ The table
//
// The grips Walkers lays on, one a holder: the tick names the holds
// (StepGripTable), each entry's weight eases in while it is named and out
// after, and an entry eased out is free again. `serial` changes whenever a
// slot is given to another hold, so what the engine's side keeps for a slot
// (its bones) is dropped with it.
struct GripHold {
	UInt32 holder = 0;  // the walker's reference
	UInt32 victim = 0;  // the reference it holds (the player's 0x14 too)
	Arm arm = Arm::None;
	GripKind kind = GripKind::None;
};

inline constexpr UInt32 kGripMost = kGrabMostHolders * (1 + kGrabMostVictims);

struct GripEntry {
	GripHold hold;
	float weight = 0.0f;
	bool held = false;
	// The frame before showed the hand can be laid on (the engine's side sets
	// it, each frame). The weight rises only while it does: a grip starts and
	// comes back from nothing, never at the weight the time alone would give.
	bool reaches = false;
	// 4.28: the frame before found the walker's hand past its farthest reach
	// (GripPlan::tooFar; a torso holder's either hand) - the engine's side
	// sets it each frame. A person's hold lets go when that lasts
	// (GrabLogic.h kOutOfReachLetGoSeconds).
	bool outOfReach = false;
	UInt32 serial = 0;
};

struct GripTable {
	GripEntry entries[kGripMost];
	UInt32 used = 0;      // entries with a holder
	UInt32 serials = 0;
};

inline bool SameHold(const GripHold& a, const GripHold& b) {
	return a.holder == b.holder && a.victim == b.victim && a.arm == b.arm && a.kind == b.kind;
}

inline void StepGripTable(GripTable& t, const GripHold* holds, UInt32 count, float dtSeconds) {
	for (GripEntry& e : t.entries) {
		e.held = false;
	}
	for (UInt32 i = 0; i < count; ++i) {
		const GripHold& h = holds[i];
		if (h.holder == 0 || h.victim == 0 || h.kind == GripKind::None) {
			continue;
		}
		GripEntry* mine = nullptr;
		GripEntry* free = nullptr;
		for (GripEntry& e : t.entries) {
			if (e.hold.holder == h.holder) {
				mine = &e;
				break;
			}
			if (free == nullptr && e.hold.holder == 0) {
				free = &e;
			}
		}
		if (mine != nullptr && !SameHold(mine->hold, h)) {
			// The same walker on another victim or arm: its grip starts anew.
			mine->hold = h;
			mine->weight = 0.0f;
			mine->reaches = false;
			mine->outOfReach = false;
			mine->serial = ++t.serials;
		} else if (mine == nullptr && free != nullptr) {
			mine = free;
			*mine = GripEntry{};
			mine->hold = h;
			mine->serial = ++t.serials;
			++t.used;
		}
		if (mine != nullptr) {
			mine->held = true;
		}
	}
	for (GripEntry& e : t.entries) {
		if (e.hold.holder == 0) {
			continue;
		}
		e.weight = StepGripWeight(e.weight, e.held && e.reaches, dtSeconds);
		if (!e.held && !(e.weight > 0.0f)) {
			e = GripEntry{};
			--t.used;
		}
	}
}

// 4.28: whether the frame before found `holder`'s hand on `victim` past its
// farthest reach; false with no such grip (another victim, none at all).
inline bool GripOutOfReachIn(const GripTable& t, UInt32 holder, UInt32 victim) {
	for (const GripEntry& e : t.entries) {
		if (e.hold.holder == holder) {
			return e.hold.victim == victim && e.outOfReach;
		}
	}
	return false;
}

// ------------------------------------------------------------ The hook
//
// The grips are laid on right before the world is drawn - after the actors'
// animation, which writes the arms' bones anew every frame, the tick's own
// place (xOBSE's task queue) lies before it. Oblivion 1.2.416 draws the
// world by one call, read in the EXE 2026-12-03:
//
//   0040D658  E8 D3 F1 FF FF   call 0040C830
//
// (OBVR's GameAddresses.h: "the ordinary world pass"; 0040C830 is the
// function OBVR detours at its entry, which this call still reaches.) The
// call is turned to a thunk that saves every register and the flags, calls
// the step, restores them and jumps on to whatever the call went to - the
// engine's function, or another plugin's hook already there. A jump at the
// place is such a hook too (Blockhead's: a jump to its own code, which calls
// the render itself and jumps back to 0040D65D; read in the slot's game,
// 2026-12-03): the thunk keeps registers, flags and the stack as they were,
// so it stands before a jump as before a call. Anything else at that place:
// left alone, no grips.
inline constexpr UInt32 kWorldRenderCall = 0x0040D658;
inline constexpr UInt32 kWorldRender = 0x0040C830;
inline constexpr UInt8 kCallOpcode = 0xE8;
inline constexpr UInt8 kJumpOpcode = 0xE9;

inline UInt32 RelativeTo(UInt32 instruction, UInt32 target) { return target - (instruction + 5); }

struct CallRead {
	bool ok = false;
	UInt32 target = 0;
	const char* why = "";
};

// The five bytes at `site` read as a call or a jump with a 32-bit offset.
inline CallRead ReadCall(const UInt8* bytes, UInt32 site) {
	CallRead r;
	if (bytes == nullptr || (bytes[0] != kCallOpcode && bytes[0] != kJumpOpcode)) {
		r.why = "no call or jump there";
		return r;
	}
	UInt32 rel = 0;
	std::memcpy(&rel, bytes + 1, 4);
	r.target = site + 5 + rel;
	if (r.target < 0x00010000) {
		r.why = "the call goes nowhere";
		return r;
	}
	r.ok = true;
	r.why = bytes[0] == kCallOpcode && r.target == kWorldRender ? "the engine's own"
	                                                            : "another plugin's hook, kept behind ours";
	return r;
}

// pushad; pushfd; call step; popfd; popad; jmp target
inline constexpr UInt32 kGripThunkBytes = 14;

inline void WriteGripThunk(UInt8* out, UInt32 thunkAt, UInt32 step, UInt32 target) {
	out[0] = 0x60;
	out[1] = 0x9C;
	out[2] = kCallOpcode;
	const UInt32 callRel = RelativeTo(thunkAt + 2, step);
	std::memcpy(out + 3, &callRel, 4);
	out[7] = 0x9D;
	out[8] = 0x61;
	out[9] = 0xE9;
	const UInt32 jumpRel = RelativeTo(thunkAt + 9, target);
	std::memcpy(out + 10, &jumpRel, 4);
}

// The engine's world update of a node and what hangs on it (0x00707370,
// thiscall (float time, int flags) - OBVR's kUpdateNodeTransforms): its
// first bytes, so a patched one is not called.
inline constexpr UInt32 kUpdateNode = 0x00707370;
// fld [esp+4]; push esi; mov esi,ecx; mov ecx,[esp+0xC]; mov eax,[esi];
// mov edx,[eax+0x60] - read from Steam's Oblivion.exe.
inline constexpr UInt32 kUpdateNodeRead = 16;
inline constexpr UInt8 kUpdateNodeBytes[kUpdateNodeRead] = {0xD9, 0x44, 0x24, 0x04, 0x56, 0x8B, 0xF1, 0x8B,
                                                            0x4C, 0x24, 0x0C, 0x8B, 0x06, 0x8B, 0x50, 0x60};
// Where an instruction ends, from the fifth byte on: a detour's jump takes
// five bytes and fills up to one of these with nops.
inline constexpr UInt32 kUpdateNodeEnds[] = {5, 7, 11, 13};

// The time the next step eases by: the ticks' time since the last step. With
// nothing held and no grip easing out no step runs, and no time waits for
// one - else the first grip after a quiet minute came in at full weight in
// its first frame (run 2026-12-03 11:01, "weight 1.00" in the first line).
inline float GripTimeWaiting(float waiting, float dt, UInt32 holds, UInt32 used) {
	if (holds == 0 && used == 0) {
		return 0.0f;
	}
	return dt > 0.0f && dt < 1.0f ? waiting + dt : waiting;
}

// What stands at the node update's entry. Another plugin's detour is a jump
// over the first instructions, filled with nops up to an instruction's end,
// the bytes behind it still the EXE's - OBNG's reads E9 FB D0 A0 78 90 90 and
// then the EXE's 8B 4C 24 0C (the slot's game, 2026-12-03 10:43); such a
// function is called as before (OBVR's TorchFire.cpp does the same).
// Anything else is not this function: no hands laid on.
enum class EntryRead { Engine, Detoured, Unknown };

inline EntryRead ReadUpdateNode(const UInt8* bytes) {
	if (bytes == nullptr) {
		return EntryRead::Unknown;
	}
	if (std::memcmp(bytes, kUpdateNodeBytes, kUpdateNodeRead) == 0) {
		return EntryRead::Engine;
	}
	if (bytes[0] != kJumpOpcode) {
		return EntryRead::Unknown;
	}
	for (const UInt32 end : kUpdateNodeEnds) {
		bool nops = true;
		for (UInt32 i = 5; i < end; ++i) {
			nops = nops && bytes[i] == 0x90;
		}
		if (nops && std::memcmp(bytes + end, kUpdateNodeBytes + end, kUpdateNodeRead - end) == 0) {
			return EntryRead::Detoured;
		}
	}
	return EntryRead::Unknown;
}

inline const char* EntryReadName(EntryRead read) {
	switch (read) {
		case EntryRead::Engine:
			return "the engine's own";
		case EntryRead::Detoured:
			return "behind another plugin's detour";
		case EntryRead::Unknown:
			break;
	}
	return "unknown";
}

}  // namespace walkers
