// Replay the S9 Pro charging trace using elapsed time only. No HID device required.
#include "mousecell.c"

int main(int argc, char **argv) {
    if (argc != 2)
        return 1;
    FILE *fp = fopen(argv[1], "rb");
    if (!fp)
        return 1;
    char line[128];
    unsigned pid, status;
    int pct, charge;
    DWORD ms, previous = 0;
    int count = 0, invalid = 0, events = 0, charging = 0, high = 0, wrong = 0;
    if (!fgets(line, sizeof line, fp))
        return 2;
    line[strcspn(line, "\r\n")] = 0;
    if (strcmp(line, "ms,pid,level,charging,status"))
        return 2;
    while (fgets(line, sizeof line, fp)) {
        char extra;
        if (sscanf(line, "%lu,%x,%d,%d,%x %c", &ms, &pid, &pct, &charge, &status, &extra) != 5)
            return 2;
        if (ms <= previous || pid != RECEIVER || pct < -1 || pct > 100 || (charge != 0 && charge != 1))
            return 3;
        previous = ms;
        if (pct >= 0 && status != (unsigned)(pct | (charge << 7)))
            return 3;
        BOOL event = FALSE;
        Reading r = display_reading(&batteryState, (Reading){pid, pct, charge}, ms, &event);
        if (pct < 0)
            invalid++;
        if (charge) {
            charging++;
            if (pct == 100)
                high++;
            if (!r.charging || r.level == 100 || wcscmp(power_label(r), L"充电中"))
                wrong++;
        }
        if (event)
            events++;
        count++;
    }
    fclose(fp);
    printf("rows=%d invalid=%d charging=%d raw100withCharge=%d incorrectChargeLabels=%d fullAlerts=%d\n",
           count, invalid, charging, high, wrong, events);
    return (wrong || events || count != 223 || invalid != 4 || charging != 99 || high != 93) ? 4 : 0;
}
