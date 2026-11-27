/* Read-only diagnostic for the system-tray button.
 * Prints what the shell actually exposes on this machine, so the open-a-flyout path can be
 * chosen from evidence instead of guesses:
 *   - visibility and class of the taskbar and any tray / overflow window,
 *   - the UI Automation buttons and their names / rectangles on the taskbar,
 *   - the classic Win10 notification-area toolbar geometry (read with a bounded SendMessage),
 *   - whether the overflow flyout opens after each candidate gesture.
 *
 * Build (MinGW-w64, console):
 *   gcc -O1 -o MiniDock-tray-probe.exe tests/tray_probe.c -lole32 -loleaut32 -luser32 -lgdi32
 *       -lshell32 -lcomctl32 -luiautomationcore
 */
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#define COBJMACROS
#include <windows.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <uiautomation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static BOOL FlyoutOpen(void) {
    static const WCHAR *cls[] = { L"TopLevelWindowForOverflowXamlIsland", L"NotifyIconOverflowWindow" };
    for (int i = 0; i < 2; i++) {
        HWND h = FindWindowW(cls[i], NULL);
        if (h && IsWindowVisible(h)) return TRUE;
    }
    return FALSE;
}

static BOOL CALLBACK DumpProc(HWND h, LPARAM lp) {
    (void)lp;
    WCHAR cls[128], title[128];
    GetClassNameW(h, cls, 128);
    GetWindowTextW(h, title, 128);
    if (!StrStrIW(cls, L"Tray") && !StrStrIW(cls, L"Notify") && !StrStrIW(cls, L"Xaml") &&
        !StrStrIW(cls, L"Overflow") && !StrStrIW(cls, L"Toolbar"))
        return TRUE;
    RECT r;
    GetWindowRect(h, &r);
    printf("  win %p vis=%d cls=%ls title=%ls rect=(%ld,%ld,%ld,%ld)\n", (void *)h,
           (int)IsWindowVisible(h), cls, title, r.left, r.top, r.right, r.bottom);
    return TRUE;
}

static void DumpTrayWindows(const char *tag) {
    printf("-- windows (%s) --\n", tag);
    EnumWindows(DumpProc, 0);
}

static void DumpUiaButtons(HWND root, const char *tag) {
    printf("-- UIA buttons (%s) --\n", tag);
    if (!root) { printf("  no root\n"); return; }
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    IUIAutomation *uia = NULL;
    if (FAILED(CoCreateInstance(&CLSID_CUIAutomation, NULL, CLSCTX_INPROC_SERVER, &IID_IUIAutomation, (void **)&uia)) || !uia) {
        printf("  uia unavailable\n");
    } else {
        IUIAutomationElement *bar = NULL;
        IUIAutomation_ElementFromHandle(uia, root, &bar);
        VARIANT v; VariantInit(&v); v.vt = VT_I4; v.lVal = UIA_ButtonControlTypeId;
        IUIAutomationCondition *cond = NULL;
        IUIAutomation_CreatePropertyCondition(uia, UIA_ControlTypePropertyId, v, &cond);
        IUIAutomationElementArray *arr = NULL;
        if (bar && cond && SUCCEEDED(IUIAutomationElement_FindAll(bar, TreeScope_Descendants, cond, &arr)) && arr) {
            int cnt = 0;
            IUIAutomationElementArray_get_Length(arr, &cnt);
            printf("  %d button(s)\n", cnt);
            for (int i = 0; i < cnt; i++) {
                IUIAutomationElement *el = NULL;
                if (FAILED(IUIAutomationElementArray_GetElement(arr, i, &el)) || !el) continue;
                BSTR nm = NULL, aid = NULL;
                IUIAutomationElement_get_CurrentName(el, &nm);
                IUIAutomationElement_get_CurrentAutomationId(el, &aid);
                RECT br; ZeroMemory(&br, sizeof br);
                IUIAutomationElement_get_CurrentBoundingRectangle(el, &br);
                BOOL inv = FALSE;
                IUIAutomationInvokePattern *ip = NULL;
                if (SUCCEEDED(IUIAutomationElement_GetCurrentPatternAs(el, UIA_InvokePatternId, &IID_IUIAutomationInvokePattern, (void **)&ip)) && ip) {
                    inv = TRUE;
                    IUIAutomationInvokePattern_Release(ip);
                }
                printf("  [%d] name=%ls aid=%ls rect=(%ld,%ld,%ld,%ld) invoke=%d\n", i,
                       nm ? nm : L"", aid ? aid : L"", br.left, br.top, br.right, br.bottom, (int)inv);
                if (nm) SysFreeString(nm);
                if (aid) SysFreeString(aid);
                IUIAutomationElement_Release(el);
            }
            IUIAutomationElementArray_Release(arr);
        }
        if (cond) IUIAutomationCondition_Release(cond);
        if (bar) IUIAutomationElement_Release(bar);
        IUIAutomation_Release(uia);
    }
    if (hr == S_OK || hr == S_FALSE) CoUninitialize();
}

