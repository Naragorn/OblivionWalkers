#include "Rise.h"

#include "ConsoleLogic.h"
#include "Engine.h"
#include "Grab.h"
#include "Bands.h"
#include "Banish.h"
#include "DaedricDisguise.h"
#include "Cap.h"
#include "Crowd.h"
#include "MarchWeather.h"
#include "GateQuestLogic.h"
#include "Placer.h"
#include "Horde.h"
#include "LevelingLogic.h"
#include "LinkLogic.h"
#include "MooLogic.h"
#include "News.h"
#include "SoundLogic.h"
#include "Pose.h"
#include "Necro.h"
#include "Onboarding.h"
#include "QuestVars.h"
#include "SamplerLogic.h"
#include "SkillLogic.h"
#include "TimingLogic.h"
#include "Dungeons.h"
#include "Replace.h"
#include "Siege.h"
#include "Camps.h"
#include "Disguise.h"
#include "CombatTraceLogic.h"
#include "PoolProbeLogic.h"
#include "CombatGuardLogic.h"

#include <windows.h>
#include <intrin.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_set>

namespace walkers {
namespace {

using namespace engine;

// Engine facts of Oblivion 1.2.416, read with REA over Oblivion.exe and in
// xOBSE's GameForms.h / GameObjects.h / GameAPI.cpp on 2026-10-23
// (docs/walkers-spec.md, section 2).
constexpr UInt32 kVtblCharacter = 0x00A6FC9C;   // a person in the world
constexpr UInt32 kVtblCreature = 0x00A710F4;    // a creature in the world
constexpr UInt32 kRefBaseFormOffset = 0x1C;     // TESObjectREFR::baseForm
constexpr UInt32 kRefNiNodeOffset = 0x3C;       // TESObjectREFR::niNode: in the world when set
constexpr UInt32 kActorBaseFlagsOffset = 0x28;  // TESActorBase::actorBaseData.flags
constexpr UInt32 kNpcRacePointerOffset = 0xE8;  // TESNPC::race.race (TESRaceForm at 0xE4)
constexpr UInt32 kRacePlayableOffset = 0x70;    // TESRace::isPlayable, a byte
constexpr UInt32 kRefPositionOffset = 0x2C;     // TESObjectREFR::posX, posY, posZ
constexpr UInt32 kRefRotationOffset = 0x20;     // TESObjectREFR::rotX, rotY, rotZ (radians)
constexpr UInt32 kRefParentCellOffset = 0x40;   // TESObjectREFR::parentCell
// A cell's flags (bit 0: interior) and an exterior's worldspace - as Horde.cpp
// reads them (0x004C9CF0).
constexpr UInt32 kCellFlagsOffset = 0x24;
constexpr UInt32 kCellWorldspaceOffset = 0x50;
// The game's uGridsToLoad:General setting: its value at the Setting's head,
// the name "uGridsToLoad:General" (0x00A3D7C4) right after it - read off
// Oblivion.exe's bytes 2026-10-27; 5 there, the INI's value once loaded.
constexpr UInt32 kGridsToLoadSetting = 0x00B06A2C;
// TESObjectCELL's ExtraDataList at +0x28, its first BSExtraData at +0x2C;
// a BSExtraData is {vtable, type at +4, next at +8} (xOBSE GameForms.h,
// GameBSExtraData.h). The cell's editor ID (ExtraEditorID, 0x0A: a
// BSStringT, its chars at +0xC) and owner (ExtraOwnership, 0x27: the form
// at +0xC) - what xOBSE's GetEditorID and GetParentCellOwner read.
constexpr UInt32 kCellExtraFirstOffset = 0x2C;
constexpr UInt8 kExtraEditorId = 0x0A;
constexpr UInt8 kExtraOwnership = 0x27;
constexpr UInt32 kActorBaseEssential = 0x2;
constexpr UInt32 kActorBaseNoLowProcessing = 0x200;
// A creature's No Head, the record's ACBS bit (UESP Tes4Mod:Mod_File_Format/
// CREA) in the same flags the record's essential and no-low-level bits are.
constexpr UInt32 kActorBaseNoHead = 0x8000;
constexpr UInt32 kActorVtableIsDead = 0x198;    // as OBVR's ActorRoster reads it: (self, 0) & 1
constexpr UInt32 kActorVtableResurrect = 0x20C; // the console's ResurrectActor: (1, has3D, animate)
// xOBSE's CloneForm, call by call (GameForms.cpp, GameAPI.cpp; the bytes at
// the three addresses read with REA: the type comes off the stack behind the
// SEH frame, the other two take their object in ecx and return with ret 4).
constexpr UInt32 kCreateFormInstance = 0x00447DF0;         // cdecl (UInt8 type)
constexpr UInt32 kAddFormToDataHandler = 0x0044D950;       // thiscall (DataHandler; form)
constexpr UInt32 kAddFormToCreatedBaseList = 0x00459800;   // thiscall (TESSaveLoadGame; form)
constexpr UInt32 kCreatedBaseListPointer = 0x00B33B00;
// TESForm::CopyFrom is virtual 45 of a form, counted from BaseFormComponent's
// four (xOBSE GameForms.h's numbered list; a first reading as 33 skipped the
// base's and sent run 3 of rise-walker-clone into IsOffLimits instead).
constexpr UInt32 kFormVtableCopyFrom = 0xB4;
constexpr UInt8 kFormTypeRace = 0x09;
// The actor process manager's four lists (high to low), as OBVR's roster
// reads them: a node is {data, next}; the list function takes the level.
constexpr UInt32 kActorProcessManager = 0x00B3BD00;
constexpr UInt32 kActorListByLevel = 0x00673A50;
constexpr const char* kPluginEsp = "OblivionWalkers.esp";
constexpr UInt32 kFrameSeconds = 0x00B33E9C;    // the last frame's seconds, a float (OBVR GameAddresses.h)
constexpr UInt32 kTextStart = 0x00401000;
constexpr UInt32 kOpcodeBase = 0x2B00;
constexpr UInt32 kTextEnd = 0x00A27C39;

LogFn g_log = nullptr;
RiseSettings g_settings;

// [Debug] StepTiming (TimingLogic.h): each step of the Tick timed, the means
// and the most a frame logged every kTimingReportSeconds.
constexpr float kTimingReportSeconds = 10.0f;
TimingState g_timing;
float g_timingClock = 0.0f;
UInt32 g_consoleLines = 0;  // console lines this period
UInt32 g_slowConsoleLogsLeft = 60;
// The console lines by their first word this period: how many, how long.
struct ConsoleVerb {
	char word[24] = {};
	UInt32 count = 0;
	unsigned long long ticks = 0;
};
ConsoleVerb g_consoleVerbs[16];

void NoteConsoleVerb(const char* line, unsigned long long ticks) {
	char word[24] = {};
	UInt32 n = 0;
	for (; line[n] != '\0' && line[n] != ' ' && n < sizeof(word) - 1; ++n) {
		word[n] = line[n];
	}
	for (ConsoleVerb& v : g_consoleVerbs) {
		if (v.count == 0 || std::strcmp(v.word, word) == 0) {
			if (v.count == 0) {
				std::memcpy(v.word, word, sizeof(word));
			}
			++v.count;
			v.ticks += ticks;
			return;
		}
	}
}
unsigned long long g_qpcFrequency = 0;

template <typename F>
void Timed(UInt32 index, const char* name, F&& step, bool part = false) {
	if (!g_settings.stepTiming) {
		step();
		return;
	}
	LARGE_INTEGER a;
	LARGE_INTEGER b;
	QueryPerformanceCounter(&a);
	step();
	QueryPerformanceCounter(&b);
	NoteTiming(g_timing, index, name, static_cast<unsigned long long>(b.QuadPart - a.QuadPart), part);
}

WaitingList g_list;
obse::EventManagerInterface* g_events = nullptr;
obse::TasksInterface* g_tasks = nullptr;
obse::SerializationInterface* g_serialization = nullptr;
obse::ConsoleInterface* g_console = nullptr;
obse::ScriptInterface* g_script = nullptr;
UInt32 g_random = 0;
bool g_deathWatchOn = false;
UInt32 g_registerTries = 0;
RisenWatch g_risen;
bool g_risenWatching = false;
StandWatch g_stand;  // every raise, until it walks off its spot (RiseLogic.h)
float g_standClock = 0.0f;
Swap g_swap;
// KeepCorpseApart: the walker whose corpse was moved out of its way, and the
// one whose refusal was logged (once a swap).
UInt32 g_apartWalker = 0;
// The death sound the walker would have made at its unseen kill, drawn
// beforehand and played as it gets up (SoundAtGetUp); 0: none.
UInt32 g_getUpSound = 0;
UInt32 g_apartRefusedFor = 0;
UInt32 g_walkers[kWalkerCount] = {};
UInt32 g_walkersSorted[kWalkerCount] = {};  // ascending, for IsWalkerBase
UInt32 g_walkerBases[kWalkerCount] = {};    // the records, looked up once (KeepWalkerRecords)
LookFamily g_walkerFamilies[kWalkerCount] = {};
bool g_walkerHeadless[kWalkerCount] = {};
UInt32 g_walkerCount = 0;
bool g_walkersLooked = false;
ReplaceSettings g_replace;
char g_iniPath[260] = {};
bool g_spawnsDone = false;
float g_spawnsAgainSeconds = -1.0f;
// NoLoot: the dead walkers noted in the death path, made unusable at the
// next frame tick (nothing of an actor is touched inside the death path).
UInt32 g_lootless[32] = {};
UInt32 g_lootlessCount = 0;
// The walkers risen from a corpse: lootable whatever NoLoot says.
RisenSet g_risenSet;
// The fallen near the necromancers waiting to rise into a team (NecroLogic.h).
RisenTeams g_risenTeams;
// 4.17 (EndLogic.h): whether OBVR cuts heads ('WGDM'), the heads it reported
// ('WGHD', noted at once for a death in the same frame), and those still to
// act on at the next frame tick.
bool g_headCutter = false;
HeadNotes g_heads;
UInt32 g_headsDue[8] = {};
UInt32 g_headsDueCount = 0;
// BlockMooResurrect: MOO's token and brain at MOO's load index (0 without
// MOO), looked up once a session, and the dead walkers still to strip.
bool g_mooLooked = false;
// NoLevelingXP: Maskar's Ultimate Leveling loaded (LevelingLogic.h), looked
// up with MOO; how many walker deaths were held back, for the log.
bool g_levelingLoaded = false;
UInt32 g_levelingHeld = 0;
UInt32 g_levelingIndex = 0x100;
// LINK (LinkLogic.h): loaded, the variables brought in line with the
// settings since the game's load, and the second's clock.
bool g_linkLoaded = false;
UInt32 g_linkIndex = 0x100;      // LINK.esp's place in the load order
float g_linkPageClock = 0.0f;    // seconds since this load's first look ([Debug] TestLinkPage)
bool g_linkSynced = false;
UInt32 g_linkLoadFrame = 0;  // g_frame at the last load or new game
float g_linkClock = 0.0f;
// The kills by the player whose experience the log checks a frame later:
// ULVL.XP read before Ultimate Leveling's handler of the death, and after.
struct LevelingCheck {
	UInt32 refId;
	bool walker;
	double before;      // ULVL.XP
	double obXpBefore;  // ObXPMain.currentXP
};
bool g_obXpLoaded = false;
UInt32 g_obXpIndex = 0x100;
LevelingCheck g_levelingChecks[4] = {};
UInt32 g_levelingCheckCount = 0;
UInt32 g_levelingChecksLeft = 12;
float g_levelingCheckWait = 0.0f;
// MOO's ESP in the load order: its archives with the meshes of the walkers'
// MOO looks are loaded (WalkerLooks.h LookUsable).
bool g_mooLoaded = false;
UInt32 g_mooToken = 0;
UInt32 g_mooBrain = 0;
MooStrip g_mooStrip;
// Fame (4.8): the player's walker kills toward the next point, and the
// points earned in the death path, handed to the engine at the next tick.
FameCount g_fame;
UInt32 g_famePending = 0;
constexpr UInt32 kPlayerRefId = 0x14;
// The safeguard (4.11b): whoever the walkers killed, raised once it is safe;
// looked at once a second.
SafeguardList g_safeguard;
float g_safeguardClock = 0.0f;
// The deaths without a killer the safeguard asks about at the next tick.
UInt32 g_unclaimed[16] = {};
UInt32 g_unclaimedCount = 0;
// Every 10 s, how the ones still down stand (a few dozen lines a session).
float g_safeguardStatusClock = 0.0f;
UInt32 g_safeguardStatusLeft = 60;

UInt32 NextRandom() {
	g_random ^= g_random << 13;
	g_random ^= g_random >> 17;
	g_random ^= g_random << 5;
	return g_random;
}

bool IsActor(UInt32 ref) {
	const UInt32 vtable = Read(ref);
	return vtable == kVtblCharacter || vtable == kVtblCreature;
}

// A cell's editor ID as the game keeps it (ExtraEditorID), nullptr none.
const char* CellEditorId(UInt32 cell) {
	UInt32 visited = 0;
	for (UInt32 extra = LooksLikeObject(cell) ? Read(cell + kCellExtraFirstOffset) : 0;
	     LooksLikeObject(extra) && visited < 64; extra = Read(extra + 8), ++visited) {
		if (Read8(extra + 4) == kExtraEditorId && LooksLikeObject(Read(extra + 0xC))) {
			return reinterpret_cast<const char*>(Read(extra + 0xC));
		}
	}
	return nullptr;
}

// 4.11b RaiseAtHome: an actor's editor cell. The engine's own move to the
// editor location (0x0045BB30) takes an actor's start world-or-cell from
// Actor+0xF8 (0x005E0260 asks it is set; 0x005E1F60 hands it as the cell when
// its type is 0x30 TESObjectCELL, 0x005E1F40 as the worldspace when 0x35),
// then moves it there to vtable+0xF4's position and vtable+0xF0's angle.
// The extras read first were not it: ExtraStartingWorldOrCell (0x53) was
// absent and ExtraPersistentCell (0x11) held Tamriel's persistent cell
// 00003615 for Dro'shanji, who started in his house 0002FF55
// (safeguard-home.txt, 2026-11-05 10:43 and 10:58). Logged with its type.
constexpr UInt32 kActorStartWorldOrCellOffset = 0xF8;

UInt32 HomeCellOf(UInt32 ref) {
	const UInt32 start = Read(ref + kActorStartWorldOrCellOffset);
	const UInt8 type = LooksLikeObject(start) ? Read8(start + kFormTypeOffset) : 0;
	g_log("Safeguard: %08X - its start world or cell (Actor+0xF8) %08X (type %02X)", FormIdOf(ref), FormIdOf(start),
	      type);
	return type == kFormTypeCell || type == kFormTypeWorldSpace ? start : 0;
}

// Its start position: TESObjectREFR's virtual GetStartingPos at vtable+0xF4
// (the console's GetStartingPos, 0x004F4490, calls it; an actor's reads its
// +0xE8..+0xF0, 0x00628E40). The angle is not asked: +0xF8 as
// GetStartingAngle (xOBSE's order) left the safeguard's raise unfinished in
// safeguard-home.txt (2026-11-05 10:32: off the list, no raise, no line) -
// the raised one keeps the heading it lay with.
bool StartPositionOf(UInt32 ref, float* pos) {
	using StartFn = void(__fastcall*)(void* self, void* edx, float* out);
	const UInt32 posFn = Read(Read(ref) + 0xF4);
	if (posFn < kTextStart || posFn >= kTextEnd) {
		return false;
	}
	pos[0] = pos[1] = pos[2] = 0.0f;
	reinterpret_cast<StartFn>(posFn)(reinterpret_cast<void*>(ref), nullptr, pos);
	return pos[0] == pos[0] && pos[1] == pos[1] && pos[2] == pos[2] && (pos[0] != 0.0f || pos[1] != 0.0f);
}

// The editor ID and the owner of the cell `ref` stands in; nullptr and 0
// for what it does not carry.
void CellFacts(UInt32 ref, const char** editorId, UInt32* ownerId) {
	*editorId = nullptr;
	*ownerId = 0;
	const UInt32 cell = Read(ref + kRefParentCellOffset);
	if (!LooksLikeObject(cell)) {
		return;
	}
	UInt32 visited = 0;
	for (UInt32 extra = Read(cell + kCellExtraFirstOffset); LooksLikeObject(extra) && visited < 64;
	     extra = Read(extra + 8), ++visited) {
		const UInt8 type = Read8(extra + 4);
		if (type == kExtraEditorId && LooksLikeObject(Read(extra + 0xC))) {
			*editorId = reinterpret_cast<const char*>(Read(extra + 0xC));
		} else if (type == kExtraOwnership) {
			*ownerId = FormIdOf(Read(extra + 0xC));
		}
	}
}

bool IsDead(UInt32 actor) {
	const UInt32 fn = Read(Read(actor) + kActorVtableIsDead);
	if (fn < kTextStart || fn >= kTextEnd) {
		return false;
	}
	using EngineDeadFn = UInt8(__fastcall*)(void* self, void* edx, UInt32 arg);
	return (reinterpret_cast<EngineDeadFn>(fn)(reinterpret_cast<void*>(actor), nullptr, 0) & 1) != 0;
}

// Whether `ref` is a walker: a creature of the ESP's walker bases.
// Daedra Mode 2 (allies) in effect (defined after g_invadersNow below).
bool WalkersAlliedNow();

bool IsWalkerRef(UInt32 ref) {
	if (!LooksLikeObject(ref) || Read(ref) != kVtblCreature) {
		return false;
	}
	return IsWalkerBase(g_walkersSorted, g_walkerCount, FormIdOf(Read(ref + kRefBaseFormOffset)));
}

// A walker the rise made (the held dungeons leave it in its place).
bool IsRisenWalker(UInt32 refId) { return IsRisen(g_risenSet, refId); }

// A camp kit's person raised before it rose (Camps.cpp): off the list.
bool UnlistRising(UInt32 refId) {
	const bool listed = Unlist(g_list, refId);
	if (listed) {
		g_log("Rise: %08X taken off the list - a camp's refugee raised again (%u waiting)", refId, g_list.count);
	}
	return listed;
}

bool ConsoleOn(UInt32 ref, const char* line);
UInt32 FindEspBase();

// Whether the walker `refId` wears one of MOO's looks - MOO's zombie
// skeleton, whose idles lie beneath MOO\zombie (the grab, 4.19).
bool OnMooSkeleton(UInt32 refId) {
	const UInt32 ref = LookupForm(refId);
	if (!LooksLikeObject(ref)) {
		return false;
	}
	const UInt32 baseId = FormIdOf(Read(ref + kRefBaseFormOffset));
	for (UInt32 w = 0; w < g_walkerCount; ++w) {
		if (g_walkers[w] == baseId) {
			return g_walkerFamilies[w] != LookFamily::Vanilla;
		}
	}
	return false;
}

// NoSkillGain (SkillLogic.h): the frame's last hit, from xOBSE's OnHit, and
// the player's skill use behind it.
UInt32 g_frame = 0;
struct LastHit {
	UInt32 frame = 0xFFFFFFFF;
	UInt32 target = 0;
	UInt32 attacker = 0;
};
LastHit g_lastHit;
UInt32 g_skillLinesLeft = 24;
UInt32 g_otherSkillLinesLeft = 6;
UInt32 g_hitLinesLeft = 12;
UInt32 g_originalSkillUse = 0;
bool g_hitWatchOn = false;

// 4.17b (HeadshotLogic.h): shots and spells that end a walker as a lost
// head does. The projectiles' classes by their vtables (RTTI of Oblivion.exe
// 1.2.416, read 2026-11-14: ArrowProjectile 0x00A6F08C, MagicBallProjectile
// 0x00A75944, MagicBoltProjectile 0x00A75BC4, MagicFogProjectile 0x00A75EFC,
// MagicSprayProjectile 0x00A76594); an arrow's CollisionData at +0x5C, in it
// what it hit at +0x24 and the NiNode it struck at +0x28 (xOBSE
// GameObjects.h); a node's name at +0x08 (Pose.cpp).
constexpr UInt32 kVtblArrowProjectile = 0x00A6F08C;
constexpr UInt32 kVtblMagicProjectiles[] = {0x00A75944, 0x00A75BC4, 0x00A75EFC, 0x00A76594};
constexpr UInt32 kArrowCollisionOffset = 0x5C;
constexpr UInt32 kCollisionRefOffset = 0x24;
constexpr UInt32 kCollisionNodeOffset = 0x28;
constexpr UInt32 kNiNodeNameOffset = 0x08;
constexpr UInt32 kCellObjectsOffset = 0x48;  // TESObjectCELL::objectList {refr, next} (xOBSE GameForms.h)
constexpr float kBoltNearUnits = 300.0f;    // a bolt farther from the walker is another's, left unjudged
SeenShots g_seenShots;
HitNotes g_fireHits;
HitNotes g_magicHits;
UInt32 g_shotLinesLeft = 60;

// A head lost to a shot or a spell: noted for the death that comes (in this
// frame or later), and the living walker killed at the next tick - as OBVR's
// cut ('WGHD', OnObvrHeads).
void HeadLostTo(UInt32 refId, const char* how) {
	NoteHead(g_heads, refId);
	if (g_headsDueCount < 8) {
		g_headsDue[g_headsDueCount++] = refId;
	}
	g_log("End: walker %08X - %s, it ends as if beheaded", refId, how);
}

bool HeadshotsApply(UInt32 target) {
	return g_settings.end.dieOnlyBeheaded && LooksLikeObject(target) && IsWalkerRef(target);
}

// The arrows stuck in `target` that are new since its last hit: one in its
// head or neck ends it.
void JudgeArrows(UInt32 target) {
	const UInt32 cell = Read(target + kRefParentCellOffset);
	if (!LooksLikeObject(cell)) {
		return;
	}
	UInt32 visited = 0;
	for (UInt32 node = cell + kCellObjectsOffset; LooksLikeObject(node) && visited < 16384; node = Read(node + 4), ++visited) {
		const UInt32 ref = Read(node);
		if (!LooksLikeObject(ref) || Read(ref) != kVtblArrowProjectile) {
			continue;
		}
		const UInt32 hit = Read(ref + kArrowCollisionOffset);
		if (!LooksLikeObject(hit) || Read(hit + kCollisionRefOffset) != target || !FreshShot(g_seenShots, FormIdOf(ref))) {
			continue;
		}
		const UInt32 bone = Read(hit + kCollisionNodeOffset);
		const UInt32 nameAt = LooksLikeObject(bone) ? Read(bone + kNiNodeNameOffset) : 0;
		const char* name = LooksLikeObject(nameAt) ? reinterpret_cast<const char*>(nameAt) : nullptr;
		const bool head = IsHeadBone(name);
		if (g_shotLinesLeft > 0) {
			--g_shotLinesLeft;
			g_log("Headshot: arrow %08X in walker %08X struck %s - %s", FormIdOf(ref), FormIdOf(target),
			      name != nullptr ? name : "(no node)", head ? "the head" : "not the head");
		}
		if (head) {
			HeadLostTo(FormIdOf(target), "an arrow in its head");
		}
	}
}

// The spell projectiles near `target` as a magic effect lands on it: one
// within HeadRadius of its head bone ends it. The bolt's own position is
// taken as where it struck - no node is known for a spell (spec 4.17b).
void JudgeBolts(UInt32 target) {
	const UInt32 cell = Read(target + kRefParentCellOffset);
	Vec3 headAt{};
	if (!LooksLikeObject(cell) || !BonePosition(target, "Bip01 Head", &headAt)) {
		return;
	}
	const float tx = FloatAt(target + kRefPositionOffset);
	const float ty = FloatAt(target + kRefPositionOffset + 4);
	UInt32 visited = 0;
	for (UInt32 node = cell + kCellObjectsOffset; LooksLikeObject(node) && visited < 16384; node = Read(node + 4), ++visited) {
		const UInt32 ref = Read(node);
		if (!LooksLikeObject(ref)) {
			continue;
		}
		bool magic = false;
		for (const UInt32 vtable : kVtblMagicProjectiles) {
			magic = magic || Read(ref) == vtable;
		}
		if (!magic) {
			continue;
		}
		const float x = FloatAt(ref + kRefPositionOffset);
		const float y = FloatAt(ref + kRefPositionOffset + 4);
		const float z = FloatAt(ref + kRefPositionOffset + 8);
		if ((x - tx) * (x - tx) + (y - ty) * (y - ty) > kBoltNearUnits * kBoltNearUnits || !FreshShot(g_seenShots, FormIdOf(ref))) {
			continue;
		}
		const float dx = x - headAt.x;
		const float dy = y - headAt.y;
		const float dz = z - headAt.z;
		const bool head = BoltAtHead(dx, dy, dz, g_settings.headshots.headRadius);
		if (g_shotLinesLeft > 0) {
			--g_shotLinesLeft;
			g_log("Headshot: spell projectile %08X (vtable %08X) at walker %08X, %.0f units from its head (%.0f %.0f %.0f) - %s",
			      FormIdOf(ref), Read(ref), FormIdOf(target), std::sqrt(dx * dx + dy * dy + dz * dz), dx, dy, dz,
			      head ? "the head" : "not the head");
		}
		if (head) {
			HeadLostTo(FormIdOf(target), "a spell at its head");
		}
	}
}

// xOBSE's OnMagicEffectHit: the target, the effect's code. On a walker: the
// time noted (a spell's overkill, OnHealthDamage), fire noted (it burns),
// and a bolt at its head looked for.
// The first damage effects (codes ending "DG": fire, frost, shock, ...) that
// strike anyone are logged, a walker or not: whether a spell reached its
// walker at all (the headshots harness, 2026-11-14: two bolts cast and
// nothing in the log said where they went). Only damage: the abilities every
// actor gets on loading (RSFR, RSDI, ...) used up the lines before any cast.
UInt32 g_magicLinesLeft = 24;

void __cdecl OnMagicHit(void* arg0, void* arg1, void*) {
	const UInt32 target = reinterpret_cast<UInt32>(arg0);
	const UInt32 code = reinterpret_cast<UInt32>(arg1);
	const bool walker = HeadshotsApply(target);
	const bool damage = ((code >> 16) & 0xFF) == 'D' && (code >> 24) == 'G';
	if (damage && g_magicLinesLeft > 0) {
		--g_magicLinesLeft;
		const char name[5] = {static_cast<char>(code & 0xFF), static_cast<char>((code >> 8) & 0xFF),
		                      static_cast<char>((code >> 16) & 0xFF), static_cast<char>(code >> 24), 0};
		g_log("Magic hit: effect %s on %08X - %s", name, FormIdOf(target), walker ? "a walker the rule applies to" : "not judged");
	}
	if (!walker) {
		return;
	}
	const UInt32 now = GetTickCount();
	NoteHit(g_magicHits, FormIdOf(target), now);
	if (code == kEffectFireDamage && g_settings.headshots.fire) {
		NoteHit(g_fireHits, FormIdOf(target), now);
	}
	if (g_settings.headshots.bolts) {
		JudgeBolts(target);
	}
}

float BaseHealthOfActor(UInt32 actor) {
	using GetBaseFn = SInt32(__fastcall*)(void* self, void* edx, UInt32 av);
	return static_cast<float>(reinterpret_cast<GetBaseFn>(0x005F1910)(reinterpret_cast<void*>(actor), nullptr, 8));
}

// xOBSE's OnHealthDamage (before the damage is applied): the damage's float
// bits, the attacker, the actor. A spell's hit of a walker's whole health
// ends it.
void __cdecl OnHealthDamage(void* arg0, void* arg1, void* thisObj) {
	const UInt32 target = reinterpret_cast<UInt32>(thisObj);
	if (!g_settings.headshots.overkill || !HeadshotsApply(target)) {
		return;
	}
	const UInt32 bits = reinterpret_cast<UInt32>(arg0);
	float damage = 0.0f;
	std::memcpy(&damage, &bits, sizeof(damage));
	const float base = BaseHealthOfActor(target);
	if (SpellOverkill(g_settings.headshots, g_magicHits, FormIdOf(target), GetTickCount(), damage, base)) {
		NoteHead(g_heads, FormIdOf(target));
		g_log("End: walker %08X - a spell took %.0f of its %.0f health at once (attacker %08X), it ends as if beheaded",
		      FormIdOf(target), damage, base, FormIdOf(reinterpret_cast<UInt32>(arg1)));
	}
}

// xOBSE's OnHit: the hit actor and who hit it, noted for the skill use of the
// same frame.
void __cdecl OnHit(void* arg0, void* arg1, void* thisObj) {
	g_lastHit.frame = g_frame;
	g_lastHit.target = reinterpret_cast<UInt32>(arg0);
	g_lastHit.attacker = reinterpret_cast<UInt32>(arg1);
	GrabOnHit(g_lastHit.target, g_lastHit.attacker);
	// 4.20.1: the player striking a walker ends the disguise.
	NoteDisguiseHit(g_lastHit.target, g_lastHit.attacker);
	// 4.22 idea 7: the player striking a Daedra ends the Daedric disguise.
	// In Daedra Mode 2 (allies) a walker is one of them too (Nadi, 2026-11-17).
	NoteDaedricHit(g_lastHit.target, g_lastHit.attacker,
	               LooksLikeObject(g_lastHit.target) && IsWalkerRef(g_lastHit.target) && WalkersAlliedNow());
	// 4.20.2: a blow that lands is heard where it lands.
	HordeNoiseAtRef(g_lastHit.target, "a blow");
	// 4.17b: an arrow in a walker's head ends it.
	if (g_settings.headshots.arrows && HeadshotsApply(g_lastHit.target)) {
		JudgeArrows(g_lastHit.target);
	}
	if (g_hitLinesLeft > 0) {
		--g_hitLinesLeft;
		g_log("Hit: %08X hit by %08X (frame %u; this %08X)", FormIdOf(g_lastHit.target), FormIdOf(g_lastHit.attacker),
		      g_frame, FormIdOf(reinterpret_cast<UInt32>(thisObj)));
	}
}

// 4.20.1: xOBSE's OnActivate - a dead walker the player activates while
// sneaking asks for the disguise.
void __cdecl OnActivate(void* arg0, void* arg1, void* thisObj) {
	(void)thisObj;
	NoteDisguiseActivate(reinterpret_cast<UInt32>(arg0), reinterpret_cast<UInt32>(arg1));
}

// 4.20.2: xOBSE's OnSpellCast and OnScrollCast - the caster, the spell; a
// cast is heard where it is cast (its blow, where it lands, comes as OnHit).
bool g_castWatchOn = false;
void __cdecl OnCast(void* arg0, void*, void*) {
	HordeNoiseAtRef(reinterpret_cast<UInt32>(arg0), "a spell");
}

// The caller's EDI as the hook was entered (SkillUseStub) - at the armor
// site the attacker (SkillLogic.h SiteOf).
UInt32 g_callerEdi = 0;
UInt32 g_callerEbp = 0;  // at the block site the attacker

// PlayerCharacter's skill use, in its vtable slot: held back when the call
// site names a walker as the attacker (the armor of its hit), or when the
// frame's hit was between the player and a walker and the skill is a blow's.
void __fastcall SkillUseHook(void* self, void* edx, UInt32 skill, UInt32 use, float times) {
	const UInt32 caller = reinterpret_cast<UInt32>(_ReturnAddress());
	const SkillSite site = SiteOf(caller);
	const UInt32 attacker = site == SkillSite::BlockOfHit ? g_callerEbp : g_callerEdi;
	SkillHit hit{};
	hit.thisFrame = g_lastHit.frame == g_frame;
	if (hit.thisFrame) {
		hit.targetWalker = IsWalkerRef(g_lastHit.target);
		hit.attackerWalker = IsWalkerRef(g_lastHit.attacker);
		hit.targetPlayer = FormIdOf(g_lastHit.target) == 0x14;
		hit.attackerPlayer = FormIdOf(g_lastHit.attacker) == 0x14;
	}
	const bool siteWalker = (site == SkillSite::ArmorOfHit || site == SkillSite::BlockOfHit) && LooksLikeObject(attacker) &&
	                        IsWalkerRef(attacker);
	const bool hold = HoldsSiteUse(g_settings.noSkillGain, site, siteWalker) || HoldsSkillUse(g_settings.noSkillGain, skill, hit);
	if (!IsBlowSkill(skill) && g_otherSkillLinesLeft > 0) {
		--g_otherSkillLinesLeft;
		g_log("Skills: the player's skill %02X use %u (not a blow's) - trained", skill, use);
	}
	if (IsBlowSkill(skill) && g_skillLinesLeft > 0) {
		--g_skillLinesLeft;
		g_log("Skills: the player's skill %02X use %u x%.2f (from %08X, %s%s%08X) - %s; the frame's hit %s: %08X by %08X",
		      skill, use, times, caller,
		      site == SkillSite::ArmorOfHit       ? "the armor of a hit"
		      : site == SkillSite::BlockOfHit     ? "a block"
		      : site == SkillSite::WeaponOfAttack ? "the weapon of an attack"
		                                          : "elsewhere",
		      site == SkillSite::ArmorOfHit || site == SkillSite::BlockOfHit ? ", the attacker " : ", EDI ",
		      site == SkillSite::ArmorOfHit || site == SkillSite::BlockOfHit ? FormIdOf(attacker) : attacker,
		      hold ? "HELD BACK" : "trained", hit.thisFrame ? "this frame" : "none", FormIdOf(g_lastHit.target),
		      FormIdOf(g_lastHit.attacker));
	}
	if (hold) {
		return;
	}
	using SkillUseFn = void(__fastcall*)(void* self, void* edx, UInt32 skill, UInt32 use, float times);
	reinterpret_cast<SkillUseFn>(g_originalSkillUse)(self, edx, skill, use, times);
}

// Entered from the vtable slot: notes the caller's EDI, then on to the hook
// with the stack as the caller left it (ECX the player, the three arguments,
// the return address).
__declspec(naked) void SkillUseStub() {
	__asm {
		mov g_callerEdi, edi
		mov g_callerEbp, ebp
		jmp SkillUseHook
	}
}

// The player's landed-hit count (SkillLogic.h kHitCountSlot): a landed hit
// on a walker - the target in ESI at 0x005FF54B - is not counted, so the
// attack update (or OBVR after its strike) trains no weapon skill for it.
UInt32 g_callerEsi = 0;
UInt32 g_originalHitCount = 0;
UInt32 g_hitCountLinesLeft = 12;

void __fastcall HitCountHook(void* self, void* edx, UInt32 count) {
	const UInt32 caller = reinterpret_cast<UInt32>(_ReturnAddress());
	const UInt32 target = g_callerEsi;
	const bool targetWalker = caller == kHitCountReturn && LooksLikeObject(target) && IsWalkerRef(target);
	const bool hold = HoldsHitCount(g_settings.noSkillGain, caller, targetWalker);
	if (caller == kHitCountReturn && g_hitCountLinesLeft > 0) {
		--g_hitCountLinesLeft;
		g_log("Skills: the player's landed hit on %08X counted to %u - %s", FormIdOf(target), count,
		      hold ? "NOT COUNTED (a walker)" : "counted");
	}
	if (hold) {
		return;
	}
	using HitCountFn = void(__fastcall*)(void* self, void* edx, UInt32 count);
	reinterpret_cast<HitCountFn>(g_originalHitCount)(self, edx, count);
}

__declspec(naked) void HitCountStub() {
	__asm {
		mov g_callerEsi, esi
		jmp HitCountHook
	}
}

// OBVR's skill exceptions (SkillLogic.h): the walker bases with NoSkillGain
// on, none with it off; sent once the walkers are known after a load, and
// again when LINK changes NoSkillGain.
obse::MessagingInterface* g_messaging = nullptr;
UInt32 g_pluginHandle = 0;

// 4.20.1: OBVR told the disguise's state ('WGDS').
bool SendToObvr(UInt32 type, void* data, UInt32 length) {
	return g_messaging != nullptr && g_messaging->Dispatch(g_pluginHandle, type, data, length, "OBVR");
}

bool g_exceptionsSent = false;
bool g_exceptionsSetting = false;

// 4.20.6: the walkers a camp's refugee felled, whose heads OBVR is asked to
// cut off ('WGCT') - from the death path, so sent at the next frame.
UInt32 g_cuts[16] = {};
UInt32 g_cutCount = 0;

void SendCuts() {
	for (UInt32 i = 0; i < g_cutCount; ++i) {
		UInt32 words[1];
		const UInt32 bytes = CutHeadMessage(g_cuts[i], words);
		const bool sent = g_messaging != nullptr &&
		                  g_messaging->Dispatch(g_pluginHandle, kCutHeadMessage, words, bytes, "OBVR");
		g_log("End: walker %08X felled by a refugee or someone else - OBVR asked to cut its head ('WGCT' dispatched: %d)", g_cuts[i],
		      sent ? 1 : 0);
	}
	g_cutCount = 0;
}

void SendSkillExceptions() {
	if (g_messaging == nullptr || g_walkerCount == 0) {
		return;
	}
	static UInt32 bases[kWalkerCount];
	const UInt32 n = SkillExceptions(g_settings.noSkillGain, g_walkers, g_walkerCount, bases, kWalkerCount);
	const bool sent = g_messaging->Dispatch(g_pluginHandle, kSkillExceptionsMessage, n > 0 ? bases : nullptr, n * 4,
	                                        kSkillExceptionsReceiver);
	g_exceptionsSent = true;
	g_exceptionsSetting = g_settings.noSkillGain;
	g_log("Skills: %u walker bases sent to %s as skill exceptions (NoSkillGain=%d; dispatched: %d)", n,
	      kSkillExceptionsReceiver, g_settings.noSkillGain ? 1 : 0, sent ? 1 : 0);
}

// The slot is swapped once a session, if it still holds the engine's own
// function (another plugin's hook there: left alone, logged).
void InstallSkillHook() {
	auto* const slot = reinterpret_cast<UInt32*>(kPlayerSkillUseSlot);
	if (*slot != kPlayerSkillUse) {
		g_log("Skills: the player's skill use slot holds %08X, not the engine's %08X - left alone, NoSkillGain off",
		      *slot, kPlayerSkillUse);
		return;
	}
	DWORD old = 0;
	if (!VirtualProtect(slot, 4, PAGE_EXECUTE_READWRITE, &old)) {
		g_log("Skills: the vtable slot could not be written - NoSkillGain off");
		return;
	}
	g_originalSkillUse = *slot;
	*slot = reinterpret_cast<UInt32>(&SkillUseStub);
	VirtualProtect(slot, 4, old, &old);
	g_log("Skills: the player's skill use (vtable slot %08X) watched - NoSkillGain=%d", kPlayerSkillUseSlot,
	      g_settings.noSkillGain ? 1 : 0);
	auto* const count = reinterpret_cast<UInt32*>(kHitCountSlot);
	if (*count < 0x00401000 || *count >= 0x00A00000) {
		g_log("Skills: the player's hit count slot holds %08X, not in the game's code - left alone", *count);
		return;
	}
	if (!VirtualProtect(count, 4, PAGE_EXECUTE_READWRITE, &old)) {
		g_log("Skills: the hit count slot could not be written - landed hits on walkers still count");
		return;
	}
	g_originalHitCount = *count;
	*count = reinterpret_cast<UInt32>(&HitCountStub);
	VirtualProtect(count, 4, old, &old);
	g_log("Skills: the player's landed-hit count (vtable slot %08X, %08X) watched", kHitCountSlot, g_originalHitCount);
}

// xOBSE's OnDeath, inside the engine's death path: only noted, nothing of
// the actor touched in this frame (Zombie Walkers' crash was there) - with
// one exception, NoLevelingXP: Ultimate Leveling reads the dead walker's
// Confidence and Aggression in its own handler of this same event, so they
// are set here (MOO's and Ultimate Leveling's handlers touch the dead in
// this event too: MOO gives a token, Ultimate Leveling removes one).
void __cdecl OnDeath(void* arg0, void* arg1, void* thisObj) {
	const UInt32 ref = reinterpret_cast<UInt32>(arg0);
	Fallen fallen;
	UInt8 type = 0;
	UInt32 flags = 0;
	UInt32 raceId = 0;
	const char* cellId = nullptr;
	UInt32 cellOwner = 0;
	if (LooksLikeObject(ref)) {
		CellFacts(ref, &cellId, &cellOwner);
		fallen.inChapel = IsChapelCell(cellId, cellOwner);
		fallen.refId = Read(ref + kFormIdOffset);
		fallen.headOff = HeadNoted(g_heads, fallen.refId);
		const UInt32 fallenCell = Read(ref + kRefParentCellOffset);
		fallen.inCity = LooksLikeObject(fallenCell) && (Read8(fallenCell + kCellFlagsOffset) & 1) == 0 &&
		                IsCityWorldspace(FormIdOf(Read(fallenCell + kCellWorldspaceOffset)));
		fallen.character = Read(ref) == kVtblCharacter;
		const UInt32 base = Read(ref + kRefBaseFormOffset);
		if (LooksLikeObject(base)) {
			fallen.baseId = Read(base + kFormIdOffset);
			type = Read8(base + kFormTypeOffset);
			if (IsActor(ref)) {
				flags = Read(base + kActorBaseFlagsOffset);
				fallen.essential = (flags & kActorBaseEssential) != 0;
				fallen.generic = (flags & kActorBaseNoLowProcessing) != 0;
			}
			if (fallen.character && type == kFormTypeNpc) {
				const UInt32 race = Read(base + kNpcRacePointerOffset);
				if (LooksLikeObject(race)) {
					raceId = Read(race + kFormIdOffset);
					fallen.racePlayable = Read8(race + kRacePlayableOffset) != 0;
					fallen.raceHuman = IsHumanRace(raceId);
					fallen.daedra = IsDremoraRace(raceId);
				}
			}
		}
	}
	// 4.23 B step 6: without the apocalypse the dead rise only near the
	// necromancers - in or near one of their places, or killed by theirs.
	if (g_settings.invaders.necromancers && LooksLikeObject(ref)) {
		bool inPlace = false;
		int placeBoss = -1;
		const float distance = NearestNecroPlace(ref, inPlace, &placeBoss);
		const UInt32 killer = reinterpret_cast<UInt32>(arg1);
		const bool byTheirs = LooksLikeObject(killer) && NecroTeamed(FormIdOf(killer));
		fallen.nearNecro = NearNecromancers(inPlace, distance, g_settings.necro.riseWithin, byTheirs);
		const bool nearPlace = NearNecromancers(inPlace, distance, g_settings.necro.riseWithin, false);
		const UInt8 team = RisenTeam(byTheirs ? NecroTeamOf(FormIdOf(killer)) : 0, NecroBossTeamOf(placeBoss), nearPlace);
		NoteRisenTeam(g_risenTeams, fallen.refId, team);
	}
	if (IsGateGuard(fallen.refId)) {
		g_log("Death: gate guard %08X fell (killer %08X) - its pool sends the next and raises it when none is left",
		      fallen.refId, FormIdOf(reinterpret_cast<UInt32>(arg1)));
		return;
	}
	bool walker = false;
	bool headless = false;
	for (UInt32 w = 0; type == kFormTypeCreature && w < g_walkerCount; ++w) {
		if (g_walkers[w] == fallen.baseId) {
			walker = true;
			headless = g_walkerHeadless[w];
		}
	}
	// The swap's own unseen kill of the walker it placed (4.1): the swap
	// raises it, not 4.17 (OBVR's dismember-walker.txt, 2026-10-30 19:14:
	// "down - it gets up again" for the swap's walker).
	const bool swapKill = g_swap.active && fallen.refId == g_swap.zombieId;
	WalkerFall fall = WalkerFall::EndedRuleOff;
	if (walker && !swapKill) {
		FallFacts facts;
		facts.headless = headless;
		facts.headNoted = HeadNoted(g_heads, fallen.refId);
		// 4.17b: a walker dying while it burns stays down.
		if (!facts.headNoted && Burned(g_settings.headshots, g_fireHits, fallen.refId, GetTickCount())) {
			facts.headNoted = true;
			g_log("End: walker %08X dies burning - it ends as if beheaded", fallen.refId);
		}
		facts.cutterOn = g_headCutter;
		facts.killedByRefugee = IsCampPerson(FormIdOf(reinterpret_cast<UInt32>(arg1))) ||
		                        IsDungeonPerson(FormIdOf(reinterpret_cast<UInt32>(arg1)));
		// Someone else than the player, a refugee or a walker felled it: they
		// cannot cut a head (OthersEndPercent; Nadi, 2026-11-09: "B").
		const UInt32 killer = reinterpret_cast<UInt32>(arg1);
		if (!facts.killedByRefugee && LooksLikeObject(killer) && FormIdOf(killer) != kPlayerRefId) {
			const UInt32 killerBase = Read(killer + kRefBaseFormOffset);
			bool killerWalker = false;
			for (UInt32 w = 0; LooksLikeObject(killerBase) && w < g_walkerCount; ++w) {
				killerWalker = killerWalker || g_walkers[w] == FormIdOf(killerBase);
			}
			facts.killedByOther = LooksLikeObject(killerBase) && !killerWalker;
			facts.otherEnds = facts.killedByOther && OthersEnd(g_settings.end.othersEndPercent, NextRandom());
		}
		fall = WalkerFallVerdict(g_settings.end.dieOnlyBeheaded, facts);
		if (AsksForCut(fall) && g_cutCount < 16) {
			g_cuts[g_cutCount++] = fallen.refId;
		}
	}
	// A walker that gets up again keeps its corpse searchable and counts for
	// no fame yet: both at its end (spec 4.17 point 7).
	const bool walkerUp = walker && !swapKill && !Ends(fall);
	if (!walkerUp && BlocksLoot(g_settings.noLoot, walker, IsRisen(g_risenSet, fallen.refId)) && g_lootlessCount < 32) {
		g_lootless[g_lootlessCount++] = fallen.refId;
	}
	if ((g_levelingLoaded || g_obXpLoaded) && FormIdOf(reinterpret_cast<UInt32>(arg1)) == kPlayerRefId &&
	    g_levelingChecksLeft > 0 && g_levelingCheckCount < 4) {
		const double* xp = QuestVariable((g_levelingIndex << 24) | kLevelingQuestLocalId, kLevelingXpVariable);
		const double* obXp = QuestVariable((g_obXpIndex << 24) | kObXpQuestLocalId, kObXpXpVariable);
		g_levelingChecks[g_levelingCheckCount++] =
			LevelingCheck{fallen.refId, walker, xp != nullptr ? *xp : -1.0, obXp != nullptr ? *obXp : -1.0};
	}
	const bool holdUlvl = HoldsLevelingXp(g_settings.noLevelingXp, g_levelingLoaded, walker);
	const bool holdObXp = HoldsLevelingXp(g_settings.noLevelingXp, g_obXpLoaded, walker);
	if (holdUlvl || holdObXp) {
		const UInt32 dead = LookupForm(fallen.refId);
		bool handed = LooksLikeObject(dead);
		for (UInt32 i = 0; handed && holdUlvl && i < kLevelingHoldLineCount; ++i) {
			handed = ConsoleOn(dead, kLevelingHoldLines[i]);
		}
		for (UInt32 i = 0; handed && holdObXp && i < kObXpLineCount; ++i) {
			handed = ConsoleOn(dead, kObXpHoldLines[i]);
		}
		if (++g_levelingHeld <= 8) {
			g_log("Leveling: walker %08X dead -%s%s before the leveling mods count it (handed to xOBSE: %d)",
			      fallen.refId, holdUlvl ? " Confidence and Aggression to 0" : "",
			      holdObXp ? " its eight attributes to 0" : "", handed ? 1 : 0);
		}
	}
	if (StripsMoo(g_settings.blockMooResurrect, g_mooToken != 0, walker) && !NoteMooStrip(g_mooStrip, fallen.refId)) {
		g_log("MOO: walker %08X dead, but %u wait to be stripped already - MOO may raise this one", fallen.refId,
		      g_mooStrip.count);
	}
	if (!walkerUp && FameKill(walker, FormIdOf(reinterpret_cast<UInt32>(arg1)) == kPlayerRefId) &&
	    g_settings.famePerKills > 0) {
		if (CountWalkerKill(g_fame, g_settings.famePerKills)) {
			++g_famePending;
		}
		g_log("Fame: walker %08X cut down by the player - %u of %u toward the next point%s", fallen.refId,
		      g_fame.kills, g_settings.famePerKills, g_famePending > 0 ? ", a point earned" : "");
	}
	const UInt32 roll = NextRandom() % 100;
	const float unit = static_cast<float>(NextRandom() % 10001) / 10000.0f;
	const DeathVerdict verdict = NoteDeath(g_list, g_settings, fallen, roll, unit);
	if (walker && !swapKill && g_settings.end.dieOnlyBeheaded) {
		const float seconds = RiseAgainIn(g_settings.end, unit);
		const bool queued = walkerUp && Requeue(g_list, fallen.refId, fallen.baseId, seconds);
		g_log("End: walker %08X (base %08X, killer %08X) %s%s; %u waiting", fallen.refId, fallen.baseId,
		      FormIdOf(reinterpret_cast<UInt32>(arg1)), WalkerFallText(fall),
		      !walkerUp ? "" : (queued ? ", in a few seconds" : " - but the list is full or it waits already: it stays down"),
		      g_list.count);
	}
	Victim victim;
	victim.killedByWalker = IsWalkerRef(reinterpret_cast<UInt32>(arg1));
	victim.killerUnknown = !LooksLikeObject(reinterpret_cast<UInt32>(arg1));
	victim.walker = walker;
	victim.player = fallen.refId == kPlayerRefId;
	victim.rises = verdict == DeathVerdict::Waits || walkerUp;
	if (walker && !swapKill && !walkerUp) {
		NoteSiegeWalkerEnded(fallen.refId);
		NoteCampWalkerEnded(fallen.refId);
		NoteDungeonWalkerEnded(fallen.refId);
	}
	victim.campPerson = IsCampPerson(fallen.refId) || IsDungeonPerson(fallen.refId);
	if (g_settings.safeguard.testVictim != 0 && fallen.refId == g_settings.safeguard.testVictim) {
		victim.killedByWalker = true;
		g_log("Safeguard: test - TestVictim %08X died, taken as the walkers' doing", fallen.refId);
	}
	if (SafeguardTakes(g_settings.safeguard, victim)) {
		const bool noted = NoteVictim(g_safeguard, fallen.refId);
		g_log("Safeguard: %08X killed by walker %08X - %s (%u on the list)", fallen.refId,
		      FormIdOf(reinterpret_cast<UInt32>(arg1)),
		      noted ? "gets up again once it is safe" : "the list is full, it stays dead", g_safeguard.count);
	} else if (SafeguardAsks(g_settings.safeguard, victim) && g_unclaimedCount < 16) {
		g_unclaimed[g_unclaimedCount++] = fallen.refId;
	}
	if (verdict == DeathVerdict::Waits) {
		g_log("Death: %08X (base %08X, type %02X, flags %08X, race %08X%s%s, killer %08X, this %08X, cell %s owned by "
		      "%08X) %s, %.1f s; %u waiting",
		      fallen.refId, fallen.baseId, type, flags, raceId, fallen.racePlayable ? " playable" : "",
		      fallen.raceHuman ? " human" : "", FormIdOf(reinterpret_cast<UInt32>(arg1)),
		      FormIdOf(reinterpret_cast<UInt32>(thisObj)), cellId != nullptr ? cellId : "-", cellOwner,
		      VerdictText(verdict),
		      g_list.entries[g_list.count - 1].secondsLeft, g_list.count);
	} else {
		g_log("Death: %08X (base %08X, type %02X, flags %08X, race %08X%s%s, killer %08X, this %08X, cell %s owned by "
		      "%08X) %s",
		      fallen.refId, fallen.baseId, type, flags, raceId, fallen.racePlayable ? " playable" : "",
		      fallen.raceHuman ? " human" : "", FormIdOf(reinterpret_cast<UInt32>(arg1)),
		      FormIdOf(reinterpret_cast<UInt32>(thisObj)), cellId != nullptr ? cellId : "-", cellOwner,
		      VerdictText(verdict));
	}
}

// OBVR's 'WGDM' and 'WGHD', as they come (inside OBVR's frame): the cutter
// switched, a head noted at once and queued for the next frame tick.
void OnObvrHeads(UInt32 type, const void* data, UInt32 length) {
	bool on = false;
	UInt32 refId = 0;
	HeadKind kind = HeadKind::Cut;
	if (type == kDismemberMessage && DismemberOf(data, length, on)) {
		if (on != g_headCutter) {
			g_log("End: OBVR %s heads - %s", on ? "cuts" : "does not cut",
			      on ? "only a lost head ends a walker" : "every kill ends a walker");
		}
		g_headCutter = on;
	} else if (type == kSmearMessage) {
		UInt32 corpse = 0;
		if (SmearOf(data, length, corpse)) {
			NoteDisguiseSmear(corpse);
		}
	} else if (type == kNoiseMessage) {
		float x = 0.0f;
		float y = 0.0f;
		float z = 0.0f;
		const bool taken = NoiseMessageOf(data, length, x, y, z);
		if (taken) {
			HordeNoiseNearPlayer(x, y, z, "a throw");
		}
		static UInt32 s_noiseLines = 0;
		if (s_noiseLines++ < 20) {
			g_log("Noise: OBVR's 'WNOI' %s - %.0f %.0f %.0f (%u bytes)", taken ? "taken" : "refused", x, y, z, length);
		}
	} else if (type == kHeadMessage && HeadOf(data, length, refId, kind)) {
		NoteHead(g_heads, refId);
		if (g_headsDueCount < 8) {
			g_headsDue[g_headsDueCount++] = refId;
		}
		g_log("End: OBVR says %08X's head is %s", refId, kind == HeadKind::Cut ? "cut off" : "crushed");
	}
}

Place PlaceOf(UInt32 ref) {
	Place place;
	const UInt32 cell = LooksLikeObject(ref) ? Read(ref + kRefParentCellOffset) : 0;
	if (!LooksLikeObject(cell)) {
		return place;
	}
	place.known = true;
	place.interior = (Read8(cell + kCellFlagsOffset) & 1) != 0;
	place.cell = cell;
	place.world = place.interior ? 0 : Read(cell + kCellWorldspaceOffset);
	place.x = FloatAt(ref + kRefPositionOffset);
	place.y = FloatAt(ref + kRefPositionOffset + 4);
	return place;
}

// uGridsToLoad as the game runs it; a value outside 1..15 (the setting not
// where it was read) is logged once and taken as the default 5.
UInt32 GridsToLoad() {
	const UInt32 grids = Read(kGridsToLoadSetting);
	static bool s_logged = false;
	if (!s_logged) {
		s_logged = true;
		g_log("Presence: uGridsToLoad reads %u%s", grids,
		      grids >= 1 && grids <= 15 ? "" : " - not a grid size, taken as 5");
	}
	return grids >= 1 && grids <= 15 ? grids : 5;
}

// In the cells the game runs around the player (RiseLogic.h InPlayersCells).
bool InPlayersReach(UInt32 ref) {
	return InPlayersCells(PlaceOf(ref), PlaceOf(LookupForm(kPlayerRefId)), GridsToLoad());
}

Presence PresenceOfNow(UInt32 refId) {
	const UInt32 ref = LookupForm(refId);
	if (!LooksLikeObject(ref)) {
		return Presence::Missing;
	}
	if (!IsActor(ref)) {
		return Presence::Gone;
	}
	return PresenceAt(true, Read(ref + kRefNiNodeOffset) != 0, PlaceOf(ref), PlaceOf(LookupForm(kPlayerRefId)),
	                  GridsToLoad());
}

// The presence as the waiting clocks see it, with a log line whenever a
// waiting reference changes between present, absent and gone (an outdoor
// run of 2026-10-24 07:22 lost two waiting bodies' 3D and never raised
// them - the line says when and where).
Presence PresenceOf(UInt32 refId) {
	static UInt32 s_ids[kWaitingMost] = {};
	static UInt8 s_last[kWaitingMost] = {};
	static UInt32 s_count = 0;
	const Presence now = PresenceOfNow(refId);
	UInt32 slot = s_count;
	for (UInt32 i = 0; i < s_count; ++i) {
		if (s_ids[i] == refId) {
			slot = i;
			break;
		}
	}
	if (slot == s_count) {
		if (s_count == kWaitingMost) {
			slot = refId % kWaitingMost;
		} else {
			++s_count;
		}
		s_ids[slot] = refId;
		s_last[slot] = 0xFF;
	}
	if (s_last[slot] != static_cast<UInt8>(now)) {
		const UInt32 ref = LookupForm(refId);
		const bool object = LooksLikeObject(ref);
		g_log("Waiting: %08X is now %s at %.0f %.0f %.0f (form flags %08X)", refId,
		      now == Presence::Present  ? "present"
		      : now == Presence::Absent ? "absent (no 3D, or not where the player is)"
		      : now == Presence::Missing ? "missing (not held by the game - kept, its clock standing)"
		                                 : "gone",
		      object ? FloatAt(ref + kRefPositionOffset) : 0.0f, object ? FloatAt(ref + kRefPositionOffset + 4) : 0.0f,
		      object ? FloatAt(ref + kRefPositionOffset + 8) : 0.0f, object ? Read(ref + 0x08) : 0u);
		s_last[slot] = static_cast<UInt8>(now);
	}
	return now;
}

// A clone of a person's base record as xOBSE's CloneForm makes one: a new
// instance of the type, CopyFrom the original, into the data handler and the
// created-base list (so the save keeps it, under an FF form ID). 0 when the
// engine refuses or the record is not a person's.
UInt32 CloneBaseRecord(UInt32 base) {
	if (Read8(base + kFormTypeOffset) != kFormTypeNpc) {
		g_log("Clone: base %08X is of type %02X, not a person: not cloned", FormIdOf(base),
		      Read8(base + kFormTypeOffset));
		return 0;
	}
	// A line before every engine call: xOBSE swallows an exception in a task
	// (Task<void>::Run's __try) and the log would otherwise say nothing of
	// which call it was.
	g_log("Clone: base %08X (vtable %08X) - creating an instance", FormIdOf(base), Read(base));
	using CreateFn = UInt32(__cdecl*)(UInt8 type);
	const UInt32 clone = reinterpret_cast<CreateFn>(kCreateFormInstance)(kFormTypeNpc);
	if (!LooksLikeObject(clone)) {
		g_log("Clone: the engine made no instance for base %08X", FormIdOf(base));
		return 0;
	}
	const UInt32 copyFrom = Read(Read(clone) + kFormVtableCopyFrom);
	g_log("Clone: instance %08X (vtable %08X, type %02X, id %08X), CopyFrom at %08X - copying", clone, Read(clone),
	      Read8(clone + kFormTypeOffset), FormIdOf(clone), copyFrom);
	if (copyFrom < kTextStart || copyFrom >= kTextEnd) {
		g_log("Clone: no CopyFrom at vtable+0xB4 for base %08X: the instance is left empty and unused",
		      FormIdOf(base));
		return 0;
	}
	using CopyFn = void(__fastcall*)(void* self, void* edx, UInt32 source);
	reinterpret_cast<CopyFn>(copyFrom)(reinterpret_cast<void*>(clone), nullptr, base);
	g_log("Clone: copied (type %02X, id %08X, flags at +0x28 %08X) - into the data handler %08X", Read8(clone + kFormTypeOffset),
	      FormIdOf(clone), Read(clone + kActorBaseFlagsOffset), Read(kDataHandlerPointer));
	using AddFn = UInt32(__fastcall*)(void* self, void* edx, UInt32 form);
	reinterpret_cast<AddFn>(kAddFormToDataHandler)(reinterpret_cast<void*>(Read(kDataHandlerPointer)), nullptr, clone);
	g_log("Clone: in the data handler (id %08X) - into the created-base list %08X", FormIdOf(clone),
	      Read(kCreatedBaseListPointer));
	reinterpret_cast<AddFn>(kAddFormToCreatedBaseList)(reinterpret_cast<void*>(Read(kCreatedBaseListPointer)), nullptr,
	                                                   clone);
	g_log("Clone: base %08X cloned as %08X", FormIdOf(base), FormIdOf(clone));
	return clone;
}

// OblivionWalkers.esp's place at runtime as the base of its forms' IDs
// (RiseLogic.h EspFormId): ESL-flagged and loaded by OblivionESL, the base
// its export ESL_GetFormIDBase gives (0xFE | light index << 12; its
// ESLInterface.h, 2026-10-28); else its index in the data handler's
// mods-by-ID table, << 24; kNoEsp when it is not loaded.
UInt32 FindEspBase() {
	static UInt32 eslLinesLeft = 4;
	const HMODULE esl = GetModuleHandleA("OblivionESL");
	if (esl != nullptr) {
		using BaseFn = UInt32(__cdecl*)(const char* modName);
		using CountFn = UInt32(__cdecl*)();
		const auto base = reinterpret_cast<BaseFn>(GetProcAddress(esl, "ESL_GetFormIDBase"));
		const auto count = reinterpret_cast<CountFn>(GetProcAddress(esl, "ESL_GetLoadedCount"));
		const UInt32 light = base != nullptr ? base(kPluginEsp) : kNoEsp;
		if (eslLinesLeft > 0) {
			--eslLinesLeft;
			g_log("ESP: OblivionESL is loaded (ESL_GetFormIDBase %s, %u light plugins): %s %s", base ? "found" : "MISSING",
			      count != nullptr ? count() : 0u, kPluginEsp,
			      light != kNoEsp ? "is a light plugin" : "is no light plugin of it");
		}
		if (light != kNoEsp) {
			return light;
		}
	}
	const UInt32 handler = Read(kDataHandlerPointer);
	if (!LooksLikeObject(handler)) {
		g_log("ESP: no data handler at %08X", kDataHandlerPointer);
		return kNoEsp;
	}
	const UInt32 count = Read(handler + kDataHandlerModCountOffset);
	for (UInt32 i = 0; i < count && i < 0xFF; ++i) {
		const char* name = ModNameAt(i);
		if (name != nullptr && SameModName(name, kPluginEsp)) {
			return EspBaseOfIndex(i);
		}
	}
	g_log("ESP: %s is not among the %u loaded mods, nor a light plugin of OblivionESL", kPluginEsp, count);
	return kNoEsp;
}

// The ESP's Walker race at its local ID 0x800. 0 when the ESP is not loaded
// or the record there is no race; the log says which.
UInt32 FindZombieRace() {
	const UInt32 base = FindEspBase();
	if (base == kNoEsp) {
		g_log("Race: no ESP, the clone keeps his race");
		return 0;
	}
	const UInt32 formId = ZombieRaceFormId(base);
	const UInt32 race = LookupForm(formId);
	if (!LooksLikeObject(race) || Read8(race + kFormTypeOffset) != kFormTypeRace) {
		g_log("Race: %s is at %08X, but %08X is no race (%s): the clone keeps his race", kPluginEsp, base,
		      formId, LooksLikeObject(race) ? "another type" : "no form");
		return 0;
	}
	g_log("Race: %s is at %08X, the Walker race %08X found", kPluginEsp, base, formId);
	return race;
}

// The ESP's Walker creatures (WalkerLooks.h kWalkerLooks), looked up once per
// session; g_walkerCount stays 0 without the ESP.
void ReadWalkerRecords();

void FindWalkers() {
	if (g_walkersLooked) {
		return;
	}
	g_walkersLooked = true;
	g_walkerCount = 0;
	std::fill(g_walkerBases, g_walkerBases + kWalkerCount, 0u);
	const UInt32 base = FindEspBase();
	if (base == kNoEsp) {
		g_log("Walkers: no ESP, the fallen get up as themselves");
		return;
	}
	for (const WalkerLook& look : kWalkerLooks) {
		const UInt32 formId = EspFormId(base, look.localId);
		const UInt32 form = LookupForm(formId);
		if (LooksLikeObject(form) && Read8(form + kFormTypeOffset) == kFormTypeCreature) {
			g_walkerFamilies[g_walkerCount] = look.family;
			g_walkerHeadless[g_walkerCount] = (Read(form + kActorBaseFlagsOffset) & kActorBaseNoHead) != 0;
			g_walkers[g_walkerCount++] = formId;
		} else {
			g_log("Walkers: %08X is no creature (%s)", formId, LooksLikeObject(form) ? "another type" : "no form");
		}
	}
	std::copy(g_walkers, g_walkers + g_walkerCount, g_walkersSorted);
	std::sort(g_walkersSorted, g_walkersSorted + g_walkerCount);
	g_log("Walkers: %s is at %08X (%s), %u walker creatures found", kPluginEsp, base,
	      (base >> 24) == 0xFE ? "a light plugin, OblivionESL" : "a regular plugin", g_walkerCount);
	ConfigureHorde(g_settings.horde, base, g_log);
	ConfigureBands(base, g_log);
	ConfigurePlacer(base, &ConsoleOn, g_log);
	ConfigureBanishEsp(base);
	ConfigureGuards(g_settings.guards, g_log);
	ConfigureNews(g_settings.news, base, g_log);
	ConfigureSiegeEsp(base);
	ConfigureCampsEsp(base);
	ConfigureDungeonsEsp(base);
	ConfigureDisguiseEsp(base);
	ConfigureDaedricDisguiseEsp(base);
	ConfigureGrabIdles(base);
	ReadWalkerRecords();
}

// Maskar's Oblivion Overhaul's zombie token and brain, once a session: the
// forms at MOO's load index, each of the type its ESP gives it - or none.
void FindMoo() {
	if (g_mooLooked) {
		return;
	}
	g_mooLooked = true;
	g_mooLoaded = false;
	g_levelingLoaded = false;
	g_levelingIndex = 0x100;
	g_linkLoaded = false;
	g_obXpLoaded = false;
	g_obXpIndex = 0x100;
	g_mooToken = 0;
	g_mooBrain = 0;
	const UInt32 handler = Read(kDataHandlerPointer);
	const UInt32 count = LooksLikeObject(handler) ? Read(handler + kDataHandlerModCountOffset) : 0;
	UInt32 index = 0x100;
	for (UInt32 i = 0; i < count && i < 0xFF; ++i) {
		const char* name = ModNameAt(i);
		if (name != nullptr && SameModName(name, kMooEsp) && index > 0xFF) {
			index = i;
		}
		if (name != nullptr && SameModName(name, kObXpEsp)) {
			g_obXpLoaded = true;
			g_obXpIndex = i;
		}
		if (name != nullptr && SameModName(name, kLinkEsp)) {
			g_linkLoaded = true;
			g_linkIndex = i;
		}
		if (name != nullptr && SameModName(name, kLevelingEsp)) {
			g_levelingLoaded = true;
			g_levelingIndex = i;
		}
	}
	g_log("Leveling: %s %s; %s %s (NoLevelingXP=%d)", kLevelingEsp,
	      g_levelingLoaded ? "is loaded - a dead walker's Confidence and Aggression go to 0, so it gives no experience"
	                       : "is not loaded",
	      kObXpEsp,
	      g_obXpLoaded ? "is loaded - a dead walker's eight attributes go to 0, so it gives 0 XP" : "is not loaded",
	      g_settings.noLevelingXp ? 1 : 0);
	if (index > 0xFF) {
		g_log("MOO: %s is not loaded - nothing to keep off the walkers, the walkers' MOO looks unused", kMooEsp);
		ConfigureDungeonsMoo(0);
		return;
	}
	g_mooLoaded = true;
	ConfigureDungeonsMoo(MooFormId(index, kMooQuestLocalId));
	const UInt32 token = LookupForm(MooFormId(index, kMooTokenZombieLocalId));
	const UInt32 brain = LookupForm(MooFormId(index, kMooZombieBrainLocalId));
	const UInt32 tokenType = LooksLikeObject(token) ? Read8(token + kFormTypeOffset) : 0;
	const UInt32 brainType = LooksLikeObject(brain) ? Read8(brain + kFormTypeOffset) : 0;
	if (tokenType != kFormTypeClothing || brainType != kFormTypeIngredient) {
		g_log("MOO: %s is mod %02X, but its zombie token %08X (type %02X) and brain %08X (type %02X) are not what "
		      "this plugin read in MOO's ESP - a dead walker keeps them",
		      kMooEsp, index, MooFormId(index, kMooTokenZombieLocalId), tokenType,
		      MooFormId(index, kMooZombieBrainLocalId), brainType);
		return;
	}
	g_mooToken = MooFormId(index, kMooTokenZombieLocalId);
	g_mooBrain = MooFormId(index, kMooZombieBrainLocalId);
	g_log("MOO: %s is mod %02X - a dead walker loses its token %08X and brain %08X (BlockMooResurrect=%d)", kMooEsp,
	      index, g_mooToken, g_mooBrain, g_settings.blockMooResurrect ? 1 : 0);
}

// Every Creature reference of `base` on the process lists, with or without
// a model, wherever it stands; returns how many were written to `out`.
UInt32 CollectWalkerRefs(UInt32 base, UInt32* out, UInt32 most) {
	auto* const manager = reinterpret_cast<void*>(kActorProcessManager);
	using ListFn = void*(__fastcall*)(void* self, void* edx, UInt32 level);
	struct Node {
		void* data;
		Node* next;
	};
	UInt32 count = 0;
	for (UInt32 level = 0; level < 4 && count < most; ++level) {
		auto* node = static_cast<Node*>(reinterpret_cast<ListFn>(kActorListByLevel)(manager, nullptr, level));
		for (UInt32 visited = 0; node != nullptr && visited < 1024 && count < most; ++visited) {
			if (!LooksLikeObject(reinterpret_cast<UInt32>(node))) {
				break;
			}
			const UInt32 actor = reinterpret_cast<UInt32>(node->data);
			node = node->next;
			if (!LooksLikeObject(actor) || Read(actor) != kVtblCreature) {
				continue;
			}
			const UInt32 actorBase = Read(actor + kRefBaseFormOffset);
			if (!LooksLikeObject(actorBase) || Read(actorBase + kFormIdOffset) != base) {
				continue;
			}
			const UInt32 refId = Read(actor + kFormIdOffset);
			bool seen = false;
			for (UInt32 i = 0; i < count; ++i) {
				seen = seen || out[i] == refId;
			}
			if (!seen) {
				out[count++] = refId;
			}
		}
	}
	return count;
}

// The walker just placed on the corpse: the first reference of its base
// that was not there before the PlaceAtMe. 0 while none exists.
UInt32 FindNewWalker(const Swap& swap) {
	UInt32 refs[kSwapKnownMost + 4];
	const UInt32 count = CollectWalkerRefs(swap.walkerBase, refs, kSwapKnownMost + 4);
	return NewWalkerAmong(swap, refs, count);
}

// Every walker of every one of the ESP's bases on the process lists, in one
// walk of them (RiseLogic.h KeepWalkers).
UInt32 CollectWalkersOn(UInt32* out, UInt32 most, UInt32 levels);

// The walkers on the high process list, their IDs and their actors (valid
// this frame): no LookupForm after, the base found by binary search.
UInt32 CollectHighWalkers(UInt32* ids, UInt32* actors, UInt32 most) {
	auto* const manager = reinterpret_cast<void*>(kActorProcessManager);
	using ListFn = void*(__fastcall*)(void* self, void* edx, UInt32 level);
	struct Node {
		void* data;
		Node* next;
	};
	UInt32 n = 0;
	auto* node = static_cast<Node*>(reinterpret_cast<ListFn>(kActorListByLevel)(manager, nullptr, 0));
	for (UInt32 visited = 0; node != nullptr && visited < 1024 && n < most; ++visited) {
		if (!LooksLikeObject(reinterpret_cast<UInt32>(node))) {
			break;
		}
		const UInt32 actor = reinterpret_cast<UInt32>(node->data);
		node = node->next;
		if (!LooksLikeObject(actor) || Read(actor) != kVtblCreature) {
			continue;
		}
		const UInt32 base = Read(actor + kRefBaseFormOffset);
		if (!LooksLikeObject(base) || !IsWalkerBase(g_walkersSorted, g_walkerCount, FormIdOf(base))) {
			continue;
		}
		ids[n] = Read(actor + kFormIdOffset);
		actors[n++] = actor;
	}
	return n;
}

UInt32 CollectAllWalkers(UInt32* out, UInt32 most) { return CollectWalkersOn(out, most, 4); }

// The walkers on the first `levels` process lists (1: the high process list
// only - the one the per-frame walk rule and slow aggression act on;
// 4: all of them).
UInt32 CollectWalkersOn(UInt32* out, UInt32 most, UInt32 levels) {
	auto* const manager = reinterpret_cast<void*>(kActorProcessManager);
	using ListFn = void*(__fastcall*)(void* self, void* edx, UInt32 level);
	struct Node {
		void* data;
		Node* next;
	};
	static UInt32 ids[kKeepWalkersMost];
	static UInt32 bases[kKeepWalkersMost];
	UInt32 n = 0;
	for (UInt32 level = 0; level < levels && level < 4 && n < kKeepWalkersMost; ++level) {
		auto* node = static_cast<Node*>(reinterpret_cast<ListFn>(kActorListByLevel)(manager, nullptr, level));
		for (UInt32 visited = 0; node != nullptr && visited < 1024 && n < kKeepWalkersMost; ++visited) {
			if (!LooksLikeObject(reinterpret_cast<UInt32>(node))) {
				break;
			}
			const UInt32 actor = reinterpret_cast<UInt32>(node->data);
			node = node->next;
			if (!LooksLikeObject(actor) || Read(actor) != kVtblCreature) {
				continue;
			}
			ids[n] = Read(actor + kFormIdOffset);
			bases[n++] = FormIdOf(Read(actor + kRefBaseFormOffset));
		}
	}
	return KeepWalkers(ids, bases, n, g_walkers, g_walkerCount, out, most);
}

// A console line run by xOBSE with the reference as "this" (the proof of
// 2026-10-23, rise-creature-proof.txt: PlaceAtMe, Disable, Kill,
// RemoveAllItems all vanilla).
// [Debug] SampleLine (SamplerLogic.h): a second thread that, while a console
// line of that verb runs, stops the main thread every 200 us and counts its
// instruction pointer and the return addresses on its stack.
HANDLE g_sampleMain = nullptr;
HANDLE g_sampleGo = nullptr;
HANDLE g_sampleDone = nullptr;
UInt32 g_sampleStackBase = 0;
volatile LONG g_sampling = 0;
SampleCounts g_sampleCounts;
SampleCounts g_sampleLeaves;  // the instruction pointers alone: where the time is spent
UInt32 g_sampleLogsLeft = 12;

const UInt8* CodeBefore(UInt32 address) { return reinterpret_cast<const UInt8*>(address - 6); }

void BusyWaitMicros(double micros) {
	LARGE_INTEGER f;
	LARGE_INTEGER a;
	LARGE_INTEGER b;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&a);
	do {
		YieldProcessor();
		QueryPerformanceCounter(&b);
	} while (static_cast<double>(b.QuadPart - a.QuadPart) * 1.0e6 / static_cast<double>(f.QuadPart) < micros);
}

DWORD WINAPI SampleThread(void*) {
	static UInt32 stack[2048];
	for (;;) {
		WaitForSingleObject(g_sampleGo, INFINITE);
		while (InterlockedCompareExchange(&g_sampling, 0, 0) != 0) {
			if (SuspendThread(g_sampleMain) == static_cast<DWORD>(-1)) {
				break;
			}
			CONTEXT ctx = {};
			ctx.ContextFlags = CONTEXT_CONTROL;
			UInt32 words = 0;
			UInt32 eip = 0;
			if (GetThreadContext(g_sampleMain, &ctx) && ctx.Esp != 0 && ctx.Esp < g_sampleStackBase) {
				eip = ctx.Eip;
				words = (g_sampleStackBase - ctx.Esp) / 4;
				words = words < 2048 ? words : 2048;
				std::memcpy(stack, reinterpret_cast<const void*>(ctx.Esp), words * 4);
			}
			ResumeThread(g_sampleMain);
			if (eip != 0) {
				CountSample(g_sampleCounts, eip, stack, words, CodeBefore);
				CountAddress(g_sampleLeaves, eip);
			}
			BusyWaitMicros(200.0);
		}
		SetEvent(g_sampleDone);
	}
}

// Whether `line` is of the verb sampled; the sampler made ready on the first.
bool SampleWanted(const char* line) {
	const char* verb = g_settings.sampleLine;
	if (verb[0] == '\0' || line == nullptr) {
		return false;
	}
	UInt32 n = 0;
	for (; verb[n] != '\0'; ++n) {
		const char a = line[n] >= 'A' && line[n] <= 'Z' ? static_cast<char>(line[n] + 32) : line[n];
		const char b = verb[n] >= 'A' && verb[n] <= 'Z' ? static_cast<char>(verb[n] + 32) : verb[n];
		if (a != b) {
			return false;
		}
	}
	if (line[n] != ' ' && line[n] != '\0') {
		return false;
	}
	if (g_sampleMain == nullptr) {
		if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_sampleMain,
		                     THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0)) {
			g_sampleMain = nullptr;
			return false;
		}
		g_sampleStackBase = __readfsdword(0x04);  // the main thread's NT_TIB StackBase
		g_sampleGo = CreateEventA(nullptr, FALSE, FALSE, nullptr);
		g_sampleDone = CreateEventA(nullptr, FALSE, FALSE, nullptr);
		HANDLE thread = CreateThread(nullptr, 0, SampleThread, nullptr, 0, nullptr);
		if (thread == nullptr) {
			return false;
		}
		CloseHandle(thread);
	}
	return true;
}

