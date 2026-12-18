// Every flow of the ended walkers' bodies taken out of the world
// (CorpseLogic.h).

#include "CorpseLogic.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	std::printf("  %s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition) {
		++g_failures;
	}
}

using namespace walkers;

CorpseFacts Ended(float distance) {
	CorpseFacts f;
	f.dead = true;
	f.made = true;
	f.distance = distance;
	return f;
}

void TestGoes() {
	std::printf("Which bodies go\n");
	CorpseSettings s;
	Check(CorpseGoes(s, Ended(4000.0f)) && CorpseGoes(s, Ended(9000.0f)), "ended, 4000 units off or more: goes");
	Check(!CorpseGoes(s, Ended(3999.0f)), "nearer: stays (in sight)");
	CorpseFacts loot = Ended(5000.0f);
	loot.carriesLoot = true;
	Check(!CorpseGoes(s, loot), "carrying the fallen's things, 5000 off: stays");
	loot.distance = 8000.0f;
	Check(CorpseGoes(s, loot), "carrying them, 8000 off: goes");
	CorpseFacts waiting = Ended(9000.0f);
	waiting.waiting = true;
	Check(!CorpseGoes(s, waiting), "one that gets up again: stays");
	CorpseFacts placed = Ended(9000.0f);
	placed.made = false;
	Check(!CorpseGoes(s, placed), "a placed spawn or a pool's walker (not made in the game): left to the cell reset or its pool");
	Check(MadeInGame(0xFF0110AB) && !MadeInGame(0x0001A2B3) && !MadeInGame(0x37000953),
	      "made in the game: an FF reference; Oblivion.esm's and the ESP's are not");
	CorpseFacts alive = Ended(9000.0f);
	alive.dead = false;
	Check(!CorpseGoes(s, alive), "alive: stays");
	CorpseFacts gone = Ended(9000.0f);
	gone.disabled = true;
	Check(!CorpseGoes(s, gone), "disabled already: nothing");
	Check(!CorpseGoes(s, Ended(-1.0f)), "distance not known (another worldspace): stays");
	s.enabled = false;
	Check(!CorpseGoes(s, Ended(9000.0f)), "Enabled=0: none goes");
}

void TestLies() {
	std::printf("Which bodies are counted\n");
	Check(CorpseLies(Ended(10.0f)), "ended in the world: counted");
	CorpseFacts waiting = Ended(10.0f);
	waiting.waiting = true;
	CorpseFacts gone = Ended(10.0f);
	gone.disabled = true;
	CorpseFacts alive = Ended(10.0f);
	alive.dead = false;
	Check(!CorpseLies(waiting) && !CorpseLies(gone) && !CorpseLies(alive), "getting up, gone, alive: not counted");
}

void TestOver() {
	std::printf("The bodies above MostLying\n");
	CorpseSettings s;
	Check(s.mostLying == 0, "no limit by default");
	s.mostLying = 3;
	CorpseFacts f[8];
	const float d[8] = {100.0f, 900.0f, 500.0f, 1200.0f, 300.0f, 700.0f, 50.0f, -1.0f};
	for (int i = 0; i < 8; ++i) {
		f[i] = Ended(d[i]);
		f[i].lyingSeconds = 20.0f;
	}
	f[3].carriesLoot = true;  // the farthest carries someone's things
	UInt32 out[8] = {};
	// seven lie in the player's space (one's distance is not known), three may stay
	Check(PickCorpsesOver(s, f, 8, out, 8) == 4 && out[0] == 1 && out[1] == 5 && out[2] == 2 && out[3] == 4,
	      "four too many, all lying as long: the four farthest go, the one with things stays and counts");
	f[6].lyingSeconds = 90.0f;
	Check(PickCorpsesOver(s, f, 8, out, 8) == 4 && out[0] == 6 && out[1] == 1,
	      "the one lying longest goes first, however near");
	f[6].lyingSeconds = 20.0f;
	Check(PickCorpsesOver(s, f, 8, out, 2) == 2, "no more than there is room for");
	f[1].made = false;
	Check(PickCorpsesOver(s, f, 8, out, 8) == 4 && out[0] == 5 && out[3] == 0,
	      "a pool's or a placed one stays and counts: the next go");
	f[5].lyingSeconds = kCorpseSettledSeconds - 1.0f;
	Check(PickCorpsesOver(s, f, 8, out, 8) == 4 && out[0] == 2 && out[3] == 6,
	      "one just fallen counts and stays - it may yet be put on the list to get up");
	f[5].waiting = true;
	Check(PickCorpsesOver(s, f, 8, out, 8) == 3, "one that gets up again does not count: three too many");
	s.mostLying = 7;
	Check(PickCorpsesOver(s, f, 8, out, 8) == 0, "not above it: none");
	s.mostLying = 0;
	Check(PickCorpsesOver(s, f, 8, out, 8) == 0, "0 is no limit");
	s.mostLying = 1;
	CorpseFacts many[20];
	for (int i = 0; i < 20; ++i) {
		many[i] = Ended(100.0f + i);
		many[i].lyingSeconds = 30.0f;
	}
	UInt32 big[20] = {};
	Check(PickCorpsesOver(s, many, 20, big, 20) == kCorpsesALook && big[0] == 19, "five a look at most");
	s.enabled = false;
	Check(PickCorpsesOver(s, many, 20, big, 20) == 0, "Enabled=0: none");
}

void TestAges() {
	std::printf("How long a body lies\n");
	LyingAges a;
	LyingAges b;
	Check(NoteLying(b, a, 0xFF000001, 1.0f) == 0.0f && b.count == 1, "first seen: 0");
	a.count = 0;
	Check(NoteLying(a, b, 0xFF000001, 1.0f) == 1.0f && NoteLying(a, b, 0xFF000002, 1.0f) == 0.0f && a.count == 2,
	      "seen again a look later: a second; a new one beside it 0");
	b.count = 0;
	Check(NoteLying(b, a, 0xFF000002, 1.0f) == 1.0f && b.count == 1, "one not lying any more is not carried on");
	a.count = 0;
	Check(NoteLying(a, b, 0xFF000001, 1.0f) == 0.0f, "and starts at 0 when it lies again");
	LyingAges full;
	full.count = kLyingAgesMost;
	Check(NoteLying(full, b, 0xFF000002, 1.0f) == 0.0f && full.count == kLyingAgesMost, "a full table notes no more");
}

}  // namespace

int main() {
	TestGoes();
	TestLies();
	TestOver();
	TestAges();
	std::printf(g_failures == 0 ? "All passed\n" : "%d FAILED\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
