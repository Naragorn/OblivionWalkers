// Every flow of a walker's two hands on a torso (docs/walkers-spec.md 4.27):
// where a walker stands about its victim, whether it goes for the torso, which
// hand goes to which shoulder, and where each wrist is laid.

#include "TorsoGripLogic.h"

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

using walkers::Stand;
using walkers::TorsoPlan;
using walkers::TorsoShape;
using walkers::TorsoTarget;
using walkers::Vec3;

const float kNan = std::numeric_limits<float>::quiet_NaN();
constexpr float kPi = 3.14159265f;

bool Near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }
bool Near(const Vec3& a, const Vec3& b, float eps = 0.01f) {
	return Near(a.x, b.x, eps) && Near(a.y, b.y, eps) && Near(a.z, b.z, eps);
}

// A victim at the origin looking along +y: its left shoulder at -x, the
// elbows 20 below the shoulders.
TorsoShape Victim() {
	TorsoShape v;
	v.leftShoulder = Vec3{-13.0f, 0.0f, 105.0f};
	v.rightShoulder = Vec3{13.0f, 0.0f, 105.0f};
	v.leftElbow = Vec3{-15.0f, 0.0f, 85.0f};
	v.rightElbow = Vec3{15.0f, 0.0f, 85.0f};
	return v;
}

void TestStand() {
	std::printf("Where a walker stands about its victim\n");
	// Heading 0 looks along +y; dx, dy the walker's place minus the victim's.
	Check(walkers::StandOf(0.0f, 0.0f, 60.0f) == Stand::Front, "straight ahead: before it");
	Check(walkers::StandOf(0.0f, 0.0f, -60.0f) == Stand::Behind, "straight behind: behind it");
	Check(walkers::StandOf(0.0f, 60.0f, 0.0f) == Stand::Side && walkers::StandOf(0.0f, -60.0f, 0.0f) == Stand::Side,
	      "square to the right or the left: beside it");
	Check(walkers::StandOf(0.0f, 40.0f, 60.0f) == Stand::Front, "34 degrees off its forward: still before it");
	Check(walkers::StandOf(0.0f, 60.0f, 50.0f) == Stand::Side, "50 degrees off its forward: beside it");
	Check(walkers::StandOf(0.0f, 60.0f, -30.0f) == Stand::Side, "117 degrees off its forward: beside it");
	Check(walkers::StandOf(0.0f, -30.0f, -60.0f) == Stand::Behind, "153 degrees off its forward: behind it");
	Check(walkers::StandOf(kPi / 2.0f, 60.0f, 0.0f) == Stand::Front && walkers::StandOf(kPi / 2.0f, -60.0f, 0.0f) == Stand::Behind,
	      "a victim facing east: east of it is before it, west behind");
	Check(walkers::StandOf(0.0f, 0.0f, 0.0f) == Stand::Side && walkers::StandOf(0.0f, kNan, 10.0f) == Stand::Side &&
	          walkers::StandOf(kNan, 0.0f, 10.0f) == Stand::Side,
	      "on its spot, or a place or heading that is not a number: beside it (an arm, as before)");
	Check(walkers::kStandFrontDegrees == 45.0f && walkers::kStandBehindDegrees == 60.0f,
	      "before it within 45 degrees of its forward, behind it within 60 of its back");

	std::printf("Whether the player sees it\n");
	Check(Near(walkers::OffForwardDegrees(0.0f, 0.0f, 60.0f), 0.0f) && Near(walkers::OffForwardDegrees(0.0f, 60.0f, 0.0f), 90.0f) &&
	          Near(walkers::OffForwardDegrees(0.0f, -60.0f, 0.0f), 90.0f) && Near(walkers::OffForwardDegrees(0.0f, 0.0f, -60.0f), 180.0f),
	      "the angle off the forward: 0 ahead, 90 to either side, 180 behind");
	Check(walkers::OffForwardDegrees(0.0f, 0.0f, 0.0f) < 0.0f && walkers::OffForwardDegrees(kNan, 0.0f, 10.0f) < 0.0f,
	      "on one spot or not a number: not known");
	Check(walkers::SeenByPlayer(true, 180.0f) && walkers::SeenByPlayer(true, 90.0f) && walkers::SeenByPlayer(true, -1.0f),
	      "third person: from every side (the player sees his own back)");
	Check(walkers::SeenByPlayer(false, 0.0f) && walkers::SeenByPlayer(false, 60.0f), "first person: within 60 degrees of the view");
	Check(!walkers::SeenByPlayer(false, 60.5f) && !walkers::SeenByPlayer(false, 180.0f),
	      "first person: beside or behind, out of the view - no grab");
	Check(!walkers::SeenByPlayer(false, -1.0f), "first person, the angle not known: not seen");
	Check(walkers::kFirstPersonViewDegrees == 60.0f, "the view in first person: 60 degrees to either side");

	std::printf("Whether it goes for the torso\n");
	Check(walkers::TorsoFirst(Stand::Behind, 50, 99), "behind: the torso, whatever the roll");
	Check(walkers::TorsoFirst(Stand::Front, 50, 49) && !walkers::TorsoFirst(Stand::Front, 50, 50),
	      "before it: the torso when the roll is under TorsoPercent");
	Check(!walkers::TorsoFirst(Stand::Side, 100, 0), "beside it: an arm");
	Check(!walkers::TorsoFirst(Stand::Behind, 0, 0) && !walkers::TorsoFirst(Stand::Front, 0, 0),
	      "TorsoPercent 0: never by choice - as before 4.27");
	Check(walkers::TorsoFirst(Stand::Front, 100, 99), "TorsoPercent 100: always from the front");
	Check(std::strcmp(walkers::StandName(Stand::Front), "before") == 0 &&
	          std::strcmp(walkers::StandName(Stand::Behind), "behind") == 0 &&
	          std::strcmp(walkers::StandName(Stand::Side), "beside") == 0,
	      "the stands' names");
}

