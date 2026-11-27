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

`TrayOpen()` now only starts a worker thread (`TrayOpenWork`) with a re-entrancy guard, so the
dock's message loop is never blocked and repeated clicks cannot stack gestures.

* The flyout is opened with keys only — `SendInput` Win+B, a bounded wait, then Enter, with one
  retry. **Nothing is ever clicked**: the cursor is not moved and no mouse event is injected, so a
  stale toolbar rect can no longer activate whatever sits under those pixels.
* If UIPI refuses the stroke the Enter is never sent blindly, and `TrayKeyUpAll()` runs on every
  exit path.
* The taskbar is only revealed when MiniDock itself hid it (`taskHide == 2`) and, because it was
  hidden on purpose, it is put back automatically about 15 s after the panel was opened
  (`TRAY_RESTORE_MS`).
* No cross-process `SendMessage` at all, and no UIA click.

## Measured on the target machine (Windows 10 22H2, taskbar permanently hidden)

* `Shell_TrayWnd` is hidden, so the old `SW_SHOW` left the taskbar visible for good;
* UIA exposes no chevron button and only 16 taskbar buttons;
* `SendMessage(ToolbarWindow32, TB_GETITEMRECT)` returns nothing cross-process (the old fallback
  could not work and could write into Explorer's address space);
* Win+B needs ~500 ms before Enter — the old 200 ms gap failed and fell through to the click.
  With the longer, still bounded wait the flyout opens.

## Build and test

Everything is built on GitHub Actions (`.github/workflows/build.yml`, MinGW-w64), because the
target machine has no local toolchain. Both binaries are published as release assets:

* `MiniDock.exe` — the fixed application;
* `MiniDock-tray-test.exe` — an on-machine regression test that drives the real `TrayOpen()`
  and asserts: immediate return, no stacked gestures, the flyout opens, the cursor never moves,
  no Windows key left pressed, taskbar visibility unchanged.

```bat
build.bat          :: MiniDock.exe
gcc -O1 -o MiniDock-tray-test.exe tests\tray_open_test.c -lgdiplus -lole32 -loleaut32 ^
    -lshell32 -lshlwapi -luser32 -lgdi32 -lcomctl32 -lcomdlg32 -luuid -lwbemuuid ^
    -lurlmon -lversion -ldwmapi -ladvapi32 -lpsapi -luxtheme -liphlpapi -lwlanapi ^
    -limm32 -lwtsapi32 -lpowrprof -lmsimg32 -lwinmm -luiautomationcore
```
