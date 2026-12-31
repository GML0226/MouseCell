#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static HWND foreground_test;
#define GetForegroundWindow() (foreground_test)
#include "mousecell.c"
#include <assert.h>
#include "widget_preview.h"
#include "tray_preview.h"
#include "dock_tests.h"
#include "render_tests.h"

static void expect_reading(BatteryState *s, ULONGLONG ms, int pid, int pct, int charging, int shown,
                           BOOL alert) {
    BOOL full = !alert;
    Reading r = display_reading(s, (Reading){pid, pct, charging}, ms, &full);
    assert(r.pid == pid && r.level == shown && r.charging == charging && full == alert);
    if (charging && (shown >= 0 || shown == VERIFYING))
        assert(!wcscmp(power_label(r), L"充电中"));
}

static void check_charge(void) {
    BatteryState radio = {0};
    expect_reading(&radio, 0, RECEIVER, 63, 0, 63, FALSE);
    expect_reading(&radio, 8300, RECEIVER, 65, 0, 63, FALSE);
    assert(radio.candidate == 65);
    expect_reading(&radio, 8400, RECEIVER, 65, 0, 63, FALSE);
    expect_reading(&radio, 16400, RECEIVER, 63, 0, 63, FALSE);
    assert(!radio.candidate);
    expect_reading(&radio, 20000, RECEIVER, 65, 0, 63, FALSE);
    expect_reading(&radio, 28000, RECEIVER, 65, 0, 65, FALSE);
    assert(!radio.candidate);
    expect_reading(&radio, 29000, RECEIVER, 63, 0, 65, FALSE);
    expect_reading(&radio, 30000, RECEIVER, 64, 0, 65, FALSE);
    expect_reading(&radio, 30100, RECEIVER, 20, 0, 20, FALSE);
    expect_reading(&radio, 30200, RECEIVER, 22, 0, 20, FALSE);
    expect_reading(&radio, 30300, RECEIVER, 22, 1, 22, FALSE);
    expect_reading(&radio, 30400, RECEIVER, 23, 0, 23, FALSE);
    expect_reading(&radio, 30500, RECEIVER, 25, 0, 23, FALSE);
    expect_reading(&radio, 30600, RECEIVER, -2, 0, -2, FALSE);
    expect_reading(&radio, 30900, RECEIVER, 25, 0, 25, FALSE);
    radio = (BatteryState){0};
    expect_reading(&radio, 0, RECEIVER, 65, 0, 65, FALSE);
    expect_reading(&radio, 1000, RECEIVER, 63, 0, 65, FALSE);
    assert(radio.candidate == 63);
    expect_reading(&radio, 9000, RECEIVER, 65, 0, 65, FALSE);
    assert(!radio.candidate);
    expect_reading(&radio, 10000, RECEIVER, 63, 0, 65, FALSE);
    expect_reading(&radio, 17999, RECEIVER, 63, 0, 65, FALSE);
    expect_reading(&radio, 18000, RECEIVER, 63, 0, 63, FALSE);
    assert(!radio.candidate);
    expect_reading(&radio, 19000, RECEIVER, 60, 0, 63, FALSE);
    expect_reading(&radio, 27000, RECEIVER, 64, 0, 63, FALSE);
    assert(!radio.candidate);
    expect_reading(&radio, 28000, RECEIVER, 62, 0, 63, FALSE);
    expect_reading(&radio, 36000, RECEIVER, 61, 0, 61, FALSE);
    expect_reading(&radio, 37000, RECEIVER, 57, 0, 57, FALSE);
    expect_reading(&radio, 38000, RECEIVER, 56, 0, 57, FALSE);
    expect_reading(&radio, 39000, WIRE, 55, 1, 55, FALSE);
    assert(!radio.candidate);
    expect_reading(&radio, 40000, RECEIVER, 54, 0, 54, FALSE);
    expect_reading(&radio, 350000, RECEIVER, 53, 0, 53, FALSE);
    expect_reading(&radio, 351000, RECEIVER, 22, 0, 22, FALSE);
    expect_reading(&radio, 352000, RECEIVER, 21, 0, 22, FALSE);
    expect_reading(&radio, 353000, RECEIVER, 20, 0, 20, FALSE);
    expect_reading(&radio, 354000, RECEIVER, 12, 0, 12, FALSE);
    expect_reading(&radio, 355000, RECEIVER, 10, 0, 10, FALSE);
    expect_reading(&radio, 356000, RECEIVER, 2, 0, 2, FALSE);
    expect_reading(&radio, 357000, RECEIVER, 0, 0, 0, FALSE);
    assert(!radio.candidate);
    puts("PASS: symmetric 65/63, reversals, immediate 20/10/0, stale data, power and wake");
    const int paths[] = {WIRE, RECEIVER};
    for (int k = 0; k < 2; k++) {
        int pid = paths[k];
        BatteryState s = {0};
        expect_reading(&s, 0, RECEIVER, 64, 0, 64, FALSE);
        expect_reading(&s, 1000, pid, 86, 1, VERIFYING, FALSE);
        expect_reading(&s, 2000, pid, 100, 1, VERIFYING, FALSE);
        for (int i = 0; i < 100; i++)
            expect_reading(&s, 3000 + i, pid, 100, 1, VERIFYING, FALSE);
        expect_reading(&s, 34000, pid, 100, 0, VERIFYING, FALSE);
        expect_reading(&s, 70000, pid, 100, 0, VERIFYING, FALSE);
        expect_reading(&s, 71000, RECEIVER, 65, 0, 65, FALSE);
        s = (BatteryState){0};
        expect_reading(&s, 0, pid, 98, 1, 98, FALSE);
        expect_reading(&s, 60000, pid, 99, 1, 99, FALSE);
        expect_reading(&s, 120000, pid, 100, 1, VERIFYING, FALSE);
        expect_reading(&s, 900000, pid, 100, 1, VERIFYING, FALSE);
        expect_reading(&s, 910000, pid, 100, 0, VERIFYING, FALSE);
        expect_reading(&s, 939999, pid, 100, 0, VERIFYING, FALSE);
        expect_reading(&s, 940000, pid, 100, 0, 100, TRUE);
        expect_reading(&s, 970000, pid, 100, 0, 100, FALSE);
        expect_reading(&s, 980000, pid, 100, 1, VERIFYING, FALSE);
        expect_reading(&s, 990000, pid, 100, 0, VERIFYING, FALSE);
        expect_reading(&s, 1030000, pid, 100, 0, 100, FALSE);
    }
    BatteryState s = {0};
    expect_reading(&s, 0, RECEIVER, 64, 0, 64, FALSE);
    expect_reading(&s, 1200, WIRE, 85, 0, VERIFYING, FALSE);
    expect_reading(&s, 301000, WIRE, 100, 0, VERIFYING, FALSE);
    expect_reading(&s, 601000, WIRE, 100, 0, VERIFYING, FALSE);
    expect_reading(&s, 605000, RECEIVER, 70, 0, 70, FALSE);
    expect_reading(&s, 605100, WIRE, 89, 1, VERIFYING, FALSE);
    expect_reading(&s, 606000, WIRE, 100, 0, VERIFYING, FALSE);
    expect_reading(&s, 1000000, WIRE, 100, 0, VERIFYING, FALSE);
    expect_reading(&s, 1060000, WIRE, 100, 0, VERIFYING, FALSE);
    expect_reading(&s, 1065000, RECEIVER, 72, 0, 72, FALSE);
    s = (BatteryState){0};
    expect_reading(&s, 0, WIRE, 100, 0, VERIFYING, FALSE);
    expect_reading(&s, 90000, WIRE, 100, 0, 100, FALSE);
    expect_reading(&s, 120000, WIRE, 99, 1, 99, FALSE);
    expect_reading(&s, 125000, WIRE, 100, 0, VERIFYING, FALSE);
    expect_reading(&s, 180000, RECEIVER, 100, 0, VERIFYING, FALSE);
    expect_reading(&s, 240000, RECEIVER, -2, 0, -2, FALSE);
    expect_reading(&s, 300000, RECEIVER, 100, 0, VERIFYING, FALSE);
    expect_reading(&s, 360000, RECEIVER, 100, 0, 100, FALSE);
    expect_reading(&s, 365000, RECEIVER, 99, 0, 100, FALSE);
    expect_reading(&s, 373000, RECEIVER, 100, 0, 100, FALSE);
    assert(!s.candidate);
    expect_reading(&s, 400000, RECEIVER, 0, 0, 0, FALSE);
    puts("PASS: charging spikes, 100 while charging, timed full, cold start, no flag, unplug and sleep");
}

