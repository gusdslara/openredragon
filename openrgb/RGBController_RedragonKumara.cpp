/*---------------------------------------------------------*\
| RGBController_RedragonKumara.cpp                          |
|                                                           |
|   RGBController for Redragon Kumara Elite Pro (K552-KRS)  |
|                                                           |
|   Gustavo Lara (gusdslara)                    27 Nov 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <chrono>
#include "LogManager.h"
#include "RedragonKumaraAudio.h"
#include "RGBController_RedragonKumara.h"

/**------------------------------------------------------------------*\
    @name Redragon Kumara Elite Pro
    @category Keyboard
    @type USB
    @save :white_check_mark:
    @direct :white_check_mark:
    @effects :white_check_mark:
    @detectors DetectRedragonKumara
    @comment The LEDs have fixed colors. The Music modes (wired,
        Linux) follow the bass of the default audio output while
        OpenRGB is running. Direct (wired) is a level meter, not per
        key color: the tallest column of its 6x18 grid is drawn by
        the firmware as a bar of rows. Entering Direct or a Music
        mode replaces the effect saved in the keyboard.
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

/*---------------------------------------------------------*\
| Music + reactive: value also carries the base mode in     |
| bits 8-15.  Speed is the speed of the base effect, levels |
| go every 33 ms.  After KUMARA_REST_SILENCE_MS of silence  |
| no level is sent and the firmware returns to the base     |
| mode by itself about 1 s later                            |
\*---------------------------------------------------------*/
#define KUMARA_REST_FLAG            0x40000
#define KUMARA_REST_INTERVAL_MS     33
#define KUMARA_REST_SILENCE_MS      2000

/*---------------------------------------------------------*\
| Direct mode: the keyboard has no per key command.  The    |
| zone is a 6x18 grid shaped like the keys, so effects draw |
| their whole frame; the height of its tallest column is    |
| sent as the level of the Music bar effect, which lights   |
| the rows from the bottom up.  The level is resent to keep |
| the firmware in the Music effect                          |
\*---------------------------------------------------------*/
#define KUMARA_DIRECT_FLAG          0x20000
#define KUMARA_DIRECT_ROWS          6
#define KUMARA_DIRECT_COLS          18
#define KUMARA_DIRECT_LEDS          (KUMARA_DIRECT_ROWS * KUMARA_DIRECT_COLS)
#define KUMARA_DIRECT_KEEPALIVE_MS  100

/*---------------------------------------------------------*\
| Wait after a failed write, e.g. keyboard unplugged        |
\*---------------------------------------------------------*/
#define KUMARA_RETRY_MS             500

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
#ifdef __linux__
    { "Music Visualizer 1 (Center)", KUMARA_MUSIC_FLAG | KUMARA_MUSIC_CENTER,            MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Music Visualizer 2 (Bars)",   KUMARA_MUSIC_FLAG | KUMARA_MUSIC_BARS,              MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Music Visualizer 3 (Pulse)",  KUMARA_MUSIC_FLAG | KUMARA_MUSIC_PULSE,             MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED  },
    { "Music Bars + Dripping Ripples", KUMARA_MUSIC_FLAG | KUMARA_REST_FLAG | (KUMARA_MODE_DRIPPING_RIPPLES << 8) | KUMARA_MUSIC_BARS, MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED },
    { "Music Bars + Ripples Shining", KUMARA_MUSIC_FLAG | KUMARA_REST_FLAG | (KUMARA_MODE_RIPPLES_SHINING << 8) | KUMARA_MUSIC_BARS, MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED },
    { "Music Bars + Shadow Disappear", KUMARA_MUSIC_FLAG | KUMARA_REST_FLAG | (KUMARA_MODE_SHADOW_DISAPPEAR << 8) | KUMARA_MUSIC_BARS, MODE_FLAG_HAS_BRIGHTNESS | MODE_FLAG_HAS_SPEED },
#endif
};

#define KUMARA_MODE_COUNT   (sizeof(kumara_modes) / sizeof(kumara_modes[0]))

