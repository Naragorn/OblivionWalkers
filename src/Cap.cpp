#include "Cap.h"

#include "CorpseLogic.h"
#include "Engine.h"
#include <cmath>

#include "Placer.h"

namespace walkers {

using namespace engine;

namespace {

constexpr UInt32 kFormFlags = 0x08;       // TESForm flags
constexpr UInt32 kFlagDisabled = 0x800;   // xOBSE: IsDisabled

const CapSettings* g_settings = nullptr;
CapServices g_services = {};
CapState g_state;
UInt32 g_around = 0;
UInt32 g_takenOut = 0;
UInt32 g_broughtBack = 0;
UInt32 g_linesLeft = 60;
float g_reportClock = 0.0f;
UInt32 g_reportedHeld = 0;

constexpr UInt32 kRefPosition = 0x2C;  // TESObjectREFR posX, posY, posZ
constexpr UInt32 kRefRotZ = 0x28;      // its heading, radians (0 north, clockwise)

bool Disabled(UInt32 ref) { return (Read(ref + kFormFlags) & kFlagDisabled) != 0; }

// The world's camera: the scene graph's pointer 0x00B333CC, its NiCamera at
// +0xDC (OBVR's GameCamera.h, confirmed there against the frustum), the
// node's world rotation at +0x64 (NiAVObject, Pose.cpp reads the same),
// three rows of three; a Gamebryo camera looks along its own x, so the
// forward is the matrix's first column. In VR it is the eye OBVR set last.
constexpr UInt32 kWorldSceneGraph = 0x00B333CC;
constexpr UInt32 kSceneGraphCamera = 0xDC;
constexpr UInt32 kNodeWorldRotation = 0x64;

// The view's forward flat on the ground: the camera's, or the body's
// heading when the camera cannot be read or looks straight up or down.
// False without a player.
bool ViewForward(float& fx, float& fy, bool& fromCamera) {
	const UInt32 player = LookupForm(0x14);
	if (!LooksLikeObject(player)) {
		return false;
	}
	const UInt32 graph = Read(kWorldSceneGraph);
	const UInt32 camera = LooksLikeObject(graph) ? Read(graph + kSceneGraphCamera) : 0;
	if (LooksLikeObject(camera)) {
		fx = FloatAt(camera + kNodeWorldRotation);
		fy = FloatAt(camera + kNodeWorldRotation + 12);
		if (fx * fx + fy * fy >= 0.04f && fx * fx + fy * fy <= 1.1f) {
			fromCamera = true;
			return true;
		}
	}
	const float heading = FloatAt(player + kRefRotZ);  // 0 looks along +y, clockwise
	fx = std::sin(heading);
	fy = std::cos(heading);
	fromCamera = false;
	return true;
}

// In the player's sight (CapLogic.h CapSeen); true when it cannot be told.
bool SeenByPlayer(UInt32 ref) {
	const UInt32 player = LookupForm(0x14);
	float fx = 0.0f;
	float fy = 0.0f;
	bool fromCamera = false;
	if (!LooksLikeObject(ref) || !ViewForward(fx, fy, fromCamera)) {
		return true;
	}
	const float dx = FloatAt(ref + kRefPosition) - FloatAt(player + kRefPosition);
	const float dy = FloatAt(ref + kRefPosition + 4) - FloatAt(player + kRefPosition + 4);
	return CapSeen(OffViewDegrees(fx, fy, dx, dy));
}

// Once a session, at the first walker taken out: where the view was read.
void LogViewOnce() {
	static bool s_logged = false;
	float fx = 0.0f;
	float fy = 0.0f;
	bool fromCamera = false;
	if (s_logged || !ViewForward(fx, fy, fromCamera)) {
		return;
	}
	s_logged = true;
	const UInt32 player = LookupForm(0x14);
	g_services.log("Cap: the view is %s - forward %.2f %.2f, %.0f degrees (0 north, clockwise); the body's heading %.0f",
	               fromCamera ? "the camera's" : "the body's heading (no camera read)", fx, fy,
	               std::atan2(fx, fy) * 57.29578f, FloatAt(player + kRefRotZ) * 57.29578f);
}

// The living, enabled walkers around the player that are not remembered
// (a Disable handed to xOBSE is carried out after the frame).
UInt32 CollectAround(CapOne* ones, UInt32* actors, UInt32 most) {
	static UInt32 ids[kHordeCandidatesMost];
	static UInt32 high[kHordeCandidatesMost];
	const UInt32 found = g_services.collectHigh(ids, high, most < kHordeCandidatesMost ? most : kHordeCandidatesMost);
	UInt32 n = 0;
	bool sawAwaited = false;
	for (UInt32 i = 0; i < found; ++i) {
		if (g_services.dead(high[i]) || Disabled(high[i]) || FindHeld(g_state, ids[i]) >= 0) {
			continue;
		}
		sawAwaited = sawAwaited || ids[i] == g_state.awaited;
		ones[n].refId = ids[i];
		ones[n].distance = DistanceFromPlayer(high[i]);
		ones[n].free = MadeInGame(ids[i]) && !g_services.busy(ids[i], high[i]);
		ones[n].seen = SeenByPlayer(high[i]);
		actors[n++] = high[i];
	}
	if (g_state.awaited != 0 && (sawAwaited || g_state.awaitedSeconds >= kCapAwaitSeconds)) {
		g_state.awaited = 0;
	}
	return n;
}

void TakeOut(const CapOne* ones, const UInt32* actors, UInt32 n, UInt32 surplus) {
	LogViewOnce();
	UInt32 picks[kCapHoldsALook];
	const UInt32 picked = PickToHold(ones, n, surplus < kCapHoldsALook ? surplus : kCapHoldsALook, picks);
	for (UInt32 k = 0; k < picked; ++k) {
		const CapOne& one = ones[picks[k]];
		if (!g_services.console(actors[picks[k]], "Disable")) {
			continue;
		}
		const UInt32 forgotten = NoteHeld(g_state, one.refId);
		// xOBSE carries the Disable out after the frame: none is brought
		// back (and none found "enabled by another hand") before that.
		g_state.backClock = 0.0f;
		++g_takenOut;
		if (g_linesLeft > 0) {
			--g_linesLeft;
			g_services.log("Cap: %u walkers around the player, most %u - %08X, %.0f units off, %s, waits out of the "
			               "world (%u wait)%s",
			               n, g_settings->most, one.refId, one.distance, one.seen ? "in sight" : "out of sight",
			               g_state.count,
			               forgotten != 0 ? "; the list was full, its oldest forgotten" : "");
		}
	}
}

// One remembered walker back, the farthest; the ones that are no longer a
// living, disabled walker leave the list (enabled by another hand, ended,
// the ID another form's now). One not loaded stays remembered.
void BringBack(UInt32 around, float waited) {
	static CapOne ones[kCapHeldMost];
	static UInt32 refs[kCapHeldMost];
	static UInt32 gone[kCapHeldMost];
	UInt32 n = 0;
	UInt32 goneCount = 0;
	for (UInt32 i = 0; i < g_state.count; ++i) {
		const UInt32 ref = LookupForm(g_state.held[i]);
		if (!LooksLikeObject(ref)) {
			continue;
		}
		if (!g_services.isWalker(ref) || g_services.dead(ref) || !Disabled(ref)) {
			gone[goneCount++] = g_state.held[i];
			continue;
		}
		ones[n].refId = g_state.held[i];
		ones[n].distance = DistanceFromPlayer(ref);
		ones[n].seen = SeenByPlayer(ref);
		refs[n++] = ref;
	}
	for (UInt32 i = 0; i < goneCount; ++i) {
		DropHeld(g_state, gone[i]);
	}
	// Out of sight first; one in sight only after the room has stood open
	// kCapSeenAfterSeconds with nobody out of sight to bring.
	// The wait is one for the whole room: once it has passed, the ones in
	// sight come at the usual pace until the cap is full again (StepCapInGame).
	int pick = PickBack(ones, n, false);
	if (pick < 0) {
		g_state.seenWait += n > 0 ? waited : 0.0f;
		if (n == 0 || g_state.seenWait < kCapSeenAfterSeconds) {
			return;
		}
		pick = PickBack(ones, n, true);
	} else {
		g_state.seenWait = 0.0f;
	}
	if (pick < 0 || !g_services.console(refs[pick], "Enable")) {
		return;
	}
	DropHeld(g_state, ones[pick].refId);
	g_state.awaited = ones[pick].refId;
	g_state.awaitedSeconds = 0.0f;
	++g_broughtBack;
	if (g_linesLeft > 0) {
		--g_linesLeft;
		g_services.log("Cap: %u walkers around the player, most %u - %08X, %.0f units off, %s, is back in the world "
		               "(%u wait)",
		               around, g_settings->most, ones[pick].refId, ones[pick].distance,
		               ones[pick].seen && ones[pick].distance >= 0.0f ? "in sight" : "out of sight", g_state.count);
	}
}

void Report(float dt) {
	g_reportClock += dt;
	if (g_reportClock < 5.0f) {
		return;
	}
	g_reportClock = 0.0f;
	if (g_state.count == 0 && g_reportedHeld == 0) {
		return;
	}
	g_reportedHeld = g_state.count;
	g_services.log("Cap: %u walkers around the player (most %u), %u wait out of the world; %u taken out and %u "
	               "brought back so far",
	               g_around, g_settings->most, g_state.count, g_takenOut, g_broughtBack);
}

}  // namespace

void ConfigureCap(const CapSettings* settings, const CapServices& services) {
	g_settings = settings;
	g_services = services;
	if (services.log != nullptr && settings != nullptr) {
		services.log("Cap: [Walkers] MostAtOnce=%u (0: no limit)", settings->most);
	}
}

void StepCapInGame(float dt) {
	if (g_settings == nullptr || g_services.collectHigh == nullptr) {
		return;
	}
	g_state.lookClock += dt;
	g_state.backClock += dt;
	g_state.awaitedSeconds += g_state.awaited != 0 ? dt : 0.0f;
	if (g_state.lookClock < kCapLookSeconds) {
		return;
	}
	const float looked = g_state.lookClock;
	g_state.lookClock = 0.0f;
	// Nothing to do without a cap and nobody remembered: no look at all.
	if (g_settings->most == 0 && g_state.count == 0) {
		g_around = 0;
		return;
	}
	static CapOne ones[kHordeCandidatesMost];
	static UInt32 actors[kHordeCandidatesMost];
	const UInt32 around = CollectAround(ones, actors, kHordeCandidatesMost);
	g_around = around;
	const UInt32 surplus = CapSurplus(*g_settings, around);
	if (CapFull(*g_settings, around, false)) {
		g_state.seenWait = 0.0f;
	}
	if (surplus > 0) {
		TakeOut(ones, actors, around, surplus);
	} else if (g_state.count > 0 && g_state.backClock >= kCapBackSeconds &&
	           !CapFull(*g_settings, around, g_state.awaited != 0)) {
		const float waited = g_state.backClock;
		g_state.backClock = 0.0f;
		BringBack(around, waited);
	}
	Report(looked);
}

bool CapFullNow() {
	return g_settings != nullptr && CapFull(*g_settings, g_around, g_state.awaited != 0);
}

UInt32 CapImageNow(UInt8* out, UInt32 capacity) { return CapImage(g_state, out, capacity); }

void ReadCapImageNow(const UInt8* in, UInt32 length, bool (*resolve)(UInt32, UInt32&)) {
	const UInt32 read = ReadCapImage(g_state, in, length, resolve);
	if (g_services.log != nullptr) {
		g_services.log("Co-save: %u walkers waiting out of the world read (they come back as others fall)", read);
	}
}

void ResetCap() {
	g_state = CapState{};
	g_around = 0;
	g_reportedHeld = 0;
}

}  // namespace walkers
