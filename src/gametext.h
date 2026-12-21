// Lines of text in the game's own font, or the one chosen with Font in the ini. The overlay only draws Segoe UI, so a
// line is rendered once with GDI+ (by default white with the game's black outline, at the size it is shown) to
// RadioWheel\text\*.png and drawn as an image. The game's font, RadioWheel\font.ttf, comes from tools/extract_font.py.
#pragma once
#include <windows.h>
#include <objidl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#pragma warning(push, 0)
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>
#pragma warning(pop)
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "gdi32.lib")

// What goes around the text, as bits: an outline, a drop shadow, a glow. In the colour TextFx::rgb.
enum { kFxOutline = 1, kFxShadow = 2, kFxGlow = 4 };
struct TextFx {
    int bits = kFxOutline;
    uint32_t rgb = 0;
    // The end of a rendered line's file name: lines with the plain black (or white) outline keep the names they had.
    std::string tag(uint32_t textRgb) const {
        const bool dark = (textRgb >> 16 & 255) + (textRgb >> 8 & 255) + (textRgb & 255) < 200;
        if (!bits) return "n";
        if (bits == kFxOutline && rgb == (dark ? 0xFFFFFFu : 0u)) return "";
        char b[24];
        snprintf(b, sizeof b, "e%d_%06X", bits, rgb);
        return b;
    }
    // Room around the line for the effect, in pixels.
    int pad(float size, float least) const {
        const float f = bits & kFxGlow ? 0.45f : bits & kFxShadow ? 0.22f : least;
        return static_cast<int>(std::ceil(size * (std::max)(f, least))) + 1;
    }
};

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

struct WheelFont {
    std::wstring file;  // empty: a font installed in Windows
    std::wstring family;
    int style = 0;    // Gdiplus::FontStyle, the first one it has
    std::string tag;  // in the names of the rendered lines; empty: the game's font
    float digit = 0.47f, colon = 0.25f;  // widths of "0" and ":", in ems
};

inline WheelFont gameFont(const std::string& dir) {
    WheelFont f;
    f.file = widen(dir + "font.ttf");
    f.family = L"RadioWheel Font";
    return f;
}

// name: a TrueType file in RadioWheel\fonts, with or without .ttf, or else a font installed in Windows. False: neither.
inline bool findFont(const std::string& dir, const std::string& name, WheelFont* out) {
    using namespace Gdiplus;
    WheelFont f;
    uint64_t hash = 14695981039346656037ull;
    auto mix = [&](uint64_t v) { hash = (hash ^ v) * 1099511628211ull; };
    for (unsigned char c : name) mix(static_cast<unsigned char>(tolower(c)));
    for (const char* end : {"", ".ttf"}) {
        WIN32_FILE_ATTRIBUTE_DATA d;
        const std::string path = dir + "fonts\\" + name + end;
        if (!f.file.empty() || !GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &d) ||
            d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        f.file = widen(path);
        mix(d.nFileSizeLow);  // another file by the same name is another font
        mix(d.ftLastWriteTime.dwLowDateTime);
    }
    ULONG_PTR token = 0;
    GdiplusStartupInput in;
    if (GdiplusStartup(&token, &in, nullptr) != Ok) return false;
    bool ok = false;
    {
        PrivateFontCollection fonts;
        FontFamily own[1];
        int found = 0;
        std::unique_ptr<FontFamily> installed;
        const FontFamily* ff = nullptr;
        if (f.file.empty()) {
            installed.reset(new FontFamily(widen(name).c_str()));
            if (installed->IsAvailable()) ff = installed.get();
        } else if (fonts.AddFontFile(f.file.c_str()) == Ok && fonts.GetFamilies(1, own, &found) == Ok && found == 1) {
            ff = own;
        }
        wchar_t family[LF_FACESIZE] = L"";
        if (ff && ff->GetFamilyName(family) == Ok)
            for (int style : {FontStyleRegular, FontStyleBold, FontStyleItalic, FontStyleBoldItalic})
                if (!ok && ff->IsStyleAvailable(style)) {
                    f.style = style;
                    f.family = family;
                    ok = true;
                }
        if (ok) {  // StringFormat's typographic layout: the advance widths alone
            Bitmap dot(1, 1, PixelFormat32bppARGB);
            Graphics g(&dot);
            Font font(ff, 100, f.style, UnitPixel);
            auto wide = [&](const wchar_t* t, float def) {
                RectF box;
                return g.MeasureString(t, -1, &font, PointF(0, 0), StringFormat::GenericTypographic(), &box) == Ok &&
                               box.Width > 0 ? box.Width / 100 : def;
            };
            f.digit = wide(L"0", f.digit);
            f.colon = wide(L":", f.colon);
        }
    }
    GdiplusShutdown(token);
    if (!ok) return false;
    char tag[20];
    snprintf(tag, sizeof tag, "_%08x", static_cast<unsigned>(hash ^ hash >> 32));
    f.tag = tag;
    *out = f;
    return true;
}

