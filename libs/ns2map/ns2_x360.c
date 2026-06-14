/*
 * ns2_x360.c - NS2 Pro 鈫?Xbox 360 (XInput) input mapping
 *
 * XUSB_REPORT layout (ViGEm/Common.h):
 *   USHORT wButtons;
 *   BYTE   bLeftTrigger;
 *   BYTE   bRightTrigger;
 *   SHORT  sThumbLX, sThumbLY, sThumbRX, sThumbRY;
 *
 * XUSB Buttons:
 *   A=0x1000 B=0x2000 X=0x4000 Y=0x8000
 *   DPAD_U=1 D=2 L=4 R=8
 *   START=0x10 BACK=0x20 L_THUMB=0x40 R_THUMB=0x80
 *   L_SHOULDER=0x100 R_SHOULDER=0x200 GUIDE=0x400
 */

#include "ns2_x360.h"
#include <string.h>

enum {
    XUSB_DPAD_U = 0x0001,
    XUSB_DPAD_D = 0x0002,
    XUSB_DPAD_L = 0x0004,
    XUSB_DPAD_R = 0x0008,
    XUSB_START  = 0x0010,
    XUSB_BACK   = 0x0020,
    XUSB_LTHUMB = 0x0040,
    XUSB_RTHUMB = 0x0080,
    XUSB_LSHLDR = 0x0100,
    XUSB_RSHLDR = 0x0200,
    XUSB_GUIDE  = 0x0400,
    XUSB_A      = 0x1000,
    XUSB_B      = 0x2000,
    XUSB_X      = 0x4000,
    XUSB_Y      = 0x8000,
};

void ns2_x360_map(const ns2pro_t *dev, void *xusb_report,
                   const remap_special_t *extra)
{
    uint8_t *buf = (uint8_t *)xusb_report;
    memset(buf, 0, 12);  /* XUSB_REPORT = 12 bytes */

    ns2pro_buttons_t b;
    ns2pro_get_buttons(dev, &b);
    int16_t lx, ly, rx, ry;
    ns2pro_get_sticks(dev, &lx, &ly, &rx, &ry);

    /* --- Buttons (offset 0-1, 16-bit bitmask) --- */
    uint16_t btns = 0;
    if (b.b) btns |= XUSB_A;           /* NS2 B = X360 A (South) */
    if (b.a) btns |= XUSB_B;           /* NS2 A = X360 B (East) */
    if (b.y) btns |= XUSB_X;           /* NS2 Y = X360 X (West) */
    if (b.x) btns |= XUSB_Y;           /* NS2 X = X360 Y (North) */
    if (b.l_shoulder) btns |= XUSB_LSHLDR;
    if (b.r_shoulder) btns |= XUSB_RSHLDR;
    if (b.l_stick)    btns |= XUSB_LTHUMB;
    if (b.r_stick)    btns |= XUSB_RTHUMB;
    if (b.minus)      btns |= XUSB_BACK;
    if (b.plus)       btns |= XUSB_START;
    if ((extra && extra->guide) || (b.home && !(extra && extra->ps)))
        btns |= XUSB_GUIDE;
    /* D-Pad */
    if (b.d_up)       btns |= XUSB_DPAD_U;
    if (b.d_down)     btns |= XUSB_DPAD_D;
    if (b.d_left)     btns |= XUSB_DPAD_L;
    if (b.d_right)    btns |= XUSB_DPAD_R;

    buf[0] = (uint8_t)(btns & 0xFF);
    buf[1] = (uint8_t)(btns >> 8);

    /* --- Triggers (offset 2-3) --- */
    buf[2] = b.l_trigger_digital ? 255 : 0;
    buf[3] = b.r_trigger_digital ? 255 : 0;

    /* --- Sticks (offset 4-11, 16-bit signed LE) --- */
#define CLAMP16(v) ((v) > 32767 ? 32767 : (v) < -32768 ? -32768 : (int16_t)(v))
    *(int16_t *)(buf + 4) = lx;
    *(int16_t *)(buf + 6) = CLAMP16(-(int32_t)ly);   /* X360 Y invert */
    *(int16_t *)(buf + 8) = rx;
    *(int16_t *)(buf + 10) = CLAMP16(-(int32_t)ry);  /* X360 Y invert */
}

void ns2_x360_rumble(ns2pro_t *dev, uint8_t large_motor, uint8_t small_motor)
{
    uint16_t hi = (uint16_t)large_motor << 8;
    uint16_t lo = (uint16_t)small_motor << 8;
    ns2pro_set_rumble(dev, lo, hi);
}
