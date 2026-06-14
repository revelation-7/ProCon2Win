/*
 * ns2_x360.h - NS2 Pro 鈫?Xbox 360 (XInput) input mapping
 */
#ifndef NS2_X360_H
#define NS2_X360_H
#include "ns2input.h"
#include "ns2_remap.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void ns2_x360_map(const ns2pro_t *dev, void *xusb_report,
                   const remap_special_t *extra);
void ns2_x360_rumble(ns2pro_t *dev, uint8_t large_motor, uint8_t small_motor);

#ifdef __cplusplus
}
#endif
#endif
