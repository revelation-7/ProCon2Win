/*
 * view_dashboard.cpp - Dashboard: sticks, buttons, IMU
 */
#include "shared_state.h"
#include "proxy_runner.h"
#include "imgui.h"
#include <stdio.h>

extern "C" void view_dashboard(proxy_runner_t *r, shared_state_t *ss)
{
    shared_state_t s;
    ss_read(ss, &s);

    if (!s.device_ready) {
        ImGui::Text("No device connected. Start proxy to connect.");
        return;
    }

    float fs      = ImGui::GetFontSize();
    float avail_h = ImGui::GetContentRegionAvail().y;
    float avail_w = ImGui::GetContentRegionAvail().x;
    float line_h  = ImGui::GetTextLineHeight();
    float sp      = ImGui::GetStyle().ItemSpacing.y;

    /* ─── Sticks ─── */
    ImGui::Text("Sticks");
    ImGui::Separator();

    float lx = s.left_stick.x / 32767.0f;
    float ly = s.left_stick.y / 32767.0f;
    float rx = s.right_stick.x / 32767.0f;
    float ry = s.right_stick.y / 32767.0f;

    float h_stick_section = avail_h * 0.38f;
    float sz = h_stick_section - line_h * 2 - sp * 3;
    if (sz > fs * 11.0f) sz = fs * 11.0f;
    if (sz < fs * 5.0f)  sz = fs * 5.0f;

    float total_w = sz * 2 + sz * 0.35f;
    float left_x = (avail_w - total_w) * 0.5f;

    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 cpos = ImGui::GetCursorScreenPos();

    auto draw_stick = [&](const char *lbl, float sx, float sy, float px, float py) {
        ImVec2 cp(px + sz / 2, py + sz / 2);
        dl->AddCircle(cp, sz / 2, IM_COL32(80, 80, 80, 255), 0, 2.0f);
        dl->AddLine(ImVec2(cp.x - sz / 2, cp.y), ImVec2(cp.x + sz / 2, cp.y),
                    IM_COL32(60, 60, 60, 255));
        dl->AddLine(ImVec2(cp.x, cp.y - sz / 2), ImVec2(cp.x, cp.y + sz / 2),
                    IM_COL32(60, 60, 60, 255));
        dl->AddCircleFilled(ImVec2(cp.x + sx * sz / 2, cp.y + sy * sz / 2),
                            sz * 0.04f, IM_COL32(0, 200, 100, 255));
        float tw = ImGui::CalcTextSize(lbl).x;
        dl->AddText(ImVec2(cp.x - tw / 2, py + sz + 4), IM_COL32(200, 200, 200, 255), lbl);
    };

    draw_stick("Left",  lx, ly, cpos.x + left_x, cpos.y + sp);
    draw_stick("Right", rx, ry, cpos.x + left_x + sz + sz * 0.35f, cpos.y + sp);

    /* Values centered under each stick */
    ImGui::Dummy(ImVec2(avail_w, sz + sp * 2 + line_h * 2));
    {
        char buf[64];
        float ly_val = cpos.y + sp + sz + sp + line_h;
        snprintf(buf, sizeof(buf), "%+7.3f, %+7.3f", (double)lx, (double)ly);
        float tw = ImGui::CalcTextSize(buf).x;
        dl->AddText(ImVec2(cpos.x + left_x + sz / 2 - tw / 2, ly_val),
                    IM_COL32(180, 180, 190, 255), buf);
        snprintf(buf, sizeof(buf), "%+7.3f, %+7.3f", (double)rx, (double)ry);
        tw = ImGui::CalcTextSize(buf).x;
        dl->AddText(ImVec2(cpos.x + left_x + sz + sz * 0.35f + sz / 2 - tw / 2, ly_val),
                    IM_COL32(180, 180, 190, 255), buf);
    }

    /* ─── Buttons ─── */
    ImGui::Spacing();
    ImGui::Text("Buttons");
    ImGui::Separator();

    struct { const char *n; bool v; } btns[] = {
        {"X",s.buttons.x},{"Y",s.buttons.y},{"A",s.buttons.a},{"B",s.buttons.b},
        {"D-Up",s.buttons.d_up},{"D-Dn",s.buttons.d_down},
        {"D-Lt",s.buttons.d_left},{"D-Rt",s.buttons.d_right},
        {"L",s.buttons.l_shoulder},{"R",s.buttons.r_shoulder},
        {"ZL",s.buttons.l_trigger_digital},{"ZR",s.buttons.r_trigger_digital},
        {"LS",s.buttons.l_stick},{"RS",s.buttons.r_stick},
        {"-",s.buttons.minus},{"+",s.buttons.plus},
        {"Share",s.buttons.share},{"Home",s.buttons.home},{"C",s.buttons.c},
        {"GL",s.buttons.l_paddle},{"GR",s.buttons.r_paddle},
    };
    int nbtns = sizeof(btns) / sizeof(btns[0]);

    ImGui::PushID("btns");
    for (int i = 0; i < nbtns; i++) {
        if (i > 0) ImGui::SameLine();
        ImVec4 col = btns[i].v ? ImVec4(0.15f, 0.85f, 0.30f, 1.0f)
                                : ImVec4(0.18f, 0.18f, 0.20f, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, col);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, col);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, col);
        ImGui::PushID(i);
        ImGui::SmallButton(btns[i].n);
        ImGui::PopID();
        ImGui::PopStyleColor(3);
    }
    ImGui::PopID();

    /* ─── IMU Sensors ─── */
    ImGui::Spacing();
    ImGui::Text("IMU Sensors");
    ImGui::Separator();
    ImGui::PushID("imu");

    ImGui::Text("Gyro  (rad/s): X=%+7.4f  Y=%+7.4f  Z=%+7.4f",
                (double)s.gyro[0], (double)s.gyro[1], (double)s.gyro[2]);
    ImGui::Text("Accel (m/s^2): X=%+7.4f  Y=%+7.4f  Z=%+7.4f",
                (double)s.accel[0], (double)s.accel[1], (double)s.accel[2]);

    static float gyro_hist[3][200] = {};
    static int gyro_idx = 0;
    gyro_hist[0][gyro_idx % 200] = s.gyro[0] / 10.0f;
    gyro_hist[1][gyro_idx % 200] = s.gyro[1] / 10.0f;
    gyro_hist[2][gyro_idx % 200] = s.gyro[2] / 10.0f;
    gyro_idx++;

    float plot_h = (ImGui::GetContentRegionAvail().y - line_h - sp * 4 - fs * 0.4f) / 3.0f;
    if (plot_h < fs * 2.5f)  plot_h = fs * 2.5f;
    if (plot_h > fs * 6.0f)  plot_h = fs * 6.0f;

    for (int a = 0; a < 3; a++) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (plot_h - line_h) * 0.5f);
        ImGui::Text("%c", 'X' + a);
        ImGui::SameLine(ImGui::CalcTextSize("X").x + fs * 0.8f);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - (plot_h - line_h) * 0.5f);
        ImGui::PushID(a);
        ImGui::PlotLines("##g", gyro_hist[a], 200, gyro_idx % 200,
                         NULL, -0.5f, 0.5f, ImVec2(-1, plot_h));
        ImGui::PopID();
    }

    ImGui::PopID();

    /* ─── Status bar ─── */
    ImGui::Separator();

    static int rv = 0;
    static int rv_prev = 0;
    static const char   *r_labels[] = {"Off","Low","Med","High","Max"};
    static const uint16_t r_amps[]  = {0, 5000, 15000, 29000, 65535};

    ImGui::Text("Packets: %llu", (unsigned long long)s.packet_count);
    ImGui::SameLine();
    ImGui::Text("| Rumble: %u", (unsigned)s.rumble_lo);
    ImGui::SameLine();
    ImGui::Text("| Rumble Test:");
    ImGui::SameLine();
    ImGui::PushID("rbtest");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.5f);
    {
        ImGuiStyle &st = ImGui::GetStyle();
        float old = st.FramePadding.y;
        st.FramePadding.y = old * 0.6f;
        if (ImGui::Combo("##rv", &rv, r_labels, 5))
            ImGui::SetItemTooltip("%u", (unsigned)r_amps[rv]);
        st.FramePadding.y = old;
    }

    if (rv > 0) {
        r->dev.rumble_lo_amp = r_amps[rv];
        r->dev.rumble_hi_amp = r_amps[rv];
        ns2pro_send_rumble_packet(&r->dev);
    }
    if (rv == 0 && rv_prev > 0) {
        r->dev.rumble_lo_amp = 0;
        r->dev.rumble_hi_amp = 0;
        ns2pro_send_rumble_packet(&r->dev);
    }
    rv_prev = rv;

    ImGui::PopID();
}
