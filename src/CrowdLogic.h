#pragma once

// A crowd tells the game its scene is complex, process-free
// (docs/walkers-spec.md, Performance; Nadi, 2026-12-14: better frame rates
// with Walkers and OBNG together). Oblivion has a switch of its own for a
// battle: the script command SetSceneIsComplex (0x0050E9D0) sets the byte
// 0x00B333B8 (Main::bSceneIsComplex) and the avoid boxes' byte 0x00BA7A04;
// the frame 0x0040D800 clears both at 0x0040DBB9..0x0040DBCB before the
// scripts run, so a script says it every frame. 41 places of the EXE read
// the byte and do less while it is set (kCrowdSites and two debug texts, read 2026-12-14 in the
// shipped bytes, named from tes4decomp): no dispositions and no spectator
// events in an actor's detection, fewer combat checks - and things the
// player sees and hears: no actor shadows, nearer fade distances, no water
// reflection, sounds from half as far, no blood between others, animations
// without a blend, the fallen taken out of the world after seconds, a
// physics step fewer a frame, the character controllers' quick simulation.
//
// The plugin says it for the game from ComplexFrom actors in high process,
// and each kind of cut has a switch: the places of a cut that is off are
// made to read a byte of the plugin's that is never set, so they never see
// a complex scene - a script's own SetSceneIsComplex included.

#include "Types.h"

