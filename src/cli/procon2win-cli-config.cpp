/*
 * procon2win-cli-config.cpp - Interactive configuration tool
 *
 *   [controller button] = remap   [M] = switch DS4/Xbox   [R] = clear all
 *   [D] = stick deadzone          [S] = swap AB/XY        [Q/ESC] = save & quit
 *
 * Target groups are filtered by output_mode (ds4/x360/both).
 * Remaps stored as ds4_map_* / x360_map_* in config.txt.
 */

#include "ns2input.h"
#include "ns2_remap.h"
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <conio.h>
#include <windows.h>

/* ─── Target groups ─── */

struct Target { const char *label, *store; };
struct Group  { const char *name; Target items[6]; int count; int mode; };
enum { M_DS4 = 1, M_X360 = 2 };

static const Group all_groups[] = {
    {"Face",      {{"Cross","a"},{"Circle","b"},{"Square","y"},{"Triangle","x"}}, 4, M_DS4},
    {"D-Pad",     {{"Up","d_up"},{"Down","d_down"},{"Left","d_left"},{"Right","d_right"}}, 4, M_DS4|M_X360},
    {"Shldr",     {{"L1","l_shoulder"},{"R1","r_shoulder"},{"L2","l_trigger_digital"},{"R2","r_trigger_digital"}}, 4, M_DS4},
    {"Stick",     {{"L3","l_stick"},{"R3","r_stick"}}, 2, M_DS4},
    {"Fn",        {{"Share","minus"},{"Options","plus"},{"PS","ps"},{"Touchpad","touchpad"}}, 4, M_DS4},
    {"Face",      {{"A","a"},{"B","b"},{"X","x"},{"Y","y"}}, 4, M_X360},
    {"Shldr",     {{"LB","l_shoulder"},{"RB","r_shoulder"},{"LT","l_trigger_digital"},{"RT","r_trigger_digital"}}, 4, M_X360},
    {"Stick",     {{"LS","l_stick"},{"RS","r_stick"}}, 2, M_X360},
    {"Fn",        {{"Start","plus"},{"Back","minus"},{"Guide","guide"}}, 3, M_X360},
    {"Special",   {{"None","none"},{"Unchanged",""}}, 2, M_DS4|M_X360},
};
enum { ALL_GROUPS = sizeof(all_groups)/sizeof(all_groups[0]) };

/* ─── Friendly name helpers ─── */

static const char *src_fn(const char *n) {
    static const struct { const char *k,*v; } m[] = {
        {"a","A"},{"b","B"},{"x","X"},{"y","Y"},{"c","C"},
        {"d_up","D-Up"},{"d_down","D-Down"},{"d_left","D-Left"},{"d_right","D-Right"},
        {"l_shoulder","L"},{"r_shoulder","R"},
        {"l_trigger_digital","ZL"},{"r_trigger_digital","ZR"},
        {"l_stick","LS"},{"r_stick","RS"},
        {"home","Home"},{"share","Share"},{"minus","-"},{"plus","+"},
        {"l_paddle","GL"},{"r_paddle","GR"},
    };
    for (auto& p : m) if (!strcmp(p.k,n)) return p.v;
    return n;
}

static const char *tgt_fn(const char *n, bool xbox) {
    static const struct { const char *k, *ds4, *xb; } m[] = {
        {"a","Cross","A"},{"b","Circle","B"},{"x","Triangle","X"},{"y","Square","Y"},
        {"d_up","D-Up","D-Up"},{"d_down","D-Down","D-Down"},
        {"d_left","D-Left","D-Left"},{"d_right","D-Right","D-Right"},
        {"l_shoulder","L1","LB"},{"r_shoulder","R1","RB"},
        {"l_trigger_digital","L2","LT"},{"r_trigger_digital","R2","RT"},
        {"l_stick","L3","LS"},{"r_stick","R3","RS"},
        {"minus","Share","Back"},{"plus","Options","Start"},
        {"home","PS","Guide"},{"share","Touchpad","Touchpad"},
        {"touchpad","Touchpad","Touchpad"},{"ps","PS","PS"},{"guide","Guide","Guide"},{"none","None","None"},
        {"c","C","C"},{"l_paddle","GL","GL"},{"r_paddle","GR","GR"},
    };
    for (auto& p : m) if (!strcmp(p.k,n)) return xbox ? p.xb : p.ds4;
    return n;
}

