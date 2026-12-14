#pragma once

// A crowd tells the game its scene is complex, in the game (CrowdLogic.h;
// docs/walkers-spec.md, Performance).

#include "CrowdLogic.h"
#include "Rise.h"

namespace walkers {

void ConfigureCrowd(const CrowdSettings* settings, LogFn log);

// Once a frame, from the plugin's tick (before the game's frame): the look
// at the process manager's count; the hook and the places put in at the
// first crowd.
void StepCrowdInGame(float dt);

// The cuts' switches changed (LINK): the places written anew.
void ApplyCrowdCuts();

// A load or a new game: nothing said until the next look.
void ResetCrowd();

}  // namespace walkers
