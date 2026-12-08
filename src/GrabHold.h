#pragma once

// A held person kept where it was grabbed, in the game (docs/walkers-spec.md
// 4.31; Nadi, 2026-12-08: "bau mal beide mit schalter damit ich ingame
// umschalten und beide testen kann"). [Grab] HoldMode picks the way, read
// live: GrabHoldLogic.h.

#include "GrabHoldLogic.h"
#include "GrabLogic.h"
#include "Rise.h"

namespace walkers {

// Once a session: the live settings, an actor's high process (0 none), the log.
void ConfigureHold(const GrabSettings* settings, UInt32 (*highProcess)(UInt32 actor), LogFn log);

// The tick, around the people's step: begin, then each person someone holds
// (its reference, where it stands). The engine's two places are taken at the
// first held person.
void HoldBeginTick();
void HoldTick(UInt32 refId, UInt32 actor);

// Mode 2: right before the world is drawn (GripIk.cpp's step), each held
// person off its spot is put back.
void PinHeldForPicture();

void ResetHold();

}  // namespace walkers
