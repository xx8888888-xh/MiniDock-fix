/* On-machine regression test for the system-tray button (TrayOpen).
 *
 * The button must do exactly two things: bring the taskbar back, and hide it again about 15 s
 * later. Everything else the old implementation did is gone, and this test proves it:
 *   1. the caller returns immediately (the dock UI thread is never blocked),
 *   2. repeated clicks are ignored instead of stacking work,
 *   3. a taskbar MiniDock hid is revealed,
 *   4. it stays up for the countdown and goes away on its own,
 *   5. not a single key or mouse event is injected (no element is selected or clicked),
 *   6. the cursor is not moved and no Windows key is left pressed,
 *   7. a taskbar that is already visible is left alone.
 *
 * Build (MinGW-w64, console):
 *   gcc -O1 -o MiniDock-tray-test.exe tests/tray_open_test.c modules/battery_health/battery_health.c \
 *       -lgdiplus -lole32 -loleaut32 -lshell32 -lshlwapi -luser32 -lgdi32 -lcomctl32 -lcomdlg32 \
 *       -luuid -lwbemuuid -lurlmon -lversion -ldwmapi -ladvapi32 -lpsapi -luxtheme -liphlpapi \
 *       -lwlanapi -lbthprops -limm32 -lwtsapi32 -lpowrprof -lmsimg32 -lwinmm -luiautomationcore
 */
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#define COBJMACROS
#include <stdio.h>
#include "../minidock.c"

static int fails;
static void Check(BOOL ok, const char *label) {
    printf("%s %s\n", ok ? "[ok]" : "[FAIL]", label);
    if (!ok) fails++;
}

/* Any input the old code injected shows up here as an injected event. */
static volatile LONG g_injectedMouse, g_injectedKeys, g_userMoves;
static HHOOK g_mouseHook, g_keyHook;

static LRESULT CALLBACK LlMouseProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION) {
        MSLLHOOKSTRUCT *m = (MSLLHOOKSTRUCT *)l;
        if (m->flags & LLMHF_INJECTED) InterlockedIncrement(&g_injectedMouse);
        else if (w == WM_MOUSEMOVE) InterlockedIncrement(&g_userMoves);   /* the human at the keyboard */
    }
    return CallNextHookEx(g_mouseHook, code, w, l);
}
static LRESULT CALLBACK LlKeyProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION) {
        KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)l;
        if (k->flags & LLKHF_INJECTED) InterlockedIncrement(&g_injectedKeys);
    }
    return CallNextHookEx(g_keyHook, code, w, l);
}

/* Low-level hooks need a pumped message queue, so every wait drains messages. */
static void PumpWait(DWORD ms) {
    DWORD end = GetTickCount() + ms;
    MSG m;
    do {
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(10);
    } while ((int)(end - GetTickCount()) > 0);
}

static BOOL SamePoint(POINT a, POINT b) { return a.x == b.x && a.y == b.y; }