// The colour that stands out in a picture: the most common hue, by how strong and solid its pixels are. White when it
// has next to no colour. False: the file can't be read.
inline bool mainColor(const std::string& path, uint32_t* rgb) {
    using namespace Gdiplus;
    ULONG_PTR token = 0;
    GdiplusStartupInput in;
    if (GdiplusStartup(&token, &in, nullptr) != Ok) return false;
    bool ok = false;
    {
        Bitmap bmp(widen(path).c_str());
        const int w = static_cast<int>(bmp.GetWidth()), h = static_cast<int>(bmp.GetHeight());
        BitmapData d;
        Rect all(0, 0, w, h);
        if (bmp.GetLastStatus() == Ok && w > 0 && h > 0 &&
            bmp.LockBits(&all, ImageLockModeRead, PixelFormat32bppARGB, &d) == Ok) {
            ok = true;
            double hue[24] = {}, sum[24][3] = {}, solid = 0, strong = 0;
            for (int y = 0; y < h; ++y) {
                auto row = reinterpret_cast<const uint32_t*>(static_cast<const BYTE*>(d.Scan0) + static_cast<ptrdiff_t>(y) * d.Stride);
                for (int x = 0; x < w; ++x) {
                    const double a = (row[x] >> 24) / 255.0;
                    const double c[3] = {(row[x] >> 16 & 255) / 255.0, (row[x] >> 8 & 255) / 255.0, (row[x] & 255) / 255.0};
                    const double hi = (std::max)({c[0], c[1], c[2]}), diff = hi - (std::min)({c[0], c[1], c[2]});
                    solid += a;
                    if (a < 0.5 || diff < 0.15) continue;
                    double at = hi == c[0] ? (c[1] - c[2]) / diff : hi == c[1] ? 2 + (c[2] - c[0]) / diff : 4 + (c[0] - c[1]) / diff;
                    if (at < 0) at += 6;
                    const int bin = static_cast<int>(at * 4) % 24;
                    hue[bin] += a * diff;
                    strong += a * diff;
                    for (int k = 0; k < 3; ++k) sum[bin][k] += a * diff * c[k];
                }
            }
            bmp.UnlockBits(&d);
            *rgb = 0xFFFFFF;
            if (strong > solid * 0.02) {
                int best = 0;
                auto near3 = [&](int i) { return hue[(i + 23) % 24] + hue[i] + hue[(i + 1) % 24]; };
                for (int i = 1; i < 24; ++i)
                    if (near3(i) > near3(best)) best = i;
                double c[3] = {}, hi = 0;
                for (int k = 0; k < 3; ++k) {
                    for (int i : {(best + 23) % 24, best, (best + 1) % 24}) c[k] += sum[i][k];
                    hi = (std::max)(hi, c[k] /= near3(best));
                }
                const double up = hi < 0.75 ? 0.75 / hi : 1;  // a dark one is lifted, to be seen against the game
                *rgb = 0;
                for (double v : c) *rgb = *rgb << 8 | static_cast<uint32_t>((std::min)(v * up, 1.0) * 255 + 0.5);
            }
        }
    }
    GdiplusShutdown(token);
    return ok;
}

