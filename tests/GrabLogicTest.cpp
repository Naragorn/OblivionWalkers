// Every flow of being grabbed by walkers (docs/walkers-spec.md 4.19; Nadi,
// 2026-10-28: "go a + b", the bites the player takes settable, 3 by default,
// no third walker at the neck, a grab only at a landed hit): which arm, who
// may grab, held and rooted, the bites, letting go, the message to OBVR.

#include "GrabLogic.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	std::printf("  %s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition) {
		++g_failures;
	}
}

using walkers::Arm;
using walkers::GrabEvent;
using walkers::GrabRefusal;
using walkers::GrabSettings;
using walkers::GrabState;
using walkers::HolderView;
using walkers::LetGo;
using walkers::PlayerHold;

constexpr float kPi = 3.14159265f;

void TestSide() {
	std::printf("Which side a walker stands on\n");
	// Heading 0 looks along +y; its right is +x.
	Check(walkers::SideOf(0.0f, 50.0f, 80.0f) == Arm::Right, "facing north, a walker ahead and to the east: right");
	Check(walkers::SideOf(0.0f, -50.0f, 80.0f) == Arm::Left, "facing north, ahead and to the west: left");
	Check(walkers::SideOf(kPi / 2.0f, 0.0f, -70.0f) == Arm::Right,
	      "facing east (heading pi/2), a walker to the south: right");
	Check(walkers::SideOf(kPi / 2.0f, 0.0f, 70.0f) == Arm::Left, "facing east, to the north: left");
	Check(walkers::SideOf(0.0f, 0.0f, 80.0f) == Arm::Right, "straight ahead: the right arm (the weapon arm first)");
}

void TestGrab() {
	std::printf("Who may grab\n");
	GrabSettings s;
	GrabState g;
	Arm arm = Arm::None;
	Check(walkers::TryGrab(g, s, 0xFF000A01, Arm::Right, 10, &arm) == GrabRefusal::None && arm == Arm::Right &&
	          g.count == 1,
	      "a landed hit, rolled under the chance: the walker holds the arm on its side");
	Check(walkers::Holds(g, 0xFF000A01) && !walkers::Holds(g, 0xFF000A02), "the holder is known, another is not");
	Check(walkers::TryGrab(g, s, 0xFF000A01, Arm::Left, 10, &arm) == GrabRefusal::AlreadyHolding && g.count == 1,
	      "the holder hits again: it holds already, nothing new");
	Check(walkers::TryGrab(g, s, 0xFF000A02, Arm::Right, 10, &arm) == GrabRefusal::None && arm == Arm::Left &&
	          g.count == 2,
	      "a second walker on the held right side: it takes the free left arm");
	GrabSettings two = s;
	two.maxHolders = 2;
	Check(walkers::TryGrab(g, two, 0xFF000A03, Arm::Left, 0, &arm) == GrabRefusal::Full && g.count == 2,
	      "MaxHolders 2, a third: both arms held, no grab (the grab of 2026-10-28)");
	GrabState fresh;
	Check(GrabSettings{}.chancePercent == 66, "ChancePercent 66 by default (Nadi, 2026-11-04)");
	Check(walkers::TryGrab(fresh, s, 0xFF000A04, Arm::Left, 66, &arm) == GrabRefusal::NotRolled && fresh.count == 0,
	      "rolled 66 against a chance of 66: no grab, the hit is only a hit");
	Check(walkers::TryGrab(fresh, s, 0xFF000A04, Arm::Left, 65, &arm) == GrabRefusal::None,
	      "rolled 65 against 66: grabbed");
	GrabSettings off;
	off.enabled = false;
	GrabState none;
	Check(walkers::TryGrab(none, off, 0xFF000A05, Arm::Left, 0, &arm) == GrabRefusal::Off && none.count == 0,
	      "the setting off: never");
	GrabSettings never;
	never.chancePercent = 0;
	Check(walkers::TryGrab(none, never, 0xFF000A05, Arm::Left, 0, &arm) == GrabRefusal::NotRolled,
	      "a chance of 0: never");
	GrabSettings always;
	always.chancePercent = 100;
	Check(walkers::TryGrab(none, always, 0xFF000A05, Arm::Left, 99, &arm) == GrabRefusal::None,
	      "a chance of 100: always");
	GrabState odd;
	Check(walkers::TryGrab(odd, s, 0, Arm::Left, 0, &arm) == GrabRefusal::NoWalker && odd.count == 0,
	      "no reference: nothing");
	Check(walkers::ArmFor(g, Arm::Right, 2) == Arm::None && walkers::ArmFor(GrabState{}, Arm::None, 4) == Arm::Right,
	      "no free arm and no room for more: none; no side known: the right");
	Check(walkers::ArmFor(g, Arm::Right, 4) == Arm::Body, "both arms held, room for more: the body");

	// 4.27: a walker that goes for the torso first.
	GrabState t;
	Check(walkers::ArmFor(t, Arm::Right, 4, true) == Arm::Body, "nobody holds, the torso first: the body");
	Check(walkers::TryGrab(t, s, 0xFF000A11, Arm::Right, 0, &arm, false, true) == GrabRefusal::None && arm == Arm::Body &&
	          t.count == 1,
	      "the first holder may be the torso's");
	Check(walkers::ArmFor(t, Arm::Left, 4, true) == Arm::Body, "one on the torso: room for a second there");
	walkers::TryGrab(t, s, 0xFF000A12, Arm::Left, 0, &arm, false, true);
	Check(arm == Arm::Body && walkers::BodyHolders(t) == 2, "two on the torso");
	Check(walkers::ArmFor(t, Arm::Left, 4, true) == Arm::Left && walkers::ArmFor(t, Arm::None, 4, true) == Arm::Right,
	      "two on the torso already: a third that wants it takes the arm of its side");
	Check(walkers::ArmFor(t, Arm::Left, 2, true) == Arm::None, "no room for more: none, the torso first or not");
	walkers::TryGrab(t, s, 0xFF000A13, Arm::Left, 0, &arm, false, true);
	walkers::TryGrab(t, s, 0xFF000A14, Arm::Left, 0, &arm, false, true);
	Check(arm == Arm::Right && t.count == 4, "the fourth: the arm left over");
	GrabState one;
	walkers::TryGrab(one, s, 0xFF000A15, Arm::Right, 0, &arm);
	Check(walkers::ArmFor(one, Arm::Right, 4, true) == Arm::Body && walkers::ArmFor(one, Arm::Right, 4) == Arm::Left,
	      "an arm held: the torso first takes the body, an arm-taker the other arm as before");
	Check(walkers::BodyHolders(GrabState{}) == 0 && walkers::BodyHolders(one) == 0 && walkers::kTorsoMostHolders == 2,
	      "the torso's holders counted; two at most");
}

void TestHold() {
	std::printf("Held and rooted\n");
	GrabSettings s;
	s.chancePercent = 100;
	GrabState g;
	Arm arm = Arm::None;
	Check(walkers::HoldOf(g) == PlayerHold::Free, "nobody holds: free");
	walkers::TryGrab(g, s, 0xFF000B01, Arm::Left, 0, &arm);
	Check(walkers::HoldOf(g) == PlayerHold::Rooted, "one holder: rooted already (Nadi, 2026-10-30: walked away)");
	walkers::TryGrab(g, s, 0xFF000B02, Arm::Left, 0, &arm);
	Check(walkers::HoldOf(g) == PlayerHold::Rooted, "two holders: rooted");
	using walkers::kMoveBackward;
	using walkers::kMoveForward;
	using walkers::kMoveLeft;
	using walkers::kMoveRight;
	using walkers::kMoveRun;
	using walkers::kMoveWalk;
	const UInt16 running = kMoveForward | kMoveLeft | kMoveRun;
	Check(walkers::HeldPlayerFlags(running, PlayerHold::Free) == running, "free: the player's flags untouched");
	Check(walkers::HeldPlayerFlags(running | kMoveRight | kMoveBackward | 0x0400, PlayerHold::Rooted) == 0x0400,
	      "rooted: no step in any direction, no run or walk; anything else kept");
	Check(walkers::HolderFlags(kMoveForward | kMoveRun | 0x0400) == 0x0400,
	      "the holder: no step and no pace either, it stands at the arm it holds");
}

HolderView Near(float distance = 80.0f) { return HolderView{true, false, distance, false}; }

