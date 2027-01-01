// The toolbar and tab icons of the Linux port, drawn with GDI+: the same outlines (gtk_icons.hpp), 24x24 grid, stroke
// 1.75, round ends. Part of browser_ui_windows.cpp, inside its anonymous namespace. by roman a. s. arco
#pragma once

struct IconPathSink {
    Gdiplus::GraphicsPath& path;
    Gdiplus::PointF at{0, 0};
    void move_to(double x, double y) { path.StartFigure(); at = {static_cast<float>(x), static_cast<float>(y)}; }
    void line_to(double x, double y) {
        const Gdiplus::PointF to{static_cast<float>(x), static_cast<float>(y)};
        path.AddLine(at, to);
        at = to;
    }
    void curve_to(double a, double b, double c, double d, double e, double f) {
        const Gdiplus::PointF to{static_cast<float>(e), static_cast<float>(f)};
        path.AddBezier(at, Gdiplus::PointF{static_cast<float>(a), static_cast<float>(b)},
                       Gdiplus::PointF{static_cast<float>(c), static_cast<float>(d)}, to);
        at = to;
    }
    void close() { path.CloseFigure(); }
};

// Draws the icon `name` of `size` screen pixels, centred in `r`. False when there is no such icon or GDI+ cannot start:
// the caller then draws its own mark.
bool draw_line_icon(HDC dc, const char* name, const RECT& r, int size, COLORREF color, bool filled = false) {
    static const bool ready = []() {
        ULONG_PTR token = 0;
        const Gdiplus::GdiplusStartupInput input;
        return Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok;
    }();
    const gtk_icons::IconDef* icon = gtk_icons::find(name);
    if (!ready || !icon || size <= 0) return false;
    Gdiplus::GraphicsPath path;
    IconPathSink sink{path};
    gtk_icons::parse_path(icon->d, sink);
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.TranslateTransform((r.left + r.right - size) / 2.0f, (r.top + r.bottom - size) / 2.0f);
    g.ScaleTransform(size / 24.0f, size / 24.0f);
    const Gdiplus::Color ink(255, GetRValue(color), GetGValue(color), GetBValue(color));
    Gdiplus::Pen pen(ink, 1.75f);
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    if (filled) {
        const Gdiplus::SolidBrush brush(ink);
        g.FillPath(&brush, &path);
    }
    g.DrawPath(&pen, &path);
    return true;
}
