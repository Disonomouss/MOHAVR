// The first-person arms and gun (M8, [Weapon] ViewModel) -- game side.
//
// MOHA draws the arms and gun with their own FOV: the skeletal-mesh proxy bakes a flat-screen projection into
// their transform for every view (ENGINE-NOTES 5t). In stereo that projection is applied per eye with a symmetric
// frustum, so the gun is seen double. ViewModel=1 draws them where they really are (true 3D); ViewModel=2 also
// moves them from the game camera's frame onto the aiming controller's: LocalToWorld * D, D = inverse(camera) *
// hand. Only the drawing changes -- the game's arms, camera bone and weapon stay where the game put them.
#pragma once
#include <cstdint>

#include "../common/shared_frame.hpp"

namespace mohavr {
struct Config;
}

namespace mohavr::viewmodel {

// Hooks the proxy's per-view transform (Weapon.ViewModel > 0). Called by view::Install.
bool Install(const Config& cfg);

// Per frame, from the player's own head-tracked view (game thread), BEFORE the aim (aim uses GunRay).
// Also names the weapon in the player's hands for the host's Gun fit page (hdr->weaponKey) and applies the
// host's fit for it.
void OnPlayerView();

// No gun in the hand, but first-person parts to draw (the parachute's harness and arms; the landing's body): draw them in
// true 3D -- LocalToWorld * d (world, row-major), not the game's per-eye flat-screen transform (seen double in stereo)
// -- with no hands (the arm IK and the reload stand down). d = identity: where the game puts them. Game thread, per
// player view; lapses after 250 ms like the hands' move.
void DrawWithoutHands(const float (&d)[16]);

// A first-person part that isn't a weapon's is drawn (the parachute's harness) and no weapon's is: no gun in the hand.
bool NoGunDrawn();
// Tests (Debug.GameCommands): "mohavr gun where" logs the drawn gun's origin against its frame at the controller.
bool TestCommand(const wchar_t* line);

// ViewModel=2: this frame's aim line along the gun in the hand (world: start, unit direction; the scale in use).
// False when the gun isn't in the hand.
bool GunRay(float (&pos)[3], float (&dir)[3], float& unitsPerMeter);

// Arm IK: the move the first-person parts are drawn with (world, row-major FMatrix: LocalToWorld' = LocalToWorld *
// d) and its inverse; false when they're drawn where the game put them (or the game's own way).
bool CurrentMove(float (&d)[16], float (&dInv)[16]);
// Arm IK: the gun hand's controller frame (the gun's axes, its origin at the controller) and the other controller's
// frame (world; rows forward, right, up, origin), and whether the other hand is on the foregrip. False when the gun
// isn't drawn in the hand.
// Weapon.LeftHandMirror with the gun in the left hand: CurrentMove and HandFrames are in a mirror world (reflected
// across the body's centre plane), where the gun is in the rig's right hand; the parts are drawn back through the mirror.
bool HandFrames(float (&gun)[16], float (&off)[16], bool& offValid, bool& twoHanded);
// The reflection the first-person parts are drawn through right now (world, row-major: drawn = baked x r), when they
// are (Weapon.LeftHandMirror, the gun in the left hand).
bool DrawMirror(float (&r)[16]);

// D21 manual reload: the host's reload inputs of the same player view as HandFrames (read with the hands in one pass),
// the held magazine's grab-point frame in the world (rows forward, right, up, origin; in the mirror world when mirrored,
// like the off frame; valid while the host has it in the off hand), and the world scale then.
struct ReloadFrame {
    shared::ReloadView view;
    float              magFrame[16];
    bool               magValid;
    bool               mirrored;
    float              upm;
};
bool ReloadInputs(ReloadFrame& out);

// How the player's body (the pawn: location and yaw) moved since the player view CurrentMove and HandFrames come from
// (world, row-major: a point carried by the body then -> now = p * w). The next tick's bake is one move behind the eyes
// without it (Weapon.CatchUp). False when unknown (no view, another pawn, a jump of over 1 m).
// D114: the inverse of the camera the current move is built on (world -> that camera's frame), with CurrentMove's validity.
bool ViewCamera(float (&camInv)[16]);
// D112: the move is the pawn's FEET's (a stance change's cylinder resize moves its centre 47 units with the body going
// nowhere); `centre` = the centre's instead, which the first-person meshes follow on that tick.
bool BodyMoveSinceView(float (&w)[16], bool centre = false);
// D99: a room-scale step moves the pawn by `d` (world units) -- told BEFORE the move (the game re-poses the parts inside
// it). Not a walk: the hands stay where they are in the world, so the catch-up mustn't carry the parts with it, and until
// the next player view the parts' bakes take the step back off their components' frames (each step, the arms flicked
// 8 cm off the hands and back). A refused step is told back (-d).
void RoomStep(const float (&d)[3]);
// The room-scale steps since the player view the parts' placement comes from (world units); false if none.
bool RoomSince(float (&d)[3]);
// D121: the soldier turned by the mod -- `yaw` radians about the vertical through `pivot` (the pawn's location: the game
// camera sits on that axis, measured 0.2 cm off) -- after the frame is drawn, as a room-scale step is (D99). Not a turn of the
// player's: the hands stay where they are in the world. Told after the step of the same Draw.
void RoomTurn(const float (&pivot)[3], float yaw);
// Those turns since the player view the parts' placement comes from (a world transform, row vectors); false if none.
bool RoomTurnSince(float (&m)[16]);

}  // namespace mohavr::viewmodel
