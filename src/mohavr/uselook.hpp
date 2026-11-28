// D117: the use prompt's "look at it" test takes the head's direction ([Controls] UseDirection=head).
//
// A context-sensitive action (MOHACSA: a demolition charge's spot, a level's "use" trigger) with bLookAt shows its prompt,
// and takes the use button, only while the game's camera looks within fLookAtThreshold (0.7: 45 deg) of it
// (MOHAPlayerController.UpdateCSAList, each PlayerTick: GetPlayerViewPoint). In VR that camera is the soldier's heading:
// a player who turns round for real faces the thing and gets no prompt until the stick turns the soldier too. Here, per
// Draw: for each such action the player is at, the head's answer; where the game's own differs, the action's threshold is
// set so that the script's test gives the head's (-2 passes, +2 fails), and put back when the two agree again, the
// player leaves it, or the view is no longer the head's. Nothing else of the game is touched.
//
// D119: the plant's turn kept out of the view ([Comfort] PlantTurn=0). A plant begins by turning the soldier to the
// charge's own yaw (the controller's rotation eased there in 0.3 s; measured 150 deg for a player who had turned round),
// and the view went with him. While the controller is in PlayerPlacingDemoCharge the view keeps the heading the plant
// began with (HeldYaw, read in the view hook); when the state ends the controller's yaw is put back to it.
#pragma once

namespace mohavr::uselook {

// plantTurn ([Comfort] PlantTurn, D119): 0 = while a charge is planted the view keeps the heading it had (the game turns
// the soldier to the charge in a third of a second, and the view went with him); his heading is put back as it ends.
void Configure(bool head, bool plantTurn);
// The heading (Unreal units) the view must use this frame instead of the game's, while a plant's turn is held. Game thread.
bool HeldYaw(int& yaw);
// Game thread, per Draw.
void OnDraw();
// "mohavr use [list | head | body | ini | look 0|1 [thr] | turn <deg> | find | respawn <gun> | goto <n> [back] [turn] |
//  plant | hold 0|1|ini]"
// (Debug.GameCommands).
bool TestCommand(const wchar_t* line);

}  // namespace mohavr::uselook
