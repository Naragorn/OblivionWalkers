#pragma once

// A held person kept where it was grabbed (docs/walkers-spec.md 4.31): the
// two ways and the switch between them, engine-free. The engine side is
// GrabHold.cpp.

#include "Types.h"

namespace walkers {

// [Grab] HoldMode: 0 as before 4.31 (the tick's cleared step flags only - a
// person drifts); 1 the person's own movement taken away inside the engine
// (its step flags cleared before its animation is picked, its step zeroed
// where the actor moves); 2 the person put back on its spot right before the
// picture is drawn. Anything else reads as 0.
enum class HoldMode : UInt32 { Loose = 0, Engine = 1, Picture = 2 };

inline HoldMode HoldModeOf(UInt32 value) {
	return value == 1 ? HoldMode::Engine : (value == 2 ? HoldMode::Picture : HoldMode::Loose);
}

// Mode 1 acts on an actor only while it is held.
inline bool StopsOwnMove(HoldMode mode, bool held) { return mode == HoldMode::Engine && held; }

// Mode 2 puts a held person back once it is this far off its spot; one
// knocked down is left to the engine (its body lies where it fell).
inline constexpr float kPinSlackUnits = 0.5f;

inline bool PinDue(HoldMode mode, bool knocked, float dx, float dy) {
	return mode == HoldMode::Picture && !knocked && dx * dx + dy * dy > kPinSlackUnits * kPinSlackUnits;
}

}  // namespace walkers
