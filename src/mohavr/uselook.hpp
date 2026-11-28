// D117: the use prompt's "look at it" test takes the head's direction ([Controls] UseDirection=head).
//
// A context-sensitive action (MOHACSA: a demolition charge's spot, a level's "use" trigger) with bLookAt shows its prompt,
// and takes the use button, only while the game's camera looks within fLookAtThreshold (0.7: 45 deg) of it
// (MOHAPlayerController.UpdateCSAList, each PlayerTick: GetPlayerViewPoint). In VR that camera is the soldier's heading:
// a player who turns round for real faces the thing and gets no prompt until the stick turns the soldier too. Here, per
// Draw: for each such action the player is at, the head's answer; where the game's own differs, the action's threshold is
// set so that the script's test gives the head's (-2 passes, +2 fails), and put back when the two agree again, the
// player leaves it, or the view is no longer the head's. Nothing else of the game is touched.
#pragma once

namespace mohavr::uselook {

void Configure(bool head);
// Game thread, per Draw.
void OnDraw();
// "mohavr use [list | head | body | ini | look 0|1 | turn <deg>]" (Debug.GameCommands).
bool TestCommand(const wchar_t* line);

}  // namespace mohavr::uselook