void TestPlan() {
	std::printf("Which hand goes where\n");
	const TorsoShape v = Victim();
	// A holder before the victim, facing it (-y): its left shoulder at +x.
	TorsoPlan p = walkers::PlanTorso(v, true, Vec3{12.0f, 40.0f, 100.0f}, true, Vec3{-12.0f, 40.0f, 100.0f});
	Check(p.use && !p.beside && p.left == TorsoTarget::RightShoulder && p.right == TorsoTarget::LeftShoulder,
	      "before it: each hand to the shoulder across from it, none crossing");
	// Behind the victim, facing +y: its left shoulder at -x.
	p = walkers::PlanTorso(v, true, Vec3{-12.0f, -40.0f, 100.0f}, true, Vec3{12.0f, -40.0f, 100.0f});
	Check(p.use && !p.beside && p.left == TorsoTarget::LeftShoulder && p.right == TorsoTarget::RightShoulder,
	      "behind it: the left hand to the left shoulder, the right to the right");
	// Square to its right, facing -x: its left shoulder at -y (behind the line).
	p = walkers::PlanTorso(v, true, Vec3{50.0f, -12.0f, 100.0f}, true, Vec3{50.0f, 12.0f, 100.0f});
	Check(p.use && p.beside && !p.nearLeft, "beside it on the right: the right shoulder and the right upper arm");
	Check((p.left == TorsoTarget::RightShoulder && p.right == TorsoTarget::UpperArm) ||
	          (p.left == TorsoTarget::UpperArm && p.right == TorsoTarget::RightShoulder),
	      "one hand on the shoulder, the other on the upper arm");
	p = walkers::PlanTorso(v, true, Vec3{-50.0f, 12.0f, 100.0f}, true, Vec3{-50.0f, -12.0f, 100.0f});
	Check(p.use && p.beside && p.nearLeft, "beside it on the left: the left shoulder and the left upper arm");
	// Beside it, the holder's right shoulder higher: the right hand takes the
	// shoulder, the left the arm below it.
	p = walkers::PlanTorso(v, true, Vec3{45.0f, 0.0f, 90.0f}, true, Vec3{45.0f, 0.0f, 110.0f});
	Check(p.beside && p.right == TorsoTarget::RightShoulder && p.left == TorsoTarget::UpperArm,
	      "the higher hand to the shoulder, the lower to the arm");
	// 40 degrees off its forward: still both shoulders.
	p = walkers::PlanTorso(v, true, Vec3{38.0f, 26.0f, 100.0f}, true, Vec3{20.0f, 42.0f, 100.0f});
	Check(p.use && !p.beside, "40 degrees off its forward: both shoulders");

	// One arm only.
	p = walkers::PlanTorso(v, true, Vec3{12.0f, 40.0f, 100.0f}, false, Vec3{kNan, kNan, kNan});
	Check(p.use && p.left == TorsoTarget::RightShoulder && p.right == TorsoTarget::None,
	      "only a left arm, before it: the shoulder nearer that hand");
	p = walkers::PlanTorso(v, false, Vec3{0.0f, 0.0f, 0.0f}, true, Vec3{-12.0f, 40.0f, 100.0f});
	Check(p.use && p.right == TorsoTarget::LeftShoulder && p.left == TorsoTarget::None,
	      "only a right arm, before it: the shoulder nearer that hand");
	p = walkers::PlanTorso(v, true, Vec3{0.0f, 40.0f, 100.0f}, false, Vec3{0.0f, 0.0f, 0.0f});
	Check(p.use && p.left == TorsoTarget::LeftShoulder, "one arm as near both shoulders: the left shoulder");

	// What does not read.
	Check(!walkers::PlanTorso(v, false, Vec3{0.0f, 40.0f, 100.0f}, false, Vec3{0.0f, 40.0f, 100.0f}).use,
	      "no arm: no plan");
	Check(!walkers::PlanTorso(v, true, Vec3{kNan, 40.0f, 100.0f}, true, Vec3{-12.0f, 40.0f, 100.0f}).use,
	      "a holder's shoulder that is not a number: no plan");
	TorsoShape bad = v;
	bad.rightShoulder = bad.leftShoulder;
	Check(!walkers::PlanTorso(bad, true, Vec3{12.0f, 40.0f, 100.0f}, true, Vec3{-12.0f, 40.0f, 100.0f}).use,
	      "both shoulders on one spot: no plan");
	bad = v;
	bad.leftElbow.z = kNan;
	Check(!walkers::PlanTorso(bad, true, Vec3{12.0f, 40.0f, 100.0f}, true, Vec3{-12.0f, 40.0f, 100.0f}).use,
	      "a victim's bone that is not a number: no plan");
}

