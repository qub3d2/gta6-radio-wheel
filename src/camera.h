// Keeps the mouse from the camera while the wheel is open. vodka turns the camera by raw mouse input (WM_INPUT), which
// a mouse hook doesn't stop: it goes to a hidden window of class VodkaRawMouseInput (crates/larp-hle/src/mouselook.rs).
// That window's procedure is wrapped here, and its WM_INPUT dropped while held. Under another layer the window the
// mouse's raw input is registered with is wrapped the same way (untested there: developed on vodka).
#pragma once
#include <windows.h>
#include <atomic>

inline std::atomic<bool> g_cameraHeld{false};
inline std::atomic<HWND> g_rawWindow{nullptr};
inline std::atomic<WNDPROC> g_rawProc{nullptr};
inline std::atomic<WNDPROC> g_rawWrap{nullptr};  // the procedure put in its place

inline LRESULT CALLBACK rawMouseProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INPUT && g_cameraHeld.load()) return DefWindowProcW(w, msg, wp, lp);  // frees the input, no more
    return CallWindowProcW(g_rawProc.load(), w, msg, wp, lp);
}

// Where this process gets its raw mouse input, for layers other than vodka (VIctory, darner and larp's forks read the
// mouse by WM_INPUT too, each in a window of its own): the target window the mouse is registered with, if it is one of
// this process's. Null: not registered, or registered to follow the focus.
inline HWND rawMouseTarget() {
    UINT n = 0;
    if (GetRegisteredRawInputDevices(nullptr, &n, sizeof(RAWINPUTDEVICE)) == static_cast<UINT>(-1) && GetLastError() != ERROR_INSUFFICIENT_BUFFER) return nullptr;
    if (!n || n > 64) return nullptr;
    RAWINPUTDEVICE d[64];
    const UINT got = GetRegisteredRawInputDevices(d, &n, sizeof(RAWINPUTDEVICE));
    if (got == static_cast<UINT>(-1)) return nullptr;
    for (UINT i = 0; i < got; ++i) {
        if (d[i].usUsagePage != 1 || d[i].usUsage != 2 || !d[i].hwndTarget) continue;  // generic desktop, mouse
        DWORD pid = 0;
        GetWindowThreadProcessId(d[i].hwndTarget, &pid);
        if (pid == GetCurrentProcessId()) return d[i].hwndTarget;
    }
    return nullptr;
}

// As rawMouseProc, for a window that may get the keyboard's raw input as well: only the mouse's is dropped.
inline LRESULT CALLBACK rawInputProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INPUT && g_cameraHeld.load()) {
        RAWINPUTHEADER h{};
        UINT size = sizeof h;
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_HEADER, &h, &size, sizeof h) != static_cast<UINT>(-1) && h.dwType == RIM_TYPEMOUSE)
            return DefWindowProcW(w, msg, wp, lp);
    }
    return CallWindowProcW(g_rawProc.load(), w, msg, wp, lp);
}

// False: no window of this process takes raw mouse input, so the camera can't be held.
inline bool holdCamera(bool on) {
    if (on && (!g_rawWindow.load() || !IsWindow(g_rawWindow.load()))) {
        g_rawWindow = nullptr;
        HWND found = nullptr;
        WNDPROC wrap = rawMouseProc;
        for (HWND w = nullptr; !found && (w = FindWindowExW(HWND_MESSAGE, w, L"VodkaRawMouseInput", nullptr)) != nullptr;) {
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            if (pid == GetCurrentProcessId()) found = w;
        }
        if (!found && (found = rawMouseTarget()) != nullptr) wrap = rawInputProc;
        if (found) {
            // before the swap, as the window's thread may call the new procedure at once
            g_rawProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(found, GWLP_WNDPROC));
            g_rawWrap = wrap;
            if (g_rawProc.load() && SetWindowLongPtrW(found, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(wrap))) g_rawWindow = found;
        }
    }
    g_cameraHeld = on;
    return g_rawWindow.load() != nullptr;
}

// Before the plugin is unloaded: gives the window its own procedure back.
inline void releaseCamera() {
    g_cameraHeld = false;
    HWND w = g_rawWindow.exchange(nullptr);
    if (!w || !IsWindow(w)) return;
    if (GetWindowLongPtrW(w, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(g_rawWrap.load()))
        SetWindowLongPtrW(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_rawProc.load()));
    DWORD_PTR unused;  // answered once the window's thread is out of rawMouseProc
    SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_NORMAL, 500, &unused);
}
