<#
.SYNOPSIS
    Drive MOHA from scripts: launch windowed, detect screens, send keys, measure, quit, restore.

.DESCRIPTION
    The engine writes no log (ENGINE-NOTES 5c), so screen state comes from screenshots matched
    against reference crops (tools/screen_match.py, tools/harness-ref/checks.json) -- D9.

    Every launch backs up the player's Config\ and Saved\ first (tools/userdata.ps1, D8); `quit`
    restores them after the game has exited, verified byte-identical. The backup path lives in
    logs\harness-state.json, so a quit in a later call still restores the right one.

.EXAMPLE
    tools/harness.ps1 launch                 # backup, start via Steam windowed 1920x1080, wait for window
    tools/harness.ps1 cycle                  # launch -> gameplay (from the save) -> mem -> quit + restore
    tools/harness.ps1 to-gameplay            # from the main menu: Campaign -> Continue -> proven in gameplay
    tools/harness.ps1 ingame                 # Esc must open the pause menu (then Esc resumes)
    tools/harness.ps1 wait mainmenu 120      # block until the screen matches a named check
    tools/harness.ps1 wait-log 'regex' 60    # block until the mod's MOHAVR.log has a matching line
    tools/harness.ps1 state                  # which named check matches right now (or black / unknown)
    tools/harness.ps1 key enter              # focus game, press keys (tools/sendkey.ps1 names)
    tools/harness.ps1 shot name              # logs\shots\<time>-name.png
    tools/harness.ps1 mem                    # working set / private / virtual (2 GB limit)
    tools/harness.ps1 quit                   # WM_CLOSE (kill after 30 s), then restore user data
    tools/harness.ps1 restore                # restore only (e.g. after a crash)

    BACKGROUND MODE (D118): when the deployed MOHAVR.ini has [Debug] Background=1 (deploy with -Set 'Debug.Background=1'),
    every action works without the foreground, the keyboard or the mouse: the game's window is never activated
    (src/mohavr/background.cpp), screens come from the mod's own capture, the menus are driven through the virtual pad
    (tools/pad_cmd.py: `key enter` -> A, `esc` -> Start, the arrows -> the D-pad), gameplay is proven by the mod's log,
    and tools/focus.py guard gives the foreground back if the launcher or the simulator's window takes it. Tests of
    focus, the cursor or the pause, and the release check, stay in the foreground mode: background mode fakes the focus.
#>
[CmdletBinding()]
param(
    [Parameter(Position = 0)] [string] $Action = 'status',
    [Parameter(Position = 1)] [string] $Arg1,
    [Parameter(Position = 2)] [string] $Arg2,
    [int] $Width  = 1920,
    [int] $Height = 1080,
    [switch] $Fullscreen,  # exclusive fullscreen instead of windowed (device-loss tests; takes over the screen)
    [string[]] $ExtraArgs = @()  # launch: more game arguments (a map to start in, e.g. Hus_M1_P: the memory tests)
)

$ErrorActionPreference = 'Stop'

$Root      = Split-Path $PSScriptRoot -Parent
$Logs      = Join-Path $Root 'logs'
$Shots     = Join-Path $Logs 'shots'
$StatePath = Join-Path $Logs 'harness-state.json'
$SteamExe  = 'C:\Program Files (x86)\Steam\steam.exe'
$AppId     = 24840
$SteamCooldownSec = 20      # after a KILL, so Steam stops thinking the game still runs
New-Item -ItemType Directory -Force $Shots | Out-Null