// Use a private message window, without creating any mouse input.
static void check_wake(void) {
    HWND h = CreateWindowW(L"STATIC", NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    assert(h);
    Reading sleep = {RECEIVER, -2, 0}, awake = {RECEIVER, 64, 0};
    set_poll(h, FALSE);
    assert(mouse_path(L"\\\\?\\hid#vid_372e&pid_1026&mi_00#1"));
    assert(mouse_path(L"\\\\?\\HID#VID_372E&PID_1029#2"));
    assert(!mouse_path(L"\\\\?\\HID#VID_372E&PID_10260&MI_01"));
    assert(!mouse_path(L"\\\\?\\HID#VID_0001&PID_1026&MI_01"));
    assert(!mouse_path(L""));
    update_wake(h, awake);
    assert(!wakeArmed);
    update_wake(h, (Reading){0, -1, 0});
    assert(!wakeArmed);
    update_wake(h, sleep);
    assert(sleeping && wakeArmed && !KillTimer(h, POLL));
    RAWINPUTDEVICE d[2];
    UINT count = 2;
    assert(GetRegisteredRawInputDevices(d, &count, sizeof *d) == 1);
    assert(d[0].hwndTarget == h && d[0].usUsagePage == 1 && d[0].usUsage == 2 &&
           d[0].dwFlags == RIDEV_INPUTSINK);
    on_mouse_input(h);
    assert(!wakeArmed && wakePending);
    count = 2;
    assert(GetRegisteredRawInputDevices(d, &count, sizeof *d) == 0);
    for (int i = 0; i < 500; i++) {
        on_mouse_input(h);
        update_wake(h, sleep);
    }
    assert(!wakeArmed && wakePending && KillTimer(h, WAKE_CHECK));
    update_wake(h, awake);
    assert(!sleeping && !wakePending && !KillTimer(h, SLEEP_POLL));
    update_wake(h, sleep);
    assert(wakeArmed);
    on_mouse_input(h);
    update_wake(h, (Reading){WIRE, 50, 1});
    assert(!wakeArmed && !wakePending && !sleeping);
    assert(!KillTimer(h, WAKE_CHECK));
    update_wake(h, sleep);
    assert(wakeArmed);
    update_wake(h, (Reading){0, -1, 0});
    assert(!wakeArmed && !sleeping && KillTimer(h, POLL));
    update_wake(h, sleep);
    assert(KillTimer(h, SLEEP_POLL));
    stop_polling(h);
    assert(!wakeArmed && !wakePending && !sleeping);
    BatteryState s = {0};
    BOOL full;
    Reading hundred = {WIRE, 100, 0};
    Reading r = display_reading(&s, hundred, 123, &full);
    confirm_timer(h, &s, r, 123);
    assert(KillTimer(h, CONFIRM_BATTERY));
    r = display_reading(&s, hundred, 222, &full);
    confirm_timer(h, &s, r, 222);
    assert(!KillTimer(h, CONFIRM_BATTERY));
    r = display_reading(&s, awake, 555, &full);
    confirm_timer(h, &s, r, 555);
    assert(!KillTimer(h, CONFIRM_BATTERY));
    r = display_reading(&s, (Reading){RECEIVER, 62, 0}, 600, &full);
    confirm_timer(h, &s, r, 600);
    assert(KillTimer(h, CHECK_CHANGE));
    r = display_reading(&s, (Reading){RECEIVER, 62, 0}, 700, &full);
    confirm_timer(h, &s, r, 700);
    assert(!KillTimer(h, CHECK_CHANGE));
    r = display_reading(&s, awake, 800, &full);
    confirm_timer(h, &s, r, 800);
    assert(!s.candidate);
    r = display_reading(&s, (Reading){RECEIVER, 62, 0}, 900, &full);
    confirm_timer(h, &s, r, 900);
    r = display_reading(&s, awake, 1000, &full);
    confirm_timer(h, &s, r, 1000);
    assert(!KillTimer(h, CHECK_CHANGE));
    DestroyWindow(h);
    puts("PASS: native sleep-only mouse registration, one recheck, no rearm loop, USB and removal");
}

static void check_preferences(void) {
    DWORD saved = widgetMode, saveDock = docked, saveStyle = graphic, saveBG = backdrop, saveSpeed = speed;
    widgetMode = 2;
    docked = 1;
    graphic = 1;
    speed = 2;
    backdrop = 3;
    assert(preference_selected(CMD_DOCK) && preference_selected(CMD_CLEAR));
    for (size_t i = 0; i < ARRAYSIZE(prefs); i++) {
        const Preference *r = prefs + i;
        int selected = 0;
        for (int j = 0; j < r->count; j++) {
            int x = ROW_X + (2 * j + 1) * ROW_W / (2 * r->count);
            assert(preference_hit(x, r->y) == r->cmd[j]);
            selected += !!preference_selected(r->cmd[j]);
        }
        if (r->count > 1)
            assert(selected == 1);
    }
    assert(preference_hit(291, 27) == CMD_DONE && preference_hit(280, 63) == CMD_RESET);
    widgetMode = 0;
    assert(preference_selected(CMD_OFF) && !preference_hit(130, 137) && !preference_hit(280, 63));
    assert(step_preference(CMD_OFF, FALSE) == CMD_NUM && step_preference(CMD_NUM, TRUE) == CMD_OFF);
    widgetMode = 2;
    const int w = 507, h = 714;
    HDC dc = CreateCompatibleDC(NULL);
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = w * 2,
                                   .biHeight = -h,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB,
                                   .biSizeImage = 8 * w * h}};
    void *data;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &data, NULL, 0);
    assert(bmp);
    HGDIOBJ old = SelectObject(dc, bmp);
    for (int i = 0; i < 2; i++) {
        SetViewportOrgEx(dc, w * i, 0, NULL);
        draw_settings(dc, w, h, i, 0, 0);
    }
    GdiFlush();
    BITMAPFILEHEADER hdr = {.bfType = 0x4d42,
                            .bfOffBits = sizeof hdr + sizeof bi.bmiHeader,
                            .bfSize = sizeof hdr + sizeof bi.bmiHeader + 8 * w * h};
    FILE *fp = fopen("settings.bmp", "wb");
    assert(fp);
    fwrite(&hdr, sizeof hdr, 1, fp);
    fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, fp);
    fwrite(data, 8 * w * h, 1, fp);
    fclose(fp);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    widgetMode = saved;
    docked = saveDock;
    graphic = saveStyle;
    backdrop = saveBG;
    speed = saveSpeed;
    puts("PASS: settings selection, keyboard order and disabled controls");
}