// The module and offset of an address outside Oblivion.exe, for the log.
void ModuleOf(UInt32 address, char* out, UInt32 size) {
	HMODULE module = nullptr;
	char path[MAX_PATH] = {};
	if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                        reinterpret_cast<LPCSTR>(address), &module) ||
	    GetModuleFileNameA(module, path, sizeof(path)) == 0) {
		std::snprintf(out, size, "?");
		return;
	}
	const char* name = std::strrchr(path, '\\');
	std::snprintf(out, size, "%s+%X", name != nullptr ? name + 1 : path,
	              address - static_cast<UInt32>(reinterpret_cast<uintptr_t>(module)));
}

void LogSample(const char* line, UInt32 ref, double us) {
	if (g_sampleLogsLeft == 0) {
		return;
	}
	--g_sampleLogsLeft;
	UInt32 top[40] = {};
	UInt32 counts[40] = {};
	const UInt32 n = TopAddresses(g_sampleCounts, top, counts, 40);
	g_log("Sample: \"%s\" on %08X took %.0f us - %u samples, %u addresses (%u lost); seen most (in how many samples):",
	      line, FormIdOf(ref), us, g_sampleCounts.samples, g_sampleCounts.used, g_sampleCounts.lost);
	for (UInt32 k = 0; k < n; ++k) {
		char where[MAX_PATH + 16] = "Oblivion.exe";
		if (!InExeCode(top[k])) {
			ModuleOf(top[k], where, sizeof(where));
		}
		g_log("Sample:   %08X %3u  %s", top[k], counts[k], where);
	}
	const UInt32 leaves = TopAddresses(g_sampleLeaves, top, counts, 20);
	g_log("Sample: where it stood (the instruction pointer, %u places):", g_sampleLeaves.used);
	for (UInt32 k = 0; k < leaves; ++k) {
		char where[MAX_PATH + 16] = "Oblivion.exe";
		if (!InExeCode(top[k])) {
			ModuleOf(top[k], where, sizeof(where));
		}
		g_log("Sample:   %08X %3u  %s", top[k], counts[k], where);
	}
}

