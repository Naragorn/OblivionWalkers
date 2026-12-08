#pragma once

// A walker's swing cut where its hit took hold (docs/walkers-spec.md 4.30;
// Nadi, 2026-12-07: "wenn er trifft und der würfel passt dann lassen wir am
// ende wenn der hit kam die anim stoppen und der grab ist an"), and the
// holders' trace of [Grab] TraceHeld. The decisions: GrabSwingLogic.h.

#include "GrabSwingLogic.h"
#include "Rise.h"

namespace walkers {

// The walker's swing, if one plays, eased out where it stands - the engine's
// Actor::StopAttack with an ease (its arms' sections cleared, its process's
// action set to none) - so the hold takes over from the hit. `process` is
// the walker's high process (0: nothing done). Returns the action it found:
// a swing (2..5) was cut, anything else left alone, -2 none read.
SInt32 CutSwing(UInt32 walker, UInt32 process);

// [Grab] TraceHeld: one holder's tick - where it stands, its action, its
// right arm's group and its special idle - logged when HolderTraceDue says
// so. `holdIdle` is the form of the hold's idle for it (0 unknown), so the
// line can say "the hold".
void TraceHolder(UInt32 holder, UInt32 process, UInt32 victimId, UInt32 holdIdle, float clock, UInt32 frame,
                 LogFn log);

}  // namespace walkers
