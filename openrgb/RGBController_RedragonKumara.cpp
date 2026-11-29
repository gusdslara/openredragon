/*---------------------------------------------------------*\
| RGBController_RedragonKumara.cpp                          |
|                                                           |
|   RGBController for Redragon Kumara Elite Pro (K552-KRS)  |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <chrono>
#include "LogManager.h"
#include "RedragonKumaraAudio.h"
#include "RGBController_RedragonKumara.h"
#include "RGBControllerKeyNames.h"

/**------------------------------------------------------------------*\
    @name Redragon Kumara Elite Pro
    @category Keyboard
    @type USB
    @save :white_check_mark:
    @direct :x:
    @effects :white_check_mark:
    @detectors DetectRedragonKumara
    @comment Hardware effects only, in the fixed rainbow colors of
    the LEDs (no color selection). Wired and 2.4G dongle. The two
    Music Visualizer modes are wired only, follow the bass of the
    default audio output (PulseAudio/PipeWire) and work while OpenRGB
    is running.
\*-------------------------------------------------------------------*/

/*---------------------------------------------------------*\
| Custom mode slots stored in firmware                      |
\*---------------------------------------------------------*/
#define KUMARA_SLOT_OFF         1
#define KUMARA_SLOT_PRESET      2

/*---------------------------------------------------------*\
| mode value encodes firmware mode | (slot << 8)            |
\*---------------------------------------------------------*/
#define KUMARA_VALUE(mode, slot) ((mode) | ((slot) << 8))

/*---------------------------------------------------------*\
| Music modes: value is the Music effect with this flag     |
| set.  Speed selects the update interval: the three of the |
| "Frequency Rate" of the vendor software and a faster one  |
\*---------------------------------------------------------*/
#define KUMARA_MUSIC_FLAG       0x10000
#define KUMARA_MUSIC_SPEED_MAX  3

static const unsigned int kumara_music_intervals[] = { 99, 66, 33, 16 };

struct kumara_mode_def
{
    const char*     name;
    int             value;
    unsigned int    flags;
};

