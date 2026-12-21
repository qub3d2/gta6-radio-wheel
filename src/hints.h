// Hint lines with the keys and buttons drawn as icons. A line is text with marks in it:
//   {k:Z}      a keyboard key, as a key cap
//   {m:L}      the mouse: L, R or M for a button, U or D for the wheel turned up or down
//   {p:Y}      a controller button by its name: A B X Y as the round buttons, LB RB LT RT (L1 ...) as shoulder
//              buttons, LS RS (L3 R3) as sticks, Left Right Up Down as the d-pad; any other name as a key cap
// and is rendered once with GDI+, like the plain lines (gametext.h), to RadioWheel\text\hint_*.png.
#pragma once
#include "gametext.h"
#include <vector>

// The line with names in place of the icons, for where it can't be rendered.
inline std::string plainHint(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const size_t end = s[i] == '{' && i + 3 < s.size() && s[i + 2] == ':' ? s.find('}', i) : std::string::npos;
        if (end == std::string::npos) {
            out += s[i++];
            continue;
        }
        const std::string v = s.substr(i + 3, end - i - 3);
        if (s[i + 1] == 'm')
            out += v == "L" ? "LMB" : v == "R" ? "RMB" : v == "M" ? "Middle Click" : v == "U" ? "Scroll Up" : "Scroll Down";
        else
            out += v;
        i = end + 1;
    }
    return out;
}

namespace hint {

// The face buttons in the text's colour instead of their own (ColorPrompts=no)
inline bool g_mono = false;

struct Part {
    char kind = 0;  // 0 text, else k, m or p
    std::wstring text;
    int before = 0, after = 0;  // spaces around a text
    float w = 0;
};

inline std::vector<Part> parse(const std::string& s) {
    std::vector<Part> parts;
    std::string run;
    auto flush = [&] {
        if (run.empty()) return;
        Part p;
        size_t a = 0, b = run.size();
        while (a < b && run[a] == ' ') ++a;
        while (b > a && run[b - 1] == ' ') --b;
        p.before = static_cast<int>(a);
        p.after = static_cast<int>(run.size() - b);
        p.text = widen(run.substr(a, b - a));
        parts.push_back(p);
        run.clear();
    };
    for (size_t i = 0; i < s.size();) {
        const size_t end = s[i] == '{' && i + 3 < s.size() && s[i + 2] == ':' ? s.find('}', i) : std::string::npos;
        if (end == std::string::npos) {
            run += s[i++];
            continue;
        }
        flush();
        Part p;
        p.kind = s[i + 1];
        p.text = widen(s.substr(i + 3, end - i - 3));
        parts.push_back(p);
        i = end + 1;
    }
    flush();
    return parts;
}

inline std::wstring upperW(std::wstring s) {
    for (wchar_t& c : s) c = static_cast<wchar_t>(towupper(c));
    return s;
}

// What a controller button is drawn as: f a round face button, s a stick, d the d-pad, b a shoulder button, k a cap.
inline char padShape(const std::wstring& name, std::wstring* label) {
    const std::wstring n = upperW(name);
    *label = name;
    if (n == L"A" || n == L"B" || n == L"X" || n == L"Y") return 'f';
    if (n == L"CROSS" || n == L"CIRCLE" || n == L"SQUARE" || n == L"TRIANGLE") return 'g';  // a PlayStation face button
    if (n == L"LS" || n == L"RS" || n == L"L3" || n == L"R3") {
        *label = n.substr(0, 1);
        return 's';
    }
    for (const wchar_t* d : {L"LEFT", L"RIGHT", L"UP", L"DOWN"}) {
        const std::wstring e = d;
        if (n == e || (n.size() > e.size() && n.compare(n.size() - e.size(), e.size(), e) == 0 && n.find(L"PAD") != std::wstring::npos)) {
            *label = e;
            return 'd';
        }
    }
    if (n == L"LB" || n == L"RB" || n == L"LT" || n == L"RT" || n == L"L1" || n == L"R1" || n == L"L2" || n == L"R2") return 'b';
    return 'k';
}

// A cap's letters are two thirds of the text's size; a lone , . - = and the like is drawn at full size to be read.
inline float capScale(const std::wstring& label) { return label.size() == 1 && iswpunct(label[0]) ? 1.2f : 0.66f; }

inline void roundRect(Gdiplus::GraphicsPath& p, float x, float y, float w, float h, float r) {
    r = (std::min)(r, (std::min)(w, h) / 2);
    const float d = r * 2;
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
}

}  // namespace hint

