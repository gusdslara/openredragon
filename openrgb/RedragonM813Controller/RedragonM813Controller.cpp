/*---------------------------------------------------------*\
| RedragonM813Controller.cpp                                |
|                                                           |
|   Driver for the Redragon M813 RGB PRO (Areson / CompX)   |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <chrono>
#include <cstring>
#include "LogManager.h"
#include "StringUtils.h"
#include "RedragonM813Controller.h"

using namespace std::chrono_literals;

static unsigned char GroupChecksum(const unsigned char* data, unsigned int len)
{
    unsigned char sum = 0;

    for(unsigned int i = 0; i < len; i++)
    {
        sum += data[i];
    }

    return((unsigned char)(0x55 - sum));
}

RedragonM813Controller::RedragonM813Controller(hid_device* dev_handle, const char* path, std::string dev_name, bool is_wireless)
{
    dev             = dev_handle;
    location        = path;
    name            = dev_name;
    wireless        = is_wireless;

    reader_running  = true;
    reader_thread   = new std::thread(&RedragonM813Controller::ReaderThreadFunction, this);
}

RedragonM813Controller::~RedragonM813Controller()
{
    reader_running = false;

    if(reader_thread)
    {
        reader_thread->join();
        delete reader_thread;
    }

    hid_close(dev);
}

std::string RedragonM813Controller::GetDeviceLocation()
{
    return("HID: " + location);
}

std::string RedragonM813Controller::GetNameString()
{
    return(name);
}

std::string RedragonM813Controller::GetSerialString()
{
    wchar_t serial_string[128];

    if(hid_get_serial_number_string(dev, serial_string, 128) != 0)
    {
        return("");
    }

    return(StringUtils::wstring_to_string(serial_string));
}

bool RedragonM813Controller::IsWireless()
{
    return(wireless);
}

void RedragonM813Controller::SetEventCallback(std::function<void(unsigned char kind)> callback)
{
    std::lock_guard<std::mutex> lock(callback_mutex);
    event_callback = callback;
}

/*---------------------------------------------------------*\
| The reader thread owns hid_read: replies are queued for   |
| Transfer(), button events go to the callback              |
\*---------------------------------------------------------*/
void RedragonM813Controller::ReaderThreadFunction()
{
    unsigned char buf[64];

    while(reader_running)
    {
        int len = hid_read_timeout(dev, buf, sizeof(buf), 100);

        if(len < 0)
        {
            std::this_thread::sleep_for(100ms);
            continue;
        }

        if(len < 2 || buf[0] != M813_REPORT_ID_IN)
        {
            continue;
        }

        if(buf[1] == M813_CMD_EVENT)
        {
            std::lock_guard<std::mutex> lock(callback_mutex);

            if(event_callback)
            {
                event_callback(len > 6 ? buf[6] : 0);
            }
            continue;
        }

        std::array<unsigned char, M813_PACKET_SIZE> reply{};
        memcpy(reply.data(), buf, std::min<size_t>(len, M813_PACKET_SIZE));

        {
            std::lock_guard<std::mutex> lock(reply_mutex);
            replies.push_back(reply);

            while(replies.size() > 16)
            {
                replies.pop_front();
            }
        }
        reply_cv.notify_all();
    }
}

/*---------------------------------------------------------*\
| One command, matched to its reply by command, address and |
| length (late replies to earlier retries are discarded)    |
\*---------------------------------------------------------*/
bool RedragonM813Controller::Transfer(unsigned char cmd, unsigned short addr, unsigned char len, const unsigned char* data, unsigned char* reply)
{
    unsigned char packet[M813_PACKET_SIZE];
    const auto    timeout = wireless ? 600ms : 300ms;

    memset(packet, 0, sizeof(packet));
    packet[0] = M813_REPORT_ID_OUT;
    packet[1] = cmd;
    packet[3] = addr >> 8;
    packet[4] = addr & 0xFF;
    packet[5] = len;

    if(data)
    {
        memcpy(&packet[6], data, len);
    }

    packet[16] = GroupChecksum(packet, 16);

    std::lock_guard<std::mutex> io_lock(io_mutex);

    for(int attempt = 0; attempt < 3; attempt++)
    {
        {
            std::lock_guard<std::mutex> lock(reply_mutex);
            replies.clear();
        }

        if(hid_send_feature_report(dev, packet, sizeof(packet)) < 0)
        {
            std::this_thread::sleep_for(20ms);
            continue;
        }

        std::unique_lock<std::mutex> lock(reply_mutex);
        auto deadline = std::chrono::steady_clock::now() + timeout;

        while(std::chrono::steady_clock::now() < deadline)
        {
            for(const std::array<unsigned char, M813_PACKET_SIZE>& r : replies)
            {
                if(r[1] == cmd && r[3] == packet[3] && r[4] == packet[4] && r[5] == packet[5])
                {
                    if(reply)
                    {
                        memcpy(reply, r.data(), M813_PACKET_SIZE);
                    }
                    return(r[2] == 0x00);
                }
            }

            reply_cv.wait_until(lock, deadline);
        }
    }

    LOG_DEBUG("[Redragon M813] command %02X at %04X got no reply", cmd, addr);
    return(false);
}

