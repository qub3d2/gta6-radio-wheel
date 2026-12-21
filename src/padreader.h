// A DualShock 4 on Bluetooth, read by the wheel itself. ViceHook (0.15 at least) reads a PlayStation pad's reports into
// 128 bytes, and Windows refuses a read shorter than the pad's report: 547 bytes for this one. Its reads fail, and
// getPadState shows a pad with nothing pressed. Only pads with reports that long are read here: ViceHook has the rest.
// Read from the script's tick with reads that never wait, so there is no thread to stop on unload.
#pragma once
#include <windows.h>

#include <hidsdi.h>
#include <setupapi.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <main.h>

namespace padreader {

const size_t kViceHookReads = 128;

// A DualShock 4's report as a pad state; false for a report that holds none. Layouts as in ViceHook's hidpad.h.
inline bool parse(const uint8_t* r, size_t n, VhPad* out) {
    size_t sticks, l2, r2, b0, b1;
    if (n >= 12 && r[0] == 0x11) sticks = 3, l2 = 10, r2 = 11, b0 = 7, b1 = 8;  // Bluetooth, full
    else if (n >= 10 && r[0] == 0x01) sticks = 1, l2 = 8, r2 = 9, b0 = 5, b1 = 6;  // Bluetooth, short
    else return false;
    auto axis = [](uint8_t v, bool flip) {
        const int s = (flip ? 127 - static_cast<int>(v) : static_cast<int>(v) - 128) * 258;
        return static_cast<SHORT>(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
    };
    VhPad p{};
    p.thumbLX = axis(r[sticks], false), p.thumbLY = axis(r[sticks + 1], true);
    p.thumbRX = axis(r[sticks + 2], false), p.thumbRY = axis(r[sticks + 3], true);
    p.leftTrigger = r[l2], p.rightTrigger = r[r2];
    static const WORD kHat[8] = {0x0001, 0x0001 | 0x0008, 0x0008, 0x0002 | 0x0008, 0x0002, 0x0002 | 0x0004, 0x0004, 0x0001 | 0x0004};
    WORD w = (r[b0] & 0x0F) < 8 ? kHat[r[b0] & 0x0F] : 0;
    if (r[b0] & 0x10) w |= 0x4000;  // square: X
    if (r[b0] & 0x20) w |= 0x1000;  // cross: A
    if (r[b0] & 0x40) w |= 0x2000;  // circle: B
    if (r[b0] & 0x80) w |= 0x8000;  // triangle: Y
    if (r[b1] & 0x01) w |= 0x0100;  // L1
    if (r[b1] & 0x02) w |= 0x0200;  // R1
    if (r[b1] & 0x10) w |= 0x0020;  // share
    if (r[b1] & 0x20) w |= 0x0010;  // options
    if (r[b1] & 0x40) w |= 0x0040;  // L3
    if (r[b1] & 0x80) w |= 0x0080;  // R3
    p.buttons = w;
    *out = p;
    return true;
}

inline HANDLE g_pad = INVALID_HANDLE_VALUE;
inline OVERLAPPED g_ov{};
inline std::vector<uint8_t> g_buf;
inline bool g_reading = false;  // a read is under way
inline VhPad g_state{};
inline ULONGLONG g_at = 0, g_lookAt = 0;
inline void (*g_log)(const char*, ...) = nullptr;

inline void stop() {
    if (g_pad == INVALID_HANDLE_VALUE) return;
    if (g_reading) {  // the read writes into g_buf and g_ov: it has to be over before they go
        DWORD got = 0;
        CancelIoEx(g_pad, &g_ov);
        GetOverlappedResult(g_pad, &g_ov, &got, TRUE);
    }
    CloseHandle(g_pad);
    if (g_ov.hEvent) CloseHandle(g_ov.hEvent);
    g_pad = INVALID_HANDLE_VALUE, g_ov = {}, g_reading = false, g_state = {}, g_at = 0;
}

// The first DualShock 4 with reports longer than ViceHook reads
inline void find() {
    GUID hid;
    HidD_GetHidGuid(&hid);
    HDEVINFO set = SetupDiGetClassDevsW(&hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA d{sizeof(d)};
    for (DWORD i = 0; g_pad == INVALID_HANDLE_VALUE && SetupDiEnumDeviceInterfaces(set, nullptr, &hid, i, &d); i++) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &d, nullptr, 0, &need, nullptr);
        if (!need) continue;
        std::vector<uint8_t> mem(need);
        auto* det = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(mem.data());
        det->cbSize = sizeof(*det);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &d, det, need, nullptr, nullptr)) continue;
        HANDLE h = CreateFileW(det->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES a{sizeof(a)};
        PHIDP_PREPARSED_DATA pre = nullptr;
        HIDP_CAPS caps{};
        bool mine = HidD_GetAttributes(h, &a) && a.VendorID == 0x054C && (a.ProductID == 0x05C4 || a.ProductID == 0x09CC);
        if (mine && HidD_GetPreparsedData(h, &pre)) {
            mine = HidP_GetCaps(pre, &caps) == HIDP_STATUS_SUCCESS && caps.InputReportByteLength > kViceHookReads;
            HidD_FreePreparsedData(pre);
        } else {
            mine = false;
        }
        CloseHandle(h);
        if (!mine) continue;
        h = CreateFileW(det->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED,
                        nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        HidD_SetNumInputBuffers(h, 2);  // only the newest reports are of use
        g_pad = h;
        g_buf.assign(caps.InputReportByteLength, 0);
        g_ov = {};
        g_ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        g_reading = false;
        if (g_log) g_log("controller: a DualShock 4 on Bluetooth is read by the wheel itself (%u-byte reports)", caps.InputReportByteLength);
    }
    SetupDiDestroyDeviceInfoList(set);
}

// Called every tick. True with the pad's state while it sends reports.
inline bool read(VhPad* out) {
    const ULONGLONG now = GetTickCount64();
    if (g_pad == INVALID_HANDLE_VALUE) {
        if (now < g_lookAt) return false;
        g_lookAt = now + 3000;
        find();
        if (g_pad == INVALID_HANDLE_VALUE) return false;
    }
    for (int i = 0; i < 64; i++) {  // every report that has come since the last tick: the last one counts
        DWORD got = 0;
        if (!g_reading) {
            ResetEvent(g_ov.hEvent);
            if (ReadFile(g_pad, g_buf.data(), static_cast<DWORD>(g_buf.size()), nullptr, &g_ov)) {
                if (!GetOverlappedResult(g_pad, &g_ov, &got, FALSE)) got = 0;
            } else if (GetLastError() == ERROR_IO_PENDING) {
                g_reading = true;
                break;
            } else {  // turned off or out of reach
                if (g_log) g_log("controller: the DualShock 4 is gone");
                stop();
                g_lookAt = now + 3000;
                return false;
            }
        } else if (GetOverlappedResult(g_pad, &g_ov, &got, FALSE)) {
            g_reading = false;
        } else if (GetLastError() == ERROR_IO_INCOMPLETE) {
            break;
        } else {
            g_reading = false;
            if (g_log) g_log("controller: the DualShock 4 is gone");
            stop();
            g_lookAt = now + 3000;
            return false;
        }
        if (got && parse(g_buf.data(), got, &g_state)) g_at = now;
    }
    if (now - g_at > 500) return false;  // a pad that is on sends reports all the time
    *out = g_state;
    return true;
}

// The wheel's pad: ViceHook's, with what the pad read here adds
inline void merge(VhPad* pad) {
    VhPad mine;
    if (!read(&mine)) return;
    auto reach = [](SHORT x, SHORT y) { return static_cast<int>(x) * x + static_cast<int>(y) * y; };
    pad->buttons |= mine.buttons;
    if (mine.leftTrigger > pad->leftTrigger) pad->leftTrigger = mine.leftTrigger;
    if (mine.rightTrigger > pad->rightTrigger) pad->rightTrigger = mine.rightTrigger;
    if (reach(mine.thumbLX, mine.thumbLY) > reach(pad->thumbLX, pad->thumbLY)) pad->thumbLX = mine.thumbLX, pad->thumbLY = mine.thumbLY;
    if (reach(mine.thumbRX, mine.thumbRY) > reach(pad->thumbRX, pad->thumbRY)) pad->thumbRX = mine.thumbRX, pad->thumbRY = mine.thumbRY;
}

}  // namespace padreader