// A line ConsoleLogic.h reads carried out by the engine's own calls: no
// script compiled. False: a reference not found.
bool RunDirect(UInt32 ref, const DirectLine& d) {
	if (!LooksLikeObject(ref)) {
		return false;
	}
	if (d.verb == DirectVerb::MoveTo) {
		const UInt32 target = LookupForm(d.targetPlayer ? kPlayerRefId : d.target);
		if (!LooksLikeObject(target)) {
			return false;
		}
		engine::DirectMoveTo(ref, target, d.x, d.y, d.z);
		return true;
	}
	return d.verb == DirectVerb::ModAV && engine::DirectModAV(ref, d.av, d.amount);
}

// [Debug] PoolProbe: the plugin's last console lines, with their frames.
struct ProbeLine {
	UInt32 frame;
	UInt32 ref;
	char text[44];
};
ProbeLine g_probeLines[16] = {};
UInt32 g_probeLineNext = 0;

// The combat guard (CombatGuardLogic.h): a StopCombat this soon after a
// StartCombat on the same actor is held back - sent again by the rule later.
CombatGuard g_combatGuard;
UInt32 g_combatHeldLines = 20;
CombatGaps g_combatGaps;  // the StopCombat lines by their gap, logged as they change
UInt32 g_combatGapsLogged = 0;
float g_combatGapsClock = 0.0f;

bool ConsoleOn(UInt32 ref, const char* line) {
	const CombatVerb verb = CombatVerbOf(line);
	const UInt32 gap = verb == CombatVerb::Stop ? FramesSinceStart(g_combatGuard, FormIdOf(ref), g_frame) : 0;
	const bool allowed = verb == CombatVerb::Other ||
	                     CombatLineAllowed(g_combatGuard, FormIdOf(ref), verb, g_frame, g_settings.combatGuardFrames);
	if (verb == CombatVerb::Stop) {
		CountStopGap(g_combatGaps, gap, allowed);
	}
	if (!allowed) {
		if (g_combatHeldLines > 0) {
			--g_combatHeldLines;
			g_log("Combat guard: \"%s\" on %08X held back - a StartCombat on it %u frame(s) ago, less than %u (frame %u)",
			      line, FormIdOf(ref), gap, g_settings.combatGuardFrames, g_frame);
		}
		return false;
	}
	if (g_settings.poolProbe && line != nullptr) {
		ProbeLine& p = g_probeLines[g_probeLineNext++ % 16];
		p.frame = g_frame;
		p.ref = FormIdOf(ref);
		std::snprintf(p.text, sizeof(p.text), "%s", line);
	}
	DirectLine direct;
	const bool byEngine = ParseDirectLine(line, direct);
	if (g_console == nullptr && !byEngine) {
		return false;
	}
	if (!g_settings.stepTiming) {
		return byEngine ? RunDirect(ref, direct) : g_console->RunScriptLine2(line, reinterpret_cast<void*>(ref), true);
	}
	// Every console line timed (StepTiming): each is a script compiled and
	// run - a part of whichever step sent it; a slow one logged with its text.
	// The lines carried out by the engine's calls counted under their verb
	// with ".direct".
	const bool sample = !byEngine && SampleWanted(line);
	if (sample) {
		g_sampleCounts = SampleCounts{};
		g_sampleLeaves = SampleCounts{};
		InterlockedExchange(&g_sampling, 1);
		SetEvent(g_sampleGo);
	}
	LARGE_INTEGER a;
	LARGE_INTEGER b;
	QueryPerformanceCounter(&a);
	const bool done =
	    byEngine ? RunDirect(ref, direct) : g_console->RunScriptLine2(line, reinterpret_cast<void*>(ref), true);
	QueryPerformanceCounter(&b);
	if (sample) {
		InterlockedExchange(&g_sampling, 0);
		WaitForSingleObject(g_sampleDone, 1000);
	}
	const unsigned long long ticks = static_cast<unsigned long long>(b.QuadPart - a.QuadPart);
	NoteTiming(g_timing, 22, "console", ticks, true);
	NoteConsoleVerb(byEngine ? (direct.verb == DirectVerb::MoveTo ? "MoveTo.direct" : "ModAV.direct") : line, ticks);
	++g_consoleLines;
	if (g_qpcFrequency == 0) {
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		g_qpcFrequency = static_cast<unsigned long long>(f.QuadPart);
	}
	const double us = TimingMicros(ticks, g_qpcFrequency);
	if (sample) {
		LogSample(line, ref, us);
	}
	if (g_slowConsoleLogsLeft > 0) {
		if (us >= 300.0) {
			--g_slowConsoleLogsLeft;
			g_log("Timing: %s line \"%s\" on %08X took %.0f us", byEngine ? "direct" : "console", line, FormIdOf(ref),
			      us);
		}
	}
	return done;
}

}  // namespace

void NoteRaised(UInt32 ref, const char* how) {
	if (LooksLikeObject(ref)) {
		WatchStand(g_stand, FormIdOf(ref), how, GetTickCount());
	}
}

