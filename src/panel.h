// Draw only on demand. All coordinates except the backing surface are in DIPs.
enum { PW = 338, PH = 226 };

typedef struct {
    int w, h;
    double scale;
    DWORD *data;
    HDC dc;
} Surface;

static double clamp(double x) {
    return x <= 0 ? 0 : x >= 1 ? 1 : x;
}

static DWORD mix(DWORD a, DWORD b, double v) {
    int t = (int)(clamp(v) * 256), u = 256 - t;
    return ((((a & 0xff00ff) * u + (b & 0xff00ff) * t) >> 8) & 0xff00ff) |
           ((((a & 0xff00) * u + (b & 0xff00) * t) >> 8) & 0xff00);
}

static COLORREF native(DWORD c) {
    return RGB(c >> 16, (c >> 8) & 255, c & 255);
}

static int px(Surface s, double n) {
    return (int)(s.scale * n + 0.5);
}

static double dist2(double x, double y) {
    return x * x + y * y;
}

static double box(double x, double y, double w, double h, double r) {
    x = fabs(x) - w + r;
    y = fabs(y) - h + r;
    if (x < 0 || y < 0)
        return (x > y ? x : y) - r;
    return sqrt(x * x + y * y) - r;
}

#include "glass.h"

// The transparent model texture lives in the executable. Touch it only while
// painting the details card, never in the tray or background polling path.
enum { MODEL_W = 122, MODEL_H = 242 };

