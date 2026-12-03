// Every flow of a walker's hand laid on what it holds (docs/walkers-spec.md
// 4.26): the two-bone solve, who lays the hand on and where, the held arm
// raised to meet it, one arm's plan and its weight, which hand, the bone's
// local transform, the table of grips, and the hook's bytes.

#include "GripIkLogic.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	std::printf("  %s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition) {
		++g_failures;
	}
}

using walkers::Arm;
using walkers::GripHold;
using walkers::GripKind;
using walkers::GripTable;
using walkers::LimbInput;
using walkers::LimbSolve;
using walkers::Mat3;
using walkers::Vec3;
using walkers::WalkerHand;
using namespace walkers::grip;

const float kNan = std::numeric_limits<float>::quiet_NaN();

bool Near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }
bool Near(const Vec3& a, const Vec3& b, float eps = 0.01f) {
	return Near(a.x, b.x, eps) && Near(a.y, b.y, eps) && Near(a.z, b.z, eps);
}

bool Orthonormal(const Mat3& m) {
	const Vec3 x = Column(m, 0);
	const Vec3 y = Column(m, 1);
	const Vec3 z = Column(m, 2);
	return Near(Length(x), 1.0f, 1e-3f) && Near(Length(y), 1.0f, 1e-3f) && Near(Length(z), 1.0f, 1e-3f) &&
	       Near(Dot(x, y), 0.0f, 1e-3f) && Near(Dot(x, z), 0.0f, 1e-3f) && Near(Dot(y, z), 0.0f, 1e-3f) &&
	       Near(Cross(x, y), z, 1e-3f);
}

void TestVectors() {
	std::printf("Vectors\n");
	Vec3 out{9.0f, 9.0f, 9.0f};
	Check(Unit(Vec3{0.0f, 3.0f, 4.0f}, out) && Near(out, Vec3{0.0f, 0.6f, 0.8f}), "a unit of 0 3 4 is 0 0.6 0.8");
	out = Vec3{9.0f, 9.0f, 9.0f};
	Check(!Unit(Vec3{0.0f, 0.0f, 0.0f}, out) && out.x == 9.0f, "no unit of nothing, the output untouched");
	Check(!Unit(Vec3{kNan, 0.0f, 1.0f}, out), "no unit of a vector that is not a number");
	Check(!Unit(Vec3{0.0005f, 0.0f, 0.0f}, out, 1e-3f), "shorter than the shortest asked for: none");
	Check(Finite(1.0f) && !Finite(kNan) && !Finite(std::numeric_limits<float>::infinity()), "finite, not a number, infinite");
	Check(Near(Lerp(Vec3{0.0f, 0.0f, 0.0f}, Vec3{2.0f, 4.0f, 6.0f}, 0.5f), Vec3{1.0f, 2.0f, 3.0f}), "halfway between");
	Check(Clamp(5.0f, 0.0f, 1.0f) == 1.0f && Clamp(-5.0f, 0.0f, 1.0f) == 0.0f && Clamp(0.5f, 0.0f, 1.0f) == 0.5f, "clamped");
	const Mat3 m = FromColumns(Vec3{1.0f, 2.0f, 3.0f}, Vec3{4.0f, 5.0f, 6.0f}, Vec3{7.0f, 8.0f, 9.0f});
	Check(Near(Column(m, 1), Vec3{4.0f, 5.0f, 6.0f}) && m.m[2][0] == 3.0f, "a rotation from its columns, and a column back");
	Check(Transposed(m).m[0][2] == 3.0f && Transposed(m).m[2][0] == 7.0f, "transposed");
}

LimbInput Arm21And15(const Vec3& target) {
	LimbInput in;
	in.root = Vec3{0.0f, 0.0f, 100.0f};
	in.upperLength = 21.0f;
	in.lowerLength = 15.0f;
	in.target = target;
	in.pole = Vec3{0.0f, 0.0f, -1.0f};
	return in;
}

