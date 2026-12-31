// Run the real discovery and packet parser against an in-memory HID device.
// These calls never enumerate or query hardware.
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <cfgmgr32.h>
#include <hidsdi.h>
#include <assert.h>
#include <wchar.h>
#include <stdio.h>
static const WCHAR receiver[] = L"\\\\?\\HID#VID_372E&PID_1026&MI_01";
static const WCHAR usb[] = L"\\\\?\\HID#VID_372E&PID_1029&MI_02";
static BOOL wireless, wired, linked, wiredFails;
static BYTE battery, ack, seq, command, wrongSequence, wrongCollection;
static int requests;

static CONFIGRET sizeMock(ULONG *n, GUID *guid, WCHAR *id, ULONG flags) {
    (void)guid;
    (void)id;
    (void)flags;
    *n = 256;
    return CR_SUCCESS;
}

static CONFIGRET listMock(GUID *g, WCHAR *id, WCHAR *p, ULONG n, ULONG flags) {
    (void)g;
    (void)id;
    (void)n;
    (void)flags;
    if (wireless) {
        wcscpy(p, receiver);
        p += wcslen(p) + 1;
    }
    if (wired) {
        wcscpy(p, usb);
        p += wcslen(p) + 1;
    }
    *p = 0;
    return CR_SUCCESS;
}

static HANDLE openMock(const WCHAR *p) {
    return (HANDLE)(UINT_PTR)(wcscmp(p, usb) == 0 ? 0x1029 : 0x1026);
}

static BOOLEAN attributesMock(HANDLE h, HIDD_ATTRIBUTES *a) {
    a->VendorID = 0x372e;
    a->ProductID = (USHORT)(UINT_PTR)h;
    return TRUE;
}

static NTSTATUS capsMock(HIDP_CAPS *cap) {
    cap->UsagePage = wrongCollection ? 0xff01 : 0xff00;
    cap->Usage = 1;
    cap->FeatureReportByteLength = 64;
    return HIDP_STATUS_SUCCESS;
}

static BOOLEAN requestMock(HANDLE h, BYTE *p, DWORD length) {
    assert(length == 64 && p[0] == 3 && p[2] == 0x50);
    BYTE checksum = 0;
    for (int i = 2; i < 64; i++)
        checksum += p[i];
    assert(checksum == p[1]);
    command = p[5];
    seq = p[4];
    requests++;
    assert((command == 0x47 && p[6] == 0 && (UINT_PTR)h == 0x1026) || (command == 0x4f && p[6] == 0x81));
    return !(wiredFails && (UINT_PTR)h == 0x1029);
}

static BOOLEAN responseMock(BYTE *r) {
    r[0] = 3;
    r[1] = 0x50;
    r[2] = ack;
    r[3] = command == 0x47 ? 1 : 11;
    r[4] = seq + wrongSequence;
    r[5] = 1;
    r[6] = command == 0x47 ? linked : battery;
    return TRUE;
}

// Virtual timer queue for the real message handler. Deliver query results to a
// private message-only window, without creating a tray icon or touching HID.
static UINT timers[32], arms[32];
static BOOL failRegistration;

static BOOL notify_mock(DWORD op, NOTIFYICONDATAW *note) {
    (void)op;
    (void)note;
    return TRUE;
}

static UINT_PTR set_timer_mock(UINT_PTR id, UINT delay) {
    assert(id < ARRAYSIZE(timers));
    timers[id] = delay;
    arms[id]++;
    return id;
}

static BOOL kill_timer_mock(UINT_PTR id) {
    assert(id < ARRAYSIZE(timers));
    BOOL active = timers[id] != 0;
    timers[id] = 0;
    return active;
}

static HANDLE run_worker(LPTHREAD_START_ROUTINE entry, void *ctx) {
    entry(ctx);
    return (HANDLE)1;
}

static UINT header_mock(HRAWINPUT input, UINT kind, RAWINPUTHEADER *header) {
    assert(kind == RID_HEADER);
    header->dwType = RIM_TYPEMOUSE;
    header->hDevice = (HANDLE)input;
    return sizeof *header;
}

