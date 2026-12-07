# MOHAVR 0.8.20: VR for Medal of Honor: Airborne

MOHAVR turns the PC version of *Medal of Honor: Airborne* (Steam or the EA app) into a VR game. You get a stereo,
head-tracked view, motion controllers with guns held in your hands, and physical interactions: holsters on your body,
reloading by hand, melee swings, scopes you raise to your eye, an off-hand pistol, grenade and knife, and the HUD on your
wrist. An in-headset menu adjusts all of it. This is a **test build**: read "Known issues" before playing.

## What you need

- *Medal of Honor: Airborne* from Steam or the EA app (both sell the same build). The mod checks the game build (3648)
  and stays inactive on any other version. Disc copies (experimental, untested so far): the common no-DVD MOHA.exe of
  the same build is recognised; install with the zip's `install.ps1 -GameDir "<game folder>"` if the setup can't find
  the game, and send us `MOHAVR.log` if the mod stays inactive.
- 64-bit Windows 10 (1703 or later) or Windows 11, and a graphics card with Direct3D 12.
- A PC VR headset with an OpenXR runtime: Virtual Desktop, SteamVR, or Meta Quest Link. MOHAVR uses whichever OpenXR
  runtime is active.
  - Controllers bound directly: Meta Touch, Valve Index, the HP Reverb G2's (for example through SteamVR with the Oasis
    driver; SteamVR must be the active OpenXR runtime: SteamVR Settings > OpenXR), the Vive Cosmos, the Pico 4, and
    the first-generation Windows Mixed Reality controllers and Vive wands. Others go through the runtime's remapping.
  - **WMR (first generation) and Vive wands** have no A/B/X/Y: click a trackpad's upper half for that hand's upper
    button (B right, Y left), its lower half for the lower one (A right, X left), its centre for the stick click. On
    the Vive wands, touching the left trackpad moves you and the right one turns you. The right menu button backs out
    of the MOHAVR menu.

## Install

**Setup program (recommended):** run `MOHAVR-0.8.20-Setup.exe`.
- It finds the game through Steam or the EA app. If it can't, browse to the game's folder: the one that contains
  `UnrealEngine3\Binaries\MOHA.exe`.
- It adds three files next to `MOHA.exe`: `dinput8.dll`, `MOHAVR-host.exe` and `MOHAVR.ini`. Nothing of the game's
  is changed.
- If another mod's `dinput8.dll` is already there, setup stops and changes nothing. Quit the game before installing.
- **"Let the game use up to 4 GB of memory"** is ticked by default; leave it ticked. The game is 32-bit and can only use
  2 GB, and in VR the first mission runs out (the game crashes after a few minutes).
  - It sets one flag in `MOHA.exe`'s header; the original exe is kept and put back when you uninstall.
  - If Steam's "Verify integrity of game files" or the EA app's "Repair" ever restores the original exe, run setup again.
- Windows may warn that the program is from an unknown publisher, because it isn't code-signed. Choose
  "More info", then "Run anyway".

**Zip (manual):** unzip `MOHAVR-0.8.20.zip` anywhere and double-click `install.cmd`. If your game is somewhere neither
Steam nor the EA app knows about, run `install.ps1 -GameDir "<game folder>"` instead. It also sets the 4 GB flag
(`-Keep2GB` leaves `MOHA.exe` alone). The EA app installs under Program Files: right-click `install.cmd` (and later
`uninstall.cmd`) and choose "Run as administrator".

**Updating:** install the new version over the old one. Your in-headset settings are kept. If the shipped `MOHAVR.ini`
changed, your old copy is saved to `%LOCALAPPDATA%\MOHAVR\MOHAVR.ini.previous`.

## Play

