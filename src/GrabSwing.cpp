#include "GrabSwing.h"

#include "Engine.h"
#include "GrabLogic.h"

#include <cmath>

namespace walkers {

namespace {

using namespace engine;

constexpr UInt32 kRefPositionOffset = 0x2C;  // TESObjectREFR posX, posY, posZ
constexpr UInt32 kTextStart = 0x00401000;
constexpr UInt32 kTextEnd = 0x00A27C39;
// The actor's Animation from its virtual at +0x164 (Grab.cpp's PlayIdle, the
// engine's StopAttack the same). In it (tes4decomp Animation.h; the offsets
// read again in the shipped Animation::ClearGroup 0x00470FC0): the group per
// section at +0x3C (UInt16 each, 0xFF none), the special idle playing at
// +0xCC (an AnimIdle: its flags at +0x00, 2 playing; its idle form at +0x24).
constexpr UInt32 kActorVtableAnimation = 0x164;
constexpr UInt32 kAnimationGroupsOffset = 0x3C;
constexpr UInt32 kAnimationIdleOffset = 0xCC;
constexpr UInt32 kAnimIdleFormOffset = 0x24;
// Animation::ClearGroup (thiscall: the section, the ease-out in seconds) and
// the sections a swing plays in, as StopAttack clears them: 3 the right arm
// (every attack group, tes4decomp TESAnimGroup.cpp), 1 the left arm.
constexpr UInt32 kClearGroup = 0x00470FC0;
constexpr SInt32 kSectionRightArm = 3;
constexpr SInt32 kSectionLeftArm = 1;
// HighProcess::sAnimAction (SInt16) and BaseProcess::SetAnimAction, virtual
// slot 0xB6 (+0x2D8; thiscall: the action, the sequence), as StopAttack calls
// it with -1 and none.
constexpr UInt32 kProcessAnimActionOffset = 0x1F4;
constexpr UInt32 kProcessVtableSetAnimAction = 0x2D8;
constexpr SInt32 kActionNone = -1;

bool InText(UInt32 fn) { return fn >= kTextStart && fn < kTextEnd; }

UInt32 AnimationOf(UInt32 actor) {
	if (!LooksLikeObject(actor) || !LooksLikeObject(Read(actor))) {
		return 0;
	}
	const UInt32 fn = Read(Read(actor) + kActorVtableAnimation);
	if (!InText(fn)) {
		return 0;
	}
	using AnimationFn = UInt32(__fastcall*)(void* self, void* edx);
	const UInt32 animation = reinterpret_cast<AnimationFn>(fn)(reinterpret_cast<void*>(actor), nullptr);
	return LooksLikeObject(animation) ? animation : 0;
}

SInt32 ActionOf(UInt32 process) {
	return process != 0 ? *reinterpret_cast<const SInt16*>(process + kProcessAnimActionOffset) : -2;
}

HolderLook LookOf(UInt32 actor, UInt32 process) {
	HolderLook look;
	look.action = ActionOf(process);
	const UInt32 animation = AnimationOf(actor);
	if (animation == 0) {
		return look;
	}
	look.rightArmGroup = *reinterpret_cast<const UInt16*>(animation + kAnimationGroupsOffset + kSectionRightArm * 2);
	const UInt32 idle = Read(animation + kAnimationIdleOffset);
	if (LooksLikeObject(idle)) {
		look.idle = FormIdOf(Read(idle + kAnimIdleFormOffset));
		look.idleState = Read(idle);
	}
	return look;
}

// Where each holder stood at its last trace tick, and how it looked.
struct HolderSpot {
	UInt32 refId = 0;
	UInt32 frame = 0;
	float x = 0.0f;
	float y = 0.0f;
	float since = 0.0f;
	HolderLook look;
};
HolderSpot g_spots[kGrabMostHolders * kGrabMostVictims];
UInt32 g_lines = 6000;

}  // namespace

SInt32 CutSwing(UInt32 walker, UInt32 process) {
	const SInt32 action = ActionOf(process);
	if (!IsSwing(action)) {
		return action;
	}
	const UInt32 animation = AnimationOf(walker);
	const UInt32 setAction = LooksLikeObject(Read(process)) ? Read(Read(process) + kProcessVtableSetAnimAction) : 0;
	if (animation == 0 || !InText(setAction)) {
		return -2;
	}
	using ClearFn = void(__fastcall*)(void* self, void* edx, SInt32 section, float easeOut);
	reinterpret_cast<ClearFn>(kClearGroup)(reinterpret_cast<void*>(animation), nullptr, kSectionRightArm,
	                                       kSwingEaseOutSeconds);
	reinterpret_cast<ClearFn>(kClearGroup)(reinterpret_cast<void*>(animation), nullptr, kSectionLeftArm,
	                                       kSwingEaseOutSeconds);
	using SetActionFn = void(__fastcall*)(void* self, void* edx, SInt32 action, void* sequence);
	reinterpret_cast<SetActionFn>(setAction)(reinterpret_cast<void*>(process), nullptr, kActionNone, nullptr);
	return action;
}

void TraceHolder(UInt32 holder, UInt32 process, UInt32 victimId, UInt32 holdIdle, float clock, UInt32 frame,
                 LogFn log) {
	if (!LooksLikeObject(holder) || log == nullptr) {
		return;
	}
	const UInt32 refId = FormIdOf(holder);
	HolderSpot* spot = nullptr;
	HolderSpot* unused = nullptr;
	for (HolderSpot& s : g_spots) {
		if (s.refId == refId) {
			spot = &s;
			break;
		}
		if (unused == nullptr && (s.refId == 0 || s.frame + 1 < frame)) {
			unused = &s;
		}
	}
	const bool fresh = spot == nullptr || spot->frame + 1 != frame;
	if (spot == nullptr) {
		if (unused == nullptr) {
			return;
		}
		spot = unused;
		spot->refId = refId;
	}
	const float x = FloatAt(holder + kRefPositionOffset);
	const float y = FloatAt(holder + kRefPositionOffset + 4);
	const float dx = fresh ? 0.0f : x - spot->x;
	const float dy = fresh ? 0.0f : y - spot->y;
	const float moved = std::sqrt(dx * dx + dy * dy);
	const HolderLook look = LookOf(holder, process);
	const bool due = HolderTraceDue(fresh, moved, look, spot->look);
	if (fresh) {
		spot->since = clock;
	}
	spot->x = x;
	spot->y = y;
	spot->frame = frame;
	spot->look = look;
	if (!due || g_lines == 0) {
		return;
	}
	--g_lines;
	log("Grab trace: t %.3f holder %08X of %08X, held %.2f s, at %.1f %.1f %s %.1f; action %d, right arm group %04X, "
	    "idle %08X%s state %u",
	    clock, refId, victimId, clock - spot->since, x, y, fresh ? "first seen, moved" : "moved", moved, look.action,
	    look.rightArmGroup, look.idle, look.idle != 0 && look.idle == holdIdle ? " (the hold)" : "", look.idleState);
}

}  // namespace walkers