void TestSolve() {
	std::printf("Two bones\n");
	// In reach: the end on the target, both bones their length, the elbow down.
	const LimbInput in = Arm21And15(Vec3{0.0f, 30.0f, 100.0f});
	const LimbSolve s = walkers::SolveLimb(in);
	Check(s.valid && s.reached && Near(s.end, in.target), "a target in reach: the end on it");
	Check(Near(Length(Sub(s.joint, in.root)), 21.0f) && Near(Length(Sub(s.end, s.joint)), 15.0f),
	      "both bones keep their length");
	Check(s.joint.z < 100.0f, "the elbow on the pole's side (down)");
	Check(Orthonormal(s.upperRot) && Orthonormal(s.lowerRot), "both rotations orthonormal and right-handed");
	Vec3 toJoint{};
	Vec3 toEnd{};
	Unit(Sub(s.joint, in.root), toJoint);
	Unit(Sub(s.end, s.joint), toEnd);
	Check(Near(Column(s.upperRot, 0), toJoint, 1e-3f) && Near(Column(s.lowerRot, 0), toEnd, 1e-3f),
	      "each bone's x along it");
	Check(Near(Column(s.upperRot, 2), Column(s.lowerRot, 2), 1e-3f), "one hinge for both");

	// The pole the other way: the elbow up.
	LimbInput up = in;
	up.pole = Vec3{0.0f, 0.0f, 1.0f};
	Check(walkers::SolveLimb(up).joint.z > 100.0f, "the pole up: the elbow up");

	// Too far: straight at it, short.
	const LimbSolve far = walkers::SolveLimb(Arm21And15(Vec3{0.0f, 60.0f, 100.0f}));
	Check(far.valid && !far.reached && Near(far.shortUnits, 60.0f - 36.0f * 0.999f),
	      "a target at 60 with an arm of 36: valid, not reached, 24 short");
	Check(Near(far.end, Vec3{0.0f, 36.0f * 0.999f, 100.0f}), "the end on the line to it, the arm all but straight");

	// Too close: folded as far as it goes.
	const LimbSolve close = walkers::SolveLimb(Arm21And15(Vec3{0.0f, 2.0f, 100.0f}));
	Check(close.valid && !close.reached && close.shortUnits < 0.0f, "a target at 2: folded, the end past it");
	Check(Near(Length(Sub(close.end, Vec3{0.0f, 0.0f, 100.0f})), 6.0f + 0.036f), "the fold's least: 21 - 15 and a hair");

	// A pole on the line: still a bend plane.
	LimbInput onLine = in;
	onLine.pole = Vec3{0.0f, 1.0f, 0.0f};
	const LimbSolve line = walkers::SolveLimb(onLine);
	Check(line.valid && line.reached && Orthonormal(line.upperRot), "a pole along the reach: solved all the same");
	LimbInput upward = Arm21And15(Vec3{0.0f, 0.0f, 130.0f});
	upward.pole = Vec3{0.0f, 0.0f, 1.0f};
	Check(walkers::SolveLimb(upward).valid, "straight up with the pole up: solved (the helper across x)");

	// Refusals.
	Check(!walkers::SolveLimb(Arm21And15(Vec3{0.0f, 0.0f, 100.0f})).valid, "the target on the shoulder: no solve");
	LimbInput bad = in;
	bad.upperLength = 0.0f;
	Check(!walkers::SolveLimb(bad).valid, "an upper bone of no length: no solve");
	bad = in;
	bad.lowerLength = kNan;
	Check(!walkers::SolveLimb(bad).valid, "a lower bone that is not a number: no solve");
	bad = in;
	bad.target.x = kNan;
	Check(!walkers::SolveLimb(bad).valid, "a target that is not a number: no solve");
	bad = in;
	bad.root.z = kNan;
	Check(!walkers::SolveLimb(bad).valid, "a shoulder that is not a number: no solve");
	bad = in;
	bad.pole.y = kNan;
	Check(!walkers::SolveLimb(bad).valid, "a pole that is not a number: no solve");
}

void TestWho() {
	std::printf("Who lays the hand on, and where\n");
	Check(walkers::GripFor(false, false, Arm::Left) == GripKind::HeldArm, "a person's left arm, flat: the held arm");
	Check(walkers::GripFor(false, true, Arm::Right) == GripKind::HeldArm, "a person's right arm, VR: the held arm");
	Check(walkers::GripFor(false, true, Arm::Body) == GripKind::OnBody, "a person's body holder: the torso");
	Check(walkers::GripFor(true, false, Arm::Left) == GripKind::HeldArm, "the player's arm, flat: the held arm");
	Check(walkers::GripFor(true, false, Arm::Body) == GripKind::OnBody, "the player's body holder, flat: the torso");
	Check(walkers::GripFor(true, true, Arm::Left) == GripKind::None, "the player's left arm in VR: OBVR's, none here");
	Check(walkers::GripFor(true, true, Arm::Right) == GripKind::None, "the player's right arm in VR: OBVR's, none here");
	Check(walkers::GripFor(true, true, Arm::Body) == GripKind::OnBody, "the player's body holder in VR: the torso");
	Check(walkers::GripFor(false, false, Arm::None) == GripKind::None, "no arm: none");
	Check(std::strcmp(walkers::GripKindName(GripKind::HeldArm), "the held arm") == 0 &&
	          std::strcmp(walkers::GripKindName(GripKind::OnBody), "the torso") == 0 &&
	          std::strcmp(walkers::GripKindName(GripKind::None), "none") == 0,
	      "the kinds' names");
	Check(std::strcmp(walkers::ArmBoneNames(true).upper, "Bip01 L UpperArm") == 0 &&
	          std::strcmp(walkers::ArmBoneNames(true).fore, "Bip01 L Forearm") == 0 &&
	          std::strcmp(walkers::ArmBoneNames(true).hand, "Bip01 L Hand") == 0,
	      "the left arm's bones");
	Check(std::strcmp(walkers::ArmBoneNames(false).upper, "Bip01 R UpperArm") == 0 &&
	          std::strcmp(walkers::ArmBoneNames(false).fore, "Bip01 R Forearm") == 0 &&
	          std::strcmp(walkers::ArmBoneNames(false).hand, "Bip01 R Hand") == 0,
	      "the right arm's bones");
	Check(walkers::VictimArmLeft(Arm::Left, Arm::Right), "the left arm held: the left, wherever the holder stands");
	Check(!walkers::VictimArmLeft(Arm::Right, Arm::Left), "the right arm held: the right");
	Check(walkers::VictimArmLeft(Arm::Body, Arm::Left), "a body holder on the left: the left arm");
	Check(!walkers::VictimArmLeft(Arm::Body, Arm::Right), "a body holder on the right: the right arm");
	Check(!walkers::VictimArmLeft(Arm::Body, Arm::None), "a body holder on no side: the right arm");

	Vec3 p{};
	Check(walkers::GripPointOn(GripKind::HeldArm, Vec3{0.0f, 0.0f, 0.0f}, Vec3{0.0f, 15.0f, 0.0f}, p) &&
	          Near(p, Vec3{0.0f, 10.0f, 0.0f}),
	      "a held arm: 5 units back from the wrist along the forearm");
	Check(walkers::GripPointOn(GripKind::HeldArm, Vec3{0.0f, 0.0f, 0.0f}, Vec3{0.0f, 8.0f, 0.0f}, p) &&
	          Near(p, Vec3{0.0f, 4.0f, 0.0f}),
	      "a forearm shorter than 10: its middle");
	Check(walkers::GripPointOn(GripKind::OnBody, Vec3{0.0f, 0.0f, 100.0f}, Vec3{0.0f, 0.0f, 80.0f}, p) &&
	          Near(p, Vec3{0.0f, 0.0f, 90.0f}),
	      "a body holder: the middle of the upper arm");
	Check(walkers::GripPointOn(GripKind::OnBody, Vec3{0.0f, 0.0f, 100.0f}, Vec3{0.0f, 0.0f, 80.0f}, p, 0.25f) &&
	          Near(p, Vec3{0.0f, 0.0f, 95.0f}),
	      "a second hand on the same upper arm: a quarter down from the shoulder");
	Check(walkers::GripPointOn(GripKind::HeldArm, Vec3{0.0f, 0.0f, 0.0f}, Vec3{0.0f, 15.0f, 0.0f}, p, 0.25f) &&
	          Near(p, Vec3{0.0f, 10.0f, 0.0f}),
	      "a held arm takes no share: the wrist's place as before");
	Check(walkers::BodyGripShare(0) == 0.5f && walkers::BodyGripShare(1) == 0.25f && walkers::BodyGripShare(2) == 0.75f &&
	          walkers::BodyGripShare(3) == 0.5f,
	      "the places on an upper arm: the middle, a quarter, three quarters, then the middle again");
	const UInt8 noneTaken[1] = {0};
	const UInt8 firstTaken[1] = {0};
	const UInt8 twoTaken[2] = {0, 2};
	const UInt8 allTaken[3] = {1, 0, 2};
	Check(walkers::FreeBodyPlace(noneTaken, 0) == 0, "no other hand on the arm: the first place");
	Check(walkers::FreeBodyPlace(firstTaken, 1) == 1, "the middle taken: the second place");
	Check(walkers::FreeBodyPlace(twoTaken, 2) == 1, "the middle and the third taken: the place between is free");
	Check(walkers::FreeBodyPlace(allTaken, 3) == 0, "all three taken: the first again (two hands on one place)");
	Check(!walkers::GripPointOn(GripKind::None, Vec3{0.0f, 0.0f, 0.0f}, Vec3{0.0f, 15.0f, 0.0f}, p), "no kind: no point");
	Check(!walkers::GripPointOn(GripKind::HeldArm, Vec3{1.0f, 1.0f, 1.0f}, Vec3{1.0f, 1.0f, 1.0f}, p),
	      "a bone of no length: no point");
	Check(!walkers::GripPointOn(GripKind::HeldArm, Vec3{kNan, 0.0f, 0.0f}, Vec3{0.0f, 15.0f, 0.0f}, p) &&
	          !walkers::GripPointOn(GripKind::OnBody, Vec3{0.0f, 0.0f, 0.0f}, Vec3{0.0f, kNan, 0.0f}, p),
	      "a bone that is not a number: no point");
}

