// Every flow of the cap on walkers around the player (CapLogic.h): the
// surplus above MostAtOnce and none without a limit, the farthest free ones
// picked, the list remembering and forgetting, who comes back first, when
// the cap is full for the rise, and the co-save's record.

#include "CapLogic.h"

#include <cmath>
#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	std::printf("  %s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition) {
		++g_failures;
	}
}

using walkers::CapFull;
using walkers::CapOne;
using walkers::CapSettings;
using walkers::CapState;
using walkers::CapSurplus;
using walkers::kCapHeldMost;

void TestSurplus() {
	std::printf("How many are too many\n");
	CapSettings c;
	Check(c.most == 100, "100 by default");
	Check(CapSurplus(c, 99) == 0 && CapSurplus(c, 100) == 0, "at the cap and under it: none");
	Check(CapSurplus(c, 101) == 1 && CapSurplus(c, 200) == 100, "above it: the ones above");
	c.most = 0;
	Check(CapSurplus(c, 1000) == 0, "0 is no limit");
	Check(!CapFull(c, 1000, true), "and never full");
	c.most = 10;
	Check(!CapFull(c, 9, false) && CapFull(c, 10, false), "full at the cap");
	Check(CapFull(c, 9, true), "one brought back and not yet seen counts");
}

void TestPick() {
	std::printf("Who is taken out\n");
	CapOne ones[6];
	const float distances[6] = {100.0f, 900.0f, 500.0f, 1200.0f, -1.0f, 700.0f};
	for (unsigned i = 0; i < 6; ++i) {
		ones[i].refId = 0xFF000000u + i;
		ones[i].distance = distances[i];
		ones[i].free = true;
	}
	ones[3].free = false;  // the farthest is an owner's
	unsigned out[4] = {};
	Check(walkers::PickToHold(ones, 6, 2, out) == 2 && out[0] == 1 && out[1] == 5,
	      "the two farthest free ones, the farthest first - an owner's left");
	Check(walkers::PickToHold(ones, 6, 4, out) == 4 && out[2] == 2 && out[3] == 0,
	      "four wanted: the four comparable free ones, the nearest last");
	unsigned all[6] = {};
	Check(walkers::PickToHold(ones, 6, 6, all) == 4, "six wanted: one not comparable and the owner's are never picked");
	Check(walkers::PickToHold(ones, 6, 0, out) == 0 && walkers::PickToHold(ones, 0, 3, out) == 0,
	      "none wanted or nobody there: none");
}

void TestList() {
	std::printf("The remembered ones\n");
	CapState s;
	Check(walkers::NoteHeld(s, 0xFF000001) == 0 && walkers::NoteHeld(s, 0xFF000002) == 0 && s.count == 2,
	      "two remembered");
	Check(walkers::NoteHeld(s, 0xFF000001) == 0 && walkers::NoteHeld(s, 0) == 0 && s.count == 2,
	      "the same one again and no ID: not twice, not at all");
	Check(walkers::FindHeld(s, 0xFF000002) == 1 && walkers::FindHeld(s, 0xFF000003) < 0, "found by its ID");
	Check(walkers::DropHeld(s, 0xFF000001) && s.count == 1 && s.held[0] == 0xFF000002, "one dropped, the order kept");
	Check(!walkers::DropHeld(s, 0xFF000001), "not there: nothing dropped");
	CapState full;
	for (unsigned i = 0; i < kCapHeldMost; ++i) {
		walkers::NoteHeld(full, 0xFF001000u + i);
	}
	Check(full.count == kCapHeldMost && walkers::NoteHeld(full, 0xFF00F000) == 0xFF001000 &&
	          full.count == kCapHeldMost && full.held[0] == 0xFF001001 && full.held[kCapHeldMost - 1] == 0xFF00F000,
	      "a full list forgets its oldest for the new one");
}

void TestBack() {
	std::printf("Who comes back\n");
	CapOne ones[3];
	ones[0].distance = 300.0f;
	ones[1].distance = 800.0f;
	ones[2].distance = 500.0f;
	Check(walkers::PickBack(ones, 3) == 1, "the farthest");
	ones[2].distance = -1.0f;
	Check(walkers::PickBack(ones, 3) == 2, "one in another space before all");
	Check(walkers::PickBack(ones, 0) == -1, "nobody remembered: none");
	Check(walkers::PickBack(ones, 1) == 0, "one alone");
}