enum { ACT_QUIT = 1, ACT_RESET, ACT_DEADZONE, ACT_SWAP, ACT_MODE };

/* ─── Button helpers ─── */

static bool any_pressed(ns2pro_buttons_t *b) {
    for (int i = 0; i < NS2_BTN_COUNT; i++) {
        bool *p = remap_btn_ptr(b, ns2_btn_name[i]);
        if (p && *p) return true;
    }
    return false;
}

/* ─── Detect button press ─── */

static const char *detect_button(ns2pro_t *dev, config_t *cf, const char *mode)
{
    ns2pro_buttons_t cur;
    const char *pfx = !strcmp(mode,"x360") ? "x360_map_" : "ds4_map_";

    /* Wait for all buttons released */
    bool released = false;
    while (!released) {
        while (_kbhit()) { int c = _getch(); if (c == 27 || c == 'q' || c == 'Q') return (const char *)ACT_QUIT; }
        if (ns2pro_poll(dev) > 0) {
            ns2pro_get_buttons(dev, &cur);
            if (!any_pressed(&cur)) released = true;
        } else { Sleep(0); }
    }

    system("cls");
    puts("=== ProCon2Win Config ===\n");

    /* Show current mode & mappings */
    printf("  Output: %s\n", !strcmp(mode,"x360") ? "Xbox 360" : "DS4");

    int mapped = 0;
    for (int i = 0; i < NS2_BTN_COUNT; i++) {
        char k[32]; snprintf(k, sizeof(k), "%s%s", pfx, ns2_btn_name[i]);
        const char *v = config_get(cf, k);
        if (v && v[0]) { printf("  %-6s -> %s\n", src_fn(ns2_btn_name[i]), tgt_fn(v, !strcmp(mode,"x360"))); mapped++; }
    }
    if (config_get_bool(cf, "swap_ab_xy", false)) puts("  [AB/XY swapped]");
    if (!mapped && !config_get_bool(cf, "swap_ab_xy", false)) puts("  (no remaps)");

    printf("\n  Deadzones: L=%.2f  R=%.2f\n\n",
           (double)config_get_float(cf, "ls_deadzone", 0.10f),
           (double)config_get_float(cf, "rs_deadzone", 0.10f));
    puts("  [Press a button]=remap  [M]=mode(ds4/x360)  [R]=reset  [D]=deadzone  [S]=swap AB/XY  [Q/ESC]=quit");

    while (1) {
        while (_kbhit()) {
            int c = _getch();
            if (c == 27 || c == 'q' || c == 'Q') return (const char *)ACT_QUIT;
            if (c == 'r' || c == 'R') return (const char *)ACT_RESET;
            if (c == 'd' || c == 'D') return (const char *)ACT_DEADZONE;
            if (c == 's' || c == 'S') return (const char *)ACT_SWAP;
            if (c == 'm' || c == 'M') return (const char *)ACT_MODE;
        }

        if (ns2pro_poll(dev) > 0) {
            ns2pro_get_buttons(dev, &cur);
            for (int i = 0; i < NS2_BTN_COUNT; i++) {
                bool *p = remap_btn_ptr(&cur, ns2_btn_name[i]);
                if (p && *p) return ns2_btn_name[i];
            }
        } else { Sleep(0); }
    }
}

/* ─── Draw filtered target picker ─── */

static const Group *filtered[ALL_GROUPS];
static int ngroups = 0;

/* Cursor position for picker redraw (avoids system("cls") flicker) */
static COORD picker_origin;
static bool  picker_first = true;

