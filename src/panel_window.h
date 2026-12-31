// Only the open popup owns a frame. Reuse it on expose; release on WM_NCDESTROY.
static BOOL light_theme(BOOL app);

typedef struct {
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ old;
    DWORD *pixels;
    int width, height, hot;
    BOOL dark, reading, valid;
    ULONGLONG tick;
    Reading readingData;
} PanelFrame;

static PanelFrame frame;
static BOOL nativeBlur;

static void discard_frame(void) {
    if (frame.old)
        SelectObject(frame.dc, frame.old);
    if (frame.bitmap)
        DeleteObject(frame.bitmap);
    if (frame.dc)
        DeleteDC(frame.dc);
    frame = (PanelFrame){0};
}

static void panel_material(HWND h) {
    BOOL dark = !light_theme(TRUE);
    DwmSetWindowAttribute(h, 20, &dark, sizeof dark);
    DWORD transparency = 1, len = sizeof transparency;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"EnableTransparency", RRF_RT_REG_DWORD, NULL, &transparency, &len);
    // DWMWA_SYSTEMBACKDROP_TYPE and DWMSBT_TRANSIENTWINDOW on Windows 11 22H2+.
    // Older systems keep the shaded card without extending the DWM frame.
    int kind = (!settingsOpen && glassTheme && transparency) ? 3 : 1;
    HRESULT result = DwmSetWindowAttribute(h, 38, &kind, sizeof kind);
    nativeBlur = kind == 3 && SUCCEEDED(result);
    MARGINS margins = {nativeBlur ? -1 : 0, 0, 0, 0};
    if (FAILED(DwmExtendFrameIntoClientArea(h, &margins)))
        nativeBlur = FALSE;
    frame.valid = FALSE;
}

static BOOL allocate_frame(HDC dc, int w, int h) {
    if (frame.dc && w == frame.width && h == frame.height)
        return TRUE;
    discard_frame();
    frame.dc = CreateCompatibleDC(dc);
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = w,
                                   .biHeight = -h,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB}};
    frame.bitmap = CreateDIBSection(frame.dc, &bi, DIB_RGB_COLORS, (void **)&frame.pixels, NULL, 0);
    if (!frame.dc || !frame.bitmap) {
        discard_frame();
        return FALSE;
    }
    frame.old = SelectObject(frame.dc, frame.bitmap);
    frame.width = w;
    frame.height = h;
    return TRUE;
}

static void update_frame(RECT area, BOOL dark, int hot) {
    render_region(frame.dc, frame.width, area, dark, hot);
    if (!nativeBlur)
        return;
    GdiFlush();
    for (int y = area.top; y < area.bottom; y++)
        for (int x = area.left; x < area.right; x++) {
            int i = y * frame.width + x;
            DWORD p = frame.pixels[i];
            int r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
            int contrast = dark ? max(r, max(g, b)) : 255 - min(r, min(g, b));
            // Text, the red shell and high contrast strokes stay opaque.
            int alpha = min(255, 156 + max(0, contrast - 54) * 2);
            frame.pixels[i] = premul(p & 0xffffff, alpha / 255.);
        }
}

static void draw_popup(HDC dc, int w, int h, BOOL dark, int hot) {
    if (w <= 1 || h <= 1)
        return;
    if (!allocate_frame(dc, w, h)) {
        render_panel(dc, w, h, dark, hot);
        return;
    }
    BOOL full = !frame.valid || frame.dark != dark || current.pid != frame.readingData.pid ||
                current.level != frame.readingData.level || current.charging != frame.readingData.charging;
    if (full)
        update_frame((RECT){0, 0, w, h}, dark, hot);
    else {
        // Changing the time, busy state or hover doesn't touch the illustration.
        if (hot != frame.hot && (hot == 2 || frame.hot == 2))
            update_frame((RECT){MulDiv(w, 279, PW), 0, w, MulDiv(h, 49, PH)}, dark, hot);
        BOOL stamp = frame.tick != lastTick;
        if (stamp || frame.reading != busy || (hot != frame.hot && (hot == 1 || frame.hot == 1)))
            update_frame((RECT){stamp ? 0 : MulDiv(w, 232, PW), MulDiv(h, 173, PH), w, h}, dark, hot);
    }
    frame.tick = lastTick;
    frame.hot = hot;
    frame.dark = dark;
    frame.reading = busy;
    frame.valid = TRUE;
    frame.readingData = current;
    BitBlt(dc, 0, 0, w, h, frame.dc, 0, 0, SRCCOPY);
}
