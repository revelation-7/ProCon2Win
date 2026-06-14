/*
 * engine.c - NS2 Pro → Virtual gamepad engine (ViGEmBus, Windows)
 *
 * Opens NS2 Pro Controller via USB, forwards mapped input to virtual
 * DS4 / Xbox 360 controllers through the ViGEmBus kernel driver.
 * Merged: engine_core + vigem_backend (no longer separated — YAGNI).
 */

#include "engine.h"

#include "ns2_ds4.h"
#include "ns2_x360.h"

#include <windows.h>
#include <specstrings.h>
#include "ViGEm/Client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ViGEmBus context */
typedef struct {
    PVIGEM_CLIENT client;
} vigem_t;


static VOID CALLBACK x360_rumble_cb(PVIGEM_CLIENT c, PVIGEM_TARGET t,
                                     UCHAR large_motor, UCHAR small_motor,
                                     UCHAR led, LPVOID user)
{
    extern float g_rumble_mult;
    (void)c; (void)t; (void)led;
    large_motor = (UCHAR)(large_motor * g_rumble_mult);
    small_motor = (UCHAR)(small_motor * g_rumble_mult);
    ns2_x360_rumble((ns2pro_t *)user, large_motor, small_motor);
}
float g_rumble_mult = 1.0f;

/* ─── ViGEmBus ─── */

static vigem_t *vigem_open(void)
{
    vigem_t *v = (vigem_t *)calloc(1, sizeof(*v));
    if (!v) return NULL;
    v->client = vigem_alloc();
    if (!v->client) { free(v); return NULL; }
    if (!VIGEM_SUCCESS(vigem_connect(v->client))) {
        vigem_free(v->client);
        free(v);
        return NULL;
    }
    return v;
}

static void vigem_close(vigem_t *v)
{
    if (!v) return;
    vigem_disconnect(v->client);
    vigem_free(v->client);
    free(v);
}

static PVIGEM_TARGET vigem_add_ds4(vigem_t *v, uint16_t vid, uint16_t pid)
{
    PVIGEM_TARGET t = vigem_target_ds4_alloc();
    if (!t) return NULL;
    if (!VIGEM_SUCCESS(vigem_target_add(v->client, t))) {
        vigem_target_free(t);
        return NULL;
    }
    vigem_target_set_vid(t, vid);
    vigem_target_set_pid(t, pid);
    return t;
}

static PVIGEM_TARGET vigem_add_x360(vigem_t *v, ns2pro_t *dev)
{
    PVIGEM_TARGET t = vigem_target_x360_alloc();
    if (!t) return NULL;
    if (!VIGEM_SUCCESS(vigem_target_add(v->client, t))) {
        vigem_target_free(t);
        return NULL;
    }
    VIGEM_ERROR err = vigem_target_x360_register_notification(
        v->client, t, x360_rumble_cb, dev);
    if (!VIGEM_SUCCESS(err))
        fprintf(stderr, "vigem: X360 register_notification failed: 0x%08X\n", err);
    return t;
}

static void vigem_remove_target(vigem_t *v, PVIGEM_TARGET t, bool is_x360)
{
    if (!v || !t) return;
    if (is_x360) vigem_target_x360_unregister_notification(t);
    vigem_target_remove(v->client, t);
    vigem_target_free(t);
}

static int vigem_ds4_update(vigem_t *v, PVIGEM_TARGET t, const void *report)
{
    VIGEM_ERROR err = vigem_target_ds4_update_ex(v->client, t, *(PDS4_REPORT_EX)report);
    return VIGEM_SUCCESS(err) ? 0 : -1;
}

static int vigem_x360_update(vigem_t *v, PVIGEM_TARGET t, const void *report)
{
    return VIGEM_SUCCESS(
        vigem_target_x360_update(v->client, t, *(PXUSB_REPORT)report)
    ) ? 0 : -1;
}

static int vigem_poll_ds4_rumble(vigem_t *v, PVIGEM_TARGET t, uint8_t rumble[2])
{
    UCHAR raw[64] = {0};
    if (VIGEM_SUCCESS(
        vigem_target_ds4_await_output_report_timeout(v->client, t, 0, (PDS4_OUTPUT_BUFFER)raw)
    )) {
        /* DS4 USB output report 0x05:
         *   byte 0: Report ID (0x05)
         *   byte 1: flags     byte 2-3: reserved
         *   byte 4: small motor (right, high freq)
         *   byte 5: large motor (left,  low  freq) */
        rumble[0] = raw[5]; /* large_motor */
        rumble[1] = raw[4]; /* small_motor */
        return 0;
    }
    return -1;
}

