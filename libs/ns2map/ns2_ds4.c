/*
 * ns2_ds4.c - NS2 Pro → DualShock 4 input mapping
 *
 * Converts NS2 Pro Controller state (from ns2pro.c) to a DS4_REPORT_EX
 * suitable for submission to ViGEmBus.
 *
 * Reference: ViGEm/Common.h for DS4_REPORT_EX structure and constants.
 */

#include "ns2_ds4.h"
#include <string.h>
#include <math.h>

/*
 * MUST include ViGEm/Common.h to get the actual DS4_REPORT_EX struct.
 * SAL annotations (_Out_ etc.) may not be defined in C mode; stub them.
 */
#ifndef _Out_
#define _Out_
#endif
#include "ViGEm/Common.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/*
 * DS4 gyro scale: 16 counts per deg/sec.
 * To convert rad/s → DS4 raw int16: gyro * (180/PI) * 16
 */
#define DS4_GYRO_SCALE  (16.0 * 180.0 / M_PI)   /* e.g. 1 rad/s → 916 counts */

/*
 * DS4 accel scale: 8192 counts per G.
 * To convert m/s² → DS4 raw int16: accel * (8192 / 9.80665)
 */
#define DS4_ACCEL_SCALE (8192.0 / 9.80665)

void ns2_ds4_map(const ns2pro_t *dev, void *ds4_report,
                  const remap_special_t *extra)
{
    PDS4_REPORT_EX r = (PDS4_REPORT_EX)ds4_report;
    memset(r, 0, sizeof(DS4_REPORT_EX));

    ns2pro_buttons_t b;
    ns2pro_get_buttons(dev, &b);
    int16_t lx, ly, rx, ry;
    ns2pro_get_sticks(dev, &lx, &ly, &rx, &ry);
    float gyro[3], accel[3];
    uint64_t ts;
    bool imu = ns2pro_get_imu(dev, gyro, accel, &ts);

    /* --- Sticks: NS2 16-bit signed → DS4 8-bit unsigned (center ~128) --- */
    r->Report.bThumbLX = (BYTE)((lx >> 8) + 128);
    r->Report.bThumbLY = (BYTE)((ly >> 8) + 128);
    r->Report.bThumbRX = (BYTE)((rx >> 8) + 128);
    r->Report.bThumbRY = (BYTE)((ry >> 8) + 128);

    /* --- Buttons --- */
    USHORT btns = 0;
    if (b.a) btns |= DS4_BUTTON_CIRCLE;
    if (b.b) btns |= DS4_BUTTON_CROSS;
    if (b.y) btns |= DS4_BUTTON_SQUARE;
    if (b.x) btns |= DS4_BUTTON_TRIANGLE;
    if (b.l_shoulder) btns |= DS4_BUTTON_SHOULDER_LEFT;
    if (b.r_shoulder) btns |= DS4_BUTTON_SHOULDER_RIGHT;
    if (b.l_stick)    btns |= DS4_BUTTON_THUMB_LEFT;
    if (b.r_stick)    btns |= DS4_BUTTON_THUMB_RIGHT;
    if (b.minus)      btns |= DS4_BUTTON_SHARE;
    if (b.plus)       btns |= DS4_BUTTON_OPTIONS;

    /* D-Pad (low 4 bits of wButtons) */
    if      (b.d_up    && b.d_right) btns |= DS4_BUTTON_DPAD_NORTHEAST;
    else if (b.d_up    && b.d_left)  btns |= DS4_BUTTON_DPAD_NORTHWEST;
    else if (b.d_down  && b.d_right) btns |= DS4_BUTTON_DPAD_SOUTHEAST;
    else if (b.d_down  && b.d_left)  btns |= DS4_BUTTON_DPAD_SOUTHWEST;
    else if (b.d_up)                 btns |= DS4_BUTTON_DPAD_NORTH;
    else if (b.d_down)               btns |= DS4_BUTTON_DPAD_SOUTH;
    else if (b.d_left)               btns |= DS4_BUTTON_DPAD_WEST;
    else if (b.d_right)              btns |= DS4_BUTTON_DPAD_EAST;
    else                             btns |= DS4_BUTTON_DPAD_NONE;

    r->Report.wButtons = btns;

    /* --- Special buttons + 6-bit frame counter ---
     * DS4 embeds a rolling counter in bSpecial[7:2] that some games
     * (RE4, HD2) use to detect fresh data. Without it, they discard IMU. */
    static BYTE framectr = 0;
    framectr = (framectr + 1) & 0x3F;  /* 6-bit, wraps at 64 */
    BYTE sp = (BYTE)(framectr << 2);
    if (extra) {
        if (extra->ps)       sp |= DS4_SPECIAL_BUTTON_PS;
        if (extra->touchpad) sp |= DS4_SPECIAL_BUTTON_TOUCHPAD;
    }
    /* Default mappings: only if not overridden by remap */
    if (b.home  && !(extra && extra->ps))       sp |= DS4_SPECIAL_BUTTON_PS;
    if (b.share && !(extra && extra->touchpad)) sp |= DS4_SPECIAL_BUTTON_TOUCHPAD;
    r->Report.bSpecial = sp;

    /* --- Triggers --- */
    r->Report.bTriggerL = b.l_trigger_digital ? 255 : 0;
    r->Report.bTriggerR = b.r_trigger_digital ? 255 : 0;

    /* --- Timestamp: real DS4 increments by ~750 per 4ms frame at 250Hz.
     * Unit is 5.33us. Games (RE4, HD2) integrate gyro using this delta:
     *   angle_delta = gyro_raw/16 * timestamp_delta * 5.33e-6
     * Wrong increment makes gyro appear stationary even with raw data present. */
    static USHORT tsc = 0;
    tsc += 750;
    r->Report.wTimestamp = tsc;

    /* --- Battery: level=9 (90%), USB powered, fully charged --- */
    r->Report.bBatteryLvl        = 0x19;  /* lower nibble=9, bit4=USB */
    r->Report.bBatteryLvlSpecial = 0x1B;  /* USB charging + level=11 */

    /* --- IMU ---
     * Use NS2 raw 16-bit values directly. Both NS2 and DS4 use ~±2000 deg/s
     * range mapped to int16, so values are directly compatible.
     * Going through rad/s float intermediate loses precision and introduces
     * scaling mismatch. DS4Windows uses the same direct-pass approach. */
    r->Report.wGyroX  = dev->gyro_raw[0];
    r->Report.wGyroY  = dev->gyro_raw[1];
    r->Report.wGyroZ  = dev->gyro_raw[2];
    r->Report.wAccelX = dev->accel_raw[0];
    r->Report.wAccelY = dev->accel_raw[1];
    r->Report.wAccelZ = dev->accel_raw[2];
    (void)gyro; (void)accel; (void)imu;

    /* --- Touch: indicate 1 stale touch packet (signals sensor subsystem active) ---
     * Some games check bTouchPacketsN > 0 before parsing IMU data. */
    r->Report.bTouchPacketsN = 1;
    /* sCurrentTouch and sPreviousTouch remain zero (no actual touch data).
     * IS active-low: bIsUpTrackingNum1/2 = 0 means finger IS touching.
     * Set to non-zero to indicate "no finger." */
    r->Report.sCurrentTouch.bIsUpTrackingNum1    = 0x80;
    r->Report.sCurrentTouch.bIsUpTrackingNum2    = 0x80;
    r->Report.sPreviousTouch[0].bIsUpTrackingNum1 = 0x80;
    r->Report.sPreviousTouch[0].bIsUpTrackingNum2 = 0x80;
    r->Report.sPreviousTouch[1].bIsUpTrackingNum1 = 0x80;
    r->Report.sPreviousTouch[1].bIsUpTrackingNum2 = 0x80;
}

void ns2_ds4_rumble(ns2pro_t *dev, uint8_t large_motor, uint8_t small_motor)
{
    uint16_t hi = (uint16_t)large_motor << 8;
    uint16_t lo = (uint16_t)small_motor << 8;
    ns2pro_set_rumble(dev, lo, hi);
}
