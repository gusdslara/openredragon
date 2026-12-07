/*---------------------------------------------------------*\
| RGBController_RedragonM813.cpp                            |
|                                                           |
|   RGBControllers for the Redragon M813 RGB PRO            |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <cmath>
#include "LogManager.h"
#include "RedragonKumaraAudio.h"
#include "RGBController_RedragonM813.h"

using namespace std::chrono_literals;

/**------------------------------------------------------------------*\
    @name Redragon M813 RGB PRO
    @category Mouse
    @type USB
    @save :white_check_mark:
    @direct :warning:
    @effects :white_check_mark:
    @detectors DetectRedragonM813
    @comment Areson / CompX mouse (25a7:fa7b wired, 25a7:fa7c 2.4G).
    Two devices: the bottom LED (hardware effects, Direct and Music)
    and the DPI stage colors, which the scroll wheel shows. Pressing
    the DPI button shows the new stage color on the bottom LED for a
    moment. The mouse has no live color command: every change is
    written to its flash, so Direct and Music are limited to a few
    updates per second.
\*-------------------------------------------------------------------*/

/*---------------------------------------------------------*\
| Software modes (values above the firmware mode byte)      |
\*---------------------------------------------------------*/
#define M813_MODE_DIRECT            0x100
#define M813_MODE_MUSIC             0x200

#define M813_SPEED_MIN              1
#define M813_SPEED_MAX              10
#define M813_BRIGHTNESS_MIN         0
#define M813_BRIGHTNESS_MAX         255

#define M813_MUSIC_SPEED_MAX        3

/*---------------------------------------------------------*\
| The speed byte is a delay (higher is slower) and the      |
| firmware accepts the whole byte; the vendor tool stops at |
| 10. Geometric mapping from the 1-10 slider.               |
\*---------------------------------------------------------*/
static const unsigned char m813_speed_values[M813_SPEED_MAX] = { 255, 138, 74, 40, 22, 12, 6, 3, 2, 1 };

/*---------------------------------------------------------*\
| Minimum time between two writes, and how long the DPI     |
| color stays on the bottom LED                             |
\*---------------------------------------------------------*/
#define M813_WRITE_INTERVAL_MS      100
#define M813_DPI_INDICATOR_MS       1200

static unsigned char SpeedToDevice(unsigned int speed)
{
    if(speed < M813_SPEED_MIN) speed = M813_SPEED_MIN;
    if(speed > M813_SPEED_MAX) speed = M813_SPEED_MAX;
    return(m813_speed_values[speed - 1]);
}

static unsigned int SpeedFromDevice(unsigned char value)
{
    unsigned int best = M813_SPEED_MIN;
    int          diff = 256;

    for(unsigned int i = 0; i < M813_SPEED_MAX; i++)
    {
        int d = std::abs((int)m813_speed_values[i] - (int)value);

        if(d < diff)
        {
            diff = d;
            best = i + 1;
        }
    }

    return(best);
}

static unsigned int MusicInterval(unsigned int speed)
{
    static const unsigned int intervals[M813_MUSIC_SPEED_MAX] = { 250, 150, 100 };

    if(speed < 1) speed = 1;
    if(speed > M813_MUSIC_SPEED_MAX) speed = M813_MUSIC_SPEED_MAX;
    return(intervals[speed - 1]);
}

struct m813_mode_def
{
    const char*     name;
    int             value;
    unsigned int    flags;
    unsigned int    color_mode;
};

static const m813_mode_def m813_modes[] =
{
    { "Direct",             M813_MODE_DIRECT,               MODE_FLAG_HAS_PER_LED_COLOR,                                                    MODE_COLORS_PER_LED },
    { "Static",             M813_MODE_STATIC,               MODE_FLAG_HAS_PER_LED_COLOR | MODE_FLAG_HAS_BRIGHTNESS,                         MODE_COLORS_PER_LED },
    { "Breathing",          M813_MODE_BREATHING,            MODE_FLAG_HAS_PER_LED_COLOR | MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED,   MODE_COLORS_PER_LED },
    { "Rainbow Wave",       M813_MODE_RAINBOW_WAVE,         MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED,                                 MODE_COLORS_NONE    },
    { "Spectrum Cycle",     M813_MODE_SPECTRUM_CYCLE,       MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED,                                 MODE_COLORS_NONE    },
    { "Single Color Wave",  M813_MODE_SINGLE_COLOR_WAVE,    MODE_FLAG_HAS_PER_LED_COLOR | MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED,   MODE_COLORS_PER_LED },
    { "Colorful Breathing", M813_MODE_COLORFUL_BREATHING,   MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED,                                 MODE_COLORS_NONE    },
    { "Music",              M813_MODE_MUSIC,                MODE_FLAG_HAS_PER_LED_COLOR | MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED,   MODE_COLORS_PER_LED },
    { "Off",                M813_MODE_OFF,                  0,                                                                              MODE_COLORS_NONE    },
};