void TestBites() {
	std::printf("The bites\n");
	GrabSettings s;  // a bite every 4 s, the third kills
	s.chancePercent = 100;
	GrabState g;
	Arm arm = Arm::None;
	walkers::TryGrab(g, s, 0xFF000C01, Arm::Right, 0, &arm);
	GrabEvent ev[8];
	HolderView one[1] = {Near()};
	Check(walkers::StepGrab(g, s, 3.9f, one, ev, 8) == 0, "held 3.9 s: no bite yet");
	UInt32 n = walkers::StepGrab(g, s, 0.2f, one, ev, 8);
	Check(n == 1 && ev[0].kind == GrabEvent::Bite && ev[0].refId == 0xFF000C01 && ev[0].biteNumber == 1 &&
	          !ev[0].lethal && g.bites == 1,
	      "at 4 s: the first bite, not the last");
	n = walkers::StepGrab(g, s, 4.0f, one, ev, 8);
	Check(n == 1 && ev[0].biteNumber == 2 && !ev[0].lethal, "4 s later the second");
	n = walkers::StepGrab(g, s, 4.0f, one, ev, 8);
	Check(n == 1 && ev[0].biteNumber == 3 && ev[0].lethal, "the third: the last the player takes (BitesToDie 3)");
	GrabSettings five = s;
	five.bitesToDie = 5;
	GrabState g5;
	walkers::TryGrab(g5, five, 0xFF000C02, Arm::Right, 0, &arm);
	UInt32 lethalAt = 0;
	for (UInt32 i = 1; i <= 6 && lethalAt == 0; ++i) {
		if (walkers::StepGrab(g5, five, 4.0f, one, ev, 8) == 1 && ev[0].lethal) {
			lethalAt = i;
		}
	}
	Check(lethalAt == 5, "BitesToDie 5: the fifth bite is the last");
	GrabState two;
	walkers::TryGrab(two, s, 0xFF000C03, Arm::Right, 0, &arm);
	walkers::StepGrab(two, s, 2.0f, one, ev, 8);
	walkers::TryGrab(two, s, 0xFF000C04, Arm::Left, 0, &arm);
	HolderView both[2] = {Near(), Near()};
	n = walkers::StepGrab(two, s, 2.0f, both, ev, 8);
	Check(n == 1 && ev[0].refId == 0xFF000C03, "two holders: each bites on its own clock, the first at its 4 s");
	n = walkers::StepGrab(two, s, 2.0f, both, ev, 8);
	Check(n == 1 && ev[0].refId == 0xFF000C04 && two.bites == 2,
	      "the second at its own 4 s - two holders bite twice as often");
	GrabState after;
	walkers::TryGrab(after, s, 0xFF000C05, Arm::Right, 0, &arm);
	walkers::TryGrab(after, s, 0xFF000C06, Arm::Left, 0, &arm);
	n = walkers::StepGrab(after, s, 8.0f, both, ev, 8);
	Check(n == 2 && after.bites == 2 && !ev[0].lethal && !ev[1].lethal, "a long frame: each holder bites once");
	n = walkers::StepGrab(after, s, 4.0f, both, ev, 8);
	Check(n == 1 && ev[0].lethal && after.bites == 3, "the lethal bite ends the step: no bite after the last");
	Check(walkers::StepGrab(after, s, 4.0f, both, ev, 8) == 0, "and none after it, ever, until the state is reset");
	GrabState capped;
	walkers::TryGrab(capped, s, 0xFF000C07, Arm::Right, 0, &arm);
	walkers::TryGrab(capped, s, 0xFF000C08, Arm::Left, 0, &arm);
	Check(walkers::StepGrab(capped, s, 4.0f, both, ev, 1) == 1, "no more events than the caller holds");
}

void TestBiteDamage() {
	std::printf("What a bite takes\n");
	GrabSettings s;  // 20 % of the base health
	bool kills = false;
	Check(std::fabs(walkers::BiteDamage(s, 200.0f, 150.0f, false, false, &kills) - 40.0f) < 0.01f && !kills,
	      "base 200, at 150: a bite takes 40");
	Check(std::fabs(walkers::BiteDamage(s, 200.0f, 30.0f, false, false, &kills) - 30.0f) < 0.01f && kills,
	      "at 30: the bite takes the rest - low health dies before the last bite (never below 0)");
	Check(std::fabs(walkers::BiteDamage(s, 200.0f, 150.0f, true, false, &kills) - 150.0f) < 0.01f && kills,
	      "the last bite: all that is left");
	Check(std::fabs(walkers::BiteDamage(s, 200.0f, 150.0f, true, true, &kills) - 149.0f) < 0.01f && !kills,
	      "the last bite in god mode: one point is left, the player lives");
	Check(std::fabs(walkers::BiteDamage(s, 200.0f, 30.0f, false, true, &kills) - 29.0f) < 0.01f && !kills,
	      "a bite at low health in god mode: one point left");
	Check(walkers::BiteDamage(s, 200.0f, 0.5f, false, true, &kills) == 0.0f && !kills,
	      "god mode under one point: nothing taken");
	Check(walkers::BiteDamage(s, 200.0f, -1.0f, false, false, &kills) == 0.0f && !kills,
	      "health not read: nothing taken");
	GrabSettings none = s;
	none.biteHealthPercent = 0;
	Check(walkers::BiteDamage(none, 200.0f, 150.0f, false, false, &kills) == 0.0f && !kills,
	      "BiteHealthPercent 0: a bite takes nothing, only the last kills");
}

void TestLetGo() {
	std::printf("Letting go\n");
	GrabSettings s;  // two hits free, torn free beyond 160
	s.chancePercent = 100;
	GrabState g;
	Arm arm = Arm::None;
	walkers::TryGrab(g, s, 0xFF000D01, Arm::Right, 0, &arm);
	walkers::TryGrab(g, s, 0xFF000D02, Arm::Left, 0, &arm);
	Check(!walkers::OnStruck(g, s, 0xFF000D01) && g.count == 2, "the player's first blow on a holder: still held");
	Check(walkers::OnStruck(g, s, 0xFF000D01) && g.count == 1 && !walkers::Holds(g, 0xFF000D01),
	      "the second blow: it lets go (StruggleHits 2)");
	Check(!walkers::OnStruck(g, s, 0xFF000D09), "a blow on a walker that holds nothing: nothing");
	GrabEvent ev[8];
	HolderView dead[1] = {HolderView{true, true, 80.0f, false}};
	UInt32 n = walkers::StepGrab(g, s, 0.1f, dead, ev, 8);
	Check(n == 1 && ev[0].kind == GrabEvent::Release && ev[0].why == LetGo::Dead && ev[0].arm == Arm::Left &&
	          g.count == 0,
	      "a holder cut down: it lets go");
	walkers::TryGrab(g, s, 0xFF000D03, Arm::Right, 0, &arm);
	HolderView apart[1] = {HolderView{true, false, 161.0f, false}};
	n = walkers::StepGrab(g, s, 0.1f, apart, ev, 8);
	Check(n == 0 && g.count == 1, "161 units apart (VR's room, a shove): still held - walking off frees no one");
	HolderView far[1] = {HolderView{true, false, 1001.0f, false}};
	n = walkers::StepGrab(g, s, 0.1f, far, ev, 8);
	Check(n == 1 && ev[0].why == LetGo::TornFree && g.count == 0,
	      "1001 units apart (a door, a teleport): torn free (TearFreeDistance 1000)");
	walkers::TryGrab(g, s, 0xFF000D04, Arm::Right, 0, &arm);
	HolderView gone[1] = {HolderView{false, false, 0.0f, false}};
	n = walkers::StepGrab(g, s, 0.1f, gone, ev, 8);
	Check(n == 1 && ev[0].why == LetGo::Gone && g.count == 0, "a holder not found any more: gone");
	walkers::TryGrab(g, s, 0xFF000D05, Arm::Right, 0, &arm);
	walkers::TryGrab(g, s, 0xFF000D06, Arm::Left, 0, &arm);
	HolderView mixed[2] = {HolderView{true, true, 80.0f, false}, Near()};
	n = walkers::StepGrab(g, s, 0.1f, mixed, ev, 8);
	Check(n == 1 && g.count == 1 && g.holders[0].refId == 0xFF000D06,
	      "the first of two lets go: the other moves up, its view next step at index 0");
	Check(walkers::ReleaseHolder(g, 0xFF000D06) && g.count == 0 && !walkers::ReleaseHolder(g, 0xFF000D06),
	      "let go when asked (OBVR's shake); asked again: nothing");
	GrabSettings one = s;
	one.struggleHits = 1;
	walkers::TryGrab(g, one, 0xFF000D07, Arm::Right, 0, &arm);
	Check(walkers::OnStruck(g, one, 0xFF000D07), "StruggleHits 1: one blow frees");
	GrabSettings zero = s;
	zero.struggleHits = 0;
	walkers::TryGrab(g, zero, 0xFF000D08, Arm::Right, 0, &arm);
	Check(walkers::OnStruck(g, zero, 0xFF000D08), "StruggleHits 0 counts as 1: a blow frees");
}

// 4.28 (Nadi, 2026-12-03: "ja"): a holder whose hands stay out of reach of
// the one it holds (GripIk's verdict, past the farthest reach) lets go after
// kOutOfReachLetGoSeconds in one stretch. Only a person's holders get the
// verdict; the player's views never carry it (4.19: walking off frees no one).
HolderView OutOfReach(float distance = 150.0f) { return HolderView{true, false, distance, true}; }

