/*
 * proxy_runner.cpp - Proxy thread wrapper
 */
#include "proxy_runner.h"
#include <stdio.h>
#include <string.h>

extern "C" {

static void on_frame_cb(void *ctx)
{
    auto *r = (proxy_runner_t *)ctx;
    ss_snapshot(r->ss, &r->dev);
}

static void on_status_cb(const char *msg, void *ctx)
{
    auto *r = (proxy_runner_t *)ctx;
    ss_set_status(r->ss, r->running != 0, msg);
}

static DWORD WINAPI proxy_thread_proc(LPVOID param)
{
    auto *r = (proxy_runner_t *)param;
    int ret = engine_run(&r->dev, &r->cfg, &r->running);
    ss_set_status(r->ss, false, ret == 0 ? "Stopped" : "Error");
    return (DWORD)ret;
}

void proxy_runner_init(proxy_runner_t *r, shared_state_t *ss)
{
    memset(r, 0, sizeof(*r));
    r->ss = ss;
    config_default_path(r->cfg_path, sizeof(r->cfg_path));
}

static void load_cfg_to_runner(proxy_runner_t *r)
{
    config_t *cf = config_load(r->cfg_path);
    if (!cf) {
        r->cfg.use_ds4 = true;
        r->cfg.use_x360 = false;
        r->cfg.ls_deadzone = 0.10f;
        r->cfg.rs_deadzone = 0.10f;
        r->cfg.rumble_mult = 1.0f;
        remap_init(&r->cfg.remap_ds4);
        remap_init(&r->cfg.remap_x360);
        return;
    }

    const char *mode = config_get(cf, "output_mode");
    r->cfg.use_ds4  = !mode || strcmp(mode, "x360") != 0;
    r->cfg.use_x360 = mode && !strcmp(mode, "x360");
    r->cfg.ls_deadzone = config_get_float(cf, "ls_deadzone", 0.10f);
    r->cfg.rs_deadzone = config_get_float(cf, "rs_deadzone", 0.10f);
    r->cfg.rumble_mult = config_get_float(cf, "rumble_mult", 1.0f);

    remap_init(&r->cfg.remap_ds4);
    remap_init(&r->cfg.remap_x360);

    for (int i = 0; i < NS2_BTN_COUNT; i++) {
        char k[32];
        snprintf(k, sizeof(k), "ds4_map_%s", ns2_btn_name[i]);
        const char *v = config_get(cf, k);
        if (v && v[0]) remap_add(&r->cfg.remap_ds4, ns2_btn_name[i], v);
    }
    for (int i = 0; i < NS2_BTN_COUNT; i++) {
        char k[32];
        snprintf(k, sizeof(k), "x360_map_%s", ns2_btn_name[i]);
        const char *v = config_get(cf, k);
        if (v && v[0]) remap_add(&r->cfg.remap_x360, ns2_btn_name[i], v);
    }
    bool swap = config_get_bool(cf, "swap_ab_xy", false);
    r->cfg.remap_ds4.swap_ab_xy = swap;
    r->cfg.remap_x360.swap_ab_xy = swap;

    ss_set_mode(r->ss, r->cfg.use_ds4, r->cfg.use_x360);
    config_free(cf);
}

int proxy_runner_start(proxy_runner_t *r)
{
    if (r->running) return 0;

    /* Init NS2 Pro device */
    memset(&r->dev, 0, sizeof(r->dev));
    if (ns2pro_find_and_open(&r->dev) != 0)
        return -1;

    /* Load config */
    load_cfg_to_runner(r);

    /* Set callbacks */
    r->cfg.on_frame  = on_frame_cb;
    r->cfg.frame_ctx = r;
    r->cfg.on_status = on_status_cb;
    r->cfg.status_ctx = r;
    r->cfg.status_interval = 500;

    ss_set_status(r->ss, true, "Starting...");

    r->running = 1;
    r->thread = CreateThread(NULL, 0, proxy_thread_proc, r, 0, NULL);
    return r->thread ? 0 : -2;
}

void proxy_runner_stop(proxy_runner_t *r)
{
    if (!r->running) return;
    r->running = 0;
    if (r->thread) {
        WaitForSingleObject(r->thread, 3000);
        CloseHandle(r->thread);
        r->thread = NULL;
    }
    ns2pro_close(&r->dev);
    memset(&r->dev, 0, sizeof(r->dev));
    ss_set_status(r->ss, false, "Stopped");
}

static bool  g_pending_restart = false;
static DWORD g_restart_deadline = 0;

void proxy_runner_reload_config(proxy_runner_t *r)
{
    bool was_running = r->running != 0;
    if (was_running) {
        proxy_runner_stop(r);
        g_pending_restart = true;
        g_restart_deadline = GetTickCount() + 1000;
    }
}

void proxy_runner_tick(proxy_runner_t *r)
{
    if (!g_pending_restart) return;
    if (GetTickCount() < g_restart_deadline) return;
    g_pending_restart = false;
    if (!r->running)
        proxy_runner_start(r);
}

} // extern "C"