static const DWORD *model_pixels(void) {
    HRSRC resource = FindResourceW(NULL, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (!resource || SizeofResource(NULL, resource) != MODEL_W * MODEL_H * 4)
        return NULL;
    return (const DWORD *)LockResource(LoadResource(NULL, resource));
}

static DWORD blend_texel(DWORD p, DWORD q, int k) {
    DWORD l = 256 - k;
    DWORD rb = ((p & 0xff00ff) * l + (q & 0xff00ff) * k) >> 8;
    DWORD ag = (((p >> 8) & 0xff00ff) * l + ((q >> 8) & 0xff00ff) * k) >> 8;
    return (rb & 0xff00ff) | ((ag & 0xff00ff) << 8);
}

static DWORD mouse_art(const DWORD *data, double u, double v, DWORD base, BOOL dark) {
    if (!data || fabs(u) > 66 || fabs(v) > 77)
        return base;
    // Backward sample the original premultiplied texture at a 22 degree tilt.
    double a = .927184 * u + .374607 * v, b = -.374607 * u + .927184 * v;
    double shadow = clamp(1. - dist2((a - 1) / 42, (b - 10) / 60));
    double tight = clamp(1. - dist2((a + 1) / 34, (b - 8) / 58));
    DWORD c = mix(base, dark ? 0x090812 : 0x472337,
                  (dark ? .55 : .24) * shadow * shadow + (dark ? .35 : .21) * tight);
    double x = (a / 57. + .5) * MODEL_W - .5, y = (b / 113. + .5) * MODEL_H - .5;
    if (x < 0 || x >= MODEL_W - 1 || y < 0 || y >= MODEL_H - 1)
        return c;
    const DWORD *row = data + (int)y * MODEL_W + (int)x;
    int k = (int)((x - (int)x) * 256);
    DWORD top = blend_texel(row[0], row[1], k), bottom = blend_texel(row[MODEL_W], row[MODEL_W + 1], k);
    DWORD pixel = blend_texel(top, bottom, (int)((y - (int)y) * 256));
    DWORD inv = 255 - (pixel >> 24);
    return (pixel & 0xffffff) + (((c >> 16) * inv / 255) << 16) + ((((c >> 8) & 255) * inv / 255) << 8) +
           ((c & 255) * inv / 255);
}

static int label(Surface s, const WCHAR *txt, int x, int y, int size, BOOL bold, BOOL latin, DWORD color) {
    HFONT font = CreateFontW(-px(s, size), 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
                             latin ? (bold ? L"Segoe UI Semibold" : L"Segoe UI") : L"Microsoft YaHei UI");
    HGDIOBJ old = SelectObject(s.dc, font);
    SetTextColor(s.dc, native(color));
    SetBkMode(s.dc, TRANSPARENT);
    SIZE sz = {0};
    int len = lstrlenW(txt);
    GetTextExtentPoint32W(s.dc, txt, len, &sz);
    TextOutW(s.dc, px(s, x), px(s, y) - sz.cy / 2, txt, len);
    SelectObject(s.dc, old);
    DeleteObject(font);
    return (int)(sz.cx / s.scale + .5);
}

static void paint_card(Surface s, BOOL dark, int hover, int ox, int oy) {
    const DWORD *model = model_pixels();
    const double mouseX = 226;
    BOOL glass = glassTheme != 0;
    Field field;
    field.line = -2;
    BOOL valid = current.level >= 0, checking = current.level == VERIFYING;
    BOOL low = valid && !powered(current) && current.level <= 20;
    DWORD base = dark ? 0x191d23 : 0xfafcfe, ink = dark ? 0xf6f9fb : 0x151e2a;
    DWORD muted = dark ? 0xa5b1c1 : 0x59677a, track = dark ? 0x323942 : 0xe0e7ee;
    DWORD accent = low ? (dark ? 0xff967c : 0xbf4226) : (dark ? 0x57dfba : 0x007b64);
    if (glass) {
        muted = dark ? 0xc2cfde : 0x415366;
        track = dark ? 0x485467 : 0xbccbd8;
        accent = low ? (dark ? 0xffb398 : 0xa7321e) : (dark ? 0x60f3cb : 0x006858);
    }
    DWORD tint = valid || checking ? accent : muted;
    DWORD start = low    ? 0xe05b42
                  : dark ? 0x27b993
                         : 0x07997d,
          end = low    ? 0xff9567
                : dark ? 0x7de6c1
                       : 0x35c6a0;
    for (int j = 0; j < s.h; j++)
        for (int i = 0; i < s.w; i++) {
            double x = (ox + i + .5) / s.scale, y = (oy + j + .5) / s.scale;
            DWORD c = glass ? glass_panel(x, y, dark, &field) : base;
            if (x > mouseX - 66 && x < mouseX + 66 && y < 158)
                c = mouse_art(model, x - mouseX, y - 87, c, dark);
            if (glass && x > 281 && y < 46)
                c = glass_control(c, x, y, x - 302, y - 26, 14, 14, dark, hover == 2);
            else if (!glass && hover == 2 && box(x - 302, y - 26, 15, 14, 7) < 0)
                c = track;
            if (fabs(x - 302) < 9 && fabs(y - 26) < 9) {
                double dx = x - 302, dy = y - 26;
                double radius = sqrt(dx * dx + dy * dy);
                if (radius > 2.7 && radius < 6.7 + .95 * cos(8 * atan2(dx, dy)))
                    c = muted;
            }
            if (x < 36 && y > 124 && y < 142) {
                double dot = dist2(x - 27, y - 133);
                if (dot < 11)
                    c = tint;
                else if (dot < 37)
                    c = mix(c, tint, .14);
            }
            if (y >= 159 && y <= 165 && box(x - 169, y - 162, 147, 3, 3) < 0) {
                double w = max(3., current.level * 1.47);
                BOOL lit = valid && current.level > 0 && box(x - 22 - w, y - 162, w, 3, 3) < 0;
                c = lit ? mix(start, end, (x - 22) / 294) : mix(c, track, glass ? .68 : 1.);
            }
            if (glass && y > 175 && x > 236)
                c = glass_control(c, x, y, x - 281, y - 197, 37, 16, dark, hover == 1);
            else if (!glass && box(x - 281, y - 197, 37, 16, 9) < 0)
                c = mix(base, tint, hover == 1 ? .16 : .075);
            if (y > 183 && y < 210 && x > 250 && x < 274) {
                double a = x - (busy ? 257 : 263), b = y - 197, r = dist2(a, b);
                if ((r > 23 && r < 41 && !(a > 0 && b > -3 && b < 1.4)) ||
                    (a > 1.2 && a < 6.2 && b < -1.3 && b > -6.6 && a - b < 8.8))
                    c = glass ? ink : tint;
            }
            s.data[(SIZE_T)j * s.w + i] = c;
        }
    if (ox > px(s, 170) && oy < px(s, 100))
        return;
    if (oy < px(s, 100)) {
        label(s, L"前行者", 22, 27, 14, TRUE, FALSE, ink);
        label(s, L"S9 Pro", 70, 27, 15, TRUE, TRUE, ink);
        WCHAR value[12] = L"–";
        if (valid)
            swprintf(value, 12, L"%d", current.level);
        if (checking)
            label(s, current.charging ? L"充电中" : L"待确认", 20, 85, 38, TRUE, FALSE, ink);
        else {
            int width = label(s, value, 19, 85, 59, TRUE, TRUE, ink);
            if (valid)
                label(s, L"%", 23 + width, 96, 27, FALSE, TRUE, muted);
        }
        const WCHAR *state = checking              ? (current.charging      ? L"电量待确认"
                                                      : current.pid == WIRE ? L"已接线"
                                                                            : L"鼠标电量")
                             : valid               ? power_label(current)
                             : current.level == -2 ? L"请移动鼠标唤醒"
                             : current.pid         ? L"暂未读到电量"
                                                   : L"未找到设备";
        int right = 39 + label(s, state, 39, 133, 13, TRUE, FALSE, tint);
        if (valid || checking) {
            label(s, L"·", right + 8, 132, 15, TRUE, TRUE, muted);
            label(s, current.pid == WIRE ? L"USB" : L"2.4 GHz", right + 19, 132, 14, FALSE, TRUE, muted);
        }
    }
    WCHAR stamp[60];
    if (!sampled.wYear)
        lstrcpyW(stamp, L"正在连接鼠标…");
    else if (batteryState.candidate)
        swprintf(stamp, 60, L"设备读数 %d%%  ·  复核中", batteryState.candidate);
    else
        swprintf(stamp, 60, L"%ls  %02u:%02u:%02u", valid ? L"上次读取" : L"上次检查", sampled.wHour,
                 sampled.wMinute, sampled.wSecond);
    label(s, stamp, 22, 197, 12, FALSE, FALSE, muted);
    label(s, busy ? L"读取中" : L"刷新", busy ? 269 : 278, 197, 12, TRUE, FALSE, glass ? ink : tint);
}

// Supersampling keeps the illustration and icon strokes sharp at fractional DPI.
static void render_region(HDC dc, int w, RECT area, BOOL dark, int hover) {
    if (IsRectEmpty(&area))
        return;
    // HALFTONE samples neighbouring pixels. Give partial paints a guard
    // band so the filter never sees a false border where a button ends.
    int state = SaveDC(dc);
    IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
    area.left = max(0, area.left - 3);
    area.top = max(0, area.top - 3);
    if (area.bottom < ((int)(w * (double)PH / PW) - 4))
        area.bottom += 3;
    int width = area.right - area.left, height = area.bottom - area.top;
    int k = w < 650 ? 2 : 1;
    Surface s = {width * k, height * k, (double)(w * k) / PW, NULL, CreateCompatibleDC(dc)};
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = s.w,
                                   .biHeight = -s.h,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB}};
    HBITMAP bmp = CreateDIBSection(s.dc, &bi, DIB_RGB_COLORS, (void **)&s.data, NULL, 0);
    if (bmp && s.dc) {
        HGDIOBJ old = SelectObject(s.dc, bmp);
        SetViewportOrgEx(s.dc, -area.left * k, -area.top * k, NULL);
        paint_card(s, dark, hover, area.left * k, area.top * k);
        SetViewportOrgEx(s.dc, 0, 0, NULL);
        int mode = SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, NULL);
        StretchBlt(dc, area.left, area.top, width, height, s.dc, 0, 0, s.w, s.h, SRCCOPY);
        SetStretchBltMode(dc, mode);
        SelectObject(s.dc, old);
    }
    DeleteObject(bmp);
    DeleteDC(s.dc);
    RestoreDC(dc, state);
}

static void render_panel(HDC dc, int w, int h, BOOL dark, int hover) {
    render_region(dc, w, (RECT){0, 0, w, h}, dark, hover);
}
