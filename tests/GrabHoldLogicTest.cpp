// The flows of a held person kept in place (docs/walkers-spec.md 4.31): the
// switch's three modes, and when each way acts.

#include "GrabHoldLogic.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	std::printf("  %s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition) {
		++g_failures;
	}
}

using walkers::HoldMode;

}  // namespace

int main() {
	std::printf("The switch\n");
	Check(walkers::HoldModeOf(0) == HoldMode::Loose && walkers::HoldModeOf(1) == HoldMode::Engine &&
	          walkers::HoldModeOf(2) == HoldMode::Picture,
	      "0 as before, 1 in the engine, 2 before the picture");
	Check(walkers::HoldModeOf(3) == HoldMode::Loose && walkers::HoldModeOf(0xFFFFFFFF) == HoldMode::Loose,
	      "anything else: as before");
	std::printf("Mode 1\n");
	Check(walkers::StopsOwnMove(HoldMode::Engine, true), "a held person: its own movement taken away");
	Check(!walkers::StopsOwnMove(HoldMode::Engine, false), "nobody holds it: left alone");
	Check(!walkers::StopsOwnMove(HoldMode::Loose, true) && !walkers::StopsOwnMove(HoldMode::Picture, true),
	      "the other modes: left alone");
	std::printf("Mode 2\n");
	Check(walkers::PinDue(HoldMode::Picture, false, 0.6f, 0.0f), "off its spot: put back");
	Check(walkers::PinDue(HoldMode::Picture, false, 0.4f, 0.4f), "off its spot on both axes: put back");
	Check(!walkers::PinDue(HoldMode::Picture, false, 0.5f, 0.0f) && !walkers::PinDue(HoldMode::Picture, false, 0.0f, 0.0f),
	      "within the slack: left");
	Check(!walkers::PinDue(HoldMode::Picture, true, 50.0f, 0.0f), "knocked down: left to the engine");
	Check(!walkers::PinDue(HoldMode::Engine, false, 50.0f, 0.0f) && !walkers::PinDue(HoldMode::Loose, false, 50.0f, 0.0f),
	      "the other modes: never put back");
	std::printf("%s (%d failed)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
	return g_failures == 0 ? 0 : 1;
}
