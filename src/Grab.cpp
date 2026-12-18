#include "Disguise.h"
#include "Grab.h"

#include "CapLogic.h"
#include "View.h"

#include "Engine.h"
#include "GrabHold.h"
#include "GrabLunge.h"
#include "GrabSwing.h"
#include "GripIk.h"
#include "Pose.h"
#include "TorsoGripLogic.h"

#include <windows.h>

#include <cmath>
#include <cstdio>

namespace walkers {
namespace {

constexpr UInt32 kAvHealth = 8;    // xOBSE kActorVal_Health
constexpr UInt32 kAvFatigue = 10;  // xOBSE kActorVal_Fatigue


using namespace engine;

// Engine facts of Oblivion 1.2.416 the grab uses (docs/walkers-spec.md 4.19):
constexpr UInt32 kPlayerRefId = 0x14;
constexpr UInt32 kRefRotZOffset = 0x28;       // TESObjectREFR::rotZ, radians (xOBSE GameObjects.h)
constexpr UInt32 kRefPositionOffset = 0x2C;   // posX, posY, posZ
constexpr UInt32 kRefNiNodeOffset = 0x3C;     // TESObjectREFR::niNode: in the world when set
constexpr UInt32 kMovementFlagsOffset = 0x1FC; // HighProcess, as the walk of 4.4 writes it
// The idle queue as xOBSE's PlayIdle reaches it (Cmd_PlayIdle_Execute, read
// through deepwiki on llde/xOBSE 2026-10-28): the actor's anim data from its
// virtual at +0x164 (OBVR's MeleeHits.cpp the same), then 0x00477DB0 on it,
// thiscall (idle, actor, the idle's section, 3) - its "ret 10h" read with
// llvm-objdump 2026-10-28; a section of 0 or 5 is taken as 3 there. PlayIdle
// queues only when the anim data's +0xD0 (unkC8[2]) is 0 or its +0x24
// (niNodes24[0]) is not that idle already: the same here, so asking for
// the playing idle again is nothing.
constexpr UInt32 kActorVtableAnimData = 0x164;
constexpr UInt32 kQueueIdle = 0x00477DB0;
constexpr UInt32 kAnimDataIdleOffset = 0x24;
constexpr UInt32 kAnimDataIdleActiveOffset = 0xD0;
constexpr UInt8 kIdleSection = 0x04;  // the ESP's ANAM, Special Idle (tools/esp-write.py)
// The player's health as OBVR reads it (PlayerTeleport.cpp): GetActorValue_F
// at vtable +0x288, GetBaseActorValue 0x005F1910 (thiscall), actor value 8;
// god mode's getter 0x0065D820 (cdecl, bool).
constexpr UInt32 kActorVtableActorValueF = 0x288;
constexpr UInt32 kGetBaseActorValue = 0x005F1910;
constexpr UInt32 kActorValueHealth = 8;
constexpr UInt32 kActorValueFatigue = 10;  // as OBVR's PlayerStagger reads it (GetActorValue_F 0xA)
constexpr UInt32 kGodModeGet = 0x0065D820;
// The control's state as xOBSE's IsControlPressed reads it (deepwiki on
// llde/xOBSE, GameOSDepend.h, 2026-10-28): OSInputGlobals' keyboard state
// at +0x18F4 (DIK-indexed, 0x80 down), the mouse's buttons at +0x1B2C, the
// control map's key at +0x1B7E and mouse button at +0x1B9B per control
// (0xFF none). OSInputGlobals from OSGlobals (pointer at 0x00B33398) +0x20,
// as OBVR reads it (GameAddresses.h kControlKeyName). IsMenuMode 0x00578F60
// (OBVR GameAddresses.h, xOBSE GameAPI.cpp): no struggle behind a menu.
constexpr UInt32 kOsGlobalsPointer = 0x00B33398;
constexpr UInt32 kOsGlobalsInputOffset = 0x20;
constexpr UInt32 kInputKeysOffset = 0x18F4;
constexpr UInt32 kInputMouseButtonsOffset = 0x1B2C;
constexpr UInt32 kInputKeyMapOffset = 0x1B7E;
constexpr UInt32 kInputMouseMapOffset = 0x1B9B;
constexpr UInt32 kControlCount = 29;
constexpr UInt8 kNoKey = 0xFF;
constexpr UInt32 kIsMenuMode = 0x00578F60;
constexpr UInt32 kTextStart = 0x00401000;
constexpr UInt32 kTextEnd = 0x00A27C39;
// The ESP's grab idles (tools/esp-write.py LOCAL_GRAB_IDLE_FIRST): hold,
// bite, let go beneath Creatures\Zombie, then the same beneath MOO\zombie.
constexpr UInt32 kGrabIdleLocalFirst = 0x94D;
enum GrabAnim : UInt32 { kHold = 0, kBite = 1, kLetGo = 2, kAnims = 3 };
// The bite's length (WalkersGrabBite.kf, 1.67 s, tools/grab-anims.py): the
// hold is asked for again after it.
constexpr float kBiteAnimSeconds = 1.67f;
constexpr const char* kObvr = "OBVR";

const GrabSettings* g_settings = nullptr;
GrabServices g_services{};
obse::MessagingInterface* g_messaging = nullptr;
UInt32 g_pluginHandle = 0;
UInt32 g_espBase = 0xFFFFFFFF;  // kNoEsp
GrabState g_state;
PeopleGrab g_people;      // 4.25: the people held
UInt32 g_peopleLines = 300;  // the log's lines for people, a session's

// The hits xOBSE's OnHit handed on, carried out at the next frame: nothing
// of an actor is touched inside the engine's hit path (the rise's rule for
// its death path).
struct PendingHit {
	UInt32 target;
	UInt32 attacker;
};
constexpr UInt32 kHitsMost = 32;  // a frame's hits (4.25: fights of people too)
PendingHit g_hits[kHitsMost];
UInt32 g_hitCount = 0;
UInt32 g_freeRequests[4];
UInt32 g_freeRequestCount = 0;

// Per holder: the bite still playing, and the clock that asks for the hold
// again (a no-op while it plays).
struct HolderAnim {
	UInt32 refId = 0;
	float biteLeft = 0.0f;
	float holdClock = 0.0f;
};
HolderAnim g_anims[kGrabMostHolders * (1 + kGrabMostVictims)];

// The proof of the hold: how far the player got in the last second.
float g_moveClock = 0.0f;
float g_moveX = 0.0f;
float g_moveY = 0.0f;
PlayerHold g_lastHold = PlayerHold::Free;
UInt32 g_refusalLines = 12;
float g_testClock = 0.0f;
float g_testPeopleClock = 0.0f;
float g_testTearClock = 0.0f;
Struggle g_struggle;
// The presses needed now (StrugglePressesNeeded), looked at once a second
// while held - the walkers near are counted off the process lists.
UInt32 g_needed = 0;
float g_neededClock = 0.0f;
UInt32 g_walkersNear = 0;
// VR: OBVR's hello says whether the player plays in VR; its strokes of each
// held hand (left, right) wait here for the tick, each arm with its count.
bool g_vr = false;
// OBVR takes the torso's holders in 'WGRB' (its hello's second word,
// GrabLogic.h ObvrTakesBodyOf).
bool g_obvrTakesBody = false;
UInt32 g_strokes[2] = {0, 0};
Struggle g_shake[2];
UInt32 g_shakeNeeded = 0;
UInt32 g_moveLines = 40;

bool InText(UInt32 fn) { return fn >= kTextStart && fn < kTextEnd; }

UInt32 Player() { return LookupForm(kPlayerRefId); }

UInt32 IdleFor(UInt32 actor, GrabAnim anim) {
	if (g_espBase == kNoEsp) {
		return 0;
	}
	const UInt32 refId = FormIdOf(actor);
	const UInt32 skeleton = g_services.onMooSkeleton != nullptr && g_services.onMooSkeleton(refId) ? 1u : 0u;
	const UInt32 form = LookupForm(EspFormId(g_espBase, kGrabIdleLocalFirst + skeleton * kAnims + anim));
	return LooksLikeObject(form) ? form : 0;
}

// The actor plays the idle (PlayIdle's way, see above); false when it
// could not be asked.
bool PlayIdle(UInt32 actor, GrabAnim anim) {
	const UInt32 idle = IdleFor(actor, anim);
	if (idle == 0 || !LooksLikeObject(actor)) {
		return false;
	}
	const UInt32 fn = Read(Read(actor) + kActorVtableAnimData);
	if (!InText(fn)) {
		return false;
	}
	using AnimDataFn = UInt32(__fastcall*)(void* self, void* edx);
	const UInt32 animData = reinterpret_cast<AnimDataFn>(fn)(reinterpret_cast<void*>(actor), nullptr);
	if (!LooksLikeObject(animData)) {
		return false;
	}
	if (Read(animData + kAnimDataIdleActiveOffset) != 0 && Read(animData + kAnimDataIdleOffset) == idle) {
		return true;
	}
	using QueueFn = void(__fastcall*)(void* self, void* edx, UInt32 idle, UInt32 actor, UInt32 section, UInt32 three);
	reinterpret_cast<QueueFn>(kQueueIdle)(reinterpret_cast<void*>(animData), nullptr, idle, actor, kIdleSection, 3);
	return true;
}

float ValueOf(UInt32 actor, UInt32 av) {
	const UInt32 fn = Read(Read(actor) + kActorVtableActorValueF);
	if (!InText(fn)) {
		return -1.0f;
	}
	using GetFn = float(__fastcall*)(void* self, void* edx, UInt32 av);
	return reinterpret_cast<GetFn>(fn)(reinterpret_cast<void*>(actor), nullptr, av);
}

float BaseValueOf(UInt32 actor, UInt32 av) {
	using GetBaseFn = SInt32(__fastcall*)(void* self, void* edx, UInt32 av);
	return static_cast<float>(reinterpret_cast<GetBaseFn>(kGetBaseActorValue)(reinterpret_cast<void*>(actor), nullptr, av));
}

float HealthOf(UInt32 actor) { return ValueOf(actor, kActorValueHealth); }
float BaseHealthOf(UInt32 actor) { return BaseValueOf(actor, kActorValueHealth); }

bool GodMode() {
	using GetFn = bool(__cdecl*)();
	return reinterpret_cast<GetFn>(kGodModeGet)();
}

const char* HoldName(PlayerHold hold) {
	return hold == PlayerHold::Rooted ? "rooted" : "free";
}

// A line on the screen (Messages), as the console's Message prints it.
void Say(GrabSay say, Arm arm, UInt32 bite) {
	char text[128];
	if (!GrabText(say, arm, bite, g_vr ? g_shakeNeeded : g_needed, *g_settings, text, sizeof(text), g_vr)) {
		return;
	}
	char line[160];
	std::snprintf(line, sizeof(line), "Message \"%s\"", text);
	g_services.console(Player(), line);
}

// Whether the struggle's control is down now, on the keyboard or the mouse.
bool ControlDown(UInt32 control) {
	const UInt32 globals = Read(kOsGlobalsPointer);
	const UInt32 input = LooksLikeObject(globals) ? Read(globals + kOsGlobalsInputOffset) : 0;
	if (!LooksLikeObject(input) || control >= kControlCount) {
		return false;
	}
	const UInt8 key = Read8(input + kInputKeyMapOffset + control);
	const UInt8 button = Read8(input + kInputMouseMapOffset + control);
	return (key != kNoKey && (Read8(input + kInputKeysOffset + key) & 0x80) != 0) ||
	       (button < 8 && (Read8(input + kInputMouseButtonsOffset + button) & 0x80) != 0);
}

bool MenuMode() {
	using MenuFn = bool(__cdecl*)();
	return reinterpret_cast<MenuFn>(kIsMenuMode)();
}

// The presses needed now: the walkers near, the player's fatigue.
void UpdateNeeded(UInt32 player) {
	g_walkersNear = g_services.walkersNear != nullptr ? g_services.walkersNear(g_settings->struggleCrowdRadius) : 1;
	const float fatigue = ValueOf(player, kActorValueFatigue);
	const float base = BaseValueOf(player, kActorValueFatigue);
	g_needed = StrugglePressesNeeded(*g_settings, g_walkersNear, fatigue, base, g_state.count);
	g_shakeNeeded = ShakeStrokesNeeded(*g_settings, g_walkersNear, fatigue, base, g_state.count);
}

// A bite to OBVR, which shows it on the body in VR.
void SendBite(const GrabEvent& ev) {
	if (g_messaging == nullptr) {
		return;
	}
	UInt32 words[kGrabBiteWords];
	const UInt32 bytes = GrabBiteMessage(ev, *g_settings, words);
	g_messaging->Dispatch(g_pluginHandle, kGrabBiteMessage, words, bytes, kObvr);
}

void SendState() {
	if (g_messaging == nullptr) {
		return;
	}
	UInt32 words[kGrabMessageWords];
	const UInt32 bytes = GrabMessage(g_state, words, g_obvrTakesBody);
	g_messaging->Dispatch(g_pluginHandle, kGrabStateMessage, words, bytes, kObvr);
}

HolderAnim* AnimOf(UInt32 refId) {
	for (HolderAnim& a : g_anims) {
		if (a.refId == refId) {
			return &a;
		}
	}
	for (HolderAnim& a : g_anims) {
		if (a.refId == 0) {
			a = HolderAnim{};
			a.refId = refId;
			return &a;
		}
	}
	return nullptr;
}

// A holder's hold asked for again each second once its bite has played.
void KeepHolding(UInt32 refId, float dt) {
	HolderAnim* a = AnimOf(refId);
	if (a == nullptr) {
		return;
	}
	a->biteLeft -= dt;
	a->holdClock += dt;
	if (a->biteLeft <= 0.0f && a->holdClock >= 1.0f) {
		a->holdClock = 0.0f;
		PlayIdle(LookupForm(refId), kHold);
	}
}

void ForgetAnim(UInt32 refId) {
	for (HolderAnim& a : g_anims) {
		if (a.refId == refId) {
			a = HolderAnim{};
		}
	}
}

// A holder let go: it reels back (the let-go idle ends the hold's loop).
void LetGoOf(UInt32 refId, LetGo why) {
	ForgetAnim(refId);
	const UInt32 actor = LookupForm(refId);
	const bool played = why != LetGo::Gone && why != LetGo::Dead && LooksLikeObject(actor) && PlayIdle(actor, kLetGo);
	g_services.log("Grab: walker %08X lets go - %s (the let-go played: %d); %u still hold, the player %s", refId,
	               LetGoName(why), played ? 1 : 0, g_state.count, HoldName(HoldOf(g_state)));
	Say(SayFor(why), Arm::None, 0);
}

// OBVR's forearms ('WGHP', ten a second in VR): the latest of each, and when.
struct Forearm {
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	UInt32 ms = 0;  // GetTickCount at its arrival, 0 never
};
Forearm g_forearms[2];
constexpr UInt32 kForearmFreshMs = 1000;

const Forearm* FreshForearm(Arm arm) {
	const Forearm& f = g_forearms[arm == Arm::Left ? 0 : 1];
	return f.ms != 0 && GetTickCount() - f.ms <= kForearmFreshMs ? &f : nullptr;
}

// 4.27: the player's point of view (PlayerCharacter +0x588, a byte: 1 in
// third person; OBVR's addr::kPlayerIsThirdPersonOffset reads the same), and
// whether a walker `dx`, `dy` from him may grab him - from every side in
// third person, only from where he looks in first person (and so in OBVR's
// VR). The view is the camera's forward (View.h), not the body's heading:
// in VR the head turns freely over a standing body (bug of 2026-12-18,
// docs/walkers-spec.md 7a - until then the heading was taken, and a walker
// before the eyes of a player looking over his shoulder was refused).
constexpr UInt32 kPlayerThirdPersonOffset = 0x588;
bool PlayerInThirdPerson(UInt32 player) { return (Read(player + kPlayerThirdPersonOffset) & 0xFF) != 0; }

UInt32 g_viewLines = 20;
bool PlayerSeesGrab(UInt32 player, UInt32 walkerId, float dx, float dy) {
	const bool third = PlayerInThirdPerson(player);
	float fx = 0.0f;
	float fy = 0.0f;
	bool fromCamera = false;
	const float off = ViewForward(fx, fy, fromCamera) ? OffViewDegrees(fx, fy, dx, dy)
	                                                  : OffForwardDegrees(FloatAt(player + kRefRotZOffset), dx, dy);
	const bool seen = SeenByPlayer(third, off);
	if (!seen && g_viewLines > 0) {
		--g_viewLines;
		g_services.log("Grab: walker %08X's hit on the player - no grab (first person, the walker %.0f degrees off "
		               "the view, seen within %.0f)",
		               walkerId, off, kFirstPersonViewDegrees);
	}
	return seen;
}

// 4.27: whether a walker `dx`, `dy` from its victim goes for the torso
// before an arm (TorsoGripLogic.h: from behind always, from the front by
// TorsoPercent, `roll` 0..99).
UInt32 g_torsoLines = 40;
bool GoesForTorso(UInt32 victim, UInt32 walkerId, float dx, float dy, UInt32 roll) {
	const Stand stand = StandOf(FloatAt(victim + kRefRotZOffset), dx, dy);
	const bool torso = TorsoFirst(stand, g_settings->torsoPercent, roll);
	if (torso && g_torsoLines > 0) {
		--g_torsoLines;
		g_services.log("Grab: walker %08X stands %s %08X - it goes for the torso (rolled %u of %u)", walkerId,
		               StandName(stand), FormIdOf(victim), roll, g_settings->torsoPercent);
	}
	return torso;
}

// 4.26: what a reach was taken by - the two skeletons' bones (a hand Walkers
// lays on itself), with the place a lunge goes to and the reach it had.
struct BoneReach {
	bool byBones = false;
	float x = 0.0f;
	float y = 0.0f;
	float reachUnits = 0.0f;
};

// 4.26: the reach for a hand Walkers lays on itself (GripFor), by the
// walker's nearer shoulder and the victim's arm. No hands laid on, or a
// bone that does not read: Holds, as before.
Reach ReachByBones(UInt32 walker, UInt32 victim, bool victimIsPlayer, Arm arm, float* distance, float* moveBy,
                   BoneReach* by) {
	const GripKind kind = GripIkOn() ? GripFor(victimIsPlayer, g_vr, arm) : GripKind::None;
	const GripReach r = GripReachOf(walker, victim, arm, kind);
	if (!r.known) {
		return Reach::Holds;
	}
	*distance = r.distance;
	by->byBones = true;
	by->x = r.x;
	by->y = r.y;
	by->reachUnits = HoldReachUnits(*g_settings, kind);
	return ReachVerdict(r.distance, by->reachUnits, g_settings->lungeUnits, moveBy);
}

// In VR with the forearm known: whether the walker's nearer shoulder reaches
// it (ReachVerdict), with the distance and the lunge it needs. No forearm
// from OBVR: by the bones (4.26), or Holds as before.
Reach ReachOf(UInt32 walker, Arm arm, float* distance, float* moveBy, BoneReach* by) {
	*distance = -1.0f;
	*moveBy = 0.0f;
	*by = BoneReach{};
	by->reachUnits = g_settings->reachUnits;
	const Forearm* f = g_vr && HasForearm(arm) ? FreshForearm(arm) : nullptr;
	if (f == nullptr) {
		return ReachByBones(walker, Player(), true, arm, distance, moveBy, by);
	}
	float best = -1.0f;
	for (const char* bone : {"Bip01 L UpperArm", "Bip01 R UpperArm"}) {
		Vec3 shoulder{};
		if (!BonePosition(walker, bone, &shoulder)) {
			continue;
		}
		const float d = std::sqrt((shoulder.x - f->x) * (shoulder.x - f->x) + (shoulder.y - f->y) * (shoulder.y - f->y) +
		                          (shoulder.z - f->z) * (shoulder.z - f->z));
		best = best < 0.0f || d < best ? d : best;
	}
	if (best < 0.0f) {
		return Reach::Holds;
	}
	*distance = best;
	return ReachVerdict(best, g_settings->reachUnits, g_settings->lungeUnits, moveBy);
}

// The holders' lunges onto the arm (one per held arm, by the arm).
Lunge g_lunges[2];
UInt32 g_lungeRefs[2] = {};
// The player's health as the last frame left it: a hit that grabs gives back
// what it took (Nadi: the walkers hold instead of the damage).
float g_lastHealth = -1.0f;
float g_shockClock = 0.0f;   // seconds of steps, for the shock sound's cooldown
float g_lastShock = -1.0f;

// The shock sound at a grab (ShockSound, GrabLogic.h ShockSoundDue): the
// ESP's SOUN played at the player - a 2D sound, as the UI's it was copied
// from.
void PlayShock(UInt32 /*player*/) {
	const int sound = ShockSoundDue(g_settings->shockSound, g_shockClock, g_lastShock);
	if (sound < 0 || g_espBase == kNoEsp) {
		return;
	}
	const UInt32 form = EspFormId(g_espBase, kGrabShockFirstLocalId + static_cast<UInt32>(sound));
	// The engine's PlaySound directly (2026-11-13: the console line was
	// 0.9-3 ms).
	const bool played = engine::DirectPlaySound(form);
	g_services.log("Grab: shock sound %d (PlaySound %08X, made %d)", sound + 1, form, played ? 1 : 0);
}

// The lunge begun: `by` units toward the forearm, on the ground.
bool BeginLungeToward(UInt32 walker, Arm arm, float by) {
	const Forearm* f = FreshForearm(arm);
	if (f == nullptr || by <= 0.0f) {
		return false;
	}
	const float wx = FloatAt(walker + kRefPositionOffset);
	const float wy = FloatAt(walker + kRefPositionOffset + 4);
	const float dx = f->x - wx;
	const float dy = f->y - wy;
	const float length = std::sqrt(dx * dx + dy * dy);
	if (length < 1.0f) {
		return false;
	}
	const UInt32 slot = arm == Arm::Left ? 0 : 1;
	BeginLunge(g_lunges[slot], wx, wy, wx + dx / length * by, wy + dy / length * by,
	           LungeTime(by, g_settings->lungeSeconds));
	g_lungeRefs[slot] = FormIdOf(walker);
	return true;
}

// Each frame: the lunging holders a step on, turned to the forearm.
void StepLunges(UInt32 player, float dt) {
	for (UInt32 slot = 0; slot < 2; ++slot) {
		float x = 0.0f;
		float y = 0.0f;
		const UInt32 refId = g_lungeRefs[slot];
		if (refId == 0 || !Holds(g_state, refId)) {
			g_lunges[slot].active = false;
			g_lungeRefs[slot] = 0;
			continue;
		}
		if (!StepLunge(g_lunges[slot], dt, x, y)) {
			g_lungeRefs[slot] = 0;
			continue;
		}
		const UInt32 walker = LookupForm(refId);
		if (!LooksLikeObject(walker)) {
			continue;
		}
		// The engine's SetPos and SetAngle done directly (Engine.h): the
		// console's MoveTo and SetAngle every frame of a lunge were ~620 us a
		// frame (StepTiming, 2026-11-13). At the player's height, as the
		// MoveTo's offset 0 put it.
		engine::DirectSetPos(walker, x, y, FloatAt(player + kRefPositionOffset + 8));
		const Forearm* f = FreshForearm(slot == 0 ? Arm::Left : Arm::Right);
		if (f != nullptr) {
			engine::DirectSetAngleZ(walker, std::atan2(f->x - x, f->y - y));
		}
	}
}

// 4.25: a person's holder let go - it reels back as at the player.
void PersonLetGo(UInt32 refId, LetGo why, UInt32 victimId) {
	ForgetAnim(refId);
	const UInt32 actor = LookupForm(refId);
	const bool played = why != LetGo::Gone && why != LetGo::Dead && LooksLikeObject(actor) && PlayIdle(actor, kLetGo);
	if (g_peopleLines > 0) {
		--g_peopleLines;
		g_services.log("Grab: walker %08X lets go of %08X - %s (the let-go played: %d)", refId, victimId, LetGoName(why),
		               played ? 1 : 0);
	}
}

// 4.25: every holder of a person lets go, and the entry goes.
void ReleasePerson(UInt32 victimId, LetGo why) {
	HeldPerson* v = VictimOf(g_people, victimId);
	while (v != nullptr && v->g.count > 0) {
		const UInt32 refId = v->g.holders[0].refId;
		ReleaseHolder(v->g, refId);
		PersonLetGo(refId, why, victimId);
	}
	RemoveVictim(g_people, victimId);
}

// 4.25: a walker's landed hit on a person grabs as on the player.
void GrabPerson(const PendingHit& hit) {
	const UInt32 walkerId = FormIdOf(hit.attacker);
	if (!g_settings->people || Holds(g_state, walkerId) || VictimHeldBy(g_people, walkerId) != 0 ||
	    g_services.grabbablePerson == nullptr || !g_services.grabbablePerson(hit.target)) {
		return;
	}
	const UInt32 victimId = FormIdOf(hit.target);
	HeldPerson* v = AddVictim(g_people, victimId, g_services.essential != nullptr && g_services.essential(hit.target));
	if (v == nullptr) {
		if (g_peopleLines > 0) {
			--g_peopleLines;
			g_services.log("Grab: walker %08X's hit on %08X - no grab (%u people held already)", walkerId, victimId,
			               kGrabMostVictims);
		}
		return;
	}
	const float dx = FloatAt(hit.attacker + kRefPositionOffset) - FloatAt(hit.target + kRefPositionOffset);
	const float dy = FloatAt(hit.attacker + kRefPositionOffset + 4) - FloatAt(hit.target + kRefPositionOffset + 4);
	const Arm side = SideOf(FloatAt(hit.target + kRefRotZOffset), dx, dy);
	const UInt32 roll = g_services.roll() % 100;
	Arm arm = Arm::None;
	const GrabRefusal r = TryGrab(v->g, *g_settings, walkerId, side, roll, &arm, true,
	                              GoesForTorso(hit.target, walkerId, dx, dy, g_services.roll() % 100));
	if (r != GrabRefusal::None) {
		if (VictimDone(*v)) {
			RemoveVictim(g_people, victimId);
		}
		return;
	}
	// 4.26: only a walker that reaches the arm holds it, lunging in the
	// units it lacks - as at the VR player's forearm.
	float distance = -1.0f;
	float moveBy = 0.0f;
	BoneReach by;
	const Reach reach = ReachByBones(hit.attacker, hit.target, false, arm, &distance, &moveBy, &by);
	if (reach == Reach::OutOfReach) {
		ReleaseHolder(v->g, walkerId);
		if (VictimDone(*v)) {
			RemoveVictim(g_people, victimId);
		}
		if (g_peopleLines > 0) {
			--g_peopleLines;
			g_services.log("Grab: walker %08X's hit on %08X - no grab (the %s out of reach: %.0f units from its "
			               "shoulder, reach %.0f + lunge %.0f)",
			               walkerId, victimId, ArmName(arm), distance, by.reachUnits, g_settings->lungeUnits);
		}
		return;
	}
	const bool lunged = reach == Reach::Lunges &&
	                    BeginHolderLunge(hit.attacker, by.x, by.y, moveBy, LungeTime(moveBy, g_settings->lungeSeconds),
	                                     FloatAt(hit.attacker + kRefPositionOffset + 8));
	// 4.30: the swing that landed ends where it hit; the hold takes over.
	const SInt32 swing = CutSwing(hit.attacker, g_services.highProcess(hit.attacker));
	const bool played = PlayIdle(hit.attacker, kHold);
	if (g_peopleLines > 0) {
		--g_peopleLines;
		g_services.log("Grab: walker %08X holds %08X by the %s at %.0f %.0f (rolled %u of %u; its swing %s %d; the "
		               "hold played: %d; %.0f units from its shoulder%s)%s; %u hold it, bites so far %u of %u",
		               walkerId, victimId, ArmName(arm), FloatAt(hit.target + kRefPositionOffset),
		               FloatAt(hit.target + kRefPositionOffset + 4), roll, g_settings->chancePercent,
		               IsSwing(swing) ? "cut, action" : "none, action", swing, played ? 1 : 0, distance, lunged ? ", lunging in" : (distance < 0.0f ? " - not known" : ""),
		               v->essential ? " - essential" : "", v->g.count, v->g.bites, g_settings->bitesToDie);
	}
}

// A landed blow on a holder: its victim's own counts toward StruggleHits,
// anyone else's (no walker) frees that holder at once (4.25).
// [Grab] TraceHeld (GrabLogic.h): where each held person stood last frame,
// to log the frames it moved. A spot not seen the frame before starts anew.
struct TraceSpot {
	UInt32 refId = 0;
	UInt32 frame = 0;
	float x = 0.0f;
	float y = 0.0f;
};
TraceSpot g_traceSpots[kGrabMostVictims];
UInt32 g_traceFrame = 0;
float g_traceClock = 0.0f;
UInt32 g_traceLines = 6000;
constexpr UInt32 kProcessAnimActionOffset = 0x1F4;  // HighProcess::sAnimAction (SInt16; tes4decomp HighProcess.h)
constexpr UInt32 kProcessKnockStateOffset = 0x11C;  // MiddleHighProcess knock state (signed byte; as Rise.cpp reads it)

void TraceHit(const PendingHit& hit) {
	if (!g_settings->traceHeld || g_traceLines == 0 || !LooksLikeObject(hit.target) || !LooksLikeObject(hit.attacker)) {
		return;
	}
	const UInt32 target = FormIdOf(hit.target);
	const UInt32 attacker = FormIdOf(hit.attacker);
	const bool onHeld = VictimOf(g_people, target) != nullptr;
	const bool byHeld = VictimOf(g_people, attacker) != nullptr;
	if (!onHeld && !byHeld) {
		return;
	}
	--g_traceLines;
	g_services.log("Grab trace: t %.3f hit on %08X by %08X (on a held one %d, by a held one %d, by a holder of it %d)",
	               g_traceClock, target, attacker, onHeld ? 1 : 0, byHeld ? 1 : 0,
	               VictimHeldBy(g_people, attacker) == target ? 1 : 0);
}

// Before the rooting's write of this frame: the flags are as the AI left them.
void TraceHeld(const HeldPerson& v, UInt32 process, float px, float py) {
	TraceSpot* spot = nullptr;
	TraceSpot* unused = nullptr;
	for (TraceSpot& s : g_traceSpots) {
		if (s.refId == v.refId) {
			spot = &s;
			break;
		}
		if (unused == nullptr && (s.refId == 0 || s.frame + 1 < g_traceFrame)) {
			unused = &s;
		}
	}
	const bool fresh = spot == nullptr || spot->frame + 1 != g_traceFrame;
	if (spot == nullptr) {
		if (unused == nullptr) {
			return;
		}
		spot = unused;
		spot->refId = v.refId;
	}
	const float dx = fresh ? 0.0f : px - spot->x;
	const float dy = fresh ? 0.0f : py - spot->y;
	const float moved = std::sqrt(dx * dx + dy * dy);
	spot->x = px;
	spot->y = py;
	spot->frame = g_traceFrame;
	if ((!fresh && moved < 0.5f) || g_traceLines == 0) {
		return;
	}
	--g_traceLines;
	char holders[160] = "";
	UInt32 used = 0;
	for (UInt32 i = 0; i < v.g.count && used + 24 < sizeof(holders); ++i) {
		const UInt32 refId = v.g.holders[i].refId;
		const UInt32 actor = LookupForm(refId);
		const float hx = LooksLikeObject(actor) ? FloatAt(actor + kRefPositionOffset) - px : 0.0f;
		const float hy = LooksLikeObject(actor) ? FloatAt(actor + kRefPositionOffset + 4) - py : 0.0f;
		used += static_cast<UInt32>(std::snprintf(holders + used, sizeof(holders) - used, "%s%08X %.0f%s", i == 0 ? "" : ", ",
		                                          refId, std::sqrt(hx * hx + hy * hy),
		                                          HolderLunging(refId) ? " lunging" : ""));
	}
	g_services.log("Grab trace: t %.3f %08X at %.1f %.1f %s %.1f (%.1f %.1f); the AI's flags %04X, action %d, knock %d; "
	               "holders %s",
	               g_traceClock, v.refId, px, py, fresh ? "first seen, moved" : "moved", moved, dx, dy,
	               process != 0 ? *reinterpret_cast<const UInt16*>(process + kMovementFlagsOffset) : 0xFFFF,
	               process != 0 ? *reinterpret_cast<const SInt16*>(process + kProcessAnimActionOffset) : -2,
	               process != 0 ? *reinterpret_cast<const signed char*>(process + kProcessKnockStateOffset) : -2, holders);
}

void StrikeHolder(const PendingHit& hit, UInt32 player) {
	const UInt32 refId = FormIdOf(hit.target);
	const bool byWalker = LooksLikeObject(hit.attacker) && g_services.isWalker(hit.attacker);
	if (Holds(g_state, refId)) {
		const Blow blow = BlowOnHolder(hit.attacker == player, byWalker);
		if (blow == Blow::Helper) {
			ReleaseHolder(g_state, refId);
			LetGoOf(refId, LetGo::Helped);
			g_services.log("Grab: %08X struck holder %08X off the player", LooksLikeObject(hit.attacker) ? FormIdOf(hit.attacker) : 0,
			               refId);
			SendState();
		} else if (blow == Blow::Own) {
			if (OnStruck(g_state, *g_settings, refId)) {
				LetGoOf(refId, LetGo::Struck);
				SendState();
				return;
			}
			g_services.log("Grab: the player strikes holder %08X - not yet free (StruggleHits %u)", refId,
			               g_settings->struggleHits);
		}
		return;
	}
	const UInt32 victimId = VictimHeldBy(g_people, refId);
	HeldPerson* v = victimId != 0 ? VictimOf(g_people, victimId) : nullptr;
	if (v == nullptr) {
		return;
	}
	const bool byVictim = LooksLikeObject(hit.attacker) && FormIdOf(hit.attacker) == victimId;
	const Blow blow = BlowOnHolder(byVictim, byWalker);
	if (blow == Blow::Helper) {
		ReleaseHolder(v->g, refId);
		PersonLetGo(refId, LetGo::Helped, victimId);
	} else if (blow == Blow::Own && OnStruck(v->g, *g_settings, refId)) {
		PersonLetGo(refId, LetGo::Struck, victimId);
	}
}

void HandleHit(const PendingHit& hit, UInt32 player) {
	TraceHit(hit);
	if (hit.target == player && LooksLikeObject(hit.attacker) && g_services.isWalker(hit.attacker) &&
	    !g_services.dead(hit.attacker)) {
		const float dx = FloatAt(hit.attacker + kRefPositionOffset) - FloatAt(player + kRefPositionOffset);
		const float dy = FloatAt(hit.attacker + kRefPositionOffset + 4) - FloatAt(player + kRefPositionOffset + 4);
		const Arm side = SideOf(FloatAt(player + kRefRotZOffset), dx, dy);
		const UInt32 refId = FormIdOf(hit.attacker);
		Arm arm = Arm::None;
		// 4.20.1: a disguised player is not grabbed (designed 2026-11-05) -
		// nor one in the Daedric set while the walkers are the Daedra's allies.
		// 4.25: a walker holding a person holds no one else.
		if (WalkersFooledNow() || VictimHeldBy(g_people, refId) != 0) {
			return;
		}
		// 4.27: in first person only a walker the player sees grabs him.
		if (!Holds(g_state, refId) && !PlayerSeesGrab(player, refId, dx, dy)) {
			return;
		}
		const UInt32 roll = g_services.roll() % 100;
		GrabRefusal r = TryGrab(g_state, *g_settings, refId, side, roll, &arm, false,
		                        GoesForTorso(player, refId, dx, dy, g_services.roll() % 100));
		float distance = -1.0f;
		float moveBy = 0.0f;
		BoneReach by;
		const Reach reach = r == GrabRefusal::None ? ReachOf(hit.attacker, arm, &distance, &moveBy, &by) : Reach::Holds;
		if (reach == Reach::OutOfReach) {
			ReleaseHolder(g_state, refId);
			if (g_refusalLines > 0) {
				--g_refusalLines;
				g_services.log("Grab: walker %08X's hit on the player - no grab (the %s%s out of reach: %.0f "
				               "units from its shoulder, reach %.0f + lunge %.0f)",
				               refId, ArmName(arm), arm == Arm::Body ? "" : " forearm", distance, by.reachUnits,
				               g_settings->lungeUnits);
			}
			return;
		}
		if (r != GrabRefusal::None) {
			if (g_refusalLines > 0 && r != GrabRefusal::AlreadyHolding) {
				--g_refusalLines;
				g_services.log("Grab: walker %08X's hit on the player - no grab (%s; rolled %u of %u)", refId,
				               RefusalName(r), roll, g_settings->chancePercent);
			}
			return;
		}
		const bool lunged =
		    reach == Reach::Lunges &&
		    (by.byBones ? BeginHolderLunge(hit.attacker, by.x, by.y, moveBy, LungeTime(moveBy, g_settings->lungeSeconds),
		                                   FloatAt(hit.attacker + kRefPositionOffset + 8))
		                : BeginLungeToward(hit.attacker, arm, moveBy));
		// No damage from the hit that grabs: what it took given back.
		const float now = HealthOf(player);
		const float taken = g_lastHealth > now ? g_lastHealth - now : 0.0f;
		bool givenBack = false;
		if (taken >= 1.0f && now > 0.0f) {
			engine::DirectModAV2(player, kAvHealth, static_cast<int>(taken + 0.5f));
			givenBack = true;
		}
		// 4.30: the swing that landed ends where it hit; the hold takes over.
		const SInt32 swing = CutSwing(hit.attacker, g_services.highProcess(hit.attacker));
		const bool played = PlayIdle(hit.attacker, kHold);
		PlayShock(player);
		UpdateNeeded(player);
		Say(g_state.count >= 2 ? GrabSay::Rooted : GrabSay::Grabbed, arm, g_state.count);
		g_services.log("Grab: the grabbing hit took %.1f health - given back: %d", taken, givenBack ? 1 : 0);
		g_services.log("Grab: walker %08X holds the player's %s%s (it stood on the %s, rolled %u of %u; its swing %s "
		               "%d; the hold played: %d; %.0f units from its shoulder%s); %u hold, the player %s; bites so "
		               "far %u of %u",
		               refId, ArmName(arm), arm == Arm::Body ? "" : " arm", ArmName(side), roll, g_settings->chancePercent,
		               IsSwing(swing) ? "cut, action" : "none, action", swing, played ? 1 : 0, distance,
		               lunged ? ", lunging in" : (distance < 0.0f ? " - not known" : ""),
		               g_state.count, HoldName(HoldOf(g_state)), g_state.bites, g_settings->bitesToDie);
		SendState();
		return;
	}
	if (hit.target != player && LooksLikeObject(hit.target) && LooksLikeObject(hit.attacker) &&
	    g_services.isWalker(hit.attacker) && !g_services.dead(hit.attacker) && !g_services.isWalker(hit.target)) {
		GrabPerson(hit);
		return;
	}
	if (LooksLikeObject(hit.target)) {
		StrikeHolder(hit, player);
	}
}

void Bite(const GrabEvent& ev, UInt32 player) {
	const UInt32 actor = LookupForm(ev.refId);
	if (LooksLikeObject(actor)) {
		PlayIdle(actor, kBite);
	}
	if (HolderAnim* a = AnimOf(ev.refId)) {
		a->biteLeft = kBiteAnimSeconds;
	}
	Say(ev.lethal ? GrabSay::LastBite : GrabSay::Bitten, ev.arm, ev.biteNumber);
	SendBite(ev);
	const float now = HealthOf(player);
	const float base = BaseHealthOf(player);
	const bool god = GodMode();
	bool kills = false;
	const float take = BiteDamage(*g_settings, base, now, ev.lethal, god, &kills);
	char line[64];
	bool done = false;
	if (kills) {
		std::snprintf(line, sizeof(line), "Kill %08X", ev.refId);
		done = g_services.console(player, line);
	} else if (take >= 1.0f) {
		// The engine's call, not a console line (2026-11-13, ~170 us each).
		std::snprintf(line, sizeof(line), "ModAV2 Health -%d", static_cast<int>(take));
		engine::DirectModAV2(player, kAvHealth, -static_cast<int>(take));
		done = true;
	}
	g_services.log("Grab: walker %08X bites the player's %s%s - bite %u of %u%s; health %.1f of %.0f, %s%s (\"%s\" "
	               "handed to xOBSE: %d)",
	               ev.refId, ArmName(ev.arm), ev.arm == Arm::Body ? "" : " arm", ev.biteNumber, g_settings->bitesToDie, ev.lethal ? ", the last" : "",
	               now, base, kills ? "it kills" : "taken ", kills ? "" : (take >= 1.0f ? "some" : "nothing"),
	               kills || take >= 1.0f ? line : "-", done ? 1 : 0);
	if (!kills && take >= 1.0f) {
		g_services.log("Grab: the bite took %d, the player's health now %.1f%s", static_cast<int>(take),
		               HealthOf(player), god ? " (god mode)" : "");
	}
}

// The test switch: the nearest walker moved before the player (the player's
// heading, 62 units on: the grip's hands about 45 ahead of it meet the body), turned to face the player, and grabbing as at a hit.
void TestGrabOne(UInt32 player, UInt32 walker, UInt32 k);

// 4.25: TestGrabHolders walkers at once, the k-th at TestHolderAngle(k).
void TestGrab(UInt32 player) {
	UInt32 taken[kGrabMostHolders] = {};
	const UInt32 want = TestHoldersOf(*g_settings);
	for (UInt32 k = 0; k < want; ++k) {
		const UInt32 walker = g_services.nearestWalker != nullptr ? g_services.nearestWalker(4000.0f, taken, k) : 0;
		if (walker == 0) {
			g_services.log("Grab: test - no living walker within 4000 units (%u of %u placed)", k, want);
			return;
		}
		taken[k] = FormIdOf(walker);
		TestGrabOne(player, walker, k);
	}
}

void TestGrabOne(UInt32 player, UInt32 walker, UInt32 k) {
	const float angle = TestHolderAngle(k, PlayerInThirdPerson(player), TestHoldersOf(*g_settings));
	const float heading = FloatAt(player + kRefRotZOffset) + angle / 57.29578f;
	const UInt32 refId = FormIdOf(walker);
	Arm arm = Arm::None;
	const Arm side = k == 0 ? Arm::Right : SideOf(FloatAt(player + kRefRotZOffset), std::sin(heading), std::cos(heading));
	// 4.27: the first walker takes the torso with TestGrabTorso; the others
	// as at a hit that rolled 0 (the one behind the player takes it).
	const bool torso = k == 0 ? g_settings->testGrabTorso
	                          : GoesForTorso(player, refId, std::sin(heading), std::cos(heading), 0);
	const GrabRefusal r = TryGrab(g_state, *g_settings, refId, side, 0, &arm, false, torso);
	// 4.26: where a hand is laid on here, near enough for it to reach.
	const float stand =
	    TestStandUnits(r == GrabRefusal::None && GripIkOn() ? GripFor(true, g_vr, arm) : GripKind::None);
	char line[96];
	std::snprintf(line, sizeof(line), "MoveTo player %.0f %.0f 0", stand * std::sin(heading), stand * std::cos(heading));
	bool moved = g_services.console(walker, line);
	std::snprintf(line, sizeof(line), "SetAngle z %.1f", heading * 57.29578f + 180.0f);
	bool turned = g_services.console(walker, line);
	// In VR at OBVR's forearm, 30 units ahead of it - the test grab may jump.
	const Forearm* f = r == GrabRefusal::None && k == 0 && HasForearm(arm) ? FreshForearm(arm) : nullptr;
	float x = 0.0f;
	float y = 0.0f;
	float face = 0.0f;
	if (f != nullptr && TestHolderSpot(f->x, f->y, heading, 30.0f, x, y, face)) {
		std::snprintf(line, sizeof(line), "MoveTo player %.0f %.0f 0", x - FloatAt(player + kRefPositionOffset),
		              y - FloatAt(player + kRefPositionOffset + 4));
		moved = g_services.console(walker, line);
		std::snprintf(line, sizeof(line), "SetAngle z %.1f", face);
		turned = g_services.console(walker, line);
	}
	const bool played = r == GrabRefusal::None && PlayIdle(walker, kHold);
	UpdateNeeded(player);
	g_services.log("Grab: test - walker %08X moved to the player at %.0f degrees, %.0f units (%d) and turned to face "
	               "it (%d): %s the %s (the hold played: %d); %u hold the player, %u presses or %u strokes to break free",
	               refId, angle, stand, moved ? 1 : 0, turned ? 1 : 0, RefusalName(r), ArmName(arm),
	               played ? 1 : 0, g_state.count, g_needed, g_shakeNeeded);
	if (r == GrabRefusal::None) {
		PlayShock(player);
		SendState();
	}
}

// The people's test walker's spot about the person, for the hand it will lay
// on (`kind`; no hands laid on here: as before 4.26).
bool TestPersonSpot(UInt32 player, UInt32 person, GripKind kind, float& dx, float& dy, float& face) {
	return BeyondVictim(FloatAt(player + kRefPositionOffset), FloatAt(player + kRefPositionOffset + 4),
	                    FloatAt(person + kRefPositionOffset), FloatAt(person + kRefPositionOffset + 4),
	                    TestStandUnits(GripIkOn() ? kind : GripKind::None), g_settings->testPersonDegrees, dx, dy, face);
}

// 4.25's test switch: the nearest walker moved before the person nearest the
// player, turned to it, grabbing as at a hit.
// 4.26: beside the person, square to the line from the player (50 degrees
// before) - the camera sees the two side by side and the arm between them.
// 4.27: where it stands is [Grab] TestPersonDegrees (90 as before; 0 behind
// the person, 180 before him), and it grabs as at a hit that rolled 0 - the
// torso from behind or before, an arm from beside.
void TestGrabPerson() {
	const UInt32 person = g_services.nearestPerson != nullptr ? g_services.nearestPerson(4000.0f) : 0;
	const UInt32 walker = g_services.nearestWalker != nullptr ? g_services.nearestWalker(4000.0f, nullptr, 0) : 0;
	if (person == 0 || walker == 0) {
		g_services.log("Grab: people's test - %s within 4000 units", person == 0 ? "no person" : "no living walker");
		return;
	}
	// Only the two in the world (their 3D loaded). Twice the test grabbed
	// just after the placing (runs 2026-12-03 11:01 and 13:47, 0.5 s on): the
	// hold did not play, and StepPeople let go in the same frame - "gone"
	// (the walker not in the world) and "the one it held is down" (the person
	// not in the world, or dead); the next test, 0.5 s later, held. Guessed
	// from that: a reference just placed is on the process lists before its
	// 3D is loaded. The line below says when it happens.
	const bool personIn = Read(person + kRefNiNodeOffset) != 0;
	const bool walkerIn = Read(walker + kRefNiNodeOffset) != 0;
	if (!personIn || !walkerIn) {
		g_services.log("Grab: people's test - %s not in the world yet (%08X, %08X), the next test waits",
		               personIn ? "the walker" : (walkerIn ? "the person" : "the person and the walker"),
		               FormIdOf(person), FormIdOf(walker));
		return;
	}
	const UInt32 player = Player();
	float dx = 0.0f;
	float dy = 0.0f;
	float face = 0.0f;
	if (LooksLikeObject(player)) {
		// The person before the camera, the same spot every run.
		float x = 0.0f;
		float y = 0.0f;
		float back = 0.0f;
		SpotBefore(FloatAt(player + kRefPositionOffset), FloatAt(player + kRefPositionOffset + 4),
		           FloatAt(player + kRefRotZOffset), kTestPersonBeforeUnits, x, y, back);
		engine::DirectSetPos(person, x, y, FloatAt(person + kRefPositionOffset + 8));
		engine::DirectSetAngleZ(person, back);
	}
	if (!LooksLikeObject(player) || !TestPersonSpot(player, person, GripKind::HeldArm, dx, dy, face)) {
		g_services.log("Grab: people's test - the person stands on the player's spot, no walker placed");
		return;
	}
	const UInt32 walkerId = FormIdOf(walker);
	const bool torso = GoesForTorso(person, walkerId, dx, dy, 0);
	if (torso) {
		// Nearer: a torso holder's point stays where it is.
		TestPersonSpot(player, person, GripKind::OnBody, dx, dy, face);
	}
	char line[96];
	std::snprintf(line, sizeof(line), "MoveTo %08X %.0f %.0f 0", FormIdOf(person), dx, dy);
	const bool moved = g_services.console(walker, line);
	std::snprintf(line, sizeof(line), "SetAngle z %.1f", face);
	const bool turned = g_services.console(walker, line);
	const UInt32 victimId = FormIdOf(person);
	HeldPerson* v = AddVictim(g_people, victimId, g_services.essential != nullptr && g_services.essential(person));
	Arm arm = Arm::None;
	// The arm of the side it stands on, as at a hit.
	const Arm side = SideOf(FloatAt(person + kRefRotZOffset), dx, dy);
	const GrabRefusal r = v != nullptr ? TryGrab(v->g, *g_settings, walkerId, side, 0, &arm, true, torso)
	                                   : GrabRefusal::Full;
	const bool played = r == GrabRefusal::None && PlayIdle(walker, kHold);
	g_services.log("Grab: people's test - walker %08X moved before %08X (%d), turned to it (%d): %s the %s (the hold "
	               "played: %d)%s",
	               walkerId, victimId, moved ? 1 : 0, turned ? 1 : 0, RefusalName(r), ArmName(arm), played ? 1 : 0,
	               v != nullptr && v->essential ? " - essential" : "");
	if (v != nullptr && VictimDone(*v)) {
		RemoveVictim(g_people, victimId);
	}
}

// 4.27's tear test (TestTearSeconds): the first holder of the first person
// held moved this far off him, on the line from him through it - past the
// farthest reach of any walker arm (GripIkLogic.h kGripMostReach, 2.5 arms
// of about 36 units), so its hands ease out (3b0c3b9) and, out of reach
// that long, it lets go (4.28, kOutOfReachLetGoSeconds).
constexpr float kTestTearUnits = 150.0f;

void TestTear() {
	const HeldPerson& v = g_people.victims[0];
	const UInt32 person = LookupForm(v.refId);
	const UInt32 walkerId = v.g.count > 0 ? v.g.holders[0].refId : 0;
	const UInt32 walker = walkerId != 0 ? LookupForm(walkerId) : 0;
	float dx = 0.0f;
	float dy = 0.0f;
	if (!LooksLikeObject(person) || !LooksLikeObject(walker) ||
	    !TestTearOffset(FloatAt(person + kRefPositionOffset), FloatAt(person + kRefPositionOffset + 4),
	                    FloatAt(walker + kRefPositionOffset), FloatAt(walker + kRefPositionOffset + 4), kTestTearUnits,
	                    dx, dy)) {
		g_services.log("Grab: tear test - no holder of %08X to move off", v.refId);
		return;
	}
	char line[96];
	std::snprintf(line, sizeof(line), "MoveTo %08X %.0f %.0f 0", v.refId, dx, dy);
	const bool moved = g_services.console(walker, line);
	g_services.log("Grab: tear test - walker %08X moved %.0f units off %08X (%d)", walkerId, kTestTearUnits, v.refId,
	               moved ? 1 : 0);
}

// 4.25: a bite on a person - damage, or the last: it dies (and rises as the
// dead do), or an essential one is let go.
bool BitePerson(HeldPerson& v, UInt32 victim, const GrabEvent& ev) {
	const UInt32 holder = LookupForm(ev.refId);
	if (LooksLikeObject(holder)) {
		PlayIdle(holder, kBite);
	}
	if (HolderAnim* a = AnimOf(ev.refId)) {
		a->biteLeft = kBiteAnimSeconds;
	}
	const PersonBite outcome = PersonBiteOutcome(ev.lethal, v.essential);
	const float now = HealthOf(victim);
	bool kills = false;
	float take = 0.0f;
	bool done = false;
	if (outcome == PersonBite::Kill) {
		char line[64];
		std::snprintf(line, sizeof(line), "Kill %08X", ev.refId);
		done = g_services.console(victim, line);
	} else if (outcome == PersonBite::Damage) {
		take = BiteDamage(*g_settings, BaseHealthOf(victim), now, false, false, &kills);
		if (take >= 1.0f) {
			engine::DirectModAV2(victim, kAvHealth, -static_cast<int>(take));
			done = true;
		}
	}
	if (g_peopleLines > 0) {
		--g_peopleLines;
		g_services.log("Grab: walker %08X bites %08X (%s) at %.0f %.0f - bite %u of %u; health %.1f, %s (done: %d)",
		               ev.refId, v.refId, ArmName(ev.arm), FloatAt(victim + kRefPositionOffset),
		               FloatAt(victim + kRefPositionOffset + 4), ev.biteNumber, g_settings->bitesToDie, now,
		               outcome == PersonBite::Kill ? "it kills"
		                                           : (outcome == PersonBite::LetGo ? "essential - all let go" : "taken some"),
		               done ? 1 : 0);
	}
	return outcome != PersonBite::Damage;
}

// 4.25, every frame: each person held - its holders' lets go, the bites, the
// rooting of holders and person.
void StepPeople(float dt) {
	++g_traceFrame;
	g_traceClock += dt;
	HoldBeginTick();
	if (!g_settings->people && g_people.count > 0) {
		while (g_people.count > 0) {
			ReleasePerson(g_people.victims[0].refId, LetGo::SwitchedOff);
		}
		return;
	}
	for (UInt32 k = g_people.count; k > 0; --k) {
		HeldPerson& v = g_people.victims[k - 1];
		const UInt32 victimId = v.refId;
		const UInt32 victim = LookupForm(victimId);
		const bool found = LooksLikeObject(victim) && Read(victim + kRefNiNodeOffset) != 0;
		if (!found || g_services.dead(victim)) {
			ReleasePerson(victimId, LetGo::VictimDown);
			continue;
		}
		const float px = FloatAt(victim + kRefPositionOffset);
		const float py = FloatAt(victim + kRefPositionOffset + 4);
		HolderView views[kGrabMostHolders] = {};
		for (UInt32 i = 0; i < v.g.count; ++i) {
			const UInt32 actor = LookupForm(v.g.holders[i].refId);
			const bool here = LooksLikeObject(actor) && Read(actor + kRefNiNodeOffset) != 0;
			views[i].found = here;
			views[i].dead = here && g_services.dead(actor);
			const float hx = here ? FloatAt(actor + kRefPositionOffset) - px : 0.0f;
			const float hy = here ? FloatAt(actor + kRefPositionOffset + 4) - py : 0.0f;
			views[i].distance = std::sqrt(hx * hx + hy * hy);
			// 4.28: its hands out of reach of the person - it lets go when
			// that lasts (GrabLogic.h kOutOfReachLetGoSeconds).
			views[i].outOfReach = here && GripOutOfReach(v.g.holders[i].refId, victimId);
		}
		GrabEvent events[8];
		const UInt32 n = StepGrab(v.g, *g_settings, dt, v.g.count > 0 ? views : nullptr, events, 8);
		bool ended = false;
		for (UInt32 i = 0; i < n; ++i) {
			if (events[i].kind == GrabEvent::Release) {
				PersonLetGo(events[i].refId, events[i].why, victimId);
			} else {
				ended = BitePerson(v, victim, events[i]) || ended;
			}
		}
		if (ended) {
			ReleasePerson(victimId, LetGo::VictimDown);
			continue;
		}
		if (VictimDone(v)) {
			RemoveVictim(g_people, victimId);
			continue;
		}
		for (UInt32 i = 0; i < v.g.count; ++i) {
			const UInt32 actor = LookupForm(v.g.holders[i].refId);
			const UInt32 process = LooksLikeObject(actor) ? g_services.highProcess(actor) : 0;
			if (process != 0) {
				UInt16* const flags = reinterpret_cast<UInt16*>(process + kMovementFlagsOffset);
				*flags = HolderFlags(*flags);
			}
			KeepHolding(v.g.holders[i].refId, dt);
			if (g_settings->traceHeld) {
				TraceHolder(actor, process, victimId, IdleFor(actor, kHold), g_traceClock, g_traceFrame, g_services.log);
			}
		}
		if (v.g.count > 0) {
			HoldTick(victimId, victim);
		}
		const UInt32 process = v.g.count > 0 ? g_services.highProcess(victim) : 0;
		if (g_settings->traceHeld && v.g.count > 0) {
			TraceHeld(v, process, px, py);
		}
		if (process != 0) {
			UInt16* const flags = reinterpret_cast<UInt16*>(process + kMovementFlagsOffset);
			*flags = HeldPlayerFlags(*flags, PlayerHold::Rooted);
		}
	}
}

void ReleaseAll(LetGo why) {
	while (g_state.count > 0) {
		const UInt32 refId = g_state.holders[0].refId;
		ReleaseHolder(g_state, refId);
		LetGoOf(refId, why);
	}
	SendState();
}


void OnObvrMessage(obse::MessagingInterface::Message* message) {
	if (message == nullptr) {
		return;
	}
	UInt32 refId = 0;
	Arm arm = Arm::None;
	bool vr = false;
	if (message->type == kGrabFreeMessage) {
		if (FreeRequestOf(message->data, message->dataLen, refId) && g_freeRequestCount < 4) {
			g_freeRequests[g_freeRequestCount++] = refId;
		}
	} else if (message->type == kGrabShakeMessage) {
		if (ShakeStrokeOf(message->data, message->dataLen, arm)) {
			++g_strokes[arm == Arm::Left ? 0 : 1];
		}
	} else if (message->type == kGrabVrMessage && VrHelloOf(message->data, message->dataLen, vr)) {
		const bool body = ObvrTakesBodyOf(message->data, message->dataLen);
		if ((vr != g_vr || body != g_obvrTakesBody) && g_services.log != nullptr) {
			g_services.log("Grab: OBVR says the player plays %s%s", vr ? "in VR - a held arm is shaken off" : "flat",
			               body ? "; it takes the torso's holders (they lock its stick too)" : "");
		}
		g_vr = vr;
		g_obvrTakesBody = body;
	} else if (message->type == kGrabHoldPointMessage) {
		Arm arm = Arm::None;
		Forearm f;
		static UInt32 s_taken = 0;
		static UInt32 s_refused = 0;
		if (HoldPointOf(message->data, message->dataLen, arm, f.x, f.y, f.z)) {
			f.ms = GetTickCount();
			g_forearms[arm == Arm::Left ? 0 : 1] = f;
			if (s_taken++ < 2 && g_services.log != nullptr) {
				g_services.log("Grab: OBVR's 'WGHP' taken - the %s forearm at %.0f %.0f %.0f", ArmName(arm), f.x, f.y, f.z);
			}
		} else if (s_refused++ < 2 && g_services.log != nullptr) {
			g_services.log("Grab: OBVR's 'WGHP' refused - %u bytes, first word %u (wanted 16, the arm 1 or 2)",
			               message->dataLen,
			               message->data != nullptr && message->dataLen >= 4 ? *static_cast<const UInt32*>(message->data) : 0);
		}
	} else if (g_services.otherObvrMessage != nullptr) {
		g_services.otherObvrMessage(message->type, message->data, message->dataLen);
	}
}

// VR: OBVR's strokes of each held hand; enough shake that arm's holder off.
void StepShakes(UInt32 player, float dt) {
	for (UInt32 side = 0; side < 2; ++side) {
		const Arm arm = side == 0 ? Arm::Left : Arm::Right;
		const UInt32 refId = HolderOn(g_state, arm);
		const UInt32 strokes = g_strokes[side];
		g_strokes[side] = 0;
		const bool freed = StepShake(g_shake[side], *g_settings, g_shakeNeeded, strokes, dt, refId != 0);
		if (strokes > 0 && refId != 0 && g_settings->shakeStrokes > 0) {
			if (g_settings->shakeFatigue >= 1.0f) {
				engine::DirectModAV2(player, kAvFatigue,
				                     -static_cast<int>(g_settings->shakeFatigue * static_cast<float>(strokes)));
			}
			g_services.log("Grab: the player shakes the %s arm (%u stroke(s), %u of %u - %u walkers near, fatigue %.0f "
			               "of %.0f)%s",
			               ArmName(arm), strokes, g_shake[side].bar, g_shakeNeeded, g_walkersNear,
			               ValueOf(player, kActorValueFatigue), BaseValueOf(player, kActorValueFatigue),
			               freed ? " - shaken off" : "");
		}
		if (freed) {
			ReleaseHolder(g_state, refId);
			LetGoOf(refId, LetGo::Shaken);
			SendState();
		}
	}
}

void HoldFlags(UInt32 player, float dt) {
	const PlayerHold hold = HoldOf(g_state);
	for (UInt32 i = 0; i < g_state.count; ++i) {
		const UInt32 actor = LookupForm(g_state.holders[i].refId);
		const UInt32 process = LooksLikeObject(actor) ? g_services.highProcess(actor) : 0;
		if (process != 0) {
			UInt16* const flags = reinterpret_cast<UInt16*>(process + kMovementFlagsOffset);
			*flags = HolderFlags(*flags);
		}
	}
	const UInt32 process = g_services.highProcess(player);
	if (process != 0 && hold != PlayerHold::Free) {
		UInt16* const flags = reinterpret_cast<UInt16*>(process + kMovementFlagsOffset);
		*flags = HeldPlayerFlags(*flags, hold);
	}
	// The proof in the log: the player's ground covered per second while held.
	const float x = FloatAt(player + kRefPositionOffset);
	const float y = FloatAt(player + kRefPositionOffset + 4);
	if (hold != g_lastHold) {
		g_lastHold = hold;
		g_moveClock = 0.0f;
		g_moveX = x;
		g_moveY = y;
		return;
	}
	if (hold == PlayerHold::Free) {
		return;
	}
	g_moveClock += dt;
	if (g_moveClock >= 1.0f) {
		const float moved = std::sqrt((x - g_moveX) * (x - g_moveX) + (y - g_moveY) * (y - g_moveY));
		if (g_moveLines > 0) {
			--g_moveLines;
			// 4.25: how far each holder stands from the player now - a holder
			// that drifts off holds in the log only.
			char apart[64] = "";
			UInt32 used = 0;
			for (UInt32 i = 0; i < g_state.count && used + 8 < sizeof(apart); ++i) {
				const UInt32 actor = LookupForm(g_state.holders[i].refId);
				const float hx = LooksLikeObject(actor) ? FloatAt(actor + kRefPositionOffset) - x : 0.0f;
				const float hy = LooksLikeObject(actor) ? FloatAt(actor + kRefPositionOffset + 4) - y : 0.0f;
				used += static_cast<UInt32>(std::snprintf(apart + used, sizeof(apart) - used, "%s%.0f", i == 0 ? "" : ", ",
				                                          std::sqrt(hx * hx + hy * hy)));
			}
			g_services.log("Grab: the player %s moved %.0f units in the last %.1f s (flags now %04X); the holders %s units "
			               "away",
			               HoldName(hold), moved, g_moveClock,
			               process != 0 ? *reinterpret_cast<UInt16*>(process + kMovementFlagsOffset) : 0, apart);
		}
		g_moveClock = 0.0f;
		g_moveX = x;
		g_moveY = y;
	}
}

// 4.26: whether a walker still holds anyone (its lunge ends when not).
bool StillHolds(UInt32 refId) { return Holds(g_state, refId) || VictimHeldBy(g_people, refId) != 0; }

// 4.26, every tick: the holds a hand is laid on by Walkers (GripFor), for
// the step before the world is drawn.
void SendGripHolds(float dt) {
	if (!GripIkOn()) {
		return;
	}
	GripHold holds[kGripMost];
	UInt32 n = 0;
	for (UInt32 i = 0; i < g_state.count; ++i) {
		const GripKind kind = GripFor(true, g_vr, g_state.holders[i].arm);
		if (kind != GripKind::None) {
			holds[n++] = GripHold{g_state.holders[i].refId, kPlayerRefId, g_state.holders[i].arm, kind};
		}
	}
	for (UInt32 k = 0; k < g_people.count; ++k) {
		const HeldPerson& v = g_people.victims[k];
		for (UInt32 i = 0; i < v.g.count; ++i) {
			const GripKind kind = GripFor(false, g_vr, v.g.holders[i].arm);
			if (kind != GripKind::None) {
				holds[n++] = GripHold{v.g.holders[i].refId, v.refId, v.g.holders[i].arm, kind};
			}
		}
	}
	SetGripHolds(holds, n, dt);
}

// xOBSE's own messages: at PostLoad every plugin is loaded, OBVR's listener now.
void OnObseMessage(obse::MessagingInterface::Message* message) {
	if (message == nullptr || !ListenToObvrAt(message->type) || g_messaging == nullptr) {
		return;
	}
	const bool listening = g_messaging->RegisterListener(g_pluginHandle, kObvr, &OnObvrMessage);
	g_services.log("Grab: OBVR's messages %s (xOBSE's PostLoad)",
	               listening ? "listened to" : "not listened to - OBVR is not loaded");
}

}  // namespace

void ConfigureGrab(const GrabSettings* settings, const GrabServices& services, obse::MessagingInterface* messaging,
                   UInt32 pluginHandle) {
	g_settings = settings;
	g_services = services;
	g_messaging = messaging;
	g_pluginHandle = pluginHandle;
	ResetGrabInGame();
	bool listening = false;
	if (g_messaging != nullptr && g_messaging->RegisterListener != nullptr) {
		listening = g_messaging->RegisterListener(pluginHandle, "OBSE", &OnObseMessage);
	}
	g_services.log("Grab: [Grab] People=%d MaxHolders=%u TestGrabHolders=%u TestPeopleGrabSeconds=%.1f HandsOn=%d "
	               "TraceHeld=%d HoldMode=%u",
	               settings->people ? 1 : 0, settings->maxHolders, settings->testGrabHolders,
	               settings->testPeopleGrabSeconds, settings->handsOn ? 1 : 0, settings->traceHeld ? 1 : 0, settings->holdMode);
	ConfigureGripIk(settings->handsOn, services.log);
	ConfigureHold(settings, services.highProcess, services.log);
	g_services.log("Grab: [Grab] Enabled=%d ChancePercent=%u BitesToDie=%u BiteSeconds=%.1f BiteHealthPercent=%u "
	               "StruggleHits=%u TearFreeDistance=%.0f BiteResetSeconds=%.0f TestGrabSeconds=%.0f StrugglePresses=%u "
	               "StruggleCrowdStep=%.2f StruggleCrowdMost=%.1f StruggleCrowdRadius=%.0f StruggleGapSeconds=%.1f "
	               "StruggleFatigue=%.0f Messages=%d ShakeStrokes=%u ShakeFatigue=%.0f ReachUnits=%.0f LungeUnits=%.0f LungeSeconds=%.2f; OBVR's messages %s",
	               settings->enabled ? 1 : 0, settings->chancePercent, settings->bitesToDie, settings->biteSeconds,
	               settings->biteHealthPercent, settings->struggleHits, settings->tearFreeDistance,
	               settings->biteResetSeconds, settings->testGrabSeconds, settings->strugglePresses,
	               settings->struggleCrowdStep, settings->struggleCrowdMost, settings->struggleCrowdRadius,
	               settings->struggleGapSeconds, settings->struggleFatigue, settings->messages ? 1 : 0, settings->shakeStrokes,
	               settings->shakeFatigue, settings->reachUnits, settings->lungeUnits, settings->lungeSeconds,
	               listening ? "listened to once xOBSE has loaded every plugin" : "not listened to (no xOBSE messages)");
}

void ConfigureGrabIdles(UInt32 espBase) {
	g_espBase = espBase;
	UInt32 found = 0;
	for (UInt32 i = 0; i < 2 * kAnims && espBase != kNoEsp; ++i) {
		const UInt32 form = LookupForm(EspFormId(espBase, kGrabIdleLocalFirst + i));
		found += LooksLikeObject(form) ? 1u : 0u;
	}
	g_services.log("Grab: %u of %u grab idles found in the ESP", found, 2 * kAnims);
}

void GrabOnHit(UInt32 target, UInt32 attacker) {
	if (g_settings == nullptr || (!g_settings->enabled && !g_settings->people) || g_hitCount >= kHitsMost) {
		return;
	}
	g_hits[g_hitCount++] = PendingHit{target, attacker};
}

void StepGrabInGame(float dt) {
	if (g_settings == nullptr) {
		return;
	}
	g_shockClock += dt > 0.0f && dt < 1.0f ? dt : 0.0f;
	const UInt32 player = Player();
	if (!LooksLikeObject(player)) {
		g_hitCount = 0;
		return;
	}
	for (UInt32 i = 0; i < g_hitCount; ++i) {
		HandleHit(g_hits[i], player);
	}
	g_hitCount = 0;
	for (UInt32 i = 0; i < g_freeRequestCount; ++i) {
		if (ReleaseHolder(g_state, g_freeRequests[i])) {
			LetGoOf(g_freeRequests[i], LetGo::Asked);
			SendState();
		}
	}
	g_freeRequestCount = 0;
	if (!g_settings->enabled && g_state.count > 0) {
		ReleaseAll(LetGo::SwitchedOff);
	}
	// Flat: mashing the Block key wrenches the longest holder off.
	bool pressed = false;
	const bool down = g_state.count > 0 && !MenuMode() && ControlDown(g_settings->struggleControl);
	g_neededClock += dt;
	if (g_state.count > 0 && (g_needed == 0 || g_neededClock >= 1.0f)) {
		g_neededClock = 0.0f;
		UpdateNeeded(player);
	}
	if (StepStruggle(g_struggle, *g_settings, g_needed, down, dt, g_state.count > 0, &pressed)) {
		const UInt32 refId = g_state.holders[0].refId;
		ReleaseHolder(g_state, refId);
		LetGoOf(refId, LetGo::Struggled);
		SendState();
	}
	if (pressed && g_settings->struggleFatigue >= 1.0f) {
		engine::DirectModAV2(player, kAvFatigue, -static_cast<int>(g_settings->struggleFatigue));
		g_services.log("Grab: the player struggles (control %u pressed, %u of %u - %u walkers near, fatigue %.0f of %.0f)%s",
		               g_settings->struggleControl, g_struggle.bar, g_needed, g_walkersNear,
		               ValueOf(player, kActorValueFatigue), BaseValueOf(player, kActorValueFatigue),
		               g_struggle.bar == 0 ? " - free of one" : "");
	}
	StepShakes(player, dt);
	if (TestGrabDue(*g_settings, g_testClock, dt, g_state.count > 0)) {
		TestGrab(player);
	}
	// The player's holders never let go out of reach (4.19: walking off -
	// VR's room, a shove - frees no one): their views' outOfReach stays false.
	HolderView views[kGrabMostHolders] = {};
	const float px = FloatAt(player + kRefPositionOffset);
	const float py = FloatAt(player + kRefPositionOffset + 4);
	for (UInt32 i = 0; i < g_state.count; ++i) {
		const UInt32 actor = LookupForm(g_state.holders[i].refId);
		const bool found = LooksLikeObject(actor) && Read(actor + kRefNiNodeOffset) != 0;
		views[i].found = found;
		views[i].dead = found && g_services.dead(actor);
		views[i].distance = found ? std::sqrt((FloatAt(actor + kRefPositionOffset) - px) *
		                                          (FloatAt(actor + kRefPositionOffset) - px) +
		                                      (FloatAt(actor + kRefPositionOffset + 4) - py) *
		                                          (FloatAt(actor + kRefPositionOffset + 4) - py))
		                          : 0.0f;
	}
	GrabEvent events[8];
	const UInt32 n = StepGrab(g_state, *g_settings, dt, g_state.count > 0 ? views : nullptr, events, 8);
	bool changed = false;
	bool lethal = false;
	for (UInt32 i = 0; i < n; ++i) {
		if (events[i].kind == GrabEvent::Release) {
			LetGoOf(events[i].refId, events[i].why);
			changed = true;
		} else {
			Bite(events[i], player);
			lethal = lethal || events[i].lethal;
		}
	}
	if (lethal) {
		ReleaseAll(LetGo::PlayerDown);
		ResetGrab(g_state);
		changed = false;
	}
	if (changed) {
		SendState();
	}
	for (UInt32 i = 0; i < g_state.count; ++i) {
		KeepHolding(g_state.holders[i].refId, dt);
	}
	HoldFlags(player, dt);
	if (TestDue(g_settings->testPeopleGrabSeconds, g_testPeopleClock, dt, g_people.count > 0)) {
		TestGrabPerson();
	}
	StepPeople(dt);
	if (TestTearDue(g_settings->testTearSeconds, g_testTearClock, dt, g_people.count > 0)) {
		TestTear();
	}
	StepLunges(player, dt);
	StepHolderLunges(dt, &StillHolds);
	SendGripHolds(dt);
	g_lastHealth = HealthOf(player);
}

bool GrabHolder(UInt32 walkerId) { return Holds(g_state, walkerId) || VictimHeldBy(g_people, walkerId) != 0; }

void ResetGrabInGame() {
	g_lastHealth = -1.0f;
	g_lastShock = -1.0f;
	for (UInt32 slot = 0; slot < 2; ++slot) {
		g_lunges[slot] = Lunge{};
		g_lungeRefs[slot] = 0;
	}
	ResetGrab(g_state);
	g_people = PeopleGrab{};
	ResetGripIk();
	ResetHolderLunges();
	ResetHold();
	g_testPeopleClock = 0.0f;
	g_testTearClock = 0.0f;
	g_hitCount = 0;
	g_freeRequestCount = 0;
	for (HolderAnim& a : g_anims) {
		a = HolderAnim{};
	}
	g_lastHold = PlayerHold::Free;
	g_testClock = 0.0f;
	g_struggle = Struggle{};
	g_needed = 0;
	g_neededClock = 0.0f;
	g_strokes[0] = g_strokes[1] = 0;
	g_shake[0] = g_shake[1] = Struggle{};
	g_shakeNeeded = 0;
}

}  // namespace walkers