static const kumara_mode_def kumara_modes[] =
{
    { "Static",                     KUMARA_MODE_STATIC,             MODE_FLAG_HAS_BRIGHTNESS                        },
    { "Rainbow Static",             KUMARA_MODE_RAINBOW_STATIC,     0                                               },
    { "Breathing",                  KUMARA_MODE_BREATHING,          MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Press and Destroy",          KUMARA_MODE_PRESS_AND_DESTROY,  MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Neon Stream",                KUMARA_MODE_NEON_STREAM,        MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Streamer",                   KUMARA_MODE_STREAMER,           MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Flowing Light and Color",    KUMARA_MODE_FLOWING,            MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Dripping Ripples",           KUMARA_MODE_DRIPPING_RIPPLES,   MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Brilliant Point",            KUMARA_MODE_BRILLIANT_POINT,    MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Flash Away",                 KUMARA_MODE_FLASH_AWAY,         MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Shadow Disappear",           KUMARA_MODE_SHADOW_DISAPPEAR,   MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Ripples Shining",            KUMARA_MODE_RIPPLES_SHINING,    MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Rich and Honored",           KUMARA_MODE_RICH_AND_HONORED,   MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Marquee",                    KUMARA_MODE_MARQUEE,            MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Rotating Storm",             KUMARA_MODE_ROTATING_STORM,     MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Serpentine Horse Race",      KUMARA_MODE_SERPENTINE,         MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Stars Twinkle",              KUMARA_MODE_STARS_TWINKLE,      MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Retro Snake",                KUMARA_MODE_RETRO_SNAKE,        MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Diagonal Transformation",    KUMARA_MODE_DIAGONAL,           MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Sine Wave",                  KUMARA_MODE_SINE_WAVE,          MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Custom (WASD preset)",       KUMARA_VALUE(KUMARA_MODE_CUSTOM, KUMARA_SLOT_PRESET), MODE_FLAG_HAS_BRIGHTNESS },
    { "Off",                        KUMARA_VALUE(KUMARA_MODE_CUSTOM, KUMARA_SLOT_OFF),    0                        },
    { "Music Visualizer 1 (Center)", KUMARA_MUSIC_FLAG | KUMARA_MUSIC_CENTER,            MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Music Visualizer 2 (Bars)",   KUMARA_MUSIC_FLAG | KUMARA_MUSIC_BARS,              MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Music Visualizer 3 (Pulse)",  KUMARA_MUSIC_FLAG | KUMARA_MUSIC_PULSE,             MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
};

RGBController_RedragonKumara::RGBController_RedragonKumara(RedragonKumaraController* controller_ptr)
{
    controller              = controller_ptr;
    music_thread            = nullptr;
    music_thread_running    = false;
    music_effect            = KUMARA_MUSIC_CENTER;
    music_level_max         = KUMARA_MUSIC_CENTER_MAX;
    music_interval_ms       = kumara_music_intervals[KUMARA_MUSIC_SPEED_MAX];
    music_brightness        = -1;

    name                    = controller->GetNameString();
    vendor                  = "Redragon";
    type                    = DEVICE_TYPE_KEYBOARD;
    description             = controller->IsWireless() ? "Redragon Keyboard (2.4G dongle)" : "Redragon Keyboard (wired)";
    location                = controller->GetDeviceLocation();
    serial                  = controller->GetSerialString();

    for(const kumara_mode_def& def : kumara_modes)
    {
        bool music = (def.value & KUMARA_MUSIC_FLAG) != 0;

        /*-------------------------------------------------*\
        | The dongle has no command for the Music level     |
        \*-------------------------------------------------*/
        if(music && controller->IsWireless())
        {
            continue;
        }

        mode new_mode;
        new_mode.name           = def.name;
        new_mode.value          = def.value;
        new_mode.flags          = def.flags | (music ? 0 : MODE_FLAG_AUTOMATIC_SAVE);
        new_mode.color_mode     = MODE_COLORS_NONE;

        if(def.flags & MODE_FLAG_HAS_BRIGHTNESS)
        {
            new_mode.brightness_min = KUMARA_BRIGHTNESS_MIN;
            new_mode.brightness_max = KUMARA_BRIGHTNESS_MAX;
            new_mode.brightness     = KUMARA_BRIGHTNESS_MAX;
        }

        if(def.flags & MODE_FLAG_HAS_SPEED)
        {
            new_mode.speed_min      = KUMARA_SPEED_MIN;
            new_mode.speed_max      = music ? KUMARA_MUSIC_SPEED_MAX : KUMARA_SPEED_MAX;
            new_mode.speed          = music ? KUMARA_MUSIC_SPEED_MAX : 3;
        }

        modes.push_back(new_mode);
    }

    SetupZones();
}

RGBController_RedragonKumara::~RGBController_RedragonKumara()
{
    Shutdown();
    StopMusic();

    delete controller;
}

void RGBController_RedragonKumara::SetupZones()
{
    zone keyboard_zone;
    keyboard_zone.name          = ZONE_EN_KEYBOARD;
    keyboard_zone.type          = ZONE_TYPE_SINGLE;
    keyboard_zone.leds_min      = 1;
    keyboard_zone.leds_max      = 1;
    keyboard_zone.leds_count    = 1;
    zones.push_back(keyboard_zone);

    led keyboard_led;
    keyboard_led.name           = "Keyboard";
    leds.push_back(keyboard_led);

    SetupColors();
}

void RGBController_RedragonKumara::DeviceUpdateLEDs()
{
    /*-----------------------------------------------------*\
    | No per-LED color support yet                          |
    \*-----------------------------------------------------*/
}

void RGBController_RedragonKumara::DeviceUpdateZoneLEDs(int /*zone*/)
{
}

void RGBController_RedragonKumara::DeviceUpdateSingleLED(int /*led*/)
{
}

void RGBController_RedragonKumara::DeviceUpdateMode()
{
    const mode&     m           = modes[active_mode];

    if(m.value & KUMARA_MUSIC_FLAG)
    {
        music_effect        = m.value & 0xFF;
        music_interval_ms   = kumara_music_intervals[(m.speed > KUMARA_MUSIC_SPEED_MAX) ? KUMARA_MUSIC_SPEED_MAX : m.speed];

        switch(music_effect)
        {
            case KUMARA_MUSIC_BARS:
                music_level_max = KUMARA_MUSIC_BARS_MAX;
                break;

            case KUMARA_MUSIC_PULSE:
                music_level_max = KUMARA_MUSIC_PULSE_MAX;
                break;

            default:
                music_level_max = KUMARA_MUSIC_CENTER_MAX;
                break;
        }

        /*-------------------------------------------------*\
        | The Music effect uses the brightness of the last  |
        | mode set, and the keyboard returns to that mode   |
        | when the levels stop (OpenRGB closed): use Static |
        \*-------------------------------------------------*/
        if(music_brightness != (int)m.brightness)
        {
            music_brightness = m.brightness;
            controller->SetMode(KUMARA_MODE_STATIC, m.brightness, 3);
        }

        StartMusic();
        return;
    }

    StopMusic();

    unsigned char   fw_mode     = m.value & 0xFF;
    unsigned char   slot        = (m.value >> 8) & 0xFF;
    unsigned char   brightness  = (m.flags & MODE_FLAG_HAS_BRIGHTNESS) ? m.brightness : KUMARA_BRIGHTNESS_MAX;
    unsigned char   speed       = (m.flags & MODE_FLAG_HAS_SPEED)      ? m.speed      : 3;

    controller->SetMode(fw_mode, brightness, speed, slot);
}

void RGBController_RedragonKumara::StartMusic()
{
    if(music_thread == nullptr)
    {
        music_thread_running    = true;
        music_thread            = new std::thread(&RGBController_RedragonKumara::MusicThreadFunction, this);
    }
}

void RGBController_RedragonKumara::StopMusic()
{
    if(music_thread != nullptr)
    {
        music_thread_running    = false;
        music_thread->join();
        delete music_thread;
        music_thread            = nullptr;
    }

    music_brightness = -1;
}

void RGBController_RedragonKumara::MusicThreadFunction()
{
    RedragonKumaraAudio audio;
    bool                opened  = false;
    bool                warned  = false;

    while(music_thread_running)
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

                /*-----------------------------------------*\
                | Retry once per second, staying responsive |
                \*-----------------------------------------*/
                for(int i = 0; i < 10 && music_thread_running; i++)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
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

        /*-------------------------------------------------*\
        | The vendor software only sends even levels        |
        \*-------------------------------------------------*/
        unsigned char value = (unsigned char)(level * music_level_max + 0.5f) & 0xFE;

        controller->SetMusicLevel(music_effect, value);
    }
}
