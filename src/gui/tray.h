/*
 * tray.h - System tray icon and menu
 */
#ifndef TRAY_H
#define TRAY_H

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WM_TRAYICON (WM_APP + 1)

void tray_init(HINSTANCE hinst, HWND hwnd);
void tray_cleanup(void);
void tray_show(void);
void tray_hide(void);
bool tray_is_visible(void);
bool tray_handle_msg(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

#ifdef __cplusplus
}
#endif
#endif
