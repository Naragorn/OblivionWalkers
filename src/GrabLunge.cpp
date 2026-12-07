#include "GrabLunge.h"

#include "Engine.h"
#include "GripIkLogic.h"

#include <cmath>

namespace walkers {
namespace {

using namespace engine;

constexpr UInt32 kRefPositionOffset = 0x2C;  // TESObjectREFR posX, posY, posZ

struct HolderLunge {
	UInt32 refId = 0;
	Lunge lunge;
	float pointX = 0.0f;
	float pointY = 0.0f;
	float z = 0.0f;
};
HolderLunge g_lunges[kGripMost];

}  // namespace

bool BeginHolderLunge(UInt32 walker, float pointX, float pointY, float by, float seconds, float z) {
	if (!LooksLikeObject(walker)) {
		return false;
	}
	const float fromX = FloatAt(walker + kRefPositionOffset);
	const float fromY = FloatAt(walker + kRefPositionOffset + 4);
	float toX = 0.0f;
	float toY = 0.0f;
	if (!LungeSpot(fromX, fromY, pointX, pointY, by, toX, toY)) {
		return false;
	}
	const UInt32 refId = FormIdOf(walker);
	HolderLunge* slot = nullptr;
	for (HolderLunge& l : g_lunges) {
		if (l.refId == refId) {
			slot = &l;
			break;
		}
		if (slot == nullptr && l.refId == 0) {
			slot = &l;
		}
	}
	if (slot == nullptr) {
		return false;
	}
	*slot = HolderLunge{};
	slot->refId = refId;
	slot->pointX = pointX;
	slot->pointY = pointY;
	slot->z = z;
	BeginLunge(slot->lunge, fromX, fromY, toX, toY, seconds);
	return true;
}

void StepHolderLunges(float dt, bool (*holds)(UInt32 refId)) {
	for (HolderLunge& l : g_lunges) {
		if (l.refId == 0) {
			continue;
		}
		float x = 0.0f;
		float y = 0.0f;
		const UInt32 walker = LookupForm(l.refId);
		if (!holds(l.refId) || !LooksLikeObject(walker) || !StepLunge(l.lunge, dt, x, y)) {
			l = HolderLunge{};
			continue;
		}
		// The engine's SetPos and SetAngle done directly (Engine.h), as the
		// forearm lunges do it.
		DirectSetPos(walker, x, y, l.z);
		DirectSetAngleZ(walker, std::atan2(l.pointX - x, l.pointY - y));
		if (!l.lunge.active) {
			l = HolderLunge{};
		}
	}
}

bool HolderLunging(UInt32 refId) {
	for (const HolderLunge& l : g_lunges) {
		if (l.refId == refId && refId != 0) {
			return true;
		}
	}
	return false;
}

void ResetHolderLunges() {
	for (HolderLunge& l : g_lunges) {
		l = HolderLunge{};
	}
}

}  // namespace walkers
