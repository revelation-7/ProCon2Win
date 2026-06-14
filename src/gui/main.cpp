/*
 * main.cpp - ProCon2Win: NS2 Pro Controller → Virtual Gamepad GUI
 *
 * Win32 + D3D11 + Dear ImGui. Unified GUI replaces three CLI exes.
 */
#include <windows.h>
#include <d3d11.h>
#include "ViGEm/Client.h"

#include "resource.h"
#include "shared_state.h"
#include "proxy_runner.h"
#include "tray.h"

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#include <math.h>
#include <stdio.h>

static ID3D11Device           *g_device   = NULL;
static ID3D11DeviceContext    *g_ctx      = NULL;
static IDXGISwapChain         *g_swapchain = NULL;
static ID3D11RenderTargetView *g_rtv      = NULL;
static HWND                    g_hwnd     = NULL;

static proxy_runner_t g_runner;
static shared_state_t g_ss;
static bool            g_close_to_tray = true;
static int             g_active_tab = 0;
static int             g_win_x = INT_MIN, g_win_y, g_win_w = 960, g_win_h = 680;

/* ImGui Win32 message handler (declared inside #if 0 in header) */
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

/* Forward declares for view render functions (C linkage) */
extern "C" {
void view_dashboard(proxy_runner_t *r, shared_state_t *ss);
void view_proxy(proxy_runner_t *r, shared_state_t *ss);
void view_config(proxy_runner_t *r);
void view_settings(bool *close_to_tray, bool *start_minimized);
}

/* ─── D3D11 init / cleanup ─── */

static bool d3d11_init(HWND hwnd)
{
    RECT rc; GetClientRect(hwnd, &rc);
    UINT w = rc.right - rc.left, h = rc.bottom - rc.top;

    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = w;
    sd.BufferDesc.Height = h;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL fl;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0,
        NULL, 0, D3D11_SDK_VERSION, &sd,
        &g_swapchain, &g_device, &fl, &g_ctx);

    if (FAILED(hr)) {
        /* Software fallback */
        hr = D3D11CreateDeviceAndSwapChain(
            NULL, D3D_DRIVER_TYPE_WARP, NULL, 0,
            NULL, 0, D3D11_SDK_VERSION, &sd,
            &g_swapchain, &g_device, &fl, &g_ctx);
    }
    if (FAILED(hr)) return false;

    ID3D11Texture2D *back = NULL;
    g_swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&back);
    if (!back) return false;
    g_device->CreateRenderTargetView(back, NULL, &g_rtv);
    back->Release();
    return true;
}

static void d3d11_cleanup(void)
{
    if (g_rtv) { g_rtv->Release(); g_rtv = NULL; }
    if (g_swapchain) { g_swapchain->Release(); g_swapchain = NULL; }
    if (g_ctx) { g_ctx->Release(); g_ctx = NULL; }
    if (g_device) { g_device->Release(); g_device = NULL; }
}

static void d3d11_resize(void)
{
    if (!g_swapchain || !g_device) return;
    if (g_rtv) { g_rtv->Release(); g_rtv = NULL; }
    g_ctx->OMSetRenderTargets(0, NULL, NULL);
    g_swapchain->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0);

    ID3D11Texture2D *back = NULL;
    g_swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&back);
    if (back) {
        g_device->CreateRenderTargetView(back, NULL, &g_rtv);
        back->Release();
    }
}

/* ─── Window proc ─── */