void TestOutOfReach() {
	std::printf("Out of reach (4.28)\n");
	Check(walkers::kOutOfReachLetGoSeconds == 0.5f, "half a second (Nadi, 2026-12-03)");
	GrabSettings s;
	s.chancePercent = 100;
	GrabState g;
	Arm arm = Arm::None;
	walkers::TryGrab(g, s, 0xFF000E01, Arm::Right, 0, &arm, true, true);
	GrabEvent ev[8];
	HolderView out[1] = {OutOfReach()};
	HolderView in[1] = {Near(150.0f)};
	Check(walkers::StepGrab(g, s, 0.3f, out, ev, 8) == 0 && g.count == 1, "0.3 s out of reach: still held");
	Check(walkers::StepGrab(g, s, 0.1f, in, ev, 8) == 0 && g.count == 1 && g.holders[0].outOfReachSeconds == 0.0f,
	      "back in reach for a frame: the time starts anew");
	Check(walkers::StepGrab(g, s, 0.3f, out, ev, 8) == 0 && g.count == 1,
	      "0.3 s out again: still held - 0.6 s out in all, but not in one stretch");
	UInt32 n = walkers::StepGrab(g, s, 0.2f, out, ev, 8);
	Check(n == 1 && ev[0].kind == GrabEvent::Release && ev[0].why == LetGo::OutOfReach && ev[0].refId == 0xFF000E01 &&
	          ev[0].arm == Arm::Body && g.count == 0,
	      "0.5 s out of reach in one stretch: it lets go");
	// At the game's pace: 72 frames a second.
	walkers::TryGrab(g, s, 0xFF000E02, Arm::Right, 0, &arm, true);
	UInt32 frames = 0;
	while (g.count == 1 && frames < 100) {
		walkers::StepGrab(g, s, 1.0f / 72.0f, out, ev, 8);
		++frames;
	}
	Check(frames == 36 || frames == 37, "at 72 frames a second: it lets go at the 36th or 37th frame out of reach");
	// Its bite due in the frame it lets go: no bite - the lets go come first.
	walkers::TryGrab(g, s, 0xFF000E03, Arm::Right, 0, &arm, true);
	Check(walkers::StepGrab(g, s, 3.6f, in, ev, 8) == 0, "held 3.6 s in reach: no bite yet");
	n = walkers::StepGrab(g, s, 0.5f, out, ev, 8);
	Check(n == 1 && ev[0].kind == GrabEvent::Release && ev[0].why == LetGo::OutOfReach && g.bites == 0,
	      "out of reach for the half second its bite falls in: it lets go and does not bite");
	// Two holders: only the one out of reach lets go; the other bites on.
	walkers::TryGrab(g, s, 0xFF000E04, Arm::Right, 0, &arm, true);
	walkers::TryGrab(g, s, 0xFF000E05, Arm::Left, 0, &arm, true);
	HolderView mixed[2] = {OutOfReach(), Near()};
	n = walkers::StepGrab(g, s, 0.5f, mixed, ev, 8);
	Check(n == 1 && ev[0].refId == 0xFF000E04 && g.count == 1 && g.holders[0].refId == 0xFF000E05,
	      "two holders, one out of reach: that one lets go, the other holds on");
	HolderView rest[1] = {Near()};
	n = walkers::StepGrab(g, s, 3.5f, rest, ev, 8);
	Check(n == 1 && ev[0].kind == GrabEvent::Bite && ev[0].refId == 0xFF000E05, "and the other still bites");
	walkers::ResetGrab(g);
	// What decides is the hands, not the distance between the two.
	walkers::TryGrab(g, s, 0xFF000E06, Arm::Right, 0, &arm, true);
	HolderView close[1] = {OutOfReach(10.0f)};
	n = walkers::StepGrab(g, s, 0.5f, close, ev, 8);
	Check(n == 1 && ev[0].why == LetGo::OutOfReach, "10 units apart but its hands out of reach (the one held fell): it lets go");
	walkers::TryGrab(g, s, 0xFF000E07, Arm::Right, 0, &arm, true);
	n = walkers::StepGrab(g, s, 5.0f, in, ev, 8);
	Check(g.count == 1 && n == 1 && ev[0].kind == GrabEvent::Bite,
	      "150 units apart, its hands in reach (no verdict, the player's hold): held, and it bites");
	walkers::ResetGrab(g);
	// The other reasons come first.
	walkers::TryGrab(g, s, 0xFF000E08, Arm::Right, 0, &arm, true);
	HolderView deadOut[1] = {HolderView{true, true, 150.0f, true}};
	walkers::StepGrab(g, s, 0.3f, out, ev, 8);
	n = walkers::StepGrab(g, s, 0.3f, deadOut, ev, 8);
	Check(n == 1 && ev[0].why == LetGo::Dead, "cut down while out of reach: cut down");
	walkers::TryGrab(g, s, 0xFF000E09, Arm::Right, 0, &arm, true);
	HolderView farOut[1] = {OutOfReach(1001.0f)};
	n = walkers::StepGrab(g, s, 0.5f, farOut, ev, 8);
	Check(n == 1 && ev[0].why == LetGo::TornFree, "1001 units apart and out of reach: torn free");
	walkers::TryGrab(g, s, 0xFF000E0A, Arm::Right, 0, &arm, true);
	HolderView goneOut[1] = {HolderView{false, false, 0.0f, true}};
	n = walkers::StepGrab(g, s, 0.5f, goneOut, ev, 8);
	Check(n == 1 && ev[0].why == LetGo::Gone, "not found (a verdict left over): gone");
	// A new holder starts its time at nothing, also in the slot a holder
	// out of reach had.
	walkers::TryGrab(g, s, 0xFF000E0B, Arm::Right, 0, &arm, true);
	walkers::TryGrab(g, s, 0xFF000E0C, Arm::Right, 0, &arm, true);
	HolderView secondOut[2] = {Near(), OutOfReach()};
	walkers::StepGrab(g, s, 0.4f, secondOut, ev, 8);
	Check(g.count == 2 && g.holders[1].refId == 0xFF000E0C && g.holders[1].outOfReachSeconds > 0.39f,
	      "the second holder 0.4 s out of reach");
	Check(!walkers::OnStruck(g, s, 0xFF000E0C) && walkers::OnStruck(g, s, 0xFF000E0C) && g.count == 1,
	      "struck off before the half second");
	walkers::TryGrab(g, s, 0xFF000E0D, Arm::Right, 0, &arm, true);
	Check(g.count == 2 && g.holders[1].refId == 0xFF000E0D && g.holders[1].outOfReachSeconds == 0.0f,
	      "a new holder in that slot: no time out of reach carried over");
	HolderView newOut[2] = {Near(), OutOfReach()};
	Check(walkers::StepGrab(g, s, 0.2f, newOut, ev, 8) == 0 && g.count == 2, "out of reach 0.2 s: still held");
}

void TestBitesForgotten() {
	std::printf("The bites forgotten\n");
	GrabSettings s;  // 30 s free and the bites are forgotten
	s.chancePercent = 100;
	GrabState g;
	Arm arm = Arm::None;
	GrabEvent ev[4];
	HolderView one[1] = {Near()};
	walkers::TryGrab(g, s, 0xFF000E01, Arm::Right, 0, &arm);
	walkers::StepGrab(g, s, 4.0f, one, ev, 4);
	walkers::StepGrab(g, s, 4.0f, one, ev, 4);
	walkers::ReleaseHolder(g, 0xFF000E01);
	Check(g.bites == 2, "two bites, then free");
	walkers::StepGrab(g, s, 29.0f, nullptr, ev, 4);
	Check(g.bites == 2, "29 s free: still two");
	walkers::TryGrab(g, s, 0xFF000E02, Arm::Right, 0, &arm);
	walkers::StepGrab(g, s, 0.5f, one, ev, 4);
	walkers::ReleaseHolder(g, 0xFF000E02);
	walkers::StepGrab(g, s, 29.0f, nullptr, ev, 4);
	Check(g.bites == 2, "grabbed again in between: the free time starts anew");
	walkers::StepGrab(g, s, 1.5f, nullptr, ev, 4);
	Check(g.bites == 0, "30 s free in one go: forgotten, the next grab starts from no bite");
	walkers::TryGrab(g, s, 0xFF000E03, Arm::Right, 0, &arm);
	const UInt32 n = walkers::StepGrab(g, s, 4.0f, one, ev, 4);
	Check(n == 1 && ev[0].biteNumber == 1, "a new holder's first bite comes after its full 4 s and counts 1");
	walkers::ResetGrab(g);
	Check(g.count == 0 && g.bites == 0, "a load or a new game: nobody holds, no bite counts");
}

