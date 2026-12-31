#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cfgmgr32.h>
#include <hidsdi.h>
#include <windowsx.h>
#include <imm.h>
#include <math.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

enum { RECEIVER = 0x1026, WIRE = 0x1029, REPORT_LEN = 64 };

typedef struct {
    int pid, level, charging;
} Reading;

#include "battery.h"

// The only two requests are link status and device basics. No settings reports.
static int exchange(HANDLE h, int basics) {
    BYTE request[REPORT_LEN] = {3, 0, 0x50, 0, 2, 0, 0};
    // Distinguish the battery reply from the preceding link response.
    request[4] = basics ? 2 : 1;
    request[5] = basics ? 0x4f : 0x47;
    request[6] = basics ? 0x81 : 0;
    for (int i = 2; i < REPORT_LEN; i++)
        request[1] += request[i];
    if (!HidD_SetFeature(h, request, sizeof request))
        return -1;
    for (int i = 0; i < 4; i++) {
        Sleep(15);
        BYTE r[REPORT_LEN] = {3};
        if (HidD_GetFeature(h, r, sizeof r) && r[0] == 3 && r[1] == 0x50 && r[2] == 0 && r[3] >= 1 &&
            r[3] <= REPORT_LEN - 6 && r[4] == request[4]) {
            if (basics && r[5] == 1 && (r[6] & 127) <= 100)
                return r[6];
            if (!basics && r[6] <= 1)
                return r[6];
        }
    }
    return -1;
}

static BOOL matches(HANDLE h, int pid) {
    HIDD_ATTRIBUTES id = {.Size = sizeof id};
    if (!HidD_GetAttributes(h, &id) || id.VendorID != 0x372e || id.ProductID != pid)
        return FALSE;
    PHIDP_PREPARSED_DATA data;
    if (!HidD_GetPreparsedData(h, &data))
        return FALSE;
    HIDP_CAPS cap;
    BOOL ok = HidP_GetCaps(data, &cap) == HIDP_STATUS_SUCCESS;
    HidD_FreePreparsedData(data);
#ifdef PROBE
    if (ok)
        printf("PID %04X collection %04X:%04X report size %u\n", pid, cap.UsagePage, cap.Usage,
               cap.FeatureReportByteLength);
#endif
    return ok && cap.UsagePage == 0xff00 && cap.Usage == 1 && cap.FeatureReportByteLength == REPORT_LEN;
}

static Reading read_mouse(void) {
    Reading result = {0, -1, 0};
    GUID guid;
    HidD_GetHidGuid(&guid);
    ULONG count = 0;
    if (CM_Get_Device_Interface_List_SizeW(&count, &guid, NULL, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) !=
            CR_SUCCESS ||
        count < 2)
        return result;
    WCHAR *list = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)count * sizeof(WCHAR));
    if (!list)
        return result;
    if (CM_Get_Device_Interface_ListW(&guid, NULL, list, count, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) ==
        CR_SUCCESS) {
        // Prefer USB when the receiver is still plugged in.
        const int ids[] = {WIRE, RECEIVER};
        for (int i = 0; i < 2 && result.level < 0; i++) {
            const WCHAR *prefix = i ? L"\\\\?\\hid#vid_372e&pid_1026" : L"\\\\?\\hid#vid_372e&pid_1029";
            for (const WCHAR *p = list; *p; p += wcslen(p) + 1) {
                if (_wcsnicmp(p, prefix, wcslen(prefix)))
                    continue;
                HANDLE h = CreateFileW(p, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                       NULL, OPEN_EXISTING, 0, NULL);
                if (h == INVALID_HANDLE_VALUE)
                    continue;
                if (!matches(h, ids[i])) {
                    CloseHandle(h);
                    continue;
                }
                result.pid = ids[i];
                int link = i ? exchange(h, 0) : 1;
                int status = link == 1 ? exchange(h, 1) : -1;
                CloseHandle(h);
                if (status >= 0) {
                    result.level = status & 127;
                    result.charging = status >> 7;
                } else if (link == 0)
                    result.level = -2;
                break;
            }
        }
    }
    HeapFree(GetProcessHeap(), 0, list);
    return result;
}

