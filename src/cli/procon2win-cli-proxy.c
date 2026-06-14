/*
 * procon2win-cli-proxy.c - ProCon2Win headless proxy (CLI)
 *
 * Reads output_mode from exe_dir/config.txt (portable config).
 * CLI args (--ds4/--x360) override config file.
 * Creates default config.txt on first run if none exists.
 */

#include "ns2input.h"
#include "ns2_remap.h"
#include "engine.h"
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static volatile int g_running = 1;

static BOOL WINAPI console_handler(DWORD ctrl_type)
{
    (void)ctrl_type;
    g_running = 0;
    return TRUE;
}

static void on_status(const char *msg, void *ctx)
{
    (void)ctx;
    printf("  [proxy] %s\n", msg);
}

int main(int argc, char *argv[])
{
    ns2pro_t dev; memset(&dev, 0, sizeof(dev));
    config_t *cf = NULL;
    __try {
    /* Defaults */
    bool          use_ds4     = true;
    bool          use_x360    = false;
    float         ls_deadzone = 0.10f;
    float         rs_deadzone = 0.10f;
    remap_table_t remap_ds4, remap_x360;
    remap_init(&remap_ds4);
    remap_init(&remap_x360);

    /* Config path: exe_dir/config.txt */
    char cfg_path[512];
    config_default_path(cfg_path, sizeof(cfg_path));

    printf("=== ProCon2Win Proxy ===\n");
    printf("Config: %s\n", cfg_path);

    /* Load config file */
    cf = config_load(cfg_path);
    if (cf) {
        const char *mode = config_get(cf, "output_mode");
        if (mode) {
            if (!strcmp(mode, "x360"))  { use_ds4 = false; use_x360 = true; }
        }
        ls_deadzone = config_get_float(cf, "ls_deadzone", 0.10f);
        rs_deadzone = config_get_float(cf, "rs_deadzone", 0.10f);
        printf("  config: output_mode=%s, deadzone L=%.2f R=%.2f\n",
               mode ? mode : "(not set)", (double)ls_deadzone, (double)rs_deadzone);
        /* Load DS4 remap rules */
        int ds4m = 0, x360m = 0;
        for (int i = 0; i < NS2_BTN_COUNT; i++) {
            char k[32];
            snprintf(k, sizeof(k), "ds4_map_%s", ns2_btn_name[i]);
            const char *v = config_get(cf, k);
            if (v && v[0]) { remap_add(&remap_ds4, ns2_btn_name[i], v);
                printf("  ds4: %s -> %s\n", ns2_btn_name[i], v); ds4m++; }
        }
        for (int i = 0; i < NS2_BTN_COUNT; i++) {
            char k[32];
            snprintf(k, sizeof(k), "x360_map_%s", ns2_btn_name[i]);
            const char *v = config_get(cf, k);
            if (v && v[0]) { remap_add(&remap_x360, ns2_btn_name[i], v);
                printf("  x360: %s -> %s\n", ns2_btn_name[i], v); x360m++; }
        }
        bool swap = config_get_bool(cf, "swap_ab_xy", false);
        remap_ds4.swap_ab_xy = swap;
        remap_x360.swap_ab_xy = swap;
        if (!ds4m && !x360m && !swap) printf("  (no remap rules)\n");
        if (swap) printf("  swap AB/XY: enabled\n");
        config_free(cf);
    } else {
        /* First run — create default config */
        printf("  No config file, creating default...\n");
        config_t *def = config_new();
        config_set(def, "output_mode", "ds4");
        config_set_float(def, "ls_deadzone", 0.10f);
        config_set_float(def, "rs_deadzone", 0.10f);
        config_save(def, cfg_path);
        config_free(def);
    }

    /* CLI args override config */
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--ds4"))  { use_ds4 = true;  use_x360 = false; }
        if (!strcmp(argv[i], "--x360")) { use_ds4 = false; use_x360 = true;  }
    }

    printf("Mode: %s\n", use_ds4 ? "DS4" : "Xbox 360");
    printf("Press Ctrl+C to stop.\n\n");

    /* Init NS2 Pro */
    if (ns2pro_find_and_open(&dev) != 0) {
        fprintf(stderr, "Failed to open NS2 Pro. Is it connected via USB?\n");
        return 1;
    }

    /* Configure and run */
    engine_config_t pcfg;
    memset(&pcfg, 0, sizeof(pcfg));
    pcfg.use_ds4         = use_ds4;
    pcfg.use_x360        = use_x360;
    pcfg.ls_deadzone     = ls_deadzone;
    pcfg.rs_deadzone     = rs_deadzone;
    pcfg.remap_ds4       = remap_ds4;
    pcfg.remap_x360      = remap_x360;
    pcfg.on_status       = on_status;
    pcfg.status_interval = 500;

    SetConsoleCtrlHandler(console_handler, TRUE);
    int ret = engine_run(&dev, &pcfg, &g_running);

    ns2pro_close(&dev);
    printf("\nGoodbye!\n");
    return ret;

    } __except(EXCEPTION_EXECUTE_HANDLER) {
        EXCEPTION_POINTERS *ep = GetExceptionInformation();
        fprintf(stderr, "\n*** CRASH: code 0x%08X at 0x%p ***\n",
                ep->ExceptionRecord->ExceptionCode,
                ep->ExceptionRecord->ExceptionAddress);
        fflush(stderr);
        ns2pro_close(&dev);
        config_free(cf);
        system("pause");
        return 1;
    }
}
