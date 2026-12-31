// Non-activating layered window. A static bitmap is replaced only when the
// reading, DPI or theme changes. No continuous redraw or shell injection.
static HWND widget;
static const WCHAR widgetCls[] = L"MouseCell_Ring";
static DWORD widgetMode;
static BOOL dragging, moved;
static POINT press, origin;
static void show_menu(POINT pt);
static void show_card(POINT pt);

static UINT window_dpi(HWND hwnd) {
    typedef UINT(WINAPI * DpiFn)(HWND);
    static DpiFn fn;
    if (!fn)
        fn = (DpiFn)(void *)GetProcAddress(GetModuleHandleW(L"user32"), "GetDpiForWindow");
    return fn ? fn(hwnd) : 96;
}

#include "dock.h"

static DWORD composite(DWORD ink, DWORD bg) {
    DWORD inv = 255 - (ink >> 24);
    return (ink & 0xffffff) + (((bg >> 16) * inv / 255) << 16) + ((((bg >> 8) & 255) * inv / 255) << 8) +
           ((bg & 255) * inv / 255);
}

#include "digits.h"

enum { SURFACE_CLEAR, SURFACE_TINT, SURFACE_SOLID, SURFACE_GLASS };

// Premultiplied source over a partially transparent base.
static DWORD over(DWORD src, DWORD dst) {
    DWORD a = (src >> 24) + (dst >> 24) * (255 - (src >> 24)) / 255;
    return (a << 24) | composite(src, dst & 0xffffff);
}

static void widget_image(DWORD *bits, int w, int h, BOOL mini, BOOL dark, Reading r, int surface) {
    double factor = (double)h / (mini ? 50 : 38);
    DWORD base = dark ? 0x1b1e24 : 0xfdfefe, edge = dark ? 0x434750 : 0xd5dce4;
    DWORD ink = dark ? 0xf9fafb : 0x151c26;
    ZeroMemory(bits, (SIZE_T)w * h * sizeof(DWORD));
    BOOL miniBolt = mini && r.level == VERIFYING && r.charging;
    if (!miniBolt)
        widget_text_mask(bits, w, h, mini, r);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            double x = (i + .5 - w * .5) / factor, y = (j + .5 - h * .5) / factor;
            double radius = mini ? 21.5 : 15.5;
            double d = box(x, y, w * .5 / factor - 3.5, radius, radius);
            double shadow = clamp(1 - (d - .6) / 3.3);
            if (d * factor > .5) {
                bits[j * w + i] =
                    surface == SURFACE_CLEAR
                        ? 0
                        : premul(0x000000, (surface == SURFACE_SOLID ? .16 : .09) * shadow * shadow);
                continue;
            }
            DWORD c = mix(base, edge, clamp(.5 + (d + .84) * factor));
            double unit = mini ? 1.59 : 1.0;
            double rx = mini ? x : (i + .5) / factor - 20;
            DWORD ring = ring_pixel(rx / unit, y / unit, factor * unit, dark, TRUE, mini && !miniBolt, r);
            DWORD bg;
            if (surface == SURFACE_CLEAR) {
                // Alpha 1 keeps the interior draggable without tinting the taskbar.
                bg = premul(base, 1. / 255);
            } else if (surface == SURFACE_GLASS) {
                double nx = copysign(clamp((fabs(x) - w * .5 / factor + 3.5 + radius) / radius), x);
                double ny = y / radius;
                double light = -.58 * nx - .82 * ny;
                double bend = sq(clamp(1 + d / 6));
                double sky = sq(clamp(.55 - .5 * ny - .14 * nx + .28 * bend));
                DWORD tint = mix(dark ? 0x192431 : 0xe1eaf4, dark ? 0x5b7488 : 0xffffff, sky);
                tint = mix(tint, dark ? 0x349c98 : 0x97e6d7, .2 * lobe(x / 28 + .75, y / 12 - .58));
                DWORD shell = glass_edge(tint, d, light, dark, 5);
                double rim = clamp(1 + d / 3.1), alpha = (dark ? .52 : .46) + .17 * sky + .29 * rim;
                bg = premul(shell, clamp(alpha) * clamp(.5 - d * factor));
            } else if (surface == SURFACE_TINT) {
                double t = clamp(.5 - y / (2 * radius));
                DWORD tint = mix(dark ? 0x20252e : 0xe9f0f8, dark ? 0x363f49 : 0xffffff, t);
                DWORD rim = mix(dark ? 0x14181f : 0x98a9ba, 0xffffff, t * t);
                tint = mix(tint, rim, clamp(.5 + (d + .8) * factor) * .58);
                bg = premul(tint, (.56 + .15 * t) * clamp(.5 - d * factor));
            } else
                bg = premul(c, clamp(.5 - d * factor));
            double mask = (bits[j * w + i] & 255) / 255.0;
            bits[j * w + i] = over(premul(ink, mask), over(ring, bg));
        }
}