void TestHeldArm() {
	std::printf("The held arm raised to meet the hand\n");
	const Vec3 victim{0.0f, 0.0f, 100.0f};
	Vec3 p{};
	// Shoulders 50 apart: the wrist 27.5 out (half the way and half the grip's back-off), 6.875 down.
	Check(walkers::HeldWristPoint(victim, 36.0f, Vec3{50.0f, 0.0f, 100.0f}, p) &&
	          Near(p, Vec3{27.5f, 0.0f, 100.0f - 27.5f * 0.25f}),
	      "shoulders 50 apart: the wrist 27.5 out and a quarter of that down");
	// Far apart: no farther than 0.9 of the arm.
	Check(walkers::HeldWristPoint(victim, 36.0f, Vec3{0.0f, 200.0f, 100.0f}, p) &&
	          Near(p, Vec3{0.0f, 32.4f, 100.0f - 32.4f * 0.25f}),
	      "shoulders 200 apart: 0.9 of the arm, no more");
	// Close: no nearer than 0.45 of the arm.
	Check(walkers::HeldWristPoint(victim, 36.0f, Vec3{10.0f, 0.0f, 100.0f}, p) &&
	          Near(p, Vec3{16.2f, 0.0f, 100.0f - 16.2f * 0.25f}),
	      "shoulders 10 apart: 0.45 of the arm, no less");
	Check(!walkers::HeldWristPoint(victim, 36.0f, victim, p), "the shoulders on one spot: no point");
	Check(!walkers::HeldWristPoint(victim, 1.0f, Vec3{50.0f, 0.0f, 100.0f}, p), "an arm of no length: no point");
	Check(!walkers::HeldWristPoint(victim, kNan, Vec3{50.0f, 0.0f, 100.0f}, p), "an arm that is not a number: no point");
	Check(!walkers::HeldWristPoint(Vec3{kNan, 0.0f, 0.0f}, 36.0f, Vec3{50.0f, 0.0f, 100.0f}, p) &&
	          !walkers::HeldWristPoint(victim, 36.0f, Vec3{50.0f, kNan, 100.0f}, p),
	      "a shoulder that is not a number: no point");

	walkers::GrabSettings s;
	Check(walkers::HoldReachUnits(s, GripKind::OnBody) == 37.0f, "a body holder's reach: ReachUnits");
	Check(walkers::HoldReachUnits(s, GripKind::HeldArm) == 60.0f, "a held arm's: ReachUnits and the 23 the arm comes to meet");
	s.reachUnits = 50.0f;
	Check(walkers::HoldReachUnits(s, GripKind::HeldArm) == 73.0f, "ReachUnits 50: 73");

	Check(walkers::TestStandUnits(GripKind::None) == 62.0f && walkers::TestStandUnits(GripKind::HeldArm) == 52.0f &&
	          walkers::TestStandUnits(GripKind::OnBody) == 38.0f,
	      "a test grab's walker stands 62 units off as before, 52 for a held arm, 38 for a torso holder");

	float x = 0.0f;
	float y = 0.0f;
	Check(walkers::LungeSpot(0.0f, 0.0f, 30.0f, 40.0f, 10.0f, x, y) && Near(x, 6.0f) && Near(y, 8.0f),
	      "a lunge of 10 towards a point at 30 40: 6 8");
	x = y = 99.0f;
	Check(!walkers::LungeSpot(0.0f, 0.0f, 30.0f, 40.0f, 0.0f, x, y) && x == 99.0f, "no lunge of nothing");
	Check(!walkers::LungeSpot(5.0f, 5.0f, 5.0f, 5.5f, 10.0f, x, y), "a point on the walker's spot: no lunge");
	Check(!walkers::LungeSpot(0.0f, 0.0f, kNan, 40.0f, 10.0f, x, y), "a point that is not a number: no lunge");
}

