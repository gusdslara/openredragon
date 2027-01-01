/*---------------------------------------------------------*\
| RedragonKumaraAudio.h                                     |
|                                                           |
|   Audio level meter for the Redragon Kumara Elite Pro     |
|   Music effects: measures what is playing on the default  |
|   output (PulseAudio/PipeWire monitor source)             |
|                                                           |
|   libpulse-simple is loaded at runtime, so OpenRGB does   |
|   not depend on it; without it Open() just fails          |
|                                                           |
|   Gustavo Lara (gusdslara)                    27 Nov 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <vector>

class RedragonKumaraAudio
{
public:
    RedragonKumaraAudio();
    ~RedragonKumaraAudio();

    bool    Open();
    void    Close();

    /*-----------------------------------------------------*\
    | Blocks for interval_ms of audio and returns its       |
    | bass level as 0.0 - 1.0, relative to the recent peak  |
    | and with the beats brought out.  silent (optional) is |
    | set when the whole band is below about -60 dBFS.      |
    | Returns false if the audio stream was lost.           |
    \*-----------------------------------------------------*/
    bool    ReadLevel(unsigned int interval_ms, float* level, bool* silent = nullptr);

private:
    void    Reset();

    void*               library;
    void*               stream;
    float               peak;
    float               average;
    float               value;
    float               lowpass[2];
    std::vector<short>  samples;
};