namespace {

// The engine's own raise of the person himself, as the console's "resurrect
// 1" does it: Actor's virtual at vtable+0x20C with (1, has3D, animate=1) -
// the get-up animation, the inventory kept. With CloneBase the reference
// points at a clone of its base first, so the engine rebuilds him from the
// record that will carry the zombie race (4.1 step 3) - and with ZombieRace
// the clone's race is the ESP's Walker race before the raise.
void RaiseAsSelf(UInt32 refId) {
	const UInt32 ref = LookupForm(refId);
	if (!LooksLikeObject(ref) || !IsActor(ref)) {
		g_log("Rise: %08X is gone, nobody gets up", refId);
		return;
	}
	if (!IsDead(ref)) {
		g_log("Rise: %08X is alive already", refId);
		return;
	}
	const UInt32 fn = Read(Read(ref) + kActorVtableResurrect);
	if (fn < kTextStart || fn >= kTextEnd) {
		g_log("Rise: %08X has no Resurrect at vtable+0x20C (%08X), left down", refId, fn);
		return;
	}
	bool lookWanted = false;
	if (g_settings.cloneBase && !IsWalkerRef(ref)) {
		const UInt32 base = Read(ref + kRefBaseFormOffset);
		const UInt32 clone = LooksLikeObject(base) ? CloneBaseRecord(base) : 0;
		if (clone != 0) {
			*reinterpret_cast<UInt32*>(ref + kRefBaseFormOffset) = clone;
			g_log("Rise: %08X now stands on base %08X (was %08X)", refId, FormIdOf(clone), FormIdOf(base));
			if (g_settings.zombieRace) {
				const UInt32 race = FindZombieRace();
				if (race != 0) {
					const UInt32 before = Read(clone + kNpcRacePointerOffset);
					*reinterpret_cast<UInt32*>(clone + kNpcRacePointerOffset) = race;
					g_log("Rise: the clone's race set to %08X (was %08X)", FormIdOf(race), FormIdOf(before));
					lookWanted = true;
				}
			}
		}
	}
	const UInt32 has3D = Read(ref + kRefNiNodeOffset) != 0 ? 1u : 0u;
	using ResurrectFn = void(__fastcall*)(void* self, void* edx, UInt32 one, UInt32 withModel, UInt32 animate);
	reinterpret_cast<ResurrectFn>(fn)(reinterpret_cast<void*>(ref), nullptr, 1, has3D, 1);
	NoteRaised(ref, IsWalkerRef(ref) ? "a walker up again" : "the person himself");
	if (const UInt8 team = TakeRisenTeam(g_risenTeams, refId)) {
		NoteNecroTeam(refId, team);
		g_log("Rise: %08X gets up a walker of the necromancers' team %u", refId, team);
	}
	g_risen = RisenWatch{};
	g_risen.refId = refId;
	g_risen.startMs = GetTickCount();
	g_risen.x = FloatAt(ref + kRefPositionOffset);
	g_risen.y = FloatAt(ref + kRefPositionOffset + 4);
	g_risen.z = FloatAt(ref + kRefPositionOffset + 8);
	g_risen.lookWanted = lookWanted;
	g_risenWatching = true;
	g_log("Rise: %08X (base %08X) gets up at %.0f %.0f %.0f, still dead to the engine: %d; %u waiting", refId,
	      FormIdOf(Read(ref + kRefBaseFormOffset)), g_risen.x, g_risen.y, g_risen.z, IsDead(ref) ? 1 : 0,
	      g_list.count);
}

// A due rise: as a walker (the creature path, 4.1) when the ESP's walkers
// are there and the console interface too - the walker is asked for on the
// corpse and the swap in flight takes it from there (StepSwapInFlight);
// xOBSE's answer to the line is no success flag (the harness read 0 for
// every placeatme that placed), the walker's appearance within
// kSwapFindSeconds is. Otherwise the person himself gets up.
void Raise(UInt32 refId) {
	const UInt32 ref = LookupForm(refId);
	if (!LooksLikeObject(ref) || !IsActor(ref)) {
		g_log("Rise: %08X is gone, nobody gets up", refId);
		return;
	}
	if (!IsDead(ref)) {
		g_log("Rise: %08X is alive already", refId);
		return;
	}
	if (IsWalkerRef(ref)) {
		RaiseAsSelf(refId);
		return;
	}
	if (g_settings.asCreature) {
		FindWalkers();
		FindMoo();
		UInt32 raceId = 0;
		const UInt32 base = Read(ref + kRefBaseFormOffset);
		if (LooksLikeObject(base) && Read8(base + kFormTypeOffset) == kFormTypeNpc) {
			const UInt32 race = Read(base + kNpcRacePointerOffset);
			raceId = LooksLikeObject(race) ? Read(race + kFormIdOffset) : 0;
		}
		static UInt32 candidates[2 * kWalkerCount];
		const UInt32 candidateCount =
			RiseCandidates(g_walkers, g_walkerFamilies, g_walkerHeadless, g_walkerCount, raceId, g_mooLoaded, candidates,
			               SpawnsHeadless(g_settings.end.dieOnlyBeheaded));
		const UInt32 walker = PickWalker(candidates, candidateCount, NextRandom());
		if (walker != 0 && g_console != nullptr && !g_swap.active) {
			char line[64];
			std::snprintf(line, sizeof(line), "PlaceAtMe %08X 1 0 0", walker);
			g_swap = Swap{};
			UInt32 before[kSwapKnownMost];
			NoteKnownWalkers(g_swap, before, CollectWalkerRefs(walker, before, kSwapKnownMost));
			const bool answer = ConsoleOn(ref, line);
			g_swap.active = true;
			g_swap.corpseId = refId;
			g_swap.walkerBase = walker;
			g_swap.x = FloatAt(ref + kRefPositionOffset);
			g_swap.y = FloatAt(ref + kRefPositionOffset + 4);
			g_swap.z = FloatAt(ref + kRefPositionOffset + 8);
			g_log("Rise: %08X (base %08X, race %08X) - walker %08X, one of %u looks for him (MOO %d), asked for at "
			      "%.0f %.0f %.0f (xOBSE answered %d, %u of that base known before); %u waiting",
			      refId, FormIdOf(Read(ref + kRefBaseFormOffset)), raceId, walker, candidateCount, g_mooLoaded ? 1 : 0,
			      g_swap.x, g_swap.y, g_swap.z, answer ? 1 : 0, g_swap.knownCount, g_list.count);
			return;
		}
		if (walker != 0 && g_swap.active) {
			if (Requeue(g_list, refId, FormIdOf(Read(ref + kRefBaseFormOffset)), 2.0f)) {
				g_log("Rise: a swap is still in flight, %08X waits 2 s more", refId);
				return;
			}
			g_log("Rise: a swap is still in flight and the list is full, %08X gets up as himself", refId);
		} else if (walker != 0) {
			g_log("Rise: no console interface for the walker, %08X gets up as himself", refId);
		}
	}
	RaiseAsSelf(refId);
}

// The get-up, measured: the engine's dead flag and the first step off the
// spot, in milliseconds after the Resurrect.
// [Debug] CombatTrace (CombatTraceLogic.h): four times a second, each living actor
// within 4000 units of the player whose combat target changed (vtable
// +0x338, Horde.cpp ActorCombatTargetId) - a harness's look at who fights whom.
void StepCombatTrace(float dt) {
	static CombatTrace trace;
	static float clock = 0.0f;
	if (!g_settings.combatTrace || g_log == nullptr) {
		return;
	}
	clock += dt;
	if (clock < 0.25f) {
		return;
	}
	clock = 0.0f;
	static UInt32 actors[1024];
	const UInt32 count = ActorsOnHighList(actors, 1024);
	for (UInt32 i = 0; i < count; ++i) {
		const UInt32 actor = actors[i];
		const UInt32 id = FormIdOf(actor);
		const float d = DistanceFromPlayer(actor);
		if (id == kPlayerRefId || d < 0.0f || d > 4000.0f || IsDead(actor)) {
			continue;
		}
		const UInt32 target = ActorCombatTargetId(id);
		if (!CombatTargetChanged(trace, id, target)) {
			continue;
		}
		const UInt32 base = Read(actor + kRefBaseFormOffset);
		const UInt32 targetRef = target != 0 ? LookupForm(target) : 0;
		const UInt32 targetBase = LooksLikeObject(targetRef) ? Read(targetRef + kRefBaseFormOffset) : 0;
		g_log("Combat: %08X (base %08X) now fights %08X (base %08X)", id, LooksLikeObject(base) ? FormIdOf(base) : 0u,
		      target, LooksLikeObject(targetBase) ? FormIdOf(targetBase) : 0u);
	}
}

void StepRisenWatch() {
	const UInt32 ref = LookupForm(g_risen.refId);
	if (!LooksLikeObject(ref) || !IsActor(ref)) {
		g_log("Risen: %08X is gone, the watch ends", g_risen.refId);
		g_risenWatching = false;
		return;
	}
	const UInt32 now = GetTickCount();
	const float lookSeconds = g_settings.lookAfterSeconds < 0.0f ? 0.0f : g_settings.lookAfterSeconds;
	const UInt32 events = walkers::StepRisenWatch(g_risen, IsDead(ref), FloatAt(ref + kRefPositionOffset),
	                                              FloatAt(ref + kRefPositionOffset + 4),
	                                              FloatAt(ref + kRefPositionOffset + 8), now,
	                                              static_cast<UInt32>(lookSeconds * 1000.0f));
	if (events & kRisenAlive) {
		g_log("Risen: %08X counted alive %u ms after the Resurrect", g_risen.refId, now - g_risen.startMs);
	}
	if (events & kRisenMoved) {
		g_log("Risen: %08X first off the spot %u ms after the Resurrect", g_risen.refId, now - g_risen.startMs);
	}
	if (events & kRisenLook) {
		// xOBSE's Update3D on the reference: Set3D(0), then the model
		// loader's queue builds him anew from his base - the clone with the
		// Walker race (rise-zombie-race.txt run 2: the skin followed).
		if (g_console == nullptr) {
			g_log("Risen: %08X keeps his old look - no console interface for Update3D", g_risen.refId);
		} else {
			const bool answer = g_console->RunScriptLine2("Update3D", reinterpret_cast<void*>(ref), true);
			g_log("Risen: %08X built anew from his base (Update3D handed to xOBSE, answer %d) %u ms after the Resurrect",
			      g_risen.refId, answer ? 1 : 0, now - g_risen.startMs);
		}
	}
	if (events & kRisenDone) {
		g_log("Risen: the watch on %08X ends after %u ms (alive seen %d, moved %d)", g_risen.refId,
		      now - g_risen.startMs, g_risen.aliveSeen ? 1 : 0, g_risen.moveSeen ? 1 : 0);
		g_risenWatching = false;
	}
}

// xOBSE's RegisterEvent says no while its event manager holds no event
// infos yet - at the plugins' load it does not (the run of 2026-10-23 17:41:
// "refused the OnDeath handler"), so the frame tick asks again until it takes.
bool TryRegisterDeath() {
	++g_registerTries;
	if (!g_events->RegisterEvent("OnDeath", &OnDeath, nullptr, nullptr, nullptr)) {
		if (g_registerTries == 1) {
			g_log("xOBSE refused the OnDeath handler at load (its event manager is not up yet): asked again "
			      "every frame");
		}
		return false;
	}
	g_deathWatchOn = true;
	g_log("Death watch on (the OnDeath handler taken at try %u)", g_registerTries);
	g_hitWatchOn = g_events->RegisterEvent("OnHit", &OnHit, nullptr, nullptr, nullptr);
	g_log("Hit watch %s (the OnHit handler, for NoSkillGain, the grab and the noise)", g_hitWatchOn ? "on" : "REFUSED");
	const bool activate = g_events->RegisterEvent("OnActivate", &OnActivate, nullptr, nullptr, nullptr);
	g_log("Activate watch %s (OnActivate, the disguise 4.20.1)", activate ? "on" : "REFUSED");
	g_castWatchOn = g_events->RegisterEvent("OnSpellCast", &OnCast, nullptr, nullptr, nullptr);
	const bool scrolls = g_events->RegisterEvent("OnScrollCast", &OnCast, nullptr, nullptr, nullptr);
	g_log("Cast watch %s, scrolls %s (OnSpellCast, OnScrollCast - the noise, 4.20.2)", g_castWatchOn ? "on" : "REFUSED",
	      scrolls ? "on" : "REFUSED");
	const bool magic = g_events->RegisterEvent("OnMagicEffectHit", &OnMagicHit, nullptr, nullptr, nullptr);
	const bool damage = g_events->RegisterEvent("OnHealthDamage", &OnHealthDamage, nullptr, nullptr, nullptr);
	g_log("Headshot watch: magic %s, damage %s (OnMagicEffectHit, OnHealthDamage - 4.17b); arrows %d, bolts %d "
	      "(within %.0f units of the head), overkill %d, fire %d (%.1f s)",
	      magic ? "on" : "REFUSED", damage ? "on" : "REFUSED", g_settings.headshots.arrows ? 1 : 0,
	      g_settings.headshots.bolts ? 1 : 0, g_settings.headshots.headRadius, g_settings.headshots.overkill ? 1 : 0,
	      g_settings.headshots.fire ? 1 : 0, g_settings.headshots.fireSeconds);
	InstallSkillHook();
	return true;
}

// The two change places in one frame: the corpse hidden, the walker shown
// lying where it was laid, the man's items on it.
unsigned long long QpcNow();

void RevealSwap() {
	const UInt32 corpse = LookupForm(g_swap.corpseId);
	const UInt32 zombie = LookupForm(g_swap.zombieId);
	Vec3 corpsePelvis{};
	Vec3 corpseHead{};
	if (!g_settings.hideCorpseAtPose && PelvisAndHead(corpse, &corpsePelvis, &corpseHead)) {
		// Where the corpse lies as it goes: against the pose's reading, whether
		// the walker pushed it - or, kept apart, whether it sank.
		g_log("Pose: the corpse at the reveal - pelvis at %.0f %.0f %.0f, head at %.0f %.0f %.0f", corpsePelvis.x,
		      corpsePelvis.y, corpsePelvis.z, corpseHead.x, corpseHead.y, corpseHead.z);
	}
	const bool hidden = g_settings.hideCorpseAtPose || (LooksLikeObject(corpse) && ConsoleOn(corpse, "Disable"));
	const bool shown = LooksLikeObject(zombie) && ConsoleOn(zombie, "SetActorAlpha 1");
	bool moved = false;
	if (LooksLikeObject(corpse) && LooksLikeObject(zombie) && g_swap.corpseId != g_swap.zombieId) {
		char line[64];
		std::snprintf(line, sizeof(line), "RemoveAllItems %08X", g_swap.zombieId);
		moved = ConsoleOn(corpse, line);
	}
	Vec3 pelvis{};
	Vec3 head{};
	if (PelvisAndHead(zombie, &pelvis, &head)) {
		g_log("Pose: shown - the walker's pelvis at %.0f %.0f %.0f, head at %.0f %.0f %.0f", pelvis.x, pelvis.y,
		      pelvis.z, head.x, head.y, head.z);
	}
	g_log("Swap: walker %08X lies at %.0f %.0f %.0f in the place of %08X - the corpse hidden (%d), the walker "
	      "shown (%d), the items moved over (%d) [tick %llu]",
	      g_swap.zombieId, LooksLikeObject(zombie) ? FloatAt(zombie + kRefPositionOffset) : 0.0f,
	      LooksLikeObject(zombie) ? FloatAt(zombie + kRefPositionOffset + 4) : 0.0f,
	      LooksLikeObject(zombie) ? FloatAt(zombie + kRefPositionOffset + 8) : 0.0f, g_swap.corpseId,
	      hidden ? 1 : 0, shown ? 1 : 0, moved ? 1 : 0, QpcNow());
}

// The QueryPerformanceCounter now, for the swap's log lines: the harness's
// marks carry the same clock ("tick"), so a recording of the game's sound
// lines up with the swap (Wine's QPC is CLOCK_MONOTONIC in 100 ns units).
unsigned long long QpcNow() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return static_cast<unsigned long long>(now.QuadPart);
}

// The sound lists the walker's death sound is drawn from (SoundLogic.h); 0
// when its base is no creature or the engine's GetSound is not the game's own.
constexpr UInt32 kCreatureGetSound = 0x0051CEC0;  // thiscall(creature, type), ret 4
constexpr UInt8 kCreatureGetSoundBytes[8] = {0x8B, 0x41, 0x28, 0xC1, 0xE8, 0x08, 0xA8, 0x01};

bool GetSoundIsTheGames() {
	return std::memcmp(reinterpret_cast<const void*>(kCreatureGetSound), kCreatureGetSoundBytes,
	                   sizeof(kCreatureGetSoundBytes)) == 0;
}

UInt32 DeathSoundListsOf(UInt32 actor) {
	const UInt32 base = LooksLikeObject(actor) ? Read(actor + kRefBaseFormOffset) : 0;
	if (!LooksLikeObject(base) || Read8(base + kFormTypeOffset) != kFormTypeCreature || !GetSoundIsTheGames()) {
		return 0;
	}
	const UInt32 lists = SoundListsOf(base, [](UInt32 address) { return LooksLikeObject(address & ~3u) ? Read(address) : 0u; });
	return LooksLikeObject(lists) ? lists : 0;
}

// The sound of `type` the engine would draw for the actor now - its own
// GetSound, the dice included; 0 when it draws none or it is no SOUN.
UInt32 DrawnSoundId(UInt32 actor, UInt32 type) {
	const UInt32 base = Read(actor + kRefBaseFormOffset);
	using GetSoundFn = UInt32(__fastcall*)(void* creature, void* edx, UInt32 type);
	const UInt32 sound = reinterpret_cast<GetSoundFn>(kCreatureGetSound)(reinterpret_cast<void*>(base), nullptr, type);
	return LooksLikeObject(sound) && Read8(sound + kFormTypeOffset) == kFormTypeSound ? FormIdOf(sound) : 0;
}

// The swap in flight, one frame: the walker's reference is made unseen and
// killed the moment its model exists (before its AI takes a step); its
// ragdoll settles unseen where the man lies, DropSeconds later the two
// change places - the corpse hidden, the walker shown, the items over - and
// LieSeconds after that the walker gets up from there.
void StepSwapInFlight(float dt) {
	UInt32 found = 0;
	bool has3D = false;
	if (g_swap.stage == SwapStage::Placed) {
		found = FindNewWalker(g_swap);
	} else if (g_swap.stage == SwapStage::Loading) {
		const UInt32 zombie = LookupForm(g_swap.zombieId);
		has3D = LooksLikeObject(zombie) && Read(zombie + kRefNiNodeOffset) != 0;
	}
	const UInt32 events =
		StepSwap(g_swap, dt, found, has3D, g_settings.dropSeconds < 0.0f ? 0.0f : g_settings.dropSeconds,
		         MatchCorpseFrom(g_settings.matchCorpse) == MatchCorpse::Pose && g_settings.settleSeconds > 0.0f
		             ? g_settings.settleSeconds
		             : 0.0f,
		         g_settings.lieSeconds < 0.0f ? 0.0f : g_settings.lieSeconds);
	// Noted before its kill below: NoLoot never takes a risen walker.
	NoteRisen(g_risenSet, g_swap.zombieId);
	if (g_swap.zombieId != 0) {
		if (const UInt8 team = TakeRisenTeam(g_risenTeams, g_swap.corpseId)) {
			NoteNecroTeam(g_swap.zombieId, team);
			g_log("Rise: walker %08X in %08X's place - a walker of the necromancers' team %u", g_swap.zombieId,
			      g_swap.corpseId, team);
		}
	}
	// The corpse out of the walker's way: before the walker is dropped onto
	// it below, and each frame after until it takes.
	if (ApartDue(g_settings.keepCorpseApart, g_swap.stage, g_apartWalker == g_swap.zombieId)) {
		const ApartReport apart = KeepCorpseApart(LookupForm(g_swap.zombieId), LookupForm(g_swap.corpseId));
		if (apart.done) {
			g_apartWalker = g_swap.zombieId;
			g_log("Apart: the corpse %08X's %u ragdoll bodies moved into walker %08X's collision group %04X, part 0 - "
			      "the two cannot meet (%u walker bodies read, %.0f us)",
			      g_swap.corpseId, apart.corpseBodies, g_swap.zombieId, apart.group, apart.walkerBodies,
			      apart.microseconds);
		} else if (g_apartRefusedFor != g_swap.zombieId) {
			g_apartRefusedFor = g_swap.zombieId;
			g_log("Apart: not yet for walker %08X - %s (asked again each frame until the two change places)",
			      g_swap.zombieId, apart.refused);
		}
	}
	if (events == kSwapFound) {
		const UInt32 zombie = LookupForm(g_swap.zombieId);
		g_log("Swap: walker %08X exists on %08X (model %s) - waiting for its model before the kill [tick %llu]",
		      g_swap.zombieId, g_swap.corpseId,
		      LooksLikeObject(zombie) && Read(zombie + kRefNiNodeOffset) != 0 ? "there" : "loading", QpcNow());
	} else if (events == kSwapDropUnseen) {
		// Killed in the frame its model appears: a kill before that left a
		// "dead" walker sliding at walking speed (the trace of 2026-10-24
		// 07:10, 400 units/s in a line), one after a few frames lets it take
		// a step. Unseen first (SetActorAlpha 0, the CS wiki's "0.0 meaning
		// fully transparent"): its fall onto the spot is nobody's to see.
		const UInt32 zombie = LookupForm(g_swap.zombieId);
		const bool unseen = LooksLikeObject(zombie) && ConsoleOn(zombie, "SetActorAlpha 0");
		// Outdoors the engine places the walker away from the corpse (the
		// run of 2026-10-24 07:25: 670 units off on a slope; the hall's flat
		// floor keeps it on the spot): onto the corpse first, then the kill.
		char moveLine[64];
		std::snprintf(moveLine, sizeof(moveLine), "MoveTo %08X", g_swap.corpseId);
		const float bx = LooksLikeObject(zombie) ? FloatAt(zombie + kRefPositionOffset) : 0.0f;
		const float by = LooksLikeObject(zombie) ? FloatAt(zombie + kRefPositionOffset + 4) : 0.0f;
		const bool movedOnto = LooksLikeObject(zombie) && ConsoleOn(zombie, moveLine);
		g_log("Swap: walker %08X placed at %.0f %.0f, the corpse at %.0f %.0f - unseen (%d), moved onto it (%d)",
		      g_swap.zombieId, bx, by, g_swap.x, g_swap.y, unseen ? 1 : 0, movedOnto ? 1 : 0);
		// Its death unheard (SoundLogic.h): the sound it would make drawn now
		// for its get-up, its death list emptied for this one Kill and put
		// back - the engine's death plays a creature's sound inside the call.
		const UInt32 lists = DeathSoundListsOf(zombie);
		const UInt32 slot = g_settings.holdDeathSound ? DeathListSlot(lists) : 0;
		g_getUpSound = slot != 0 ? DrawnSoundId(zombie, kCreatureSoundDeath) : 0;
		const UInt32 heldList = slot != 0 ? Read(slot) : 0;
		if (slot != 0) {
			*reinterpret_cast<UInt32*>(slot) = 0;
		}
		const bool killed = LooksLikeObject(zombie) && ConsoleOn(zombie, "Kill");
		if (slot != 0) {
			*reinterpret_cast<UInt32*>(slot) = heldList;
		}
		g_log("Swap: walker %08X dies unheard - %s; its sound for the get-up: %08X [tick %llu]", g_swap.zombieId,
		      slot != 0                       ? "its death list held back for the kill"
		      : !g_settings.holdDeathSound    ? "the death sound left to the engine (HoldDeathSound=0)"
		                                      : "no sound lists found, so none held back",
		      g_getUpSound, QpcNow());
		g_log("Swap: walker %08X's model is there after %.1f s at %.0f %.0f %.0f - killed (%d), dead now %d, the "
		      "corpse %08X still lying",
		      g_swap.zombieId, g_swap.seconds, LooksLikeObject(zombie) ? FloatAt(zombie + kRefPositionOffset) : 0.0f,
		      LooksLikeObject(zombie) ? FloatAt(zombie + kRefPositionOffset + 4) : 0.0f,
		      LooksLikeObject(zombie) ? FloatAt(zombie + kRefPositionOffset + 8) : 0.0f, killed ? 1 : 0,
		      LooksLikeObject(zombie) && IsActor(zombie) && IsDead(zombie) ? 1 : 0, g_swap.corpseId);
	} else if (events == kSwapPose || events == kSwapPlace) {
		// Laid into the corpse's place (MatchCorpse=1) or pose (2) while still
		// unseen. With 1 the reveal waits a frame for the nodes to follow the
		// bodies. With 2 the pose settles SettleSeconds, then the settled body
		// is moved and turned onto the corpse's place and shown at once
		// (kSwapPlace).
		static bool s_logged = false;
		// The corpse's spine and head at the pose: the settled walker's later
		// placement goes there, whether the corpse still lies or not.
		static Vec3 s_pivot{};
		static Vec3 s_head{};
		static bool s_target = false;
		const MatchCorpse setting = MatchCorpseFrom(g_settings.matchCorpse);
		const MatchCorpse mode = events == kSwapPlace ? MatchCorpse::Place : setting;
		const PoseReport pose = MatchWalkerToCorpse(LookupForm(g_swap.zombieId), LookupForm(g_swap.corpseId), mode,
		                                            !s_logged, g_log, events == kSwapPlace && s_target ? &s_pivot : nullptr,
		                                            events == kSwapPlace && s_target ? &s_head : nullptr);
		s_logged = s_logged || pose.bodies > 0;
		if (events == kSwapPose) {
			s_target = pose.corpseRead;
			s_pivot = pose.corpsePivot;
			s_head = pose.corpseHead;
			if (g_settings.hideCorpseAtPose) {
				// The test switch: the corpse gone in the frame the walker is laid,
				// before the next physics step - the two cannot collide.
				const UInt32 corpse = LookupForm(g_swap.corpseId);
				const bool hidden = LooksLikeObject(corpse) && ConsoleOn(corpse, "Disable");
				g_log("Swap: the corpse %08X hidden right after the walker was laid (HideCorpseAtPose, %d)",
				      g_swap.corpseId, hidden ? 1 : 0);
			}
		}
		g_log("Swap: walker %08X %s %08X (MatchCorpse=%u) - %u bodies: %u turned as the corpse's bones, %u carried "
		      "along, %u moved and turned whole%s, %u left; %.0f us [tick %llu]",
		      g_swap.zombieId,
		      events == kSwapPlace ? "settled, now moved onto the place of"
		                           : (mode == MatchCorpse::Pose ? "laid into the pose of" : "laid into the place of"),
		      g_swap.corpseId, static_cast<UInt32>(g_settings.matchCorpse), pose.bodies, pose.copied, pose.carried,
		      pose.placed, pose.planOk ? "" : " (no pelvis to go by)", pose.left, pose.microseconds, QpcNow());
		if (events == kSwapPlace || mode != MatchCorpse::Pose) {
			Vec3 pelvis{};
			Vec3 head{};
			if (PelvisAndHead(LookupForm(g_swap.zombieId), &pelvis, &head)) {
				g_log("Pose: before the move - the walker's pelvis at %.0f %.0f %.0f, head at %.0f %.0f %.0f", pelvis.x,
				      pelvis.y, pelvis.z, head.x, head.y, head.z);
			}
		}
		if (events == kSwapPlace) {
			// The settled walker placed: the two change places in this frame,
			// before the next physics step - the corpse lying on would push it.
			RevealSwap();
		}
	} else if (events == kSwapReveal) {
		RevealSwap();
	} else if (events == kSwapGaveUp) {
		g_log("Swap: no walker %08X appeared on %08X within %.0f s - he gets up as himself", g_swap.walkerBase,
		      g_swap.corpseId, kSwapFindSeconds);
		RaiseAsSelf(g_swap.corpseId);
	} else if (events == kSwapAbandon) {
		const UInt32 zombie = LookupForm(g_swap.zombieId);
		const bool hidden = LooksLikeObject(zombie) && ConsoleOn(zombie, "Disable");
		g_log("Swap: walker %08X's model never came within %.0f s - the walker hidden (%d), %08X gets up as himself",
		      g_swap.zombieId, kSwapLoadSeconds, hidden ? 1 : 0, g_swap.corpseId);
		RaiseAsSelf(g_swap.corpseId);
	} else if (events == kSwapRaise) {
		const UInt32 zombie = LookupForm(g_swap.zombieId);
		if (!LooksLikeObject(zombie) || !IsActor(zombie)) {
			g_log("Swap: walker %08X is gone before the raise", g_swap.zombieId);
			return;
		}
		if (!IsDead(zombie)) {
			g_log("Swap: walker %08X is alive at the raise, at %.0f %.0f %.0f - left as it is, no raise", g_swap.zombieId,
			      FloatAt(zombie + kRefPositionOffset), FloatAt(zombie + kRefPositionOffset + 4),
			      FloatAt(zombie + kRefPositionOffset + 8));
			return;
		}
		const UInt32 fn = Read(Read(zombie) + kActorVtableResurrect);
		if (fn < kTextStart || fn >= kTextEnd) {
			g_log("Swap: walker %08X has no Resurrect at vtable+0x20C, left down", g_swap.zombieId);
			return;
		}
		Vec3 pelvis{};
		Vec3 head{};
		if (PelvisAndHead(zombie, &pelvis, &head)) {
			g_log("Pose: at the raise - the walker's pelvis at %.0f %.0f %.0f, head at %.0f %.0f %.0f", pelvis.x,
			      pelvis.y, pelvis.z, head.x, head.y, head.z);
		}
		const UInt32 withModel = Read(zombie + kRefNiNodeOffset) != 0 ? 1u : 0u;
		using ResurrectFn = void(__fastcall*)(void* self, void* edx, UInt32 one, UInt32 withModel, UInt32 animate);
		reinterpret_cast<ResurrectFn>(fn)(reinterpret_cast<void*>(zombie), nullptr, 1, withModel, 1);
		NoteRaised(zombie, "the swap's walker");
		g_risen = RisenWatch{};
		g_risen.refId = g_swap.zombieId;
		g_risen.startMs = GetTickCount();
		g_risen.x = FloatAt(zombie + kRefPositionOffset);
		g_risen.y = FloatAt(zombie + kRefPositionOffset + 4);
		g_risen.z = FloatAt(zombie + kRefPositionOffset + 8);
		g_risenWatching = true;
		g_log("Swap: walker %08X gets up at %.0f %.0f %.0f where %08X lay", g_swap.zombieId, g_risen.x, g_risen.y,
		      g_risen.z, g_swap.corpseId);
		const UInt32 soundRoll = NextRandom() % 100;
		if (GetUpSoundDue(g_settings.soundAtGetUpPercent, g_getUpSound, soundRoll)) {
			char line[48];
			std::snprintf(line, sizeof(line), "PlaySound3D %08X", g_getUpSound);
			const bool played = ConsoleOn(zombie, line);
			g_log("Swap: walker %08X makes the sound held back at its death as it gets up (%s, answered %d; roll %u "
			      "under %u) [tick %llu]",
			      g_swap.zombieId, line, played ? 1 : 0, soundRoll, g_settings.soundAtGetUpPercent, QpcNow());
		} else if (g_getUpSound != 0) {
			g_log("Swap: walker %08X gets up silent this time (roll %u, SoundAtGetUpPercent=%u)", g_swap.zombieId,
			      soundRoll, g_settings.soundAtGetUpPercent);
		}
		g_getUpSound = 0;
	}
}

