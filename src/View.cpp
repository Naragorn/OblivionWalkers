#include "View.h"

#include <cmath>

#include "Engine.h"

namespace walkers {

using namespace engine;

namespace {

// The world's camera: the scene graph's pointer 0x00B333CC, its NiCamera at
// +0xDC (OBVR's GameCamera.h, confirmed there against the frustum), the
// node's world rotation at +0x64 (NiAVObject, Pose.cpp reads the same),
// three rows of three; a Gamebryo camera looks along its own x, so the
// forward is the matrix's first column (run 2026-12-18, cap-sight: forward
// 17 degrees with the body's heading 17, -163 with the head turned back).
// In VR it is the eye OBVR set last.
constexpr UInt32 kWorldSceneGraph = 0x00B333CC;
constexpr UInt32 kSceneGraphCamera = 0xDC;
constexpr UInt32 kNodeWorldRotation = 0x64;
constexpr UInt32 kRefRotZ = 0x28;  // TESObjectREFR's heading, radians (0 looks along +y, clockwise)

}  // namespace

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
	const float heading = FloatAt(player + kRefRotZ);
	fx = std::sin(heading);
	fy = std::cos(heading);
	fromCamera = false;
	return true;
}

}  // namespace walkers
