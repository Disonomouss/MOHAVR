# MOHAVR — VR mod for Medal of Honor: Airborne

Native 6DoF VR mod (OpenXR) for Medal of Honor: Airborne (Steam app 24840, or the EA app's copy of the same build, D58):
a 2007 Unreal Engine 3 game, 32-bit, Direct3D 9.

## Working unattended
If the player is away (overnight goal): work through `UNATTENDED-REPORT.md` §6 (done) / §7 (current) in order, under the rules in
§5 (switches off by default where comfort is involved, commit per item, 2 h research time box → BLOCKED,
deploy the morning headset config at the end). Don't wait for answers; write [H] questions into
HEADSET-TESTS.md. A session running `/goal` works through `GOAL.md` (its checklist and rules) instead.

## Read first
- `LESSONS-FOR-NEXT-VR-MOD.md`: lessons from GunVR, the previous project (2005 D3D9 game). Its
  methods and D3D9 → OpenXR plumbing carry over; its engine facts do not. Verify each claim
  against MOHA before relying on it.
- `STATUS.md`: where things stand. Start every session here.
- `PLAN.md`: the checklist an unattended session works through.
- `ENGINE-NOTES.md`: measured MOHA facts, with addresses and evidence.
- `tools/SETUP.md`: the RE/VR toolchain and how to use each tool.

## Standing rules
1. **Never modify game files.** Patch in memory only. The mod ships only its own DLL(s) and ini.
   `work/` holds derived copies (unwrapped exe, decompressed packages) for analysis; nothing in
   it is shipped or copied into the game folder. **The one exception (D57, the player's choice):** the installers' optional
   4 GB step sets the large-address-aware flag in `MOHA.exe`'s header (one bit), keeps the original, and clears it again on
   uninstall. Tests that set it (`tools/laa.py`) restore the original exe afterwards.
2. **The mod must run against the original, wrapped `MOHA.exe`**: Steam's (SteamStub) or the EA app's (OOA, D58).
   `work/MOHA.exe.unpacked.exe` is for analysis and debugging only.
3. **All engine addresses live in one header**, each with a comment saying what it is and how
   it was verified. Addresses are valid for the build pinned in `ENGINE-NOTES.md` §1 only.
4. **Verify the prologue bytes of every hook** before installing it. If they differ, stand down
   and log it; never patch blindly.
5. **Match the game's bitness:** everything that loads into MOHA is x86. The OpenXR runtime for
   tests is `tools/OpenXR-Simulator-x86`.
6. **The player's settings are theirs.** User overrides live in a separate ini that sits on top
   of the shipped defaults. Back it up before every test and restore it afterwards. Never delete
   or edit it for a test.
7. **Every new behaviour gets an ini switch.** It is on by default only once the simulator has
   proven it.
8. **Mark each item [S] (the simulator can prove it) or [H] (only the headset can judge it).**
   The player's verdict in the headset is the acceptance test.
9. **Time-box research items** (about two hours). When the box runs out, write up what's known
   and mark the item blocked, with the reason, rather than looping.
10. **Update STATUS, ENGINE-NOTES and DECISIONS after every milestone**, in the same commit as
    the code.
11. **Keep copies of every log before relaunching the game.** The game overwrites its log.

## Build and deploy
- `tools/build.ps1` builds both binaries: `build/x86/dinput8.dll` (the game-side mod, x86,
  checked for plain-name exports) and `build/x64/MOHAVR-host.exe` (the OpenXR host, x64, D10).
  vcpkg runs in manifest mode (`vcpkg.json`) with static triplets. `-Arch x86|x64` builds one.
- The game-to-host contract is `src/common/shared_frame.hpp`, compiled into both. Keep its
  layout fixed-size (the static_asserts guard x86/x64 equality).
- The OpenXR runtime for tests is selected by `OpenXR.RuntimeJson` in the ini. With
  `Bridge.Host=1` it must be the **x64** simulator json (the host is 64-bit).
- `tools/deploy.ps1 deploy [-Set 'Section.Key=Value']`, `undeploy` and `status`. The mod lives in
  the game's `Binaries` as `dinput8.dll` plus `MOHAVR.ini`. Undeploy keeps its logs and verifies
  the folder is back to its baseline. **Undeploy when a test session ends.**
- Engine addresses live only in `src/mohavr/addresses.hpp`; every patch goes through
  `src/mohavr/patch.cpp` (verify, then write).

## In-headset menu (host)
- `src/host/menu.cpp`: Dear ImGui into its own quad layer. Left Touch menu button toggles; the left
  stick navigates and adjusts; the trigger or A selects. The main page is in six tabs (D81: General / Comfort / Weapons /
  Reload / Hands / HUD; up past the first item reaches the tab row, where left / right switch); Reload has the Reload grip
  page (per gun `[ReloadGrip]`, published as shared block v16) and the Reload spots page (per gun `[ReloadSpot]`,
  host-only). The menu opens on Recentre; World Scale (General) is live to the game via shared block v4 (`unitsPerMeter`). The Gun fit page (v8) adjusts the gun in hand per weapon
  (`[GunFit]` in the player's ini, keyed by the weapon's class name, e.g. `Attachment_Stg44`). The Holsters page moves
  and sizes the holster spots and the manual reload's magazine pouch (`[Holsters] <Name>Spot`, `MagPouchSpot` in the
  player's ini), the rings (`[Hands] Rings`), the hand point (the white dot: `[Hands] HandPoint`) and the foregrip / reload
  ring sizes. "Manual reload" toggles D21's reload (`[Weapon] ManualReload`).
- **The player's settings** live in `%LOCALAPPDATA%\MOHAVR\MOHAVR.user.ini`, beside the free hand's hold the mod
  keeps (`MOHAVR.freehand.bin`, D25). `tools/userdata.ps1` backs both up and restores them with the MOHA user folder
  (a test that creates one has it removed).
- Test without controllers: `python tools/menu_cmd.py toggle|up|down|left|right|select|back|goto=<key>`
  (one command per call, about 0.3 s apart). `goto=<key>` (D81) selects an item by its key (menu.cpp `kItemKeys`, listed
  in menu_cmd.py), or `goto=<tab>` a tab's row: use it rather than counting steps (the scripts in work/research/tests
  from before D81 count steps through the old layout).
- Manual reload tests: `pad_cmd.py --seq "hand=l,@mag|@pouch|@bolt[,dx,dy,dz,yaw,pitch,roll]"` puts the off hand at a
  reload spot (a hand line applies at once; raw grip states queue), `reload=eject|take|insert|rack|drop` sends an event. `hand=l,@magin,dx,dy,dz,align` also turns the hand so the held
  magazine sits exactly as seated (any grip). The writers wait until the host has taken the previous command.
  Bolt actions: `@boltup`, `@boltback` (and `@bolt` = the knob closed), `reload=boltup|boltback|boltfwd|boltdown`; the
  game command `mohavr upgradelevel <type> <level>` (before `GiveWeapon`) gives a lower upgrade level.
  The M12's pump: `@fore` (the foregrip point; the grip there is the pump, drawn back along the gun), `reload=pumpback|pumpfwd`.
  The rack eject (D54): `reload=rackback` sends RACK BACK (a loaded closed-bolt action at full travel: the live round out).
- Physical melee tests (MELEE-DESIGN 3): a `hand=` line with `dur=S` is a keyframe the host moves the hand to over S
  seconds (a swing at a known speed); `handframe=room` keeps the test hands still in the room while `tools/sim_pose.py`
  moves the head (`handframe=head` follows it again); `hand=l,@fore,0,0,0,0,0,0,pin` keeps the hand where the spot is
  now (the host logs "pinned at"); `mohavr melee enemy [dist] [ally]` puts the nearest axis (allied) soldier in front
  (only the first placement in a run sticks), `mohavr melee enemy at butt|bayonet [depth]`, `where`, `status` (his
  Health, the melee-kill count), `hit` (the executor alone); `Debug.MeleeTrace=1` logs each armed swing.

- Two-handed aim tests (D116): `work/research/tests/twohand1.ps1 -Tag -Blend '5 12'` pins the off hand at `@fore`, holds
  the grip (`raw=1 press=lgrip dur=24`) and moves the hand by keyframes against the pinned point; the host logs "hands:
  two-handed for ... s" when the hold ends; `python tools/wrist_trace.py <armik lines>` gives the drawn wrists' largest
  step in a frame (the trace's "hand in ctrl" cannot show a two-handed turn: that frame turns with the gun).
- Use prompt tests (D117): `work/research/tests/uselook1.ps1`; `mohavr use [list]` logs each action the player is at (its
  look threshold, the game camera's dot and the head's, bDirty, bDisplayed), `mohavr use head|body|ini` switches the test,
  `mohavr use look 1 [thr]` gives the listed actions bLookAt (`look 0` takes it back: a dropped gun's has none),
  `mohavr use turn <deg>` turns the soldier as a snap turn does. `sim_pose.py --yaw Y` turns the head -Y in the world.
  A real charge (D119): `work/research/tests/charge1.ps1 [-Plant] [-Turn deg]` -- `mohavr use find` lists every action in
  the loaded levels and the AA guns, `respawn <gun>` gives a blown-up gun its charge spot again (the save's four are),
  `goto <n> [back] [turn]` stands the player at one, `plant` records the controller's yaw through a plant, `hold 0|1|ini`
  switches `[Comfort] PlantTurn` at run time; pad `--buttons a --dur 6` holds the use button. Its "soldier turned away,
  head back on the charge" setup needs `mohavr turn off` (D121: with it on, the soldier follows the head). `-After 25` waits out the
  level's cutscene that a registered plant starts ("melee: off -- a cinematic": D120).
- Real turns (D121, `[Controls] TurnWithHead`): `work/research/tests/turn1.ps1` (`turn2.ps1`: the room step's baseline;
  `turn3.ps1`: the torso on a glance and the parachute; `turn4.ps1`: recentres, D122; `turn5.ps1`: turn3's glances in
  left-hand mode, the gun hand switched in the menu; `turn6.ps1 [-RightHand]`: left-hand mode's mirror, D124; `fall1.ps1 [-RightHand]`: a dropped magazine through a turn,
  `mohavr falltrace mirrorworld 0|1`);
  `python work/research/tests/head_sweep.py --from 0 --to 90 --seconds 1.2 [--x 0 --x-to 0.3]` turns the simulator's head
  smoothly (sim_pose.py jumps); `mohavr turn trace` logs each Draw's step for 5 s, `mohavr turn on|off|ini`,
  `mohavr turn bare|comp`, `mohavr turn torso 0|1` (the bake / the torso not told: tests only), `mohavr turn mirror bare|comp|ini`
  (left-hand mode's parts through the view's own mirror, as before D124: tests only; `[Weapon] LeftHandMirrorBaked=0` is
  that with D123's hold). In left-hand mode "armik: drawn" is of
  the frame the render thread last drew (its solve, through the mirror it used, against that frame's eye). A test standing
  in a live level for over a minute needs `EnableCheats` then `God` (game commands). With pad `--seq "handframe=room"` and `mohavr arm trace`,
  `tools/wrist_trace.py` shows whether the gun and hands swing with the soldier's turn.
- Scope tests (SCOPE-DESIGN 3): the simulator reports both eyes at the head's centre, so a test puts the eyepiece before the
  head's centre (`work/research/tests/scope3.ps1 -Gun -Key -Ex -Ey -Ez -Pitch -Zoom`); the host logs "scope: looking
  through" and "the lens shown"; `Debug.ScopeView=1` renders the scope view always (from the right eye).
- Wrist HUD tests (WRISTHUD-DESIGN 5; the menu's HUD tab, the last; `goto=hudplace`): the off hand palm down across the chest
  is `hand=l,0.13,-0.40,0.30,90,0,90` with `sim_pose.py --pitch -45` (the right hand: mirrored signs); the host logs
  "wristhud: panels shown / hidden (why)"; `python work/research/wristhud/host_capture.py --out-prefix P` saves the host's
  frame, HUD texture and atlas, `check_atlas.py P host.log` checks the crops; `mohavr hud hit <yaw> | objective | status |
  letterbox on|off` (D110: the cutscenes' bars).
- Physical crouch tests (D61, D109): deploy with `Controls.PhysicalCrouch=1`, drop the head 0.5 m (`sim_pose.py --y 1.2`);
  the log's "crouch:" lines give the stance and the eye's height; `mohavr gun where` logs the drawn gun's origin against
  its frame at the controller (it must not change with the stance). Game commands are read twice a second: send them
  at least 0.75 s apart. `mohavr arm trace` logs every Draw for 3 s ("armik: drawn": the wrists and elbows against the
  eye, the pawn's z, the activity, the compensation): with the test hands following the head, nothing should move.
  `Debug.TwoHanded=1` solves the arms as with the off hand on the foregrip (the test hand can't hold it and press the
  stick; trace two-handed as well as free: D113). The first six stance changes of any session are recorded the same way.
  `python tools/stance_trace.py MOHAVR.log` reads those lines: the gun in the gun hand's frame and the hand in its
  controller's, per run of frames (both must stay constant; D114). `python tools/find_native.py <native table name>` finds a script native's exec in the exe.

## Test harness
- `tools/harness.ps1 cycle`: a cold start to proven gameplay and back, about 30 s, unattended.
  Other actions: `launch`, `to-gameplay`, `ingame`, `wait <check>`, `state`, `key <keys>`,
  `shot`, `mem`, `quit`, `restore`.
- It **always** backs up the player's `Config\` and `Saved\` before launching and restores them
  after quitting (D8). If a run dies, run `tools/harness.ps1 restore` before anything else; the
  next `launch` refuses to start until then.
- **The screen checks only work at 1920×1080**, because MOHA's UI is fixed-pixel. The shipped ini renders at
  2880×1620 (`Render.ResX/ResY`), so for harness runs deploy with `-Set 'Render.ResX=0','Render.ResY=0'` (plus
  the simulator's `OpenXR.RuntimeJson`; `deploy.ps1` then adds `Render.UserPreset=0`, so the player's menu preset, D73,
  doesn't override it). **On the EA app's copy** (this PC's, D58) the EA app drops the harness's
  arguments: deploy with `-Set 'Render.ResX=1920','Render.ResY=1080'` instead. The harness clicks through the game's
  launcher (`moha_setup.exe`) itself.
- **Background mode (D118; the player asked for tests that don't take the PC's focus: use it by default).** Add
  `'Debug.Background=1'` to the deploy's `-Set` list and every harness action runs behind the player's windows: the game
  is never activated and cannot move, clip or capture the mouse; `key enter|esc|up|down|left|right|back` plays the
  virtual pad (A, Start, the D-pad, B); screens come from the mod's capture; gameplay is proven by the mod's log.
  `python tools/focus.py watch --out LOG --stop FILE` beside a run proves it (exit 1 if the game's processes held the
  foreground or the cursor was clipped); the test scripts take `-Background`. **Not** for tests of focus, the cursor or
  the pause, for full screen, or for the release check (it fakes the focus): those run in the foreground, and say so to
  the player before launching. Send a launch only after the edit it depends on has succeeded, never in the same step.
  The game then has no taskbar button and sits under every window: if a run dies, `tools\harness.ps1 quit`, then
  `restore`.
- The engine writes no log, so screen state comes from `tools/screen_match.py` checks in
  `tools/harness-ref/` (D9). Add a new screen with
  `python tools/screen_match.py --add NAME shot.png X0 Y0 X1 Y1`, using a static UI area.

## Environment notes
- MCP bridges: `ghidra`, `cheatengine`, `x64dbg` (x32dbg for MOHA), `openxr-simulator`. All
  four need their app running.
- Ghidra without the GUI: `tools/start-ghidra-headless.ps1` serves `ghidra-projects/MOHAVR.gpr`
  (`/MOHA.exe`) on :8089 for the `ghidra` MCP server. Call `save_program` to persist edits.
- Windows PowerShell 5.1 drops empty-string arguments to native commands (pass `'""'`), and
  `Set-Content` defaults to ANSI. Write files with the file tools or `[IO.File]`.
- `Select-String` is case-insensitive by default. Use `-CaseSensitive` when grepping logs.
- Keep game launches short and separate. An interrupted launch can hang the session.
- Run `tools\deploy.ps1` with `&` in the PowerShell tool, not through `powershell -File`: `-File` joins a
  `-Set` list into one string, so only the first override applies (the rest are silently lost).
- `tools/sim_shot.py` gets only the projection layer from the host's D3D11 session. To see the host's quads
  (menu, reticle), capture the simulator window: `tools/sim_window_shot.ps1 -Out x.png`.