static void draw_picker(const char *src, int group, int col)
{
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (picker_first) {
        system("cls");
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        GetConsoleScreenBufferInfo(h, &csbi);
        picker_origin = csbi.dwCursorPosition;
        picker_first = false;
    } else {
        /* Overwrite previous content in place */
        SetConsoleCursorPosition(h, picker_origin);
    }

    printf("=== ProCon2Win Config ===");
    printf("\n\n  Remap [%s] to:", src_fn(src));
    printf("\n");

    for (int g = 0; g < ngroups; g++) {
        printf("\n  %-10s", filtered[g]->name);
        for (int i = 0; i < filtered[g]->count; i++) {
            if (g == group && i == col)
                printf("[%-10s]", filtered[g]->items[i].label);
            else
                printf(" %-10s ", filtered[g]->items[i].label);
        }
    }

    printf("\n\n  Arrows = navigate   Enter = confirm   Esc = cancel");
    /* Clear any leftover chars from previous render */
    printf("                    \n");
}

static const char *pick_target(const char *src)
{
    picker_first = true;
    int g = 0, c = 0;
    draw_picker(src, g, c);

    while (1) {
        int ch = _getch();
        if (ch == 13) {
            auto& t = filtered[g]->items[c];
            return t.store[0] ? t.store : NULL;
        }
        if (ch == 27) return NULL;
        if (ch == 0 || ch == 224) {
            switch (_getch()) {
            case 72: g = (g - 1 + ngroups) % ngroups; if (c >= filtered[g]->count) c = filtered[g]->count-1; break;
            case 80: g = (g + 1) % ngroups; if (c >= filtered[g]->count) c = filtered[g]->count-1; break;
            case 75: c = (c - 1 + filtered[g]->count) % filtered[g]->count; break;
            case 77: c = (c + 1) % filtered[g]->count; break;
            }
            draw_picker(src, g, c);
        }
    }
}

/* ─── Deadzone adjuster ─── */

static void adjust_deadzones(config_t *cf, const char *cfg_path)
{
    float vals[2];
    vals[0] = config_get_float(cf, "ls_deadzone", 0.10f);
    vals[1] = config_get_float(cf, "rs_deadzone", 0.10f);
    int sel = 0;

    auto redraw = [&]() {
        system("cls");
        puts("=== ProCon2Win Config ===\n");
        puts("  Stick Deadzones (0.00 = off)\n");
        printf("  %s Left: [%.2f]     %s Right: [%.2f]\n",
               sel == 0 ? ">" : " ", (double)vals[0],
               sel == 1 ? ">" : " ", (double)vals[1]);
        puts("\n  Up/Down = +-0.01   Left/Right = switch   Enter = save   Esc = cancel");
    };

    redraw();
    while (1) {
        int ch = _getch();
        if (ch == 13) { config_set_float(cf, "ls_deadzone", vals[0]); config_set_float(cf, "rs_deadzone", vals[1]); config_save(cf, cfg_path); return; }
        if (ch == 27) return;
        if (ch == 0 || ch == 224) {
            int ex = _getch();
            if (ex == 72) { vals[sel] += 0.01f; if (vals[sel] > 1.0f) vals[sel] = 1.0f; }
            if (ex == 80) { vals[sel] -= 0.01f; if (vals[sel] < 0.0f) vals[sel] = 0.0f; }
            if (ex == 75 || ex == 77) sel = 1 - sel;
            redraw();
        }
    }
}

/* ─── Filter groups by mode ─── */
static int filter_groups(const char *mode)
{
    int mask = !strcmp(mode,"x360") ? M_X360 : M_DS4;
    ngroups = 0;
    for (int i = 0; i < ALL_GROUPS; i++)
        if (all_groups[i].mode & mask)
            filtered[ngroups++] = &all_groups[i];
    return ngroups;
}