if (-not ('MohaHarness.Win' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace MohaHarness {
public static class Win {
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
    delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, System.Text.StringBuilder s, int n);
    // The game's own window, by class. Process.MainWindowHandle is NOT reliable: with OpenXR on,
    // the simulator's preview window lives in the same process and can be picked instead.
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [StructLayout(LayoutKind.Sequential)] public struct PT { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref PT p);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    // Park the cursor at a client-area point (1920x1080 client coordinates) that no menu item covers:
    // MOHA's menus follow mouse hover, so a cursor left over an item steals keyboard navigation.
    public static void ParkCursor(IntPtr hwnd, int cx, int cy) {
        SetProcessDPIAware();
        PT p; p.X = cx; p.Y = cy;
        ClientToScreen(hwnd, ref p);
        SetCursorPos(p.X, p.Y);
    }
    public static IntPtr FindGameWindow(uint pid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p != pid) return true;
            var c = new System.Text.StringBuilder(64); GetClassNameW(h, c, 64);
            if (c.ToString() == "LaunchUnrealUWindowsClient") { found = h; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}}
'@
}

function Get-Moha { Get-Process MOHA -ErrorAction SilentlyContinue | Select-Object -First 1 }

if (-not ('MohaHarness.Launcher' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace MohaHarness {
public static class Launcher {
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowExW(IntPtr p, IntPtr after, string c, string t);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
    // D58: the EA app starts the game through moha_setup.exe's dialog ("Medal of Honor Airborne(tm) Setup"): Play, then OK
    // on its "settings above the defaults" warning (same title). Posts BM_CLICK to whichever is up; true if one was.
    public static bool ClickThrough() {
        bool clicked = false;
        IntPtr d = IntPtr.Zero;
        while ((d = FindWindowExW(IntPtr.Zero, d, "#32770", "Medal of Honor Airborne(tm) Setup")) != IntPtr.Zero) {
            foreach (var label in new[] { "OK", "Play" }) {
                IntPtr b = FindWindowExW(d, IntPtr.Zero, "Button", label);
                if (b != IntPtr.Zero) { PostMessageW(b, 0xF5, IntPtr.Zero, IntPtr.Zero); clicked = true; break; }
            }
        }
        return clicked;
    }
}}
'@
}

# D58: the EA app's game -- the MOHA.exe started first only hands over to the EA app (which runs moha_setup.exe, whose Play
# starts "MOHA.exe -no_launcher"); that second process is the game.
function Wait-EAGame([int] $timeout) {
    $t0 = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt $timeout) {
        if ([MohaHarness.Launcher]::ClickThrough()) { Write-Host '  clicked through the game''s launcher (moha_setup.exe)' }
        $g = Get-CimInstance Win32_Process -Filter "Name='MOHA.exe'" | Where-Object { $_.CommandLine -match '-no_launcher' } | Select-Object -First 1
        if ($g) { return Get-Process -Id $g.ProcessId -ErrorAction SilentlyContinue }
        Start-Sleep -Milliseconds 500
    }
    return $null
}

function Save-State($s) { $s | ConvertTo-Json | Set-Content -Encoding utf8 $StatePath }
function Load-State { if (Test-Path $StatePath) { Get-Content $StatePath -Raw | ConvertFrom-Json } }

if (-not ('MohaHarness.Client' -as [type])) {
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Runtime.InteropServices;
namespace MohaHarness {
public static class Client {
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int L, T, R, B; }
    [StructLayout(LayoutKind.Sequential)] struct POINT { public int X, Y; }
    [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] static extern bool ClientToScreen(IntPtr h, ref POINT p);
    // Copies the window's client area from the SCREEN (the window must be in front). Needed when
    // the game presents through DXGI (D3D9On12): PrintWindow then returns a blank white image.
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    public static void Save(IntPtr hwnd, string path) {
        SetProcessDPIAware();   // physical pixels, whatever the desktop scaling is
        RECT r; GetClientRect(hwnd, out r);
        POINT p = new POINT(); ClientToScreen(hwnd, ref p);
        using (var bmp = new Bitmap(r.R - r.L, r.B - r.T))
        using (var g = Graphics.FromImage(bmp)) {
            g.CopyFromScreen(p.X, p.Y, 0, 0, bmp.Size);
            bmp.Save(path, System.Drawing.Imaging.ImageFormat.Png);
        }
    }
}}
'@
}

$ModCapture = Join-Path $env:TEMP 'MOHAVR\capture.bmp'

# Preferred when the mod is loaded: it copies the backbuffer itself (src/mohavr/frame_capture),
# which works even when the window shows nothing (D3D9On12, VR). Returns $false if unavailable.
function Get-ModCapture([string] $out) {
    try { $ev = [System.Threading.EventWaitHandle]::OpenExisting('Local\MOHAVR_Capture') } catch { return $false }
    $before = if (Test-Path $ModCapture) { (Get-Item $ModCapture).LastWriteTimeUtc } else { [datetime]::MinValue }
    [void]$ev.Set(); $ev.Dispose()
    $t0 = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt 3) {
        if ((Test-Path $ModCapture) -and (Get-Item $ModCapture).LastWriteTimeUtc -gt $before) {
            python -c "from PIL import Image; Image.open(r'$ModCapture').convert('RGB').save(r'$out')"
            return $true
        }
        Start-Sleep -Milliseconds 50
    }
    return $false
}

