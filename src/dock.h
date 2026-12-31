// A separate, non-activating window aligned with a gap in the primary taskbar.
// Never reparent windows into Explorer, change its layout or reserve work area.
typedef struct {
    HWND bar, start, tasks, notify;
    BOOL centered, hasWidgets;
} Taskbar;

typedef struct {
    RECT bar;
    int first, last, tray;
    BOOL centered, widgets;
} BarSpace;

static Taskbar taskbar;
static DWORD docked, dockX, backdrop;
static HWINEVENTHOOK foregroundEvent;
static BOOL dirtyWidget;
static BOOL paint_widget(RECT bounds, BOOL onBar);
static void sync_watch(HWND active, HWND owner);

static void find_bar(void) {
    HWND bar = FindWindowW(L"Shell_TrayWnd", NULL);
    taskbar = (Taskbar){.bar = bar};
    if (!bar)
        return;
    taskbar.start = FindWindowExW(bar, NULL, L"Start", NULL);
    taskbar.tasks = FindWindowExW(bar, NULL, L"ReBarWindow32", NULL);
    taskbar.notify = FindWindowExW(bar, NULL, L"TrayNotifyWnd", NULL);
    DWORD val = 1, len = sizeof val;
    const WCHAR advanced[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
    if (RegGetValueW(HKEY_CURRENT_USER, advanced, L"TaskbarAl", RRF_RT_REG_DWORD, NULL, &val, &len) !=
        ERROR_SUCCESS)
        val = 1;
    taskbar.centered = val != 0;
    if (RegGetValueW(HKEY_CURRENT_USER, advanced, L"TaskbarDa", RRF_RT_REG_DWORD, NULL, &val, &len) !=
        ERROR_SUCCESS)
        val = 1;
    taskbar.hasWidgets = val != 0;
}

static BOOL monitor_info(HMONITOR mon, MONITORINFO *mi) {
    mi->cbSize = sizeof *mi;
    return GetMonitorInfoW(mon, mi);
}

// GetWindowRect follows the moving taskbar, including its auto-hide transition.
static BOOL taskbar_bounds(RECT *bar) {
    if (!IsWindow(taskbar.bar))
        find_bar();
    if (!taskbar.bar || !IsWindowVisible(taskbar.bar) || !GetWindowRect(taskbar.bar, bar))
        return FALSE;
    MONITORINFO mi;
    if (!monitor_info(MonitorFromWindow(taskbar.bar, MONITOR_DEFAULTTONEAREST), &mi))
        return FALSE;
    if (bar->right - bar->left <= bar->bottom - bar->top || bar->bottom - bar->top < 20)
        return FALSE;
    return bar->bottom <= mi.rcMonitor.bottom + 1 && bar->top >= mi.rcMonitor.top - 1;
}

static BOOL bar_slot(BarSpace s, int dpi, BOOL mini, int leftDip, RECT *out) {
    RECT r = s.bar;
    int height = r.bottom - r.top, space = MulDiv(6, dpi, 96);
    int h = min(MulDiv(mini ? 44 : 36, dpi, 96), height - 2);
    int w = mini ? h : MulDiv(h, 84, 38);
    if (h < 18 || w <= 0)
        return FALSE;
    // Preserve the Widgets entry, Start and pinned applications, and the tray.
    int first = r.left + (s.widgets && s.centered ? MulDiv(164, dpi, 96) : 0);
    int end = min(s.first, s.tray) - space;
    int x = r.left + MulDiv(leftDip, dpi, 96);
    if (!s.centered || first + w > end) {
        // Left-aligned Start: select a free slot after the last app instead.
        if (s.last <= r.left)
            return FALSE;
        first = s.last + space;
        end = s.tray - space;
    }
    if (first + w > end)
        return FALSE;
    x = max(first, min(x, end - w));
    int top = r.top + (height - h) / 2;
    *out = (RECT){x, top, x + w, top + h};
    return TRUE;
}

static BOOL measure_slot(RECT *out) {
    RECT bar;
    if (!taskbar_bounds(&bar))
        return FALSE;
    int dpi = window_dpi(taskbar.bar);
    RECT start = {0}, list = {0}, tray = {0};
    if ((taskbar.start && !IsWindow(taskbar.start)) || (taskbar.notify && !IsWindow(taskbar.notify)) ||
        (taskbar.tasks && !IsWindow(taskbar.tasks)))
        find_bar();
    BOOL hasStart = GetWindowRect(taskbar.start, &start) && start.right > start.left;
    BOOL hasList = GetWindowRect(taskbar.tasks, &list) && list.right > list.left;
    BOOL hasTray = GetWindowRect(taskbar.notify, &tray) && tray.right > tray.left;
    int first = hasStart ? start.left : hasList ? list.left - MulDiv(126, dpi, 96) : bar.left;
    if (hasList && list.left > bar.left)
        first = min(first, list.left);
    int last = hasList ? list.right : bar.left;
    int trayStart = hasTray ? tray.left : bar.right - MulDiv(360, dpi, 96);
    BarSpace bounds = {bar, first, last, trayStart, taskbar.centered, taskbar.hasWidgets};
    return bar_slot(bounds, dpi, widgetMode == 1, (int)dockX, out);
}

static BOOL fullscreen_rect(RECT r, RECT screen) {
    const int pad = 3;
    return r.left <= screen.left + pad && r.top <= screen.top + pad && r.right >= screen.right - pad &&
           r.bottom >= screen.bottom - pad;
}

static BOOL covers_screen(HWND active, HMONITOR mon) {
    if (!active || active == widget || active == window || active == card || active == GetDesktopWindow() ||
        active == GetShellWindow() || active == taskbar.bar || IsIconic(active) || !IsWindowVisible(active))
        return FALSE;
    WCHAR name[64];
    GetClassNameW(active, name, 64);
    if (!lstrcmpW(name, L"Progman") || !lstrcmpW(name, L"WorkerW") || !lstrcmpW(name, L"Shell_TrayWnd") ||
        !lstrcmpW(name, L"Shell_SecondaryTrayWnd"))
        return FALSE;
    MONITORINFO info;
    RECT r;
    if (!monitor_info(mon, &info))
        return FALSE;
    // Most windows are too small. Avoid a compositor round-trip in that case.
    if (!GetWindowRect(active, &r) || !fullscreen_rect(r, info.rcMonitor))
        return FALSE;
    // Ignore the invisible resize border of normal maximized windows.
    RECT frameRect;
    if (SUCCEEDED(DwmGetWindowAttribute(active, DWMWA_EXTENDED_FRAME_BOUNDS, &frameRect, sizeof frameRect)) &&
        !IsRectEmpty(&frameRect))
        return fullscreen_rect(frameRect, info.rcMonitor);
    return TRUE;
}

static void hide_widget(void) {
    if (widget && IsWindowVisible(widget))
        ShowWindow(widget, SW_HIDE);
}

static void widget_visibility(void) {
    if (!widget || dragging || menuOpen)
        return;
    if (docked && !IsWindow(taskbar.bar))
        find_bar();
    HMONITOR mon = MonitorFromWindow(docked ? taskbar.bar : widget, MONITOR_DEFAULTTONEAREST);
    HWND active = GetForegroundWindow();
    HWND owner = active ? GetAncestor(active, GA_ROOTOWNER) : NULL;
    sync_watch(active, owner);
    if (covers_screen(active, mon) || (owner && owner != active && covers_screen(owner, mon))) {
        hide_widget();
        return;
    }
    UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
    if (docked) {
        RECT slot, now;
        if (!measure_slot(&slot)) {
            hide_widget();
            return;
        }
        if (!(GetWindowLongW(taskbar.bar, GWL_EXSTYLE) & WS_EX_TOPMOST)) {
            hide_widget();
            return;
        }
        if (dirtyWidget || !GetWindowRect(widget, &now) || !EqualRect(&slot, &now)) {
            if (!paint_widget(slot, TRUE)) {
                hide_widget();
                return;
            }
            dirtyWidget = FALSE;
        }
        // Stay next to the shell in z-order, below other topmost windows.
        HWND prev = GetWindow(taskbar.bar, GW_HWNDPREV);
        if (prev == widget) {
            if (!IsWindowVisible(widget))
                ShowWindow(widget, SW_SHOWNOACTIVATE);
        } else {
            HWND after = prev ? prev : HWND_TOPMOST;
            SetWindowPos(widget, after, 0, 0, 0, 0, flags | SWP_SHOWWINDOW);
        }
    } else if (!IsWindowVisible(widget)) {
        SetWindowPos(widget, HWND_TOPMOST, 0, 0, 0, 0, flags | SWP_SHOWWINDOW);
    }
}

// Only focus changes are global. Limit geometry events to the foreground
// window, its owner and the shell thread. No polling of individual windows.
typedef struct {
    DWORD tid;
    HWINEVENTHOOK hook;
} GeometryWatch;

static GeometryWatch geometry[3];
static HWND watchedActive, watchedOwner;
static BOOL watching, visibilityQueued, settling;
static UINT recoveryMs;

enum { WATCH_RECOVERY = 15000, WATCH_FALLBACK = 850 };

static void CALLBACK visibility_event(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG object, LONG child,
                                      DWORD thread, DWORD time) {
    (void)hook;
    (void)thread;
    (void)time;
    if (!watching || !window || !widget)
        return;
    if (event != EVENT_SYSTEM_FOREGROUND) {
        if (!hwnd || object != OBJID_WINDOW || child != CHILDID_SELF || settling)
            return;
        if (hwnd != watchedActive && hwnd != watchedOwner &&
            !(docked && (hwnd == taskbar.bar || hwnd == taskbar.start || hwnd == taskbar.tasks ||
                         hwnd == taskbar.notify)))
            return;
        // Coalesce resize and auto-hide animations. Do not rearm on each pixel.
        settling = SetTimer(window, SETTLE_WINDOW, 90, NULL) != 0;
        if (settling)
            return;
    }
    if (!visibilityQueued)
        visibilityQueued = PostMessageW(window, WM_UPDATE_VISIBILITY, 0, 0);
}

static void drop_watch(GeometryWatch *g) {
    if (g->hook)
        UnhookWinEvent(g->hook);
    *g = (GeometryWatch){0};
}

static void sync_watch(HWND active, HWND owner) {
    if (!watching)
        return;
    if (!foregroundEvent)
        foregroundEvent =
            SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, visibility_event, 0, 0,
                            WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    watchedActive = active;
    watchedOwner = owner;
    HWND targets[] = {active, owner, docked ? taskbar.bar : NULL};
    BOOL healthy = foregroundEvent && (!docked || taskbar.bar);
    for (int i = 0; i < 3; i++) {
        DWORD tid = targets[i] ? GetWindowThreadProcessId(targets[i], NULL) : 0;
        if (targets[i] && !tid)
            healthy = FALSE;
        for (int j = 0; j < i; j++)
            if (geometry[j].tid == tid)
                tid = 0;
        GeometryWatch *g = geometry + i;
        if (g->tid != tid)
            drop_watch(g);
        if (tid && !g->hook) {
            g->tid = tid;
            g->hook =
                SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, NULL,
                                visibility_event, 0, tid, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        }
        if (tid && !g->hook)
            healthy = FALSE;
    }
    UINT delay = healthy ? WATCH_RECOVERY : WATCH_FALLBACK;
    if (delay != recoveryMs && SetTimer(window, CHECK_FULL, delay, NULL))
        recoveryMs = delay;
}

static void stop_watch(void) {
    watching = visibilityQueued = settling = FALSE;
    KillTimer(window, CHECK_FULL);
    KillTimer(window, SETTLE_WINDOW);
    recoveryMs = 0;
    for (int i = 0; i < 3; i++)
        drop_watch(geometry + i);
    if (foregroundEvent) {
        UnhookWinEvent(foregroundEvent);
        foregroundEvent = NULL;
    }
    watchedActive = watchedOwner = NULL;
}

static void start_watch(void) {
    watching = TRUE;
    HWND active = GetForegroundWindow();
    sync_watch(active, active ? GetAncestor(active, GA_ROOTOWNER) : NULL);
}

static void check_foreground(void) {
    visibilityQueued = FALSE;
    if (!watching)
        return;
    widget_visibility();
    // Let Explorer and DWM finish any concurrent z-order and frame change.
    if (!settling)
        settling = SetTimer(window, SETTLE_WINDOW, 180, NULL) != 0;
}
