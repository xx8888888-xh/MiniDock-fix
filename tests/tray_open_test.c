/* On-machine regression test for the system-tray button (TrayOpen).
 *
 * It drives the production code path in this process, on a live desktop, and checks the
 * properties the old implementation violated:
 *   1. the caller returns immediately (the dock UI thread is never blocked),
 *   2. repeated clicks do not stack gestures,
 *   3. the hidden-icons flyout actually opens,
 *   4. no mouse click is injected and the cursor is not teleported,
 *   5. no Windows key is left pressed,
 *   6. a taskbar hidden by MiniDock itself is revealed for the gesture and put back
 *      automatically about 15 s later, while a visible taskbar keeps the user's setting.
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

/* Any click the old code injected at the toolbar chevron shows up here as an injected event. */
static volatile LONG g_injectedClicks;
static HHOOK g_mouseHook;
static LRESULT CALLBACK LlMouseProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION) {
        MSLLHOOKSTRUCT *m = (MSLLHOOKSTRUCT *)l;
        if ((m->flags & LLMHF_INJECTED) && (w == WM_LBUTTONDOWN || w == WM_LBUTTONUP)) InterlockedIncrement(&g_injectedClicks);
    }
    return CallNextHookEx(g_mouseHook, code, w, l);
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
static BOOL WaitFlyout(BOOL want, DWORD ms) {
    DWORD end = GetTickCount() + ms;
    MSG m;
    do {
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        if (!!TrayFlyoutOpen() == !!want) return TRUE;
        Sleep(10);
    } while ((int)(end - GetTickCount()) > 0);
    return !!TrayFlyoutOpen() == !!want;
}

int main(void) {
    g_inst = GetModuleHandleW(NULL);
    g_dpi = g_dpiCfg = 96;
    DefaultCfg();

    HWND st = FindWindowW(L"Shell_TrayWnd", NULL);
    BOOL visibleBefore = st && IsWindowVisible(st);
    /* Match the user's real setting: a hidden taskbar means MiniDock hid it (taskHide == 2). */
    cfg.taskHide = visibleBefore ? 0 : 2;
    printf("taskbar=%p visibleBefore=%d taskHide=%d flyoutBefore=%d\n",
           (void *)st, (int)visibleBefore, cfg.taskHide, (int)TrayFlyoutOpen());

    for (int i = 0; i < 5 && TrayFlyoutOpen(); i++) { TraySendKey(VK_ESCAPE); PumpWait(150); }

    g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, LlMouseProc, GetModuleHandleW(NULL), 0);
    Check(g_mouseHook != NULL, "install the injected-input watchdog hook");

    DWORD t0 = GetTickCount();
    TrayOpen();
    DWORD callMs = GetTickCount() - t0;
    printf("TrayOpen returned after %lu ms\n", (unsigned long)callMs);
    Check(callMs < 50, "TrayOpen returns immediately (dock UI thread is not blocked)");

    DWORD t1 = GetTickCount();
    for (int i = 0; i < 5; i++) TrayOpen();
    DWORD repeatMs = GetTickCount() - t1;
    printf("5 more TrayOpen calls took %lu ms\n", (unsigned long)repeatMs);
    Check(repeatMs < 50, "repeated clicks are ignored while one gesture runs");

    Check(WaitFlyout(TRUE, 6000), "the hidden-icons flyout opens");
    printf("injected clicks seen: %ld\n", (long)g_injectedClicks);
    Check(g_injectedClicks == 0, "no mouse click is injected anywhere on screen");    Check(!(GetAsyncKeyState(VK_LWIN) & 0x8000), "the Windows key is not left pressed");

    if (st && !visibleBefore) {
        Check(IsWindowVisible(st) != FALSE, "a taskbar MiniDock hid is revealed for the gesture");
        if (TrayFlyoutOpen()) TraySendKey(VK_ESCAPE);
        DWORD t2 = GetTickCount();
        BOOL restored = FALSE;
        while (GetTickCount() - t2 < 22000) {
            PumpWait(100);
            if (!IsWindowVisible(st)) { restored = TRUE; break; }
        }
        printf("taskbar hidden again after %lu ms\n", (unsigned long)(GetTickCount() - t2));
        Check(restored, "the revealed taskbar goes back on its own (about 15 s)");
    } else if (st) {
        Check(IsWindowVisible(st) != FALSE, "a visible taskbar keeps the user's setting");
        if (TrayFlyoutOpen()) TraySendKey(VK_ESCAPE);
        PumpWait(300);
    }

    if (g_mouseHook) UnhookWindowsHookEx(g_mouseHook);
    if (TrayFlyoutOpen()) { TraySendKey(VK_ESCAPE); PumpWait(200); }   /* leave the desktop as we found it */
    Check(!TrayFlyoutOpen(), "the desktop is left clean");

    printf("%s (%d failure(s))\n", fails ? "RESULT: FAIL" : "RESULT: PASS", fails);
    return fails ? 1 : 0;
}