function Take-Shot([string] $name = 'shot') {
    $out = Join-Path $Shots ('{0}-{1}.png' -f (Get-Date -Format 'HHmmss'), $name)
    if (Get-ModCapture $out) { return $out }
    if ($Background) { return $null }   # D118: never the screen, never the foreground (no capture yet: the game is starting)
    & (Join-Path $PSScriptRoot 'capture-window.ps1') -Title 'Medal of Honor Airborne' -Out $out -ClientOnly 6>$null | Out-Null
    # A uniform image means PrintWindow could not read the swapchain (DXGI flip under 9On12):
    # fall back to the on-screen pixels of the client area.
    $std = [double](python -c "from PIL import Image; import numpy as np; print(np.asarray(Image.open(r'$out').convert('L'),dtype=float).std())")
    if ($std -lt 0.5) {
        $p = Get-Moha
        if ($p) {
            & (Join-Path $PSScriptRoot 'focus-game.ps1') 6>$null | Out-Null
            Start-Sleep -Milliseconds 150
            [MohaHarness.Client]::Save([MohaHarness.Win]::FindGameWindow([uint32]$p.Id), $out)
        }
    }
    $out
}

function Get-ScreenState([string] $shot) {
    if (-not $shot) { return 'unknown' }
    $lines = python (Join-Path $PSScriptRoot 'screen_match.py') $shot
    ($lines | Select-String '^state: (.+)$').Matches[0].Groups[1].Value
}

function Wait-State([string] $want, [int] $timeout) {
    $t0 = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt $timeout) {
        if (-not (Get-Moha)) { throw "MOHA exited while waiting for '$want'" }
        $shot = Take-Shot 'wait'
        $st = Get-ScreenState $shot
        if ($shot) { Remove-Item $shot }
        if ($st -eq $want) { Write-Host ("  state '{0}' after {1:N0}s" -f $want, ((Get-Date) - $t0).TotalSeconds); return $true }
        Start-Sleep -Seconds 1
    }
    $last = Take-Shot "timeout-$want"
    Write-Host "  TIMEOUT waiting for '$want' ($timeout s); last screen: $last"
    return $false
}

# D118: the keys the harness uses, as the virtual pad's buttons (the host plays them: no window needs the focus).
$PadForKey = @{ enter = 'a'; esc = 'start'; up = 'up'; down = 'down'; left = 'left'; right = 'right'; back = 'b' }
function Send-Pad([string] $buttons, [double] $dur = 0.15) {
    python (Join-Path $PSScriptRoot 'pad_cmd.py') --buttons $buttons --dur $dur | Out-Null
}

function Send-Keys([string] $keys) {
    if ($Background) {
        foreach ($k in ($keys -split ',')) {
            if (-not $PadForKey.ContainsKey($k)) { throw "background mode has no pad button for the key '$k' (enter esc up down left right back)" }
            Send-Pad $PadForKey[$k]
            Start-Sleep -Milliseconds 600
        }
        return
    }
    & (Join-Path $PSScriptRoot 'focus-game.ps1') 6>$null | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'could not focus MOHA' }
    & (Join-Path $PSScriptRoot 'sendkey.ps1') ($keys -split ',') -GapMs 600 6>$null | Out-Null
}

# Brightest pixel of a menu row: 255 = highlighted item (measured on both menus).
function Get-RowMax([string] $shot, [int] $y, [int] $x0, [int] $x1) {
    [double](python -c "from PIL import Image; import numpy as np; a=np.asarray(Image.open(r'$shot').convert('L'),dtype=float); print(a[$($y-22):$($y+22),$($x0):$($x1)].max())")
}

# Gameplay has no fixed-crop signature (the HUD is translucent over a moving world), so prove
# it actively: Esc must open the pause menu. Esc again resumes. Only call when not in a menu.
function Test-InGame {
    Send-Keys 'esc'
    Start-Sleep -Milliseconds 1500
    $shot = Take-Shot 'probe'
    $st = Get-ScreenState $shot
    if ($shot) { Remove-Item $shot }
    if ($st -eq 'pausemenu') { Send-Keys 'esc'; Start-Sleep -Milliseconds 1000; return $true }
    return $false
}

