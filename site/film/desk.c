// The remote computers' screens in the takes: desktops made for them (1920 x 1200, 60 fps), nobody's own.
//   desk office|render|home <seconds> [ycode take.mkv [from]]  > raw BGRA
#define W 1920
#define H 1200
#include "draw.h"

static const char *work;

static void frame(double x, double y, double w, double h, bool dark, const char *name) {
    save();
    CGContextSetShadowWithColor(g, CGSizeMake(0, -22), 60, CGColorCreateGenericRGB(0, 0, 0, .5));
    rounded(R(x, y, w, h), 14, dark ? 0x15181e : 0xfbfcfe, 1);
    restore();
    rounded(R(x - 1, y - 1, w + 2, h + 2), 15, 0xffffff, dark ? .16 : .0);
    rounded(R(x, y, w, h), 14, dark ? 0x15181e : 0xfbfcfe, 1);
    for (int j = 0; j < 3; j++) dot(x + 24 + 22 * j, y + 22, 6.5, j == 0 ? 0xff5f57 : j == 1 ? 0xfebc2e : 0x28c840, 1);
    label(name, x + w / 2, y + 28, 16, MED, 0, dark ? 0xc7cfdd : 0x47505f, 1, .5);
    rect(x, y + 44, w, 1, dark ? 0xffffff : 0, .09);
}
static void menubar(const char *app, int c) {
    rect(0, 0, W, 32, c, .3);
    label(app, 26, 22, 16, BOLD, 0, white, .95, 0);
    label("File     Edit     View     Window     Help", 40 + 11 * strlen(app), 22, 16, REG, 0, white, .85, 0);
    label("Mon 28 Dec   10:24", W - 24, 22, 16, MED, 0, white, .95, 1);
}
static void hills(int sky0, int sky1, int h0, int h1, double sun) {
    vgrad(R(0, 0, W, H), sky0, sky1);
    glow(W * .7, H * sun, 420, 420, 0xffffff, .5);
    dot(W * .7, H * sun, 84, 0xffffff, .92);
    for (int k = 0; k < 2; k++) {
        CGContextBeginPath(g);
        CGContextMoveToPoint(g, 0, H);
        for (int x = 0; x <= W; x += 12)
            CGContextAddLineToPoint(g, x, H * (k ? .78 : .62) + 150 * sin(x / (k ? 430. : 560.) + (k ? 2.7 : .4)) + 30 * sin(x / 170. + k));
        CGContextAddLineToPoint(g, W, H);
        col(k ? h1 : h0, 1);
        CGContextFillPath(g);
    }
}

// The office: YCode at work (its own take, tools/site/promo.py in ycode), over a wallpaper.
static void office(void) {
    hills(0x9cc6ff, 0x5b8df0, 0x3d6fd6, 0x2348a4, .2);
    menubar("YCode", 0x0c1a3c);
    double w = 1690, h = w * 900 / 1440, x = (W - w) / 2, y = 74;
    save();
    CGContextSetShadowWithColor(g, CGSizeMake(0, -26), 70, CGColorCreateGenericRGB(0, .02, .1, .6));
    rounded(R(x, y, w, h), 16, 0x15181e, 1);
    restore();
    save(); rounded(R(x, y, w, h), 16, -1, 1);
    img(movie(work, T * .8), R(x, y, w, h));
    restore();
}

