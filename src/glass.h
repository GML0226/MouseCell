// Static material inspired by LeiBox Glass Card / Glass Button. A procedural
// colour field bends at the rim. DWM supplies the live backdrop where supported.
// No desktop capture and no frame clock.
static double sq(double a) {
    return a * a;
}

static double lobe(double x, double y) {
    double fall = clamp(1 - x * x - y * y);
    return fall * fall;
}

// Edge highlights run from the upper left to lower right; inner reflection
// reverses direction. d is the signed distance to the rim in DIPs.
static DWORD glass_edge(DWORD c, double d, double light, BOOL dark, double depth) {
    if (d < -depth)
        return c;
    double side = clamp(.5 + light * .5);
    double t = clamp(1. + d / depth);
    double highlight = clamp(1. - fabs(d + .56) * .96);
    double inset = clamp(1. - fabs(d + 2.05) * .49);
    double bounce = t * (1 - t) * 4;
    c = mix(c, dark ? 0x92bcdf : 0xffffff, bounce * (.05 + .14 * (1 - side)));
    c = mix(c, 0x193658, (.06 + .13 * (1 - side)) * inset);
    return mix(c, 0xffffff, highlight * (dark ? .14 + .46 * side : .43 + .52 * side));
}

static DWORD glass_scene(double x, double y, BOOL dark) {
    // Subtle frosted aqua on the dial side, a warm reflection near the red shell.
    DWORD v = mix(dark ? 0x232e40 : 0xf7fbff, dark ? 0x161d2c : 0xe0e9f5, clamp((y + .28 * x) / 300));
    double m = lobe((x - 36) / 218, (y - 188) / 170);
    v = mix(v, dark ? 0x095e65 : 0x97f0dd, .32 * m);
    double t = (x - 160) / 215;
    double sweep = (y - 183 + 85 * t + 66 * t * t);
    v = mix(v, dark ? 0x425d92 : 0x9fbdf8, .24 * lobe((x - 281) / 258, sweep / 95));
    v = mix(v, dark ? 0x9a465e : 0xffb7bc, .36 * lobe((x - 248) / 113, (y - 74) / 106));
    return v;
}

// Low-frequency colour is sampled every four DIPs. Interpolate between
// samples and reserve the optical math for the narrow refracting edge.
typedef struct {
    DWORD row[2][87];
    int line;
} Field;

static DWORD glass_panel(double x, double y, BOOL dark, Field *field) {
    double ax = x - PW * .5, ay = y - PH * .5;
    double d = box(ax, ay, PW * .5, PH * .5, 9.);
    if (d <= -14) {
        int line = (int)(y * .25), i = (int)(x * .25);
        if (line != field->line) {
            for (int v = line; v <= line + 1; v++)
                if (v != field->line + 1) {
                    for (int col = 0; col < 87; col++)
                        field->row[v & 1][col] = glass_scene(4 * col, 4 * v, dark);
                }
            field->line = line;
        }
        DWORD *a = field->row[line & 1] + i, *b = field->row[(line + 1) & 1] + i;
        double f = x * .25 - i;
        return mix(mix(a[0], a[1], f), mix(b[0], b[1], f), y * .25 - line);
    }
    double nx = copysign(clamp((fabs(ax) - PW * .5 + 15) / 13), ax);
    double ny = copysign(clamp((fabs(ay) - PH * .5 + 15) / 13), ay);
    double lens = sq(clamp(1. + d / 14)) * 24;
    DWORD c = glass_scene(x - nx * lens, y - ny * lens, dark);
    return glass_edge(c, d, -.48 * nx - .77 * ny, dark, 14);
}

static DWORD glass_control(DWORD c, double x, double y, double u, double v, double w, double h, BOOL dark,
                           BOOL hover) {
    // A rounded refractive lens with oppositely lit top and bottom rims.
    double d = box(u, v, w, h, h);
    if (d > 0) {
        double shadow = clamp(1. - box(u, v - 1.6, w, h, h) / 5.0);
        return mix(c, 0x0b1a30, (dark ? .22 : .10) * sq(shadow));
    }
    double nx = copysign(clamp((fabs(u) - w + h) / h), u), ny = v / h;
    double lens = sq(clamp(1. + d / 7)) * 9;
    DWORD tint = glass_scene(x - lens * nx, y - lens * ny, dark);
    double shine = sq(clamp(.45 - .53 * ny - .13 * nx));
    DWORD fill = mix(tint, dark ? 0x99b7d4 : 0xffffff, (dark ? .11 : .28) + (hover ? .22 : 0));
    fill = mix(fill, 0xffffff, (dark ? .16 : .43) * shine);
    return glass_edge(fill, d, -.55 * nx - .9 * ny, dark, 7);
}
