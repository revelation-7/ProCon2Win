/*
 * display.c - Console visualization for NS2 Pro Controller test tool
 *
 * Uses VT100/ANSI escape sequences for real-time rendering.
 * Pure ASCII - no Unicode box-drawing chars (portable across all code pages).
 */

#include "display.h"
#include "ns2input.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

/* ======================================================================
 * ANSI / VT100 Escape Sequences
 * ====================================================================== */
#define ESC     "\033"
#define HOME    ESC "[H"
#define ERASE   ESC "[K"
#define HIDE    ESC "[?25l"
#define SHOW    ESC "[?25h"
#define BOLD    ESC "[1m"
#define DIM     ESC "[2m"
#define INVERT  ESC "[7m"
#define GREEN   ESC "[32m"
#define RED     ESC "[31m"
#define BLUE    ESC "[34m"
#define CYAN    ESC "[36m"
#define YELLOW  ESC "[33m"
#define RESET   ESC "[0m"

static bool g_debug_mode = false;

/* ======================================================================
 * Console Setup / Teardown
 * ====================================================================== */

void display_init(void)
{
#ifdef _WIN32
    /* Set console output to UTF-8 so ESC and ASCII work correctly */
    SetConsoleOutputCP(CP_UTF8);

    /* Enable VT100 processing on Windows 10+ */
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD dwMode = 0;
    if (GetConsoleMode(hOut, &dwMode)) {
        dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
        SetConsoleMode(hOut, dwMode);
    }
#endif

    printf(HIDE);
    fflush(stdout);
}

void display_restore(void)
{
    printf(SHOW RESET "\n");
    fflush(stdout);
}

void display_toggle_debug(void)
{
    g_debug_mode = !g_debug_mode;
}

void display_message(const char *msg)
{
    printf(RESET "\n%s\n", msg);
}

/* ======================================================================
 * Helper: button indicators (pure ASCII)
 * ====================================================================== */

static void put_btn(const char *label, bool pressed)
{
    if (pressed) {
        printf(INVERT BOLD "[%s]" RESET, label);
    } else {
        printf(DIM "[%s]" RESET, label);
    }
}

static void put_dpad(const char *label, bool pressed)
{
    if (pressed) {
        printf(INVERT BOLD "%s" RESET, label);
    } else {
        printf(DIM "%s" RESET, label);
    }
}

static void put_paddle(const char *label, bool pressed)
{
    if (pressed) {
        printf(INVERT BOLD "%s" RESET, label);
    } else {
        printf(DIM "%s" RESET, label);
    }
}

/* ======================================================================
 * Main Render Function
 * ====================================================================== */

