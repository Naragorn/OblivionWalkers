// Every flow of the crowd's complex scene (CrowdLogic.h): the scene is
// complex from ComplexFrom actors in high process, stays so until a fifth
// fewer, and never with the switch off; a place reads the game's byte while
// its cut is made and the plugin's never-set byte otherwise, and the fallen's
// removal never sees a complex scene.

#include "CrowdLogic.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	std::printf("  %s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition) {
		++g_failures;
	}
}

using walkers::CrowdCut;
using walkers::CrowdCutName;
using walkers::CrowdCutOn;
using walkers::CrowdEndsUnder;
using walkers::CrowdSite;
using walkers::CrowdSiteOperand;
using walkers::CrowdSiteRead;
using walkers::kCrowdCuts;
using walkers::kCrowdSiteCount;
using walkers::kCrowdSwitches;
using walkers::kCrowdSites;
using walkers::kSceneIsComplex;
using walkers::ReadCrowdSite;
using walkers::CrowdSettings;
using walkers::CrowdState;
using walkers::StepCrowd;

void TestDefaults() {
	std::printf("Defaults\n");
	CrowdSettings s;
	Check(!s.enabled, "ComplexScene=0 by default: no measured gain worth what it costs to look at");
	Check(s.from == 40, "ComplexFrom=40 by default");
	Check(!s.noAvoidance, "Avoidance=0 by default: the avoid boxes stay");
	bool all = true;
	for (UInt32 c = 0; c < kCrowdSwitches; ++c) {
		all = all && CrowdCutOn(s, static_cast<CrowdCut>(c));
	}
	Check(all, "with the scene called complex every cut with a switch is made by default");
	Check(!CrowdCutOn(s, CrowdCut::Physics) && !CrowdCutOn(s, CrowdCut::Bodies) && !CrowdCutOn(s, CrowdCut::Steps),
	      "the three without a switch are not");
	Check(CrowdEndsUnder(s) == 32, "it ends under 32, a fifth below 40");
	CrowdState st;
	Check(!StepCrowd(st, s, 500), "by default a crowd of 500 is not a complex scene");
}

void TestBeginsAndEnds() {
	std::printf("Begins at the count, ends a fifth under it\n");
	CrowdSettings s;
	s.enabled = true;
	CrowdState st;
	Check(!StepCrowd(st, s, 0), "no actors: not complex");
	Check(!StepCrowd(st, s, 39), "39 actors: not complex");
	Check(StepCrowd(st, s, 40), "40 actors: complex");
	Check(StepCrowd(st, s, 120), "120 actors: complex");
	Check(StepCrowd(st, s, 35), "35 actors after 40: still complex");
	Check(StepCrowd(st, s, 32), "32 actors: still complex");
	Check(!StepCrowd(st, s, 31), "31 actors: no longer complex");
	Check(!StepCrowd(st, s, 35), "35 actors after the end: not complex again before 40");
	Check(StepCrowd(st, s, 41), "41 actors: complex again");
}

void TestOff() {
	std::printf("Off\n");
	CrowdSettings s;
	s.enabled = false;
	CrowdState st;
	Check(!StepCrowd(st, s, 500), "ComplexScene=0: never complex");
	s.enabled = true;
	Check(StepCrowd(st, s, 500), "switched on with a crowd there: complex");
	s.enabled = false;
	Check(!StepCrowd(st, s, 500), "switched off in a crowd: no longer complex");
	Check(!st.complex, "and the state forgets it");
}

void TestSmallCounts() {
	std::printf("Small counts\n");
	CrowdSettings s;
	s.enabled = true;
	s.from = 1;
	CrowdState st;
	Check(CrowdEndsUnder(s) == 1, "ComplexFrom=1 ends under 1");
	Check(!StepCrowd(st, s, 0), "nobody: not complex");
	Check(StepCrowd(st, s, 1), "one actor: complex");
	Check(!StepCrowd(st, s, 0), "nobody again: no longer complex");
	s.from = 0;
	Check(!StepCrowd(st, s, 0), "ComplexFrom=0 is read as 1: nobody is not a crowd");
	Check(StepCrowd(st, s, 1), "ComplexFrom=0 is read as 1: one actor is");
	s.from = 4;
	Check(CrowdEndsUnder(s) == 4, "ComplexFrom=4 has no slack");
}

void TestCuts() {
	std::printf("The cuts' switches\n");
	CrowdSettings s;
	for (UInt32 c = 0; c < kCrowdSwitches; ++c) {
		s.cut[c] = true;
	}
	Check(kCrowdSwitches == 10 && kCrowdCuts == 13, "ten cuts have a switch, three have none");
	Check(CrowdCutOn(s, CrowdCut::Shadows) && CrowdCutOn(s, CrowdCut::FarActors), "a switch on: the cut is made");
	Check(!CrowdCutOn(s, CrowdCut::Physics), "the controllers' quick simulation is never made, with every switch on");
	Check(!CrowdCutOn(s, CrowdCut::Bodies), "the fallen's removal is never made, with every switch on");
	Check(!CrowdCutOn(s, CrowdCut::Steps), "the physics step fewer is never made, with every switch on");
	Check(!CrowdCutOn(s, CrowdCut::Count), "no cut past the last");
	Check(std::strcmp(CrowdCutName(CrowdCut::Ai), "Ai") == 0 && std::strcmp(CrowdCutName(CrowdCut::FarActors), "FarActors") == 0 &&
	          std::strcmp(CrowdCutName(CrowdCut::Physics), "Physics") == 0 && std::strcmp(CrowdCutName(CrowdCut::Sounds), "Sounds") == 0 && std::strcmp(CrowdCutName(CrowdCut::Bodies), "Bodies") == 0 && std::strcmp(CrowdCutName(CrowdCut::Steps), "Steps") == 0 && CrowdCutName(CrowdCut::Count)[0] == '\0',
	      "each cut has its INI name");
}