/*=========================================================*\
| Bottom LED                                                |
\*=========================================================*/

RGBController_RedragonM813::RGBController_RedragonM813(std::shared_ptr<RedragonM813Controller> controller_ptr)
{
    controller          = controller_ptr;
    device_state        = {};
    device_state_valid  = false;
    output_thread       = nullptr;
    output_running      = false;
    state_dirty         = false;
    dpi_event           = false;
    dpi_indicator_ms    = M813_DPI_INDICATOR_MS;
    music_thread        = nullptr;
    music_running       = false;
    music_level         = 0.0f;
    music_interval_ms   = MusicInterval(M813_MUSIC_SPEED_MAX);

    name                = controller->GetNameString();
    vendor              = "Redragon";
    type                = DEVICE_TYPE_MOUSE;
    description         = controller->IsWireless() ? "Redragon Mouse, bottom LED (2.4G receiver)" : "Redragon Mouse, bottom LED (wired)";
    location            = controller->GetDeviceLocation();
    serial              = controller->GetSerialString();

    for(const m813_mode_def& def : m813_modes)
    {
        mode new_mode;
        new_mode.name       = def.name;
        new_mode.value      = def.value;
        new_mode.flags      = def.flags;
        new_mode.color_mode = def.color_mode;

        if(def.value < M813_MODE_DIRECT)
        {
            new_mode.flags |= MODE_FLAG_AUTOMATIC_SAVE;
        }

        if(def.flags & MODE_FLAG_HAS_BRIGHTNESS)
        {
            new_mode.brightness_min = M813_BRIGHTNESS_MIN;
            new_mode.brightness_max = M813_BRIGHTNESS_MAX;
            new_mode.brightness     = M813_BRIGHTNESS_MAX;
        }

        if(def.flags & MODE_FLAG_HAS_SPEED)
        {
            bool music              = (def.value == M813_MODE_MUSIC);
            new_mode.speed_min      = M813_SPEED_MIN;
            new_mode.speed_max      = music ? M813_MUSIC_SPEED_MAX : M813_SPEED_MAX;
            new_mode.speed          = music ? M813_MUSIC_SPEED_MAX : 5;
        }

        modes.push_back(new_mode);
    }

    SetupZones();
    LoadDeviceState();

    controller->SetEventCallback([this](unsigned char /*kind*/)
    {
        dpi_event = true;
        Wake();
    });

    output_running      = true;
    output_thread       = new std::thread(&RGBController_RedragonM813::OutputThreadFunction, this);
}

RGBController_RedragonM813::~RGBController_RedragonM813()
{
    Shutdown();

    controller->SetEventCallback(nullptr);
    StopMusic();

    output_running = false;
    Wake();

    if(output_thread)
    {
        output_thread->join();
        delete output_thread;
    }
}

void RGBController_RedragonM813::SetupZones()
{
    zone bottom_zone;
    bottom_zone.name        = "Bottom";
    bottom_zone.type        = ZONE_TYPE_SINGLE;
    bottom_zone.leds_min    = 1;
    bottom_zone.leds_max    = 1;
    bottom_zone.leds_count  = 1;
    zones.push_back(bottom_zone);

    led bottom_led;
    bottom_led.name         = "Bottom LED";
    leds.push_back(bottom_led);

    SetupColors();
}

/*---------------------------------------------------------*\
| Start on the mode stored in the mouse                     |
\*---------------------------------------------------------*/
void RGBController_RedragonM813::LoadDeviceState()
{
    m813_main_state state;

    if(!controller->GetMain(&state))
    {
        return;
    }

    device_state        = state;
    device_state_valid  = true;

    for(std::size_t i = 0; i < modes.size(); i++)
    {
        if(modes[i].value == state.mode)
        {
            active_mode = (int)i;

            if(modes[i].flags & MODE_FLAG_HAS_BRIGHTNESS)
            {
                modes[i].brightness = state.brightness;
            }

            if(modes[i].flags & MODE_FLAG_HAS_SPEED)
            {
                modes[i].speed = SpeedFromDevice(state.speed);
            }
            break;
        }
    }

    colors[0] = ToRGBColor(state.red, state.green, state.blue);

    /*-----------------------------------------------------*\
    | Nothing to write until the user changes something     |
    \*-----------------------------------------------------*/
}