1. Start your VR runtime (for example, connect with Virtual Desktop).
2. Start the game from Steam or the EA app as usual. (The EA app first shows the game's own settings window: press Play.)
3. Put the headset on. Menus appear on a flat screen in front of you. In the game, the world is in 3D around you.

The monitor shows the headset view (a mirror over the game's window) while the game is in front. If the game window
shows the game normally instead of staying white, the mod isn't running: check the logs (below).

## Controls

| Controller | Game |
|---|---|
| Left stick | Move (the way you look) |
| Left stick click | Sprint (click to start; click again or stop to stop) |
| Right stick left / right | Turn (smooth, or snap: see the menu) |
| Right stick click | Crouch / stand up |
| Right trigger | Fire the gun in your gun hand |
| Left trigger | The free hand's trigger: fires the off-hand pistol, pulls a grenade's pin |
| A | Jump |
| B or right grip | Reload / use / interact (the game decides which) |
| Y | Switch weapon |
| X | Throw a grenade (the game's way) |
| Left menu button (tap) | Pause |
| Left menu button (hold) | MOHAVR menu |
| Look at the wrist HUD, then X (tap / hold) | Pause / MOHAVR menu (for controllers whose menu button the VR runtime keeps, like the Reverb G2 under SteamVR) |
| Look at the wrist HUD, then hold Y for 1 s | Hide / show the wrist HUD's panels |

You aim by pointing the gun: a red dot shows where shots land. In the game's menus the face buttons work as
labelled: A selects, B goes back. You can also point at a menu item with the right controller and pull its trigger (the MOHAVR menu too: on a value,
the left half steps it down, the right half up). The whole table can be changed in `[Controls]` in `MOHAVR.ini`.


The game pauses when you take the headset off or open the headset's dashboard. Each shot vibrates the gun hand
(`[Controls] ShotHaptics` in `MOHAVR.ini`: 0 = off).

## Your hands

Either hand can hold the gun: the hand that draws from a holster holds it, and the other hand is free. A short buzz
tells you a hand is at a holster or a grab spot. Rings can show where the spots are (green = a squeeze there acts): they
are off by default; turn on Holster rings and Reload rings in the menu's General tab.

**Holsters.** Squeeze the grip with a hand at a spot on your body:

| Spot | Holds (change it in the menu) |
|---|---|
| Over your right shoulder | Long gun 1 |
| Over your left shoulder | Long gun 2 |
| Right hip | Pistol |
| Left hip | Grenade |
| Chest | Nothing (off by default: give it one in the menu's Holsters page) |
| Lower back | Knife (the free hand) |
| Belt, front | Ammunition pouch |

**Two hands.** Squeeze the free hand's grip at the gun's foregrip: the gun points through that hand.

**Reloading by hand.** Every gun is reloaded with your hands:
- Drop the magazine with B (Y if your left hand holds the gun).
- Take a new one from the pouch on your belt.
- Push it into the gun.
- Work the slide, bolt or pump with your free hand.

Bolt rifles are worked after every shot, the M12's pump is its foregrip, and the Garand takes an en-bloc clip.
Racking a loaded closed-bolt gun throws its live round out, and that round is spent.

**Pouch reload** (on by default): grip the pouch with the hand holding a gun, and it reloads at once.

**Grenades.** With the gun in your other hand, take one with the free hand from the grenade holster:
1. Hold the grip at the holster: the grenade is in your hand while you hold it (let go with the pin in and it goes back).
2. Press that hand's trigger once: the pin comes out and the fuse starts burning.
3. Let go of the grip in a throwing motion to throw.

A grenade in your gun hand works the same way: hold its grip, press its trigger once, let go to throw. The menu's
Hands tab can switch to the classic way (the pin, then a second pull to cook).

**Off-hand pistol.** Draw it with the free hand from a pistol holster; its trigger fires it. A squeeze at any holster
puts it back. With the pistol in your gun hand, the free hand draws its twin.

**Knife.** Draw it with the free hand from your lower back. Stab along the blade or slash across it. A squeeze at any
holster puts it back.

**Melee.** Swing the gun: its butt (or a bayonet, a pistol's grip) striking an enemy does the game's melee.

**Picking up.** Reach for a weapon on the ground (or a rack, or an ammo or grenade crate) and squeeze a free hand's grip
on it: you take it, swapped for the gun of its kind you carry. A light buzz tells you it's within reach.

**Recoil.** Each shot kicks the muzzle up in your hand, by the gun's own kick in the game (a K98 a lot, an SMG a little
per shot); the shots stay on your hand's line.

**Scopes.** Hold a scoped gun with both hands and bring the scope up to your eye: that eye looks through it. This
covers the Springfield, the G43, the StG44 and the M18. The zoom is realistic, or the game's, set in the menu.

**HUD on your wrist.** Look at your free wrist with the palm flat and face down:
- Health and the compass are on its left.
- Weapon, ammunition and grenades are on its right.
- Hit indicators, objectives and prompts stay in front of you.

Switch it to a panel in front of you in the menu's HUD tab.

## The in-headset menu

Hold the left menu button to open it. Or turn the off hand palm down, look at the wrist HUD and hold X (A when the gun
is in your left hand); while the menu is open, a tap of X closes it. The left stick moves and changes values, the
trigger or A selects, and B goes back or closes. Up from the first item reaches the tabs.

- **General**
  - Recentre (or hold both controllers to your eyes for 3 seconds)
  - World scale (higher = smaller world), Height (seated or standing), Reset world scale
  - The starting gun hand
  - Resolution: Auto (the default: what your headset software asks for, from the second start), Custom (the ini's), or a
    headset's own size (Quest 2 / 3S, Quest 3, Quest Pro, Pico 4, Index, Reverb G2, Vive Pro 2, Rift S, PS VR2, Bigscreen
    Beyond); applies at the next start. The game's own resolution setting doesn't apply in VR.
  - Frame pacing
  - Screen distance and Screen size: the flat screen for menus, cutscenes and the mission openings
  - Holster rings and Reload rings (off by default; near = when a hand comes close, or always)
- **Comfort**
  - Turning (smooth, snap 30 or 45 degrees), Move direction (where you look, or your body), Sticks (swap them).
    Turning round for real turns your soldier too: the compass and the way he walks follow where you look.
  - Room-scale walk (on by default): walk around your room and your soldier walks with you; walls stop him, and the
    view fades if you walk on into one
  - Vignette (none by default; light, strong): darkens the edges while the stick moves or turns you
  - Damage flash (on by default): the screen goes red when you're hit, as in the flat game
  - Firing shake (on by default): the view jolts with each shot, as in the flat game; off keeps the view steady
  - Seated (off by default): sit, then Recentre, and your seated head becomes standing height; on, physical crouch needs
    only a 25 cm lean
  - Physical crouch (off by default): crouch for real and the game crouches too, for low cover. Recentre standing first.
  - Parachute: stick (default) or hands -- hold both grips (the risers), pull one down to turn, both to slow, a quick hard
    pull of both to flare before landing
  - Perfect landing (off by default): every parachute landing is greased, however you flare
- **Weapons**
  - Gun fit (fit each gun to your hand and line up its aim), Red dot
  - Recoil (off, 50-200 %; 100 % = the game's own kick)
  - Scopes and Scope zoom
  - Physical melee
  - Hand grenades (classic grenades only: the gun hand's by pin and grip, or the game's)
  - Grab pickup (on by default)
  - Mounted MG42: head (default; your head raises and lowers it, the stick turns it) or hands (squeeze the gun hand's
    grip on the handle and push it as you would the real gun; let go and it stays; B gets you off)
  - Give all weapons
- **Reload**
  - Manual reload, Pouch reload, Magazine in pouch (on: with the gun's magazine out, a fresh one shows in the pouch)
  - Reload grip and Reload spots (per gun)
  - Rack ejects a round, and whether the ejected round is lost or kept
- **Hands**
  - Arms: full, forearms and hands, or hands only
  - Holsters and pouch (move, size, choose what each holds, show or hide each ring)
  - Grenades: simple (default; hold the grip, trigger once, let go to throw) or classic
  - Off-hand grenade (and, classic only, Grenade hold), Off-hand pistol, Off-hand knife and Knife grip
  - The free hand's pose
  - The hand point (the white dot), the foregrip and reload ring sizes
- **HUD**
  - Wrist or screen
  - When the wrist panels show
  - Their layout and backing
  - Wrist panels (move and size each)
  - Screen HUD (distance, size, height)

Your choices are saved in `%LOCALAPPDATA%\MOHAVR\MOHAVR.user.ini` and kept across updates.

## Settings (`MOHAVR.ini`, next to `MOHA.exe`)

Most things are in the menu. A few you may want to change in the ini:

| Setting | What it does |
|---|---|
| `Render.ResX` / `Render.ResY` | Rendering resolution when the menu's Resolution is Custom (2880x1620; also used on the very first start, before Auto has seen your headset). Lower it (for example 1920x1080) if the game stutters. |
| `HUD.Letterbox=1` | Keep the cutscenes' black bars (default `0`: hidden in VR). |
| `Weapon.StanceArms=game` | Let the game animate your arms and gun as you crouch or stand (default `idle`: they stay in your hands). |
| `Hands.ForegripBlend=12 12` | Two-handed aim as before 0.8.18: the gun stops following your other hand at once when it comes within 12 cm of the gun hand (default `5 12`: it eases over between 12 and 5 cm). |
| `Controls.UseDirection=body` | "Use" prompts that need you to face them (a demolition charge's spot) as before 0.8.19: they go by your soldier's heading, which only the stick turns (default `head`: they go by where you look, so turning round for real works). |
| `Controls.TurnWithHead=0` | Turning for real as before 0.8.20: only the stick turns your soldier, so after a real turn the compass and the game's "forward" stay where the stick left them (default `1`: your soldier turns with you, and the view doesn't move). |
| `Comfort.PlantTurn=1` | Planting a charge as before 0.8.19: the game turns your soldier, and the world round you, to face the charge as the plant starts (default `0`: the view stays where it is). |
| `Input.Controllers=0` | Play with an Xbox controller or mouse and keyboard instead of VR controllers. |
| `Camera.CinemaScreen=2` | Also show cutscenes on the flat screen (default `1`: menus only). |
| `Bridge.Mirror=2` | Put the monitor mirror in its own window (`0` turns it off). |
| `Controls.SprintToggle=0` | Hold the stick click to sprint instead of toggling. |

## Known issues

- **The mission loadout:** with a gun's list open, move with the left stick and pick with A. (The game's own list took
  the first input as the pick; the mod moves it for you. The keyboard still behaves as the game's.)

- **Mounted MG42s:** by default you aim a manned MG42 with your head (and turn it with the stick), as the flat game does;
  the menu's Weapons tab can switch it to your gun hand. It keeps the game's belt reload.

- **Left-handed:** with the gun in your left hand, turning round for real doesn't turn your soldier yet (the compass
  stays where the stick left it, as before 0.8.20). The stick turns him as always.
- **StG44:** working the cocking handle doesn't open the ejection port. The game's model has the bolt and the dust
  cover built into the gun's body, so only the handle and its rod move.
- **Wrist HUD:** the panels dim when the gun passes in front of them, but the off hand's own fingers can still show
  through.
- **Ejected rounds and objects:** a dropped magazine or an ejected round lands on a table or stops at a wall now; one
  held right against a wall can still show through it.
- **Levels:** the knife and the ejected rounds use other guns' models from the game, so they depend on what the level has
  loaded. Every mission loads with the mod; the StG44's and G43's rounds fall back to the K98's. Where no shotgun is
  loaded the M12 throws the game's spent shell, and where no MP40 is loaded the off-hand knife isn't drawn.

## Uninstall

Use Windows Settings > Apps > "MOHAVR", or run the uninstaller from the Start menu's MOHAVR folder (zip installs:
double-click `uninstall.cmd`). Uninstalling removes only MOHAVR's files and logs. Your saved in-headset settings stay in
`%LOCALAPPDATA%\MOHAVR`; delete that folder to remove them too.

## If something goes wrong

The mod writes `MOHAVR.log` and `MOHAVR-host.log` next to `MOHA.exe`. If the mod can't start VR, the game still runs
as a normal flat game, and the logs say why.

If a controller button does nothing, `MOHAVR-host.log` says which profile each hand was bound as
(`host: /user/hand/left bound as ...`). Under SteamVR, buttons can be rebound in SteamVR > Controller Bindings.

If the game crashes after a few minutes in a mission, check that `MOHAVR.log` says
`memory: MOHA.exe large address aware: yes`. If it says `no`, run setup again with the 4 GB option ticked.

## License

MOHAVR is free software under the GNU General Public License v3.0 (`LICENSE` in the source repository). Medal of Honor:
Airborne and its files belong to their owners; the mod ships none of them.