static UINT source_mock(HANDLE device, WCHAR *name) {
    wcscpy(name, device == (HANDLE)1 ? receiver : L"\\\\?\\HID#VID_1234&PID_5678#1");
    return (UINT)wcslen(name);
}

#define CM_Get_Device_Interface_List_SizeW sizeMock
#define CM_Get_Device_Interface_ListW listMock
#define HidD_GetHidGuid(g) ((void)(g))
#define CreateFileW(path, ...) openMock(path)
#define CloseHandle(h) ((void)(h))
#define HidD_GetAttributes attributesMock
#define HidD_GetPreparsedData(h, p) ((*(p) = NULL), TRUE)
#define HidP_GetCaps(d, c) capsMock(c)
#define HidD_FreePreparsedData(p) ((void)(p))
#define HidD_SetFeature requestMock
#define HidD_GetFeature(h, p, n) responseMock(p)
#define Sleep(ms) ((void)(ms))
#define SetTimer(h, id, ms, fn) ((void)(h), set_timer_mock((id), (ms)))
#define KillTimer(h, id) ((void)(h), kill_timer_mock(id))
#define CreateThread(a, b, c, d, e, f) run_worker(c, d)
#define RegisterRawInputDevices(d, n, sz) ((void)(d), !failRegistration)
#define GetRawInputData(h, t, data, len, size) ((void)(len), header_mock(h, t, data))
#define GetRawInputDeviceInfoW(h, cmd, name, len) ((void)(len), source_mock(h, name))
#define Shell_NotifyIconW notify_mock
#include "mousecell.c"

static void deliver_query(void) {
    MSG m;
    assert(busy);
    assert(PeekMessageW(&m, window, WM_READING, WM_READING, PM_REMOVE));
    handler(window, WM_READING, m.wParam, m.lParam);
    assert(!busy && !pending);
}

