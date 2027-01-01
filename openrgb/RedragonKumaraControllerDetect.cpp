/*---------------------------------------------------------*\
| RedragonKumaraControllerDetect.cpp                        |
|                                                           |
|   Detector for Redragon Kumara Elite Pro (K552-KRS)       |
|                                                           |
|   Gustavo Lara (gusdslara)                    27 Nov 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <hidapi.h>
#include "DetectionManager.h"
#include "RedragonKumaraController.h"
#include "RGBController_RedragonKumara.h"

#define REDRAGON_KUMARA_VID             0x1A2C
#define REDRAGON_KUMARA_WIRED_PID       0x7504
#define REDRAGON_KUMARA_DONGLE_PID      0x7FFF
#define REDRAGON_KUMARA_USAGE_PAGE      0xFF01
#define REDRAGON_KUMARA_USAGE           0x01

static DetectedControllers DetectKumara(hid_device_info* info, const std::string& name, bool wireless)
{
    DetectedControllers detected_controllers;
    hid_device*         dev = hid_open_path(info->path);

    if(dev)
    {
        RedragonKumaraController*     controller     = new RedragonKumaraController(dev, info->path, name, wireless);
        RGBController_RedragonKumara* rgb_controller = new RGBController_RedragonKumara(controller);

        detected_controllers.push_back(rgb_controller);
    }

    return(detected_controllers);
}

DetectedControllers DetectRedragonKumara(hid_device_info* info, const std::string& name)
{
    return(DetectKumara(info, name, false));
}

DetectedControllers DetectRedragonKumaraDongle(hid_device_info* info, const std::string& name)
{
    return(DetectKumara(info, name, true));
}

REGISTER_HID_DETECTOR_IPU("Redragon Kumara Elite Pro K552-KRS",             DetectRedragonKumara,       REDRAGON_KUMARA_VID, REDRAGON_KUMARA_WIRED_PID,  1, REDRAGON_KUMARA_USAGE_PAGE, REDRAGON_KUMARA_USAGE);
REGISTER_HID_DETECTOR_IPU("Redragon Kumara Elite Pro K552-KRS (Wireless)",  DetectRedragonKumaraDongle, REDRAGON_KUMARA_VID, REDRAGON_KUMARA_DONGLE_PID, 2, REDRAGON_KUMARA_USAGE_PAGE, REDRAGON_KUMARA_USAGE);