static BOOL paint_widget(RECT bounds, BOOL onBar) {
    int w = bounds.right - bounds.left, h = bounds.bottom - bounds.top;
    if (w < 1 || h < 1)
        return FALSE;
    HDC dc = CreateCompatibleDC(NULL);
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = w,
                                   .biHeight = -h,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB}};
    DWORD *bits = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    BOOL ok = FALSE;
    if (dc && bmp) {
        HGDIOBJ old = SelectObject(dc, bmp);
        BOOL dark = !light_theme(!onBar);
        if (onBar && !dark) {
            DWORD color = 0, size = sizeof color;
            RegGetValueW(HKEY_CURRENT_USER,
                         L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                         L"ColorPrevalence", RRF_RT_REG_DWORD, NULL, &color, &size);
            if (color == 1)
                dark = TRUE;
        }
        int surface = backdrop == 3 ? SURFACE_CLEAR
                      : backdrop    ? (int)backdrop
                      : glassTheme  ? SURFACE_GLASS
                      : onBar       ? SURFACE_CLEAR
                                    : SURFACE_TINT;
        widget_image(bits, w, h, widgetMode == 1, dark, current, surface);
        POINT pos = {bounds.left, bounds.top}, src = {0, 0};
        SIZE size = {w, h};
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        ok = UpdateLayeredWindow(widget, NULL, &pos, &size, dc, &src, 0, &blend, ULW_ALPHA);
        SelectObject(dc, old);
    }
    DeleteObject(bmp);
    DeleteDC(dc);
    return ok;
}

static POINT widget_anchor(void) {
    DWORD x = setting(L"FloatX", 0, 0xffffffff), y = setting(L"FloatY", 0, 0xffffffff);
    return (POINT){(LONG)x, (LONG)y};
}

static void arrange_widget(void) {
    if (!widget || dragging)
        return;
    if (docked) {
        dirtyWidget = TRUE;
        widget_visibility();
        return;
    }
    BOOL mini = widgetMode == 1;
    POINT p = widget_anchor();
    HMONITOR monitor = (p.x || p.y) ? MonitorFromPoint(p, MONITOR_DEFAULTTONULL) : NULL;
    BOOL home = !monitor;
    if (home)
        monitor = MonitorFromPoint((POINT){0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {.cbSize = sizeof mi};
    if (!GetMonitorInfoW(monitor, &mi))
        return;
    RECT area = mi.rcWork;
    if (MonitorFromWindow(widget, MONITOR_DEFAULTTONEAREST) != monitor)
        SetWindowPos(widget, NULL, area.left + 1, area.top + 1, 1, 1, SWP_NOZORDER | SWP_NOACTIVATE);
    UINT dpi = window_dpi(widget);
    int w = MulDiv(mini ? 50 : 88, dpi, 96), h = MulDiv(mini ? 50 : 38, dpi, 96);
    int margin = MulDiv(9, dpi, 96);
    POINT pos = {home ? area.right - w - margin : p.x - w / 2, home ? area.bottom - h - margin : p.y - h / 2};
    if (pos.x + w > area.right)
        pos.x = area.right - w;
    if (pos.y + h > area.bottom)
        pos.y = area.bottom - h;
    if (pos.x < area.left)
        pos.x = area.left;
    if (pos.y < area.top)
        pos.y = area.top;
    if (!paint_widget((RECT){pos.x, pos.y, pos.x + w, pos.y + h}, FALSE)) {
        hide_widget();
        return;
    }
    widget_visibility();
}

static void dock_left(void) {
    docked = 1;
    dockX = 8;
    find_bar();
    save(L"Docked", docked);
    save(L"DockX", dockX);
}

static void finish_drag(RECT r, POINT cursor) {
    RECT bar;
    int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
    if (taskbar_bounds(&bar) && (PtInRect(&bar, cursor) || PtInRect(&bar, (POINT){cx, cy}))) {
        docked = 1;
        dockX = (DWORD)max(0, MulDiv(r.left - bar.left, 96, window_dpi(taskbar.bar)));
        save(L"DockX", dockX);
    } else {
        docked = 0;
        save(L"FloatX", (DWORD)cx);
        save(L"FloatY", (DWORD)cy);
    }
    save(L"Docked", docked);
    arrange_widget();
}

static void set_widget(DWORD mode) {
    widgetMode = mode;
    if (!mode) {
        stop_watch();
        if (widget) {
            DestroyWindow(widget);
            widget = NULL;
        }
        return;
    }
    if (!widget)
        widget =
            CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_LAYERED, widgetCls,
                            L"MouseCell", WS_POPUP, 0, 0, 1, 1, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (widget) {
        find_bar();
        start_watch();
        arrange_widget();
    }
}

static LRESULT CALLBACK widget_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_LBUTTONDOWN: {
            RECT r;
            GetWindowRect(hwnd, &r);
            origin = (POINT){r.left, r.top};
            GetCursorPos(&press);
            SetForegroundWindow(hwnd);
            dragging = TRUE;
            moved = FALSE;
            SetCapture(hwnd);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (dragging && (wp & MK_LBUTTON)) {
                POINT p;
                GetCursorPos(&p);
                int dx = p.x - press.x, dy = p.y - press.y;
                if (abs(dx) > 3 || abs(dy) > 3)
                    moved = TRUE;
                if (moved)
                    SetWindowPos(hwnd, HWND_TOPMOST, origin.x + dx, origin.y + dy, 0, 0,
                                 SWP_NOACTIVATE | SWP_NOSIZE);
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (dragging) {
                dragging = FALSE;
                arrange_widget();
            }
            return 0;
        case WM_LBUTTONUP:
            if (dragging) {
                dragging = FALSE;
                ReleaseCapture();
                RECT r;
                GetWindowRect(hwnd, &r);
                if (moved) {
                    POINT mouse;
                    GetCursorPos(&mouse);
                    finish_drag(r, mouse);
                } else if (card)
                    close_card();
                else
                    show_card((POINT){(r.left + r.right) / 2, r.top});
            }
            return 0;
        case WM_RBUTTONUP: {
            POINT pt;
            GetCursorPos(&pt);
            show_menu(pt);
            return 0;
        }
        case WM_CLOSE:
            set_widget(0);
            save(L"Float", 0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