void TestMessage() {
	std::printf("The message to OBVR\n");
	GrabSettings s;
	s.chancePercent = 100;
	GrabState g;
	Arm arm = Arm::None;
	UInt32 words[walkers::kGrabMessageWords];
	Check(walkers::GrabMessage(g, words, false) == 4 && words[0] == 0, "nobody holds: the count 0 alone");
	walkers::TryGrab(g, s, 0xFF000F01, Arm::Right, 0, &arm);
	walkers::TryGrab(g, s, 0xFF000F02, Arm::Left, 0, &arm);
	const UInt32 bytes = walkers::GrabMessage(g, words, false);
	Check(bytes == 20 && words[0] == 2 && words[1] == 0xFF000F01 && words[2] == 2 && words[3] == 0xFF000F02 &&
	          words[4] == 1,
	      "two holders: the count, then each reference with its arm (1 left, 2 right)");
	Check(walkers::kGrabStateMessage == 0x42524757 && walkers::kGrabFreeMessage == 0x52464757,
	      "the types read 'WGRB' and 'WGFR' in memory");
	UInt32 bite[walkers::kGrabBiteWords];
	const GrabEvent second{GrabEvent::Bite, 0xFF000F01, Arm::Right, LetGo::Dead, false, 2};
	Check(walkers::GrabBiteMessage(second, s, bite) == 16 && bite[0] == 2 && bite[1] == 2 && bite[2] == 3 &&
	          bite[3] == 0,
	      "a bite to OBVR: the arm, which bite of how many, not the last");
	const GrabEvent last{GrabEvent::Bite, 0xFF000F02, Arm::Left, LetGo::Dead, true, 3};
	Check(walkers::GrabBiteMessage(last, s, bite) == 16 && bite[0] == 1 && bite[1] == 3 && bite[3] == 1,
	      "the last bite: the lethal word 1");
	Check(walkers::kGrabBiteMessage == 0x54424757, "the type reads 'WGBT' in memory");
	Check(walkers::ListenToObvrAt(0), "xOBSE's PostLoad (0): every plugin is loaded, OBVR's listener now");
	Check(!walkers::ListenToObvrAt(9) && !walkers::ListenToObvrAt(1),
	      "any other message of xOBSE (PostPostLoad 9, ExitGame 1): not again");
	const UInt32 request = 0xFF000F02;
	UInt32 ref = 0;
	Check(walkers::FreeRequestOf(&request, 4, ref) && ref == 0xFF000F02, "OBVR's free request: the holder to free");
	Check(!walkers::FreeRequestOf(&request, 3, ref) && !walkers::FreeRequestOf(nullptr, 4, ref),
	      "a request too short or without data: none");
}

void TestTestGrab() {
	std::printf("The test switch\n");
	GrabSettings s;
	float clock = 0.0f;
	Check(!walkers::TestGrabDue(s, clock, 10.0f, false), "TestGrabSeconds 0 (the default): never");
	s.testGrabSeconds = 5.0f;
	Check(!walkers::TestGrabDue(s, clock, 4.0f, false) && walkers::TestGrabDue(s, clock, 1.0f, false) && clock == 0.0f,
	      "TestGrabSeconds 5: due after 5 s free, the clock from 0 again");
	Check(!walkers::TestGrabDue(s, clock, 6.0f, true) && clock == 0.0f, "while a walker holds: never, the clock stands at 0");
	Check(walkers::TestGrabDue(s, clock, 5.0f, false), "free again for 5 s: due again");
	float people = 0.0f;
	Check(!walkers::TestDue(0.0f, people, 9.0f, false), "the people's test switch 0: never");
	Check(!walkers::TestDue(3.0f, people, 2.0f, false) && walkers::TestDue(3.0f, people, 1.0f, false),
	      "the people's test switch 3: due after 3 s with nobody held");
	// 4.27's tear test: once a hold, its seconds into it.
	float tear = 5.0f;
	Check(!walkers::TestTearDue(0.0f, tear, 9.0f, true) && tear == 0.0f, "the tear test 0: never, the clock at 0");
	tear = 2.0f;
	Check(!walkers::TestTearDue(3.0f, tear, 9.0f, false) && tear == 0.0f,
	      "nobody held: never, the clock back at 0 for the next hold");
	Check(!walkers::TestTearDue(3.0f, tear, 2.0f, true) && tear == 2.0f, "2 s into the hold: not yet");
	Check(walkers::TestTearDue(3.0f, tear, 1.0f, true), "3 s into the hold: due, in that frame");
	Check(!walkers::TestTearDue(3.0f, tear, 0.1f, true) && !walkers::TestTearDue(3.0f, tear, 5.0f, true),
	      "the same hold later: not again");
	Check(!walkers::TestTearDue(3.0f, tear, 0.1f, false) && walkers::TestTearDue(3.0f, tear, 3.5f, true),
	      "a new hold: due again, once its clock passes 3 s");
	tear = 0.0f;
	Check(!walkers::TestTearDue(3.0f, tear, std::nanf(""), true) && !walkers::TestTearDue(3.0f, tear, 5.0f, true) &&
	          !walkers::TestTearDue(3.0f, tear, 1.0f, false) && walkers::TestTearDue(3.0f, tear, 5.0f, true),
	      "a frame time that is no number: not due for that hold, the next hold is");
	float tx = 0.0f;
	float ty = 0.0f;
	Check(walkers::TestTearOffset(100.0f, 200.0f, 130.0f, 240.0f, 150.0f, tx, ty) && std::fabs(tx - 90.0f) < 0.01f && std::fabs(ty - 120.0f) < 0.01f,
	      "torn: 150 units off the person, on the line from him through its holder");
	Check(walkers::TestTearOffset(0.0f, 0.0f, -38.0f, 0.0f, 150.0f, tx, ty) && std::fabs(tx + 150.0f) < 0.01f && std::fabs(ty) < 0.01f,
	      "a holder west of him goes further west");
	tx = 7.0f;
	ty = 7.0f;
	Check(!walkers::TestTearOffset(10.0f, 10.0f, 10.5f, 10.0f, 150.0f, tx, ty) && tx == 7.0f && ty == 7.0f,
	      "a holder on the person's spot (under 1 unit): no line to go along, not moved");
	Check(!walkers::TestTearOffset(0.0f, 0.0f, std::nanf(""), 40.0f, 150.0f, tx, ty) &&
	          !walkers::TestTearOffset(0.0f, 0.0f, 40.0f, 0.0f, std::nanf(""), tx, ty) &&
	          !walkers::TestTearOffset(0.0f, 0.0f, 40.0f, 0.0f, 0.0f, tx, ty),
	      "a place or a distance that is no number, or no distance: not moved");
	GrabSettings t;
	Check(walkers::TestHoldersOf(t) == 1, "TestGrabHolders 1 by default: one walker as before");
	t.testGrabHolders = 0;
	Check(walkers::TestHoldersOf(t) == 1, "0: held as 1");
	t.testGrabHolders = 7;
	Check(walkers::TestHoldersOf(t) == 4, "7: held as 4");
	Check(walkers::TestHolderAngle(0) == 0.0f && walkers::TestHolderAngle(1) == 50.0f &&
	          walkers::TestHolderAngle(2) == -50.0f && walkers::TestHolderAngle(3) == 180.0f &&
	          walkers::TestHolderAngle(9) == 0.0f,
	      "the test's walkers stand before the player, right, left, behind");
	Check(walkers::TestHolderAngle(0, false, 4) == -22.0f && walkers::TestHolderAngle(1, false, 4) == 50.0f &&
	          walkers::TestHolderAngle(2, false, 4) == -50.0f && walkers::TestHolderAngle(3, false, 4) == 22.0f &&
	          walkers::TestHolderAngle(9, false, 4) == 0.0f,
	      "four on a first-person player: all before him, the first and the fourth to either side of his forward (4.27)");
	Check(walkers::TestHolderAngle(0, false, 1) == 0.0f && walkers::TestHolderAngle(0, false, 3) == 0.0f &&
	          walkers::TestHolderAngle(1, false, 3) == 50.0f && walkers::TestHolderAngle(2, false, 3) == -50.0f,
	      "fewer than four on a first-person player: as before, the first straight ahead");
	Check(walkers::TestHolderAngle(0, true, 4) == 0.0f && walkers::TestHolderAngle(3, true, 4) == 180.0f,
	      "third person: the fourth behind him, as before");
	float ox = 0.0f;
	float oy = 0.0f;
	float face = 0.0f;
	Check(walkers::BeyondVictim(0.0f, 0.0f, 0.0f, 150.0f, 62.0f, 0.0f, ox, oy, face) && std::fabs(ox) < 0.01f &&
	          std::fabs(oy - 62.0f) < 0.01f && std::fabs(face - 180.0f) < 0.01f,
	      "the people's test walker: 62 beyond the person, seen from the player, facing back at it (the camera)");
	Check(walkers::BeyondVictim(0.0f, 0.0f, -150.0f, 0.0f, 62.0f, 0.0f, ox, oy, face) && std::fabs(ox + 62.0f) < 0.01f &&
	          std::fabs(oy) < 0.01f && std::fabs(face - 90.0f) < 0.01f,
	      "a person to the west: the walker west of him, facing east");
	Check(walkers::BeyondVictim(0.0f, 0.0f, 0.0f, 150.0f, 62.0f, 90.0f, ox, oy, face) && std::fabs(ox - 62.0f) < 0.01f &&
	          std::fabs(oy) < 0.01f && std::fabs(face - 270.0f) < 0.01f,
	      "turned 90 degrees clockwise off the line: east of the person, facing west at him");
	Check(!walkers::BeyondVictim(5.0f, 5.0f, 5.0f, 5.0f, 62.0f, 0.0f, ox, oy, face),
	      "the person on the player's spot: no direction, no placing");
	float sx = 0.0f;
	float sy = 0.0f;
	float sface = 0.0f;
	walkers::SpotBefore(10.0f, 20.0f, 0.0f, 110.0f, sx, sy, sface);
	Check(std::fabs(sx - 10.0f) < 0.01f && std::fabs(sy - 130.0f) < 0.01f && std::fabs(sface - 3.14159f) < 0.001f,
	      "the people's test person: 110 before a player looking north, turned back to him");
	walkers::SpotBefore(255.0f, -1650.0f, 270.0f / 57.29578f, 110.0f, sx, sy, sface);
	Check(std::fabs(sx - 145.0f) < 0.01f && std::fabs(sy + 1650.0f) < 0.01f && std::fabs(sface - 1.5708f) < 0.001f,
	      "a player looking west (the scenario's 270): the person west of him, facing east");
	walkers::SpotBefore(0.0f, 0.0f, 4.0f, 110.0f, sx, sy, sface);
	Check(std::fabs(sface - (4.0f - 3.14159f)) < 0.001f, "a heading past half a turn: the face wraps back under a full turn");
}

