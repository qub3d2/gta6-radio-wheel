// PlayStation pads, read by the wheel itself: DualShock 4 and DualSense, on USB and on Bluetooth. What getPadState gives
// for them depends on the loader: ViceHook 0.15 can't read a DualShock 4 on Bluetooth (its reports are longer than the
// 128 bytes it asks for), and the ViceHook that comes with VISE knows XInput pads only. Read from the script's tick with
// reads that never wait, so there is no thread to stop on unload.
#pragma once
#include <windows.h>

#include <hidsdi.h>
#include <setupapi.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <main.h>

namespace padreader {

struct Pad {
    HANDLE file = INVALID_HANDLE_VALUE;
    OVERLAPPED ov{};
    std::vector<uint8_t> buf;
    std::wstring path;
    bool reading = false;  // a read is under way
    bool sense = false;    // a DualSense
    bool usb = false;
    VhPad state{};
    ULONGLONG at = 0;
};

// A report as a pad state; false for a report that holds none. Layouts as in ViceHook's hidpad.h.
inline bool parse(const uint8_t* r, size_t n, bool sense, bool usb, VhPad* out) {
    size_t sticks, l2, r2, b0, b1;
    if (sense && usb && n >= 11 && r[0] == 0x01) sticks = 1, l2 = 5, r2 = 6, b0 = 8, b1 = 9;
    else if (sense && n >= 12 && r[0] == 0x31) sticks = 2, l2 = 6, r2 = 7, b0 = 9, b1 = 10;  // Bluetooth, full
    else if (!sense && n >= 12 && r[0] == 0x11) sticks = 3, l2 = 10, r2 = 11, b0 = 7, b1 = 8;  // Bluetooth, full
    else if (n >= 10 && r[0] == 0x01) sticks = 1, l2 = 8, r2 = 9, b0 = 5, b1 = 6;  // Bluetooth, short, and a DualShock 4 on USB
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

const int kPads = 4;
inline Pad g_pads[kPads];
inline ULONGLONG g_lookAt = 0;  // when to look for pads again
inline void (*g_log)(const char*, ...) = nullptr;

inline void close(Pad& p) {
    if (p.file == INVALID_HANDLE_VALUE) return;
    if (p.reading) {  // the read writes into buf and ov: it has to be over before they go
        DWORD got = 0;
        CancelIoEx(p.file, &p.ov);
        GetOverlappedResult(p.file, &p.ov, &got, TRUE);
    }
    CloseHandle(p.file);
    if (p.ov.hEvent) CloseHandle(p.ov.hEvent);
    p = Pad{};
}
inline void stop() {
    for (Pad& p : g_pads) close(p);
}

// Opens the PlayStation pads that aren't open yet
inline void find() {
    GUID hid;
    HidD_GetHidGuid(&hid);
    HDEVINFO set = SetupDiGetClassDevsW(&hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA d{sizeof(d)};
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &hid, i, &d); i++) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &d, nullptr, 0, &need, nullptr);
        if (!need) continue;
        std::vector<uint8_t> mem(need);
        auto* det = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(mem.data());
        det->cbSize = sizeof(*det);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &d, det, need, nullptr, nullptr)) continue;
        std::wstring path = det->DevicePath;
        for (wchar_t& c : path) c = static_cast<wchar_t>(towlower(c));
        if (path.find(L"054c") == std::wstring::npos) continue;  // Sony's; opening every device would take a moment
        Pad* free = nullptr;
        bool open = false;
        for (Pad& p : g_pads) {
            if (p.file == INVALID_HANDLE_VALUE) free = free ? free : &p;
            else open |= p.path == path;
        }
        if (open || !free) continue;
        HANDLE h = CreateFileW(det->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES a{sizeof(a)};
        PHIDP_PREPARSED_DATA pre = nullptr;
        HIDP_CAPS caps{};
        bool mine = HidD_GetAttributes(h, &a) && a.VendorID == 0x054C;
        const bool sense = mine && (a.ProductID == 0x0CE6 || a.ProductID == 0x0DF2);  // and the Edge
        mine = mine && (sense || a.ProductID == 0x05C4 || a.ProductID == 0x09CC);
        if (mine && HidD_GetPreparsedData(h, &pre)) {
            mine = HidP_GetCaps(pre, &caps) == HIDP_STATUS_SUCCESS && caps.InputReportByteLength >= 10;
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
        free->file = h;
        free->path = path;
        free->sense = sense;
        free->usb = caps.InputReportByteLength == 64;
        free->buf.assign(caps.InputReportByteLength, 0);
        free->ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (g_log) g_log("controller: a %s on %s is read by the wheel itself (%u-byte reports)", sense ? "DualSense" : "DualShock 4",
                         free->usb ? "USB" : "Bluetooth", caps.InputReportByteLength);
    }
    SetupDiDestroyDeviceInfoList(set);
}

