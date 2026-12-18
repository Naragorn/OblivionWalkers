#pragma once

// The most walkers around the player at once, in the game (CapLogic.h;
// docs/walkers-spec.md, Performance).

#include "CapLogic.h"
#include "Horde.h"
#include "Rise.h"

namespace walkers {

struct CapServices {
	ConsoleFn console;
	DeadFn dead;
	// The walkers on the high process list, IDs and actors (Rise.cpp).
	UInt32 (*collectHigh)(UInt32* ids, UInt32* actors, UInt32 most);
	bool (*isWalker)(UInt32 ref);
	// A walker that is left where it is: an owner's, one getting up, one
	// holding somebody.
	bool (*busy)(UInt32 refId, UInt32 actor);
	LogFn log;
};

// Once a session: the live settings (LINK writes into them).
void ConfigureCap(const CapSettings* settings, const CapServices& services);

// Every frame; the look is every tenth of a second.
void StepCapInGame(float dt);

// No room for one more walker around the player: nobody rises now.
bool CapFullNow();

// The co-save record (CapLogic.h kCapRecordType).
UInt32 CapImageNow(UInt8* out, UInt32 capacity);
void ReadCapImageNow(const UInt8* in, UInt32 length, bool (*resolve)(UInt32, UInt32&));

// A load or a new game: nobody remembered.
void ResetCap();

}  // namespace walkers
