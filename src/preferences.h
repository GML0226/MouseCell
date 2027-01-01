// Single settings page. The same rows drive layout, input, and keyboard order.
enum { SH = 476, ROW_X = 114, ROW_W = 202 };

typedef struct {
    int y, count, cmd[4];
    const WCHAR *title, *option[4];
} Preference;

static const Preference prefs[] = {
    {100, 3, {CMD_DOCK, CMD_FREE, CMD_OFF}, L"显示位置", {L"任务栏", L"桌面", L"仅托盘"}},
    {137, 2, {CMD_MINI, CMD_WIDE}, L"常显样式", {L"迷你圆环", L"圆环和数字"}},
    {174, 4, {CMD_AUTO, CMD_CLEAR, CMD_TINT, CMD_SOLID}, L"常显背景", {L"自动", L"透明", L"半透", L"实色"}},
    {211, 3, {CMD_NUM, CMD_PIC, CMD_RING}, L"托盘图标", {L"数字", L"电池", L"圆环"}},
    {248, 2, {CMD_CLASSIC, CMD_GLASS}, L"面板主题", {L"简约", L"液态玻璃"}},
    {328, 3, {CMD_FAST, CMD_NORMAL, CMD_SLOW}, L"刷新间隔", {L"30 秒", L"1 分钟", L"3 分钟"}},
    {365, 1, {CMD_LOW}, L"低电量提醒", {L"20% / 10%"}},
    {402, 1, {CMD_FULL}, L"充满提醒", {NULL}},
    {439, 1, {CMD_START}, L"开机启动", {NULL}}};

static BOOL preference_enabled(int cmd) {
    if (!widgetMode &&
        (cmd == CMD_MINI || cmd == CMD_WIDE || cmd == CMD_RESET || (cmd >= CMD_AUTO && cmd <= CMD_CLEAR)))
        return FALSE;
    return cmd != 0;
}

static BOOL preference_selected(int cmd) {
    switch (cmd) {
        case CMD_DOCK:
            return widgetMode && docked;
        case CMD_FREE:
            return widgetMode && !docked;
        case CMD_OFF:
            return !widgetMode;
        case CMD_MINI:
        case CMD_WIDE:
            return (DWORD)(cmd - CMD_OFF) == preferredMode;
        case CMD_NUM:
        case CMD_PIC:
        case CMD_RING:
            return (DWORD)(cmd - CMD_NUM) == graphic;
        case CMD_AUTO:
        case CMD_CLEAR:
        case CMD_TINT:
        case CMD_SOLID:
            return (DWORD)(cmd - CMD_AUTO) == backdrop;
        case CMD_CLASSIC:
        case CMD_GLASS:
            return (DWORD)(cmd - CMD_CLASSIC) == glassTheme;
        case CMD_FAST:
        case CMD_NORMAL:
        case CMD_SLOW:
            return (DWORD)(cmd - CMD_FAST) == speed;
        case CMD_LOW:
            return lowAlert;
        case CMD_FULL:
            return fullAlert;
        case CMD_START:
            return startup_enabled(startup);
        default:
            return FALSE;
    }
}

static int preference_hit(int x, int y) {
    if (x >= 257 && x <= 324 && y >= 9 && y <= 44)
        return CMD_DONE;
    if (x >= 244 && x <= 322 && y >= 50 && y <= 78 && widgetMode)
        return CMD_RESET;
    for (size_t i = 0; i < ARRAYSIZE(prefs); i++) {
        const Preference *r = prefs + i;
        if (abs(y - r->y) > 16 || !preference_enabled(r->cmd[0]))
            continue;
        if (r->count == 1)
            return x >= 18 && x <= 320 ? r->cmd[0] : 0;
        if (x >= ROW_X && x < ROW_X + ROW_W)
            return r->cmd[(x - ROW_X) * r->count / ROW_W];
    }
    return 0;
}

static int step_preference(int prev, BOOL back) {
    int order[32], n = 0;
    for (size_t i = 0; i < ARRAYSIZE(prefs); i++) {
        for (int j = 0; j < prefs[i].count; j++) {
            int cmd = prefs[i].cmd[j];
            if (preference_enabled(cmd))
                order[n++] = cmd;
        }
    }
    if (widgetMode)
        order[n++] = CMD_RESET;
    order[n++] = CMD_DONE;
    for (int i = 0; i < n; i++)
        if (order[i] == prev)
            return order[(i + n + (back ? -1 : 1)) % n];
    return order[back ? n - 1 : 0];
}

static void pref_box(Surface s, int x, int y, int w, int h, int radius, DWORD c) {
    SetDCBrushColor(s.dc, native(c));
    int d = px(s, radius * 2);
    RoundRect(s.dc, px(s, x), px(s, y), px(s, x + w), px(s, y + h), d, d);
}

