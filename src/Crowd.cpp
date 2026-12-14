#include "Crowd.h"

#include <cstring>

#include <windows.h>

#include "Engine.h"
#include "GripIkLogic.h"

namespace walkers {

using namespace engine;

namespace {

// Main's frame 0x0040D800 clears the four one-frame bytes at 0x0040DBB9 to
// 0x0040DBCB (mov [byte], bl with bl 0; the last is the complex scene's
// 0x00B333B8), then calls Script::ClearCachedValues 0x004F5DB0 from
// 0x0040DBD1 and runs the scripts and the process manager. The hook is that
// call: the bytes are set again right behind the clear, where a script's
// SetSceneIsComplex would set them.
constexpr UInt32 kAfterClearCall = 0x0040DBD1;
constexpr UInt32 kClearCachedValues = 0x004F5DB0;
constexpr UInt32 kNoAvoidance = 0x00BA7A04;
// The process manager 0x00B3BD00 writes its high list's count to +0xA8 in
// every update of the high actors (0x00677F05).
constexpr UInt32 kHighActorCount = 0x00B3BD00 + 0xA8;
// The four clears before the call, as 1.2.416 has them.
constexpr UInt32 kClearsAt = 0x0040DBB9;
constexpr UInt8 kClears[24] = {0x88, 0x1D, 0x04, 0x7A, 0xBA, 0x00, 0x88, 0x1D, 0x89, 0xC0, 0xB3, 0x00,
                               0x88, 0x1D, 0x7C, 0xB7, 0xB3, 0x00, 0x88, 0x1D, 0xB8, 0x33, 0xB3, 0x00};

const CrowdSettings* g_settings = nullptr;
LogFn g_log = nullptr;
CrowdState g_state;
bool g_installed = false;
bool g_refused = false;
// The byte the places of a cut that is off read: never set.
UInt8 g_never = 0;
// Read by the hook inside the game's frame.
bool g_say = false;
bool g_sayNoAvoidance = false;
float g_logClock = 0.0f;
UInt32 g_framesComplex = 0;
UInt32 g_frames = 0;
UInt32 g_highMost = 0;
UInt32 g_logsLeft = 60;

void __cdecl SayComplex() {
	if (!g_say) {
		return;
	}
	*reinterpret_cast<UInt8*>(kSceneIsComplex) = 1;
	if (g_sayNoAvoidance) {
		*reinterpret_cast<UInt8*>(kNoAvoidance) = 1;
	}
}

UInt32 NeverByte() { return reinterpret_cast<UInt32>(&g_never); }

CrowdSiteRead ReadSite(const CrowdSite& site, UInt32 wanted) {
	UInt32 operand = 0;
	std::memcpy(&operand, reinterpret_cast<const void*>(site.operand), 4);
	return ReadCrowdSite(site, reinterpret_cast<const UInt8*>(site.operand - site.beforeCount), operand, wanted,
	                     NeverByte());
}

// Every place reads as 1.2.416's (or as this plugin left it).
bool SitesReadable() {
	for (UInt32 i = 0; i < kCrowdSiteCount; ++i) {
		const CrowdSite& site = kCrowdSites[i];
		if (ReadSite(site, CrowdSiteOperand(site, *g_settings, NeverByte())) == CrowdSiteRead::Foreign) {
			const auto* const b = reinterpret_cast<const UInt8*>(site.operand - 3);
			g_log("Crowd: the place at %08X (%s) reads %02X %02X %02X %02X %02X %02X %02X, not 1.2.416's - the scene "
			      "is never called complex",
			      site.operand, CrowdCutName(site.cut), b[0], b[1], b[2], b[3], b[4], b[5], b[6]);
			return false;
		}
	}
	return true;
}

// The places of every cut written to what the switches say. Returns the
// number written, -1 when one could not be.
int WriteSites() {
	int written = 0;
	for (UInt32 i = 0; i < kCrowdSiteCount; ++i) {
		const CrowdSite& site = kCrowdSites[i];
		const UInt32 wanted = CrowdSiteOperand(site, *g_settings, NeverByte());
		if (ReadSite(site, wanted) != CrowdSiteRead::ToWrite) {
			continue;
		}
		auto* const at = reinterpret_cast<UInt8*>(site.operand);
		DWORD old = 0;
		if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old)) {
			return -1;
		}
		std::memcpy(at, &wanted, 4);
		VirtualProtect(at, 4, old, &old);
		FlushInstructionCache(GetCurrentProcess(), at - site.beforeCount, site.beforeCount + 4u);
		++written;
	}
	return written;
}

