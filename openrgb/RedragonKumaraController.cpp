/*---------------------------------------------------------*\
| RedragonKumaraController.cpp                              |
|                                                           |
|   Driver for Redragon Kumara Elite Pro (K552-KRS)         |
|                                                           |
|   Wired:    SET_REPORT Feature, report 7, 8 bytes         |
|             07 FF FF MM BB SS 00 02                       |
|   Wireless: Output report on interface 2, 64 bytes        |
|             BB AA 99 88 AA MM BB SS 00 00 02              |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <cstring>
#include "RedragonKumaraController.h"
#include "StringUtils.h"

RedragonKumaraController::RedragonKumaraController(hid_device* dev_handle, const char* path, std::string dev_name, bool is_wireless)
{
    dev         = dev_handle;
    location    = path;
    name        = dev_name;
    wireless    = is_wireless;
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

void RedragonKumaraController::SetMode(unsigned char mode, unsigned char brightness, unsigned char speed, unsigned char slot)
{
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

        hid_write(dev, buf, sizeof(buf));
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

        hid_send_feature_report(dev, buf, sizeof(buf));
    }
}
