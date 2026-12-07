# Decisions

Each entry records why we went this way and not another. A **Proposed** decision is only
recorded here until evidence confirms or rejects it; then mark it **Decided** or **Rejected**,
with the reason and the date.

---

### D1. The mod targets the original, SteamStub-wrapped exe — Decided 2026-09-25
We never ship or rely on an unwrapped exe. Shipping one would mean distributing and replacing a
game binary, which breaks the rule "never modify game files" and Steam's verify-files step.
Because the stub doesn't encrypt code (ENGINE-NOTES §3), hooks at fixed VAs work in the wrapped
exe as well. The unwrapped copy in `work/` is for analysis and debugging only.

### D2. Everything that loads into the game is x86 — Decided 2026-09-25
MOHA.exe is 32-bit (ENGINE-NOTES §2). That covers the mod DLL, the hooking library and the
OpenXR loader, all built for `x86-windows` (vcpkg is at `C:\dev\vcpkg`). The OpenXR runtime for
tests is the x86 simulator build.

### D3. Test against a per-process OpenXR runtime, not the machine's — Decided 2026-09-25
`tools/run-with-openxr-sim.ps1` sets `XR_RUNTIME_JSON` for one process and picks the x86 or x64
build from the exe's PE header. The machine-wide runtime (Virtual Desktop, which also registers
a 32-bit manifest) stays untouched, and the real headset uses it.

### D4. Addresses are hard-coded, with a build check — Decided 2026-09-25
The exe has no ASLR and loads at `0x10900000` (ENGINE-NOTES §2), so fixed VAs are simpler and
more reliable than pattern scans. They are safe only because the mod checks the exe's SHA-256
(or size plus timestamp) at start-up, stands down on a mismatch, and verifies each hook's
prologue bytes.

### D5. Load through a `dinput8.dll` proxy in the game's `Binaries` folder — Decided 2026-09-25
*Confirmed in M1:* the proxy loads under the wrapped exe. Its `DllMain` runs on the main thread
at about 1 ms, and the game's first `Direct3DCreate9` call arrives about 730 ms later, through
our IAT hook. `tools/deploy.ps1` adds only MOHAVR's own files and restores the folder to its
baseline.

*Original reasoning:*
It adds a file rather than modifying one. MOHA imports `dinput8` (ENGINE-NOTES §5), so the
Windows loader maps the proxy before the SteamStub entry and before `WinMain`. That is early
enough to hook `Direct3DCreate9` and change the device parameters, which lessons §2 requires.
Alternatives: a `d3d9.dll` proxy (conflicts with D5a below), or an ASI loader.
To confirm: the proxy loads under the wrapped exe and its init runs before the first
`Direct3DCreate9` call.

### D5a. D3D9 → OpenXR through D3D9On12, with zero copies — Proposed
This follows the path proven in lessons §2: create the device with `Direct3DCreate9On12`, copy
each eye into a shared D3D12 texture, and signal a shared fence that the XR thread's D3D11 device
consumes. There is no D3D10 path to worry about (ENGINE-NOTES §5). Keep a system-memory readback
fallback. Risk: the 2 GB address-space limit (the exe is not large-address-aware). Measure how
much address space D3D9On12 and OpenXR use early.

### D7. The harness runs the game windowed from the command line — Decided 2026-09-25
It passes `-windowed ResX=… ResY=…` (and `-log`) rather than setting `StartupFullscreen` in an
ini, so the player's ini is never edited (standing rule 6). Windowed mode also gives an
IMMEDIATE presentation interval, so no vsync (ENGINE-NOTES §5b). Confirmed 2026-09-25: a
1920×1080 windowed client area, and nothing persisted to the user folder.

### D9. The harness detects progress from the window and screenshots, then from the mod's log — Decided 2026-09-25
Lessons §1 says to detect progress from log lines. MOHA's shipping build writes no log, even with
`-log` (ENGINE-NOTES §5c). Until M1 gives us our own log, the harness uses the process and window
state plus screenshot checks, for example the main-menu highlight (brightness 255 on the
selected item). Once the mod exists, it logs its own state transitions (menu, loading, in
gameplay), and the harness waits on those, as lessons §1 intends.

