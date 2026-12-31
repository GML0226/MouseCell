// Exercise the exact production compositing and partial-update paths.
static void check_rendering(void) {
    Reading saved = current;
    BOOL saveBusy = busy;
    DWORD saveTheme = glassTheme;
    DWORD before = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    for (int dpi = 96; dpi <= 192; dpi += 24) {
        int w = MulDiv(PW, dpi, 96), h = MulDiv(PH, dpi, 96);
        HDC dc = CreateCompatibleDC(NULL);
        HBITMAP target = CreateBitmap(w, h, 1, 32, NULL);
        assert(target);
        HGDIOBJ old = SelectObject(dc, target);
        size_t bytes = (size_t)w * h * 4;
        DWORD *snapshot = malloc(bytes);
        assert(snapshot);
        for (glassTheme = 0; glassTheme < 2; glassTheme++) {
            current = (Reading){RECEIVER, 70, 0};
            nativeBlur = glassTheme != 0;
            BOOL dark = (dpi == 120 || dpi == 192);
            busy = FALSE;
            draw_popup(dc, w, h, dark, 0);
            GdiFlush();
            memcpy(snapshot, frame.pixels, bytes);
            draw_popup(dc, w, h, dark, 1);
            GdiFlush();
            assert(memcmp(snapshot, frame.pixels, bytes) != 0);
            draw_popup(dc, w, h, dark, 2);
            draw_popup(dc, w, h, dark, 0);
            GdiFlush();
            int changed = 0;
            for (int i = 0; i < w * h; i++)
                if (snapshot[i] != frame.pixels[i]) {
                    if (changed < 10)
                        printf("%d %d %08lx-%08lx\n", i % w, i / w, snapshot[i], frame.pixels[i]);
                    changed++;
                }
            if (changed)
                printf("dpi=%d glass=%lu pixels differ=%d\n", dpi, (unsigned long)glassTheme, changed);
            assert(changed == 0);
            busy = TRUE;
            draw_popup(dc, w, h, dark, 0);
            busy = FALSE;
            lastTick++;
            draw_popup(dc, w, h, dark, 0);
            GdiFlush();
            assert(memcmp(snapshot, frame.pixels, bytes) == 0);
            discard_frame();
        }
        free(snapshot);
        SelectObject(dc, old);
        DeleteObject(target);
        DeleteDC(dc);
        for (int m = 0; m <= 1; m++) {
            int wh = MulDiv(m ? 44 : 36, dpi, 96);
            int ww = m ? wh : MulDiv(wh, 84, 38);
            DWORD *mask = calloc((size_t)ww * wh, 4);
            assert(mask);
            for (int value = VERIFYING; value <= 100; value++) {
                ZeroMemory(mask, (size_t)ww * wh * 4);
                int length = widget_text_mask(mask, ww, wh, m, (Reading){WIRE, value, value == VERIFYING});
                assert(length > 0 && length <= ww);
                int sum = 0;
                for (int j = 0; j < wh; j++)
                    for (int i = 0; i < ww; i++)
                        if (mask[j * ww + i]) {
                            sum++;
                            assert(i > 1 && i < ww - 2 && j > 1 && j < wh - 2);
                            if (!m)
                                assert(i > ww * .37);
                        }
                assert(sum > 3);
            }
            free(mask);
        }
    }
    GdiFlush();
    DWORD after = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    printf("PASS: 5 DPI settings, both themes, hover/refresh restoration, all readings, GDI %lu -> %lu\n",
           (unsigned long)before, (unsigned long)after);
    assert(after <= before + 1);
    glassTheme = saveTheme;
    nativeBlur = FALSE;
    current = saved;
    busy = saveBusy;
}
