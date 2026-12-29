// Which controller is in the player's hands, for the buttons drawn in the controls (PadStyle=auto): the one that sent the
// last press, so that with several connected, or one swapped for another, the buttons change with it.
// A PlayStation pad's presses are seen by the direct readers (padreader.h). A press they don't see is another pad's, and
// those get Xbox buttons: Xbox, 8BitDo, Steam and the like.
#pragma once
#include <windows.h>

#include <cstring>
#include <vector>

namespace padkind {

enum Kind { kUnknown, kXbox, kPlayStation };

struct Devices {
    bool sony = false;    // a PlayStation controller
    bool xinput = false;  // a controller Windows knows as an Xbox one
};
inline Devices devices() {
    Devices d;
    UINT n = 0;
    if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) != 0 || !n) return d;
    std::vector<RAWINPUTDEVICELIST> list(n);
    const UINT got = GetRawInputDeviceList(list.data(), &n, sizeof(RAWINPUTDEVICELIST));
    if (got == static_cast<UINT>(-1)) return d;
    for (UINT i = 0; i < got; ++i) {
        if (list[i].dwType != RIM_TYPEHID) continue;
        RID_DEVICE_INFO info{sizeof info};
        UINT size = sizeof info;
        if (GetRawInputDeviceInfoA(list[i].hDevice, RIDI_DEVICEINFO, &info, &size) == static_cast<UINT>(-1)) continue;
        if (info.hid.usUsagePage != 1 || (info.hid.usUsage != 4 && info.hid.usUsage != 5)) continue;  // joystick, gamepad
        char name[512] = {};
        size = sizeof name - 1;
        if (GetRawInputDeviceInfoA(list[i].hDevice, RIDI_DEVICENAME, name, &size) == static_cast<UINT>(-1)) continue;
        _strupr_s(name);
        d.xinput |= strstr(name, "IG_") != nullptr;  // how Windows marks them
        d.sony |= info.hid.dwVendorId == 0x054C;
    }
    return d;
}

// Before the first press: a PlayStation pad if there is one
inline Kind guess() { return devices().sony ? kPlayStation : kXbox; }

struct Tracker {
    Kind kind = kUnknown;
    // Each tick. `sony`: the buttons the direct readers see; `all`: the controller's buttons, whichever way they came;
    // `sonyLive`: a direct reader has a pad that sends reports.
    template <class Look>
    void tick(WORD sony, WORD all, bool sonyLive, ULONGLONG now, Look look) {
        if (sony) {
            kind = kPlayStation;
            sonyAt_ = now;
            since_ = 0;
            return;
        }
        if (!all || (sonyAt_ && now - sonyAt_ < 300)) {  // the game lets go a moment after the direct readers
            since_ = 0;
            settled_ = false;
            return;
        }
        if (!since_) since_ = now, settled_ = false;
        if (settled_ || now - since_ < 80) return;  // the direct readers may be a moment behind the game
        settled_ = true;
        kind = kXbox;
        if (sonyLive) return;
        const Devices d = look();  // a PlayStation pad the readers can't open, or don't know
        if (d.sony && !d.xinput) kind = kPlayStation;
    }

private:
    ULONGLONG sonyAt_ = 0, since_ = 0;
    bool settled_ = false;
};

}  // namespace padkind