static void DumpClassicToolbar(void) {
    printf("-- classic notification-area toolbar --\n");
    HWND st = FindWindowW(L"Shell_TrayWnd", NULL);
    HWND tn = st ? FindWindowExW(st, NULL, L"TrayNotifyWnd", NULL) : NULL;
    HWND sp = tn ? FindWindowExW(tn, NULL, L"SysPager", NULL) : NULL;
    HWND tb = sp ? FindWindowExW(sp, NULL, L"ToolbarWindow32", NULL) : NULL;
    printf("  Shell_TrayWnd=%p TrayNotifyWnd=%p SysPager=%p ToolbarWindow32=%p\n",
           (void *)st, (void *)tn, (void *)sp, (void *)tb);
    if (!tb) return;
    DWORD_PTR res = 0;
    if (!SendMessageTimeoutW(tb, TB_BUTTONCOUNT, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 200, &res)) {
        printf("  TB_BUTTONCOUNT timed out\n");
        return;
    }
    printf("  buttons=%lu\n", (unsigned long)res);
    for (int i = 0; i < (int)res && i < 6; i++) {
        /* TB_GETITEMRECT with an out-pointer is marshalled by the toolbar control, but only
           when the call returns; the bounded SendMessage is what keeps this safe. */
        RECT r; DWORD_PTR got = 0;
        if (SendMessageTimeoutW(tb, TB_GETITEMRECT, (WPARAM)i, (LPARAM)&r, SMTO_ABORTIFHUNG | SMTO_BLOCK, 200, &got) && got) {
            POINT p = { (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
            ClientToScreen(tb, &p);
            printf("  item %d rect=(%ld,%ld,%ld,%ld) screen=(%ld,%ld)\n", i, r.left, r.top, r.right, r.bottom, p.x, p.y);
        } else {
            printf("  item %d: TB_GETITEMRECT failed/timed out\n", i);
        }
    }
}

/* bounded Win+B + Enter, cursor untouched */
static void TryWinB(void) {
    INPUT in[4];
    ZeroMemory(in, sizeof in);
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = VK_LWIN; in[0].ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
    in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = (WORD)'B';
    in[2].type = INPUT_KEYBOARD; in[2].ki.wVk = (WORD)'B'; in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].type = INPUT_KEYBOARD; in[3].ki.wVk = VK_LWIN; in[3].ki.dwFlags = KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP;
    printf("  SendInput Win+B -> %u/4 events\n", SendInput(4, in, sizeof(INPUT)));
    Sleep(250);
    INPUT e[2];
    ZeroMemory(e, sizeof e);
    e[0].type = INPUT_KEYBOARD; e[0].ki.wVk = VK_RETURN;
    e[1].type = INPUT_KEYBOARD; e[1].ki.wVk = VK_RETURN; e[1].ki.dwFlags = KEYEVENTF_KEYUP;
    printf("  SendInput Enter -> %u/2 events\n", SendInput(2, e, sizeof(INPUT)));
    Sleep(400);
}

/* Win+B, wait, Enter, then Space; each step checked against the real flyout. */
static BOOL TryKeysSlow(void) {
    INPUT in[4];
    ZeroMemory(in, sizeof in);
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = VK_LWIN; in[0].ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
    in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = (WORD)'B';
    in[2].type = INPUT_KEYBOARD; in[2].ki.wVk = (WORD)'B'; in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].type = INPUT_KEYBOARD; in[3].ki.wVk = VK_LWIN; in[3].ki.dwFlags = KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
    Sleep(500);
    printf("  after Win+B: flyout=%d\n", (int)FlyoutOpen());
    INPUT e[2];
    ZeroMemory(e, sizeof e);
    e[0].type = INPUT_KEYBOARD; e[0].ki.wVk = VK_RETURN;
    e[1].type = INPUT_KEYBOARD; e[1].ki.wVk = VK_RETURN; e[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, e, sizeof(INPUT));
    Sleep(600);
    printf("  after Enter: flyout=%d\n", (int)FlyoutOpen());
    if (!FlyoutOpen()) {
        ZeroMemory(e, sizeof e);
        e[0].type = INPUT_KEYBOARD; e[0].ki.wVk = VK_SPACE;
        e[1].type = INPUT_KEYBOARD; e[1].ki.wVk = VK_SPACE; e[1].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(2, e, sizeof(INPUT));
        Sleep(600);
        printf("  after Space: flyout=%d\n", (int)FlyoutOpen());
    }
    return FlyoutOpen();
}

