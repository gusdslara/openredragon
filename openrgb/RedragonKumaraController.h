/*---------------------------------------------------------*\
| RedragonKumaraController.h                                |
|                                                           |
|   Driver for Redragon Kumara Elite Pro (K552-KRS)         |
|   wired (1A2C:7504) and 2.4G dongle (1A2C:7FFF)           |
|                                                           |
|   Gustavo Lara (gusdslara)                    27 Nov 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <chrono>
#include <mutex>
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

/*---------------------------------------------------------*\
| Music effects drawn by the firmware from an audio level   |
| sent by the host (wired only).  Level at which the whole  |
| keyboard is lit: 0x28 for Center, 0x64 for Bars (6 rows). |
| Pulse dims the whole keyboard, brightest at level 0x80    |
\*---------------------------------------------------------*/
enum
{
    KUMARA_MUSIC_PULSE              = 0x00,
    KUMARA_MUSIC_CENTER             = 0x01,
    KUMARA_MUSIC_BARS               = 0x02,
};

#define KUMARA_MUSIC_CENTER_MAX 0x28
#define KUMARA_MUSIC_BARS_MAX   0x64
#define KUMARA_MUSIC_PULSE_MAX  0x80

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
    bool        SetMode(unsigned char mode, unsigned char brightness, unsigned char speed, unsigned char slot = 0);

    /*-----------------------------------------------------*\
    | The firmware keeps the Music effect while levels keep |
    | arriving and falls back to the last mode ~1 s after   |
    | they stop.  Not available through the 2.4G dongle.    |
    \*-----------------------------------------------------*/
    bool        SetMusicLevel(unsigned char music_mode, unsigned char level);

private:
    void        WaitPacketGap();
    bool        CheckWrite(int ret);

    hid_device*                             dev;
    std::string                             location;
    std::string                             name;
    bool                                    wireless;
    bool                                    write_failed;
    std::mutex                              write_mutex;
    std::chrono::steady_clock::time_point   last_write;
};
