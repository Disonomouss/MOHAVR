"""Who has the foreground, and giving it back: the proof and the helper for the harness's background mode (D118).

    python tools/focus.py fg                          # the foreground window now: hwnd, pid, exe
    python tools/focus.py watch --out LOG [--seconds N] [--stop FILE]
    python tools/focus.py giveback HWND               # the foreground back to HWND; the game's windows to the bottom
    python tools/focus.py bottom                      # the game's and the host's windows to the bottom, not activated
    python tools/focus.py guard --stop FILE [--out LOG]   # while a background test runs (tools/harness.ps1 starts it)

guard remembers the last foreground window that is not ours; whenever one of ours takes the foreground (the game's
launcher, the EA app, the simulator's window as it opens) it gives the foreground straight back and sends the game's and
the host's windows to the bottom. It ends when FILE appears, when the game has come and gone, or after 2 hours.

watch samples every 25 ms and writes a line for every change of the foreground window, of the cursor's clip rectangle,
and for a jump of the cursor while the left button is up (a SetCursorPos by something: the user's own hand moves it in
small steps). It ends after N seconds, when FILE appears, or on Ctrl+C, with a summary: the time each of "ours" (MOHA.exe,
moha_setup.exe, MOHAVR-host.exe, EADesktop.exe, EALauncher.exe, EABackgroundService.exe) held the foreground, and the
clips. Exit code 0 = none of ours ever had the foreground and the cursor was never clipped; 1 otherwise.
"""
import argparse
import ctypes
import ctypes.wintypes as wt
import os
import sys
import time

u = ctypes.windll.user32
k = ctypes.windll.kernel32
u.GetForegroundWindow.restype = wt.HWND
u.GetWindowThreadProcessId.argtypes = [wt.HWND, ctypes.POINTER(wt.DWORD)]
u.GetWindowThreadProcessId.restype = wt.DWORD
k.OpenProcess.restype = wt.HANDLE
k.OpenProcess.argtypes = [wt.DWORD, wt.BOOL, wt.DWORD]
k.QueryFullProcessImageNameW.argtypes = [wt.HANDLE, wt.DWORD, wt.LPWSTR, ctypes.POINTER(wt.DWORD)]
k.CloseHandle.argtypes = [wt.HANDLE]
u.SetWindowPos.argtypes = [wt.HWND, wt.HWND, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, wt.UINT]
u.SetForegroundWindow.argtypes = [wt.HWND]
u.IsWindow.argtypes = [wt.HWND]
u.IsWindowVisible.argtypes = [wt.HWND]
u.AttachThreadInput.argtypes = [wt.DWORD, wt.DWORD, wt.BOOL]
u.GetAsyncKeyState.argtypes = [ctypes.c_int]

OURS = ('moha.exe', 'moha_setup.exe', 'mohavr-host.exe', 'eadesktop.exe', 'ealauncher.exe', 'eabackgroundservice.exe')
GAME = ('moha.exe', 'mohavr-host.exe')
HWND_BOTTOM = 1
SWP = 0x0001 | 0x0002 | 0x0010  # NOSIZE | NOMOVE | NOACTIVATE


def exe_of(pid):
    h = k.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
    if not h:
        return '?'
    buf = ctypes.create_unicode_buffer(520)
    n = wt.DWORD(520)
    ok = k.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(n))
    k.CloseHandle(h)
    return os.path.basename(buf.value) if ok else '?'


def describe(hwnd):
    if not hwnd:
        return 0, '(none)', ''
    pid = wt.DWORD(0)
    u.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
    t = ctypes.create_unicode_buffer(200)
    u.GetWindowTextW(hwnd, t, 200)
    return pid.value, exe_of(pid.value), t.value


def windows_of(names):
    out = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        if u.IsWindowVisible(h):
            pid, exe, title = describe(h)
            if exe.lower() in names:
                out.append((h, exe, title))
        return True

    u.EnumWindows(cb, 0)
    return out


def bottom():
    n = 0
    for h, exe, title in windows_of(GAME):
        if u.SetWindowPos(h, HWND_BOTTOM, 0, 0, 0, 0, SWP):
            n += 1
    return n


def giveback(hwnd):
    """The foreground to hwnd (AttachThreadInput lifts Windows' refusal, as tools/focus-game.ps1 does)."""
    if not u.IsWindow(hwnd):
        return False
    fg = u.GetForegroundWindow()
    if fg == hwnd:
        return True
    me = k.GetCurrentThreadId()
    other = u.GetWindowThreadProcessId(fg, None) if fg else 0
    if other and other != me:
        u.AttachThreadInput(me, other, True)
    u.SetForegroundWindow(hwnd)
    if other and other != me:
        u.AttachThreadInput(me, other, False)
    time.sleep(0.05)
    return u.GetForegroundWindow() == hwnd