// The render machine: a viewport that never stops moving, its curves and its queue.
static void render(void) {
    rect(0, 0, W, H, 0x0b0e14, 1);
    glow(1200, 300, 1100, 800, 0x243a78, .8);
    glow(200, 1100, 900, 700, 0x5b2a55, .6);
    double x = 60, y = 50, w = 1800, h = 1050;
    frame(x, y, w, h, true, "Harbor at dusk  ·  shot 014");
    CGRect view = R(x + 1, y + 45, 1390, 770);
    save(); CGContextClipToRect(g, view);
    vgrad(view, 0x101a36, 0x3a2348);
    glow(x + 700, y + 480, 900, 300, 0xff9c62, .75);
    dot(x + 700, y + 400, 92, 0xffd9a0, .95);
    // the sea: a lit grid in perspective
    for (int j = 0; j < 74; j++) {
        double d = j / 74., z = pow(d, 2.2), base = y + 452 + 390 * z;
        for (int i = 0; i < 190; i++) {
            double u = (i / 189. - .5) * 2, px = x + 700 + u * (560 + 1500 * z);
            double s = sin(u * 9 + T * 1.7 + j * .33) + .6 * sin(u * 21 - T * 2.3 + j * .21) + .5 * cos(j * .5 - T * 2.1);
            double py = base - s * (3 + 17 * z), hot = exp(-u * u * (7 - 4 * d)) * (.5 + .5 * sin(s * 2 + 1));
            double r = 1.3 + 3.4 * z;
            rect(px, py, r, r, hot > .42 ? 0xffc58a : 0x6f8dd8, .25 + .5 * z + .35 * hot);
        }
    }
    // a beacon that turns
    double a = T * 1.1;
    for (int k = 0; k < 2; k++) {
        double t = a + k * 3.1416, l = 620 * cos(t);
        CGContextBeginPath(g);
        CGContextMoveToPoint(g, x + 1120, y + 262);
        CGContextAddLineToPoint(g, x + 1120 + l, y + 190 + 30 * sin(t));
        CGContextAddLineToPoint(g, x + 1120 + l, y + 330 + 30 * sin(t));
        col(0xffe6b8, .13 + .1 * fabs(cos(t)));
        CGContextFillPath(g);
    }
    rect(x + 1104, y + 268, 32, 214, 0x141a2c, 1);
    rect(x + 1096, y + 250, 48, 26, 0xffdf9c, 1);
    rect(x + 1090, y + 240, 60, 12, 0x1a2136, 1);
    CGContextBeginPath(g); CGContextMoveToPoint(g, x + 960, y + 500); CGContextAddCurveToPoint(g, x + 1040, y + 455, x + 1200, y + 455, x + 1391, y + 480);
    CGContextAddLineToPoint(g, x + 1391, y + 530); CGContextAddLineToPoint(g, x + 960, y + 505); col(0x0d1222, 1); CGContextFillPath(g);
    restore();
    char b[80];
    snprintf(b, sizeof b, "FRAME %04d   60 fps", (int)(T * 60));
    rounded(R(x + 22, y + 66, 262, 36), 8, 0x05070c, .62);
    mono(b, x + 38, y + 90, 17, 0xdfe7f6, 1, 0);
    // its panel
    double px = x + 1391;
    rect(px, y + 45, 1, h - 45, 0xffffff, .1);
    const char *pn[] = { "Sun", "Haze", "Wave height", "Wind", "Exposure", "Grain" };
    label("Look", px + 28, y + 88, 20, BOLD, 0, white, 1, 0);
    for (int i = 0; i < 6; i++) {
        double yy = y + 134 + 74 * i, v = .5 + .36 * sin(T * (.35 + .07 * i) + i * 1.9);
        label(pn[i], px + 28, yy, 17, REG, 0, grey, 1, 0);
        snprintf(b, sizeof b, "%.2f", v);
        mono(b, px + 380, yy, 16, white, .9, 1);
        rounded(R(px + 28, yy + 16, 352, 6), 3, 0xffffff, .12);
        rounded(R(px + 28, yy + 16, 352 * v, 6), 3, blue, 1);
        dot(px + 28 + 352 * v, yy + 19, 9, white, 1);
    }
    label("Queue", px + 28, y + 610, 20, BOLD, 0, white, 1, 0);
    for (int i = 0; i < 4; i++) {
        double yy = y + 652 + 62 * i, v = cl((T * .035 + .55 - .24 * i));
        snprintf(b, sizeof b, "shot %03d", 14 + i);
        label(b, px + 28, yy, 17, REG, 0, i ? grey : white, 1, 0);
        snprintf(b, sizeof b, "%d%%", (int)(v * 100));
        mono(b, px + 380, yy, 16, v > 0 ? mint : grey, .9, 1);
        rounded(R(px + 28, yy + 14, 352, 5), 2.5, 0xffffff, .12);
        if (v > .01) rounded(R(px + 28, yy + 14, 352 * v, 5), 2.5, mint, 1);
    }
    // the timeline's curves
    double ty = y + 815;
    rect(x, ty, 1391, 1, 0xffffff, .1);
    for (int i = 0; i <= 26; i++) {
        rect(x + 30 + i * 51, ty + 12, 1, i % 5 ? 8 : 16, 0xffffff, .3);
        if (i % 5 == 0) { snprintf(b, sizeof b, "%d", i * 24); mono(b, x + 36 + i * 51, ty + 30, 13, grey, .9, 0); }
    }
    int cc[] = { blue, amber, mint };
    for (int k = 0; k < 3; k++) {
        CGContextBeginPath(g);
        for (int i = 0; i <= 330; i++) {
            double xx = x + 30 + i * 4, yy = ty + 136 + 52 * sin(i / (31. + 11 * k) + k * 2) * cos(i / 73. + k) - 14 * k;
            if (i) CGContextAddLineToPoint(g, xx, yy); else CGContextMoveToPoint(g, xx, yy);
        }
        CGContextSetRGBStrokeColor(g, (cc[k] >> 16) / 255., (cc[k] >> 8 & 255) / 255., (cc[k] & 255) / 255., .9);
        CGContextSetLineWidth(g, 2.4);
        CGContextStrokePath(g);
    }
    double hx = x + 30 + fmod(T * 86, 1320);
    rect(hx, ty + 6, 2, h - 822, red, 1);
    dot(hx + 1, ty + 8, 6, red, 1);
    // the taskbar
    rect(0, H - 60, W, 60, 0x11151d, .92);
    for (int i = 0; i < 7; i++) rounded(R(W / 2. - 186 + i * 54, H - 47, 34, 34), 8, (int[]){ 0x3b7be0, 0xffbe64, 0x2aa58c, 0xf07050, 0x8a66dd, 0x5b8df0, 0x47c98f }[i], 1);
    label("10:24", W - 28, H - 24, 17, MED, 0, white, .9, 1);
}