int main(void) {
    g_inst = GetModuleHandleW(NULL);
    g_dpi = g_dpiCfg = 96;
    DefaultCfg();

    HWND st = FindWindowW(L"Shell_TrayWnd", NULL);
    BOOL visibleBefore = st && IsWindowVisible(st);
    /* Match the user's real setting: a hidden taskbar means MiniDock hid it (taskHide == 2). */
    cfg.taskHide = visibleBefore ? 0 : 2;
    printf("taskbar=%p visibleBefore=%d taskHide=%d\n", (void *)st, (int)visibleBefore, cfg.taskHide);
    if (!st) { printf("RESULT: FAIL (no taskbar window)\n"); return 1; }

    POINT curBefore;
    GetCursorPos(&curBefore);

    g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, LlMouseProc, GetModuleHandleW(NULL), 0);
    g_keyHook = SetWindowsHookExW(WH_KEYBOARD_LL, LlKeyProc, GetModuleHandleW(NULL), 0);
    Check(g_mouseHook != NULL, "install the injected-mouse watchdog hook");
    Check(g_keyHook != NULL, "install the injected-keyboard watchdog hook");

    DWORD t0 = GetTickCount();
    TrayOpen();
    DWORD callMs = GetTickCount() - t0;
    printf("TrayOpen returned after %lu ms\n", (unsigned long)callMs);
    Check(callMs < 50, "TrayOpen returns immediately (dock UI thread is not blocked)");

    DWORD t1 = GetTickCount();
    for (int i = 0; i < 5; i++) TrayOpen();
    DWORD repeatMs = GetTickCount() - t1;
    printf("5 more TrayOpen calls took %lu ms\n", (unsigned long)repeatMs);
    Check(repeatMs < 50, "repeated clicks are ignored while one reveal runs");

    if (!visibleBefore) {
        /* the taskbar must come back quickly, without any interaction */
        DWORD tShow = GetTickCount();
        BOOL shown = FALSE;
        while (GetTickCount() - tShow < 3000) {
            PumpWait(20);
            if (IsWindowVisible(st)) { shown = TRUE; break; }
        }
        printf("taskbar revealed after %lu ms\n", (unsigned long)(GetTickCount() - tShow));
        Check(shown, "a taskbar MiniDock hid is revealed");

        /* ... and still be there in the middle of the countdown */
        PumpWait(10000);
        printf("at +10 s: taskbar visible=%d\n", (int)(IsWindowVisible(st) != FALSE));
        Check(IsWindowVisible(st) != FALSE, "the revealed taskbar stays up during the countdown");

        /* ... then go away on its own, about 15 s after the click */
        DWORD t2 = GetTickCount();
        BOOL restored = FALSE;
        while (GetTickCount() - t2 < 12000) {
            PumpWait(100);
            if (!IsWindowVisible(st)) { restored = TRUE; break; }
        }
        DWORD sinceClick = GetTickCount() - t0;
        printf("taskbar hidden again %lu ms after the click\n", (unsigned long)sinceClick);
        Check(restored, "the revealed taskbar hides itself again");
        Check(sinceClick >= 13000 && sinceClick <= 19000, "the countdown is about 15 s");
    } else {
        PumpWait(3000);
        printf("visible taskbar kept: %d\n", (int)(IsWindowVisible(st) != FALSE));
        Check(IsWindowVisible(st) != FALSE, "an already visible taskbar is left alone");
    }

    printf("injected mouse events: %ld, injected key events: %ld\n",
           (long)g_injectedMouse, (long)g_injectedKeys);
    Check(g_injectedMouse == 0, "no mouse event is injected (nothing is clicked)");
    Check(g_injectedKeys == 0, "no key event is injected (nothing is selected)");

    POINT curAfter;
    GetCursorPos(&curAfter);
    /* Only meaningful when nobody touched the mouse during the run: a real hand moving the pointer
       is not a bug. Injected events are already counted above. */
    if (g_userMoves == 0)
        Check(SamePoint(curBefore, curAfter), "the cursor is not moved");
    else
        printf("[skip] the cursor check: %ld real mouse move(s) happened during the run\n", (long)g_userMoves);
    Check(!(GetAsyncKeyState(VK_LWIN) & 0x8000), "the Windows key is not left pressed");

    if (g_mouseHook) UnhookWindowsHookEx(g_mouseHook);
    if (g_keyHook) UnhookWindowsHookEx(g_keyHook);
    /* leave the desktop as we found it */
    if (TrayPeekActive()) { g_trayPeekDeadline = 0; PumpWait(1500); }
    if (!visibleBefore && IsWindowVisible(st)) ShowWindow(st, SW_HIDE);
    PumpWait(200);
    Check(!TrayPeekActive(), "no reveal is left running");

    printf("%s (%d failure(s))\n", fails ? "RESULT: FAIL" : "RESULT: PASS", fails);
    return fails ? 1 : 0;
}
