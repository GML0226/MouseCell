// Rasterise glyphs on a temporary 4x grid only when the reading changes.
// The ink bounds, not font line spacing, are snapped to device pixels. The
// percentage mark is set separately to avoid kerning into the final zero.
static int widget_text_mask(DWORD *output, int w, int h, BOOL mini, Reading sample) {
    int value = sample.level;
    const double scale = (double)h / (mini ? 50 : 38);
    int cap = (int)((mini ? (value == 100 ? 8.5 : 10.25) : 11.25) * scale + .5);
    int mark = (int)(cap * .87 + .5);
    int gap = max(1, (int)(scale * 1.65 + .5));
    int space = mini ? w : (int)(w - 40 * scale);
    int center = mini ? w / 2 : (w + (int)(23 * scale + .5)) / 2;
    WCHAR text[5] = L"–";
    BOOL checking = value == VERIFYING && !mini;
    if (checking)
        lstrcpyW(text, sample.charging ? L"充电中" : L"待确认");
    if (value >= 0)
        swprintf(text, 5, L"%d", value);
    int n = lstrlenW(text);
    BOOL percent = !mini && value >= 0;
    if (percent)
        text[n++] = L'%';
    int sw = cap * 7 + 8, sh = cap * 9 + 8;
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = sw,
                                   .biHeight = -sh,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB}};
    HDC dc = CreateCompatibleDC(NULL);
    DWORD *map = NULL;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&map, NULL, 0);
    if (!dc || !bm) {
        DeleteObject(bm);
        DeleteDC(dc);
        return 0;
    }
    HGDIOBJ before = SelectObject(dc, bm);
    HFONT font = CreateFontW(-cap * 6, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
                             checking ? L"Microsoft YaHei UI" : L"Segoe UI Semibold");
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkMode(dc, TRANSPARENT);
    int ww[4], hh[4], length = 0;
    for (int q = 0; q < n; q++) {
        BOOL sign = text[q] == L'%';
        hh[q] = checking ? cap : value < 0 ? max(1, cap / 7) : sign ? mark : cap;
        ww[q] = value < 0 ? cap : (int)(cap * (sign ? .98 : text[q] == L'1' ? .46 : .676) + .5);
        length += ww[q] + (q ? gap : 0);
    }
    int limit = mini ? (int)(w * .52) : space;
    for (int i = 0; length > limit && i < 40; i++) {
        int q = i % n;
        if (ww[q] > 2) {
            ww[q]--;
            length--;
        }
    }
    int left = (int)(center - length * .5 + .5);
    for (int q = 0; q < n; q++) {
        int width = ww[q], height = hh[q], top = (h - height) / 2;
        PatBlt(dc, 0, 0, sw, sh, BLACKNESS);
        TextOutW(dc, 1, 0, text + q, 1);
        GdiFlush();
        int l = sw, t = sh, r = 0, b = 0;
        for (int j = 0; j < sh; j++)
            for (int i = 0; i < sw; i++)
                if ((map[j * sw + i] & 255) > 4) {
                    l = min(l, i);
                    r = max(r, i + 1);
                    t = min(t, j);
                    b = max(b, j + 1);
                }
        if (r > l && b > t)
            for (int y = 0; y < height; y++)
                for (int x = 0; x < width; x++) {
                    int sum = 0;
                    for (int sy = 0; sy < 4; sy++) {
                        int v = t + ((8 * y + 2 * sy + 1) * (b - t)) / (8 * height);
                        for (int sx = 0; sx < 4; sx++) {
                            int u = l + ((8 * x + 2 * sx + 1) * (r - l)) / (8 * width);
                            sum += map[v * sw + u] & 255;
                        }
                    }
                    int a = (sum + 8) / 16;
                    int col = left + x, row = top + y;
                    if (col >= 0 && col < w && row >= 0 && row < h)
                        output[row * w + col] = (DWORD)max(0, min(255, (a * 306 - 5350) / 256));
                }
        left += width + gap;
    }
    SelectObject(dc, old);
    DeleteObject(font);
    SelectObject(dc, before);
    DeleteObject(bm);
    DeleteDC(dc);
    return length;
}