walkers::GripInput ReachingRight() {
	walkers::GripInput in;
	in.shoulder = Vec3{0.0f, 0.0f, 100.0f};
	in.upperLength = 21.0f;
	in.foreLength = 15.0f;
	in.bodyRight = Vec3{1.0f, 0.0f, 0.0f};
	in.side = 1.0f;
	in.grip = Vec3{0.0f, 30.0f, 95.0f};
	in.animElbow = Vec3{5.0f, 10.0f, 85.0f};
	in.animWrist = Vec3{5.0f, 20.0f, 95.0f};
	in.weight = 1.0f;
	return in;
}

void TestPlan() {
	std::printf("One arm's plan\n");
	walkers::GripInput in = ReachingRight();
	walkers::GripPlan plan = walkers::PlanGrip(in);
	Check(plan.use && Near(plan.limb.target, in.grip) && Near(plan.limb.root, in.shoulder) &&
	          plan.limb.upperLength == 21.0f && plan.limb.lowerLength == 15.0f,
	      "full weight: the target is the grip, the arm's own bones");
	Check(Near(plan.limb.pole, Vec3{0.6f, 0.0f, -1.0f}), "the elbow's way: down and out to the right arm's side");
	in.side = -1.0f;
	Check(Near(walkers::PlanGrip(in).limb.pole, Vec3{-0.6f, 0.0f, -1.0f}), "a left arm: down and out to the left");
	in = ReachingRight();
	in.weight = 0.5f;
	plan = walkers::PlanGrip(in);
	Check(plan.use && Near(plan.limb.target, Vec3{2.5f, 25.0f, 95.0f}), "half weight: halfway from the animation's wrist");
	Check(Near(plan.limb.pole, Vec3{(5.0f + 0.6f) * 0.5f, 5.0f, (-15.0f - 1.0f) * 0.5f}),
	      "half weight: the elbow's way halfway from the animation's");
	in.weight = 3.0f;
	Check(Near(walkers::PlanGrip(in).limb.target, in.grip), "a weight past 1 counts as 1");
	in.weight = 0.0f;
	plan = walkers::PlanGrip(in);
	Check(!plan.use && std::strcmp(plan.why, "no weight") == 0, "no weight: nothing laid on");
	in.weight = kNan;
	Check(!walkers::PlanGrip(in).use, "a weight that is not a number: nothing");
	in = ReachingRight();
	in.grip = Vec3{0.0f, 36.0f * 2.5f + 1.0f, 100.0f};
	plan = walkers::PlanGrip(in);
	Check(plan.use && plan.tooFar && std::strcmp(plan.why, "out of reach") == 0,
	      "a grip past 2.5 arms: out of reach - still planned, so a grip that had weight eases out and does not snap");
	in.weight = 0.5f;
	plan = walkers::PlanGrip(in);
	Check(plan.tooFar && Near(plan.limb.target, Lerp(in.animWrist, in.grip, 0.5f)),
	      "out of reach at half weight: half the way from the animation's wrist, as within reach");
	in.weight = 1.0f;
	in.grip = Vec3{0.0f, 36.0f * 2.5f - 1.0f, 100.0f};
	plan = walkers::PlanGrip(in);
	Check(plan.use && !plan.tooFar, "just inside 2.5 arms: laid on (it reaches for it)");
	for (int which = 0; which < 7; ++which) {
		in = ReachingRight();
		if (which == 0) in.shoulder.x = kNan;
		if (which == 1) in.grip.y = kNan;
		if (which == 2) in.animElbow.z = kNan;
		if (which == 3) in.animWrist.x = kNan;
		if (which == 4) in.bodyRight.x = kNan;
		if (which == 5) in.upperLength = 1.0f;
		if (which == 6) in.foreLength = 0.5f;
		plan = walkers::PlanGrip(in);
		Check(!plan.use && std::strcmp(plan.why, "a bone that reads as nothing") == 0,
		      "a bone that reads as nothing: nothing laid on");
	}
}

void TestWeight() {
	std::printf("The weight\n");
	Check(Near(walkers::StepGripWeight(0.0f, true, 0.125f), 0.5f), "held: half in after half the ease");
	Check(walkers::StepGripWeight(0.9f, true, 0.125f) == 1.0f, "held: no more than 1");
	Check(Near(walkers::StepGripWeight(1.0f, false, 0.05f), 0.8f), "let go: easing out");
	Check(walkers::StepGripWeight(0.1f, false, 0.125f) == 0.0f, "let go: no less than 0");
	Check(walkers::StepGripWeight(0.4f, true, -1.0f) == 0.4f, "a step back in time: unchanged");
	Check(walkers::StepGripWeight(0.4f, true, kNan) == 0.4f, "a step that is not a number: unchanged");
	Check(walkers::StepGripWeight(0.4f, true, 0.0f) == 0.4f, "no time: unchanged");
}