/* Click the notification-area chevron without any cross-process toolbar query: on Win10 the
   chevron is the left-most element of TrayNotifyWnd. The cursor is restored afterwards. */
static BOOL ClickTrayChevron(int offsetFromLeft) {
    HWND st = FindWindowW(L"Shell_TrayWnd", NULL);
    HWND tn = st ? FindWindowExW(st, NULL, L"TrayNotifyWnd", NULL) : NULL;
    if (!tn) { printf("  no TrayNotifyWnd\n"); return FALSE; }
    RECT r;
    if (!GetWindowRect(tn, &r)) { printf("  no TrayNotifyWnd rect\n"); return FALSE; }
    printf("  TrayNotifyWnd rect=(%ld,%ld,%ld,%ld)\n", r.left, r.top, r.right, r.bottom);
    POINT p = { r.left + offsetFromLeft, (r.top + r.bottom) / 2 };
    printf("  clicking (%ld,%ld)\n", p.x, p.y);
    POINT old;
    GetCursorPos(&old);
    SetCursorPos(p.x, p.y);
    Sleep(80);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    Sleep(50);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    Sleep(80);
    SetCursorPos(old.x, old.y);
    Sleep(500);
    printf("  after chevron click at +%d: flyout=%d\n", offsetFromLeft, (int)FlyoutOpen());
    return FlyoutOpen();
}

int main(int argc, char **argv) {
    BOOL showTaskbar = FALSE, keysSlow = FALSE, geoClick = FALSE;
    int geoOffset = 12;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--show")) showTaskbar = TRUE;
        if (!strcmp(argv[i], "--keys2")) keysSlow = TRUE;
        if (!strcmp(argv[i], "--geo")) {
            geoClick = TRUE;
            if (i + 1 < argc) geoOffset = atoi(argv[i + 1]);
        }
    }
    HWND st = FindWindowW(L"Shell_TrayWnd", NULL);
    BOOL visibleBefore = st && IsWindowVisible(st);
    printf("taskbar=%p visible=%d flyout=%d\n", (void *)st, (int)visibleBefore, (int)FlyoutOpen());

    if (showTaskbar && st && !visibleBefore) {
        ShowWindow(st, SW_SHOWNA);
        Sleep(600);
        printf("taskbar revealed: visible=%d\n", (int)IsWindowVisible(st));
    }
    DumpTrayWindows("before");

    if (geoClick) {
        ClickTrayChevron(geoOffset);
    } else if (keysSlow) {
        TryKeysSlow();
    } else {
        printf("-- Win+B / Enter --\n");
        TryWinB();
        printf("  after Win+B+Enter: flyout=%d\n", (int)FlyoutOpen());
    }

    DumpTrayWindows("after");
    HWND ov = FindWindowW(L"NotifyIconOverflowWindow", NULL);
    if (ov) {
        RECT r;
        GetWindowRect(ov, &r);
        printf("overflow window visible=%d rect=(%ld,%ld,%ld,%ld)\n", (int)IsWindowVisible(ov), r.left, r.top, r.right, r.bottom);
        DumpUiaButtons(ov, "overflow");
    }

    if (FlyoutOpen()) {
        INPUT e[2];
        ZeroMemory(e, sizeof e);
        e[0].type = INPUT_KEYBOARD; e[0].ki.wVk = VK_ESCAPE;
        e[1].type = INPUT_KEYBOARD; e[1].ki.wVk = VK_ESCAPE; e[1].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(2, e, sizeof(INPUT));
        Sleep(300);
    }
    if (showTaskbar && st && !visibleBefore) {
        ShowWindow(st, SW_HIDE);
        printf("taskbar hidden again: visible=%d\n", (int)IsWindowVisible(st));
    }
    return 0;
}
