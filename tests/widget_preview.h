// Render the same premultiplied surfaces as the running widget, using sample readings.
static void widget_preview(void) {
    const int w = 900, h = 336;
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = w,
                                   .biHeight = -h,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB}};
    DWORD *output = calloc(w * h, sizeof(DWORD));
    assert(output);
    Reading values[] = {{RECEIVER, 100, 0}, {RECEIVER, 70, 0}, {WIRE, 53, 1},
                        {RECEIVER, 28, 0},  {RECEIVER, 12, 0}, {WIRE, VERIFYING, 1}};
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            output[j * w + i] = j < h / 2 ? 0xeceff3 : 0x101318;
    for (int theme = 0; theme < 2; theme++)
        for (int m = 0; m < 2; m++) {
            BOOL mini = m == 0;
            int bw = mini ? 75 : 132, bh = mini ? 75 : 57;
            HDC dc = CreateCompatibleDC(NULL);
            bi.bmiHeader.biWidth = bw;
            bi.bmiHeader.biHeight = -bh;
            DWORD *bits = NULL;
            HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
            HGDIOBJ old = SelectObject(dc, bm);
            for (int k = 0; k < 6; k++) {
                widget_image(bits, bw, bh, mini, theme, values[k], SURFACE_GLASS);
                for (int j = 0; j < bh; j++)
                    for (int i = 0; i < bw; i++) {
                        int p = (theme * h / 2 + (mini ? 14 : 94) + j) * w + 150 * k + (150 - bw) / 2 + i;
                        output[p] = composite(bits[j * bw + i], output[p]);
                    }
            }
            SelectObject(dc, old);
            DeleteObject(bm);
            DeleteDC(dc);
        }
    BITMAPFILEHEADER hdr = {.bfType = 0x4d42,
                            .bfOffBits = sizeof hdr + sizeof bi.bmiHeader,
                            .bfSize = sizeof hdr + sizeof bi.bmiHeader + 4 * w * h};
    FILE *fp = fopen("rings.bmp", "wb");
    assert(fp);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    fwrite(&hdr, sizeof hdr, 1, fp);
    fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, fp);
    fwrite(output, 4 * w * h, 1, fp);
    fclose(fp);
    free(output);
}
