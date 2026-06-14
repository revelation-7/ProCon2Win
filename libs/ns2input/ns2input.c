/*
 * ns2pro.c - Nintendo Switch 2 Pro Controller USB Protocol Implementation
 *
 * Protocol logic extracted from SDL's SDL_hidapi_switch2.c
 * (Copyright Valve Corporation, under SDL zlib license).
 *
 * Line number annotations reference: SDL/src/joystick/hidapi/SDL_hidapi_switch2.c
 */

#include "ns2input.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ======================================================================
 * Low-level USB Helpers
 * ====================================================================== */

/* Send bulk data on OUT endpoint.
 * SDL reference: SendBulkData(), lines 157-170 */
static int send_bulk(const ns2pro_t *dev, const uint8_t *data, int size)
{
    int transferred = 0;
    int ret = libusb_bulk_transfer(dev->dev_handle, dev->out_endpoint,
                                   (unsigned char *)data, size,
                                   &transferred, 1000);
    if (ret < 0) {
        return ret;
    }
    return transferred;
}

/* Receive bulk data on IN endpoint, reading in 64-byte chunks.
 * SDL reference: RecvBulkData(), lines 172-201 */
static int recv_bulk(const ns2pro_t *dev, uint8_t *data, int size)
{
    int total = 0;
    while (size > 0) {
        int chunk = (size > 64) ? 64 : size;
        int transferred = 0;
        int ret = libusb_bulk_transfer(dev->dev_handle, dev->in_endpoint,
                                       data, chunk, &transferred, 100);
        if (ret < 0) {
            return ret;
        }
        total += transferred;
        size -= transferred;
        data += chunk;
        if (transferred < chunk) {
            break;  /* short transfer */
        }
    }
    return total;
}

/* ======================================================================
 * Endpoint Discovery (SDL: FindBulkEndpoints, lines 329-366)
 * ====================================================================== */

/* Scan USB configuration for endpoints:
 * - Interface 0: interrupt IN (HID input reports - where state data arrives!)
 * - Interface 1: bulk IN/OUT (init commands, flash reads, rumble output) */