enum {
    WM_TRAY = WM_APP + 1,
    WM_READING,
    WM_SHOWCARD,
    WM_UPDATE_VISIBILITY,
    POLL = 1,
    RECHECK,
    RETRY_TRAY,
    CHECK_FULL,
    CONFIRM_BATTERY,
    CHECK_CHANGE,
    SETTLE_WINDOW,
    SLEEP_POLL,
    WAKE_CHECK,
    RETRY_WAKE,
    CMD_REFRESH = 101,
    CMD_QUIT,
    CMD_LOW,
    CMD_FULL,
    CMD_START,
    CMD_OPEN,
    CMD_NUM,
    CMD_PIC,
    CMD_RING,
    CMD_OFF,
    CMD_MINI,
    CMD_WIDE,
    CMD_RESET,
    CMD_FAST = 120,
    CMD_NORMAL,
    CMD_SLOW,
    CMD_DOCK,
    CMD_FREE,
    CMD_AUTO,
    CMD_TINT,
    CMD_SOLID,
    CMD_CLEAR,
    CMD_CLASSIC,
    CMD_GLASS,
    CMD_SETTINGS,
    CMD_DONE
};

static HWND window, card;
static NOTIFYICONDATAW icon;
static Reading current = {0, -1, 0};
static BOOL busy, installed, pending, menuOpen;
static UINT taskbarCreated;
static SYSTEMTIME sampled;
static int hover, focusSetting;
static BOOL settingsOpen, fromDetails, startEnabled;
static DWORD preferredMode = 2;
static POINT cardAnchor;
static ULONGLONG lastTick;
static const WCHAR key[] = L"Software\\MouseCell",
                   runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR cls[] = L"MouseCell_S9Pro_Test_v1", panelCls[] = L"MouseCell_S9Panel";
static const int intervals[] = {30, 60, 180};
static DWORD glassTheme = 1;
static DWORD speed = 1, lowAlert = 1, fullAlert = 1, graphic = 0;
#include "panel.h"
#include "ring.h"
#include "panel_window.h"

static DWORD setting(const WCHAR *name, DWORD fallback, DWORD limit) {
    DWORD value, size = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, NULL, &value, &size) == ERROR_SUCCESS &&
        value <= limit)
        return value;
    return fallback;
}

static void save(const WCHAR *name, DWORD data) {
    if (RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_DWORD, &data, sizeof data) != ERROR_SUCCESS)
        MessageBoxW(window, L"本次调整已生效，但无法保存设置。", L"MouseCell", MB_ICONWARNING);
}

static BOOL autorun(BOOL toggle) {
    WCHAR value[MAX_PATH + 10], file[MAX_PATH + 1], cmd[MAX_PATH + 10];
    DWORD size = sizeof value;
    if (!GetModuleFileNameW(NULL, file, MAX_PATH))
        return FALSE;
    swprintf(cmd, MAX_PATH + 10, L"\"%ls\"", file);
    BOOL enabled = RegGetValueW(HKEY_CURRENT_USER, runKey, L"MouseCell", RRF_RT_REG_SZ, NULL, value, &size) ==
                       ERROR_SUCCESS &&
                   !lstrcmpiW(value, cmd);
    if (toggle) {
        LONG status = enabled ? RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, L"MouseCell")
                              : RegSetKeyValueW(HKEY_CURRENT_USER, runKey, L"MouseCell", REG_SZ, cmd,
                                                (lstrlenW(cmd) + 1) * sizeof(WCHAR));
        if (status != ERROR_SUCCESS)
            MessageBoxW(window, L"无法修改开机启动选项。", L"MouseCell", MB_ICONWARNING);
    }
    return enabled;
}

static BOOL light_theme(BOOL app) {
    DWORD light = app, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 app ? L"AppsUseLightTheme" : L"SystemUsesLightTheme", RRF_RT_REG_DWORD, NULL, &light, &size);
    return light != 0;
}

static int low_event(Reading r) {
    static int band = 0;
    if (r.level < 0 && r.level != VERIFYING)
        return 0;
    if (r.level > 23 || powered(r))
        band = 0;
    if (!powered(r) && r.level >= 0 && r.level <= 20) {
        int next = r.level <= 10 ? 2 : 1;
        if (next > band) {
            band = next;
            return next == 2 ? 10 : 20;
        }
    }
    return 0;
}

