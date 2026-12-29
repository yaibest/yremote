// Any computer. Right here.   |   YRemote's launch film: 65 seconds, 1920 x 1080, 60 fps.
//   film <en|zh> <takes> [first frame] [last] [step]     -> raw bgra frames on stdout
// Made as ycode's was: takes of the real window (site/tools/takes.sh), composited here; every enlargement is checked.
#define W 1920
#define H 1080
#include "draw.h"

static bool zh;
static const char *takes;
#define S(e, c) (zh ? (c) : (e))
static const int tones[] = { blue, amber, mint, red };

static CGImageRef pic(const char *name) {   // a still
    static struct { char name[32]; CGImageRef im; } db[24];
    int i = 0;
    for (; db[i].im; i++) if (!strcmp(name, db[i].name)) return db[i].im;
    char path[400];
    snprintf(path, sizeof path, "%s/%s.png", takes, name);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CGImageSourceRef src = CGImageSourceCreateWithURL(url, NULL);
    if (!src || i == 23) { fprintf(stderr, "no picture %s\n", path); exit(1); }
    snprintf(db[i].name, sizeof db[i].name, "%s", name);
    db[i].im = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    CFRelease(src); CFRelease(url);
    return db[i].im;
}
static CGImageRef take(const char *name, double t) {
    char path[300];
    snprintf(path, sizeof path, "%s/%s.mkv", takes, name);
    return movie(path, t);
}

// The part sx,sy,sw,sh of a window (its own points, 1440 wide) drawn w wide at dx,dy; never enlarged beyond its pixels.
static void shot(CGImageRef im, double sx, double sy, double sw, double sh, double dx, double dy, double w, double rad) {
    double h = w * sh / sw, k = CGImageGetWidth(im) / 1440.;
    if (w > sw * k + .5 || sx < -.01 || sy < -.01 || (sx + sw) * k > CGImageGetWidth(im) + .5 || (sy + sh) * k > CGImageGetHeight(im) + .5) {
        fprintf(stderr, "bad crop at %.3f: %.0f,%.0f %.0fx%.0f, %.0f pixels for %.0f\n", T, sx, sy, sw, sh, sw * k, w);
        exit(2);
    }
    CGRect box = R(dx, dy, w, h);
    if (rad > 0) rounded(CGRectInset(box, -1.6, -1.6), rad + 1, 0xcfdfff, .27);
    save(); rounded(box, rad, -1, 1);
    double ix = floor(fmax(0, sx * k)), iy = floor(fmax(0, sy * k)), iw = ceil((sx + sw) * k) - ix, ih = ceil((sy + sh) * k) - iy;
    CGImageRef part = CGImageCreateWithImageInRect(im, R(ix, iy, iw, ih));
    double r = w / (sw * k);
    img(part, R(dx + (ix - sx * k) * r, dy + (iy - sy * k) * r, CGImageGetWidth(part) * r, CGImageGetHeight(part) * r));
    CGImageRelease(part); restore();
}
static double tall(CGImageRef im) { return (double)CGImageGetHeight(im) / CGImageGetWidth(im); }
static void window(CGImageRef im, double x, double y, double w, double angle) {
    save(); shift(x, y); CGContextRotateCTM(g, angle);
    shot(im, 0, 0, 1440, 1440 * tall(im), -w / 2, -w * tall(im) / 2, w, 22);
    restore();
}

