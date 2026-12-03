#pragma once

// A walker's hand on what it holds, in the game (docs/walkers-spec.md 4.26):
// GripIkLogic.h's decisions carried out - the hook at the world render's
// call, the two skeletons' bones read and the solved arms written, each
// frame after the animation.

#include "GripIkLogic.h"
#include "Rise.h"

namespace walkers {

// Once a session, at the plugin's load: with `enabled` ([Grab] HandsOn) the
// world render's call (0x0040D658) is turned to the step's thunk - unless
// something there or at the engine's node update does not read as expected,
// then nothing is changed and no hand is laid on.
void ConfigureGripIk(bool enabled, LogFn log);

// Whether hands are laid on this session (the hook stands).
bool GripIkOn();

// Every tick: the holds a hand is laid on, and the tick's seconds (the
// grips ease by them).
void SetGripHolds(const GripHold* holds, UInt32 count, float dt);

// For the hit that grabs: how far the walker's nearer shoulder is from what
// its hand would go to - the victim's shoulder of the arm held (the arm
// comes to meet it, HoldReachUnits) - or, for a torso holder (4.27), how
// far the farther of its two hands has to go - and the place on the ground
// a lunge goes to. `known` false: a bone did not read.
struct GripReach {
	bool known = false;
	float distance = 0.0f;
	float x = 0.0f;
	float y = 0.0f;
};
GripReach GripReachOf(UInt32 walker, UInt32 victim, Arm arm, GripKind kind);

// 4.28: whether `holder`'s hand on `victim` was past its farthest reach at
// the last frame drawn (GripPlan::tooFar). False without hands laid on
// (HandsOn=0, the hook not in) or without such a grip.
bool GripOutOfReach(UInt32 holder, UInt32 victim);

// A load or a new game: no grips.
void ResetGripIk();

}  // namespace walkers