static void test_sleep_schedule(void) {
    window = CreateWindowW(L"STATIC", NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    assert(window);
    wrongCollection = FALSE;
    wireless = TRUE;
    wired = FALSE;
    linked = FALSE;
    requests = 0;
    battery = 65;
    speed = 2;
    set_poll(window, FALSE);
    assert(timers[POLL] == 180000 && !timers[SLEEP_POLL]);
    handler(window, WM_TIMER, POLL, 0);
    deliver_query();
    assert(sleeping && wakeArmed && timers[SLEEP_POLL] == 1800000 && !timers[POLL]);
    assert(requests == 1 && command == 0x47 && !timers[CHECK_CHANGE] && !timers[CONFIRM_BATTERY]);
    for (int i = 0; i < 20; i++)
        handler(window, WM_TIMER, POLL, 0); // stale messages
    handler(window, WM_INPUT, 0, 2);        // unrelated pointing device
    assert(wakeArmed && !wakePending && requests == 1);
    for (int i = 0; i < 2; i++) {
        handler(window, WM_TIMER, SLEEP_POLL, 0);
        deliver_query();
        assert(command == 0x47 && sleeping && wakeArmed && !timers[POLL]);
    }
    assert(requests == 3 && arms[SLEEP_POLL] == 1);
    handler(window, WM_INPUT, 0, 1);
    for (int i = 0; i < 500; i++)
        handler(window, WM_INPUT, 0, 1);
    assert(!wakeArmed && wakePending && timers[WAKE_CHECK] == 550 && arms[WAKE_CHECK] == 1);
    handler(window, WM_TIMER, WAKE_CHECK, 0);
    deliver_query();
    assert(requests == 4 && sleeping && wakeArmed && !timers[WAKE_CHECK]);
    linked = TRUE;
    handler(window, WM_INPUT, 0, 1);
    handler(window, WM_TIMER, WAKE_CHECK, 0);
    deliver_query();
    assert(requests == 6 && !sleeping && !wakeArmed && current.level == 65);
    assert(timers[POLL] == 180000 && !timers[SLEEP_POLL]);
    handler(window, WM_TIMER, SLEEP_POLL, 0);
    handler(window, WM_TIMER, WAKE_CHECK, 0);
    assert(!busy && requests == 6);
    for (speed = 0; speed < 3; speed++) {
        linked = FALSE;
        handler(window, WM_TIMER, POLL, 0);
        deliver_query();
        assert(sleeping && !timers[POLL] && timers[SLEEP_POLL] == 1800000);
        linked = TRUE;
        handler(window, WM_TIMER, SLEEP_POLL, 0);
        deliver_query();
        assert(!sleeping && timers[POLL] == 1000u * intervals[speed] && !timers[SLEEP_POLL]);
    }
    speed = 2;
    linked = FALSE;
    failRegistration = TRUE;
    refresh();
    deliver_query();
    assert(sleeping && !wakeArmed && timers[RETRY_WAKE] && !timers[POLL]);
    int before = requests;
    failRegistration = FALSE;
    handler(window, WM_TIMER, RETRY_WAKE, 0);
    assert(wakeArmed && !timers[RETRY_WAKE] && requests == before);
    handler(window, WM_INPUT, 0, 1);
    wired = TRUE;
    battery = 0x80 | 70;
    handler(window, WM_DEVICECHANGE, 7, 0);
    assert(timers[RECHECK] == 1100);
    handler(window, WM_TIMER, RECHECK, 0);
    deliver_query();
    assert(!wakePending && !sleeping && current.pid == WIRE && current.charging && timers[POLL] == 180000);
    wired = FALSE;
    linked = FALSE;
    refresh();
    deliver_query();
    assert(sleeping && !timers[POLL]);
    linked = TRUE;
    battery = 67;
    change_setting(CMD_REFRESH, (POINT){0, 0});
    deliver_query();
    assert(!sleeping && current.level == 67 && timers[POLL] == 180000);
    linked = FALSE;
    refresh();
    deliver_query();
    linked = TRUE;
    handler(window, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
    assert(timers[RECHECK] == 1300);
    handler(window, WM_TIMER, RECHECK, 0);
    deliver_query();
    assert(!sleeping && timers[POLL] == 180000);
    linked = FALSE;
    refresh();
    deliver_query();
    wireless = FALSE;
    refresh();
    deliver_query();
    assert(!sleeping && !wakeArmed && timers[POLL] == 180000);
    stop_polling(window);
    for (size_t i = 0; i < ARRAYSIZE(timers); i++)
        assert(!timers[i]);
    if (icon.hIcon)
        DestroyIcon(icon.hIcon);
    DestroyWindow(window);
    puts("PASS: sleep scheduler, 2 x 30 min link only, source filtering, wake/rearm, all rates, registration "
         "retry, USB, manual refresh, resume and teardown");
}

int main(void) {
    Reading r = read_mouse();
    assert(!r.pid && r.level < 0 && requests == 0);
    wireless = TRUE;
    linked = TRUE;
    battery = 72;
    r = read_mouse();
    assert(r.pid == RECEIVER && r.level == 72 && !r.charging && requests == 2);
    wired = TRUE;
    battery = 0x80 | 73;
    r = read_mouse();
    assert(r.pid == WIRE && r.level == 73 && r.charging && requests == 3);
    wiredFails = TRUE;
    r = read_mouse();
    assert(r.pid == RECEIVER && r.level == 73);
    wireless = FALSE;
    wiredFails = FALSE;
    battery = 0;
    r = read_mouse();
    assert(r.pid == WIRE && r.level == 0);
    battery = 101;
    assert(read_mouse().level < 0);
    battery = 89;
    ack = 2;
    assert(read_mouse().level < 0);
    ack = 0;
    wrongSequence = 1;
    assert(read_mouse().level < 0);
    wrongSequence = 0;
    wired = FALSE;
    wireless = TRUE;
    linked = FALSE;
    r = read_mouse();
    assert(r.pid == RECEIVER && r.level == -2);
    wrongCollection = 1;
    requests = 0;
    r = read_mouse();
    assert(!r.pid && requests == 0);
    puts("PASS: receiver, USB precedence, fallback, unplug, sleep, zero, invalid status, invalid sequence "
         "and collection");
    test_sleep_schedule();
    return 0;
}