void display_render(const ns2pro_t *dev, uint64_t elapsed_ms)
{
    ns2pro_buttons_t btn;
    ns2pro_get_buttons(dev, &btn);

    int16_t lx, ly, rx, ry;
    ns2pro_get_sticks(dev, &lx, &ly, &rx, &ry);

    float gyro[3], accel[3];
    uint64_t ts;
    bool imu_ok = ns2pro_get_imu(dev, gyro, accel, &ts);

    uint64_t sec = elapsed_ms / 1000;

    /* Move cursor to top-left */
    printf(HOME);

    /* ===== Header ===== */
    printf(ERASE CYAN "= NS2 Pro Controller Tester "
           "==========================================\n" RESET);
    printf(ERASE "  Serial: " GREEN "%s" RESET
           "  Packets: " YELLOW "%llu" RESET
           "  Uptime: %02llu:%02llu\n" ERASE,
           ns2pro_get_serial(dev),
           (unsigned long long)ns2pro_get_packet_count(dev),
           sec / 60, sec % 60);
    printf(ERASE CYAN "=============================================="
           "==================\n" RESET);

    /* ===== Buttons ===== */
    printf(ERASE CYAN "--- Buttons ---" RESET);
    printf("                    " CYAN "--- Paddles ---\n" RESET);

    /* Row 1: face buttons + paddles */
    printf(ERASE "  ");
    put_btn("Y", btn.y); printf(" ");
    put_btn("X", btn.x); printf(" ");
    put_btn("B", btn.b); printf(" ");
    put_btn("A", btn.a);
    printf("                  L-Paddle: ");
    put_paddle(btn.l_paddle ? "ON " : "OFF", btn.l_paddle);
    printf("\n" ERASE);

    /* Row 2: shoulders */
    printf(ERASE "  ");
    put_btn("L", btn.l_shoulder); printf(" ");
    put_btn("R", btn.r_shoulder); printf(" ");
    put_btn("L3", btn.l_stick); printf(" ");
    put_btn("R3", btn.r_stick);
    printf("                 R-Paddle: ");
    put_paddle(btn.r_paddle ? "ON " : "OFF", btn.r_paddle);
    printf("\n" ERASE);

    /* Row 3: system buttons */
    printf(ERASE "  ");
    put_btn("-", btn.minus); printf(" ");
    put_btn("+", btn.plus); printf(" ");
    put_btn("Home", btn.home); printf(" ");
    put_btn("Share", btn.share);
    printf("  ");
    put_btn("C", btn.c);
    printf("\n" ERASE);

    /* Row 4: triggers */
    printf(ERASE "  LT-digital: ");
    put_btn(btn.l_trigger_digital ? "ON " : "OFF", btn.l_trigger_digital);
    printf("  RT-digital: ");
    put_btn(btn.r_trigger_digital ? "ON " : "OFF", btn.r_trigger_digital);
    printf("\n" ERASE);

    /* Row 5: D-Pad */
    printf(ERASE "  D-Pad:   ");
    put_dpad(btn.d_up    ? "^" : ".", btn.d_up);
    printf("\n" ERASE "         ");
    put_dpad(btn.d_left  ? "<" : ".", btn.d_left);
    printf(" ");
    put_dpad(btn.d_right ? ">" : ".", btn.d_right);
    printf(" ");
    put_dpad(btn.d_down  ? "v" : ".", btn.d_down);
    printf("\n" ERASE);

    /* ===== Sticks ===== */
    printf(ERASE CYAN "--- Sticks ---\n" RESET);

    /* Map stick values to a 13x5 grid position */
    int lx_pos = (int)((float)lx / 32767.0f * 6.0f + 6.0f);
    int ly_pos = (int)((float)(-ly) / 32767.0f * 2.0f + 2.0f);
    int rx_pos = (int)((float)rx / 32767.0f * 6.0f + 6.0f);
    int ry_pos = (int)((float)(-ry) / 32767.0f * 2.0f + 2.0f);
    /* Clamp */
    if (lx_pos < 0) lx_pos = 0; if (lx_pos > 12) lx_pos = 12;
    if (ly_pos < 0) ly_pos = 0; if (ly_pos > 4)  ly_pos = 4;
    if (rx_pos < 0) rx_pos = 0; if (rx_pos > 12) rx_pos = 12;
    if (ry_pos < 0) ry_pos = 0; if (ry_pos > 4)  ry_pos = 4;

    printf(ERASE "  Left Stick:%10s  Right Stick:\n", "");
    printf(ERASE "  +-----------+          +-----------+\n");

    for (int row = 0; row < 5; row++) {
        printf(ERASE "  |");
        for (int col = 0; col < 11; col++) {
            if (row == ly_pos && col == lx_pos) {
                printf(INVERT "#" RESET);
            } else if (row == 2 && col == 5) {
                printf(DIM "." RESET);
            } else {
                printf(" ");
            }
        }
        printf("|          |");
        for (int col = 0; col < 11; col++) {
            if (row == ry_pos && col == rx_pos) {
                printf(INVERT "#" RESET);
            } else if (row == 2 && col == 5) {
                printf(DIM "." RESET);
            } else {
                printf(" ");
            }
        }
        printf("|\n" ERASE);
    }

    printf(ERASE "  +-----------+          +-----------+\n");
    printf(ERASE "  X:%+6d Y:%+6d      X:%+6d Y:%+6d\n" ERASE,
           lx, ly, rx, ry);

    /* ===== IMU ===== */
    printf(ERASE CYAN "--- IMU Sensors ---\n" RESET);
    if (imu_ok) {
        printf(ERASE "  Gyro (rad/s):  "
               "X:" YELLOW "%+8.4f" RESET "  Y:" YELLOW "%+8.4f" RESET "  Z:" YELLOW "%+8.4f" RESET "\n" ERASE,
               gyro[0], gyro[1], gyro[2]);
        printf(ERASE "  Accel (m/s^2): "
               "X:" YELLOW "%+8.4f" RESET "  Y:" YELLOW "%+8.4f" RESET "  Z:" YELLOW "%+8.4f" RESET "\n" ERASE,
               accel[0], accel[1], accel[2]);
    } else if (ns2pro_sensors_active(dev)) {
        printf(ERASE "  " YELLOW "Calibrating sensors... move the controller" RESET "\n" ERASE);
    } else {
        printf(ERASE "  " DIM "Waiting for sensor calibration... move controller" RESET "\n" ERASE);
    }

    /* ===== Footer ===== */
    printf(ERASE CYAN "====================================================\n" RESET);

    /* Rumble status */
    const char *rumble_str = "OFF";
    if (dev->rumble_lo_amp > 0 || dev->rumble_hi_amp > 0) {
        if (dev->rumble_hi_amp > 20000)      rumble_str = RED "MAX" RESET;
        else if (dev->rumble_hi_amp > 10000) rumble_str = YELLOW "HIGH" RESET;
        else                                 rumble_str = GREEN "ON" RESET;
    }
    printf(ERASE "  Rumble: %-20s  Sensors: ", rumble_str);
    printf(ns2pro_sensors_active(dev) ? GREEN "[ON]" RESET : DIM "[OFF]" RESET);
    printf("\n" ERASE);
    printf(ERASE "  " DIM "[R]umble [S]ensors [D]ebug [Q]uit" RESET "\n" ERASE);
    printf(ERASE CYAN "====================================================\n" RESET);

    /* ===== Debug ===== */
    if (g_debug_mode) {
        printf(ERASE "\n" YELLOW "--- Debug ---" RESET "\n" ERASE);
        printf(ERASE "  Stick raw:    LX=%+6d LY=%+6d  RX=%+6d RY=%+6d\n" ERASE,
               lx, ly, rx, ry);
        printf(ERASE "  Cal L: X(n=%u mx=%u mn=%u) Y(n=%u mx=%u mn=%u)\n" ERASE,
               dev->left_stick_cal.x.neutral, dev->left_stick_cal.x.max,
               dev->left_stick_cal.x.min,
               dev->left_stick_cal.y.neutral, dev->left_stick_cal.y.max,
               dev->left_stick_cal.y.min);
        printf(ERASE "  Cal R: X(n=%u mx=%u mn=%u) Y(n=%u mx=%u mn=%u)\n" ERASE,
               dev->right_stick_cal.x.neutral, dev->right_stick_cal.x.max,
               dev->right_stick_cal.x.min,
               dev->right_stick_cal.y.neutral, dev->right_stick_cal.y.max,
               dev->right_stick_cal.y.min);
        if (imu_ok) {
            printf(ERASE "  Sensor ts: %llu us  coeff: %llu  gyro_coeff: %.2f\n" ERASE,
                   (unsigned long long)ts, (unsigned long long)dev->sensor_ts_coeff,
                   dev->gyro_coeff);
        }
        printf(ERASE "  Rumble seq: %u  lo=%u hi=%u\n" ERASE,
               dev->rumble_seq, dev->rumble_lo_amp, dev->rumble_hi_amp);
    }

    fflush(stdout);
}
