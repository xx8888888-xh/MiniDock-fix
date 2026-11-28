# MiniDock 2.7.5 — system tray fix

Source of [MiniDock](https://github.com/wang01116/MiniDock) 2.7.5 (pure C + Win32 + GDI+, MinGW-w64,
MIT) with a fix for the **system tray button** in the status bar / dock widget.

## What was wrong

`TrayOpen()` ran on the dock's UI thread and:

1. called `ShowWindow(Shell_TrayWnd, SW_SHOW)` — it force-shows the taskbar, which is the
   "clicking the up arrow raises the taskbar" symptom, and it overrides MiniDock's own
   auto-hide / permanently-hide setting;
2. sent `keybd_event(VK_LWIN …)` + `Enter` and then `Sleep(200)` + `Sleep(350)` inside the
   click handler, so the dock stopped pumping messages for over half a second; a Win key left
   logically down by a failed sequence makes the whole desktop behave as if a modifier is held;
3. fell back to `SendMessageW(ToolbarWindow32, TB_BUTTONCOUNT / TB_GETITEMRECT)` — a
   **synchronous cross-process message with no timeout** into Explorer's UI thread. When
   Explorer is busy (which is exactly the case while the tray is being re-laid-out) that call
   never returns and the dock hangs, and with an AppBar + mouse capture held the desktop looks
   frozen;
4. then teleported the cursor with `SetCursorPos` and injected a mouse click at that rect, so
   a stale rect clicked whatever happened to be under those pixels;
5. re-ran the whole gesture when the flyout was already open, which activated the first hidden
   icon and launched a random app.

## The fix

The element-picking mechanism is removed completely. There is no UIA lookup, no chevron search, no
focus change, no selection and no click of any shell element any more — the button does exactly two
things: reveal the taskbar, and hide it again about 15 s later.

* `TrayOpen()` only starts a worker thread (`TrayPeekWork`) with a re-entrancy guard, so the dock's
  message loop is never blocked and repeated clicks cannot stack reveals.
* The worker calls `ShowWindow(Shell_TrayWnd, SW_SHOWNA)` — revealed without activation — arms
  `TRAY_RESTORE_MS` (15 s) and hides it again when the countdown ends. Nothing else is touched.
* A taskbar that is already visible is left alone; the button never changes the user's setting.
* The scan tick respects `TrayPeekActive()`, so MiniDock does not hide the taskbar it just revealed
  (~400 ms tick) before the countdown finishes.
* No `SendInput`, `keybd_event`, `mouse_event`, `SetCursorPos` or cross-process `SendMessage` on this
  path at all, so no stray icon, window or app can be activated.

## Measured on the target machine (Windows 10 22H2, taskbar permanently hidden)

* `Shell_TrayWnd` is hidden, so the old `SW_SHOW` left the taskbar visible for good;
* UIA exposes no chevron button and only 16 taskbar buttons;
* `SendMessage(ToolbarWindow32, TB_GETITEMRECT)` returns nothing cross-process (the old fallback
  could not work and could write into Explorer's address space);
* Even a keyboard-only hand-off (Win+B, then Enter) still selects an element in the notification
  area before opening anything, which is why the whole selection step was dropped: revealing the
  taskbar for 15 s is predictable and cannot activate anything.

## Build and test

Everything is built on GitHub Actions (`.github/workflows/build.yml`, MinGW-w64), because the
target machine has no local toolchain. Both binaries are published as release assets:

* `MiniDock.exe` — the fixed application;
* `MiniDock-tray-test.exe` — an on-machine regression test that drives the real `TrayOpen()`
  and asserts: immediate return, no stacked reveals, the hidden taskbar is revealed and hides
  itself again ~15 s later, an already visible taskbar is left alone, **zero injected mouse or
  keyboard events**, the cursor never moves and no Windows key is left pressed.

```bat
build.bat          :: MiniDock.exe
gcc -O1 -o MiniDock-tray-test.exe tests\tray_open_test.c -lgdiplus -lole32 -loleaut32 ^
    -lshell32 -lshlwapi -luser32 -lgdi32 -lcomctl32 -lcomdlg32 -luuid -lwbemuuid ^
    -lurlmon -lversion -ldwmapi -ladvapi32 -lpsapi -luxtheme -liphlpapi -lwlanapi ^
    -limm32 -lwtsapi32 -lpowrprof -lmsimg32 -lwinmm -luiautomationcore
```
