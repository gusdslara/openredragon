/*---------------------------------------------------------*\
| RedragonM813Controller.h                                  |
|                                                           |
|   Driver for the Redragon M813 RGB PRO (Areson / CompX    |
|   CX52850, 25a7:fa7b wired, 25a7:fa7c 2.4G receiver)      |
|                                                           |
|   Protocol: 17-byte Feature report 8                      |
|     08 CMD 00 AH AL LEN D0..D9 CHK                        |
|   CHK = 0x55 - sum(bytes 0..15). Replies and events come  |
|   back as Input report 9 on the same interface.           |
|   CMD 07 writes LEN bytes of configuration memory, CMD 08 |
|   reads them. Every write is stored in flash.             |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <hidapi.h>
#include "RGBController.h"

#define M813_REPORT_ID_OUT          0x08
#define M813_REPORT_ID_IN           0x09
#define M813_PACKET_SIZE            17
#define M813_DATA_MAX               10

enum
{
    M813_CMD_CONNECT_STATUS = 0x03,     /* resp[5] = 1 when the mouse is linked */
    M813_CMD_BATTERY        = 0x04,     /* resp[5] = percent, resp[6] = charging */
    M813_CMD_WRITE          = 0x07,
    M813_CMD_READ           = 0x08,
    M813_CMD_EVENT          = 0x0A,     /* unsolicited: DPI or profile button pressed */
    /*-----------------------------------------------------*\
    | Never send 0x0B, 0x0C or 0x0D: they reset the mouse,  |
    | and one of them leaves it in the CompX bootloader     |
    | (25a7:fabc) until the firmware is flashed again       |
    \*-----------------------------------------------------*/
};

/*---------------------------------------------------------*\
| Configuration memory map (every group sums to 0x55)       |
\*---------------------------------------------------------*/
enum
{
    M813_ADDR_DPI_COUNT     = 0x02,     /* (count, chk)                     */
    M813_ADDR_DPI_ACTIVE    = 0x04,     /* (stage, chk), 0-based            */
    M813_ADDR_DPI_TABLE     = 0x0C,     /* 8 x (x, y, mul, chk)             */
    M813_ADDR_DPI_COLORS    = 0x2C,     /* 8 x (R, G, B, chk): wheel color  */
    M813_ADDR_WHEEL_EFFECT  = 0x4C,     /* mode, brightness, speed, spare   */
    M813_ADDR_MAIN          = 0xA0,     /* mode R G B speed brightness chk  */
};

#define M813_DPI_STAGES_MAX         8

enum
{
    M813_MODE_RAINBOW_WAVE      = 0x00,
    M813_MODE_BREATHING         = 0x01,
    M813_MODE_STATIC            = 0x02,
    M813_MODE_SPECTRUM_CYCLE    = 0x03,
    M813_MODE_OFF               = 0x04,
    M813_MODE_SINGLE_COLOR_WAVE = 0x05,
    M813_MODE_COLORFUL_BREATHING= 0x07,
};

struct m813_main_state
{
    unsigned char   mode;
    unsigned char   red;
    unsigned char   green;
    unsigned char   blue;
    unsigned char   speed;          /* delay: higher is slower */
    unsigned char   brightness;     /* 0 - 255 */

    bool operator==(const m813_main_state& o) const
    {
        return mode == o.mode && red == o.red && green == o.green && blue == o.blue
            && speed == o.speed && brightness == o.brightness;
    }
    bool operator!=(const m813_main_state& o) const { return !(*this == o); }
};

class RedragonM813Controller
{
public:
    RedragonM813Controller(hid_device* dev_handle, const char* path, std::string dev_name, bool wireless);
    ~RedragonM813Controller();

    std::string     GetDeviceLocation();
    std::string     GetNameString();
    std::string     GetSerialString();
    bool            IsWireless();

    /*-----------------------------------------------------*\
    | Configuration memory access (blocking, thread safe)   |
    \*-----------------------------------------------------*/
    bool            Read(unsigned short addr, unsigned char* data, unsigned int len);
    bool            Write(unsigned short addr, const unsigned char* data, unsigned int len);

    bool            GetMain(m813_main_state* state);
    bool            SetMain(const m813_main_state& state);

    int             GetDpiStageCount();
    int             GetActiveDpiStage();
    bool            GetDpiColor(int stage, RGBColor* color);
    bool            SetDpiColor(int stage, RGBColor color);

    /*-----------------------------------------------------*\
    | Called from the reader thread on every event report   |
    | (DPI or profile button). Must not block or do I/O.    |
    \*-----------------------------------------------------*/
    void            SetEventCallback(std::function<void(unsigned char kind)> callback);

private:
    bool            Transfer(unsigned char cmd, unsigned short addr, unsigned char len, const unsigned char* data, unsigned char* reply);
    void            ReaderThreadFunction();

    hid_device*                 dev;
    std::string                 location;
    std::string                 name;
    bool                        wireless;

    std::mutex                  io_mutex;
    std::mutex                  reply_mutex;
    std::condition_variable     reply_cv;
    std::deque<std::array<unsigned char, M813_PACKET_SIZE>> replies;

    std::thread*                reader_thread;
    std::atomic<bool>           reader_running;

    std::mutex                  callback_mutex;
    std::function<void(unsigned char)> event_callback;
};