void TestHand() {
	std::printf("Which hand\n");
	const Vec3 point{0.0f, 30.0f, 100.0f};
	const Vec3 left{-10.0f, 20.0f, 100.0f};
	const Vec3 right{4.0f, 25.0f, 100.0f};
	Check(walkers::WalkerHandFor(true, left, true, right, point) == WalkerHand::Right, "the right wrist nearer: the right hand");
	Check(walkers::WalkerHandFor(true, right, true, left, point) == WalkerHand::Left, "the left wrist nearer: the left hand");
	Check(walkers::WalkerHandFor(true, left, true, left, point) == WalkerHand::Left, "both as near: the left");
	Check(walkers::WalkerHandFor(false, left, true, right, point) == WalkerHand::Right, "no left arm: the right");
	Check(walkers::WalkerHandFor(true, left, false, right, point) == WalkerHand::Left, "no right arm: the left");
	Check(walkers::WalkerHandFor(false, left, false, right, point) == WalkerHand::None, "no arm: none");
	Check(walkers::WalkerHandFor(true, Vec3{kNan, 0.0f, 0.0f}, true, right, point) == WalkerHand::Right,
	      "a left wrist that is not a number: the right");
	Check(walkers::WalkerHandFor(true, left, true, Vec3{0.0f, kNan, 0.0f}, point) == WalkerHand::Left,
	      "a right wrist that is not a number: the left");
}

bool SameTurn(const Mat3& a, const Mat3& b) {
	bool same = true;
	for (int r = 0; r < 3; ++r) {
		for (int c = 0; c < 3; ++c) {
			same = same && Near(a.m[r][c], b.m[r][c], 1e-4f);
		}
	}
	return same;
}

void TestArmTurns() {
	std::printf("An arm written by its turns alone\n");
	using walkers::BoneFrame;
	using walkers::ChildWorld;
	using walkers::IdentityMat;
	const Mat3 quarterZ = FromColumns(Vec3{0.0f, 1.0f, 0.0f}, Vec3{-1.0f, 0.0f, 0.0f}, Vec3{0.0f, 0.0f, 1.0f});
	const Mat3 quarterX = FromColumns(Vec3{1.0f, 0.0f, 0.0f}, Vec3{0.0f, 0.0f, 1.0f}, Vec3{0.0f, -1.0f, 0.0f});
	const Mat3 quarterY = FromColumns(Vec3{0.0f, 0.0f, -1.0f}, Vec3{0.0f, 1.0f, 0.0f}, Vec3{1.0f, 0.0f, 0.0f});

	// The chain under a bone: nothing between is the bone's own frame.
	const BoneFrame none = walkers::FrameUnder(nullptr, 0);
	Check(SameTurn(none.rot, IdentityMat()) && Near(none.pos, Vec3{0.0f, 0.0f, 0.0f}) && Near(none.scale, 1.0f),
	      "no locals: the bone's own frame");
	// A node of the skeleton's own, scale 2 and turned a quarter about z, then the forearm 10 along its x.
	const BoneFrame locals[2] = {BoneFrame{quarterZ, Vec3{1.0f, 0.0f, 0.0f}, 2.0f},
	                             BoneFrame{quarterX, Vec3{10.0f, 0.0f, 0.0f}, 1.0f}};
	const BoneFrame under = walkers::FrameUnder(locals, 2);
	Check(Near(under.pos, Vec3{1.0f, 20.0f, 0.0f}) && Near(under.scale, 2.0f) && SameTurn(under.rot, walkers::Mul(quarterZ, quarterX)),
	      "two locals: the offset turned and scaled by the first, the turns composed");

	// The turns: the upper arm under its parent, the forearm under the node between.
	const Mat3 parentWorld = quarterY;
	const Mat3 upperWanted = quarterZ;
	const Mat3 lowerWanted = walkers::Mul(quarterZ, quarterY);
	walkers::ArmTurns turns = walkers::TurnsFor(parentWorld, upperWanted, IdentityMat(), lowerWanted);
	Check(SameTurn(walkers::Mul(parentWorld, turns.upperLocal), upperWanted), "the upper arm's local turn under its parent gives the wanted turn");
	Check(SameTurn(walkers::Mul(upperWanted, turns.foreLocal), lowerWanted), "the forearm straight under the upper arm: its local turn gives the wanted turn");
	turns = walkers::TurnsFor(parentWorld, upperWanted, quarterX, lowerWanted);
	Check(SameTurn(walkers::Mul(walkers::Mul(upperWanted, quarterX), turns.foreLocal), lowerWanted),
	      "a turned node between: the forearm's local turn under it still gives the wanted turn");
	Check(!SameTurn(turns.foreLocal, walkers::TurnsFor(parentWorld, upperWanted, IdentityMat(), lowerWanted).foreLocal),
	      "and it is another turn than without the node");

	// A bone's length from its child's place in its frame and its world scale.
	Check(Near(walkers::BoneLength(Vec3{3.0f, 4.0f, 0.0f}, 2.0f), 10.0f), "a bone's length: the child's offset times the world scale");
	Check(Near(walkers::BoneLength(Vec3{3.0f, 4.0f, 0.0f}, 0.0f), 5.0f), "a world scale of 0 counts as 1");
}

GripHold Hold(UInt32 holder, UInt32 victim, Arm arm, GripKind kind = GripKind::HeldArm) {
	GripHold h;
	h.holder = holder;
	h.victim = victim;
	h.arm = arm;
	h.kind = kind;
	return h;
}

walkers::GripEntry* EntryOf(GripTable& t, UInt32 holder) {
	for (walkers::GripEntry& e : t.entries) {
		if (e.hold.holder == holder) {
			return &e;
		}
	}
	return nullptr;
}