static int find_endpoints(libusb_device_handle *handle,
                          uint8_t *bulk_iface, uint8_t *out_ep, uint8_t *in_ep,
                          uint8_t *intr_in_ep, uint8_t *intr_out_ep)
{
    libusb_device *dev = libusb_get_device(handle);
    struct libusb_config_descriptor *config = NULL;
    int bulk_found = 0;
    int intr_found = 0;

    if (libusb_get_config_descriptor(dev, 0, &config) != 0) {
        return -1;
    }

    for (int i = 0; i < config->bNumInterfaces; i++) {
        const struct libusb_interface *iface = &config->interface[i];
        for (int j = 0; j < iface->num_altsetting; j++) {
            const struct libusb_interface_descriptor *altsetting = &iface->altsetting[j];

            /* Interface 0: look for interrupt IN (input) and interrupt OUT (rumble) */
            if (altsetting->bInterfaceNumber == 0) {
                for (int k = 0; k < altsetting->bNumEndpoints; k++) {
                    const struct libusb_endpoint_descriptor *ep = &altsetting->endpoint[k];
                    if ((ep->bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) == LIBUSB_TRANSFER_TYPE_INTERRUPT) {
                        if ((ep->bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_IN) {
                            *intr_in_ep = ep->bEndpointAddress;
                            intr_found |= 1;
                        } else {
                            *intr_out_ep = ep->bEndpointAddress;
                            intr_found |= 2;
                        }
                    }
                }
            }

            /* Interface 1: look for bulk IN/OUT */
            if (altsetting->bInterfaceNumber == 1) {
                for (int k = 0; k < altsetting->bNumEndpoints; k++) {
                    const struct libusb_endpoint_descriptor *ep = &altsetting->endpoint[k];
                    if ((ep->bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) == LIBUSB_TRANSFER_TYPE_BULK) {
                        *bulk_iface = altsetting->bInterfaceNumber;
                        if ((ep->bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_OUT) {
                            *out_ep = ep->bEndpointAddress;
                            bulk_found |= 1;
                        }
                        if ((ep->bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_IN) {
                            *in_ep = ep->bEndpointAddress;
                            bulk_found |= 2;
                        }
                    }
                }
            }
        }
    }

    libusb_free_config_descriptor(config);

    if (bulk_found != 3) {
        fprintf(stderr, "Bulk endpoints on iface 1: found only %d/2\n", bulk_found);
        return -1;
    }
    if (intr_found != 3) {
        fprintf(stderr, "Interrupt endpoints on iface 0: found only %d/2 (IN+OUT needed)\n", intr_found);
        return -1;
    }
    return 0;
}

/* ======================================================================
 * Flash Memory Read (SDL: ReadFlashBlock, lines 252-278)
 * ====================================================================== */

/* Read a 0x40-byte block from SPI flash at the given address */
static int read_flash_block(const ns2pro_t *dev, uint32_t address, uint8_t *out)
{
    uint8_t cmd[16] = {
        0x02, 0x91, 0x00, 0x01, 0x00, 0x08, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };
    uint8_t buf[NS2_FLASH_READ_SIZE];
    int ret;

    /* Encode flash address (32-bit LE) at cmd[12-15] */
    cmd[12] = (uint8_t)(address);
    cmd[13] = (uint8_t)(address >> 8);
    cmd[14] = (uint8_t)(address >> 16);
    cmd[15] = (uint8_t)(address >> 24);

    ret = send_bulk(dev, cmd, sizeof(cmd));
    if (ret < 0) return ret;

    ret = recv_bulk(dev, buf, sizeof(buf));
    if (ret < 0) return ret;

    /* Data starts at offset 0x10, length 0x40 */
    memcpy(out, &buf[NS2_FLASH_DATA_OFFSET], NS2_FLASH_DATA_LENGTH);
    return 0;
}

/* ======================================================================
 * Calibration Parsing (SDL: ParseStickCalibration, lines 136-155)
 * ====================================================================== */

/* Parse 9-byte packed stick calibration */
static void parse_stick_cal(const uint8_t *data, ns2_stick_cal_t *stick)
{
    stick->x.neutral  = data[0] | ((data[1] & 0x0F) << 8);
    stick->y.neutral  = (data[1] >> 4) | (data[2] << 4);
    stick->x.max      = data[3] | ((data[4] & 0x0F) << 8);
    stick->y.max      = (data[4] >> 4) | (data[5] << 4);
    stick->x.min      = data[6] | ((data[7] & 0x0F) << 8);
    stick->y.min      = (data[7] >> 4) | (data[8] << 4);
}

/* ======================================================================
 * Stick Value Calculation (SDL: MapJoystickAxis, lines 203-221)
 * ====================================================================== */

/* Apply calibration to a raw 12-bit stick value, returning -32768 to 32767 */
static int16_t calc_stick(float raw_value, const ns2_axis_cal_t *cal, bool invert)
{
    int16_t mapped;

    if (cal && cal->neutral != 0 && cal->min != 0 && cal->max != 0) {
        float value = raw_value - (float)cal->neutral;
        if (value < 0.0f) {
            value = value / (float)cal->min;
        } else {
            value = value / (float)cal->max;
        }
        /* Clamp to [-1, 1] then scale to int16 */
        if (value > 1.0f) value = 1.0f;
        if (value < -1.0f) value = -1.0f;
        mapped = (int16_t)(value * 32767.0f);
    } else {
        /* No calibration - remap 0..4096 to full range */
        mapped = (int16_t)((raw_value / 4096.0f - 0.5f) * 65535.0f);
    }

    if (invert) {
        mapped = ~mapped;
    }
    return mapped;
}

/* ======================================================================
 * Init Sequence (SDL: HIDAPI_DriverSwitch2_InitUSB, lines 368-507)
 * ====================================================================== */

/* Send all 10 init commands. Each command is followed by a dummy IN read.
 * SDL reference: lines 392-504 */
static int send_init_sequence(ns2pro_t *dev)
{
    /* Init command table
     * Each entry: { bytes..., [5]=payload_length }
     * Total packet length = data[5] + 8 bytes (header) */
    const uint8_t *init_cmds[] = {
        /* Cmd 1: unknown, 8 bytes */
        (const uint8_t[]){ 0x07, 0x91, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00 },
        /* Cmd 2: set feature output bit mask, 12 bytes */
        (const uint8_t[]){ 0x0C, 0x91, 0x00, 0x02, 0x00, 0x04, 0x00, 0x00, 0x27, 0x00, 0x00, 0x00 },
        /* Cmd 3: unknown, 8 bytes */
        (const uint8_t[]){ 0x11, 0x91, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00 },
        /* Cmd 4: set rumble config, 28 bytes */
        (const uint8_t[]){ 0x0A, 0x91, 0x00, 0x08, 0x00, 0x14, 0x00, 0x00,
                           0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                           0xFF, 0x35, 0x00, 0x46, 0x00, 0x00, 0x00, 0x00,
                           0x00, 0x00, 0x00, 0x00 },
        /* Cmd 5: enable feature output bits, 12 bytes */
        (const uint8_t[]){ 0x0C, 0x91, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x27, 0x00, 0x00, 0x00 },
        /* Cmd 6: unknown, 8 bytes */
        (const uint8_t[]){ 0x01, 0x91, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x00 },
        /* Cmd 7: enable rumble, 8 bytes */
        (const uint8_t[]){ 0x01, 0x91, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00 },
        /* Cmd 8: enable grip buttons, 12 bytes */
        (const uint8_t[]){ 0x08, 0x91, 0x00, 0x02, 0x00, 0x04, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00 },
        /* Cmd 9: set report format, 12 bytes */
        (const uint8_t[]){ 0x03, 0x91, 0x00, 0x0A, 0x00, 0x04, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00 },
        /* Cmd 10: start output, 16 bytes */
        (const uint8_t[]){ 0x03, 0x91, 0x00, 0x0D, 0x00, 0x08, 0x00, 0x00,
                           0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
        NULL
    };

    uint8_t dummy[0x40];
    for (int i = 0; init_cmds[i] != NULL; i++) {
        int len = init_cmds[i][5] + 8;  /* data[5] = payload length, +8 byte header */
        int ret = send_bulk(dev, init_cmds[i], len);
        if (ret < 0) {
            fprintf(stderr, "Init command %d failed: %d\n", i, ret);
            return ret;
        }
        /* Dummy read after each command */
        recv_bulk(dev, dummy, sizeof(dummy));
    }
    return 0;
}

/* Read all calibration data from flash and populate the device context.
 * SDL reference: lines 431-496 */
static int read_calibration(ns2pro_t *dev)
{
    uint8_t cal_data[NS2_FLASH_DATA_LENGTH];
    int ret;

    /* Serial number at 0x13000 (17 chars at offset 2) */
    ret = read_flash_block(dev, FLASH_SERIAL, cal_data);
    if (ret == 0) {
        memcpy(dev->serial, &cal_data[2], 17);
        dev->serial[17] = '\0';
    } else {
        fprintf(stderr, "Warning: couldn't read serial number: %d\n", ret);
        strcpy(dev->serial, "unknown");
    }

    /* Gyro bias at 0x13040 (floats at +4, +8, +12) */
    ret = read_flash_block(dev, FLASH_GYRO_BIAS, cal_data);
    if (ret == 0) {
        memcpy(&dev->gyro_bias[0], &cal_data[4], 4);
        memcpy(&dev->gyro_bias[1], &cal_data[8], 4);
        memcpy(&dev->gyro_bias[2], &cal_data[12], 4);
    } else {
        fprintf(stderr, "Warning: couldn't read gyro bias: %d\n", ret);
    }

    /* Left stick factory calibration at 0x13080 (data at offset 0x28) */
    ret = read_flash_block(dev, FLASH_LEFT_STICK_CAL, cal_data);
    if (ret == 0) {
        parse_stick_cal(&cal_data[0x28], &dev->left_stick_cal);
    } else {
        fprintf(stderr, "Warning: couldn't read left stick cal: %d\n", ret);
    }

    /* Right stick factory calibration at 0x130C0 (data at offset 0x28) */
    ret = read_flash_block(dev, FLASH_RIGHT_STICK_CAL, cal_data);
    if (ret == 0) {
        parse_stick_cal(&cal_data[0x28], &dev->right_stick_cal);
    } else {
        fprintf(stderr, "Warning: couldn't read right stick cal: %d\n", ret);
    }

    /* Accel bias at 0x13100 (floats at +12, +16, +20) */
    ret = read_flash_block(dev, FLASH_ACCEL_BIAS, cal_data);
    if (ret == 0) {
        memcpy(&dev->accel_bias[0], &cal_data[12], 4);
        memcpy(&dev->accel_bias[1], &cal_data[16], 4);
        memcpy(&dev->accel_bias[2], &cal_data[20], 4);
    } else {
        fprintf(stderr, "Warning: couldn't read accel bias: %d\n", ret);
    }

    /* Trigger calibration for GameCube controller only */
    if (dev->product_id == NS2_PID_GAMECUBE) {
        ret = read_flash_block(dev, FLASH_TRIGGER_CAL, cal_data);
        if (ret == 0) {
            dev->left_trigger_zero = cal_data[0];
            dev->right_trigger_zero = cal_data[1];
        }
    }

    /* User left stick calibration at 0x1FC040 (if magic bytes present) */
    ret = read_flash_block(dev, FLASH_USER_LEFT_CAL, cal_data);
    if (ret == 0 && cal_data[0] == USER_CAL_MAGIC_0 && cal_data[1] == USER_CAL_MAGIC_1) {
        parse_stick_cal(&cal_data[2], &dev->left_stick_cal);
    }

    /* User right stick calibration at 0x1FC080 */
    ret = read_flash_block(dev, FLASH_USER_RIGHT_CAL, cal_data);
    if (ret == 0 && cal_data[0] == USER_CAL_MAGIC_0 && cal_data[1] == USER_CAL_MAGIC_1) {
        parse_stick_cal(&cal_data[2], &dev->right_stick_cal);
    }

    return 0;
}

/* Enable/disable IMU sensors via feature command.
 * SDL reference: SetJoystickSensorsEnabled, lines 662-682 */
static int send_sensor_command(ns2pro_t *dev, bool enable)
{
    uint8_t cmd[] = {
        0x0C, 0x91, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00,
        0x23, 0x00, 0x00, 0x00
    };
    uint8_t reply[12];

    if (enable) {
        cmd[8] |= 0x04;  /* bit 2 enables sensors */
    }

    int ret = send_bulk(dev, cmd, sizeof(cmd));
    if (ret < 0) return ret;
    recv_bulk(dev, reply, sizeof(reply));
    return 0;
}

/* ======================================================================
 * Input Parsing - Pro Controller (SDL: HandleSwitchProState, lines 944-1028)
 * ====================================================================== */

/* Parse Pro Controller button/hat/trigger state from 64-byte packet */
static void parse_pro_state(ns2pro_t *dev, const uint8_t *data)
{
    ns2pro_buttons_t *btn = &dev->buttons;

    /* data[5]: Y, X, B, A, R-shoulder, R-trigger-digital */
    btn->y                    = (data[5] & 0x01) != 0;
    btn->x                    = (data[5] & 0x02) != 0;
    btn->b                    = (data[5] & 0x04) != 0;
    btn->a                    = (data[5] & 0x08) != 0;
    btn->r_shoulder           = (data[5] & 0x40) != 0;
    btn->r_trigger_digital    = (data[5] & 0x80) != 0;

    /* data[6]: -, +, R-Stick, L-Stick, Home, Share, C */
    btn->minus                = (data[6] & 0x01) != 0;
    btn->plus                 = (data[6] & 0x02) != 0;
    btn->r_stick              = (data[6] & 0x04) != 0;
    btn->l_stick              = (data[6] & 0x08) != 0;
    btn->home                 = (data[6] & 0x10) != 0;
    btn->share                = (data[6] & 0x20) != 0;
    btn->c                    = (data[6] & 0x40) != 0;

    /* data[7]: D-Pad (low 4 bits), L-shoulder, L-trigger-digital */
    btn->d_down               = (data[7] & 0x01) != 0;
    btn->d_up                 = (data[7] & 0x02) != 0;
    btn->d_right              = (data[7] & 0x04) != 0;
    btn->d_left               = (data[7] & 0x08) != 0;
    btn->l_shoulder           = (data[7] & 0x40) != 0;
    btn->l_trigger_digital    = (data[7] & 0x80) != 0;

    /* data[8]: paddles */
    btn->r_paddle             = (data[8] & 0x01) != 0;
    btn->l_paddle             = (data[8] & 0x02) != 0;

    /* Sticks: 12-bit values packed across bytes
     * Left:  data[11] + data[12] low nibble + data[13]
     * Right: data[14] + data[15] low nibble + data[16] */
    float raw_lx = (float)(data[11] | ((data[12] & 0x0F) << 8));
    float raw_ly = (float)((data[12] >> 4) | (data[13] << 4));
    float raw_rx = (float)(data[14] | ((data[15] & 0x0F) << 8));
    float raw_ry = (float)((data[15] >> 4) | (data[16] << 4));

    dev->left_stick.x  = calc_stick(raw_lx, &dev->left_stick_cal.x, false);
    dev->left_stick.y  = calc_stick(raw_ly, &dev->left_stick_cal.y, true);
    dev->right_stick.x = calc_stick(raw_rx, &dev->right_stick_cal.x, false);
    dev->right_stick.y = calc_stick(raw_ry, &dev->right_stick_cal.y, true);
}

/* ======================================================================
 * IMU Sensor Parsing (SDL: lines 1148-1241)
 * ====================================================================== */

/* Parse IMU data from the 64-byte packet.
 * Also handles auto-detection of sensor timestamp coefficient. */
static void parse_sensors(ns2pro_t *dev, const uint8_t *data)
{
    /* Sensor timestamp: 32-bit LE at bytes 0x2B-0x2E */
    uint32_t raw_ts = (uint32_t)data[0x2B]
                    | ((uint32_t)data[0x2C] << 8)
                    | ((uint32_t)data[0x2D] << 16)
                    | ((uint32_t)data[0x2E] << 24);

    /* Auto-detect sensor timestamp coefficient (SDL: lines 1149-1183) */
    if (raw_ts && !dev->sensors_ready) {
        dev->sensor_sample_count++;
        if (dev->sensor_sample_count >= 5 && !dev->first_sensor_timestamp) {
            dev->first_sensor_timestamp = raw_ts;
            dev->sensor_sample_count = 0;
        } else if (dev->sensor_sample_count == 100) {
            /* Calculate coefficient */
            uint64_t coeff = 1000ULL * (raw_ts - dev->first_sensor_timestamp)
                           / (uint64_t)(dev->sensor_sample_count * 4);
            if ((coeff + 100000) / 200000 == 5) {
                /* Within 10% of 1000 (microsecond units) */
                dev->sensor_ts_coeff = 10000;
                dev->gyro_coeff = 34.8f;
                dev->sensors_ready = true;
            } else if (coeff != 0) {
                dev->sensor_ts_coeff = 10000000000ULL / coeff;
                dev->gyro_coeff = 40.0f;
                dev->sensors_ready = true;
            } else {
                /* Invalid - retry */
                dev->first_sensor_timestamp = 0;
                dev->sensor_sample_count = 0;
            }

            if (dev->sensors_ready && !dev->sensors_enabled) {
                send_sensor_command(dev, true);
                dev->sensors_enabled = true;
            }
        }
    }

    /* Parse IMU data if sensors are active */
    if (dev->sensors_enabled && raw_ts && dev->sensors_ready) {
        /* Convert timestamp to microseconds */
        dev->sensor_timestamp = raw_ts * dev->sensor_ts_coeff / 10;

        /* Accelerometer: Sint16 LE at 0x31 (X), 0x35 (Y), 0x33 (Z negated) */
        int16_t accel_raw_x = (int16_t)(data[0x31] | (data[0x32] << 8));
        int16_t accel_raw_y = (int16_t)(data[0x35] | (data[0x36] << 8));
        int16_t accel_raw_z = (int16_t)(data[0x33] | (data[0x34] << 8));

        dev->accel[0] = (float)accel_raw_x * ACCEL_SCALE;
        dev->accel[1] = (float)accel_raw_y * ACCEL_SCALE;
        dev->accel[2] = -(float)accel_raw_z * ACCEL_SCALE;

        /* Gyroscope: Sint16 LE at 0x37 (X), 0x3B (Y), 0x39 (Z negated) */
        int16_t gyro_raw_x = (int16_t)(data[0x37] | (data[0x38] << 8));
        int16_t gyro_raw_y = (int16_t)(data[0x3B] | (data[0x3C] << 8));
        int16_t gyro_raw_z = (int16_t)(data[0x39] | (data[0x3A] << 8));

        float gyro_scale = dev->gyro_coeff / 32767.0f;
        dev->gyro[0] = (float)gyro_raw_x * gyro_scale - dev->gyro_bias[0];
        dev->gyro[1] = (float)gyro_raw_y * gyro_scale - dev->gyro_bias[2];
        dev->gyro[2] = -(float)gyro_raw_z * gyro_scale + dev->gyro_bias[1];

        /* Raw 16-bit values (same axis mapping as float gyro, after bias).
         * NS2 raw 16-bit at 卤32767 鈮?卤2000 deg/s, directly compatible with DS4. */
        dev->gyro_raw[0] = gyro_raw_x;
        dev->gyro_raw[1] = gyro_raw_y;
        dev->gyro_raw[2] = (int16_t)-gyro_raw_z;
        dev->accel_raw[0] = accel_raw_x;
        dev->accel_raw[1] = accel_raw_y;
        dev->accel_raw[2] = (int16_t)-accel_raw_z;

        /* Runtime gyro zero calibration (first ~1s stationary) */
        if (dev->gyro_cal_count < GYRO_CAL_SAMPLES) {
            dev->gyro_cal_sum[0] += dev->gyro[0];
            dev->gyro_cal_sum[1] += dev->gyro[1];
            dev->gyro_cal_sum[2] += dev->gyro[2];
            dev->gyro_raw_cal_sum[0] += dev->gyro_raw[0];
            dev->gyro_raw_cal_sum[1] += dev->gyro_raw[1];
            dev->gyro_raw_cal_sum[2] += dev->gyro_raw[2];
            dev->gyro_cal_count++;
            if (dev->gyro_cal_count == GYRO_CAL_SAMPLES) {
                dev->gyro_cal[0] = dev->gyro_cal_sum[0] / (float)GYRO_CAL_SAMPLES;
                dev->gyro_cal[1] = dev->gyro_cal_sum[1] / (float)GYRO_CAL_SAMPLES;
                dev->gyro_cal[2] = dev->gyro_cal_sum[2] / (float)GYRO_CAL_SAMPLES;
                dev->gyro_raw_cal[0] = (int16_t)(dev->gyro_raw_cal_sum[0] / GYRO_CAL_SAMPLES);
                dev->gyro_raw_cal[1] = (int16_t)(dev->gyro_raw_cal_sum[1] / GYRO_CAL_SAMPLES);
                dev->gyro_raw_cal[2] = (int16_t)(dev->gyro_raw_cal_sum[2] / GYRO_CAL_SAMPLES);
            }
        }
        if (dev->gyro_cal_count >= GYRO_CAL_SAMPLES) {
            dev->gyro[0] -= dev->gyro_cal[0];
            dev->gyro[1] -= dev->gyro_cal[1];
            dev->gyro[2] -= dev->gyro_cal[2];
            dev->gyro_raw[0] -= dev->gyro_raw_cal[0];
            dev->gyro_raw[1] -= dev->gyro_raw_cal[1];
            dev->gyro_raw[2] -= dev->gyro_raw_cal[2];
        }
    }
}

/* ======================================================================
 * HD Rumble (SDL: EncodeHDRumble lines 1031-1038, UpdateRumble 1040-1111)
 * ====================================================================== */

/* Encode 4 rumble parameters into 5-byte HD rumble data */
static void encode_hd_rumble(uint16_t hi_freq, uint16_t hi_amp,
                             uint16_t lo_freq, uint16_t lo_amp,
                             uint8_t out[5])
{
    out[0] = (uint8_t)(hi_freq & 0xFF);
    out[1] = (uint8_t)(((hi_amp >> 4) & 0xFC) | ((hi_freq >> 8) & 0x03));
    out[2] = (uint8_t)((hi_amp >> 12) | (lo_freq << 4));
    out[3] = (uint8_t)((lo_amp & 0xC0) | ((lo_freq >> 4) & 0x3F));
    out[4] = (uint8_t)(lo_amp >> 8);
}

/* Send a 64-byte rumble packet to the Pro Controller.
 * SDL reference: UpdateRumble, lines 1040-1111 */
int ns2pro_send_rumble_packet(ns2pro_t *dev)
{
    uint8_t packet[NS2_PACKET_SIZE];
    memset(packet, 0, sizeof(packet));

    /* Clamp amplitudes */
    uint16_t low_amp  = (uint16_t)((uint32_t)dev->rumble_lo_amp * RUMBLE_MAX / 65535);
    uint16_t high_amp = (uint16_t)((uint32_t)dev->rumble_hi_amp * RUMBLE_MAX / 65535);

    uint8_t rumble_data[5];
    encode_hd_rumble(RUMBLE_DEFAULT_HI_FREQ, high_amp,
                     RUMBLE_DEFAULT_LO_FREQ, low_amp,
                     rumble_data);

    /* Pro Controller rumble format: packet type 0x02, duplicated for L/R */
    packet[0] = 0x02;
    packet[1] = 0x50 | (dev->rumble_seq & 0x0F);
    memcpy(&packet[2], rumble_data, 5);
    /* Mirror to right side */
    packet[0x11] = 0x50 | (dev->rumble_seq & 0x0F);
    memcpy(&packet[0x12], rumble_data, 5);

    dev->rumble_seq++;

    /* Rumble goes via interrupt OUT on interface 0 (HID), NOT bulk OUT!
     * Use short timeout to avoid blocking the main loop. */
    int transferred = 0;
    return libusb_interrupt_transfer(dev->dev_handle, dev->intr_out_endpoint,
                                     packet, sizeof(packet), &transferred, 0);
}

/* ======================================================================
 * Public API Implementation
 * ====================================================================== */

/* Find the NS2 Pro Controller on the USB bus and open it */
int ns2pro_find_and_open(ns2pro_t *dev)
{
    libusb_device **dev_list = NULL;
    ssize_t count;
    int ret;

    memset(dev, 0, sizeof(*dev));

    /* Initialize sensor defaults */
    dev->sensor_ts_coeff = SENSOR_TS_COEFF_DEFAULT;
    dev->gyro_coeff = GYRO_COEFF_DEFAULT;

    /* 1. Initialize libusb with debug logging */
    libusb_set_option(NULL, LIBUSB_OPTION_LOG_LEVEL, LIBUSB_LOG_LEVEL_INFO);
    ret = libusb_init(&dev->usb_ctx);
    if (ret < 0) {
        fprintf(stderr, "libusb_init failed: %s\n", libusb_error_name(ret));
        return ret;
    }

    /* 2. Enumerate USB devices */
    count = libusb_get_device_list(dev->usb_ctx, &dev_list);
    if (count < 0) {
        fprintf(stderr, "libusb_get_device_list failed: %s\n", libusb_error_name((int)count));
        libusb_exit(dev->usb_ctx);
        return (int)count;
    }

    /* 3. Find NS2 Pro Controller by VID/PID */
    libusb_device *found = NULL;
    for (ssize_t i = 0; i < count; i++) {
        struct libusb_device_descriptor desc;
        ret = libusb_get_device_descriptor(dev_list[i], &desc);
        if (ret < 0) continue;

        if (desc.idVendor == NS2_VID && desc.idProduct == NS2_PID_PRO) {
            found = dev_list[i];
            dev->product_id = desc.idProduct;
            break;
        }
    }

    if (!found) {
        fprintf(stderr, "NS2 Pro Controller (0x%04X:0x%04X) not found.\n",
                NS2_VID, NS2_PID_PRO);
        fprintf(stderr, "Available devices:\n");
        for (ssize_t i = 0; i < count; i++) {
            struct libusb_device_descriptor desc;
            if (libusb_get_device_descriptor(dev_list[i], &desc) == 0) {
                fprintf(stderr, "  0x%04X:0x%04X\n", desc.idVendor, desc.idProduct);
            }
        }
        libusb_free_device_list(dev_list, 1);
        libusb_exit(dev->usb_ctx);
        return -1;
    }

    /* 4. Open the device */
    ret = libusb_open(found, &dev->dev_handle);
    libusb_free_device_list(dev_list, 1);
    if (ret < 0) {
        fprintf(stderr, "libusb_open failed: %s\n", libusb_error_name(ret));
        libusb_exit(dev->usb_ctx);
        return ret;
    }

    /* 5. Find endpoints: bulk on interface 1, interrupt IN on interface 0 */
    ret = find_endpoints(dev->dev_handle, &dev->interface_number,
                         &dev->out_endpoint, &dev->in_endpoint,
                         &dev->intr_in_endpoint, &dev->intr_out_endpoint);
    if (ret < 0) {
        fprintf(stderr, "Couldn't find endpoints.\n");
        libusb_close(dev->dev_handle);
        libusb_exit(dev->usb_ctx);
        return ret;
    }
    printf("Found endpoints: Bulk OUT=0x%02X IN=0x%02X on iface %d, Intr IN=0x%02X OUT=0x%02X on iface 0\n",
           dev->out_endpoint, dev->in_endpoint, dev->interface_number,
           dev->intr_in_endpoint, dev->intr_out_endpoint);

    /* 6. Diagnose and claim both interfaces
     *   Interface 0: HID (interrupt IN - where input data arrives!)
     *   Interface 1: Vendor bulk endpoints (init, flash, rumble) */
    libusb_set_auto_detach_kernel_driver(dev->dev_handle, 1);

    for (int iface = 0; iface <= 1; iface++) {
        int active = libusb_kernel_driver_active(dev->dev_handle, iface);
        printf("  Interface %d: kernel_driver_active=%d", iface, active);
        if (active == 1) {
            ret = libusb_detach_kernel_driver(dev->dev_handle, iface);
            printf(" detach=%s", ret == 0 ? "OK" : libusb_error_name(ret));
        } else if (active < 0) {
            printf(" (%s)", libusb_error_name(active));
        }
        printf("\n");

        ret = libusb_claim_interface(dev->dev_handle, iface);
        if (ret < 0) {
            fprintf(stderr, "libusb_claim_interface(%d) failed: %s\n",
                    iface, libusb_error_name(ret));
            libusb_close(dev->dev_handle);
            libusb_exit(dev->usb_ctx);
            return ret;
        }
        printf("  Claimed interface %d OK\n", iface);
    }
    dev->interface0_claimed = true;
    dev->interface1_claimed = true;

    /* 7. Read calibration data from flash */
    printf("Reading calibration data...\n");
    read_calibration(dev);
    printf("  Serial: %s\n", dev->serial);
    printf("  Gyro bias: %.4f, %.4f, %.4f\n",
           dev->gyro_bias[0], dev->gyro_bias[1], dev->gyro_bias[2]);
    printf("  Accel bias: %.4f, %.4f, %.4f\n",
           dev->accel_bias[0], dev->accel_bias[1], dev->accel_bias[2]);
    printf("  Left stick: X(n=%d, mx=%d, mn=%d) Y(n=%d, mx=%d, mn=%d)\n",
           dev->left_stick_cal.x.neutral, dev->left_stick_cal.x.max, dev->left_stick_cal.x.min,
           dev->left_stick_cal.y.neutral, dev->left_stick_cal.y.max, dev->left_stick_cal.y.min);
    printf("  Right stick: X(n=%d, mx=%d, mn=%d) Y(n=%d, mx=%d, mn=%d)\n",
           dev->right_stick_cal.x.neutral, dev->right_stick_cal.x.max, dev->right_stick_cal.x.min,
           dev->right_stick_cal.y.neutral, dev->right_stick_cal.y.max, dev->right_stick_cal.y.min);

    /* 8. Send init sequence */
    printf("Sending init sequence...\n");
    ret = send_init_sequence(dev);
    if (ret < 0) {
        fprintf(stderr, "Init sequence failed.\n");
        ns2pro_close(dev);
        return ret;
    }

    printf("Device initialized successfully!\n");
    return 0;
}

/* Close and release all resources */
void ns2pro_close(ns2pro_t *dev)
{
    if (dev->interface1_claimed) {
        libusb_release_interface(dev->dev_handle, 1);
        dev->interface1_claimed = false;
    }
    if (dev->interface0_claimed) {
        libusb_release_interface(dev->dev_handle, 0);
        dev->interface0_claimed = false;
    }
    if (dev->dev_handle) {
        libusb_close(dev->dev_handle);
        dev->dev_handle = NULL;
    }
    if (dev->usb_ctx) {
        libusb_exit(dev->usb_ctx);
        dev->usb_ctx = NULL;
    }
}

/* Poll for one input packet (non-blocking).
 * Input data arrives via HID interrupt IN endpoint on interface 0.
 * Returns >0 on success, 0 if no data, negative on error. */
int ns2pro_poll(ns2pro_t *dev)
{
    uint8_t buf[NS2_PACKET_SIZE];
    int transferred = 0;

    int ret = libusb_interrupt_transfer(dev->dev_handle, dev->intr_in_endpoint,
                                        buf, sizeof(buf), &transferred, 0);
    if (ret == LIBUSB_ERROR_TIMEOUT || ret == LIBUSB_ERROR_BUSY) {
        return 0;
    }
    if (ret < 0 || transferred < 10) {
        return 0;
    }

    parse_pro_state(dev, buf);
    parse_sensors(dev, buf);
    dev->packet_count++;
    return transferred;
}

/* --- Getters --- */

void ns2pro_get_buttons(const ns2pro_t *dev, ns2pro_buttons_t *out)
{
    *out = dev->buttons;
}

void ns2pro_get_sticks(const ns2pro_t *dev,
                       int16_t *lx, int16_t *ly,
                       int16_t *rx, int16_t *ry)
{
    *lx = dev->left_stick.x;
    *ly = dev->left_stick.y;
    *rx = dev->right_stick.x;
    *ry = dev->right_stick.y;
}

void ns2pro_get_triggers(const ns2pro_t *dev, bool *lt, bool *rt)
{
    *lt = dev->buttons.l_trigger_digital;
    *rt = dev->buttons.r_trigger_digital;
}

bool ns2pro_get_imu(const ns2pro_t *dev,
                    float gyro[3], float accel[3], uint64_t *ts)
{
    if (!dev->sensors_ready) return false;
    memcpy(gyro, dev->gyro, sizeof(dev->gyro));
    memcpy(accel, dev->accel, sizeof(dev->accel));
    *ts = dev->sensor_timestamp;
    return true;
}

const char *ns2pro_get_serial(const ns2pro_t *dev)
{
    return dev->serial;
}

uint64_t ns2pro_get_packet_count(const ns2pro_t *dev)
{
    return dev->packet_count;
}

/* --- Control --- */

void ns2pro_set_rumble(ns2pro_t *dev, uint16_t low_amp, uint16_t high_amp)
{
    dev->rumble_lo_amp = low_amp;
    dev->rumble_hi_amp = high_amp;
    dev->rumble_updated = true;
}

void ns2pro_set_sensors(ns2pro_t *dev, bool enable)
{
    send_sensor_command(dev, enable);
    dev->sensors_enabled = enable;
}

bool ns2pro_sensors_active(const ns2pro_t *dev)
{
    return dev->sensors_ready && dev->sensors_enabled;
}