void TestStruggle() {
	std::printf("Wrenching free by the key (flat)\n");
	GrabSettings s;  // 6 presses needed here, none more than 0.8 s apart
	walkers::Struggle st;
	bool pressed = false;
	Check(!walkers::StepStruggle(st, s, 6, true, 0.1f, false, &pressed) && !pressed && st.bar == 0.0f,
	      "nobody holds: the key does nothing");
	Check(!walkers::StepStruggle(st, s, 6, true, 0.1f, true, &pressed) && !pressed,
	      "held while the key was already down: no press (a press is the key going down)");
	walkers::StepStruggle(st, s, 6, false, 0.05f, true, &pressed);
	bool freed = false;
	UInt32 presses = 0;
	for (UInt32 i = 0; i < 20 && !freed; ++i) {
		freed = walkers::StepStruggle(st, s, 6, true, 0.05f, true, &pressed);
		presses += pressed ? 1u : 0u;
		if (!freed) {
			walkers::StepStruggle(st, s, 6, false, 0.05f, true, &pressed);
		}
	}
	Check(freed && presses == 6 && st.bar == 0.0f, "six quick presses (ten a second): free, the bar empty again");
	walkers::Struggle slow;
	walkers::StepStruggle(slow, s, 6, false, 0.0f, true, &pressed);
	freed = false;
	for (UInt32 i = 0; i < 20 && !freed; ++i) {
		freed = walkers::StepStruggle(slow, s, 6, true, 0.05f, true, &pressed);
		walkers::StepStruggle(slow, s, 6, false, 0.95f, true, &pressed);
	}
	Check(!freed && slow.bar <= 1.0f, "one press a second: each gap empties the bar - mash it");
	walkers::Struggle off;
	GrabSettings none = s;
	none.strugglePresses = 0;
	walkers::StepStruggle(off, none, 6, false, 0.0f, true, &pressed);
	Check(!walkers::StepStruggle(off, none, 6, true, 0.05f, true, &pressed) && !pressed, "StrugglePresses 0: off");
	walkers::Struggle drop;
	walkers::StepStruggle(drop, s, 6, false, 0.0f, true, &pressed);
	walkers::StepStruggle(drop, s, 6, true, 0.0f, true, &pressed);
	walkers::StepStruggle(drop, s, 6, false, 0.0f, false, &pressed);
	Check(drop.bar == 0.0f, "let go meanwhile: the bar starts empty at the next grab");
}

void TestNeeded() {
	std::printf("How many presses (Nadi, 2026-10-28: the more walkers and the less stamina, the harder)\n");
	GrabSettings s;  // 4 at the base, half again per walker more, at most x3; up to x2 tired
	Check(walkers::StrugglePressesNeeded(s, 1, 100.0f, 100.0f) == 4, "one walker, fresh: 4");
	Check(walkers::StrugglePressesNeeded(s, 2, 100.0f, 100.0f) == 6, "two walkers: 6");
	Check(walkers::StrugglePressesNeeded(s, 3, 100.0f, 100.0f) == 8, "three: 8");
	Check(walkers::StrugglePressesNeeded(s, 5, 100.0f, 100.0f) == 12 &&
	          walkers::StrugglePressesNeeded(s, 20, 100.0f, 100.0f) == 12,
	      "five: 12, and no more for a crowd (x3 at most)");
	Check(walkers::StrugglePressesNeeded(s, 1, 50.0f, 100.0f) == 6, "half the stamina: x1.5");
	Check(walkers::StrugglePressesNeeded(s, 1, 0.0f, 100.0f) == 8 &&
	          walkers::StrugglePressesNeeded(s, 1, -20.0f, 100.0f) == 8,
	      "none left (or below): x2");
	Check(walkers::StrugglePressesNeeded(s, 3, 25.0f, 100.0f) == 14, "three walkers, a quarter left: 4 x 2 x 1.75 = 14");
	Check(walkers::StrugglePressesNeeded(s, 0, 100.0f, 100.0f) == 4, "none counted (the holder itself not seen): as one");
	Check(walkers::StrugglePressesNeeded(s, 1, 100.0f, 0.0f) == 4 && walkers::StrugglePressesNeeded(s, 1, 150.0f, 100.0f) == 4,
	      "stamina not read, or above its base: fresh");
	GrabSettings off = s;
	off.strugglePresses = 0;
	Check(walkers::StrugglePressesNeeded(off, 5, 0.0f, 100.0f) == 0, "StrugglePresses 0: off whatever the crowd");
}

// 4.27's open bug (found 2026-12-03): a walker that held the torso alone was
// not in 'WGRB', so OBVR left the VR player's stick free. The torso's holders
// go to an OBVR that says it takes them ('WGVR''s second word).
void TestTorsoToObvr() {
	std::printf("To OBVR: the torso's holders, for an OBVR that takes them\n");
	GrabSettings s;
	s.chancePercent = 100;
	GrabState g;
	Arm arm = Arm::None;
	walkers::TryGrab(g, s, 0xFF003001, Arm::Right, 0, &arm, false, true);
	Check(arm == Arm::Body, "a walker before the player goes for the torso first: it holds the body");
	UInt32 words[walkers::kGrabMessageWords];
	Check(walkers::GrabMessage(g, words, false) == 4 && words[0] == 0,
	      "an older OBVR: the torso holder alone reads as nobody, as before");
	Check(walkers::GrabMessage(g, words, true) == 12 && words[0] == 1 && words[1] == 0xFF003001 && words[2] == 3,
	      "an OBVR that takes the torso: one holder, arm 3 - its stick locks");
	walkers::TryGrab(g, s, 0xFF003002, Arm::Left, 0, &arm);
	Check(walkers::GrabMessage(g, words, true) == 20 && words[0] == 2 && words[2] == 3 && words[4] == 1,
	      "then an arm: both, in the order they took hold");
	Check(walkers::GrabMessage(g, words, false) == 12 && words[0] == 1 && words[2] == 1,
	      "to an older OBVR the arm alone");

	std::printf("OBVR's hello says whether it takes the torso\n");
	const UInt32 older[1] = {1};
	const UInt32 takes[2] = {1, walkers::kObvrTakesBody};
	const UInt32 notTaking[2] = {1, 0};
	const UInt32 otherBit[2] = {1, 2};
	Check(!walkers::ObvrTakesBodyOf(older, 4), "one word (an older OBVR): it does not");
	Check(walkers::ObvrTakesBodyOf(takes, 8), "a second word with bit 0: it does");
	Check(!walkers::ObvrTakesBodyOf(notTaking, 8) && !walkers::ObvrTakesBodyOf(otherBit, 8),
	      "a second word without bit 0: it does not");
	Check(!walkers::ObvrTakesBodyOf(nullptr, 8) && !walkers::ObvrTakesBodyOf(takes, 7), "no data, or too short: it does not");
	bool vr = false;
	Check(walkers::VrHelloOf(takes, 8, vr) && vr, "the two-word hello still says VR by its first word");
}