void TestTable() {
	std::printf("The table of grips\n");
	GripTable t;
	walkers::StepGripTable(t, nullptr, 0, 0.1f);
	Check(t.used == 0, "nobody held: nothing in the table");
	GripHold holds[2] = {Hold(0xA1, 0x50, Arm::Left), Hold(0xA2, 0x50, Arm::Body, GripKind::OnBody)};
	walkers::StepGripTable(t, holds, 2, 0.125f);
	Check(t.used == 2 && EntryOf(t, 0xA1) != nullptr && EntryOf(t, 0xA2) != nullptr, "two holds named: two entries");
	Check(EntryOf(t, 0xA1)->weight == 0.0f && EntryOf(t, 0xA1)->held && !EntryOf(t, 0xA1)->reaches,
	      "a new grip has no weight until a frame has shown it reaches");
	walkers::StepGripTable(t, holds, 2, 0.125f);
	Check(EntryOf(t, 0xA1)->weight == 0.0f, "still not shown to reach: still no weight");
	EntryOf(t, 0xA1)->reaches = true;
	EntryOf(t, 0xA2)->reaches = true;
	walkers::StepGripTable(t, holds, 2, 0.125f);
	Check(Near(EntryOf(t, 0xA1)->weight, 0.5f) && EntryOf(t, 0xA1)->held, "it reaches: the grip eases in");
	const UInt32 serial = EntryOf(t, 0xA1)->serial;
	Check(serial != 0 && EntryOf(t, 0xA2)->serial != serial, "each entry its own serial");
	walkers::StepGripTable(t, holds, 2, 0.125f);
	Check(EntryOf(t, 0xA1)->weight == 1.0f && EntryOf(t, 0xA1)->serial == serial, "named again: full weight, the same serial");
	// Out of reach while held (a lunge still on its way, run 2026-12-03 11:42:
	// the hand came in at full weight when the walker arrived): it eases out,
	// and in again once it reaches.
	EntryOf(t, 0xA1)->reaches = false;
	walkers::StepGripTable(t, holds, 2, 0.125f);
	Check(Near(EntryOf(t, 0xA1)->weight, 0.5f) && EntryOf(t, 0xA1)->held && EntryOf(t, 0xA2)->weight == 1.0f,
	      "held but out of reach: it eases out, the other holder's grip stays");
	walkers::StepGripTable(t, holds, 2, 0.125f);
	Check(EntryOf(t, 0xA1) != nullptr && EntryOf(t, 0xA1)->weight == 0.0f && t.used == 2,
	      "eased out but still held: the entry stays, waiting to reach");
	EntryOf(t, 0xA1)->reaches = true;
	walkers::StepGripTable(t, holds, 2, 0.25f);
	Check(EntryOf(t, 0xA1)->weight == 1.0f, "it reaches again: back in");
	// The first lets go: it eases out, then its slot is free.
	walkers::StepGripTable(t, holds + 1, 1, 0.125f);
	Check(t.used == 2 && Near(EntryOf(t, 0xA1)->weight, 0.5f) && !EntryOf(t, 0xA1)->held, "let go: easing out, still there");
	walkers::StepGripTable(t, holds + 1, 1, 0.125f);
	Check(t.used == 1 && EntryOf(t, 0xA1) == nullptr && EntryOf(t, 0xA2) != nullptr, "eased out: its slot free, the other kept");
	// Named again while easing out: it comes back from where it was.
	holds[0] = Hold(0xA2, 0x50, Arm::Body, GripKind::OnBody);
	walkers::StepGripTable(t, nullptr, 0, 0.05f);
	const float mid = EntryOf(t, 0xA2)->weight;
	walkers::StepGripTable(t, holds, 1, 0.05f);
	Check(mid < 1.0f && EntryOf(t, 0xA2)->weight > mid, "named again while easing out: it eases back in");
	// The same walker on another victim: its grip starts anew, with a new serial.
	const UInt32 before = EntryOf(t, 0xA2)->serial;
	holds[0] = Hold(0xA2, 0x60, Arm::Right);
	walkers::StepGripTable(t, holds, 1, 0.0f);
	Check(t.used == 1 && EntryOf(t, 0xA2)->hold.victim == 0x60 && EntryOf(t, 0xA2)->weight == 0.0f &&
	          EntryOf(t, 0xA2)->serial != before && !EntryOf(t, 0xA2)->reaches,
	      "the same walker on another victim: weight 0, a new serial, not shown to reach yet");
	// Holds that name nothing are passed over.
	GripHold empty[3] = {Hold(0, 0x50, Arm::Left), Hold(0xB1, 0, Arm::Left), Hold(0xB2, 0x50, Arm::Left, GripKind::None)};
	walkers::StepGripTable(t, empty, 3, 0.0f);
	Check(EntryOf(t, 0xB1) == nullptr && EntryOf(t, 0xB2) == nullptr, "no holder, no victim or no kind: no entry");
	// A full table: one more is passed over, nothing breaks.
	GripTable full;
	GripHold many[walkers::kGripMost + 1];
	for (UInt32 i = 0; i < walkers::kGripMost + 1; ++i) {
		many[i] = Hold(0x100 + i, 0x50, Arm::Left);
	}
	walkers::StepGripTable(full, many, walkers::kGripMost + 1, 0.1f);
	Check(full.used == walkers::kGripMost && EntryOf(full, 0x100 + walkers::kGripMost) == nullptr,
	      "a full table: the one too many passed over");
	Check(walkers::kGripMost == 36, "room for 4 holders of the player and of each of 8 people");
	walkers::StepGripTable(full, nullptr, 0, 1.0f);
	Check(full.used == 0, "all let go and eased out: the table empty");
	Check(walkers::SameHold(Hold(1, 2, Arm::Left), Hold(1, 2, Arm::Left)) &&
	          !walkers::SameHold(Hold(1, 2, Arm::Left), Hold(1, 2, Arm::Right)) &&
	          !walkers::SameHold(Hold(1, 2, Arm::Body, GripKind::OnBody), Hold(1, 2, Arm::Body, GripKind::HeldArm)),
	      "the same hold: holder, victim, arm and kind");
}