static void notify(int event) {
    if (!installed || !event || !(event == 100 ? fullAlert : lowAlert))
        return;
    NOTIFYICONDATAW note = icon;
    note.uFlags = NIF_INFO;
    note.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND | NIIF_RESPECT_QUIET_TIME;
    lstrcpyW(note.szInfoTitle, event == 100 ? L"前行者 S9 Pro 已充满" : L"前行者 S9 Pro 电量低");
    if (event == 100)
        lstrcpyW(note.szInfo, L"已连续确认鼠标电量为 100%。");
    else
        swprintf(note.szInfo, 256, L"还剩 %d%% 电量，请及时充电。", current.level);
    Shell_NotifyIconW(NIM_MODIFY, &note);
}

#include "tray.h"

static void publish(BOOL redraw) {
    if (redraw || !icon.hIcon) {
        HICON next = draw_icon();
        if (next) {
            if (icon.hIcon)
                DestroyIcon(icon.hIcon);
            icon.hIcon = next;
        }
    }
    if (batteryState.candidate) {
        swprintf(icon.szTip, 128, L"MouseCell · S9 Pro  |  2.4 GHz\n%d%%  ·  正在复核设备读数 %d%%",
                 current.level, batteryState.candidate);
    } else if (current.level == VERIFYING) {
        swprintf(icon.szTip, 128, L"MouseCell · S9 Pro  |  %ls\n%ls  ·  %02u:%02u:%02u",
                 current.pid == WIRE ? L"USB" : L"2.4 GHz",
                 current.charging ? L"充电中，电量待确认" : L"电量待确认", sampled.wHour, sampled.wMinute,
                 sampled.wSecond);
    } else if (current.level < 0) {
        swprintf(icon.szTip, 128, L"MouseCell · S9 Pro\n%ls",
                 current.level == -2 ? L"未连接，请唤醒鼠标"
                 : current.pid       ? L"暂未读到电量"
                                     : L"未找到设备");
    } else {
        swprintf(icon.szTip, 128, L"MouseCell · S9 Pro  |  %ls\n%d%%  %ls  ·  %02u:%02u:%02u",
                 current.pid == WIRE ? L"USB" : L"2.4 GHz", current.level, power_label(current),
                 sampled.wHour, sampled.wMinute, sampled.wSecond);
    }
    if (!installed || !Shell_NotifyIconW(NIM_MODIFY, &icon))
        installed = Shell_NotifyIconW(NIM_ADD, &icon);
    if (!installed)
        SetTimer(window, RETRY_TRAY, 5000, NULL);
    else
        KillTimer(window, RETRY_TRAY);
    SetWindowTextW(window, installed ? icon.szTip : L"MouseCell | tray unavailable");
}

static DWORD WINAPI query(void *ctx) {
    Reading r = read_mouse();
    PostMessageW((HWND)ctx, WM_READING, MAKELONG(r.pid, r.charging), r.level);
    return 0;
}

enum { SLEEP_MS = 30 * 60 * 1000, WAKE_MS = 550 };

static BOOL sleeping, wakeArmed, wakePending;
static HANDLE otherMouse;

static UINT poll_interval(BOOL asleep) {
    return asleep ? SLEEP_MS : 1000u * intervals[speed];
}

// Use distinct timer IDs: KillTimer cannot recall a message already queued.
// Start the replacement first so a timer allocation failure leaves a fallback.
static void set_poll(HWND hwnd, BOOL asleep) {
    if (SetTimer(hwnd, asleep ? SLEEP_POLL : POLL, poll_interval(asleep), NULL)) {
        KillTimer(hwnd, asleep ? POLL : SLEEP_POLL);
        sleeping = asleep;
    }
}

static void watch_next_mouse(HWND hwnd, BOOL enable) {
    if (enable == wakeArmed) {
        KillTimer(hwnd, RETRY_WAKE);
        return;
    }
    RAWINPUTDEVICE d = {1, 2, enable ? RIDEV_INPUTSINK : RIDEV_REMOVE, enable ? hwnd : NULL};
    if (RegisterRawInputDevices(&d, 1, sizeof d)) {
        wakeArmed = enable;
        otherMouse = NULL;
        KillTimer(hwnd, RETRY_WAKE);
    } else
        SetTimer(hwnd, RETRY_WAKE, 30000, NULL); // Only retry registration, no HID I/O.
}

