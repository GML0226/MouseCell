// Off-screen interactive rendering benchmark at 150% DPI.
#include "mousecell.c"
#include <assert.h>

int main(void) {
    int w = 507, h = 339;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap = CreateBitmap(w, h, 1, 32, NULL);
    HGDIOBJ old = SelectObject(dc, bitmap);
    current = (Reading){RECEIVER, 70, 0};
    GetLocalTime(&sampled);
    LARGE_INTEGER start, end, freq;
    QueryPerformanceFrequency(&freq);
    for (int theme = 0; theme < 2; theme++) {
        nativeBlur = glassTheme = theme;
        frame.valid = FALSE;
        draw_popup(dc, w, h, FALSE, 0);
        for (int phase = 0; phase < 3; phase++) {
            int n = phase == 0 ? 8 : 40;
            QueryPerformanceCounter(&start);
            for (int i = 0; i < n; i++) {
                if (phase == 0)
                    discard_frame();
                draw_popup(dc, w, h, FALSE, phase == 1 ? i % 2 : 0);
                GdiFlush();
            }
            QueryPerformanceCounter(&end);
            printf("%s %s %.2f ms\n", theme ? "Glass" : "Classic",
                   phase == 0   ? "Open"
                   : phase == 1 ? "Hover"
                                : "Expose",
                   (double)(end.QuadPart - start.QuadPart) * 1000 / n / freq.QuadPart);
        }
    }
    discard_frame();
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    return 0;
}
