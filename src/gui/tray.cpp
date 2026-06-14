/*
 * tray.cpp - System tray (Shell_NotifyIcon)
 */
#include "tray.h"
#include "resource.h"

static NOTIFYICONDATAW g_nid = {};
static HWND g_tray_hwnd = NULL;
static UINT g_tray_taskbar_restart = 0;

void tray_init(HINSTANCE hinst, HWND hwnd)
{
    g_tray_hwnd = hwnd;
    g_tray_taskbar_restart = RegisterWindowMessageW(L"TaskbarCreated");

    memset(&g_nid, 0, sizeof(g_nid));
    g_nid.cbSize = NOTIFYICONDATAW_V2_SIZE;
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = LoadIcon(GetModuleHandleW(NULL),
        MAKEINTRESOURCE(IDI_PROCON2WIN));
    wcscpy_s(g_nid.szTip, L"ProCon2Win");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

void tray_cleanup(void)
{
    if (g_nid.hWnd)
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
    g_tray_hwnd = NULL;
}

void tray_show(void)
{
    ShowWindow(g_tray_hwnd, SW_RESTORE);
    SetForegroundWindow(g_tray_hwnd);
}

void tray_hide(void)
{
    ShowWindow(g_tray_hwnd, SW_HIDE);
}

bool tray_is_visible(void)
{
    return g_tray_hwnd && IsWindowVisible(g_tray_hwnd);
}

/* Called from WndProc to handle tray messages.
 * Returns true if the message was handled. */
extern "C" bool tray_handle_msg(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == g_tray_taskbar_restart && g_tray_taskbar_restart != 0) {
        tray_cleanup();
        tray_init(GetModuleHandleW(NULL), hwnd);
        return true;
    }

    if (msg != WM_TRAYICON) return false;

    if (lParam == WM_LBUTTONDBLCLK) {
        tray_show();
        return true;
    }

    if (lParam == WM_RBUTTONUP) {
        HMENU menu = CreatePopupMenu();
        if (IsWindowVisible(hwnd))
            AppendMenuW(menu, MF_STRING, 1, L"Hide");
        else
            AppendMenuW(menu, MF_STRING, 1, L"Show");
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(menu, MF_STRING, 2, L"Exit");

        POINT pt;
        GetCursorPos(&pt);
        SetForegroundWindow(hwnd);
        UINT cmd = (UINT)TrackPopupMenu(menu,
            TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
            pt.x, pt.y, 0, hwnd, NULL);
        PostMessageW(hwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);

        if (cmd == 1) {
            if (IsWindowVisible(hwnd)) tray_hide(); else tray_show();
        } else if (cmd == 2) {
            SendMessageW(hwnd, WM_CLOSE, 1, 0);
        }
        return true;
    }
    return false;
}