// Home: a light desktop, the week's photos copied to the disk at home.
static void home(void) {
    hills(0xffe0bd, 0xffa57c, 0xf07a56, 0xb94a52, .24);
    menubar("Photos", 0x3c1610);
    double x = 170, y = 96, w = 1580, h = 980;
    frame(x, y, w, h, false, "Library  ·  December");
    rect(x, y + 45, 250, h - 45 - 14, 0xf0f2f6, 1);
    const char *nav[] = { "Library", "Favorites", "Trips", "Family", "Screenshots", "Backups" };
    for (int i = 0; i < 6; i++) {
        if (!i) rounded(R(x + 14, y + 66, 222, 40), 9, 0x3b7be0, .16);
        label(nav[i], x + 34, y + 93 + i * 48, 18, i ? REG : MED, 0, i ? 0x4d5668 : 0x2457b8, 1, 0);
    }
    save(); CGContextClipToRect(g, R(x + 250, y + 45, w - 250, h - 45));
    double roll = 150 * T;
    for (int i = 0; i < 90; i++) {
        double tw = 304, th = 218, tx = x + 274 + (i % 4) * (tw + 18), ty = y + 68 + (i / 4) * (th + 18) - roll * sm(T, 0, 2);
        if (ty > y + h || ty + th < y) continue;
        int sk[] = { 0xa9d6ff, 0xffd6a8, 0xb4f2de, 0xd9c8ff, 0xffc2cf, 0x26365e }, sl[] = { 0x5c9ff0, 0xff9c72, 0x5cc8b0, 0x9a7cf0, 0xf0708c, 0x6a4a86 };
        int hl[] = { 0x2f66c8, 0xd8563f, 0x1f8a74, 0x5d3fc0, 0xb63a5a, 0x10182e };
        int k = (int)(rnd(i + 7) * 6);
        save(); rounded(R(tx, ty, tw, th), 10, -1, 1);
        vgrad(R(tx, ty, tw, th), sk[k], sl[k]);
        dot(tx + tw * (.2 + .6 * rnd(i + 90)), ty + th * (.2 + .25 * rnd(i + 50)), 16 + 14 * rnd(i + 3), 0xffffff, .92);
        for (int m = 0; m < 2; m++) {
            CGContextBeginPath(g); CGContextMoveToPoint(g, tx, ty + th);
            for (int q = 0; q <= 38; q++) CGContextAddLineToPoint(g, tx + q * 8, ty + th * (.62 + .17 * m) + (26 - 8 * m) * sin(q * (.19 + .1 * rnd(i + m)) + 9 * rnd(i * 3 + m)));
            CGContextAddLineToPoint(g, tx + tw, ty + th);
            col(hl[k], m ? 1 : .6); CGContextFillPath(g);
        }
        restore();
    }
    restore();
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    work = argc > 3 ? argv[3] : NULL;
    stage(false);
    int from = argc > 4 ? (int)(atof(argv[4]) * FPS) : 0;
    for (int i = from, n = from + (int)(atof(argv[2]) * FPS + .5); i < n; i++) {
        T = i / (double)FPS;
        save();
        if (!strcmp(argv[1], "office")) office();
        else if (!strcmp(argv[1], "render")) render();
        else home();
        restore();
        CGContextFlush(g);
        if (fwrite(pix, 1, sizeof pix, stdout) != sizeof pix) return 1;
    }
    return 0;
}
