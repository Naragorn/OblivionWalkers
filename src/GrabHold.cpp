#include "GrabHold.h"

#include "Engine.h"

#include <windows.h>

#include <cmath>
#include <cstring>

namespace walkers {

namespace {

using namespace engine;

constexpr UInt32 kRefPositionOffset = 0x2C;       // TESObjectREFR posX, posY, posZ
constexpr UInt32 kMovementFlagsOffset = 0x1FC;    // HighProcess::sMoveMode
constexpr UInt32 kProcessKnockStateOffset = 0x11C;  // MiddleHighProcess knock state (signed byte, 0 standing)
// Mode 1's two places in Oblivion 1.2.416 (read 2026-12-07/08 in tes4decomp
// and in Steam's Oblivion.exe):
// - Character's vtable (0x00A6FC9C) slot 0x6D at 0x00A6FE50 holds
//   Actor::Move 0x005EFAE0 (thiscall: seconds, NiPoint3& step, move flags;
//   ret 0Ch) - the one call a frame that hands an actor's own step (its
//   animation's root motion, HighProcess::Move 0x0063C730) to its character
//   controller. OBVR wraps the player's slot (0x00A73BC0), not this one.
// - HighProcess::Update's (0x0063A210) last call of Actor::PickAnimations,
//     0063AD74  E8 37 1D FC FF   call 005FCAB0      (ecx the actor)
//   after the actor's AI, combat controller included, has written its step
//   flags, and before its movement group is picked from them.
constexpr UInt32 kCharacterMoveSlot = 0x00A6FE50;
constexpr UInt32 kActorMove = 0x005EFAE0;
constexpr UInt32 kPickAnimationsCall = 0x0063AD74;
constexpr UInt32 kPickAnimations = 0x005FCAB0;
constexpr UInt32 kThunkBytes = 16;

const GrabSettings* g_settings = nullptr;
UInt32 (*g_highProcess)(UInt32 actor) = nullptr;
LogFn g_log = nullptr;
bool g_tried = false;
UInt32 g_originalMove = 0;

// The people held this tick, each with the spot the hold took it on, and
// what the mode did to it since.
struct Anchor {
	UInt32 refId = 0;
	UInt32 frame = 0;
	float x = 0.0f;
	float y = 0.0f;
	float farthest = 0.0f;
	UInt32 moves = 0;
	UInt32 picks = 0;
	UInt32 pins = 0;
	UInt32 mode = 0;
	UInt32 ticks = 0;
	float inMove = 0.0f;  // units it was pushed inside the engine's Move, its own step zeroed - taken back
};
Anchor g_anchors[kGrabMostVictims];
UInt32 g_frame = 0;
UInt32 g_live = 0;  // anchors of this tick: nothing is looked up while nobody is held
UInt32 g_lines = 400;

HoldMode Mode() { return g_settings != nullptr ? HoldModeOf(g_settings->holdMode) : HoldMode::Loose; }

Anchor* LiveAnchor(UInt32 refId) {
	for (Anchor& a : g_anchors) {
		if (a.refId == refId && a.frame == g_frame) {
			return &a;
		}
	}
	return nullptr;
}

// Actor::Move for a Character: a held one's own step taken away, the rest
// (gravity, collision, the controller's push) left to the engine.
using MoveFn = UInt32(__fastcall*)(void* self, void* edx, float seconds, float* step, UInt32 flags);
UInt32 __fastcall MoveStub(void* self, void* edx, float seconds, float* step, UInt32 flags) {
	if (g_live != 0 && step != nullptr && Mode() == HoldMode::Engine) {
		const UInt32 actor = reinterpret_cast<UInt32>(self);
		Anchor* const a = LiveAnchor(FormIdOf(actor));
		const UInt32 process = a != nullptr && g_highProcess != nullptr ? g_highProcess(actor) : 0;
		// One knocked down is the engine's: its body lies where it falls.
		if (process != 0 && *reinterpret_cast<const signed char*>(process + kProcessKnockStateOffset) == 0) {
			step[0] = 0.0f;
			step[1] = 0.0f;
			flags = (flags & 0xFFFF0000u) | HeldPlayerFlags(static_cast<UInt16>(flags), PlayerHold::Rooted);
			++a->moves;
			const UInt32 result = reinterpret_cast<MoveFn>(g_originalMove)(self, edx, seconds, step, flags);
			// The controller still gives way to whoever presses against it
			// (measured 2026-12-08: 25 to 197 units a hold with the step
			// zeroed); that is taken back here, inside the actor's own
			// update, before its 3D is placed for the frame.
			const float dx = FloatAt(actor + kRefPositionOffset) - a->x;
			const float dy = FloatAt(actor + kRefPositionOffset + 4) - a->y;
			if (dx * dx + dy * dy > kPinSlackUnits * kPinSlackUnits) {
				a->inMove += std::sqrt(dx * dx + dy * dy);
				DirectSetPos(actor, a->x, a->y, FloatAt(actor + kRefPositionOffset + 8));
			}
			return result;
		}
	}
	return reinterpret_cast<MoveFn>(g_originalMove)(self, edx, seconds, step, flags);
}

// Before a high actor's animations are picked: a held one asks for no step.
void __cdecl BeforeAnimPick(UInt32 actor) {
	if (g_live == 0 || Mode() != HoldMode::Engine || !LooksLikeObject(actor)) {
		return;
	}
	Anchor* const a = LiveAnchor(FormIdOf(actor));
	const UInt32 process = a != nullptr && g_highProcess != nullptr ? g_highProcess(actor) : 0;
	if (process == 0) {
		return;
	}
	UInt16* const flags = reinterpret_cast<UInt16*>(process + kMovementFlagsOffset);
	const UInt16 rooted = HeldPlayerFlags(*flags, PlayerHold::Rooted);
	if (rooted != *flags) {
		*flags = rooted;
		++a->picks;
	}
}

// pushad; push ecx; call BeforeAnimPick; add esp, 4; popad; jmp PickAnimations
void WriteThunk(UInt8* thunk, UInt32 target) {
	const UInt32 at = reinterpret_cast<UInt32>(thunk);
	const UInt8 code[kThunkBytes] = {0x60, 0x51, 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x04, 0x61, 0xE9, 0, 0, 0, 0};
	std::memcpy(thunk, code, kThunkBytes);
	const UInt32 callRel = reinterpret_cast<UInt32>(&BeforeAnimPick) - (at + 2 + 5);
	const UInt32 jumpRel = target - (at + 11 + 5);
	std::memcpy(thunk + 3, &callRel, 4);
	std::memcpy(thunk + 12, &jumpRel, 4);
}

// Each place is taken only if it still reads as the engine's own; another
// plugin's write there is left alone and named in the log.
void Install() {
	g_tried = true;
	DWORD old = 0;
	auto* const slot = reinterpret_cast<UInt32*>(kCharacterMoveSlot);
	if (*slot != kActorMove) {
		g_log("Hold: Character's Move slot %08X holds %08X, not the engine's %08X - left alone, mode 1 does not stop a step",
		      kCharacterMoveSlot, *slot, kActorMove);
	} else if (VirtualProtect(slot, 4, PAGE_EXECUTE_READWRITE, &old)) {
		g_originalMove = *slot;
		*slot = reinterpret_cast<UInt32>(&MoveStub);
		VirtualProtect(slot, 4, old, &old);
		g_log("Hold: Character's Move (vtable slot %08X, %08X) passes the hold first", kCharacterMoveSlot, g_originalMove);
	} else {
		g_log("Hold: Character's Move slot could not be written - mode 1 does not stop a step");
	}
	auto* const site = reinterpret_cast<UInt8*>(kPickAnimationsCall);
	UInt32 rel = 0;
	std::memcpy(&rel, site + 1, 4);
	const UInt32 target = kPickAnimationsCall + 5 + rel;
	if (site[0] != 0xE8 || target != kPickAnimations) {
		g_log("Hold: the animation pick's call at %08X reads %02X %02X %02X %02X %02X, not the engine's call of %08X - "
		      "left alone, mode 1 does not clear the step flags there",
		      kPickAnimationsCall, site[0], site[1], site[2], site[3], site[4], kPickAnimations);
		return;
	}
	auto* const thunk =
	    static_cast<UInt8*>(VirtualAlloc(nullptr, kThunkBytes, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	if (thunk == nullptr || !VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old)) {
		g_log("Hold: the animation pick's call could not be written - mode 1 does not clear the step flags there");
		return;
	}
	WriteThunk(thunk, target);
	const UInt32 thunkRel = reinterpret_cast<UInt32>(thunk) - (kPickAnimationsCall + 5);
	std::memcpy(site + 1, &thunkRel, 4);
	VirtualProtect(site + 1, 4, old, &old);
	FlushInstructionCache(GetCurrentProcess(), site, 5);
	FlushInstructionCache(GetCurrentProcess(), thunk, kThunkBytes);
	g_log("Hold: the animation pick's call at %08X passes the hold at %08X first", kPickAnimationsCall,
	      reinterpret_cast<UInt32>(thunk));
}

void LogEnd(const Anchor& a) {
	if (g_log == nullptr || g_lines == 0) {
		return;
	}
	--g_lines;
	g_log("Hold: %08X let go after %u ticks, taken in mode %u - farthest %.1f units from where it was taken; steps "
	      "zeroed %u (pushed %.1f units inside the engine's Move, taken back), step flags cleared %u, put back %u",
	      a.refId, a.ticks, a.mode, a.farthest, a.moves, a.inMove, a.picks, a.pins);
}

}  // namespace

void ConfigureHold(const GrabSettings* settings, UInt32 (*highProcess)(UInt32 actor), LogFn log) {
	g_settings = settings;
	g_highProcess = highProcess;
	g_log = log;
}

void HoldBeginTick() {
	++g_frame;
	g_live = 0;
	// A person not held for a whole tick: its hold has ended.
	for (Anchor& a : g_anchors) {
		if (a.refId != 0 && a.frame + 1 < g_frame) {
			LogEnd(a);
			a = Anchor{};
		}
	}
}

void HoldTick(UInt32 refId, UInt32 actor) {
	if (g_settings == nullptr || g_log == nullptr || refId == 0 || !LooksLikeObject(actor)) {
		return;
	}
	if (!g_tried) {
		Install();
	}
	Anchor* anchor = nullptr;
	Anchor* unused = nullptr;
	for (Anchor& a : g_anchors) {
		if (a.refId == refId) {
			anchor = &a;
			break;
		}
		if (unused == nullptr && a.refId == 0) {
			unused = &a;
		}
	}
	const float x = FloatAt(actor + kRefPositionOffset);
	const float y = FloatAt(actor + kRefPositionOffset + 4);
	if (anchor == nullptr) {
		anchor = unused;
		if (anchor == nullptr) {
			return;
		}
		*anchor = Anchor{};
		anchor->refId = refId;
		anchor->x = x;
		anchor->y = y;
		anchor->mode = g_settings->holdMode;
		if (g_lines > 0) {
			--g_lines;
			g_log("Hold: %08X taken at %.0f %.0f - [Grab] HoldMode=%u", refId, x, y, g_settings->holdMode);
		}
	}
	anchor->frame = g_frame;
	++anchor->ticks;
	++g_live;
	const float off = std::sqrt((x - anchor->x) * (x - anchor->x) + (y - anchor->y) * (y - anchor->y));
	if (off > anchor->farthest) {
		anchor->farthest = off;
	}
}

void PinHeldForPicture() {
	if (g_live == 0 || Mode() != HoldMode::Picture) {
		return;
	}
	for (Anchor& a : g_anchors) {
		if (a.refId == 0 || a.frame != g_frame) {
			continue;
		}
		const UInt32 actor = LookupForm(a.refId);
		if (!LooksLikeObject(actor)) {
			continue;
		}
		const UInt32 process = g_highProcess != nullptr ? g_highProcess(actor) : 0;
		const bool knocked = process == 0 || *reinterpret_cast<const signed char*>(process + kProcessKnockStateOffset) != 0;
		const float dx = FloatAt(actor + kRefPositionOffset) - a.x;
		const float dy = FloatAt(actor + kRefPositionOffset + 4) - a.y;
		if (PinDue(HoldMode::Picture, knocked, dx, dy)) {
			DirectSetPos(actor, a.x, a.y, FloatAt(actor + kRefPositionOffset + 8));
			++a.pins;
		}
	}
}

void ResetHold() {
	for (Anchor& a : g_anchors) {
		a = Anchor{};
	}
	g_live = 0;
}

}  // namespace walkers
