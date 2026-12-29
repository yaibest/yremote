// The film's drawing: Core Graphics and Core Text into one bitmap, top left origin. From ycode's launch film (the same
// author's), with Chinese type and a stage of any size. Included once by film.c and desk.c, which set W and H.
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FPS 60
#define white 0xf5f8ff
#define grey 0xa7b4c8
#define blue 0x85b9ff
#define mint 0x67e7ba
#define amber 0xffbe64
#define red 0xff827c
#define ink 0x070910
#define R CGRectMake
#define P CGPointMake
#define save() CGContextSaveGState(g)
#define restore() CGContextRestoreGState(g)
#define shift(x, y) CGContextTranslateCTM(g, x, y)
#define scale(k) CGContextScaleCTM(g, k, k)
#define alpha(a) CGContextSetAlpha(g, cl(a))
#define UNUSED __attribute__((unused))

static CGContextRef g;
static CGColorSpaceRef cs;
static uint8_t pix[H][W][4];
static double T;

static double cl(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static UNUSED double mix(double a, double b, double t) { return a + (b - a) * t; }
static double norm(double t, double a, double b) { return cl((t - a) / (b - a)); }
static double sm(double t, double a, double b) { t = norm(t, a, b); return t * t * (3 - 2 * t); }
static UNUSED double ease(double t, double a, double b) { double u = norm(t, a, b); return u * u * u / (u * u * u + pow(1 - u, 3)); }
static UNUSED double out(double t, double a, double b) { return 1 - pow(1 - norm(t, a, b), 4); }
static UNUSED double en(double a, double b) { return sm(T, a, b); }
static UNUSED double rnd(unsigned j) { j ^= j >> 16; j *= 0x7feb352du; j ^= j >> 15; j *= 0x846ca68bu; j ^= j >> 16; return j / 4294967296.; }

static void col(int c, double a) { CGContextSetRGBFillColor(g, (c >> 16) / 255., (c >> 8 & 255) / 255., (c & 255) / 255., cl(a)); }
static void rect(double x, double y, double w, double h, int c, double a) { col(c, a); CGContextFillRect(g, R(x, y, w, h)); }
static UNUSED void dot(double x, double y, double r, int c, double a) { col(c, a); CGContextFillEllipseInRect(g, R(x - r, y - r, 2 * r, 2 * r)); }
static void rounded(CGRect box, double r, int c, double a) {   // c < 0: clips to it
    CGPathRef p = CGPathCreateWithRoundedRect(box, r, r, NULL);
    CGContextAddPath(g, p);
    CGPathRelease(p);
    if (c < 0) CGContextClip(g);
    else { col(c, a); CGContextFillPath(g); }
}
static void glow(double x, double y, double w, double h, int c, double a) {
    if (a <= 0) return;
    CGFloat stops[] = { 0, .24, .52, .8, 1 }, f[] = { 1, .72, .29, .046, 0 }, colors[20];
    for (int j = 0; j < 5; j++) {
        for (int k = 0; k < 3; k++) colors[4 * j + k] = ((c >> (16 - 8 * k)) & 255) / 255.;
        colors[4 * j + 3] = cl(a * f[j]);
    }
    CGGradientRef grad = CGGradientCreateWithColorComponents(cs, colors, stops, 5);
    save(); shift(x, y); CGContextScaleCTM(g, w, h);
    CGContextDrawRadialGradient(g, grad, P(0, 0), 0, P(0, 0), 1, 0);
    restore();
    CGGradientRelease(grad);
}
static UNUSED void vgrad(CGRect box, int a, int b) {
    CGFloat c[8] = { (a >> 16) / 255., (a >> 8 & 255) / 255., (a & 255) / 255., 1, (b >> 16) / 255., (b >> 8 & 255) / 255., (b & 255) / 255., 1 };
    CGGradientRef grad = CGGradientCreateWithColorComponents(cs, c, NULL, 2);
    save(); CGContextClipToRect(g, box);
    CGContextDrawLinearGradient(g, grad, P(0, box.origin.y), P(0, box.origin.y + box.size.height), 0);
    restore();
    CGGradientRelease(grad);
}

enum { BOLD, MED, MONO, REG };
static CTFontRef fonts[4];
static double label(const char *s, double x, double base, double z, int font, double kern, int c, double a, double align) {
    if (!s[0]) return 0;
    CTFontRef face = CTFontCreateCopyWithAttributes(fonts[font], z, NULL, NULL);
    CFStringRef str = CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8);
    CFNumberRef spacing = CFNumberCreate(NULL, kCFNumberDoubleType, &kern);
    const void *k[] = { kCTFontAttributeName, kCTKernAttributeName, kCTForegroundColorFromContextAttributeName };
    const void *v[] = { face, spacing, kCFBooleanTrue };
    CFDictionaryRef d = CFDictionaryCreate(NULL, k, v, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef styled = CFAttributedStringCreate(NULL, str, d);
    CTLineRef l = CTLineCreateWithAttributedString(styled);
    double w = CTLineGetTypographicBounds(l, NULL, NULL, NULL) - kern;
    if (a > 0) {
        save(); shift(x - align * w, base); CGContextScaleCTM(g, 1, -1);
        CGContextSetTextMatrix(g, CGAffineTransformIdentity);
        CGContextSetTextPosition(g, 0, 0);
        col(c, a);
        CTLineDraw(l, g);
        restore();
    }
    CFRelease(l); CFRelease(styled); CFRelease(d); CFRelease(spacing); CFRelease(str); CFRelease(face);
    return w;
}
static UNUSED double title(const char *s, double x, double y, double z, int c, double a, double align) { return label(s, x, y, z, BOLD, -.014 * z, c, a, align); }
static UNUSED double mono(const char *s, double x, double y, double z, int c, double a, double align) { return label(s, x, y, z, MONO, 0, c, a, align); }

static void img(CGImageRef im, CGRect dest) {
    save(); shift(dest.origin.x, dest.origin.y + dest.size.height); CGContextScaleCTM(g, 1, -1);
    CGContextDrawImage(g, R(0, 0, dest.size.width, dest.size.height), im);
    restore();
}

// A film read frame by frame through ffmpeg, forwards; several at once (each its own reader).
typedef struct { char path[300]; FILE *f; int frame, w, h; unsigned char *data; double fps; CGImageRef now; } reel;
static UNUSED CGImageRef movie(const char *path, double seconds) {
    static reel reels[16];
    reel *r = reels;
    while (r->path[0] && strcmp(r->path, path)) if (++r == reels + 16) { fprintf(stderr, "too many films\n"); exit(1); }
    char cmd[700];
    if (!r->path[0]) {
        snprintf(cmd, sizeof cmd, "ffprobe -v error -select_streams v:0 -show_entries stream=width,height,r_frame_rate -of csv=p=0 '%s'", path);
        FILE *f = popen(cmd, "r");
        int num, den;
        if (!f || fscanf(f, "%d,%d,%d/%d", &r->w, &r->h, &num, &den) != 4 || pclose(f) || den <= 0) { fprintf(stderr, "no film %s\n", path); exit(1); }
        r->fps = num / (double)den;
        r->data = malloc((size_t)r->w * r->h * 4);
        r->frame = -1;
        snprintf(r->path, sizeof r->path, "%s", path);
    }
    int n = (int)round(fmax(0, seconds) * r->fps);
    if (r->now && r->frame == n) return r->now;
    if (!r->f || n < r->frame || n - r->frame > 90) {
        if (r->f) pclose(r->f);
        snprintf(cmd, sizeof cmd, "ffmpeg -nostdin -v fatal -ss %.8f -i '%s' -f rawvideo -pix_fmt bgra -", fmax(0, (n - .3) / r->fps), path);
        r->f = popen(cmd, "r");
        r->frame = n - 1;
    }
    size_t bytes = (size_t)r->w * r->h * 4;
    while (r->frame < n) {
        if (fread(r->data, 1, bytes, r->f) != bytes) {   // (past its end: its last picture stays)
            if (r->now) return r->now;
            fprintf(stderr, "short film %s at %d\n", path, n);
            exit(1);
        }
        r->frame++;
    }
    if (r->now) CGImageRelease(r->now);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, r->data, bytes, NULL);
    r->now = CGImageCreate(r->w, r->h, 8, 32, r->w * 4, cs, kCGBitmapByteOrder32Little | kCGImageAlphaNoneSkipFirst, dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    return r->now;
}

// Swept, gently undulating strands of dots with perspective and depth falloff.
static UNUSED void wave(double clock, double y0, double height, double power, int color, double slant) {
    if (power < .01) return;
    for (int j = 0; j < 36; j++)
        for (int i = 0; i < 132; i++) {
            double v = j / 36., u = i / 132., k = u * 6.283 + clock;
            double d = sin(k * 1.4 + v * 4 - clock * .45), r = 1.25 + d * .91;
            double x = 2110 * u - 95 + 83 * sin(4 * v + clock + u * 3);
            double y = y0 + height * (.66 * sin(k + v * 2) + v - .5 + .27 * cos(k * 1.6 - v * 2)) + (u - .5) * slant;
            rect(x, y, r, r, color, power * (.08 + .56 * pow(.5 + .5 * d, 2)) * (.4 + .6 * pow(cos(v * 6), 2)));
        }
}

static void stage(bool zh) {
    cs = CGColorSpaceCreateDeviceRGB();
    g = CGBitmapContextCreate(pix, W, H, 8, W * 4, cs, kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little);
    if (!g) exit(1);
    shift(0, H); CGContextScaleCTM(g, 1, -1);
    CGContextSetInterpolationQuality(g, kCGInterpolationHigh);
    const char *en[] = { ".AppleSystemUIFont", ".AppleSystemUIFont", "Menlo-Regular", ".AppleSystemUIFont" };
    const char *cn[] = { "PingFangSC-Semibold", "PingFangSC-Medium", "Menlo-Regular", "PingFangSC-Regular" };
    const CGFloat weight[] = { .4, .23, 0, 0 };
    for (int i = 0; i < 4; i++) {
        if (zh || i == MONO) {
            CFStringRef n = CFStringCreateWithCString(NULL, (zh ? cn : en)[i], kCFStringEncodingUTF8);
            fonts[i] = CTFontCreateWithName(n, 32, NULL);
            CFRelease(n);
        } else {   // (the system's own, at its weight)
            CTFontRef base = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 32, NULL);
            CFNumberRef w = CFNumberCreate(NULL, kCFNumberCGFloatType, &weight[i]);
            CFDictionaryRef tr = CFDictionaryCreate(NULL, (const void *[]){ kCTFontWeightTrait }, (const void *[]){ w }, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFDictionaryRef at = CFDictionaryCreate(NULL, (const void *[]){ kCTFontTraitsAttribute }, (const void *[]){ tr }, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CTFontDescriptorRef fd = CTFontDescriptorCreateWithAttributes(at);
            fonts[i] = CTFontCreateCopyWithAttributes(base, 32, NULL, fd);
            CFRelease(fd); CFRelease(at); CFRelease(tr); CFRelease(w); CFRelease(base);
        }
    }
}
