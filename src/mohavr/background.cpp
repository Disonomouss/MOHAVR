// D118: the game running behind the user's windows, for tests. See background.hpp.
#include "background.hpp"

#include <cstring>

#include "addresses.hpp"
#include "config.hpp"
#include "log.hpp"
#include "patch.hpp"

namespace mohavr::background {
namespace {

bool g_on = false;
HWND g_hwnd = nullptr;

const wchar_t kClassW[] = L"LaunchUnrealUWindowsClient";

bool IsGameClass(HWND h) {
    wchar_t cls[64] = L"";
    return h && GetClassNameW(h, cls, 64) && lstrcmpW(cls, kClassW) == 0;
}

BOOL CALLBACK FindGame(HWND h, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsGameClass(h)) return TRUE;
    *reinterpret_cast<HWND*>(lp) = h;
    return FALSE;
}

// The real functions (user32's exports; the hooks call these, never the slots).
decltype(&::GetFocus)            g_GetFocus = nullptr;
decltype(&::GetForegroundWindow) g_GetForegroundWindow = nullptr;
decltype(&::SetCursorPos)        g_SetCursorPos = nullptr;
decltype(&::ClipCursor)          g_ClipCursor = nullptr;
decltype(&::SetCapture)          g_SetCapture = nullptr;
decltype(&::ShowWindow)          g_ShowWindow = nullptr;
decltype(&::SetWindowPos)        g_SetWindowPos = nullptr;
decltype(&::SetFocus)            g_SetFocus = nullptr;
decltype(&::SetActiveWindow)     g_SetActiveWindow = nullptr;
decltype(&::CreateWindowExW)     g_CreateWindowExW = nullptr;
decltype(&::CreateWindowExA)     g_CreateWindowExA = nullptr;

volatile LONG g_kept[4] = {};  // SetCursorPos, ClipCursor, SetCapture, activations: how many were held back

void Count(int i, const char* what) {
    const LONG n = InterlockedIncrement(&g_kept[i]);
    if (n == 1 || n == 1000 || n == 100000) MLOG("background: %s held back (%ld so far)", what, n);
}

HWND WINAPI Hook_GetFocus() {
    HWND h = GameWindow();
    return h ? h : g_GetFocus();
}

HWND WINAPI Hook_GetForegroundWindow() {
    HWND h = GameWindow();
    return h ? h : g_GetForegroundWindow();
}

BOOL WINAPI Hook_SetCursorPos(int, int) {
    Count(0, "SetCursorPos");
    return TRUE;
}

BOOL WINAPI Hook_ClipCursor(const RECT*) {
    Count(1, "ClipCursor");
    return TRUE;
}

HWND WINAPI Hook_SetCapture(HWND) {
    Count(2, "SetCapture");
    return nullptr;
}

HWND WINAPI Hook_SetFocus(HWND h) {
    Count(3, "SetFocus / SetActiveWindow");
    return h;
}

HWND WINAPI Hook_SetActiveWindow(HWND h) {
    Count(3, "SetFocus / SetActiveWindow");
    return h;
}

BOOL WINAPI Hook_ShowWindow(HWND h, int cmd) {
    if (!IsGameClass(h)) return g_ShowWindow(h, cmd);
    // Shown as asked, but not activated, and under everything else.
    int c = cmd;
    if (cmd == SW_SHOW || cmd == SW_SHOWNORMAL || cmd == SW_RESTORE || cmd == SW_SHOWDEFAULT || cmd == SW_SHOWMAXIMIZED) c = SW_SHOWNOACTIVATE;
    const BOOL r = g_ShowWindow(h, c);
    g_SetWindowPos(h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    MLOG("background: the game's window shown without activating (ShowWindow %d -> %d), at the bottom", cmd, c);
    return r;
}

BOOL WINAPI Hook_SetWindowPos(HWND h, HWND after, int x, int y, int cx, int cy, UINT flags) {
    if (!IsGameClass(h)) return g_SetWindowPos(h, after, x, y, cx, cy, flags);
    (void)after;
    return g_SetWindowPos(h, HWND_BOTTOM, x, y, cx, cy, (flags | SWP_NOACTIVATE) & ~static_cast<UINT>(SWP_NOZORDER));
}

HWND WINAPI Hook_CreateWindowExW(DWORD ex, LPCWSTR cls, LPCWSTR name, DWORD style, int x, int y, int w, int h, HWND parent,
                                 HMENU menu, HINSTANCE inst, LPVOID param) {
    const bool game = cls && HIWORD(reinterpret_cast<ULONG_PTR>(cls)) != 0 && lstrcmpW(cls, kClassW) == 0;
    if (game) {
        ex |= WS_EX_NOACTIVATE;
        style &= ~static_cast<DWORD>(WS_VISIBLE);
    }
    HWND r = g_CreateWindowExW(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    if (game) MLOG("background: the game's window created not to be activated (%p)", static_cast<void*>(r));
    return r;
}

HWND WINAPI Hook_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h, HWND parent,
                                 HMENU menu, HINSTANCE inst, LPVOID param) {
    const bool game = cls && HIWORD(reinterpret_cast<ULONG_PTR>(cls)) != 0 && lstrcmpA(cls, "LaunchUnrealUWindowsClient") == 0;
    if (game) {
        ex |= WS_EX_NOACTIVATE;
        style &= ~static_cast<DWORD>(WS_VISIBLE);
    }
    HWND r = g_CreateWindowExA(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    if (game) MLOG("background: the game's window created not to be activated (%p)", static_cast<void*>(r));
    return r;
}

// Swaps the game's IAT slot for `name` if it holds user32's export; `real` gets that export.
template <typename Fn>
bool Swap(std::uintptr_t slot, const char* name, Fn hook, Fn& real) {
    void* exp = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), name));
    if (!exp || !patch::BytesMatch(slot, reinterpret_cast<const std::uint8_t*>(&exp), sizeof(exp))) {
        MLOG("background: the game's %s slot (0x%08X) doesn't hold user32's -- left alone", name, static_cast<unsigned>(slot));
        return false;
    }
    real = reinterpret_cast<Fn>(exp);
    if (!patch::SwapPointer(slot, exp, reinterpret_cast<void*>(hook))) {
        MLOG("background: the %s swap failed -- left alone", name);
        real = nullptr;
        return false;
    }
    return true;
}

}  // namespace

