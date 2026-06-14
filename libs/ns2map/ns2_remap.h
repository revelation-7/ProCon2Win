/*
 * ns2_remap.h - NS2 button remapping engine
 */
#ifndef NS2_REMAP_H
#define NS2_REMAP_H

#include <stdint.h>
#include <stdbool.h>
#include "ns2input.h"

#ifdef __cplusplus
extern "C" {
#endif

#define REMAP_MAX_RULES 32
#define NS2_BTN_COUNT   21

extern const char *ns2_btn_name[NS2_BTN_COUNT];

typedef struct {
    bool touchpad;
    bool ps;
    bool guide;
} remap_special_t;

/* src_idx/tgt_idx pre-computed at load time to avoid hot-path strcmp */
typedef struct {
    char  ns2_btn[24];
    char  target[24];
    int8_t src_idx;
    int8_t tgt_idx;
    int8_t sp;         /* 0=none, 1=touchpad, 2=ps, 3=guide, -1=none(target) */
} remap_rule_t;

typedef struct {
    remap_rule_t rules[REMAP_MAX_RULES];
    int          count;
    bool         swap_ab_xy;
} remap_table_t;

bool       *remap_btn_ptr(ns2pro_buttons_t *b, const char *name);
void        remap_apply_buttons(const remap_table_t *t, ns2pro_buttons_t *b,
                                remap_special_t *extra);
const char *remap_lookup(const remap_table_t *t, const char *ns2_btn);
void        remap_init(remap_table_t *t);
int         remap_add(remap_table_t *t, const char *ns2_btn, const char *target);
bool        remap_is_disabled(const remap_table_t *t, const char *ns2_btn);

#ifdef __cplusplus
}
#endif
#endif