/* ─── Stick deadzone ─── */
static inline void apply_deadzone(int16_t *v, float dz)
{
    if (!v || dz <= 0.0f) return;
    float f = (float)*v / 32767.0f;
    if (f > -dz && f < dz) *v = 0;
}

/* ─── Main engine loop ─── */

#define DS4_REPORT_SIZE  63
#define XUSB_REPORT_SIZE 12

int engine_run(ns2pro_t *dev, engine_config_t *cfg, volatile int *running)
{
    if (!dev || !cfg || !running) return -1;

    vigem_t *v = vigem_open();
    if (!v) {
        fprintf(stderr, "engine: vigem_open failed\n");
        return -2;
    }

    PVIGEM_TARGET ds4  = NULL;
    PVIGEM_TARGET x360 = NULL;

    if (cfg->use_ds4) {
        ds4 = vigem_add_ds4(v, 0x054C, 0x05C4);
        if (ds4 && cfg->on_status)
            cfg->on_status("DS4 created", cfg->status_ctx);
        else if (!ds4)
            fprintf(stderr, "engine: DS4 create failed\n");
    }

    if (cfg->use_x360) {
        x360 = vigem_add_x360(v, dev);
        if (x360 && cfg->on_status)
            cfg->on_status("X360 created", cfg->status_ctx);
        else if (!x360)
            fprintf(stderr, "engine: X360 create failed\n");
    }

    if (!ds4 && !x360) {
        fprintf(stderr, "engine: no virtual devices created\n");
        vigem_close(v);
        return -3;
    }

    g_rumble_mult = cfg->rumble_mult > 0.0f ? cfg->rumble_mult : 1.0f;

    if (cfg->on_status) cfg->on_status("Running", cfg->status_ctx);

    uint64_t frame = 0;

    while (*running) {
        int len = ns2pro_poll(dev);
        if (len < 0) {
            if (cfg->on_status) cfg->on_status("Disconnected", cfg->status_ctx);
            break;
        }

        if (len > 0) {
            frame++;

            if (cfg->on_frame) cfg->on_frame(cfg->frame_ctx);

            /* Apply stick deadzones */
            apply_deadzone(&dev->left_stick.x, cfg->ls_deadzone);
            apply_deadzone(&dev->left_stick.y, cfg->ls_deadzone);
            apply_deadzone(&dev->right_stick.x, cfg->rs_deadzone);
            apply_deadzone(&dev->right_stick.y, cfg->rs_deadzone);

            /* Save original; apply per-device remap before each mapping call */
            ns2pro_buttons_t orig_btns = dev->buttons;

            if (ds4) {
		    remap_special_t special = {0};
                dev->buttons = orig_btns;
                remap_apply_buttons(&cfg->remap_ds4, &dev->buttons, &special);

                uint8_t report[DS4_REPORT_SIZE];
                memset(report, 0, sizeof(report));
                ns2_ds4_map(dev, report, &special);
                vigem_ds4_update(v, ds4, report);

                uint8_t rumble[2] = {0};
                if (vigem_poll_ds4_rumble(v, ds4, rumble) == 0) {
                    if (cfg->rumble_mult > 0.0f) {
                        unsigned lo = (unsigned)(rumble[0] * cfg->rumble_mult);
                        unsigned hi = (unsigned)(rumble[1] * cfg->rumble_mult);
                        rumble[0] = (uint8_t)(lo > 255 ? 255 : lo);
                        rumble[1] = (uint8_t)(hi > 255 ? 255 : hi);
                    }
                    ns2_ds4_rumble(dev, rumble[0], rumble[1]);
                }
            }

            if (x360) {
		    remap_special_t special = {0};
                dev->buttons = orig_btns;
                remap_apply_buttons(&cfg->remap_x360, &dev->buttons, &special);

                uint8_t report[XUSB_REPORT_SIZE];
                memset(report, 0, sizeof(report));
                ns2_x360_map(dev, report, &special);
                vigem_x360_update(v, x360, report);
            }

            dev->buttons = orig_btns;

            if (dev->rumble_lo_amp || dev->rumble_hi_amp)
                ns2pro_send_rumble_packet(dev);

            if (cfg->status_interval && (frame % cfg->status_interval == 0)) {
                char buf[128];
                snprintf(buf, sizeof(buf), "[%llu] frames", (unsigned long long)frame);
                if (cfg->on_status) cfg->on_status(buf, cfg->status_ctx);
            }
        } else {
            Sleep(0);
        }
    }

    vigem_remove_target(v, ds4,  false);
    vigem_remove_target(v, x360, true);
    vigem_close(v);

    if (cfg->on_status) cfg->on_status("Stopped", cfg->status_ctx);
    return 0;
}