def watch(out, seconds, stop):
    f = open(out, 'w', encoding='utf-8')
    t0 = time.time()

    def log(msg):
        line = '%8.3f %s %s' % (time.time() - t0, time.strftime('%H:%M:%S'), msg)
        f.write(line + '\n')
        f.flush()

    sw, sh = u.GetSystemMetrics(78), u.GetSystemMetrics(79)  # the virtual screen
    sx, sy = u.GetSystemMetrics(76), u.GetSystemMetrics(77)
    full = (sx, sy, sx + sw, sy + sh)
    last_fg, last_clip, last_pos = None, None, None
    held = {}
    clips = jumps = 0
    last_t = time.time()
    last_exe = ''
    log('watch: the virtual screen %s; ours = %s' % (full, ', '.join(OURS)))
    try:
        while True:
            now = time.time()
            if last_exe:
                held[last_exe] = held.get(last_exe, 0.0) + (now - last_t)
            last_t = now
            fg = u.GetForegroundWindow()
            if fg != last_fg:
                pid, exe, title = describe(fg)
                last_fg, last_exe = fg, exe.lower()
                mine = exe.lower() in OURS  # (another program's title is the user's business: not logged)
                log('foreground: %s pid %d hwnd 0x%X%s' % (exe, pid, fg or 0, ' "%s"   <-- OURS' % title[:60] if mine else ''))
            r = wt.RECT()
            u.GetClipCursor(ctypes.byref(r))
            clip = (r.left, r.top, r.right, r.bottom)
            if clip != last_clip:
                if last_clip is not None or clip != full:
                    is_full = clip == full
                    clips += 0 if is_full else 1
                    log('cursor clip: %s%s' % (clip, ' (the whole screen: free)' if is_full else '   <-- CLIPPED'))
                last_clip = clip
            p = wt.POINT()
            u.GetCursorPos(ctypes.byref(p))
            pos = (p.x, p.y)
            if last_pos and not (u.GetAsyncKeyState(1) & 0x8000):
                d = abs(pos[0] - last_pos[0]) + abs(pos[1] - last_pos[1])
                if d > 500:
                    jumps += 1
                    log('cursor jump: %s -> %s (%d px in one sample)' % (last_pos, pos, d))
            last_pos = pos
            if seconds and now - t0 >= seconds:
                break
            if stop and os.path.exists(stop):
                break
            time.sleep(0.025)
    except KeyboardInterrupt:
        pass
    ours = {e: s for e, s in held.items() if e in OURS and s > 0}
    log('summary: %.1f s watched; ours held the foreground: %s; cursor clipped %d time(s); cursor jumps %d' % (
        time.time() - t0, ', '.join('%s %.2f s' % (e, s) for e, s in sorted(ours.items())) or 'never', clips, jumps))
    f.close()
    return 1 if ours or clips else 0


def running(names):
    import subprocess
    try:
        out = subprocess.run(['tasklist', '/FO', 'CSV', '/NH'], capture_output=True, text=True, creationflags=0x08000000).stdout.lower()
    except OSError:
        return True
    return any('"%s"' % n in out for n in names)


def guard(out, stop):
    f = open(out, 'a', encoding='utf-8') if out else None
    t0 = time.time()

    def log(msg):
        if f:
            f.write('%s guard: %s\n' % (time.strftime('%H:%M:%S'), msg))
            f.flush()

    user = 0
    seen_game = False
    gone_since = 0.0
    last_bottom = last_alive = 0.0
    backs = 0
    log('started')
    while time.time() - t0 < 7200:
        now = time.time()
        if stop and os.path.exists(stop):
            break
        fg = u.GetForegroundWindow()
        pid, exe, title = describe(fg)
        if exe.lower() in OURS:
            ok = giveback(user) if user else False
            n = bottom()
            backs += 1
            log('%s ("%s") took the foreground -> %s; %d window(s) to the bottom' % (exe, title[:40], 'given back' if ok else 'NOT given back (no window to give it to)' if not user else 'NOT given back', n))
        elif fg:
            user = fg
        if now - last_bottom > 0.5:
            last_bottom = now
            bottom()
        if now - last_alive > 2.0:
            last_alive = now
            alive = running(('moha.exe', 'moha_setup.exe'))
            seen_game = seen_game or alive
            if alive:
                gone_since = 0.0
            elif seen_game:
                gone_since = gone_since or now
                if now - gone_since > 20:
                    break
            elif now - t0 > 180:
                break
        time.sleep(0.02)
    log('ended after %.0f s; the foreground given back %d time(s)' % (time.time() - t0, backs))
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd', choices=['fg', 'watch', 'giveback', 'bottom', 'guard'])
    ap.add_argument('hwnd', nargs='?')
    ap.add_argument('--out', default='focus-watch.log')
    ap.add_argument('--seconds', type=float, default=0)
    ap.add_argument('--stop', default='')
    a = ap.parse_args()
    if a.cmd == 'fg':
        h = u.GetForegroundWindow()
        pid, exe, title = describe(h)
        print('0x%X %d %s' % (h or 0, pid, exe))
        return 0
    if a.cmd == 'watch':
        return watch(a.out, a.seconds, a.stop)
    if a.cmd == 'guard':
        return guard(a.out if a.out != 'focus-watch.log' else '', a.stop)
    if a.cmd == 'bottom':
        print('%d window(s) sent to the bottom' % bottom())
        return 0
    h = int(a.hwnd, 0)
    ok = giveback(h)
    n = bottom()
    print('foreground %s 0x%X; %d game window(s) sent to the bottom' % ('back with' if ok else 'NOT given to', h, n))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
