/*---------------------------------------------------------*\
| RGBController_RedragonKumara.cpp                          |
|                                                           |
|   RGBController for Redragon Kumara Elite Pro (K552-KRS)  |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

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
    @comment Hardware effects only. Wired and 2.4G dongle.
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
};

RGBController_RedragonKumara::RGBController_RedragonKumara(RedragonKumaraController* controller_ptr)
{
    controller              = controller_ptr;

    name                    = controller->GetNameString();
    vendor                  = "Redragon";
    type                    = DEVICE_TYPE_KEYBOARD;
    description             = controller->IsWireless() ? "Redragon Keyboard (2.4G dongle)" : "Redragon Keyboard (wired)";
    location                = controller->GetDeviceLocation();
    serial                  = controller->GetSerialString();

    for(const kumara_mode_def& def : kumara_modes)
    {
        mode new_mode;
        new_mode.name           = def.name;
        new_mode.value          = def.value;
        new_mode.flags          = def.flags | MODE_FLAG_AUTOMATIC_SAVE;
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
            new_mode.speed_max      = KUMARA_SPEED_MAX;
            new_mode.speed          = 3;
        }

        modes.push_back(new_mode);
    }

    SetupZones();
}

RGBController_RedragonKumara::~RGBController_RedragonKumara()
{
    Shutdown();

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
    unsigned char   fw_mode     = m.value & 0xFF;
    unsigned char   slot        = (m.value >> 8) & 0xFF;
    unsigned char   brightness  = (m.flags & MODE_FLAG_HAS_BRIGHTNESS) ? m.brightness : KUMARA_BRIGHTNESS_MAX;
    unsigned char   speed       = (m.flags & MODE_FLAG_HAS_SPEED)      ? m.speed      : 3;

    controller->SetMode(fw_mode, brightness, speed, slot);
}
