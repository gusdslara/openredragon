/*---------------------------------------------------------*\
| RGBController_RedragonKumara.h                            |
|                                                           |
|   RGBController for Redragon Kumara Elite Pro (K552-KRS)  |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include "RGBController.h"
#include "RedragonKumaraController.h"

class RGBController_RedragonKumara : public RGBController
{
public:
    RGBController_RedragonKumara(RedragonKumaraController* controller_ptr);
    ~RGBController_RedragonKumara();

    void        SetupZones();

    void        DeviceUpdateLEDs();
    void        DeviceUpdateZoneLEDs(int zone);
    void        DeviceUpdateSingleLED(int led);

    void        DeviceUpdateMode();

private:
    RedragonKumaraController*   controller;
};