function Invoke-ToGameplay {
    if (-not (Wait-State 'mainmenu' 150)) { throw 'main menu not reached' }
    # Cursor onto the bottom metal frame (no menu item there, on either menu) -- hover beats keys.
    $p = Get-Moha
    # (D118: in background mode the mod answers the game's GetCursorPos with that spot; the real cursor is the user's.)
    if ($p -and -not $Background) { [MohaHarness.Win]::ParkCursor([MohaHarness.Win]::FindGameWindow([uint32]$p.Id), 1700, 1000) }
    Send-Keys 'enter'                                   # Campaign is highlighted by default
    if (-not (Wait-State 'campaignmenu' 20)) { throw 'campaign menu not reached' }
    Send-Keys 'down'                                    # New -> Continue
    Start-Sleep -Milliseconds 700
    $shot = Take-Shot 'continue-check'
    if (-not $shot) { throw 'no capture from the mod for the Continue check' }
    $hl = Get-RowMax $shot 293 380 630
    Remove-Item $shot
    if ($hl -lt 240) { throw "Continue is not highlighted (row max $hl) -- refusing to press Enter" }
    $t0 = Get-Date
    if ($Background) {
        # D118: no Esc probe (it would need the pause menu and back); the mod's log says when the view is the player's own,
        # head-tracked, with no menu up -- a line written after Continue was pressed.
        $seen = @(Select-String -Path $ModLog -Pattern 'cinema: off -- stereo, head-tracked' -CaseSensitive).Count
        Send-Keys 'enter'
        while (((Get-Date) - $t0).TotalSeconds -lt 120) {
            Start-Sleep -Seconds 1
            if (-not (Get-Moha)) { throw 'MOHA exited while loading' }
            if (@(Select-String -Path $ModLog -Pattern 'cinema: off -- stereo, head-tracked' -CaseSensitive).Count -gt $seen) {
                Write-Host ("  in gameplay {0:N0}s after Continue (the mod's log: the view head-tracked, no menu)" -f ((Get-Date) - $t0).TotalSeconds); return
            }
        }
        throw 'gameplay not reached within 120 s (no "cinema: off" line in the mod''s log after Continue)'
    }
    Send-Keys 'enter'
    # Loading is black, then gameplay. Probe with Esc only once the screen is neither black nor a menu.
    while (((Get-Date) - $t0).TotalSeconds -lt 120) {
        Start-Sleep -Seconds 2
        $shot = Take-Shot 'loading'; $st = Get-ScreenState $shot; Remove-Item $shot
        if ($st -eq 'unknown' -and (Test-InGame)) {
            Write-Host ("  in gameplay {0:N0}s after Continue" -f ((Get-Date) - $t0).TotalSeconds); return
        }
    }
    $last = Take-Shot 'timeout-gameplay'
    throw "gameplay not reached within 120 s; last screen $last"
}

$GameDir = (Get-Content (Join-Path $PSScriptRoot 'gamedir.txt') | Where-Object { $_ -and $_ -notmatch '^\s*#' } | Select-Object -First 1).Trim()
if ($env:MOHAVR_GAMEDIR) { $GameDir = $env:MOHAVR_GAMEDIR }
$GameBin = Join-Path $GameDir 'UnrealEngine3\Binaries'
# D58: the EA app's copy is started directly (its Activation.dll asks the running EA app); Steam's through Steam.
$IsEA    = Test-Path (Join-Path $GameBin 'Core\Activation.dll')
$ModLog  = Join-Path $GameBin 'MOHAVR.log'
# D118: background mode is the deployed ini's [Debug] Background=1 (one switch for the mod and the harness).
$DeployedIni = Join-Path $GameBin 'MOHAVR.ini'
$Background  = (Test-Path $DeployedIni) -and ((Get-Content $DeployedIni -Raw) -match '(?m)^Background=1\s*$')
$GuardStop   = Join-Path $env:TEMP 'MOHAVR\focus-guard.stop'

# Waits for a line in the mod's own log (D9: once the mod exists, progress comes from its log).
function Wait-Log([string] $pattern, [int] $timeout) {
    $t0 = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt $timeout) {
        if (Test-Path $ModLog) {
            $hit = Select-String -Path $ModLog -Pattern $pattern -CaseSensitive | Select-Object -First 1
            if ($hit) { Write-Host ("  log after {0:N1}s: {1}" -f ((Get-Date) - $t0).TotalSeconds, $hit.Line); return $true }
        }
        Start-Sleep -Milliseconds 250
    }
    Write-Host "  TIMEOUT waiting for log /$pattern/ ($timeout s)"
    return $false
}