// 4.28: the frame's verdict that a walker's hand is past its farthest reach
// (GripPlan::tooFar), kept in its entry for the hold to ask (GrabLogic.h
// StepGrab lets a person's holder go when it lasts).
void TestOutOfReach() {
	std::printf("Out of reach (4.28)\n");
	GripTable t;
	GripHold holds[2] = {Hold(0xC1, 0x50, Arm::Left), Hold(0xC2, 0x60, Arm::Body, GripKind::OnBody)};
	walkers::StepGripTable(t, holds, 2, 0.1f);
	Check(!EntryOf(t, 0xC1)->outOfReach && !walkers::GripOutOfReachIn(t, 0xC1, 0x50), "a new grip: not out of reach");
	EntryOf(t, 0xC1)->outOfReach = true;
	Check(walkers::GripOutOfReachIn(t, 0xC1, 0x50), "a frame found its hand out of reach: so it says");
	Check(!walkers::GripOutOfReachIn(t, 0xC1, 0x60), "asked about another victim: no");
	Check(!walkers::GripOutOfReachIn(t, 0xC2, 0x60), "the other holder: in reach");
	Check(!walkers::GripOutOfReachIn(t, 0xC3, 0x50), "a walker with no grip: no");
	walkers::StepGripTable(t, holds, 2, 0.1f);
	Check(walkers::GripOutOfReachIn(t, 0xC1, 0x50), "the same hold named again: the verdict stays until a frame finds anew");
	holds[0] = Hold(0xC1, 0x70, Arm::Right);
	walkers::StepGripTable(t, holds, 2, 0.1f);
	Check(!EntryOf(t, 0xC1)->outOfReach && !walkers::GripOutOfReachIn(t, 0xC1, 0x70),
	      "the same walker on another victim: in reach until a frame finds otherwise");
	EntryOf(t, 0xC2)->outOfReach = true;
	walkers::StepGripTable(t, holds, 1, 1.0f);
	Check(EntryOf(t, 0xC2) == nullptr && !walkers::GripOutOfReachIn(t, 0xC2, 0x60), "let go and eased out: no verdict left");
}

void TestDepthUnder() {
	std::printf("A bone under another through a skeleton's own nodes\n");
	// 1 the upper arm, 2 a node of the skeleton's own ("ReScale R UpperArm"), 3
	// the forearm under it, 4 the forearm of a plain skeleton, 9 elsewhere.
	const auto parentOf = [](UInt32 node) -> UInt32 {
		switch (node) {
			case 3: return 2;
			case 2: return 1;
			case 4: return 1;
			case 9: return 8;
			case 8: return 7;
			case 7: return 6;
			case 6: return 5;
			case 5: return 1;
			default: return 0;
		}
	};
	Check(walkers::DepthUnder(4, 1, 3, parentOf) == 1, "the forearm the upper arm's child: depth 1");
	Check(walkers::DepthUnder(3, 1, 3, parentOf) == 2, "a node of the skeleton's own between: depth 2 (run 2026-12-03 11:06)");
	Check(walkers::DepthUnder(9, 1, 3, parentOf) == 0, "deeper than the most looked at: not under it");
	Check(walkers::DepthUnder(9, 1, 5, parentOf) == 5, "the same bone with five levels allowed: depth 5");
	Check(walkers::DepthUnder(3, 4, 3, parentOf) == 0, "another branch: not under it");
	Check(walkers::DepthUnder(1, 1, 3, parentOf) == 0 && walkers::DepthUnder(0, 1, 3, parentOf) == 0 &&
	          walkers::DepthUnder(3, 0, 3, parentOf) == 0,
	      "the bone itself, no bone, no ancestor: not under it");
}

void TestPendingTime() {
	std::printf("The time waiting for the next step\n");
	Check(Near(walkers::GripTimeWaiting(0.01f, 0.016f, 1, 0), 0.026f), "a hold: the tick's time is added to what waits");
	Check(Near(walkers::GripTimeWaiting(0.01f, 0.016f, 0, 1), 0.026f), "no hold but a grip easing out: added too");
	Check(walkers::GripTimeWaiting(5.0f, 0.016f, 0, 0) == 0.0f,
	      "nothing held and nothing easing out: no time waits (run 2026-12-03 11:01: the first grip came in at weight 1)");
	Check(Near(walkers::GripTimeWaiting(0.01f, 1.5f, 1, 0), 0.01f), "a tick of a second or more (a load): not added");
	Check(Near(walkers::GripTimeWaiting(0.01f, -0.1f, 1, 0), 0.01f), "a negative tick: not added");
}

