/*
 * ns2pro.h - Nintendo Switch 2 Pro Controller USB Protocol Library
 *
 * Protocol constants, data structures, and public API extracted from:
 *   SDL/src/joystick/hidapi/SDL_hidapi_switch2.c  (Valve Corporation, zlib)
 *   SDL/src/joystick/usb_ids.h
 *
 * This is a standalone C library. Only dependency: libusb-1.0.
 */

#ifndef NS2INPUT_H
#define NS2INPUT_H

#include <stdint.h>
#include <stdbool.h>
#include <libusb.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ======================================================================
 * USB Identification (SDL: usb_ids.h)
 * ====================================================================== */
#define NS2_VID                     0x057E
#define NS2_PID_PRO                 0x2069
#define NS2_PID_JOYCON_LEFT         0x2067
#define NS2_PID_JOYCON_RIGHT        0x2066
#define NS2_PID_JOYCON_PAIR         0x2068
#define NS2_PID_GAMECUBE            0x2073

/* ======================================================================
 * Protocol Constants (SDL: SDL_hidapi_switch2.c)
 * ====================================================================== */
#define NS2_PACKET_SIZE             64
#define NS2_FLASH_READ_SIZE         0x50
#define NS2_FLASH_DATA_OFFSET       0x10
#define NS2_FLASH_DATA_LENGTH       0x40

#define RUMBLE_MAX                  29000
#define RUMBLE_INTERVAL_MS          12
#define RUMBLE_DEFAULT_HI_FREQ      0x187
#define RUMBLE_DEFAULT_LO_FREQ      0x112

#define SENSOR_TS_COEFF_DEFAULT     10000
#define GYRO_COEFF_DEFAULT          34.8f
#define ACCEL_SCALE                 (9.80665f * 8.0f / 32767.0f)
#define ACCEL_SCALE_GYRO            (GYRO_COEFF_DEFAULT / 32767.0f)

/* Flash memory addresses for calibration data (SDL: lines 433-492) */
#define FLASH_SERIAL                0x13000
#define FLASH_GYRO_BIAS             0x13040
#define FLASH_LEFT_STICK_CAL        0x13080
#define FLASH_RIGHT_STICK_CAL       0x130C0
#define FLASH_ACCEL_BIAS            0x13100
#define FLASH_TRIGGER_CAL           0x13140  /* GameCube only */
#define FLASH_USER_LEFT_CAL         0x1FC040
#define FLASH_USER_RIGHT_CAL        0x1FC080

/* User calibration magic bytes */
#define USER_CAL_MAGIC_0            0xB2
#define USER_CAL_MAGIC_1            0xA1

/* ======================================================================
 * Data Structures
 * ====================================================================== */

/* Axis calibration triplet (SDL: Switch2_AxisCalibration, line 77-82) */
typedef struct {
    uint16_t neutral;
    uint16_t max;
    uint16_t min;
} ns2_axis_cal_t;

/* Stick calibration = X + Y axes (SDL: Switch2_StickCalibration, line 84-88) */
typedef struct {
    ns2_axis_cal_t x;
    ns2_axis_cal_t y;
} ns2_stick_cal_t;

/* Button state (parsed from data[5-8] of the 64-byte input packet)
 * Bit mapping from SDL HandleSwitchProState (lines 944-1028) */
typedef struct {
    /* data[5] */
    bool y;
    bool x;
    bool b;
    bool a;
    bool r_shoulder;
    bool r_trigger_digital;  /* digital threshold for analog trigger */
    /* data[6] */
    bool minus;
    bool plus;
    bool r_stick;
    bool l_stick;
    bool home;
    bool share;
    bool c;                   /* "C" button - new on Switch 2 */
    /* data[7] */
    bool d_up;
    bool d_down;
    bool d_left;
    bool d_right;
    bool l_shoulder;
    bool l_trigger_digital;  /* digital threshold for analog trigger */
    /* data[8] */
    bool r_paddle;
    bool l_paddle;
} ns2pro_buttons_t;

/* Stick state (calibrated, range -32768 to 32767) */
typedef struct {
    int16_t x;
    int16_t y;
} ns2pro_stick_state_t;

