// Antialiased battery arc with round caps, drawn in logical 24 x 24 coordinates.
// The same artwork is used for the tray icon and for both widget sizes.
static DWORD premul(DWORD rgb, double coverage) {
    DWORD a = (DWORD)(clamp(coverage) * 255 + .5);
    return (a << 24) | (((rgb >> 16) * a / 255) << 16) | ((((rgb >> 8) & 255) * a / 255) << 8) |
           ((rgb & 255) * a / 255);
}

static double bolt(double x, double y) {
    double u = x + y * .66;
    double upper = fmax(fmax(-6.3 - y, y - 0.9), fmax(-4.4 - u, u - .7));
    double lower = fmax(fmax(-.9 - y, y - 6.3), fmax(-.7 - u, u - 4.4));
    return fmin(upper, lower);
}

static DWORD ring_pixel(double x, double y, double scale, BOOL dark, BOOL solid, BOOL plain, Reading r) {
    const double pi = 3.141592653589793;
    BOOL valid = r.level >= 0, charging = r.charging && (valid || r.level == VERIFYING);
    DWORD fg = dark ? 0xf5f7fa : 0x152231;
    DWORD track = dark ? 0x4b515a : 0xd3dae1;
    DWORD accent = dark ? 0x4ce5a2 : 0x009866;
    if (!valid && !charging)
        accent = track;
    else if (!powered(r) && r.level <= 20)
        accent = dark ? 0xff7468 : 0xd9362a;
    else if (!powered(r) && r.level <= 35)
        accent = dark ? 0xffca55 : 0xcd7900;
    if (!valid)
        fg = dark ? 0xa5afbc : 0x697789;
    double radius = 10.4, half = scale < .9 ? 1.51 : plain ? .98 : 1.37;
    double d = fabs(sqrt(dist2(x, y)) - radius);
    double a = clamp(.5 + (half - d) * scale);
    double active = 0;
    if (valid && r.level > 0 && a > 0) {
        double theta = atan2(x, -y);
        if (theta < 0)
            theta += 2 * pi;
        double end = r.level * 2 * pi / 100;
        double arc = d;
        if (theta > end) {
            double d0 = dist2(x, y + radius);
            double d1 = dist2(x - radius * sin(end), y + radius * cos(end));
            arc = sqrt(d0 < d1 ? d0 : d1);
        }
        active = clamp(.5 + (half - arc) * scale);
    }
    if (a > 0) {
        DWORD empty = solid ? track : (dark ? 0x92999e : 0x99a0a7);
        return premul(mix(empty, accent, active / a), a);
    }
    if (plain)
        return 0;
    double symbol;
    if (charging) {
        symbol = bolt(x, y);
        fg = accent;
    } else if (!valid)
        symbol = box(x, y, 4, 1, 1);
    else {
        symbol = box(x, y, 4.15, 6.05, 4.05);
        double wheel = box(x, y + 2.55, .96, 1.88, .94);
        if (-wheel > symbol)
            symbol = -wheel;
    }
    return premul(fg, .5 - symbol * scale);
}