# Lessons 1: keep a copy of every log before the next launch can rotate it away.
function Save-ModLog {
    # The host (D10) follows the game out; give it a moment, then make sure it's gone.
    $h = Get-Process MOHAVR-host -ErrorAction SilentlyContinue
    if ($h) {
        # (WaitForExit can throw "Access is denied" on a host that is exiting: poll instead)
        $t0 = Get-Date
        while ((Get-Process -Id $h.Id -ErrorAction SilentlyContinue) -and ((Get-Date) - $t0).TotalSeconds -lt 10) { Start-Sleep -Milliseconds 250 }
        if (Get-Process -Id $h.Id -ErrorAction SilentlyContinue) { Write-Host '  MOHAVR-host still running 10 s after the game -> killing'; Stop-Process -Id $h.Id -Force }
    }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    New-Item -ItemType Directory -Force (Join-Path $Logs 'modlogs') | Out-Null
    if (Test-Path $ModLog) {
        $dest = Join-Path $Logs "modlogs\$stamp-run.log"
        Copy-Item $ModLog $dest
        Write-Host "  mod log kept: $dest"
    }
    $hostLog = Join-Path $GameBin 'MOHAVR-host.log'
    if (Test-Path $hostLog) { Copy-Item $hostLog (Join-Path $Logs "modlogs\$stamp-host.log"); Write-Host "  host log kept: logs\modlogs\$stamp-host.log" }
}

function Restore-UserData {
    $s = Load-State
    if (-not $s -or -not $s.backup) { Write-Host 'no backup recorded in harness-state.json'; return }
    if ($s.restored) { Write-Host "already restored from $($s.backup)"; return }
    & (Join-Path $PSScriptRoot 'userdata.ps1') restore -From $s.backup
    $s.restored = $true; Save-State $s
}