### D8. The harness backs up the player's whole user folder — Decided 2026-09-25
Before every test the harness copies `...\EA Games\Medal of Honor Airborne(tm)\Config\` and
`Saved\` (the save game and profile) into the project's `logs\backup\<timestamp>\`, and restores
them afterwards. The backup goes into the project, not beside the originals, because that folder
is under OneDrive and a copy there would sync. The game rewrites its user ini files on exit, so
restoring after the run, not only before it, is what keeps the player's settings intact
(lessons §1).

### D10. Run OpenXR in a separate 64-bit host process — Decided 2026-09-25 (user's choice over patching MOHA.exe as large-address-aware)
*Built and verified the same day:* `MOHAVR-host.exe` shows the game's frames in the simulator. The
game keeps 505 MB free (largest block 312 MB), against 297/132 MB with OpenXR in-process
(ENGINE-NOTES §5f). Protocol: `src/common/shared_frame.hpp`.

*Original proposal:*
**Problem:** MOHA is 32-bit and not large-address-aware, and we may not change the exe
(standing rule 1). With D3D9On12 plus an in-process OpenXR session, gameplay leaves only 297 MB
free, with no free block over 132 MB (ENGINE-NOTES §5e). That's before eye render targets and
before heavier levels.
**Proposal:** the game process keeps only what must be there (the 9On12 hooks, the per-eye
copies into *shared* D3D12 textures, and a shared fence). A 64-bit `MOHAVR-host.exe` (started by
the mod) opens those textures and fence by NT handle and owns everything else: the OpenXR loader
and runtime, the D3D11/D3D12 device, the swapchains, the desktop mirror window (which also covers
the white-window issue), and in time controller input. Poses and settings flow back through a
small shared-memory block.
**Why:** it removes the roughly 258 MB OpenXR cost from the game's address space entirely,
isolates runtime crashes from the game, and gives the runtime a normal 64-bit process.
Cross-process shared textures and fences are standard D3D12 and cost no copies. Lessons §2's
zero-copy path is kept; only the consumer side moves.
**Costs:** a second binary, an IPC protocol, and lifecycle handling (host started, stopped, or
crashed). There is about one frame of extra latency risk if not pipelined with care.
**The in-process session stays** behind `OpenXR.Enabled` as a diagnostic, and is what proved the
plumbing.

### D6. Ghidra runs headless by default — Decided 2026-09-25
`tools/start-ghidra-headless.ps1` serves the analyzed project to the `ghidra` MCP server with no
GUI, so analysis doesn't depend on someone opening Ghidra.

### D11. Aim by bending the shot from the game's eye, not by moving its start — Decided 2026-09-27
`Aim.Mode` (M7) traces the head's or controller's ray in the world each frame and makes the player's
`GetBaseAimRotation` point from the game's (untracked) eye to that hit point (ENGINE-NOTES 5s).
**Why:** the shot start comes from script (`GetWeaponStartTraceLocation` → `GetPlayerViewPoint`), which the camera
uses too, so moving it would mean hooking the script VM or disturbing the camera. Bending from the eye needs one
native hook and lands every hit exactly where the ray points, at any distance.
**Costs:** one engine line trace per frame; a target the hand can see but the eye can't (around a corner) is hit
from the eye's side. Projectiles (grenades) still leave from the gun.

### D12. Shots start at the gun, on the red dot's ray — Decided 2026-09-29 (round 22; revises D11's cost)
The player's bullets go through the native `CalcWeaponFireNative`; a MidHook at its SingleLineCheck call (ENGINE-NOTES
5ab) moves the player's shot onto the red dot's ray from the gun (`Aim.ShotFromGun=1`), unless the eye -> gun segment is
blocked; the aim trace uses the bullets' own flags (per-poly collision).
**Why:** bending from the eye (D11) put shots elsewhere whenever the eye's line met something the gun's didn't, and the
aim trace's simple collision disagreed with the bullets' per-poly one. One ray, one start, the same flags: the dot and the
shot can't disagree (225 headset shots: all from the gun, 210 within 2 cm).
**Costs:** one more MidHook pair in the bullet path; a hand pushed through a wall falls back to the eye.

### D13. Replace the first-person sprint animation, don't compensate it — Decided 2026-09-29 (round 24)
`Weapon.SprintArms=idle` makes the first-person arms' activity node see idle (or walk) while the pawn sprints (a MidHook
in its tick, ENGINE-NOTES 5ad), instead of correcting the drawn gun each frame (round 22's `Weapon.SprintLock`).
**Why:** the correction had to guess when the animation plays (speed thresholds differ per weapon and stick; the lock
missed most sprints and jittered on flicker), fight a 20-unit, 60-90 degree swing, and still left the elbows and shoulders
animating. Removing the animation at the one node that plays it needs no detection, timers or reference pose, and also
stills the camera's sprint shake (the camera comes from the arms' Cam socket).
**Costs:** a MidHook in the anim tick (filtered to the local pawn's FPArms); the sprint looks like standing, not running.

### D14. The walk animation goes too, and the move is carried with the body — Decided 2026-09-29 (round 25)
`Weapon.WalkArms=idle` extends D13 to walking and crouch-walking; `Weapon.CatchUp=1` carries the gun's move (and the arm
IK's targets) along with the body's move since the view it was built from (ENGINE-NOTES 5ah).
**Why:** the VR view is built on the game camera, a bone of the animated arms, so every step swayed the world against
the eyes; removing the animation at its node stills it with nothing to detect (as D13). The move's one-tick lag is exact
to remove: the body's move between the view and the bake is known (the pawn's location and yaw).
**Costs:** the arms look like standing while walking (in VR the hands are the controllers anyway); CatchUp assumes the
camera and the hand frames move with the body between the view and the bake (the hands' own motion in that tick isn't
predicted). **Not chosen:** a bob-free VR base built from the pawn's state -- more general, but it splits the view from
the game camera (the gun's move and the shot start must stay on the game's) and filters deliberate moves too.

### D15. Frame pacing is the player's switch, in the menu, off by default — Decided 2026-09-29 (round 25)
The game can start each Draw on the host's per-XR-frame event: one game frame per headset frame, paired with its poses
by identity and published without waiting for the host's ack. The menu's Frame pacing turns it on and off live
(hdr->pace); the shipped `[Bridge] Pace` (0) is its default.
**Why:** uncapped, the headset showed frames at uneven world times, which pacing removes on a steady XR loop -- but the
simulator's loop isn't steady (it stalls and catches up), so it proves pacing works, not that it is smoother (standing
rule 7). A live switch lets the player compare both in one session.
**Costs:** a Draw waits up to 25 ms when the host doesn't signal (headset asleep: the game slows to ~40 fps); a frame
that takes longer than a headset frame shows a frame late, as uncapped.

### D16. Frame pacing on by default — Decided 2026-09-29 (round 26; revises D15)
The shipped `[Bridge] Pace` is 1; the menu switch stays.
**Why:** the player compared both in the headset and noticed no difference, and asked for the recommendation; the round-25
log measured it: paced, the world was 10.9 ms behind each XR frame with a spread of 0.4-1.0 ms, uncapped 14-21 ms with
1.3-3.2 ms (3-5x steadier, fresher), and the game renders 90 frames a second instead of 120-330 (the GPU is shared with
the headset's encoder).
**Costs:** as D15: with the headset asleep the game slows to ~40 fps (the waits time out).

### D17. The player's muzzle flash hidden, the brass moved — Decided 2026-09-29 (round 26)
`Weapon.MuzzleFlash=hide`, `Weapon.Brass=gun`: one hook on execActivateSystem either moves a particle component's
pending transform onto the drawn gun or suppresses its spawning (ENGINE-NOTES 5aj).
**Why:** the player asked for the flash at the barrel, else hidden. Moved there, the flash's transform and particles are
at the drawn muzzle but it doesn't render (in the simulator; the brass, world-space emitters, does) -- not resolved within
the time box. Hidden is deterministic; the brass from the drawn gun is right.
**Costs:** no muzzle flash (the muzzle light still flashes at the game's barrel); `barrel` stays as an option to retry.
**Revised by D18** (round 27): the moved flash does render at the barrel; its flame shows for one frame and the captures
missed it.

### D18. The player's muzzle flash at the drawn barrel — Decided 2026-09-30 (round 27; revises D17)
`Weapon.MuzzleFlash=barrel` is the shipped default (`hide` and `game` stay).
**Why:** the player asked for the flash at the barrel ("Move to gun barrel if possible, hide otherwise"; after round 26:
"Move the flash."). It renders there: its flame shows for about one frame, like the game's own, which round 26's captures
missed; frozen right after a shot (Debug.MuzzleFreeze) it sits at the drawn muzzle in either hand, and traced frame by
frame it lives and draws exactly like the game's (ENGINE-NOTES 5aj).
**Costs:** the muzzle light still flashes at the game's gun pose (a light, not a sprite); if the gun isn't drawn moved
(no bake in the last 250 ms) the flash stays where the game put it.

### D19. The left hand's brass mirrored by a negative scale — Decided 2026-09-30 (round 28)
`Weapon.BrassMirror=1`: with the gun drawn mirrored, the brass component gets `Scale3D.Y` negative on top of its
rotation, so its LocalToWorld is the exact mirrored frame (ENGINE-NOTES 5aj).
**Why:** the player saw the left hand's casings fly the wrong way. The templates throw casings in the socket's frame,
several of them forward as well as sideways (the Garand +200 along X), so a proper rotation that mirrors the sideways
throw would reverse the forward one; only a reflection mirrors every gun's brass exactly.
**Costs:** each casing mesh is drawn mirrored too; at 10x it renders as a solid mirror image, but where the mesh
particles' cull mode comes from wasn't found (the time box) -- if casings ever look hollow, `BrassMirror=0` restores
round 27's behaviour.

### D20. Movement follows the head by default — Decided 2026-09-30 (round 29)
`[Controls] MoveDirection=head`: the move stick's forward is where the player looks; `body` (the game's own) stays in
the menu.
**Why:** the player asked for it; the aim already comes from the controller and turning from the right stick, so the
body's heading only decided where "forward" walks.
**Costs:** looking around while walking steers the walk (the usual trade of head-directed locomotion).

### D21. Manual reload: the player's design — Decided 2026-09-30 (before Step 0)
A physical reload replaces the game's reload animation, gun by gun: box magazines first (Thompson, MP40, StG44, BAR,
G43, Colt, maybe the C96), then the Garand's clip, then the bolt actions, the shotgun and the launchers (Claude's order,
at the player's "your choice"). The player's choices: new magazines come from a pouch in the **middle of the belt**; the
magazine drops by **a button on the gun hand or by pulling it out** with the off hand; **racking is required** after an
empty magazine; rounds left in a dropped magazine go **back into reserve**; the gun **shows empty** (slide or bolt back,
chamber open) while its magazine is empty.
**Why:** the player's requests (round 29 follow-up). Guns without data keep today's gesture reload (the off hand at the
magazine sends the game's own Reload).
**Costs:** per-gun data (bones, travel, grab points) and per-gun testing; later guns need their own mechanics.
**Refined after Step 0's research (the player, same day):** "empty" follows each gun's own mechanism -- the G43, Colt and
C96 lock back; the open-bolt Thompson and MP40 show the bolt **forward** when empty (their loaded look is bolt back); the
StG44 and BAR, which have no empty pose in the art, show the **charging handle held back** as the empty cue. A closed-bolt
gun (StG44, G43, Colt, C96) **keeps one round chambered** when a magazine with rounds is dropped. The drop button is
**B on the right gun hand, Y on the left**, taken from the pad only while a converted gun is drawn. The pouch gives a
magazine **only once the gun's magazine is out**. The magazine-out, magazine-in and rack **sounds** are played by the mod.
**Twin (taped) magazines** (the StG44's and BAR's upgrade, and the MP40 at its first level): the pair is pulled out with
the off hand, **flipped with the off hand's trigger** while held (the BAR's pair turns over, the StG44's side-by-side pair
slides across, as in the game's own taped states A/B), and the other half inserted -- once, before a new pair comes from
the pouch; each half keeps its own round count, and the half in the gun decides the gun's taped state.

### D22. Manual reload, Step 1 as built: the defaults of the open choices — Decided 2026-09-30 (M6)
The box-magazine guns (Thompson, MP40, StG44, BAR, G43, Colt, C96 from upgrade 1) reload by hand; the switch
(`[Weapon] ManualReload`, the menu's "Manual reload") ships on after M0-M6 passed in the simulator. The defaults of
RELOAD-DESIGN 0.4-0.5, each a switch the player can judge in the headset: the Thompson and MP40 show the bolt forward when
empty and the StG44/BAR the charging handle back (`Empty=none` per gun turns a cue off); a closed bolt keeps its
chambered round on a drop (`KeepChambered=1`); the release button is B / Y on the gun hand and is kept from the pad while
the manual reload drives the gun (`ReleaseButton`); one magazine model per gun, so the pouch gives one only once the
gun's is out; one RACK event whose effect the game decides (a loaded closed bolt loses nothing); the clip caps at its
maximum (no +1). As built: a magazine that comes away from the gun must first leave the well (InsertRadius + 2 cm)
before it can go back in; "held back" (a tug racks it) is the empty hold only.
**Why:** RELOAD-DESIGN's verified choices; the player's D21 answers where they gave one.
**Costs:** the reload is silent until M7 (sounds); twin magazines come after M7.

### D23. The reload grips come from the game's own reload animations — Decided 2026-09-30 (round 31)
The player asked for the game's reload hand poses on the magazine, slide and bolt ("a much more polished feel for the
hand to snap on"). The off hand's drawn pose while it grabs the seated magazine, holds one, or racks is the arms' reload
animation's at the frame where its left hand is on that part (baked by `tools/reload_grips.py`): the drawn hand snaps
onto the part with the animation's fingers, and a held magazine sits in the hand as the animation holds it.
**Why:** the player's request; the animations are the game's own art, so the grips match the guns exactly.
**Costs:** baked data from the animations (regenerate if the guns change); where the animation's left hand never
touches a part (the Colt's slide and magazine grab, the C96's grab) the hand stays with the controller; a held
magazine is turned the way the animation holds it, so the player lines it up by turning the wrist.

### D24. The left trigger is the mod's, not the game's zoom — Decided 2026-09-30 (round 32, the player)
`[Controls] LT=none`: the off hand's trigger flips twin magazines and arms the MP40's magazine grab; the game's aim /
zoom (LT) is not mapped (in VR the player aims down the sights). Per-gun reload quirks the player asked for: the MP40's
magazine is grabbed only with the off hand's trigger held (`GrabTrigger`), the Colt's trigger also releases its
locked-back slide once a magazine is in (`TriggerRack`).
**Why:** the player's requests (round 31 answers).
**Costs:** no zoom on the pad (it can be mapped back in `[Controls]`).

### D25. The free hand's hold comes from the rifles and is kept between sessions — Decided 2026-09-30 (round 35)
The free off hand (and the hand holding a magazine) is drawn with one hold for every weapon: the gun hand's grip of a
rifle (`[Weapon] FreeHandFrom`: G43, Garand, K98, Springfield, M12), mirrored onto the other controller, with that
rifle's arm pose. The mod keeps it between sessions in `%LOCALAPPDATA%\MOHAVR\MOHAVR.freehand.bin` (derived data, not a
setting; the test backup covers it like the player's ini).
**Why:** the player: "off hand wrist twisted when BAR is equipped" -- the hold had followed the last long gun held
still (the BAR's is 17 deg off and open-handed, the SMGs' a fist); the rifles agree within 2 deg. Kept between sessions
so a session begun with the BAR (or a loadout with no rifle) has it too.
**Costs:** until a listed rifle has been drawn once, the last long gun stands in; a second file in the player's
folder.

### D26. The view is held above the feet (the parachute landing) — Decided 2026-09-30 (GOAL B)
`[Camera] MinEyeHeight=60`: the eye is kept at least 60 cm above the pawn's feet. The parachute's botched landing rolls
the game's camera to 18 cm above the floor; in VR the head's orientation replaces the roll's tumble, so the player
looked out level from ankle height, into the ground. Shipped **on** although it changes the view: it removes a fault
(GOAL.md rule 3 -- CLAUDE.md rule 7 and UNATTENDED-REPORT 5.2 resolved that way for fixes), and it touches nothing
above 60 cm (a crouch is 96, standing 161).
**Why:** the player's report (round 35); measured 17.8 cm before, 60.0 cm after (ENGINE-NOTES 5an).
**Costs:** the landing's dip still plays down to 60 cm (a comfort option to keep the view level through the landing is
an [H] question, round 36); a death or knock-down camera near the pawn is held at 60 cm too.

### D27. The Garand's manual reload: the game's clip flight, a closing seat, a latch that empties it — Decided 2026-09-30 (GOAL A1)
The Garand (`[ManualReload] Attachment_M1Garand`, on): the last shot keeps the game's own flying clip (the mod adds the
ping the blocked animation had), a clip seated from the pouch loads the gun and the op-rod closes on its own (a real
Garand's release, not the game's animation where the hand rides the rod), a seated clip can't be pulled out, and the
release button is the clip latch: it pops a part-used clip up out of the receiver with **all** its rounds back to the
reserve (per-gun `KeepChambered=0`: a round kept in the chamber would make the game throw a second empty clip at its
shot). The grenade launcher (level 2) keeps the game's reload.
**Why:** GOAL.md A1 (the player's goal), the research (`work/research/goal/garand.md`), and the real rifle where the game
has no opinion; each is a switch ([H] round 36: the latch, KeepChambered, the seat closing vs the rod, the pop speed).
**Costs:** a seat into a gun with a round chambered (latch off) is not modelled.

### D28. Long rounds slide in (the Panzerschreck) — Decided 2026-09-30 (GOAL A5)
A rocket from the pouch goes nose first into the Panzerschreck's rear mouth and slides home as the off hand pushes it
(`Insert=slide`), instead of Step 1's snap at the well -- the rocket is 66 cm long and sits 19 cm inside the tube, so a
snap would need the hand inside the tube. Letting go part-way loads it (it slides home). Shared block v17 carries the
length and depth.
**Why:** GOAL A5; the research (`work/research/goal/launchers.md`); the game's own animation pushes the rocket in the same way.
**Costs:** [H]: how far the player must push (the whole 85 cm, or less), and the launcher's 12.8 deg yaw in the hand.

### D29. Bolt actions are worked by the off hand after every shot — Decided 2026-10-01 (GOAL A2)
The K98 and Springfield: after each shot the trigger does nothing until the off hand has worked the bolt (up, back --
the case flies -- forward, down); the game's own rechamber is off for the gun while the manual reload drives it. An
emptied bolt stays open until a round is loaded (`HoldOpen=1`). With the bolt open, a stripper clip (from upgrade 1)
strips as it is seated and is pushed out as the bolt closes; below upgrade 1, single rounds, one per pouch trip. No game
grip exists for the off hand on the knob (the game's animations use the right hand), so the drawn hand stays with the
controller there.
**Why:** GOAL A2 (the player's goal); the off hand reloads everywhere else (Step 1); the real rifles and the game's
rechamber animation work the same four motions.
**Costs:** [H] -- reaching across to the knob (the gun-hand option is not built), the path's thresholds, the clip
stripping on seating (not a thumb push), no hand grip on the knob, the round / clip held at the aim point.

### D30. The M12's pump is its foregrip -- Decided 2026-10-01 (GOAL A3)
After every shot the M12's trigger does nothing until it is pumped: the off hand, holding the foregrip two-handed, slides
back along the gun (the case flies at 85 % of the stroke, `PumpArm`) and forward again (a shell into the chamber). The
game's own rechamber is off for the gun while the manual reload drives it. Shells go one at a time from the pouch into
the loading port (the action closed), up to 8; an emptied gun loaded again needs one pump. The drawn support hand rides
the pump. Without a foregrip ([Hands] Foregrip=0) the pump is grabbed at its own ring.
**Why:** GOAL A3; a separate pump grab would take the forend from the foregrip (reload grabs win), so the player could
not aim two-handed by the pump; the real M12 is pumped by the hand on the forend.
**Costs:** [H] -- the stroke length (11.5 cm, armed at 9.8), sideways drift turning the gun while pumping, one shell per
pouch trip, no slam fire, a pump of a loaded gun keeps its shell.

### D31. A line per upgrade range; the C96 below upgrade 1 loads by stripper clip -- Decided 2026-10-01 (GOAL A4)
A gun may have one `[ManualReload]` line per range of upgrade levels (`Key@N` with MinUpgrade / MaxUpgrade). The C96 at
levels -1..0 (a fixed 10-round magazine): fired empty the bolt stays back; a stripper clip from the pouch, seated in the
guides, strips its rounds in; a tug on the bolt and letting go closes it on them. A part-loaded C96 can't be topped up.
**Why:** GOAL A4; it is the game's own reload at that level (`mauser_gun_reload_2`), done by hand with Step 1's pieces.
**Costs:** [H] -- no separate thumb push (seating strips), no top-up, the held clip's grip (the game's thumb-on-top frame).

### D32. The M18's breech is worked by its knob -- Decided 2026-10-01 (GOAL A5)
After the shot the trigger does nothing until the breech has been reloaded: the off hand takes the handle's knob, turns
it up (unlock) and swings the breech open (the spent case falls out), a round from the pouch goes into the chamber nose
first and is pushed home, then the breech is swung shut and the knob turned down (lock). The breech stays where it is
let go; it closes empty too (`HoldOpen=0`).
**Why:** GOAL A5; it is the game's own reload (`m18_gun_reload`) by hand: the same turn-then-swing, the same cues; the
Panzerschreck's slide insert for the round.
**Costs:** [H] -- reaching behind the shoulder to the breech, the knob's arc (up and over, then back and to the right),
the round's length (43 cm to push home), no hand grip on the knob, the case thrown out automatically at the opening.

### D33. The mounted MG42 keeps the game's belt reload -- Decided 2026-10-01 (GOAL A6)
The mounted MG42 (47 nests in 6 missions; a 100-round belt, infinite belts) keeps the game's own reload, which runs by
itself when a belt is empty. A manual version (lid up, a belt, lid down, cock) is blocked: the mod has no VR handling of
a mounted gun yet (the view and the hands at a nest were never tried), and there is no simulator path (the class isn't in
the test save's level; the nests are outside the tower the save lands on).
**Why:** GOAL rule 4 (the time box); nothing is lost meanwhile (infinite belts).
**Costs:** the one gun without a manual reload; revisit once mounted guns are tried in the headset.

### D34. "Give all weapons" in the menu -- Decided 2026-10-01 (the player's request)
The menu's Weapons tab has "Give all weapons": the host sends the game `mohavr giveall`, and the game side runs the game's
own cheats on the player controller -- `EnableCheats`, `GiveWeapon MOHAGameNonNative.<Class>` for each class in `[Weapon]
GiveAllList` (the 13 guns with a reload), `GiveAmmo`. Shown with the shipped `[Weapon] GiveAllMenu=1`.
**Why:** the player wants every gun at hand to try the manual reloads; the test channel that did this (`game_cmd.txt`,
`Debug.GameCommands`) is off for the player.
**Costs:** [H] -- the guns join the inventory at the profile's upgrade levels and are reached with next weapon (the holster
spots know the normal slots only); whether the cheats leave a mark on the save or progress is unknown (the harness always
restores `Saved\`); a launcher's class outside its missions may give nothing.
**Addendum (2026-10-01, round 36's report):** the game's switch weapon (`SwitchWeapon` -> `MOHAInventoryManager.SwitchWeapon`)
cycles only the slot weapons, so the given guns were unreachable. After the give, the host keeps the Xbox B (switch weapon)
from the game and sends the engine's `NextWeapon` instead, until the game reports a new pawn.

### D35. Round 38: the foregrip's trigger, the pistols' and bolt actions' grips, the fit's limits -- Decided 2026-10-01
The player's requests after round 36 ("all of the reloads for weapons are functional"):
- **The M12's foregrip holds the gun without pumping it** (`[Weapon] PumpTrigger=1`): the pump is taken only while the
  off hand's trigger is squeezed (0.6 to take it, kept above 0.4); without it the foregrip is the normal two-handed hold.
  The player chose the off hand's trigger (asked: the gun hand's trigger fires).
- **The MP40 works alike** (`[Weapon] ForeGrabTrigger=1`): on a `GrabTrigger` gun, holding the foregrip and squeezing that
  hand's trigger takes the magazine (within 3 x the grab ring's radius: the MP40's magazine is about 15 cm below its
  foregrip point); the foregrip is let go, the hand holds the magazine.
- **The pistols' magazine grip snaps on**: the Colt's and the C96's grab grip is their own hold (the reload animation's
  insert pose; they had none, so the hand never closed on the magazine in the well), and the hold stays theirs.
- **The bolt actions' knob grip**: the K98's and Springfield's off hand on the knob is the game's right hand on it (the
  rechamber animation, frame 12) mirrored about the knob's plane; drawn only while the off hand holds the bolt
  (`reloadFlags` bit 6, no layout change), so an open bolt let go leaves the hand free.
- **The gun fit's aim line** goes to +-200 cm (was +-30; 2 cm steps past 30): the Panzerschreck's aim needed more.
- **Foregrip right / left** in the gun fit (+-40 cm; the 9th value of `[GunFit]`, mirrored in left-hand mode): the M18's
  foregrip to the left.
**Why:** the player's requests; the switches are on by default because the simulator proved them (`feat1`-`feat4`).
**Costs:** [H] -- the squeeze while holding the foregrip (a two-handed aim with the trigger held is the pump, not a hold);
the MP40's reach from the foregrip to the magazine; the pistols' grip is the animation's, not hand-made; the knob grip is
mirrored, not the game's own left hand (the game has none).
**Tried:** the MP40's hold borrowed for the pistols, moved by the difference of the grab points: a translation only, it put
the held magazine 16 cm from the hand and turned 65 deg (the magazine bones' axes differ); dropped.
**Addendum (round 38's report):** the M12, the MP40, the C96, the Springfield and the M18 passed. The Colt takes the C96's
magazine hold for both the grab and the hold, carried through the gun frame (the hand on the C96's seated magazine,
moved from its grab point to the Colt's and turned by the angle between the two MagOut directions). The knob grips: the
player had the rifles mixed up -- the pose they liked was the K98's (round 38's, unchanged), and the Springfield takes it
(moved by the difference of the Knob points; both bolt bones are the mesh's axes at rest), turned on 33 deg about the
bolt's axis through the knob for its smaller lift (60 vs 93 deg), so the lifted bolt -- the pull back -- is held as the
K98's is.

### D36. A launcher's rocket starts on the aim line -- Decided 2026-10-01 (round 38's report)
`[Aim] LauncherFromGun=1` (with `ShotFromGun`): each frame, the player's projectile weapon (fire mode 0 `EWFT_Projectile`,
not a grenade) gets `EALAWeapon.PhysicalStartFireOverride` = where the aim ray starts, unless something stands between
the eye and it. `ProjectileFire` spawns the rocket there instead of `GetPhysicalFireStartLoc` (the Panzerschreck's and
M18's `GetBarrelPosition`: the game's own first-person gun, beside the head), and its aim, from the game's trace (already
run from the gun along the ray), is the ray itself.
**Why:** the player: "the Panzerschreck's missile comes from beside the player and adjustments don't seem to take or maybe
the aim changes at distance" -- the rocket flew from beside the head towards the dot's point, crossing the aim line only
there, so no aim-line offset could fix it (the player had pushed it to 200 cm left, 52 up). The rocket flies straight
(`MOHAProj_Rocket` is PHYS_Projectile): no drop to allow for.
**Costs:** [H] -- the rocket leaves from the aim line's start (at the hand, on the tube's line once the fit is right), not
the tube's mouth; a fit with a large aim-line offset now moves the rocket's start with it (the player's Panzerschreck fit
needs "Reset this gun").

### D37. The parachute: the landing's camera left out, the harness not in the hand -- Decided 2026-10-01
`[Camera] SteadyLanding=1`: through the parachute landing (CurrentActivity 41 CONTROLLED_LANDING, the roll; 42
REMOVE_GEAR, getting up) the view is held at the pawn's standing eye (Location + BaseEyeHeight) facing the controller's
yaw -- at once on the touchdown frame, eased back to the game's camera over 0.25 s when the landing ends (where the two
meet: 160.0 against 161.0 cm). The head still turns and moves the view. And only a weapon's attachment (a
`WeaponAttachment`: every gun, grenade and the demo charge) is put in the gun hand: while parachuting the newest
first-person part was the `MOHAParachuteActor`'s harness, which the hand carried with the arms; now the game draws them.
**Why:** the player (after round 39): "While the camera no longer goes underground, it still freaks out in the same way.
The chest of the character is held like a gun in the right hand and moves with it." MinEyeHeight (D26) only floored the
roll at 60 cm; the roll still dropped the view 1 m and turned it.
**Costs:** [H] -- none of the landing's motion is seen (a comfort choice; `SteadyLanding=0` gives the game's, floored);
the arms' gear-removal animation plays in front of a still view; while parachuting the arms and harness are where the
game puts them, not following the controllers.
**Addendum (round 40's report: "now that the chest is not held like a weapon it is back to the double vision effect";
"the body visibly contorts around you"):** first-person parts with no gun in the hand were left to the game's own
transform -- the flat-screen view-model FOV applied per eye, seen double. They are now drawn in true 3D with no hands
(`viewmodel::DrawWithoutHands`: the arm IK and the reload stand down): while parachuting where the game puts them; during
the held landing re-based from the game's tumbling camera onto the held view (d = inverse(game camera) * held, level),
so the body stays in front of you as the flat game shows it instead of rolling around the still view.

### D38. A barrel the game points off the view is turned onto the controller ([BarrelDir]) -- Decided 2026-10-01
The game's own pose points every gun's barrel (mesh +Z) exactly along the camera's forward -- except the Panzerschreck,
whose tube on the right shoulder is turned 12.9 deg left and 3.8 deg up (towards the flat screen's crosshair). A gun in
`[BarrelDir]` (its barrel direction in the camera frame) is drawn turned about the fit's grip point so the barrel runs
along the controller, parallel to the aim line. The player's Panzerschreck aim line set to where the turned tube's axis
lies for their grip: up 7.5, right -0.5 (from up 46, right -128; backed up).
**Why:** the player: "the further away I aim the more to the right the red dot goes. Missile fires from left side of the
gun now." -- the aim line ran along the controller and the tube 13 deg off it, so no offset could put the line on the tube
at every distance (and the rocket, from the line's start, left beside the tube).
**Costs:** [H] -- the tube sits 13 deg differently in the hand than before (turned about the grip); a measured constant,
not live (an animation that turns the tube still turns it).

### D39. Once landed, the parachuting body is hidden -- Decided 2026-10-01 (round 41's report)
`[Weapon] LandingBody=0`: while the landing's view is held (D37), the first-person body the game shows for the airdrop
(MOHAPlayerController's AirDropLanding / AirDropLanded states call `RenderBody(true)`: FPArms material 1 -- legs, torso,
gear) is hidden again with the pawn's own `RenderBody 0`, as in play; the arms stay. `RenderBody(false)` keeps the
material it hides in `BodyMatInst`, so the body's own material (read after the first call) is put back after the landing
(and for 10 s after, as the game's own EndState call can come later) -- otherwise the next airdrop or briefing would
show no body.
**Why:** the player: "Once landed, could the player body appear instead of the parachuting body. It moves around and
looks strange."
**Costs:** [H] -- the arms still play the landing's brace and gear removal for ~3 s before the gun comes up;
`LandingBody=1` gives the game's body back.

### D40. The off-hand grenade, Phase 1: take, pin, cook and throw with the gun in hand -- Decided 2026-10-02
`[OffHand] Grenade` (shipped 0; the menu's Weapons tab "Off-hand grenade" is the player's, saved in their ini): with a
gun in the gun hand, the off hand's grip at a grenade holster (`[Holsters]` LeftHip=SwitchGrenade, or a
SwitchFragGrenade / SwitchGammon / SwitchStick spot) takes a grenade into that hand (TAKE, the pin in; drawn there,
`Carrier=1`); its trigger pulls the pin (PIN); a second squeeze lets the spoon go (COOK: the fuse burns -- the game
keeps the clock in game time, so the game's pause stops it -- and the controller ticks; held to the end it goes off in
the hand, the game's own rule); letting go of the grip throws it with the hand's speed (x `ThrowScale` 2.2, at most
`MaxHandSpeed` 12 m/s; under `MinThrowSpeed` 1 m/s it is tossed the game's gentlest way along the view,
`SlowRelease=toss`), or puts it back while the pin is in (PUT BACK: nothing used). `Pin=auto` pulls the pin at the take;
`Cook=pin` starts the fuse at the pin, `off` at the throw. A grenade is counted out only when it flies. The host owns
the interaction (src/host/offhand.cpp: none / held / armed / cooking) and sends ordered events through shared block v20;
the game (src/mohavr/offhand.cpp) executes them through the grenade weapon's own `SpawnProjectile` (ENGINE-NOTES 5bb)
and publishes the counts, whether a take can happen, whether one held may stay, and its own state (the host takes the
game's after two disagreeing polls).
- An off-hand press at a grenade holster is the off-hand grenade's whenever it is switched on, the game's side is alive
  and a gun is in the other hand: a take, or a refusal (a 60 ms pulse) when a take can't happen now -- the landing, a
  weapon switch, a cinematic, weapons disabled, a mounted gun, the HellBox, none left. Never the holster's own draw
  then, which would put the gun in the off hand (nade3: a press during the landing did). Switched off, with the game's
  side quiet or no gun in the other hand, the holster draws as before.
- While one is held: the off trigger is kept from the game (a pin pull isn't the aim), and Xbox RB (the game's own
  grenade switch: the controller's X) too -- each until let go, also after the hold; a trigger squeezed at all (above
  0.15) when the hold starts or a freeze ends must be let go first (a fist closing on the grab, a finger trailing it);
  the gun hand at a grenade holster is refused, at a gun holster it switches guns (the hold stays; a switch to a grenade
  or the HellBox ends it); an off-grip press after a freeze is the grenade's; the foregrip's ring and pulse and the
  reload's grab rings are hidden; the menu's Gun hand waits.
- Frozen while a menu is open or the off hand's grip action sleeps (a sleeping controller, the dashboard); let go
  meanwhile, it goes back with the pin in or the spoon on, and is tossed once cooking. Opening the MOHAVR menu (it
  doesn't pause the game) tosses a cooking grenade -- not over the game's own pause menu, which stops the fuse. Let go
  while the hand isn't tracked (a fast overhand wind-up), it flies with the last tracked velocity from the last tracked
  point (none after 0.25 s: tossed).
- The game making it unavailable while held (a ladder, a cinematic, death) puts it back, or tosses a cooking one -- a
  live grenade is never silently removed (a weapon destroyed with its inventory isn't touched: the hold just ends). The
  toss goes along the view's heading, pitched from the horizon to 45 degrees (looking down at the hand doesn't aim it at
  the feet) plus the weapon's DirectionOffset; its first 2 m are traced (through triggers, as bullets go): blocked, 30
  degrees higher; blocked again, the hand's own velocity (a slow release's; a forced toss has none and drops where the
  hand is).
- The game's side runs no script calls while the switch is off and nothing is held (rule 7). The grenade is drawn in the
  hand only with the arm bake (`[Weapon] ArmIK=1`, `ViewModel=2`), which places it.
**Why:** the player (2026-10-02): "Being able to grab a grenade with the off hand and throw it without unequipping your
gun would be very immersive." `OFFHAND-DESIGN.md` (the research and the spikes S1, S2) says how; this is its Phase 1,
with S2's carrier so the grenade is seen in the hand. An adversarial review (four reviewers, a skeptic each, a
completeness critic: 23 of 25 findings confirmed) and a second pass on its fixes (5 more confirmed) shaped the rules
above.
**Costs:** [H] -- the hand stays open around the grenade (the fingers' grip: Phase 2); no pin or spoon sounds (Phase 4);
`Throw=trigger`, `Estimator=peak`, `Spot=chest` not yet (OFFHAND-DESIGN 8, 10). `Carrier` ships on (the design had it
off until Phase 3): S2 and nade5 show it in the simulator. The game cooks every throw of its own from the pin pull; here
the fuse starts at the spoon (`Cook=pin` for the game's way).

### D41. The off-hand pistol, Phase 1: draw, fire and holster with the gun in hand -- Decided 2026-10-02
`[OffHand] Pistol` (shipped 0; the menu's Weapons tab "Off-hand pistol" is the player's, saved in their ini). With a
weapon in the gun hand, the off hand's grip at a pistol holster (a holster whose command is SwitchPistol: the shipped
RightHip) draws the holstered pistol into that hand (DRAW); `PistolHold=toggle` (shipped; the player chose "click")
keeps it out without the grip, and a squeeze at any holster puts it back (HOLSTER); `grip` holds it while the grip is
held. Its trigger fires one round per pull (SHOT, with the off line of that moment; the game drops a pull sooner than
the pistol's own RefireCheckTime, in game time), the C96 at its 712 level fires while the trigger stays held, an empty
pistol clicks. Back in the holster it refills after the pistol's own ReloadInterval[0] in game time
(`PistolRefill=game`; Colt 1.5 s, C96 1.75 s at level 2); drawn sooner, it keeps its count (`instant`, `off`). A second
red dot sits on its line (`PistolDot=1`, with the menu's Red dot). The pistol is the inventory manager's PistolWeapon,
or the other pistol of a Colt + C96 pair when one of them is in the gun hand. The host owns the interaction
(src/host/offpistol.cpp: none / held) and sends ordered events through shared block v21 (the SHOT carries the off line
at the pull); the game (src/mohavr/offpistol.cpp) executes them through the layer below the game's fire states
(ENGINE-NOTES 5be), draws the pistol in the off hand (5bf), and publishes the pistol a draw gets, whether a draw can
happen, whether one held may stay, its clip and its state (the host takes the game's after two disagreeing polls).
- The shot: the bullets' own native trace from the off line's start (past anything it starts inside; from the eye at the
  line's aim point when something stands between the eye and the gun: D12's rule), ProcessInstantHit per impact with
  Pawn.Weapon the pistol for the damage (its kills and experience: `PistolCredit=pistol`), the stimuli, the stats, a
  direct AmmoCount write, the report at the muzzle. The gun in hand, its state, PendingFire, FlashCount and ammo are
  never written. At the draw the save's upgrade level is applied if the pistol is behind (`PistolUpgrades=1`: a C96
  given at level -1 fires as the save's level 2), and the shared magnum mix is put right for the weapon in hand.
- An off-hand press at a pistol holster is the off-hand pistol's whenever it is switched on, the game's side is alive
  and the gun hand is tracked: a draw, or a refusal (a 60 ms pulse) when a draw can't happen now -- the landing, a
  weapon switch, a cinematic, weapons disabled, a mounted gun, the HellBox, a grenade in the off hand, the only pistol
  in the gun hand. Never the holster's own SwitchPistol then (nade3's rule).
- While it is out: the off trigger is kept from the game (until let go); the off grip's presses are the pistol's (a
  click at a holster puts it back, elsewhere nothing); the foregrip and the reload's spots are out of reach and their
  rings and pulses hidden; the gun hand at a pistol holster is refused; the menu's Gun hand waits; the game's switch
  weapon (Xbox B: the controller's Y), when it would take the held pistol (from the secondary; from the primary with no
  secondary; from a grenade back to it), is turned into SwitchPrimary (`PistolKeep=1`) -- the long gun changes, the
  pistol stays. X (the game's grenade switch) works: a grenade in the gun hand, the pistol kept.
- Frozen (no shots) while a menu is open, the off hand's grip action sleeps or the off hand isn't really tracked (a shot
  from a held pose would aim wrong); a pull already under way when it is drawn or a freeze ends must be let go first.
- The game ends the hold when the pistol is gone (a death), when a switch takes it to the gun hand, or when it won't let
  it stay for two frames (put back, with its refill). A new pawn drops everything. Switched off with nothing held or
  due, the game's side makes no script calls (rule 7).
**Why:** the player (2026-10-02): "Is it possible to build similar system for using the pistol with the off hand?", then
"1. Both 2. Add chest holster, add option in menu to decide what is in each holster. 3. Click 4. Yes and yes 5. It is
unbalanced but it is fun so I don't mind." `OFFPISTOL-DESIGN.md` (the research and the spikes S1, S2) says how; this is
its Phase 1 with the player's choices (click, refill, a second dot). The review's rules (ENGINE-NOTES 5bg) are part of
it. [H] round 44 passed.
**Costs:** [H] -- no slide, hammer, flash, brass or kick yet (Phase 2); the C96's buttstock and box magazine follow its
upgrade level only as far as the bone names go (a capture of the main C96 at each level is still to compare); two
pistols (the same pistol twinned) and the chest holster with the per-holster menu are the next steps. The long gun is
one-handed while it is out (the physical trade every dual-wield game makes).

### D42. A chest holster, and what each holster holds is the player's -- Decided 2026-10-02
A fifth holster spot, `Chest` (shipped `[Holsters] Chest=SwitchPistol`, `ChestSpot=0 -34 10 12`: cm from the head, right,
up, forward, radius), the off-hand pistol's cross-draw. The menu's Holsters page gains **Holds** for the selected holster:
primary, secondary, pistol, grenade, frag grenade, Gammon bomb, stick grenade, reload or nothing, saved in the player's ini
(`[Holsters] <Name>` = the game command, or none) on top of the shipped one; Reset this spot puts back both the place and
the contents. An empty holster's ring shows only on that page, so it can be placed. The off-hand pistol and grenade
follow the contents (a pistol holster draws the off-hand pistol, a grenade holster the off-hand grenade).
- Only a draw (a Switch command) makes the pressing hand the gun hand: a holster may run Reload.
- The off hand at the foregrip and a holster at once (the chest and a long gun at low ready): the closer centre wins.
- A command the player wrote into the ini and the menu doesn't list is shown as it is; left goes to "nothing", right to
  "primary".
**Why:** the player (2026-10-02): "Add chest holster, add option in menu to decide what is in each holster." A review
(one reviewer, a skeptic: 3 of 3 confirmed) set the three rules above.

### D43. The off-hand grenade held as the gun hand holds it, and a click hold -- Decided 2026-10-02 (round 43)
- **Where and how it is held.** The grenade in the off hand is placed and posed as the gun hand holds that type, mirrored.
  Each type's mesh pose at the gun hand's idle (viewmodel's camera-frame log) and the type's fit (the player's
  `[GunFit]`, as the gun hand uses) give its place on the off controller: `carrier::MirroredHold`, the pistol's rule
  generalised. The hand closes on it with the game's own grip from each type's idle (grenademkiia / gammongrenade /
  stickgrenade_idle frame 0), mirrored by tools/reload_grips.py into the rows `offnade`. While one is drawn the arms take
  the free hand, whatever FreeOffHand says.
- **`[OffHand] GrenadeHold`** (shipped `grip`; the menu's Weapons tab "Grenade hold", the player's):
  - `grip` is as before;
  - `click`: a click at a grenade holster takes it and it stays in the hand. The trigger pulls the pin and a second pull
    cooks. Squeeze the grip, swing and let go to throw (a slow release is lobbed). A click at any holster puts it back
    while the pin is in.
**Why:** the player (round 43): "add option for grenade to either be held with grip or triggered with grip and put away
with another grip to the holster", "The grenade appears above left hand, can position and pose match main hand grenades
for each type." The throw by squeeze-and-release was their choice.

### D44. The gun hand's grenades by pin, cook and grip -- Decided 2026-10-02 (round 43)
`[Weapon] GrenadePin=1` (shipped on, proven in the simulator; the menu's Weapons tab "Hand grenades", the player's). A
grenade in the gun hand works as the off hand's does:
- its trigger pulls the pin and a second pull cooks;
- squeeze the gun hand's grip, swing and let go to throw it with the hand's speed (a slow release is lobbed);
- the game's own throw never starts (that trigger is kept from the game while a grenade is in the gun hand).

What happens if it leaves the hand:

| It leaves the hand... | Result |
|---|---|
| with the pin in | nothing |
| armed (pin out, not cooking) | goes back unused |
| cooking | tossed |
| held to the end of the fuse | goes off in the hand |

After the last one the gun hand switches to the last gun, as the game's own throw does.

The host runs a second grenade state machine on the gun hand (OffHandGrenade's main mode: no take, the hold comes with the
weapon in hand); its events carry kNadeMain (shared block v22, no layout change), and the game launches from the weapon in
hand through the same SpawnProjectile path.
**Why:** the player (round 43): "Arming the grenade with trigger is good, add that to main hand grenades", "[cooking] Works add
to main hand grenades"; the grip throw was their choice. The review of D43 also set: a click or gun-hand throw squeeze under
way ends with a freeze (the armed grenade stays; cooking keeps its toss), and the foregrip-versus-holster rule only while the
foregrip can be taken.

### D45. Two pistols: the gun hand's own pistol twinned -- Decided 2026-10-02
`[OffHand] PistolPair=1` (shipped on, proven in the simulator). With a pistol in the gun hand and no other one carried, the
off hand at a pistol holster draws its twin. It is the same object as the gun hand's pistol, so nothing new enters the
inventory, the saves or the weapon cycle.
- The twin's rounds are a count the mod keeps; the object's AmmoCount stays the gun hand's (its HUD, its reload). The twin
  starts full and refills in the holster after the reload time.
- It fires through the same path: no credit swap is needed (it is already the weapon in hand), and the pistol's fire mode
  is put back after each shot.
- It goes back when the gun hand puts its pistol away.
- With a Colt and a C96, the off hand still draws the other pistol (D41).
**Why:** the player (2026-10-02), asked "Rifle plus a pistol in the off hand, or two pistols as well?": "Both".

**The reviews of D44 and D45** (5 and 2 of 3 confirmed). D44 (the gun hand's grenade):
- its hold no longer counts as "a grenade in the off hand": the off-hand pistol stays out;
- the last grenade's switch never goes to the off hand's pistol;
- a switch of grenade type while the pin is out puts it back (cooking: tossed), and a COOK on a grenade no longer in hand
  is refused;
- the game publishes whether the gun hand's grenade may stay (nadeCaps bit5: a ladder, a mounted gun, a cinematic put it
  back or toss it);
- no gun-hand change while it is live;
- known: the trigger mask can lag a fresh grenade by up to 250 ms (the weapon key's check).

D45 (the twin): the fire mode is put back on a failed trace too, and any weapon switch of the gun hand ends the twin at
once. The off-hand grenade and pistol ship on (rounds 43 and 44 passed).

### D46. The pouch reload: a hand holding a gun grips the ammo pouch -- Decided 2026-10-02
`[Hands] PouchReload=1` (shipped on, proven in the simulator; the menu's Weapons tab "Pouch reload", the player's). A grip at
the ammo pouch (`[Holsters] MagPouchSpot`, the middle of the belt) reloads at once, with no animation:
- by the gun hand with a gun (not a grenade), the gun's clip is topped up from its reserve (owed rounds first) by a direct
  write, the low-ammo mix follows, and a converted gun plays its magazine-in cue. The manual reload sees its clip rise
  without it (magazine in, ready: also after a dropped magazine, a bolt or a pump);
- by the off hand holding the pistol (or its twin), the pistol is refilled and stays in the hand.

The pouch ring shows near a hand while a gun is in the gun hand. A press there comes before every other use of that hand's
grip. Round 45's answers: the chest spot is right; the click hold is the player's choice (`GrenadeHold=click` now ships);
hand grenades and the grenade pose pass; the off-hand pistol lacks its flash and slide.
**Why:** the player (2026-10-02): "when a hand with a gun equipped grips the ammo holster, it automatically reloads. No
animation, just an instant reload." -- "Make it a toggle option in menu."

### D47. The off-hand pistol's slide and muzzle flash -- Decided 2026-10-02 (round 45)
`[OffHand] PistolSlide=1` and `PistolFlash=1` (both shipped on, proven in the simulator).
- **The slide:** the Colt's `gunSlide` (the C96's `Bolt`) on the drawn clone moves back on each shot: back in 20 ms, held
  40 ms, forward over 70 ms. The distance is the one the game's own fire animations use. It stays back while the held
  pistol (or its twin) is empty, and goes forward when it is refilled (holster or pouch). It is a bone fix in the carrier's
  bake, like the C96's clip.
- **The flash:** the pistol's own first-person flash template (`1911a_muzzleflash_FP`, `c96_muzzleflash_FP`) fires at the
  drawn muzzle along the off line on each shot. Its component is minted by the game's own
  `SmallArmsAttachment.InitHitspangPSC` on the gun hand's attachment, with an absolute transform, and is remade with the
  next attachment. muzzle.cpp's hook leaves it alone. A grenade in the gun hand gives no flash (no SmallArmsAttachment).
- `Debug.MuzzleFreeze` now covers this flash too (`muzzle::ArmFreeze`).
**Why:** round 45, answer 5: "No, just the lack of flash and slide back on the off hand pistol."

**The review** (2 of 6 confirmed):
- The flash's component is forgotten at the first Draw after the gun hand's attachment changes, which destroys it. Before
  this, a purge could recycle the address and the next off shot could write to another object.
- The flash's distance along the off line is recomputed with every placement: a fit change while the pistol is held, and
  the fit's angle.

Also fixed, though rated harmless: the slide bone is forgotten with the carrier, and a new shot starts the slide from
where it is, so the C96's full auto doesn't snap it forward.

### D48. The off-hand pistol's brass and kick -- Decided 2026-10-02 (round 46)
`[OffHand] PistolBrass=1` and `PistolKick=1` (both shipped on, proven in the simulator).
- **The kick** is the game's own pistol fire animation replayed: the arms' `colt45_fire` / `mauser_fire` move the gun mesh
  (RightProp) against the camera, which is exactly the kick the gun hand's drawn pistol shows (viewmodel moves the whole
  camera frame onto the controller).
  - `tools/pistol_kick.py` bakes it per frame, mirrored into the left hand as the hold is, into `pistol_kick.inc`: the
    Colt flips 21.8 deg, the one-handed C96 26 deg, both at 67 ms, and back about 6 units.
  - It moves the drawn pistol and the hand on it together; the aim line and its dot don't move.
  - It fades out from 0.30 to 0.45 s (the game blends the fire back into its idle). A shot while the gun is still
    rising leaves it; a later one rejoins the rise at the same angle, so the 712's full auto holds the gun up.
  - `PistolKick` scales it (0 none .. 1 the game's).
- **The brass:** the pistol's own `ShellEject` template (DefaultWeapon.ini's `ShellEjectParticleTemplate`) at the mesh's
  eject socket (`ShellEject` on `tag_eject`), on a second component minted like the flash's. The hold is two reflections
  (the mesh's and the controller's), so the drawn pistol is not mirrored and the casings leave its right side, as from
  the gun hand.
**The review** (4 of 5 confirmed):
- The flash is now at the drawn, kicked muzzle along the drawn barrel (it was on the un-kicked off line, off the gun on
  follow-up shots). The off line is still used when the pistol isn't drawn in the hand.
- In left-hand mode the brass, and now the flash, go through the draw mirror as the drawn pistol does (they were at its
  mirror-world spot).
- A shot that comes while the gun is still up blends the whole pose (rotation and move) into the rise. Before, it matched
  the angle alone: a 4-unit, 7-deg snap.

**Why:** round 46, answer 4: "It has no brass or recoil." Round 46's other answers: the pouch reload works with both
hands and the pouch is where they reach; the slide and the flash are good.

### D49. Physical melee: the swing of the gun does the game's melee -- Decided 2026-10-03
`[Melee] Physical=1` (shipped on, proven in the simulator; the menu's Weapons tab "Physical melee", the player's).
- **What strikes:**
  - a long gun's butt plate;
  - a pistol's grip bottom, or the C96's shoulder stock;
  - the M12's bayonet at level 2, thrust or slash.
  The strike does the game's own melee: `TakeDamage` with the weapon's melee damage type, impulse and the hit bone's
  multiplier, then the attachment's melee impact effects. The weapon never enters its melee state: no animation, no
  lockout.
- **Damage:**
  - butt and grip: the weapon's base melee damage (50: three torso hits, a head hit kills);
  - the bayonet: the upgrade's 200;
  - sprinting: the game's charge kill.
  A kill is a melee kill for the gun in hand (the stats, the XP).
- **Speed** is measured on the host's gun pose in the room and against the head's heading, through levers taken while
  the gun is quiet. A stroke counts only when it is one in both frames. Walking, turning, a glance or a duck, the game's
  kick and tracking jumps never count as a swing.
  - Butt or grip: 3 m/s with the hand at 1.5.
  - A bayonet thrust: the hand along the barrel at 2.5 m/s, 15 cm, not turning.
  - A bayonet slash: the tip at 8 m/s across the blade, the hand at 2.5.
- **Contact** is the drawn gun's strike points swept through the world with the bullets' collision. The game's eye must
  see the hand and the hand the contact.
- **Who and what takes it:**
  - allies (the game's own team rule), the dead and the invincible are left alone;
  - props take the game's damage only if meant for melee (the Flakturm's vent covers, physics props);
  - the rest of the world shows the impact effect and a short pulse, and doesn't spend the swing.
- **Rate:** one hit per swing; the weapon's re-melee interval after a hit; 0.5 s per soldier.
- **Feedback:** the host pulses the gun hand (both hands two-handed) per strike, through shared block v23 (meleeOn,
  meleeHits, meleePower, meleeKind).
- **What stays:** the right stick click stays the game's melee (the launchers have only it; the MP40's "Dagger" is a knife
  in the game's left hand, not on the gun, so it stays on the button).
- **The design and the critique:** MELEE-DESIGN.md. A three-lens critique of the first draft found 13 defects, all fixed
  before the tests: the levers, the bayonet gates, props, the world, body motion, spikes, tracking, the clocks, entry from
  inside a body, snap turns, effects after a kill, the menu's room and the pulse merge.
- **Two code reviews** (4 of 6, then 7 of 8 confirmed; all fixed; MELEE-DESIGN 5). The first:
  - the busy bit was the pouch's "magazine out", which is a bolt gun's resting state, so the Kar98k, the Springfield and
    a fired M12 never struck. It is now the manual reload working the gun (`Reload::GunHandBusy`);
  - a glance or a duck with the gun still could arm a strike. Each gate now passes in both frames;
  - the levers were taken from the raise's first frame. They now come only from a quiet gun;
  - physics props now count only with their impulse on, and destructible props don't.

  The second:
  - busy is now only the reload under way: not a clip the game threw out, an empty reserve, a hold left from the last
    gun, or a foregrip just held (`PumpTrigger=0`);
  - a draw by the other hand gets the 0.4 s hold-off;
  - a tracking step arms nothing: the newest sample alone must move at half the gate too. The jump test now covers the
    foregrip hand and the gun's turn.
**Why:** the player (2026-10-03): "In game with most weapons clicking right stick whacks enemies with the butt of the gun.
Can the motion of hitting with the butt of the gun do the melee damage? If this system can be worked out, apply it for
special cases, such as upgraded guns that have bayonets." 

### D50. Scopes you raise to your eye: a third view through the drawn eyepiece -- Decided 2026-10-03
`[Scope] Enable=1` (shipped on, proven in the simulator; the menu's Weapons tab "Scopes", the player's), `Zoom=real`
("Scope zoom": real or the game's), `TwoHands=1`. SCOPE-DESIGN.md.
- **What:** with both hands on a scoped gun (the Springfield, the G43 from level 1, the StG44 from level 2) and an eye just
  behind the eyepiece on its axis, that eye looks through the scope: a magnified view in the eyepiece, for that eye only,
  with the scope's reticle. No button, no overlay; the game's own scope state never runs.
- **How the view is made:** the stereo Draw's third player renders the scope view (its own view state, a square frustum,
  the HUD loop over the eyes only, the first-person parts shrunk) into a 512 px column taken from the eyes' width only
  while a scope is at an eye. Of the options researched (a crop of the eye image, a third view, an engine scene capture,
  a zoom of the eye's whole view) it is the only one at full resolution and in step with the eyes, on machinery the mod
  already proved; a crop is blurry and sees the scope's own tube, a scene capture has never run in this game, a whole-view
  zoom is a known sickness trigger.
- **Where:** each scope's tube from the gun meshes (tools/scope_points.py), carried by the live scope bone into the host's
  gun frame (the StG44's mount). The camera at the objective down the optical axis, zeroed to the bore (the StG44's tube
  is drawn 3.9 deg off its barrel); the reticle at the scope's zero (50 m) on the aim line.
- **The lens:** a one-eye quad on the drawn eyepiece, direction-mapped (parallax-free), with an exit-pupil shadow and the
  field stop's ring.
- **Magnification:** the real scopes' (2.5x, 4x) or the game's zoom on the turning stick.
- **Not covered:** the M18 (its sight is part of the body mesh).
- **The code review** (8 of 17 confirmed, all fixed; SCOPE-DESIGN 5): the lens a frame ahead of the drawn gun, the view's
  x truncated a pixel at some widths, a stale lens picture on raising, the render thread's column x, the geometry after
  a re-mount or a hand change, the lens mid-recentre.
**Why:** the player (2026-10-03): "I don't want scopes to be a button press that brings up an overlay. I'd like scopes to
feel natural, you bring them up to your eye and can see through them"; "Make both the game's value and realistic a toggle
in menu. Two hands needed to use scope."


### D51. The off-hand knife: the MP40's Dagger from a lower-back holster, with its own strikes -- Decided 2026-10-03
`[OffHand] Knife=1` (shipped on, proven in the simulator; the menu's Weapons tab "Off-hand knife", the player's),
`KnifeHold=toggle`, `KnifeGrip=forward`, `KnifeTilt=10`; `[Knife] Require=earned`, `Damage=150`; `[Holsters]
LowerBack=Knife`, `LowerBackSpot=0 -58 -22 16`. OFFKNIFE-DESIGN.md.
- **What:** once the Dagger is earned (the MP40's second upgrade), with a gun in the gun hand the off hand's grip at the
  lower back draws the knife; a press at any holster puts it back (or let go, with KnifeHold=grip). A stab along the blade
  or a slash across it into a soldier does the game's melee at the Dagger's 150; the off hand pulses.
- **The knife:** the class default MP40 attachment's KnifeMeshComponent (found with FindObject), cloned onto the arms as a
  third carrier the arm bake draws in the off hand -- no MP40 needs to be carried.
- **The hold, level-triggered:** the host holds whether it is held (knifeFlags in the view seqlock), the game draws or
  sheathes to match and publishes whether it can (shared block v25). The knife has no state to carry, so no event ring
  (the pistol's design, A.3, was larger than needed).
- **The strikes:** physical melee's per-hand state became a Channel; the knife is a second channel on the off hand's pose
  with the bayonet's thrust / slash estimate at a hand-held blade's speeds (stab 2 m/s, slash 4 m/s). The gun's channel is
  unchanged (its regressions identical). The knife strikes whether or not "Physical melee" is on (its own switch).
- **Holsters:** six now (the pouch moved to the 7th spot); the hand's holster is the one it is deepest in (distance over
  radius), not the list's last match -- the lower back touches the left hip.
- **The code review** (7 findings confirmed, all fixed; OFFKNIFE-DESIGN 3): a draw impossible with FreeOffHand=0, a retry
  after the host's let-go, every squeeze holding strikes off, a shared pulse slot, the test command undone.
**Why:** the player (2026-10-03): "The mp40 has an upgrade that is a knife for its melee attack, can we make the knife an
off hand equip with melee functionality? Add a holster to lower back for it."


### D52. Round 50's follow-ups: the knife always available and adjustable, no button melee, each holster's ring -- Decided 2026-10-03
- **The knife is always available:** `[Knife] Require=any` (the new default; `earned` / `carried` stay as choices).
- **The knife's hold is the player's:** the menu's Weapons tab "Knife grip" sets the grip (forward or icepick) and moves
  (cm along the controller) and turns (degrees about the handle) the knife in the hand, saved in their ini ([OffHand]
  KnifeGrip, KnifeAdj). Shared block v26 (`knifeAdj[6]` at 2976, 3000 bytes).
- **The game's button melee is unmapped** (`[Controls] RS=none`): a swing is physical melee, the knife the off hand's.
- **Each holster's ring shows or hides on its own** (the Holsters page "Ring shown", [Holsters] <Name>Ring); every ring
  still shows while that page is open, so a hidden one can be found and moved.
**Why:** the player (round 50): "Crouch is good. Unbind melee from flick stick down, no longer needed. Knife needs hand
position adjustment. Make the knife always available, not gated behind mp40 upgrade." "Holsters need to be able to be
toggled visible individually."

### D53. The M18's scope: its Telescope M86C measured in the body mesh -- Decided 2026-10-03
`[Scope] M18=1` (shipped on, proven in the simulator; the menu's Scopes and Scope zoom cover it).
- **What:** the M18 looks through like the other scoped guns (two hands, the eye at the eyepiece): its telescope on the
  tube's left, 2.8x real (the Telescope M86C) or the game's zoom (40 deg; Enhanced Scope 30..58), with the game's own ring
  sight (US_M18_Scope_HUD, measured: a fine and heavy cross and four rings) as the lens's third reticle.
- **Where:** the telescope has no bone; tools/scope_points.py measures a part of a bone (a box in mesh space, the largest
  connected piece of its triangles, a wider top ring) and the eyepiece's glass (the lens equals the drawn 2.6 cm glass).
  The tube is parallel to the bore (0.000 deg), 9.0 u off it. The other rows regenerate byte-identically.
**Why:** the player (after round 50): "The M18 needs scope functionality." Research: work/research/m18scope.

### D54. A loaded action racked throws its live round out, spent -- Decided 2026-10-03
`[ManualReload] RackEject=1` (shipped on, proven in the simulator; the menu's Weapons tab "Rack ejects a round"),
`RackEjectKeep=0` (the menu's "Ejected round  lost / kept"). Revises RELOAD-DESIGN 0.5.2 and D22's "a loaded closed bolt
loses nothing", and D30's "a live shell stays (a press check loses nothing)".
- **Which guns:** only the closed-bolt actions that really extract a live round -- the Colt, the C96 (every level), the
  StG44, the G43 and the Garand on a full stroke of the slide / handle / op-rod; the K98 and the Springfield when the bolt
  is drawn back (controlled feed: a second stroke throws the round the first one fed); the M12 on a full pump with a live
  shell. The open-bolt Thompson, MP40 and BAR (the chamber is empty at rest), the M18 (no extractor) and the Panzerschreck
  throw nothing; nor does a gun in its rifle-grenade mode (not converted then).
- **When:** a Step 1 action at its arm point (RackArm 0.85, not a tug of a locked-back one): a new host event RACK BACK
  (11), sent only while the game reports a live round chambered that a stroke would throw (`reloadState` bit16); a bolt at
  BOLT BACK (the chamber is now tracked for bolts too); the pump at PUMP BACK. A partial pull, a tug, an empty gun, a spent
  case: nothing new (a spent case / hull leaves as before, no count change).
- **The count:** the weapon's own `ConsumeAmmo(0)` through ProcessEvent (the game's spent-round path: skipped in its
  upgrade sequence), a direct AmmoCount - 1 plus the low-ammo mix if it can't be called; only while the manual reload
  blocks the game's reload, after the shot detector (never taken for a shot). Kept: the round goes back to the reserve
  (its cap's overflow carried, as every return). The Garand racked out at its last round also throws its empty clip
  (its own `EjectClip`) with the ping: the magazine is out, the op-rod held back.
- **The visible round is a live round for every gun** (the player asked to see one; the game's shell meshes are all empty
  cases): a carrier -- a clone of a class-default attachment's WeaponMeshComponent (`FindObject`, the knife's way, D51),
  its Animations cleared, attached to the arms -- of which the arm bake draws only the round bone, on a ballistic fall from
  the drawn gun's ShellEject port (out to its right, RackRoundUp of that up, a little back, plus the port's own speed;
  tumbling RackRoundSpin; flat at the feet for RackRoundRest, then gone; two in flight, the oldest reused). The sources:
  each gun's own round bone (Colt `bullet`, G43 `bullet`, K98 `bullet2`, Springfield `bullet01`, M12 `shell`); the
  Garand's .30-06 from the Springfield's; the StG44's from the G43's at 0.6 its length; the C96's from the Colt's
  (x1.05 / 0.85: the MP40's 9 mm draws dark). A class not loaded in a level: the gun's own brass instead.
- **Shared block v27** with no layout change: event 11, `reloadFlags` bit7 (on) and bit8 (kept), `reloadState` bit16.
- **The code review's fixes (2026-10-03):** a stroke ends when the off hand lets the action go (`reloadFlags` bit6), so a
  stroke the host drops without a RACK (its abort, a gun change) doesn't eat the next one's round; the magazine taken out
  while the slide is held back after RACK BACK takes every round (the chamber is empty: no KeepChambered round); in
  left-hand mode the round lives in the real world (the port taken through the draw's mirror, the round's bake undoing
  the mirror it is drawn through), so a head moved or turned while it falls or lies doesn't move it; the menu's two
  items moved after "Reload spots" (the regression scripts' step counts to the earlier Weapons items stay valid; the tab
  holds up to 24). HEADSET-TESTS round 51.
**Why:** the player (after round 50): "Sliding back the bolt/slide and pumping the shotgun should eject a round visibly and
it should count as a round spent. Only for guns in which this would be accurate for." Research and its adversarial check:
work/research/rackeject/design.md (the brass-only Phase 1 for the StG44, C96 and Garand dropped for the carrier, at the
check's and the lead's call).
**Costs:** a bolt or pump worked by habit now costs a round; the M12's action slide lock isn't modelled. Every ejected
round is a new component (garbage-collected after it is detached).

### D55. The HUD on the off hand's wrist, drawn once into a texture of the mod's own -- Decided 2026-10-03
`[HUD] Place=wrist` (shipped, proven in the simulator; the menu's new HUD tab switches wrist / screen live), `WristShow=look`,
`WristLayout=forearm`, `WristBacking=dim`, `WristScale=0.30`, `Redirect=1` (0: the hooks never installed). WRISTHUD-DESIGN.md.
- **How:** approach F of the research -- the game's HUD pass drawn once (the HUD loop cut to eye 0) into a 1280x720 render
  target of the mod's own, by binding it around each HUD batch's `FlushCommand::Execute` on the render thread (the canvas
  never binds a target; ENGINE-NOTES 5br), with premultiplied alpha forced by a `SetRenderState` filter (the game's canvas
  writes no alpha). The bridge copies it with each frame into a second shared ring (shared block v28, layout 3000 ->
  3864: `hudTexHandles`, `hudTexW/H`, `hudCaps`, `hudPlace`, `hudScreen`, `slotHud[3]`); the texture is cleared after each
  Present, so a frame without a pass shows nothing. Chosen over plan B (a permanent HUD column from the eyes' width: -13 %
  of each eye every frame, no alpha) because the W0 spike proved it inside its time box: every batch redirected, the
  eyes HUD-free, alpha, no flicker, Resets survived, frame time unchanged.
- **What goes where:** two panels on the off hand's wrist (the hand not holding the gun: the hands' live gun hand, so a
  cross-draw moves them; the menu's Gun hand until the hands run), facing up with the palm flat
  and face down -- health, the compass ("the minimap": the radar compass; the game's MiniMap never exists in single
  player) and the stance icon on the player's left; the weapon and grenade info (ammo, the icons, the exp bars, the level
  badges and kill medals while they show) on the right. Everything else (hit indicators, the grenade warning, objectives,
  notifications, prompts, the stopwatch, the letterbox / fade) stays head-locked: the same texture with the wrist
  elements cleared, on one quad where the screen panel is. The crops come from the HUD's live elements (reflection each
  pass, the live resolutionScale published; the icons bounded by the largest tiles), not from assumed layouts.
- **When:** looked at (the panels face the eyes within 55 deg and the head looks within 40 deg; fading) or always while
  they face the head (never seen from behind, mirrored; and not popping up while the off hand holds the foregrip unless
  looked at); hidden in menus, cutscenes, death, the off hand
  untracked; not hidden while it holds the knife, pistol or a grenade or works a reload. Placed from the pose the frame's
  arm was drawn with (they stay on the drawn sleeve).
- **Adjustable:** the HUD tab (HUD, Shows, Layout -- forearm across the chest / arm forward, Backing) and two pages: Wrist
  panels (which panel, along / across / out, size, tilt, reset; the panels always show while it is open) and Screen HUD
  (the screen panel's distance / size / height, now live from the host: `hudScreen`). All in the player's ini.
- **Safety:** the hooks' prologues (and the FlushCommand vtable's slot) are checked before install; a canvas matrix that
  isn't Draw's falls back to the screen panel for the session; the host publishes the wrist only once its HUD ring opened
  (else the game would draw its HUD into a texture nobody shows); no render target (a Reset) or no alpha filter (the
  `SetRenderState` slot outside a module, or the swap failing: the texture would have no coverage) -> the screen panel for
  that Draw. The host copies `slotHud` with `slotMeta` / `slotScope` before it acks the frame. Mid-recentre only the LOCAL
  panels are dropped (the head-locked rest stays). The menu writes only the key changed (the Screen HUD page included).
- **Proven** on the final build (after a code review's fixes; WRISTHUD-DESIGN 2 names the runs): W0 with two Resets and the
  pause menu, the gate both hands and both layouts (the panels' order along the arm asserted), always, the menu's pages
  (the across layout's offsets asserted along the arm), the rest quad, ten toggles, death, frame time in both places,
  scope3 / melee6 / melee9 / knife1, a harness cycle with the shipped defaults.
**Why:** the player (after round 50): "Move the hud to the off hand wrist. Health and minimap should appear on left of
wrist when palm is flat face down, weapon and grenade info on the right. Hud should be adjustable, position and size. Option
between on wrist and on screen." Research, its adversarial check and the W0 spike: work/research/wristhud/design.md.
**Costs:** one render-target bind per HUD batch (5 us a pass on the render thread) and a 3.7 MB GPU copy per frame (the
HUD's own draws now once instead of twice); ~15 MB of the game's address space (measured +1 MB virtual at gameplay); up to
three more quad layers; the panels draw over the gun or the arm in front of them (quads have no depth); the desktop mirror
shows no HUD on the wrist setting.

### D56. Release 0.8.0 with a setup program -- Decided 2026-10-05
- **What:** `dist\MOHAVR-0.8.0-Setup.exe`, an Inno Setup 6 installer (`installer\MOHAVR.iss`, built by
  `tools\package.ps1` beside the zip, which keeps the script installer). It keeps release\install.ps1's rules:
  - the game found through Steam (its uninstall entry for app 24840, then every library in libraryfolders.vdf), a folder
    without UnrealEngine3\Binaries\MOHA.exe refused;
  - a dinput8.dll that isn't MOHAVR's (no "MOHAVR-host.exe" string) never overwritten, nor removed on uninstall;
  - the game not running (install and uninstall);
  - an update whose shipped MOHAVR.ini differs keeps the old one as %LOCALAPPDATA%\MOHAVR\MOHAVR.ini.previous;
  - the player's settings never touched; the uninstaller kept out of the game's folder (ProgramData\MOHAVR\uninstall);
    the mod's logs removed with it.
  Administrator rights (a UAC prompt), the usual for Program Files; `/DTestBuild` builds a no-UAC copy for the tests.
- **The release:** version 0.8.0 (MOHAVR_VERSION), the README rewritten for today's controls and features, a GitHub
  release on the private repo with the setup and the zip.
- **Proven [S]:** work/research/tests/setup1.ps1 on fake game folders (not the game and another mod's dll refused with
  nothing written; a clean install byte-identical to the build; an update keeps the edited ini; the uninstaller leaves only
  the game's file; the player's settings unchanged), and the real game folder found by itself, installed and uninstalled
  back to tools\deploy.ps1's baseline.
**Why:** the player (2026-10-05): "Release latest version", "Build the installer for 0.8.0".

### D57. The game may use 4 GB: an optional large-address-aware flag in MOHA.exe -- Decided 2026-10-05 (the player's choice)
- **Why it's needed:** 0.8.0 crashed in the first mission on two PCs: `Present` failed with E_OUTOFMEMORY, then D3D9On12
  faulted in a copy. MOHA is 32-bit and not large address aware: 2 GB. Measured in Hus_M1_P at 2880x1620 (ENGINE-NOTES 5bs):
  - the VR path climbs from ~1.46 to ~1.75-1.86 GB within 4 minutes of the opening cutscene;
  - the unmodded game stays at ~1.4 GB;
  - the round-42 build (1 October) climbs the same way, so it was never 0.8.0's features;
  - the extra is the D3D9-on-D3D12 path: 16 private 32 MB reservations (512 MB, 176 MB committed) against the game's 5;
  - at the crash, 122 MB free, the largest block 20 MB.
- **What:** both installers offer "Let the game use up to 4 GB of memory", on by default.
  - It sets IMAGE_FILE_LARGE_ADDRESS_AWARE (0x20 at e_lfanew + 22) in `MOHA.exe`.
  - The original exe is kept first: setup in ProgramData\MOHAVR, the zip's script in %LOCALAPPDATA%\MOHAVR.
  - Only a flag the installer set is recorded. That flag is cleared on uninstall, or when the option is unticked on an update.
  - An exe already large address aware is left alone.
  - The mod logs at start whether it has 4 GB (`memory: MOHA.exe large address aware: yes/no`).
  - Steam's "verify files" restores the original exe; running setup again sets the flag again.
- **This revises standing rule 1** (never modify game files) for this one bit, at the player's request. D10 had chosen the
  64-bit host over patching the exe; the first mission now needs both. Rule 2 holds: it is still Steam's SteamStub-wrapped
  exe that runs.
- **Proven [S]:**
  - The flagged exe starts through Steam (SteamStub accepts it) and has 4095 MB.
  - Hus_M1_P ran 7 minutes past where both PCs crashed, with 2.2 GB free.
  - With `[Debug] ReserveLow=1500` forcing the game and the mod above 2 GB:
    - Hus_M1_P ran 5 minutes at 3.36 GB;
    - a harness cycle passed;
    - the StG44 was drawn and baked and a rack threw a live round, as without it;
    - the knife was drawn.
  - work/research/tests/setup2.ps1 and ziplaa.ps1: ticked, unticked, re-ticked and uninstalled restore the exe
    byte-identically; an already flagged exe is left alone.
**Why:** the player (2026-10-05), after the crash: "Make the optional step."

### D58. The EA app's copy of the game is supported: the same build, recognised by its wrapper -- Decided 2026-10-07
- **Why it can work:** the EA app sells the same compiled MOHA.exe as Steam (ENGINE-NOTES 1b): the same TimeDateStamp,
  section layout and `.rdata`; only the DRM wrapper differs (EA's OOA, which encrypts the code on disk, for SteamStub, which
  doesn't). Once `Activation.dll` has decrypted it, every address in `addresses.hpp` holds, so there is one address set,
  not two.
- **What:**
  - The build check knows both wrappers by the entry point. It accepts the EA header fields (SizeOfImage, CheckSum, entry)
    and still requires the same timestamp and all 39 signatures. The log names the store.
  - On the EA copy the mod loads while its imports are still being resolved (in table order), so the IAT hooks
    (Direct3DCreate9, GetCommandLineW for Render.ResX/ResY, XInputGetState) wait for the game's entry point: the OEP's
    `jmp __tmainCRTStartup` goes through a stub of the mod's (verified before written). Steam's path is unchanged.
  - `render_res` finds GetCommandLineW in the game's own import table (`kGameImportDirRva`) instead of the header's,
    which the EA copy points at the DRM's table. The same table for Steam.
  - Both installers find the game through the EA app too (after Steam). The setup program already runs as administrator.
    The zip's scripts say to run them as administrator when the folder (Program Files) refuses writes.
  - The setup program no longer defaults to a remembered folder that no longer holds the game. Only that folder is
    replaced, never one given with `/DIR` or typed. (A first version replaced any folder without the game: test 1's
    deliberately wrong `/DIR` installed into the real EA copy. It was put back byte-identical: the exe's flag cleared,
    the dll removed. The player's `MOHAVR.ini.previous`, a copy of an older shipped ini, was overwritten by test 4 with no
    backup to restore.)
  - The setup program repeats the folder checks (the game is there, no other mod's `dinput8.dll`) in `PrepareToInstall`,
    which runs also when an update skips the folder page (`DisableDirPage=auto`). Its message boxes are suppressible, so
    `/SUPPRESSMSGBOXES` test runs no longer stop on them.
  - The tools: `gamedir.txt` points at the EA copy on this PC (Steam's is uninstalled). `deploy.ps1` keeps its baseline
    per game folder. `harness.ps1` starts the EA copy directly and clicks through `moha_setup.exe` (Play, OK). The EA
    app drops the harness's arguments, so harness runs deploy with `Render.ResX=1920`, `Render.ResY=1080` (the mod adds
    `-windowed ResX ResY` itself). `laa.py` uses `gamedir.py`.
- **Rule 2 extended:** the mod runs against the original wrapped exe: Steam's SteamStub or the EA app's OOA, never an
  unwrapped one.
- **Proven [S]:** harness cycles on the EA copy (launcher clicked through, main menu, campaign, gameplay, clean quit, the
  player's data restored), with every hook installed and the host's OpenXR session at 90 Hz (899 new game frames of 900).
  With the 4 GB flag set by `laa.py`: a cycle passed and the mod saw 4095 MB; the exe was byte-identical after clearing it.
  The setup program (test build): work/research/tests/setup1.ps1 passes on fake folders (refusals with nothing written, a
  clean install, an update's `.previous`, the uninstall), with the real EA copy checked untouched after each case. Run
  without `/DIR`, it found the EA copy, installed, set the 4 GB flag, and uninstalled back to the deploy baseline with the
  original exe. Not yet proven: a headset session on the EA copy [H].
**Why:** the player (2026-10-07): "This is the directory of the EA store version of the game. Can we make it compatible
with the vr mod?"

### D59. The HP Reverb G2's controllers bound directly -- Decided 2026-10-07
- **Why:** a tester plays on a Reverb G2 through SteamVR with the Oasis driver (a native SteamVR headset since Windows
  dropped WMR). SteamVR's OpenXR runtime offers `XR_EXT_hp_mixed_reality_controller` (found in vrclient_x64.dll), and its
  G2 bindings name the controller `hpmotioncontroller`, so it likely reports the HP profile. The host bound only Touch and
  Index (plus the simple controller, menu only), which left the G2 to SteamVR's remapping of the Touch bindings.
- **What:** the host enables the extension when the runtime offers it. It binds `/interaction_profiles/hp/mixed_reality_controller`
  exactly as Touch, whose layout the G2 copies (X/Y, A/B, grip, trigger, stick with click, menu): the menu's actions and
  the whole gameplay pad. It logs whether the runtime offers the profile, and which profile each hand is bound as on
  every interaction-profile change (the line to read when a controller misbehaves). The README says so, and where to
  rebind under SteamVR.
- **Proven [S]:** the simulator doesn't offer the extension. The host doesn't enable it there and still binds Touch (logged
  "bound as /interaction_profiles/oculus/touch_controller"); harness cycle OK. The HP paths follow the extension's spec.
  **[H]:** the tester's G2 session (the log's "HP Reverb G2 controller profile: yes" and "bound as .../hp/mixed_reality_controller").
- **Also, the tools:** `deploy.ps1` refuses a folder that holds the player's own install (the setup's README or its
  uninstall entry for that folder). Before this, a test deploy took the player's 0.8.2 install for its own (the dll was
  byte-identical to the build) and undeploy removed its three files. `harness.ps1` polls for the host's exit instead of
  `WaitForExit`, which threw "Access is denied" once.
**Why:** the player (2026-10-07): "A tester is using Reverb G2 with Oasis drivers (Native SteamVR headset). Will it be
compatible?" -- "Do it".

### D60. The wrist as a menu button -- Decided 2026-10-07
- **Why:** the tester's Reverb G2 (D59) works, but its left menu button doesn't reach the game: SteamVR keeps it (its
  dashboard). Without it there is neither the MOHAVR menu (hold) nor the game's pause (tap). The player: "Lay palm flat to
  bring up hud, then hold X." Index users had the same gap: the menu's toggle was never bound for Index (no menu button).
- **What:** while the wrist HUD's gate is open (`WristHud::PanelsUp`: the off hand palm down, facing and looked at, or
  "always" facing), the off hand's lower face button (X; A in left-handed mode) works as the menu button does. Held for
  `MenuHoldSeconds` it opens the MOHAVR menu; a tap is the game's Start. While the MOHAVR menu is open, either closes it.
  The gate works whichever HUD place is chosen. A press that starts with the gate open (or the menu open) is kept from the
  game until let go (`Pad::SetWristMasked`: X's grenade). A press that starts with the gate closed is the game's as before.
  `[Controls] WristMenu` (1, shipped). `pad.BeginFrame` (the frame's test state) moved ahead of the menu input, so the
  wrist button and the pad's mapping read the same state in the same frame. Before this, a test press leaked to the game
  for one frame; real controllers were never affected. `PulseStart` now also uses this frame's time.
- **Proven [S]** (simulator, the EA copy, the wrist test pose): A, wrist up, hold X 1 s -> "MOHAVR menu opened", no
  weapon change. B, menu open, tap X -> closed (X held over the menu kept from the game). C, wrist up, tap X -> "the
  game's Start", the game's pause menu. D, looking away with the hand down, tap X -> the game's grenade, the gesture not
  engaged. **[H]:** HEADSET-TESTS round 53 (the tester's G2).
- **Also:** `deploy.ps1 -PlayerAgreed` deploys over the player's own install when they've said so (they reinstall after).
**Why:** the player (2026-10-07): "It worked for them, we need another way to open the mod menu. Lay palm flat to bring up
hud, then hold X."

### D61. Physical crouch: the game's stance follows the real head -- Decided 2026-10-08 (GOAL A1)
- **Why:** crouching for real lowered only the view; the pawn stayed standing (too tall for low cover) until the stick
  click. GOAL.md A1, from the feature review (2026-10-08).
- **What:** `[Controls] PhysicalCrouch` (shipped **0**: it changes how the game plays; GOAL rule 3), `CrouchDepth`
  0.40 m, and the menu's General tab ("Physical crouch", live to the game through `hdr->crouchMode`, shared block v29,
  no layout change).
  - The game side decides once per frame. The head's drop below the origin is checked against the line, with 10 cm of
    hysteresis. LOCAL has no floor, so the line is a drop in metres, not GOAL's "share of the eye height". The
    decision needs the game in gameplay: walking, alive, no menu, no cinematic, no landing, no ladder or mounted-gun
    state.
  - The game's stance (the collision height) is the truth. A toggle is asked only when it differs, one at a time
    (`crouchReqSeq`; the host pulses Xbox X, the game's own crouch), with a retry after 1.2 s. After three failures it
    waits for the head to cross the line again.
  - A stance change nobody asked for is the stick's: the stick has the stance until the head crosses the line. Going
    down with the game already crouched adopts the crouch as the head's.
  - While the crouch is the head's, the game's own crouch drop is added back to the camera (ENGINE-NOTES 5bt), so the
    eye is the real head. Without that, the drop would count twice.
- **Proven [S]** (the EA copy, the simulator's head moved by `sim_pose.py --y`):
  - head 0.50 m down: crouched, the eye **110.7 cm** above the feet; up: stood, 160.9;
  - a quick re-crouch: 110.7 again;
  - the stick: crouch 95.9; a later head crouch adopted (110.7) and stood with the head; a stick stand while low held
    until the head rose;
  - the pause menu: no request; backing out with the head low crouched at once;
  - the menu's off: no request.
  **[H]** HEADSET-TESTS round 54: does it trigger by accident (leaning in, picking things up, looking down)?

### D62. The comfort vignette -- Decided 2026-10-08 (GOAL A2)
- **Why:** comfort for stick locomotion. GOAL.md A2, from the feature review: the roadmap's M9 vignette was never built.
- **What:** `[Comfort] Vignette` (shipped **0**, comfort: GOAL rule 3; 1 light, 2 strong) and `VignetteFade` 0.2 s; the
  menu's General tab ("Vignette", saved in the player's ini). The host draws it (`vignette.cpp`):
  - a head-locked quad 1 m ahead and 4 m square, black, with premultiplied alpha rising from a clear centre to the edge
    (a smoothstep: light from 0.42 to 0.80 half-widths at 75 % at most, strong from 0.28 to 0.62 at full);
  - 16 pre-baked levels, copied into its swapchain only while shown;
  - layered right after the game's image, so the reticle, the scope, the wrist HUD, the rings and the menu stay above it.
  The signal (`Pad::Motion`) is the move stick's deflection or the smooth turn past XInput's usual 24 % dead zone, or a
  snap step for 0.3 s. Head motion doesn't count, and nothing counts in menus (the pad is neutral there).
- **Proven [S]** (the EA copy, `logs/shots/vig-*.png`): with strong, a 3 s walk (`pad_cmd.py --seq "ly=1 dur=3"`) logged
  "vignette: in (moving by stick)" then "out". The captures' edge brightness was 30.7 still, **3.3 moving** and 30.5 after;
  the centre stayed lit, in both eyes. The XR frame stayed 11.11 ms (0 of 900 late). **[H]** round 54: the strength and the
  fade.

### D63. Seated play -- Decided 2026-10-08 (GOAL A3)
- **Found:** most of seated play was already there. The game side takes its height origin from the first tracked head
  pose and again at every Recentre (the host's recentre keeps y; ENGINE-NOTES 5h). Sitting, then Recentre, makes the
  seated head the game's standing eye, and the menu's Height still offsets it. GOAL's "Calibrate seated" item is
  therefore the existing Recentre, not a second calibration. A saved offset wouldn't transfer between sessions anyway:
  LOCAL's origin moves with each session.
- **What's new:** `[Comfort] Seated` (shipped **0**) and the menu's General tab ("Seated", live through `crouchMode`
  bits 2-3, no layout change). Seated, physical crouch (D61) uses `[Controls] SeatedCrouchDepth` (0.25 m): from a
  chair the head can't drop 40 cm. The eye's height is logged a second after each new origin (the crouch's
  "settled" line). The README and the menu's note say to sit, then Recentre.
- **Proven [S]** (the EA copy, Seated=1, PhysicalCrouch=1):
  - sitting down mid-game (the head 0.5 m down) crouched on the seated line (expected: sitting looks like a crouch);
  - Recentre seated: the origin taken at 1.20 m, the game stood, the eye **160.9 cm** above the feet;
  - leaning 0.30 m from the chair crouched (the eye 130.8, the real head), and sitting up stood;
  - a jump: 711 ms in the air, the camera within 0.5 cm of the body, no crouch action.
  The landing's MinEyeHeight is unchanged: the compensation is 0 when standing. **[H]** round 54.

### D64. The runtime's capabilities in the host's log -- Decided 2026-10-08 (GOAL B1)
- **Why:** remote testers on other headsets and runtimes send logs. Their first questions are what the runtime offers
  and what it wants.
- **What:** at start the host logs:
  - every instance extension offered, in one line;
  - the system's name, vendor, tracking (orientation, position) and swapchain / layer limits;
  - the recommended and maximum per-eye size;
  - the swapchain formats (DXGI numbers) and the reference spaces (STAGE = a floor);
  - the refresh rate, through `XR_FB_display_refresh_rate` (enabled only when offered).
  Diagnostics, always on. The extension list is kept as a set the later bindings use (B3).
- **Proven [S]:** the simulator: 9 extensions (including `XR_KHR_composition_layer_depth`); orientation and position
  tracking; swapchains up to 4096x4096 and 16 layers; 1280x1400 per eye recommended; formats 29 28 91 87 10 2 24 20 40
  45 55; spaces VIEW LOCAL STAGE; refresh rate "not exposed".

### D65. An R8G8B8A8 swapchain when the runtime offers no B8G8R8A8 -- Decided 2026-10-08 (GOAL B2)
- **Why:** the host stopped with "runtime offers no B8G8R8A8 swapchain format". SteamVR, Meta and Virtual Desktop offer
  it, but some runtimes may offer only R8G8B8A8. A raw copy between the two families is invalid, and CPU-packed pixels
  come out with red and blue swapped.
- **What:** the format order is BGRA sRGB, BGRA, then RGBA sRGB, RGBA. On the RGBA path:
  - the game's frame goes through a shader blit (`blit.cpp`: a texel `Load`; a shader read returns logical RGBA) into an
    R8G8B8A8_UNORM texture, then the raw per-eye copy as before (same family as the sRGB swapchain);
  - every render target copied into a swapchain is made in the swapchain's family (`formats.hpp` RtFormat): the menu's,
    the wrist HUD's atlas, the scope's;
  - CPU-packed pixels follow the format (Pack): the reticle and the rings; the vignette is black.
  `[Debug] ForceRgbaSwapchain=1` takes the RGBA path where BGRA is offered too. A fix for a hard failure: on (GOAL
  rule 3), no switch beyond the debug one.
- **Proven [S]** (the EA copy; `logs/shots/b2-*`): forced, the host took "format 29 (R8G8B8A8, sRGB) -- the game's frames are
  blitted into it". Against the BGRA run, gameplay / wrist HUD / menu captures matched:
  - mean RGB 31.4/30.0/27.1 against 31.4/30.1/27.1 in gameplay;
  - the menu's blue highlight 31.5/55.5/83.9 against 31.2/55.2/84.3, its orange title 179/152/87 against 182/154/88;
  - no blue pixels where red belongs.
  The XR frame was 11.11 ms on both, 0 late.

### D66. More controllers bound directly -- Decided 2026-10-08 (GOAL B3)
- **Why:** after D59 (the Reverb G2), the controllers testers may bring. Without their own bindings they depend on the
  runtime remapping Touch's.
- **What** (the paths from the OpenXR spec; each suggestion logged if refused):
  - **The Vive Cosmos** (`XR_HTC_vive_cosmos_controller_interaction`, enabled when offered: SteamVR does): Touch's
    buttons and sticks, the grip a click.
  - **The Pico 4** (`XR_BD_controller_interaction`, when offered: Pico's own runtime, not SteamVR): Touch's layout.
  - **First-generation WMR** (`microsoft/motion_controller`, core): sticks, the grip a click; no face buttons.
  - **The Vive wands** (`htc/vive_controller`, core): no sticks. The left trackpad's touch is the move stick, the
    right's the turn stick.
  - **The trackpads** (WMR and wands; `Pad::TrackpadSrc`): a click on the upper half is that hand's upper face button
    (B / Y), on the lower half its lower one (A / X), in the centre (under 35 %) its stick click. While a pad is
    clicked, that hand's stick reads still: on the wands the stick is the pad, so a low click mustn't also flick it.
    `FaceButton` sees the derived buttons too: the manual reload's release, and D60's wrist menu button (X = the left
    pad's lower half).
  - The MOHAVR menu on WMR and wands: the left menu button toggles; the left stick (wands: the left pad) navigates;
    the triggers select; the right menu button backs out.
- **Proven [S]:** the simulator accepted every suggestion (no "bindings not accepted"), still bound Touch ("bound as
  .../oculus/touch_controller"), and a harness cycle passed. SteamVR's `vrclient_x64.dll` on this PC names the Cosmos,
  WMR and Vive profiles and the Cosmos extension. **[H]:** a tester per device (round 54).

### D67. The wrist panels dim behind the gun -- Decided 2026-10-08 (GOAL C1)
- **Why:** the README's known issue: the panels draw over the gun or arm when those pass in front of the wrist. The panels
  are composition quads, always over the game's image. `XR_KHR_composition_layer_depth` would need the game's depth
  buffer, which the bridge doesn't share (only colour), and drawing the panels into the game's frame is a far larger change.
- **What:** geometry the host already has. For each panel, samples along the gun hand's aim line, from 30 cm behind the
  hand (the forearm) to 60 cm ahead (the barrel), every 5 cm, are tested against the eye's line to the panel's centre. A
  sample within 8 cm of that line, between 5 % and 95 % of the way along it, puts the panel behind the gun. It dims to
  15 % (not hidden: still readable through) at the panels' fade rates, and comes back when clear. `[HUD] WristOcclusion=1`:
  a fix, on (GOAL rule 3).
- **Proven [S]** (`logs/shots/c1-*.png`): the wrist panels up; the gun hand pointing across between the eyes and the
  wrist logged "the left panel behind the gun -- dimmed", the same for the right; moved away, "clear of the gun again".
  The capture shows the gun over the wrist with the panels faint, then the panels full again.

### D68. The HUD in the desktop mirror in wrist mode -- Decided 2026-10-08 (GOAL C2)
- **Why:** the README's known issue. In wrist mode the game's HUD pass goes into the mod's own texture (D55), so the frame
  the mirror shows has no HUD: onlookers and streamers saw none.
- **What:** when the slot's HUD flags say the eyes are HUD-free and the texture holds this frame's pass (bits 0 and 1;
  `WristHud::MirrorHud`), the mirror draws that texture over its whole picture with premultiplied blending (a
  full-screen triangle, linear sampling), as the flat game would. `[Bridge] MirrorHud=1`: a fix, on.
- **Proven [S]** (`logs/shots/c2-mirror.png`, the mirror in its own window): "mirror: the HUD drawn over the mirror (wrist
  mode: the frame has none)". The capture shows the compass, health, grenades, weapon icon and 50/90 over the scene, where
  the flat game draws them.

### D69. Falling magazines, cases and rounds stop at what is in their way -- Decided 2026-10-08 (GOAL C3)
- **Why:** the README's known issue, dropped magazines and ejected rounds showing through walls and tables. The cause, in
  two parts:
  - **No collision:** the falls (the magazine and the M18's spent case in `reload.cpp`, the rack-ejected round in
    `rackround.cpp`) were ballistic paths down to the feet's height, so they passed straight through anything in the way.
  - **The depth group:** they're drawn in the first-person foreground group, the magazine as a bone of the gun's mesh
    and the round as a carrier with the arms' settings. So once inside or behind a surface they still showed in front
    of it. The magazine can't take another depth group apart from its gun.
- **What:** `falltrace.cpp` traces each fall's path once, at the drop, on the game thread (`aim::WorldTrace`, ignoring the
  pawn, in 20 ms steps):
  - a step that hits mostly going down has landed on what it hit (it rests there);
  - a step that hits mostly sideways has met a wall: the sideways motion stops 3 units short, and it drops to what is
    under that point.
  In left-hand mode the points are mapped through the frame's mirror for the traces; the times and heights carry over
  (the mirror is a vertical plane). A start at or under the feet' plane rests there as before. Objects so stay in front
  of surfaces, and the eye's line to them is clear. `[ManualReload] FallTrace=1`: a fix, on. A test command, `mohavr
  falltrace <m/s> [up]`, throws a path from the eye along the heading.
- **Proven [S]** (the EA copy, the save's street):
  - the test path, open street: "landed on TOP of something", the ground 13 units above the feet' plane; facing the
    low wall: "a WALL, the sideways motion stops after 0.68 s";
  - a Thompson's magazine ejected 2 m from it: no hit, the floor as before;
  - walked up to it (the test path stopping after 0.17 s): "the magazine's fall meets something under it after 0.13 s --
    it rests at 3391 (the feet at 3264)", on top of the low wall instead of through it to the feet.

### D70. The StG44's dust cover stays shut -- Decided 2026-10-08 (GOAL C4: WONTFIX)
- **Why asked:** round 52, "The stg chamber does not open with the bolt ... the chamber clips through the cover."
- **Found** (within GOAL's 1 h box; `work/research/reload/psk`, `DE_STG44_Rigged`):
  - The mesh is **one material** (6,166 faces), so there's no material or section trick.
  - Its only moving action bone is `Bolt`: 194 vertices, the handle and the rod.
  - The faces around the ejection port's right side are skinned to `RootOffset` (151, the body: the bolt body and the
    dust cover) or to `Bolt` (242). No bone exists to move the cover, and no art exists of it open.
- **What it would take:** re-skinning the cover's vertices in memory to a driven bone, in each LOD's GPU vertex buffer and
  its chunk's bone map, then posing a hinge: days of reverse engineering, with a crash risk in every LOD. The other way
  is new art, which the mod can't ship (standing rule 1). Out of proportion for one gun's detail.
- **The README** keeps the known issue.

### D71. Mounted MG42s: the game draws and aims them, the head aims in VR -- Decided 2026-10-08 (GOAL D)
- **Why:** the mod had no handling of mounted guns (D33). Measured at a nest (MOUNTED-DESIGN 2): the view model pulled
  the mounted MG42 into the gun hand, off its mount, and the hand's ray aimed it.
- **What (Phase 1):** while a `MOHAMountedGunWeapon` is in hand, the view model treats it as "no gun drawn" (the game
  draws the parts, in true 3D) and the aim stands down. The gun sits on its mount, camera-locked as in the flat game:
  the head aims it, the stick turns the mount, and barrel, view and shots agree. `[Weapon] MountedGame=1` (a fix: on).
  Test commands: `mohavr mg list | goto [n] | use [n] | where` (a nest is a `MOHAPawn` in the pawn list; manning goes
  through its `MyCSA.UsedBy`).
- **Not built:** both hands on the handles (MOUNTED-DESIGN 3.2: `rMGRot` from the hands, the gun drawn off the camera,
  firing along the barrel). How it should feel is for the headset to judge; round 54 asks.
- **Proven [S]** (the EA copy, Husky's street, 10 nests found):
  - manned: the MG42 on the wall, the hands on it, in stereo;
  - a soldier 6 m ahead killed (Health 110 -> 0, `MOHAMGDamageType`), the belt 78 -> 60;
  - the head's pitch pitches the gun with the view; the stick turns the mount (`rMGRot` yaw 3632).

### D72. The mission sweep, and a fallback round where the borrowed one isn't loaded -- Decided 2026-10-08 (GOAL E)
- **Why:** the README's known issue: the knife and the rack-ejected rounds use other guns' models from the game, and they
  had been checked in the first levels only.
- **The sweep:** `mohavr sweep` logs the level and does a fresh look-up of every borrowed model (the MP40's knife mesh, each
  gun line's round template and bone). `work/research/tests/sweep.ps1` opens each campaign map in turn, runs it, screenshots
  and writes `work/research/goal/sweep.md`. Results:
  - 7 of 7 maps load with the mod, with no stand-down, error or crash.
  - `open` loads only the persistent level (an empty grid; the mission's areas stream in only through the campaign's own
    start), so the live results are a floor.
  - The cooked packages show every borrowed class somewhere in every mission.
  - Live Husky gameplay lacked the G43's and the M12's meshes: what is loaded depends on the area.
- **The fix:** `RackRoundAlt=<Attachment>.<bone>,<len>,<along>,<across>`, tried when RackRound's model isn't loaded. The StG44
  and the G43 fall back to the K98's `bullet2` (the same 7.92 mm cartridge) at the same size. The M12 has no other shell,
  so it keeps the game's spent shell there. The knife has no other model: not drawn where the MP40 isn't loaded.
- **Proven [S]:** the sweep (above); in Husky, the Garand's round pointed at the missing M12 shell threw "a live round
  thrown (RackRoundAlt)" with the Springfield's bullet, and the sweep reports both alternatives found there.

### D73. Render resolution presets for common headsets -- Decided 2026-10-08
- **Why:** the player (2026-10-08): "Can we have resolution options to match commonly used headsets?" The render size was
  only `[Render] ResX/ResY` (shipped 2880x1620: 1440x1620 per eye), set by hand.
- **What:**
  - `[Render] Preset` and the menu's General tab -> Resolution (saved in the player's ini; the game picks its size at
    start, so it applies at the next start).
  - The presets (`src/common/render_presets.hpp`): `custom` (ResX/ResY, the shipped default), `auto`, and the headsets'
    panels per eye: Quest 2 / 3S 1832x1920, Quest 3 2064x2208, Quest Pro 1800x1920, Pico 4 2160x2160, Index 1440x1600,
    Reverb G2 2160x2160, Vive Pro 2 2448x2448, Rift S 1280x1440, PS VR2 2000x2040, Bigscreen Beyond 2560x2560. The game
    renders both eyes side by side: ResX = 2 x the width.
  - **Auto:** the host saves the runtime's recommended per-eye size each session (`%LOCALAPPDATA%\MOHAVR\MOHAVR.headset.ini`),
    and the next start uses it (the game picks its size before the host runs). With no headset seen yet it falls back to
    Custom.
  - A cap of 2560 per eye.
  - The game DLL now reads the player's ini for this key: the first setting it takes from there. `[Render] UserPreset=0`
    ignores the player's choice; `deploy.ps1` adds it to any run that sets `Render.ResX/ResY`, so the harness's
    1920x1080 screen checks still hold.
- **Proven [S]** (the EA copy, the 4 GB flag on):
  - Custom: a harness cycle at 1920x1080 OK;
  - Auto: 2560x1400 ("what OpenXR Simulator asked for last time");
  - Quest 3: 4128x2208 in gameplay, the game frame 11.11 ms avg (7 of 900 over 20 ms), no XR frame late, 1.72 GB virtual;
  - Bigscreen Beyond: 5120x2560 in gameplay, 11.11 ms, 1.72 GB virtual (the larger targets live in the D3D12 device, not
    the game's address space);
  - the menu: Custom -> Auto -> Quest 2 / 3S, written to the player's ini and restored after.
  **[H]:** the sharpness and the frame rate on the player's own PC.

### D74. Pause when the headset loses focus; a pulse per shot -- Decided 2026-10-08
- **Why:** the player (2026-10-08, "Do it", after the feature list).
  - The host only reacted to a stopped session: taking the headset off or opening the runtime's dashboard left the game
    running.
  - Only the off-hand pistol pulsed per shot.
- **The pause:**
  - When the session leaves FOCUSED during gameplay (a head-tracked frame, no game menu open), the host sends the game
    `showmenu`, the game's own Start binding, through the console-command channel. The game runs it even while the host
    isn't drawing.
  - With a game menu already open it does nothing, since a second `showmenu` would close it.
  - `[Bridge] PauseOnFocusLoss=1` (a fix, on). The simulator never loses focus, so a host test command (`unfocus`, in
    host_cmd.txt) runs the same path.
- **The pulse:**
  - `muzzle.cpp` counts the player's weapon's muzzle flashes into the new `gunShots` counter (shared block v30, at 3860).
    The flash is re-activated per shot, so the count is per shot for every gun, the mounted MG42 too.
  - The host pulses the gun hand (`[Controls] ShotHaptics` = the strength, 0.6 shipped; 0 = off), and the foregrip hand at
    70 % when two-handed.
  - It needs the muzzle hook, installed unless `Weapon.MuzzleFlash` and `Brass` are both "game".
- **Proven [S]** (the EA copy):
  - a 1 s Thompson burst: ammo 50 -> 35, 15 shots seen, 15 pulses in the right hand;
  - `unfocus` in gameplay: "the game paused (its pause menu)", the screen check "pausemenu"; again with it open: "not in
    gameplay, no pause".
  **[H]:** the pulse's strength, and the pause when the headset really comes off.

### D75. The parachute steered by the hands -- Decided 2026-10-08
- **Why:** the player ("Do it", after the feature list's item 3). Every mission starts with the jump, and steering was the
  stick only.
- **What:** the menu's General tab -> Parachute (`[Controls] ChuteHands`, shipped **0**: how it should feel is for the
  headset to say).
  - **Hands:** with the chute open (`airdrop` >= 2: shared block v31, game -> host) and both grips held (on the risers),
    each hand's pull below the head (0 at 10 cm above the head, 1 at 35 cm below it) steers through the move stick, the
    game's own steering (ENGINE-NOTES 5bu). The difference between the hands turns (x = 1.5 x the difference); the
    average dives or slows (y = 0.6 - 1.2 x the average, never below 0: a canopy never flies backwards).
  - **The flare:** a quick deep pull of both, from under half to past 85 % within 0.4 s, pulses Xbox A, the game's
    FlareChute.
  - **The grips:** while the chute is open they are the risers', so they don't also press their mapped buttons (the
    right grip's A would flare by itself).
  - **The real stick** still wins when pushed.
- **Proven [S]** (the EA copy, `mohavr chute 300`):
  - hands up: 800 u/s forward;
  - the right riser pulled: ~800 u/s right, the heading turning;
  - both half pulled: slowing to 22-48 forward;
  - a fast pull of both: "flare", the game's phase 2 -> 3 -> 2, then slowing (266 -> 140 -> 44), never backwards.
  **[H]:** the feel, the depths, whether holding the risers for a whole descent is comfortable.

### D76. The recoil: the game's view kick on the gun in the hand -- Decided 2026-10-08
- **Why:** the player ("Do all 3", the feature list's item 6).
- **Measured first (ENGINE-NOTES 5bv):** the game's fire animations already shove the drawn gun ~5 cm back (the Colt
  also flips 17 deg). The game's view kick, the muzzle climb, was lost in VR, because the head turns the view.
- **What:** per shot of the main gun (`gunShots`), the gun turns up about the gun hand by the weapon's own
  `KickParams.PitchDistance`, a little aside (YawDistance, YawRandomness), capped at its cutoff (15 deg at most). It
  rises in ~18 ms and comes back at the game's `PitchRecenterRate`, but always within 0.3 s.
  - The arms follow (the IK's target is the kicked controller frame); the game's own shove stays.
  - `[Weapon] Kick` (shipped **1** = the game's; 0 off, up to 2) and the menu's Weapons tab -> Recoil (off / 50-200 %,
    live through shared block v32 `kickMode`).
  - `[Weapon] KickAim` (shipped 0): the shots follow the kicked barrel. Off by default: the aim stays on the hand's line,
    and the reticle with it.
- **Proven [S]:**
  - the drawn barrel's turn off its line per shot: Thompson 0.2 deg at Kick 0, 0.8-2.0 at 1 and 2.8 at 2;
  - the Garand 4.9;
  - the Colt 19 (17 of it the game's flip).
  **[H]:** the feel, and whether aiming down the sights tolerates it.

### D77. Taking weapons and crates by hand -- Decided 2026-10-08
- **Why:** the player (the feature list's item 4).
- **What:** a free grip closing within 35 cm of a weapon or a crate the game offers (its swap prompt) takes it, through
  the game's own `UsedBy`. A free grip is one no gesture took: not a holster, the pouch, the foregrip or the off hand's
  items.
  - A weapon is swapped for the gun of its kind you carry, which is dropped there. A crate gives its ammo or grenades.
  - Only what the game would take counts as in reach (`IsUsableBy`, asked at most every 0.5 s). A light tick when a hand
    comes within reach, a pulse when it's taken.
  - Either hand works; the game's hold-to-swap stays.
  - Shared block v32: `pickupNear` (game -> host), `pickupReqHand`/`pickupReqSeq` (host -> game), `pickupDone`,
    `pickupMode`.
  - `[Controls] GrabPickup` (shipped **1**) and the menu's Weapons tab -> Grab pickup.
  - Test commands: `mohavr pickup list | drop | take`.
- **Proven [S]:**
  - an M1 Garand dropped 1 m ahead (`mohavr pickup drop`): both hands "within reach" from 0.18 m;
  - the left hand on it, the grip: "taken", the Garand in hand, the Thompson left lying there and offered in turn;
  - a Thompson while carrying one: refused (IsUsableBy false), and no longer offered.
  **[H]:** the reach, and whether a stray grip ever takes something.

### D78. The mounted MG42 aimed by the hands -- Decided 2026-10-08
- **Why:** the player (the feature list's item 5; MOUNTED-DESIGN 3.2).
- **What:** while a manned MG42 is in hand and `[Weapon] MountedHands` is on (shipped **0**; the menu's Weapons tab ->
  Mounted MG42: head / hands, live through `mgMode`), the game side writes the pawn's `rMGRot` and its aim blends each Draw.
  They come from the host's aim line, against the body's heading and level, within the gun's 45 / 30 deg.
  - The game turns and fires the gun on its mount.
  - The camera turns with the gun (ENGINE-NOTES 5bv), so the eyes keep the controller's yaw, and their position is held
    where it was with the gun level. The controller's pitch is held at 0 meanwhile.
  - Fixed for D71 too: past 11 deg of the stick's mount turn the view was taken for a cutscene's (no head pitch on the
    gun).
- **Proven [S]** (Husky's street, a soldier 6 m ahead):
  - the hand line 25 deg right and left -> the barrel along it (0.0 deg off), two bursts miss (Health 110 -> 110);
  - the hand on him -> one burst kills him (110 -> 0);
  - pitch 15 deg -> rMGRot 2730, the barrel 0.2 deg off;
  - the view doesn't move as the gun swings (`logs/shots/d78-*.png`).
  **[H]:** whether a heavy gun swinging freely under the hand feels right; head or hands.

### D79. The mission loadout's list, workable with the controllers -- Decided 2026-10-08
- **Why:** the player: "When you start a new mission and get to the load out screen, you select the gun you want to swap
  out, it opens a list of guns to choose. Then any input just goes back to the load out screen."
- **Found (ENGINE-NOTES 5bw):** the game's own bug, the same without the mod. Its list takes its first input as the pick:
  Down gave the next gun, anything else the first one, and the third was never reachable. The flat game's mouse click
  hides it.
- **What:** `[Controls] LoadoutList` (shipped **1**, a fix). While a loadout scene's list has the focus, up and down (the
  D-pad and the left stick, repeating while held) are taken out of the pad state the game sees (the XInput hook, the
  host's pad or a real one). The list's index is moved with `UIList.SetIndex(..., notify)`, which moves the highlight and
  the stats. A picks the gun (the game's own submit), and B goes back.
- **Proven [S]** (Husky's loadout, the controller path through the host):
  - Primary's list: down, down -> MP40 highlighted with the list open, up / down, A -> Primary = MP40;
  - Secondary's list: down -> Thompson, A -> Secondary = Thompson.
  The keyboard keeps the game's behaviour.

### D80. The build check no longer stands down on the PE CheckSum alone -- Decided 2026-10-08
- **Why:** a tester's EA copy logged "build check: FAIL -- CheckSum is 0x00E458F7, expected 0x00E402F3" and stood down.
  It was the only mismatch: the timestamp, SizeOfImage, entry point and all 39 code signatures matched.
- **Cause:** the CheckSum is the whole file's checksum. Re-signing the exe or a header patcher (a third-party 4 GB tool
  recomputes it) changes it while the code is identical. Our own 4 GB step doesn't touch it (this PC's flagged exe still
  has 0xE402F3).
- **What:** a CheckSum difference is logged as a note. The other header fields and the signatures (every patched site's
  bytes, plus each hook's own prologue check, standing rule 4) still decide. `[Debug] TestWrongBuild=2` simulates it.
- **Proven [S]:** with TestWrongBuild=2, "build check: note -- the header's CheckSum is 0x00E454F7 ...", then
  "build check: OK", every hook installed, and the harness cycle reached gameplay.

### D81. The menu reorganised into six tabs -- Decided 2026-10-08
- **Why:** the player ("Do it", to cleaning up the menu). Since round 32's four tabs, General had grown to 15 items and
  Weapons to 21, the newest added at the bottom.
- **What:** six tabs, each item where a player would look for it and the ones changed most first:
  - **General:** the view and the setup;
  - **Comfort:** moving, turning, stance, the parachute;
  - **Weapons:** the gun in hand;
  - **Reload:** the manual reload and its pages;
  - **Hands:** the holsters, the off hand's items, the hand point and rings;
  - **HUD:** unchanged.
  The tab row has its own line, at a smaller size, to fit six. The menu opens on Recentre. No setting changed.
- **Tests:** `menu_cmd.py goto=<key>` (the item keys in `kItemKeys`) or `goto=<tab>` selects directly, so tests no longer
  count steps through the layout. The older scripts in work/research/tests count steps through the old one.
- **Proven [S]:** each tab captured (`logs/shots/d81-*.png`); `goto=recoil` -> the Weapons tab, row 2, and left / right
  changed it; `goto=hud` -> the HUD tab's row; an unknown key is logged and ignored.

### D82. The mounted MG42: the head's pitch, and the hand as a lever -- Decided 2026-10-08
- **Why:** the player's headset round:
  - "10. Only goes side to side": with the head aiming, the gun didn't pitch with the head;
  - "16. Hand aim is inverted".
- **Found:**
  - **Head:** the head's pitch reached the controller (Aim.HeadPitch), which didn't move the manned gun in the headset.
  - **Hands:** the session log showed the barrel within ~1 deg of the hand's pointing line, so the mapping did what D78
    designed. The design was wrong for a gun held by its rear handle: turning the wrist right swung the drawn handle
    away to the left. The right grip also pressed the game's use, which twice took the player off the gun.
- **What:**
  - **Head mode:** the controller is held level on a manned gun, and the head's pitch is written to `rMGRot` and the aim
    blend, the way D78's hands drive it. The eye stays where it was with the gun level, as in hands mode.
  - **Hands mode** (host): the gun hand's grip takes the handle. The pivot is put 40 cm along the gun's line from the
    hand, and while held the gun points from the hand through it: pushed left, the muzzle swings right; pushed down, it
    rises. Let go and it stays. While manned that grip is the handle's, not use; B still gets off.
- **Proven [S]:**
  - head pitch 20 / -15 deg -> rMGRot pitch 3640 / -2730, the camera pitch 20.00 / -14.99, the eye's height unchanged;
  - hand 10 cm left / right / down -> the gun's line +14.0 / -14.0 deg yaw, +14.0 pitch, back to 0 at the start;
  - let go, the hand moved: the gun stayed; taken again there and 10 cm left: +14.0;
  - holding the handle, a burst at a soldier 6 m ahead: Health 110 -> 0, still on the gun.

### D83. Simple grenades, the new default -- Decided 2026-10-08
- **Why:** the player: "I think I overcomplicated grenades. Make a new option that will be the default. Hold grip to grab
  from holster, press right trigger once to start cooking, then throw by letting go of the grip in a throwing motion."
- **What:** `[OffHand] GrenadeStyle=simple` (shipped; the menu's Hands tab -> Grenades: simple / classic):
  - **Off hand:** hold the grip at the grenade holster to take one; it stays while the grip is held, and let go with the
    pin in it goes back. One press of that hand's trigger pulls the pin and starts the fuse together (PIN and COOK). Let
    go of the grip with the throw.
  - **Gun hand:** the grip held when the trigger pulls the pin makes letting go the throw. Simple covers the gun hand
    whatever "Hand grenades" says.
  - **Classic** keeps everything as it was (GrenadeHold, Pin, Cook, Hand grenades); with simple on, the menu hides the
    classic-only items.
  - "That hand's trigger": the grenade's own hand (the left trigger for the off hand with the gun in the right). The
    player said "right trigger"; to be confirmed in the headset.
- **Proven [S]:**
  - off hand: the grip held 1 s and let go -> TAKE, PUT BACK; held, one trigger press, let go with a throw -> TAKE,
    PIN + COOK, THROW (a cooked stick grenade, the fuse 2.69 s);
  - gun hand (the player's GrenadePin=0): the grip held, one press, let go -> PIN + COOK, THROW, the next one in hand.

### D84. The damage flash back, as a switch (on) -- Decided 2026-10-08
- **Why:** the player: "When I take damage now, the screen no longer goes red. Is that a toggle somewhere now? If it isn't
  make it one. On by default."
- **Found (ENGINE-NOTES 5bx):** not a toggle. The game draws its damage tint in the depth-of-field (uber post-process)
  pass, which the mod has forced off since M2 (`Camera.DisableDepthOfField`, against the game's focus blur in VR). The
  tint was computed every hit and never drawn.
- **What:** `[Camera] DamageTint` (shipped **1**; the menu's Comfort tab -> Damage flash, live through shared block v33
  `damageTint`). While one of the game's screen tints runs (the post-process component's flags: a bullet or melee hit,
  low health, an explosion, dying, a medkit, a pickup), depth of field is allowed, so the pass draws the tint. Otherwise
  it stays off as before, so the normal image is unchanged.
- **Proven [S]** (a bullet hit held, the backbuffer's mean R / G / B):
  - on: 31.3 / 29.9 / 26.9 before, 148 / 63 / 62 during, 31.3 / 29.9 / 26.9 after;
  - off: unchanged throughout.
  **[H]:** whether the depth-of-field blur during a hit's ~1 s is noticeable.

### D85. The Valve Index's controllers work the MOHAVR menu -- Decided 2026-10-09
- **Why:** an Index player: the mod menu "does not respond to controls".
- **Found:** the menu's own actions (navigate, select, back) had bindings for every supported controller except the
  Index, whose suggestion list was empty. The menu opened (the wrist and the left A, D60) and nothing moved it.
- **What:** the Index's menu bindings, Touch's layout: the left stick navigates, either trigger or the right A selects, the
  right B backs out. The toggle stays the wrist's (the Index has no menu button for the game).
- **Proven [S]:** the bindings accepted (no "not accepted"), the harness cycle OK. The simulator emulates Touch only:
  **[H]** the Index player's confirmation.

### D86. The rings off by default, holster and reload rings separately -- Decided 2026-10-10
- **Why:** the player: "Need all visible reload and holster rings to be off by default, and able to be enabled separately
  in the first tab."
- **What:** `[Hands] HolsterRings` and `ReloadRings` (shipped **never**; each never / near / always), in place of the
  single `Rings`, which is no longer read.
  - **Holster rings:** the holsters and the belt pouch.
  - **Reload rings:** the gun's magazine, bolt, pump and foregrip spots.
  - The off hand's dot shows with either.
  - The menu's General tab: Holster rings and Reload rings. The Holsters page's ring item is the holster rings; the
    Holsters and Reload spots pages still show every ring while open.
- **Proven [S]:** with the defaults, hands at the belt pouch and a hip showed no ring; General -> Holster rings: near
  showed it ("markers: first rings shown").

### D87. The firing shake as a switch -- Decided 2026-10-10
- **Why:** the player: "screen shake when firing needs to be optional".
- **Found:** there is no firing camera shake. The game's per-shot view kick does it:
  - its pitch and yaw turn the controller, and the yaw turns the VR view's heading, so the world shakes side to side;
  - its push moves the camera.
  Both come from the weapon's WeaponKickComponents (KickComponent, IronsightsKickComponent), whose own copy of the
  ViewKickTuning their native side takes in UpdateParams.
- **What:** `[Camera] FireShake` (shipped **1**, the game's; the menu's Comfort tab -> Firing shake, live through shared
  block v34 `fireShake`). Off: the components' pitch, yaw and push (distance and randomness) are zeroed and re-taken
  (UpdateParams), per weapon and re-checked every second. The weapon's own KickParams, which D76's recoil in the hand
  reads, stay.
- **Proven [S]** (a 1.2 s Thompson burst; `mohavr shake trace`: the controller and the game camera per Draw):
  - on: the heading moved over 0.83 deg, the camera 2.5 units;
  - off: 0.00 deg and 0.5 units, the idle level.

### D88. Room-scale walking -- Decided 2026-10-10
- **Why:** the player: "some users like to physically move around the room and turn around. Roomscale options?" Before,
  the head's room position only moved the eyes away from the soldier: a step and you were out of your body, seeing
  through walls and shot where the body stood.
- **What:** `[Comfort] RoomScale` (shipped **1**; the menu's Comfort tab -> Room-scale walk, live through shared block v35
  `roomScale`).
  - Per Draw, while the soldier walks (PHYS_Walking; not on a mounted gun, not seated, not falling or parachuting), the
    head's horizontal offset from the room origin, past 4 cm, moves the soldier: `ClientSetLocation`, at most 8 cm a
    Draw (ENGINE-NOTES 5by). Refused, it tries half, then the step's part along each world axis (sliding).
  - The origin moves by what was taken, so the eyes come back over the body.
  - What a wall stops stays as the eyes' offset. Past `[Comfort] RoomFadeStart` (25 cm) the host fades the view to black
    (`roomBlocked`, game -> host; the vignette's quad at a solid level, 0.15 s).
  - Turning around was already the player's own: the view, the stick's direction (Move direction) and the hands follow
    the head.
- **Proven [S]** (the simulator's head moved in 10-20 cm steps):
  - 1 m forward -> the soldier 98-100 units forward;
  - 5.5 m sideways in an open street -> 548 units;
  - into a house wall: "blocked", "slid along a wall", the view faded at 25 cm and cleared when back, and no step
    through the wall (before the 8 cm cap: a 60 cm step went through).
  **[H]:** the feel; whether the 4 cm dead zone and the fade distance are right.

### D89. A spare magazine shows in the belt pouch while the gun's is out -- Decided 2026-10-10
- **Why:** the player: "Have option for the ammo model to appear in the ammo holster when gun unloaded. On by default."
- **What:** `[ManualReload] PouchMag` (shipped **1**; the menu's Reload tab -> Magazine in pouch, live through shared block v36
  `pouchMagMode`).
  - While the manual reload drives the gun in hand and its magazine is out (the host's state: dropped or ejected, not
    yet in a hand), a spare stands in the belt pouch until a magazine is taken.
  - The spare is the gun's own magazine bone (the visible upgrade variant: the Thompson's drum) of a clone of the gun's
    class default WeaponMeshComponent, attached as a carrier and drawn by the arm bake with every other bone collapsed,
    as the rack eject's round (D54).
  - It sits as in the gun, held upright and facing the body's way, scaled as the gun is drawn, with the magazine's grab
    point (MagGrab) on the pouch's centre: the host's pouch spot (`pouchPos`).
- **Proven [S]** (the Thompson):
  - eject: "a spare Attachment_Thompson.upgrade_03_drum in the pouch", the drum drawn at the belt;
  - the off hand's grip at the pouch: "taken from the pouch", the spare gone, one drum in the hand;
  - let fall again: a fresh spare.

### D90. A steady heading when firing, the pistol's magazine in without the hands touching, the chest holster off -- Decided 2026-10-10
- **Why:** the player:
  - "Camera still moves when firing with fire shake turned off and recoil at 0."
  - "Pistol is hard to reload, have to bring hands too close together to get magazine in, end up hitting controllers
    together."
  - "Also, turn chest holster off by default."
- **Found (the firing):** with D87's switch off the controller no longer turns (0.00 deg), but the eyes took their heading
  from the game camera, the arms' Cam socket, and the arms' fire animation turns that socket. Measured over five Colt shots:
  2.05 deg (the Thompson's burst 0.3; the walk ~0.5). Its position moved 0.5 cm at most (ENGINE-NOTES 5bz).
- **What:**
  - `[Camera] SteadyHeading` (shipped **1**): in the player's own view, not on a mounted gun, the eyes' heading is the
    controller's: the game camera's yaw less its turn from the controller (eye 0's). 0 = the game camera's, as before.
  - `[ManualReload] InsertReach` (shipped **8** cm): a held magazine counts at the well anywhere on the well's line from its
    seated spot out that far along its way in. The top in the well is enough; it snaps home. Not a bolt gun's clip or a
    pump's shell. The Colt's seated grab point is in the gun hand's fist, so before it went in only with the hands
    together. The well's ring (when shown) sits at the line's end.
  - `[Holsters] Chest=none` (and the built-in default): the chest holster holds nothing until the player picks a Holds.
- **Proven [S]** (the Colt, in the gun hand; the baseline first):
  - SteadyHeading 0: five shots turned the view 2.05 deg; 1: 0.00, and the controller 0.00 throughout.
  - InsertReach 0: a magazine held 6 cm below its seated spot stayed in the hand; 8: "inserted 2.0 cm from the well".
  - The host's holsters: the chest's command empty.

### D91. The spare magazine stays in the pouch -- Decided 2026-10-10
- **Why:** the player, on D89's spare: "The visible magazine sits above the holster and moves around when your off hand
  moves." (D90's three fixes: "fixed", "fixed", "No issue".)
- **Found:** the host published the tests' target 1 as the pouch's centre, and the tests' targets are moved by the off
  hand's hand point (so a test hand lands its point there). The spare was off by that offset, which turns with the off
  hand. The simulator's test hands never turned, so D89's test didn't show it.
- **What:** the host publishes the pouch's own centre (`Hands::Output::pouch`). The spare is centred in the pouch (halfway
  from the seated magazine bone's origin, its top, to its grab point), not stood on its grab point.
- **Proven [S]** (the Thompson's drum; the off hand moved and turned three ways): one position logged, "the pouch at -5.9
  -12.7 -60.0 units from the head" (the spot's 14 cm ahead, 60 cm down), and the drum drawn in the middle of the pouch's
  ring in every capture (logs/shots/d91-*.png).

### D92. The disc's copy (a no-DVD exe) -- Decided 2026-10-11
- **Why:** a player with the game from the disc: the mod stood down (every signature failed). The player: "Can we
  support?" Then: "Build it".
- **Found (ENGINE-NOTES 1c):** the disc's no-DVD exe is build 3648 under a UPX-style packer, which loads the mod before it
  unpacks the game; once unpacked, all but two of the mod's sites match, and those two are SecuROM splices of the same
  instruction.
- **What:** recognised by its entry point (the unpacker's, 0x018A8950), the mod's DllMain only redirects the unpacker's
  last jump (to the OEP; its bytes verified) into the mod. There, once the game is unpacked and its imports resolved, it:
  - runs the build check with the disc's header fields;
  - restores the two spliced instructions, only after checking the thunk holds exactly that instruction and a jmp back;
  - checks every signature, then installs the hooks as on Steam's copy.
  Steam's and the EA app's copies never take this path. Another no-DVD exe (another unpacker) still stands down.
- **Proven:** [S] statically on the player's exe (the emulated unpack: the OEP, the signatures, the two thunks, the
  unpacker's last jump); the EA copy's harness cycle unchanged (build check OK, gameplay). On the disc itself: not yet.
  A test build (dist/MOHAVR-0.8.8-disc-test.zip) goes to the player.

### D93. The arms' torso turns with the head -- Decided 2026-10-11
- **Why:** the player: physical turning "results in the arms twisting".
- **Found:** the arm IK placed the shoulders along the soldier's heading (the controller's yaw), and the torso and the pose
  the elbows bend from kept that heading too. A real turn moves the head and the hands but not the soldier's heading, so
  at 90 deg the shoulders stood sideways to the player and each arm reached across the body to its hand.
- **What:** `[Weapon] BodyTurn` (shipped **1**): the arm solve's body -- the torso bones, the shoulder anchors and the
  elbows' reference pose -- is turned about the vertical through the head by the head's yaw against the soldier's
  heading. It follows the head over `BodyTurnLag` (0.35 s) and never trails it by more than `BodyTurnMax` (45 deg); looking
  straight down keeps the last turn. In left-hand mode, where the arms are solved in the mirror world, the turn is the other
  way. The soldier's own heading (walking, aiming, the stick's turns) is unchanged; the hands' targets are unchanged.
- **Proven [S]** (head and hands turned together, pitched 40 deg down; logs/shots/bt0-*, bt1-*):
  - BodyTurn 0: at 90 deg the off arm came across from the gun side, its sleeve twisted; at 170 deg both arms were
    mangled across the view.
  - BodyTurn 1: each arm from its own shoulder at 90 and 170 deg ("the torso turned -86 deg ... (the head -90)", then
    -166 for -170 as it caught up).

### D94. Room-scale steps no longer pop the view for a frame -- Decided 2026-10-11
- **Why:** the player: "have noticed that recently there is an intermittent twitch in which the body pops in and out."
- **Found:** D88's step runs at the start of the Draw, after the tick has placed this frame's camera, so the pawn's move
  reaches the camera only next frame. But the room origin moved at once. For that one frame the eyes, the hands and the
  arms (all mapped from the origin) were a step behind, 4-8 cm back, and then forward again. Standing, the head's drift
  crosses the 4 cm threshold now and then: an intermittent pop. Measured with a new `mohavr eye trace` (the eye and the
  pawn per Draw): the head moved 5 cm, the pawn 4.99 units, and the eye stayed put for a frame before catching up.
- **What:** the step's origin shift is applied at the next step, a frame later, when the camera has the move (a recentre
  drops a pending shift).
- **Proven [S]:** the same trace after: the eye moves 4.99 units in the frame the pawn does, with no frame behind (2 of 2
  steps; before, 2 frames with the eye a step behind).

### D95. The disc's copy: SecuROM's splices kept, GetCommandLineW by its slot -- Decided 2026-10-11
- **Why:** the disc player on 0.8.9: the game no longer starts. "General protection fault!" at 0x109ACEE4 (then 0x120C9261,
  0x109F08AB, 0x109E1905, 0x10915CAA), before the Direct3D device. The mod's log was clean: the disc recognised, the two
  splices restored, the build check OK, the hooks installed.
- **Found:**
  - The fault is SecuROM's own code reading the decal screen box's splice as data. At 0x109ACED8: `mov ecx,
    [0x120C1380]; adc ecx, [0x10A2ABB7]; mov ecx, [ecx]`, where 0x10A2ABB7 is the splice's +1. D92's restore changed
    those bytes; the pointer went wild.
  - A scan of the dump for absolute references into every range the mod writes found only that one, and in the Steam
    build a jump table at 0x10C16EF5, which is the same there.
  - The log's "GetCommandLineW import not found": the dump's import table is zeroed (the packer fills the same IAT
    slots), so Render.ResX/ResY (the headset's resolution) were never applied.
- **What:**
  - The splices are never written. CheckBuild verifies each thunk as before, and a verified splice counts as the
    instruction it stands for (`CodeMatches`, used by the signatures and by hudtex's re-check). The two hooks are
    MidHooks at the function starts, which write the 6 bytes before the splice.
  - render_res falls back to GetCommandLineW's pinned IAT slot (0x112C60CC, from the Steam exe's import table), used only
    if it holds GetCommandLineW.
- **Proven:** [S] the EA copy's cycle unchanged (build check OK, both hooks installed, gameplay). The disc: static only
  (the dump: the hooks' bytes don't overlap the splices; no other SecuROM reads into them); a test build to the player.

### D96. The mission openings on the cinema screen -- Decided 2026-10-12
- **Why:** the player (a capture of the quote before a mission, its text in pieces): "The screens just before missions start
  look strange, can you put them on a cinema screen?"
- **Found:** after Accept Loadout the game shows four UI scenes in turn, with no cursor: `UIScene_Common_Black1`, `_Quote`
  (~13 s), `_Black2`, `_Title` (the mission's title card). The cinema screen (M5) only knew menus by the Windows cursor, so
  these were drawn in stereo, each eye a slice of the text. In gameplay the active scene list is empty.
- **What:** `[Camera] CinemaScenes` (shipped `UIScene_Common_`; name prefixes, commas; empty = none): while an active UI
  scene's name starts with one, the view is the flat cinema screen, as for a menu.
- **Proven [S]** (Husky from the loadout; `mohavr ui` every 2 s):
  - before: cinema off at Black1, the quote in slices across the eyes;
  - after: the cinema screen held from the loadout through Black1, the Quote and the Title, the quote whole on it; off
    as the title closed.

### D97. The flat screen's distance and size in the menu -- Decided 2026-10-13
- **Why:** the player: "Add virtual screen distance for menus and loading screens."
- **What:** the menu's General tab, after Frame pacing:
  - **Screen distance**: 0.5-10 m in 0.25 m steps.
  - **Screen size**: its width, 0.4-10 m in 0.2 m steps.
  Both are live (the host reads them per frame) and saved in the player's ini as `[Camera] ScreenDistance` /
  `ScreenWidth`, over the shipped 2.0 m and 1.6 m. The screen is the one for every frame without a view: menus,
  cutscenes on the cinema screen, the mission openings (D96).
- **Proven [S]** (the main menu): 2.0 m / 1.6 m wide, then distance 3.0 m (smaller, further), then 2.6 m wide (larger
  again) -- each change on screen at once. The player's settings were backed up and restored around the test.

### D98. The torso follows the hands, not every glance; the host can't outlive the game -- Decided 2026-10-13
- **Why:** a player on 0.8.10: "The IK is completely bugged and flickering constantly when you turn. Also noticed that
  the game never closes when you quit. This stays running after you exit the game."
- **Found (the IK):** D93's torso followed the head. In the player's log it swung between -40 and +45 deg every second or
  so as they looked about, once to 127. A new `mohavr arm trace` (each solve's torso turn and elbows), with the head
  sweeping and the hands held in the room:
  - the torso moved on only 89 of 249 frames (GetTickCount's 16 ms clock at 90 fps);
  - it jumped up to 18.8 deg in a frame (the hard 45 deg limit), and the elbows with it.
  With BodyTurn 0: no movement, no jumps.
- **What (the IK):** the torso now faces where the hands are (their midpoint from the head, when it is 15 cm out: aiming,
  holding a gun), else where the head looks. It moves only once that is past `[Weapon] BodyTurnDeadzone` (15 deg),
  smoothly over `BodyTurnLag` (0.3 s), on the performance counter. No hard limit. (BodyTurnMax is gone.)
- **Found (the quit):** not reproduced. On the EA copy in the simulator the game's own Quit -> Accept ends both
  processes in under 4 s (the harness had only ever closed the window). The player's log ends normally after the pause
  menu; which process stayed is not known.
- **What (the quit):** the host ends itself 5 s after the game exits, whatever its OpenXR runtime's teardown does. It also
  skips the DLLs' unloading at its exit (TerminateProcess after the last log line).
- **Proven [S]:**
  - The head sweeping +-50 deg with the hands still: the torso steady (8 deg, from the hands), no elbow jump in 278
    solves.
  - A real turn (head and hands) of 90 and 170 deg: the torso followed the hands; each arm from its own shoulder
    (logs/shots/bt2-*).
  - The game's Quit -> Accept: both processes gone in 5 s, "host: exit 0".

### D99. Room-scale steps no longer flicker the arms -- Decided 2026-10-13
- **Why:** the player on 0.8.11: "with roomscale setting on, any movement results in player flickering. Turned off it is
  fine."
- **Found:** a new per-Draw trace (`mohavr arm trace`: the elbows as the last solve left them, against that Draw's eye;
  every solve too) from a ground save, with the head stepping 2.5 cm at a time: on each room-scale step (5 units) the
  drawn elbows jumped 8 cm off and 10 cm back over two frames. The step ran at the Draw's start (D88), after the tick had
  placed this frame's camera and parts, and the game re-poses the parts inside the move: ClientSetLocation turns the pawn
  (one re-pose before it has moved), then moves it (another). Both re-poses used the last view's placement against the
  moved component, so the frame drew the arms off the hands. Telling the catch-up about the step alone, or before the
  move, did not help: the turn's re-pose came first.
- **What:**
  - The step runs after the Draw (all three Draw paths).
  - The next tick places the camera and the parts with it in.
  - The room origin takes the step at the next Draw's start, before the view (`ApplyRoomOrigin`; D94's one-frame wait,
    now across the tick).
  - Until that view the parts' bake takes the step back off their components' frames, and the catch-up leaves it out
    (`viewmodel::RoomStep`, told before the move, taken back if it is refused).
- **Proven [S]** (this morning's Husky save; the player's data backed up and restored):
  - before: 6 steps, each an 8 cm / 10 cm out-and-back of the drawn elbows;
  - after: 5 steps, no jump past the head's own 2.5 cm (the test hands trail an instant head move by a frame, with or
    without a step);
  - the eye still moves with the pawn in the same frame (D94's trace: 4.99 / 4.99 units).

### D100. The game's video settings in the log -- Decided 2026-10-13
- **Why:** a player: "the game is blurry no matter what resolution they use." Their log (0.8.11) showed a healthy pipeline:
  2408x2560 per eye (Auto, what their Quest 3 asked for), 90 fps, paced, nothing dropped. Nothing said why.
- **What:** at the first Draw the mod logs the game's own video settings from its user config: MOHASettings.ini's
  ScreenPercentage (below 100 the scene is drawn smaller and stretched), TextureDetail (0-2), bPostFX and bAllowBloom, and
  MOHAEngine.ini's texture pool and MaxAnisotropy. Read only.
- **Proven [S]:** "ScreenPercentage 100.0, TextureDetail 2, PostFX True, Bloom True; texture pool 140 MB, MaxAnisotropy ?"
  (this PC: not set).
- **Open:** the player's own settings and headset link (Air Link / Link / Virtual Desktop encode settings), asked for. If
  their settings are full, candidates for the mod: forcing anisotropic filtering, a larger texture pool (in memory).
### D101. No full screen in VR: Alt+Enter swallowed, the size put back -- Decided 2026-10-13
- **Why:** the player who reported "no indication of what to do next" after the AA guns (first mission) and a blurry
  picture sent a log (0.8.12, Virtual Desktop, the Bigscreen Beyond preset: 5120x2560). The user played the mission twice
  without the bug.
- **Found:**
  - Mid-mission, after a pause menu: `Reset #1 3840x2160 windowed 0`. The game went full screen, and the bridge paused
    for the rest of the session ("restart the game"), so the headset got no new frames while the game played on
    (a charge planted 2 minutes later). That fits "no indication": the headset showed none of it.
  - The game's Audio/Video menu has no resolution setting. Windowed 0 is UE3's full-screen toggle, Alt+Enter, to the
    nearest display mode.
  - Reproduced: Alt+Enter at 1920x1080 went full screen at that size; at 5120x2560 it went to 5120x2880 (this
    monitor's mode) and the bridge paused.
  - (The blur, separately: VD recommends 4295x4564 per eye; the mod renders 2560 at most -- D73's cap.)
- **What:**
  - `[Render] BlockAltEnter` (shipped **1**): the window lock swallows Alt+Enter.
  - If the size changes anyway, the mod sends the game's own `setres <W>x<H>w` back to the bridge's size, once a second
    until the bridge resumes (the bridge now waits for that, not a restart).
- **Proven [S]:**
  - Alt+Enter, blocked: "window: refused Alt+Enter", no Reset.
  - Unblocked at 5120x2560: Reset to 5120x2880 full screen, the bridge paused; `setres 5120x2560w` reset it back to
    windowed 5120x2560 and the bridge resumed within 0.7 s.

### D102. The resolution limit raised to 6144 per eye -- Decided 2026-10-13
- **Why:** the user: "Raise the resolution limit." D101's player plays over Virtual Desktop, which asks for 4295x4564 per
  eye; the mod rendered 2560 at most (D73's cap, a caution for the 32-bit game's address space), so VD scaled the picture
  up ~1.7x.
- **Measured** (the EA copy, the 4 GB flag on, RTX 5090, the simulator; the parachute mission's landing, in gameplay):
  - 4295x4564 per eye (8590x4564): 90 fps, 1.6 GB of address space, the stereo pair right.
  - 6144x6144 per eye (12288x6144): 90 fps, 1.7 GB, right.
  - (5120x2560 was 1.72 GB in D73: the render targets live in the D3D12 device, not the game's address space.)
- **What:** `kMaxEye` 2560 -> **6144** for the presets and Auto, and the same for a custom ResX/ResY (the old 7680x4320
  check). A bigger request is scaled to fit, keeping its shape.
- **Proven [S]:** Auto with a saved 4295x4564 -> rendered as is; 8000x8500 -> 5782x6142 "(capped at 6144 per eye)";
  a harness cycle at 1920x1080 OK. GPU cost grows with the pixels: Auto follows the runtime's (VD's) request, which the
  player sets.
### D103. Pointing at the game's menus; recentring with the hands at the eyes -- Decided 2026-10-13
- **Why:** a player: "control the menus by pointing the controller at the buttons and pressing right trigger to select.
  Like virtual desktop or steamvr do. They would also like to be able to recenter by holding their hands to their eyes
  for 3 seconds."
- **Found:**
  - The game's UI follows the Windows cursor: it imports GetCursorPos (IAT slot 0x112C6684), and hover moves its
    highlight.
  - Its window is bigger than the desktop (5120 or more wide), so the real cursor can't reach all of it.
  - A faked GetCursorPos (`mohavr cursor 1416 433`) lit Options and drew the game's cursor there; a posted
    WM_LBUTTONDOWN/UP (`mohavr click`) opened it.
- **What:**
  - `[Controls] PointerMenus` (shipped **1**), in the host: while the flat screen shows a game menu with its cursor
    (gameUiMenu) and the mod's menu is closed, the right controller's aim ray is intersected with the screen (LOCAL:
    centred at x 0, the screen's height, facing +z at the Screen distance). The spot (0..1) and the trigger (0.6 / 0.4
    hysteresis) go to the game (shared block v37: pointerOk, pointerU/V, pointerDown).
  - The game (`pointer.cpp`) answers its GetCursorPos with the spot (held 300 ms past the last hit) and posts the
    trigger's edges as left-button messages. Pointing elsewhere gives the real cursor back. The sticks and buttons work
    as before.
  - `[Controls] RecenterGesture` (shipped **3** s; 0 = off), in the host: both controllers really tracked within 20 cm of
    the head for that long recentres as the menu's Recentre does. A light pulse comes each second, a strong one as it
    fires, once per hold.
- **Proven [S]** (the main menu, the simulator's test hands):
  - the right hand aimed at Options -> "pointing at the menu (1414 433)" (aimed at 1416 433);
  - the right trigger -> "click at 1414 433", and the Options menu opened;
  - both hands 12 cm before the eyes -> "recentre by the hands at the eyes (3.0 s)", the recentre published.

### D104. Point and click in the MOHAVR menu; hiding the wrist HUD by looking at it and holding Y -- Decided 2026-10-13
- **Why:** the user: "Can we add the point and click for the mod menu too. Also can we add an option to hiding and showing
  the wrist hud by looking at it and holding Y."
- **What (the menu):**
  - Every row is drawn through `Menu::Row`, which records its rectangle and its index as its page counts it (the main
    tab's loop index, a page's own enum). A value row also records where its "<" and ">" sit. The tab row is recorded too.
  - The host intersects the right controller's aim ray with the open panel (`Menu::PanelHit`: the panel's pose, 0.8 m
    wide). The row under the ray is selected as the pointer comes onto it. A trigger press there (0.6 / 0.4) clicks:
    - a value row steps down on its "<" half, up on its ">" half;
    - a tab opens;
    - any other row is selected.
    The trigger's own "select" is left out that frame so a press can't act twice. A dot marks where the ray meets the
    panel.
  - Always on (the stick and buttons still work). Tests: `menu_cmd.py ptr=<x>,<y>[,click]`; the tabs' rectangles are
    logged once.
- **What (the wrist HUD):**
  - `HudSettings.hidden`, the player's `[HUD] WristHidden`: the wrist panels stay hidden; the head-locked rest (hit
    indicators, objectives) stays.
  - The wrist gate still works out "looked at" while hidden (`WristHud::LookedAt`).
  - The off hand's upper face button (Y; B on the right hand), pressed while the wrist is looked at and the MOHAVR menu
    is closed, is kept from the game. Held `[Controls] WristToggle` s (shipped **1**; 0 = off) it toggles the panels, with
    a pulse.
- **Proven [S]:**
  - The pointer swept down the panel: rows 1-7 in turn. A click on World scale's ">" half: 100 -> 105. A click on Gun
    hand: -> left.
  - The test pointer on the Comfort tab and a click: the Comfort tab open (the headset's capture).
  - The left wrist palm down, looked at, Y held 1.6 s: "panels hidden (hidden by the player)"; again: "panels shown
    (looked at)".
  - The player's data backed up and restored around each run.

### D105. The game's memory in the log; no leak found -- Decided 2026-11-10
- **Why:** the user: "We must have a memory leak. We shouldn't be running out of memory so quickly." The mod logged the
  address space only once, at start.
- **What:** every 30 s (with the perf line) the game logs its address space:
  - used of the total;
  - the largest free block, which is what a big allocation can still get;
  - private and working set;
  - the regions by kind, committed / reserved: private, mapped, image.
- **Measured [S]** (the EA copy, the 4 GB flag on; a loop of walking, firing, the manual reload with the pouch's spare,
  weapon switches, the MOHAVR menu, the pause menu and room-scale steps, every 30 s):
  - 1920x1080, 12 min (30 cycles): used 1,636 -> ~1,745 MB in the first 4 min, then flat (1,715-1,776); private flat
    ~1,000 MB.
  - 4128x2208 (the Quest 3 preset), 12 min and 20 min (50 cycles): used ~1,620 -> ~1,734 MB, flat from ~10 min. Private
    committed flat (960-1,000); mapped and image flat. The growth is private RESERVED space, 334 -> 470 MB in 32 MB steps
    (the D3D9-on-12 path's reservations, D57), stopping at 470.
  - The host (x64): private flat at 439 MB, ~500 handles. The game: ~1,055 handles, flat.
- **Conclusion:** no leak in either process. The VR path needs ~1.75 GB of address space, which levels off: with the
  4 GB flag (D57) there are ~2 GB spare. Without it (2 GB), the game runs out within minutes. The flag is lost when
  Steam's "verify files" or the EA app's repair restores the exe. A player's log says which: "memory: MOHA.exe large
  address aware: yes/no", and now the 30 s lines.

### D106. The arms shown: full, forearms and hands, or hands only -- Decided 2026-11-13
- **Why:** the user: "Add option for hands only and hands and forearms only."
- **What:**
  - `[Hands] Arms` = full (shipped) | forearms | hands, and the menu's Hands tab -> Arms (the first row). Live through
    shared block v38 `armsMode`; saved in the player's ini.
  - At the end of the arm solve, the bones not shown are scaled to nothing at the joint they end at, so their skin folds
    into it:
    - forearms: the clavicle and the upper arm (and its roll) into each side's elbow;
    - hands: the forearm and its roll bones too, into each side's wrist;
    - the body bones into the gun side's joint.
  - The Camera bone (the game's camera socket) and the weapon props are never touched, and the game's own pose comes
    back after the render copy, so the game's camera and attachments don't see it.
- **Found on the way (D104's pointer):** pointing at a tab longer than the panel flickered between rows (6, 9, 6, ...).
  - The pointer selected a row, the tab scrolled to put the selection in view, another row came under the pointer, and
    so on.
  - Now only the stick's selection scrolls into view.
  - Pointing within 70 px of the panel's top or bottom edge scrolls it, so a long tab can be read by the pointer alone.
- **Proven [S]:**
  - The same pose in the three modes (logs/shots/arms-*): the sleeves; then the forearms (the upper arms out of view
    there); then the hands alone, the gun hand's wrist open (a small ring), no stretched skin.
  - The game's log: "arms drawn -- full / the forearms and hands / the hands only".
  - The pointer held on the Hands tab: one selection, stable. In the bottom band: rows 11, 12, 13 scrolled under it.

### D107. Auto is the shipped resolution -- Decided 2026-11-14
- **Why:** a player (Quest 3 over Virtual Desktop, the EA app): "low resolution in distance even choosing max res in game".
  Their log: "each eye renders 1440x1620 -- Custom (the ini's ResX/ResY)". The shipped preset was Custom (2880x1620), and
  the game's own resolution setting has no effect while the mod sets the size. The user: make Auto the default.
- **What:**
  - `[Render] Preset=auto` shipped: the size the headset's runtime asked for last session (D73), up to 6144 per eye
    (D102). The very first start, before any headset has been seen, falls back to ResX/ResY as before.
  - A player's own menu choice still wins.
  - `deploy.ps1`: a test that sets ResX/ResY also gets `Render.Preset=custom`, so the harness's 1920x1080 screen checks
    still hold.
- **Proven [S]:** a harness cycle (Custom 1920x1080) OK; the shipped defaults with the player's choice ignored -> "Auto:
  what "OpenXR Simulator" asked for last time" (1280x1400 per eye).
- (The same player's other report, the wrist's X opening the game's menu, is as designed: a tap is the game's Start, held
  0.6 s it is the MOHAVR menu.)
### D108. Perfect landing: every parachute landing greased -- Decided 2026-11-14
- **Why:** the user: "Can you add an option that forces a perfect landing every time."
- **What:**
  - `[Comfort] PerfectLanding` (off by default: the player asked for an option) and the menu's Comfort tab -> Perfect
    landing (after Parachute). Live through shared block v39 `perfectLanding` (the old pad38: no layout change); saved in
    the player's ini.
  - The game judges a landing once, when the pawn enters AirDropLanding: the native PerformLandingDetection(eLandingType,
    Velocity) (the flare's timing and the speed), then PostLandingTypeDetermination reads eLandingType for everything
    else. A hook on the native's exec (0x10E4A780, ENGINE-NOTES 5ca) sets the local player's verdict to **greased** (6)
    after the game's own judgement, before anything reads it.
  - Greased, not the enum's "perfect" (0): both show the HUD's "greased" icon, but only greased skips the gear's removal
    (AirDropLandingDone: OnDoneLanding at once, versus the AirDropLanded state's ~3 s with the weapon away). It is the
    game's best landing, what a perfect flare earns.
  - The hook is always installed and logs the game's verdict ("landing: the game judged it hard (back) (2)"), so a
    player's log shows how each landing went. It changes nothing while the switch is off.
  - The stats see a greased landing (playerStats.OnLanding), as for a real one.
- **Found on the way:** the shipped ini had `RoomScale` and `RoomFadeStart` under [Controls], but both binaries read them
  from [Comfort] (D88): the lines were dead (their defaults are the same values). Moved to [Comfort].
- **Proven [S]** (`mohavr chute 40`, `mohavr landing` polled every 0.75 s):
  - Off: "the game judged it hard (back)"; the pawn in AirDropLanding ~3.5 s, AirDropLanded ~3 s (the gear off), then
    Stand_Idle about 7 s after touchdown.
  - On (the ini, then the menu live): "the game judged it hard (forward) (1) -- made greased"; AirDropLanding ~1 s, then
    Stand_Idle (no AirDropLanded). Off again from the menu: the game's verdict stands (hard (forward)).
- **Not checked:** the disc copy (D92's dump wasn't kept); if a SecuROM splice is in the hook's 64 bytes, the hook stands
  down alone ("bytes differ") and the game judges every landing.

### D109. Physical crouch: the gun and arms stay in the hands -- Decided 2026-11-23
- **Why:** a player: "When I have [physical crouch] enabled, my arms are offset from my body as if they're crouching
  already, and when I then crouch, they move all the way to ground level".
- **Cause:** the move that puts the game's first-person gun and arms into the hand (viewmodel) is built against the
  game's camera, the frame the game poses them in. It took that camera from `g_world.base`, which is the EYE's base: with
  the head's crouch engaged it already carried the crouch compensation (D61: the game's ~64-unit crouch drop added back so
  the eye follows the real head). The parts were therefore drawn that far below the controllers. MinEyeHeight's raise
  went the same way.
- **What:**
  - `g_world.mesh` / `view::MeshCamera()`: the camera before those two corrections. The viewmodel's move takes it; the
    eyes and the hands' mapping (PoseFrameToWorld) keep the raised base. `GameCamera()` is unchanged for its other
    callers (melee, the off hand, throwing, the mounted gun).
  - The standing camera's height falls back to the measured 161 units until it is learnt (a save resumed crouched never
    stood: one run had no compensation at all, the eye 47 cm above the feet).
  - No switch: it corrects D61's own behaviour (`[Controls] PhysicalCrouch` remains the switch, off by default).
- **Proven [S]** (`mohavr gun where`: the drawn gun's origin against its frame at the controller, world units):
  - Before: standing 25.2 -0.9 -15.6; the head's crouch **50.2 -11.8 -74.4** (59 lower; the mesh 88.8 below the move's
    camera instead of 24.1 = the 64.3 compensation); still off just after standing up.
  - After: standing 25.2 -0.9 -15.7; the head 0.30 m down the same; the head's crouch **25.2 -0.9 -15.8**; the stick's
    crouch 25.1 -0.9 -16.0. The eye 110.6-111.7 cm crouched, 161.3 standing (as D61).
  - The shots (logs/shots/d109-before-b-crouch, d109-after-c-crouch): before, the arms hang to the ground; after, the gun
    sits in the view as when standing.
  - During a stance change the mesh's origin moves 10-30 units for a moment (the game's own animation, as before).
- **Not explained:** the report's first half (arms offset while standing). In the simulator, with the switch on and the
  head at the recentre height or 0.30 m below it, the gun is where it is with the switch off. The offset needs the
  head's crouch engaged (the head 0.40 m below the recentre height) or the ~1.5 s after standing up. If a player still
  sees it standing, their log's "crouch:" lines say which.

### D110. The cutscenes' black bars hidden in VR -- Decided 2026-11-23
- **Why:** a player: "black bar on screen during cutscenes".
- **Cause:** the game's letterbox (MOHAHUD_Letterbox, switched by the levels' Toggle Letterbox action) draws black bars
  on the HUD's canvas. In VR the canvas is the head-locked HUD layer (D55: the letterbox stays head-locked), so the
  top bar floated across the middle of the view (the bottom one falls outside the HUD texture).
- **What:** `[HUD] Letterbox` = 0 (shipped): the bars' height (barScreenHeightPercentage) is held at 0 for every VR
  view, before the HUD draws, and put back for a flat frame, so the cinema screen keeps the game's picture as it is.
  1 keeps the bars in VR. bActive and the bars' animation stay the game's (its toggle and the action's "finished"
  output read them). No code patch: a property write each view, as the crosshair's.
- **Proven [S]** (`mohavr hud letterbox on|off` calls ActivateLetterbox / DeactivateLetterbox):
  - Before: one black bar across the view (logs/shots/d109-before-e-letterbox), the top 36 px of the HUD texture black.
  - After: no bar in the view or the texture, the HUD's other elements drawn (d109-after-lb-on, -lbon-host_hud).
  - "hud: the letterbox's bars hidden in VR (5% ...)" / "back for the flat screen" at each change (the pause menu, the
    loading screen).
- **Not checked:** a real mission cutscene (the test switches the letterbox on by the script call the levels use).

### D111. The arms and gun stay still through a crouch or stand -- Decided 2026-11-24
- **Why:** the player, after D109: "Better, but the hands still play a bit of an animation when crouching. Block that."
- **Cause:** the pawn's stance change (CurrentActivity 25, 0.7 s) plays the weapon's stand-to-crouch / crouch-to-stand
  animation on the arms. The gun is drawn from its place in the camera's frame, so the animation moved it in the hand:
  17.5-20.7 cm and 15-26 deg per change (measured in the gun hand's controller frame).
- **Why not the idle swap** (WalkArms / JumpArms, the arms' activity tick): single player ends a stance change on that
  animation's OnAnimEnd (the timer is set for net play only), and the camera's glide between the two heights is the
  animation's Camera bone. Swapped out, the stance would never complete.
- **What:** `[Weapon] StanceArms` = idle (shipped) | game. The game plays its animation; where the first-person parts
  are DRAWN, the gun hand's movement against the camera is taken out. In the arms' component space
  `K = hand^-1 x (hand x Camera^-1 just before the change) x Camera`, put in front of the move for every part (the arms,
  the gun on its socket, the baked move the flash and brass take). The Camera bone is the one the view was taken with
  (`armsik::NoteView`): the move's camera is a frame older than the bones, and through the glide that was 3-4 cm.
  Blended back over 0.2 s when the activity ends.
- **Proven [S]** (the log's "armik: a stance change ... of N ms", measured through the 0.4 s after it too; the Garand;
  the stick's crouch and stand, the head's crouch and stand):
  - game: 17.6-20.4 cm, 15-26 deg.
  - idle, the Camera bone of the bake: 3.3-4.1 cm, 1-2 deg.
  - idle, the Camera bone of the view: **0.4-0.5 cm, 1-2 deg**.
  - Every change completed ("crouch: settled ..." at 96.3 / 111.7 / 161.3 cm as before); `mohavr gun where` afterwards
    25.2 -0.9 -15.6 (unchanged).
  - A shot 0.35 s into the stick's crouch (logs/shots/d111-idle-a-mid-stick-crouch): the gun as at rest.
  - The Colt after `SwitchPistol` (the stick's crouch, stand, crouch): 0.1 cm / 0 deg, 0.5 cm / 2 deg, and one of
    **4.0 cm / 4 deg** -- not explained (the pose the lock blends back to differing from the one it held, or the save's
    firefight: a hit); [H] question 2 asks for it.
- **Not checked:** the other guns; firing or reloading during a change.
- **The menus' text** (the same message: "text in menus is too small ... options for bringing the screens closer or
  making the font bigger"): not built. Measured: the game's menu fonts are a fixed pixel size ("Campaign" is 148 x 20 px
  at 2880x1620 and at 3840x2160), so they shrink on the flat screen as the render size grows -- 7.7% of the screen's
  width at 1920, 5.1% at 2880 (the old default), 3.6% at the player's Quest 3 preset (4128). Screen distance and Screen
  size (D97, General) are the existing levers; the player's ini has neither set. A real "bigger font" (the UI laid out
  smaller and magnified) is research that needs the decompiler.

### D112. Standing up: the arms hold still -- Decided 2026-11-24
- **Why:** the player, after D111: "Arms jitter when standing up."
- **Measured first** (`mohavr arm trace`: per Draw, both wrists and elbows against the eye, the pawn's z, the activity,
  the crouch compensation; the test hands follow the head, so every value should stay constant). Four things moved:
  1. **A 47 cm jump for one frame** of both arms and the gun, at the start of every crouch and every stand. The stance
     change resizes the collision cylinder (half height 49 <-> 96), which moves the pawn's Location, its centre, 47 units
     in one tick with the body going nowhere. Weapon.CatchUp (round 25) took it for a step of the body. In the game since
     round 25; D111 only made it visible.
  2. **The view bounced at the end of the head's stand.** The stand's animation takes the game camera up to 16.5 units
     past the standing height and back. The physical crouch's compensation stopped at zero the first time the camera
     reached that height, so the eye rode the bounce, and the arms, placed a frame earlier, stepped 2-3 cm against it.
  3. **The elbows.** They bend the way the game's pose bends, so the animation D111 took off the hand still reached
     them: the free arm's elbow swung 11 cm and stepped 4.
  4. **The stick's crouch and stand:** the eye rides the camera's glide (as in the flat game), and the hands, placed at
     the view before, trailed it by a frame (up to 2.3 cm a frame, 6.4 cm of wander).
- **What:**
  1. The catch-up's move is the pawn's **feet's** (`viewmodel::PawnFrame`); the first-person meshes, which do go with
     the centre on that tick, are taken back by the centre's (`BodyMoveSinceView(w, true)`).
  2. Through the settle after the head's stand the compensation follows the camera below zero too (to -40), for as long
     as the stance change runs; what is left when it ends fades in 150 ms.
  3. Each elbow keeps the bend it had before the change, in the arms' own space, while D111's lock holds the hand
     (`g_stanceWeight`), blended back with it.
  4. While the lock holds and the eye is not held by the compensation, the hands' targets are carried by the camera's
     own move in the world since their view (`CarryNow`), beyond the body's.
  - All under `[Weapon] StanceArms` except 1 and 2, which correct CatchUp and the physical crouch themselves.
- **Proven [S]** (the Garand; the largest step of any wrist or elbow from one Draw to the next, and how far each
  wandered over the change):
  - The head's stand, before: 47 (the jump), then steps to 3.9; the eye up 16.5. After: **steps to 1.5 cm, wander to
    1.7 cm, the eye still** (the simulator's own 50 cm head teleport aside).
  - The stick's stand, before: 47, then to 4.1; wrists wandering 6.4. After: **steps to 1.5 cm, wrists within 0.5 cm.**
  - The stick's crouch, after: within 0.5 cm, steps of 0.1.
  - Walking (the catch-up's change): "a walk ... the gun hand moved up to 0.2 / 0.4 cm" (0.4-4.0 in earlier logs).
  - Every stance change completed; "a stance change ... the gun hand moved up to 0.4-0.5 cm" as D111.
  - The head's crouch DOWN: steps under 1.0 cm, wander to 1.4 (the head's teleport aside).
  - Room-scale steps through the stick's crouch (the head moved 3 cm sideways eight times): the same one-frame 2.8 cm
    step per move as with no stance change (the test hands following the moved head), nothing added. (A room step
    since the view is taken off the camera's carried move, as D99 keeps it out of the catch-up.)
  - The Colt, three changes: 0.2, 0.5, 0.3 cm (D111's 4.0 cm did not recur).
- **Not checked:** a real stand-up (the simulator moves the head 50 cm in one frame; a real head takes half a second, with
  the hands tracked on their own); the other guns. One run's head crouch was refused by the game three times (an ally
  overlapped the player then; cause not established); the reruns crouched at the first request.

### D113. Both hands on the gun: the whole arm pose held through a stance change -- Decided 2026-11-24
- **Why:** the player, after D112: "Still jitters."
- **What their session showed** (the headset's own log, the build confirmed by its hash): the stick's crouch and stand,
  90 fps, and the Garand held **two-handed** through every change ("hands: foregrip taken" before the first, released
  after the last). Every trace for D111 and D112 had the off hand free. The log's own measure read 0.5-0.9 cm for the
  gun hand, as in the simulator: what moved was not in it.
- **Cause:** with the off hand on the foregrip the support arm is not placed by its controller; it is the game's own
  left hand on the gun, drawn through the gun's move. D111 held the gun hand alone, so the stand's animation still
  moved the left hand along the gun.
- **Reproduced [S]** (`[Debug] TwoHanded=1` solves the arms as two-handed; the simulator's test hand can't hold the
  foregrip and press the stick): through a stand the support wrist wandered 5.1 / 3.1 / 3.4 cm and its elbow 5.4, in
  steps to 1.2 cm a frame. The crouch was steady.
- **What:** the lock holds the WHOLE arms' pose, not the gun hand: the bones as they were just before the change, carried
  with the Camera bone, are what the arms are drawn (and solved) from; the gun, on its socket, takes the gun hand's
  hold as before. Blended back bone by bone over 0.2 s. A change begun inside that blend (crouch, then stand at once: the
  session did it twice) starts from the pose shown at that moment. D112's separate hold of the elbows' bend is gone
  (the pose it read is held now).
- **A recorder:** the first six stance changes of every session log the per-Draw line ("armik: drawn": both wrists and
  elbows against the eye, the pawn's and the head's z, the activity, the compensation, "two-handed"). A headset
  round that still shows something returns its frames, not only a verdict.
- **Proven [S]:**
  - Two-handed, the stick's crouch, stand, and a stand 0.75 s after a crouch: every wrist and elbow within 1.0 cm over
    the change, the largest step from one Draw to the next 0.1-0.2 cm (before: 5.4 cm, steps of 1.2).
  - The free off hand again: the stick's stand within 1.8 cm (steps of 0.4), the head's stand steps under 1.0 (its
    teleport aside); "a stance change ... the gun hand moved up to 0.4-0.5 cm" as before.
- **Not proven:** that this is all the player sees. `[Debug] TwoHanded` only makes the arms' solve two-handed (the gun's
  own pose stays the gun hand's); a real foregrip hold also aims the gun through both controllers, which no trace here
  covered. The recorder is there for that.

### D114. The gun held still through a stance change; the lock rebuilt on the view's camera -- Decided 2026-11-24
- **Why:** the player, after D113: "Arms no longer shake, but gun still does."
- **Their session** (two-handed Garand, the stick, crouch and stand in quick succession; the recorder's frames kept in
  logs/headset-20261124-d113-*): the wrists held, but the recorder had no measure of the gun itself.
- **Measured** (the per-Draw line now carries the gun in the gun hand's frame and the gun hand in its controller's;
  `tools/stance_trace.py`), two-handed in the simulator:
  - a stand: the gun moved 1.52 cm and turned **3.69 deg in the hand, 0.70 cm and 1.73 deg of it in single frames**;
  - a crouch: 0.06 cm, 0.13 deg.
- **Cause:** the gun is its own part on a socket of the arms. D113 drew it by the gun hand's hold, and the stand's
  animation turns that socket against the hand.
- **What:** the lock no longer hangs anything off a bone. Every first-person part is drawn from where it was at the last
  Draw before the change, **in the frame of the camera the move is built on**: the arms' bones (one frame for the
  component) and each other part's own frame (the gun, whatever else is attached). Held there, a part is still in the
  hand exactly, whatever the animation does to the bones, the socket or the Camera bone.
  - The reference is the last update before a Draw. A tick updates the parts several times, some half way (the frame
    moved, the bones not yet), and the tick a change begins is one of those: taken from any update, the reference was
    47 cm off.
  - No new reference for half a second after a change (the game is still blending its animation out).
  - Held from the first update of the change (a 50 ms ramp let the animation's first frame show: 1.6 deg).
- **D112 corrected:** on the tick the cylinder is resized the part's LocalToWorld goes up 47 units and its bones come
  down 47: it does not move in the world. The catch-up takes the part back by the FEET's move, like the hands'
  targets. (D112 took it back by the centre's, which only suited a hold built on the bones of the view before; with
  the lock off it would have jumped.)
- **Proven [S]** (per Draw, over the whole change and the blend back):
  - Two-handed (`Debug.TwoHanded=1`), the stick's crouch, stand, and a stand straight after a crouch: **the gun in the
    hand 0.00 cm, 0.01 deg**; the gun hand in its controller's frame within 0.47 cm (the idle's own sway outside the
    lock), steps to 0.11; wrists and elbows within 0.6 cm, steps of 0.1.
  - The free off hand: the stick's stand and the head's stand and crouch the same (0.00 / 0.01 deg; the head's
    teleport aside).
  - Room steps through the stick's crouch: as with no stance change.
  - The Colt: 0.1-0.3 cm. Walking: "a walk ... 0.2 / 0.5 cm".
  - `StanceArms=game`: the animation alone (17.6-20.4 cm), no 47 cm frame.
- **Not proven:** a real foregrip hold (the simulator's two-handed solve keeps the gun's own pose on the gun hand); the
  recorder now measures the gun, so the next session's log says.

### D115. The hands go with the eye, not under its floor -- Decided 2026-11-24
- **Why:** the player, after D114: "Hands and gun shake when reaching the bottom of the crouch. One quick shake when
  beginning to stand back up."
- **Their session** (the recorder, logs/headset-20261124-d114-*; `tools/stance_trace.py`): over all six recorded
  changes the gun in the hand moved 0.00 cm / 0.01 deg and the gun hand in its controller's frame 0.40 cm -- the lock
  held. But the head was 0.43 m under the recentre height throughout (a seated player), so the stick's crouch put the
  eye at 53 cm above the feet, and `Camera.MinEyeHeight` (60) held it: "the eye held 60 cm above the feet (raised
  1.0-7.4 cm)". In those frames both wrists moved together against the eye, 0.4-1.6 cm a frame.
- **Cause:** D112 carries the hands with the game camera's own move between the view and the Draw. Under the eye's
  floor the camera goes on moving (down to 53, and back up from there as the stand begins) and the eye does not.
- **What:** the carried move is the eye's base's: the higher of the camera and the floor, before and after
  (`view::EyeFloor`, the camera's z and the floor's as the last view had them).
- **Proven [S]** (seated: the head 0.43 m under the origin, the stick, two-handed solve; wrists against the eye):
  - Before: through the crouch's bottom the wrists wandered 2.6 cm, steps to 1.9; a 1.8 cm step as the stand began.
  - After: within 0.5-1.0 cm, steps of 0.2 (the crouch) and 0.1 (the stand); the gun in the hand 0.00 / 0.01 deg.
- **Test notes:** the harness sometimes leaves the game showing a cursor ("cinema: ON ... UI menu: cursor shown") with
  no menu open, and nothing of the test then runs; seen when "in gameplay" took 12-13 s. A rerun is the only cure so far.

### D116. The two-handed aim comes in with distance, not at a cut-off -- Decided 2026-11-28
- **Why:** a player's report with a clip and MOHAVR.log (logs/player-20261127/; 0.8.17, the MP40): "issue I am having
  with the guns, only happens when I 2 hand them. Feels like the gun snaps into a default position and ignore my
  controller position".
- **Their session:** the clip (8.5 s, about 22:59:15-23.7) is the last seconds of one two-handed hold and its end (the
  log: 22:58:58.69 "gun in the right hand, two-handed", 22:59:23.71 "gun in the right hand"; nothing between them), no
  stance change, no reload. While the hold lasts the gun jumps in single frames, and for stretches on alternate frames,
  between following the off hand and one fixed pose; that pose is the one the gun has in the clip's last frames, after
  the off hand lets go, so it is the gun hand's own.
- **Cause:** `Hands::Update` turned the gun to the off hand only while that hand was more than 12 cm from the gun hand
  (`Len(want) > 0.12f`, there since the foregrip was written, round 14); nearer, the gun took the gun hand's pose, at
  once and whole. A hand hovering at 12 cm flickers between the two. Not a 0.8.17 change. (A hand the runtime loses is
  held where it was, `pad.HoldLost`, so tracking loss does not give this pose.)
- **What:** `[Hands] ForegripBlend=5 12` (cm; host only, no shared block change). Under the first distance the gun
  follows the gun hand alone, past the second it points through the off hand as before, between them the turn is
  scaled (smoothstep, about the same axis). The turn also fades out between 100 and 160 degrees off the foregrip's line
  (a hand brought round behind the gun hand no longer swings the gun about to point backward). "12 12" is the old
  cut-off, with no fade. `out.turned` (the melee's epoch) is set by any part of the turn.
- **The host's log** now says what each hold was like when it ends: "hands: two-handed for 24.0 s -- the off hand 4 to
  30 cm from the gun hand, up to 180 deg off its line; the gun followed it fully 34% of the time, partly 10%, not at
  all 57%". The player's MOHAVR-host.log from a session where it happens tells whether this was their case.
- **Proven [S]** (work/research/tests/twohand1.ps1: the MP40, the grip held, the off hand moved 22 -> 4 cm from the
  gun hand along a line 40 deg off the barrel in 2 s, back out, and round the gun hand's side at 14 cm from 40 to 200
  deg; `mohavr arm trace`, the drawn wrists against the eye per Draw, `tools/wrist_trace.py`):
  - The cut-off ("12 12"): the wrists jump 9.94 / 12.79 cm in one frame going in, 10.22 / 12.57 coming out.
  - "5 12": the largest step in a frame 0.28 / 0.36 cm, in and out. ("6 16", tried first: 0.22 / 0.24.)
  - Round the side: no jump in either (0.36 / 0.45 before, 0.73 / 0.91 now); the gun hand's wrist travels 15.4 cm
    where it went 29.3 (the gun no longer swings round).
  - A harness cycle on the shipped defaults passes.
- **Not proven:** that the cut-off is all of this player's snap. Their host log was not sent; "the guns" may include
  the Garand, whose foregrip is 30 cm out (a hand that takes it there is far from 12 cm unless the hands close up
  afterwards: the hold lasts until the grip is let go, wherever the hand goes). Measured: the MP40's magazine spot is
  29 cm from the gun hand, so a hand on the magazine is not it. [H] decides.
- **Why 5 and 12:** past 12 cm nothing changes from 0.8.17 (holds the player has tuned stay as they were), unless the
  off hand is more than 100 degrees off the foregrip's line. Under 5 cm the direction between the two hands is mostly
  tracking noise.
- **A change for the headset to judge:** between 5 and 12 cm the gun now turns part of the way to the off hand, where
  it ignored that hand before. A close hold that was steady because the off hand did nothing now follows it a little.
- **Test notes:** one run of this test failed before its first step (logs/th-fail-*.log): 1.3 s after the weapon was
  given the game showed a UI menu with a cursor ("cinema: ON ... UI menu: cursor shown", "pointer: pointing at the
  menu"), no gun was drawn by the weapon switches, and 19 s later the game exited by itself (the host: "the game's side
  is quiet", "the game exited"; no crash dump). Cause not established: the player was at the PC about then, and D115's
  note describes the same picture. No two-handed hold happened in that run, so D116's code did not run in it; the same
  binaries then passed the sweep and a cycle.

### D117. A use prompt's look test takes the head's direction -- Decided 2026-11-29
- **Why:** players who turn round for real: "the position they are facing vs what the game thinks they are facing do not
  line up. So when a prompt to interact with an item is in front of them, they need to turn in game to be able to
  interact with it."
- **Cause** (the script, `MOHAPlayerController.UpdateCSAList`, each PlayerTick; ENGINE-NOTES, "The prompt's look test"):
  an action with `bLookAt` shows its prompt, and takes the use button (`UsedBy` refuses while `bDirty`), only while the
  game's camera looks within `fLookAtThreshold` (0.7: 45 deg) of it. The camera is `GetPlayerViewPoint`: the soldier's
  heading, which a real turn does not change (D20, D93: it is turned by the stick only), with the head's pitch (measured:
  the camera pitch -60 with the head 60 down). By the classes' defaults bLookAt is on for the plain `MOHACSA` (a level's
  "use" spots), `MOHACSASpawnable` and `MOHADemoChargeCSA` (the charges), and off for weapons, crates, grenades, mounted
  guns and ladders; a level can set it either way on each action it places.
- **What:** `[Controls] UseDirection=head` (shipped; `body` = the game's own). src/mohavr/uselook.cpp, per Draw: for each
  listed bLookAt action the pawn is inside the cylinder of, the script's own test with the head as the camera (the
  head's position and line of sight). Where its answer differs from the game camera's -- or the camera's dot is within
  0.03 of the threshold -- the action's `fLookAtThreshold` is set to -2 (passes) or +2 (fails), so the script itself
  shows or holds back the prompt; where they agree it has its own value. Several the head faces at once: the script
  ranks by its camera's dot, so all but the heaviest by the head's dot (the script's formula; `IsUsableBy` asked) are
  set to fail. The action's own threshold is put back when the two agree, the player leaves it, the switch goes off,
  there is no pawn, or the view is not the head's (a cutscene, the cinema screen; `view::HeadViewNow`); an object is
  checked alive (its class and name) before it is written. Nothing is hooked; no other use of the game's camera changes.
- **A player who has not turned gets the game's own answer** (the head's line and the camera's are then the same but
  for where the head is in the room): measured, the two dots equal at pitch 0, -60 and +60, no threshold held.
- **Proven [S]** (work/research/tests/uselook1.ps1, logs/uselook-b-MOHAVR.log; a dropped gun's action given bLookAt
  and a threshold of 0.4 for the test -- `mohavr use look 1 0.4`; no real charge or switch was looked for, and the mod
  cannot list a level's actions, only those the player is at; the use button was not pressed -- bDirty is what `UsedBy`
  refuses on):
  - The report, `body`: the soldier turned 120 deg away (`mohavr use turn 120`), the head turned back onto the thing:
    the camera -0.06 fails, bDirty 1, no prompt (bDisplayed 0).
  - The same, `head`: threshold -2, bDirty 0, bDisplayed 1. The head turned away with the soldier: its own threshold
    again, bDirty 1.
  - The soldier on it and the head turned 60 / 120 / 180 deg away: threshold +2, bDirty 1, no prompt.
  - Two at once (a second gun 90 deg round, thresholds 0.2, the soldier facing the second): `body` shows the second;
    `head` shows the one the head is nearer (the other +2), and swaps as the head turns between them.
  - `body` again and `mohavr use look 0`: every threshold and bLookAt as it was.
- **Not covered** (the same heading, other tests; found in the script, none measured):
  - `MOHALadderCSA`: its own test on the pawn's rotation and the controller's pitch.
  - Kismet "Used" triggers (`PlayerController.GetTriggerUseList`): the camera's front half (dot >= 0), so only a
    turn past 90 deg; whether the levels have any is not known.
  - `FindMountedGunToUse` ranks nests by the pawn's rotation (it does not refuse).
  - Native readers of these fields, if any (both classes are native).
  - An action without bLookAt (a dropped gun, a crate) listed beside a look-at one is still ranked by the game camera's
    dot: after a real turn it can outrank the charge the head faces, and a threshold cannot hold it back.
- **The player, 2026-11-29:** "Planting charges was the item users mentioned with the facing issues."
- **Proven on a real charge [S]** (work/research/tests/charge1.ps1, background mode; logs/charge-c4-MOHAVR.log). The
  save's four AA guns (`MOHAFlakwirling20mm`) are blown up and their spots gone, so one is given its spot again by its own
  `PostBeginPlay` (`mohavr use respawn 0`) and the player stood at it (`mohavr use find`, `goto`): a
  `MOHADemoChargeCSA` with bLookAt 1, threshold 0.70, cylinder 125. The soldier on it: the camera 0.98, the prompt
  shown. `body`, the soldier turned 150 deg away and the head on the charge: the camera -0.85, bDirty 1, no prompt.
  `head`: threshold -2, bDirty 0, bDisplayed 1; the captured frame has the charge's red outline dead ahead.
- **The plant's turn: measured, and taken out of the view by D119.** What follows was the reading before it.
- **A comfort matter for the player to decide** (read in the script, not measured): planting a charge turns the soldier
  to the charge's own yaw (`UpdateViewModelRotation`: the controller's rotation eased from where it was to
  `DemoChargeCSA.Rotation.Yaw` over DemoPlaceTime, 0.9 x the gun's put-down time), and the VR view's heading is the
  controller's. Until now a plant could only begin with the soldier within 45 deg of the charge; with `head` it can
  begin with him turned any way, so the world can swing by up to 180 deg in under a second as the plant starts.
  `UseDirection=body` is the old behaviour. Whether the shipped default stays `head` is the player's call.
- **Not proven:** on a real charge or switch (the test's action is a weapon's with bLookAt set by hand) [H]; whether a
  checkpoint written while a threshold is the mod's keeps it (the value is put back as soon as the player leaves or the
  two agree; a kept -2 / +2 would be corrected by the mod on the next visit, and without the mod a +2 would hide that
  prompt).
- **The wider fix not taken:** the soldier's heading following the head (every one of the above at once) changes
  where "body" things point -- the stick's move direction in `body` mode, the arms' torso (D93/D98), the stance locks
  (D111-D115) -- and is the player's call.
- **Test notes:** `mohavr use [list]` logs each listed action (its thresholds, the camera's dot and the head's, bDirty,
  bDisplayed); `mohavr use head | body | ini` switches the test at run time; `mohavr use look 1 [thr]` / `look 0`;
  `mohavr use turn <deg>` turns the soldier as a snap turn does. The simulator's yaw +Y turns the head -Y in the world.
  One launch of this test sat in the game's intro movie until the harness's 150 s wait for the main menu ran out (the
  mod had started normally; why the movie was not skipped is not established); the rerun passed. Cost: the pacer's wait
  stayed 9.4-9.5 ms a Draw at 89-90 Draws a second with the head's test running at two actions. A first version also passed a thing the head faced on the ground whatever its
  pitch; dropped once the camera's pitch was seen to be the head's already (logs/uselook-a-MOHAVR.log).

### D118. Tests behind the player's windows: the harness's background mode -- Decided 2026-11-29
- **Why:** the player: "Can you run these tests without taking the PCs focus?", then "build the no-focus test mode". Every
  harness run took the foreground, the keyboard and the mouse for a minute or more. Two runs were lost with the player
  at the PC: D116's (logs/th-fail-*: "cinema: ON ... UI menu: cursor shown" mid-test, the picture now measured below for
  a game that has lost the foreground; why the game then exited is still not known) and D117's (the intro movie; not
  explained). In one foreground run the pawn was 79 units from the test's gun at one step and 143 at the next, with
  nothing in the test moving him (cause not established; the player's own keys reaching the game would do it).
- **Measured** (work/research/tests/bg_meas1.ps1: gameplay reached the old way, then the foreground given back and the
  game's windows sent to the bottom; `tools/focus.py watch` beside it):
  - In the foreground the game clips the cursor to its window and recentres it (the watcher: 4 clips, 2 jumps, the
    foreground held 35 s).
  - Out of the foreground it goes on at 90 Draws a second and still takes game commands and the mod's capture. It does
    not pause. But its ShowCursor count rises to 0, which the mod reads as a menu ("cinema: ON ... UI menu: cursor shown":
    the view flat, the hands idle), and a pad's Start does nothing.
- **Read in the exe** (tools/pe_imports.py, tools/disasm.py; addresses.hpp has the sites):
  - FWindowsViewport's input poll reads the pads only while `GetFocus()` is its window (0x109240FB).
  - Its cursor update captures and clips the mouse when `GetForegroundWindow()` / `GetFocus()` is its window (0x10923960).
  - The DirectInput mouse and keyboard are set `DISCL_FOREGROUND | DISCL_NONEXCLUSIVE` on the foreground window before
    each Acquire (0x10923DCF, 0x1092419D). By DirectInput's rule they should then read nothing while the game is not
    really the foreground window, whatever it is told (read, not measured: see Not proven).
- **What:**
  - **The mod, `[Debug] Background=1`** (src/mohavr/background.cpp; 0 in every shipped ini, and tools/package.ps1 now
    refuses a package whose ini has it or GameCommands on): verified IAT swaps, in before the game makes its window.
    `GetFocus` / `GetForegroundWindow` answer the game's window; `SetCursorPos`, `ClipCursor` and `SetCapture` do nothing
    (the focus is only answered if all three are held back); `GetCursorPos` answers the spot the harness used to park the
    cursor at (the menus follow hover); the window is created `WS_EX_NOACTIVATE`, shown `SW_SHOWNOACTIVATE` and kept at
    the bottom of the z-order; `SetFocus` / `SetActiveWindow` do nothing.
  - **The harness** takes its mode from the deployed ini (one switch): no `focus-game`, `SendInput` or `SetCursorPos`;
    screens from the mod's capture only; `key` plays the virtual pad through the host (`enter` A, `esc` Start, the
    arrows the D-pad, `back` B); gameplay after Continue is proven by a new "cinema: off -- stereo, head-tracked" line
    in the mod's log, not by the Esc probe; `launch` starts `tools/focus.py guard`, which gives the foreground back if
    the launcher, the EA app or the simulator's window takes it and keeps the game's and the host's windows at the
    bottom (`quit` ends it).
  - **The proof, `tools/focus.py watch`:** every 25 ms the foreground window's process, the cursor's clip rectangle and
    cursor jumps; exit 1 if any of the game's processes held the foreground or the cursor was clipped. (It logs no other
    program's window title.)
- **Proven [S]** (another program's window in the foreground throughout, by the watcher; whether the player was typing
  at the time it cannot say):
  - `work/research/tests/bg_cycle.ps1`: "cycle OK in 43s"; the watcher: "ours held the foreground: never; cursor clipped
    0 time(s); cursor jumps 0"; the guard gave nothing back (nothing took it). The mod: "the game's window created not
    to be activated", "shown without activating (ShowWindow 5 -> 4)", SetCapture / ClipCursor / SetCursorPos held back.
  - `uselook1.ps1 -Background` (D117's whole test, 95 s): every step as in the foreground run; `harness.ps1 ingame`
    (the pad's Start to the pause menu and back) "in gameplay"; the watcher clean again.
  - `twohand1.ps1 -Background` (D116's test: the test hands, a raw grip held 24 s, keyframes; 86 s): "foregrip taken",
    the wrists' largest step 0.28 / 0.36 cm in, 0.33 / 0.37 out, 0.73 / 0.91 round the side (the foreground run: 0.28 /
    0.36, 0.28 / 0.36, 0.73 / 0.91); the watcher clean.
  - The foreground mode after the harness's edits: a whole `uselook1.ps1` run on this build with Background=0 (the
    mistaken one below; logs/modlogs/20261129-003705-run.log) reached gameplay, ran and quit cleanly.
- **Not proven:**
  - That the player's typing and mouse cannot reach the game while it is told it has the focus (expected from
    DISCL_FOREGROUND; nobody has tried keys and mouse during a background run and looked).
  - With nobody at the PC (Windows lets a new window take the foreground more freely then): the guard is what would
    give it back; it has not had to yet. If the simulator's window took the foreground and lost it during gameplay, D74
    would pause the game (the host's log: "session state", "focus lost").
  - The game's sound still plays; nothing was done about it.
  - Whether the launcher's dialog or the simulator's window shows on top for a moment without taking the foreground
    (the watcher sees the foreground only): the player's eyes.
  - Steam's copy (this PC has the EA app's).
- **Stays in the foreground mode:** any test of focus, the cursor or the pause (D74, D101, D103's real pointer), the
  `alttab` action (refused in background mode), full screen, and the release check -- background mode fakes the focus,
  and a release is checked the way a player runs it.
- **Known difference:** "in gameplay Ns after Continue" is shorter in background mode (3 s against 10-12): it is the log
  line's time, not the Esc probe's round trip.
- **A mistake on the way:** the first `uselook1.ps1 -Background` run went in the foreground -- the edit that gave the
  script the option had failed, and the run was sent with it, not after it.

### D119. Planting a charge no longer turns the view -- Decided 2026-11-29
- **Why:** D117 lets a player who has turned round for real start a plant with the soldier facing any way, and the game
  turns the soldier to the charge as a plant starts. Measured on a real charge (logs/charge-c5-MOHAVR.log; the soldier
  150 deg off, the head on the charge, the use button held): the controller's yaw went 4.7 -> -145.3 deg in 0.32 s
  (`PlayerPlacingDemoCharge`: `SetRotation(LerpRot(MountStartingRot, the charge's yaw))` over DemoPlaceTime) and the
  view with it -- the head's heading in the world from -145.3 (on the charge) to 64.7: the world spun 150 deg in a third
  of a second and the player was left looking away from the charge for the rest of the plant. D117's own test then
  held the prompt back ("the head faces away"). A player who has not turned is turned too, by however far the charge's
  own yaw is from his heading (the turn is to the spot's yaw, not to the direction of it; only a case where the two
  agree was measured).
- **What:** `[Comfort] PlantTurn=0` (shipped; 1 = the game's turn). While the controller is in `PlayerPlacingDemoCharge`
  the view's heading is the one the plant began with (`MountStartingRot.Yaw`, the script's own record), whatever the
  game's camera does (`uselook::HeldYaw`, read in the view hook: it sets the heading the eyes, the hands and the aim are
  mapped with). The game is left to turn the soldier, so that what it places by his heading lands where the player is
  looking. Measured for the charge in the hand: its mesh sits 142-143 deg round in the world in every run, held or not
  (in the held runs "-31 -20" in the view's frame: behind the held heading, so ahead of the head). The arms: not
  measured. Through a held plant the head's pitch is not written to the controller (the game's level pitch stays, as
  D120's shot wants). When the state ends the controller's yaw is written back to
  that heading, and the view is held two more Draws (the frame whose camera still has the charge's yaw). Independent
  of `UseDirection`.
- **Proven [S]** (charge1.ps1 -Plant, background mode, the shipped defaults; logs/charge-d1-MOHAVR.log):
  - "a plant begins -- the view keeps the soldier's heading (4.7 deg)"; the controller eased to -145.3 in 0.27 s while
    the view's game yaw stayed 4.7 and the head's heading in the world -145.3, every Draw; the Comp B in hand; 3 s
    later "the plant over -- the soldier's heading put back (the game had turned him -150.0 deg)", the Garand back in
    hand, the spot used up, the head tracked. The mid-plant frame (logs/shots/011606-plant-mid-h1.png) has the charge's
    outline ahead.
  - The same with the soldier 60 deg off (logs/charge-d2-MOHAVR.log): held, put back (-60.0).
- **Not proven:**
  - How the plant looks and feels in the headset: the arms, the charge in the hand, the crouch the plant brings [H].
  - A plant let go early: the use button released after 1 s still planted in the test (the pad's release is not what
    cancels, or nothing does); the code that ends the hold is the same either way.
  - A snap turn during a plant goes to the controller's yaw the game is easing, and is lost when the heading is put
    back.
  - A plant begun on a real, undestroyed gun in its own mission (the test's spot is a respawned one on a blown-up gun).
- **Test notes:** `mohavr use find` lists every action in the loaded levels and the artillery pieces (UWorld's levels
  and each level's actors found by what the arrays hold: a level's first actor is its WorldInfo); `mohavr use respawn <gun>`;
  `mohavr use goto <n> [back] [turn]`; `mohavr use plant` records the controller's state and yaw for 60 s; `mohavr use
  hold 0|1|ini`. The charge the test plants goes off 4 s later beside the player ("the game's screen tint runs").

### D120. The game aims a charge's plant -- Decided 2026-11-29
- **Found** while checking D119 (the logs of five plants on the same spot, logs/charge-*-MOHAVR.log): a charge is
  planted by "firing" it. `EALADemoCharge.ProcessInstantHit` puts the explosive at the spot whatever the shot hit -- and
  sends the level's `SeqEvent_DemoChargePlaced` to **the actor the shot hit**. The mod aims every shot of the player's
  along the gun hand's ray (M7), this one too.

  | run | the plant's shot | hit | the level's cutscene after ("melee: off -- a cinematic") |
  |---|---|---|---|
  | c5 (the game's turn; the test hand's ray then at the gun) | the hand's ray | `MOHAFlakwirling20mm_0`, 0.6 m | yes |
  | h1, d1, d2 (the view held; the test hand's ray elsewhere) | the hand's ray | a wall (`...BSP_StaticMeshActor_1`), 1.4-3.7 m | **no** |
  | e1, e2 (this change) | the game's own | `MOHAFlakwirling20mm_0`, 0.6 m (the same line traced by the test) | yes |

  So since M7 a plant registered with the level only if the gun hand happened to point at the gun as the plant
  finished. No player has reported it (a hand held out in front of a gun 0.6 m away mostly points at it).
- **What:** while the pawn's weapon is an `EALADemoCharge` the hand's aim stands down (aim.cpp, as for a manned gun):
  the game's own `GetBaseAimRotation` goes through -- the heading it has just turned the soldier to, level. No switch:
  a fix of the mod's own aim, and the charge has nothing to aim at.
- **Proven [S]** (charge1.ps1 -Plant -After 25, background mode, the shipped defaults; logs/charge-e2-MOHAVR.log): "aim:
  a demolition charge in hand -- the game aims its plant"; the game's line (pitch 0.0, yaw -145.3) meets the gun at
  0.6 m; the plant over, the level's cutscene runs 12 s; then "aim: the charge gone -- the hand aims again", the aim
  ray back, the Garand in hand, the head tracked. D119's hold as before.
- **Not proven:** on an intact gun in its own mission (this one is a blown-up gun given its spot again; what its
  cutscene and Kismet do the first time round was not seen); the other things a level may hang on that event.

### D121. A real turn turns the soldier -- Decided 2026-12-03
- **The player, 2026-12-03:** "Users ask for physical turning to move in game orientation. Currently when they turn, the
  compass does not turn with them."
- **Found:**
  - The soldier's heading (the controller's yaw) only ever moved with the stick; the view added the head's yaw from the
    room on top. So after a real turn the game's "forward" -- the compass, the game's own tests of facing, what it turns
    the soldier to -- stayed where the stick had left it. D20 (the walk), D93 (the arms' torso) and D117 (use prompts)
    each patched one consequence.
  - The compass reads the controller's yaw: `mohavr use turn 90` (the controller turned, the head still) turned the
    compass's north and squad beads a quarter turn (logs/shots/turn-m1-before-compass.png, -after-).
  - The game camera sits on the pawn's axis: a 90 deg turn of the controller moved it 0.2 units (logs/turn-m1-trace.txt).
    A turn of the soldier moves the eye nowhere, so it needs no position correction.
  - A controller yaw written after a Draw reaches the game camera at the next tick.
- **What:** `[Controls] TurnWithHead` (shipped **1**). After each frame is drawn, the soldier is turned by the head's yaw
  against him: the head's yaw in LOCAL less the turn already taken. The turn is written to the controller's yaw and the
  pawn's, beside D88's room step (vr_view.cpp `HeadTurnStep`), and is a delta, so a snap turn in the same frame stays.
  - **The view doesn't move.** LOCAL is turned into the world by the game's yaw less the turn taken (`g_world.yaw`, the
    mapping). The turn is taken into that mapping at the next Draw's start, when the controller has it (as D94's origin
    shift). `GameCamera`, `MeshCamera` and `HeadInWorld` still give the game's yaw (`g_world.gameYaw`); their callers use
    it as the soldier's heading.
  - **The gun and the arms.** The parts' bake is told of the turn (`viewmodel::RoomTurn`, about the pawn's axis): it is
    left out of the catch-up and taken back off the parts until the next view, as D99 does for a room step. The room
    step's own arithmetic is unchanged.
  - **The move stick.** The host turned it by the head's yaw in LOCAL (MoveDirection=head), which now also holds the
    soldier's turn. It gets the turn taken (shared block v40, `turnTaken` in a reserved slot; no layout change) and
    subtracts it.
  - **The arms' torso** (D93) eases toward the hands (or the head) from the soldier's heading, so it is taken back by
    each turn when the views take it (`armsik::SoldierTurned`, at the next Draw's start). Without that, every glance
    turned the shoulders with the head.
  - **When it holds** (logged on each change, "turn: held -- why"): only in the player's own walking view (the
    controller's state `PlayerWalking`; not a cutscene or a menu, a manned gun, a plant (D119), the airdrop (D75's
    phase: the controller is in state `Airdrop` under the chute), the landing's held view, or
    `Camera.SteadyHeading=0`), and while the head looks within about 70 deg of level. Coming out of a hold, the
    soldier is turned to the head in one step and the view stays where it is (a step of any size: E below).
  - The stick and snap turns turn the view as before.
  - **A recentre** drops the turn taken from the mapping: the new LOCAL's forward is the soldier's heading, as a
    recentre always made it. Walking, the view doesn't move at a recentre (he already faced where the head looks).
    Through a hold, it brings the view back onto his heading, as before.
- **Proven [S]** (work/research/tests/turn1.ps1, turn2.ps1, background mode; logs/turn-t2-*, turn-b1-*):
  - A (the head swept 90 deg in 1.2 s, the test hands still in the room): the controller and the pawn followed every
    frame ("the head -88.93 in LOCAL, taken -88.93"). The mapping held at -23.58 for all 362 frames; the head in the
    world equals the game's yaw after each step (a step is at most 9.5 deg, one frame behind). The drawn wrists' largest
    step in a frame was 0.14 / 0.17 cm, and the gun in the gun hand's frame didn't move.
  - B (the same with the bake not told: `mohavr turn bare`): the wrists jumped up to 2.25 cm in a frame. That is what
    RoomTurn removes.
  - C (a real turn of 88 deg, then the stick forward): the pawn walked at -111.3 deg, the head's direction in the world
    (-111.3), for 18 units, then slid along a wall.
  - D (the right stick): the mapping and the game's yaw both turned 68.8 deg; the head's yaw in LOCAL didn't change.
  - E (the head jumped 180 deg in one pose): one step of 177.7 deg, no "cinema: ON", no held frame; the mapping
    unchanged.
  - F, J (a 60 deg turn while the head moves 30 cm: room-scale steps): the mapping held. The wrists' largest step
    against the eye (3.8-3.9 cm) is the room step's own: H (the switch off, no turn, the same move) gave 4.4 cm.
  - G (`mohavr turn off` at run time): "held -- off"; the controller stays.
  - The compass after the real 90 deg turn: turned a quarter turn (logs/shots/turn-t2-compass-0-90.png).
  - A real charge with the switch on (charge1.ps1 -Plant -After 25; logs/charge-f3-MOHAVR.log): the head turned onto the
    charge turned the soldier onto it (the game's camera -145.3, the head -145.3). "turn: held -- a charge being
    planted", D119's hold, D120's shot, the level's 12 s cutscene, then "turn: the soldier's heading follows the head"
    again.
  - The torso on a glance (turn3.ps1; logs/turn-r1-*; both hands still in front of the chest, the head 10 or 40 deg
    and back in 0.3 s each way). The elbows' farthest travel:

    | | 10 deg | 40 deg |
    |---|---|---|
    | the switch off (the old behaviour) | 0.4 cm | 0.4 cm |
    | on, the torso told (shipped) | 0.4 cm | 0.7 cm |
    | on, the torso not told (`mohavr turn torso 0`) | 3.5 cm | 13.2 cm (5.5 cm off at the end) |

    In the 40 deg glance the off hand's wrist stepped 0.7 cm up and back in one frame (elsewhere 0.14); not explained.
  - The parachute (`mohavr chute 30`; logs/turn-r1-chute.txt): "turn: held -- the airdrop" from the chute's opening,
    then "held -- the landing's view held" through the landing.
  - Recentres (turn4.ps1; logs/turn-c1-*; with D122): three recentres while walking, at 90, 45 and -30 deg. The
    soldier's yaw and the head's in the world were the same before and after each (-113.6, -68.6, 6.4). Through a hold
    (`mohavr turn off`, the head then turned 60 deg away), the recentre put the view back on the soldier's heading
    (6.4). A recentre with a turn taken during a hold (logs/turn-r1-recentre.txt: -90 deg dropped): the view on his
    heading.
- **Not proven:**
  - How it feels in the headset [H]: the compass, and the soldier now facing wherever you look.
  - A manned MG42, a ladder, a physical crouch, left-hand mode (the bake's turn goes through the mirror): the gate
    holds the turn off a manned gun and out of states other than PlayerWalking, but none was run here. The states met
    were PlayerWalking, PlayerPlacingDemoCharge and Airdrop.
  - In A the gun hand turned up to 0.67 deg against its controller over about 0.2 s, mid-sweep (not in B or F); the
    cause is not established.
  - A recentre after a hold during which a turn was taken and the head then moved (turn-r1's held recentre had the head
    still after the hold; turn-c1's held case had no turn taken).
  - Left-hand mode: run on 2026-12-07 and found wrong; held there (D123).
- **What changes for players:**
  - With it on, `MoveDirection=body` ("look around while walking straight") does the same as `head`: the body is
    where you look.
  - Cutscenes and manned guns begin from the soldier's heading, which is now where the player last looked, not the
    stick's heading. The game's own turns (a cutscene's end, mounting a gun) still turn the view as before.
  - `TurnWithHead=0` gives the old behaviour.
- **Test notes:** `mohavr turn trace` logs each Draw's step for 5 s (the head in LOCAL, the turn taken, the step, the
  controller and the pawn, the mapping, the game's yaw, the head in the world). `mohavr turn on|off|ini` switches it at
  run time; `mohavr turn bare|comp` leaves the bake untold, `mohavr turn torso 0|1` the torso (tests only). `work/research/tests/head_sweep.py --from --to
  --seconds [--x --x-to]` turns the simulator's head smoothly. charge1.ps1's "the soldier turned away, the head back on
  the charge" setup only means something with `mohavr turn off`: with the switch on, the soldier follows the head onto
  the charge.

### D122. A second recentre is no longer off by the first -- Decided 2026-12-03
- **Found** testing D121's recentres (logs/turn-r1-host.log): the host locates the head in its current LOCAL, and
  creates the new LOCAL in the runtime's own space with that pose as if it were the runtime's. The first recentre was
  right (the current LOCAL was the runtime's). Every later one was off by the turn of the one before. Measured: the head
  at 45 deg, the LOCAL recentred at 90: the new LOCAL was put at -45. The view then turned 90 deg at the recentre, not 0.
  This has been there since the host's Recentre was written; in the headset a second recentre must have looked as if it
  turned the world by the first one's turn.
- **What:** the host keeps the current LOCAL's yaw and x / z in the runtime's space, and composes the head's pose onto
  them (main.cpp; the log line gives both).
- **Proven [S]** (turn4.ps1; logs/turn-c1-host.log): four recentres in a row with the simulator's head at 90, 45, -30
  and 30 deg. The host put each new LOCAL at the head's heading (90.0, 45.0, -30.0, 30.0; "the head at yaw -45.0 ... in
  the old" for the second), and the game's head yaw against the soldier was 0 after each.
- **Not proven:** a recentre with the head away from the room's centre after an earlier recentre (the simulator's head
  stayed at x 0, z 0; the position is composed the same way as the yaw).

### D123. Left-hand mode keeps the stick's heading: the real turn waits for the mirror -- Decided 2026-12-07
- **Found** running D121 in left-hand mode before releasing it (work/research/tests/turn5.ps1: the gun hand switched to
  the left in the menu, then turn3's glances; logs/turn-lh1-*, lh2-*):
  - With the gun in the left hand the parts are solved in a mirror world, reflected across the soldier's centre plane
    through the head (round 25, `Weapon.LeftHandMirror`), from the view before; they are drawn through the mirror of
    the view they are drawn in. With D121 that plane turns with the head. A turn of the soldier between the two views
    turns the drawn hands and arms about the head by twice the turn.
  - Measured (lh2, as drawn): a 40 deg glance in 0.3 s (the simulator's head steps 3 deg every other frame). The wrists
    were 2.3 cm off on every frame after a step and back on the next (a flicker), up to 4.9 cm; the elbows travelled up
    to 6.6 cm (0.3 with the switch off). The hand stayed within 0.5 cm of its controller in the mirror world's own terms
    ("hand in ctrl"): the solve is right, the mirror it is drawn through is the next view's.
  - A stick turn in left-hand mode does not double (first written here as "read, not measured: it should"; measured
    for D124, it doesn't): the stick's turn is in the body's move the parts are carried by, and the mirror carried by
    that move is the next view's.
- **What:** in left-hand mode (`Weapon.LeftHandMirror=1` and the host's gun hand the left: `gunFlags` bit 2 -- the mode,
  not what is drawn in a frame, so a dropout of the gun hand's tracking doesn't end the hold) the soldier's heading does
  not follow the head: "turn: held -- the gun in the left hand (Weapon.LeftHandMirror: D123)". Left-handed players keep 0.8.19's
  behaviour: the stick turns the soldier, D20 / D93 / D117 cover the walk, the torso and the use prompts. Changing hands
  ends the hold as any other (the soldier is turned to the head in one step, the view stays). `Weapon.LeftHandMirror=0`
  (the right arm reaching across) has no mirror and follows the head.
- **Proven [S]** (logs/turn-lh3-*): in left-hand mode the hold is logged and the glances give the switch-off numbers
  (wrists 0.4 cm from their start, largest step 0.14 cm; elbows 0.4 cm) at 10 and 40 deg.
- **The trace:** "armik: drawn" logged the elbows and wrists as solved, which in left-hand mode is the mirror world. It
  now puts them back through the mirror (as drawn): lh1's numbers (31.8 cm) are the mirror world's, lh2's are the drawn
  ones. "gun in hand" and "hand in ctrl" are within the mirror world and unchanged.
- **Superseded by D124** (2026-12-07, released in 0.8.21): the hold is no longer the default; it stays behind
  `[Weapon] LeftHandMirrorBaked=0` (0.8.20's way). 0.8.20 is the only release where it is always on.

### D124. Left-hand mode: each baked part is drawn through the mirror it was baked for -- Decided 2026-12-07
- **The player, 2026-12-07:** "Fix it for left handed." (D123's hold, shipped in 0.8.20.)
- **Found:**
  - A baked part (the arms, the gun, the off hand's carriers) is solved in the mirror world of the view before, M, and
    carried by the body's move since, W. The proxy drew it through the mirror of the view it is drawn in (the render
    thread reads the view's state). For a walk or a stick turn that mirror is M carried by W, and drawn = P x M x W x
    (inv(W) x M x W) = P x W: exact. Anything else that moves the plane between the two views is doubled in the drawn
    part: the soldier's turn after the head (D121 keeps it out of W: the view doesn't move), and the head's own move
    across the plane.
  - Measured with the mirror the render thread really used (below): the old way, a 40 deg glance flickers the wrists
    2.7 cm on every frame after a 3 deg step; a turn while the head moves 30 cm, 2.9 cm.
- **What:** `[Weapon] LeftHandMirrorBaked` (shipped **1**). The bake records the mirror each part is to be drawn
  through: M carried by the carry the part got (inv(carry) x M x carry), or M itself for a part put in the real world
  through M (the rack eject's round, the pouch's magazine). The proxy's baked branch uses the record (and its sign for
  the culling), not the view's mirror. Nothing else changes: the carry, the IK, the move noted for the flash and brass,
  the reload's port. With that, the soldier follows the head in left-hand mode too.
  - **Which record a draw takes.** The render thread draws a view's frame while the game thread bakes the next, so the
    records are latched at the player view (`armsik::NoteView`), and the latch before is kept. The proxy takes the
    record that was baked with the proxy's own LocalToWorld (the proxy's transform and its bones are the render
    thread's, from the same update), else the latest. The first version only latched: right with frame pacing, where
    each Draw waits for the last one's Present; wrong for about half the draws uncapped (below).
  - **`LeftHandMirrorBaked=0`** is 0.8.20: the view's own mirror, and D123's hold (by the mode: `Weapon.LeftHandMirror`
    and the host's gun hand, `gunFlags` bit 2).
- **The trace:** "armik: drawn" in left-hand mode is now of the frame the render thread last drew: the proxy notes which
  solve of the arms it drew and the mirror it used, and the trace puts that solve's elbows and wrists through that
  mirror, against the eye of the view that frame was drawn for. (D123's first version un-mirrored with the state at the
  Draw's end: an assumption about what was drawn, not a measurement.) Right-handed, the trace is as it was.
- **Proven [S]** (work/research/tests/turn6.ps1, background mode, god mode; the gun hand switched to the left in the
  menu; `mohavr turn mirror bare` = the view's own mirror as before, `comp` = the recorded one; logs/turn-lm3-*, and
  the same script right-handed, logs/turn-rm1-*). The wrists' largest step in a frame / the elbows' farthest travel, cm:

  | | left, as before (bare) | left, D124 | right-handed |
  |---|---|---|---|
  | a 40 deg glance, 0.3 s each way | 2.7 / 3.7 | 0.14 / 0.7 | 0.14 / 0.8 |
  | the same, the torso not told | - | 0.14 / 11.2 | 0.10 / 13.2 |
  | the same, the turn off | - | 0.10 / 0.3 | 0.10 / 0.5 |
  | a 60 deg turn while the head moves 30 cm | 2.9 | 0.71 | 0.71 |
  | a walk after a 60 deg real turn | 0.14-0.24 | 0.7-0.8 (below) | 0.4 |
  | a stick turn (the hands held in the room: the turn's own) | 1.0-1.6 | 1.1-1.7 | 0.9-1.1 |

  - The torso's sign in the mirror is right: told, the elbows stay (0.7 cm); not told, they swing 11.2 cm as right-handed.
  - A stick turn measures the same both ways over three runs (lm1-lm3): it never doubled (D123's note corrected).
  - The walk's 0.7-0.8 cm is one frame, after the walk has stopped (lm2 and lm3): the head's z steps 0.6-0.8 cm in a frame and the off
    hand's wrist goes up by as much and back. The same blip was seen right-handed in D121 (turn-r1-on40: 0.7 cm, "not
    explained"); it is not the mirror's. During the walk itself both ways hold within 0.1 cm.
  - The default build (logs/turn-lm4-*, turn5.ps1, no test switches): in left-hand mode "turn: the soldier's heading
    follows the head", glances of 10 and 40 deg: wrists 0.4 cm from their start, steps 0.14 cm, elbows 0.8 cm.
  - logs/shots/turn-lm3-host.png: the arms and the rifle in the left hand, looked down at, drawn the right way out.
  - Right-handed, nothing changed: turn-rm1's glances give 0.8 cm and 13.2 cm for the elbows, turn-r1's 0.7 and 13.2.
  - Frame pacing off (`Bridge.Pace=0`, the game at about 250 fps; logs/turn-lp1-*, lp2-*): 16 to 76 of about 2,500
    views in 10 s began before the render thread had drawn the frame before. Of the parts' draws, about half took the
    latch's record and half the one before's, by their LocalToWorld; none was without a match (lp2: 5157 / 4907 / 0).
    Paced (lm5, lm6): 0 of 898 views, every draw its own record. The trace cannot show this (it reads the record a draw
    took); the counts are the proof.
  - The final build's whole table again (logs/turn-lm5-*): the glance 3.4 the old way, 0.10-0.17 with the record; the
    turn with the head's move 2.9 against 0.71; the torso not told 11.5.
  - `LeftHandMirrorBaked=0` (logs/turn-lk1-*): "turn: held -- the gun in the left hand (Weapon.LeftHandMirrorBaked=0:
    D123)", the glances as with the turn off.
  - **The dropped magazine** (found on a read for things kept in the mirror world across frames, before the release;
    logs/fall-fl1-*, fs2-*, fr1-*). The manual reload's dropped magazine (and the spent case) falls and rests for 2 s in
    the coordinates of the bake it was dropped in: in left-hand mode, the mirror world of that frame. With the plane
    now turning with the head, it swung round the head by twice the turn: at rest on the floor, a 60 degree glance drew
    it up to 91 cm away and back (`mohavr falltrace mirrorworld 1`: the fall as it was). Now the fall keeps the mirror
    it was dropped in (inv(carry) x M x carry, the gun's record) and each bake brings it through the real world into its
    own mirror world (f x mir0 x mirNow); the wall trace uses the fall's own mirror.
    - **As drawn** (the host's frames, logs/shots/fall-fc2-*; `fall3.ps1`): the Garand's clip dropped at yaw 0 and
      looked at from 40 degrees round, 25 cm to the side, looking down (X); dropped with the head already there (Y,
      the reference: its mirror is the bake's own); X the old way (Z). All three drops start at the same spot in the
      world (1813.6 6169.5). The clip is at 606.3, 324.9 px in X and 605.0, 325.7 in Y (1.5 px: about half a
      centimetre on the floor), and at 492.3, 415.8 in Z (144 px away). The crops side by side:
      logs/shots/fall-fc2-XYZ-crop.png.
    - **The log's trace** ("the fall at .. s: drawn at"; fl1): the old way, at rest, a 60 degree glance takes it up to
      90.9 cm away and back; dropped in the middle of a 90 degree turn it rests 57 cm from where it fell at the turn's
      end and 88 cm with the head back. With the fix the trace gives one spot (0.0), which it must: it puts the bake's
      frame back through the bake's mirror, so for the fix it is the algebra, not a measurement -- the captures are.
      A mid-turn drop does start at the gun's real spot (1813.6 6169.5 against 1813.6 6169.4 at yaw 0).
    - Right-handed (fr1): the code path is not taken, the magazine rests at one spot through the turn.
      `LeftHandMirrorBaked=0` leaves the fall as in 0.8.20 too (by the code's gate; not run).
    - fl2 (the final build) lost the device twice at the start of its old-way phase ("Present FAILED 0x88760868", each
      followed by a Reset that succeeded), as many earlier logs have; not explained, not seen in the four runs around
      it or in the release cycle. fc1's first step to the pose slid the room 27 cm in the world (a soldier stands
      beside the player there), which is why fc2 does two rounds of the poses first. (Before D124 the same swing came with a stick turn or a sideways move of the head in
    left-hand mode, by this reading; not measured.)
  - **The drop never has the hand's speed** (found by that test; both hands; not fixed here): the fall takes its speed
    from the magazine's last two samples, and at every drop traced they were 0 ms and 0.0 units apart (16 drops in the
    middle of a turn the old way, where the mirror world's position moved about a unit a frame) -- the bake runs more
    than once a tick, so the two samples are the same. Only the eject's push is ever in v0. The samples' conversion
    between mirror worlds (for a head turning between them) is in place by the same algebra, and not exercised.
  - The one-frame blip of the off hand (0.6-0.8 cm, up and back; D121's "not explained"): it comes with a step of the
    eye's height in that frame (0.5-1.0 cm) -- the walk's stop in lm2 / lm3, a hit in lm6 (no god mode there: "the
    game's screen tint runs") -- and the free hand follows a frame late. Right-handed too; not the mirror's, not fixed
    here.
- **Not proven:**
  - The headset [H].
  - The off hand's carriers (a grenade, the pistol, the knife, the pouch's magazine, an ejected round) get the same
    record, by the same algebra; none was held during a turn here.
  - The spent case's fall (a bolt action's) shares the magazine's code; only the magazine's was run.
  - In left-hand mode: a snap turn, a physical crouch, `Weapon.CatchUp=0`, a manned gun, the parachute.
  - Uncapped, standing still with the head moving sideways (room-scale off): the body's LocalToWorld is the same in
    both latches, so a late draw takes the latest record and is off by twice that frame's move of the head across the
    plane. Before D124 every draw was, paced or not.
  - In lm1 (bare, the old way) the off arm alone was 46 cm off for one frame of a glance; not seen again in lm2 or lm3,
    nor with the record. Not explained.
  - The flash and the brass in left-hand mode are placed with the view's mirror at the shot, as before: a shot during a
    fast turn can put the flash a frame's turn off the muzzle (the same as before D124; not measured).
- **Test notes:** `turn6.ps1 [-RightHand]`; `mohavr turn mirror bare|comp|ini` (bare follows the head with the view's own
  mirror: what the record fixes). `fall1.ps1 [-RightHand]` (the dropped magazine at rest through a glance, and dropped
  in a turn; `Debug.ReloadTrace=1` logs where the fall is drawn in the world ten times a second, `Debug.ReloadSlowMo=4`
  stretches it to 8 s), `fall2.ps1 -Drops N` (the speed at the drop), `fall3.ps1` (the captures; the simulator's two
  eyes are at the head's centre, so the eyes' images differ by their projections only). In left-hand mode the log counts, every 10 s, the views that began before the render
  thread drew the frame before and which record the draws took. A test that stands in a live level for more than a
  minute needs `EnableCheats` / `God`: lm2's soldier was shot dead before its last phase. A pawn sliding along a wall
  updates the arms several times a tick (the trace keeps 32 solves for that; with 8, lm5 lost two frames).