void TestShake() {
	std::printf("Shaking a holder off in VR (OBVR's strokes)\n");
	GrabSettings s;
	Check(walkers::ShakeStrokesNeeded(s, 1, 100.0f, 100.0f) == 6, "one walker, fresh: 6 strokes");
	Check(walkers::ShakeStrokesNeeded(s, 3, 25.0f, 100.0f) == 21,
	      "the press count's crowd and tiredness: three walkers, a quarter left: 6 x 2 x 1.75 = 21");
	GrabSettings off = s;
	off.shakeStrokes = 0;
	Check(walkers::ShakeStrokesNeeded(off, 1, 100.0f, 100.0f) == 0, "ShakeStrokes 0: off");
	GrabSettings flatOff = s;
	flatOff.strugglePresses = 0;
	Check(walkers::ShakeStrokesNeeded(flatOff, 1, 100.0f, 100.0f) == 6, "the Block key off: the shake still counts");

	GrabState g;
	Arm arm = Arm::None;
	s.chancePercent = 100;
	Check(walkers::HolderOn(g, Arm::Left) == 0, "nobody holds: no holder on the left");
	walkers::TryGrab(g, s, 0xFF001001, Arm::Right, 0, &arm);
	walkers::TryGrab(g, s, 0xFF001002, Arm::Left, 0, &arm);
	Check(walkers::HolderOn(g, Arm::Right) == 0xFF001001 && walkers::HolderOn(g, Arm::Left) == 0xFF001002 &&
	          walkers::HolderOn(g, Arm::None) == 0,
	      "the holder on each arm; no arm: none");

	walkers::Struggle st;
	Check(!walkers::StepShake(st, s, 6, 3, 0.1f, false) && st.bar == 0, "the arm not held: strokes count nothing");
	Check(!walkers::StepShake(st, s, 6, 2, 0.1f, true) && st.bar == 2, "two strokes in one frame: both count");
	Check(!walkers::StepShake(st, s, 6, 0, 0.3f, true) && st.bar == 2, "a frame without a stroke: the count stays");
	Check(!walkers::StepShake(st, s, 6, 3, 0.2f, true) && st.bar == 5, "five of six");
	Check(walkers::StepShake(st, s, 6, 1, 0.2f, true) && st.bar == 0, "the sixth: shaken off, the count from 0");
	walkers::Struggle slow;
	walkers::StepShake(slow, s, 6, 4, 0.1f, true);
	walkers::StepShake(slow, s, 6, 0, 0.9f, true);
	Check(!walkers::StepShake(slow, s, 6, 1, 0.05f, true) && slow.bar == 1,
	      "a pause longer than StruggleGapSeconds: the count starts again");
	walkers::Struggle many;
	Check(walkers::StepShake(many, s, 6, 9, 0.1f, true) && many.bar == 0, "more strokes than needed at once: free once");
	walkers::Struggle none;
	Check(!walkers::StepShake(none, s, 0, 5, 0.1f, true) && none.bar == 0, "nothing needed (off): never free");

	const UInt32 left = 1;
	const UInt32 right = 2;
	const UInt32 bad = 3;
	Arm got = Arm::None;
	Check(walkers::ShakeStrokeOf(&left, 4, got) && got == Arm::Left && walkers::ShakeStrokeOf(&right, 4, got) &&
	          got == Arm::Right,
	      "OBVR's stroke: the arm (1 left, 2 right)");
	Check(!walkers::ShakeStrokeOf(&bad, 4, got) && !walkers::ShakeStrokeOf(&left, 3, got) &&
	          !walkers::ShakeStrokeOf(nullptr, 4, got),
	      "no such arm, too short or no data: no stroke");
	const UInt32 on = 1;
	const UInt32 offWord = 0;
	bool vr = false;
	Check(walkers::VrHelloOf(&on, 4, vr) && vr && walkers::VrHelloOf(&offWord, 4, vr) && !vr &&
	          !walkers::VrHelloOf(&on, 2, vr),
	      "OBVR's hello: VR on or off; too short: none");
	Check(walkers::kGrabShakeMessage == 0x4B534757 && walkers::kGrabVrMessage == 0x52564757,
	      "the types read 'WGSK' and 'WGVR' in memory");
}

void TestHolderSpot() {
	std::printf("In reach of the arm\n");
	float move = -1.0f;
	Check(walkers::ReachVerdict(30.0f, 37.0f, 60.0f, &move) == walkers::Reach::Holds && move == 0.0f,
	      "the shoulder 30 units from the forearm, reach 37: it holds where it stands");
	Check(walkers::ReachVerdict(78.0f, 37.0f, 60.0f, &move) == walkers::Reach::Lunges &&
	          std::fabs(move - (78.0f - 37.0f + walkers::kLungeOvershoot)) < 0.01f,
	      "78 (a real hit, OBVR 2026-11-04: 69-87): it lunges what it lacks and kLungeOvershoot more - the root moves, "
	      "the shoulder lies off its line (OBVR's walker-grip-real 17:25: the wrist 7 and 22 short)");
	Check(walkers::ReachVerdict(97.0f, 37.0f, 60.0f, &move) == walkers::Reach::Lunges &&
	          std::fabs(move - (60.0f + walkers::kLungeOvershoot)) < 0.01f,
	      "97: the lunge's edge, 60 and the overshoot at most");
	Check(walkers::ReachVerdict(97.5f, 37.0f, 60.0f, &move) == walkers::Reach::OutOfReach,
	      "beyond reach and lunge - no grab, the hit is a hit");
	Check(walkers::ReachVerdict(40.0f, 37.0f, 0.0f, &move) == walkers::Reach::OutOfReach,
	      "LungeUnits 0: only what stands in reach grabs");
	Check(walkers::GrabSettings{}.lungeUnits == 100.0f,
	      "LungeUnits 100 by default (OBVR's harness 17:28: hits at 106-129 from the forearm, before 48-49)");
	Check(std::fabs(walkers::LungeTime(20.0f, 0.3f) - 0.3f) < 0.001f &&
	          std::fabs(walkers::LungeTime(100.0f, 0.3f) - 0.5f) < 0.001f,
	      "the lunge's time: LungeSeconds for 60 units or less, longer at the same pace beyond - 100 in 0.5 s");
	walkers::Lunge lunge;
	walkers::BeginLunge(lunge, 0.0f, 0.0f, 0.0f, 40.0f, 0.3f);
	float lx = 0.0f;
	float ly = 0.0f;
	Check(walkers::StepLunge(lunge, 0.15f, lx, ly) && ly > 20.0f && ly < 40.0f && lx == 0.0f,
	      "half the lunge's time: more than half the way (eased), not there");
	Check(walkers::StepLunge(lunge, 0.15f, lx, ly) && std::fabs(ly - 40.0f) < 0.01f && !lunge.active,
	      "its time over: at the target, done");
	Check(!walkers::StepLunge(lunge, 0.1f, lx, ly), "done: no more steps");
	walkers::BeginLunge(lunge, 5.0f, 5.0f, 5.0f, 45.0f, 0.0f);
	Check(walkers::StepLunge(lunge, 0.01f, lx, ly) && std::fabs(ly - 45.0f) < 0.01f && !lunge.active,
	      "LungeSeconds 0: there in one step");
	float face = 0.0f;
	float x = 0.0f;
	float y = 0.0f;
	// OBVR's harness, 2026-11-04: the feet at 255 -1663, the forearm at
	// 265 -1694 - behind the feet; the player looking north (+y).
	Check(walkers::TestHolderSpot(265.0f, -1694.0f, 0.0f, 30.0f, x, y, face) && std::fabs(x - 265.0f) < 0.01f &&
	          std::fabs(y + 1664.0f) < 0.01f && std::fabs(face - 180.0f) < 0.01f,
	      "the test grab: 30 units ahead of the forearm along the heading, facing back at it - in sight");
	Check(walkers::TestHolderSpot(0.0f, 0.0f, 1.5707964f, 30.0f, x, y, face) && std::fabs(x - 30.0f) < 0.01f &&
	          std::fabs(y) < 0.01f,
	      "looking east: east of it");
	Check(!walkers::TestHolderSpot(1.0f, 1.0f, 0.0f, 0.0f, x, y, face), "0 units: not moved");
	Check(walkers::kGrabHoldPointMessage == 0x50484757, "the type reads 'WGHP' in memory");
	const float point[4] = {0.0f, 265.0f, -1694.0f, 120.0f};
	UInt32 words[4];
	std::memcpy(words, point, sizeof(words));
	words[0] = 2;
	Arm arm = Arm::None;
	float px = 0.0f;
	float py = 0.0f;
	float pz = 0.0f;
	Check(walkers::HoldPointOf(words, 16, arm, px, py, pz) && arm == Arm::Right && px == 265.0f && py == -1694.0f &&
	          pz == 120.0f,
	      "'WGHP': the arm, then the forearm's world position (10 a second, both arms)");
	words[0] = 3;
	Check(!walkers::HoldPointOf(words, 16, arm, px, py, pz) && !walkers::HoldPointOf(words, 12, arm, px, py, pz),
	      "another arm or too short: not taken");
}

