// Every flow of a walker's swing cut where its hit took hold, and of the
// holders' trace (docs/walkers-spec.md 4.30): which of the engine's actions
// is a swing to cut, and when a holder's tick is worth a trace line.

#include "GrabSwingLogic.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	std::printf("  %s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition) {
		++g_failures;
	}
}

using walkers::HolderLook;

void TestSwing() {
	std::printf("Which action is a swing to cut\n");
	Check(walkers::IsSwing(2), "2, the attack: cut");
	Check(walkers::IsSwing(3), "3, its follow-through: cut");
	Check(walkers::IsSwing(4) && walkers::IsSwing(5), "4 and 5, a bow drawn and its arrow: cut, as the engine's StopAttack");
	Check(!walkers::IsSwing(-1), "-1, nothing going on: nothing to cut");
	Check(!walkers::IsSwing(0) && !walkers::IsSwing(1), "0 and 1, a weapon taken or put away: left alone");
	Check(!walkers::IsSwing(6), "6, a block: left alone");
	Check(!walkers::IsSwing(7) && !walkers::IsSwing(8), "7 and 8, a recoil or a stagger: left alone");
	Check(!walkers::IsSwing(9) && !walkers::IsSwing(12), "9 to 12, a dodge or an idle: left alone");
	Check(!walkers::IsSwing(-2), "-2, no process read: nothing to cut");
	Check(walkers::kSwingEaseOutSeconds > 0.0f && walkers::kSwingEaseOutSeconds < 0.5f,
	      "the swing eases out, quicker than half a second");
}

HolderLook Look(SInt32 action, UInt32 group, UInt32 idle, UInt32 idleState) {
	HolderLook l;
	l.action = action;
	l.rightArmGroup = group;
	l.idle = idle;
	l.idleState = idleState;
	return l;
}

void TestTraceDue() {
	std::printf("When a holder's tick gets a trace line\n");
	const HolderLook swinging = Look(3, 0x2A, 0, 0);
	Check(walkers::HolderTraceDue(true, 0.0f, swinging, swinging), "seen first: a line");
	Check(!walkers::HolderTraceDue(false, 0.0f, swinging, swinging), "the same look, standing still: no line");
	Check(!walkers::HolderTraceDue(false, 0.49f, swinging, swinging), "moved under half a unit: no line");
	Check(walkers::HolderTraceDue(false, 0.5f, swinging, swinging), "moved half a unit: a line");
	Check(walkers::HolderTraceDue(false, 0.0f, Look(-1, 0x2A, 0, 0), swinging), "its action changed: a line");
	Check(walkers::HolderTraceDue(false, 0.0f, Look(3, 0xFF, 0, 0), swinging), "its arms' group changed: a line");
	Check(walkers::HolderTraceDue(false, 0.0f, Look(3, 0x2A, 0x94D, 0), swinging), "another idle: a line");
	Check(walkers::HolderTraceDue(false, 0.0f, Look(3, 0x2A, 0, 2), swinging), "the idle's state changed: a line");
	Check(walkers::SameLook(swinging, Look(3, 0x2A, 0, 0)) && !walkers::SameLook(swinging, Look(2, 0x2A, 0, 0)),
	      "the same look is every part the same");
}

}  // namespace

int main() {
	TestSwing();
	TestTraceDue();
	std::printf("%s (%d failed)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
	return g_failures == 0 ? 0 : 1;
}
