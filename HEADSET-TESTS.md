# Headset test rounds

After each batch of **[H]** work, add a round here, newest first. Keep the questions short and
answerable with yes or no.

After every session, ask the player for their MOHAVR log; bugs often show up there that the
simulator never shows.

## Round 2: prepared 2026-09-25, M3 (head tracking, mono)
**Changed:** your head now moves the camera. Looking around, up and down, and tilting all move
the view; leaning moves it too. The picture fills your view instead of floating on a screen. It's
still mono (the same image in both eyes), so it won't look 3D yet; that's M4. Mouse turning still
turns your body. The rifle stays where your body aims, so it slides away when you look aside, and
the HUD stays glued to your view. Both are expected for now.

**How to try it:** Claude deploys (`Bridge.D3D9On12=1`, `Bridge.Host=1`, `Camera.HeadTracking=1`,
RuntimeJson empty). Launch from Steam (the desktop window stays white), then Campaign → Continue.
Look around slowly during and after the parachute landing, then quickly. Turn with the mouse too.
Quit, and tell Claude.

**Questions:**
1. When you turn your head, does the world stay still, rather than swimming or lagging behind? (yes/no)
2. Does the world look the right size: not giant, not tiny? (yes/no)
3. Is the horizon level when your head is level? (yes/no)
4. Any discomfort or eye strain in the first minute? (yes/no; mono is expected to feel flat)
5. Does leaning your head move the view naturally, not too much or too little? (yes/no)

**Attempt 1 (~19:05): VOID.** Not deployed; Claude asked instead of deploying (process fixed:
Claude deploys immediately).

**Attempt 2 (~19:10):** deployed. Answers: 1 **world stays still** · 2 **world looks larger than it
should** · 3 horizon fine · 4 **some tearing when moving the head, making things look hazy** ·
5 not tested: after alt-tabbing out to read the questions, the player couldn't get back in or click
anything, and Claude had to kill the game.
Logs (`logs/modlogs/20260925-191356-*`): alt-tab → `Present` = `D3DERR_DEVICELOST`, and the game hung in
its Reset loop.
**Findings and fixes (v0.4.1):**
- **Hang:** D3D9 refuses `Reset` while any D3DPOOL_DEFAULT resource exists, including the
  bridge's copy render target. Fixed with an `IDirect3DDevice9::Reset` hook that releases it first
  and recreates it after. Verified in fullscreen with a scripted alt-tab: Reset → S_OK, frames flow again.
- **Larger world:** `UnitsPerMeter` was 50 (the "UE3 = 2 cm" assumption). MOHA's soldier is 192 units
  tall (CollisionHeight 96), so about 100 units per metre. Head translation was half what it should
  be. The default is now 100.
- **Haze/tearing on head motion:** the game's motion blur (on in the player's settings) blurs by
  camera motion, which head motion now is. It's now forced off in memory while head tracking, along
  with depth of field (FSystemSettings, ENGINE-NOTES §5i). The remaining suspect is resolution:
  the mono union FOV spreads 1440 px over the whole eye.

**Attempt 3 (~19:25):** deployed with the fixes.
**Answers:** 1 world stays still · 2 **world too big: "I am now double the height of other soldiers"**,
player's call: back to 50, revisit with stereo · 3 horizon level · 4 **haze gone** · 5 leaning feels good.
**Log** (`logs/modlogs/20260925-193943-*`): the head-position origin was captured from Virtual Desktop's
**placeholder pose** (identity orientation, y = −1.187 m) before tracking started. The real head
then sat ~1.19 m above the origin, lifting the camera ~119 units. That, more than the scale,
explains "double height". Fixed in v0.4.2: the origin is taken only from a pose with position
TRACKED (host flag), with an auto-recentre if the head is >1 m from the origin. `UnitsPerMeter`
is back to 50 as the player asked.

**Verdict: M3 [H] PASSED** (world-lock, horizon, haze, leaning). Scale is deferred to M4 by the player.

---

## Round 3: prepared 2026-09-25, M4 (stereo)
**Changed:** real 3D. Each eye now gets its own view, rendered by the game's own split-screen system
with that eye's position and field of view. The HUD appears in each eye. Scale is back at 50 as
you asked, and the head-height bug is fixed (the origin now comes from real tracking only).
Menus: the background is 3D, and the menu text is drawn across both eyes, which will look wrong.
Menus move to a floating screen in M5.

**How to try it:** Claude has deployed (`Camera.Stereo=1` + head tracking + host, RuntimeJson
empty). Launch from Steam (white desktop window), then Campaign → Continue. During the parachute
and after landing, look at near objects (your rifle, rubble) and far ones (the tower). Quit and
tell Claude.

**Questions:**
1. Does it look 3D, with depth and near things clearly nearer? (yes/no)
2. Is it comfortable to look at: no double vision, no eye strain? (yes/no)
3. World size now, with stereo: too big, too small, or right? (and your height compared to other soldiers)
4. Does the world still stay still when you turn your head? (yes/no)
5. Is the HUD (compass, health, ammo) readable and comfortable, or does it hurt to look at? (describe)

**Attempt 1 (~19:55):** stereo basically works. Guns are doubled (the equipped gun is seen twice). **The right
eye flickers heavily.** World size is hard to judge with the flicker. The world stays still. The HUD is hard to read:
things at the edge of view, in only one eye, or cross-eyed.
**Findings:** the right-eye flicker came from both eyes sharing one FSceneViewState. Fixed with a second one from
the engine's AllocateViewState, measured 2.79 → 1.04 (ENGINE-NOTES §5j). The doubled gun is expected until M7
(controller weapon). The HUD is expected until M5 (HUD layer). The origin was again first taken from VD's
placeholder, which VD flags as tracked; it recentred 20 ms later, and identity-orientation poses are now ignored.

**Attempt 2 (~20:40):** deployed with the flicker fix (v0.5.1).
**Answers:** **the right eye is good now** · height is good · **world scale is too big** · the player asks for an
in-game menu to adjust it.
**Log:** the origin was set from a real pose on the first try, the right-eye view state was allocated, and an
alt-tab at ~60 s recovered (Reset → S_OK, frames flowing again).
**Verdict:** the flicker is fixed; stereo is working. Scale: the player tunes it with the new in-headset menu (round 4).

---

## Round 4: prepared 2026-09-25, in-headset menu (world scale)
**Changed:** an in-headset menu, drawn by MOHAVR-host, not the game. **Left controller menu button (≡)** opens
and closes it; **left stick** up/down chooses and left/right adjusts; **trigger** (or A) selects; B closes.
Items: **World scale** (live: higher = smaller world, 5 per step), Reset to default (50), Close. Your value
is saved to `%LOCALAPPDATA%\MOHAVR\MOHAVR.user.ini` and used next time.
(Also: stereo eye separation no longer depends on the head origin being set.)

**How to try it:** Claude has deployed (stereo + head tracking + host). Launch, Campaign → Continue, open the
menu, and raise World scale step by step until soldiers and doors look right. Close the menu, play a
minute, adjust again if needed. Quit and tell Claude the value you settled on.

**Questions:**
1. Did the menu open with the left menu button, and do the stick and trigger work? (yes/no)
2. Is the menu text readable, and is the panel at a comfortable distance and size? (describe)
3. Which world scale looks right? (number)
4. At that scale, how are your height and the gun (still doubled until M7)? (describe)

**Answers (~21:05):** the menu is good. **Height and scale look right at 100.** The gun is hard to judge.
**Log:** the host loaded the player's saved 100 and the game applied it; the menu opened and closed twice.
**Verdict: PASSED.** The shipped default is now UnitsPerMeter=100.

**Log received:** yes (`logs/modlogs/20260925-210540-*`).

---

## Round 5: prepared 2026-09-25 overnight, controllers, menus/HUD, comfort, mirror, resolution
**Changed** (everything from the overnight checklist; UNATTENDED-REPORT.md has the details):
- **Play with the Touch controllers** (a virtual Xbox pad). The mapping is MOHA's own pad layout: left stick
  moves, right stick turns, right trigger fires, left trigger aims, A reload/use, B switch weapon, X crouch,
  Y jump, grips = alt-fire / grenade, stick clicks = sprint / melee.
- **The left menu button is now shared: a TAP = the game's pause menu, HOLD it (0.6 s) = the MOHAVR menu.**
- The MOHAVR menu has new items: **Height** (seated/standing), **Turning** (smooth / snap 30° / snap 45°) and
  **Recentre** (face forward from where you are). The panel is smaller.
- **Menus are on a flat screen** in front of you instead of split across the eyes. Cinematic cameras go flat
  too (mode 2): you may see this during the parachute landing roll.