/* Main device context (simplified from SDL_DriverSwitch2_Context, line 91-134) */
typedef struct {
    /* libusb handles */
    libusb_context       *usb_ctx;
    libusb_device_handle *dev_handle;
    uint8_t               in_endpoint;       /* bulk IN on interface 1 (init/flash) */
    uint8_t               out_endpoint;      /* bulk OUT on interface 1 (init/rumble) */
    uint8_t               intr_in_endpoint;  /* interrupt IN on interface 0 (input data) */
    uint8_t               intr_out_endpoint; /* interrupt OUT on interface 0 (rumble output!) */
    uint8_t               interface_number;  /* interface 1 (bulk) */
    bool                  interface1_claimed;
    bool                  interface0_claimed;

    /* Product ID (determines parsing variant) */
    uint16_t              product_id;

    /* Calibration data */
    ns2_stick_cal_t       left_stick_cal;
    ns2_stick_cal_t       right_stick_cal;
    float                 gyro_bias[3];    /* x, y, z */
    float                 accel_bias[3];   /* x, y, z */
    uint8_t               left_trigger_zero;
    uint8_t               right_trigger_zero;

    /* Serial number */
    char                  serial[18];

    /* Sensor auto-detection (SDL: lines 1149-1183) */
    bool                  sensors_ready;
    bool                  sensors_enabled;
    int                   sensor_sample_count;
    uint64_t              first_sensor_timestamp;
    uint64_t              sensor_ts_coeff;  /* microseconds per timestamp unit * 10 */
    float                 gyro_coeff;

    /* Runtime gyro zero calibration */
    float                 gyro_cal_sum[3];  /* accumulator */
    float                 gyro_cal[3];      /* computed zero offset */
    int                   gyro_cal_count;   /* samples collected */
    int32_t               gyro_raw_cal_sum[3];
    int16_t               gyro_raw_cal[3];
#define GYRO_CAL_SAMPLES 200               /* ~0.8s at 250Hz */

    /* Parsed state */
    ns2pro_buttons_t      buttons;
    ns2pro_stick_state_t  left_stick;
    ns2pro_stick_state_t  right_stick;
    float                 gyro[3];          /* rad/s */
    float                 accel[3];         /* m/s² */
    /* Raw 16-bit sensor values (after bias subtraction).
     * NS2 raw scale ~equivalent to DS4 raw scale (both ±2000 deg/s full range).
     * Order: [0]=pitch [1]=yaw [2]=roll. */
    int16_t               gyro_raw[3];
    int16_t               accel_raw[3];
    uint64_t              sensor_timestamp;

    /* Rumble state (SDL: UpdateRumble, lines 1040-1111) */
    uint32_t              rumble_seq;
    uint16_t              rumble_lo_amp;
    uint16_t              rumble_hi_amp;
    bool                  rumble_updated;
    uint64_t              rumble_timestamp;

    /* Packet counter */
    uint64_t              packet_count;
} ns2pro_t;

/* ======================================================================
 * Public API
 * ====================================================================== */

/* Find and initialize the controller.
 * Scans USB bus for VID=0x057E PID=0x2069, claims interface, reads
 * calibration data, and sends the init sequence.
 * Returns 0 on success, negative on error. */
int  ns2pro_find_and_open(ns2pro_t *dev);

/* Close the controller and release all resources. */
void ns2pro_close(ns2pro_t *dev);

/* Poll for one input packet (non-blocking).
 * Returns >0 on success (packet size), 0 if no data, negative on error/disconnect. */
int  ns2pro_poll(ns2pro_t *dev);

/* Get parsed button state. */
void ns2pro_get_buttons(const ns2pro_t *dev, ns2pro_buttons_t *out);

/* Get calibrated stick positions (-32768 to 32767). */
void ns2pro_get_sticks(const ns2pro_t *dev,
                       int16_t *lx, int16_t *ly,
                       int16_t *rx, int16_t *ry);

/* Get trigger digital states. */
void ns2pro_get_triggers(const ns2pro_t *dev, bool *lt, bool *rt);

/* Get IMU sensor data. gyro in rad/s, accel in m/s².
 * Returns false if sensors not ready. */
bool ns2pro_get_imu(const ns2pro_t *dev,
                    float gyro[3], float accel[3], uint64_t *ts);

/* Get device serial number. */
const char *ns2pro_get_serial(const ns2pro_t *dev);

/* Get packet count for display. */
uint64_t ns2pro_get_packet_count(const ns2pro_t *dev);

/* Set HD rumble amplitude (0 to 65535, clamped to RUMBLE_MAX=29000).
 * Set both to 0 to stop rumble. */
void ns2pro_set_rumble(ns2pro_t *dev, uint16_t low_amp, uint16_t high_amp);

/* Enable or disable IMU sensors. */
void ns2pro_set_sensors(ns2pro_t *dev, bool enable);

/* Check if sensors are active. */
bool ns2pro_sensors_active(const ns2pro_t *dev);

/* Send a rumble packet to the device (call periodically while rumble is active) */
int  ns2pro_send_rumble_packet(ns2pro_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* NS2INPUT_H */
