/*
 * view_config.cpp - Configuration editor: remap table, deadzone, swap AB/XY
 */
#include "proxy_runner.h"
#include "shared_state.h"
#include "imgui.h"
#include "config.h"
#include "ns2_remap.h"
#include <stdio.h>
#include <string.h>

/* Target button labels per mode */
struct TargetInfo { const char *label; const char *store; };

static const TargetInfo ds4_targets[] = {
    {"Cross", "a"}, {"Circle", "b"}, {"Square", "y"}, {"Triangle", "x"},
    {"D-Up", "d_up"}, {"D-Down", "d_down"}, {"D-Left", "d_left"}, {"D-Right", "d_right"},
    {"L1", "l_shoulder"}, {"R1", "r_shoulder"}, {"L2", "l_trigger_digital"}, {"R2", "r_trigger_digital"},
    {"L3", "l_stick"}, {"R3", "r_stick"},
    {"Share", "minus"}, {"Options", "plus"}, {"PS", "ps"}, {"Touchpad", "touchpad"},
    {"None", "none"},
};
static const int ds4_n = sizeof(ds4_targets) / sizeof(ds4_targets[0]);

static const TargetInfo x360_targets[] = {
    {"A", "a"}, {"B", "b"}, {"X", "x"}, {"Y", "y"},
    {"D-Up", "d_up"}, {"D-Down", "d_down"}, {"D-Left", "d_left"}, {"D-Right", "d_right"},
    {"LB", "l_shoulder"}, {"RB", "r_shoulder"}, {"LT", "l_trigger_digital"}, {"RT", "r_trigger_digital"},
    {"LS", "l_stick"}, {"RS", "r_stick"},
    {"Start", "plus"}, {"Back", "minus"}, {"Guide", "guide"},
    {"None", "none"},
};
static const int x360_n = sizeof(x360_targets) / sizeof(x360_targets[0]);

/* Friendly names for NS2 buttons */
static const char *btn_label(const char *n)
{
    static const struct { const char *k, *v; } m[] = {
        {"a","A"},{"b","B"},{"x","X"},{"y","Y"},{"c","C"},
        {"d_up","D-Up"},{"d_down","D-Down"},{"d_left","D-Left"},{"d_right","D-Right"},
        {"l_shoulder","L"},{"r_shoulder","R"},
        {"l_trigger_digital","ZL"},{"r_trigger_digital","ZR"},
        {"l_stick","LS"},{"r_stick","RS"},
        {"home","Home"},{"share","Share"},{"minus","-"},{"plus","+"},
        {"l_paddle","GL"},{"r_paddle","GR"},
    };
    for (auto &p : m) if (!strcmp(p.k, n)) return p.v;
    return n;
}

static const char *tgt_label(const char *n, bool xbox)
{
    static const struct { const char *k, *ds4, *xb; } m[] = {
        {"a","Cross","A"},{"b","Circle","B"},{"x","Triangle","X"},{"y","Square","Y"},
        {"d_up","D-Up","D-Up"},{"d_down","D-Down","D-Down"},
        {"d_left","D-Left","D-Left"},{"d_right","D-Right","D-Right"},
        {"l_shoulder","L1","LB"},{"r_shoulder","R1","RB"},
        {"l_trigger_digital","L2","LT"},{"r_trigger_digital","R2","RT"},
        {"l_stick","L3","LS"},{"r_stick","R3","RS"},
        {"minus","Share","Back"},{"plus","Options","Start"},
        {"home","PS","Guide"},{"share","Touchpad","Touchpad"},
        {"touchpad","Touchpad","Touchpad"},{"ps","PS","PS"},{"guide","Guide","Guide"},
        {"none","None","None"},
        {"c","C","C"},{"l_paddle","GL","GL"},{"r_paddle","GR","GR"},
    };
    for (auto &p : m) if (!strcmp(p.k, n)) return xbox ? p.xb : p.ds4;
    return n;
}

