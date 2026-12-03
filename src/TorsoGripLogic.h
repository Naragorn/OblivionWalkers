#pragma once

// A walker's two hands on a torso (docs/walkers-spec.md 4.27; Nadi,
// 2026-12-03 on 4.26's films: "lassen wir walker nun auch nicht nur arme
// sondern auch torsos grabben"). Before, a holder of the body (4.25's third
// and fourth) laid one hand on an upper arm, and no walker went for the
// body while an arm was free. Now a walker that comes from behind, and by
// [Grab] TorsoPercent one that comes from the front, takes the torso: both
// hands on the shoulders, each to the shoulder on its own side so no arm
// crosses the other. One that stands beside its victim and finds the arm
// taken lays one hand on the near shoulder and the other on that upper arm.
//
// The plan (which hand goes where) is made once, when the hold's bones are
// looked up, and kept: made anew every frame, a holder near the line
// between "beside" and "before" would swap its hands' places from one frame
// to the next.
//
// Pure: plain values in, plain values out (tests/TorsoGripLogicTest.cpp).
// None of the units below are measured; they were looked at in the
// harness's films.

#include "GripIkLogic.h"

namespace walkers {

// ---------------------------------------------- Where a walker stands
//
// Before its victim within kStandFrontDegrees of the victim's forward,
// behind it within kStandBehindDegrees of its back, else beside it.
enum class Stand : UInt8 { Side = 0, Front = 1, Behind = 2 };

inline constexpr float kStandFrontDegrees = 45.0f;
inline constexpr float kStandBehindDegrees = 60.0f;

// How far off the victim's forward a walker stands, degrees, 0 straight
// ahead to 180 straight behind: `headingRadians` the victim's heading
// (Oblivion's z angle: 0 looks along +y, its right is +x), dx and dy the
// walker's place minus the victim's. -1: on one spot, or a value that is
// not a number.
inline float OffForwardDegrees(float headingRadians, float dx, float dy) {
	if (!grip::Finite(headingRadians) || !grip::Finite(dx) || !grip::Finite(dy) || !(dx * dx + dy * dy >= 1.0f)) {
		return -1.0f;
	}
	const float s = std::sin(headingRadians);
	const float c = std::cos(headingRadians);
	return std::atan2(std::fabs(dx * c - dy * s), dx * s + dy * c) * 57.29578f;
}

// Where it stands by that angle. Not known: beside it - an arm, as before
// 4.27.
inline Stand StandOf(float headingRadians, float dx, float dy) {
	const float degrees = OffForwardDegrees(headingRadians, dx, dy);
	if (degrees < 0.0f) {
		return Stand::Side;
	}
	if (degrees <= kStandFrontDegrees) {
		return Stand::Front;
	}
	return degrees >= 180.0f - kStandBehindDegrees ? Stand::Behind : Stand::Side;
}

// Whether the player sees a walker `offForwardDegrees` off where he looks
// (Nadi, 2026-12-03: "den player dürfen sie wenn er in 3rd person ist von
// allen richtungen grabben. in 1st person (und damit auch obvr full vr mode)
// nur im sichtfeld"): in third person from every side; in first person only
// within kFirstPersonViewDegrees of the view - a hit from beside or behind
// him stays a hit. The 60 are chosen, not measured: a headset shows about 50
// to 55 degrees to either side, a flat game's 75-degree picture 37, and a
// walker a little outside the picture still reaches into it. An angle that
// is not known: not seen.
inline constexpr float kFirstPersonViewDegrees = 60.0f;

inline bool SeenByPlayer(bool thirdPerson, float offForwardDegrees) {
	return thirdPerson || (offForwardDegrees >= 0.0f && offForwardDegrees <= kFirstPersonViewDegrees);
}

inline const char* StandName(Stand stand) {
	return stand == Stand::Front ? "before" : (stand == Stand::Behind ? "behind" : "beside");
}

// Whether a walker goes for the torso before an arm: from behind always,
// from the front by [Grab] TorsoPercent (`roll` 0..99), from the side never.
// TorsoPercent 0: never by choice - the torso only when the arms are taken,
// as before 4.27.
inline bool TorsoFirst(Stand stand, UInt32 torsoPercent, UInt32 roll) {
	if (torsoPercent == 0 || stand == Stand::Side) {
		return false;
	}
	return stand == Stand::Behind || roll < torsoPercent;
}

// ---------------------------------------------- Which hand goes where

// The victim's shoulder joints (its upper arm bones) and elbows (its
// forearm bones), world.
struct TorsoShape {
	Vec3 leftShoulder{0.0f, 0.0f, 0.0f};
	Vec3 rightShoulder{0.0f, 0.0f, 0.0f};
	Vec3 leftElbow{0.0f, 0.0f, 0.0f};
	Vec3 rightElbow{0.0f, 0.0f, 0.0f};
};

enum class TorsoTarget : UInt8 { None = 0, LeftShoulder = 1, RightShoulder = 2, UpperArm = 3 };

inline const char* TorsoTargetName(TorsoTarget target) {
	switch (target) {
		case TorsoTarget::LeftShoulder: return "the left shoulder";
		case TorsoTarget::RightShoulder: return "the right shoulder";
		case TorsoTarget::UpperArm: return "the upper arm";
		default: return "nothing";
	}
}

struct TorsoPlan {
	bool use = false;
	bool beside = false;    // one shoulder and that side's upper arm
	bool nearLeft = false;  // beside: the victim's left side
	TorsoTarget left = TorsoTarget::None;   // the holder's left hand's
	TorsoTarget right = TorsoTarget::None;  // its right hand's
};

// A holder is beside its victim when one shoulder is nearer it than the
// other by more than this share of the shoulders' width - about 53 degrees
// off the victim's forward or back, so every walker StandOf calls before or
// behind takes both shoulders.
inline constexpr float kTorsoBesideShare = 0.8f;

inline bool Finite(const TorsoShape& v) {
	return grip::Finite(v.leftShoulder) && grip::Finite(v.rightShoulder) && grip::Finite(v.leftElbow) &&
	       grip::Finite(v.rightElbow);
}

// The plan for a holder with the arms it has (`hasLeft`, `hasRight`; its
// shoulder joints, world): before or behind its victim both shoulders,
// beside it the near shoulder and the near upper arm; the hands take them
// the way their two ways together are shortest, the left hand the first on
// a tie. One arm: the nearer of the two. No arm, shoulders on one spot or a
// value that is not a number: no plan.
inline TorsoPlan PlanTorso(const TorsoShape& v, bool hasLeft, const Vec3& holderLeft, bool hasRight,
                           const Vec3& holderRight) {
	using namespace grip;
	TorsoPlan plan;
	if (!Finite(v) || (!hasLeft && !hasRight) || (hasLeft && !Finite(holderLeft)) ||
	    (hasRight && !Finite(holderRight))) {
		return plan;
	}
	const float width = Length(Sub(v.rightShoulder, v.leftShoulder));
	if (!(width > 1.0f)) {
		return plan;
	}
	const Vec3 mid = hasLeft && hasRight ? Lerp(holderLeft, holderRight, 0.5f) : (hasLeft ? holderLeft : holderRight);
	const float toLeft = Length(Sub(mid, v.leftShoulder));
	const float toRight = Length(Sub(mid, v.rightShoulder));
	plan.use = true;
	plan.beside = std::fabs(toLeft - toRight) > width * kTorsoBesideShare;
	plan.nearLeft = toLeft <= toRight;
	const TorsoTarget first = plan.beside ? (plan.nearLeft ? TorsoTarget::LeftShoulder : TorsoTarget::RightShoulder)
	                                      : TorsoTarget::LeftShoulder;
	const TorsoTarget second = plan.beside ? TorsoTarget::UpperArm : TorsoTarget::RightShoulder;
	const Vec3 firstAt = first == TorsoTarget::LeftShoulder ? v.leftShoulder : v.rightShoulder;
	const Vec3 secondAt = !plan.beside ? v.rightShoulder
	                                   : (plan.nearLeft ? Lerp(v.leftShoulder, v.leftElbow, 0.5f)
	                                                    : Lerp(v.rightShoulder, v.rightElbow, 0.5f));
	if (hasLeft && hasRight) {
		const float straight = Length(Sub(holderLeft, firstAt)) + Length(Sub(holderRight, secondAt));
		const float swapped = Length(Sub(holderLeft, secondAt)) + Length(Sub(holderRight, firstAt));
		plan.left = straight <= swapped ? first : second;
		plan.right = straight <= swapped ? second : first;
		return plan;
	}
	const TorsoTarget one = Length(Sub(mid, firstAt)) <= Length(Sub(mid, secondAt)) ? first : second;
	(hasLeft ? plan.left : plan.right) = one;
	return plan;
}

// ---------------------------------------------- Where each wrist is laid

// A hand lies on top of a shoulder: the point this far over the joint (the
// upper arm bone sits inside the shoulder), and the wrist this far back
// from it towards the holder's own shoulder, so the palm and not the wrist
// comes to lie on it.
inline constexpr float kShoulderUpUnits = 4.0f;
inline constexpr float kTorsoBackUnits = 4.0f;

// A shoulder's top a hand goes for when its own is out of `reach`: along
// the line of the shoulders towards the neck, just as far as the arm then
// reaches, and no farther than the neck. A walker that does not stand
// square to its victim cannot lay a hand on the far shoulder (run
// 2026-12-03 13:03, 50 degrees off the line behind it: "the right on the
// right shoulder, 12.5 short") - it takes the collar instead. `top` the
// shoulder's own top, `neck` the middle between both tops, `wristBack` what
// the wrist is then taken back from it.
inline Vec3 ShoulderTopWithin(const Vec3& top, const Vec3& neck, const Vec3& holderShoulder, float reach,
                              float wristBack) {
	using namespace grip;
	const Vec3 from = Sub(top, holderShoulder);
	const Vec3 along = Sub(neck, top);
	const float most = reach + wristBack;
	const float a = Dot(along, along);
	const float b = 2.0f * Dot(from, along);
	const float c = Dot(from, from) - most * most;
	if (!(c > 0.0f) || !(a > 1e-4f) || !(b < 0.0f)) {
		return top;  // within reach, no line to go along, or the neck no nearer
	}
	const float disc = b * b - 4.0f * a * c;
	const float t = disc > 0.0f ? (-b - std::sqrt(disc)) / (2.0f * a) : -b / (2.0f * a);
	return Lerp(top, neck, Clamp(t, 0.0f, 1.0f));
}

// The wrist's place for `target`, world: a shoulder as above; the upper arm
// of the plan's side at `armShare` from the shoulder (BodyGripShare, two
// hands on one arm take places of their own). `reach` the holder's arm at
// its longest: a shoulder farther than that is taken nearer the neck
// (ShoulderTopWithin); 0: the shoulder itself. False for no target or a
// value that is not a number.
inline bool TorsoPointFor(TorsoTarget target, bool nearLeft, const TorsoShape& v, const Vec3& holderShoulder,
                          float armShare, Vec3& out, float reach = 0.0f) {
	using namespace grip;
	if (target == TorsoTarget::None || !Finite(holderShoulder)) {
		return false;
	}
	if (target == TorsoTarget::UpperArm) {
		return GripPointOn(GripKind::OnBody, nearLeft ? v.leftShoulder : v.rightShoulder,
		                   nearLeft ? v.leftElbow : v.rightElbow, out, armShare);
	}
	const bool left = target == TorsoTarget::LeftShoulder;
	Vec3 top = left ? v.leftShoulder : v.rightShoulder;
	if (!Finite(top)) {
		return false;
	}
	top.z += kShoulderUpUnits;
	const Vec3& other = left ? v.rightShoulder : v.leftShoulder;
	if (reach > 0.0f && Finite(reach) && Finite(other)) {
		Vec3 neck = Lerp(left ? v.leftShoulder : v.rightShoulder, other, 0.5f);
		neck.z += kShoulderUpUnits;
		top = ShoulderTopWithin(top, neck, holderShoulder, reach, kTorsoBackUnits);
	}
	Vec3 back{};
	out = Unit(Sub(holderShoulder, top), back) ? Add(top, Scale(back, kTorsoBackUnits)) : top;
	return true;
}

// How far the farther of the plan's hands has to go, from its own shoulder
// to its point: what a torso holder's reach at the hit is taken by - by the
// nearer hand alone the other came up short (run 2026-12-03 12:45: a walker
// 20 degrees off the line behind its victim, "the left reached, the right
// 13.0 short"). `reachLeft`, `reachRight` the holder's arms at their
// longest, as TorsoPointFor takes them. -1: no plan, or a point that does
// not read.
inline float TorsoFarthest(const TorsoPlan& plan, const TorsoShape& v, const Vec3& holderLeft, const Vec3& holderRight,
                           float armShare, float reachLeft = 0.0f, float reachRight = 0.0f) {
	using namespace grip;
	if (!plan.use) {
		return -1.0f;
	}
	float farthest = -1.0f;
	for (UInt32 i = 0; i < 2; ++i) {
		const TorsoTarget target = i == 0 ? plan.left : plan.right;
		if (target == TorsoTarget::None) {
			continue;
		}
		const Vec3& shoulder = i == 0 ? holderLeft : holderRight;
		Vec3 point{};
		if (!TorsoPointFor(target, plan.nearLeft, v, shoulder, armShare, point, i == 0 ? reachLeft : reachRight)) {
			return -1.0f;
		}
		const float way = Length(Sub(point, shoulder));
		farthest = way > farthest ? way : farthest;
	}
	return farthest;
}

// The middle between the victim's shoulders: where a torso holder's lunge
// goes. False for a value that is not a number.
inline bool ShouldersMiddle(const TorsoShape& v, Vec3& out) {
	using namespace grip;
	if (!Finite(v.leftShoulder) || !Finite(v.rightShoulder)) {
		return false;
	}
	out = Lerp(v.leftShoulder, v.rightShoulder, 0.5f);
	return true;
}

}  // namespace walkers
