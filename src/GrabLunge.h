#pragma once

// A holder's lunge onto what it grabs, by a point on the ground
// (docs/walkers-spec.md 4.26): the people's holders and the player's where
// Walkers lays the hand on itself. The VR player's forearm lunges stay
// Grab.cpp's own - they follow OBVR's stream of the forearms.

#include "Types.h"

namespace walkers {

// The walker moves `by` units towards the point over `seconds`, at height
// `z`, turned to the point. False: no lunge (GripIkLogic.h LungeSpot), or no
// room for one more.
bool BeginHolderLunge(UInt32 walker, float pointX, float pointY, float by, float seconds, float z);

// Every tick: each lunge a step on; one whose walker no longer holds ends.
void StepHolderLunges(float dt, bool (*holds)(UInt32 refId));

// Whether the walker's lunge is under way (the people's trace).
bool HolderLunging(UInt32 refId);

void ResetHolderLunges();

}  // namespace walkers