extern "C" void view_config(proxy_runner_t *r)
{
    ImGui::Text("Configuration Editor");
    ImGui::Separator();

    /* Load config */
    config_t *cf = config_load(r->cfg_path);
    if (!cf) cf = config_new();

    /* Mode selector (writes output_mode to config) */
    static int edit_mode = -1;
    if (edit_mode < 0) {
        const char *m = config_get(cf, "output_mode");
        edit_mode = (m && !strcmp(m, "x360")) ? 1 : 0;
    }

    ImGui::Text("Mode: ");
    ImGui::SameLine();
    if (ImGui::RadioButton("DS4", &edit_mode, 0)) {
        config_set(cf, "output_mode", "ds4");
        config_save(cf, r->cfg_path);
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Xbox 360", &edit_mode, 1)) {
        config_set(cf, "output_mode", "x360");
        config_save(cf, r->cfg_path);
    }

    /* Deadzones / rumble — lazy load once */
    static float ls_dz = -1.0f, rs_dz = -1.0f, r_mult = -1.0f;
    static bool  swap_ab = false;
    static bool  cfg_loaded = false;
    if (!cfg_loaded) {
        ls_dz   = config_get_float(cf, "ls_deadzone", 0.10f);
        rs_dz   = config_get_float(cf, "rs_deadzone", 0.10f);
        r_mult  = config_get_float(cf, "rumble_mult", 1.0f);
        swap_ab = config_get_bool(cf, "swap_ab_xy", false);
        cfg_loaded = true;
    }

    ImGui::Spacing();
    ImGui::Text("Stick Deadzones");
    ImGui::SliderFloat("Left Stick",  &ls_dz, 0.0f, 0.50f, "%.2f");
    ImGui::SliderFloat("Right Stick", &rs_dz, 0.0f, 0.50f, "%.2f");

    ImGui::Spacing();
    ImGui::Text("Rumble");
    ImGui::SliderFloat("Multiplier", &r_mult, 0.0f, 3.0f, "%.1fx");
    ImGui::Checkbox("Swap AB / XY", &swap_ab);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Button Remapping");

    const char *pfx = edit_mode == 1 ? "x360_map_" : "ds4_map_";
    const TargetInfo *targets = edit_mode == 1 ? x360_targets : ds4_targets;
    int ntargets = edit_mode == 1 ? x360_n : ds4_n;

    float btn_row_h = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y * 2;
    float avail = ImGui::GetContentRegionAvail().y - btn_row_h;
    if (avail < 120.0f) avail = 120.0f;
    ImGui::BeginChild("RemapScroll", ImVec2(0, avail), true,
                      ImGuiWindowFlags_AlwaysVerticalScrollbar);

    if (ImGui::BeginTable("remaps", 3,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("NS2 Button");
        ImGui::TableSetupColumn("Target");
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 60);
        ImGui::TableHeadersRow();

        for (int i = 0; i < NS2_BTN_COUNT; i++) {
            const char *ns2_n = ns2_btn_name[i];
            char k[32]; snprintf(k, sizeof(k), "%s%s", pfx, ns2_n);
            const char *cur = config_get(cf, k);

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%s", btn_label(ns2_n));

            ImGui::TableSetColumnIndex(1);

            /* Dropdown for target */
            char preview[64];
            snprintf(preview, sizeof(preview), "##%s", ns2_n);
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo(preview, cur ? tgt_label(cur, edit_mode == 1) : "(unchanged)")) {
                if (ImGui::Selectable("(unchanged)", !cur || !cur[0])) {
                    config_remove(cf, k);
                    config_save(cf, r->cfg_path);
                }
                for (int t = 0; t < ntargets; t++) {
                    bool sel = cur && !strcmp(cur, targets[t].store);
                    if (ImGui::Selectable(targets[t].label, sel)) {
                        config_set(cf, k, targets[t].store);
                        config_save(cf, r->cfg_path);
                    }
                }
                ImGui::EndCombo();
            }

            ImGui::TableSetColumnIndex(2);
            if (cur && cur[0]) {
                ImGui::PushID(i);
                if (ImGui::SmallButton("X")) {
                    config_remove(cf, k);
                    config_save(cf, r->cfg_path);
                }
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();

    ImGui::Spacing();

    float bh = ImGui::GetFrameHeight();
    float bw = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("Save Only", ImVec2(bw, bh))) {
        config_set_float(cf, "ls_deadzone", ls_dz);
        config_set_float(cf, "rs_deadzone", rs_dz);
        config_set_float(cf, "rumble_mult", r_mult);
        config_set(cf, "swap_ab_xy", swap_ab ? "true" : "false");
        config_save(cf, r->cfg_path);
        cfg_loaded = false;
    }

    ImGui::SameLine();
    if (ImGui::Button("Apply & Restart Proxy", ImVec2(bw, bh))) {
        config_set_float(cf, "ls_deadzone", ls_dz);
        config_set_float(cf, "rs_deadzone", rs_dz);
        config_set_float(cf, "rumble_mult", r_mult);
        config_set(cf, "swap_ab_xy", swap_ab ? "true" : "false");
        config_save(cf, r->cfg_path);
        cfg_loaded = false;
        proxy_runner_reload_config(r);
    }

    config_free(cf);
}