static void pref_text(Surface s, const WCHAR *value, int x, int y, int w, int size, BOOL bold, DWORD c) {
    HFONT font = CreateFontW(-px(s, size), 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
                             L"Microsoft YaHei UI");
    HGDIOBJ old = SelectObject(s.dc, font);
    RECT rect = {px(s, x), px(s, y - 16), px(s, x + w), px(s, y + 16)};
    SetTextColor(s.dc, native(c));
    DrawTextW(s.dc, value, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(s.dc, old);
    DeleteObject(font);
}

static void paint_settings(Surface s, BOOL dark, int hot, int focus) {
    DWORD bg = dark ? 0x151b23 : 0xf2f5f8, cardBg = dark ? 0x202933 : 0xffffff;
    DWORD ink = dark ? 0xf0f5fa : 0x18242e, muted = dark ? 0xa7b5c2 : 0x566778;
    DWORD action = dark ? 0x64e2c3 : 0x007361, active = dark ? 0x147d6c : 0x087d6b;
    DWORD track = dark ? 0x151e27 : 0xedf1f5, highlight = dark ? 0x32434e : 0xdae9eb;
    DWORD off = dark ? 0x52606e : 0xb7c3cc;
    SelectObject(s.dc, GetStockObject(DC_BRUSH));
    SelectObject(s.dc, GetStockObject(NULL_PEN));
    SetBkMode(s.dc, TRANSPARENT);
    pref_box(s, -1, -1, PW + 2, SH + 2, 0, bg);
    label(s, L"设置", 20, 27, 20, TRUE, FALSE, ink);
    if (focus == CMD_DONE)
        pref_box(s, 258, 10, 64, 34, 16, action);
    pref_box(s, 260, 12, 60, 30, 15, hot == CMD_DONE ? highlight : cardBg);
    pref_text(s, L"完成", 260, 27, 60, 13, TRUE, action);
    label(s, L"显示", 21, 64, 13, TRUE, FALSE, muted);
    if (focus == CMD_RESET || hot == CMD_RESET)
        pref_box(s, 244, 51, 78, 26, 10, highlight);
    pref_text(s, L"重置位置", 244, 64, 78, 12, FALSE, widgetMode ? action : muted);
    label(s, L"通用", 21, 292, 13, TRUE, FALSE, muted);
    pref_box(s, 12, 79, 314, 190, 14, cardBg);
    pref_box(s, 12, 307, 314, 153, 14, cardBg);
    for (size_t i = 0; i < ARRAYSIZE(prefs); i++) {
        const Preference *r = prefs + i;
        int y = r->y, first = r->cmd[0];
        BOOL enabled = preference_enabled(first);
        if (r->count == 1 && (hot == first || focus == first))
            pref_box(s, 16, y - 17, 306, 34, 10, highlight);
        label(s, r->title, 25, y, 14, FALSE, FALSE, enabled ? ink : muted);
        if (r->count == 1) {
            if (first == CMD_START)
                label(s, startup_hint(startup), 106, y, 12, FALSE, FALSE, muted);
            else if (r->option[0])
                label(s, r->option[0], 106, y, 12, FALSE, TRUE, muted);
            BOOL on = preference_selected(first);
            pref_box(s, 277, y - 10, 36, 20, 10, on ? active : off);
            pref_box(s, on ? 295 : 279, y - 8, 16, 16, 8, 0xffffff);
            continue;
        }
        pref_box(s, ROW_X, y - 15, ROW_W, 30, 10, track);
        for (int j = 0; j < r->count; j++) {
            int cmd = r->cmd[j], x = ROW_X + j * ROW_W / r->count;
            int width = ROW_X + (j + 1) * ROW_W / r->count - x;
            BOOL chosen = preference_selected(cmd);
            if (focus == cmd)
                pref_box(s, x, y - 15, width, 30, 10, action);
            DWORD fill = chosen ? (enabled ? active : off) : hot == cmd ? highlight : track;
            if (chosen || hot == cmd || focus == cmd)
                pref_box(s, x + 2, y - 13, width - 4, 26, 8, fill);
            pref_text(s, r->option[j], x, y, width, 12, chosen, chosen ? 0xffffff : enabled ? ink : muted);
        }
    }
}

// Temporary supersampling buffer only while the user is changing settings.
static void draw_settings(HDC dc, int w, int h, BOOL dark, int hot, int focus) {
    if (w <= 0 || h <= 0)
        return;
    int k = w < 650 ? 2 : 1;
    Surface s = {w * k, h * k, (double)(w * k) / PW, NULL, CreateCompatibleDC(dc)};
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = s.w,
                                   .biHeight = -s.h,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB}};
    HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&s.data, NULL, 0);
    if (b && s.dc) {
        HGDIOBJ old = SelectObject(s.dc, b);
        paint_settings(s, dark, hot, focus);
        int saved = SaveDC(dc);
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, NULL);
        StretchBlt(dc, 0, 0, w, h, s.dc, 0, 0, s.w, s.h, SRCCOPY);
        RestoreDC(dc, saved);
        SelectObject(s.dc, old);
    }
    DeleteObject(b);
    DeleteDC(s.dc);
}