void TestPoints() {
	std::printf("Where each wrist is laid\n");
	const TorsoShape v = Victim();
	Vec3 p{};
	Vec3 q{};
	// A holder's shoulder straight before the right shoulder, level with its top.
	Check(walkers::TorsoPointFor(TorsoTarget::RightShoulder, false, v, Vec3{13.0f, 40.0f, 109.0f}, 0.5f, p) &&
	          Near(p, Vec3{13.0f, 4.0f, 109.0f}),
	      "a shoulder: 4 units over the joint, the wrist 4 back towards the holder's own shoulder");
	Check(walkers::TorsoPointFor(TorsoTarget::LeftShoulder, false, v, Vec3{-13.0f, -40.0f, 109.0f}, 0.5f, p) &&
	          Near(p, Vec3{-13.0f, -4.0f, 109.0f}),
	      "the left shoulder from behind: back towards the holder behind");
	Check(walkers::TorsoPointFor(TorsoTarget::RightShoulder, false, v, Vec3{13.0f, 0.0f, 109.0f}, 0.5f, p) &&
	          Near(p, Vec3{13.0f, 0.0f, 109.0f}),
	      "the holder's shoulder on the point itself: the point, no way back to take");
	Check(walkers::TorsoPointFor(TorsoTarget::UpperArm, false, v, Vec3{50.0f, 0.0f, 100.0f}, 0.5f, p) &&
	          Near(p, Vec3{14.0f, 0.0f, 95.0f}),
	      "the upper arm, on the right: its middle");
	Check(walkers::TorsoPointFor(TorsoTarget::UpperArm, true, v, Vec3{-50.0f, 0.0f, 100.0f}, 0.25f, p) &&
	          Near(p, Vec3{-13.5f, 0.0f, 100.0f}),
	      "the upper arm, on the left, the second place: a quarter down from the shoulder");
	// 4.27: a hand that cannot reach its shoulder goes for the neck's side of it.
	Check(walkers::TorsoPointFor(TorsoTarget::LeftShoulder, false, v, Vec3{-13.0f, 30.0f, 109.0f}, 0.5f, p, 36.0f) &&
	          Near(p, Vec3{-13.0f, 4.0f, 109.0f}),
	      "a shoulder within the arm's reach: the shoulder, as without a reach");
	const Vec3 oblique{13.0f, 36.0f, 109.0f};
	Check(walkers::TorsoPointFor(TorsoTarget::LeftShoulder, false, v, oblique, 0.5f, p, 36.0f) &&
	          Near(p, Vec3{-2.692f, 3.6f, 109.0f}, 0.02f) && Near(walkers::grip::Length(walkers::grip::Sub(p, oblique)), 36.0f, 0.02f),
	      "the far shoulder out of reach: along the shoulders towards the neck, just as far as the arm reaches");
	Check(walkers::TorsoPointFor(TorsoTarget::LeftShoulder, false, v, Vec3{13.0f, 40.0f, 109.0f}, 0.5f, p, 36.0f) &&
	          Near(p, Vec3{1.236f, 3.804f, 109.0f}, 0.02f),
	      "the neck out of reach too: the neck, no farther (the walker has to come nearer)");
	Check(walkers::TorsoPointFor(TorsoTarget::LeftShoulder, false, v, Vec3{13.0f, 40.0f, 109.0f}, 0.5f, p, 30.0f) &&
	          Near(p, Vec3{1.236f, 3.804f, 109.0f}, 0.02f),
	      "nothing on the shoulders within reach: the neck, the nearest of it");
	Check(walkers::TorsoPointFor(TorsoTarget::LeftShoulder, false, v, Vec3{-40.0f, 30.0f, 109.0f}, 0.5f, p, 30.0f) &&
	          Near(p, Vec3{-15.676f, 2.973f, 109.0f}, 0.02f),
	      "the neck farther than the shoulder: the shoulder stays");
	Check(walkers::TorsoPointFor(TorsoTarget::LeftShoulder, false, v, Vec3{13.0f, 40.0f, 109.0f}, 0.5f, p, 0.0f) &&
	          Near(p, Vec3{-10.820f, 3.354f, 109.0f}, 0.02f),
	      "no reach given: the shoulder, as before");
	TorsoShape oneShoulder = v;
	oneShoulder.rightShoulder.x = kNan;
	Check(walkers::TorsoPointFor(TorsoTarget::LeftShoulder, false, oneShoulder, Vec3{13.0f, 40.0f, 109.0f}, 0.5f, p, 36.0f) &&
	          Near(p, Vec3{-10.820f, 3.354f, 109.0f}, 0.02f),
	      "the other shoulder does not read: no neck to go for, the shoulder");
	Check(walkers::TorsoPointFor(TorsoTarget::UpperArm, false, v, Vec3{50.0f, 0.0f, 100.0f}, 0.5f, p, 5.0f) &&
	          walkers::TorsoPointFor(TorsoTarget::UpperArm, false, v, Vec3{50.0f, 0.0f, 100.0f}, 0.5f, q) && Near(p, q),
	      "an upper arm's point does not move for the reach");
	Check(!walkers::TorsoPointFor(TorsoTarget::None, false, v, Vec3{13.0f, 40.0f, 109.0f}, 0.5f, p), "no target: no point");
	Check(!walkers::TorsoPointFor(TorsoTarget::RightShoulder, false, v, Vec3{kNan, 40.0f, 109.0f}, 0.5f, p),
	      "a holder's shoulder that is not a number: no point");
	TorsoShape bad = v;
	bad.rightShoulder.x = kNan;
	Check(!walkers::TorsoPointFor(TorsoTarget::RightShoulder, false, bad, Vec3{13.0f, 40.0f, 109.0f}, 0.5f, p) &&
	          !walkers::TorsoPointFor(TorsoTarget::UpperArm, false, bad, Vec3{13.0f, 40.0f, 109.0f}, 0.5f, p),
	      "a victim's shoulder that is not a number: no point");
	bad = v;
	bad.rightElbow = bad.rightShoulder;
	Check(!walkers::TorsoPointFor(TorsoTarget::UpperArm, false, bad, Vec3{50.0f, 0.0f, 100.0f}, 0.5f, p),
	      "an upper arm of no length: no point");

	std::printf("How far the farther hand has to go\n");
	// Before the victim, straight on: both hands as far.
	const Vec3 hl{12.0f, 40.0f, 109.0f};
	const Vec3 hr{-12.0f, 40.0f, 109.0f};
	TorsoPlan plan = walkers::PlanTorso(v, true, hl, true, hr);
	Check(Near(walkers::TorsoFarthest(plan, v, hl, hr, 0.5f), 36.01f), "straight on: the way of either hand (40 to the shoulder's top, less the 4 back)");
	// Turned off the line: the hand with the longer way counts.
	const Vec3 farRight{-12.0f, 60.0f, 109.0f};
	plan = walkers::PlanTorso(v, true, hl, true, farRight);
	Check(Near(walkers::TorsoFarthest(plan, v, hl, farRight, 0.5f), 56.01f, 0.05f), "one shoulder farther off: its hand's way");
	// Off the line to one side: the far shoulder is out of an arm of 36, the collar is not.
	const Vec3 sideLeft{26.0f, 30.0f, 109.0f};
	const Vec3 sideRight{13.0f, 36.0f, 109.0f};
	plan = walkers::PlanTorso(v, true, sideLeft, true, sideRight);
	Check(Near(walkers::TorsoFarthest(plan, v, sideLeft, sideRight, 0.5f), 40.41f, 0.05f),
	      "off to one side, no reach given: the way to the far shoulder");
	Check(Near(walkers::TorsoFarthest(plan, v, sideLeft, sideRight, 0.5f, 36.0f, 36.0f), 36.0f, 0.05f),
	      "with the arms' reach: the far hand's way is to where it goes on the shoulders, the arm's length");
	plan = walkers::PlanTorso(v, true, hl, true, hr);
	const float straight = walkers::TorsoFarthest(plan, v, hl, hr, 0.5f, 36.0f, 36.0f);
	Check(straight <= 36.02f && straight > 35.9f, "straight on with the reach: the shoulders, as without");
	plan = walkers::PlanTorso(v, true, hl, false, hr);
	Check(Near(walkers::TorsoFarthest(plan, v, hl, hr, 0.5f), 36.01f), "one arm: that hand's way");
	Check(walkers::TorsoFarthest(TorsoPlan{}, v, hl, hr, 0.5f) < 0.0f, "no plan: not known");
	plan = walkers::PlanTorso(v, true, hl, true, hr);
	Check(walkers::TorsoFarthest(plan, v, Vec3{kNan, 0.0f, 0.0f}, hr, 0.5f) < 0.0f, "a point that does not read: not known");
	Vec3 mid{};
	Check(walkers::ShouldersMiddle(v, mid) && Near(mid, Vec3{0.0f, 0.0f, 105.0f}), "the middle between the shoulders: where a lunge goes");
	TorsoShape nan = v;
	nan.leftShoulder.y = kNan;
	Check(!walkers::ShouldersMiddle(nan, mid), "a shoulder that is not a number: no middle");

	std::printf("The names\n");
	Check(std::strcmp(walkers::TorsoTargetName(TorsoTarget::LeftShoulder), "the left shoulder") == 0 &&
	          std::strcmp(walkers::TorsoTargetName(TorsoTarget::RightShoulder), "the right shoulder") == 0 &&
	          std::strcmp(walkers::TorsoTargetName(TorsoTarget::UpperArm), "the upper arm") == 0 &&
	          std::strcmp(walkers::TorsoTargetName(TorsoTarget::None), "nothing") == 0,
	      "the targets' names");
}

}  // namespace

int main() {
	TestStand();
	TestPlan();
	TestPoints();
	std::printf("%s (%d failed)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
	return g_failures == 0 ? 0 : 1;
}
