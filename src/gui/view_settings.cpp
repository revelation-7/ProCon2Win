/*
 * view_settings.cpp - Settings: startup, minimize behavior
 */
#include "imgui.h"
#include <windows.h>
#include <stdio.h>

static void startup_set_reg(bool enable)
{
    HKEY hk;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
        0, KEY_SET_VALUE, &hk) != ERROR_SUCCESS) return;
    if (enable) {
        wchar_t buf[MAX_PATH];
        GetModuleFileNameW(NULL, buf, MAX_PATH);
        wchar_t cmd[MAX_PATH + 4];
        wsprintfW(cmd, L"\"%s\" --minimized", buf);
        RegSetValueExW(hk, L"ProCon2Win", 0, REG_SZ,
                       (const BYTE *)cmd, (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(hk, L"ProCon2Win");
    }
    RegCloseKey(hk);
}

static bool startup_get_reg(void)
{
    HKEY hk;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
        0, KEY_READ, &hk) != ERROR_SUCCESS) return false;
    DWORD type = 0, sz = 0;
    LSTATUS st = RegQueryValueExW(hk, L"ProCon2Win", NULL, &type, NULL, &sz);
    RegCloseKey(hk);
    return st == ERROR_SUCCESS && type == REG_SZ && sz > 0;
}

extern "C" void view_settings(bool *close_to_tray, bool *start_minimized)
{
    ImGui::Text("Settings");
    ImGui::Separator();

    ImGui::Checkbox("Close to tray", close_to_tray);
    ImGui::Checkbox("Start minimized to tray", start_minimized);
    ImGui::Spacing();

    bool startup = startup_get_reg();
    if (ImGui::Checkbox("Start with Windows", &startup)) {
        startup_set_reg(startup);
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextWrapped(
        "ProCon2Win v1.0.0\n\n"
        "NS2 Pro Controller to virtual DS4 / X360 gamepad.\n"
        "Uses ViGEmBus kernel driver for virtual gamepad emulation.\n\n"
        "Credits:\n"
        "  - SDL2 project (NS2 protocol reverse-engineering)\n"
        "  - Nefarius ViGEmBus (virtual gamepad driver)\n"
        "  - ocornut Dear ImGui (UI framework)"
    );
}