static void update_wake(HWND hwnd, Reading r) {
    // A failed read or a missing receiver is not evidence of mouse sleep.
    BOOL asleep = r.pid == RECEIVER && r.level == -2;
    if (asleep != sleeping)
        set_poll(hwnd, asleep);
    if (!asleep && wakePending) {
        KillTimer(hwnd, WAKE_CHECK);
        wakePending = FALSE;
    }
    watch_next_mouse(hwnd, asleep && !wakePending);
}

static BOOL mouse_path(const WCHAR *path) {
    static const WCHAR prefix[] = L"\\\\?\\HID#VID_372E&PID_";
    size_t n = ARRAYSIZE(prefix) - 1;
    return !_wcsnicmp(path, prefix, n) &&
           (!wcsncmp(path + n, L"1026", 4) || !wcsncmp(path + n, L"1029", 4)) &&
           (path[n + 4] == L'&' || path[n + 4] == L'#');
}

// Read only the device header, never coordinates, wheel or button contents.
static BOOL mouse_source(HRAWINPUT input) {
    RAWINPUTHEADER header;
    UINT len = sizeof header;
    if (GetRawInputData(input, RID_HEADER, &header, &len, sizeof header) != sizeof header ||
        header.dwType != RIM_TYPEMOUSE || !header.hDevice || header.hDevice == otherMouse)
        return FALSE;
    WCHAR name[512] = {0};
    len = ARRAYSIZE(name);
    if (GetRawInputDeviceInfoW(header.hDevice, RIDI_DEVICENAME, name, &len) == (UINT)-1)
        return FALSE;
    if (mouse_path(name))
        return TRUE;
    otherMouse = header.hDevice;
    return FALSE;
}

static void on_mouse_input(HWND hwnd) {
    if (!sleeping || !wakeArmed || wakePending)
        return;
    wakePending = TRUE;
    watch_next_mouse(hwnd, FALSE);
    if (!SetTimer(hwnd, WAKE_CHECK, WAKE_MS, NULL))
        PostMessageW(hwnd, WM_TIMER, WAKE_CHECK, 0);
}

static void stop_polling(HWND hwnd) {
    sleeping = wakePending = FALSE;
    watch_next_mouse(hwnd, FALSE);
    KillTimer(hwnd, POLL);
    KillTimer(hwnd, SLEEP_POLL);
    KillTimer(hwnd, WAKE_CHECK);
    KillTimer(hwnd, RETRY_WAKE);
}

// A single confirmation also covers the three-minute refresh setting.
static void confirm_timer(HWND hwnd, const BatteryState *s, Reading shown, ULONGLONG now) {
    if (!s->candidate)
        KillTimer(hwnd, CHECK_CHANGE);
    else if (s->changeSince == now)
        SetTimer(hwnd, CHECK_CHANGE, CHANGE_CONFIRM_MS + 100, NULL);
    if (!s->checkingFull || shown.level != VERIFYING)
        KillTimer(hwnd, CONFIRM_BATTERY);
    else if (s->fullSince == now)
        SetTimer(hwnd, CONFIRM_BATTERY, FULL_CONFIRM_MS + 150, NULL);
}

static void refresh(void) {
    if (busy) {
        pending = TRUE;
        return;
    }
    HANDLE worker = CreateThread(NULL, 0, query, window, 0, NULL);
    if (worker) {
        busy = TRUE;
        CloseHandle(worker);
    } else if (sleeping && !wakePending)
        watch_next_mouse(window, TRUE);
    if (card && IsWindowVisible(card))
        InvalidateRect(card, NULL, FALSE);
}

static void show_card(POINT pt);

static void close_card(void) {
    settingsOpen = FALSE;
    fromDetails = FALSE;
    focusSetting = 0;
    if (card) {
        HWND closed = card;
        card = NULL;
        hover = 0;
        ShowWindow(closed, SW_HIDE);
        DestroyWindow(closed);
    }
}

