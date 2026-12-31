// Tiny numerals use pixel-aligned strokes. Larger icons use an optically
// centered coverage mask so font bearings cannot clip "100" or the ring.
static void tiny_hundred(BYTE *alpha, int stride, int centerWidth) {
    // Ten columns, including a narrow leading one, at 100% desktop scale.
    int x = (centerWidth - 10) / 2, y = (stride - 6) / 2;
    static const unsigned rows[] = {0x177, 0x355, 0x155, 0x155, 0x155, 0x177};
    for (int j = 0; j < 6; j++)
        for (int i = 0; i < 10; i++)
            if (rows[j] & (512 >> i))
                alpha[(j + y) * stride + x + i] = 255;
}

static void figure_mask(BYTE *alpha, int n, int cw, int style, int value) {
    if (value < 0) {
        for (int j = (n - 1) / 2; j <= n / 2; j++)
            for (int i = cw / 3; i < cw - cw / 3; i++)
                alpha[j * n + i] = 255;
        return;
    }
    if (n <= 17 && style && value == 100) {
        tiny_hundred(alpha, n, cw);
        return;
    }
    WCHAR s[5];
    swprintf(s, 5, L"%d", value);
    int sw = 192, sh = 104;
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = sw,
                                   .biHeight = -sh,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB}};
    HDC dc = CreateCompatibleDC(NULL);
    DWORD *map = NULL;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&map, NULL, 0);
    if (dc && bm) {
        HGDIOBJ before = SelectObject(dc, bm);
        HFONT font = CreateFontW(-80, 0, 0, 0, style ? FW_SEMIBOLD : FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
                                 style ? L"Segoe UI Semibold" : L"Segoe UI");
        HGDIOBJ old = SelectObject(dc, font);
        PatBlt(dc, 0, 0, sw, sh, BLACKNESS);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        RECT rect = {0, 0, sw, sh};
        DrawTextW(dc, s, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        GdiFlush();
        int l = sw, t = sh, r = 0, b = 0;
        for (int y = 0; y < sh; y++)
            for (int x = 0; x < sw; x++)
                if (map[y * sw + x] & 255) {
                    l = min(l, x);
                    r = max(r, x + 1);
                    t = min(t, y);
                    b = max(b, y + 1);
                }
        if (r > l && b > t) {
            int maxw = style == 2 ? (value == 100 ? 60 : 50) : style == 1 ? (value == 100 ? 65 : 57) : 93;
            int maxh = style == 2 ? (value == 100 ? 32 : 36) : style == 1 ? (value == 100 ? 36 : 41) : 68;
            int h = MulDiv(n, maxh, 100);
            int w = min(MulDiv(n, maxw, 100), MulDiv(h, r - l, b - t));
            int left = (cw - w + 1) / 2, top = (n - h + 1) / 2;
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++) {
                    int sum = 0;
                    for (int j = 0; j < 6; j++)
                        for (int i = 0; i < 6; i++) {
                            int u = l + (12 * x + 2 * i + 1) * (r - l) / (12 * w);
                            int v = t + (12 * y + 2 * j + 1) * (b - t) / (12 * h);
                            sum += map[v * sw + u] & 255;
                        }
                    alpha[(top + y) * n + left + x] = (BYTE)min(255, (sum + 16) / (style ? 35 : 32));
                }
        }
        SelectObject(dc, old);
        DeleteObject(font);
        SelectObject(dc, before);
    }
    DeleteObject(bm);
    DeleteDC(dc);
}

static void tray_pixels(DWORD *pixels, int n, int style, BOOL dark, Reading r) {
    BYTE *alpha = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)n * n);
    if (!alpha)
        return;
    int body = style == 1 ? n - max(2, MulDiv(n, 10, 100)) : n;
    BOOL pendingCharge = r.level == VERIFYING && r.charging;
    if (!pendingCharge)
        figure_mask(alpha, n, body, style, r.level);
    DWORD ink = dark ? 0xfafcff : 0x111925;
    BOOL low = !powered(r) && r.level >= 0 && r.level <= 20;
    if (r.level < 0)
        ink = dark ? 0xcdd3d9 : 0x596571;
    if (pendingCharge)
        ink = dark ? 0x60e1ad : 0x006954;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            double a = alpha[j * n + i] / 255.0;
            double x = i + .5, y = j + .5 - n * .5;
            if (pendingCharge) {
                double scale = n / (style ? 23. : 16.);
                a = clamp(.5 - bolt((x - body * .5) / scale, y / scale) * scale);
            }
            if (style == 2) {
                double u = (n - .18) / 23.0;
                DWORD ring = ring_pixel((x - n * .5) / u, y / u, u, dark, FALSE, TRUE, r);
                pixels[j * n + i] = a > 0 ? premul(ink, a) : ring;
            } else if (style == 1) {
                double scale = n / 24.0;
                double edge = box(x - body * .5, y, body * .5, n * .389, 3.8 * scale);
                double cap = box(x - (body + n) * .5, y, (n - body) * .5, n * .107, .85 * scale);
                DWORD border = dark ? 0xf1f5f9 : 0x263442;
                DWORD fill = low ? 0xff9186 : r.charging ? 0x60e1ad : 0x8bdec6;
                double proportion = r.level < 0 ? 0 : r.level / 100.0;
                DWORD c = mix(0xf7f9fa, fill, clamp(.5 + body * proportion - x));
                c = mix(c, border, clamp(.5 + edge + max(1., scale * 1.05)));
                c = mix(c, pendingCharge ? 0x006954 : 0x0c1823, a);
                pixels[j * n + i] = edge < cap ? premul(c, .5 - edge) : premul(border, .5 - cap);
            } else {
                DWORD c = low          ? (dark ? 0xff8585 : 0xb71d25)
                          : r.charging ? (dark ? 0x6ee7bd : 0x006954)
                                       : ink;
                pixels[j * n + i] = premul(c, a);
            }
        }
    HeapFree(GetProcessHeap(), 0, alpha);
}

static HICON draw_icon(void) {
    int n = max(16, GetSystemMetrics(SM_CXSMICON));
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = n,
                                   .biHeight = -n,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB}};
    HDC dc = CreateCompatibleDC(NULL);
    DWORD *pixels = NULL;
    HBITMAP color = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&pixels, NULL, 0);
    HBITMAP mask = CreateBitmap(n, n, 1, 1, NULL);
    HICON result = NULL;
    if (dc && color && mask) {
        HGDIOBJ old = SelectObject(dc, mask);
        PatBlt(dc, 0, 0, n, n, BLACKNESS);
        SelectObject(dc, old);
        tray_pixels(pixels, n, graphic, !light_theme(FALSE), current);
        ICONINFO ii = {.fIcon = TRUE, .hbmMask = mask, .hbmColor = color};
        result = CreateIconIndirect(&ii);
    }
    DeleteObject(color);
    DeleteObject(mask);
    DeleteDC(dc);
    return result;
}
