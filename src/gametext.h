// Lines of text in the game's own font. The overlay only draws Segoe UI, so a line is rendered once with GDI+ (by
// default white with the game's black outline, at the size it is shown) to RadioWheel\text\*.png and drawn as an image.
// The font, RadioWheel\font.ttf, comes from tools/extract_font.py.
#pragma once
#include <windows.h>
#include <objidl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#pragma warning(push, 0)
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>
#pragma warning(pop)
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "gdi32.lib")

struct TextImage {
    int w = 0, h = 0;  // pixels
    std::string path;           // empty: can't be drawn with the font
};

inline std::wstring widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n : 1, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    w.resize(w.size() - 1);
    return w;
}

// Every character of the text is in the font.
inline bool fontHas(const std::wstring& font, const wchar_t* family, const std::wstring& t) {
    bool ok = false;
    if (!AddFontResourceExW(font.c_str(), FR_PRIVATE, nullptr)) return false;
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT f = CreateFontW(-32, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, family);
    HGDIOBJ old = SelectObject(dc, f);
    wchar_t face[LF_FACESIZE] = L"";
    GetTextFaceW(dc, LF_FACESIZE, face);
    std::wstring g(t.size(), L'\0');
    if (_wcsicmp(face, family) == 0 &&
        GetGlyphIndicesW(dc, t.c_str(), static_cast<int>(t.size()), reinterpret_cast<WORD*>(&g[0]),
                         GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR)
        ok = g.find(static_cast<wchar_t>(0xFFFF)) == std::wstring::npos;
    SelectObject(dc, old);
    DeleteObject(f);
    DeleteDC(dc);
    RemoveFontResourceExW(font.c_str(), FR_PRIVATE, nullptr);
    return ok;
}

// The size of a PNG already there. ViceHook keeps the files of images it has loaded open, also across a plugin
// reload, so one that exists is used as it is: it can't be written again.
inline bool pngSize(const std::string& path, int* w, int* h) {
    HANDLE f = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    unsigned char b[24] = {};
    DWORD got = 0;
    bool ok = ReadFile(f, b, sizeof b, &got, nullptr) && got == sizeof b && memcmp(b, "\x89PNG\r\n\x1a\n", 8) == 0;
    CloseHandle(f);
    *w = b[18] << 8 | b[19];
    *h = b[22] << 8 | b[23];
    return ok && *w > 0 && *h > 0;
}

// The line `em` pixels high, shrunk to `room` pixels wide if it is longer. `dir` holds font.ttf and gets text\.
inline TextImage renderText(const std::string& dir, const std::string& utf8, int em, int room, uint32_t rgb,
                            bool outline) {
    using namespace Gdiplus;
    TextImage r;
    const std::wstring t = widen(utf8), font = widen(dir + "font.ttf");
    const wchar_t* family = L"RadioWheel Font";
    if (t.empty() || em < 6) return r;
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : utf8) hash = (hash ^ c) * 1099511628211ull;
    char name[80];
    snprintf(name, sizeof name, "text\\%016llx_%d_%d_%06X%s.png", static_cast<unsigned long long>(hash), em, room, rgb,
             outline ? "" : "n");
    if (pngSize(dir + name, &r.w, &r.h)) {
        r.path = dir + name;
        return r;
    }
    if (!fontHas(font, family, t)) return r;

    ULONG_PTR token = 0;
    GdiplusStartupInput in;
    if (GdiplusStartup(&token, &in, nullptr) != Ok) return r;
    {
        PrivateFontCollection fonts;
        FontFamily ff;
        int found = 0;
        if (fonts.AddFontFile(font.c_str()) == Ok && fonts.GetFamilies(1, &ff, &found) == Ok && found == 1) {
            StringFormat fmt(StringFormat::GenericTypographic());
            fmt.SetFormatFlags(fmt.GetFormatFlags() | StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
            auto lay = [&](GraphicsPath& p, float size, RectF* box) {
                p.AddString(t.c_str(), static_cast<INT>(t.size()), &ff, FontStyleRegular, size, PointF(0, 0), &fmt);
                p.GetBounds(box);
            };
            float size = static_cast<float>(em);
            RectF box;
            {
                GraphicsPath probe;
                lay(probe, size, &box);
            }
            if (box.Width > room) size = (std::max)(size * room / box.Width, em * 0.5f);
            GraphicsPath path;
            lay(path, size, &box);
            const float line = size * 1.33f;
            const int pad = static_cast<int>(std::ceil(size * 0.06f)) + 1;
            r.w = static_cast<int>(std::ceil(box.Width)) + 2 * pad;
            r.h = static_cast<int>(std::ceil(line)) + 2 * pad;
            if (box.Width > 0 && r.w < 8192) {
                Bitmap bmp(r.w, r.h, PixelFormat32bppARGB);
                Graphics g(&bmp);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetPixelOffsetMode(PixelOffsetModeHalf);
                g.TranslateTransform(pad - box.X, static_cast<float>(pad));
                const BYTE edgeTone = (rgb >> 16 & 255) + (rgb >> 8 & 255) + (rgb & 255) < 200 ? 255 : 0;  // white around dark text
                Pen pen(Color(255, edgeTone, edgeTone, edgeTone), size * 0.11f);
                pen.SetLineJoin(LineJoinRound);
                if (outline) g.DrawPath(&pen, &path);
                SolidBrush fill(Color(255, static_cast<BYTE>(rgb >> 16), static_cast<BYTE>(rgb >> 8), static_cast<BYTE>(rgb)));
                g.FillPath(&fill, &path);
                g.Flush();
                static const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
                CreateDirectoryA((dir + "text").c_str(), nullptr);
                // written aside and then named, so a file by its name is always whole
                const std::string part = dir + name + ".part";
                if (bmp.Save(widen(part).c_str(), &png) == Ok &&
                    MoveFileExA(part.c_str(), (dir + name).c_str(), MOVEFILE_REPLACE_EXISTING))
                    r.path = dir + name;
            }
        }
    }
    GdiplusShutdown(token);
    return r;
}