// Every main-loop pass (xOBSE's task queue): the waiting clocks run by the
// engine's frame seconds for those in the world; a loading screen's frame
// (a second or more) counts nothing.
// The walkers walk (4.4): every frame, for every walker creature with a high
// process, a run in its movement flags becomes a walk. No engine byte is
// patched - OBVR reroutes the HighProcess flag setters for its slow
// approach and refuses to when they are not the game's own, so the plugin
// writes the flags its AI left, once a frame. Each walker's ground speed is
// measured and logged every two seconds, the proof of the walk.
constexpr UInt32 kMovementFlagsOffset = 0x1FC;  // HighProcess
constexpr UInt32 kMobileProcessOffset = 0x058;  // MobileObject::process
constexpr UInt32 kProcessLevelSlot = 0x08;      // BaseProcess virtual: 0 for a high process

struct WalkerSeen {
	UInt32 refId = 0;
	float x = 0.0f;
	float y = 0.0f;
	float speed = 0.0f;
	UInt32 turned = 0;
	bool have = false;
};
WalkerSeen g_seen[16];
float g_walkLogSeconds = 0.0f;
// All walkers' runs turned to walks since the last summary, and the
// summaries still to log this session.
UInt32 g_walkTurned = 0;
UInt32 g_walkSummariesLeft = 300;
// The per-walker lines: some for a look, then none (2026-11-13: 60 walkers
// wrote 30 lines a second for as long as the game ran).
UInt32 g_walkLinesLeft = 200;
// The walkers met outside a chapel this session, and those taken out of
// one (AvoidChapels, SpawnedInChapel).
std::unordered_set<UInt32> g_seenOutside;
std::unordered_set<UInt32> g_banished;

// A live walker made in a chapel: disabled, as the swap hides a corpse.
bool StepChapel(UInt32 actor, UInt32 refId) {
	// Once met outside it can never count as made in a chapel
	// (SpawnedInChapel): no cell read again (2026-11-13, StepTiming).
	if (g_seenOutside.count(refId) != 0) {
		return false;
	}
	const char* cellId = nullptr;
	UInt32 owner = 0;
	CellFacts(actor, &cellId, &owner);
	const bool inChapel = IsChapelCell(cellId, owner);
	if (!inChapel) {
		g_seenOutside.insert(refId);
		return false;
	}
	if (!SpawnedInChapel(g_settings.avoidChapels, inChapel, g_seenOutside.count(refId) != 0,
	                     g_banished.count(refId) != 0)) {
		return false;
	}
	const bool hidden = ConsoleOn(actor, "Disable");
	g_banished.insert(refId);
	g_log("Chapel: walker %08X made in %s (owned by %08X) - taken out of the world (Disable handed to xOBSE: %d)",
	      refId, cellId != nullptr ? cellId : "-", owner, hidden ? 1 : 0);
	return true;
}

UInt32 HighProcessOf(UInt32 actor);
bool GettingUpNow(UInt32 ref);

// The walker records' held values (LevelingLogic.h kHeldValues): the hold's
// SetAV on a dead walker writes the creature record that every walker of
// that base shares (measured 2026-11-08, leveling-rise-again.txt). Each
// frame the record gets its values back (RecordValueBack) once the leveling
// mods have counted the kill, and its aggression is what the slow
// aggression wants (4.21, RecordAggression).
struct WalkerRecord {
	UInt32 atStart[kHeldValueCount];
	UInt32 lastGood[kHeldValueCount];
};
WalkerRecord g_records[kWalkerCount] = {};
bool g_recordsRead = false;
int g_slowApplied = -1;  // -1 not yet, else the setting last logged
UInt32 g_recordLogsLeft = 32;
NearTracker g_near;
float g_nearClock = 0.0f;
UInt32 g_nearLogsLeft = 64;

UInt32 RecordValue(UInt32 base, const HeldValue& value) {
	return value.recordSize == 4 ? Read(base + value.recordOffset) : Read8(base + value.recordOffset);
}

void WriteRecordValue(UInt32 base, const HeldValue& value, UInt32 v) {
	if (value.recordSize == 4) {
		*reinterpret_cast<UInt32*>(base + value.recordOffset) = v;
	} else {
		*reinterpret_cast<UInt8*>(base + value.recordOffset) = static_cast<UInt8>(v > 255 ? 255 : v);
	}
}

// At the main menu, before any save is loaded: the records as the ESP has them.
void ReadWalkerRecords() {
	for (UInt32 w = 0; w < g_walkerCount; ++w) {
		const UInt32 base = LookupForm(g_walkers[w]);
		for (UInt32 i = 0; i < kHeldValueCount; ++i) {
			const UInt32 v = LooksLikeObject(base) ? RecordValue(base, kHeldValues[i]) : 0;
			g_records[w].atStart[i] = v;
			g_records[w].lastGood[i] = v;
		}
	}
	g_recordsRead = true;
}

void KeepWalkerRecords() {
	if (!g_recordsRead) {
		ReadWalkerRecords();
	}
	const bool slow = g_settings.slowAggression.enabled;
	for (UInt32 w = 0; w < g_walkerCount; ++w) {
		// The records live as long as the session: looked up once, not 64
		// times a frame (2026-11-13).
		if (g_walkerBases[w] == 0) {
			g_walkerBases[w] = LookupForm(g_walkers[w]);
		}
		const UInt32 base = g_walkerBases[w];
		if (!LooksLikeObject(base) || Read8(base + kFormTypeOffset) != kFormTypeCreature) {
			continue;
		}
		WalkerRecord& r = g_records[w];
		for (UInt32 i = 0; i < kHeldValueCount; ++i) {
			const UInt32 now = RecordValue(base, kHeldValues[i]);
			const UInt32 want = i == 0 ? DisguisedAggression(slow, Disguised(), r.atStart[0])
			                           : RecordValueBack(now, r.lastGood[i], r.atStart[i]);
			if (now > 0 && i != 0) {
				r.lastGood[i] = now;
			}
			if (want == now) {
				continue;
			}
			WriteRecordValue(base, kHeldValues[i], want);
			if (g_recordLogsLeft > 0 && (i != 0 || g_slowApplied == (slow ? 1 : 0))) {
				--g_recordLogsLeft;
				g_log("Leveling: walker record %08X %s %u - back to %u", g_walkers[w], kHeldValues[i].name, now, want);
			}
		}
	}
	if (g_slowApplied != (slow ? 1 : 0)) {
		g_slowApplied = slow ? 1 : 0;
		g_log("Slow aggression: %s - the %u walker records' aggression %u (the first's own %u); a walker attacks one "
		      "near it for %.1f to %.1f s (level %u, drawn per pair) within %.0f units",
		      slow ? "on" : "off", g_walkerCount,
		      g_walkerCount > 0 ? RecordAggression(slow, static_cast<UInt8>(g_records[0].atStart[0])) : 0u,
		      g_walkerCount > 0 ? g_records[0].atStart[0] : 0u, NeededSeconds(g_settings.slowAggression, 0.0f),
		      NeededSeconds(g_settings.slowAggression, 1.0f), static_cast<UInt32>(g_settings.slowAggression.level),
		      g_settings.slowAggression.units);
	}
}

// The living ones a walker may turn on: the player and every actor on the
// high process list that is no walker.
struct NearOne {
	UInt32 refId;
	float x, y, z;
	bool daedra;  // a Daedra (Daedra Mode 2 (allies): the walkers' ally)
};

UInt32 CollectNearOnes(NearOne* out, UInt32 most) {
	UInt32 n = 0;
	const UInt32 player = LookupForm(kPlayerRefId);
	if (LooksLikeObject(player) && !IsDead(player) && n < most) {
		out[n++] = NearOne{kPlayerRefId, FloatAt(player + kRefPositionOffset), FloatAt(player + kRefPositionOffset + 4),
		                   FloatAt(player + kRefPositionOffset + 8), false};
	}
	auto* const manager = reinterpret_cast<void*>(kActorProcessManager);
	using ListFn = void*(__fastcall*)(void* self, void* edx, UInt32 level);
	struct Node {
		void* data;
		Node* next;
	};
	auto* node = static_cast<Node*>(reinterpret_cast<ListFn>(kActorListByLevel)(manager, nullptr, 0));
	for (UInt32 visited = 0; node != nullptr && visited < 1024 && n < most; ++visited) {
		if (!LooksLikeObject(reinterpret_cast<UInt32>(node))) {
			break;
		}
		const UInt32 actor = reinterpret_cast<UInt32>(node->data);
		node = node->next;
		if (!LooksLikeObject(actor) || (Read(actor) != kVtblCreature && Read(actor) != kVtblCharacter) ||
		    IsDead(actor) || IsWalkerRef(actor)) {
			continue;
		}
		out[n++] = NearOne{Read(actor + kFormIdOffset), FloatAt(actor + kRefPositionOffset),
		                   FloatAt(actor + kRefPositionOffset + 4), FloatAt(actor + kRefPositionOffset + 8),
		                   IsDaedraActor(actor)};
	}
	return n;
}

void ActorValueOf(UInt32 actor, UInt32 av, float& now, float& base);

// 2026-11-11: a walker's own calm time (NextRouse), by reference.
struct CalmClock {
	UInt32 refId = 0;
	float seconds = 0.0f;
};
CalmClock g_calmClocks[256];
UInt32 g_rouseLogsLeft = 200;

float& CalmFor(UInt32 refId) {
	for (CalmClock& c : g_calmClocks) {
		if (c.refId == refId) {
			return c.seconds;
		}
	}
	for (CalmClock& c : g_calmClocks) {
		if (c.refId == 0) {
			c = CalmClock{refId, 0.0f};
			return c.seconds;
		}
	}
	g_calmClocks[refId % 256] = CalmClock{refId, 0.0f};
	return g_calmClocks[refId % 256].seconds;
}

// The walker's Aggression above its record's (the ModAV the rouse added).
float RousedBy(UInt32 walker) {
	float now = 0.0f;
	float base = 0.0f;
	ActorValueOf(walker, kAvAggression, now, base);
	return now >= 0.0f && base >= 0.0f ? now - base : 0.0f;
}

// One walker's rouse step carried out; `target` the one whose time ran out
// (0 none), started on at once.
void CarryRouse(UInt32 walker, UInt32 walkerId, RouseStep step, float above, UInt32 target, const char* why) {
	if (step == RouseStep::None) {
		return;
	}
	char line[48];
	if (step == RouseStep::Rouse) {
		std::snprintf(line, sizeof line, "ModAV Aggression %.0f", kRousedAggression);
	} else {
		std::snprintf(line, sizeof line, "ModAV Aggression %.0f", -above);
	}
	const bool handed = ConsoleOn(walker, line);
	bool fight = false;
	if (step == RouseStep::Rouse && target != 0) {
		char start[40];
		if (target == kPlayerRefId) {
			std::snprintf(start, sizeof start, "StartCombat player");
		} else {
			std::snprintf(start, sizeof start, "StartCombat %08X", target);
		}
		fight = ConsoleOn(walker, start);
	}
	if (g_rouseLogsLeft > 0) {
		--g_rouseLogsLeft;
		g_log("Slow aggression: walker %08X %s (%s; Aggression above its record %.0f, now %.0f; %s answered %d%s)",
		      walkerId, step == RouseStep::Rouse ? "roused - the engine decides whom it fights" : "calms down",
		      why, above, RousedBy(walker), line, handed ? 1 : 0,
		      step == RouseStep::Rouse && target != 0 ? (fight ? ", StartCombat 1" : ", StartCombat 0") : "");
	}
}

// Every half second: who stayed near which walker long enough rouses it
// (2026-11-11: its own Aggression to 100, vanilla from then on); a roused
// walker with nobody living near for CalmSeconds calms down.
void StepSlowAggression(const UInt32* walkerRefs, UInt32 count, float dt) {
	g_nearClock += dt;
	if (g_nearClock < 0.5f) {
		return;
	}
	const float step = g_nearClock;
	g_nearClock = 0.0f;
	const SlowAggressionSettings& slow = g_settings.slowAggression;
	// The walkers' own disguise holds every walker back; the Daedric set in
	// Daedra Mode 2 (allies) only keeps them off the player (WalkerMayTurnOn below) - the
	// others they are roused by as ever (Nadi, 2026-11-17).
	const bool disguised = Disguised();
	const bool fooled = WalkersFooledNow();
	const bool allied = WalkersAlliedNow();
	if (!slow.enabled) {
		g_near.count = 0;
		for (UInt32 i = 0; i < count; ++i) {
			const UInt32 walker = LookupForm(walkerRefs[i]);
			if (!LooksLikeObject(walker) || !IsActor(walker) || IsDead(walker)) {
				continue;
			}
			const float above = RousedBy(walker);
			const RouseStep next =
			    NextRouse(false, disguised, Roused(above), false, false, step, slow.calmSeconds, CalmFor(walkerRefs[i]));
			CarryRouse(walker, walkerRefs[i], next, above, 0, "the slow aggression off");
		}
		return;
	}
	static NearOne ones[256];
	const UInt32 found = CollectNearOnes(ones, 256);
	BeginNearTick(g_near);
	for (UInt32 i = 0; i < count; ++i) {
		const UInt32 walker = LookupForm(walkerRefs[i]);
		if (!LooksLikeObject(walker) || !IsActor(walker) || IsDead(walker) || HighProcessOf(walker) == 0 ||
		    GettingUpNow(walker)) {
			continue;
		}
		const float wx = FloatAt(walker + kRefPositionOffset);
		const float wy = FloatAt(walker + kRefPositionOffset + 4);
		const float wz = FloatAt(walker + kRefPositionOffset + 8);
		bool anyNear = false;
		UInt32 due = 0;
		for (UInt32 k = 0; k < found; ++k) {
			// 4.20.1: none turns on a disguised player (his time near starts anew).
			if (!WalkerMayTurnOn(fooled, ones[k].refId == kPlayerRefId)) {
				continue;
			}
			// Daedra Mode 2 (allies): none turns on a Daedra, its ally (DisguiseLogic.h WalkerMayRouseAt).
			if (allied && !WalkerMayRouseAt(allied, ones[k].daedra)) {
				continue;
			}
			if (!InReach(ones[k].x - wx, ones[k].y - wy, ones[k].z - wz, slow.units)) {
				continue;
			}
			anyNear = true;
			const float roll = static_cast<float>(NextRandom() % 10001) / 10000.0f;
			const NearVerdict verdict = NoteNear(g_near, slow, walkerRefs[i], ones[k].refId, step, roll);
			if (verdict != NearVerdict::Start) {
				continue;  // Keep is no longer acted on (2026-11-11)
			}
			if (due == 0) {
				due = ones[k].refId;
			}
			if (g_nearLogsLeft > 0) {
				--g_nearLogsLeft;
				const NearPair* pair = FindNearPair(g_near, walkerRefs[i], ones[k].refId);
				g_log("Slow aggression: walker %08X's time near %08X ran out, %.1f s (drawn %.1f of %.1f..%.1f)",
				      walkerRefs[i], ones[k].refId, pair != nullptr ? pair->seconds : 0.0f,
				      pair != nullptr ? pair->needed : 0.0f, NeededSeconds(slow, 0.0f), NeededSeconds(slow, 1.0f));
			}
		}
		const float above = RousedBy(walker);
		const RouseStep next =
		    NextRouse(true, disguised, Roused(above), due != 0, anyNear, step, slow.calmSeconds, CalmFor(walkerRefs[i]));
		char why[48];
		if (next == RouseStep::Rouse) {
			std::snprintf(why, sizeof why, "its time near %08X ran out", due);
		} else {
			std::snprintf(why, sizeof why, disguised ? "the player disguised" : "nobody near for %.0f s",
			              slow.calmSeconds);
		}
		CarryRouse(walker, walkerRefs[i], next, above, next == RouseStep::Rouse ? due : 0, why);
	}
	EndNearTick(g_near);
}

UInt32 HighProcessOf(UInt32 actor) {
	const UInt32 process = Read(actor + kMobileProcessOffset);
	if (!LooksLikeObject(process) || !LooksLikeObject(Read(process))) {
		return 0;
	}
	const UInt32 levelFn = Read(Read(process) + kProcessLevelSlot);
	if (levelFn < kTextStart || levelFn >= kTextEnd) {
		return 0;
	}
	using LevelFn = UInt32(__fastcall*)(void* process, void* edx);
	return reinterpret_cast<LevelFn>(levelFn)(reinterpret_cast<void*>(process), nullptr) == 0 ? process : 0;
}

// An actor value now and its base (Health 8, Fatigue 10), as Horde.cpp's
// HealthOf reads them; -1 unread.
void ActorValueOf(UInt32 actor, UInt32 av, float& now, float& base) {
	now = -1.0f;
	base = -1.0f;
	const UInt32 vtable = LooksLikeObject(actor) ? Read(actor) : 0;
	const UInt32 fn = LooksLikeObject(vtable) ? Read(vtable + 0x288) : 0;
	if (fn < kTextStart || fn >= kTextEnd) {
		return;
	}
	using GetFloatFn = float(__fastcall*)(void* actor, void* edx, UInt32 av);
	using GetBaseFn = SInt32(__fastcall*)(void* actor, void* edx, UInt32 av);
	now = reinterpret_cast<GetFloatFn>(fn)(reinterpret_cast<void*>(actor), nullptr, av);
	base = static_cast<float>(reinterpret_cast<GetBaseFn>(0x005F1910)(reinterpret_cast<void*>(actor), nullptr, av));
}

// The high process's knocked state (xOBSE GameProcess.h
// MiddleHighProcess::knockedState, a signed byte at +0x11C; 0 standing),
// -1 when not in the high process.
int KnockedState(UInt32 ref) {
	const UInt32 process = HighProcessOf(ref);
	return process != 0 ? static_cast<int>(*reinterpret_cast<const signed char*>(process + 0x11C)) : -1;
}

// A walker getting up (RiseLogic.h GettingUp): left alone - its get-up is
// broken off by a package or a fight given now.
bool GettingUpNow(UInt32 ref) {
	return GettingUp(KnockedState(ref), RaisedWithin(g_stand, FormIdOf(ref), GetTickCount(), kGetUpGraceMs));
}

// Twice a second: each raise watched (RiseLogic.h StandWatch); one still on
// its spot after the watch's time told with what the game says of it.
void StepStandWatch(float dt) {
	g_standClock += dt;
	if (g_stand.count == 0 || g_standClock < 0.5f) {
		return;
	}
	g_standClock = 0.0f;
	const UInt32 now = GetTickCount();
	for (UInt32 i = 0; i < g_stand.count;) {
		StandEntry& e = g_stand.entries[i];
		const UInt32 ref = LookupForm(e.refId);
		if (!LooksLikeObject(ref) || !IsActor(ref)) {
			DropStand(g_stand, i);
			continue;
		}
		const StandVerdict v = StandStep(e, FloatAt(ref + kRefPositionOffset), FloatAt(ref + kRefPositionOffset + 4),
		                                 FloatAt(ref + kRefPositionOffset + 8), now);
		if (v == StandVerdict::Waiting) {
			++i;
			continue;
		}
		const int knocked = KnockedState(ref);
		if (StandStuck(e.moved, knocked)) {
			float health = 0.0f;
			float healthBase = 0.0f;
			float fatigue = 0.0f;
			float fatigueBase = 0.0f;
			ActorValueOf(ref, 8, health, healthBase);
			ActorValueOf(ref, 10, fatigue, fatigueBase);
			bool high = false;
			const UInt32 package = ActorPackageNow(e.refId, high);
			g_log("Risen: %08X (%s) not up %u s after the raise - moved %d, knocked state %d, dead %d, health %.0f of "
			      "%.0f, fatigue %.0f of %.0f, 3D %d, high process %d, package %08X type %u, combat %d, flags %08X, at "
			      "%.0f %.0f %.0f; the get-up tried %u times, fell back to down %u times, the walk rule held back %u "
			      "times while it was down",
			      e.refId, e.how, (now - e.startMs) / 1000, e.moved ? 1 : 0, knocked, IsDead(ref) ? 1 : 0, health,
			      healthBase, fatigue, fatigueBase, Read(ref + kRefNiNodeOffset) != 0 ? 1 : 0, high ? 1 : 0, package,
			      PackageType(package), ActorInCombat(e.refId) ? 1 : 0, Read(ref + 8), FloatAt(ref + kRefPositionOffset),
			      FloatAt(ref + kRefPositionOffset + 4), FloatAt(ref + kRefPositionOffset + 8), e.tries, e.fallBacks,
			      e.flipsDown);
		}
		DropStand(g_stand, i);
	}
}

void StepCorpses(const UInt32* ids, UInt32 count);

void StepWalkers(float dt) {
	if (g_walkerCount == 0) {
		return;
	}
	g_walkLogSeconds += dt;
	const bool logNow = g_walkLogSeconds >= 2.0f;
	if (logNow) {
		g_walkLogSeconds = 0.0f;
	}
	Timed(19, "w.records", [] { KeepWalkerRecords(); }, true);
	// 2026-11-13 (StepTiming at the farm, 61 walkers: collecting all four
	// process lists every frame was 87-137 us of the step's 124-235, its
	// spikes 1.8-2.5 ms): every frame only the high process list - the walk
	// rule and the slow aggression act on high-process walkers only; once a
	// second all four, for the chapel check of the far ones and the count.
	static UInt32 refs[kHordeCandidatesMost];
	static UInt32 actors[kHordeCandidatesMost];
	static UInt32 farRefs[kHordeCandidatesMost];
	static UInt32 allCount = 0;
	static float allClock = 1.0f;
	UInt32 count = 0;
	Timed(20, "w.collect", [&count, dt] {
		count = CollectHighWalkers(refs, actors, kHordeCandidatesMost);
		allClock += dt;
		if (allClock >= 1.0f) {
			allClock = 0.0f;
			allCount = CollectWalkersOn(farRefs, kHordeCandidatesMost, 4);
			for (UInt32 i = 0; i < allCount; ++i) {
				const UInt32 actor = LookupForm(farRefs[i]);
				if (LooksLikeObject(actor) && IsActor(actor) && !IsDead(actor) && HighProcessOf(actor) == 0) {
					StepChapel(actor, farRefs[i]);
				}
			}
			StepCorpses(farRefs, allCount);
		}
	}, true);
	Timed(21, "w.aggression", [count, dt] { StepSlowAggression(refs, count, dt); }, true);
	// 4.20.1: the disguise begun - the walkers fighting stop (Nadi: "ok").
	// 4.22 idea 7: so too the Daedric set put on in Daedra Mode 2 (allies) (DisguiseLogic.h WalkersFooled).
	static bool s_daedricFooled = false;
	const bool allied = WalkersAlliedNow();
	const bool daedricBegins = WalkersFoolingBegins(s_daedricFooled, false, DaedricDisguised(), allied);
	s_daedricFooled = WalkersFooled(false, DaedricDisguised(), allied);
	if (TakeDisguiseBegun()) {
		UInt32 stopped = 0;
		for (UInt32 i = 0; i < count; ++i) {
			const UInt32 actor = LookupForm(refs[i]);
			if (LooksLikeObject(actor) && IsActor(actor) && !IsDead(actor) && ActorInCombat(FormIdOf(actor)) &&
			    ConsoleOn(actor, "StopCombat")) {
				++stopped;
			}
		}
		g_log("Disguise: %u walkers fighting told StopCombat (of %u near)", stopped, count);
	}
	// Fooled (either disguise): a walker fighting the player lets go of him -
	// him only, the others it fights on (DisguiseLogic.h WalkerDropsPlayer).
	// Twice a second; at once when the Daedric set goes on.
	static float s_dropClock = 0.0f;
	static UInt32 s_dropLines = 20;
	s_dropClock += dt;
	const bool fooled = WalkersFooledNow();
	if ((fooled || allied) && (s_dropClock >= 0.5f || daedricBegins)) {
		s_dropClock = 0.0f;
		UInt32 dropped = 0;
		UInt32 droppedAllies = 0;
		for (UInt32 i = 0; i < count; ++i) {
			const UInt32 actor = LookupForm(refs[i]);
			if (!LooksLikeObject(actor) || !IsActor(actor) || IsDead(actor)) {
				continue;
			}
			const UInt32 id = FormIdOf(actor);
			const bool fighting = ActorInCombat(id);
			const UInt32 target = fighting ? ActorCombatTargetId(id) : 0;
			if (WalkerDropsPlayer(fooled, fighting, target == kPlayerRefId) && ConsoleOn(actor, "StopCombat")) {
				++dropped;
				continue;
			}
			// Daedra Mode 2 (allies): a walker fighting a Daedra, its ally, lets go (DisguiseLogic.h WalkerDropsAlly).
			if (WalkerDropsAlly(allied, fighting, target != 0 && target != kPlayerRefId &&
			                                          IsDaedraActor(LookupForm(target))) &&
			    ConsoleOn(actor, "StopCombat")) {
				++droppedAllies;
			}
		}
		if ((dropped > 0 || daedricBegins) && s_dropLines > 0) {
			--s_dropLines;
			g_log("Disguise: %u walkers fighting the player told StopCombat (%s; %u near, the others fight on)", dropped,
			      daedricBegins ? "the Daedric set on in Daedra Mode 2 (allies)" : "fooled", count);
		}
		if (droppedAllies > 0 && s_dropLines > 0) {
			--s_dropLines;
			g_log("Daedra: %u walkers fighting a Daedra told StopCombat (Daedra Mode 2 (allies): allies; %u near)", droppedAllies, count);
		}
	}
	// 4.23 B step 5: a free walker fighting a necromancer's walker or a
	// necromancer lets go - the free walkers fight nobody's walkers (decided
	// 11). Twice a second; the teams' own fights are Necro.cpp's.
	static float s_teamClock = 0.0f;
	static UInt32 s_teamLines = 20;
	s_teamClock += dt;
	if (g_settings.invaders.necromancers && s_teamClock >= 0.5f) {
		s_teamClock = 0.0f;
		UInt32 let = 0;
		for (UInt32 i = 0; i < count; ++i) {
			const UInt32 actor = LookupForm(refs[i]);
			if (!LooksLikeObject(actor) || !IsActor(actor) || IsDead(actor) || NecroTeamed(refs[i])) {
				continue;
			}
			const UInt32 id = FormIdOf(actor);
			const UInt32 target = ActorInCombat(id) ? ActorCombatTargetId(id) : 0;
			if (target != 0 && target != kPlayerRefId && NecroTeamed(target) && ConsoleOn(actor, "StopCombat")) {
				++let;
			}
		}
		if (let > 0 && s_teamLines > 0) {
			--s_teamLines;
			g_log("Necromancers: %u free walkers fighting a necromancer's told StopCombat (decided 11; %u near)", let, count);
		}
	}
	UInt32 high = 0;
	for (UInt32 i = 0; i < count; ++i) {
		const UInt32 actor = actors[i];  // off the high process list this frame
		if (IsDead(actor)) {
			continue;
		}
		if (StepChapel(actor, refs[i])) {
			continue;
		}
		const UInt32 process = HighProcessOf(actor);
		if (process == 0) {
			continue;
		}
		++high;
		UInt16* const flags = reinterpret_cast<UInt16*>(process + kMovementFlagsOffset);
		const UInt16 before = *flags;
		// 2026-11-11: a raised walker's get-up trail, and its flags left alone
		// while it gets up (WalkRuleApplies).
		const bool gettingUp = GettingUpNow(actor);
		StandEntry* const stand = FindStand(g_stand, refs[i]);
		if (stand != nullptr) {
			NoteKnocked(*stand, KnockedState(actor));
		}
		if (WalkRuleApplies(g_settings.walkOnly, gettingUp)) {
			*flags = WalkInsteadOfRun(before);
		} else if (g_settings.walkOnly && stand != nullptr && WalkInsteadOfRun(before) != before) {
			++stand->flipsDown;
		}
		g_walkTurned += before != *flags ? 1u : 0u;
		WalkerSeen* seen = nullptr;
		for (WalkerSeen& s : g_seen) {
			if (s.refId == refs[i]) {
				seen = &s;
				break;
			}
		}
		if (seen == nullptr) {
			for (WalkerSeen& s : g_seen) {
				if (s.refId == 0) {
					s = WalkerSeen{};
					s.refId = refs[i];
					seen = &s;
					break;
				}
			}
		}
		if (seen == nullptr) {
			continue;
		}
		if (before != *flags) {
			++seen->turned;
		}
		const float x = FloatAt(actor + kRefPositionOffset);
		const float y = FloatAt(actor + kRefPositionOffset + 4);
		if (seen->have && dt > 0.0f) {
			const float moved = std::sqrt((x - seen->x) * (x - seen->x) + (y - seen->y) * (y - seen->y));
			seen->speed = seen->speed * 0.9f + (moved / dt) * 0.1f;
		}
		seen->x = x;
		seen->y = y;
		seen->have = true;
		if (logNow && g_walkLinesLeft > 0) {
			--g_walkLinesLeft;
			g_log("Walk: walker %08X flags %04X, %.0f units/s, %u runs turned to walks", refs[i], *flags,
			      seen->speed, seen->turned);
		}
	}
	if (logNow && g_walkSummariesLeft > 0) {
		--g_walkSummariesLeft;
		g_log("Walk: %u walkers on the process lists, %u of them in high process kept walking; %u runs turned to "
		      "walks in the last 2 s, all walkers",
		      allCount, high, g_walkTurned);
		g_walkTurned = 0;
	}
}