#include "widget.h"
#include "preferences.h"
static void change_setting(int choice, POINT pt);

static void show_menu(POINT pt) {
    if (menuOpen)
        return;
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    menuOpen = TRUE;
    AppendMenuW(menu, MF_STRING, CMD_OPEN, L"查看电量");
    AppendMenuW(menu, MF_STRING, CMD_REFRESH, L"立即刷新");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, CMD_SETTINGS, L"设置…");
    AppendMenuW(menu, MF_STRING, CMD_QUIT, L"退出 MouseCell");
    HWND owner = IsWindowVisible(card) ? card : window;
    SetForegroundWindow(owner);
    int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_RIGHTALIGN | TPM_BOTTOMALIGN,
                                pt.x, pt.y, 0, owner, NULL);
    DestroyMenu(menu);
    PostMessageW(owner, WM_NULL, 0, 0);
    menuOpen = FALSE;
    if (owner == card && GetForegroundWindow() != card)
        close_card();
    if (widget)
        widget_visibility();
    change_setting(choice, pt);
}

static void change_setting(int choice, POINT pt) {
    switch (choice) {
        case CMD_OPEN:
            settingsOpen = FALSE;
            fromDetails = FALSE;
            show_card(pt);
            return;
        case CMD_SETTINGS:
            if (settingsOpen)
                return;
            fromDetails = card && IsWindowVisible(card);
            startEnabled = autorun(FALSE);
            settingsOpen = TRUE;
            show_card(fromDetails ? cardAnchor : pt);
            return;
        case CMD_DONE:
            if (!fromDetails)
                close_card();
            else {
                settingsOpen = FALSE;
                fromDetails = FALSE;
                show_card(cardAnchor);
            }
            return;
        case CMD_REFRESH:
            refresh();
            break;
        case CMD_LOW:
            lowAlert = !lowAlert;
            save(L"Low", lowAlert);
            break;
        case CMD_FULL:
            fullAlert = !fullAlert;
            save(L"Full", fullAlert);
            break;
        case CMD_START:
            autorun(TRUE);
            startEnabled = autorun(FALSE);
            break;
        case CMD_NUM:
        case CMD_PIC:
        case CMD_RING:
            graphic = choice - CMD_NUM;
            save(L"BatteryIcon", graphic);
            publish(TRUE);
            break;
        case CMD_OFF:
            set_widget(0);
            save(L"Float", 0);
            break;
        case CMD_MINI:
        case CMD_WIDE:
            preferredMode = choice - CMD_OFF;
            save(L"PreferredFloat", preferredMode);
            set_widget(preferredMode);
            save(L"Float", widgetMode);
            break;
        case CMD_DOCK:
        case CMD_FREE:
            docked = choice == CMD_DOCK;
            save(L"Docked", docked);
            if (!widgetMode)
                save(L"Float", preferredMode);
            set_widget(widgetMode ? widgetMode : preferredMode);
            break;
        case CMD_CLASSIC:
        case CMD_GLASS:
            glassTheme = choice - CMD_CLASSIC;
            save(L"GlassTheme", glassTheme);
            arrange_widget();
            if (card) {
                panel_material(card);
                InvalidateRect(card, NULL, FALSE);
            }
            break;
        case CMD_AUTO:
        case CMD_TINT:
        case CMD_SOLID:
        case CMD_CLEAR:
            backdrop = choice - CMD_AUTO;
            save(L"Backdrop", backdrop);
            arrange_widget();
            break;
        case CMD_RESET:
            if (docked)
                dock_left();
            else {
                save(L"FloatX", 0);
                save(L"FloatY", 0);
            }
            arrange_widget();
            break;
        case CMD_FAST:
        case CMD_NORMAL:
        case CMD_SLOW:
            speed = choice - CMD_FAST;
            save(L"Rate", speed);
            if (!sleeping)
                set_poll(window, FALSE);
            break;
        case CMD_QUIT:
            DestroyWindow(window);
            return;
        default:
            return;
    }
    if (settingsOpen && card) {
        if (!preference_enabled(focusSetting))
            focusSetting = 0;
        if (!preference_enabled(hover))
            hover = 0;
        InvalidateRect(card, NULL, FALSE);
    }
}