void TestHook() {
	std::printf("The hook's bytes\n");
	const UInt8 engine[5] = {0xE8, 0xD3, 0xF1, 0xFF, 0xFF};
	walkers::CallRead r = walkers::ReadCall(engine, walkers::kWorldRenderCall);
	Check(r.ok && r.target == walkers::kWorldRender && std::strcmp(r.why, "the engine's own") == 0,
	      "the EXE's bytes at 0040D658: a call to 0040C830");
	const UInt8 other[5] = {0xE8, 0x00, 0x10, 0x00, 0x10};
	r = walkers::ReadCall(other, walkers::kWorldRenderCall);
	Check(r.ok && r.target == walkers::kWorldRenderCall + 5 + 0x10001000 && std::strcmp(r.why, "the engine's own") != 0,
	      "a call elsewhere: another plugin's hook, kept as the target");
	// Blockhead's detour as the slot's game had it (run 2026-12-03 10:36): a
	// jump to its own code, which calls the render and jumps back to 0040D65D.
	const UInt8 jump[5] = {0xE9, 0xA3, 0x6B, 0x96, 0x79};
	r = walkers::ReadCall(jump, walkers::kWorldRenderCall);
	Check(r.ok && r.target == 0x79D74200 && std::strcmp(r.why, "another plugin's hook, kept behind ours") == 0,
	      "a jump at the place (Blockhead's): another plugin's hook, kept as the target");
	const UInt8 other2[5] = {0x90, 0x90, 0x90, 0x90, 0x90};
	r = walkers::ReadCall(other2, walkers::kWorldRenderCall);
	Check(!r.ok && std::strcmp(r.why, "no call or jump there") == 0, "neither a call nor a jump at the place: refused");
	Check(!walkers::ReadCall(nullptr, walkers::kWorldRenderCall).ok, "no bytes: refused");
	UInt8 low[5] = {0xE8, 0, 0, 0, 0};
	const UInt32 rel = 0x00000100u - (walkers::kWorldRenderCall + 5);
	std::memcpy(low + 1, &rel, 4);
	r = walkers::ReadCall(low, walkers::kWorldRenderCall);
	Check(!r.ok && std::strcmp(r.why, "the call goes nowhere") == 0, "a call into the first 64 KB: refused");

	Check(walkers::RelativeTo(0x0040D658, 0x0040C830) == 0xFFFFF1D3, "the call's own offset comes out of RelativeTo");
	UInt8 thunk[walkers::kGripThunkBytes];
	walkers::WriteGripThunk(thunk, 0x10000000, 0x20000000, 0x0040C830);
	Check(thunk[0] == 0x60 && thunk[1] == 0x9C && thunk[2] == 0xE8 && thunk[7] == 0x9D && thunk[8] == 0x61 &&
	          thunk[9] == 0xE9,
	      "the thunk: pushad, pushfd, call, popfd, popad, jmp");
	UInt32 callRel = 0;
	UInt32 jumpRel = 0;
	std::memcpy(&callRel, thunk + 3, 4);
	std::memcpy(&jumpRel, thunk + 10, 4);
	Check(0x10000002u + 5 + callRel == 0x20000000u, "its call reaches the step");
	Check(0x10000009u + 5 + jumpRel == 0x0040C830u, "its jump reaches what the call went to");
	Check(walkers::kGripThunkBytes == 14, "14 bytes");
	Check(walkers::kUpdateNodeBytes[0] == 0xD9 && sizeof(walkers::kUpdateNodeBytes) == 16, "the node update's first bytes kept");
	using walkers::EntryRead;
	Check(walkers::ReadUpdateNode(walkers::kUpdateNodeBytes) == EntryRead::Engine, "the node update as the EXE has it");
	// OBNG's detour as the slot's game had it (run 2026-12-03 10:43): a jump
	// and two nops over fld, push esi and mov esi,ecx.
	const UInt8 obng[16] = {0xE9, 0xFB, 0xD0, 0xA0, 0x78, 0x90, 0x90, 0x8B, 0x4C, 0x24, 0x0C, 0x8B, 0x06, 0x8B, 0x50, 0x60};
	Check(walkers::ReadUpdateNode(obng) == EntryRead::Detoured, "OBNG's jump and two nops, the rest the EXE's: a detour");
	const UInt8 five[16] = {0xE9, 0x10, 0x20, 0x30, 0x40, 0x8B, 0xF1, 0x8B, 0x4C, 0x24, 0x0C, 0x8B, 0x06, 0x8B, 0x50, 0x60};
	Check(walkers::ReadUpdateNode(five) == EntryRead::Detoured, "a bare five-byte jump, the rest the EXE's: a detour");
	const UInt8 eleven[16] = {0xE9, 1, 2, 3, 4, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x8B, 0x06, 0x8B, 0x50, 0x60};
	Check(walkers::ReadUpdateNode(eleven) == EntryRead::Detoured, "a jump and six nops up to the fourth instruction's end: a detour");
	const UInt8 midway[16] = {0xE9, 1, 2, 3, 4, 0x90, 0xF1, 0x8B, 0x4C, 0x24, 0x0C, 0x8B, 0x06, 0x8B, 0x50, 0x60};
	Check(walkers::ReadUpdateNode(midway) == EntryRead::Unknown, "a nop that ends inside an instruction: not a detour of this function");
	const UInt8 strange[16] = {0xE9, 1, 2, 3, 4, 0x90, 0x90, 0x8B, 0x4C, 0x24, 0x0C, 0x8B, 0x06, 0x8B, 0x50, 0x61};
	Check(walkers::ReadUpdateNode(strange) == EntryRead::Unknown, "a jump before other bytes: not this function");
	const UInt8 otherBuild[16] = {0x55, 0x8B, 0xEC, 0x04, 0x56, 0x8B, 0xF1, 0x8B, 0x4C, 0x24, 0x0C, 0x8B, 0x06, 0x8B, 0x50, 0x60};
	Check(walkers::ReadUpdateNode(otherBuild) == EntryRead::Unknown, "other first bytes: not 1.2.416's");
	Check(walkers::ReadUpdateNode(nullptr) == EntryRead::Unknown, "no bytes: unknown");
	Check(std::strcmp(walkers::EntryReadName(EntryRead::Engine), "the engine's own") == 0 &&
	          std::strcmp(walkers::EntryReadName(EntryRead::Detoured), "behind another plugin's detour") == 0 &&
	          std::strcmp(walkers::EntryReadName(EntryRead::Unknown), "unknown") == 0,
	      "the three readings named");
}

}  // namespace

int main() {
	TestVectors();
	TestSolve();
	TestWho();
	TestHeldArm();
	TestPlan();
	TestWeight();
	TestHand();
	TestTable();
	TestOutOfReach();
	TestArmTurns();
	TestDepthUnder();
	TestPendingTime();
	TestHook();
	std::printf("%s (%d failed)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
	return g_failures == 0 ? 0 : 1;
}