// CorpseLogic.h, once a second over the walkers on the process lists: the
// ended bodies made in the game taken out of the world out of the player's
// sight, and how many lie counted in the log every LogSeconds.
UInt32 g_corpsesTaken = 0;
float g_corpseLogClock = 0.0f;

float DistanceInSameSpace(UInt32 a, UInt32 b) {
	const UInt32 ca = Read(a + kRefParentCellOffset);
	const UInt32 cb = Read(b + kRefParentCellOffset);
	if (!LooksLikeObject(ca) || !LooksLikeObject(cb)) {
		return -1.0f;
	}
	const bool ia = (Read8(ca + kCellFlagsOffset) & 1) != 0;
	const bool ib = (Read8(cb + kCellFlagsOffset) & 1) != 0;
	const bool same = ia || ib ? ca == cb : Read(ca + kCellWorldspaceOffset) == Read(cb + kCellWorldspaceOffset);
	if (!same) {
		return -1.0f;
	}
	const float dx = FloatAt(a + kRefPositionOffset) - FloatAt(b + kRefPositionOffset);
	const float dy = FloatAt(a + kRefPositionOffset + 4) - FloatAt(b + kRefPositionOffset + 4);
	const float dz = FloatAt(a + kRefPositionOffset + 8) - FloatAt(b + kRefPositionOffset + 8);
	return std::sqrt(dx * dx + dy * dy + dz * dz);
}

void StepCorpses(const UInt32* ids, UInt32 count) {
	const UInt32 player = LookupForm(kPlayerRefId);
	if (!LooksLikeObject(player)) {
		return;
	}
	UInt32 lying = 0;
	UInt32 lyingMade = 0;
	static CorpseFacts left[kHordeCandidatesMost];  // the bodies this look leaves lying
	static UInt32 leftActors[kHordeCandidatesMost];
	UInt32 leftCount = 0;
	static LyingAges s_ages[2];
	static UInt32 s_agesNow = 0;
	const LyingAges& lastAges = s_ages[s_agesNow];
	LyingAges& nextAges = s_ages[s_agesNow ^ 1];
	nextAges.count = 0;
	for (UInt32 i = 0; i < count; ++i) {
		const UInt32 actor = LookupForm(ids[i]);
		if (!LooksLikeObject(actor) || !IsActor(actor)) {
			continue;
		}
		CorpseFacts f;
		f.dead = IsDead(actor);
		if (!f.dead) {
			continue;
		}
		f.disabled = (Read(actor + 0x08) & 0x00000800) != 0;  // TESForm flags, Disabled (xOBSE)
		f.waiting = FindWaiting(g_list, ids[i]) >= 0;
		f.made = MadeInGame(ids[i]);
		f.carriesLoot = IsRisen(g_risenSet, ids[i]);
		f.distance = DistanceInSameSpace(actor, player);
		if (CorpseLies(f)) {
			++lying;
			lyingMade += f.made ? 1u : 0u;
			f.lyingSeconds = NoteLying(nextAges, lastAges, ids[i], 1.0f);  // the look is once a second
		}
		if (CorpseGoes(g_settings.corpses, f)) {
			const bool gone = ConsoleOn(actor, "Disable");
			++g_corpsesTaken;
			g_log("Corpses: walker %08X ended %.0f units off - taken out of the world (Disable handed to xOBSE: %d)%s",
			      ids[i], f.distance, gone ? 1 : 0, f.carriesLoot ? ", the things it carried with it" : "");
		} else if (leftCount < kHordeCandidatesMost) {
			left[leftCount] = f;
			leftActors[leftCount++] = actor;
		}
	}
	s_agesNow ^= 1;
	// MostLying: above it the ones lying longest go, in sight too.
	UInt32 over[kCorpsesALook];
	const UInt32 overCount = PickCorpsesOver(g_settings.corpses, left, leftCount, over, kCorpsesALook);
	static UInt32 s_overLines = 40;
	for (UInt32 k = 0; k < overCount; ++k) {
		const bool gone = ConsoleOn(leftActors[over[k]], "Disable");
		++g_corpsesTaken;
		if (s_overLines > 0) {
			--s_overLines;
			g_log("Corpses: %u ended walkers lie around the player, most %u - %08X, %.0f units off, lying %.0f s, "
			      "taken out of the world (Disable handed to xOBSE: %d)",
			      lying, g_settings.corpses.mostLying, FormIdOf(leftActors[over[k]]), left[over[k]].distance,
			      left[over[k]].lyingSeconds, gone ? 1 : 0);
		}
	}
	g_corpseLogClock += 1.0f;
	if (g_settings.corpses.countSeconds > 0.0f && g_corpseLogClock >= g_settings.corpses.countSeconds) {
		g_corpseLogClock = 0.0f;
		g_log("Corpses: %u ended walkers lie on the process lists (%u of them made in the game), %u walkers on the "
		      "lists; %u taken out of the world so far",
		      lying, lyingMade, count, g_corpsesTaken);
	}
}

// 4.20.5 Nights are worse (NightLogic.h): what the walker records, the
// variant list and the horde carry now - day until the first look.
NightNow g_nightApplied;
float g_nightClock = 0.0f;
int g_nightRumor = -1;  // the rumor global as last set, -1 not yet
constexpr UInt32 kNightGlobalLocalId = 0x9D7;  // tools/esp-write.py LOCAL_NIGHT_GLOBAL

// The pace the records get: the day's SpeedMultiplier times the night's.
float NightSpeedMultiplier() { return g_settings.speedMultiplier * g_nightApplied.speedFactor; }

// The rumor's global (WalkersNight) 1 while the nights are on: said among
// the vanilla rumors, at random as theirs (esp-write.py build_rumor).
void SetNightRumor(bool on) {
	if (g_nightRumor == (on ? 1 : 0)) {
		return;
	}
	const UInt32 base = FindEspBase();
	const UInt32 global = base != kNoEsp ? LookupForm(EspFormId(base, kNightGlobalLocalId)) : 0;
	if (!LooksLikeObject(global) || Read8(global + kFormTypeOffset) != kFormTypeGlobal) {
		g_log("Night: no rumor global %08X (an older ESP) - nothing said", base != kNoEsp ? EspFormId(base, kNightGlobalLocalId) : 0);
		g_nightRumor = on ? 1 : 0;
		return;
	}
	*reinterpret_cast<float*>(global + kGlobalValueOffset) = on ? 1.0f : 0.0f;
	g_nightRumor = on ? 1 : 0;
	g_log("Night: rumor global %08X now %.0f", FormIdOf(global), FloatAt(global + kGlobalValueOffset));
}

// Once a game second after the records are written (StepSpawns): the hour
// read, the night's step; whatever differs from what is applied written
// anew - the pace, the counts, the horde's lead.
void StepNight(float dt) {
	if (g_walkerCount == 0 || !g_spawnsDone) {
		return;
	}
	g_nightClock += dt;
	if (g_nightClock < 1.0f) {
		return;
	}
	g_nightClock = 0.0f;
	SetNightRumor(g_settings.night.enabled);
	const float days = GameDaysNow();
	const float hour = days < 0.0f ? -1.0f : (days - std::floor(days)) * 24.0f;
	const NightNow n = NightAt(g_settings.night, hour);
	const bool pace = n.speedFactor != g_nightApplied.speedFactor;
	const bool counts = n.spawnPercent != g_nightApplied.spawnPercent;
	const bool lead = n.leadFactor != g_nightApplied.leadFactor;
	if (!pace && !counts && !lead) {
		return;
	}
	g_log("Night: %.2f h, step %u of %u - pace x%.2f, spawns %u %%, the horde's lead x%.2f (Enabled=%d, %.0f to %.0f)",
	      hour, n.step, kNightSteps, n.speedFactor, n.spawnPercent, n.leadFactor, g_settings.night.enabled ? 1 : 0,
	      g_settings.night.startHour, g_settings.night.endHour);
	g_nightApplied = n;
	if (pace) {
		ScaleWalkerSpeed(g_walkers, g_walkerCount, NightSpeedMultiplier(), g_settings.speedRandomPercent, g_log);
	}
	if (counts) {
		RewriteVariantCounts(FindEspBase(), g_replace, n.spawnPercent, g_log);
	}
	if (lead) {
		SetHordeNightLead(n.leadFactor);
	}
}

// The switches as they stand now (4.22a step 6): with AfterMainQuest=0
// the Daedra stop once MQ16 is completed - the Daedra off from then on, the
// walkers untouched (KindLogic.h InvadersNow). Read at most once a second.
InvaderSettings g_invadersNow;
bool WalkersAlliedNow() { return WalkersAllied(g_invadersNow); }

// One line at the start saying who comes (4.24); a clear one when all is off.
void LogWhoComes() {
	if (ModOff(g_settings.invaders)) {
		g_log("Mod: Walkers Mode=0, Daedra Mode=0 and Necromancers Mode=0 - the mod is off: nothing replaced, nobody "
		      "rises, no hordes, bands, sieges, camps or held dungeons");
		return;
	}
	static const char* const walkers[] = {"off", "only the game's zombies", "the apocalypse"};
	static const char* const daedra[] = {"off", "out of the gates, enemies of the walkers",
	                                     "out of the gates, allies of the walkers"};
	g_log("Mod: Walkers Mode=%u (%s), Daedra Mode=%u (%s), Necromancers Mode=%u (%s)",
	      static_cast<UInt32>(g_settings.invaders.walkers), walkers[static_cast<UInt32>(g_settings.invaders.walkers) % 3],
	      static_cast<UInt32>(g_settings.invaders.daedra), daedra[static_cast<UInt32>(g_settings.invaders.daedra) % 3],
	      g_settings.invaders.necromancers ? 1u : 0u, g_settings.invaders.necromancers ? "their realms" : "off");
}
bool g_daedraStopped = false;
float g_invadersClock = 1.0f;

// The survivors' camps and the held dungeons run only when a side exists
// (4.24: the apocalypse's walkers or the Daedra); the systems read these
// copies, the user's own settings stay as set. Refreshed with the switches.
CampSettings g_campsNow;
DungeonSiteSettings g_dungeonsNow;
void RefreshSides() {
	g_campsNow = g_settings.camps;
	g_campsNow.enabled = g_campsNow.enabled && SidesExist(g_invadersNow);
	g_dungeonsNow = g_settings.dungeons;
	// the necromancers' places are held dungeons' sites (4.23 B step 3)
	g_dungeonsNow.enabled = g_dungeonsNow.enabled && (SidesExist(g_invadersNow) || g_invadersNow.necromancers);
}

bool MainQuestDone() {
	const UInt32 quest = LookupForm(kMainQuestEnd);
	return LooksLikeObject(quest) && (Read8(quest + 0x3C) & kQuestCompleted) != 0;
}

// True when the stop changed since the last look.
bool UpdateInvadersNow() {
	const bool stopped = DaedraStopped(g_settings.invaders.afterMainQuest, MainQuestDone() ? kQuestCompleted : 0);
	const bool changed = stopped != g_daedraStopped;
	g_daedraStopped = stopped;
	g_invadersNow = InvadersNow(g_settings.invaders, stopped);
	RefreshSides();
	if (changed) {
		g_log("Daedra: the main quest %s - the Daedra %s (AfterMainQuest=%d, Daedra Mode %u)",
		      stopped ? "is done" : "is not done", stopped ? "stop: the walkers go on" : "come on",
		      g_settings.invaders.afterMainQuest ? 1 : 0, static_cast<UInt32>(g_settings.invaders.daedra));
	}
	return changed;
}

ReplaceSettings EffectiveReplace() {
	ReplaceSettings r = g_replace;
	r.enabled = r.enabled && BandsWantReplacement(g_settings.bands, g_invadersNow);
	return r;
}
// The spawn replacement's pass: the Daedra everywhere now (4.22) is part of
// what it needs to know.
void ReplaceNow() {
	ReplaceSpawns(FindEspBase(), EffectiveReplace(), g_invadersNow, DaedraEverywhereNow(g_settings.bands, g_invadersNow),
	              g_iniPath, g_mooLoaded, g_log);
}
bool g_replaceWantedLast = true;
bool g_daedraEverywhereLast = false;

// The spawn replacement (4.6) and the walkers' health (4.5), once the ESP's
// walkers are known: at the first tick (the main menu - the records are
// loaded, nothing spawned yet), and again five game seconds after every
// load, for the creatures a mod's script put into a list since.
void StepSpawns(float dt) {
	if (g_walkerCount == 0) {
		return;
	}
	if (!g_spawnsDone) {
		g_spawnsDone = true;
		UpdateInvadersNow();
		ScaleWalkerHealth(g_walkers, g_walkerCount, g_settings.healthPercent, g_log);
		ScaleWalkerSpeed(g_walkers, g_walkerCount, NightSpeedMultiplier(), g_settings.speedRandomPercent, g_log);
		RenameZombies(g_walkers, g_walkerCount, FindEspBase(), g_settings, g_log);
		SelectDungeonPool(g_iniPath, g_settings.dungeonsOnlyChosen, g_log);
		if (WalkersAllied(g_settings.invaders)) {
			SetWalkersAllied(g_walkers, g_walkerCount, true, g_log);
		}
		g_replaceWantedLast = BandsWantReplacement(g_settings.bands, g_invadersNow);
		g_daedraEverywhereLast = DaedraEverywhereNow(g_settings.bands, g_invadersNow);
		if (g_replace.enabled) {
			ReplaceNow();
		}
		return;
	}
	g_invadersClock -= dt;
	if (g_invadersClock <= 0.0f) {
		g_invadersClock = 1.0f;
		if (g_replace.enabled) {
			GuardBossLists(FindEspBase(), EffectiveReplace(), g_log);
		}
		WatchTestList(g_replace.testLogList, g_log);
		if (UpdateInvadersNow() && g_replace.enabled) {
			ReplaceNow();
		}
	}
	// EverywhereUntilGatesOpen: a gate opened or closed - the replacement's
	// walkers or Daedra change (BandLogic.h).
	const bool wanted = BandsWantReplacement(g_settings.bands, g_invadersNow);
	const bool everywhere = DaedraEverywhereNow(g_settings.bands, g_invadersNow);
	if (wanted != g_replaceWantedLast || everywhere != g_daedraEverywhereLast) {
		g_replaceWantedLast = wanted;
		g_daedraEverywhereLast = everywhere;
		if (g_replace.enabled) {
			g_log("Spawns: %d gates open, the Daedra %s everywhere - the replacement %s", OpenGateCount(),
			      everywhere ? "come" : "do not come", wanted ? "on" : "off");
			ReplaceNow();
		}
	}
	if (g_spawnsAgainSeconds < 0.0f) {
		return;
	}
	g_spawnsAgainSeconds -= dt;
	if (g_spawnsAgainSeconds <= 0.0f) {
		g_spawnsAgainSeconds = -1.0f;
		ReplaceNow();
	}
}

// BlockMooResurrect: the dead walkers due a pass lose MOO's token and brain
// (RemoveItem, the console's own; a count of 1 is what MOO gives).
// LINK's two files, Data\OblivionWalkers.cfg and .ini, written at the start
// from the plugin INI's values (LinkCfgText, LinkIniText) - beside the
// ESP, where LINK looks for them. The plugin INI is Data\OBSE\Plugins\.
void WriteLinkFiles() {
	char data[260];
	std::snprintf(data, sizeof(data), "%s", g_iniPath);
	for (int up = 0; up < 3; ++up) {
		char* slash = std::strrchr(data, '\\');
		if (slash == nullptr) {
			g_log("LINK: no Data folder above %s - its files not written", g_iniPath);
			return;
		}
		*slash = '\0';
	}
	static char text[1 << 18];  // the CFG passed 64 KB with 128 settings (2026-11-05), 128 KB with 249 (2026-12-01)
	const char* names[2] = {"OblivionWalkers.cfg", "OblivionWalkers.ini"};
	for (int f = 0; f < 2; ++f) {
		const UInt32 length = f == 0 ? LinkCfgText(text, sizeof(text)) : LinkIniText(g_settings, g_replace, text, sizeof(text));
		char path[300];
		std::snprintf(path, sizeof(path), "%s\\%s", data, names[f]);
		FILE* file = length > 0 ? std::fopen(path, "wb") : nullptr;
		const bool written = file != nullptr && std::fwrite(text, 1, length, file) == length;
		if (file != nullptr) {
			std::fclose(file);
		}
		g_log("LINK: %s %s (%u bytes)", path, written ? "written" : "NOT written", length);
	}
}

// What a change in LINK's menu needs beyond the value (LinkEffect).
void ApplyLinkEffect(LinkEffect effect) {
	switch (effect) {
		case LinkEffect::WalkerRecords:
			ScaleWalkerHealth(g_walkers, g_walkerCount, g_settings.healthPercent, g_log);
			ScaleWalkerSpeed(g_walkers, g_walkerCount, NightSpeedMultiplier(), g_settings.speedRandomPercent, g_log);
			break;
		case LinkEffect::SpawnCounts:
			RewriteVariantCounts(FindEspBase(), g_replace, g_nightApplied.spawnPercent, g_log);
			break;
		case LinkEffect::Horde:
			ConfigureHorde(g_settings.horde, FindEspBase(), g_log);
			ConfigureGuards(g_settings.guards, g_log);
			ConfigureNews(g_settings.news, FindEspBase(), g_log);
			break;
		case LinkEffect::Spawns:
			UpdateInvadersNow();
			SetWalkersAllied(g_walkers, g_walkerCount, WalkersAllied(g_settings.invaders), g_log);
			ReplaceNow();
			break;
		default:
			break;
	}
}

// The player pressed Start in the onboarding (4.24a): the switches into the
// running settings (Onboarding.cpp has switched `show` off), the LINK
// variables of the three, and the spawn replacement written anew as a LINK
// change of the Daedra mode does. The INI is written by the caller.
void ApplyOnboardingChoice(WalkersMode walkers, DaedraMode daedra, bool necromancers) {
	g_settings.invaders.walkers = walkers;
	g_settings.invaders.daedra = daedra;
	g_settings.invaders.necromancers = necromancers;
	const UInt32 quest = EspFormId(FindEspBase(), kLinkQuestLocalId);
	const char* const vars[4] = {"ini_walkers_mode", "ini_daedra_mode", "ini_necro_mode", "ini_onboarding_show"};
	UInt32 written = 0;
	for (const char* name : vars) {
		const int index = LinkIndexOf(name);
		double* var = index >= 0 ? QuestVariable(quest, name) : nullptr;
		if (var != nullptr) {
			*var = LinkValue(g_settings, g_replace, static_cast<UInt32>(index));
			++written;
		}
	}
	g_log("Onboarding: Walkers Mode %u, Daedra Mode %u, Necromancers Mode %u set; %u of 4 LINK variables written; the "
	      "spawns written anew",
	      static_cast<UInt32>(walkers), static_cast<UInt32>(daedra), necromancers ? 1u : 0u, written);
	ApplyLinkEffect(LinkEffect::Spawns);
}

// At the first tick after a load, StartOf decides whether the plugin INI's
// values go into the quest's variables or LINK's (the save's) into the
// settings - at once, not a second on: a slider moved in LINK's menu within
// that second was written over (OBVR's LINK test, 2026-11-11). After that,
// once a second, with LINK, what the menu changed is applied.
// [Debug] TestLinkPage (LinkLogic.h LinkPageTest): LINK's page of the plugin
// shown and left again, by LINK's own two scripts.
void StepLinkPageTest(float dt) {
	if (!(g_settings.testLinkPage > 0.0f) || !g_linkLoaded || !g_linkSynced) {
		return;
	}
	const float before = g_linkPageClock;
	g_linkPageClock += dt;
	const LinkPageDoes does = LinkPageTest(g_settings.testLinkPage, before, g_linkPageClock);
	if (does == LinkPageDoes::Nothing) {
		return;
	}
	const bool show = does == LinkPageDoes::Show;
	const UInt32 id = (g_linkIndex << 24) | (show ? kLinkShowPageLocalId : kLinkPageReturnLocalId);
	const UInt32 script = LookupForm(id);
	if (g_script == nullptr || g_script->CallFunction == nullptr || g_script->IsUserFunction == nullptr ||
	    !LooksLikeObject(script) || !g_script->IsUserFunction(reinterpret_cast<void*>(script))) {
		g_log("LINK: test - %08X is no function script here (or xOBSE gives no script interface): the page's %s not "
		      "asked", id, show ? "show" : "Return");
		return;
	}
	obse::ScriptResult result;
	const bool called = show ? g_script->CallFunction(reinterpret_cast<void*>(script), nullptr, nullptr, &result, 2,
	                                                   kPluginEsp, 0)
	                         : g_script->CallFunction(reinterpret_cast<void*>(script), nullptr, nullptr, &result, 0);
	g_log("LINK: test - %s (script %08X called: %d)",
	      show ? "the plugin's page shown as LINK's list shows it" : "the page left by its Return button's script", id,
	      called ? 1 : 0);
}

void StepLink(float dt) {
	g_linkClock += dt;
	if ((g_linkSynced && g_linkClock < 1.0f) || g_walkerCount == 0) {
		return;
	}
	g_linkClock = 0.0f;
	if (!g_exceptionsSent || g_exceptionsSetting != g_settings.noSkillGain) {
		SendSkillExceptions();
	}
	const UInt32 quest = EspFormId(FindEspBase(), kLinkQuestLocalId);
	double* version = QuestVariable(quest, kLinkVersionVariable);
	if (version == nullptr) {
		return;
	}
	if (!g_linkSynced) {
		g_linkSynced = true;
		static double values[kLinkSettingCount];
		UInt32 read = 0;
		for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
			const double* var = QuestVariable(quest, kLinkSettings[i].var);
			values[i] = var != nullptr ? *var : -1.0;
			read += var != nullptr ? 1u : 0u;
		}
		const bool empty = LinkLooksEmpty(values, kLinkSettingCount);
		g_log("LINK: first look %u frames after the load - version %.0f, %u of %u variables there, values %s "
		      "(ini_rise_after %.0f, ini_speed_multiplier %.0f)",
		      g_frame - g_linkLoadFrame, *version, read, kLinkSettingCount, empty ? "EMPTY" : "set", values[2],
		      values[10]);
		if (StartOf(g_linkLoaded, *version, empty) == LinkStart::WriteIni) {
			UInt32 written = 0;
			for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
				double* var = QuestVariable(quest, kLinkSettings[i].var);
				if (var != nullptr) {
					*var = LinkValue(g_settings, g_replace, i);
					++written;
				}
			}
			const double was = *version;
			*version = kLinkVersion;
			g_log("LINK: %s - the plugin INI's values written into the quest's %u of %u variables (version %.0f was %.0f)",
			      !g_linkLoaded ? "not loaded, the plugin INI decides"
			                    : (empty && was == kLinkVersion ? "loaded, the save had this version but no values (guard)"
			                                                    : "loaded, the save had none of this version"),
			      written, kLinkSettingCount, kLinkVersion, was);
			return;
		}
		g_log("LINK: loaded - the save's values decide");
	}
	if (!g_linkLoaded) {
		return;
	}
	bool effects[kLinkEffectCount] = {};
	for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
		const double* var = QuestVariable(quest, kLinkSettings[i].var);
		if (var == nullptr || !SetLinkValue(g_settings, g_replace, i, *var)) {
			continue;
		}
		const LinkEffect effect = kLinkSettings[i].effect;
		effects[static_cast<UInt32>(effect)] = true;
		g_log("LINK: %s now %.*f%s", kLinkSettings[i].var, static_cast<int>(kLinkSettings[i].decimals),
		      LinkValue(g_settings, g_replace, i), effect == LinkEffect::NextStart ? " - takes effect at the next start" : "");
	}
	for (UInt32 e = 0; e < kLinkEffectCount; ++e) {
		if (effects[e]) {
			ApplyLinkEffect(static_cast<LinkEffect>(e));
		}
	}
}

// The kills by the player a second ago (Ultimate Leveling gives the
// experience through SetStage ULVL 10, whose result script may run later than
// the handler): ULVL.XP now against before - a walker's should be unchanged
// with NoLevelingXP, anyone else's grown.
void StepLevelingChecks(float dt) {
	if (g_levelingCheckCount == 0) {
		g_levelingCheckWait = 0.0f;
		return;
	}
	g_levelingCheckWait += dt;
	if (g_levelingCheckWait < 1.0f) {
		return;
	}
	g_levelingCheckWait = 0.0f;
	const double* xp = QuestVariable((g_levelingIndex << 24) | kLevelingQuestLocalId, kLevelingXpVariable);
	const double* obXp = QuestVariable((g_obXpIndex << 24) | kObXpQuestLocalId, kObXpXpVariable);
	for (UInt32 i = 0; i < g_levelingCheckCount && g_levelingChecksLeft > 0; ++i, --g_levelingChecksLeft) {
		const LevelingCheck& check = g_levelingChecks[i];
		if (g_levelingLoaded) {
			g_log("Leveling: %08X (%s) killed by the player - Ultimate Leveling's XP %.0f before, %.0f after%s",
			      check.refId, check.walker ? "a walker" : "not a walker", check.before, xp != nullptr ? *xp : -1.0,
			      xp == nullptr ? " (ULVL.XP not found)" : "");
		}
		if (g_obXpLoaded) {
			g_log("Leveling: %08X (%s) killed by the player - Oblivion XP's currentXP %.2f before, %.2f after%s",
			      check.refId, check.walker ? "a walker" : "not a walker", check.obXpBefore,
			      obXp != nullptr ? *obXp : -1.0, obXp == nullptr ? " (ObXPMain.currentXP not found)" : "");
		}
	}
	g_levelingCheckCount = 0;
}

