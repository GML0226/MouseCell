// The shell uses premultiplied icons. Test the real pixel generator on both backgrounds.
static void tray_preview(void) {
    const int w = 720, h = 252;
    DWORD *out = calloc(w * h, sizeof(DWORD));
    assert(out);
    const int sizes[] = {16, 24, 32};
    int samples[] = {100, 88, 71, 25, 9, 0, VERIFYING};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            out[y * w + x] = x < w / 2 ? 0xe8edf0 : 0x22252b;
    for (int dark = 0; dark <= 1; dark++)
        for (int k = 0; k < 3; k++) {
            int n = sizes[k];
            for (int j = 0; j < 7; j++)
                for (int style = 1; style <= 2; style++) {
                    Reading sample = {RECEIVER, samples[j], samples[j] == VERIFYING};
                    DWORD pixels[32 * 32] = {0};
                    tray_pixels(pixels, n, style, dark, sample);
                    int x = dark * w / 2 + 30 + 50 * j - n / 2, y = k * 84 + (style - 1) * 42 + 21 - n / 2;
                    for (int a = 0; a < n; a++)
                        for (int b = 0; b < n; b++) {
                            int offset = (y + a) * w + x + b;
                            out[offset] = composite(pixels[a * n + b], out[offset]);
                        }
                }
            for (int level = -1; level <= 100; level++)
                for (int style = 1; style <= 2; style++) {
                    int cw = style == 1 ? n - max(2, MulDiv(n, 10, 100)) : n;
                    BYTE mask[32 * 32] = {0};
                    figure_mask(mask, n, cw, style, level);
                    int visible = 0;
                    for (int y = 0; y < n; y++)
                        for (int x = 0; x < n; x++)
                            if (mask[y * n + x] > 100) {
                                visible++;
                                assert(x > 0 && y > 0 && x < cw - 1 && y < n - 1);
                                if (style == 2) {
                                    double d = sqrt(dist2((x + .5) * 24 / n - 12, (y + .5) * 24 / n - 12));
                                    assert(d <= 9.45);
                                }
                            }
                    assert(visible > 0);
                }
        }
    BITMAPINFOHEADER bi = {.biSize = sizeof bi,
                           .biWidth = w,
                           .biHeight = -h,
                           .biPlanes = 1,
                           .biBitCount = 32,
                           .biCompression = BI_RGB};
    BITMAPFILEHEADER hdr = {
        .bfType = 0x4d42, .bfOffBits = sizeof hdr + sizeof bi, .bfSize = sizeof hdr + sizeof bi + 4 * w * h};
    FILE *f = fopen("tray.bmp", "wb");
    assert(f);
    fwrite(&hdr, sizeof hdr, 1, f);
    fwrite(&bi, sizeof bi, 1, f);
    fwrite(out, 4 * w * h, 1, f);
    fclose(f);
    free(out);
    puts("PASS: tray numerals, clipping and margins at 16/24/32 pixels");
}