static void preview(int dpi) {
    int w = MulDiv(PW, dpi, 96), h = MulDiv(PH, dpi, 96);
    HDC dc = CreateCompatibleDC(NULL);
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = w * 2,
                                   .biHeight = -h * 2,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB,
                                   .biSizeImage = 16 * w * h}};
    void *data;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &data, NULL, 0);
    assert(bmp);
    HGDIOBJ old = SelectObject(dc, bmp);
    Reading samples[] = {{RECEIVER, 100, 0}, {RECEIVER, 16, 0}, {WIRE, 76, 1}, {WIRE, VERIFYING, 1}};
    sampled = (SYSTEMTIME){.wYear = 2026, .wHour = 14, .wMinute = 28, .wSecond = 35};
    for (int i = 0; i < 4; i++) {
        current = samples[i];
        SetViewportOrgEx(dc, (i % 2) * w, (i / 2) * h, NULL);
        render_panel(dc, w, h, i == 1 || i == 3, 0);
    }
    GdiFlush();
    BITMAPFILEHEADER hdr = {.bfType = 0x4d42,
                            .bfOffBits = sizeof hdr + sizeof bi.bmiHeader,
                            .bfSize = sizeof hdr + sizeof bi.bmiHeader + 16 * w * h};
    char name[64];
    snprintf(name, sizeof name, "preview%d.bmp", dpi);
    FILE *fp = fopen(name, "wb");
    assert(fp);
    fwrite(&hdr, sizeof hdr, 1, fp);
    fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, fp);
    fwrite(data, 16 * w * h, 1, fp);
    fclose(fp);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "--geometry"))
        return geometry_source(argv[2]);
    // Write previews next to the test executable, even when run from the repository root.
    WCHAR path[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    assert(length && length < ARRAYSIZE(path));
    WCHAR *name = wcsrchr(path, L'\\');
    assert(name);
    *name = 0;
    assert(SetCurrentDirectoryW(path));
    const DWORD *model = model_pixels();
    assert(model && !(model[0] >> 24) && (model[MODEL_H / 2 * MODEL_W + MODEL_W / 2] >> 24) > 240);
    check_layout();
    check_charge();
    check_wake();
    check_preferences();
    if (argc > 1 && !strcmp(argv[1], "--windows")) {
        check_native_occlusion();
        check_event_delivery();
    }
    Reading sequence[] = {{RECEIVER, 100, 0}, {RECEIVER, 91, 0}, {RECEIVER, 20, 0}, {RECEIVER, 20, 0},
                          {0, -1, 0},         {RECEIVER, 19, 0}, {RECEIVER, 10, 0}, {RECEIVER, 0, 0},
                          {WIRE, 4, 1},       {WIRE, 99, 1},     {WIRE, 100, 0},    {WIRE, VERIFYING, 1},
                          {RECEIVER, 21, 0},  {RECEIVER, 18, 0}};
    int expected[] = {0, 0, 20, 0, 0, 0, 10, 0, 0, 0, 0, 0, 0, 20};
    for (size_t i = 0; i < sizeof sequence / sizeof *sequence; i++)
        assert(low_event(sequence[i]) == expected[i]);
    for (graphic = 0; graphic < 3; graphic++)
        for (int j = -1; j <= 100; j++) {
            current.level = j;
            HICON h = draw_icon();
            assert(h);
            DestroyIcon(h);
        }
    puts("PASS: alert transitions and all three icon styles");
    preview(96);
    preview(144);
    widget_preview();
    tray_preview();
    if (argc > 1 && !strcmp(argv[1], "--device")) {
        Reading r = read_mouse();
        printf("PID=%04X level=%d charging=%d\n", r.pid, r.level, r.charging);
        return r.level < 0;
    }
    check_rendering();
    return 0;
}