void StepMooStripping(float dt) {
	UInt32 due[8];
	UInt8 pass[8];
	const UInt32 count = StepMooStrip(g_mooStrip, dt, due, 8, pass);
	for (UInt32 i = 0; i < count; ++i) {
		const UInt32 ref = LookupForm(due[i]);
		if (!LooksLikeObject(ref) || !IsActor(ref)) {
			continue;
		}
		char line[48];
		std::snprintf(line, sizeof(line), "RemoveItem %08X 1", g_mooToken);
		const bool token = ConsoleOn(ref, line);
		std::snprintf(line, sizeof(line), "RemoveItem %08X 1", g_mooBrain);
		const bool brain = ConsoleOn(ref, line);
		if (pass[i] == 1) {
			// RunScriptLine2's answer is no success flag (it reads 0 for a
			// RemoveItem that took: moo-stay-down.txt, 2026-10-25 20:12).
			g_log("MOO: walker %08X dead - MOO's token and brain taken, so MOO does not raise it (RemoveItem "
			      "answered %d %d; again in %.0f s)",
			      due[i], token ? 1 : 0, brain ? 1 : 0, kMooSecondPassSeconds);
		}
	}
}

// The horde's candidates (Horde.h): every walker reference of the ESP's
// bases on the process lists, alive or not, the one in a swap marked busy.
UInt32 HordeCandidates(HordeCandidate* out, UInt32 most) {
	UInt32 count = 0;
	static UInt32 ids[kHordeCandidatesMost];
	const UInt32 found = CollectAllWalkers(ids, most < kHordeCandidatesMost ? most : kHordeCandidatesMost);
	for (UInt32 i = 0; i < found; ++i) {
		const UInt32 ref = LookupForm(ids[i]);
		if (!LooksLikeObject(ref) || !IsActor(ref)) {
			continue;
		}
		HordeCandidate& c = out[count++];
		c.ref = ref;
		c.alive = !IsDead(ref);
		// A camp's attacker (4.20.6) keeps to its camp: no horde takes it.
		// One getting up neither: a package given now breaks its get-up off
		// (Nadi, 2026-11-10: risen walkers lay, made sounds and turned).
		c.busy = (g_swap.active && ids[i] == g_swap.zombieId) || IsCampWalker(ids[i]) || IsDungeonWalker(ids[i]) ||
		         (c.alive && GettingUpNow(ref));
	}
	// The war bands' members (4.22 steps 2 and 3, Bands.h): led as the walkers
	// are - a Daedra band's too.
	return AppendBandMembers(out, count, most, &IsDead);
}

// What the hordes work with (4.24): with the apocalypse every walker and the
// bands' members; otherwise only the bands' members - Walkers Mode 0 and 1
// have no hordes, the Daedra's war bands still march.
UInt32 HordeCandidatesNow(HordeCandidate* out, UInt32 most) {
	if (Apocalypse(g_settings.invaders)) {
		return HordeCandidates(out, most);
	}
	return AppendBandMembers(out, 0, most, &IsDead);
}

// The cap (CapLogic.h) leaves these where they are: the rise's walker in a
// swap, one getting up, an owner's (a camp's attackers, a held dungeon's, a
// war band's members) and one holding somebody.
bool CapLeaves(UInt32 refId, UInt32 actor) {
	return (g_swap.active && refId == g_swap.zombieId) || GettingUpNow(actor) || IsCampWalker(refId) ||
	       IsDungeonWalker(refId) || IsBandMember(refId) || GrabHolder(refId);
}

// The grab's test switch (GrabLogic.h testGrabSeconds): the living walker
// nearest to the player within `radius`, in the same interior or
// worldspace; 0 when there is none.
UInt32 NearestWalkerToPlayer(float radius, const UInt32* skip, UInt32 skipCount) {
	static HordeCandidate walkers[kHordeCandidatesMost];
	const UInt32 count = HordeCandidates(walkers, kHordeCandidatesMost);
	const UInt32 player = LookupForm(0x14);
	UInt32 best = 0;
	float bestDistance = radius;
	for (UInt32 i = 0; i < count && LooksLikeObject(player); ++i) {
		if (!walkers[i].alive || walkers[i].busy) {
			continue;
		}
		bool skipped = false;
		for (UInt32 k = 0; k < skipCount && skip != nullptr && !skipped; ++k) {
			skipped = skip[k] == FormIdOf(walkers[i].ref);
		}
		if (skipped) {
			continue;
		}
		const float d = NearestWalkerDistance(player, &walkers[i], 1);
		if (d >= 0.0f && d < bestDistance) {
			bestDistance = d;
			best = walkers[i].ref;
		}
	}
	return best;
}

// 4.25: a person a walker may grab - a living person of a playable race,
// no walker (the rise's own rule of who rises: section 2, "only people
// rise", OnlyPlayableRaces), not the player.
bool GrabbablePerson(UInt32 actor) {
	if (!LooksLikeObject(actor) || Read(actor) != kVtblCharacter || FormIdOf(actor) == kPlayerRefId ||
	    IsDead(actor) || IsWalkerRef(actor)) {
		return false;
	}
	const UInt32 base = Read(actor + kRefBaseFormOffset);
	if (!LooksLikeObject(base) || Read8(base + kFormTypeOffset) != kFormTypeNpc) {
		return false;
	}
	const UInt32 race = Read(base + kNpcRacePointerOffset);
	return LooksLikeObject(race) && Read8(race + kRacePlayableOffset) != 0;
}

bool EssentialActor(UInt32 actor) {
	const UInt32 base = LooksLikeObject(actor) ? Read(actor + kRefBaseFormOffset) : 0;
	return LooksLikeObject(base) && (Read(base + kActorBaseFlagsOffset) & kActorBaseEssential) != 0;
}

// 4.25's test switch: the grabbable person on the high process list nearest
// the player within `radius`; 0 for none.
UInt32 NearestPersonToPlayer(float radius) {
	const UInt32 player = LookupForm(kPlayerRefId);
	if (!LooksLikeObject(player)) {
		return 0;
	}
	auto* const manager = reinterpret_cast<void*>(kActorProcessManager);
	using ListFn = void*(__fastcall*)(void* self, void* edx, UInt32 level);
	struct Node {
		void* data;
		Node* next;
	};
	UInt32 best = 0;
	float bestDistance = radius;
	auto* node = static_cast<Node*>(reinterpret_cast<ListFn>(kActorListByLevel)(manager, nullptr, 0));
	for (UInt32 visited = 0; node != nullptr && visited < 1024; ++visited) {
		if (!LooksLikeObject(reinterpret_cast<UInt32>(node))) {
			break;
		}
		const UInt32 actor = reinterpret_cast<UInt32>(node->data);
		node = node->next;
		if (!GrabbablePerson(actor) || Read(actor + kRefParentCellOffset) == 0) {
			continue;
		}
		const float dx = FloatAt(actor + kRefPositionOffset) - FloatAt(player + kRefPositionOffset);
		const float dy = FloatAt(actor + kRefPositionOffset + 4) - FloatAt(player + kRefPositionOffset + 4);
		const float d = std::sqrt(dx * dx + dy * dy);
		if (d < bestDistance) {
			bestDistance = d;
			best = actor;
		}
	}
	return best;
}

// The grab's struggle (GrabLogic.h StrugglePressesNeeded): the living
// walkers within `radius` of the player, in the same interior or worldspace.
UInt32 WalkersNearPlayer(float radius) {
	static HordeCandidate walkers[kHordeCandidatesMost];
	const UInt32 count = HordeCandidates(walkers, kHordeCandidatesMost);
	const UInt32 player = LookupForm(0x14);
	UInt32 within = 0;  // not "near": a Windows macro
	for (UInt32 i = 0; i < count && LooksLikeObject(player); ++i) {
		if (!walkers[i].alive) {
			continue;
		}
		const float d = NearestWalkerDistance(player, &walkers[i], 1);
		within += d >= 0.0f && d <= radius ? 1u : 0u;
	}
	return within;
}

// 4.17: the heads OBVR reported since the last frame tick - a walker lying to
// rise again leaves the list for good (its corpse now lootless, its end
// counted for fame - the player cut it), a living one is killed (its death
// finds the head noted).
void StepHeads() {
	for (UInt32 i = 0; i < g_headsDueCount; ++i) {
		const UInt32 refId = g_headsDue[i];
		const UInt32 ref = LookupForm(refId);
		const bool walker = LooksLikeObject(ref) && IsWalkerRef(ref);
		const bool waiting = FindWaiting(g_list, refId) >= 0;
		const HeadAction action = HeadActionFor(walker, waiting, walker && IsDead(ref));
		if (action == HeadAction::EndWaiting) {
			Unlist(g_list, refId);
			if (walker && BlocksLoot(g_settings.noLoot, true, IsRisen(g_risenSet, refId)) && g_lootlessCount < 32) {
				g_lootless[g_lootlessCount++] = refId;
			}
			if (walker && g_settings.famePerKills > 0 && CountWalkerKill(g_fame, g_settings.famePerKills)) {
				++g_famePending;
			}
			g_log("End: %s %08X ended - its head is off, it gets up no more; %u waiting", walker ? "walker" : "the dead",
			      refId, g_list.count);
			if (walker) {
				NoteSiegeWalkerEnded(refId);
				NoteCampWalkerEnded(refId);
			}
		} else if (action == HeadAction::Kill) {
			const bool killed = ConsoleOn(ref, "Kill");
			g_log("End: walker %08X lost its head alive - killed (handed to xOBSE: %d)", refId, killed ? 1 : 0);
		} else if (action == HeadAction::Ignore) {
			g_log("End: %08X is no walker and waits for no rise - noted, its death keeps it down", refId);
		}
	}
	g_headsDueCount = 0;
}

// NoLoot: the engine's SetDestroyed on each walker that died since the last
// frame - the CS wiki: on an actor it "prevents the actor from being
// activated for conversation, looting, or pick pocketing".
void StepLootless() {
	for (UInt32 i = 0; i < g_lootlessCount; ++i) {
		const UInt32 ref = LookupForm(g_lootless[i]);
		const bool done = LooksLikeObject(ref) && IsActor(ref) && ConsoleOn(ref, "SetDestroyed 1");
		g_log("Loot: walker %08X can no longer be activated (SetDestroyed handed to xOBSE: %d)", g_lootless[i],
		      done ? 1 : 0);
	}
	g_lootlessCount = 0;
}

// Fame: the points the death path earned, through the engine's own
// ModPCFame (the CS wiki: "Adds the value to the player character current
// fame value").
void StepFame() {
	if (g_famePending == 0) {
		return;
	}
	const UInt32 player = LookupForm(kPlayerRefId);
	char line[32];
	std::snprintf(line, sizeof(line), "ModPCFame %u", g_famePending);
	const bool handed = LooksLikeObject(player) && ConsoleOn(player, line);
	g_log("Fame: %u point%s for walkers cut down (ModPCFame handed to xOBSE: %d)", g_famePending,
	      g_famePending == 1 ? "" : "s", handed ? 1 : 0);
	g_famePending = 0;
}

// The safeguard: once a second, the victims dead AfterSeconds, loaded, with
// no living walker within Radius get up where they fell - the engine's own
// raise, as RaiseAsSelf calls it, with the get-up animation.
void StepSafeguardInGame(float dt) {
	// Test switch: TestVictim brought beside the player 30 s into the
	// session and killed at 38 s, through RunScriptLine2 on the reference
	// itself - the harness's console lines "0002CA3B.moveto player" did not
	// take on an esm reference (safeguard-home.txt, 2026-11-05 10:07: it
	// stayed in its house, no 3D); then where it stands, every 5 s.
	static float s_victimTime = 0.0f;
	static UInt32 s_victimStep = 0;
	if (g_settings.safeguard.testVictim != 0 && s_victimStep < 2) {
		s_victimTime += dt;
		const UInt32 v = LookupForm(g_settings.safeguard.testVictim);
		if (s_victimStep == 0 && s_victimTime >= 30.0f && LooksLikeObject(v)) {
			s_victimStep = 1;
			g_log("Safeguard: test - TestVictim brought beside the player (handed to xOBSE: %d)",
			      ConsoleOn(v, "MoveTo player 0 150 0") ? 1 : 0);
		} else if (s_victimStep == 1 && s_victimTime >= 38.0f && LooksLikeObject(v)) {
			s_victimStep = 2;
			g_log("Safeguard: test - TestVictim killed (handed to xOBSE: %d)", ConsoleOn(v, "Kill") ? 1 : 0);
		}
	}
	static float s_victimClock = 0.0f;
	s_victimClock += dt;
	if (g_settings.safeguard.testVictim != 0 && s_victimClock >= 5.0f) {
		s_victimClock = 0.0f;
		const UInt32 v = LookupForm(g_settings.safeguard.testVictim);
		float listed = -1.0f;
		for (UInt32 i = 0; i < g_safeguard.count; ++i) {
			if (g_safeguard.entries[i].refId == g_settings.safeguard.testVictim) {
				listed = g_safeguard.entries[i].seconds;
			}
		}
		g_log("Safeguard: test - TestVictim on the list %.1f s (-1 not), in the player's reach %d; enabled %d",
		      listed, LooksLikeObject(v) && InPlayersReach(v) ? 1 : 0, g_settings.safeguard.enabled ? 1 : 0);
		g_log("Safeguard: test - TestVictim %08X found %d, an actor %d, dead %d, cell %08X, 3D %d, at %.0f %.0f %.0f",
		      g_settings.safeguard.testVictim, LooksLikeObject(v) ? 1 : 0, LooksLikeObject(v) && IsActor(v) ? 1 : 0,
		      LooksLikeObject(v) && IsActor(v) && IsDead(v) ? 1 : 0,
		      LooksLikeObject(v) ? FormIdOf(Read(v + kRefParentCellOffset)) : 0,
		      LooksLikeObject(v) && Read(v + kRefNiNodeOffset) != 0 ? 1 : 0, LooksLikeObject(v) ? FloatAt(v + kRefPositionOffset) : 0.0f,
		      LooksLikeObject(v) ? FloatAt(v + kRefPositionOffset + 4) : 0.0f,
		      LooksLikeObject(v) ? FloatAt(v + kRefPositionOffset + 8) : 0.0f);
	}
	if (g_unclaimedCount > 0) {
		static HordeCandidate around[kHordeCandidatesMost];  // not `near`: a Windows macro
		const UInt32 aroundCount = HordeCandidates(around, kHordeCandidatesMost);
		for (UInt32 i = 0; i < g_unclaimedCount; ++i) {
			const UInt32 ref = LookupForm(g_unclaimed[i]);
			const bool walkersThere = LooksLikeObject(ref) && IsActor(ref) &&
			                          WalkerWithin(ref, kSafeguardNearUnits, around, aroundCount);
			const bool noted = walkersThere && NoteVictim(g_safeguard, g_unclaimed[i]);
			g_log("Safeguard: %08X died without a killer - %s (%u on the list)", g_unclaimed[i],
			      !walkersThere ? "no walker within 1000 units, not the walkers' doing"
			                    : (noted ? "a walker near: gets up again once it is safe" : "the list is full, it stays dead"),
			      g_safeguard.count);
		}
		g_unclaimedCount = 0;
	}
	g_safeguardClock += dt;
	if (g_safeguardClock < 1.0f || g_safeguard.count == 0) {
		return;
	}
	const float elapsed = g_safeguardClock;
	g_safeguardClock = 0.0f;
	static HordeCandidate walkers[kHordeCandidatesMost];
	const UInt32 walkerCount = HordeCandidates(walkers, kHordeCandidatesMost);
	const float radius = g_settings.safeguard.radius;
	g_safeguardStatusClock += elapsed;
	if (g_safeguardStatusClock >= 10.0f && g_safeguardStatusLeft > 0) {
		g_safeguardStatusClock = 0.0f;
		for (UInt32 i = 0; i < g_safeguard.count && i < 8 && g_safeguardStatusLeft > 0; ++i, --g_safeguardStatusLeft) {
			const SafeguardEntry& entry = g_safeguard.entries[i];
			const UInt32 ref = LookupForm(entry.refId);
			const bool loaded = LooksLikeObject(ref) && Read(ref + kRefNiNodeOffset) != 0 && InPlayersReach(ref);
			const float nearest = LooksLikeObject(ref) ? NearestWalkerDistance(ref, walkers, walkerCount) : -1.0f;
			g_log("Safeguard: %08X still down - dead %.0f s, %s, the nearest living walker %.0f units off (-1 none; "
			      "up once %.0f s and beyond %.0f)",
			      entry.refId, entry.seconds, loaded ? "loaded" : "not loaded", nearest, g_settings.safeguard.afterSeconds,
			      radius);
		}
	}
	UInt32 due[8];
	const UInt32 count = StepSafeguard(
		g_safeguard, g_settings.safeguard, elapsed,
		[](UInt32 id) {
			const UInt32 ref = LookupForm(id);
			if (!LooksLikeObject(ref)) {
				return VictimNow::Missing;
			}
			if (!IsActor(ref)) {
				return VictimNow::Gone;
			}
			return IsDead(ref) ? VictimNow::Dead : VictimNow::Alive;
		},
		[&](UInt32 id) {
			// Loaded and where the player is: an unloaded body - or one whose cell
			// the game only keeps in its buffer - waits for the player to come
			// back; a raise without 3D is not read yet (spec 4.11b).
			const UInt32 ref = LookupForm(id);
			return Read(ref + kRefNiNodeOffset) != 0 && InPlayersReach(ref) &&
			       !WalkerWithin(ref, radius, walkers, walkerCount);
		},
		[](UInt32 id, VictimNow now, float seconds) {
			g_log("Safeguard: %08X off the list after %.0f s dead - %s", id, seconds,
			      now == VictimNow::Alive     ? "alive again by other means (a script, a spell, another mod)"
			      : now == VictimNow::Missing ? "not held by the game for three game days (its cell reset, presumably)"
			                                  : "gone from the game (no actor any more)");
		},
		due, 8, GameDaysNow());
	for (UInt32 i = 0; i < count; ++i) {
		const UInt32 ref = LookupForm(due[i]);
		const UInt32 fn = Read(Read(ref) + kActorVtableResurrect);
		if (fn < kTextStart || fn >= kTextEnd) {
			g_log("Safeguard: %08X has no Resurrect at vtable+0x20C (%08X), left down", due[i], fn);
			continue;
		}
		// Where it goes once up (RaiseAtHome), read before the raise.
		float start[3] = {};
		HomeFacts home;
		home.startKnown = StartPositionOf(ref, start);
		home.homeCell = HomeCellOf(ref);
		home.homeInterior = LooksLikeObject(home.homeCell) && (Read8(home.homeCell + kCellFlagsOffset) & 1) != 0;
		const char* homeId = home.homeInterior ? CellEditorId(home.homeCell) : nullptr;
		home.homeHasEditorId = homeId != nullptr && homeId[0] != '\0';
		home.cellNow = Read(ref + kRefParentCellOffset);
		const HomeMove move = HomeMoveFor(g_settings.safeguard.raiseAtHome, home);
		const UInt32 has3D = Read(ref + kRefNiNodeOffset) != 0 ? 1u : 0u;
		using ResurrectFn = void(__fastcall*)(void* self, void* edx, UInt32 one, UInt32 withModel, UInt32 animate);
		reinterpret_cast<ResurrectFn>(fn)(reinterpret_cast<void*>(ref), nullptr, 1, has3D, 1);
		NoteRaised(ref, "the safeguard");
		bool moved = false;
		if (move == HomeMove::PositionCell) {
			char line[160];
			std::snprintf(line, sizeof(line), "PositionCell %.0f %.0f %.0f %.0f %s", start[0], start[1], start[2],
			              FloatAt(ref + kRefRotationOffset + 8) * 57.29578f, homeId);
			moved = ConsoleOn(ref, line);
		}
		g_log("Safeguard: %08X home - start %.0f %.0f %.0f (known %d), its editor cell %08X (%s, %s), lies in %08X: "
		      "%s%s",
		      due[i], start[0], start[1], start[2], home.startKnown ? 1 : 0, FormIdOf(home.homeCell),
		      home.homeInterior ? "an interior" : "outdoors or none", home.homeHasEditorId ? homeId : "no editor ID",
		      FormIdOf(home.cellNow), HomeMoveText(move),
		      move == HomeMove::PositionCell ? (moved ? " (PositionCell handed over)" : " (PositionCell refused)") : "");
		if (move == HomeMove::PositionCell) {
			g_log("Safeguard: %08X after the move in %08X at %.0f %.0f %.0f", due[i],
			      FormIdOf(Read(ref + kRefParentCellOffset)), FloatAt(ref + kRefPositionOffset),
			      FloatAt(ref + kRefPositionOffset + 4), FloatAt(ref + kRefPositionOffset + 8));
		}
		// On its way: its AI packages asked anew, so it walks back to its
		// schedule - home, its shop (Nadi, 2026-11-04: raised at home if easy,
		// else this; the home teleport needs the start cell, ExtraStarting-
		// WorldOrCell 0x53, not read yet - spec 4.11b).
		const bool sent = ConsoleOn(ref, "EvaluatePackage");
		g_log("Safeguard: %08X (base %08X) gets up again at %.0f %.0f %.0f, no walker within %.0f (3D %u, dead to the "
		      "engine now: %d; its packages asked anew: %d); %u still down",
		      due[i], FormIdOf(Read(ref + kRefBaseFormOffset)), FloatAt(ref + kRefPositionOffset),
		      FloatAt(ref + kRefPositionOffset + 4), FloatAt(ref + kRefPositionOffset + 8), radius, has3D,
		      IsDead(ref) ? 1 : 0, sent ? 1 : 0, g_safeguard.count);
	}
}

// The combat guard's gaps (CombatGuardLogic.h CombatGaps), a line every 10 s
// while new StopCombat lines came.
void StepCombatGaps(float dt) {
	g_combatGapsClock += dt;
	const CombatGaps& c = g_combatGaps;
	const UInt32 total = c.heldSameFrame + c.heldLater + c.sentNear + c.sentFar;
	if (g_combatGapsClock < 10.0f || total == g_combatGapsLogged) {
		return;
	}
	g_combatGapsClock = 0.0f;
	g_combatGapsLogged = total;
	char least[16] = "none";
	if (c.leastSent != kCombatGapNone) {
		std::snprintf(least, sizeof(least), "%u", c.leastSent);
	}
	g_log("Combat guard: %u StopCombat lines (hold %u frames) - held back %u in the StartCombat's frame, %u later; "
	      "sent %u within %u frames of one, %u later or with none; least gap sent %s",
	      total, g_settings.combatGuardFrames, c.heldSameFrame, c.heldLater, c.sentNear, kCombatGapNearFrames, c.sentFar,
	      least);
}

void ReportTiming(float dt) {
	if (!g_settings.stepTiming) {
		return;
	}
	EndTimingFrame(g_timing);
	g_timingClock += dt;
	if (g_timingClock < kTimingReportSeconds || g_timing.frames == 0) {
		return;
	}
	if (g_qpcFrequency == 0) {
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		g_qpcFrequency = static_cast<unsigned long long>(f.QuadPart);
	}
	g_log("Timing: %u frames - Walkers' tick %.1f us a frame on average, %.1f us the most; %u console lines",
	      g_timing.frames, TimingMicros(g_timing.frameTotal, g_qpcFrequency) / g_timing.frames,
	      TimingMicros(g_timing.frameMost, g_qpcFrequency), g_consoleLines);
	g_consoleLines = 0;
	for (UInt32 i = 0; i < g_timing.count; ++i) {
		if (g_timing.steps[i].name != nullptr && g_timing.steps[i].total > 0) {
			g_log("Timing:   %-14s %8.2f us mean, %8.1f us most", g_timing.steps[i].name,
			      TimingMean(g_timing, i, g_qpcFrequency), TimingMicros(g_timing.steps[i].most, g_qpcFrequency));
		}
	}
	for (ConsoleVerb& v : g_consoleVerbs) {
		if (v.count > 0) {
			g_log("Timing:   console %-16s %4u lines, %8.1f us in all", v.word, v.count,
			      TimingMicros(v.ticks, g_qpcFrequency));
		}
		v = ConsoleVerb{};
	}
	ResetTimingPeriod(g_timing);
	g_timingClock = 0.0f;
}

// [Debug] PoolProbe (read 2026-11-20 from the EXE): pool 12 is
// *(0x00B3308C) (the pools by size/4 at 0x00B33080), its base +0x40, free
// head +0x44, block size +0x100, page uses +0x108, pages +0x10C, size +0x110;
// the heap's lock the critical section 0x00B32B80 - taken without waiting,
// the frame skipped when another thread holds it.
void StepPoolProbe() {
	static bool s_said = false;
	static bool s_broken = false;
	static UInt32 s_checked = 0;
	static UInt32 s_skipped = 0;
	const UInt32 pool = *reinterpret_cast<const UInt32*>(0x00B3308C);
	if (pool == 0) {
		return;
	}
	if (!s_said) {
		s_said = true;
		g_log("Pool probe: on - pool 12 at %08X, block size %u, base %08X, %u bytes", pool, Read(pool + 0x100),
		      Read(pool + 0x40), Read(pool + 0x110));
	}
	auto* lock = reinterpret_cast<CRITICAL_SECTION*>(0x00B32B80);
	if (!TryEnterCriticalSection(lock)) {
		++s_skipped;
		return;
	}
	PoolView v;
	v.base = Read(pool + 0x40);
	v.size = Read(pool + 0x110);
	v.blockSize = Read(pool + 0x100);
	v.pageUses = reinterpret_cast<const UInt16*>(Read(pool + 0x108));
	v.pages = Read(pool + 0x10C);
	const UInt32 head = Read(pool + 0x44);
	PoolLinkFault fault = CheckPoolLink(v, head);
	UInt32 next = 0;
	if (fault == PoolLinkFault::None && head != 0) {
		next = Read(head + 4);
		fault = CheckPoolLink(v, next);
	}
	LeaveCriticalSection(lock);
	++s_checked;
	if (s_checked % 36000 == 0) {
		g_log("Pool probe: %u frames checked, %u skipped (the lock held), pool 12 sound", s_checked, s_skipped);
	}
	if (fault == PoolLinkFault::None || s_broken) {
		return;
	}
	s_broken = true;
	g_log("Pool probe: BROKEN at frame %u - head %08X, next %08X: %s (base %08X, %u bytes); the plugin's last console "
	      "lines:",
	      g_frame, head, next, PoolLinkFaultName(fault), v.base, v.size);
	for (UInt32 k = 0; k < 16; ++k) {
		const ProbeLine& p = g_probeLines[(g_probeLineNext + k) % 16];
		if (p.text[0] != '\0') {
			g_log("Pool probe:   frame %u on %08X: %s", p.frame, p.ref, p.text);
		}
	}
}

