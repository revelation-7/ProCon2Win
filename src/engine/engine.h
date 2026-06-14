/*
 * engine.h - NS2 → Virtual gamepad engine (ViGEmBus, Windows)
 *
 * ProCon2Win engine: opens NS2 Pro Controller via USB, maps input to
 * virtual DS4 and/or Xbox 360 controllers through ViGEmBus.
 */
#ifndef ENGINE_H
#define ENGINE_H

#include <stdint.h>
#include <stdbool.h>
#include "ns2input.h"
#include "ns2_remap.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Proxy configuration */
typedef struct {
    bool           use_ds4;
    bool           use_x360;
    float          ls_deadzone;
    float          rs_deadzone;
    remap_table_t  remap_ds4;         /* DS4 button remapping */
    remap_table_t  remap_x360;        /* Xbox 360 button remapping */
    void         (*on_status)(const char *msg, void *ctx);
    void          *status_ctx;
    uint32_t       status_interval;
    float          rumble_mult;
    void         (*on_frame)(void *ctx);
    void          *frame_ctx;
} engine_config_t;

/* Run engine loop. Blocks until disconnect or *running becomes 0.
 * Returns 0 on clean shutdown, negative on error. */
int engine_run(ns2pro_t *dev, engine_config_t *cfg, volatile int *running);

#ifdef __cplusplus
}
#endif

#endif