switch ($Action) {
    'launch' {
        if (Get-Moha) { throw 'MOHA is already running' }
        $s = Load-State
        if ($s -and -not $s.restored) { throw "previous run's backup $($s.backup) was never restored -- run 'restore' first" }
        $backup = (& (Join-Path $PSScriptRoot 'userdata.ps1') backup | Select-Object -Last 1)
        Save-State ([pscustomobject]@{ backup = $backup; restored = $false; launched = (Get-Date).ToString('o'); pid = 0 })
        $mode = if ($Fullscreen) { '-fullscreen' } else { '-windowed' }
        if ($Background) {
            if ($Fullscreen) { throw 'background mode is windowed only' }
            New-Item -ItemType Directory -Force (Split-Path $GuardStop) | Out-Null
            Remove-Item $GuardStop -ErrorAction SilentlyContinue
            Start-Process python -ArgumentList ('"{0}"' -f (Join-Path $PSScriptRoot 'focus.py')), 'guard', '--stop', ('"{0}"' -f $GuardStop), '--out', ('"{0}"' -f (Join-Path $Logs 'focus-guard.log')) -WindowStyle Hidden
            Write-Host '  background mode: the game stays behind your windows (logs\focus-guard.log)'
        }
        if ($IsEA) { Start-Process (Join-Path $GameBin 'MOHA.exe') -WorkingDirectory $GameBin -ArgumentList (@($ExtraArgs) + @($mode, "ResX=$Width", "ResY=$Height", '-log')) }
        else { & $SteamExe -applaunch $AppId @ExtraArgs $mode "ResX=$Width" "ResY=$Height" -log }
        $t0 = Get-Date; $p = $null
        if ($IsEA) { $p = Wait-EAGame 90 }
        while (-not $p -and ((Get-Date) - $t0).TotalSeconds -lt 90) { Start-Sleep -Milliseconds 500; $p = Get-Moha }
        if (-not $p) { throw 'MOHA did not start within 90 s (Steam dialog?) -- user data NOT touched, run restore anyway' }
        while (((Get-Date) - $t0).TotalSeconds -lt 120) {
            if ([MohaHarness.Win]::FindGameWindow([uint32]$p.Id) -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 500
        }
        $s = Load-State; $s.pid = $p.Id; Save-State $s
        Write-Host ("launched pid {0}, window up after {1:N1}s" -f $p.Id, ((Get-Date) - $t0).TotalSeconds)
    }

    'wait' {
        $timeout = if ($Arg2) { [int]$Arg2 } else { 120 }
        if (Wait-State $Arg1 $timeout) { exit 0 } else { exit 1 }
    }

    'ingame' { if (Test-InGame) { 'in gameplay (pause menu opened and closed)'; exit 0 } else { 'NOT in gameplay'; exit 1 } }

    'to-gameplay' { Invoke-ToGameplay }

    'cycle' {
        # M0 acceptance: cold start -> live gameplay -> out, unattended, user data restored.
        $t0 = Get-Date
        try {
            & $PSCommandPath launch
            Invoke-ToGameplay
            & $PSCommandPath mem
            Take-Shot 'cycle-gameplay' | Out-Null
            $ok = $true
        } catch { Write-Host "CYCLE FAILED: $($_.Exception.Message)"; $ok = $false }
        finally { & $PSCommandPath quit }
        Write-Host ("cycle {0} in {1:N0}s" -f $(if ($ok) { 'OK' } else { 'FAILED' }), ((Get-Date) - $t0).TotalSeconds)
        if (-not $ok) { exit 1 }
    }

    'state' {
        $shot = Take-Shot 'state'
        if (-not $shot) { Write-Host 'state: unknown (no capture from the mod)' }
        else { python (Join-Path $PSScriptRoot 'screen_match.py') $shot; Write-Host $shot }
    }

    'shot'  { Take-Shot ($(if ($Arg1) { $Arg1 } else { 'shot' })) }

    'key' { Send-Keys $Arg1 }

    'mem' {
        $p = Get-Moha; if (-not $p) { throw 'MOHA is not running' }
        '{0:N0} MB working set, {1:N0} MB private, {2:N0} MB virtual (of 2048)' -f ($p.WorkingSet64/1MB), ($p.PrivateMemorySize64/1MB), ($p.VirtualMemorySize64/1MB)
    }

    'quit' {
        $p = Get-Moha
        if ($p) {
            $hwnd = [MohaHarness.Win]::FindGameWindow([uint32]$p.Id)
            if ($hwnd -eq [IntPtr]::Zero) { Write-Host 'game window not found' }
            else { [void][MohaHarness.Win]::PostMessageW($hwnd, 0x10, [IntPtr]::Zero, [IntPtr]::Zero) }
            $t0 = Get-Date
            while (-not $p.HasExited -and ((Get-Date) - $t0).TotalSeconds -lt 30) { Start-Sleep -Milliseconds 500; $p.Refresh() }
            if ($p.HasExited) { Write-Host ("closed cleanly in {0:N1}s" -f ((Get-Date) - $t0).TotalSeconds) }
            else {
                Write-Host 'no exit after WM_CLOSE in 30 s -> killing'
                Stop-Process -Id $p.Id -Force; Start-Sleep -Seconds $SteamCooldownSec
            }
        } else { Write-Host 'MOHA not running' }
        if ($Background -or (Test-Path (Split-Path $GuardStop))) { Set-Content -Path $GuardStop -Value 'stop' -ErrorAction SilentlyContinue }
        Save-ModLog
        Restore-UserData
    }

    'alttab' {
        if ($Background) { throw 'alttab is a focus test: run it in the foreground mode (deploy without Debug.Background)' }
        # What a player's alt-tab does to a fullscreen game: lose focus/minimise, then come back.
        $p = Get-Moha; if (-not $p) { throw 'MOHA is not running' }
        $hwnd = [MohaHarness.Win]::FindGameWindow([uint32]$p.Id)
        [void][MohaHarness.Win]::ShowWindow($hwnd, 6)   # SW_MINIMIZE
        $away = if ($Arg1) { [int]$Arg1 } else { 4 }
        Write-Host "  game minimised for $away s"
        Start-Sleep -Seconds $away
        & (Join-Path $PSScriptRoot 'focus-game.ps1') 6>$null | Out-Null
        Write-Host "  game restored (focus exit $LASTEXITCODE)"
    }

    'wait-log' {
        $timeout = if ($Arg2) { [int]$Arg2 } else { 60 }
        if (Wait-Log $Arg1 $timeout) { exit 0 } else { exit 1 }
    }

    'restore' { if (Get-Moha) { throw 'quit the game first' }; Restore-UserData }

    'status' {
        $p = Get-Moha
        if ($p) { "running pid $($p.Id)"; & $PSCommandPath mem } else { 'not running' }
        $s = Load-State; if ($s) { "last backup $($s.backup), restored=$($s.restored)" }
    }

    default { throw "unknown action '$Action'" }
}