static LRESULT CALLBACK wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (tray_handle_msg(hwnd, msg, wp, lp)) return 0;

    /* Let ImGui handle input */
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp))
        return 0;

    switch (msg) {
    case WM_SIZE:
        if (g_device && wp != SIZE_MINIMIZED)
            d3d11_resize();
        return 0;
    case WM_CLOSE:
        if (g_close_to_tray && wp == 0) {
            tray_hide();
            return 0;
        }
        /* Save position before destroy */
        {
            WINDOWPLACEMENT wpl = { sizeof(wpl) };
            if (GetWindowPlacement(hwnd, &wpl)) {
                RECT *rc = &wpl.rcNormalPosition;
                g_win_x = rc->left; g_win_y = rc->top;
                g_win_w = rc->right - rc->left; g_win_h = rc->bottom - rc->top;
            }
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ─── App state / settings persistence ─── */

static char g_cfg_path[512];

static bool g_start_minimized_setting = false;

static void settings_load(bool *close_to_tray)
{
    config_default_path(g_cfg_path, sizeof(g_cfg_path));
    config_t *c = config_load(g_cfg_path);
    if (c) {
        *close_to_tray = config_get_bool(c, "close_to_tray", true);
        g_start_minimized_setting = config_get_bool(c, "start_minimized", false);
        g_win_x = config_get_int(c, "window_x", INT_MIN);
        g_win_y = config_get_int(c, "window_y", 0);
        g_win_w = config_get_int(c, "window_w", 960);
        g_win_h = config_get_int(c, "window_h", 680);
        config_free(c);
    }
}

static void settings_save(bool close_to_tray)
{
    config_t *c = config_load(g_cfg_path);
    if (!c) c = config_new();
    if (c) {
        config_set(c, "close_to_tray", close_to_tray ? "true" : "false");
        config_set(c, "start_minimized", g_start_minimized_setting ? "true" : "false");
        if (g_win_x != INT_MIN) {
            config_set_int(c, "window_x", g_win_x);
            config_set_int(c, "window_y", g_win_y);
            config_set_int(c, "window_w", g_win_w);
            config_set_int(c, "window_h", g_win_h);
        }
        config_save(c, g_cfg_path);
        config_free(c);
    }
}

/* ─── Main ─── */

static HANDLE g_mutex = NULL;

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow)
{
    /* Single instance: bring existing window to front if already running */
    g_mutex = CreateMutexW(NULL, FALSE, L"ProCon2Win_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(L"ProCon2Win", NULL);
        if (existing) {
            if (!IsWindowVisible(existing) || IsIconic(existing))
                ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        CloseHandle(g_mutex);
        return 0;
    }

    /* DPI awareness MUST be set before any window creation */
    ImGui_ImplWin32_EnableDpiAwareness();

    /* Load settings */
    settings_load(&g_close_to_tray);

    /* Check if --minimized (autostart) */
    bool start_minimized = false;
    int argc; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 0; i < argc; i++)
        if (!wcscmp(argv[i], L"--minimized")) start_minimized = true;
    LocalFree(argv);

    /* Get DPI for sizing */
    HDC screen = GetDC(NULL);
    float dpi_scale_x = GetDeviceCaps(screen, LOGPIXELSX) / 96.0f;
    float dpi_scale_y = GetDeviceCaps(screen, LOGPIXELSY) / 96.0f;
    ReleaseDC(NULL, screen);

    /* Register window class */
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndproc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(hInst, MAKEINTRESOURCE(IDI_PROCON2WIN));
    wc.hIconSm = LoadIcon(hInst, MAKEINTRESOURCE(IDI_PROCON2WIN));
    wc.lpszClassName = L"ProCon2Win";
    RegisterClassExW(&wc);

    /* Create window — use saved position or default */
    int wx = g_win_x, wy = g_win_y, ww = g_win_w, wh = g_win_h;
    if (g_win_x == INT_MIN) {
        wx = CW_USEDEFAULT; wy = CW_USEDEFAULT;
        ww = (int)(g_win_w * dpi_scale_x);
        wh = (int)(g_win_h * dpi_scale_y);
    }
    g_hwnd = CreateWindowExW(0, L"ProCon2Win", L"ProCon2Win",
        WS_OVERLAPPEDWINDOW, wx, wy, ww, wh,
        NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 1;

    /* Init D3D11 */
    if (!d3d11_init(g_hwnd)) {
        MessageBoxW(NULL, L"D3D11 init failed", L"Error", MB_ICONERROR);
        return 1;
    }

    /* Init ImGui */
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = NULL;
    ImGui::StyleColorsDark();

    /* Font: Segoe UI, scaled to DPI */
    {
        char font_path[MAX_PATH];
        GetWindowsDirectoryA(font_path, sizeof(font_path));
        strcat_s(font_path, "\\Fonts\\segoeui.ttf");

        float fs = roundf(20.0f * dpi_scale_y);

        ImFontConfig cfg;
        cfg.SizePixels = fs;
        io.Fonts->AddFontFromFileTTF(font_path, fs, &cfg,
                                     io.Fonts->GetGlyphRangesDefault());

        unsigned char *pixels; int w, h;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    }

    /* Style: DPI-scale all sizes */
    {
        ImGuiStyle &st = ImGui::GetStyle();
        st.ScaleAllSizes(dpi_scale_y);
        st.FrameRounding = 4.0f;
        st.GrabRounding = 4.0f;
        st.WindowRounding = 6.0f;
        st.TabRounding = 4.0f;
    }

    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_device, g_ctx);

    /* Init app state */
    ss_init(&g_ss);
    proxy_runner_init(&g_runner, &g_ss);

    /* Check ViGEmBus driver */
    {
        PVIGEM_CLIENT vc = vigem_alloc();
        if (vc) {
            if (VIGEM_SUCCESS(vigem_connect(vc)))
                vigem_disconnect(vc);
            else
                MessageBoxW(g_hwnd,
                    L"ViGEmBus driver is not running.\n\n"
                    L"Please install ViGEmBus:\n"
                    L"https://github.com/nefarius/ViGEmBus/releases",
                    L"ProCon2Win", MB_ICONWARNING);
            vigem_free(vc);
        }
    }

    /* Auto-start proxy */
    proxy_runner_start(&g_runner);

    /* System tray */
    tray_init(hInst, g_hwnd);

    /* Show window */
    if (!start_minimized && !g_start_minimized_setting)
        ShowWindow(g_hwnd, nCmdShow);

    /* Colors */
    ImVec4 green(0.0f, 0.8f, 0.2f, 1.0f);
    ImVec4 red(0.9f, 0.2f, 0.2f, 1.0f);
    ImVec4 yellow(1.0f, 0.9f, 0.1f, 1.0f);

    /* Main loop */
    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { done = true; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (done) break;

        /* Skip rendering if minimized/hidden */
        /* Handle async proxy restart */
        proxy_runner_tick(&g_runner);

        if (!IsWindowVisible(g_hwnd)) {
            Sleep(50);
            continue;
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        /* ─── Window with tabs ─── */
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        RECT rc; GetClientRect(g_hwnd, &rc);
        ImGui::SetNextWindowSize(ImVec2((float)(rc.right - rc.left),
                                         (float)(rc.bottom - rc.top)));

        int flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
                  | ImGuiWindowFlags_NoMove
                  | ImGuiWindowFlags_NoBringToFrontOnFocus;

        ImGui::Begin("ProCon2Win", NULL, flags);

        /* Status indicator drawn on top-right with drawlist (no layout impact) */
        {
            bool running = false;
            {
                AcquireSRWLockShared(&g_ss.lock);
                running = g_ss.proxy_running;
                ReleaseSRWLockShared(&g_ss.lock);
            }
            const char *txt = running ? "RUNNING" : "STOPPED";
            ImVec4 col = running ? green : (g_ss.device_ready ? yellow : red);
            ImVec2 sz = ImGui::CalcTextSize(txt);
            float tab_h = ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.y * 2;
            ImVec2 wpos = ImGui::GetWindowPos();
            ImGui::GetWindowDrawList()->AddText(
                ImVec2(wpos.x + ImGui::GetWindowWidth() - sz.x - 12,
                       wpos.y + (tab_h - sz.y) * 0.5f),
                ImGui::ColorConvertFloat4ToU32(col), txt);
        }

        /* Tabs */
        const char *tabs[] = {"Dashboard", "Proxy", "Config", "Settings"};
        ImGui::BeginTabBar("MainTabs");
        for (int i = 0; i < 4; i++) {
            if (ImGui::BeginTabItem(tabs[i])) {
                g_active_tab = i;
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();

        /* Render active tab */
        switch (g_active_tab) {
        case 0: view_dashboard(&g_runner, &g_ss); break;
        case 1: view_proxy(&g_runner, &g_ss); break;
        case 2: view_config(&g_runner); break;
        case 3: view_settings(&g_close_to_tray, &g_start_minimized_setting); break;
        }

        ImGui::End();

        /* Render */
        ImGui::Render();
        g_ctx->OMSetRenderTargets(1, &g_rtv, NULL);
        float clear[4] = {0.10f, 0.10f, 0.12f, 1.0f};
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swapchain->Present(1, 0);
    }

    proxy_runner_stop(&g_runner);
    tray_cleanup();
    settings_save(g_close_to_tray);

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    d3d11_cleanup();
    DestroyWindow(g_hwnd);

    if (g_mutex) CloseHandle(g_mutex);
    return 0;
}
