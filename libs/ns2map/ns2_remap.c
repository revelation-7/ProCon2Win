/*
 * ns2_remap.c - NS2 button remapping engine (hot-path optimized)
 */
#include "ns2_remap.h"
#include <string.h>

const char *ns2_btn_name[NS2_BTN_COUNT] = {
    "x", "y", "a", "b",
    "d_up", "d_down", "d_left", "d_right",
    "l_shoulder", "r_shoulder",
    "l_trigger_digital", "r_trigger_digital",
    "l_stick", "r_stick",
    "minus", "plus",
    "share", "home", "c",
    "l_paddle", "r_paddle",
};

static size_t btn_off[NS2_BTN_COUNT];
static bool   btn_off_ok;

static void init_off(void)
{
    if (btn_off_ok) return;
    ns2pro_buttons_t b; memset(&b, 0, sizeof(b));
    for (int i = 0; i < NS2_BTN_COUNT; i++) {
        bool *p = remap_btn_ptr(&b, ns2_btn_name[i]);
        btn_off[i] = p ? (size_t)((char *)p - (char *)&b) : 0;
    }
    btn_off_ok = true;
}

static inline bool *btn_idx(ns2pro_buttons_t *b, int i)
{
    if (i < 0 || i >= NS2_BTN_COUNT) return NULL;
    return (bool *)((char *)b + btn_off[i]);
}

static int name_idx(const char *n)
{
    for (int i = 0; i < NS2_BTN_COUNT; i++)
        if (!strcmp(ns2_btn_name[i], n)) return i;
    return -1;
}

static const char *spec[] = {"","touchpad","ps","guide"};
enum { SP_NONE=0, SP_TOUCH=1, SP_PS=2, SP_GUIDE=3, SP_TGT_NONE=-1 };

/* ── Public API ── */

bool *remap_btn_ptr(ns2pro_buttons_t *b, const char *name)
{
    if (!b || !name) return NULL;
    if (!strcmp(name, "y"))                  return &b->y;
    if (!strcmp(name, "x"))                  return &b->x;
    if (!strcmp(name, "b"))                  return &b->b;
    if (!strcmp(name, "a"))                  return &b->a;
    if (!strcmp(name, "r_shoulder"))         return &b->r_shoulder;
    if (!strcmp(name, "r_trigger_digital"))  return &b->r_trigger_digital;
    if (!strcmp(name, "minus"))              return &b->minus;
    if (!strcmp(name, "plus"))               return &b->plus;
    if (!strcmp(name, "r_stick"))            return &b->r_stick;
    if (!strcmp(name, "l_stick"))            return &b->l_stick;
    if (!strcmp(name, "home"))               return &b->home;
    if (!strcmp(name, "share"))              return &b->share;
    if (!strcmp(name, "c"))                  return &b->c;
    if (!strcmp(name, "d_up"))               return &b->d_up;
    if (!strcmp(name, "d_down"))             return &b->d_down;
    if (!strcmp(name, "d_left"))             return &b->d_left;
    if (!strcmp(name, "d_right"))            return &b->d_right;
    if (!strcmp(name, "l_shoulder"))         return &b->l_shoulder;
    if (!strcmp(name, "l_trigger_digital"))  return &b->l_trigger_digital;
    if (!strcmp(name, "r_paddle"))           return &b->r_paddle;
    if (!strcmp(name, "l_paddle"))           return &b->l_paddle;
    return NULL;
}

void remap_init(remap_table_t *t) { memset(t, 0, sizeof(*t)); }

int remap_add(remap_table_t *t, const char *ns2_btn, const char *target)
{
    if (!t || !ns2_btn || !target || !target[0]) return -1;
    if (t->count >= REMAP_MAX_RULES) return -1;

    int si = name_idx(ns2_btn);
    if (si < 0) return -1;
    int ti = -1, sp = SP_NONE;

    if (!strcmp(target, "none")) { sp = SP_TGT_NONE; }
    else if (!strcmp(target, "touchpad")) { sp = SP_TOUCH; }
    else if (!strcmp(target, "ps"))       { sp = SP_PS; }
    else if (!strcmp(target, "guide"))    { sp = SP_GUIDE; }
    else { ti = name_idx(target); if (ti < 0) return -1; }

    for (int i = 0; i < t->count; i++) {
        if (!strcmp(t->rules[i].ns2_btn, ns2_btn)) {
            snprintf(t->rules[i].target, sizeof(t->rules[0].target), "%s", target);
            t->rules[i].src_idx = (int8_t)si;
            t->rules[i].tgt_idx = (int8_t)ti;
            t->rules[i].sp = (int8_t)sp;
            return 0;
        }
    }
    snprintf(t->rules[t->count].ns2_btn, sizeof(t->rules[0].ns2_btn), "%s", ns2_btn);
    snprintf(t->rules[t->count].target, sizeof(t->rules[0].target), "%s", target);
    t->rules[t->count].src_idx = (int8_t)si;
    t->rules[t->count].tgt_idx = (int8_t)ti;
    t->rules[t->count].sp = (int8_t)sp;
    t->count++;
    return 0;
}

/* ── Hot path ── */

void remap_apply_buttons(const remap_table_t *t, ns2pro_buttons_t *b,
                          remap_special_t *extra)
{
    if (!t || !b) return;
    if (t->count == 0 && !t->swap_ab_xy) return;
    init_off();
    if (extra) memset(extra, 0, sizeof(*extra));

    bool orig[NS2_BTN_COUNT] = {0};
    for (int i = 0; i < t->count; i++) {
        int si = t->rules[i].src_idx;
        if (si >= 0) orig[si] = *btn_idx(b, si);
    }

    for (int i = 0; i < t->count; i++) {
        int si = t->rules[i].src_idx;
        if (si < 0) continue;
        *btn_idx(b, si) = false;
        if (!orig[si]) continue;

        switch (t->rules[i].sp) {
        case SP_TOUCH: if (extra) extra->touchpad = true; continue;
        case SP_PS:    if (extra) extra->ps = true; continue;
        case SP_GUIDE: if (extra) extra->guide = true; continue;
        case SP_TGT_NONE: continue;
        }
        int ti = t->rules[i].tgt_idx;
        if (ti >= 0) *btn_idx(b, ti) = true;
    }

    if (t->swap_ab_xy) {
        bool tmp;
        tmp = b->a; b->a = b->b; b->b = tmp;
        tmp = b->x; b->x = b->y; b->y = tmp;
    }
}

/* ── Read-only ── */

const char *remap_lookup(const remap_table_t *t, const char *ns2_btn)
{
    if (!t || !ns2_btn) return ns2_btn;
    for (int i = 0; i < t->count; i++)
        if (!strcmp(t->rules[i].ns2_btn, ns2_btn))
            return t->rules[i].target;
    return ns2_btn;
}

bool remap_is_disabled(const remap_table_t *t, const char *ns2_btn)
{
    const char *target = remap_lookup(t, ns2_btn);
    return target && !strcmp(target, "none");
}
