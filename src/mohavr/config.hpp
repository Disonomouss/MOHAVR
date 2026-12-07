// MOHAVR.ini, next to the DLL. Every behaviour has a switch (standing rule 7).
#pragma once
#include <string>

namespace mohavr {

struct Config {
    bool enabled        = true;   // [General] Enabled   -- 0: pure dinput8 proxy, nothing else
    bool hookD3D9       = true;   // [Hooks]   Direct3DCreate9
    bool d3d9On12       = true;   // [Bridge]  D3D9On12 -- create the game's IDirect3D9 via Direct3DCreate9On12 (M2)
    bool controllers    = true;   // [Input]   Controllers -- headset controllers drive a virtual Xbox pad 0 (M6; needs Bridge.Host)
    int   hudMode       = 1;      // [HUD] Mode -- 0 = as the game draws it (per eye half), 1 = one head-locked panel (M5)
    float hudDistance   = 2.0f;   // [HUD] Distance (m), Width (m), Down (m below eye level)
    float hudWidth      = 2.4f;
    float hudDown       = 0.1f;
    float hudScale      = 0.5f;   // [HUD] Scale -- the HUD's own pixel size inside the panel (1 = as designed)
    // The wrist HUD (WRISTHUD-DESIGN.md, D55): the HUD pass drawn once into a render target of the mod's own, shown by the
    // host on the off hand's wrist (the health / compass and weapon / grenade groups) and a head-locked quad (the rest).
    bool  hudRedirect   = true;   // [HUD] Redirect -- 0: its hooks are never installed (the HUD stays on screen whatever Place says)
    int   hudPlace      = 0;      // [HUD] Place -- 0 screen, 1 wrist: until the host's menu says (the player's [HUD] Place)
    int   hudCanvas     = 1280;   // [HUD] WristCanvas -- the HUD texture's width in px (height 9/16 of it; the HUD lays out on it)
    bool  hudCrosshair  = false;  // [HUD] Crosshair -- the game's own crosshair (0: hidden; the red dot aims)
    bool  hudLetterbox  = false;  // [HUD] Letterbox -- the cutscenes' black bars in VR (0: hidden; the cinema screen keeps them) (D110)
    bool  hudHitMarker  = false;  // [HUD] HitMarker -- the red cross on a hit (0: hidden)
    bool  weaponTracers = false;  // [Weapon] Tracers -- the player's tracers (0: none; they start at the gun's game pose)
    int   muzzleFlash   = 2;      // [Weapon] MuzzleFlash -- the player's muzzle flash: 0 hide, 1 game, 2 at the drawn barrel
    int   brass         = 2;      // [Weapon] Brass -- the player's ejected brass: 0 hide, 1 game, 2 from the drawn gun
    bool  manualReload  = false;  // [Weapon] ManualReload -- the physical reload (D21; RELOAD-DESIGN.md)
    bool  reloadHook    = true;   // [ManualReload] Hook -- block the game's own reload of a converted gun (M1 proved it)
    bool  keepChambered = true;   // [ManualReload] KeepChambered -- a closed bolt keeps a round when its magazine drops
    bool  reloadSounds = true;    // [ManualReload] Sounds: the arms' own reload cues at the events (M7)
    bool  dropFall = true;        // [ManualReload] DropFall: a dropped magazine falls (round 31)
    bool  fallTrace = true;       // [ManualReload] FallTrace: falls stop at tables and walls (GOAL C3, D69)
    bool  mountedGame = true;     // [Weapon] MountedGame: a manned MG42 is drawn and aimed by the game (GOAL D2, D71)
    bool  mountedHands = false;   // [Weapon] MountedHands: the hands aim a manned MG42 (D78; the menu's hdr->mgMode overrides)
    float kick = 1.0f;            // [Weapon] Kick: the gun's muzzle rise per shot in the hand, x the game's view kick (D76; 0 off;
                                  // the menu's hdr->kickMode overrides)
    bool  kickAim = false;        // [Weapon] KickAim: the shots follow the kicked barrel (D76)
    bool  loadoutList = true;     // [Controls] LoadoutList: the mission loadout's weapon list moved by the pad (D79; a fix)
    bool  grabPickup = true;      // [Controls] GrabPickup: a free grip on a weapon takes it (D77; the menu's hdr->pickupMode)
    bool  useHead = true;         // [Controls] UseDirection=head: a use prompt's look test takes the head's direction (D117)
    bool  turnWithHead = true;    // [Controls] TurnWithHead: a real turn turns the soldier (his heading, the compass) with the head (D121)
    bool  plantTurn = false;      // [Comfort] PlantTurn: 1 = planting a charge turns the view with the soldier (the game's; D119)
    bool  holdOpen = true;     // [ManualReload] HoldOpen -- an emptied bolt action stays open (the follower) until loaded (GOAL A2)
    bool  reloadGrips = true;     // [ManualReload] Grips: the reload animations' hand on the magazine / handle (round 31)
    float debugReloadSlowMo = 1.0f;  // [Debug] ReloadSlowMo: the fall and the flip this many times slower (captures)
    // D54, the rack eject's thrown round ([ManualReload]; the switch itself is the host's, reloadFlags bit7):
    float rackRoundSpeed = 1.5f;  // RackRoundSpeed -- m/s it leaves the port (plus the port's own speed)
    float rackRoundUp    = 0.6f;  // RackRoundUp -- how steeply up: 0 straight out to the side, 1 = 45 deg up
    float rackRoundSpin  = 12.0f; // RackRoundSpin -- rad/s it tumbles while it falls
    bool  pouchMag       = true;  // PouchMag -- a spare magazine shows in the belt pouch while the gun's is out (D89)
    float rackRoundRest  = 1.0f;  // RackRoundRest -- s it lies at your feet before it is gone
    bool  brassMirror   = true;   // [Weapon] BrassMirror -- with the gun in the left hand, the brass thrown mirrored too
    bool  leftHandMirror = true;   // [Weapon] LeftHandMirror -- with the gun in the left hand, the arms and gun drawn mirrored
    bool  leftHandMirrorBaked = true;  // [Weapon] LeftHandMirrorBaked -- D124: each part through the mirror it was baked for
    int   sprintArms    = 2;      // [Weapon] SprintArms -- what the first-person arms play while sprinting: 0 game, 1 walk, 2 idle
    bool  walkArms      = true;   // [Weapon] WalkArms -- the first-person arms play idle while walking too (idle | game)
    bool  stanceArms    = true;   // [Weapon] StanceArms -- ... and through a crouch / stand: held as idle where drawn (idle | game) (D111)
    bool  jumpArms      = true;   // [Weapon] JumpArms -- ... and while jumping, falling and landing (idle | game)
    bool  catchUp       = true;   // [Weapon] CatchUp -- the gun, arms and free hand follow the body's move since their view
    int  renderResX     = 2880;      // [Render] ResX/ResY -- the game's resolution (windowed), 0 = the game's own (M9)
    int  renderResY     = 1620;
    std::string renderPreset;          // D73: how the size was chosen (logged)
    bool lockWindow     = true;   // [Render] LockWindow -- keep the game window at its render size (stereo split)
    bool pointerMenus   = true;   // [Controls] PointerMenus -- point at the flat screen's menus with a controller (D103)
    bool blockAltEnter  = true;   // [Render] BlockAltEnter -- swallow UE3's Alt+Enter full-screen toggle (D101)
    bool decalFix       = true;   // [Render] DecalFix -- decals (bullet holes) in the right eye too (ENGINE-NOTES 5r)
    bool aimHeadPitch   = true;   // [Aim] HeadPitch -- the player's pitch (gun, shots) follows the head
    int  aimMode        = 3;      // [Aim] Mode -- 0 the game's (body yaw), 1 head, 2 left hand, 3 right hand (M7)
    float aimSpread     = 0.0f;   // [Aim] Spread -- the game's shot spread, scaled (0 none, 1 the game's; Mode 1-3)
    bool  aimShotFromGun = true;  // [Aim] ShotFromGun -- the shot starts at the gun, along the red dot's ray (modes 2/3)
    bool  aimShotLog    = true;   // [Aim] ShotLog -- log where each shot went, against the red dot (first 400)
    bool  aimLauncherFromGun = true;  // [Aim] LauncherFromGun -- a launcher's rocket starts on the aim line (ShotFromGun)
    float aimRayUp      = 8.0f;   // [Aim] RayUp -- cm the hand's aim ray is raised to the gun's barrel (ViewModel=2 only)
    bool hideViewModel  = false;  // [Weapon] HideViewModel -- hide the first-person gun (the pawn's HideWeapon exec)
    bool throwByHand    = true;   // [Hands] Throw -- grenades fly with the gun hand's velocity at the trigger release (M8)
    float throwScale    = 2.2f;   // [Hands] ThrowScale -- times the hand's speed
    // [OffHand] (the off-hand grenade, OFFHAND-DESIGN.md; the host owns the switch and the input, the game the rest)
    float offHandThrowScale = 2.2f;   // [OffHand] ThrowScale -- the off hand's release speed x
    bool  offHandPassThrower = true;  // [OffHand] PassThrower -- the thrown grenade ignores the thrower's body
    bool  offHandHudType = true;      // [OffHand] HudType -- the HUD's grenade count shows the held type
    bool  offHandCarrier = true;      // [OffHand] Carrier -- the grenade (and the pistol) drawn in the off hand while held
    // [OffHand] the off-hand pistol (OFFPISTOL-DESIGN.md; the switch and the input are the host's)
    bool  offPistolCredit = true;     // [OffHand] PistolCredit -- pistol: its hits and kills count for it; main: the gun in hand
    int   offPistolRefill = 1;        // [OffHand] PistolRefill -- in the holster: 1 game (after its reload time), 2 instant, 0 off
    bool  offPistolUpgrades = true;   // [OffHand] PistolUpgrades -- the save's upgrade level applied at the draw if behind
    bool  offPistolKeep = true;       // [OffHand] PistolKeep -- the game's weapon switches never take the held pistol
    bool  offPistolPair = false;      // [OffHand] PistolPair -- the gun hand's own pistol drawn a second time (two pistols)
    bool  offPistolSlide = false;     // [OffHand] PistolSlide -- its slide (the C96's bolt) back on each shot, locked back empty
    bool  offPistolFlash = false;     // [OffHand] PistolFlash -- its own muzzle flash at the muzzle on each shot
    bool  offPistolBrass = false;     // [OffHand] PistolBrass -- its own brass out of its ejection port on each shot
    float offPistolKick = 0.0f;       // [OffHand] PistolKick -- its kick, the game's own pistol fire's (0 none .. 1 the game's)
    // [Melee] (MELEE-DESIGN): a swing of the drawn gun's butt (a pistol's grip; the M12's bayonet) does the game's melee.
    bool  meleePhysical = false;      // [Melee] Physical -- the shipped default (the host's menu switch is the player's)
    float meleeHandSpeed = 1.5f;      // [Melee] HandSpeed -- m/s: the gun hand itself (no wrist flick or re-aim strikes)
    float meleeButtSpeed = 3.0f;      // [Melee] ButtSpeed -- m/s at the butt or the grip
    float meleeBladeHandSpeed = 2.5f; // [Melee] BladeHandSpeed -- m/s: the hand itself for a bayonet (or front) slash
    float meleeSlashSpeed = 8.0f;     // [Melee] SlashSpeed -- m/s at the front or the bayonet, across the blade
    float meleeSlashCos = 0.6f;       // [Melee] SlashCos -- a slash moves at least this much across the blade (|cos| at most)
    float meleeThrustSpeed = 2.5f;    // [Melee] ThrustSpeed -- m/s: the hand along the barrel, a bayonet thrust
    float meleeThrustCos = 0.8f;      // [Melee] ThrustCos -- how straight along the barrel a thrust is (cos)
    float meleeThrustTravel = 0.15f;  // [Melee] ThrustTravel -- m forward along the barrel in 0.25 s
    float meleeMaxTurn = 3.0f;        // [Melee] MaxTurn -- rad/s: a thrust moves straight (a re-aim turns)
    float meleeTravel = 0.12f;        // [Melee] Travel -- m the strike point moved in the last 0.25 s
    float meleeHold = 0.12f;          // [Melee] Hold -- s a strike stays armed after its speed
    float meleeTargetCooldown = 0.5f; // [Melee] TargetCooldown -- s before the same soldier can be struck again
    bool  meleeMuzzle = false;        // [Melee] Muzzle -- the front strikes too (a jab or a barrel swing)
    bool  meleeWorld = true;          // [Melee] World -- props and the world: impact effects (the game's damage to props meant for it)
    bool  meleeProps = false;         // [Melee] Props -- the game's damage to every prop struck (fuel barrels, radios...)
    bool  meleeLOS = true;            // [Melee] LineOfSight -- no strike the eye can't see (through a wall)
    bool  meleeChargeKill = true;     // [Melee] ChargeKill -- the game's rule: struck while sprinting, the soldier dies
// [Scope] (SCOPE-DESIGN): a scope raised to the eye shows a third view rendered down its axis.
bool  scopeEnable = false;        // [Scope] Enable
int   scopeColumn = 512;          // [Scope] Column -- px at the backbuffer's right kept for the scope view (taken from the eyes)
// The off-hand knife (OFFKNIFE-DESIGN): the MP40's Dagger in the off hand from the lower back, with physical melee.
bool  offKnifeForward = true;     // [OffHand] KnifeGrip -- forward (the blade along the controller) or icepick (the game's)
float offKnifeTilt = 10.0f;       // [OffHand] KnifeTilt -- deg the forward blade points up from the controller's forward
int   knifeRequire = 0;           // [Knife] Require -- 0 any (always: the player after round 50), 1 earned (the MP40's Dagger
                                  // upgrade), 2 carried (and an MP40 in the inventory)
float knifeDamage = 150.0f;       // [Knife] Damage -- every knife hit's (the game's Dagger: 150); <= 0: the gun in hand's melee
float knifeThrustSpeed = 2.0f;    // [Knife] ThrustSpeed -- m/s: the hand along the blade, a stab
float knifeThrustCos = 0.8f;      // [Knife] ThrustCos
float knifeThrustTravel = 0.12f;  // [Knife] ThrustTravel -- m along the blade in 0.25 s
float knifeSlashSpeed = 4.0f;     // [Knife] SlashSpeed -- m/s at the tip across the blade
float knifeSlashCos = 0.6f;       // [Knife] SlashCos
float knifeHandSpeed = 2.0f;      // [Knife] HandSpeed -- m/s: the hand itself for a slash
    bool armIK          = true;   // [Weapon] ArmIK -- the arms reach from the body to the gun in the hand (M8)
    bool freeOffHand    = true;   // [Weapon] FreeOffHand -- off the foregrip the support hand follows the other controller
    bool  freeArmPose = true;  // [Weapon] FreeArmPose -- the free arm starts from the long gun's arm pose (pistol, grenade)
    std::string freeHandFrom;  // [Weapon] FreeHandFrom -- the guns the free hand's hold is taken from (round 35; empty: any)
    std::string giveAllList;   // [Weapon] GiveAllList -- the weapon classes the menu's "Give all weapons" gives
    bool  freeHandSave = true;  // [Weapon] FreeHandSave -- that hold kept between sessions (%LOCALAPPDATA%\MOHAVR)
    int   elbowHinge = 2;  // [Weapon] ElbowHinge -- 0 each arm segment on its own, 1 on the elbow's hinge, 2 the forearm carried by the upper arm
    float shoulderWidth = 30.0f, shoulderDrop = 22.0f, shoulderBack = 6.0f;  // [Weapon] Shoulder* -- cm, from the head
    int   armsShown = 0;       // [Hands] Arms -- full (0), forearms (1: the forearms and hands), hands (2) (D106)
    bool  bodyTurn = true;         // [Weapon] BodyTurn -- the arms' shoulders and torso turn with the head (D93)
    float bodyTurnLag = 0.3f;      // [Weapon] BodyTurnLag -- s; BodyTurnDeadzone: degrees it stays put (D98)
    float bodyTurnDeadzone = 15.0f;
    int  viewModel      = 2;      // [Weapon] ViewModel -- 0 the game's (flat FOV trick), 1 true 3D, 2 in the aiming hand (M8)
    float gripX = 34.0f, gripY = 11.0f, gripZ = -17.0f;  // [Weapon] GripX/Y/Z -- the camera-frame point (Unreal units)
                                                     // put at the controller (fwd/right/up)
    int  landingBody    = 0;      // [Weapon] LandingBody -- once landed: 0 the body hidden (as in play), 1 the game's
    bool hideBody       = false;  // [Weapon] HideBody -- hide the first-person body/sleeves (RenderBody exec)
    int  cinemaScreen   = 1;      // [Camera]  CinemaScreen -- flat on the host's screen: 1 UI menus, 2 + cinematic cameras (M5)
    std::wstring cinemaScenes = L"UIScene_Common_";  // [Camera] CinemaScenes -- UI scenes (name prefixes, commas) shown flat (D96)
    bool debugViewState = false;  // [Debug]   ViewState -- write the game camera to %TEMP%\MOHAVR\view_state.txt (tests)
    bool debugEyeFloor = false;   // [Debug]   EyeFloor -- log the eye's and the game camera's height above the floor per
                                  //           frame through falls and landings (GOAL B1)
    bool debugSwapEyes  = false;  // [Debug] SwapEyeOrder -- draw the right eye first (experiments only)
    bool debugSwapHalves = false; // [Debug] SwapHalves -- left eye in the right half (experiments only)
    bool debugTraceScissor = false;  // [Debug] TraceScissor -- log scissor rects set while the viewport is offset
    bool debugReflect   = false;  // [Debug] Reflect -- log the class/property layout of the player's pawn once (research)
    bool debugCrashDump = true;      // [Debug] CrashDump -- a crash in d3d9/d3d9on12/ucrtbase writes a dump (round 29)
    int  debugReserveLow = 0;        // [Debug] ReserveLow -- MB of the low 2 GB reserved at start (tests: the game and the mod
                                     // then allocate above 2 GB, with MOHA.exe large address aware: D57)
    bool debugCrashDumpTest = false; // [Debug] CrashDumpTest -- a caught access violation at the first Draw (tests)
    bool debugOffHandTrace = false;  // [Debug] OffHandTrace -- the off-hand grenade: availability, the hold's states, ticks
    bool debugMeleeTrace = false;    // [Debug] MeleeTrace -- physical melee: each armed swing, its speeds, contacts, refusals
bool  debugScopeView = false;    // [Debug] ScopeView -- the scope spike: the third view always on, from the right eye
float debugScopeFov = 10.0f;     // [Debug] ScopeViewFov -- its FOV (degrees)
bool  debugKnifeTrace = false;   // [Debug] KnifeTrace -- the off-hand knife: its holds, refusals, strikes
    bool debugTwoHanded = false;     // [Debug] TwoHanded -- tests: the arms solved as with the off hand on the foregrip (D113)
    bool debugReloadTrace = false;   // [Debug] ReloadTrace -- the manual reload: the weapon's state changes
    bool debugReloadProbe = false;   // [Debug] ReloadProbe -- M0 of the manual reload: logs bones, ammo, hook calls
    int  debugMuzzleFreeze = 0;  // [Debug] MuzzleFreeze -- pause the world N frames after the first flash ([S] tool)
    bool debugGameCommands = false;  // [Debug] GameCommands -- run console commands from %TEMP%\MOHAVR\game_cmd.txt (tests)
    bool debugBackground = false;    // [Debug] Background -- the game runs behind the user's windows (tests; D118)
    int  bridgeMirror   = 1;      // [Bridge]  Mirror -- the host's desktop mirror: 0 off, 1 over the game window, 2 own window
    bool bridgeHost     = true;   // [Bridge]  Host -- start MOHAVR-host.exe and hand it the frames (D10; needs D3D9On12)
    int  testWrongBuild = 0;  // [Debug]   TestWrongBuild -- 1 pretend the build check failed (M1); 2 a CheckSum-only difference (D80)
    bool  headTracking      = true;   // [Camera] HeadTracking -- head pose drives the view (M3; needs Bridge.Host)
    bool  headPosition      = true;   // [Camera] HeadPosition -- also apply head translation (6DoF)
    bool  headsetProjection = true;   // [Camera] HeadsetProjection -- render with the headset's FOV
    bool  stereo            = true;   // [Camera] Stereo -- two eye views side by side via the engine's split-screen path (M4)
    bool  stereoViewState   = true;   // [Camera] StereoViewState -- give the right eye its own FSceneViewState (fixes flicker)
    float unitsPerMeter     = 100.0f; // [Camera] UnitsPerMeter -- 100 per the player in stereo (round 4; ENGINE-NOTES 5i)
    bool  noMotionBlur      = true;   // [Camera] DisableMotionBlur -- while head tracking (head motion = camera motion)
    bool  perfectLanding    = false;  // [Comfort] PerfectLanding -- every parachute landing greased (D108)
    bool  roomScale         = true;   // [Comfort] RoomScale -- the soldier walks where you walk in the room (D88)
    bool  fireShake         = true;   // [Camera] FireShake -- the game's view kick and push per shot (D87; 0 = steady)
    bool  damageTint        = true;   // [Camera] DamageTint -- the game's damage flash and its other screen tints (D84)
    bool  noDepthOfField    = true;   // [Camera] DisableDepthOfField -- while head tracking
    bool  steadyHeading     = true;   // [Camera] SteadyHeading -- the eyes keep the body's heading, not the camera bone's turn (D90)
    bool  jumpLift          = false;  // [Camera] JumpLift -- the game's camera lift on a jump (fJumpCameraOffset) in the view
    bool  steadyLanding     = true;   // [Camera] SteadyLanding -- the parachute landing's camera animation left out
    float minEyeHeight      = 0.0f;   // [Camera] MinEyeHeight -- cm: the view is kept at least this high above the pawn's
                                      // feet (0 = off; GOAL B: the parachute landing's roll took it into the ground)
    bool  physicalCrouch    = false;  // [Controls] PhysicalCrouch -- the game's crouch follows the real head (GOAL A1, D61;
                                      // the menu's General tab overrides it live through hdr->crouchMode)
    float crouchDepth       = 0.40f;  // [Controls] CrouchDepth -- metres the head must drop below the standing origin
    bool  seated            = false;  // [Comfort] Seated -- seated play (GOAL A3, D63): the crouch line is SeatedCrouchDepth
    float seatedCrouchDepth = 0.25f;  // [Controls] SeatedCrouchDepth -- metres, seated
    bool xrEnabled      = false;  // [OpenXR]  Enabled -- start an OpenXR session after device creation (M2)
    std::wstring iniPath;         // MOHAVR.ini next to the DLL (the per-gun [ManualReload] lines)
    std::wstring xrRuntimeJson;   // [OpenXR]  RuntimeJson -- if set, XR_RUNTIME_JSON for this process only (D3)
};

Config LoadConfig(const std::wstring& dir);

}  // namespace mohavr