/* ─── Main ─── */
int main()
{
    system("cls");
    puts("=== ProCon2Win Config ===\n");

    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_CURSOR_INFO ci = {1, FALSE};
    SetConsoleCursorInfo(hOut, &ci);

    ns2pro_t dev;
    if (ns2pro_find_and_open(&dev) != 0) {
        puts("ERROR: NS2 Pro not found. Connect via USB.");
        puts("       (proxy must NOT be running)");
        return 1;
    }
    printf("  Controller: %s\n", ns2pro_get_serial(&dev));

    char cfg_path[512];
    config_default_path(cfg_path, sizeof(cfg_path));
    printf("  Config: %s\n", cfg_path);

    config_t *cf = config_load(cfg_path);
    if (!cf) {
        cf = config_new();
        config_set(cf, "output_mode", "ds4");
        config_set_float(cf, "ls_deadzone", 0.10f);
        config_set_float(cf, "rs_deadzone", 0.10f);
        config_save(cf, cfg_path);
    }

    const char *mode = config_get(cf, "output_mode");
    if (!mode || !mode[0]) mode = "ds4";
    /* In "both" mode, always edit DS4 section (x360 section is separate) */
    const char *editing = !strcmp(mode,"x360") ? "x360" : "ds4";
    filter_groups(mode);

    while (1) {
        const char *src = detect_button(&dev, cf, editing);

        if (src == (const char *)ACT_QUIT) {
            config_save(cf, cfg_path);
            puts("\nSaved. Goodbye!");
            break;
        }
        if (src == (const char *)ACT_RESET) {
            const char *pfx = !strcmp(editing,"x360") ? "x360_map_" : "ds4_map_";
            for (int i = 0; i < NS2_BTN_COUNT; i++) {
                char k[32]; snprintf(k, sizeof(k), "%s%s", pfx, ns2_btn_name[i]);
                config_remove(cf, k);
            }
            config_remove(cf, "swap_ab_xy");
            config_save(cf, cfg_path);
            puts("\n  All remaps cleared.\n");
            continue;
        }
        if (src == (const char *)ACT_DEADZONE) { adjust_deadzones(cf, cfg_path); continue; }
        if (src == (const char *)ACT_SWAP) {
            bool cur = config_get_bool(cf, "swap_ab_xy", false);
            config_set(cf, "swap_ab_xy", cur ? "false" : "true");
            config_save(cf, cfg_path);
            printf("\n  swap_ab_xy = %s\n\n", cur ? "false" : "true");
            continue;
        }
        if (src == (const char *)ACT_MODE) {
            /* Toggle: ds4 <-> x360  ("both" set via proxy CLI --both) */
            if (!strcmp(mode,"ds4"))      { mode = "x360"; editing = "x360"; }
            else                          { mode = "ds4";  editing = "ds4"; }
            config_set(cf, "output_mode", mode);
            config_save(cf, cfg_path);
            filter_groups(mode);
            continue;
        }

        /* Physical button detected → remap */
        const char *tgt = pick_target(src);
        if (tgt) {
            char k[32]; snprintf(k, sizeof(k), "%s_map_%s",
                !strcmp(editing,"x360") ? "x360" : "ds4", src);
            config_set(cf, k, tgt);
            config_save(cf, cfg_path);
            system("cls");
            puts("=== ProCon2Win Config ===");
            printf("\n  Saved: %s -> %s  (restart proxy to apply)\n\n", src_fn(src), tgt_fn(tgt, !strcmp(editing,"x360")));
        } else {
            char k[32]; snprintf(k, sizeof(k), "%s_map_%s",
                !strcmp(editing,"x360") ? "x360" : "ds4", src);
            const char *old = config_get(cf, k);
            if (old && old[0]) { config_remove(cf, k); config_save(cf, cfg_path);
                printf("\n  Removed mapping for %s\n", src_fn(src)); }
            else { puts("\n  Cancelled.\n"); }
        }
    }

    config_free(cf);
    ns2pro_close(&dev);
    return 0;
}
