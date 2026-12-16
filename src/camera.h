// Keeps the mouse from the camera while the wheel is open. vodka turns the camera by raw mouse input (WM_INPUT), which
// a mouse hook doesn't stop: it goes to a hidden window of class VodkaRawMouseInput (crates/larp-hle/src/mouselook.rs).
// That window's procedure is wrapped here, and its WM_INPUT dropped while held.
#pragma once
#include <windows.h>
#include <atomic>

inline std::atomic<bool> g_cameraHeld{false};
inline std::atomic<HWND> g_rawWindow{nullptr};
inline std::atomic<WNDPROC> g_rawProc{nullptr};

inline LRESULT CALLBACK rawMouseProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INPUT && g_cameraHeld.load()) return DefWindowProcW(w, msg, wp, lp);  // frees the input, no more
    return CallWindowProcW(g_rawProc.load(), w, msg, wp, lp);
}

// False: no such window in this process, so the camera can't be held.
inline bool holdCamera(bool on) {
    if (on && (!g_rawWindow.load() || !IsWindow(g_rawWindow.load()))) {
        g_rawWindow = nullptr;
        for (HWND w = nullptr; (w = FindWindowExW(HWND_MESSAGE, w, L"VodkaRawMouseInput", nullptr)) != nullptr;) {
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            if (pid != GetCurrentProcessId()) continue;
            // before the swap, as the window's thread may call rawMouseProc at once
            g_rawProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(w, GWLP_WNDPROC));
            if (g_rawProc.load() && SetWindowLongPtrW(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(rawMouseProc))) g_rawWindow = w;
            break;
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
    if (GetWindowLongPtrW(w, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(rawMouseProc))
        SetWindowLongPtrW(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_rawProc.load()));
    DWORD_PTR unused;  // answered once the window's thread is out of rawMouseProc
    SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_NORMAL, 500, &unused);
}
