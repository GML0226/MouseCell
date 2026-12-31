// Keep the HID sample intact. Only display readings pass through this filter.
// No charging curve is assumed and refresh clicks cannot advance an estimate.
enum {
    VERIFYING = -3,
    JUMP_POINTS = 8,
    RECENT_MS = 300000,
    FULL_CONFIRM_MS = 30000,
    CHANGE_CONFIRM_MS = 8000
};

typedef struct {
    int pid, level;
    ULONGLONG acceptedAt, fullSince, changeSince;
    BOOL known, checkingFull, unmarkedJump, chargeSeen, onBattery;
    int candidate; // zero means idle; an actual 0% is always immediate
} BatteryState;

static BatteryState batteryState;

static BOOL powered(Reading r) {
    return r.pid == WIRE || r.charging;
}

static const WCHAR *power_label(Reading r) {
    if (r.charging)
        return L"充电中";
    if (r.level == 100)
        return L"已充满";
    if (r.pid == WIRE)
        return L"已接线";
    if (r.level == VERIFYING)
        return L"待确认";
    return r.level <= 20 ? L"电量低" : L"使用中";
}

static Reading display_reading(BatteryState *s, Reading raw, ULONGLONG now, BOOL *fullEvent) {
    *fullEvent = FALSE;
    BOOL wasOnBattery = s->onBattery;
    s->onBattery = raw.pid == RECEIVER && !raw.charging && raw.level >= 0;
    if (!s->onBattery)
        s->candidate = 0;
    if (raw.level < 0 || raw.pid != s->pid) {
        s->checkingFull = FALSE;
        s->chargeSeen = FALSE;
    }
    if (raw.level < 0)
        return raw;
    BOOL unplugged = s->pid == WIRE && raw.pid == RECEIVER && !raw.charging;
    s->pid = raw.pid;
    BOOL recent = s->known && now - s->acceptedAt <= RECENT_MS;
    // Apply the same filter to both directions, except urgent low readings.
    // Only a second reading on the same side of the baseline confirms a change.
    int delta = raw.level - s->level;
    BOOL urgent = raw.level == 0 || (s->level > 20 && raw.level <= 20) || (s->level > 10 && raw.level <= 10);
    if (wasOnBattery && s->onBattery && recent && raw.level < 100 && delta != 0 && abs(delta) <= 3 &&
        !urgent) {
        if (s->candidate && (s->candidate > s->level) != (delta > 0)) {
            // Noise straddling the baseline. Don't start a chain of retries.
            s->candidate = 0;
            return (Reading){raw.pid, s->level, 0};
        }
        if (!s->candidate)
            s->changeSince = now;
        if (now - s->changeSince < CHANGE_CONFIRM_MS) {
            s->candidate = raw.level;
            return (Reading){raw.pid, s->level, 0};
        }
    }
    s->candidate = 0;
    BOOL step = s->known && raw.level - s->level >= JUMP_POINTS;
    // A return to radio normally gives the unloaded reading immediately.
    BOOL jump = step && recent && !(unplugged && raw.level < 100);
    if (raw.charging && (raw.level < 100 || (recent && s->level < 100)))
        s->chargeSeen = TRUE;
    // Some USB paths may report power without a charging bit. A large step
    // there must not turn into "full" simply because the cable stayed in.
    s->unmarkedJump =
        raw.pid == WIRE && !raw.charging && step && (jump || (s->unmarkedJump && raw.level == 100));
    BOOL pending = jump || s->unmarkedJump;
    if (raw.level == 100 && !raw.charging && !pending) {
        // Require consecutive non-charging reports from the same transport.
        if (!s->checkingFull) {
            s->checkingFull = TRUE;
            s->fullSince = now;
        }
        if (now - s->fullSince < FULL_CONFIRM_MS)
            pending = TRUE;
        else {
            *fullEvent = s->chargeSeen;
            s->chargeSeen = FALSE;
        }
    } else {
        s->checkingFull = FALSE;
        if (raw.level == 100)
            pending = TRUE;
        if (!raw.charging && raw.level < 100)
            s->chargeSeen = FALSE;
    }
    if (pending) {
        s->onBattery = FALSE;
        return (Reading){raw.pid, VERIFYING, raw.charging};
    }
    s->level = raw.level;
    s->acceptedAt = now;
    s->known = TRUE;
    return raw;
}