// A phone or a tablet, drawn around its screen's picture: x,y the screen's middle, w its width as it is held in the picture.
enum { IPHONE, IPAD, ANDROID };
static void handset(CGImageRef im, int kind, double x, double y, double w, double angle, double a) {
    if (a <= 0) return;
    double pw = CGImageGetWidth(im), h = w * CGImageGetHeight(im) / pw, k = fmin(w, h);
    if (w > pw + .5) { fprintf(stderr, "bad handset at %.3f: %.0f pixels for %.0f\n", T, pw, w); exit(2); }
    double r = k * (kind == IPHONE ? .137 : kind == IPAD ? .024 : .105), b = k * (kind == IPHONE ? .024 : kind == IPAD ? .034 : .03), rim = fmax(2.5, k * .009);
    CGRect s = R(-w / 2, -h / 2, w, h);
    save(); shift(x, y); CGContextRotateCTM(g, angle); alpha(a);
    CGContextBeginTransparencyLayer(g, NULL);
    save();
    CGContextSetShadowWithColor(g, CGSizeMake(0, -k * .06), k * .16, CGColorCreateGenericRGB(0, .01, .05, .75));
    rounded(CGRectInset(s, -b - rim, -b - rim), r + b + rim, 0x59647a, 1);
    restore();
    rounded(CGRectInset(s, -b - rim * .55, -b - rim * .55), r + b + rim * .55, 0x2a3040, 1);
    rounded(CGRectInset(s, -b, -b), r + b, 0x020306, 1);
    save(); rounded(s, r, -1, 1); img(im, s); restore();
    if (kind == IPHONE) {        // the island, which a recording does not have
        double l = k * .311, t = k * .091, d = k * .035;
        if (h > w) rounded(R(-l / 2, -h / 2 + d, l, t), t / 2, 0, 1); else rounded(R(-w / 2 + d, -l / 2, t, l), t / 2, 0, 1);
    } else if (kind == ANDROID) dot(0, -h / 2 + k * .06, k * .028, 0, 1);
    CGContextEndTransparencyLayer(g); restore();
}

static double fit(const char *s, double z, double most) {   // the size at which it is at most so wide
    double w = title(s, 0, 0, z, white, 0, 0);
    return w > most ? z * most / w : z;
}
static void enter(const char *s, double when, double x, double y, double z, int c, double align) {
    double p = out(T, when, when + .63);
    save(); CGContextClipToRect(g, R(0, y - z * 1.05, W, 1.36 * z));
    title(s, x, y + z * 1.3 * (1 - p), z, c, p, align);
    restore();
}
static void eyebrow(const char *s, double when, double x, double y, int c, double align) {
    double u = out(T, when, when + .52);
    label(s, x, y + 12 * (1 - u), zh ? 27 : 24, zh ? MED : MONO, zh ? 4 : 3.1, c, u, align);
}

static double later;     // (what the phone's scenes take: after them T is the clock without them, but the dust drifts on)
static void bg(double level) {
    double t = T + later;
    rect(0, 0, W, H, ink, 1);
    glow(1030 + 380 * cos(.5 * t), 600 + 300 * sin(.65 * t), 1350, 840, 0x1d3974, .34 * level);
    glow(400, 1100, 900, 600, 0x32537d, .18 * level);
    for (int i = 0; i < 530; i++) {
        double n = rnd(i + 432), x = fmod(2000 * rnd(i + 31) + t * (1 + 9 * n), 2000) - 40, y = 1100 * rnd(i + 1300) + sin(t * .4 + 30 * n) * 24;
        rect(x, y, n * 2 + .8, n * 2 + .8, 0xb2caff, (.11 + .08 * sin(t + 7 * n)) * level);
    }
}

