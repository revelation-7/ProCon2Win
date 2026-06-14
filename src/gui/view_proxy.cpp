/*
 * view_proxy.cpp - Proxy control: start/stop, mode switch
 */
#include "shared_state.h"
#include "proxy_runner.h"
#include "imgui.h"
#include "config.h"
#include <stdio.h>
#include <string.h>

extern "C" void view_proxy(proxy_runner_t *r, shared_state_t *ss)
{
    shared_state_t s;
    ss_read(ss, &s);

    bool running = s.proxy_running;
    bool connected = s.device_ready;

    ImGui::Text("Proxy Controller");
    ImGui::Separator();

    /* Status row */
    const char *mode_label = s.use_x360 ? "Xbox 360" : "DS4";
    ImGui::Text("Mode:   %s", mode_label);
    ImGui::Text("Status: ");
    ImGui::SameLine();
    if (running)
        ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.3f, 1.0f), "Running");
    else
        ImGui::TextColored(ImVec4(0.9f, 0.2f, 0.2f, 1.0f), "Stopped");
    ImGui::Text("Device: ");
    ImGui::SameLine();
    if (connected)
        ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.3f, 1.0f), "Connected");
    else
        ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "Not connected");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    /* Output mode selector — only when stopped */
    static int mode = 0;
    if (!running) {
        /* Always re-read config when stopped, so mode stays in sync */
        config_t *c = config_load(r->cfg_path);
        if (c) {
            const char *m = config_get(c, "output_mode");
            mode = (m && !strcmp(m, "x360")) ? 1 : 0;
            config_free(c);
        }
    }

    if (running) {
        float bh = ImGui::GetFrameHeight();
        float sp = ImGui::GetStyle().ItemSpacing.x;
        float bw = (ImGui::GetContentRegionAvail().x - sp * 2) / 3.0f;

        if (ImGui::Button("Find", ImVec2(bw, bh))) {
            uint16_t lo = r->dev.rumble_lo_amp;
            uint16_t hi = r->dev.rumble_hi_amp;
            for (int p = 0; p < 3; p++) {
                r->dev.rumble_lo_amp = 20000;
                r->dev.rumble_hi_amp = 20000;
                ns2pro_send_rumble_packet(&r->dev);
                Sleep(80);
                r->dev.rumble_lo_amp = 0;
                r->dev.rumble_hi_amp = 0;
                ns2pro_send_rumble_packet(&r->dev);
                Sleep(60);
            }
            r->dev.rumble_lo_amp = lo;
            r->dev.rumble_hi_amp = hi;
        }
        ImGui::SameLine();
        if (ImGui::Button("Restart", ImVec2(bw, bh)))
            proxy_runner_reload_config(r);
        ImGui::SameLine();
        if (ImGui::Button("Stop", ImVec2(bw, bh)))
            proxy_runner_stop(r);
    } else {
        ImGui::Text("Output Mode:");
        ImGui::SameLine();
        ImGui::RadioButton("DS4", &mode, 0); ImGui::SameLine();
        ImGui::RadioButton("Xbox 360", &mode, 1);

        ImGui::Spacing();
        float bh = ImGui::GetFrameHeight();
        if (ImGui::Button("Start", ImVec2(-1, bh))) {
            config_t *cfg = config_load(r->cfg_path);
            if (!cfg) cfg = config_new();
            if (cfg) {
                config_set(cfg, "output_mode", mode == 0 ? "ds4" : "x360");
                config_save(cfg, r->cfg_path);
                config_free(cfg);
            }
            r->cfg.use_ds4  = (mode == 0);
            r->cfg.use_x360 = (mode == 1);
            int ret = proxy_runner_start(r);
            if (ret != 0)
                ss_set_status(ss, false, "Failed to open device. Is it connected via USB?");
        }
    }
}