static int hit(HWND hwnd, LPARAM lp) {
    RECT r;
    GetClientRect(hwnd, &r);
    int x = MulDiv(GET_X_LPARAM(lp), PW, r.right), y = MulDiv(GET_Y_LPARAM(lp), PH, r.bottom);
    if (settingsOpen)
        return preference_hit(x, MulDiv(GET_Y_LPARAM(lp), SH, r.bottom));
    if (x >= 244 && x <= 324 && y >= 179 && y <= 215)
        return 1;
    if (x >= 282 && x <= 323 && y >= 6 && y <= 46)
        return 2;
    return 0;
}

static LRESULT CALLBACK panel_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            RECT r;
            GetClientRect(hwnd, &r);
            if (settingsOpen)
                draw_settings(dc, r.right, r.bottom, !light_theme(TRUE), hover, focusSetting);
            else
                draw_popup(dc, r.right, r.bottom, !light_theme(TRUE), hover);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_NCDESTROY:
            discard_frame();
            break;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && !menuOpen)
                close_card();
            return 0;
        case WM_CLOSE:
            close_card();
            return 0;
        case WM_KEYDOWN:
            if (settingsOpen && wp != VK_APPS && wp != VK_F10) {
                if (wp == VK_ESCAPE)
                    change_setting(CMD_DONE, cardAnchor);
                else if (wp == VK_RETURN || wp == VK_SPACE) {
                    if (focusSetting)
                        change_setting(focusSetting, cardAnchor);
                } else if (wp == VK_TAB || wp == VK_LEFT || wp == VK_RIGHT || wp == VK_UP || wp == VK_DOWN) {
                    BOOL back = wp == VK_LEFT || wp == VK_UP || (wp == VK_TAB && GetKeyState(VK_SHIFT) < 0);
                    focusSetting = step_preference(focusSetting, back);
                    InvalidateRect(hwnd, NULL, FALSE);
                }
                return 0;
            }
            if (wp == VK_ESCAPE) {
                close_card();
                return 0;
            }
            if (wp == VK_TAB) {
                change_setting(CMD_SETTINGS, cardAnchor);
                return 0;
            }
            if (wp == VK_F5 || wp == VK_RETURN)
                refresh();
            if (wp == VK_APPS || wp == VK_F10) {
                RECT r;
                GetWindowRect(hwnd, &r);
                show_menu((POINT){r.right - 16, r.top + 30});
            }
            return 0;
        case WM_MOUSEMOVE: {
            int target = hit(hwnd, lp);
            if (target != hover) {
                hover = target;
                TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&t);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            SetCursor(LoadCursorW(NULL, target ? IDC_HAND : IDC_ARROW));
            return 0;
        }
        case WM_MOUSELEAVE:
            hover = 0;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP: {
            int target = hit(hwnd, lp);
            if (msg == WM_RBUTTONUP) {
                POINT pt;
                GetCursorPos(&pt);
                show_menu(pt);
            } else if (settingsOpen)
                change_setting(target, cardAnchor);
            else if (target == 2)
                change_setting(CMD_SETTINGS, cardAnchor);
            else if (target == 1)
                refresh();
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void show_card(POINT pt) {
    MONITORINFO mon = {.cbSize = sizeof mon};
    if (!GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mon))
        return;
    if (!card)
        card = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, panelCls, L"MouseCell · S9 Pro", WS_POPUP,
                               pt.x, pt.y, 1, 1, window, NULL, GetModuleHandleW(NULL), NULL);
    if (!card) {
        settingsOpen = FALSE;
        return;
    }
    cardAnchor = pt;
    hover = focusSetting = 0;
    if (!IsWindowVisible(card))
        SetWindowPos(card, NULL, pt.x, pt.y, 1, 1, SWP_NOACTIVATE | SWP_NOZORDER);
    UINT dpi = window_dpi(card);
    int gap = MulDiv(10, dpi, 96), height = settingsOpen ? SH : PH;
    RECT a = mon.rcWork;
    int h = min(MulDiv(height, dpi, 96), a.bottom - a.top - 2 * gap);
    int w = min(MulDiv(PW, dpi, 96), a.right - a.left - 2 * gap);
    if (h < MulDiv(height, dpi, 96))
        w = min(w, MulDiv(h, PW, height));
    int x = pt.x - w / 2, y = pt.y - h - gap;
    if (x + w > a.right - gap)
        x = a.right - gap - w;
    if (x < a.left + gap)
        x = a.left + gap;
    if (y + h > a.bottom - gap)
        y = a.bottom - gap - h;
    if (y < a.top + gap)
        y = a.top + gap;
    int round = 2;
    panel_material(card);
    if (FAILED(DwmSetWindowAttribute(card, 33, &round, sizeof round))) {
        int radius = MulDiv(26, dpi, 96);
        HRGN region = CreateRoundRectRgn(0, 0, w + 1, h + 1, radius, radius);
        if (!SetWindowRgn(card, region, FALSE))
            DeleteObject(region);
    }
    SetWindowPos(card, HWND_TOPMOST, x, y, w, h, SWP_SHOWWINDOW);
    SetForegroundWindow(card);
    InvalidateRect(card, NULL, FALSE);
    if (!settingsOpen &&
        (GetTickCount64() - lastTick >= 5000 || (current.level < 0 && current.level != VERIFYING)))
        refresh();
}