// Every character of the text is in the font.
inline bool fontHas(const WheelFont& font, const std::wstring& t) {
    bool ok = false;
    const wchar_t* family = font.family.c_str();
    if (!font.file.empty() && !AddFontResourceExW(font.file.c_str(), FR_PRIVATE, nullptr)) return false;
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
    if (!font.file.empty()) RemoveFontResourceExW(font.file.c_str(), FR_PRIVATE, nullptr);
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

// The drop shadow and the glow, put under what is drawn on `bmp` so far: made from its alpha. size: the text's em.
inline void textShade(Gdiplus::Bitmap& bmp, const TextFx& fx, float size) {
    using namespace Gdiplus;
    if (!(fx.bits & (kFxShadow | kFxGlow))) return;
    const int w = static_cast<int>(bmp.GetWidth()), h = static_cast<int>(bmp.GetHeight());
    Rect all(0, 0, w, h);
    BitmapData d;
    if (bmp.LockBits(&all, ImageLockModeRead | ImageLockModeWrite, PixelFormat32bppARGB, &d) != Ok) return;
    auto px = [&](int x, int y) { return static_cast<BYTE*>(d.Scan0) + y * d.Stride + x * 4; };  // B G R A
    std::vector<float> a(static_cast<size_t>(w) * h), t(a.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) a[static_cast<size_t>(y) * w + x] = px(x, y)[3] / 255.0f;
    // three box blurs, near enough a Gaussian
    auto blur = [&](std::vector<float>& v, int r) {
        if (r < 1) return;
        for (int pass = 0; pass < 3; ++pass) {
            for (int y = 0; y < h; ++y) {
                float sum = 0;
                for (int x = -r; x <= r; ++x) sum += x >= 0 && x < w ? v[static_cast<size_t>(y) * w + x] : 0;
                for (int x = 0; x < w; ++x) {
                    t[static_cast<size_t>(y) * w + x] = sum / (2 * r + 1);
                    if (x - r >= 0) sum -= v[static_cast<size_t>(y) * w + x - r];
                    if (x + r + 1 < w) sum += v[static_cast<size_t>(y) * w + x + r + 1];
                }
            }
            for (int x = 0; x < w; ++x) {
                float sum = 0;
                for (int y = -r; y <= r; ++y) sum += y >= 0 && y < h ? t[static_cast<size_t>(y) * w + x] : 0;
                for (int y = 0; y < h; ++y) {
                    v[static_cast<size_t>(y) * w + x] = sum / (2 * r + 1);
                    if (y - r >= 0) sum -= t[static_cast<size_t>(y - r) * w + x];
                    if (y + r + 1 < h) sum += t[static_cast<size_t>(y + r + 1) * w + x];
                }
            }
        }
    };
    std::vector<float> e(a.size(), 0.0f);
    if (fx.bits & kFxGlow) {
        std::vector<float> glow = a;
        blur(glow, (std::max)(static_cast<int>(size * 0.07f + 0.5f), 1));
        for (size_t i = 0; i < e.size(); ++i) e[i] = (std::min)(glow[i] * 2.4f, 1.0f);
    }
    if (fx.bits & kFxShadow) {
        std::vector<float> shadow = a;
        blur(shadow, static_cast<int>(size * 0.02f + 0.5f));
        const int off = (std::max)(static_cast<int>(size * 0.075f + 0.5f), 1);
        for (int y = off; y < h; ++y)
            for (int x = off; x < w; ++x) {
                const size_t i = static_cast<size_t>(y) * w + x;
                e[i] = (std::max)(e[i], (std::min)(shadow[i - static_cast<size_t>(off) * w - off] * 0.9f, 1.0f));
            }
    }
    const float er = static_cast<float>(fx.rgb >> 16 & 255), eg = static_cast<float>(fx.rgb >> 8 & 255), eb = static_cast<float>(fx.rgb & 255);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * w + x;
            const float under = e[i] * (1 - a[i]), out = a[i] + under;
            if (under <= 0 || out <= 0) continue;
            BYTE* p = px(x, y);
            p[0] = static_cast<BYTE>((p[0] * a[i] + eb * under) / out + 0.5f);
            p[1] = static_cast<BYTE>((p[1] * a[i] + eg * under) / out + 0.5f);
            p[2] = static_cast<BYTE>((p[2] * a[i] + er * under) / out + 0.5f);
            p[3] = static_cast<BYTE>(out * 255 + 0.5f);
        }
    bmp.UnlockBits(&d);
}

