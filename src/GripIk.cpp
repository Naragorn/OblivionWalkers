#include "GripIk.h"

#include "GrabHold.h"

#include "Engine.h"
#include "Pose.h"
#include "TorsoGripLogic.h"

#include <windows.h>

#include <cmath>
#include <cstring>

namespace walkers {
namespace {

using namespace engine;
using namespace grip;

constexpr UInt32 kRefRotZOffset = 0x28;      // TESObjectREFR::rotZ, radians
constexpr UInt32 kRefPositionOffset = 0x2C;  // posX, posY, posZ
constexpr UInt32 kRefNiNodeOffset = 0x3C;    // TESObjectREFR::niNode: its 3D (the player's third-person one)

LogFn g_log = nullptr;
bool g_installed = false;
// HandsOn of the INI, and whether the hook was tried in this game.
bool g_wanted = false;
bool g_tried = false;
GripTable g_table;
GripHold g_holds[kGripMost];
UInt32 g_holdCount = 0;
float g_dt = 0.0f;
UInt32 g_lines = 60;  // the log's lines, a session's

// What a slot keeps while its hold lasts (`owner`, the entry's serial): the
// side taken, what was logged, and - while `resolved` - the two skeletons'
// bones, looked up again when a reference's 3D is another or a bone no
// longer hangs where it did.
// A torso holder's part (4.27): its two arms (0 its left, 1 its right; 0
// where it has none), the victim's shoulders and elbows, and which hand
// goes where - planned once, kept for the hold.
struct TorsoSlot {
	UInt32 upper[2] = {0, 0};
	UInt32 fore[2] = {0, 0};
	UInt32 hand[2] = {0, 0};
	UInt32 shoulder[2] = {0, 0};
	UInt32 elbow[2] = {0, 0};
	float reach[2] = {0.0f, 0.0f};  // the holder's arms at their longest (TorsoPointFor)
	TorsoPlan plan;
};

struct SlotBones {
	UInt32 owner = 0;
	bool resolved = false;
	UInt32 walkerRoot = 0;
	UInt32 victimRoot = 0;
	UInt32 upper = 0;        // the walker's holding arm
	UInt32 fore = 0;
	UInt32 hand = 0;
	UInt32 victimUpper = 0;  // the victim's arm the hand goes to
	UInt32 victimFore = 0;
	UInt32 victimHand = 0;
	WalkerHand side = WalkerHand::None;
	bool victimLeft = false;
	bool sided = false;
	bool reported = false;
	UInt8 place = 0;  // a torso holder's place on the upper arm (BodyGripShare)
	TorsoSlot torso;
	const char* lastWhy = "";
	bool outOfReach = false;  // 4.28: the last LayOn found the walker's hand past its farthest reach
};
SlotBones g_bones[kGripMost];

// The step's cost, for the log when the last grip is gone.
struct StepCost {
	LONGLONG total = 0;
	LONGLONG worst = 0;
	UInt32 frames = 0;
	UInt32 laid = 0;     // grips laid on, a grip a frame
	UInt32 refused = 0;  // grips not laid on in a frame they had weight
};
StepCost g_cost;

void UpdateNode(UInt32 node) {
	using UpdateFn = void(__fastcall*)(void* self, void* edx, float time, UInt32 flags);
	reinterpret_cast<UpdateFn>(kUpdateNode)(reinterpret_cast<void*>(node), nullptr, 0.0f, 0);
}

bool Refused(const GripEntry& e, SlotBones& b, const char* why) {
	if (b.lastWhy != why && g_lines > 0 && g_log != nullptr) {
		--g_lines;
		g_log("Grip: walker %08X's hand not laid on %08X - %s (weight %.2f)", e.hold.holder, e.hold.victim, why,
		      e.weight);
	}
	b.lastWhy = why;
	return false;
}

// A bone hangs under the one before it in the arm (the forearm under the
// upper arm, the hand under the forearm), straight or through a skeleton's
// own nodes.
bool ForeUnder(UInt32 fore, UInt32 upper) { return DepthUnder(fore, upper, kArmMostBetween, &BoneParent) != 0; }

struct ArmNodes {
	UInt32 upper = 0;
	UInt32 fore = 0;
	UInt32 hand = 0;
	bool found() const {
		return upper != 0 && fore != 0 && hand != 0 && ForeUnder(fore, upper) && ForeUnder(hand, fore);
	}
};

ArmNodes ArmOf(UInt32 root, bool left) {
	const ArmBones names = ArmBoneNames(left);
	ArmNodes arm;
	arm.upper = BoneNode(root, names.upper);
	arm.fore = BoneNode(root, names.fore);
	arm.hand = BoneNode(root, names.hand);
	return arm;
}

// Which side of the victim the holder stands on, by the two references.
Arm StandsOn(UInt32 walker, UInt32 victim) {
	return SideOf(FloatAt(victim + kRefRotZOffset), FloatAt(walker + kRefPositionOffset) - FloatAt(victim + kRefPositionOffset),
	              FloatAt(walker + kRefPositionOffset + 4) - FloatAt(victim + kRefPositionOffset + 4));
}

// A held arm's slot looked up: the victim's arm, then the walker's hand
// nearer that arm's shoulder (kept once chosen).
bool Resolve(const GripEntry& e, SlotBones& b, UInt32 walker, UInt32 victim, UInt32 walkerRoot, UInt32 victimRoot) {
	if (!b.sided) {
		b.victimLeft = VictimArmLeft(e.hold.arm, StandsOn(walker, victim));
		b.sided = true;
	}
	const ArmNodes held = ArmOf(victimRoot, b.victimLeft);
	if (!held.found()) {
		return Refused(e, b,
		               held.upper == 0  ? "the victim's upper arm bone not found"
		               : held.fore == 0 ? "the victim's forearm bone not found"
		               : held.hand == 0 ? "the victim's hand bone not found"
		                                : "the victim's forearm does not hang under the upper arm");
	}
	if (b.side == WalkerHand::None) {
		const ArmNodes left = ArmOf(walkerRoot, true);
		const ArmNodes right = ArmOf(walkerRoot, false);
		const Vec3 none{0.0f, 0.0f, 0.0f};
		b.side = WalkerHandFor(left.found(), left.found() ? BoneWorld(left.hand).pos : none, right.found(),
		                       right.found() ? BoneWorld(right.hand).pos : none, BoneWorld(held.upper).pos);
		if (b.side == WalkerHand::None) {
			return Refused(e, b, "the walker has no Bip01 arm to hold with");
		}
	}
	const ArmNodes mine = ArmOf(walkerRoot, b.side == WalkerHand::Left);
	if (!mine.found()) {
		return Refused(e, b, "the holding arm's bones not found, or its forearm does not hang under the upper arm");
	}
	if (BoneParent(mine.upper) == 0 || BoneParent(held.upper) == 0) {
		return Refused(e, b, "an upper arm without a parent");
	}
	b.resolved = true;
	b.walkerRoot = walkerRoot;
	b.victimRoot = victimRoot;
	b.upper = mine.upper;
	b.fore = mine.fore;
	b.hand = mine.hand;
	b.victimUpper = held.upper;
	b.victimFore = held.fore;
	b.victimHand = held.hand;
	return true;
}

// The body's right, world: its root's first column.
Vec3 RightOf(UInt32 root) { return Column(BoneWorld(root).rot, 0); }

// A bone's frame in the frame of the bone before it in the arm, and its own
// parent's turn there (the identity when that bone is the parent). False
// when it does not hang under it.
struct Under {
	BoneFrame node;
	Mat3 parentRot;
};

bool FrameIn(UInt32 node, UInt32 ancestor, Under& out) {
	const UInt32 depth = DepthUnder(node, ancestor, kArmMostBetween, &BoneParent);
	if (depth == 0) {
		return false;
	}
	BoneFrame locals[kArmMostBetween];
	UInt32 at = node;
	for (UInt32 i = depth; i-- > 0;) {
		locals[i] = BoneLocal(at);
		at = BoneParent(at);
	}
	out.node = FrameUnder(locals, depth);
	out.parentRot = FrameUnder(locals, depth - 1).rot;
	return true;
}

// One arm solved onto a point, nothing written: the bones' lengths from the
// locals (GripIkLogic.h, "An arm is written by its two turns alone"), the
// hand keeping its own pose under the forearm.
struct ArmSolve {
	LimbSolve limb;
	Under foreIn;
	bool tooFar = false;  // past the farthest reach (GripPlan::tooFar): written, but the grip does not hold
};

bool SolveArm(UInt32 upper, UInt32 fore, UInt32 hand, const Vec3& right, float side, const Vec3& point, float weight,
              ArmSolve& out, const char*& why) {
	Under handIn;
	if (!FrameIn(fore, upper, out.foreIn) || !FrameIn(hand, fore, handIn)) {
		why = "the arm's bones do not hang under one another";
		return false;
	}
	const BoneFrame upperWorld = BoneWorld(upper);
	GripInput in;
	in.shoulder = upperWorld.pos;
	in.upperLength = BoneLength(out.foreIn.node.pos, upperWorld.scale);
	in.foreLength = BoneLength(handIn.node.pos, upperWorld.scale * out.foreIn.node.scale);
	in.bodyRight = right;
	in.side = side;
	in.grip = point;
	in.animElbow = BoneWorld(fore).pos;
	in.animWrist = BoneWorld(hand).pos;
	in.weight = weight;
	const GripPlan plan = PlanGrip(in);
	if (!plan.use) {
		why = plan.why;
		return false;
	}
	out.limb = SolveLimb(plan.limb);
	if (!out.limb.valid) {
		why = "no solve";
		return false;
	}
	out.tooFar = plan.tooFar;
	if (out.tooFar) {
		why = plan.why;
	}
	return true;
}

// A solved arm written by its two turns; the engine's update carries it to
// what hangs on it.
void WriteArm(UInt32 upper, UInt32 fore, const ArmSolve& solved) {
	const ArmTurns turns =
	    TurnsFor(BoneWorld(BoneParent(upper)).rot, solved.limb.upperRot, solved.foreIn.parentRot, solved.limb.lowerRot);
	SetBoneLocalTurn(upper, turns.upperLocal);
	SetBoneLocalTurn(fore, turns.foreLocal);
	UpdateNode(upper);
}

// One arm solved and, with `write`, written. `write` false: only whether it
// can be laid on (and where it would end). False past the farthest reach
// too, with `tooFar` - there the arm is still written, so a grip that had
// weight eases out.
bool LayArm(UInt32 upper, UInt32 fore, UInt32 hand, const Vec3& right, float side, const Vec3& point, float weight,
            bool write, LimbSolve& solved, const char*& why, bool& tooFar) {
	ArmSolve arm;
	tooFar = false;
	if (!SolveArm(upper, fore, hand, right, side, point, weight, arm, why)) {
		return false;
	}
	solved = arm.limb;
	if (write) {
		WriteArm(upper, fore, arm);
	}
	tooFar = arm.tooFar;
	return !arm.tooFar;
}

// An arm's length from its locals, shoulder to wrist; 0 when its bones do
// not hang under one another.
float ArmLength(UInt32 upper, UInt32 fore, UInt32 hand) {
	Under foreIn;
	Under handIn;
	if (!FrameIn(fore, upper, foreIn) || !FrameIn(hand, fore, handIn)) {
		return 0.0f;
	}
	const float scale = BoneWorld(upper).scale;
	return BoneLength(foreIn.node.pos, scale) + BoneLength(handIn.node.pos, scale * foreIn.node.scale);
}

// ------------------------------------------------------------ The torso

TorsoShape ShapeOf(const TorsoSlot& t) {
	TorsoShape v;
	v.leftShoulder = BoneWorld(t.shoulder[0]).pos;
	v.rightShoulder = BoneWorld(t.shoulder[1]).pos;
	v.leftElbow = BoneWorld(t.elbow[0]).pos;
	v.rightElbow = BoneWorld(t.elbow[1]).pos;
	return v;
}

// The slot's bones still hang as they were looked up.
bool TorsoHangs(const TorsoSlot& t) {
	for (UInt32 i = 0; i < 2; ++i) {
		if (!ForeUnder(t.elbow[i], t.shoulder[i]) ||
		    (t.upper[i] != 0 && (!ForeUnder(t.fore[i], t.upper[i]) || !ForeUnder(t.hand[i], t.fore[i])))) {
			return false;
		}
	}
	return t.plan.use;
}

// The two skeletons' bones for a torso holder and its plan - which hand goes
// where. False with `why` when a bone is missing.
bool FindTorso(UInt32 walkerRoot, UInt32 victimRoot, TorsoSlot& t, const char*& why) {
	bool has[2] = {false, false};
	for (UInt32 i = 0; i < 2; ++i) {
		const ArmNodes theirs = ArmOf(victimRoot, i == 0);
		if (theirs.upper == 0 || theirs.fore == 0 || !ForeUnder(theirs.fore, theirs.upper)) {
			why = "the victim's shoulders not found, or a forearm does not hang under its upper arm";
			return false;
		}
		t.shoulder[i] = theirs.upper;
		t.elbow[i] = theirs.fore;
		const ArmNodes mine = ArmOf(walkerRoot, i == 0);
		has[i] = mine.found() && BoneParent(mine.upper) != 0;
		if (has[i]) {
			t.upper[i] = mine.upper;
			t.fore[i] = mine.fore;
			t.hand[i] = mine.hand;
			t.reach[i] = ArmLength(mine.upper, mine.fore, mine.hand) * kLimbStraightShare;
		}
	}
	if (!has[0] && !has[1]) {
		why = "the walker has no Bip01 arm to hold with";
		return false;
	}
	const Vec3 none{0.0f, 0.0f, 0.0f};
	t.plan = PlanTorso(ShapeOf(t), has[0], has[0] ? BoneWorld(t.upper[0]).pos : none, has[1],
	                   has[1] ? BoneWorld(t.upper[1]).pos : none);
	if (!t.plan.use) {
		why = "the victim's shoulders do not read";
		return false;
	}
	return true;
}

// A torso holder's slot looked up, and kept for the hold.
bool ResolveTorso(const GripEntry& e, SlotBones& b, UInt32 walkerRoot, UInt32 victimRoot) {
	TorsoSlot t;
	const char* why = "";
	if (!FindTorso(walkerRoot, victimRoot, t, why)) {
		return Refused(e, b, why);
	}
	b.place = 0;
	if (t.plan.beside) {
		// The first place on that upper arm no other torso holder's hand has.
		UInt8 taken[kGripMost];
		UInt32 count = 0;
		for (UInt32 i = 0; i < kGripMost; ++i) {
			const SlotBones& other = g_bones[i];
			if (&other != &b && other.resolved && other.victimRoot == victimRoot && other.torso.plan.use &&
			    other.torso.plan.beside && other.torso.plan.nearLeft == t.plan.nearLeft) {
				taken[count++] = other.place;
			}
		}
		b.place = static_cast<UInt8>(FreeBodyPlace(taken, count));
	}
	b.torso = t;
	b.resolved = true;
	b.walkerRoot = walkerRoot;
	b.victimRoot = victimRoot;
	return true;
}

// A torso holder's hands laid on: both solved first, written only when
// both can be - one hand never comes in alone and the other late.
bool LayTorso(const GripEntry& e, SlotBones& b, bool write, float weight, UInt32 walkerRoot, UInt32 victimRoot) {
	b.resolved = b.resolved && b.walkerRoot == walkerRoot && b.victimRoot == victimRoot && TorsoHangs(b.torso);
	if (!b.resolved && !ResolveTorso(e, b, walkerRoot, victimRoot)) {
		return false;
	}
	const TorsoSlot& t = b.torso;
	const TorsoShape shape = ShapeOf(t);
	const Vec3 right = RightOf(walkerRoot);
	ArmSolve solved[2];
	Vec3 points[2] = {};
	const char* why = "";
	bool tooFar = false;
	for (UInt32 i = 0; i < 2; ++i) {
		const TorsoTarget target = i == 0 ? t.plan.left : t.plan.right;
		if (target == TorsoTarget::None) {
			continue;
		}
		const Vec3 shoulder = BoneWorld(t.upper[i]).pos;
		if (!TorsoPointFor(target, t.plan.nearLeft, shape, shoulder, BodyGripShare(b.place), points[i], t.reach[i])) {
			return Refused(e, b, "no point on the victim's torso");
		}
		const bool planned =
		    SolveArm(t.upper[i], t.fore[i], t.hand[i], right, i == 0 ? -1.0f : 1.0f, points[i], weight, solved[i], why);
		if (!planned || solved[i].tooFar) {
			if (b.lastWhy != why && g_lines > 0 && g_log != nullptr) {
				g_log("Grip: walker %08X's %s shoulder at %.1f %.1f %.1f, %s at %.1f %.1f %.1f - %.1f units",
				      e.hold.holder, i == 0 ? "left" : "right", shoulder.x, shoulder.y, shoulder.z,
				      TorsoTargetName(target), points[i].x, points[i].y, points[i].z, Length(Sub(points[i], shoulder)));
			}
			if (!planned) {
				return Refused(e, b, why);
			}
			tooFar = true;
		}
	}
	if (write) {
		for (UInt32 i = 0; i < 2; ++i) {
			if ((i == 0 ? t.plan.left : t.plan.right) != TorsoTarget::None) {
				WriteArm(t.upper[i], t.fore[i], solved[i]);
			}
		}
	}
	if (tooFar) {
		// Past the farthest reach: written with the weight it still has, so
		// it eases out; the grip does not hold, and the hold lets go when
		// that lasts (4.28).
		b.outOfReach = true;
		return Refused(e, b, why);
	}
	b.lastWhy = "";
	if (!write) {
		return true;
	}
	if (!b.reported && e.weight >= 1.0f && g_lines > 0 && g_log != nullptr) {
		--g_lines;
		b.reported = true;
		g_log("Grip: walker %08X's hands on %08X's torso (%s it) - the left on %s (%s, %.1f short), the right on %s "
		      "(%s, %.1f short); the shoulders %.1f apart",
		      e.hold.holder, e.hold.victim, t.plan.beside ? "beside" : "before or behind", TorsoTargetName(t.plan.left),
		      t.plan.left == TorsoTarget::None ? "no hand" : (solved[0].limb.reached ? "reached" : "not reached"),
		      t.plan.left == TorsoTarget::None ? 0.0f : solved[0].limb.shortUnits, TorsoTargetName(t.plan.right),
		      t.plan.right == TorsoTarget::None ? "no hand" : (solved[1].limb.reached ? "reached" : "not reached"),
		      t.plan.right == TorsoTarget::None ? 0.0f : solved[1].limb.shortUnits,
		      Length(Sub(shape.leftShoulder, shape.rightShoulder)));
	}
	return true;
}

// One grip: a torso holder's two hands (LayTorso), or the held arm raised
// to meet the hand and the walker's arm onto it. False when nothing was
// laid on this frame.
bool LayOn(const GripEntry& e, SlotBones& b, bool write) {
	// Asked without a weight yet: as it would lie at full weight.
	const float weight = write ? e.weight : 1.0f;
	b.outOfReach = false;
	const UInt32 walker = LookupForm(e.hold.holder);
	const UInt32 victim = LookupForm(e.hold.victim);
	const UInt32 walkerRoot = LooksLikeObject(walker) ? Read(walker + kRefNiNodeOffset) : 0;
	const UInt32 victimRoot = LooksLikeObject(victim) ? Read(victim + kRefNiNodeOffset) : 0;
	if (!LooksLikeObject(walkerRoot) || !LooksLikeObject(victimRoot)) {
		b.resolved = false;
		return Refused(e, b, "the walker or its victim has no 3D");
	}
	if (e.hold.kind == GripKind::OnBody) {
		return LayTorso(e, b, write, weight, walkerRoot, victimRoot);
	}
	b.resolved = b.resolved && b.walkerRoot == walkerRoot && b.victimRoot == victimRoot &&
	             ForeUnder(b.fore, b.upper) && ForeUnder(b.hand, b.fore) && ForeUnder(b.victimFore, b.victimUpper) &&
	             ForeUnder(b.victimHand, b.victimFore);
	if (!b.resolved && !Resolve(e, b, walker, victim, walkerRoot, victimRoot)) {
		return false;
	}
	const char* why = "";
	Vec3 elbow = BoneWorld(b.victimFore).pos;
	Vec3 wrist = BoneWorld(b.victimHand).pos;
	const Vec3 victimShoulder = BoneWorld(b.victimUpper).pos;
	const Vec3 walkerShoulder = BoneWorld(b.upper).pos;
	float wristOut = -1.0f;
	const float armLength = ArmLength(b.victimUpper, b.victimFore, b.victimHand);
	Vec3 meet{};
	LimbSolve held;
	bool heldTooFar = false;  // the held arm only comes up to meet the hand: its reach decides nothing
	if (HeldWristPoint(victimShoulder, armLength, walkerShoulder, meet) &&
	    LayArm(b.victimUpper, b.victimFore, b.victimHand, RightOf(victimRoot), b.victimLeft ? -1.0f : 1.0f, meet, weight,
	           write, held, why, heldTooFar)) {
		elbow = held.joint;
		wrist = held.end;
		wristOut = Length(Sub(wrist, victimShoulder));
	}
	Vec3 point{};
	if (!GripPointOn(e.hold.kind, elbow, wrist, point)) {
		return Refused(e, b, "no point on the victim's arm");
	}
	LimbSolve mine;
	if (!LayArm(b.upper, b.fore, b.hand, RightOf(walkerRoot), b.side == WalkerHand::Left ? -1.0f : 1.0f, point, weight,
	            write, mine, why, b.outOfReach)) {
		if (b.lastWhy != why && g_lines > 0 && g_log != nullptr) {
			g_log("Grip: walker %08X's shoulder at %.1f %.1f %.1f, the point at %.1f %.1f %.1f - %.1f units; the "
			      "victim's shoulder at %.1f %.1f %.1f",
			      e.hold.holder, walkerShoulder.x, walkerShoulder.y, walkerShoulder.z, point.x, point.y, point.z,
			      Length(Sub(point, walkerShoulder)), victimShoulder.x, victimShoulder.y, victimShoulder.z);
		}
		return Refused(e, b, why);
	}
	b.lastWhy = "";
	if (write && !b.reported && e.weight >= 1.0f && g_lines > 0 && g_log != nullptr) {
		--g_lines;
		b.reported = true;
		const Vec3 at = BoneWorld(b.hand).pos;
		g_log("Grip: walker %08X's %s hand on %08X's %s forearm (%s) - the shoulders %.1f units apart, the held wrist %.1f "
		      "out; its wrist at %.1f %.1f %.1f for the point at %.1f %.1f %.1f (%s, %.1f short)",
		      e.hold.holder, b.side == WalkerHand::Left ? "left" : "right", e.hold.victim, b.victimLeft ? "left" : "right",
		      GripKindName(e.hold.kind),
		      Length(Sub(walkerShoulder, victimShoulder)), wristOut, at.x, at.y, at.z, point.x, point.y, point.z,
		      mine.reached ? "reached" : "not reached", mine.shortUnits);
		// What the solve takes for granted: each elbow on its upper arm's x.
		Under mineIn;
		Under heldIn;
		if (FrameIn(b.fore, b.upper, mineIn) && FrameIn(b.victimFore, b.victimUpper, heldIn)) {
			g_log("Grip: the walker's elbow at %.1f %.1f %.1f in its upper arm's frame, the victim's at %.1f %.1f %.1f "
			      "(arm lengths %.1f and %.1f)",
			      mineIn.node.pos.x, mineIn.node.pos.y, mineIn.node.pos.z, heldIn.node.pos.x, heldIn.node.pos.y,
			      heldIn.node.pos.z, ArmLength(b.upper, b.fore, b.hand),
			      ArmLength(b.victimUpper, b.victimFore, b.victimHand));
		}
	}
	return true;
}

void LogCost() {
	if (g_cost.frames == 0 || g_log == nullptr || g_lines == 0) {
		g_cost = StepCost{};
		return;
	}
	--g_lines;
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	const double toMicro = 1.0e6 / static_cast<double>(frequency.QuadPart);
	g_log("Grip: the step ran %u frames - %.1f us a frame, the worst %.1f us; %u grips laid on, %u not (a grip a "
	      "frame)",
	      g_cost.frames, static_cast<double>(g_cost.total) * toMicro / g_cost.frames,
	      static_cast<double>(g_cost.worst) * toMicro, g_cost.laid, g_cost.refused);
	g_cost = StepCost{};
}

// The thunk's call: right before the world is drawn, on the game's thread.
void __cdecl GripStep() {
	// 4.31, mode 2: a held person is put back before the hands are laid on it.
	PinHeldForPicture();
	if (g_holdCount == 0 && g_table.used == 0) {
		return;
	}
	LARGE_INTEGER start;
	QueryPerformanceCounter(&start);
	StepGripTable(g_table, g_holds, g_holdCount, g_dt);
	g_dt = 0.0f;
	for (UInt32 i = 0; i < kGripMost; ++i) {
		GripEntry& e = g_table.entries[i];
		if (e.hold.holder == 0) {
			g_bones[i] = SlotBones{};
			continue;
		}
		if (g_bones[i].owner != e.serial) {
			// Another hold in this slot: nothing of the last one is kept.
			g_bones[i] = SlotBones{};
			g_bones[i].owner = e.serial;
		}
		// With a weight the hand is laid on; without one the frame only asks
		// whether it could be, and the weight rises from the next frame on.
		const bool write = e.weight > 0.0f;
		e.reaches = LayOn(e, g_bones[i], write);
		e.outOfReach = g_bones[i].outOfReach;
		if (write) {
			++(e.reaches ? g_cost.laid : g_cost.refused);
		}
	}
	LARGE_INTEGER end;
	QueryPerformanceCounter(&end);
	const LONGLONG took = end.QuadPart - start.QuadPart;
	g_cost.total += took;
	g_cost.worst = took > g_cost.worst ? took : g_cost.worst;
	++g_cost.frames;
	if (g_table.used == 0) {
		LogCost();
	}
}

// The hook goes in once, at the first question about it in the game (the
// first grab's reach, the first holds sent) and not at the plugin's load:
// the plugins load in the folder's order, and one that loads after this and
// writes the same place (Blockhead's jump) would drop a thunk written before
// it without a word.
void InstallHook() {
	const LogFn log = g_log;
	const auto* const update = reinterpret_cast<const UInt8*>(kUpdateNode);
	const EntryRead entry = ReadUpdateNode(update);
	if (entry == EntryRead::Unknown) {
		log("Grip: the engine's node update at %08X reads %02X %02X %02X %02X %02X %02X %02X %02X, not 1.2.416's - "
		    "no hands laid on",
		    kUpdateNode, update[0], update[1], update[2], update[3], update[4], update[5], update[6], update[7]);
		return;
	}
	auto* const site = reinterpret_cast<UInt8*>(kWorldRenderCall);
	const CallRead call = ReadCall(site, kWorldRenderCall);
	if (!call.ok) {
		log("Grip: the world render's call at %08X reads %02X %02X %02X %02X %02X - %s; no hands laid on",
		    kWorldRenderCall, site[0], site[1], site[2], site[3], site[4], call.why);
		return;
	}
	auto* const thunk = static_cast<UInt8*>(
	    VirtualAlloc(nullptr, kGripThunkBytes, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	DWORD old = 0;
	if (thunk == nullptr || !VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old)) {
		log("Grip: the world render's call could not be written - no hands laid on");
		return;
	}
	WriteGripThunk(thunk, reinterpret_cast<UInt32>(thunk), reinterpret_cast<UInt32>(&GripStep), call.target);
	const UInt32 rel = RelativeTo(kWorldRenderCall, reinterpret_cast<UInt32>(thunk));
	std::memcpy(site + 1, &rel, 4);
	VirtualProtect(site + 1, 4, old, &old);
	FlushInstructionCache(GetCurrentProcess(), site, 5);
	FlushInstructionCache(GetCurrentProcess(), thunk, kGripThunkBytes);
	g_installed = true;
	log("Grip: the world render's call at %08X (it went to %08X, %s) now passes the grips' step at %08X first - "
	    "[Grab] HandsOn=1; the node update at %08X is %s",
	    kWorldRenderCall, call.target, call.why, reinterpret_cast<UInt32>(thunk), kUpdateNode, EntryReadName(entry));
}

}  // namespace

void ConfigureGripIk(bool enabled, LogFn log) {
	g_log = log;
	if (g_installed || log == nullptr) {
		return;
	}
	g_wanted = enabled;
	g_tried = false;
	log(enabled ? "Grip: [Grab] HandsOn=1 - the world render's call is taken at the first grab"
	            : "Grip: [Grab] HandsOn=0 - the holders keep the hold idle's arms, the world render's call left alone");
}

bool GripIkOn() {
	if (g_wanted && !g_tried) {
		g_tried = true;
		InstallHook();
	}
	return g_installed;
}

void SetGripHolds(const GripHold* holds, UInt32 count, float dt) {
	if (!GripIkOn()) {
		return;
	}
	g_holdCount = count < kGripMost ? count : kGripMost;
	for (UInt32 i = 0; i < g_holdCount; ++i) {
		g_holds[i] = holds[i];
	}
	g_dt = GripTimeWaiting(g_dt, dt, g_holdCount, g_table.used);
}

GripReach GripReachOf(UInt32 walker, UInt32 victim, Arm arm, GripKind kind) {
	GripReach reach;
	const UInt32 walkerRoot = LooksLikeObject(walker) ? Read(walker + kRefNiNodeOffset) : 0;
	const UInt32 victimRoot = LooksLikeObject(victim) ? Read(victim + kRefNiNodeOffset) : 0;
	if (kind == GripKind::None || !LooksLikeObject(walkerRoot) || !LooksLikeObject(victimRoot)) {
		return reach;
	}
	Vec3 point{};
	float best = -1.0f;
	if (kind == GripKind::OnBody) {
		// 4.27: the torso - by the hand with the longer way, towards the
		// middle between the shoulders.
		TorsoSlot t;
		const char* why = "";
		if (!FindTorso(walkerRoot, victimRoot, t, why) || !ShouldersMiddle(ShapeOf(t), point)) {
			return reach;
		}
		const Vec3 none{0.0f, 0.0f, 0.0f};
		best = TorsoFarthest(t.plan, ShapeOf(t), t.upper[0] != 0 ? BoneWorld(t.upper[0]).pos : none,
		                     t.upper[1] != 0 ? BoneWorld(t.upper[1]).pos : none, BodyGripShare(0), t.reach[0],
		                     t.reach[1]);
	} else {
		const ArmBones names = ArmBoneNames(VictimArmLeft(arm, StandsOn(walker, victim)));
		const UInt32 upper = BoneNode(victimRoot, names.upper);
		if (upper == 0 || BoneNode(victimRoot, names.fore) == 0) {
			return reach;
		}
		point = BoneWorld(upper).pos;
		for (const bool left : {true, false}) {
			const UInt32 shoulder = BoneNode(walkerRoot, ArmBoneNames(left).upper);
			if (shoulder == 0) {
				continue;
			}
			const float d = Length(Sub(BoneWorld(shoulder).pos, point));
			best = best < 0.0f || d < best ? d : best;
		}
	}
	if (best < 0.0f || !Finite(best)) {
		return reach;
	}
	reach.known = true;
	reach.distance = best;
	reach.x = point.x;
	reach.y = point.y;
	return reach;
}

bool GripOutOfReach(UInt32 holder, UInt32 victim) { return g_installed && GripOutOfReachIn(g_table, holder, victim); }

void ResetGripIk() {
	g_table = GripTable{};
	g_holdCount = 0;
	g_dt = 0.0f;
	for (SlotBones& b : g_bones) {
		b = SlotBones{};
	}
	g_cost = StepCost{};
}

}  // namespace walkers