static LRESULT CALLBACK handler(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (taskbarCreated && msg == taskbarCreated) {
        installed = FALSE;
        publish(TRUE);
        find_bar();
        arrange_widget();
        return 0;
    }
    switch (msg) {
        case WM_READING: {
            busy = FALSE;
            Reading raw = {LOWORD(wp), (int)lp, HIWORD(wp)};
            update_wake(hwnd, raw);
            GetLocalTime(&sampled);
            lastTick = GetTickCount64();
            BOOL full;
            Reading next = display_reading(&batteryState, raw, lastTick, &full);
            confirm_timer(hwnd, &batteryState, next, lastTick);
            BOOL redraw =
                current.level != next.level || current.charging != next.charging || current.pid != next.pid;
            current = next;
            publish(redraw);
            if (redraw)
                arrange_widget();
            int event = low_event(current);
            notify(full ? 100 : event);
            if (card && IsWindowVisible(card))
                InvalidateRect(card, NULL, FALSE);
            if (pending) {
                pending = FALSE;
                SetTimer(hwnd, RECHECK, 350, NULL);
            }
            return 0;
        }
        case WM_UPDATE_VISIBILITY:
            check_foreground();
            return 0;
        case WM_INPUT:
            if (wakeArmed && !wakePending && sleeping && mouse_source((HRAWINPUT)lp))
                on_mouse_input(hwnd);
            break;
        case WM_TIMER:
            if (wp == SETTLE_WINDOW) {
                KillTimer(hwnd, SETTLE_WINDOW);
                settling = FALSE;
                if (watching)
                    widget_visibility();
                return 0;
            }
            if (wp == CHECK_CHANGE) {
                KillTimer(hwnd, CHECK_CHANGE);
                if (busy || !batteryState.candidate)
                    return 0;
            }
            if (wp == CHECK_FULL) {
                widget_visibility();
                return 0;
            }
            if (wp == RETRY_TRAY) {
                publish(FALSE);
                return 0;
            }
            if (wp == CONFIRM_BATTERY) {
                KillTimer(hwnd, CONFIRM_BATTERY);
                if (busy || !batteryState.checkingFull || current.level != VERIFYING)
                    return 0;
            }
            if (wp == RETRY_WAKE) {
                KillTimer(hwnd, RETRY_WAKE);
                watch_next_mouse(hwnd, sleeping && !wakePending);
                return 0;
            }
            if (wp == WAKE_CHECK) {
                KillTimer(hwnd, WAKE_CHECK);
                if (!sleeping || !wakePending)
                    return 0;
                wakePending = FALSE;
            } else if (wp == POLL || wp == SLEEP_POLL) {
                if ((wp == SLEEP_POLL) != sleeping || wakePending || busy)
                    return 0;
            } else if (wp != RECHECK && wp != CHECK_CHANGE && wp != CONFIRM_BATTERY)
                return 0;
            if (wp == RECHECK)
                KillTimer(hwnd, RECHECK);
            refresh();
            return 0;
        case WM_DEVICECHANGE:
            if (wp == 0x0007) {
                otherMouse = NULL;
                SetTimer(hwnd, RECHECK, 1100, NULL);
            }
            return TRUE;
        case WM_POWERBROADCAST:
            if (wp == PBT_APMRESUMEAUTOMATIC)
                SetTimer(hwnd, RECHECK, 1300, NULL);
            return TRUE;
        case WM_SETTINGCHANGE:
        case WM_DISPLAYCHANGE:
        case WM_THEMECHANGED:
            if (window) {
                publish(TRUE);
                find_bar();
                arrange_widget();
            }
            if (card && IsWindowVisible(card)) {
                panel_material(card);
                InvalidateRect(card, NULL, FALSE);
            }
            return 0;
        case WM_SHOWCARD:
        case WM_TRAY: {
            POINT pt;
            GetCursorPos(&pt);
            if (msg == WM_SHOWCARD) {
                MONITORINFO m = {.cbSize = sizeof m};
                GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &m);
                pt = (POINT){m.rcWork.right, m.rcWork.bottom};
            }
            if (msg == WM_SHOWCARD || lp == WM_LBUTTONUP || lp == NIN_BALLOONUSERCLICK) {
                if (!IsWindowVisible(card))
                    show_card(pt);
                else if (msg == WM_TRAY)
                    close_card();
            } else if (lp == WM_RBUTTONUP)
                show_menu(pt);
            return 0;
        }
        case WM_DESTROY:
            stop_polling(hwnd);
            set_widget(0);
            Shell_NotifyIconW(NIM_DELETE, &icon);
            if (icon.hIcon)
                DestroyIcon(icon.hIcon);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, LPWSTR args, int show) {
    (void)previous;
    (void)show;
    BOOL quit = !wcscmp(args, L"--quit");
    HANDLE lock = CreateMutexW(NULL, FALSE, L"Local\\MouseCell_S9Pro_Test_v1");
    if (!lock)
        return 1;
    if (quit || GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(cls, NULL);
        if (existing)
            PostMessageW(existing, quit ? WM_CLOSE : WM_SHOWCARD, 0, 0);
        return 0;
    }
    ImmDisableIME(0); // No text entry on this UI thread. Leave other applications alone.
    WNDCLASSW wc = {.lpfnWndProc = handler, .hInstance = instance, .lpszClassName = cls};
    if (!RegisterClassW(&wc))
        return 1;
    wc.lpszClassName = panelCls;
    wc.lpfnWndProc = panel_proc;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.style = CS_DROPSHADOW;
    if (!RegisterClassW(&wc))
        return 1;
    wc.lpszClassName = widgetCls;
    wc.lpfnWndProc = widget_proc;
    wc.style = 0;
    wc.hCursor = LoadCursorW(NULL, IDC_HAND);
    if (!RegisterClassW(&wc))
        return 1;
    window = CreateWindowExW(WS_EX_TOOLWINDOW, cls, L"MouseCell", WS_POPUP, 0, 0, 0, 0, NULL, NULL, instance,
                             NULL);
    if (!window)
        return 1;
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    icon.cbSize = sizeof icon;
    icon.hWnd = window;
    icon.uID = 1;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = WM_TRAY;
    lowAlert = setting(L"Low", 1, 1);
    fullAlert = setting(L"Full", 1, 1);
    speed = setting(L"Rate", 1, 2);
    graphic = setting(L"BatteryIcon", 2, 2);
    glassTheme = setting(L"GlassTheme", 1, 1);
    docked = setting(L"Docked", 1, 1);
    dockX = setting(L"DockX", 8, 65535);
    backdrop = setting(L"Backdrop", 0, 3);
    DWORD mode = setting(L"Float", 2, 2);
    preferredMode = mode ? mode : setting(L"PreferredFloat", 2, 2);
    if (!preferredMode)
        preferredMode = 2;
    set_widget(mode);
    set_poll(window, FALSE);
    refresh();
    if (!wcscmp(args, L"--show"))
        PostMessageW(window, WM_SHOWCARD, 0, 0);
    MSG message;
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    CloseHandle(lock);
    return 0;
}
