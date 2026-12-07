/*---------------------------------------------------------*\
| RedragonM813ControllerDetect.cpp                          |
|                                                           |
|   Detector for the Redragon M813 RGB PRO (Areson / CompX) |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <memory>
#include <hidapi.h>
#include "DetectionManager.h"
#include "RedragonM813Controller.h"
#include "RGBController_RedragonM813.h"

#define REDRAGON_M813_VID               0x25A7
#define REDRAGON_M813_WIRED_PID         0xFA7B
#define REDRAGON_M813_RECEIVER_PID      0xFA7C
#define REDRAGON_M813_USAGE_PAGE        0xFF02
#define REDRAGON_M813_USAGE             0x02

static DetectedControllers DetectM813(hid_device_info* info, const std::string& name, bool wireless)
{
    DetectedControllers detected_controllers;
    hid_device*         dev = hid_open_path(info->path);

    if(dev)
    {
        std::shared_ptr<RedragonM813Controller> controller = std::make_shared<RedragonM813Controller>(dev, info->path, name, wireless);

        detected_controllers.push_back(new RGBController_RedragonM813(controller));
        detected_controllers.push_back(new RGBController_RedragonM813Dpi(controller));
    }

    return(detected_controllers);
}

DetectedControllers DetectRedragonM813(hid_device_info* info, const std::string& name)
{
    return(DetectM813(info, name, false));
}

DetectedControllers DetectRedragonM813Wireless(hid_device_info* info, const std::string& name)
{
    return(DetectM813(info, name, true));
}

REGISTER_HID_DETECTOR_IPU("Redragon M813 RGB PRO",              DetectRedragonM813,         REDRAGON_M813_VID, REDRAGON_M813_WIRED_PID,     1, REDRAGON_M813_USAGE_PAGE, REDRAGON_M813_USAGE);
REGISTER_HID_DETECTOR_IPU("Redragon M813 RGB PRO (Wireless)",   DetectRedragonM813Wireless, REDRAGON_M813_VID, REDRAGON_M813_RECEIVER_PID,  1, REDRAGON_M813_USAGE_PAGE, REDRAGON_M813_USAGE);