// Called every tick. True with the pad's state while it sends reports.
inline bool read(Pad& p, VhPad* out) {
    if (p.file == INVALID_HANDLE_VALUE) return false;
    const ULONGLONG now = GetTickCount64();
    const auto gone = [&] {  // turned off, unplugged or out of reach
        if (g_log) g_log("controller: the %s is gone", p.sense ? "DualSense" : "DualShock 4");
        p.reading = false;
        close(p);
        g_lookAt = now + 3000;
        return false;
    };
    for (int i = 0; i < 64; i++) {  // every report that has come since the last tick: the last one counts
        DWORD got = 0;
        if (!p.reading) {
            ResetEvent(p.ov.hEvent);
            if (ReadFile(p.file, p.buf.data(), static_cast<DWORD>(p.buf.size()), nullptr, &p.ov)) {
                if (!GetOverlappedResult(p.file, &p.ov, &got, FALSE)) got = 0;
            } else if (GetLastError() == ERROR_IO_PENDING) {
                p.reading = true;
                break;
            } else {
                return gone();
            }
        } else if (GetOverlappedResult(p.file, &p.ov, &got, FALSE)) {
            p.reading = false;
        } else if (GetLastError() == ERROR_IO_INCOMPLETE) {
            break;
        } else {
            return gone();
        }
        if (got && parse(p.buf.data(), got, p.sense, p.usb, &p.state)) p.at = now;
    }
    if (now - p.at > 500) return false;  // a pad that is on sends reports all the time
    *out = p.state;
    return true;
}

// Every few seconds, and soon after a device was plugged in or removed
inline void look() {
    if (g_lookAt == ~0ull) return;
    static UINT devices = 0;
    UINT n = 0;
    GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST));
    const ULONGLONG now = GetTickCount64();
    if (n != devices) g_lookAt = (std::min)(g_lookAt, now + (devices ? 500 : 0));
    devices = n;
    if (now < g_lookAt) return;
    find();
    bool any = false;
    for (const Pad& p : g_pads) any |= p.file != INVALID_HANDLE_VALUE;
    g_lookAt = now + (any ? 15000 : 3000);
}

// One of them sends reports
inline bool live() {
    for (const Pad& p : g_pads)
        if (p.file != INVALID_HANDLE_VALUE && p.at && GetTickCount64() - p.at <= 500) return true;
    return false;
}

// The wheel's pad: ViceHook's, with what the pads read here add. Returns the buttons these have down.
inline WORD merge(VhPad* pad) {
    WORD down = 0;
    look();
    for (Pad& p : g_pads) {
        VhPad mine;
        if (!read(p, &mine)) continue;
        auto reach = [](SHORT x, SHORT y) { return static_cast<int>(x) * x + static_cast<int>(y) * y; };
        pad->buttons |= mine.buttons;
        down |= mine.buttons;
        if (mine.leftTrigger > pad->leftTrigger) pad->leftTrigger = mine.leftTrigger;
        if (mine.rightTrigger > pad->rightTrigger) pad->rightTrigger = mine.rightTrigger;
        if (reach(mine.thumbLX, mine.thumbLY) > reach(pad->thumbLX, pad->thumbLY)) pad->thumbLX = mine.thumbLX, pad->thumbLY = mine.thumbLY;
        if (reach(mine.thumbRX, mine.thumbRY) > reach(pad->thumbRX, pad->thumbRY)) pad->thumbRX = mine.thumbRX, pad->thumbRY = mine.thumbRY;
    }
    return down;
}

}  // namespace padreader