bool On() { return g_on; }

HWND GameWindow() {
    HWND h = g_hwnd;
    if (h && IsWindow(h)) return h;
    h = nullptr;
    EnumWindows(FindGame, reinterpret_cast<LPARAM>(&h));
    g_hwnd = h;
    return h;
}

bool ParkedCursor(POINT* p) {
    if (!g_on || !p) return false;
    HWND h = GameWindow();
    RECT c{};
    if (!h || !GetClientRect(h, &c) || c.right <= 0) return false;
    // The bottom metal frame (1700 1000 of 1920x1080): no menu item there, on any menu (tools/harness.ps1 ParkCursor).
    POINT at{c.right * 1700 / 1920, c.bottom * 1000 / 1080};
    if (!ClientToScreen(h, &at)) return false;
    *p = at;
    return true;
}

bool Install(const Config& cfg) {
    if (!cfg.debugBackground) return false;
    int n = 0;
    // The window first: these must be in before the game makes it.
    n += Swap(addr::kIatCreateWindowExW, "CreateWindowExW", &Hook_CreateWindowExW, g_CreateWindowExW);
    n += Swap(addr::kIatCreateWindowExA, "CreateWindowExA", &Hook_CreateWindowExA, g_CreateWindowExA);
    // SetWindowPos before ShowWindow: the ShowWindow hook calls the real one.
    n += Swap(addr::kIatSetWindowPos, "SetWindowPos", &Hook_SetWindowPos, g_SetWindowPos);
    if (!g_SetWindowPos) g_SetWindowPos = &::SetWindowPos;
    n += Swap(addr::kIatShowWindow, "ShowWindow", &Hook_ShowWindow, g_ShowWindow);
    n += Swap(addr::kIatSetFocus, "SetFocus", &Hook_SetFocus, g_SetFocus);
    n += Swap(addr::kIatSetActiveWindow, "SetActiveWindow", &Hook_SetActiveWindow, g_SetActiveWindow);
    // The user's mouse: only if all three are held back may the game be told it has the focus.
    const bool mouse = Swap(addr::kIatSetCursorPos, "SetCursorPos", &Hook_SetCursorPos, g_SetCursorPos) &&
                       Swap(addr::kIatClipCursor, "ClipCursor", &Hook_ClipCursor, g_ClipCursor) &&
                       Swap(addr::kIatSetCapture, "SetCapture", &Hook_SetCapture, g_SetCapture);
    bool focus = false;
    if (mouse) {
        focus = Swap(addr::kIatGetFocus, "GetFocus", &Hook_GetFocus, g_GetFocus);
        focus = Swap(addr::kIatGetForegroundWindow, "GetForegroundWindow", &Hook_GetForegroundWindow, g_GetForegroundWindow) && focus;
    }
    g_on = mouse && focus;
    MLOG("background: [Debug] Background=1 -- %s (%d window swaps; the mouse %s; the focus %s). TESTS ONLY: the game is told "
         "it has the focus whatever window does", g_on ? "the game runs behind the user's windows" : "NOT in effect", n,
         mouse ? "held back" : "NOT held back", focus ? "answered" : "not answered");
    return g_on;
}

}  // namespace mohavr::background