- **The HUD is one panel** about 2 m ahead, slightly low, the same in both eyes (no more cross-eyed HUD).
- **The monitor shows the game** (a mirror of the headset's view over the game window) instead of white.
- **Sharper image:** the game now renders at 2880×1620 (each eye 1440×1620, was 960×1080).
- If the VR host ever crashes, the game drops back to a normal flat game instead of freezing the view.

**How to try it:** Claude has deployed this configuration (Virtual Desktop runtime). Start Virtual Desktop,
launch MOHA from Steam, put the headset on.
1. Main menu: it should be a flat screen in front of you. Navigate it with the left stick and A (the game's
   own pad navigation), or the mouse.
2. Campaign → Continue. During the parachute descent and landing, notice whether the view goes flat for a
   moment (the landing roll) and whether that's OK.
3. Play for a few minutes with the controllers: walk, turn, shoot, reload, crouch, jump, throw a grenade.
4. Tap the left menu button: the game's pause menu (flat screen). Tap again or B to resume.
5. Hold the left menu button: the MOHAVR menu. Try **Turning** → snap 30 and snap 45 (flick the right stick),
   **Height**, and **Recentre** (turn your chair first, then Recentre).
6. Look at the HUD panel (compass bottom left, ammo bottom right).
7. Quit the game from the pause menu.

**Questions:**
1. Controllers: does everything in step 3 work? Anything mapped badly or missing? (describe)
2. Stick feel: are the deadzone and smooth-turn speed OK? (describe)
3. Tap = pause and hold = MOHAVR menu: does it work reliably? (yes/no)
4. Turning: smooth, snap 30 or snap 45: which do you prefer? (answer)
5. Height and Recentre: do they work as expected? (yes/no)
6. Menus on the flat screen: readable and comfortable, and do they switch back to 3D when you resume? (describe)
7. The landing roll going flat, and any cutscene you saw: better flat, or leave it 3D? (answer)
8. HUD panel: readable? At a good depth and size? Too low or high? (describe)
9. Is the image sharper than before, and still smooth (no stutter)? (describe)
10. Monitor: does it show the game while you play (not white)? (yes/no)
11. Anything that got worse compared with round 4? (describe)

**Answers (2026-09-26, ~17:00):**
1. Controls need remapping: jump A, reload B, crouch = flick the right stick down, sprint a toggle instead of
   hold, switch weapon Y, grenade X, interact the right grip. Other bindings can wait.
2. Deadzone and turn speed are OK for now.
3. Tap = pause / hold = menu: works.
4. **Smooth** turning is best; the snaps are good options.
5. Height and Recentre: yes.
6. Flat-screen menus work well. At the first title screen the player was way higher than the screen; it was
   in front of them when they returned to the title screen to exit.
7. Cutscenes/landing roll: **leave in 3D**; comfort can be refined later.
8. HUD panel: good.
9. Image better and smooth.
10. Monitor shows the game: yes.
11. The gun got stuck aiming up. After tabbing out (and moving the window while out) and back in: cross-eyed
    double vision.

**Log received:** yes (`logs/modlogs/20260926-170931-*`). XR steady at 90 Hz; snap turns, the Recentre
and the menu logged; 55 s of flat screen while tabbed out; no device reset or resize.

**Verdict: PASSED** (controllers, menu button, turning, Height/Recentre, menus on the screen, HUD, sharpness,
mirror). Shipped defaults now: Input.Controllers=1, Camera.CinemaScreen=1, HUD.Mode=1, Bridge.Mirror=1,
Render 2880×1620. **Follow-ups (round 6):** the new layout; the gun/double vision fixed with Aim.HeadPitch
(stray mouse input changed the game's pitch, which the view ignores but the gun follows; tab-out + window
move didn't reproduce in the simulator at 1080p or 2880×1620); the title-screen height (it came from Virtual
Desktop's untracked start-up pose).

**Deployed for this round** (`tools\deploy.ps1 deploy -Set ...`): `Input.Controllers=1`,
`Camera.CinemaScreen=2`, `HUD.Mode=1`, `Bridge.Mirror=1`, `Render.ResX=2880`, `Render.ResY=1620`
(RuntimeJson empty, so the headset runtime is used). If anything is bad, Claude can turn single features
off; each has its own switch. Not on: `Weapon.HideViewModel` (the gun stays; say if
you want it hidden) and `Comfort.SnapTurn` (choose in the menu).

---

## Round 6: prepared 2026-09-26, the new control layout, head-pitch aim, title-screen height
**Changed:**
- **Controls, as you asked:** A jump, B reload, right grip interact, Y switch weapon, X grenade, **flick the
  right stick down = crouch / stand**, **left stick click = sprint toggle** (click again, or stop moving, to
  stop). Triggers, left grip (alt fire), right stick click (melee) and the menu button are as before.
  (B and the right grip both press the game's reload/use button, so the game picks reload or interact.)
- **Aim up/down follows your head.** The game's pitch is now taken from the headset, so the gun no longer
  drifts up, and shots go up/down where you look. Left/right still follows your body.
- The flat screen at the title screen is placed at your real head height (it used Virtual Desktop's start-up
  placeholder before).
- Now the defaults (no special setup): controllers, menus on the flat screen (cutscenes stay 3D), HUD panel,
  mirror, 2880×1620.

**How to try it:** Claude has deployed. Start Virtual Desktop, launch MOHA from Steam, headset on.
1. Title screen: is it at eye level from the start?
2. Campaign → Continue. After landing: jump (A), crouch and stand (flick right stick down twice), sprint (click
   left stick while moving forward, then click again), switch weapon (Y), grenade (X, then fire), reload (B),
   open a door or pick something up (right grip).
3. Look up and down while shooting at something: does the gun point where you look, and do the shots land
   there (up/down)?
4. Tab out, move the window, tab back in (like last time): any double vision?

**Questions:**
1. Title screen at eye level at start? (yes/no)
2. Do all the new buttons do what they should? Anything to change? (describe)
3. Sprint toggle: comfortable? Does it stop when it should? (describe)
4. Does the gun stay pointing where you look, and do shots go up/down where you look? (yes/no)
5. After tab-out and back: any double vision? (yes/no)
6. Anything worse than round 5? (describe)

**Answers (2026-09-26, ~17:40):**
1. Title screen at eye level: yes.
2. New buttons: yes. **Can the A button select in menus?**
3. Sprint toggle: good.
4. The gun aims up and down (with the head).
5. **Double vision repeated** (after tab-out + moving the window).

**Log received:** yes (`logs/modlogs/20260926-174244-*`). The tab-out is 17:38:22–34, with a 1.1 s stall while
the window was dragged; no device reset.

**Found (simulator, reproduced):** the game window at 2880×1620 is bigger than the 2560×1440 desktop. Dragging it
lets Windows shrink it to fit, and UE3 then draws the viewport into the top-left of the unchanged 2880×1620
backbuffer, so each half the host sends to an eye holds parts of both eyes. **Fixed:** `Render.LockWindow`
(default 1) subclasses the game window once its client equals the backbuffer and refuses size changes (moves
are fine). Verified: a resize to 1936×1119 → refused, client stays 2880×1620, stereo intact. **A in menus:**
while a game menu is open (the cursor test) the pad uses `[ControlsMenu]` (A select, B back, X/Y as
labelled). Held buttons are ignored across the switch. Verified: title screen → A Campaign → down → A
Continue into play; pause → B → resume → A jumps (+121).

**Verdict: PASSED** except the double vision (fixed now, round 7).

**Deployed for this round:** the shipped defaults, no overrides (RuntimeJson empty = the headset runtime).

---

## Round 7: prepared 2026-09-26, double vision after moving the window; A in menus
**Changed:**
- The game window can no longer be resized (it can still be moved). Resizing it was what caused the double
  vision after tabbing out and moving it.
- In the game's menus, the face buttons work as labelled: **A selects, B goes back**. In play they're your
  layout again (A jump, B reload, ...). A button you're still holding when a menu opens or closes is ignored
  until you let go.

**How to try it:** Claude has deployed. Launch as usual.
1. Title screen: use the left stick and **A** to pick Campaign → Continue; B to go back a screen.
2. In play, tap the menu button (pause), then B to resume, then A: you should jump (not select anything).
3. Tab out, drag the game window around (try to make it smaller too), tab back in.

**Questions:**
1. A selects and B backs out in the game's menus? (yes/no)
2. After leaving the pause menu, do A/B work normally in play right away? (yes/no)
3. After tab-out and dragging the window: any double vision? (yes/no)
4. Anything else odd? (describe)

**Answers (2026-09-26, ~18:08):**
1. A selects / B backs out in menus: yes.
2. A/B normal in play right after the pause menu: yes.
3. No longer double vision after tab-out + moving the window, but **"like looking through a glass bowl"**.
4. **Bullet holes in walls only appear in the left eye.**

**Log received:** yes (`logs/modlogs/20260926-181009-*`). The only lock event was a refused resize to 160×28:
the window being **minimized**. The lock forced the full size onto a minimized window. XR stayed at 90 Hz and
game frames kept coming after the restore.

**Found and fixed (simulator):**
- **Glass bowl (likely):** the lock no longer touches a minimized window (minimize and restore pass
  through). Simulator: minimize → restore → client back to 2880×1620, stereo normal. The distortion itself
  didn't reproduce in the simulator, so this is the probable cause, not a proven one.
- **Bullet holes, left eye only:** reproduced (holes in one eye). The engine's decal screen-box test
  (`0x10A2ABB0`) projects to absolute pixels but clamps to `[0, SizeX]`, so every decal is culled in a view
  that starts at x = 1440. Experiments proved it: swapping the eye order made no difference; swapping the
  halves moved the holes to the other eye. Fix `Render.DecalFix` (default 1): for such a view, the function
  runs with the view's X at 0 and its box is shifted back. Simulator: the same hole cluster now shows in both
  eyes (ENGINE-NOTES §5r).

**Deployed for this round:** the shipped defaults, no overrides.

---

## Round 8: prepared 2026-09-26, bullet holes in both eyes; minimize/restore
**Changed:**
- Bullet holes (and other decals, like scorch marks) now show in **both** eyes.
- Minimizing the game (or tabbing away so it minimizes) no longer fights the window-size lock. That's the
  likely cause of the "glass bowl" look after tabbing back.

**How to try it:** Claude has deployed. Launch as usual.
1. Shoot a wall up close: are the holes in both eyes?
2. Tab out the way you did last time (and minimize the game if that's what happened), move the window, tab
   back in.

**Questions:**
1. Bullet holes in both eyes? (yes/no)
2. After tabbing out and back: normal, double vision, or the glass-bowl look? (describe)
3. If the glass bowl is back: is it the whole view or only part of it, does it go away if you pause/unpause,
   and how did you leave the game (Alt+Tab, Windows key, taskbar, Virtual Desktop menu)? (describe)
4. Anything else odd? (describe)

**Answers (2026-09-26, ~18:55):**
1. Bullet holes in both eyes: **yes**.
2. The glass-bowl look is back. The player left with a **double press of the Quest menu button** (Virtual
   Desktop's "back to the desktop") and took a Quest screenshot
   (`%TEMP%\VirtualDesktop.Android-20260926-185331.jpg`): a normal-looking eye image with a strip of a second
   view at its right edge.

**Log received:** yes (`logs/modlogs/20260926-185818-*`). The game kept rendering stereo views throughout
(`stereo eye 0/1`). The tab-out shows as flat-screen mode 18:52:16–30. The session never left FOCUSED except a
12 ms blip at 18:54:05. No resize or minimize.

**Not reproduced:** in the simulator, focus loss and return (window, minimize, move) leaves the composited
headset view normal. The strip at the right edge may just be Virtual Desktop's screenshot covering more than
the eye image (sampling past its edge), so it doesn't by itself show the fault. **Next:** change logging added
(game: each eye's view rect and final FOV; host: stereo/hasView and the submitted FOVs, and the runtime's own
eye FOVs) to catch what changes. Round 9 = reproduce with a screenshot before and after.

**Verdict:** bullet holes **PASSED**; glass bowl open.

**Deployed for this round:** the shipped defaults, no overrides.

---

## Round 9: prepared 2026-09-26, "glass bowl" diagnostics
**Changed:** nothing you'll notice. The mod now logs what changes in the picture it sends (field of view, eye
rectangles), so the log can show what goes wrong when you come back from the desktop.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Before leaving: take a Quest screenshot while everything looks right.
2. Leave exactly as last time (double press the Quest menu button), do what you normally do on the desktop,
   come back.
3. If the glass bowl appears: take another screenshot, then pause and unpause (menu button tap) and say whether
   that changes anything. Keep playing ~30 s, then quit.
4. Tell Claude the times roughly (or just the screenshot file names).

**Questions:**
1. Did the glass bowl appear? (yes/no)
2. Did pause/unpause change it? (yes/no)
3. What did you do on the desktop (click the game window, move it, other apps)? (describe)

**Answers (2026-09-27, ~17:45):** the player double-pressed the menu button, moved the MOHA window,
**minimized it, maximized it**, went back into play: the glass bowl appeared. Screenshots of both eyes before
and after (`Downloads/GunVR-r154/VirtualDesktop.Android-20260927-1741..1743*.jpg`): after, each eye is magnified
and the left eye shows a strip of the other view.

**Log (`logs/modlogs/20260927-174851-*`), the diagnostics caught it:** `diag: eye 0 view rect x 0 y 0 1280 x 1369
(was 0 0 1440 1620)`. The game's viewport had become the maximized window's client area (2560×1369 on the 2560×1440
desktop) inside the unchanged 2880×1620 frame. The host kept splitting at 1440, so each eye got a smaller,
stretched image plus part of the other. The FOVs and the headset runtime were unchanged.

**Why the lock let it through:** restoring from minimized into a maximized window arrives while the window still
has `WS_MINIMIZE` (let through since round 8). And a maximize can't be held at the render size anyway: asked for
2896×1659, Windows made it 2576×1408 (traced). **Fix:** no maximizing. The maximize box is removed, `SC_MAXIMIZE`
is swallowed, a window that is maximized anyway is restored at once, and only the move into the minimized size is
let through. The style change is posted to the window's own thread: done from the render thread it deadlocked
the game (seen once in the simulator, killed, user data restored). [S]: maximize command → refused; `ShowWindow`
maximize → restored; minimize → maximize → restored; the client stays 2880×1620 and the eye rects never change.

**Verdict:** glass bowl found; fix in round 10.

**Deployed for this round:** the shipped defaults, no overrides.

---

## Round 10: prepared 2026-09-27, the glass bowl (maximizing the game window)
**Changed:** the game window can't be maximized any more: no maximize button, and double-click or Win+Up does
nothing. If something maximizes it anyway (like restoring from the taskbar), it snaps straight back.
Maximizing was what shrank the picture and gave the glass bowl. Minimizing and moving the window still work.

**How to try it:** Claude has deployed. Launch as usual.
1. Do exactly what you did last time: double press the menu button, move the window, minimize it, try to maximize
   it (button, double-click on the title bar, restore from the taskbar), go back into the game.

**Questions:**
1. Any glass bowl or double vision after coming back? (yes/no)
2. Anything else odd? (describe)

**Answers (2026-09-27, ~18:30):** "Fixed".

**Log received:** yes (`logs/modlogs/20260927-183010-*`). The lock took hold at 2896×1659 (client 2880×1620), the
maximize button was removed on the window's own thread, and the eye view rects stayed 1440×1620 for the whole
session (no change logged after the first frame). No refusal was logged, so with the button gone nothing even
asked to maximize.

**Verdict:** glass bowl **PASSED**. `Render.LockWindow=1` stays the default.

**Deployed for this round:** the shipped defaults, no overrides.

---

## Round 11: prepared 2026-09-27, aiming with the right controller (M7)
**Changed:** your shots now go where your **right controller points**, not where your body faces. A small red
dot shows where they will land, on whatever the controller points at. The gun model still sits in front of your
face as before (putting it in your hand is the next step), and the game's own crosshair on the HUD still shows the
middle of your view, so go by the red dot. [S] proven in the simulator: the bullet holes land on the aim point.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Point the right controller at things near and far, and watch the red dot.
2. Shoot at walls and enemies, pointing well to the side of where you're looking too.
3. Try aiming down the sights (left trigger) once.

**Questions:**
1. Does the red dot sit on what the controller points at, and follow it smoothly? (yes/no, describe)
2. Do the shots (bullet holes, hits on enemies) land on the red dot? (yes/no)
3. Dot size and colour: fine, too big, too small, hard to see? (describe)
4. Hand aiming or head aiming (shots land where you look, no dot): which do you want to try next or keep? (hand / head / the old way)
5. The gun in front of your face while you aim elsewhere: bearable until it moves to your hand, or hide it for now? (keep / hide)

**Answers (2026-09-27, ~19:10):** 1. yes. 2. Yes. 3. Good. 4. Hand. 5. keep for now.

**Log received:** yes (`logs/modlogs/20260927-191114-*`): the hook was in, the player's shots took the hand aim, and the
XR frame held 90 Hz (11.1 ms average, 0–1 late frames in 900) with the per-frame trace.

**Verdict:** hand aiming **PASSED**. `Aim.Mode=3` (right hand) becomes the shipped default, with the reticle; the gun
stays visible until M8 puts it in the hand.

**Deployed for this round:** the shipped defaults plus `Aim.Mode=3` (right hand; the reticle is on by default).

---

## Round 12: prepared 2026-09-27, the gun in your hand (M8, first step)
**Changed:** the gun (with both arms holding it) is now drawn at your **right controller**, pointing where it
points, instead of in front of your face. It's also drawn in true 3D, so it shouldn't look doubled any more.
Only the drawing moved; the game itself still thinks the gun is in front of the camera. The arms come along as
one piece, so they may look detached from your body. [S]: the simulator shows the gun at the test hand, in both eyes.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Hold the controller as if it were the gun's grip; move it around, look at the gun from the side.
2. Shoot at a few things; check that the barrel points at the red dot.
3. Switch weapons (Y) once, and aim down the sights (left trigger) once.

**Questions:**
1. Is the gun in your hand and does it follow the controller smoothly? (yes/no)
2. Is it still doubled? (yes/no)
3. Where does it sit relative to your real hand: too far forward/back, left/right, up/down, tilted? (describe)
4. Does the barrel line up with the red dot? (yes/no, which way it's off)
5. Anything odd with other weapons or aiming down the sights? (describe)

**Answers (2026-09-27, ~19:40):** 1. Yes. 2. No. 3. feels ok. 4. "A bit low", with a screenshot of the pistol against a
wall (`OneDrive/Pictures/VirtualDesktop.Android-20260927-193819.jpg`). 5. no.

**Log received:** yes (`logs/modlogs/20260927-194043-*`). The pistol's origin sits at 37.6 / 11.3 / −12.5 in the camera
frame (the rifle's 34.2 / 11.2 / −16.7), so the fixed grip holds each weapon slightly differently.

**Reading the screenshot:** the red dot (the shots) is ~217 px below the line of the pistol's barrel on a wall about
as far away as the gun (slide ≈ 21 cm = 540 px) -> the barrel runs ~8 cm above the controller's aim ray, parallel to
it. **Fix:** the aim ray is raised to the barrel, `Aim.RayUp=8` (cm along the controller's up; with the gun in the
hand only), in the game's aim and in the host's reticle alike.

**Verdict:** gun in hand **PASSED** (not doubled, fits); the aim line follows in round 13.

**Deployed for this round:** the shipped defaults plus `Weapon.ViewModel=2` (grip 34 / 11 / −17).

---

## Round 13: prepared 2026-09-27, the aim along the gun's barrel, and the Gun fit page
**Changed:** the aim (and the red dot) now runs 8 cm higher, along the gun's barrel instead of from the controller's
tip. The gun in your hand is now the default. **New, at your request:** a **Gun fit** page in the MOHAVR menu (hold
the menu button → Gun fit). It shows the gun you're holding, and the left stick adjusts, live: gun forward/back,
right/left, up/down, gun angle, aim line up/down and right/left. Each gun keeps its own fit (saved in your settings);
"Reset this gun" goes back to the defaults. The red dot stays visible while the menu is open, so you can line it up
with the barrel. [S]: in the simulator the game named the StG 44, Colt 45 and BAR, the menu's changes reached the
aim straight away, and the saved fit came back when the gun did.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. With the pistol, look along the barrel at the red dot on a wall. If they don't line up, open Gun fit and move the
   aim line (and the gun, if its place in your hand feels off) until they do.
2. Do the same with the rifle (Y switches weapons; switch with the menu closed).

**Questions:**
1. Did the barrel line up with the red dot before you adjusted, with the pistol? (yes / low / high)
2. And the rifle? (yes / low / high / left / right)
3. Was the Gun fit page easy to use; is anything missing (a step too big or small, another adjustment)? (describe)
4. After fitting, do the shots land where the barrel points? (yes/no)

**Answers:** not played -- the player asked for the hand features first; round 14 carries these questions.

**Deployed for this round:** the shipped defaults (now `Weapon.ViewModel=2`, `Aim.RayUp=8`), no overrides.

---

## Round 14: prepared 2026-09-27 night, hand features (the player's list) + round 13
**Changed** (all [S]-proven in the simulator; the new ones are switched on for this round only):
- **Holsters:** squeeze a grip with your hand over your **right shoulder** = long gun 1, **left shoulder** = long gun 2,
  **right hip** = pistol, **left hip** = grenade. **Either hand can draw; the hand that draws holds the gun** -- the gun
  is drawn at it and its trigger fires. A short buzz tells you the hand is at a holster.
- **Foregrip:** with the gun in one hand, squeeze the other hand's grip at the gun's foregrip (about 30 cm ahead) to
  hold it with two hands -- the gun then points from your gun hand through the other. Where the foregrip sits is
  adjustable per gun in Gun fit ("Foregrip forward", "Foregrip up / down").
- **Reload gesture:** the other hand's grip squeezed at the gun's magazine (just under and ahead of the gun hand).
- **Throwing grenades:** with a grenade in hand, swing and let go of the trigger -- it flies with your hand's speed and
  direction (x1.5). A slow release (under 1 m/s) throws the game's own way.
- **Menu:** "Sticks" (move with the right stick and turn with the left) and "Gun hand" (the hand at start).
- From round 13 (not played yet): the aim along the barrel (8 cm above the controller) and the **Gun fit** page.
- Known: in your left hand the gun is still held by a right arm reaching across (the arms model is right-handed).

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Draw each weapon from its holster, with each hand. Switch hands by drawing with the other one.
2. Hold the rifle with two hands via the foregrip; aim, shoot. Try the Gun fit foregrip settings if it's off.
3. Reload with the other hand at the magazine.
4. Draw a grenade (left hip) and throw it overhand, underhand, softly.
5. Round 13: look along the pistol's and the rifle's barrel at the red dot; fix it in Gun fit if needed.
6. Try Sticks swapped for a minute.

**Questions:**
1. Holsters: do the four spots sit where you expect; do they trigger when you mean them to and not otherwise? (describe)
2. The hand that draws holds the gun: does that work in play; is the right arm reaching across OK for now? (describe)
3. Foregrip: does two-handed aiming work and feel steady; is the foregrip point in the right place? (describe)
4. Reload gesture: does it trigger reliably, and only when you mean it? (yes/no, describe)
5. Grenades: do they go where and as far as you throw them? Too weak / too strong (ThrowScale)? (describe)
6. Sticks swap and Gun hand in the menu: work as expected? (yes/no)
7. (Round 13) Before adjusting, did the pistol's barrel line up with the red dot? (yes / low / high) And the rifle's?
8. (Round 13) Was the Gun fit page easy to use; anything missing? After fitting, do shots land where the barrel points?
9. Anything else odd? (describe)

**Answers (2026-09-28):**
1. "Holsters are not quite where I want them, can you add a ring around where they are, make a menu toggle to have the
   ring be visible (always, when hand is near and never visible) and make the holster size and position be adjustable."
2. "works well, arm IK is part of next milestone right?"
3. "feels good, will fine tune after arm IK"
4. "It feels good, happens accidentally sometimes, but only because you can't tell where your offhand is."
5. "Needs further testing"  6. "Untested"
7. "Don't remember, I will adjust weapons in game later and when I tell you it's done we will use those values as
   defaults."  8. "All good"

**Log received:** yes (`logs/modlogs/20260928-155246-*`): every holster fired (RightShoulder, LeftShoulder, RightHip,
LeftHip, with both hands; the gun hand followed), foregrip taken 8-11 cm from the point (the 12 cm catch is doing the
work: the default point sits a little off), two reload gestures. No grenade release reached the throw code (not tested).
The XR frame fell to 10 Hz from 05:15 with the session still FOCUSED: the headset was off the head (Virtual Desktop idles).

**Verdict:** holsters, the drawing hand, foregrip, reload gesture **PASSED** as mechanics; holster placement needs
visible, adjustable spots (round 15); the reload gesture needs to show where the off hand's gesture spots are;
throwing and the stick swap still to test; per-gun fits later from the player's own values.

**Deployed for this round:** the shipped defaults plus `Holsters.Enabled=1`, `Hands.Foregrip=1`,
`Hands.ReloadGesture=1`, `Hands.Throw=1`.

---

## Round 15: prepared 2026-09-28, holster rings and adjustable holsters
**Changed:**
- **Rings** around the gesture spots: each holster, and the other hand's foregrip and magazine spots on the gun (so
  you can see where your off hand's gestures are). A ring lights green while your hand is inside it -- a squeeze
  there acts. A small white dot marks your off hand (the game shows nothing there).
- **Menu -> Holsters** (new page): pick a holster (right shoulder, left shoulder, right hip, left hip) and move it
  right/left, up/down, forward/back (cm from your head) and change its size. Every ring shows while the page is open.
  "Rings: never / near / always" -- near (the default) shows a ring when a hand comes within twice its size.
  Your holster places and the ring setting are saved.
- Holsters, foregrip and the reload gesture are now on by default (round 14 passed). Throwing is on for this round.
- [S]: in the simulator the foregrip ring showed amber with the off hand close and green with it inside, the dot on
  the off hand; the Holsters page showed all four rings, and moving a holster moved its ring.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Open the menu -> Holsters. Put each holster where you want it (look down to see the hips' rings), and size them.
2. Play with Rings on near; try always and never too.
3. Reload with the off hand now that you can see the magazine spot.
4. Still to test from round 14: throw grenades (left hip, swing, let go of the trigger), and Sticks swapped.

**Questions:**
1. Can you put each holster where you want it and size it? Anything missing on the page? (describe)
2. Rings: which setting do you like; are they too big, too bright, in the way? (describe)
3. Reload gesture: fewer accidents now that the magazine spot shows? (yes/no)
4. Grenades: do they go where and as far as you throw them? Too weak / too strong? (describe)
5. Sticks swapped: works as expected? (yes/no)
6. Anything else odd? (describe)

**Answers (2026-09-28):** 1. "Holsters working great" 2. "Rings are fine" 3. "Yes" (fewer accidental reloads)
4. "A little too weak" 5. "Yes" (sticks swapped)

**Log received:** yes (`logs/modlogs/20260928-162210-*`): 11 hand throws at 3-9.5 m/s (x1.5 -> ~1100-1400 units/s,
where the game's own full throw is ~1900). One release caught a pooled grenade lying still 250 units away (velocity 0)
instead of the new one, so that throw went the game's way. **Fixes:** `ThrowScale` 2.2 (a typical 8.5 m/s throw =
the game's full strength); a thrown grenade must be within 60 units of the eye and already moving (measured: 4-14
units). [S]: two test throws caught (the pooled grenade relaunched the second time), 1760 units/s forward.

**Verdict:** rings, holster adjustment, fewer accidents, stick swap **PASSED**; throwing PASSED with the strength
raised (now on by default, `Hands.ThrowScale=2.2`).

**Deployed for this round:** the shipped defaults (now holsters, foregrip and the reload gesture on) plus
`Hands.Throw=1`.

---

## Round 16: prepared 2026-09-28, arm IK
**Changed:** the arms now reach from your shoulders to the gun instead of moving with it as one piece. Your hands stay
on the gun; the shoulders sit where yours are (18 cm to each side, 22 cm below your eyes, turned with your body), each
elbow bends naturally, and if you reach further than the arm is long the shoulder follows. The body/legs under you stay
under you. (Also in this build: grenades throw at 2.2x, and a thrown grenade can no longer be mixed up with one lying
around.) [S]: in the simulator the shoulders land where they should and the arms connect without stretching.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Hold the rifle one-handed and two-handed (foregrip); move it around, high, low, across your body; look at your arms.
2. The pistol, reaching out and close to your chest.
3. Throw a grenade once or twice (stronger now).

**Questions:**
1. Do the arms look connected to you and follow naturally? (describe)
2. Shoulders in the right place (too wide / narrow / high / low / forward / back)? (describe)
3. Elbows bending the right way? Any strange stretching or twisting? (describe)
4. Any lag or wobble of the arms when you move fast? (yes/no)
5. Grenades now strong enough? (yes / too weak / too strong)
6. Anything else odd? (describe)

**Answers (2026-09-28):** 1. "Yes" 2. "Seem ok" 3. "When twisting arm, shoulder and bicep twist all the way around
when hand is only twisted 90 degress or so." 4. "Didn't notice, needs further testing." 5. "All good".
The player also asked: take the off hand off the gun unless it holds the foregrip, and have it follow its controller
when not in use (not on the foregrip; pistol / grenade).

**Log received:** yes (`logs/modlogs/20260928-172408-*`).

**Cause of 3:** the upper arm was turned from its gun-moved pose, which carries the hand's whole roll. **Fix:** the upper
arm and the forearm bone are turned from the body's pose (no twist); only the forearm roll bones take the hand's twist.

**Verdict:** arm IK **PASSED** (connected, shoulders OK; now on by default); the twist and the free hand in round 17.


**Deployed for this round:** the shipped defaults plus `Weapon.ArmIK=1`.

---

## Round 17: prepared 2026-09-28, the twist fix and the free off hand
**Changed:**
- **Twist:** turning your wrist no longer spins the bicep and shoulder -- only the forearm turns with the hand.
- **The off hand is free:** unless you're holding the foregrip, the model's other hand leaves the gun and follows your
  other controller (with a pistol or a grenade too). Take the foregrip and it goes back on the gun.
- A hand just out of reach now stretches the arm a little (up to 30%) before the shoulder follows -- a far reach had
  torn the sleeve into a flat "sail".
- Arm IK is on by default now.
- [S]: in the simulator the free hand follows the other controller with its arm reaching to it, goes back on the gun
  on the foregrip, the far foregrip pose shows one sleeve with no sail, and a rolled wrist turns the forearm only.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. With the rifle: turn your gun wrist both ways; hold and let go of the foregrip; wave the free hand around.
2. With the pistol and a grenade: the free hand.

**Questions:**
1. Wrist twist: does the upper arm stay put now? (yes/no)
2. The free hand: does it follow your controller, and does it look right (its angle, where it sits)? (describe)
3. Does it snap back onto the foregrip cleanly when you grab it? (yes/no)
4. Any stretching, sails or odd shapes? (describe)
5. Arm lag or wobble on fast moves? (yes/no)
6. Anything else odd? (describe)

**Answers (2026-09-28):** 1. "Yes" (the upper arm stays put). 2. "It follows the hand, position is off, could use menu
to adjust or just make it relative to other hands position. With long gun equipped, arm jutters when gun is moved, like
it's trying to move with it but being pulled back. With pistol equipped, wrist twists constantly and arm twists
excessivley with controller twist." 3. "Yes" 4. "Just what I mentioned already" 5. "Seems ok".
Also: "let the grenade position be rotated further than 45 degrees"; "guns lose the ability to aim where I fire them at
distance. If the crosshair isn't there, they fire from and to somewhere else"; "Remove foregrip hold from pistols and
grenades and reload from grenades."

**Causes and fixes (round 18):**
- The jitter: the arms' pose was solved with the gun's move from the previous frame but drawn with the current one --
  the free arm moved with the gun for a frame and snapped back. Now the move is baked into the arms' AND the gun's bone
  matrices at the same point of the same frame (just before the pose goes to the renderer), and the renderer draws them
  as they are.
- The free hand's place and the pistol's constant wrist twist: it followed the game's animated support hand. Now it is
  the mirror image of the gun hand's grip, on the other controller.
- The arm twisting too much: the forearm roll bones took all the wrist's roll; now 60% of it.
- Shots off at distance: MOHA's weapon spread (hip fire is wide and grows while turning -- the head always moves in VR).
  `Aim.Spread` (default 0) scales it for the player's shots.
- Gun angle up to +-180 degrees; the foregrip for long guns only; no reload gesture with grenades (the game now tells the
  host what the weapon is: a long gun, a pistol or a grenade, by its class).

**Verdict:** the twist fix PASSED; the free hand, the jitter, spread and the weapon rules in round 18.


**Deployed for this round:** the shipped defaults (now `Weapon.ArmIK=1`, `FreeOffHand=1`), no overrides.

---

## Round 18: prepared 2026-09-28, steadier arms, the free hand mirrored, no spread
**Changed:**
- **No more arm jitter:** the arms and the gun are now moved together, in the same frame.
- **The free hand** is the mirror image of your gun hand's grip, on your other controller (not the game's animated hand).
- **The forearm** turns with 60% of your wrist's roll (it was 100%: too much, especially with the pistol).
- **Shots go to the red dot, even far away:** the game's spread is off (`Aim.Spread=0`; 1 brings it back).
- **Gun angle** in Gun fit goes to +-180 degrees (grenades).
- **Foregrip:** long guns only. **Reload gesture:** not with grenades.
- [S]: in the simulator the gun is drawn in the hand with the arms baked in the same frame; the free left hand shows a
  mirrored grip behind its controller and rolls with it; shots land exactly on the aim (the spread had moved one ~1 degree).

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Rifle: move the gun fast with the free hand away and on the foregrip; watch both arms.
2. Pistol: twist the controller; look at the wrist and forearm. Try to take a foregrip (it shouldn't).
3. Shoot at something far away with each gun; check the hits against the red dot.
4. Grenade: rotate it in Gun fit past 45 degrees if you want; the reload gesture shouldn't fire.

**Questions:**
1. Any arm jitter left? (yes/no)
2. The free hand: in the right place now? (yes / describe)
3. Pistol: wrist and forearm twist OK now? (yes / describe)
4. Far shots land on the red dot? (yes/no)
5. Foregrip and reload rules OK? (yes/no)
6. Anything else odd? (describe)

**Answers:** 1 "Gone" · 2 "The hand points back at the player as if it had been bent back. It is in the right position
for guns but not the grenade." · 3 (not answered) · 4 "No, issue remains. Sometimes close shots don't work either. I
cannot tell what triggers this." · 5 "Yes" · 6 (not answered).

**Log received:** yes, `logs/modlogs/20260928-182307-MOHAVR.log` and `-MOHAVR-host.log`. 6 of 37 logged aim rays
hit at 0.0 m (the ray starting inside something).

**Verdict:** arm jitter PASSED; foregrip/reload rules PASSED; free hand with grenades and shot landing FAILED (round 19).

**Found (round 19):**
- **Shots:** the host held the shared view lock for its whole hands update (OpenXR calls included). A game read that
  met it gave up, and for that frame the shot went back to the game's own aim (straight ahead of the body), and a torn
  gun read counted as "no gun", so the aim fell back to the raw controller. Random, near or far: what the player saw.
  Also the aim trace hit volumes and could start inside geometry (the 0.0 m hits).
- **Free hand:** the long-gun grip it copies was re-taken on every frame of "a long gun" -- including the long gun's
  put-away animation during the switch, so the grenade kept a frame with the hand bent away.

---

## Round 19: prepared 2026-09-28, shots that stay on the red dot, the free hand's own menu
**Changed:**
- **Shots:** the host now holds the lock only for the copies, and the game retries a read instead of giving up; a
  read that still fails keeps the last frame's aim. The aim trace ignores volumes, and a ray starting inside
  something is traced again from 20 cm on.
- **Free hand:** its grip is taken from a long gun held still (not the switch animation), then kept for pistols and
  grenades.
- **New menu page, Free hand:** tilt, turn, roll (5 degrees a step) and forward/back (1 cm) for your free hand, saved
  as yours. Reset puts it back.
- [S]: in the simulator the grenade's free hand sits where the rifle's does; the Free hand page turns it live and
  saves `FreeHand` in your settings; 0 torn reads in ~850 frames per 5 s (the log now counts them, so your headset
  log will show how often it happened).

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Shoot at things far and near with the rifle and the pistol, moving around and along walls; check the hits against
   the red dot.
2. Switch to a grenade with your other hand in view. If it still sits wrong, open the menu -> Free hand and tilt / turn
   / roll it until it matches your real hand.
3. Pistol: twist the controller; look at the wrist and forearm.

**Questions:**
1. Do shots land on the red dot now, far and near? (yes / when not)
2. The free hand with the grenade and the pistol: right? If you used the Free hand page, what values? (yes / describe)
3. Pistol: wrist and forearm twist OK? (yes / describe)
4. Anything else odd? (describe)

**Answers:** "Bring shoulders in a bit" · 1 "no, issue persists" · 2 "I turned the off hand around 180 degrees" (saved
`FreeHand=180 0 0 0`: tilt 180) · 3 two screenshots of the off-hand arm, pistol and grenade
(`VirtualDesktop.Android-20260928-184535.jpg`, `-184618.jpg`: the upper arm big in the lower left, the forearm long).

**Log received:** yes, `logs/modlogs/20260928-185105-MOHAVR.log` and `-MOHAVR-host.log`. 0 torn reads in every
5-second line (the lock was not the cause). With the BAR, ~50 s of walking gave "hit at 0.2 m" in every line: the
ray started inside something and the re-trace from 20 cm started inside it too -- the aim then pointed from the eye
at the hand.

**Verdict:** shots FAILED again (cause found in the log, round 20); free hand fixed by the player's tilt 180.

---

## Round 20: prepared 2026-09-28, the aim ray steps out of what it starts in; shoulders in
**Changed:**
- **Shots:** when the aim ray starts inside something, it now steps along 20 cm at a time (up to 1 m) until it's
  out, instead of aiming at a point by your hand. The log names what it started inside, so if it still happens the
  next fix is exact.
- **Shoulders** 6 cm narrower (`ShoulderWidth` 36 -> 30).
- **Free hand:** your tilt 180 is now the default too (your saved setting is unchanged); Reset goes back to it.
- **Elbow** (the player, before playing this round: "In the pistol screenshot the elbow is twisted"): the forearm is
  now carried by the upper arm and bends from there (`Weapon.ElbowHinge=2`), instead of each turning on its own.
- [S]: in the simulator a ray starting inside the roof mesh during the landing steps out and hits beyond it; the
  shoulder and free-hand defaults load. Elbow, looking down at the free arm with the pistol in three poses: the old way
  folds and creases at the elbow; both on a shared hinge (1) was clean at the elbow but pinched the shoulder; carried
  (2) is smooth at both (`logs/shots/r20-elbow-*.png`).

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Walk around with the BAR and the rifle, shooting at things near and far, and along walls and past teammates.
2. Look at your arms with each weapon.

**Questions:**
1. Do shots land on the red dot now? (yes / when not)
2. Shoulders: better? Still too wide, or too narrow now? (describe)
3. The elbow: still twisted? Both arms, with each weapon. (yes / describe)
4. Anything else odd? (describe)

**Answers:** 1 "Yes, make red dot toggle for menu. Also, can we remove the in game crosshair?" · 2 "Better" · 3 "Yes,
with pistol, arm is constantly twisting and jittering."

**Log received:** yes, `logs/modlogs/20260928-201303-MOHAVR.log`. The ray started inside **Trigger** actors
(`Trigger_1`, `Var_Flk_Global_Aff_Trigger_8`): standing in one, every 20 cm step hit it again and the aim point
ended 1 m out (3610 "started inside" in one 5-s line); otherwise StaticMeshActors of the level (stepped out of).

**Verdict:** shots PASSED (the player); shoulders better; pistol arm FAILED (round 21).

---

## Round 21: prepared 2026-09-28, red dot switch, no game crosshair, a steady free arm with the pistol
**Changed:**
- **Menu: Red dot** on/off (saved as yours).
- **The game's own crosshair is hidden** (`HUD.Crosshair=0`; 1 brings it back).
- **Shots:** the aim passes through the game's trigger zones, exactly as the game's own bullets do (your log showed
  standing inside one sent the aim to a point 1 m ahead).
- **Free arm with the pistol / grenade:** it now starts from the rifle's arm pose instead of the pistol's own
  (`Weapon.FreeArmPose=1`); the elbow no longer takes its bend from a nearly straight pose (noise flipped it), and
  the forearm's twist no longer flips side to side near 180 degrees.
- [S]: red dot off/on from the menu; the crosshair's bars gone from the game's image (`logs/shots/r21-xh-zoom.png`);
  the aim passes through `Trigger_1` in the landing area; the free arm with the pistol moves 3.7x less between
  frames (0.82 vs 3.00 mean pixel change, hands held still) and sits straighter (`logs/shots/r21-arm-ab.png`).

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Menu -> Red dot: off and on again.
2. Pistol: hold it and move/twist both controllers; watch both arms. Then the grenade.
3. Shoot as usual.

**Questions:**
1. Red dot toggle works, and the game's crosshair is gone? (yes/no)
2. Pistol: any twisting or jitter left, in which arm? (yes/no, describe)
3. Shots still on the red dot? (yes/no)
4. Anything else odd? (describe)

**Answers:** 1 "Red dot toggle works." · 2 "Looks good" · 3 "Issue persists."

**Log received:** yes, `logs/modlogs/20260929-164154-MOHAVR.log`. The last minute: aim points at **0.0 m** (at the gun)
with up to 11,296 trigger pass-throughs in 1,066 frames -- two overlapping triggers: each was set back before the
next trace, so they hit in turn until the loop gave up at the gun.

**Verdict:** red dot switch PASSED; pistol arm PASSED; shots FAILED (round 22).

**Found (round 22), with Ghidra:** the player's bullets don't use the script's Trace: EALAWeapon.CalcWeaponFire calls
the native CalcWeaponFireNative (0x10F0CF10), which traces with flags **0x268BF** -- per-poly collision (0x20000),
volumes and material -- where the aim trace used the simple-collision 0x60BF without volumes. The red dot's point came
from simple collision hulls (bigger or smaller than the meshes the bullets hit), so the shot from the eye towards it
met other surfaces. The native passes triggers by keeping every one it passed switched off until it's done.

---

## Round 22: prepared 2026-09-29, the shot and the red dot on the same ray
**Changed:**
- **The red dot now uses exactly the bullets' collision** (the flags the game's own bullet trace uses).
- **Triggers:** passed the way the game's bullets pass them (all kept off until the trace is done) -- no more aim point
  stuck at the gun.
- **Shots start at the gun** and run along the red dot's ray (`Aim.ShotFromGun=1`), unless something is between your
  eyes and the gun (a hand through a wall): the same ray, start and collision as the dot.
- **Every shot is logged** (`Aim.ShotLog=1`, the first 400): where it started, what it hit, and how far from the red
  dot -- so if anything is still off, the log says exactly what and where.
- [S]: 18 shots at three gun angles (2-8 m, slabs and roof): all from the gun, **0 cm** from the red dot's point;
  the game's own shot line within 0.03 deg of the aim (no hidden spread or recoil). With the old start (from the
  eye) and the new collision: 0-2 cm.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Shoot everything: near, far, while walking, along walls, over and around cover, rifle, BAR and pistol.
2. If a shot goes wrong, just keep playing -- the log records every shot.

**Questions:**
1. Do shots land on the red dot now? (yes / when not)
2. Is the game's crosshair gone? (yes/no)
3. Anything else odd? (describe)

**Answers:** 1 "Yes, I only played a bit but was able to shoot where I wanted." · 2 "It is gone, could you also get rid
of the hit detection marker, a red cross shows on screen when you shoot an enemy." · 3 "Sprinting has an animation
that overrides the arms. Guns have a visible tracer that does not come from the gun barrel, I'd like to either hide it
or have it come from the barrel."

**Log received:** yes, `logs/modlogs/20260929-171948-MOHAVR.log`: 225 shots, all from the gun; 210 within 2 cm of the
red dot; the rest: both ray and dot hitting nothing (the weapon's range 163.8 m vs the dot's 300 m), an enemy stepping
into the line (21 m / 36 m), an ammo pickup (14 cm).

**Verdict:** shots PASSED; crosshair gone PASSED. New: the hit marker, sprint, tracers (round 23).

---

## Round 23: prepared 2026-09-29, no hit marker, no tracers, the gun stays in the hand while sprinting
**Changed:**
- **The red hit cross is hidden** (`HUD.HitMarker=0`), the same way as the crosshair.
- **Tracers are off** (`Weapon.Tracers=0`): the game starts them at the gun's barrel in its own pose (round 26: not a separate
  third-person gun as thought here; the unseen body's
  hand), not at the gun in your hand. Starting them at your gun's barrel is possible later (more work).
- **Sprinting:** the sprint animation no longer carries the gun and arms away (`Weapon.SprintLock=1`): the gun hand is
  held where it was just before, eased in and out.
- [S]: sprinting in the simulator, the gun hand stays within 2 cm of where it was in its controller's frame (without
  the lock it swung 4-38 cm); the rifle's tracers switch off (CreateTracers 1 0 -> 0 0). The hit cross only shows on a
  hit, which the simulator's start has no enemy for: [H].

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Shoot some enemies: the red cross shouldn't appear.
2. Sprint with the rifle, the BAR and the pistol; watch the gun and both arms, and when you stop.
3. Fire long bursts: no tracers.

**Questions:**
1. Hit cross gone? (yes/no)
2. Sprinting: the gun stays in your hand, arms look right, starting and stopping smooth? (yes / describe)
3. Tracers gone -- and do you want them back from the barrel later? (yes/no)
4. Anything else odd? (describe)

**Answers:** 1 "Yes" · 2 "The gun stays in hand at first but is jittering as if it is being pulled to sprint animation
position. Occasionally it enters the animation." · 3 "Gone and can stay gone."

**Log received:** yes, `logs/modlogs/20260929-175244-MOHAVR.log` and `.prev.log` (two game runs). The speed-detected
lock fired only during the parachute glide (a false positive) and **never on the ground**: the game's sprint threshold is
per weapon (GroundSpeed x MoveSpeedMultipler x 1.01: Stg44 435.5, BAR 420.7, Colt 494.9) and the lock's was ~500, so the
sprint animation mostly played with no lock; when the speed hovered near 500 the lock's 100 ms ramp-in restarted on every
flicker -- the pull toward the sprint pose.

**Verdict:** hit cross PASSED; tracers off PASSED (stay off); sprint FAILED (round 24).

---

## Round 24: prepared 2026-09-29, the arms no longer play the sprint animation
**Changed:**
- **Sprinting:** instead of fighting the game's sprint animation, the first-person arms simply don't play it: while you
  sprint they hold the gun as when standing (`Weapon.SprintArms=idle`; `walk` and `game` are the alternatives). The gun
  can't be pulled out of your hand, and the sprint's view shake goes too. Sprinting itself (speed, zoom, sound) is
  unchanged.
- The old speed-detected sprint lock is gone.
- [S]: sprinting in the simulator, the gun hand turned up to **1 deg** in its controller's frame with `idle` (84 deg with
  the game's animation); side-by-side screenshots standing vs sprinting show the gun in the same place
  (`logs/shots/r24-sprint-ab.png`). The log now records every sprint: "armik: sprint of N ms -- the gun hand moved up to
  X cm and turned up to Y deg". An adversarial review of the change (3 lenses, each finding checked by a skeptic)
  confirmed two minor issues -- the per-sprint log across a level change, and the switch being skipped with
  ViewModel=0 -- both fixed.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Sprint with the rifle, the BAR, the pistol and a grenade: straight, diagonally, with the stick half pushed.
2. Start and stop sprinting a few times; fire or reload right after a sprint.

**Questions:**
1. Does the gun stay in your hand while sprinting, with no jitter or pull? (yes / describe)
2. Do the arms look OK while sprinting, and when you start and stop? (yes / describe)
3. Anything else odd? (describe)

**Answers:** 1 "Looks good. There is some slight jitter in general movement not just sprinting, maybe a slight rubber
banding feeling." · 2 "Feels good." · 3 "Left grip is add/remove attachment button, unmap it. After 10 seconds idle, gun
goes back to double vision until you move or input. Possibly an idle animation." Then: "Currently when you unholster a
weapon with the left hand, an arm extends from the right shoulder to the left hand position and holds the gun. I'd also
like the holster system to allow dual wielding" (dual wielding: researched, then parked by the player -- ENGINE-NOTES 5af).

**Log received:** yes, `logs/modlogs/20260929-194803-MOHAVR.log` and `-MOHAVR-host.log`. 21 sprints: the gun hand turned
0-3 deg in its controller's frame (once 71 deg, at 19:40:47 -- the walk animation's, see round 25) and moved 1.3-8.4 cm
(once 20.5): the walk pose giving way to idle, plus the move's one-frame lag. Both aim poses went "none" for 5.3 s at
19:43:55: the Quest had stopped tracking the idle controllers, and without a tracked hand the gun fell back to the game's
own placement in front of the eyes (the double gun). The headset's XR loop was steady: 11.11 ms, worst 12-13 ms, 0 late;
the game ran uncapped at 122-146 fps.

**Verdict:** sprint PASSED. General movement jitter, the left grip, the double gun after idling and left-hand mode:
round 25.

**Deployed for this round:** the shipped defaults, no overrides.

---

## Round 25: prepared 2026-09-29, left-hand mode, steadier movement, controllers that sleep
**Changed:**
- **Left-hand mode:** with the gun in your left hand, the arms are drawn mirrored -- the left arm holds the gun, the
  right hand is free on its controller (`Weapon.LeftHandMirror=1`). The game's own animations (reload, bolt, pin pull)
  come out left-handed. [S]: a left-hand draw of the BAR from the right-shoulder holster -- the left arm holds it from
  the left, all solid (`logs/shots/r25-left-arms-ab.png`).
- **The left grip no longer toggles the weapon attachment** (`[Controls] LB=none`).
- **Controllers that stop tracking** (the Quest drops an idle controller after ~10 s): the hand now stays where it was,
  relative to your head, until it's tracked again (`Hands.HoldLost=1`) -- no more double gun. [S]: a hand switched to
  "lost" looks the same as a tracked one; without the hold the gun jumps to the game's placement.
- **Movement**, three changes:
  1. **Walking no longer sways the view or the gun:** the arms play their idle animation while walking, as they already do
     while sprinting (`Weapon.WalkArms=idle`). The game's camera is a bone of the first-person arms, so the walk and run
     animations swayed the whole world against your eyes -- up to 3 cm side to side and 2 cm back and forth at your step
     rate -- and the gun 3-9 cm in your hand. [S]: running, the camera now moves 0.0 / 0.0 / 0.5 cm against the body
     (forward / right / up; with the walk animation up to 4.7 / 20.4 / 1.5), and a 71-degree turn of the gun during a run
     (seen once in round 24's log) is gone. Walking speed and footsteps are unchanged.
  2. **The gun and arms keep up with you** (`Weapon.CatchUp=1`): they were placed from the previous frame's view, so while
     moving they trailed by a frame's movement -- a few cm with the gun held to the side, and it changed with every
     frame. [S]: with the gun held 40 degrees to the side while running, strafing and sprinting, the gun hand stayed within
     0.4 cm of its controller (0.5 in the left hand; 2-8 cm before).
  3. **Frame pacing, new in the menu, off to start:** "Frame pacing" makes the game draw exactly one frame per headset
     frame, right after your poses arrive, so the world steps evenly from frame to frame. Off, the game runs uncapped and
     each frame shows the world at a slightly uneven moment. [S]: it works -- one game frame per headset frame (2-18
     before), about 60% less rendering, the world shown 4 ms fresher, switchable while playing. The simulator can't judge
     whether it's smoother (its own frame loop stutters); that's your call.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. **Left hand:** draw a gun with your left hand (the holsters). Watch both arms; reload; fire. Then the pistol and a
   grenade in the left hand.
2. **Walking:** walk and run around (stick), strafe, stop and start -- with the gun in front, then held off to the side.
3. **Frame pacing:** open the menu (left menu button) -> Frame pacing -> on (left stick right), close, and do the same
   walking; then turn it off again. Your choice is kept.
4. **Idle controllers:** put the controllers down for 20 s, look around, pick them up: the gun should stay put.
5. **Left grip:** squeeze it with a gun in hand: nothing should happen.

**Questions:**
1. Left-hand mode: the left arm holds the gun, the right hand free, animations OK? (yes / describe)
2. Walking: any jitter or rubber banding left, gun in front and to the side? (describe)
3. Frame pacing on vs off while moving: smoother, the same, or worse (stutter, lag)? Which do you want as the default?
4. Controllers put down: no more double gun? (yes / describe)
5. Left grip: nothing happens now? (yes/no)
6. Anything else odd? (describe)

**Answers:** 1 "Left hand is still wrong. Arms are crossed, arm extends from right shoulder to position of left hand and
vice versa. Position is also wrong, like right hands were before my adjustments." · 2 "No jitter, looks good." · 3 "Noticed
no difference. Your recommendation as default." · 4 "Untested" · 5 "Nothing happens." · Also: "Muzzle flash is visible in
front of player instead of on gun barrel. Move to gun barrel if possible, hide otherwise." "A similar animation to sprint
happens when walking over rough terrain or falling a small distance."

**Log received:** yes, `logs/modlogs/20260929-221539-MOHAVR.log` and `-MOHAVR-host.log`. Frame pacing, on vs off in the
same session: the world shown 10.9 ms behind each XR frame with a spread (sd) of 0.4-1.0 ms paced, 14-21 ms with 1.3-3.2
ms uncapped; paced at exactly 90 Draws a second, ~8 ms to spare each, no timeouts in steady play. Walking: the camera
against the body 0.0 fwd, 0.4-0.7 cm up (walk arms idle); but windows with 14-46 cm and up to 14 deg, and per-walk gun turns
of 64-72 deg right after landings -- the jump and landing animations. Left hand drawn 6 times.

**Verdict:** jitter PASSED (walk arms, catch-up); left grip PASSED; frame pacing -> on by default (D16); left-hand mode
FAILED (crossed arms, the grip mirrored wrong -- round 26); idle controllers untested (again in round 26).

**Deployed for this round:** the shipped defaults (Frame pacing starts off; the menu turns it on).

---

## Round 26: prepared 2026-09-29, left-hand mode fixed, no jump animations, the flash and brass
**Changed:**
- **Left-hand mode, fixed:** the arms no longer cross -- each arm comes from its own shoulder -- and the gun sits in your
  left hand the way it sits in your right (your gun fits apply, mirrored; the red dot's line too). [S]: the same rifle
  drawn right- and left-handed at mirrored poses: the left-hand picture flipped matches the right-hand one
  (`logs/shots/r26-lh-fix-compare.png`); the pistol and a grenade in the left hand too.
- **Jumps and falls:** stepping off a ledge or over rough ground played the game's jump and landing animations, which
  swung the view and the gun; the arms now keep their idle pose (`Weapon.JumpArms=idle`). A jump also lifted the view up
  to 8 cm and dropped the gun as far in your hand; that lift is gone (`Camera.JumpLift=0`). [S]: a fall with a landing --
  the view 0.5 cm, the gun <= 2 deg in the hand (with the animation: 11-18 cm, 68 deg); a jump -- the view 0.5 cm, the gun
  0.3 cm (8 cm before).
- **Muzzle flash hidden, brass from your gun:** the game put both where it holds the gun itself, in front of your face.
  The brass now flies out of the gun in your hand (`Weapon.Brass=gun`). The flash could be moved to your barrel, but
  there it doesn't show (the simulator), so it's hidden (`Weapon.MuzzleFlash=hide`; `barrel` is there to try).
- **Frame pacing is on by default** (your menu setting was already on).

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Draw guns with your left hand (rifle, pistol, a grenade): arms, gun position, reload, fire.
2. Walk over rough ground, step off ledges, jump.
3. Fire long bursts with the rifle and the BAR, gun in front and to the side: no flash in front of your face, brass from
   the gun.
4. Put the controllers down for 20 s, look around, pick them up: the gun should stay put (untested in round 25).

**Questions:**
1. Left hand: arms from the right shoulders, the gun sitting right in your hand? (yes / describe)
2. Rough ground, ledges, jumps: any animation or view bump left? (describe)
3. Firing: no flash in front of your face? Brass coming from your gun? Do you miss the flash? (yes/no, describe)
4. Controllers put down: no more double gun? (yes / describe)
5. Anything else odd? (describe)

**Answers:** (the player's words) "Move the flash." -- the only reply; questions 1, 2, 4 and 5 carry over to round 27.

**Log received:** the host log only, `logs/modlogs/20260930-0006-MOHAVR-host.prev.log` (Virtual Desktop, 23:24:47-23:28:02,
3 min 15 s: the gun drawn in the left hand with the StG44, the Colt and the BAR, hands switched five times, a grenade;
paced, the world 10.9 ms behind each XR frame with a spread of 0.4-0.8 ms). The game log is lost: a simulator test
config Claude left deployed after an interrupted test (~23:41) was still in the game folder when the player launched at
23:54 and 00:06, so those two launches ran on the simulator, not the headset, and overwrote it. `tools\deploy.ps1
deploy` now keeps any MOHAVR logs it finds in the game folder (`logs/modlogs/<stamp>-predeploy-*`) before deploying.

**Deployed for this round:** the shipped defaults.

---

## Round 27: prepared 2026-09-30, the muzzle flash at your barrel
**Changed:**
- **The muzzle flash is at the barrel of the gun in your hand**, either hand (`Weapon.MuzzleFlash=barrel`, now the
  default). Round 26 said it didn't show there -- wrong: its flame lasts about one frame (the game's own too), and the
  simulator captures missed it. [S]: the world paused right after a shot, the flame at the BAR's muzzle in the right hand
  (`logs/shots/004827-frz3-def.png`) and in the left (`logs/shots/004448-frz3-l2.png`). The muzzle light (it lights the
  surroundings; it isn't the flame) still comes from where the game holds the gun.
- Otherwise as round 26: left-hand mode fixed, jumps and landings without the animation, brass from your gun, pacing on.

**How to try it:** Claude has deployed. Launch as usual, get into play.
1. Fire single shots and long bursts with the rifle, the BAR and the pistol, gun in front and out to the side, in each
   hand.
2. Draw guns with your left hand (rifle, pistol, a grenade): arms, gun position, reload, fire.
3. Walk over rough ground, step off ledges, jump.
4. Put the controllers down for 20 s, look around, pick them up.
If the game stays black at the start, quit and relaunch (a rare startup hang, seen twice in testing), and
say so.

**Questions:**
1. The flash: at the barrel of the gun in your hand, in both hands? Any flash left in front of your face? (yes/no,
   describe)
2. Brass coming from your gun? (yes/no)
3. Left hand: arms from the right shoulders, the gun sitting right in your hand? (yes / describe)
4. Rough ground, ledges, jumps: any animation or view bump left? (describe)
5. Controllers put down: no more double gun? (yes / describe)
6. Anything else odd? (describe)

**Answers:** (the player's words) 1. "Flash is good" · 2. "Brass is good right handed, but with left hand the brass comes
out of the wrong ride of the gun and flys off in the wrong direction." · 3. "Looks good" · 4. "Looks good" · 5. "Fixed"

**Log received:** yes, kept by the next deploy's pre-deploy copy: `logs/modlogs/20260930-093750-predeploy-MOHAVR.log`
and `-MOHAVR-host.log` (Virtual Desktop, 09:23:34-09:28:23: the gun drawn in the left hand three times in the last
minute; no errors). The 1.5 KB `-MOHAVR.prev.log` is Steam relaunching the exe 0.7 s earlier.

**Verdict:** the flash at the barrel, left-hand mode, jumps and falls, and idle controllers (Hands.HoldLost) **passed**;
the brass passed right-handed and **failed left-handed** (thrown the right-hand way) -- round 28.

**Deployed for this round:** the shipped defaults.

---

## Round 28: prepared 2026-09-30, the brass from your left-hand gun
**Changed:**
- **Left-hand brass:** with the gun in your left hand, the casings now fly out of the mirrored gun's side and away from
  it, the mirror image of your right hand (`Weapon.BrassMirror=1`). Before, they flew the right-hand way, across the gun.
  [S]: frozen 15 frames after a shot with the BAR in the left hand, the casing is out to the left of the gun
  (`logs/shots/095427-frz5-l-def.png`); before the fix it crossed to the right (`logs/shots/094007-frz5-l-old.png`).

**How to try it:** Claude has deployed. Launch as usual, get into play. Fire the rifle, the BAR and the pistol with the
gun in your left hand, then in your right.

**Questions:**
1. Left hand: does the brass come out of the gun's side and fly away from it, like your right hand's, mirrored? (yes /
   describe)
2. Right hand: still right? (yes / describe)
3. Do the casings look normal (solid brass, not hollow or see-through)? (yes / describe)
4. Anything else odd? (describe)

**Answers:** (the player's words) "Brass is all good on both hands." (1-3 yes)

**Verdict:** the left hand's brass (Weapon.BrassMirror) **passed**; the brass and flash are done.

**Log received:** (after `tools\deploy.ps1 undeploy`)

**Deployed for this round:** the shipped defaults.

**Gun-fit session (2026-09-30 10:22-10:24 and 10:31-10:43, Virtual Desktop):** the player tuned fits in the Gun fit
page: Thompson, M1 Garand, C96 Mauser, Gammon and stick grenades (saved 10:42:40; the StG44, BAR, Colt and Mk II frag
were done before). Then: "game crashed on pause screen" -- a crash inside D3D9On12 while the game drew a mesh as the
pause menu opened, no mod code on the stack, not reproduced in 40 simulator pause cycles (ENGINE-NOTES 5ak; logs
`logs/modlogs/20260930-104543-r29crash-*`, dump `logs/dumps/MOHA.exe.31496.dmp`). The first session's game log was
rotated away by the second launch; its host log is `-MOHAVR-host.prev.log`. Still to fit: Springfield, K98, G43, MP40,
M12 shotgun, M18 recoilless rifle, Panzerschreck (and the sniper K98 / G43 and MG42 if carried). Upgrades don't change a
gun's model, so one fit per gun covers them (ENGINE-NOTES 5ak).

**Gun-fit session 2 (11:01-11:16):** crashed again the same way as the pause menu opened (the game's message box:
"Rendering thread exception", memcpy in d3d9on12; logs `logs/modlogs/20260930-111904-crash2-*`, dump
`logs/dumps/MOHA.exe.21448.dmp`). The player: "headset direction movement is needed."

---

## Round 29: prepared 2026-09-30, movement where you look, and a crash recorder
**Changed:**
- **Movement follows your head:** push the stick forward and you walk where you're looking
  (`[Controls] MoveDirection=head`); the menu's "Move direction" switches back to the body's heading. [S]: the head
  turned 45 deg left, forward walked 45-50 deg left (`logs/modlogs/r29-move-*`).
- **Crash recorder:** if the pause-menu crash happens again, the mod saves a detailed crash file and logs where it
  happened (`Debug.CrashDump`); nothing else changes. [S]: a test crash was recorded and the game carried on.

**How to try it:** Claude has deployed. Launch as usual, carry on with the gun fits.
1. Walk while looking around: forward goes where you look?
2. Menu > Move direction: try both.
3. If it crashes again: just say so -- Claude collects the crash file.

**Questions:**
1. Movement where you look: right? Comfortable? (yes / describe)
2. Any crash? (when, what you were doing)
3. Anything else odd? (describe)

**Answers:** (the player's words)

**Log received:** (after `tools\deploy.ps1 undeploy`)

**Deployed for this round:** the shipped defaults.

---

## Round 30: prepared 2026-09-30, reloading by hand
**Changed:**
- **Manual reload** (D21/D22; `[Weapon] ManualReload=1`, the menu's "Manual reload"): the Thompson, MP40, StG44, BAR,
  G43, Colt and C96 (with its 20-round magazine) are reloaded by your hands; the game no longer reloads them itself.
  - **Drop the magazine:** B on your gun hand (Y when the gun is in your left hand), or grab the magazine with your other
    hand (grip) and pull it out about 4 cm: it comes away in your hand.
  - **A new one:** once the gun's magazine is out, reach to the pouch at the middle of your belt and squeeze the grip.
  - **Insert:** bring it to the magazine well (within about 5 cm, roughly lined up): it snaps in. Let go anywhere else and
    it's dropped (its rounds go back to your reserve -- nothing is lost).
  - **Rack:** an empty gun shows it (G43, Colt, C96 locked back; Thompson and MP40 bolt forward; StG44 and BAR charging
    handle back). Grab the handle or slide with your other hand: when it's held back, a small tug and let go; when it's
    forward, pull it all the way back and let go.
  - A closed-bolt gun (StG44, G43, Colt, C96) keeps its chambered round when you drop a magazine that still has rounds.
  - **Twin magazines** (BAR and StG44 with Dual Magazines): pull the pair out, squeeze the trigger of the hand holding it
    to flip it, insert the other half. Each half keeps its own rounds.
  - **Sounds:** each gun's own magazine-out, magazine-in and rack sounds, and a cloth sound at the pouch.
  - **Rings** (with Rings = near): the magazine's grab spot, the well while you hold one, the pouch while the gun's
    magazine is out, the handle when a rack is needed. The pouch moves like a holster on the Holsters page.
  - Other guns (Garand, K98, Springfield, shotgun, launchers) keep today's reload gesture.
  [S]: every step with every gun, both hands, the fallbacks, the sounds (ENGINE-NOTES 5am: M1-M7, twin magazines).
- **Still to judge from round 29:** movement where you look.

**How to try it:** Claude has deployed. Launch as usual.
1. Fire a gun dry: does it look empty? Drop the magazine with B, take one from your belt, insert it, rack.
2. Drop a half-full magazine by pulling it out; take a new one.
3. The BAR (and StG44 if you have it): twin magazines -- pull the pair, flip with the trigger, insert.
4. Draw with your left hand once: Y drops the magazine.
5. Walk while looking around (round 29).

**Questions:**
1. Empty guns: do they read as empty? (per gun if not)
2. B / Y to drop: right? Any accidental drops?
3. Pulling out (4 cm) and the snap-in (5 cm, 40 deg): too easy, too hard?
4. The magazine in your hand: does it sit right in your fist? (It sits at the controller's tip now; it can be moved.)
5. The pouch: place and size?
6. Racking: right per gun? (the Colt's short slide, the MP40's long pull)
7. Twin magazines: the trigger flip OK? Should a half you already used be allowed back in? (it is now)
8. Sounds: audible, right level, right sounds?
9. Holding an SMG by its magazine: do you grab the magazine by accident?
10. Movement where you look (round 29): right? Comfortable?
11. Anything else odd?

**Answers:** (the player's words, 2026-09-30)
1. Yes.
2. It is good.
3. Feels ok for now.
4. No, the white dot that represents the hand's interact point is not in the hand; can it be adjustable, as well as the
   foregrip ring size and the reload ring size? Also, is it possible to have the hand pose the game uses during the reload
   animation as the magazine grip pose for each weapon?
5. Yes.
6. Same issues as 4: can the game's slide grip pose be used? It is a much more polished feel for the hand to snap on to
   the slide or bolt or magazine.
7. Functions work, but flipping the magazine happens instantly for the BAR; is it possible for it to visually flip over?
8. As far as I could tell.
9. Yes, sometimes -- hence the suggestions in 4.
10. Forgot to pay attention again.
Also: the magazine disappears when you press the drop button; could it visibly fall?
Not every gun was tried (the player).

**Follow-up (round 31):** the hand point (the white dot) adjustable, the foregrip and reload ring sizes adjustable
(menu); the BAR's flip animated; a dropped magazine falls; the reload animations' hand poses for the grips (research
first). Movement where you look still to judge; the guns not tried in round 30 get a pass in round 31.

**Log received:** (after `tools\deploy.ps1 undeploy`)

**Deployed for this round:** the shipped defaults.

---

## Round 31: prepared 2026-09-30, the game's reload grips, the hand point, falling magazines
**Changed:**
- **The game's own reload hand** (D23): grab a seated magazine and your drawn hand snaps onto it with the grip from the
  game's reload animation; a magazine you hold sits in your fist that way; grab the handle / slide / bolt to rack and
  the hand snaps onto it. From the animations of each gun (Colt: the held magazine only -- its grip pushes the magazine
  up on an open palm, so turn your palm up to insert; C96: the held magazine and the bolt). `[ManualReload] Grips`.
- **The hand point** (the white dot) can be moved into your hand: menu > Holsters > "Hand point fwd/back, up/down,
  in/out" (in = toward the palm). Everything your hand does (holsters, foregrip, reload spots) uses it. Also there:
  "Foregrip ring" size and "Reload rings" size.
- **Twin magazines turn over** visibly when you flip them (the BAR's pair rolls over, the StG44's slides across).
- **A dropped magazine falls** (from the gun with B, or from your hand when you let go), tumbling, and disappears a
  moment after it lands. `[ManualReload] DropFall`.
[S]: all of it with the G43, MP40, BAR, StG44, Thompson, C96, Colt (ENGINE-NOTES 5am, round 31 follow-ups and grips).

**How to try it:**
1. Menu > Holsters: move the hand point until the white dot sits in your drawn hand; resize the rings if you like.
2. With each gun (the Thompson and StG44 too -- not tried in round 30): grab the magazine, pull it, take one from the
   pouch, insert it, rack.
3. The BAR's twin magazines: flip one and watch it turn.
4. Drop a magazine with B, and let go of one in your hand.
5. Walk while looking around (round 29, still to judge).

**Questions:**
1. The white dot: could you put it in your hand? Where did it end up (the three numbers)?
2. The grips on the magazine, the handle / bolt: do they snap on right, per gun?
3. The magazine in your hand: in the fist now? Lining it up at the well (the magazine is turned as the game's hand holds
   it): OK, or too fussy? (The Colt: palm up.)
4. The BAR's flip: looks right?
5. The falling magazine: right?
6. The Thompson and StG44 (not tried last round): OK?
7. Movement where you look (round 29)?
8. Anything else odd?

**Answers:** (the player's words, 2026-09-30)
1. Yes, check the values I chose. (HandPoint -6 -4 3, ForegripRadius 8, ReloadRingScale 70: the hand point is now the
   shipped default.)
2. Some.
3. Some weapons the mag grip is not right, needs to be adjustable.
4. The mag does not visibly flip; after pressing the trigger I have to turn the mag around physically to insert it.
5. Great.
6. The Thompson is a little off, and if I try to grab the drum when it is inserted it grabs the foregrip instead. The
   StG44 is good.
7. Forgot again.
8. The menu is getting cluttered: make tabs and organize it.
Also: the Colt needs to be rackable by pressing the trigger as well as by grabbing the slide. The MP40 is difficult to
reload with the foregrip: just for this gun, hold the off hand's trigger and then press the grip to grab the magazine,
not the foregrip. And: unbind the left trigger from zoom.

**Follow-up (round 32):** all of it (below).

**Log received:** (after `tools\deploy.ps1 undeploy`)

**Deployed for this round:** the shipped defaults.

---

## Round 32: prepared 2026-09-30, grips you can adjust, a tabbed menu, the BAR flip fixed
**Changed:**
- **The menu has tabs** (General / Weapons / Hands): push up past the first item to reach the tabs, left / right to
  switch. Weapons: Gun fit, Manual reload, **Reload grip**; Hands: Holsters and pouch, the hand point, the ring sizes,
  Free hand.
- **Reload grip** (Weapons tab): per gun, pick the grip (magazine grab / held magazine / handle), then move your hand on
  it (forward, up, right, cm) and turn it at the wrist (tilt, turn, roll). Hold the part to see it. Saved per gun.
- **The BAR's flip is in your hand now:** the pair turns over in your fist and you insert it the same way as before the
  flip (last round the hand turned with it, so you had to turn it back yourself).
- **Thompson:** the drum is grabbed where you hold it (its lower half, a bigger ring), so the foregrip no longer wins.
- **MP40:** hold the off hand's trigger, then squeeze the grip, to grab the magazine; the grip alone takes the foregrip.
- **Colt:** with a new magazine in the locked-back pistol, pulling the trigger releases the slide (as well as racking
  it by hand).
- **The left trigger no longer zooms** (the game's aim is unmapped: `[Controls] LT=none`).
- Your hand point (-6 -4 3) is the shipped default now.
[S]: the tabs and the grip page, the BAR flip in the hand, the Thompson drum grab, the MP40 grab (grip alone: nothing;
trigger + grip: grabbed), the Colt's trigger release (clip 0 -> 7).

**How to try it:**
1. The menu: the tabs; Weapons > Reload grip with a gun in hand -- adjust the grips that looked wrong.
2. The BAR: pull the pair, flip it, insert.
3. The Thompson: grab the drum. The MP40: trigger + grip on the magazine; grip alone on the foregrip.
4. The Colt: empty it, new magazine, pull the trigger.
5. Walk while looking around (round 29, still to judge).

**Questions:**
1. The tabs: easier?
2. Reload grip: could you fix the grips that were off (which guns, what values)?
3. The BAR's flip: right now?
4. Thompson drum, MP40 trigger grab, Colt trigger release: right?
5. Aiming with the left trigger gone: fine?
6. Movement where you look (round 29)?
7. Anything else odd?

**Answers:** (the player's words, 2026-09-30)
1. Yes.
2. No: as soon as I enter the menu, the off hand drops the magazine.
3. Not quite: it visibly flips now, but there are other issues I will bring up later.
4. The hand lines up now but I still grab the foregrip. The MP40 grip and the Colt trigger are good.
5. Yes.
6. It's good. (Movement where you look: judged, round 29 closed.)
Also: remove the old reload system, its rings are still there. I need to be able to move the rings for the new reload
system.

**Follow-up (round 33):** below.

**Log received:** (after `tools\deploy.ps1 undeploy`)

**Deployed for this round:** the shipped defaults.

---

## Round 33: prepared 2026-09-30, the grips adjustable in the menu at last, movable reload rings, the old gesture gone
**Changed:**
- **The menu keeps what your off hand holds:** open it with a magazine in your hand (or while holding the seated
  magazine or the handle) and it stays there -- so Weapons > Reload grip shows the grip as you adjust it. Nothing new
  starts while the menu is open; letting go still drops it.
- **Reload spots** (Weapons tab): per gun, move the magazine's and the handle's grab rings (forward, up, right, cm) and
  size them; both rings show while the page is open. Only where you grab moves -- the magazine still goes in at the
  well. For the Thompson: put the drum's ring where your hand goes, clear of the foregrip.
- **The old reload gesture is gone** (and its ring): guns without the manual reload (Garand, K98, Springfield,
  shotgun, launchers) reload with the game's own (B). `[Hands] ReloadGesture=0`.
[S]: a pouch magazine stayed in the hand with the menu open on Reload grip (+2 cm applied), then went in after the
menu closed; the G43's magazine ring moved 5 cm down and grabbed there (0.0 cm from its centre); no old gesture.

**How to try it:**
1. Hold a magazine, open the menu, Weapons > Reload grip: adjust the grips that looked wrong (per gun).
2. Weapons > Reload spots: move the Thompson's drum ring (and any other) to where you grab.
3. An unconverted gun (Garand, K98...): no old ring; B reloads.

**Questions:**
1. Reload grip: which guns did you adjust, and do they sit right now?
2. Reload spots: the Thompson drum vs the foregrip now?
3. Anything missing from the old gesture?
4. The BAR's other issues (from round 32)?
5. Anything else odd?

**Answers:** (the player's words, 2026-09-30)
1. Adjusted the Thompson (it is good), the Colt and the MP40.
2. Fixed it. Some guns would look better if their magazine grab pose were the same as their held magazine pose: make
   that an option.
3. No.
4. After flipping the magazine you can only grab the magazine from the other side, which twists your wrist; then when
   you throw that magazine away, the next one you can only insert upside down.

**Follow-up (round 34):** below.

**Log received:** (after `tools\deploy.ps1 undeploy`)

**Deployed for this round:** the shipped defaults.

---

## Round 34: prepared 2026-09-30, the BAR after a flip, "grab like held"
**Changed:**
- **The BAR after a flip:** the grips are taken against the pair as if its first half were in the well, so the hand
  holds whichever half is in the well the same way: no twisted wrist on the next grab, and the next magazine goes in
  the right way up. (Round 33: they followed the magazine's bone, which the flip turns over.)
- **Grab like held** (Weapons > Reload grip, per gun): the seated magazine is grabbed with the held magazine's grip
  (and its adjustments), so the hand keeps one pose from the grab through the pull-out.
[S]: the BAR grabbed in B like in A; after a flip and a drop the next magazine met the well as the first (67 deg with
the test hand unturned, both times); the G43's grab like held.

**How to try it:**
1. The BAR: flip, insert, grab again, drop, a new one in.
2. Guns whose grab looked wrong: Weapons > Reload grip > "Grab like held".

**Questions:**
1. The BAR: grab and next magazine right now?
2. Grab like held: which guns, does it look better?
3. Anything else odd?

**Answers:** (the player's words, 2026-09-30)
1. Fixed.
2. That is the reverse of what I meant. The pose after you have taken the magazine out should look like the pose when
   it is being inserted.
Also (after the answers): the off hand's wrist is twisted when the BAR is equipped.

**Log received:** `logs/modlogs/headset-r34-*` (the BAR and the G43 swapped back and forth; the free hand's grip was
taken from the BAR as soon as it was drawn).

**Follow-up (round 35):** below.

**Deployed for this round:** the shipped defaults.

---

## Round 35: prepared 2026-09-30, "hold like grab", the BAR's off hand
**Changed:**
- **Hold like grab** (Weapons > Reload grip, per gun; round 34's "Grab like held" had it the wrong way round): a
  magazine in your hand -- pulled out, or from the pouch -- is held the way the grab holds it (the grab's grip and its
  adjustments), so it looks the same coming out as going in. Your round-34 G43 setting carries over as this. The Colt
  and the C96 have no grab grip in their animations; they keep the held grip.
- **The off hand with the BAR:** the free off hand (and the hand holding a magazine) took its hold from whichever long
  gun you had last held still: the BAR's is 17 degrees off the rifles' and open-handed, the Thompson's and MP40's a
  fist. Now it comes from the rifles only (G43, Garand, K98, Springfield, shotgun: their holds agree within 2 degrees),
  and every weapon uses it. It is kept between sessions, so a session begun with the BAR has it from the start, once
  one of those rifles has been drawn with this version. `[Weapon] FreeHandFrom`, `FreeHandSave`.
- Because of that, a magazine held with the BAR (or the Thompson, MP40, StG44) sits in a hand turned like the rifles'
  hand: the BAR hold adjustments you made were set against the BAR's own hand, so they may need a touch.
[S]: every gun measured (the list above); after the G43, the BAR, the Thompson and the StG44 showed the G43's relaxed
hand; a second session had it from the saved hold before any rifle was drawn; the G43's pulled and pouch magazines
held like its grab, inserted; with the option off, its own held grip again.

**How to try it:**
1. Draw the G43 (or any rifle) once, then the BAR, the Thompson: the off hand, free and holding a magazine.
2. Weapons > Reload grip > "Hold like grab" on the guns whose held magazine should look like the grab.

**Questions:**
1. The BAR's off hand: still twisted (free, and holding a magazine)?
2. Hold like grab: the right way round now? Which guns?
3. Do your BAR hold adjustments need redoing?
4. Anything else odd?

**Answers:** (the player's words, 2026-09-30) -- **passed**
1. It's good.
2. It's good; I will adjust every gun after all gun functionality is complete.
3. They are good.

**Log received:** `logs/modlogs/headset-r35-*` (the hold taken from the G43 and saved; `MOHAVR.freehand.bin` is now in
the player's folder).

**Deployed for this round:** the shipped defaults.

---

## Round 36: prepared 2026-10-01, every gun reloaded by hand, and the parachute landing
**Changed:** (GOAL.md, your /goal of 2026-09-30; every behaviour has its switch)
- **The parachute landing** (`[Camera] MinEyeHeight=60`, on): the botched landing's roll put your eye at your ankles,
  and into the ground in VR; the view is now held at least 60 cm above your feet. Walking, crouching and jumps are
  unchanged.
- **The M1 Garand** (`[ManualReload] Attachment_M1Garand`): the last shot pings and throws the empty clip; a clip from
  the belt pouch, pushed down into the top of the receiver, loads it and the action slams shut by itself. B (Y left-handed)
  is the clip latch: it throws out a part-used clip, its rounds back to your reserve.
- **The K98 and Springfield**: after every shot the trigger does nothing until you work the bolt with your other hand --
  grab the knob, lift it, pull it back (the case flies), push it forward, turn it down. Fired empty, the bolt stays open;
  a stripper clip from the pouch, pushed into the open action, loads it (the bolt closing pushes the clip out). (Below
  their first upgrade they load single rounds: your save has every upgrade, so you won't see that.)
- **The M12 shotgun**: the foregrip is the pump. After every shot, slide your front hand back along the gun about 10 cm
  (the shell flies) and forward again -- the trigger waits for it. Load shells one at a time from the pouch into the
  loading port under the receiver (the gun holds 8); an empty gun needs one pump after loading. Your drawn front hand
  moves with the pump.
- **The Panzerschreck**: a rocket from the pouch goes in nose first at the back of the tube, and slides home as you push.
- **The M18 recoilless**: after the shot, grab the handle's knob at the breech, turn it up and swing the breech open (the
  spent case falls out); a round from the pouch goes in nose first and slides home as you push; swing the breech shut and
  turn the knob down. The trigger waits for it.
- **The C96 below its 20-round magazine** (a clip-loaded fixed magazine): your save has every upgrade, so you won't see
  it; tested in the simulator only.
- **The mounted MG42 keeps the game's own belt reload** (infinite belts; the mod doesn't handle mounted guns in VR yet).
- **The rifle grenade** (alt fire) keeps the game's own reload.
- The Step 1 guns (Thompson, MP40, StG44, BAR, G43, Colt, C96) are as in round 35.
- **Give all weapons** (menu > Weapons, the last item; `[Weapon] GiveAllMenu`): the game's own cheats give you every gun
  with a reload (and full ammo) in whatever mission you're in. Switch to them with next weapon. [S]: 13 of 13 given in
  the Der Flakturm save.
[S]: every gun's full cycle, its counts and cues (GOAL.md A1-A5, ENGINE-NOTES 5an-5at); the landing's lowest eye 17.8
-> 60.0 cm.

**How to try it:** Claude has deployed the shipped defaults. Quickest: menu > Weapons > "Give all weapons", then next
weapon through them. Otherwise the guns come from the mission briefing's loadout (Garand, K98, Springfield, M12) and from
pickups (the Panzerschreck and the M18 in Der Flakturm; the M18 also in Neptune).
1. Jump into a mission: the landing, including a botched one (no flare).
2. The Garand: fire it empty, a clip from the pouch; later B with a part-used clip.
3. The K98 and Springfield: the bolt after each shot; fire empty; a stripper clip.
4. The M12: pump with your front hand; fire empty; load a few shells, pump, fire; top up a part-empty gun.
5. The Panzerschreck and the M18, if you find them: fire, reload.

**Questions:**
1. The landing: still any moment in the ground? Does the 60 cm floor feel odd anywhere (crawling, stairs)?
2. The Garand: the clip into the top, the auto-close, B as the latch: right?
3. The bolt: the knob's place, the lift and the pull (thresholds), the held-open bolt: right? Would you rather work it
   with the gun hand?
4. The M12's pump through the foregrip: natural? The stroke (armed at about 10 cm): too long? Shells one per pouch trip:
   acceptable, or a faster way? The port easy to hit?
5. The launchers: loading at the back comfortable? The M18's knob (up and over, then the swing): right?
6. The trigger waiting for the bolt / pump: always as you expect? Any shot that didn't fire when it should?
7. The held clips, shells and rounds (the game's loading grips, mirrored to your hand): do they look right?
8. Sounds: every step heard?
9. Give all weapons: did every gun arrive? Anything odd afterwards (a checkpoint, the save, the mission)?
10. Anything else odd?

**Reported mid-round:** (the player's words, 2026-10-01) "The give all weapons setting did not work. When I pressed A on
the option the menu closed and my character jumped. Also, the colt can be racked by firing now, but it should not fire a
bullet until after the trigger press that racks it. And add the mauser bolt/slide hand pose as the colts bolt/slide pose
as well." The rest of the round is still open.

**Log received:** the session's logs in the game folder: the give ran three times, all 13 classes handled; afterwards only
the BAR, G43 and Colt were drawn.

**Follow-up (round 37):** below.

**Deployed for this round:** the shipped defaults.

---

## Round 37: prepared 2026-10-01, round 36's mid-round fixes
**Changed:**
- **Give all weapons, reachable:** the guns were given, but switch weapon (your Y) runs the game's own switch, which only
  cycles the three slot weapons (BAR -> G43 -> Colt). After "Give all weapons", Y now steps through everything you carry
  (the engine's next weapon: the slot guns, the grenades, then every given gun), until a death or a level load.
- **No jump on closing the menu:** a button still held as the menu closes is kept from the game until you let go.
- **The Colt's trigger release:** the press that releases the locked-back slide no longer fires; the next press does (the
  game had kept that press pending while the gun was empty: it is cleared, and the trigger held 0.4 s).
- **The Colt's slide grip:** the off hand takes the C96's bolt grip (its reload animation's) on the Colt's slide, moved to
  the Colt's grab point. Adjust it on the Reload grip page (handle / bolt).
[S]: `logs/modlogs/giveall2-*`, `giveall3-*`: the pawn carries all 13 guns after the give; Y reached every one but the C96
(two presses landed while the StG44 was going into its scope, so the second stepped past it; NextWeapon reached it in the
first test); the Colt: the trigger's RACK `clip 0 -> 7`, no shot on that press, the next press `7 -> 6`; the slide grip
seen in `logs/shots/*giveall2-slide-grip*`. The menu-close latch is [H] (the simulator can't press a real A in the menu).

**How to try it:** menu > Weapons > Give all weapons (press A and keep holding a moment: no jump), then Y through the guns.
The Colt: fire it empty, B, a new magazine, then the trigger (the slide closes, no shot), then fire.

**Questions:**
1. Give all weapons: does Y reach every gun now? Any jump when the menu closes?
2. The Colt: the trigger release without a shot, then firing: right?
3. The Colt's slide grip (the C96's): does it look right?
4. Anything else odd?

**Deployed for this round:** the shipped defaults.

---

## Round 38: prepared 2026-10-01, the foregrip's trigger, the pistols' and bolt actions' grips, the fit's limits
**Changed (your requests):**
- **The M12:** holding the foregrip is just a two-handed hold now. To pump, squeeze the off hand's trigger while holding
  the foregrip, then draw back and forward. (`[Weapon] PumpTrigger=0` brings back the old pump-on-grip.)
- **The MP40:** while the off hand holds the foregrip, squeezing that hand's trigger takes the magazine (the hand lets go
  of the foregrip and holds it). Grabbing the magazine directly still works as before (grip + trigger at the magazine).
  (`[Weapon] ForeGrabTrigger=0` turns it off.)
- **The Colt and the C96:** the hand now closes on the magazine in the gun when you grab it, and holds it the same way
  out of it (the game's own reload pose for each pistol).
- **The K98 and Springfield:** the off hand closes on the bolt knob while you hold it (the game's own hand on the knob,
  mirrored to the left), and lets go when you do.
- **Gun fit:** the aim line (up / right) now goes to 200 cm either way (2 cm steps past 30), for the Panzerschreck. A new
  line, **Foregrip right / left**, under Foregrip up, for the M18.
[S]: `logs/modlogs/feat1-*` to `feat4-*`: the M12 without the trigger -- no pump, with it -- back and forward; the MP40's
magazine taken from the foregrip; both pistols' grab and hold (`logs/shots/*feat3-*`); the K98's knob grip on while held,
off once let go; the menu's aim line to 48 and the foregrip to -5. `tools/harness.ps1 cycle` OK.

**How to try it:** menu > Weapons > Give all weapons, then Y to each gun. Gun fit: menu > Weapons > Gun fit with the
Panzerschreck or the M18 in hand.

**Questions:**
1. The M12: does the foregrip hold feel right, and the squeeze-to-pump?
2. The MP40: the squeeze on the foregrip for the magazine -- does the hand reach and take it?
3. The Colt and C96: do the hand poses on the magazine (in the gun and in the hand) look right now?
4. The K98 / Springfield: does the hand on the bolt knob look right through the whole stroke?
5. The Panzerschreck's aim line and the M18's foregrip: could you set them where you wanted?
6. Anything else odd?

**Deployed for this round:** the shipped defaults.

---

## Round 39: prepared 2026-10-01, round 38's report
**Round 38's answers:** 1 the M12 good; 2 the MP40 good; 3 the C96 good, the Colt should hold like it; 4 the Springfield
good, the K98 should be like it; 5 the Panzerschreck's rocket comes from beside you and the adjustments don't take; the M18
good.

**Changed:**
- **The Colt:** grabs and holds its magazine the C96's way.
- **The Springfield:** the K98's hand on the bolt knob (you had the rifles mixed up; the K98 keeps round 38's pose, turned
  for the Springfield's lower lift so the hand lies the same while you pull the bolt back).
- **The Panzerschreck (and the M18):** the rocket now starts where the aim line starts and flies down it. Before, the game
  launched it from its own gun position beside your head towards the red dot, so no aim-line setting could line it up.
  `[Aim] LauncherFromGun=0` brings the old way back.
- **Before you fire the Panzerschreck:** its gun fit still has your aim line at 52 cm up and 200 cm left (set while
  chasing the rocket), and the rocket now follows that line. With the Panzerschreck in hand: menu > Weapons > Gun fit >
  **Reset this gun**, then adjust it again if needed (the aim line should run down the tube).
[S]: `logs/modlogs/r38b-*` to `r38d-*`: the rocket 1 cm from the red dot at 25.7 m after the reset; the Colt's grab and hold
(`logs/shots/*r38b-Attachment_Colt45-*`); the two rifles' knob grips alike (`*r39a-*`). `tools/harness.ps1 cycle` OK.

**Update (your report: the Panzerschreck's rocket still angled, near and far differ):** every rocket in your session was
fired before you reset the fit, so each one left from the 200 cm-left aim line. Your hand positions are restored (grip 16 /
40 / -21, foregrip 21 / -5), with the aim line at up 12, right -40: the place you lined it up after the reset, carried over
to your grip. [S] `r39c-*` with exactly that fit: rockets 1 cm (25.5 m) and 0 cm (2.1 m) from the red dot.

**Questions:**
1. The Colt's magazine grab and hold: like the C96 now?
2. The Springfield's hand on the bolt knob, through the whole stroke: like the K98?
3. The Panzerschreck (hands restored): does the aim line run down the tube, and does the rocket go where the red dot is,
   near and far?
4. The M18: still good?
5. Anything else odd?

**Deployed for this round:** the shipped defaults.

---

## Round 40: prepared 2026-10-01, the parachute
**Your report:** the landing still freaks out the same way (no longer underground), and the character's chest is held
like a gun in the right hand.

**Changed:**
- **The landing:** the game's tumbling landing camera is left out (`[Camera] SteadyLanding=1`). From touchdown until
  you're back on your feet, the view stays at your standing eye height facing your heading; your own head still looks
  and moves as normal. You'll see the hands take the gear off in front of you. `SteadyLanding=0` brings the game's camera
  back (still kept out of the ground).
- **The chest:** while parachuting, the harness was being treated as "the gun" and put in your right hand. Now only real
  weapons go in the hand; the harness and arms are where the game puts them.
[S]: the eye stayed at 160 cm above the feet through the whole landing (the game's camera went down to 18 cm); the
descent with the right hand swept left and right: nothing followed it (`logs/modlogs/land4-*`, `land6-*`).

**How to try it:** Campaign -> Continue (or any mission start): the drop and the landing, with and without a flare.

**Questions:**
1. The landing: comfortable now? Anything still moving that shouldn't?
2. While parachuting: is the chest/harness gone from your hand? Do the arms and harness sit OK?
3. Anything else odd?

**Deployed for this round:** the shipped defaults.

---

## Round 41: prepared 2026-10-01, round 40's report
**Your report:** the harness back to double vision; the landing better, but the body contorts around you; the
Panzerschreck's dot goes further right the further you aim, and the rocket leaves from the left of the tube.

**Changed:**
- **Parachuting:** the harness and the arms on the toggles are drawn properly in 3D (they were drawn the flat game's
  way, a different picture for each eye). They stay where the game puts them on your body.
- **The landing:** the arms and body are drawn steady in front of you, as the flat game shows them, instead of
  tumbling around the still view.
- **The Panzerschreck:** the game holds its tube on the right shoulder turned 13 degrees in, towards the flat screen's
  crosshair; in VR your aim line runs along your hand, so the two parted with distance. The tube is now turned to run
  along your hand (`[BarrelDir]`), and your aim line set to where the tube's centre line is for your grip: up 7.5, right
  -0.5 (it was 46 / -128; the old file is backed up). The rocket starts on that line.
[S]: the drawn tube 0.00 deg off the aim line (it was 13.5); the other guns were already 0 (`logs/modlogs/axes2-*`);
the descent and landing in stereo (`logs/shots/*land7-*`).

**Questions:**
1. Parachuting: is the double vision gone? Do the harness and arms sit right?
2. The landing: does the body stay put now?
3. The Panzerschreck: does the dot stay on the tube's line near and far, and does the rocket leave from the tube?
   (Fine-tune the aim line in Gun fit if the line isn't quite down the middle.)
4. Anything else odd?

**Deployed for this round:** the shipped defaults.

---

## Round 42: prepared 2026-10-01, the body after landing
**Your report:** all of round 41 works; once landed, the parachuting body moves around and looks strange.

**Changed:** from touchdown, the parachuting body (legs, torso, gear) is hidden, as in normal play -- only your arms
show (`[Weapon] LandingBody=0`; 1 gives the game's body back). The arms still play the game's brace and gear removal for
about 3 seconds before the gun comes up.
[S]: `logs/shots/*land8-*` (only the arms) against `*land7-*` (knees and torso).

**Questions:**
1. The landing now: better? Do the arms' few seconds of animation bother you (they could be hidden too)?
2. Anything else odd?

**Deployed for this round:** the shipped defaults.

**Answers (2026-10-02, played with rounds 43 and 44):** "42 - Looks good".

**Verdict: round 42 [H] PASSED** (the parachuting body hidden once landed, D39).

---

## Round 43: prepared 2026-10-02, the off-hand grenade (Phase 1)
**Your request:** "Being able to grab a grenade with the off hand and throw it without unequipping your gun would be very
immersive."

**Changed:** the off-hand grenade is in, switched on for this round (the menu: Weapons -> Off-hand grenade).

**How to try it** (a gun in your right hand):
1. Reach to the grenade holster on your left hip with your LEFT hand and squeeze the grip: a grenade appears in that hand
   (a short pulse). The pin is still in: let go now and it goes back, nothing used.
2. Pull the left trigger: the pin comes out (a sharper pulse). Then swing and let go of the grip: it flies with your
   hand's speed. Let go without swinging and it's lobbed gently ahead.
3. Cooking: with the pin out, pull the trigger again -- the spoon flies and the 4 s fuse burns; the controller ticks,
   faster near the end. Held too long, it goes off in your hand (as in the game).
4. The gun stays in your right hand the whole time: it fires as usual, and you can switch guns with it.
Known: the left hand stays open around the grenade (closing the fingers on it is next), and there are no pin or spoon
sounds yet. X (the game's own grenade switch) does nothing while you hold one. Opening the MOHAVR menu while cooking lobs
the grenade ahead (that menu doesn't pause the game; the game's own pause menu does, and stops the fuse). The game cooks
its own throws from the pin pull; here the fuse starts when the spoon goes.

**Questions:**
1. Taking, arming and throwing: natural? The throw's strength: too weak, right, too strong? Does it go where you throw?
2. Any throw or drop you didn't mean?
3. Cooking (the second squeeze): found it, and safe enough?
4. The gentle lob when you let go without swinging: good, or should it drop at your feet?
5. The grenade in your hand: where it sits, its size?
6. Anything odd with the gun, the reload, the foregrip, or the holsters while holding one?

**Deployed for this round:** the shipped defaults with `OffHand.Grenade=1`.

**Answers (2026-10-02):** "1. Grenade appears, add option for grenade to either be held with grip or triggered
with grip and put away with another grip to the holster. 2. Arming the grenade with trigger is good, add that to main
hand grenades. 3. Works add to main hand grenades. The grenade appears above left hand, can position and pose match
main hand grenades for each type."

**Log received:** yes, `logs/modlogs/20261002-163756-MOHAVR.log` and `-MOHAVR-host.log` (all three types taken and
thrown, no refusal or fault).

**Verdict: round 43 [H] PASSED, with requests:** a click-to-take hold option (put back with a grip at a holster),
the trigger pin and cook for the gun hand's grenades too, and the grenade held where and as the main hand holds
each type.

## Round 44: prepared 2026-10-02, the off-hand pistol (Phase 1)
**Your request:** "Is it possible to build similar system for using the pistol with the off hand?" -- then "1. Both 2.
Add
chest holster, add option in menu to decide what is in each holster. 3. Click 4. Yes and yes 5. It is unbalanced but it
is
fun so I don't mind."

**Changed:** the off-hand pistol is in, switched on for this round (the menu: Weapons -> Off-hand pistol). The off-hand
grenade (round 43) stays on.

**How to try it** (a long gun in your right hand):
1. Reach to the pistol holster on your RIGHT hip with your LEFT hand and squeeze the grip once: the pistol appears in
   that
   hand (a short pulse). Let go of the grip -- it stays (click to draw).
2. Pull the left trigger: one shot per pull, at the pistol's own rate, aimed by its own red dot. The rifle stays in your
   right hand and fires as usual.
3. Empty, it clicks. Put it back with a squeeze at any holster: in the holster it refills after 1.5 s (drawn sooner, it
   keeps what it had).
4. While it's out the rifle is one-handed: no foregrip, no rifle reload, no off-hand grenade. The switch-weapon button
   changes the long gun and never takes the pistol from your hand. X still puts a grenade in your right hand.
5. If you carry a C96 too (or draw the Colt into your right hand), the left hand draws the other pistol. A fully
   upgraded
   C96 fires while the trigger is held.
Known: no slide movement, muzzle flash or brass on the off-hand pistol yet; the chest holster with a menu to choose what
each holster holds, and two of the same pistol, come next. The left hand reaching across to the right hip is the
design's
first spot -- the chest holster will be the better one.

**Questions:**
1. Drawing and putting it back by click: natural? Any draw or put-back you didn't mean?
2. Does it shoot where its red dot is? The two dots: clear which is which?
3. The pistol in your left hand: where it sits, the hand's grip on it?
4. The refill in the holster: right, or should it be instant?
5. Anything odd with the rifle, the reload, the foregrip, the grenades or the holsters while it's out?

**Deployed for this round:** the shipped defaults with `OffHand.Grenade=1` and `OffHand.Pistol=1`.

**Answers (2026-10-02):** "1. Works 2. Works 3. Works 4. Works 5. Works".

**Log received:** yes, `logs/modlogs/20261002-163756-MOHAVR.log` and `-MOHAVR-host.log` (the Colt drawn four times,
shots, dry clicks and refills).

**Verdict: round 44 [H] PASSED** (the off-hand pistol, Phase 1 as deployed, before the review's fixes).

## Round 45: prepared 2026-10-02, the chest holster, the grenade requests, two pistols
**Your requests:** "Add chest holster, add option in menu to decide what is in each holster" (round 44's questions); round
43: "add option for grenade to either be held with grip or triggered with grip and put away with another grip to the
holster", "Arming the grenade with trigger is good, add that to main hand grenades", cooking "add to main hand grenades",
"can position and pose match main hand grenades for each type"; and two pistols ("Both").

**Changed:**
- **The chest holster:** a pistol holster on your chest by default, a cross-draw for the left hand.
- **What each holster holds is yours:** the menu's Hands tab -> Holsters and pouch -> pick a Spot -> **Holds** (primary,
  secondary, pistol, grenade, frag, Gammon, stick, reload or nothing).
- **The off-hand grenade sits as your right hand holds it,** for each type, with the fingers closed on it.
- **Grenade hold:** the menu's Weapons tab -> **Grenade hold** = grip (as before) or click:
  - a click at the grenade holster takes one and it stays;
  - the trigger pulls the pin, and a second pull cooks;
  - squeeze the grip, swing and let go to throw;
  - with the pin still in, a click at any holster puts it back.
- **Grenades in your right hand work the same way** (Weapons -> Hand grenades, on): the trigger pulls the pin, a second
  pull cooks, squeeze the grip, swing and let go to throw. Your last grenade gone, you're back on your gun.
- **Two pistols:** with the Colt in your right hand, the left hand at a pistol holster (the chest, or the right hip)
  draws a second Colt. It has its own 7 rounds and refills in the holster.
- The off-hand grenade and pistol are now on by default.

**How to try it:**
1. Left hand to your chest, squeeze: the pistol. Squeeze at the chest again: back.
2. Menu -> Hands -> Holsters and pouch: move to "chest", then Holds: set it to grenade. Take a grenade there. Put it back
   to pistol after.
3. Menu -> Weapons -> Grenade hold: click. Take, pin, squeeze and swing to throw.
4. X (a grenade in the right hand): trigger, trigger, squeeze, swing, let go.
5. Draw the Colt with the right hand at the right hip, then the left hand at the chest: two Colts.

**Questions:**
1. The chest holster's spot: right, or should it move (the Holsters page moves it)?
2. Click or grip for the grenade, which do you prefer?
3. Right-hand grenades: pin, cook and the grip throw -- natural? The throw strength?
4. The grenade in the left hand now: does it match the right hand's?
5. Two Colts: anything odd (the right hand's reload, its count on the HUD is the right hand's)?

Known: with the second Colt out, the right-hand Colt's magazine can be dropped but a new one is taken only once the
left-hand Colt is put back (the left hand is busy). The HUD counts only the right-hand Colt.

**Deployed for this round:** the shipped defaults (the off-hand grenade and pistol, the hand grenades and two pistols all
on).

**Answers (2026-10-02):** "1. Yes 2. Click 3. Yes 4. Yes 5. No, just the lack of flash and slide back on the off hand
pistol." And a new request: the pouch reload (D46).

**Verdict: round 45 [H] PASSED;** `GrenadeHold=click` ships; next: the off-hand pistol's slide and flash.

---

## Round 46: prepared 2026-10-02, the pouch reload, the off-hand pistol's slide and flash
**Your requests:** "when a hand with a gun equipped grips the ammo holster, it automatically reloads. No animation, just
an instant reload" and "Make it a toggle option in menu"; round 45: "just the lack of flash and slide back on the off hand
pistol."

**Changed:**
- **The pouch reload:** grip the ammo pouch on your belt (the middle) with the hand holding a gun:
  - right hand: the gun is reloaded at once from your reserve;
  - left hand holding the pistol: it is refilled and stays in your hand.

  The pouch ring shows near a hand while you hold a gun. Switch it in the menu: Weapons -> **Pouch reload**.
- **The left-hand pistol's slide** moves back on each shot. It stays back when the pistol is empty and goes forward once
  it is refilled (in the holster or at the pouch). On the C96 it is the bolt.
- **The left-hand pistol's muzzle flash:** each shot now shows the pistol's own flash at its muzzle.

**How to try it:**
1. Fire part of a magazine with your gun, then grip the pouch with your right hand: full again.
2. Draw the left-hand pistol at your chest, fire it empty: watch the slide go back and stay back. Grip the pouch with
   your left hand: refilled, the slide goes forward.
3. Fire the left-hand pistol in a dark spot: the flash.
4. Menu -> Weapons -> Pouch reload: off. The pouch does nothing now. Put it back on (or leave it off if you prefer).

**Questions:**
1. The pouch reload: does it work with both hands, and is the pouch where you reach for it?
2. The slide: does it read as the pistol firing? Too fast or too slow?
3. The flash: at the muzzle, the right size?
4. Anything else odd with the left-hand pistol?

**Deployed for this round:** the shipped defaults (all of the above on).

**Answers (2026-10-02):** "1. Yes and yes. 2. It is good. 3. It is good. 4. It has no brass or recoil."

**Log received:** yes, `logs/modlogs/20261002-182519-MOHAVR.log` (pouch reloads by both hands, the twin and the Colt).

**Verdict: round 46 [H] PASSED;** next: the off-hand pistol's brass and recoil.

---

## Round 47: prepared 2026-10-02, the off-hand pistol's brass and recoil
**Your request:** round 46: "It has no brass or recoil."

**Changed:**
- **Recoil:** the left-hand pistol now kicks as your right-hand pistol does. It is the game's own pistol firing
  animation, mirrored. The muzzle flips up and back and your hand goes with it; the aim dot doesn't move. The C96 on full
  auto stays kicked up while you hold the trigger.
- **Brass:** each shot throws the pistol's own casing out of its ejection port.

**How to try it:**
1. Draw the left-hand pistol at your chest and fire single shots: watch the kick and the casings.
2. Fire the right-hand pistol too: do the two hands kick alike?
3. With the C96 upgraded to full auto, hold the trigger.

**Questions:**
1. The recoil: right amount, too much or too little? (The ini's `[OffHand] PistolKick` scales it, 0 to 1.)
2. The brass: out of the right place, flying the right way?
3. Anything else?

**Deployed for this round:** the shipped defaults.

**Answers (2026-10-03, with round 48):** "Brass and recoil on second gun present." Passed.

---

## Round 48: prepared 2026-10-03, physical melee (tested with round 47, one session)
**Your request:** "In game with most weapons clicking right stick whacks enemies with the butt of the gun. Can the motion of
hitting with the butt of the gun do the melee damage? If this system can be worked out, apply it for special cases, such as
upgraded guns that have bayonets."

**Changed:**
- **Physical melee:** swing the butt of your gun into an enemy and it does the game's own melee.
  - Damage: 50, three body hits; a hit to the head kills. While sprinting, one hit kills, as in the game.
  - Every rifle strikes, the Kar98k and the Springfield too, also before you work the bolt.
  - A pistol strikes with the bottom of its grip, and the C96 with its shoulder stock when fitted.
  - Your hand buzzes on each hit, and a quick tap when the gun hits a wall.
  - Your squadmates are left alone.
- **The M12's bayonet** (level 2): thrust it straight into an enemy, or slash across him: 200, one hit.
- **Turn it off:** menu -> Weapons -> **Physical melee**. The right stick click still does the game's own melee.

**How to try it:**
1. Get close to an enemy and drive the butt of your rifle into him (a short hard push, butt first). Three hits, or one
   to the head.
2. With a pistol, whip him with the bottom of the grip.
3. M12 with the bayonet: a straight thrust, then a sideways slash.
4. Swing the gun into a wall: a tap in your hand, and the swing still counts if an enemy is behind a low wall.
5. Holster, reload and aim as usual near an enemy: nothing should strike by itself.
6. Near an enemy, hold the gun still and look around quickly, duck, and turn on the spot: nothing should strike.

**Questions:**
1. Did every strike you meant count? Did anything strike that you didn't mean (re-aiming, holstering, reloading,
   turning, looking around)?
2. Three body hits per soldier, one to the head: right? Should a hard swing do more?
3. The bayonet: do the thrust and the slash both feel natural?
4. Should the muzzle or the barrel count too (a jab or a club swing)? The ini's `[Melee] Muzzle=1` turns that on.
5. Keep the right stick's melee? Does its animation pull the gun out of your hand?
6. The MP40's "Dagger" upgrade is a knife in the game's left hand, not on the gun. Should your left hand get a knife?

**Deployed for this round:** the shipped defaults (round 47's brass and recoil, and physical melee, all on).

**Answers (2026-10-03):** "Melee is excellent." Passed. Next request: scopes you raise to your eye and look through, not a
button and an overlay.

---

## Round 49: prepared 2026-10-03, scopes you raise to your eye
**Your request:** "I'd like scopes to feel natural, you bring them up to your eye and can see through them" -- with both
the game's zoom and the real one in the menu, and two hands needed.

**Changed:**
- **Scopes:** hold a scoped gun with both hands (the other hand on the foregrip) and bring the scope to your eye: that eye
  looks through it -- the world magnified in the eyepiece, with the scope's reticle. Lower it or let go with one hand and
  it is just the scope again.
  - The scoped guns: the Springfield, the G43 (from upgrade 1), the StG44 (from upgrade 2: give its scope a few seconds to
    mount after the switch). Not the M18 yet.
  - The reticle: a crosshair on the Springfield, the German post and bars on the G43 and the StG44. It marks where the
    shot goes at 50 m; up close the shot lands a little low, as with a real scope.
- **Menu -> Weapons:** "Scopes" (on / off) and "Scope zoom": realistic (Springfield 2.5x, G43 and StG44 4x) or game (the
  game's zoom, 2.3x to 9.6x: while looking through, push the turning stick up to zoom in, down to zoom out).

**How to try it:**
1. Give yourself the Springfield (menu -> Give all weapons, if shown) or pick one up. Hold it with both hands and raise
   the scope to your aiming eye, about where a real scope would sit (a few cm in front of the eye).
2. Aim at something far, then something near. Move your eye a little off the centre and back: the picture should darken
   at the edge, as in a real scope.
3. Fire a few shots at a wall through the scope: do they land on the reticle?
4. Menu -> Weapons -> Scope zoom -> game, and zoom with the turning stick.
5. Try the G43 or the StG44 too.

**Questions:**
1. Does it feel like looking through a scope? Is the lens the right size; is the "eye at the scope" spot too strict or too
   loose?
2. Realistic or the game's zoom? Does the stick zoom work?
3. Two hands: right, or should one hand do too?
4. At 4x, does the picture swim or shake too much?
5. Does it pick your aiming eye?

**Deployed for this round:** the shipped defaults (scopes on, realistic zoom).

**Answers (2026-10-03):** "It feels really good." Passed. Next requests: the StG44's scope taken from a holster and attached
by hand; crouch on the right stick click (done: round 50); the MP40's Dagger as an off-hand knife with melee, from a
lower-back holster.

---

## Round 50: prepared 2026-10-03, the off-hand knife and crouch on the stick click
**Your requests:** "Remap crouch to right stick click"; "The mp40 has an upgrade that is a knife for its melee attack, can
we make the knife an off hand equip with melee functionality? Add a holster to lower back for it."

**Changed:**
- **Crouch** is the right stick click (it toggles). The game's own melee button moved to a down flick of the right stick.
- **The off-hand knife:** with a gun in hand, reach behind you to the lower back with your free hand and squeeze the grip:
  the MP40's Dagger comes into that hand (once the Dagger is earned: the MP40's second upgrade). Stab with it (a quick push
  along the blade) or slash across: 150, as the game's own Dagger. The hand buzzes on a hit.
  - Put it back: squeeze at any holster (the lower back, a hip, the chest...).
  - While you hold it the gun is one-handed: no foregrip, no reloading by hand, no grenade or pistol in that hand.
- **Menu -> Weapons -> "Off-hand knife"** (on / off). The Holsters page has the "lower back" spot to move, and any holster
  can hold the knife.

**How to try it:**
1. Crouch and stand with the right stick click.
2. With a gun in your gun hand, reach to the small of your back with the other hand: the controller buzzes as it enters
   the spot. Squeeze.
3. Stab and slash at an enemy. Try a slow push too (it shouldn't count).
4. Put it back at a holster; draw it again.

**Questions:**
1. Crouch on the click: good?
2. Is the lower back easy to find without looking? Is it in the right place?
3. The grip: is the knife at a natural angle in your hand? (The menu can't change it yet; the ini's KnifeGrip=icepick holds
   it blade-down, as the game does.)
4. Do stabs and slashes register when you mean them, and not when you don't?
5. Squeeze to draw and squeeze at a holster to put back -- or hold the grip while you hold the knife?

**Deployed for this round:** the shipped defaults (the knife on).

**Answers (2026-10-03):** "Crouch is good." The knife: "Knife needs hand position adjustment." "Make the knife always available, not gated behind mp40 upgrade." (The log: drawn and put back 9 times, 5 hits on soldiers, the off hand pulsed.) New requests: unbind the melee from the right stick's down flick; the HUD on the off hand's wrist (health and the minimap on the wrist's left with the palm flat face down, the weapon and grenade info on its right), adjustable in position and size, wrist or screen as an option; racking a bolt, slide or pump ejects a visible round that counts as spent (only where real); the M18's scope; each holster's ring shown or hidden on its own.

---

## Round 51: prepared 2026-10-03, the rack eject
**Your request:** "Sliding back the bolt/slide and pumping the shotgun should eject a round visibly and it should count as a
round spent. Only for guns in which this would be accurate for."

**Changed:**
- **Racking a loaded gun throws its live round out**, and it counts as spent: the Colt, the C96, the StG44, the G43 and the
  Garand when you pull the slide / handle all the way back; the K98 and the Springfield when you draw the bolt back on a
  live round (a second bolt cycle throws the round the first one fed); the M12 when you pump it on a live shell. The round
  flies out of the ejection port to the gun's right, tumbles and lies at your feet for about a second.
- **Not on:** the Thompson, MP40 and BAR (open bolts: nothing in the chamber at rest), the M18, the Panzerschreck. A partial
  pull, a tug on a locked-back slide, an empty gun or a spent case after a shot throw nothing new (a spent case leaves as
  before and costs nothing).
- The Garand racked out at its last round also pings its empty clip out.
- **Menu -> Weapons -> "Rack ejects a round"** (on / off) and **"Ejected round"** (lost / kept: kept puts it back in your
  reserve). Both sit after "Reload spots".

**How to try it:**
1. With the Colt (or the C96, StG44, G43, Garand) loaded, pull the slide all the way back with the off hand and let it go.
   Watch the round fly out; the magazine count drops by one.
2. Pull it only part way: nothing should come out.
3. With the K98 or Springfield, work the bolt twice without firing: two live rounds out. Fire, then work it: only the
   empty case.
4. With the M12, pump it twice without firing (a live shell each time); fire, then pump: only the hull.
5. Try left-hand mode (Menu -> General -> Gun hand) and look at the round on the floor while you move your head.

**Questions:**
1. Does the thing that flies out read as a live round (a brass case with a bullet; the M12's red shell)?
2. The throw: its speed (1.5 m/s), how high it goes, its spin, and how long it lies on the floor (1 s). Too much, too
   little?
3. The moment it comes out (when the slide reaches about 85% of its travel back): does it feel right?
4. Lost or kept: should an ejected round be gone (as asked) or go back to your reserve?
5. The M12: pumping with the foregrip trigger held now costs a shell each time (the real gun's action lock isn't
   modelled). Too easy to waste shells?
6. The K98 / Springfield: is a habitual second bolt cycle costing a round acceptable?
7. Left-hand mode: is the round thrown to the left, and does it stay put on the floor when you move or turn your head?

**Deployed for this round:** the shipped defaults (the rack eject on, an ejected round lost).

## Round 52: prepared 2026-10-03, the HUD on your wrist
**Your request:** "Move the hud to the off hand wrist. Health and minimap should appear on left of wrist when palm is flat
face down, weapon and grenade info on the right. Hud should be adjustable, position and size. Option between on wrist and on
screen."

**Changed:**
- **The HUD is on your other wrist** (the hand not holding the gun: in left-hand mode the right wrist, and if you draw
  from a holster with the other hand the panels move to the free wrist). Turn the wrist
  palm down toward you and look at it: two panels fade in on the back of the forearm -- **health and the compass** (the
  game's "minimap" is its radar compass with the squad and objective dots; there is no other map in the campaign) and the
  stance icon on your **left**, **the weapon and grenade info** (the icons, ammo, grenade count, the experience bars, the
  level badges and kill medals while they show) on your **right**. They fade out when you look away or turn the palm up.
- **What must stay in view stays in front of you**: hit indicators, the grenade warning, objectives and notifications,
  prompts, the stopwatch, the black fade -- where the HUD panel used to be.
- **Menu -> HUD** (a new tab, after Hands): **HUD** wrist / screen (screen = the old panel in front of you), **Wrist shows**
  when looked at / always (always: while the panels face you, but not while your hand is on the foregrip unless you look
  at it), **Wrist layout**
  forearm across chest / arm forward, **Wrist backing** none / dim / dark, **Wrist panels** (move each panel along / across /
  out from the arm, its size and tilt; the panels show while this page is open), **Screen HUD** (the front panel's distance,
  size and height). All saved for you.

**How to try it:**
1. In gameplay, bring your other forearm across your chest, palm down, as if checking a watch, and look at it. Read your
   health, the compass, the ammo count.
2. Turn the palm up, then look away: the panels should fade out. Look back: in again.
3. Try **Menu -> HUD -> Wrist layout -> arm forward** with the arm pointing forward, palm down.
4. **Menu -> HUD -> Wrist panels**: make them bigger or smaller, move them along your arm (+ is toward the hand, in either
   layout), tilt them.
5. Take a hit or pick up an objective: the indicator / message should appear in front of you, not on the wrist.
6. Reload, hold the foregrip, throw a grenade, hold the knife or the pistol in that hand: do the panels get in the way?
7. Switch **Menu -> HUD -> HUD -> screen** and back a few times.

**Questions:**
1. Left and right: is health + compass where you meant ("left of wrist when palm is flat face down")? Forearm across the
   chest or arm forward -- which do you use?
2. Can you read the ammo digits and the health pills at the default size (the digits are about 5 mm tall)? What Size %
   suits you?
3. The gate: do the panels appear when you want them, and stay away while you reload, hold the foregrip or throw? Or should
   they always show?
4. The backing plate behind them: none, dim or dark?
5. Do the panels sit on the drawn sleeve (they follow the arm the game draws), also when you swing the arm fast?
6. They draw over the gun or the other arm when those pass in front (no depth). Acceptable?
7. Should objectives and notifications also go on the wrist, or stay in front?
8. The things that stay in front are drawn about a fifth larger than on the old screen panel. Too big?
9. Should the compass keep turning with your body as the game does?
10. Left-handed (Gun hand left, the panels on the right wrist): health stays on your left, which with the forearm across the
   chest puts it toward the hand and the weapon info toward the elbow. Is that right, or should the panels swap ends?

**Deployed for this round:** the shipped defaults (the HUD on the wrist, shown when looked at, forearm layout, dim backing).

**Answers (2026-10-03, rounds 51 and 52, one session):** "M18 scope is good." The StG44: "The stg chamber does not open with the bolt. The off hand and the bolt move but the chamber clips through the cover." (The mesh: the StG44's only moving action part is the `Bolt` bone -- the handle and a rod that shows along the left side's slot when drawn back; the bolt body in the ejection port and its dust cover are part of the body (RootOffset) and cannot move; logs/shots/stg44-bolt-explained.png. Asked which part clips.) The wrist HUD and the rack eject's other questions not yet answered.

---

## Round 53: prepared 2026-10-07, the wrist as a menu button (a tester's Reverb G2)
**Your request:** "It worked for them, we need another way to open the mod menu. Lay palm flat to bring up hud, then hold X."
(The tester plays on a Reverb G2 through SteamVR with the Oasis driver; SteamVR keeps the left menu button.)

**Changed (0.8.3):**
- With the wrist HUD up (the off hand palm down, looked at), **X works as the menu button**: **hold** it = the MOHAVR
  menu, **tap** it = the game's pause. While the MOHAVR menu is open, a tap or a hold of X closes it. In left-hand mode it's A
  (the wrist HUD is then on the right wrist). The press doesn't also throw a grenade; X anywhere else still does.
- `[Controls] WristMenu=0` in MOHAVR.ini turns it off.

**How to try it (the tester):**
1. In gameplay, turn the left forearm palm down across the chest and look at it: the wrist panels appear.
2. Hold X: the MOHAVR menu opens after about half a second. Tap X: it closes.
3. Look at the wrist again and tap X: the game's pause menu.
4. Look away and press X: a grenade, as before.

**Questions:**
1. Does holding X at the wrist open the menu every time? (yes/no; if not, what were you doing?)
2. Does a tap pause the game? (yes/no)
3. Did a grenade ever come out when you meant the menu? (yes/no)
4. Their `MOHAVR-host.log`: the lines "HP Reverb G2 controller profile:", "bound as", and "the wrist's menu button".

## Round 54: prepared 2026-10-08, GOAL.md (crouch, comfort, compatibility, the known issues, mounted guns, the sweep)
**Deployed for you:** the shipped defaults (your install, rebuilt; run the setup again any time to get the released one).
The new comfort features ship **off**: turn them on in the menu's Comfort tab to try them (Physical crouch, Vignette,
Seated). The fixes (wrist panels behind the gun, the HUD in the desktop mirror, magazines and rounds stopping at walls and
tables, the RGBA fallback, mounted MG42s) are on.

How to answer: the questions below, item by item (a word or a line each is enough), and your `MOHAVR.log` /
`MOHAVR-host.log` after the session.

### A1 Physical crouch (menu -> Comfort -> Physical crouch: on)
**Changed:** crouch for real and the game crouches too: you fit behind low cover and the eye stays where your head is.
Stand up and the game stands. The stick click still crouches; it has the say until your head crosses the line again.
Recentre standing first (the line is 40 cm below where your head was at the recentre; `[Controls] CrouchDepth`).

**How to try it:** turn it on, recentre standing, crouch behind a low wall, stand, crouch again. Then try the stick
click while standing, and while crouched for real.

**Questions:**
1. Does the game crouch when you crouch, and stand when you stand? (yes/no)
2. Does it ever crouch by accident: leaning in, looking down, picking something up? (yes/no; when?)
3. Is 40 cm down the right depth? (deeper / shallower / right)
4. Does the view stay at your real head height through the crouch (no jump or dip)? (yes/no)
### A2 Vignette (menu -> Comfort -> Vignette: light or strong)
**Changed:** while the stick moves or turns you, the edges of the view darken (not when you move your head). It fades in
and out in 0.2 s; the menu, the HUD and the red dot stay above it.

**Questions:**
1. Does it help with comfort when walking and turning? (yes/no)
2. Light or strong: which would you keep on, and is the clear area too small or too large?
3. Is the fade too quick, too slow, or right?
### A3 Seated (menu -> Comfort -> Seated: on)
**Changed:** sit down, then menu -> Recentre: your seated head becomes the game's standing height (that works with
Seated off too). With Seated on, physical crouch needs only a 25 cm lean from the chair.

**Questions:**
1. Seated and recentred, is the game's eye height right (a standing soldier)? (yes/no)
2. With physical crouch on too, does leaning forward/down crouch, and sitting up stand? Too sensitive? (yes/no)
### B Other headsets and controllers (for testers)
**Changed:** the log names everything the runtime offers (`MOHAVR-host.log`: "runtime extensions", "system", "swapchain
formats") and which controller profile each hand got ("bound as"). Bound directly now: Touch, Index, the Reverb G2, the
Vive Cosmos, the Pico 4, first-generation WMR and Vive wands (the trackpad scheme is in the README). A runtime without
BGRA swapchains (some Pimax / Varjo setups) now works too.

**Questions (testers):**
1. Which headset and controllers, and which runtime (SteamVR, the headset's own, Virtual Desktop)?
2. Does every button do what the README's table says? Which doesn't?
3. Send `MOHAVR-host.log` after a session.
### C1 The wrist panels behind the gun
**Changed:** when the gun (or your gun arm) passes between your eyes and the wrist panels, they dim to a faint outline
instead of drawing over the gun.

**Questions:**
1. Hold the gun across your wrist while looking at the panels: do they fade behind the gun and come back after? (yes/no)
2. Do they ever fade when nothing is in front of them? (yes/no)

### C2 The HUD in the desktop mirror
**Changed:** with the HUD on your wrist, the desktop mirror now shows the HUD too (as the flat game draws it), for
onlookers and streams.

**Questions:**
1. Does the monitor show the health, compass and ammo while you play? (yes/no)

### C3 Magazines and rounds stop at walls and tables
**Changed:** a dropped magazine, a spent case or a racked-out round now lands on a table or stops at a wall instead of
falling through it (and showing through it).

**Questions:**
1. Drop a magazine over a table or crate: does it land on top? (yes/no)
2. Rack a round out next to a wall: does it bounce off rather than vanish into it? (yes/no)

### D Mounted MG42s
**Changed:** manning an MG42 nest (walk up, press use), the gun now stays on its mount and you aim it with your head,
as the flat game aims with the mouse; the stick turns it. Before, the gun jumped into your hand. Every MG42 nest
mission (Husky, Avalanche, Neptune, Market Garden, Varsity, the Flakturm) has some.

**Questions:**
1. Does manning a nest work, and does the gun sit right on the wall or sandbags? (yes/no)
2. Aiming with your head: fine, or would you rather hold the handles and aim with your hands? (head / hands)
3. Getting off the gun (use again): does it work and give your own gun back? (yes/no)

### E Every mission
**Changed:** every campaign mission loads with the mod (checked by a sweep). The rounds the StG44 and G43 rack out now use
the K98's round where the G43 isn't loaded (Husky). Where no MP40 is around the off-hand knife can't be drawn, and where
no shotgun is loaded the M12 racks out the game's spent shell.

**Questions:**
1. In any mission, did the knife fail to appear, or a gun misbehave, that works elsewhere? (which mission, which gun)

### Resolution presets (menu -> General -> Resolution)
**Changed:** pick your headset (or Auto: what your headset's runtime asks for) and the game renders at that size from the
next start. Custom keeps the ini's 2880x1620.

**Questions:**
1. With your headset's preset (Quest 3: 2064x2208 per eye), is the picture sharper, and does it stay smooth? (yes/no)
2. Auto: does it pick a sensible size? (`MOHAVR.log`: "render: the game sees ...")

### Pause and shot haptics
**Changed:** taking the headset off (or opening the Quest / SteamVR dashboard) in gameplay opens the game's pause menu. Each
shot of your gun now pulses the gun hand (and the foregrip hand when you hold it two-handed); `[Controls] ShotHaptics`
sets the strength (0 = off).

**Questions:**
1. Take the headset off mid-fight: is the game paused when you put it back on? (yes/no)
2. The pulse per shot: too weak, too strong, or right? On automatic fire too? (weaker / stronger / right)

### The parachute by hand (menu -> Comfort -> Parachute: hands)
**Changed:** under the open chute, hold both grips (the risers): pull one hand down to turn that way, both down to slow,
both up to dive; a quick hard pull of both flares (do it just before landing for a soft landing). The stick still works.

**Questions:**
1. Can you steer to where you want to land? (yes/no)
2. Is the pull depth right (about 35 cm below your head is full)? (deeper / shallower / right)
3. Does the hard pull flare when you mean it, and never by accident? (yes/no)
4. Holding your hands up for the whole descent: comfortable enough? (yes/no)

### Recoil (menu -> Weapons -> Recoil)
**Changed:** each shot kicks the muzzle up in your hand by the gun's own kick from the game (the K98 most; the Thompson a
little per shot, climbing on a burst), and back within a third of a second. Your shots stay on your hand's line.

**Questions:**
1. Does the kick feel like the gun's? (too much / too little / right; try 50 % and 150 %)
2. Aiming down the sights: does the kick get in the way? (yes/no)

### Picking up weapons (menu -> Weapons -> Grab pickup)
**Changed:** reach for a weapon an enemy dropped (or one on a rack, or an ammo / grenade crate) and squeeze the grip of a
free hand on it: you take it (swapped for your gun of that kind). A light buzz when the hand is close enough, a stronger
one when it's taken.

**Questions:**
1. Can you pick up a dropped gun by reaching for it? (yes/no)
2. Did a squeeze ever take something you didn't mean to? (yes/no)

### The MG42 by hand (menu -> Weapons -> Mounted MG42: hands)
**Changed:** with "hands", a manned MG42 swings on its mount where your gun hand points (both hands on it: along the line
between them); your view stays yours. "Head" is the game's way, as before.

**Questions:**
1. Hands or head: which do you prefer? (hands / head)
2. Does the gun swing smoothly and stay on its mount? (yes/no)

### The mission loadout
**Changed:** in the loadout before a mission, open a slot's list with A, move with the left stick (the list now stays
open), pick with A. Before, any input picked straight away.

**Questions:**
1. Can you choose any gun in each slot? (yes/no)

### The menu, tidied
**Changed:** six tabs now: General (recentre, scale, height, resolution), Comfort (turning, movement, vignette, seated,
crouch, parachute), Weapons, Reload, Hands (holsters and the off hand's items), HUD. It opens on Recentre.

**Questions:**
1. Can you find things where you expect them? (yes / which one wasn't)

### Results so far (the player, 2026-10-08)
Works: recoil, pause on headset removal, shot haptics, the menu's tabs, the wrist panels behind the gun, magazines and
rounds at walls and tables, resolution presets. Mounted MG42 head aiming "only goes side to side" and "hand aim is
inverted": both changed (D82), try again below. The rest untested.

### The MG42 again (D82)
**Changed:** head mode: your head raises and lowers the gun (the stick still turns it). Hands mode (Weapons -> Mounted
MG42: hands): squeeze the gun hand's grip on the handle and push it as you would the real gun (left swings the muzzle
right, down raises it); let go and it stays where it points. B gets you off the gun.

**Questions:**
1. Head mode: does the gun now follow your head up and down? (yes/no)
2. Hands mode: does pushing the handle feel right? Too much or too little swing for your hand's move? (right / more / less)

### Simple grenades (D83, the new default; menu -> Hands -> Grenades)
**Changed:** hold the grip at the grenade holster to take one (let go with the pin in and it goes back), press that hand's
trigger once (the pin out and the fuse burning), let go of the grip in a throwing motion. A grenade in the gun hand: hold
its grip, trigger once, let go.

**Questions:**
1. Does it work the way you wanted? (yes/no)
2. The trigger: is the grenade hand's own trigger right, or did you mean the right trigger whichever hand holds it?

### The damage flash (D84; menu -> Comfort -> Damage flash)
**Changed:** the screen goes red again when you're hit (and at low health, explosions, medkits), as in the flat game. It
was the game's own effect, never drawn in VR.

**Questions:**
1. Does the screen flash red when you take damage? (yes/no)
2. During the flash, does the world look blurred or out of focus? (yes/no)

### Rings and the firing shake (D86-D87)
**Changed:** the holster and reload rings are off by default (General -> Holster rings / Reload rings: off, near,
always). Comfort -> Firing shake: off keeps the view steady when you fire (the gun still kicks in your hand).

**Questions:**
1. With the rings off, can you still find the holsters by the buzz? (yes/no)
2. Firing shake off: is the view steady on automatic fire? (yes/no)

### Room-scale walking (D88; menu -> Comfort -> Room-scale walk)
**Changed:** walk around your room and your soldier walks with you; turning around works as before. Walls stop him, and if
you keep walking into a wall the view fades to black until you step back.

**Questions:**
1. Does walking in the room feel natural (no lag, no drift while standing still)? (yes/no)
2. At a wall: is the fade at the right point, too early or too late? (right / earlier / later)

### The spare magazine in the pouch (D89; menu -> Reload -> Magazine in pouch)
**Changed:** with your gun's magazine out, a fresh one shows in the belt pouch, where you grab it.

**Questions:**
1. Does it sit where your hand goes for it, and look right (the right magazine, upright)? (yes/no)

### Firing, the pistol's reload, the chest holster (D90)
**Changed:** the view keeps your body's heading when you fire (the pistol turned it 2 degrees, even with the firing
shake off); a magazine goes in once its top is in the well, about 8 cm before the hands meet; the chest holster is off.

**Questions:**
1. With Firing shake off, does the view stay still when you fire, the pistol most of all? (yes/no)
2. Does the pistol reload without the controllers touching, and does the magazine still need to be lined up? (yes/no)
3. Rifles: does the magazine go in where you'd expect, not too early? (yes/no)

**Answers (2026-10-10):** 1 "fixed" · 2 "fixed" · 3 "No issue". And D89's spare: "The visible magazine sits above the
holster and moves around when your off hand moves." -> D91.

### The spare magazine, placed again (D91)
**Changed:** the spare magazine stays in the pouch whatever the off hand does, centred in it.

**Questions:**
1. Does it sit in the pouch and stay still while your hands move? (yes/no)

### Turning round for real (D93)
**Changed:** your shoulders and the arms' torso turn with your head, so turning your real body no longer twists the arms.

**Questions:**
1. Turn round on the spot with a gun: do both arms come from the right shoulders all the way round? (yes/no)
2. Looking aside while aiming: do the shoulders follow too much or too little? (BodyTurnLag / BodyTurnMax)

### The body's pop (D94)
**Changed:** a room-scale step (your head drifting past 4 cm) put the view and the body a step back for one frame; now the
step and the view move together.

**Questions:**
1. Standing and moving a little, is the intermittent pop of the body gone? (yes/no)

### The mission openings (D96)
**Changed:** the black fades, the quote and the title card before a mission are on the flat cinema screen.

**Questions:**
1. Start a mission: are the quote and the title readable on the screen, and does the view come back when play starts? (yes/no)

### The flat screen's distance and size (D97; menu -> General)
**Changed:** Screen distance and Screen size for the flat screen (menus, cutscenes, the mission openings).

**Questions:**
1. At the main menu, do both change the screen at once, and is there a setting you like? (which?)

### The torso, again (D98)
**Changed:** the shoulders now face where your hands are (or where you look, with your hands down), and only after a 15
degree turn -- looking about doesn't swing them.

**Questions:**
1. Aim and look around: do the arms stay still, with no flicker? (yes/no)
2. Turn round for real with the gun: do the arms still come from the right shoulders? (yes/no)

### Room-scale walking without the flicker (D99)
**Changed:** the soldier's steps that follow you no longer flick the arms off your hands.

**Questions:**
1. Room-scale walk on: walk around the room with a gun -- any flicker? (yes/no)

### Pointing at menus, recentring by the eyes (D103)
**Changed:** in the game's menus (the flat screen), point with the right controller -- the game's cursor follows -- and
pull its trigger to click. Hold both controllers to your eyes for 3 s to recentre.

**Questions:**
1. Does the cursor sit where you point, all over the screen (and at a different Screen distance / size)? (yes/no)
2. Does the trigger click reliably, without double clicks? (yes/no)
3. Does the hands-at-the-eyes recentre fire when you want it, and never by accident (aiming down a scope, the
   parachute)? (yes/no)

**Answers (2026-10-13):** "All tested well."

### The MOHAVR menu by pointer; the wrist HUD hidden by Y (D104)
**Changed:** point at the MOHAVR menu's rows and tabs with the right controller and pull its trigger (a value row: the left
half steps down, the right half up). Look at the wrist HUD and hold Y for 1 s to hide its panels; the same to show them.

**Questions:**
1. Does the dot sit where you point, and do clicks land on the row you meant? (yes/no)
2. Does Y held at the wrist hide and show the panels, without Y doing its game action then? (yes/no)

### Arms: full / forearms / hands (D106; menu -> Hands -> Arms)
**Changed:** choose how much of your arms you see. Also: pointing at a long menu tab no longer flickers, and pointing
near the panel's top or bottom edge scrolls it.

**Questions:**
1. Forearms and hands: do the sleeves end cleanly at the elbows, anywhere you hold your arms? (yes/no)
2. Hands only: do the hands look right (the wrist's open end)? Would you prefer a cuff? (yes/no)

### Perfect landing (D108; menu -> Comfort -> Perfect landing)
**Changed:** with it on, every parachute landing is greased (the game's best: no stumble, no pause to take the harness
off), however you flare. Off by default.

**Questions:**
1. On: does a mission's opening jump land greased (the "greased" icon, the gun up at once)? (yes/no)
2. Off: does a landing without a flare still go as before (a hard landing, the harness taken off)? (yes/no)

### Physical crouch: the arms (D109; menu -> Comfort -> Physical crouch on)
**Changed:** crouching for real no longer drops the gun and arms to the ground; they stay in your hands.

**Questions:**
1. Crouched for real: are the gun and arms where your hands are? (yes/no)
2. Standing, with physical crouch on: are the arms offset at all? (yes/no; if yes, send MOHAVR.log)

### No black bar in cutscenes (D110)
**Changed:** the black bar that floated across the view during in-game cutscenes is gone (`[HUD] Letterbox=1` in the ini
brings it back). Cutscenes on the flat screen look as before.

**Questions:**
1. In an in-game cutscene (a mission's start): is the bar gone? (yes/no)

### Crouching: the hands stay still (D111)
**Changed:** the gun and arms no longer play the game's crouch / stand animation in your hands (the stick's crouch and
physical crouch both).

**Questions:**
1. Crouching and standing: do the gun and arms stay still in your hands? (yes/no)
2. Is there any jump as the crouch finishes? (yes/no)

### Standing up: no jitter (D112)
**Changed:** the arms no longer jump or jitter as you stand up or crouch (physical crouch and the stick's), and the view
no longer bounces at the end of a physical stand-up.

**Questions:**
1. Standing up for real (physical crouch on): do the arms stay still? (yes/no)
2. Standing up with the stick: do the arms stay with your hands while the view rises? (yes/no)
3. Walking: is the gun as steady in the hand as before? (yes/no)

### Two-handed: crouching and standing (D113)
**Changed:** with the off hand on the foregrip, the support hand and arm no longer move on the gun as you crouch or
stand. The log records the first six stance changes of the session frame by frame.

**Questions:**
1. Two-handed, crouch and stand with the stick: do both arms stay still? (yes/no)
2. If anything still moves: which arm, and is it a kick at the start or end, or shaking all the way through? (Send
   MOHAVR.log from that session.)

### The gun in a crouch or stand (D114)
**Changed:** the gun itself no longer shakes in your hands as you crouch or stand (it was turning up to 3.7 degrees in
the hand during a stand).

**Questions:**
1. Two-handed, crouch and stand with the stick: is the gun still in your hands? (yes/no)
2. If not: send MOHAVR.log from that session (the first six crouches / stands are recorded frame by frame).

### The bottom of the crouch, seated (D115)
**Changed:** no shake of the hands and gun as the crouch reaches its bottom, and no kick as you start to stand.

**Questions:**
1. Seated, crouch and stand with the stick: are the hands and gun still all the way down and back up? (yes/no)

### Both hands close together on the gun (D116)
**Changed:** with both hands on a gun, bringing the off hand close to the gun hand (within 12 cm) no longer makes the
gun jump to the gun hand's own aim; it eases over between 12 and 5 cm.

**How to try it:** any long gun, take the foregrip, then slide the off hand back toward the gun hand and out again,
keeping the grip held.

**Questions:**
1. Does the gun jump at any point as the hands come together or apart? (yes/no)
2. Close together (under 5 cm) the gun aims with the gun hand alone: is that right, or should it go on following the
   off hand closer in?
3. Between 5 and 12 cm the gun now follows the off hand part of the way (before, it ignored it there). If you hold a
   gun with the hands that close: is it as steady as before? (yes/no; `[Hands] ForegripBlend=12 12` is the old way)
4. For the player who reported it: is the snap gone? If not, please send MOHAVR-host.log (it now records how far apart
   the hands were in each two-handed hold) and say which guns.

### Use prompts after a real turn (D117)
**Changed:** a "use" prompt (planting a charge, a switch) now shows when you face the thing yourself, however your
soldier is turned. Before, after turning round for real, you had to turn with the stick too.

**How to try it:** at a charge's spot, turn your body (not the stick) a half turn away and back.

**Questions:**
1. Facing the spot after a real turn: does the prompt show, and does the use button work? (yes/no)
2. Turned away from it for real: is the prompt gone? (yes/no)
3. Is there any other thing you still have to turn the stick for (a ladder, a door, a mounted gun)? Which?
4. Planting a charge (D119): the world should stay still as the plant starts and ends, however you were turned (the
   game used to spin you to face the charge). Does it? (yes/no)
5. During the plant: do your hands and the charge look right? Is the dip of the view (the game crouches to plant) all
   right?
6. With a gun or a crate lying next to a charge: does the prompt offer the one you face?
7. After a plant (D120): does the mission go on as it should -- the gun blown up, the objective ticked, the cutscene if
   there is one -- wherever your gun hand was pointing? Did a plant ever "not count" before?

### Turning for real turns your soldier (D121)
**Changed:** when you turn your body or head for real, your soldier turns with you. The compass, the direction you walk
and the way the game thinks you face all follow where you look. The world itself shouldn't move when you turn.
`[Controls] TurnWithHead=0` in the ini brings back the old way (only the stick turns him).

**Left-handed:** 0.8.20 held this back with the gun in your left hand (D123). From 0.8.21 it works there too (D124):
question 9 is for the left hand.

**How to try it:** stand still, then turn round slowly for real, then quickly. Watch the compass on your wrist. Then walk
forward with the stick after turning.

**Questions:**
1. Does the compass turn with you as you turn for real? (yes/no)
2. Does the world stay perfectly still while you turn your head or body? Any jump, slide or wobble? (describe)
3. Do the gun and your hands stay in your hands while you turn, slowly and quickly? (yes/no)
4. After a real turn, does pushing the stick forward walk you where you're looking? (yes/no)
5. The stick's turn (smooth or snap): does it still work as before? (yes/no)
6. Recentre a few times in a row, facing a different way each time: does the world stay put each time, with you
   facing where you were looking? (D122: before, the second and later recentres turned the world.)
7. A mounted gun, a ladder, the parachute, crouching for real: anything odd when you turn for real during them?
8. Glance left and right a little with the gun held still: do your shoulders and arms stay put? (yes/no)
9. (0.8.21, D124) With the gun in your LEFT hand: turn your head quickly left and right, and turn round for real.
   Do the gun, your hands and anything in your off hand stay exactly on the controllers, with no flicker? And does the
   compass turn with you as it does right-handed? Drop a magazine and turn your head: does it stay where it fell?
   (describe)

## Template

### Round N: YYYY-MM-DD, <milestone>
**Changed:** what's new since the last round (one line each).

**How to try it:** where to go in the game and what to do.

**Questions:**
1. ... (yes/no)
2. ...

**Answers:** (the player's words)

**Log received:** yes/no, and the file name kept under `logs/`.

---

### Round 1: prepared 2026-09-25, M2 (mono quad through the 64-bit host)
**Changed:** the game's image now reaches the headset. MOHAVR-host.exe (64-bit) runs OpenXR and
shows the game on a flat screen floating about 2 m in front of where your head was at start. It
is not stereo and doesn't follow your head yet: it's a cinema screen.

**How to try it:**
1. Start Virtual Desktop and connect the headset (it's the system OpenXR runtime).
2. `tools\deploy.ps1 deploy -Set 'Bridge.D3D9On12=1','Bridge.Host=1'` (RuntimeJson left empty,
   so the headset runtime is used).
3. Launch MOHA from Steam normally. The desktop window will be white; that's expected.
4. Campaign → Continue, then play the parachute landing for a minute.
5. Quit the game. Then `tools\deploy.ps1 undeploy` (which keeps both logs in `logs\modlogs`).

**Questions:**
1. Do you see the game on a floating screen in the headset? (yes/no)
2. Is the image stable, with no flicker or tearing? (yes/no)
3. Does the game feel as smooth as on the monitor, with no stutter? (yes/no)
4. Are the colours and brightness right: not washed out, not too dark? (yes/no)
5. Is the screen too close or too far, too high or too low? (describe)

**Attempt 1 (2026-09-25 ~18:40): VOID, the mod was not deployed.** The last deploy had been undone at
18:33, no MOHAVR logs were written, and the game ran unmodded. The player saw Virtual Desktop's
streamed desktop, not MOHAVR's quad. Their answers (1 yes, 2 yes, 3 slight stutter, 4 yes,
5 "directly in front, large but comfortable") describe VD's desktop view, **not** the mod.
Lesson: Claude deploys and undeploys for headset rounds. Tell the player the check that the mod
is live: the game's desktop window stays white.

**Attempt 2 (2026-09-25 ~18:48):** deployed by Claude with RuntimeJson empty (Virtual Desktop).

**Answers:** 1 yes · 2 yes (stable) · 3 yes (smooth, no stutter) · 4 yes (colours right) · 5 "all good".

**Log received:** yes, `logs/modlogs/20260925-184906-MOHAVR.log` and `-MOHAVR-host.log`. They
confirm runtime "VirtualDesktopXR" 1.0.10 on a Meta Quest 3, 90 Hz, 98.8% of XR frames carrying a
new game frame (6,224/6,300), and the game in the player's own fullscreen 2560×1440 mode. 79 s
session, and the host exited cleanly with the game.

**Verdict: M2 [H] PASSED.**