// The line `em` pixels high, shrunk to `room` pixels wide if it is longer. `dir` gets text\.
inline TextImage renderHint(const std::string& dir, const WheelFont& font, const std::string& utf8, int em, int room, uint32_t rgb,
                            const TextFx& fx) {
    const bool outline = (fx.bits & kFxOutline) != 0;
    using namespace Gdiplus;
    TextImage r;
    std::vector<hint::Part> parts = hint::parse(utf8);
    if (parts.empty() || em < 6) return r;
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : utf8) hash = (hash ^ c) * 1099511628211ull;
    char name[160];
    snprintf(name, sizeof name, "text\\hint2_%016llx_%d_%d_%06X%s%s%s.png", static_cast<unsigned long long>(hash), em, room, rgb,
             fx.tag(rgb).c_str(), font.tag.c_str(), hint::g_mono ? "_mono" : "");
    if (pngSize(dir + name, &r.w, &r.h)) {
        r.path = dir + name;
        return r;
    }
    for (const hint::Part& p : parts)
        if (!p.text.empty() && !fontHas(font, p.text)) return r;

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
            // widths at this text size; returns the whole line's
            auto measure = [&](float size) {
                const float H = size * 1.12f;
                float total = 0;
                for (size_t i = 0; i < parts.size(); ++i) {
                    hint::Part& p = parts[i];
                    RectF box;
                    if (!p.kind) {
                        GraphicsPath probe;
                        lay(probe, p.text, size, &box);
                        p.w = box.Width;
                        total += (p.before + p.after) * size * 0.27f;
                    } else {
                        std::wstring label;
                        const char shape = p.kind == 'p' ? hint::padShape(p.text, &label) : p.kind;
                        if (shape == 'm') {
                            p.w = H * 0.72f;
                        } else if (shape == 'f' || shape == 'g' || shape == 's' || shape == 'd') {
                            p.w = H;
                        } else {
                            GraphicsPath probe;
                            lay(probe, p.kind == 'k' ? p.text : label, size * hint::capScale(p.kind == 'k' ? p.text : label), &box);
                            p.w = (std::max)(H, box.Width + size * 0.6f);
                        }
                    }
                    total += p.w;
                    if (i + 1 < parts.size() && (p.kind || parts[i + 1].kind)) total += size * 0.2f;  // beside an icon
                }
                return total;
            };
            float size = static_cast<float>(em);
            float total = measure(size);
            if (total > room) {
                size = (std::max)(size * room / total, em * 0.5f);
                total = measure(size);
            }
            const float line = size * 1.33f, H = size * 1.12f;
            float down = 0;  // the game's font has its capitals in the middle of the line; others are moved there
            if (!font.tag.empty()) {
                GraphicsPath capital;
                RectF cap;
                lay(capital, L"H", size, &cap);
                down = line / 2 - (cap.Y + cap.Height / 2);
            }
            const int pad = fx.pad(size, 0.1f);
            r.w = static_cast<int>(std::ceil(total)) + 2 * pad;
            r.h = static_cast<int>(std::ceil(line)) + 2 * pad;
            if (total > 0 && r.w < 8192) {
                Bitmap bmp(r.w, r.h, PixelFormat32bppARGB);
                Graphics g(&bmp);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetPixelOffsetMode(PixelOffsetModeHalf);
                const bool darkText = (rgb >> 16 & 255) + (rgb >> 8 & 255) + (rgb & 255) < 200;
                const BYTE edgeTone = darkText ? 255 : 0;  // white around dark text
                const Color fg(255, static_cast<BYTE>(rgb >> 16), static_cast<BYTE>(rgb >> 8), static_cast<BYTE>(rgb));
                const Color edge(255, edgeTone, edgeTone, edgeTone);
                Pen pen(Color(255, static_cast<BYTE>(fx.rgb >> 16), static_cast<BYTE>(fx.rgb >> 8), static_cast<BYTE>(fx.rgb)), size * 0.11f);
                pen.SetLineJoin(LineJoinRound);
                SolidBrush fill(fg), back(edge);
                const float top = pad + (line - H) / 2, mid = pad + line / 2;
                // a label of its own size, centred on (cx, mid)
                auto label = [&](const std::wstring& t, float cx, float s, const Brush& b) {
                    GraphicsPath probe;
                    RectF box;
                    lay(probe, t, s, &box);
                    Matrix m;
                    m.Translate(cx - (box.X + box.Width / 2), mid - (box.Y + box.Height / 2));
                    probe.Transform(&m);
                    g.FillPath(&b, &probe);
                };
                auto shape = [&](GraphicsPath& p, const Brush& b) {
                    if (outline) g.DrawPath(&pen, &p);
                    g.FillPath(&b, &p);
                };
                float x = static_cast<float>(pad);
                for (size_t i = 0; i < parts.size(); ++i) {
                    const hint::Part& p = parts[i];
                    if (!p.kind) {
                        x += p.before * size * 0.27f;
                        GraphicsPath path;
                        RectF box;
                        lay(path, p.text, size, &box);
                        Matrix m;
                        m.Translate(x - box.X, pad + down);
                        path.Transform(&m);
                        if (outline) g.DrawPath(&pen, &path);
                        g.FillPath(&fill, &path);
                        x += p.w + p.after * size * 0.27f;
                    } else {
                        std::wstring text = p.text;
                        const char kind = p.kind == 'p' ? hint::padShape(p.text, &text) : p.kind;
                        const float cx = x + p.w / 2;
                        if (kind == 'm') {
                            // a mouse: its body, the part meant lit
                            GraphicsPath body;
                            hint::roundRect(body, x, top, p.w, H, p.w * 0.46f);
                            if (outline) g.DrawPath(&pen, &body);
                            g.FillPath(&back, &body);
                            const float split = top + H * 0.44f;
                            const wchar_t which = text.empty() ? L'L' : text[0];
                            const GraphicsState saved = g.Save();
                            g.SetClip(&body);
                            if (which == L'L') g.FillRectangle(&fill, x, top, p.w / 2, split - top);
                            if (which == L'R') g.FillRectangle(&fill, cx, top, p.w / 2, split - top);
                            g.Restore(saved);
                            Pen thin(fg, (std::max)(size * 0.07f, 1.0f));
                            g.DrawPath(&thin, &body);
                            g.DrawLine(&thin, x, split, x + p.w, split);
                            if (which == L'L' || which == L'R') {
                                g.DrawLine(&thin, cx, top, cx, split);
                            } else {
                                GraphicsPath wheel;
                                hint::roundRect(wheel, cx - p.w * 0.13f, top + H * 0.1f, p.w * 0.26f, H * 0.26f, p.w * 0.13f);
                                g.FillPath(&fill, &wheel);
                                if (which != L'M') {  // an arrow under it, the way the wheel turns
                                    const float a = p.w * 0.2f, cy = top + H * 0.7f, dir2 = which == L'U' ? -1.0f : 1.0f;
                                    const PointF tri[3] = {PointF(cx - a, cy - dir2 * a * 0.6f), PointF(cx + a, cy - dir2 * a * 0.6f),
                                                           PointF(cx, cy + dir2 * a * 0.8f)};
                                    g.FillPolygon(&fill, tri, 3);
                                }
                            }
                        } else if (kind == 'f') {
                            // a round face button: dark, its letter in the button's colour
                            GraphicsPath c;
                            c.AddEllipse(x, top, H, H);
                            if (outline) g.DrawPath(&pen, &c);
                            SolidBrush dark(hint::g_mono ? edge : Color(255, 28, 28, 30));
                            g.FillPath(&dark, &c);
                            Pen ring(fg, (std::max)(size * 0.06f, 1.0f));
                            g.DrawPath(&ring, &c);
                            const wchar_t l = static_cast<wchar_t>(towupper(text[0]));
                            SolidBrush tone(hint::g_mono ? fg : l == L'A' ? Color(255, 107, 201, 60) : l == L'B' ? Color(255, 240, 80, 62) :
                                            l == L'X' ? Color(255, 62, 150, 245) : Color(255, 246, 200, 30));
                            label(std::wstring(1, l), cx, size * 0.74f, tone);
                        } else if (kind == 'g') {
                            // a PlayStation face button: dark, its shape in the button's colour
                            GraphicsPath c;
                            c.AddEllipse(x, top, H, H);
                            if (outline) g.DrawPath(&pen, &c);
                            SolidBrush dark(hint::g_mono ? edge : Color(255, 28, 28, 30));
                            g.FillPath(&dark, &c);
                            Pen ring(fg, (std::max)(size * 0.06f, 1.0f));
                            g.DrawPath(&ring, &c);
                            const wchar_t l = static_cast<wchar_t>(towupper(text[1]));  // cRoss cIrcle sQuare tRiangle
                            const float cy = top + H / 2, a = H * 0.22f;
                            Pen ink(hint::g_mono ? fg : l == L'R' && towupper(text[0]) == L'C' ? Color(255, 124, 178, 232) : l == L'I' ? Color(255, 255, 102, 102) :
                                    l == L'Q' ? Color(255, 255, 130, 240) : Color(255, 64, 226, 160), (std::max)(size * 0.1f, 1.5f));
                            ink.SetLineJoin(LineJoinRound);
                            ink.SetStartCap(LineCapRound);
                            ink.SetEndCap(LineCapRound);
                            if (l == L'I') {
                                g.DrawEllipse(&ink, cx - a, cy - a, a * 2, a * 2);
                            } else if (l == L'Q') {
                                g.DrawRectangle(&ink, cx - a * 0.9f, cy - a * 0.9f, a * 1.8f, a * 1.8f);
                            } else if (towupper(text[0]) == L'C') {
                                g.DrawLine(&ink, cx - a * 0.85f, cy - a * 0.85f, cx + a * 0.85f, cy + a * 0.85f);
                                g.DrawLine(&ink, cx - a * 0.85f, cy + a * 0.85f, cx + a * 0.85f, cy - a * 0.85f);
                            } else {
                                const PointF tri[3] = {PointF(cx, cy - a * 1.1f), PointF(cx + a * 1.1f, cy + a * 0.8f), PointF(cx - a * 1.1f, cy + a * 0.8f)};
                                g.DrawPolygon(&ink, tri, 3);
                            }
                        } else if (kind == 's') {
                            // a stick: a ring, the stick's letter on its cap
                            GraphicsPath outer, cap;
                            outer.AddEllipse(x, top, H, H);
                            if (outline) g.DrawPath(&pen, &outer);
                            g.FillPath(&back, &outer);
                            Pen ring(fg, (std::max)(size * 0.08f, 1.0f));
                            g.DrawPath(&ring, &outer);
                            cap.AddEllipse(x + H * 0.17f, top + H * 0.17f, H * 0.66f, H * 0.66f);
                            g.FillPath(&fill, &cap);
                            label(text, cx, size * 0.56f, back);
                        } else if (kind == 'd') {
                            // the d-pad: a cross, the arm meant lit
                            const float arm = H * 0.36f;
                            GraphicsPath cross;
                            cross.AddRectangle(RectF(cx - arm / 2, top, arm, H));
                            cross.AddRectangle(RectF(x, mid - arm / 2, H, arm));
                            cross.SetFillMode(FillModeWinding);
                            if (outline) g.DrawPath(&pen, &cross);
                            SolidBrush dim(Color(255, static_cast<BYTE>((fg.GetR() + edgeTone * 2) / 3), static_cast<BYTE>((fg.GetG() + edgeTone * 2) / 3),
                                                 static_cast<BYTE>((fg.GetB() + edgeTone * 2) / 3)));
                            g.FillPath(&dim, &cross);
                            const float side = (H - arm) / 2;
                            if (text == L"LEFT") g.FillRectangle(&fill, x, mid - arm / 2, side, arm);
                            if (text == L"RIGHT") g.FillRectangle(&fill, x + H - side, mid - arm / 2, side, arm);
                            if (text == L"UP") g.FillRectangle(&fill, cx - arm / 2, top, arm, side);
                            if (text == L"DOWN") g.FillRectangle(&fill, cx - arm / 2, top + H - side, arm, side);
                        } else {
                            // a key cap, or a shoulder button (rounder): light, its name dark
                            GraphicsPath cap;
                            hint::roundRect(cap, x, top, p.w, H, kind == 'b' ? H * 0.45f : H * 0.22f);
                            shape(cap, fill);
                            label(text, cx, size * hint::capScale(text), back);
                        }
                        x += p.w;
                    }
                    if (i + 1 < parts.size() && (p.kind || parts[i + 1].kind)) x += size * 0.2f;
                }
                g.Flush();
                textShade(bmp, fx, size);
                static const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
                CreateDirectoryA((dir + "text").c_str(), nullptr);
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