void TestTexts() {
	std::printf("The messages (flat)\n");
	GrabSettings s;
	char text[128];
	Check(walkers::GrabText(walkers::GrabSay::Grabbed, Arm::Left, 0, 6, s, text, sizeof(text)) &&
	          std::strcmp(text, "A walker grabs your left arm! Strike it or mash Block (6).") == 0,
	      "the first holder: which arm, and how to get free");
	Check(walkers::GrabText(walkers::GrabSay::Grabbed, Arm::Body, 0, 6, s, text, sizeof(text)) &&
	          std::strcmp(text, "A walker grabs you! Strike it or mash Block (6).") == 0,
	      "the first holder on the torso (4.27): no arm named");
	GrabSettings blows = s;
	blows.strugglePresses = 0;
	Check(walkers::GrabText(walkers::GrabSay::Grabbed, Arm::Body, 0, 6, blows, text, sizeof(text)) &&
	          std::strcmp(text, "A walker grabs you! Strike it to break free.") == 0,
	      "on the torso, no presses: blows only");
	Check(walkers::GrabText(walkers::GrabSay::Rooted, Arm::Right, 0, 6, s, text, sizeof(text)) &&
	          std::strcmp(text, "Two walkers hold you - you cannot move!") == 0,
	      "the second: rooted");
	Check(walkers::GrabText(walkers::GrabSay::Rooted, Arm::Body, 4, 6, s, text, sizeof(text)) &&
	          std::strcmp(text, "4 walkers hold you - you cannot move!") == 0,
	      "more than two (4.25): how many hold");
	Check(walkers::GrabText(walkers::GrabSay::Bitten, Arm::Left, 2, 6, s, text, sizeof(text)) &&
	          std::strcmp(text, "Bitten! (2 of 3)") == 0,
	      "a bite: which of how many");
	Check(walkers::GrabText(walkers::GrabSay::LastBite, Arm::Left, 3, 6, s, text, sizeof(text)) &&
	          std::strcmp(text, "The walkers overwhelm you.") == 0,
	      "the last");
	Check(walkers::GrabText(walkers::GrabSay::Free, Arm::Left, 0, 6, s, text, sizeof(text)) &&
	          std::strcmp(text, "You break free.") == 0,
	      "free");
	GrabSettings quiet = s;
	quiet.messages = false;
	Check(!walkers::GrabText(walkers::GrabSay::Bitten, Arm::Left, 1, 6, quiet, text, sizeof(text)),
	      "Messages 0: nothing said");
	GrabSettings mute = s;
	mute.strugglePresses = 0;
	Check(walkers::GrabText(walkers::GrabSay::Grabbed, Arm::Right, 0, 6, mute, text, sizeof(text)) &&
	          std::strcmp(text, "A walker grabs your right arm! Strike it to break free.") == 0,
	      "without the key: only the strike named");
	Check(!walkers::GrabText(walkers::GrabSay::Grabbed, Arm::Left, 0, 8, s, text, sizeof(text), true) &&
	          !walkers::GrabText(walkers::GrabSay::Bitten, Arm::Left, 1, 8, s, text, sizeof(text), true) &&
	          !walkers::GrabText(walkers::GrabSay::Free, Arm::Left, 0, 8, s, text, sizeof(text), true),
	      "in VR: no line at all - OBVR shows it on the body (Nadi, 2026-10-30: the line does not do it)");
	Check(walkers::SayFor(LetGo::Struck) == walkers::GrabSay::Free && walkers::SayFor(LetGo::Struggled) == walkers::GrabSay::Free &&
	          walkers::SayFor(LetGo::TornFree) == walkers::GrabSay::Free && walkers::SayFor(LetGo::Asked) == walkers::GrabSay::Free &&
	          walkers::SayFor(LetGo::Shaken) == walkers::GrabSay::Free &&
	          walkers::SayFor(LetGo::Helped) == walkers::GrabSay::Free &&
	          walkers::SayFor(LetGo::Dead) == walkers::GrabSay::None &&
	          walkers::SayFor(LetGo::PlayerDown) == walkers::GrabSay::None,
	      "free said when the player broke free; a holder cut down or the player down: nothing more");
	Check(walkers::SayFor(LetGo::OutOfReach) == walkers::GrabSay::None,
	      "a holder out of reach (4.28, a person's only): nothing said");
}

void TestRefusalNames() {
	std::printf("The log's words\n");
	Check(std::strcmp(walkers::LetGoName(LetGo::TornFree), "torn free") == 0 &&
	          std::strcmp(walkers::LetGoName(LetGo::Struck), "struck off") == 0 &&
	          std::strcmp(walkers::LetGoName(LetGo::PlayerDown), "the player is down") == 0 &&
	          std::strcmp(walkers::LetGoName(LetGo::Struggled), "wrenched off") == 0 &&
	          std::strcmp(walkers::LetGoName(LetGo::SwitchedOff), "the grab switched off") == 0 &&
	          std::strcmp(walkers::LetGoName(LetGo::Shaken), "shaken off") == 0 &&
	          std::strcmp(walkers::LetGoName(LetGo::Asked), "freed by OBVR") == 0 &&
	          std::strcmp(walkers::ArmName(Arm::Left), "left") == 0 &&
	          std::strcmp(walkers::RefusalName(GrabRefusal::Full), "held by as many as may hold") == 0 &&
	          std::strcmp(walkers::LetGoName(LetGo::Helped), "struck off by a helper") == 0 &&
	          std::strcmp(walkers::LetGoName(LetGo::VictimDown), "the one it held is down") == 0 &&
	          std::strcmp(walkers::LetGoName(LetGo::OutOfReach), "its hands out of reach") == 0 &&
	          std::strcmp(walkers::ArmName(Arm::Body), "body") == 0,
	      "each reason has its words");
}

// 4.25 (Nadi, 2026-12-01): up to MaxHolders hold one victim, the third and
// fourth at the body; their bites add up; a holder counts double in the crowd.
void TestManyHolders() {
	std::printf("Many hold at once (4.25)\n");
	GrabSettings s;
	Check(s.maxHolders == 4 && s.people, "MaxHolders 4 and People on by default (Nadi, 2026-12-01)");
	s.chancePercent = 100;
	GrabState g;
	Arm arm = Arm::None;
	walkers::TryGrab(g, s, 0xFF002001, Arm::Right, 0, &arm);
	walkers::TryGrab(g, s, 0xFF002002, Arm::Right, 0, &arm);
	Check(walkers::TryGrab(g, s, 0xFF002003, Arm::Left, 0, &arm) == GrabRefusal::None && arm == Arm::Body &&
	          g.count == 3,
	      "a third: both arms held, it takes the body");
	Check(walkers::TryGrab(g, s, 0xFF002004, Arm::Right, 0, &arm) == GrabRefusal::None && arm == Arm::Body &&
	          g.count == 4,
	      "a fourth: the body too");
	Check(walkers::TryGrab(g, s, 0xFF002005, Arm::Right, 0, &arm) == GrabRefusal::Full && g.count == 4,
	      "a fifth: four hold, no room (MaxHolders 4)");
	Check(walkers::HolderOn(g, Arm::Body) == 0xFF002003, "the body's first holder is known by its arm");
	walkers::ReleaseHolder(g, 0xFF002001);
	Check(walkers::TryGrab(g, s, 0xFF002006, Arm::Left, 0, &arm) == GrabRefusal::None && arm == Arm::Right,
	      "the right arm let go while the body is held: the next takes the free arm first");
	GrabSettings one = s;
	one.maxHolders = 1;
	GrabState solo;
	walkers::TryGrab(solo, one, 0xFF002007, Arm::Left, 0, &arm);
	Check(walkers::TryGrab(solo, one, 0xFF002008, Arm::Right, 0, &arm) == GrabRefusal::Full,
	      "MaxHolders 1: one holder, no second");
	GrabSettings odd = s;
	odd.maxHolders = 0;
	Check(walkers::MaxHoldersOf(odd) == 1, "MaxHolders 0: held as 1");
	odd.maxHolders = 9;
	Check(walkers::MaxHoldersOf(odd) == walkers::kGrabMostHolders && walkers::kGrabMostHolders == 4,
	      "MaxHolders 9: held as 4, the most the plugin keeps");

	std::printf("Their bites add up\n");
	GrabState four;
	for (UInt32 i = 0; i < 4; ++i) {
		walkers::TryGrab(four, s, 0xFF002010 + i, Arm::Right, 0, &arm);
	}
	HolderView views[4] = {Near(), Near(), Near(), Near()};
	GrabEvent ev[8];
	const UInt32 n = walkers::StepGrab(four, s, 4.0f, views, ev, 8);
	Check(n == 3 && ev[2].lethal && four.bites == 3 && four.over,
	      "four holders, 4 s: three bite at once, the third the last (BitesToDie 3) - surrounded is dead");

	std::printf("To an older OBVR: only the arms\n");
	UInt32 words[walkers::kGrabMessageWords];
	const UInt32 bytes = walkers::GrabMessage(four, words, false);
	Check(bytes == 20 && words[0] == 2 && words[2] == 2 && words[4] == 1,
	      "four hold: an OBVR that does not take the torso hears the two arms only (it refuses more than two)");
	const UInt32 all = walkers::GrabMessage(four, words, true);
	Check(all == 36 && words[0] == 4 && words[2] == 2 && words[4] == 1 && words[6] == 3 && words[8] == 3,
	      "an OBVR that takes the torso: all four, the torso's two as arm 3");
	UInt32 bite[walkers::kGrabBiteWords];
	const GrabEvent body{GrabEvent::Bite, 0xFF002012, Arm::Body, LetGo::Dead, false, 1};
	Check(walkers::GrabBiteMessage(body, s, bite) == 16 && bite[0] == 3, "a bite from the body: the arm word 3");

	std::printf("A holder counts double in the crowd\n");
	Check(walkers::StrugglePressesNeeded(s, 1, 100.0f, 100.0f, 1) == 4, "one holder, alone: 4 as before");
	Check(walkers::StrugglePressesNeeded(s, 2, 100.0f, 100.0f, 2) == 8,
	      "two holders: 4 x (1 + 0.5 x 2) = 8, two standing near would be 6");
	Check(walkers::StrugglePressesNeeded(s, 4, 100.0f, 100.0f, 4) == 12, "four holders: the crowd at its most, x3 = 12");
	GrabSettings wide = s;
	wide.struggleCrowdMost = 5.0f;
	Check(walkers::StrugglePressesNeeded(wide, 4, 100.0f, 100.0f, 4) == 16,
	      "CrowdMost 5: four holders 4 x (1 + 0.5 x 6) = 16");
	Check(walkers::ShakeStrokesNeeded(s, 2, 100.0f, 100.0f, 2) == 12, "the shake the same way: 6 x 2 = 12");
	Check(walkers::StrugglePressesNeeded(s, 1, 100.0f, 100.0f, 3) == 12,
	      "three holders, the walkers near not seen: the holders count still, 1 + 2 + 2 = 5 walkers, x3 = 12");

	std::printf("A lunge only onto an arm\n");
	Check(walkers::HasForearm(Arm::Left) && walkers::HasForearm(Arm::Right) && !walkers::HasForearm(Arm::Body) &&
	          !walkers::HasForearm(Arm::None),
	      "OBVR's forearms: left and right; the body has none - it holds where it stands");
}

