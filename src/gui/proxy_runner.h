/*
 * proxy_runner.h - Proxy thread wrapper for GUI
 */
#ifndef PROXY_RUNNER_H
#define PROXY_RUNNER_H

#include "shared_state.h"
#include "engine.h"
#include "config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    ns2pro_t        dev;
    engine_config_t  cfg;
    volatile int    running;
    HANDLE          thread;
    shared_state_t *ss;
    config_t       *config;
    char            cfg_path[512];
} proxy_runner_t;

void proxy_runner_init(proxy_runner_t *r, shared_state_t *ss);
int  proxy_runner_start(proxy_runner_t *r);
void proxy_runner_stop(proxy_runner_t *r);
void proxy_runner_reload_config(proxy_runner_t *r);
void proxy_runner_tick(proxy_runner_t *r); /* call each frame to handle async restarts */

#ifdef __cplusplus
}
#endif
#endif
