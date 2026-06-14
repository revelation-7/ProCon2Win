/*
 * display.h - Fixed-layout console dashboard for NS2 Pro Controller
 */
#ifndef DISPLAY_H
#define DISPLAY_H
#include "ns2input.h"
#include <stdint.h>

void display_init(void);
void display_render(const ns2pro_t *dev, uint64_t elapsed_ms);
void display_restore(void);

#endif