void RGBController_RedragonM813::Wake()
{
    {
        std::lock_guard<std::mutex> lock(state_mutex);
        state_dirty = true;
    }
    state_cv.notify_all();
}

void RGBController_RedragonM813::DeviceUpdateLEDs()
{
    Wake();
}

void RGBController_RedragonM813::DeviceUpdateZoneLEDs(int /*zone*/)
{
    Wake();
}

void RGBController_RedragonM813::DeviceUpdateSingleLED(int /*led*/)
{
    Wake();
}

void RGBController_RedragonM813::DeviceUpdateMode()
{
    if(modes[active_mode].value == M813_MODE_MUSIC)
    {
        music_interval_ms = MusicInterval(modes[active_mode].speed);
        StartMusic();
    }
    else
    {
        StopMusic();
    }

    Wake();
}

void RGBController_RedragonM813::OutputThreadFunction()
{
    using clock = std::chrono::steady_clock;

    bool                have_written    = device_state_valid;
    m813_main_state     last_written    = device_state;
    clock::time_point   last_write      = clock::now() - 1s;
    clock::time_point   indicator_until = clock::now();
    RGBColor            indicator_color = 0;
    bool                pending         = false;

    while(output_running)
    {
        {
            std::unique_lock<std::mutex> lock(state_mutex);

            if(!state_dirty && !pending)
            {
                state_cv.wait_for(lock, 50ms);
            }
            state_dirty = false;
        }

        if(!output_running)
        {
            break;
        }

        clock::time_point now = clock::now();

        /*-------------------------------------------------*\
        | DPI button: show the new stage color for a moment |
        \*-------------------------------------------------*/
        if(dpi_event.exchange(false))
        {
            int      stage = controller->GetActiveDpiStage();
            RGBColor color;

            if(stage >= 0 && controller->GetDpiColor(stage, &color))
            {
                indicator_color = color;
                indicator_until = now + std::chrono::milliseconds(dpi_indicator_ms.load());
                last_write      = now - 1s;     /* show it right away */
            }
        }

        /*-------------------------------------------------*\
        | Wanted state                                      |
        \*-------------------------------------------------*/
        m813_main_state target  = {};
        const mode&     m       = modes[active_mode];
        RGBColor        color   = colors.empty() ? 0 : colors[0];

        /*-------------------------------------------------*\
        | Modes without speed keep the stored byte, so a    |
        | change of color alone is one identical-sized write|
        \*-------------------------------------------------*/
        target.speed            = ((m.flags & MODE_FLAG_HAS_SPEED) && m.value < M813_MODE_DIRECT) ? SpeedToDevice(m.speed) : (have_written ? last_written.speed : SpeedToDevice(5));

        if(now < indicator_until)
        {
            target.mode         = M813_MODE_STATIC;
            color               = indicator_color;
            target.brightness   = M813_BRIGHTNESS_MAX;
        }
        else if(m.value == M813_MODE_DIRECT)
        {
            target.mode         = M813_MODE_STATIC;
            target.brightness   = M813_BRIGHTNESS_MAX;
        }
        else if(m.value == M813_MODE_MUSIC)
        {
            /*---------------------------------------------*\
            | Level drives the brightness byte, in coarse   |
            | steps so silence and small changes do not     |
            | cause writes                                  |
            \*---------------------------------------------*/
            float level         = music_level.load();
            int   steps         = (int)std::lround(level * 8.0f);
            target.mode         = M813_MODE_STATIC;
            target.brightness   = (unsigned char)(m.brightness * steps / 8);
        }
        else
        {
            target.mode         = (unsigned char)m.value;
            target.brightness   = (m.flags & MODE_FLAG_HAS_BRIGHTNESS) ? (unsigned char)m.brightness : M813_BRIGHTNESS_MAX;

            if(!(m.flags & MODE_FLAG_HAS_PER_LED_COLOR))
            {
                color = 0;
            }
        }

        target.red              = RGBGetRValue(color);
        target.green            = RGBGetGValue(color);
        target.blue             = RGBGetBValue(color);

        pending = (now < indicator_until);

        if(have_written && target == last_written)
        {
            continue;
        }

        unsigned int interval = (m.value == M813_MODE_MUSIC) ? music_interval_ms.load() : M813_WRITE_INTERVAL_MS;

        if(now - last_write < std::chrono::milliseconds(interval))
        {
            pending = true;
            continue;
        }

        if(controller->SetMain(target))
        {
            last_written = target;
            have_written = true;
        }
        last_write = clock::now();
    }
}

