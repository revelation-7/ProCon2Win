/*
 * ns2_ds4.h - NS2 Pro 鈫?DualShock 4 input mapping
 */
#ifndef NS2_DS4_H
#define NS2_DS4_H
#include "ns2input.h"
#include "ns2_remap.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Fill a DS4_REPORT_EX from NS2 Pro state.
 * extra: optional remap_special_t for touchpad/ps overrides. */
void ns2_ds4_map(const ns2pro_t *dev, void *ds4_report_ex,
                  const remap_special_t *extra);

/* Map DS4 output (LargeMotor/SmallMotor) to NS2 HD rumble amplitudes. */
void ns2_ds4_rumble(ns2pro_t *dev, uint8_t large_motor, uint8_t small_motor);

#ifdef __cplusplus
}
#endif
#endif
