// D118: the game running behind the user's windows, for tests ([Debug] Background=1; off in every shipped ini).
//
// Measured (work/research/tests/bg_meas1.ps1): out of the foreground the game goes on at full rate and takes game
// commands, but it lets go of the mouse (its ShowCursor count rises to 0, which the mod reads as "a menu is open": the
// view goes flat) and it reads no pad (FWindowsViewport's poll wants GetFocus() == its window). Its DirectInput keyboard
// and mouse are DISCL_FOREGROUND: they read nothing there, with or without this.
//
// With the switch the game is told it has the focus, and what it would then do to the user's desktop is taken away:
//   * GetFocus / GetForegroundWindow answer the game's window (once it exists);
//   * SetCursorPos, ClipCursor and SetCapture do nothing (in the foreground the game clips the cursor to its window and
//     recentres it every frame);
//   * GetCursorPos answers a spot of the window no menu item covers (pointer.cpp: the menus follow hover);
//   * the window is created and shown without being activated, and kept at the bottom of the z-order; SetFocus and
//     SetActiveWindow do nothing.
// Every swap is of an IAT slot that holds user32's own function (standing rule 4); one that doesn't is left and logged.
// A test of focus, the cursor or the game's pause must run in the foreground: this fakes all three.
#pragma once

#include <windows.h>

namespace mohavr {
struct Config;
}

namespace mohavr::background {

// With the other import hooks (the game's imports resolved). False: off, or nothing could be swapped.
bool Install(const Config& cfg);
bool On();
// The game's window (its class), or null. Any thread.
HWND GameWindow();
// Where the cursor is said to be while the mode is on (screen coordinates); false when off or no window.
bool ParkedCursor(POINT* p);

}  // namespace mohavr::background
