/*---------------------------------------------------------*\
| RGBController_RedragonM813.h                              |
|                                                           |
|   RGBControllers for the Redragon M813 RGB PRO:           |
|   - the bottom LED (hardware effects, Direct for the      |
|     Effects plugin, Music), showing the DPI color for a   |
|     moment when the DPI button is pressed                 |
|   - the DPI stage colors, shown by the scroll wheel       |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include "RGBController.h"
#include "RedragonM813Controller.h"

class RGBController_RedragonM813 : public RGBController
{
public:
    RGBController_RedragonM813(std::shared_ptr<RedragonM813Controller> controller_ptr);
    ~RGBController_RedragonM813();

    void        SetupZones();

    void        DeviceUpdateLEDs();
    void        DeviceUpdateZoneLEDs(int zone);
    void        DeviceUpdateSingleLED(int led);

    void        DeviceUpdateMode();

private:
    void        LoadDeviceState();
    void        OutputThreadFunction();
    void        MusicThreadFunction();
    void        StartMusic();
    void        StopMusic();
    void        Wake();

    std::shared_ptr<RedragonM813Controller> controller;

    m813_main_state             device_state;
    bool                        device_state_valid;

    /*-----------------------------------------------------*\
    | A single thread writes to the mouse. Every write is   |
    | stored in flash, so it only writes when the wanted    |
    | state changed, and at most once per write interval    |
    \*-----------------------------------------------------*/
    std::thread*                output_thread;
    std::atomic<bool>           output_running;
    std::mutex                  state_mutex;
    std::condition_variable     state_cv;
    bool                        state_dirty;

    std::atomic<bool>           dpi_event;
    std::atomic<unsigned int>   dpi_indicator_ms;

    std::thread*                music_thread;
    std::atomic<bool>           music_running;
    std::atomic<float>          music_level;
    std::atomic<unsigned int>   music_interval_ms;
};

class RGBController_RedragonM813Dpi : public RGBController
{
public:
    RGBController_RedragonM813Dpi(std::shared_ptr<RedragonM813Controller> controller_ptr);
    ~RGBController_RedragonM813Dpi();

    void        SetupZones();

    void        DeviceUpdateLEDs();
    void        DeviceUpdateZoneLEDs(int zone);
    void        DeviceUpdateSingleLED(int led);

    void        DeviceUpdateMode();

private:
    std::shared_ptr<RedragonM813Controller> controller;
    int                         stage_count;
    std::vector<RGBColor>       device_colors;
};