bool RedragonM813Controller::Read(unsigned short addr, unsigned char* data, unsigned int len)
{
    unsigned char reply[M813_PACKET_SIZE];

    while(len > 0)
    {
        unsigned char chunk = (unsigned char)std::min<unsigned int>(len, M813_DATA_MAX);

        if(!Transfer(M813_CMD_READ, addr, chunk, nullptr, reply))
        {
            return(false);
        }

        memcpy(data, &reply[6], chunk);
        data += chunk;
        addr += chunk;
        len  -= chunk;
    }

    return(true);
}

bool RedragonM813Controller::Write(unsigned short addr, const unsigned char* data, unsigned int len)
{
    while(len > 0)
    {
        unsigned char chunk = (unsigned char)std::min<unsigned int>(len, M813_DATA_MAX);

        if(!Transfer(M813_CMD_WRITE, addr, chunk, data, nullptr))
        {
            return(false);
        }

        data += chunk;
        addr += chunk;
        len  -= chunk;
    }

    return(true);
}

bool RedragonM813Controller::GetMain(m813_main_state* state)
{
    unsigned char buf[7];

    if(!Read(M813_ADDR_MAIN, buf, sizeof(buf)) || GroupChecksum(buf, 6) != buf[6])
    {
        return(false);
    }

    state->mode         = buf[0];
    state->red          = buf[1];
    state->green        = buf[2];
    state->blue         = buf[3];
    state->speed        = buf[4];
    state->brightness   = buf[5];
    return(true);
}

bool RedragonM813Controller::SetMain(const m813_main_state& state)
{
    /*-----------------------------------------------------*\
    | The 7-byte group is written in one command: the mouse |
    | ignores a group whose checksum does not validate      |
    \*-----------------------------------------------------*/
    unsigned char buf[7] = { state.mode, state.red, state.green, state.blue, state.speed, state.brightness, 0 };
    buf[6] = GroupChecksum(buf, 6);

    return(Write(M813_ADDR_MAIN, buf, sizeof(buf)));
}

int RedragonM813Controller::GetDpiStageCount()
{
    unsigned char buf[2];

    if(!Read(M813_ADDR_DPI_COUNT, buf, sizeof(buf)) || GroupChecksum(buf, 1) != buf[1] || buf[0] < 1 || buf[0] > M813_DPI_STAGES_MAX)
    {
        return(-1);
    }

    return(buf[0]);
}

int RedragonM813Controller::GetActiveDpiStage()
{
    unsigned char buf[2];

    if(!Read(M813_ADDR_DPI_ACTIVE, buf, sizeof(buf)) || GroupChecksum(buf, 1) != buf[1] || buf[0] >= M813_DPI_STAGES_MAX)
    {
        return(-1);
    }

    return(buf[0]);
}

bool RedragonM813Controller::GetDpiColor(int stage, RGBColor* color)
{
    unsigned char buf[4];

    if(stage < 0 || stage >= M813_DPI_STAGES_MAX)
    {
        return(false);
    }

    if(!Read(M813_ADDR_DPI_COLORS + 4 * stage, buf, sizeof(buf)) || GroupChecksum(buf, 3) != buf[3])
    {
        return(false);
    }

    *color = ToRGBColor(buf[0], buf[1], buf[2]);
    return(true);
}

bool RedragonM813Controller::SetDpiColor(int stage, RGBColor color)
{
    if(stage < 0 || stage >= M813_DPI_STAGES_MAX)
    {
        return(false);
    }

    unsigned char buf[4] = { (unsigned char)RGBGetRValue(color), (unsigned char)RGBGetGValue(color), (unsigned char)RGBGetBValue(color), 0 };
    buf[3] = GroupChecksum(buf, 3);

    return(Write(M813_ADDR_DPI_COLORS + 4 * stage, buf, sizeof(buf)));
}