namespace walkers {

// The kinds of cut. The last three have no switch and are never made: a
// walker that is down gets up again, and the game's quick removal of the
// dead would take it for good (Bodies); with two physics steps a frame at
// most the world runs slow under 30 frames a second, where a horde's frame
// is (Steps; the game's three hold down to 20); and with the character
// controllers' quick simulation a horde stands in one heap, which costs
// more than every other cut saves (Physics; measured 2026-12-14: 200
// walkers 112 ms a frame with it alone against 34 to 58 without, the heap's
// capsule contacts and the lights' geometry lists, docs/walkers-spec.md).
enum class CrowdCut : UInt8 {
	Ai,         // detection without dispositions, no spectator events, the boot weight
	Combat,     // the movement restrictions' checks in combat
	Sounds,     // steps, hits, deaths and shouts from half as far, ambient sounds from a quarter
	Animation,  // a new animation group without a blend
	Faces,      // people's faces move from a quarter as far
	Shadows,    // no actor shadows
	Distances,  // the "Complex" fade distances
	Water,      // no water reflection of the world
	Effects,    // no blood between others, no hit effects, no casting art's light
	FarActors,  // the far process lists are not updated
	Physics,    // the character controllers' one step, the projectiles' quick simulation
	Bodies,     // the fallen taken out after seconds
	Steps,      // two physics steps a frame at most, not three
	Count
};

inline constexpr UInt32 kCrowdCuts = static_cast<UInt32>(CrowdCut::Count);
// The cuts with a switch: all before Physics.
inline constexpr UInt32 kCrowdSwitches = static_cast<UInt32>(CrowdCut::Physics);

// [Crowd] in OblivionWalkers.ini. Off by default: measured 2026-12-14
// (docs/walkers-spec.md), no cut alone moves a horde's frame beyond the
// runs' spread, and all the seen and heard ones together save about a
// millisecond of drawing - enough only where a frame stands at the edge of
// its beat (50 walkers at 90 Hz). With the scene called complex every cut
// with a switch is made unless switched off; the avoid boxes stay on (never
// measured: both runs with them off alone ended early).
struct CrowdSettings {
	bool enabled = false;      // ComplexScene
	UInt32 from = 40;          // ComplexFrom: this many actors in high process
	bool noAvoidance = false;  // Avoidance: the avoid boxes off, as the script command has it
	// Ai, Combat, Sounds, Animation, Faces, Shadows, Distances, Water, Effects, FarActors
	bool cut[kCrowdSwitches] = {true, true, true, true, true, true, true, true, true, true};
};

// A cut is made when it has a switch and the switch is on.
inline bool CrowdCutOn(const CrowdSettings& s, CrowdCut cut) {
	return static_cast<UInt32>(cut) < kCrowdSwitches && s.cut[static_cast<UInt32>(cut)];
}

inline const char* CrowdCutName(CrowdCut cut) {
	static const char* const kNames[kCrowdCuts] = {"Ai",        "Combat",    "Sounds",  "Animation", "Faces",
	                                               "Shadows",   "Distances", "Water",   "Effects",   "FarActors",
	                                               "Physics",   "Bodies",    "Steps"};
	return cut < CrowdCut::Count ? kNames[static_cast<UInt32>(cut)] : "";
}

// A place that reads the byte: where its four address bytes stand, the
// instruction's bytes before them (cmp [m],0 is 80 3D; cmp [m],bl 38 1D;
// mov cl,[m] 8A 0D; movzx ecx,[m] 0F B6 0D; mov al,[m] A0), and its cut.
struct CrowdSite {
	UInt32 operand;
	UInt8 before[3];
	UInt8 beforeCount;
	CrowdCut cut;
};

inline constexpr UInt32 kSceneIsComplex = 0x00B333B8;

inline constexpr CrowdSite kCrowdSites[] = {
    // HighProcess::DetectActor, RunDetection; MiddleHighProcess::EnterCombat;
    // AllSpectatorEvents::IsEventinSpectatorList; Actor::GetShouldAttackActor;
    // the GetShouldAttack condition; Actor::GetBootWeight
    {0x00640C9C, {0x38, 0x1D}, 2, CrowdCut::Ai},
    {0x006412AB, {0x80, 0x3D}, 2, CrowdCut::Ai},
    {0x0064C137, {0x80, 0x3D}, 2, CrowdCut::Ai},
    {0x0067CF53, {0x80, 0x3D}, 2, CrowdCut::Ai},
    {0x005EA0AB, {0x80, 0x3D}, 2, CrowdCut::Ai},
    {0x004F6BE7, {0x80, 0x3D}, 2, CrowdCut::Ai},
    {0x005F3B56, {0x80, 0x3D}, 2, CrowdCut::Ai},
    // CombatController::StopMoving, HandleStandoff, HandleDodge
    {0x006160F0, {0x80, 0x3D}, 2, CrowdCut::Combat},
    {0x0061CC86, {0x80, 0x3D}, 2, CrowdCut::Combat},
    {0x00621558, {0x80, 0x3D}, 2, CrowdCut::Combat},
    // Actor::Update's and MobileObject::InitHavok's quick simulation; the
    // projectiles' InitHavok (arrow, ball, bolt, fog);
    // MagicProjectile::GetProjectileTrackingLimit
    {0x00605734, {0x0F, 0xB6, 0x0D}, 3, CrowdCut::Physics},
    {0x0065B95A, {0x80, 0x3D}, 2, CrowdCut::Physics},
    {0x0060A457, {0x80, 0x3D}, 2, CrowdCut::Physics},
    {0x0069606D, {0x80, 0x3D}, 2, CrowdCut::Physics},
    {0x006986C7, {0x80, 0x3D}, 2, CrowdCut::Physics},
    {0x0069D3F9, {0x80, 0x3D}, 2, CrowdCut::Physics},
    {0x00612933, {0x80, 0x3D}, 2, CrowdCut::Physics},
    // AudioManager::UpdateAudio (three); ImpactMixer's hit, equip, collision
    // and footstep sounds; Actor::Kill's death sound; Actor::CombatVocalization
    {0x006AF460, {0x80, 0x3D}, 2, CrowdCut::Sounds},
    {0x006AF522, {0x80, 0x3D}, 2, CrowdCut::Sounds},
    {0x006AF55A, {0x80, 0x3D}, 2, CrowdCut::Sounds},
    {0x006AF919, {0x80, 0x3D}, 2, CrowdCut::Sounds},
    {0x006B084A, {0x80, 0x3D}, 2, CrowdCut::Sounds},
    {0x006B0D4F, {0x80, 0x3D}, 2, CrowdCut::Sounds},
    {0x006B126E, {0x80, 0x3D}, 2, CrowdCut::Sounds},
    {0x00600A48, {0x80, 0x3D}, 2, CrowdCut::Sounds},
    {0x005E7053, {0x80, 0x3D}, 2, CrowdCut::Sounds},
    // Animation::StartGroup
    {0x004749EB, {0x80, 0x3D}, 2, CrowdCut::Animation},
    // BSFaceGenNiNode::UpdateAllChildrenMorphData
    {0x0055D313, {0x38, 0x1D}, 2, CrowdCut::Faces},
    // Main::DrawWorld_UpdateOffscreenBuffers
    {0x004073DC, {0x8A, 0x0D}, 2, CrowdCut::Shadows},
    // the frame's fade multipliers
    {0x0040D8DF, {0x38, 0x1D}, 2, CrowdCut::Distances},
    // TESWaterSystem::UpdateWaterSystem
    {0x0049E9A9, {0x80, 0x3D}, 2, CrowdCut::Water},
    // Actor::HitMe's blood; MagicHitEffect::InstantiateHitEffects;
    // Actor::AttachCastingArt's and FinishInitLoadGame's effect light
    {0x005EEDCB, {0x80, 0x3D}, 2, CrowdCut::Effects},
    {0x0069DA29, {0x80, 0x3D}, 2, CrowdCut::Effects},
    {0x005EDD95, {0x80, 0x3D}, 2, CrowdCut::Effects},
    {0x00602D7B, {0x80, 0x3D}, 2, CrowdCut::Effects},
    // ProcessLists::UpdateProcessLists (the low and the middle low list)
    {0x006785F9, {0x80, 0x3D}, 2, CrowdCut::FarActors},
    {0x00678624, {0x80, 0x3D}, 2, CrowdCut::FarActors},
    // ProcessLists::DisableExcessDeadActors
    {0x0067763F, {0xA0}, 1, CrowdCut::Bodies},
    // the frame's bhkWorld::SetDeltaTime
    {0x0040D8B9, {0x0F, 0xB6, 0x0D}, 3, CrowdCut::Steps},
};

inline constexpr UInt32 kCrowdSiteCount = sizeof(kCrowdSites) / sizeof(kCrowdSites[0]);

// What a place's four address bytes should be: the game's byte while its
// cut is made, the plugin's never-set byte otherwise.
inline UInt32 CrowdSiteOperand(const CrowdSite& site, const CrowdSettings& s, UInt32 neverByte) {
	return CrowdCutOn(s, site.cut) ? kSceneIsComplex : neverByte;
}

enum class CrowdSiteRead : UInt8 { AsWanted, ToWrite, Foreign };

// A place as it reads now (`before` the bytes ahead of the address,
// `operand` the address bytes) against what is wanted.
inline CrowdSiteRead ReadCrowdSite(const CrowdSite& site, const UInt8* before, UInt32 operand, UInt32 wanted,
                                   UInt32 neverByte) {
	for (UInt32 i = 0; i < site.beforeCount; ++i) {
		if (before == nullptr || before[i] != site.before[i]) {
			return CrowdSiteRead::Foreign;
		}
	}
	if (operand == wanted) {
		return CrowdSiteRead::AsWanted;
	}
	return operand == kSceneIsComplex || operand == neverByte ? CrowdSiteRead::ToWrite : CrowdSiteRead::Foreign;
}

struct CrowdState {
	bool complex = false;
};

// The count it ends at: a fifth under the count it begins at, so a crowd at
// the edge does not switch every frame.
inline UInt32 CrowdEndsUnder(const CrowdSettings& s) {
	const UInt32 from = s.from < 1 ? 1 : s.from;
	return from - from / 5;
}

// One frame's look. True while the scene counts as complex.
inline bool StepCrowd(CrowdState& st, const CrowdSettings& s, UInt32 highActors) {
	if (!s.enabled) {
		st.complex = false;
		return false;
	}
	const UInt32 from = s.from < 1 ? 1 : s.from;
	if (!st.complex) {
		st.complex = highActors >= from;
	} else if (highActors < CrowdEndsUnder(s)) {
		st.complex = false;
	}
	return st.complex;
}

}  // namespace walkers