void TestSites() {
	std::printf("The places\n");
	Check(kCrowdSiteCount == 39, "39 places read the byte (the two debug texts left alone)");
	bool unique = true;
	bool inCode = true;
	UInt32 perCut[kCrowdCuts] = {};
	for (UInt32 i = 0; i < kCrowdSiteCount; ++i) {
		const CrowdSite& a = kCrowdSites[i];
		inCode = inCode && a.operand > 0x00401000 && a.operand < 0x00A00000 && a.beforeCount >= 1 && a.beforeCount <= 3;
		++perCut[static_cast<UInt32>(a.cut)];
		for (UInt32 j = i + 1; j < kCrowdSiteCount; ++j) {
			unique = unique && kCrowdSites[j].operand != a.operand;
		}
	}
	Check(unique, "no place twice");
	Check(inCode, "every place lies in the EXE's code, with one to three bytes before its address");
	bool all = true;
	for (UInt32 c = 0; c < kCrowdCuts; ++c) {
		all = all && perCut[c] > 0;
	}
	Check(all, "every cut has a place");
	Check(perCut[static_cast<UInt32>(CrowdCut::Bodies)] == 1, "the fallen's removal is one place");
	Check(perCut[static_cast<UInt32>(CrowdCut::Steps)] == 1, "the physics step count is one place");
	Check(perCut[static_cast<UInt32>(CrowdCut::Physics)] == 7, "seven places for the quick simulation");

	const UInt32 never = 0x12345678;
	CrowdSettings s;
	const CrowdSite& ai = kCrowdSites[0];
	const CrowdSite& bodies = kCrowdSites[kCrowdSiteCount - 2];
	const CrowdSite& steps = kCrowdSites[kCrowdSiteCount - 1];
	Check(ai.cut == CrowdCut::Ai && bodies.cut == CrowdCut::Bodies && steps.cut == CrowdCut::Steps,
	      "the first place is an Ai one, the last two the fallen's and the steps'");
	Check(CrowdSiteOperand(steps, s, never) == never, "the physics step count reads the never-set byte");
	Check(CrowdSiteOperand(ai, s, never) == kSceneIsComplex, "a cut that is made: its place reads the game's byte");
	Check(CrowdSiteOperand(bodies, s, never) == never, "the fallen's removal reads the never-set byte");
	s.cut[0] = false;
	Check(CrowdSiteOperand(ai, s, never) == never, "a cut switched off: its place reads the never-set byte");

	const UInt8 cmpBl[2] = {0x38, 0x1D};
	const UInt8 other[2] = {0x38, 0x1E};
	Check(ReadCrowdSite(ai, cmpBl, kSceneIsComplex, kSceneIsComplex, never) == CrowdSiteRead::AsWanted,
	      "the game's own bytes where the game's byte is wanted: nothing to write");
	Check(ReadCrowdSite(ai, cmpBl, kSceneIsComplex, never, never) == CrowdSiteRead::ToWrite,
	      "the game's own bytes where the never-set byte is wanted: to write");
	Check(ReadCrowdSite(ai, cmpBl, never, kSceneIsComplex, never) == CrowdSiteRead::ToWrite,
	      "the plugin's earlier write where the game's byte is wanted again: to write");
	Check(ReadCrowdSite(ai, cmpBl, never, never, never) == CrowdSiteRead::AsWanted,
	      "the plugin's earlier write still wanted: nothing to write");
	Check(ReadCrowdSite(ai, cmpBl, 0x00B333B9, never, never) == CrowdSiteRead::Foreign,
	      "another address there: foreign, not written");
	Check(ReadCrowdSite(ai, other, kSceneIsComplex, never, never) == CrowdSiteRead::Foreign,
	      "another instruction before the address: foreign");
	Check(ReadCrowdSite(ai, nullptr, kSceneIsComplex, never, never) == CrowdSiteRead::Foreign, "no bytes read: foreign");
	const UInt8 movAl[1] = {0xA0};
	Check(ReadCrowdSite(bodies, movAl, kSceneIsComplex, never, never) == CrowdSiteRead::ToWrite,
	      "the fallen's removal as the game has it: to write");
}

}  // namespace

int main() {
	TestCuts();
	TestSites();
	TestDefaults();
	TestBeginsAndEnds();
	TestOff();
	TestSmallCounts();
	std::printf("%s\n", g_failures == 0 ? "ALL OK" : "FAILURES");
	return g_failures == 0 ? 0 : 1;
}
