/*
 * shared_state.h - Thread-safe state between proxy thread and UI thread
 */
#ifndef SHARED_STATE_H
#define SHARED_STATE_H

#include "ns2input.h"
#include <stdint.h>
#include <windows.h>

typedef struct {
    SRWLOCK lock;

    /* Device state snapshot */
    ns2pro_buttons_t    buttons;
    ns2pro_stick_state_t left_stick;
    ns2pro_stick_state_t right_stick;
    float               gyro[3];
    float               accel[3];
    uint64_t            sensor_ts;
    uint64_t            packet_count;
    uint16_t            rumble_lo;
    uint16_t            rumble_hi;

    /* Proxy status */
    bool   proxy_running;
    char   proxy_status[256];
    bool   use_ds4;
    bool   use_x360;
    uint64_t frame;
    bool   device_ready;
} shared_state_t;

static inline void ss_init(shared_state_t *s)
{
    memset(s, 0, sizeof(*s));
    InitializeSRWLock(&s->lock);
}

static inline void ss_snapshot(shared_state_t *s, const ns2pro_t *dev)
{
    AcquireSRWLockExclusive(&s->lock);
    s->buttons      = dev->buttons;
    s->left_stick   = dev->left_stick;
    s->right_stick  = dev->right_stick;
    memcpy(s->gyro, dev->gyro, sizeof(s->gyro));
    memcpy(s->accel, dev->accel, sizeof(s->accel));
    s->sensor_ts    = dev->sensor_timestamp;
    s->packet_count = dev->packet_count;
    s->rumble_lo    = dev->rumble_lo_amp;
    s->rumble_hi    = dev->rumble_hi_amp;
    s->device_ready = true;
    ReleaseSRWLockExclusive(&s->lock);
}

/* Read a copy of the shared state under lock */
static inline void ss_read(shared_state_t *s, shared_state_t *dst)
{
    AcquireSRWLockShared(&s->lock);
    *dst = *s;
    ReleaseSRWLockShared(&s->lock);
}

/* Update proxy status fields */
static inline void ss_set_status(shared_state_t *s, bool running, const char *status)
{
    AcquireSRWLockExclusive(&s->lock);
    s->proxy_running = running;
    if (status) strncpy(s->proxy_status, status, sizeof(s->proxy_status) - 1);
    ReleaseSRWLockExclusive(&s->lock);
}

static inline void ss_set_mode(shared_state_t *s, bool ds4, bool x360)
{
    AcquireSRWLockExclusive(&s->lock);
    s->use_ds4 = ds4;
    s->use_x360 = x360;
    ReleaseSRWLockExclusive(&s->lock);
}

static inline void ss_set_frame(shared_state_t *s, uint64_t frame)
{
    AcquireSRWLockExclusive(&s->lock);
    s->frame = frame;
    ReleaseSRWLockExclusive(&s->lock);
}

#endif