RGBController_RedragonKumara::RGBController_RedragonKumara(RedragonKumaraController* controller_ptr)
{
    controller              = controller_ptr;
    music_thread            = nullptr;
    music_thread_running    = false;
    music_effect            = KUMARA_MUSIC_CENTER;
    music_level_max         = KUMARA_MUSIC_CENTER_MAX;
    music_interval_ms       = kumara_music_intervals[KUMARA_MUSIC_SPEED_MAX];
    music_base              = -1;
    music_rest_on_silence   = false;
    direct_active           = false;
    direct_level            = 0;

    name                    = controller->GetNameString();
    vendor                  = "Redragon";
    type                    = DEVICE_TYPE_KEYBOARD;
    description             = controller->IsWireless() ? "Redragon Keyboard (2.4G dongle)" : "Redragon Keyboard (wired)";
    location                = controller->GetDeviceLocation();
    serial                  = controller->GetSerialString();

    if(!controller->IsWireless())
    {
        mode direct_mode;
        direct_mode.name        = "Direct";
        direct_mode.value       = KUMARA_DIRECT_FLAG;
        direct_mode.flags       = MODE_FLAG_HAS_PER_LED_COLOR;
        direct_mode.color_mode  = MODE_COLORS_PER_LED;
        modes.push_back(direct_mode);
    }

    for(unsigned int mode_idx = 0; mode_idx < KUMARA_MODE_COUNT; mode_idx++)
    {
        const kumara_mode_def&  def     = kumara_modes[mode_idx];
        bool                    music   = (def.value & KUMARA_MUSIC_FLAG) != 0;
        bool                    rest    = (def.value & KUMARA_REST_FLAG)  != 0;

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
            bool music_speed        = music && !rest;

            new_mode.speed_max      = music_speed ? KUMARA_MUSIC_SPEED_MAX : KUMARA_SPEED_MAX;
            new_mode.speed          = music_speed ? KUMARA_MUSIC_SPEED_MAX : 3;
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
    /*-----------------------------------------------------*\
    | Only the wired keyboard takes a level, see Direct     |
    \*-----------------------------------------------------*/
    if(controller->IsWireless())
    {
        return;
    }

    zone rows_zone;
    rows_zone.name              = "Rows";
    rows_zone.type              = ZONE_TYPE_MATRIX;
    rows_zone.leds_min          = KUMARA_DIRECT_LEDS;
    rows_zone.leds_max          = KUMARA_DIRECT_LEDS;
    rows_zone.leds_count        = KUMARA_DIRECT_LEDS;

    unsigned int direct_map[KUMARA_DIRECT_LEDS];

    for(unsigned int i = 0; i < KUMARA_DIRECT_LEDS; i++)
    {
        direct_map[i]           = i;
    }

    rows_zone.matrix_map.Set(KUMARA_DIRECT_ROWS, KUMARA_DIRECT_COLS, direct_map);
    zones.push_back(rows_zone);

    for(unsigned int row = 0; row < KUMARA_DIRECT_ROWS; row++)
    {
        for(unsigned int col = 0; col < KUMARA_DIRECT_COLS; col++)
        {
            led key_led;
            key_led.name        = "Row " + std::to_string(row + 1) + " Column " + std::to_string(col + 1);
            leds.push_back(key_led);
        }
    }

    SetupColors();
}

void RGBController_RedragonKumara::DeviceUpdateLEDs()
{
    if(modes.empty() || !(modes[active_mode].value & KUMARA_DIRECT_FLAG))
    {
        return;
    }

    if(colors.size() < KUMARA_DIRECT_LEDS)
    {
        return;
    }

    /*-----------------------------------------------------*\
    | Direct is the default mode, so colors can arrive      |
    | before any mode update: enter it first                |
    \*-----------------------------------------------------*/
    if(!direct_active)
    {
        DeviceUpdateMode();
        return;
    }

    /*-----------------------------------------------------*\
    | Height of each column: brightest channel, summed      |
    | over the 6 rows                                       |
    \*-----------------------------------------------------*/
    unsigned int column[KUMARA_DIRECT_COLS] = { 0 };

    for(unsigned int row = 0; row < KUMARA_DIRECT_ROWS; row++)
    {
        for(unsigned int col = 0; col < KUMARA_DIRECT_COLS; col++)
        {
            RGBColor        color   = colors[row * KUMARA_DIRECT_COLS + col];
            unsigned int    red     = RGBGetRValue(color);
            unsigned int    green   = RGBGetGValue(color);
            unsigned int    blue    = RGBGetBValue(color);
            unsigned int    value   = (red > green) ? red : green;

            column[col] += (value > blue) ? value : blue;
        }
    }

    /*-----------------------------------------------------*\
    | Level: the tallest column, so the bar reaches the     |
    | same height as the peak of an audio spectrum on a per |
    | key keyboard; an even effect gives its brightness     |
    \*-----------------------------------------------------*/
    unsigned int tallest = 0;

    for(unsigned int col = 0; col < KUMARA_DIRECT_COLS; col++)
    {
        if(column[col] > tallest)
        {
            tallest = column[col];
        }
    }

    /*-----------------------------------------------------*\
    | The vendor software only sends even levels            |
    \*-----------------------------------------------------*/
    unsigned char level = (unsigned char)(tallest * KUMARA_MUSIC_BARS_MAX / (255 * KUMARA_DIRECT_ROWS)) & 0xFE;

    direct_level = level;

    controller->SetMusicLevel(KUMARA_MUSIC_BARS, level);
}

void RGBController_RedragonKumara::DeviceUpdateZoneLEDs(int /*zone*/)
{
    DeviceUpdateLEDs();
}

void RGBController_RedragonKumara::DeviceUpdateSingleLED(int /*led*/)
{
    DeviceUpdateLEDs();
}

void RGBController_RedragonKumara::DeviceUpdateMode()
{
    const mode&     m           = modes[active_mode];

    if(m.value & KUMARA_DIRECT_FLAG)
    {
        /*-------------------------------------------------*\
        | Full brightness base, as for the Music modes      |
        \*-------------------------------------------------*/
        SetMusicBase(KUMARA_MODE_STATIC, KUMARA_BRIGHTNESS_MAX, 3);

        music_rest_on_silence   = false;
        direct_active           = true;

        StartMusic();
        DeviceUpdateLEDs();
        return;
    }

    direct_active = false;

    if(m.value & KUMARA_MUSIC_FLAG)
    {
        bool rest           = (m.value & KUMARA_REST_FLAG) != 0;

        music_effect        = m.value & 0xFF;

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
        | when the levels stop (silence in the Ripples      |
        | modes, OpenRGB closed): Static, or the reactive   |
        | base effect                                       |
        \*-------------------------------------------------*/
        if(rest)
        {
            music_interval_ms   = KUMARA_REST_INTERVAL_MS;
            SetMusicBase((m.value >> 8) & 0xFF, m.brightness, m.speed);
        }
        else
        {
            music_interval_ms   = kumara_music_intervals[(m.speed > KUMARA_MUSIC_SPEED_MAX) ? KUMARA_MUSIC_SPEED_MAX : m.speed];
            SetMusicBase(KUMARA_MODE_STATIC, m.brightness, 3);
        }

        music_rest_on_silence = rest;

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

    music_base              = -1;
    music_rest_on_silence   = false;
}

void RGBController_RedragonKumara::SetMusicBase(unsigned char fw_mode, unsigned char brightness, unsigned char speed)
{
    /*-----------------------------------------------------*\
    | Mode commands are saved to the EEPROM: send only when |
    | the base changes                                      |
    \*-----------------------------------------------------*/
    int base = (fw_mode << 16) | (brightness << 8) | speed;

    if(music_base != base)
    {
        music_base = controller->SetMode(fw_mode, brightness, speed) ? base : -1;
    }
}

void RGBController_RedragonKumara::MusicThreadFunction()
{
    RedragonKumaraAudio audio;
    bool                opened  = false;
    bool                warned  = false;
    unsigned int        quiet_ms = 0;

    while(music_thread_running)
    {
        if(direct_active)
        {
            if(opened)
            {
                audio.Close();
                opened = false;
            }

            bool sent = controller->SetMusicLevel(KUMARA_MUSIC_BARS, direct_level);

            std::this_thread::sleep_for(std::chrono::milliseconds(sent ? KUMARA_DIRECT_KEEPALIVE_MS : KUMARA_RETRY_MS));
            continue;
        }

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

        float           level       = 0.0f;
        bool            silent      = false;
        unsigned int    interval    = music_interval_ms;

        if(!audio.ReadLevel(interval, &level, &silent))
        {
            audio.Close();
            opened = false;
            continue;
        }

        /*-------------------------------------------------*\
        | Ripples modes: stop sending in long silence, the  |
        | firmware then returns to the reactive base mode;  |
        | the first sound brings the bars back at once      |
        \*-------------------------------------------------*/
        if(silent)
        {
            quiet_ms = (quiet_ms < KUMARA_REST_SILENCE_MS) ? quiet_ms + interval : quiet_ms;
        }
        else
        {
            quiet_ms = 0;
        }

        if(music_rest_on_silence && quiet_ms >= KUMARA_REST_SILENCE_MS)
        {
            continue;
        }

        /*-------------------------------------------------*\
        | The vendor software only sends even levels        |
        \*-------------------------------------------------*/
        unsigned char value = (unsigned char)(level * music_level_max + 0.5f) & 0xFE;

        if(!controller->SetMusicLevel(music_effect, value))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(KUMARA_RETRY_MS));
        }
    }
}
