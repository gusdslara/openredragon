/*---------------------------------------------------------*\
| RedragonKumaraController.cpp                              |
|                                                           |
|   Driver for Redragon Kumara Elite Pro (K552-KRS)         |
|                                                           |
|   Wired:    SET_REPORT Feature, report 7, 8 bytes         |
|             07 FF FF MM BB SS 00 02                       |
|             07 23 45 67 89 MM LL 00  (Music level)        |
|   Wireless: Output report on interface 2, 64 bytes        |
|             BB AA 99 88 AA MM BB SS 00 00 02              |
|                                                           |
|   Gustavo Lara (gusdslara)                    27 Nov 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <cstring>
#include <thread>
#include "LogManager.h"
#include "RedragonKumaraController.h"
#include "StringUtils.h"

RedragonKumaraController::RedragonKumaraController(hid_device* dev_handle, const char* path, std::string dev_name, bool is_wireless)
{
    dev             = dev_handle;
    location        = path;
    name            = dev_name;
    wireless        = is_wireless;
    write_failed    = false;
    last_write      = std::chrono::steady_clock::now();
}

RedragonKumaraController::~RedragonKumaraController()
{
    hid_close(dev);
}

std::string RedragonKumaraController::GetDeviceLocation()
{
    return("HID: " + location);
}

std::string RedragonKumaraController::GetNameString()
{
    return(name);
}

std::string RedragonKumaraController::GetSerialString()
{
    wchar_t serial_string[128];
    int ret = hid_get_serial_number_string(dev, serial_string, 128);

    if(ret != 0)
    {
        return("");
    }

    return(StringUtils::wstring_to_string(serial_string));
}

bool RedragonKumaraController::IsWireless()
{
    return(wireless);
}

void RedragonKumaraController::WaitPacketGap()
{
    /*-----------------------------------------------------*\
    | Two feature reports sent back to back make the        |
    | keyboard fail the second one (EPROTO)                 |
    \*-----------------------------------------------------*/
    std::this_thread::sleep_until(last_write + std::chrono::milliseconds(4));
}

bool RedragonKumaraController::CheckWrite(int ret)
{
    last_write = std::chrono::steady_clock::now();

    /*-----------------------------------------------------*\
    | Music levels go many times per second, so log only    |
    | the first failure of a series                         |
    \*-----------------------------------------------------*/
    if(ret < 0 && !write_failed)
    {
        LOG_ERROR("[%s] Failed to write to the keyboard", name.c_str());
    }

    write_failed = (ret < 0);

    return(!write_failed);
}

bool RedragonKumaraController::SetMusicLevel(unsigned char music_mode, unsigned char level)
{
    if(wireless)
    {
        return(false);
    }

    unsigned char buf[8];

    buf[0x00] = 0x07;
    buf[0x01] = 0x23;
    buf[0x02] = 0x45;
    buf[0x03] = 0x67;
    buf[0x04] = 0x89;
    buf[0x05] = music_mode;
    buf[0x06] = level;
    buf[0x07] = 0x00;

    std::lock_guard<std::mutex> lock(write_mutex);

    WaitPacketGap();

    return(CheckWrite(hid_send_feature_report(dev, buf, sizeof(buf))));
}

bool RedragonKumaraController::SetMode(unsigned char mode, unsigned char brightness, unsigned char speed, unsigned char slot)
{
    std::lock_guard<std::mutex> lock(write_mutex);

    int ret;

    WaitPacketGap();

    if(wireless)
    {
        /*-------------------------------------------------*\
        | Report ID 0 + 64 data bytes                       |
        \*-------------------------------------------------*/
        unsigned char buf[65];
        memset(buf, 0x00, sizeof(buf));

        buf[0x01] = 0xBB;
        buf[0x02] = 0xAA;
        buf[0x03] = 0x99;
        buf[0x04] = 0x88;
        buf[0x05] = 0xAA;
        buf[0x06] = mode;
        buf[0x07] = brightness;
        buf[0x08] = speed;
        buf[0x09] = slot;
        buf[0x0B] = 0x02;

        ret = hid_write(dev, buf, sizeof(buf));
    }
    else
    {
        unsigned char buf[8];

        buf[0x00] = 0x07;
        buf[0x01] = 0xFF;
        buf[0x02] = 0xFF;
        buf[0x03] = mode;
        buf[0x04] = brightness;
        buf[0x05] = speed;
        buf[0x06] = slot;
        buf[0x07] = 0x02;

        ret = hid_send_feature_report(dev, buf, sizeof(buf));
    }

    return(CheckWrite(ret));
}
