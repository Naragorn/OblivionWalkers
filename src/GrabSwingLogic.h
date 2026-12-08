#pragma once

// A walker's swing cut where its hit took hold, and the holders' trace
// (docs/walkers-spec.md 4.30): the decisions, engine-free. The engine side is
// GrabSwing.cpp.

#include "Types.h"

namespace walkers {

// The actions the engine's own Actor::StopAttack (0x005F8460, read in
// tes4decomp and the shipped bytes 2026-12-07) cuts: HighProcess::sAnimAction
// 2 the attack, 3 its follow-through, 4 a bow drawn, 5 its arrow. -2 is the
// trace's "no process read".
inline bool IsSwing(SInt32 action) { return action >= 2 && action <= 5; }

// The swing's arms eased out over this as the hold comes in, where the
// engine's StopAttack cuts them at once (an ease of 0: the arms would jump
// to the stance for a frame). Not measured as the right amount; the films
// of 4.30 show it.
inline constexpr float kSwingEaseOutSeconds = 0.2f;

// What a holder's tick shows of its animation in the trace: its process's
// action, the group playing in its right arm's section (where a creature's
// attack plays; 0xFF none), the special idle playing (its form id, 0 none)
// and that idle's state (AnimIdle's flags: 2 playing).
struct HolderLook {
	SInt32 action = -2;
	UInt32 rightArmGroup = 0xFF;
	UInt32 idle = 0;
	UInt32 idleState = 0;
};

inline bool SameLook(const HolderLook& a, const HolderLook& b) {
	return a.action == b.action && a.rightArmGroup == b.rightArmGroup && a.idle == b.idle && a.idleState == b.idleState;
}

// A holder's tick is worth a line when it is seen first, when it moved half
// a unit or more since the tick before, or when its look changed.
inline bool HolderTraceDue(bool fresh, float moved, const HolderLook& now, const HolderLook& last) {
	return fresh || moved >= 0.5f || !SameLook(now, last);
}

}  // namespace walkers