// The line `em` pixels high, shrunk to `room` pixels wide if it is longer. `dir` gets text\.
inline TextImage renderText(const std::string& dir, const WheelFont& font, const std::string& utf8, int em, int room, uint32_t rgb,
                            const TextFx& fx) {
    const bool outline = (fx.bits & kFxOutline) != 0;
    using namespace Gdiplus;
    TextImage r;
    const std::wstring t = widen(utf8);
    if (t.empty() || em < 6) return r;
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : utf8) hash = (hash ^ c) * 1099511628211ull;
    char name[160];
    snprintf(name, sizeof name, "text\\%016llx_%d_%d_%06X%s%s.png", static_cast<unsigned long long>(hash), em, room, rgb,
             fx.tag(rgb).c_str(), font.tag.c_str());
    if (pngSize(dir + name, &r.w, &r.h)) {
        r.path = dir + name;
        return r;
    }
    if (!fontHas(font, t)) return r;

    ULONG_PTR token = 0;
    GdiplusStartupInput in;
    if (GdiplusStartup(&token, &in, nullptr) != Ok) return r;
    {
        PrivateFontCollection fonts;
        FontFamily own[1];
        int found = 0;
        std::unique_ptr<FontFamily> installed;
        const FontFamily* ff = nullptr;
        if (font.file.empty()) {
            installed.reset(new FontFamily(font.family.c_str()));
            if (installed->IsAvailable()) ff = installed.get();
        } else if (fonts.AddFontFile(font.file.c_str()) == Ok && fonts.GetFamilies(1, own, &found) == Ok && found == 1) {
            ff = own;
        }
        if (ff) {
            StringFormat fmt(StringFormat::GenericTypographic());
            fmt.SetFormatFlags(fmt.GetFormatFlags() | StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
            auto lay = [&](GraphicsPath& p, const std::wstring& t, float size, RectF* box) {
                p.AddString(t.c_str(), static_cast<INT>(t.size()), ff, font.style, size, PointF(0, 0), &fmt);
                p.GetBounds(box);
            };
            float size = static_cast<float>(em);
            RectF box;
            {
                GraphicsPath probe;
                lay(probe, t, size, &box);
            }
            if (box.Width > room) size = (std::max)(size * room / box.Width, em * 0.5f);
            GraphicsPath path;
            lay(path, t, size, &box);
            const float line = size * 1.33f;
            float down = 0;  // the game's font has its capitals in the middle of the line; others are moved there
            if (!font.tag.empty()) {
                GraphicsPath capital;
                RectF cap;
                lay(capital, L"H", size, &cap);
                down = line / 2 - (cap.Y + cap.Height / 2);
            }
            const int pad = fx.pad(size, 0.06f);
            r.w = static_cast<int>(std::ceil(box.Width)) + 2 * pad;
            r.h = static_cast<int>(std::ceil(line)) + 2 * pad;
            if (box.Width > 0 && r.w < 8192) {
                Bitmap bmp(r.w, r.h, PixelFormat32bppARGB);
                Graphics g(&bmp);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetPixelOffsetMode(PixelOffsetModeHalf);
                g.TranslateTransform(pad - box.X, pad + down);
                Pen pen(Color(255, static_cast<BYTE>(fx.rgb >> 16), static_cast<BYTE>(fx.rgb >> 8), static_cast<BYTE>(fx.rgb)), size * 0.11f);
                pen.SetLineJoin(LineJoinRound);
                if (outline) g.DrawPath(&pen, &path);
                SolidBrush fill(Color(255, static_cast<BYTE>(rgb >> 16), static_cast<BYTE>(rgb >> 8), static_cast<BYTE>(rgb)));
                g.FillPath(&fill, &path);
                g.Flush();
                textShade(bmp, fx, size);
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
