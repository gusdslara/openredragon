/*---------------------------------------------------------*\
| RedragonKumaraAudio.cpp                                   |
|                                                           |
|   Audio level meter for the Redragon Kumara Elite Pro     |
|   Music effects                                           |
|                                                           |
|   Gustavo Lara (gusdslara)                    27 Nov 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <cmath>
#include <cstdint>
#include "RedragonKumaraAudio.h"

#define KUMARA_AUDIO_RATE           44100

/*---------------------------------------------------------*\
| The level follows the bass (two cascaded one pole low     |
| pass filters at about 200 Hz), where the beat is; the     |
| loudness of the whole mix barely moves in most music      |
\*---------------------------------------------------------*/
#define KUMARA_AUDIO_LOWPASS        0.028f

/*---------------------------------------------------------*\
| Automatic gain: the level is relative to the loudest      |
| recent interval, which decays slowly (per 33 ms); below   |
| the floor (about -66 dBFS of bass) it counts as silence   |
\*---------------------------------------------------------*/
#define KUMARA_AUDIO_PEAK_DECAY     0.997f
#define KUMARA_AUDIO_PEAK_FLOOR     0.0005f

/*---------------------------------------------------------*\
| Contrast: half of the recent average level (about 1 s) is |
| taken off, so sustained bass does not hold the effect     |
| full and the beats stand out.  The level rises at once    |
| and falls smoothly (per 33 ms)                            |
\*---------------------------------------------------------*/
#define KUMARA_AUDIO_AVERAGE_RATE   0.03f
#define KUMARA_AUDIO_AVERAGE_CUT    0.5f
#define KUMARA_AUDIO_FALL           0.6f

/*---------------------------------------------------------*\
| Whole band RMS under this (about -60 dBFS) is silence     |
\*---------------------------------------------------------*/
#define KUMARA_AUDIO_SILENCE        0.001f

#ifdef __linux__

#include <dlfcn.h>

/*---------------------------------------------------------*\
| Minimal declarations from <pulse/simple.h>                |
\*---------------------------------------------------------*/
#define PA_STREAM_RECORD            2
#define PA_SAMPLE_S16LE             3

struct pa_sample_spec
{
    int         format;
    uint32_t    rate;
    uint8_t     channels;
};

struct pa_buffer_attr
{
    uint32_t    maxlength;
    uint32_t    tlength;
    uint32_t    prebuf;
    uint32_t    minreq;
    uint32_t    fragsize;
};

typedef void*   (*pa_simple_new_t)(const char* server, const char* name, int dir, const char* dev, const char* stream_name, const pa_sample_spec* ss, const void* map, const pa_buffer_attr* attr, int* error);
typedef int     (*pa_simple_read_t)(void* s, void* data, size_t bytes, int* error);
typedef void    (*pa_simple_free_t)(void* s);

#endif

RedragonKumaraAudio::RedragonKumaraAudio()
{
    library = nullptr;
    stream  = nullptr;

    Reset();
}

RedragonKumaraAudio::~RedragonKumaraAudio()
{
    Close();
}

bool RedragonKumaraAudio::Open()
{
#ifdef __linux__
    Close();

    library = dlopen("libpulse-simple.so.0", RTLD_NOW);

    if(library == nullptr)
    {
        return(false);
    }

    pa_simple_new_t pa_new = (pa_simple_new_t)dlsym(library, "pa_simple_new");

    if(pa_new == nullptr || dlsym(library, "pa_simple_read") == nullptr || dlsym(library, "pa_simple_free") == nullptr)
    {
        Close();
        return(false);
    }

    /*-----------------------------------------------------*\
    | 20 ms fragments keep the level in step with the sound |
    \*-----------------------------------------------------*/
    pa_sample_spec  spec = { PA_SAMPLE_S16LE, KUMARA_AUDIO_RATE, 1 };
    pa_buffer_attr  attr = { (uint32_t)-1, (uint32_t)-1, (uint32_t)-1, (uint32_t)-1, KUMARA_AUDIO_RATE / 50 * sizeof(short) };

    stream = pa_new(nullptr, "OpenRGB", PA_STREAM_RECORD, "@DEFAULT_MONITOR@", "Redragon Kumara Music", &spec, nullptr, &attr, nullptr);

    if(stream == nullptr)
    {
        Close();
        return(false);
    }

    Reset();

    return(true);
#else
    return(false);
#endif
}

void RedragonKumaraAudio::Reset()
{
    peak        = KUMARA_AUDIO_PEAK_FLOOR;
    average     = 0.0f;
    value       = 0.0f;
    lowpass[0]  = 0.0f;
    lowpass[1]  = 0.0f;
}

void RedragonKumaraAudio::Close()
{
#ifdef __linux__
    if(stream != nullptr)
    {
        ((pa_simple_free_t)dlsym(library, "pa_simple_free"))(stream);
        stream = nullptr;
    }

    if(library != nullptr)
    {
        dlclose(library);
        library = nullptr;
    }
#endif
}

bool RedragonKumaraAudio::ReadLevel(unsigned int interval_ms, float* level, bool* silent)
{
#ifdef __linux__
    if(stream == nullptr)
    {
        return(false);
    }

    samples.resize(KUMARA_AUDIO_RATE * interval_ms / 1000);

    if(((pa_simple_read_t)dlsym(library, "pa_simple_read"))(stream, samples.data(), samples.size() * sizeof(short), nullptr) < 0)
    {
        return(false);
    }

    double sum = 0.0;
    double raw = 0.0;

    for(size_t i = 0; i < samples.size(); i++)
    {
        raw += (double)samples[i] * (double)samples[i];

        lowpass[0] += KUMARA_AUDIO_LOWPASS * ((float)samples[i] - lowpass[0]);
        lowpass[1] += KUMARA_AUDIO_LOWPASS * (lowpass[0] - lowpass[1]);

        sum += (double)lowpass[1] * (double)lowpass[1];
    }

    float rms       = (float)(sqrt(sum / samples.size()) / 32768.0);
    float steps     = interval_ms / 33.0f;
    float decayed   = peak * powf(KUMARA_AUDIO_PEAK_DECAY, steps);

    peak = (rms > decayed) ? rms : decayed;

    if(peak < KUMARA_AUDIO_PEAK_FLOOR)
    {
        peak = KUMARA_AUDIO_PEAK_FLOOR;
    }

    float loudness = (rms < KUMARA_AUDIO_PEAK_FLOOR) ? 0.0f : powf(rms / peak, 0.7f);

    /*-----------------------------------------------------*\
    | Take off part of the recent average and stretch what  |
    | is left back to 0.0 - 1.0                             |
    \*-----------------------------------------------------*/
    float cut       = KUMARA_AUDIO_AVERAGE_CUT * average;
    float contrast  = (loudness > cut) ? ((loudness - cut) / (1.0f - cut)) : 0.0f;

    average += (1.0f - powf(1.0f - KUMARA_AUDIO_AVERAGE_RATE, steps)) * (loudness - average);

    if(contrast >= value)
    {
        value = contrast;
    }
    else
    {
        float fall = powf(KUMARA_AUDIO_FALL, steps);

        value = value * fall + contrast * (1.0f - fall);
    }

    *level = value;

    if(silent != nullptr)
    {
        *silent = (sqrt(raw / samples.size()) / 32768.0) < KUMARA_AUDIO_SILENCE;
    }

    return(true);
#else
    (void)interval_ms;
    (void)level;
    (void)silent;

    return(false);
#endif
}