void RGBController_RedragonM813::StartMusic()
{
    if(music_thread == nullptr)
    {
        music_running   = true;
        music_thread    = new std::thread(&RGBController_RedragonM813::MusicThreadFunction, this);
    }
}

void RGBController_RedragonM813::StopMusic()
{
    if(music_thread != nullptr)
    {
        music_running   = false;
        music_thread->join();
        delete music_thread;
        music_thread    = nullptr;
    }
}

void RGBController_RedragonM813::MusicThreadFunction()
{
    RedragonKumaraAudio audio;
    bool                opened  = false;
    bool                warned  = false;

    while(music_running)
    {
        if(!opened)
        {
            opened = audio.Open();

            if(!opened)
            {
                if(!warned)
                {
                    LOG_WARNING("[%s] Music mode: could not capture the audio output (needs libpulse-simple and a PulseAudio/PipeWire server), retrying", name.c_str());
                    warned = true;
                }

                for(int i = 0; i < 10 && music_running; i++)
                {
                    std::this_thread::sleep_for(100ms);
                }
                continue;
            }
        }

        float level = 0.0f;

        if(!audio.ReadLevel(music_interval_ms, &level))
        {
            audio.Close();
            opened = false;
            continue;
        }

        music_level = level;
        Wake();
    }

    music_level = 0.0f;
}

/*=========================================================*\
| DPI stage colors (scroll wheel)                           |
\*=========================================================*/

RGBController_RedragonM813Dpi::RGBController_RedragonM813Dpi(std::shared_ptr<RedragonM813Controller> controller_ptr)
{
    controller      = controller_ptr;
    stage_count     = controller->GetDpiStageCount();

    if(stage_count < 1)
    {
        stage_count = 5;
    }

    name            = controller->GetNameString() + " DPI / Scroll Wheel";
    vendor          = "Redragon";
    type            = DEVICE_TYPE_MOUSE;
    description     = "Redragon Mouse, DPI stage colors (shown by the scroll wheel)";
    location        = controller->GetDeviceLocation();
    serial          = controller->GetSerialString();

    mode Static;
    Static.name         = "Static";
    Static.value        = 0;
    Static.flags        = MODE_FLAG_HAS_PER_LED_COLOR | MODE_FLAG_AUTOMATIC_SAVE;
    Static.color_mode   = MODE_COLORS_PER_LED;
    modes.push_back(Static);

    SetupZones();
}

RGBController_RedragonM813Dpi::~RGBController_RedragonM813Dpi()
{
    Shutdown();
}

void RGBController_RedragonM813Dpi::SetupZones()
{
    zone dpi_zone;
    dpi_zone.name       = "DPI Stages";
    dpi_zone.type       = ZONE_TYPE_LINEAR;
    dpi_zone.leds_min   = stage_count;
    dpi_zone.leds_max   = stage_count;
    dpi_zone.leds_count = stage_count;
    zones.push_back(dpi_zone);

    for(int i = 0; i < stage_count; i++)
    {
        led dpi_led;
        dpi_led.name    = "DPI " + std::to_string(i + 1);
        leds.push_back(dpi_led);
    }

    SetupColors();

    device_colors.assign(stage_count, 0);

    for(int i = 0; i < stage_count; i++)
    {
        RGBColor color;

        if(controller->GetDpiColor(i, &color))
        {
            colors[i]           = color;
            device_colors[i]    = color;
        }
    }
}

void RGBController_RedragonM813Dpi::DeviceUpdateLEDs()
{
    for(int i = 0; i < stage_count; i++)
    {
        if(colors[i] != device_colors[i] && controller->SetDpiColor(i, colors[i]))
        {
            device_colors[i] = colors[i];
        }
    }
}

void RGBController_RedragonM813Dpi::DeviceUpdateZoneLEDs(int /*zone*/)
{
    DeviceUpdateLEDs();
}

void RGBController_RedragonM813Dpi::DeviceUpdateSingleLED(int /*led*/)
{
    DeviceUpdateLEDs();
}

void RGBController_RedragonM813Dpi::DeviceUpdateMode()
{
    DeviceUpdateLEDs();
}
