/*---------------------------------------------------------*\
| RedragonKumaraAudio.cpp                                   |
|                                                           |
|   Audio level meter for the Redragon Kumara Elite Pro     |
|   Music effects                                           |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <cmath>
#include <cstdint>
#include "RedragonKumaraAudio.h"

#define KUMARA_AUDIO_RATE           44100

/*---------------------------------------------------------*\
| Automatic gain: the level is relative to the loudest      |
| recent interval, which decays slowly (per 33 ms); below   |
| the floor (about -60 dBFS) it counts as silence           |
\*---------------------------------------------------------*/
#define KUMARA_AUDIO_PEAK_DECAY     0.995f
#define KUMARA_AUDIO_PEAK_FLOOR     0.001f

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
    peak    = KUMARA_AUDIO_PEAK_FLOOR;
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

    peak = KUMARA_AUDIO_PEAK_FLOOR;

    return(true);
#else
    return(false);
#endif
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

bool RedragonKumaraAudio::ReadLevel(unsigned int interval_ms, float* level)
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

    for(short sample : samples)
    {
        sum += (double)sample * (double)sample;
    }

    float rms = (float)(sqrt(sum / samples.size()) / 32768.0);

    float decayed = peak * powf(KUMARA_AUDIO_PEAK_DECAY, interval_ms / 33.0f);

    peak = (rms > decayed) ? rms : decayed;

    if(peak < KUMARA_AUDIO_PEAK_FLOOR)
    {
        peak = KUMARA_AUDIO_PEAK_FLOOR;
    }

    *level = (rms < peak) ? (rms / peak) : 1.0f;

    return(true);
#else
    (void)interval_ms;
    (void)level;

    return(false);
#endif
}