// YRemote's mark (tools/gen-icons.py's glyph, on its 512 grid; 292 wide about 256,260): the screen, its stand, the Y and
// the pointer with a gap around it.
static void poly(const double (*p)[2], int n) {
    CGContextMoveToPoint(g, p[0][0], p[0][1]);
    for (int i = 1; i < n; i++) CGContextAddLineToPoint(g, p[i][0], p[i][1]);
    CGContextClosePath(g);
}
static void glyph(int c) {
    static const double y[8][2] = { { 189.45, 181.9 }, { 243.6, 236.05 }, { 307.25, 172.4 }, { 335.75, 172.4 }, { 203.7, 304.45 }, { 175.2, 304.45 }, { 229.35, 250.3 }, { 175.2, 196.15 } };
    static const double u[7][2] = { { 0, 0 }, { 0, 1 }, { .27, .76 }, { .45, 1.13 }, { .61, 1.05 }, { .44, .69 }, { .77, .68 } };
    double ptr[7][2];
    for (int i = 0; i < 7; i++) { ptr[i][0] = 304 + u[i][0] * 112; ptr[i][1] = 262 + u[i][1] * 112; }
    col(c, 1);
    CGContextAddRect(g, R(110, 130, 292, 216)); CGContextAddRect(g, R(132, 152, 248, 172)); CGContextEOFillPath(g);
    CGContextFillRect(g, R(232, 346, 48, 26)); CGContextFillRect(g, R(186, 372, 140, 18));
    poly(y, 8); CGContextFillPath(g);
    save(); CGContextSetBlendMode(g, kCGBlendModeClear); CGContextSetLineWidth(g, 18); CGContextSetLineJoin(g, kCGLineJoinRound);
    poly(ptr, 7); CGContextDrawPath(g, kCGPathFillStroke); restore();
    poly(ptr, 7); CGContextFillPath(g);
}
static void mark(double x, double y, double width, int c, double a) {
    if (a <= 0) return;
    save(); shift(x, y); scale(width / 292); shift(-256, -260); alpha(a);
    CGContextBeginTransparencyLayer(g, NULL); glyph(c); CGContextEndTransparencyLayer(g);
    restore();
}
#define NP 5300
static double seeds[NP][2];
static void seed_mark(void) {   // points inside the mark, by its own drawing
    static uint8_t m[512][512][4];
    CGContextRef was = g;
    g = CGBitmapContextCreate(m, 512, 512, 8, 512 * 4, cs, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    shift(0, 512); CGContextScaleCTM(g, 1, -1);
    glyph(white);
    CGContextFlush(g); CGContextRelease(g);
    g = was;
    for (int n = 0, s = 1; n < NP; s++) {
        double x = 105 + 302 * rnd(2 * s), y = 125 + 270 * rnd(2 * s + 1);
        if (m[(int)y][(int)x][3] > 127) { seeds[n][0] = x - 256; seeds[n++][1] = y - 260; }
    }
}
static void swarm(double x, double y, double size, double p, double strength) {
    if (strength <= 0) return;
    glow(x, y, size * 1.8, size * 1.25, 0x2867ea, .22 * strength);
    for (int i = 0; i < NP; i++) {
        double a = rnd(i + 5), b = rnd(i + 10010), c = rnd(i + 30000), u = 1 - ease(p, .28 * a, .64 + .36 * b);
        double phase = i * 2.39996 + u * 1.74, d = (60 + 1080 * sqrt(c)) * u;
        double xx = x + seeds[i][0] * size / 292 + d * cos(phase) * 1.25, yy = y + seeds[i][1] * size / 292 + d * sin(phase) * .78;
        double r = (1.3 + b * 2.6) * (1 + u * .6);
        rect(xx - r * .5, yy - r * .5, r, r, u < .04 && b < .85 ? white : tones[i % 4], strength * (.32 + c * .67));
    }
}
#include "scenes.h"

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "film <en|zh> <takes> [first] [last] [step]\n"); return 1; }
    zh = !strcmp(argv[1], "zh");
    takes = argv[2];
    stage(zh);
    seed_mark();
    int first = argc > 3 ? atoi(argv[3]) : 0, last = argc > 4 ? atoi(argv[4]) : FPS * 65, step = argc > 5 ? atoi(argv[5]) : 1;
    for (int i = first; i < last; i += step) {
        T = i / (double)FPS;
        save(); direct(); restore(); CGContextFlush(g);
        if (fwrite(pix, 1, sizeof pix, stdout) != sizeof pix) return 1;
    }
    return 0;
}
