/* On-machine regression test for the system-tray button (TrayOpen).
 *
 * It drives the production code path in this process and checks the properties the old
 * implementation violated:
 *   1. the caller returns immediately (the UI thread is never blocked),
 *   2. repeated clicks do not stack gestures,
 *   3. the hidden-icons flyout actually opens,
 *   4. the real mouse cursor is never moved,
 *   5. no Windows key is left pressed,
 *   6. the user's taskbar visibility setting is untouched.
 *
 * Build (MinGW-w64, console):
 *   gcc -O1 -o MiniDock-tray-test.exe tests/tray_open_test.c -lgdiplus -lole32 -loleaut32 \
 *       -lshell32 -lshlwapi -luser32 -lgdi32 -lcomctl32 -lcomdlg32 -luuid -lwbemuuid \
 *       -lurlmon -lversion -ldwmapi -ladvapi32 -lpsapi -luxtheme -liphlpapi -lwlanapi \
 *       -limm32 -lwtsapi32 -lpowrprof -lmsimg32 -lwinmm -luiautomationcore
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

int main(void) {
    g_inst = GetModuleHandleW(NULL);
    g_dpi = g_dpiCfg = 96;
    DefaultCfg();
    cfg.taskHide = 0;

    /* start from a clean desktop: close any flyout that is already open */
    for (int i = 0; i < 5 && TrayFlyoutOpen(); i++) { TraySendKey(VK_ESCAPE); Sleep(200); }

    HWND st = FindWindowW(L"Shell_TrayWnd", NULL);
    BOOL taskbarVisible = st ? IsWindowVisible(st) : FALSE;
    printf("taskbar=%p visible=%d flyout=%d\n", (void *)st, (int)taskbarVisible, (int)TrayFlyoutOpen());

    POINT before;
    GetCursorPos(&before);

    DWORD t0 = GetTickCount();
    TrayOpen();
    DWORD callMs = GetTickCount() - t0;
    printf("TrayOpen returned after %lu ms\n", (unsigned long)callMs);
    Check(callMs < 50, "TrayOpen returns immediately (UI thread is not blocked)");

    DWORD t1 = GetTickCount();
    for (int i = 0; i < 5; i++) TrayOpen();
    DWORD repeatMs = GetTickCount() - t1;
    printf("5 more TrayOpen calls took %lu ms\n", (unsigned long)repeatMs);
    Check(repeatMs < 50, "repeated clicks are ignored while one gesture runs");

    DWORD start = GetTickCount();
    while (GetTickCount() - start < 5000 && !TrayFlyoutOpen()) Sleep(50);
    BOOL opened = TrayFlyoutOpen();
    printf("hidden-icons flyout opened=%d after %lu ms\n", (int)opened, (unsigned long)(GetTickCount() - start));
    Check(opened, "the hidden-icons flyout opens");

    POINT after;
    GetCursorPos(&after);
    Check(before.x == after.x && before.y == after.y, "the mouse cursor is never teleported");

    Check(!(GetAsyncKeyState(VK_LWIN) & 0x8000), "the Windows key is not left pressed");

    if (st) Check(!!IsWindowVisible(st) == !!taskbarVisible, "taskbar visibility keeps the user's setting");

    if (TrayFlyoutOpen()) { TraySendKey(VK_ESCAPE); Sleep(300); }   /* leave the desktop as we found it */

    printf("%s (%d failure(s))\n", fails ? "RESULT: FAIL" : "RESULT: PASS", fails);
    return fails ? 1 : 0;
}