void Tick() {
	++g_frame;
	if (g_settings.poolProbe) {
		StepPoolProbe();
	}
	if (!g_deathWatchOn && !TryRegisterDeath()) {
		return;
	}
	const float dt = TickSeconds(*reinterpret_cast<const float*>(kFrameSeconds), MenuOpen(kMenuDialog));
	Timed(0, "find", [] {
		FindWalkers();
		FindMoo();
	});
	Timed(1, "leveling", [dt] { StepLevelingChecks(dt); });
	Timed(2, "link", [dt] {
		StepLink(dt);
		StepLinkPageTest(dt);
	});
	Timed(3, "moo", [dt] { StepMooStripping(dt); });
	Timed(4, "spawns", [dt] { StepSpawns(dt); });
	Timed(5, "dungeons", [dt] {
		StepDungeonPool(g_settings.dungeonsOnlyChosen, g_log);
		StepDungeonQuestRefs(dt, g_log);
		// the realms first: a home is claimed before a held place may roll there
		StepNecroInGame(dt, g_log);
		StepNecroTeams(dt, g_log);
		StepDungeonsInGame(dt, g_log);
	});
	Timed(6, "night", [dt] { StepNight(dt); });
	Timed(7, "walkers", [dt] { StepWalkers(dt); });
	Timed(8, "grab", [dt] { StepGrabInGame(dt); });
	Timed(9, "horde", [dt] {
		StepBandsInGame(dt, g_settings.bands, g_invadersNow, &ConsoleOn, &IsDead, g_log);
		StepPlacer(dt);
		StepBanishInGame(dt);
		StepMarchWeatherInGame(dt);
		StepCrowdInGame(dt);
		StepCapInGame(dt);
		// the hordes move the bands' members too: the necromancers' walkers (4.23 B step 4)
		if (Apocalypse(g_settings.invaders) || DaedraOn(g_settings.invaders) || g_settings.invaders.necromancers) {
			StepHordeInGame(dt, &HordeCandidatesNow, &ConsoleOn, &IsDead, g_log);
		}
	});
	Timed(10, "safeguard", [dt] { StepSafeguardInGame(dt); });
	Timed(11, "news", [dt] { StepNewsInGame(dt, HordeHeadingCity(), g_log); });
	Timed(12, "siege", [dt] { StepSiegeInGame(dt); });
	Timed(13, "camps", [dt] { StepCampsInGame(dt); });
	Timed(14, "disguise", [dt] {
		StepDisguiseInGame(dt);
		StepOnboardingInGame(dt);
		StepDaedricDisguiseInGame(dt);
		StepCombatTrace(dt);
		StepCombatGaps(dt);
	});
	Timed(15, "heads", [] {
		StepHeads();
		SendCuts();
		StepLootless();
		StepFame();
	});
	Timed(16, "risen", [] {
		if (g_risenWatching) {
			StepRisenWatch();
		}
	});
	Timed(17, "stand", [dt] {
		StepStandWatch(dt);
		if (g_swap.active) {
			StepSwapInFlight(dt);
		}
	});
	Timed(18, "waiting", [dt] {
		// The cap full (CapLogic.h): nobody rises now, the clocks stand.
		if (g_list.count == 0 || CapFullNow()) {
			return;
		}
		UInt32 due[kWaitingMost];
		const UInt32 dueCount = TickWaiting(g_list, dt, &PresenceOf, due, kWaitingMost, GameDaysNow());
		for (UInt32 i = 0; i < dueCount; ++i) {
			Raise(due[i]);
		}
	});
	ReportTiming(dt);
}

void OnSave(void*) {
	UInt8 image[kWaitingImageMost];
	const UInt32 length = WaitingImage(g_list, image, sizeof(image));
	if (!g_serialization->OpenRecord(kWaitingRecordType, kWaitingRecordVersion) ||
	    !g_serialization->WriteRecordData(image, length)) {
		g_log("Co-save: the waiting list could not be written (%u waiting)", g_list.count);
		return;
	}
	const UInt32 gone = KeepRisen(g_risenSet, [](UInt32 id) { return LooksLikeObject(LookupForm(id)); });
	UInt8 risen[kRisenImageMost];
	const UInt32 risenLength = RisenImage(g_risenSet, risen, sizeof(risen));
	const bool risenWritten = g_serialization->OpenRecord(kRisenRecordType, kRisenRecordVersion) &&
	                          g_serialization->WriteRecordData(risen, risenLength);
	UInt8 fame[kFameImageBytes];
	const UInt32 fameLength = FameImage(g_fame, fame, sizeof(fame));
	const bool fameWritten = g_serialization->OpenRecord(kFameRecordType, kFameRecordVersion) &&
	                         g_serialization->WriteRecordData(fame, fameLength);
	static UInt8 safe[kSafeguardImageMost];
	const UInt32 safeLength = SafeguardImage(g_safeguard, safe, sizeof(safe));
	const bool safeWritten = g_serialization->OpenRecord(kSafeguardRecordType, kSafeguardRecordVersion) &&
	                         g_serialization->WriteRecordData(safe, safeLength);
	g_log("Co-save: %u killed by walkers still to get up %s", g_safeguard.count,
	      safeWritten ? "written" : "could not be written");
	UInt8 news[kNewsImageBytes];
	const UInt32 newsLength = NewsImage(CurrentNews(), news, sizeof(news));
	const bool newsWritten = g_serialization->OpenRecord(kNewsRecordType, kNewsRecordVersion) &&
	                         g_serialization->WriteRecordData(news, newsLength);
	if (!newsWritten) {
		g_log("Co-save: the cities' attacks for the news could not be written");
	}
	UInt8 siege[kSiegeImageBytes];
	const UInt32 siegeLength = SiegeImage(CurrentSieges(), siege, sizeof(siege));
	if (!g_serialization->OpenRecord(kSiegeRecordType, kSiegeRecordVersion) ||
	    !g_serialization->WriteRecordData(siege, siegeLength)) {
		g_log("Co-save: the sieges could not be written");
	}
	UInt8 camps[kCampImageBytes];
	const UInt32 campsLength = CampImage(CurrentCamps(), camps, sizeof(camps));
	if (!g_serialization->OpenRecord(kCampRecordType, kCampRecordVersion) ||
	    !g_serialization->WriteRecordData(camps, campsLength)) {
		g_log("Co-save: the camps could not be written");
	}
	UInt8 dungeons[kDungeonImageBytes];
	const UInt32 dungeonsLength = DungeonImage(CurrentDungeons(), dungeons, sizeof(dungeons));
	const bool dungeonsWritten = g_serialization->OpenRecord(kDungeonRecordType, kDungeonRecordVersion) &&
	                             g_serialization->WriteRecordData(dungeons, dungeonsLength);
	static UInt8 occupants[kDungeonOccupantImageMost];
	const UInt32 occupantsLength = OccupantImage(CurrentDungeonOccupants(), occupants, sizeof(occupants));
	const bool occupantsWritten =
	    g_serialization->OpenRecord(kDungeonOccupantRecordType, kDungeonOccupantRecordVersion) &&
	    g_serialization->WriteRecordData(occupants, occupantsLength);
	UInt8 necro[kNecroImageBytes];
	const UInt32 necroLength = NecroImage(CurrentNecro(), CurrentNecroBands(), necro, sizeof(necro));
	const bool necroWritten = g_serialization->OpenRecord(kNecroRecordType, kNecroRecordVersion) &&
	                          g_serialization->WriteRecordData(necro, necroLength);
	g_log("Co-save: %u necromancers' bosses and %u of their far bands %s", CurrentNecro().count,
	      CurrentNecroBands().count, necroWritten ? "written" : "could not be written");
	g_log("Co-save: %u held dungeons %s, %u occupants taken out of them %s", CurrentDungeons().count,
	      dungeonsWritten ? "written" : "could not be written", CurrentDungeonOccupants().count,
	      occupantsWritten ? "written" : "could not be written");
	static UInt8 bands[kBandImageMost];
	const UInt32 bandsLength = BandsImage(bands, sizeof(bands));
	const bool bandsWritten = bandsLength > 0 && g_serialization->OpenRecord(kBandRecordType, kBandImageVersion) &&
	                          g_serialization->WriteRecordData(bands, bandsLength);
	g_log("Co-save: %u far bands and %u band members %s", FarBandCount(), BandMemberCount(),
	      bandsWritten ? "written" : "could not be written");
	static UInt8 placed[512];
	const UInt32 placedLength = PlacerImage(placed, sizeof(placed));
	const bool placedWritten = g_serialization->OpenRecord(kPlaceRecordType, kPlaceRecordVersion) &&
	                           g_serialization->WriteRecordData(placed, placedLength);
	g_log("Co-save: %u placed Daedra still in the world %s", placedLength / 4,
	      placedWritten ? "written (deleted after the load)" : "could not be written");
	static UInt8 capped[kCapImageMost];
	const UInt32 cappedLength = CapImageNow(capped, sizeof(capped));
	const bool cappedWritten = g_serialization->OpenRecord(kCapRecordType, kCapRecordVersion) &&
	                           g_serialization->WriteRecordData(capped, cappedLength);
	g_log("Co-save: %u walkers waiting out of the world %s", cappedLength / 4,
	      cappedWritten ? "written" : "could not be written");
	static UInt8 piles[kPileImageMost];
	const UInt32 pilesLength = BanishPileImage(piles, sizeof(piles));
	const bool pilesWritten = g_serialization->OpenRecord(kPileRecordType, kPileRecordVersion) &&
	                          g_serialization->WriteRecordData(piles, pilesLength);
	g_log("Co-save: %u piles of banished Daedra %s", pilesLength / 4, pilesWritten ? "written" : "could not be written");
	static UInt8 teams[kTeamImageMost];
	const UInt32 teamsLength = NecroTeamsImage(g_risenTeams, teams, sizeof(teams));
	const bool teamsWritten = teamsLength > 0 && g_serialization->OpenRecord(kTeamRecordType, kTeamRecordVersion) &&
	                          g_serialization->WriteRecordData(teams, teamsLength);
	g_log("Co-save: %u walkers' teams and %u fallen waiting to rise with one %s (the pool's and a siege's taken again "
	      "in play)",
	      teamsLength >= 4 ? static_cast<UInt32>(teams[0] | (teams[1] << 8)) : 0u, g_risenTeams.count,
	      teamsWritten ? "written" : "could not be written");
	UInt8 gateQuest[kGateQuestImageBytes];
	const UInt32 gateQuestLength = GateQuestImageNow(gateQuest, sizeof(gateQuest));
	const bool gateQuestWritten = g_serialization->OpenRecord(kGateQuestRecordType, kGateQuestRecordVersion) &&
	                              g_serialization->WriteRecordData(gateQuest, gateQuestLength);
	g_log("Co-save: the gate quest (gate %d) %s", GateQuestGate(), gateQuestWritten ? "written" : "could not be written");
	g_log("Co-save: %u waiting written; %u risen walkers %s (%u gone from the game dropped); %u walker kills toward "
	      "the next point of fame %s",
	      g_list.count, g_risenSet.count, risenWritten ? "written" : "could not be written", gone, g_fame.kills,
	      fameWritten ? "written" : "could not be written");
}

bool ResolveSaved(UInt32 savedId, UInt32& loadedId) {
	return g_serialization->ResolveRefID(savedId, &loadedId);
}

void OnLoad(void*) {
	g_linkSynced = false;
	g_linkLoadFrame = g_frame;
	g_linkPageClock = 0.0f;
	g_list = WaitingList{};
	g_risenSet = RisenSet{};
	g_risenTeams = RisenTeams{};
	g_stand = StandWatch{};
	g_fame = FameCount{};
	g_famePending = 0;
	g_lootlessCount = 0;
	g_mooStrip = MooStrip{};
	g_safeguard = SafeguardList{};
	g_safeguardClock = 0.0f;
	g_unclaimedCount = 0;
	ResetHorde();
	ResetBands();
	ResetPlacer();
	ResetBanish();
	ResetGrabInGame();
	CurrentNews() = NewsState{};
	ReleaseSiegeLocks();
	CurrentSieges() = SiegeState{};
	ResetSiegeInGame();
	CurrentCamps() = CampsState{};
	ResetCampsInGame();
	ResetDungeonsInGame();
	ResetNecroInGame();
	ResetDisguise();
	ResetOnboarding();
	ResetDaedricDisguise();
	ResetMarchWeather();
	ResetCrowd();
	ResetCap();
	g_banished.clear();
	if (g_replace.enabled) {
		g_spawnsAgainSeconds = 5.0f;
	}
	UInt32 type = 0;
	UInt32 version = 0;
	UInt32 length = 0;
	while (g_serialization->GetNextRecordInfo(&type, &version, &length)) {
		if (type == kSafeguardRecordType) {
			if ((version != 1 && version != kSafeguardRecordVersion) || length > kSafeguardImageMost) {
				g_log("Co-save: a safeguard list of version %u, %u bytes: not read", version, length);
				continue;
			}
			static UInt8 safe[kSafeguardImageMost];
			const UInt32 read = g_serialization->ReadRecordData(safe, length);
			const bool whole = ReadSafeguardImage(g_safeguard, safe, read, &ResolveSaved, version);
			g_log("Co-save: %u killed by walkers still to get up read%s", g_safeguard.count,
			      whole ? "" : " (the record cut short)");
			continue;
		}
		if (type == kTeamRecordType) {
			static UInt8 teams[kTeamImageMost];
			const UInt32 read = version == kTeamRecordVersion && length <= sizeof(teams)
			                        ? g_serialization->ReadRecordData(teams, length)
			                        : 0;
			static TeamEntry kept[kTeamsSavedMost];
			UInt32 keptCount = 0;
			const bool whole = ReadTeamImage(teams, read, &ResolveSaved, kept, keptCount, kTeamsSavedMost, g_risenTeams);
			RestoreNecroTeams(kept, keptCount);
			g_log("Co-save: %u walkers' teams and %u fallen waiting to rise with one read (version %u)%s", keptCount,
			      g_risenTeams.count, version, whole ? "" : " (version or length off: what came before kept)");
			continue;
		}
		if (type == kGateQuestRecordType) {
			UInt8 gateQuest[kGateQuestImageBytes];
			const UInt32 read = version == kGateQuestRecordVersion && length <= sizeof(gateQuest)
			                        ? g_serialization->ReadRecordData(gateQuest, length)
			                        : 0;
			ReadGateQuestNow(gateQuest, read);
			g_log("Co-save: the gate quest read - gate %d", GateQuestGate());
			continue;
		}
		if (type == kPileRecordType) {
			static UInt8 piles[kPileImageMost];
			const UInt32 read = version == kPileRecordVersion && length <= sizeof(piles)
			                        ? g_serialization->ReadRecordData(piles, length)
			                        : 0;
			const UInt32 piled = ReadBanishPileImage(piles, read, &ResolveSaved);
			g_log("Co-save: %u piles of banished Daedra read (%u bytes) - taken away once the player is far", piled, read);
			continue;
		}
		if (type == kCapRecordType) {
			static UInt8 capped[kCapImageMost];
			const UInt32 read = version == kCapRecordVersion && length <= sizeof(capped)
			                        ? g_serialization->ReadRecordData(capped, length)
			                        : 0;
			ReadCapImageNow(capped, read, &ResolveSaved);
			continue;
		}
		if (type == kPlaceRecordType) {
			static UInt8 placed[512];
			const UInt32 read = version == kPlaceRecordVersion && length <= sizeof(placed)
			                        ? g_serialization->ReadRecordData(placed, length)
			                        : 0;
			ReadPlacerImage(placed, read, &ResolveSaved);
			continue;
		}
		if (type == kBandRecordType) {
			static UInt8 bands[kBandImageMost];
			const UInt32 read = length <= sizeof(bands) ? g_serialization->ReadRecordData(bands, length) : 0;
			const bool whole = ReadBandsImage(bands, read, version, &ResolveSaved);
			g_log("Co-save: %u far bands and %u band members read (version %u)%s", FarBandCount(), BandMemberCount(),
			      version, whole ? "" : " (version or length off: none)");
			continue;
		}
		if (type == kNewsRecordType) {
			UInt8 news[kNewsImageBytes];
			const UInt32 read =
				version >= 1 && version <= kNewsRecordVersion && length <= sizeof(news)
					? g_serialization->ReadRecordData(news, length)
					: 0;
			const bool whole = ReadNewsImage(CurrentNews(), news, read);
			UInt32 attacked = 0;
			for (float days : CurrentNews().lastAttackDays) {
				attacked += days >= 0.0f ? 1u : 0u;
			}
			g_log("Co-save: %u cities' last attack for the news read, a horde last seen heading for city %d at game "
			      "day %.3f (version %u)%s",
			      attacked, CurrentNews().headingCity, CurrentNews().headingDays, version,
			      whole ? "" : " (version or length off: none)");
			continue;
		}
		if (type == kSiegeRecordType) {
			UInt8 siege[kSiegeImageBytes];
			const UInt32 read = version >= 1 && version <= kSiegeRecordVersion && length <= sizeof(siege)
			                        ? g_serialization->ReadRecordData(siege, length)
			                        : 0;
			const bool whole = ReadSiegeImage(CurrentSieges(), siege, read);
			UInt32 active = 0;
			for (const CitySiege& c : CurrentSieges().cities) {
				active += c.active ? 1u : 0u;
			}
			g_log("Co-save: %u sieges on read (version %u)%s", active, version,
			      whole ? "" : " (version or length off: none)");
			continue;
		}
		if (type == kCampRecordType) {
			UInt8 camps[kCampImageBytes];
			const UInt32 read = (version == 2 || version == kCampRecordVersion) && length <= sizeof(camps)
			                        ? g_serialization->ReadRecordData(camps, length)
			                        : 0;
			const bool whole = ReadCampImage(CurrentCamps(), camps, read);
			UInt32 attacked = 0;
			UInt32 overrun = 0;
			UInt32 byDaedra = 0;
			for (const Camp& c : CurrentCamps().camps) {
				attacked += c.status == CampStatus::Attacked ? 1u : 0u;
				overrun += c.status == CampStatus::Overrun ? 1u : 0u;
				byDaedra += c.status == CampStatus::Attacked && c.daedra ? 1u : 0u;
			}
			g_log("Co-save: the camps read - %u attacked (%u by Daedra), %u overrun (version %u)%s", attacked, byDaedra,
			      overrun, version, whole ? "" : " (version or length off: all living)");
			continue;
		}
		if (type == kDungeonOccupantRecordType) {
			static UInt8 occupants[kDungeonOccupantImageMost];
			const UInt32 read = version == kDungeonOccupantRecordVersion && length <= sizeof(occupants)
			                        ? g_serialization->ReadRecordData(occupants, length)
			                        : 0;
			const bool whole = ReadOccupantImage(CurrentDungeonOccupants(), occupants, read, &ResolveSaved);
			g_log("Co-save: %u occupants taken out of held dungeons read (version %u)%s",
			      CurrentDungeonOccupants().count, version, whole ? "" : " (version or length off: none)");
			continue;
		}
		if (type == kNecroRecordType) {
			UInt8 necro[kNecroImageBytes];
			const UInt32 read = version >= 2 && version <= kNecroRecordVersion && length <= sizeof(necro)
			                        ? g_serialization->ReadRecordData(necro, length)
			                        : 0;
			const bool whole =
			    ReadNecroImage(CurrentNecro(), CurrentNecroBands(), necro, read, kDungeonCandidateCountForSave());
			g_log("Co-save: %u necromancers' bosses read, %u of them alive, %u far bands (version %u)%s",
			      CurrentNecro().count, NecroAlive(CurrentNecro()), CurrentNecroBands().count, version,
			      whole ? "" : " (version or length off: a new set rises)");
			continue;
		}
		if (type == kDungeonRecordType) {
			UInt8 dungeons[kDungeonImageBytes];
			const UInt32 read = version == kDungeonRecordVersion && length <= sizeof(dungeons)
			                        ? g_serialization->ReadRecordData(dungeons, length)
			                        : 0;
			const bool whole = ReadDungeonImage(CurrentDungeons(), dungeons, read, kDungeonCandidateCountForSave());
			UInt32 byDaedra = 0;
			for (UInt32 i = 0; i < CurrentDungeons().count; ++i) {
				byDaedra += CurrentDungeons().sites[i].daedra ? 1u : 0u;
			}
			g_log("Co-save: %u held dungeons read (%u of them the Daedra's side; version %u)%s", CurrentDungeons().count,
			      byDaedra, version, whole ? "" : " (version or length off: rolled anew)");
			continue;
		}
		if (type == kFameRecordType) {
			UInt8 fame[kFameImageBytes];
			const UInt32 read =
				version == kFameRecordVersion && length <= sizeof(fame) ? g_serialization->ReadRecordData(fame, length) : 0;
			const bool whole = ReadFameImage(g_fame, fame, read);
			g_log("Co-save: %u walker kills toward the next point of fame read%s", g_fame.kills,
			      whole ? "" : " (version or length off: from 0)");
			continue;
		}
		if (type == kRisenRecordType) {
			if (version != kRisenRecordVersion || length > kRisenImageMost) {
				g_log("Co-save: risen walkers of version %u, %u bytes: not read", version, length);
				continue;
			}
			UInt8 risen[kRisenImageMost];
			const UInt32 read = g_serialization->ReadRecordData(risen, length);
			const bool whole = ReadRisenImage(g_risenSet, risen, read, &ResolveSaved);
			g_log("Co-save: %u risen walkers read%s", g_risenSet.count, whole ? "" : " (the record cut short)");
			continue;
		}
		if (type != kWaitingRecordType) {
			continue;
		}
		if ((version != 1 && version != kWaitingRecordVersion) || length > kWaitingImageMost) {
			g_log("Co-save: a waiting list of version %u, %u bytes: not read", version, length);
			continue;
		}
		UInt8 image[kWaitingImageMost];
		const UInt32 read = g_serialization->ReadRecordData(image, length);
		if (!ReadWaitingImage(g_list, image, read, &ResolveSaved, version)) {
			g_log("Co-save: the waiting list is cut short (%u of %u bytes), %u read before that", read, length,
			      g_list.count);
			continue;
		}
		g_log("Co-save: %u waiting read", g_list.count);
	}
	ApplySiegeLocks();
}

void OnNewGame(void*) {
	g_linkSynced = false;
	g_linkLoadFrame = g_frame;
	g_linkPageClock = 0.0f;
	g_list = WaitingList{};
	g_risenSet = RisenSet{};
	g_risenTeams = RisenTeams{};
	g_stand = StandWatch{};
	g_fame = FameCount{};
	g_famePending = 0;
	g_lootlessCount = 0;
	g_mooStrip = MooStrip{};
	g_safeguard = SafeguardList{};
	g_safeguardClock = 0.0f;
	g_unclaimedCount = 0;
	ResetHorde();
	ResetBands();
	ResetPlacer();
	ResetBanish();
	ResetGrabInGame();
	CurrentNews() = NewsState{};
	ReleaseSiegeLocks();
	CurrentSieges() = SiegeState{};
	ResetSiegeInGame();
	CurrentCamps() = CampsState{};
	ResetCampsInGame();
	ResetDungeonsInGame();
	ResetNecroInGame();
	ResetDisguise();
	ResetOnboarding();
	ResetDaedricDisguise();
	ResetMarchWeather();
	ResetCrowd();
	ResetCap();
	g_banished.clear();
	if (g_replace.enabled) {
		g_spawnsAgainSeconds = 5.0f;
	}
	g_log("New game: nobody waits");
}

}  // namespace

bool WalkersFooledNow() { return WalkersFooled(Disguised(), DaedricDisguised(), WalkersAlliedNow()); }

bool InstallRise(const obse::Interface& xse, const RiseSettings& settings, const ReplaceSettings& replace,
                 const char* iniPath, LogFn log) {
	g_log = log;
	g_settings = settings;
	g_replace = replace;
	std::snprintf(g_iniPath, sizeof(g_iniPath), "%s", iniPath != nullptr ? iniPath : "");
	g_spawnsDone = false;
	g_spawnsAgainSeconds = -1.0f;
	g_lootlessCount = 0;
	g_list = WaitingList{};
	g_risenSet = RisenSet{};
	g_risenTeams = RisenTeams{};
	g_stand = StandWatch{};
	g_fame = FameCount{};
	g_famePending = 0;
	g_random = GetTickCount() | 1u;
	g_deathWatchOn = false;
	g_registerTries = 0;
	g_risenWatching = false;
	g_stand = StandWatch{};
	g_swap = Swap{};
	g_walkersLooked = false;
	g_walkerCount = 0;
	g_mooLooked = false;
	g_mooStrip = MooStrip{};
	g_linkSynced = false;
	g_linkLoadFrame = g_frame;
	g_linkPageClock = 0.0f;
	WriteLinkFiles();
	if (xse.QueryInterface == nullptr) {
		log("xOBSE offers no QueryInterface: no death watch");
		return false;
	}
	g_events = static_cast<obse::EventManagerInterface*>(xse.QueryInterface(obse::kInterface_EventManager));
	g_tasks = static_cast<obse::TasksInterface*>(xse.QueryInterface(obse::kInterface_Tasks));
	g_serialization = static_cast<obse::SerializationInterface*>(xse.QueryInterface(obse::kInterface_Serialization));
	g_console = static_cast<obse::ConsoleInterface*>(xse.QueryInterface(obse::kInterface_Console));
	g_script = static_cast<obse::ScriptInterface*>(xse.QueryInterface(obse::kInterface_Script));
	g_messaging = static_cast<obse::MessagingInterface*>(xse.QueryInterface(obse::kInterface_Messaging));
	if (g_console != nullptr && (g_console->version < 2 || g_console->RunScriptLine2 == nullptr)) {
		log("xOBSE's console interface is version %u without RunScriptLine2: the risen keep their old look",
		    g_console->version);
		g_console = nullptr;
	}
	if (g_events == nullptr) {
		log("xOBSE has no event manager interface: no death watch");
		return false;
	}
	if (g_tasks == nullptr) {
		log("xOBSE has no task interface: no frame tick, no death watch");
		return false;
	}
	if (g_tasks->EnqueueTask(&Tick) == nullptr) {
		log("xOBSE refused the frame tick: no death watch");
		return false;
	}
	TryRegisterDeath();
	if (g_serialization != nullptr && xse.GetPluginHandle != nullptr) {
		// xOBSE calls a plugin's save and load callbacks only when it set an
		// opcode base of its own (the run of 2026-10-24 08:52: "HandleSaveGame:
		// plugin with default opcode base registered for serialization", our
		// save callback never ran). 0x2B00 is free in the registered list
		// (github.com/llde/xOBSE/wiki/Registered-Opcodes-for-OBSE-Plugins,
		// read 2026-10-24); a registration of our own is still to be asked for.
		if (xse.SetOpcodeBase != nullptr) {
			xse.SetOpcodeBase(kOpcodeBase);
		}
		const UInt32 plugin = xse.GetPluginHandle();
		g_pluginHandle = plugin;
		g_serialization->SetSaveCallback(plugin, &OnSave);
		g_serialization->SetLoadCallback(plugin, &OnLoad);
		g_serialization->SetNewGameCallback(plugin, &OnNewGame);
		log("The waiting list goes to the co-save (plugin handle %u, opcode base %04X)", plugin, kOpcodeBase);
	} else {
		g_serialization = nullptr;
		log("No serialization interface: the waiting list lives for the session only");
	}
	GrabServices grab{};
	grab.console = &ConsoleOn;
	grab.dead = &IsDead;
	grab.isWalker = &IsWalkerRef;
	grab.onMooSkeleton = &OnMooSkeleton;
	grab.highProcess = &HighProcessOf;
	grab.roll = &NextRandom;
	grab.nearestWalker = &NearestWalkerToPlayer;
	grab.walkersNear = &WalkersNearPlayer;
	grab.grabbablePerson = &GrabbablePerson;
	grab.essential = &EssentialActor;
	grab.nearestPerson = &NearestPersonToPlayer;
	grab.otherObvrMessage = &OnObvrHeads;
	grab.log = log;
	ConfigureGrab(&g_settings.grab, grab, g_messaging, xse.GetPluginHandle != nullptr ? xse.GetPluginHandle() : 0);
	g_invadersNow = g_settings.invaders;
	RefreshSides();
	LogWhoComes();
	ConfigureSiege(&g_settings.siege, &g_invadersNow, &ConsoleOn, &NextRandom, &IsDead, log);
	ConfigureBanish(&g_settings.banish, &ConsoleOn, &IsDead, log);
	ConfigureCamps(&g_campsNow, &ConsoleOn, &NextRandom, &IsDead, &UnlistRising, log);
	ConfigureCampsInvaders(&g_invadersNow);
	ConfigureDungeonsInvaders(&g_invadersNow);
	ConfigureDungeons(&g_dungeonsNow, &NextRandom, &ConsoleOn, &IsDead, &UnlistRising, &IsRisenWalker,
	                  g_settings.dungeonsTestSite, g_settings.dungeonsTestSiteState);
	ConfigureNecro(&g_settings.necro, &g_invadersNow, &g_settings.bands, &NextRandom, &ConsoleOn, &IsDead, &IsWalkerRef,
	               g_settings.necroTestHome, g_settings.necroTestBandsSeconds, g_settings.necroTestFight, log);
	ConfigureDaedricDisguise(&g_settings.daedric, &ConsoleOn, &IsDead, log);
	ConfigureMarchWeather(&g_settings.march, &ConsoleOn, &IsDead, log);
	ConfigureCrowd(&g_settings.crowd, log);
	ConfigureCap(&g_settings.cap, CapServices{&ConsoleOn, &IsDead, &CollectHighWalkers, &IsWalkerRef, &CapLeaves, log});
	ConfigureOnboarding(&g_settings.onboarding, g_iniPath, &ConsoleOn, &ApplyOnboardingChoice, log);
	ConfigureDisguise(&g_settings.disguise, g_settings.disguiseTest, &ConsoleOn, &IsWalkerRef, &IsDead, &SendToObvr, log);
	return true;
}

}  // namespace walkers
