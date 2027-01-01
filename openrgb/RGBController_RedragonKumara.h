/*---------------------------------------------------------*\
| RGBController_RedragonKumara.h                            |
|                                                           |
|   RGBController for Redragon Kumara Elite Pro (K552-KRS)  |
|                                                           |
|   Gustavo Lara (gusdslara)                    27 Nov 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <atomic>
#include <thread>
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
    void        StartMusic();
    void        StopMusic();
    void        SetMusicBase(unsigned char fw_mode, unsigned char brightness, unsigned char speed);
    void        MusicThreadFunction();

    RedragonKumaraController*   controller;

    /*-----------------------------------------------------*\
    | Music modes: a thread measures the audio output and   |
    | streams its level to the keyboard                     |
    \*-----------------------------------------------------*/
    std::thread*                music_thread;
    std::atomic<bool>           music_thread_running;
    std::atomic<unsigned char>  music_effect;
    std::atomic<unsigned char>  music_level_max;
    std::atomic<unsigned int>   music_interval_ms;
    int                         music_base;

    /*-----------------------------------------------------*\
    | Music + reactive modes: after a while of silence no   |
    | level is sent, so the firmware goes back to the base  |
    | (reactive) mode and key presses light up again        |
    \*-----------------------------------------------------*/
    std::atomic<bool>           music_rest_on_silence;

    /*-----------------------------------------------------*\
    | Direct mode: level of the row bar, kept alive by the  |
    | same thread                                           |
    \*-----------------------------------------------------*/
    std::atomic<bool>           direct_active;
    std::atomic<unsigned char>  direct_level;
};