// 4.25: walkers grab people as they grab the player.
void TestPeople() {
	std::printf("People grabbed (4.25)\n");
	GrabSettings s;
	s.chancePercent = 100;
	Arm arm = Arm::None;
	GrabState g;
	Check(walkers::TryGrab(g, s, 0xFF003001, Arm::Left, 0, &arm, true) == GrabRefusal::None && arm == Arm::Left,
	      "a walker's hit on a person: held as the player is");
	GrabSettings noPeople = s;
	noPeople.people = false;
	GrabState g2;
	Check(walkers::TryGrab(g2, noPeople, 0xFF003002, Arm::Left, 0, &arm, true) == GrabRefusal::Off,
	      "People 0: no person is grabbed");
	Check(walkers::TryGrab(g2, noPeople, 0xFF003002, Arm::Left, 0, &arm) == GrabRefusal::None,
	      "People 0: the player still is");
	GrabSettings noPlayer = s;
	noPlayer.enabled = false;
	GrabState g3;
	Check(walkers::TryGrab(g3, noPlayer, 0xFF003003, Arm::Left, 0, &arm, true) == GrabRefusal::None &&
	          walkers::TryGrab(g3, noPlayer, 0xFF003004, Arm::Left, 0, &arm) == GrabRefusal::Off,
	      "Enabled 0: people still, the player not - two switches");

	std::printf("The victims' table\n");
	walkers::PeopleGrab p;
	walkers::HeldPerson* a = walkers::AddVictim(p, 0xFF004001, false);
	Check(a != nullptr && p.count == 1 && walkers::VictimOf(p, 0xFF004001) == a && walkers::VictimOf(p, 0xFF004002) == nullptr,
	      "a victim added, found by its reference");
	Check(walkers::AddVictim(p, 0xFF004001, false) == a && p.count == 1, "added again: the same entry");
	walkers::TryGrab(a->g, s, 0xFF005001, Arm::Right, 0, &arm, true);
	Check(walkers::VictimHeldBy(p, 0xFF005001) == 0xFF004001 && walkers::VictimHeldBy(p, 0xFF005009) == 0,
	      "whom a walker holds: its victim; one that holds nobody: 0");
	for (UInt32 i = 1; i < walkers::kGrabMostVictims; ++i) {
		walkers::AddVictim(p, 0xFF004001 + i, i == 2);
	}
	Check(p.count == walkers::kGrabMostVictims && walkers::AddVictim(p, 0xFF0040FF, false) == nullptr,
	      "the table full (8): no more victims until one is done");
	Check(walkers::VictimOf(p, 0xFF004003)->essential, "an essential person is noted");
	walkers::RemoveVictim(p, 0xFF004002);
	Check(p.count == walkers::kGrabMostVictims - 1 && walkers::VictimOf(p, 0xFF004002) == nullptr &&
	          walkers::VictimOf(p, 0xFF004003) != nullptr && walkers::VictimHeldBy(p, 0xFF005001) == 0xFF004001,
	      "one removed: the others kept");

	std::printf("A victim done\n");
	walkers::HeldPerson v{};
	v.refId = 0xFF004100;
	Check(walkers::VictimDone(v), "nobody holds, no bite: done at once");
	walkers::TryGrab(v.g, s, 0xFF005100, Arm::Right, 0, &arm, true);
	Check(!walkers::VictimDone(v), "held: not done");
	GrabEvent ev[4];
	HolderView one[1] = {Near()};
	walkers::StepGrab(v.g, s, 4.0f, one, ev, 4);
	walkers::ReleaseHolder(v.g, 0xFF005100);
	Check(!walkers::VictimDone(v), "free, one bite counted: kept while the bites are remembered");
	walkers::StepGrab(v.g, s, 30.0f, nullptr, ev, 4);
	Check(walkers::VictimDone(v), "30 s free: the bites forgotten, done");

	std::printf("A person's bite\n");
	Check(walkers::PersonBiteOutcome(false, false) == walkers::PersonBite::Damage &&
	          walkers::PersonBiteOutcome(false, true) == walkers::PersonBite::Damage,
	      "a bite before the last: damage, essential or not");
	Check(walkers::PersonBiteOutcome(true, false) == walkers::PersonBite::Kill, "the last: it kills, the dead rises");
	Check(walkers::PersonBiteOutcome(true, true) == walkers::PersonBite::LetGo,
	      "the last on an essential person: all let go, the person lives (Nadi, 2026-12-01)");

	std::printf("A blow on a holder\n");
	Check(walkers::BlowOnHolder(true, false) == walkers::Blow::Own, "the victim's own blow: counts toward StruggleHits");
	Check(walkers::BlowOnHolder(false, false) == walkers::Blow::Helper,
	      "anyone else's (a guard, a companion, the player for a person): frees that holder at once");
	Check(walkers::BlowOnHolder(false, true) == walkers::Blow::None,
	      "another walker's swing: nothing - walkers do not help");
	Check(walkers::BlowOnHolder(true, true) == walkers::Blow::Own, "the victim counts even were it a walker");
}

}  // namespace

void TestShockSound() {
	std::printf("The shock sound\n");
	float last = -1.0f;
	Check(walkers::ShockSoundDue(1, 10.0f, last) == 0 && last == 10.0f, "ShockSound 1: the first sound, at once");
	Check(walkers::ShockSoundDue(1, 12.9f, last) == -1 && last == 10.0f, "a second grab within 3 s: none");
	Check(walkers::ShockSoundDue(3, 13.0f, last) == 2 && last == 13.0f, "3 s on: ShockSound 3, the third");
	Check(walkers::ShockSoundDue(2, 20.0f, last) == 1, "ShockSound 2: the second");
	float none = -1.0f;
	Check(walkers::ShockSoundDue(0, 30.0f, none) == -1 && none < 0.0f, "0: none, the clock untouched");
	Check(walkers::ShockSoundDue(4, 30.0f, none) == -1 && none < 0.0f, "past 3: none");
	walkers::GrabSettings s;
	Check(s.shockSound == 1, "the first by default");
}

void TestTraceSwitch() {
	std::printf("The held people's trace\n");
	walkers::GrabSettings s;
	Check(!s.traceHeld, "off by default ([Grab] TraceHeld=0, a diagnostic switch)");
}

int main() {
	TestTraceSwitch();
	TestShockSound();
	TestSide();
	TestGrab();
	TestHold();
	TestBites();
	TestBiteDamage();
	TestLetGo();
	TestOutOfReach();
	TestBitesForgotten();
	TestMessage();
	TestTorsoToObvr();
	TestTestGrab();
	TestStruggle();
	TestNeeded();
	TestShake();
	TestHolderSpot();
	TestTexts();
	TestRefusalNames();
	TestManyHolders();
	TestPeople();
	std::printf("%s (%d failed)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
	return g_failures == 0 ? 0 : 1;
}