void LogCuts(int written) {
	char made[160] = "";
	char left[160] = "";
	for (UInt32 c = 0; c < kCrowdSwitches; ++c) {
		const CrowdCut cut = static_cast<CrowdCut>(c);
		char* const into = CrowdCutOn(*g_settings, cut) ? made : left;
		if (into[0] != '\0') {
			std::strncat(into, ", ", 159 - std::strlen(into));
		}
		std::strncat(into, CrowdCutName(cut), 159 - std::strlen(into));
	}
	g_log("Crowd: the cuts made in a complex scene: %s; never: %s%s the fallen's removal, the physics step fewer, "
	      "the controllers' quick simulation (%d places written)",
	      made[0] != '\0' ? made : "none", left, left[0] != '\0' ? "," : "", written);
}

void Install() {
	if (g_installed || g_refused) {
		return;
	}
	const auto* const clears = reinterpret_cast<const UInt8*>(kClearsAt);
	auto* const site = reinterpret_cast<UInt8*>(kAfterClearCall);
	const CallRead call = ReadCall(site, kAfterClearCall);
	if (std::memcmp(clears, kClears, sizeof(kClears)) != 0 || !call.ok) {
		g_refused = true;
		g_log("Crowd: the frame's clears at %08X or its call at %08X (%02X %02X %02X %02X %02X) do not read as "
		      "1.2.416's - the scene is never called complex",
		      kClearsAt, kAfterClearCall, site[0], site[1], site[2], site[3], site[4]);
		return;
	}
	// The places first: with one that cannot be made to look away (the
	// fallen's removal above all) the scene is never called complex.
	if (!SitesReadable()) {
		g_refused = true;
		return;
	}
	const int written = WriteSites();
	if (written < 0) {
		g_refused = true;
		g_log("Crowd: a place could not be written - the scene is never called complex");
		return;
	}
	auto* const thunk = static_cast<UInt8*>(
	    VirtualAlloc(nullptr, kGripThunkBytes, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	DWORD old = 0;
	if (thunk == nullptr || !VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old)) {
		g_refused = true;
		g_log("Crowd: the frame's call at %08X could not be written - the scene is never called complex",
		      kAfterClearCall);
		return;
	}
	WriteGripThunk(thunk, reinterpret_cast<UInt32>(thunk), reinterpret_cast<UInt32>(&SayComplex), call.target);
	const UInt32 rel = RelativeTo(kAfterClearCall, reinterpret_cast<UInt32>(thunk));
	std::memcpy(site + 1, &rel, 4);
	VirtualProtect(site + 1, 4, old, &old);
	FlushInstructionCache(GetCurrentProcess(), site, 5);
	FlushInstructionCache(GetCurrentProcess(), thunk, kGripThunkBytes);
	g_installed = true;
	g_log("Crowd: the frame's call at %08X (it went to %08X, %s) now passes the plugin first - with %u actors in "
	      "high process the game is told its scene is complex ([Crowd] ComplexFrom), until fewer than %u are",
	      kAfterClearCall, call.target,
	      call.target == kClearCachedValues ? "the engine's own" : "another plugin's hook, kept behind ours",
	      g_settings->from, CrowdEndsUnder(*g_settings));
	LogCuts(written);
}

}  // namespace

void ConfigureCrowd(const CrowdSettings* settings, LogFn log) {
	g_settings = settings;
	g_log = log;
}

void ApplyCrowdCuts() {
	if (!g_installed || g_settings == nullptr) {
		return;
	}
	const int written = WriteSites();
	if (written < 0) {
		g_refused = true;
		g_say = false;
		g_log("Crowd: a place could not be written - the scene is no longer called complex");
		return;
	}
	if (written > 0) {
		LogCuts(written);
	}
}

void StepCrowdInGame(float dt) {
	if (g_settings == nullptr || g_log == nullptr || !g_settings->enabled || g_refused) {
		g_say = false;
		return;
	}
	const UInt32 high = Read(kHighActorCount);
	const bool was = g_state.complex;
	const bool complex = StepCrowd(g_state, *g_settings, high);
	if (complex && !g_installed) {
		Install();
	}
	g_say = complex && g_installed && !g_refused;
	g_sayNoAvoidance = g_settings->noAvoidance;
	if (complex != was && g_logsLeft > 0) {
		--g_logsLeft;
		g_log("Crowd: %u actors in high process - the scene %s", high,
		      complex ? "is complex from now on" : "is no longer complex");
	}
	++g_frames;
	g_framesComplex += g_say ? 1 : 0;
	g_highMost = high > g_highMost ? high : g_highMost;
	g_logClock += dt;
	if (g_logClock >= 10.0f) {
		if (g_framesComplex > 0 && g_logsLeft > 0) {
			--g_logsLeft;
			g_log("Crowd: complex in %u of the last %u frames, at most %u actors in high process (now %u)",
			      g_framesComplex, g_frames, g_highMost, high);
		}
		g_logClock = 0.0f;
		g_frames = 0;
		g_framesComplex = 0;
		g_highMost = 0;
	}
}

void ResetCrowd() {
	g_state = CrowdState{};
	g_say = false;
}

}  // namespace walkers
