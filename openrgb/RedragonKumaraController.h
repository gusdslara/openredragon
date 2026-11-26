/*---------------------------------------------------------*\
| RedragonKumaraController.h                                |
|                                                           |
|   Driver for Redragon Kumara Elite Pro (K552-KRS)         |
|   wired (1A2C:7504) and 2.4G dongle (1A2C:7FFF)           |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <string>
#include <hidapi.h>

enum
{
    KUMARA_MODE_STATIC              = 0x00,
    KUMARA_MODE_CUSTOM              = 0x01,
    KUMARA_MODE_BREATHING           = 0x02,
    KUMARA_MODE_PRESS_AND_DESTROY   = 0x03,
    KUMARA_MODE_NEON_STREAM         = 0x04,
    KUMARA_MODE_STREAMER            = 0x05,
    KUMARA_MODE_FLOWING             = 0x06,
    KUMARA_MODE_DRIPPING_RIPPLES    = 0x07,
    KUMARA_MODE_BRILLIANT_POINT     = 0x08,
    KUMARA_MODE_FLASH_AWAY          = 0x09,
    KUMARA_MODE_SHADOW_DISAPPEAR    = 0x0A,
    KUMARA_MODE_RIPPLES_SHINING     = 0x0B,
    KUMARA_MODE_RICH_AND_HONORED    = 0x0C,
    KUMARA_MODE_MARQUEE             = 0x0D,
    KUMARA_MODE_ROTATING_STORM      = 0x0E,
    KUMARA_MODE_SERPENTINE          = 0x0F,
    KUMARA_MODE_STARS_TWINKLE       = 0x10,
    KUMARA_MODE_RETRO_SNAKE         = 0x11,
    KUMARA_MODE_DIAGONAL            = 0x12,
    KUMARA_MODE_SINE_WAVE           = 0x13,
    KUMARA_MODE_RAINBOW_STATIC      = 0x14,
};

#define KUMARA_BRIGHTNESS_MIN   0x00
#define KUMARA_BRIGHTNESS_MAX   0x04
#define KUMARA_SPEED_MIN        0x00
#define KUMARA_SPEED_MAX        0x04

class RedragonKumaraController
{
public:
    RedragonKumaraController(hid_device* dev_handle, const char* path, std::string dev_name, bool wireless);
    ~RedragonKumaraController();

    std::string GetDeviceLocation();
    std::string GetNameString();
    std::string GetSerialString();
    bool        IsWireless();

    /*-----------------------------------------------------*\
    | slot: firmware per-key slot for KUMARA_MODE_CUSTOM    |
    | (1 = empty/black, 2-3 = factory preset)               |
    \*-----------------------------------------------------*/
    void        SetMode(unsigned char mode, unsigned char brightness, unsigned char speed, unsigned char slot = 0);

private:
    hid_device* dev;
    std::string location;
    std::string name;
    bool        wireless;
};
