// Arm IK and the gun's move (M8, [Weapon] ArmIK) -- game side.
//
// The first-person parts (the arms and the gun) are moved into the aiming hand by baking the move D into their bone
// matrices just before their pose is copied for the renderer (inside USkeletalMeshComponent::UpdateTransform, with
// LocalToWorld final): the arms and the gun then use the same D in the same frame (no jitter against each other), and
// the renderer draws them where they are (viewmodel.cpp skips them). The arms rig is hand-driven (ENGINE-NOTES 5x):
// here the hands stay on the gun, the body and clavicles go back under the player's head-anchored shoulders, and each
// arm is a two-bone solve (the upper arm and forearm without the wrist's twist; the forearm roll bones take part of
// it). Off the foregrip the support hand follows the other controller, as the mirror of the gun hand's grip. The
// game's own pose is put back right after the copy.
#pragma once
#include <cstdint>

namespace mohavr {
struct Config;
}

namespace mohavr::armsik {

bool Install(const Config& cfg);

// Render thread: whether this first-person part's bone matrices already carry the move (drawn as is).
bool IsBaked(std::uintptr_t component);
// D124: the mirror a baked part is drawn through in left-hand mode (as baked: latched at the player view), and for the
// arms which solve it was (the trace). False: no record -- the view's own mirror, as before.
// The record is the one baked with the proxy's own LocalToWorld (the latch's, or the one before's when the render thread
// is a frame behind), else the latest.
bool BakedMirror(std::uintptr_t component, const float (&proxyL2W)[16], bool& mirrored, float (&m)[16], unsigned& serial);
bool MirrorBare();               // the view's own mirror for every part, as before D124 ([Weapon] LeftHandMirrorBaked=0)
void SetMirrorTest(int test);    // tests, "mohavr turn mirror bare|comp|ini": 1 bare, 2 the record, 0 the ini's
bool MirrorTested();
void NoteDrawnArms(unsigned serial, bool mirrored, const float (&m)[16]);  // (render thread: what the arms were drawn through)
// The trace in left-hand mode: the elbows and wrists of the solve the render thread last drew, through the mirror it used
// (in: the latest solve's, used if that solve is gone), and which solve. False: not mirrored -- the latest as they are.
bool TraceDrawnMirrored(float (&elbows)[2][3], float (&wrists)[2][3], bool& paired, unsigned& serial);
unsigned LatchedArmsSerial();    // the arms' solve this Draw's view latched (the one this Draw's frame shows)
// Game thread: the move this part was last baked with (world, row-major: drawn = the game's pose x d), if within 250 ms.
bool BakedMove(std::uintptr_t component, float (&d)[16]);
// Game thread (round 31): the free support hand's frame in its controller's frame (world axes; the mirror world's when
// mirrored), as the last arms bake placed it -- the drawn hand = this x the controller frame.
bool FreeHandRel(float (&rel)[16]);
// Game thread, at the player's view (D111): the arms' Camera bone as the view takes it, for the stance change's lock.
void NoteView();
// D121: the mod turned the soldier by `rad` (Unreal yaw sense) and the views have that turn from now on: the arms' torso,
// turned from his heading, is taken back by as much (it stays where it was in the world). Game thread.
void SoldierTurned(float rad);
// Tests (Debug.GameCommands): "mohavr arm trace" logs each arm solve (the torso's turn, the elbows) for 3 s.
bool TestCommand(const wchar_t* line);
// While that trace runs: the elbows (world) as the last solve left them.
bool TraceDrawn(float (&elbows)[2][3]);
bool TraceWrists(float (&wrists)[2][3], bool& twoHanded);
void TraceGun(float (&gunInHand)[6], float (&handInCtrl)[6], float& weight);

}  // namespace mohavr::armsik
