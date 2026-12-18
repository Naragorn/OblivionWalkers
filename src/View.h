#pragma once

// Where the player looks, read in the game (docs/walkers-spec.md,
// Performance 5 and 4.27): the camera's forward, flat on the ground. The
// camera and not the body's heading - in VR the head turns freely over a
// standing body, up to 180 degrees off it (the OBVR session, read in its
// code, 2026-12-18).

#include "Types.h"

namespace walkers {

// The view's forward flat on the ground, any length: the world camera's, or
// the body's heading when the camera cannot be read or looks straight up
// or down (`fromCamera` false). False without a player.
bool ViewForward(float& fx, float& fy, bool& fromCamera);

}  // namespace walkers