void TestSight() {
	std::printf("Out of the player's sight first\n");
	Check(walkers::CapSeen(0.0f) && walkers::CapSeen(80.0f) && !walkers::CapSeen(81.0f) && !walkers::CapSeen(180.0f),
	      "in sight within 80 degrees of the view's forward");
	Check(walkers::CapSeen(-1.0f), "and whenever it cannot be told");
	using walkers::OffViewDegrees;
	Check(std::fabs(OffViewDegrees(0.0f, 1.0f, 0.0f, 500.0f)) < 0.1f, "straight ahead: 0");
	Check(std::fabs(OffViewDegrees(0.0f, 1.0f, 0.0f, -500.0f) - 180.0f) < 0.1f, "straight behind: 180");
	Check(std::fabs(OffViewDegrees(0.0f, 1.0f, 300.0f, 0.0f) - 90.0f) < 0.1f &&
	          std::fabs(OffViewDegrees(0.0f, 1.0f, -300.0f, 0.0f) - 90.0f) < 0.1f,
	      "to either side: 90");
	Check(std::fabs(OffViewDegrees(0.6f, 0.6f, 100.0f, 100.0f)) < 0.1f, "the forward's length does not matter");
	Check(OffViewDegrees(0.0f, 0.0f, 0.0f, 500.0f) == -1.0f && OffViewDegrees(0.0f, 1.0f, 0.2f, 0.2f) == -1.0f,
	      "the view straight down, or the place on his spot: not told");
	CapOne ones[5];
	const float distances[5] = {900.0f, 300.0f, 700.0f, 200.0f, 500.0f};
	for (unsigned i = 0; i < 5; ++i) {
		ones[i].distance = distances[i];
		ones[i].free = true;
	}
	Check(ones[0].seen, "in sight unless told otherwise");
	ones[1].seen = false;
	ones[3].seen = false;
	unsigned out[5] = {};
	Check(walkers::PickToHold(ones, 5, 3, out) == 3 && out[0] == 1 && out[1] == 3 && out[2] == 0,
	      "taken out: the ones out of sight first, the farther of them first, then the farthest in sight");
	ones[1].free = false;
	Check(walkers::PickToHold(ones, 5, 1, out) == 1 && out[0] == 3, "an owner's out of sight is left all the same");
	Check(walkers::PickBack(ones, 5, false) == 1, "brought back: the farthest out of sight");
	ones[1].seen = true;
	ones[3].seen = true;
	Check(walkers::PickBack(ones, 5, false) == -1, "all in sight: nobody yet");
	Check(walkers::PickBack(ones, 5, true) == 0, "after the wait: the farthest, in sight");
	ones[4].distance = -1.0f;
	Check(walkers::PickBack(ones, 5, false) == 4, "one in another space is out of sight");
}

bool ResolveAllButOne(UInt32 saved, UInt32& loaded) {
	loaded = saved + 0x01000000;  // the load order moved
	return saved != 0x0A000002;
}

void TestImage() {
	std::printf("The co-save's record\n");
	CapState s;
	walkers::NoteHeld(s, 0x0A000001);
	walkers::NoteHeld(s, 0x0A000002);
	walkers::NoteHeld(s, 0xFF123456);
	UInt8 image[64] = {};
	const UInt32 length = walkers::CapImage(s, image, sizeof(image));
	Check(length == 12 && image[8] == 0x56 && image[11] == 0xFF, "four bytes each, the low byte first");
	Check(walkers::CapImage(s, image, 9) == 8, "no more than fit");
	CapState read;
	read.awaited = 5;
	Check(walkers::ReadCapImage(read, image, length, &ResolveAllButOne) == 2 && read.held[0] == 0x0B000001 &&
	          read.held[1] == 0x00123456 && read.awaited == 0,
	      "read with each ID resolved, one that does not resolve left out, the state fresh");
	Check(walkers::ReadCapImage(read, image, 0, &ResolveAllButOne) == 0 && read.count == 0, "an empty record: nobody");
	Check(walkers::kCapRecordType == 0x57434150 && walkers::kCapImageMost == 4 * kCapHeldMost, "the record 'WCAP'");
}

}  // namespace

int main() {
	TestSurplus();
	TestPick();
	TestList();
	TestBack();
	TestSight();
	TestImage();
	std::printf("%s\n", g_failures == 0 ? "all ok" : "FAILED");
	return g_failures == 0 ? 0 : 1;
}
