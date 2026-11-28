// Head tracking and headset projection (M3) -- game side.
//
// Two kinds of MidHook in ULocalPlayer::CalcSceneView (ENGINE-NOTES 5g), both on the game thread:
//   * view merge (0x10C19B3C): ViewRotation := game yaw o head orientation (the game's own pitch
//     and roll are dropped); ViewLocation += yaw-rotated head position;
//   * after FPerspectiveMatrix (0x10C19EAB / 0x10C19DAF): the projection becomes the headset's
//     asymmetric FOV (mono: union of both eyes, widened to the viewport aspect).
// Head pose and eye FOVs come from MOHAVR-host.exe via the shared block (bridge).
// The pose/FOV each frame was rendered with is handed back to the host with that frame.
#pragma once
#include "../common/shared_frame.hpp"

namespace mohavr {
struct Config;
}

namespace mohavr::view {

// Verifies every hook site's bytes and installs the MidHooks. Call once, outside DllMain's
// loader lock is not required (no LoadLibrary) -- but the shared block must exist before the
// hooks do anything useful; until then they pass the game's values through untouched.
bool Install(const Config& cfg);

// Called by the bridge on the render thread when publishing a frame: the render pose/FOV of the
// frame being presented. Returns false (meta.hasView = 0) if head tracking wasn't applied.
// `info` (diagnostics): when that frame's view was computed (QPC), its serial (one per committed frame) and whether
// its Draw was paced (frame pacing, hdr->pace).
struct PresentedFrameInfo {
    std::int64_t  qpc;
    std::uint32_t serial;
    bool          paced;
};
// `scope` (optional, v24): where the eyes and the scope view are in that frame, and the scope view's camera.
// `hud` (optional, v28): the hand poses that frame's arms were drawn with go into hand[] (flags bits 3-4 set); the rest of it
// is the caller's (hudtex).
bool MetaForPresentedFrame(shared::SlotMeta& meta, PresentedFrameInfo* info = nullptr, shared::SlotScope* scope = nullptr,
                           shared::SlotHud* hud = nullptr);
// Scopes (SCOPE-DESIGN): the scope column's x in the backbuffer (px; -1 none) -- only the scope view starts there (the
// render thread's per-view hooks tell it by its x).
int ScopeColumnX();
// Debug.MuzzleFreeze: the left eye's last view location, rotation (Unreal units) and FOV tangents L R U D.
bool LastEye0(float (&loc)[3], int (&rot)[3], float (&fov)[4]);

// M7: a tracked pose (head or controller, OpenXR LOCAL) as a ray in the world, mapped exactly like the
// eyes of the player's last head-tracked view: `pos` and unit `fwd` in Unreal units/axes. `unitsPerMeter`
// = the scale in use. Game thread; false before the first such view.
bool PoseToWorld(const shared::Pose& p, float (&pos)[3], float (&fwd)[3], float& unitsPerMeter);
// The same with the pose's full frame: axes[0] forward, [1] right, [2] up (Unreal axes, unit length).
bool PoseFrameToWorld(const shared::Pose& p, float (&pos)[3], float (&axes)[3][3], float& unitsPerMeter);
// The tracked head of that view in the world (Unreal units), the game's yaw (radians) and the scale in use.
bool HeadInWorld(float (&pos)[3], float& yaw, float& unitsPerMeter);
// D117: that view is the one being drawn now -- the player's own, head-tracked (not a cutscene's camera, not the cinema
// screen): the head is where the player looks from.
bool HeadViewNow();
// D93: the head's forward in the world (Unreal axes), from the same mapping.
bool HeadForwardInWorld(float (&fwd)[3]);
// A LOCAL-space vector (metres, OpenXR axes) as a world vector in Unreal units, turned like that view.
bool VectorToWorld(const float (&xr)[3], float (&ue)[3]);
// M8: the game's own camera of that view (before the head): location and pitch/yaw in radians.
bool GameCamera(float (&loc)[3], float& pitch, float& yaw);
// D109: the camera the game's first-person gun and arms are posed against this frame -- GameCamera's before the eye's own
// corrections (the physical crouch's compensation, MinEyeHeight). The viewmodel's move is built on it.
bool MeshCamera(float (&loc)[3], float& pitch, float& yaw);
// D112: the last view held the eye at the real head's height against the game camera's own movement (the physical
// crouch's compensation): the hands' targets then don't go with the camera.
bool EyeHeld();
// D115: Camera.MinEyeHeight at the last view: the camera's z it saw and the lowest z the eye's base may take (the eye's
// base was the higher of the two). False when the floor didn't apply.
bool EyeFloor(float& camZ, float& floorZ);
// Camera.SteadyLanding: the parachute landing's view is held now (the hands' per-view work waits).
bool LandingHeld();

}  // namespace mohavr::view
