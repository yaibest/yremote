// The scenes, by the film's clock T. A take's own clock starts where its recording does (site/tools/scenes.txt: after "r 1").

// Opening: the computers that have what is needed, each somewhere else; they fall into the mark.
static void computer(int id, double x, double y, double angle, double z, double at) {
    static const char *const en[][3] = { { "Office workstation", "harbor-final.mp4", "The only copy" }, { "Render node 02", "shot 014", "Still rendering" },
        { "Home Mac mini", "tax-2026.pdf", "On the desktop" }, { "Studio PC", "Project Harbor", "Left open" }, { "Test bench", "Build 412", "Waiting for you" },
        { "Lab server", "nightly.log", "One line to read" } };
    static const char *const cn[][3] = { { "办公室工作站", "harbor-final.mp4", "只有这一份" }, { "渲染节点 02", "镜头 014", "还在渲染" },
        { "家里的 Mac mini", "报税表.pdf", "就在桌面上" }, { "工作室电脑", "Harbor 工程", "还开着" }, { "测试台", "Build 412", "等你看一眼" },
        { "实验室服务器", "nightly.log", "只差看一行" } };
    const char *const *s = (zh ? cn : en)[id];
    int c = tones[id % 4];
    double a = out(T, at, at + .53), b = ease(T, 1.95 + .027 * id, 2.65 + .027 * id), d = ease(T, 3.24 + .022 * id, 3.98 + .022 * id);
    if (a <= 0 || d >= 1) return;
    save();
    double dx = (x - 960) * (1 + .32 * b), dy = y - 540 + (id % 2 == 0 ? -1 : 1) * b * 320;
    shift(960 + dx * (1 - d), 540 + dy * (1 - d) + (1 - a) * 230 - 15 * T);
    CGContextRotateCTM(g, angle * (.7 + b * .45) - d * .5);
    scale(z * (.84 + .16 * a) * (1 + .022 * T) * (1 - .6 * d));
    alpha(a * (1 - .56 * b) * (1 - d));
    CGContextBeginTransparencyLayer(g, NULL);
    // a screen on its stand
    rounded(R(-60, 170, 120, 46), 4, 0x2a3345, 1); rounded(R(-130, 212, 260, 16), 8, 0x3a465c, 1);
    rounded(R(-381.5, -196.5, 763, 373), 23, 0x7686a2, .63); rounded(R(-380, -195, 760, 370), 22, 0x141823, 1);
    save(); rounded(R(-364, -179, 728, 338), 12, -1, 1);
    static const int sky[][2] = { { 0x20407c, 0x0d1830 }, { 0x5a2f3c, 0x1a1020 }, { 0x1d5a54, 0x0c1c22 }, { 0x4a2a55, 0x160f22 } };
    vgrad(R(-364, -179, 728, 338), sky[id % 4][0], sky[id % 4][1]);
    glow(180, 150, 420, 210, c, .3);
    restore();
    label(s[0], -326, -112, 46, BOLD, -.4, white, 1, 0);
    rounded(R(-326, -56, 470, 138), 16, 0x0b0f18, .8);
    rounded(R(-300, -26, 62, 78), 8, c, .9); rect(-286, 2, 34, 5, 0x0b0f18, .7); rect(-286, 16, 34, 5, 0x0b0f18, .7); rect(-286, 30, 22, 5, 0x0b0f18, .7);
    label(s[1], -216, 6, 34, MED, 0, white, 1, 0);
    double v = sm(T, at + .5, at + .66);
    label(s[2], -216, 52, 28, REG, 0, grey, v, 0);
    dot(312, -128, 9 + 2 * sin(7 * T), c, v);
    CGContextEndTransparencyLayer(g); restore();
}
static void opening(void) {
    bg(1.35);
    wave(.9 * T, 540, 300, .85, blue, 380);
    computer(0, 597, 333, -.088, 1.0, -.23); computer(1, 1330, 765, .065, .98, .18);
    computer(2, 1400, 276, .11, .86, .5); computer(3, 380, 803, .057, .8, .8);
    computer(4, 925, 505, -.038, 1.04, 1.12); computer(5, 912, 855, -.093, .8, 1.51);
    double in = out(T, 2.01, 2.56), away = ease(T, 3.22, 3.79);
    if (T > 2) {
        save(); shift(960, 540); scale((.82 + in * .18 + .035 * (T - 2)) * (1 - away * .44));
        glow(0, 0, 1080, 330, 0x04060c, .99 * in * (1 - away));
        const char *s = S("It’s on the other computer.", "东西在另一台电脑上？");
        title(s, 0, 46 - 120 * (1 - in), fit(s, 150, 1560), white, in * (1 - away), .5);
        restore();
    }
    double dissolve = en(3.27, 3.79), pulse = en(4.19, 4.5);
    if (dissolve > 0) {
        rect(0, 0, W, H, ink, .82 * dissolve);
        double zoom = ease(T, 4.69, 5.14), width = (310 - 17 * en(4.1, 4.72)) * (1 + zoom * 8);
        swarm(960, 540, width, norm(T, 3.43, 4.53), dissolve * (1 - pulse * .88) * (1 - zoom));
        mark(960, 540, width, white, pulse * (1 - zoom));
        glow(960, 540, 950, 400, 0x347bf6, .23 * (1 - zoom) * pulse);
    }
}

static void brand(void) {
    double u = out(T, 5, 5.87), end = ease(T, 8.91, 9.58);
    bg(1.4);
    wave(.74 * T, 640, 283, 1.18, blue, -360);
    save(); shift(0, -51 * en(6.76, 9.73) - 1220 * end);
    double i = out(T, 5, 5.5);
    mark(838, 101, 64, white, i);
    label("YREMOTE", 888, 113, 34, MONO, 7.5, white, i, 0);
    if (zh) {
        enter("任何一台电脑，", 5, 960 + 22, 262, 116, white, 1);
        enter("就在眼前。", 5.31, 960 + 22, 262, 116, blue, 0);
    } else {
        enter("Any computer.", 5, 960 + 56, 258, 111, white, 1);
        enter("Right here.", 5.31, 960 + 84, 258, 111, blue, 0);
    }
    label(S("See it. Use it. From anywhere.", "看得见，用得上，像坐在它面前。"), 960, 334, 41, MED, -.2, grey, en(5.52, 6.05), .5);
    const char *w[] = { S("Screen", "画面"), S("Files", "文件"), S("Terminal", "终端"), S("Ports", "端口"), S("Phone", "手机") };
    static const double pos[] = { 480, 720, 960, 1200, 1440 };
    for (int j = 0; j < 5; j++) {
        double a = out(T, 5.91 + j * .14, 6.4 + j * .14);
        label(w[j], pos[j], 424 + (1 - a) * 18, 34, MED, 0, white, a, .5);
        if (j < 4) dot((pos[j] + pos[j + 1]) * .5, 413, 5, blue, a);
    }
    restore();
    double width = 1510 + 130 * u + 43 * (T - 5) + end * 725, y = mix(1090, 491, u) - 51 * en(6.76, 9.73) - end * 1190;
    glow(960, y + 200, 1250, 560, 0x497edd, .25);
    window(pic("home"), 960, y + width * .3125, width, 0);
}

// 9.5 to 16.6: one take, from the card's click to the text on the other computer's screen.
static void connect(void) {
    double t = T - 9.5, u = out(T, 9.5, 9.94), whole = ease(T, 10.5, 11.5), up = ease(T, 11.75, 12.65), push = ease(T, 14.1, 15.1);
    bg(1.4);
    wave(T * .54, 655, 276, 1.15 * (1 - .4 * up), mint, 210);
    if (up < 1) {
        save(); shift(0, -420 * up); alpha(1 - up); CGContextBeginTransparencyLayer(g, NULL);
        eyebrow(S("OFFICE WORKSTATION", "办公室工作站"), 9.5, 960, 190, mint, .5);
        enter(S("One click away.", "点一下，就到了。"), 9.5, 960, 330, 118, white, .5);
        CGContextEndTransparencyLayer(g); restore();
    }
    double sx = mix(mix(290, 0, whole), 562, push), sy = mix(mix(60, 0, whole), 186, push);
    double sw = mix(mix(860, 1440, whole), 812, push), sh = mix(mix(400, 810, whole), 560, push);
    double w = mix(mix(1520 + 60 * u, 1560, whole) + 60 * up, 1160 + 14 * (T - 15), push);
    double cx = mix(960, 1240, push), top = mix(mix(410 + 110 * (1 - u), 540 - w * sh / sw / 2, up), 540 - w * sh / sw / 2, push);
    double at = .75 + t;
    if (at > 1.69) at += .6;   // (the wait for the first picture, longer in a take than it is: site/README.md)
    shot(take("connect", at), sx, sy, sw, sh, cx - w * .5, top, w, 28);
    if (T > 14.7) {
        eyebrow(S("THEIR SCREEN", "对方的屏幕"), 14.8, 112, 396, blue, 0);
        enter(S("Sharp down", "小字号，"), 14.85, 106, 520, zh ? 100 : 92, white, 0);
        enter(S("to the text.", "也看得清。"), 14.98, 106, zh ? 640 : 624, zh ? 100 : 92, blue, 0);
    }
}
static void switching(void) {
    double t = T - 16.6, u = out(T, 16.6, 17.1);
    bg(1.3);
    wave(T * .55, 880, 178, .95, blue, -158);
    eyebrow(S("UP TO 8 AT ONCE", "最多同时 8 台"), 16.6, 960, 176, blue, .5);
    const char *s = S("Three computers. One window.", "三台电脑，一个窗口。");
    enter(s, 16.63, 960, 318, fit(s, 114, 1700), white, .5);
    static const double from[] = { 2.75, 5.8, 8.6 };   // (each round: the pointer goes, clicks, the picture is there)
    int n = t < 1.27 ? 0 : t < 2.54 ? 1 : 2;
    double w = 1580 + 70 * u + 24 * t;
    shot(take("switch", from[n] + (t - 1.27 * n)), 0, 330, 900, 400, 960 - w * .5, 410 + 130 * (1 - u), w, 28);
}
static void files(void) {
    double t = T - 20.4, u = out(T, 20.4, 20.9), sent = out(t, 1.12, 1.6), at = t < 1 ? .9 + 1.6 * t : 2.5 + .85 * (t - 1);
    bg(1.3);
    wave(T * .5, 760, 220, .9, amber, 190);
    eyebrow(S("FILES", "文件"), 20.4, 960, 176, amber, .5);
    const char *s = S("Files, both ways.", "文件，来去都行。");
    enter(s, 20.42, 960, 318, 114, white, .5);
    double w = 1600 + 70 * u + 24 * t;
    CGImageRef im = take("files", at);
    shot(im, 283, 55, 1154, mix(456, 309, sent), 960 - w * .5, 410 + 130 * (1 - u), w, 28);
    if (sent > 0) {   // (the same picture's foot: the transfer as it runs)
        save(); alpha(sent);
        shot(im, 283, 724, 1154, 82, 960 - w * .5, 410 + w * 309 / 1154 + 24 + 90 * (1 - sent), w, 24);
        restore();
    }
}
static void terminal(void) {
    double t = T - 24, u = out(T, 24, 24.5);
    bg(1.35);
    wave(-T * .5, 640, 240, .9, mint, 150);
    eyebrow(S("TERMINAL", "终端"), 24, 960, 176, mint, .5);
    const char *s = S("A shell over there.", "那边的命令行。");
    enter(s, 24.03, 960, 318, 114, white, .5);
    double w = 1560 + 60 * u + 24 * t;
    shot(take("terminal", .45 + t * 1.75), 284, 8, 860, 380, 960 - w * .5, 410 + 130 * (1 - u), w, 28);
}
static void ports(void) {
    double u = out(T, 26.5, 27.1), w = 1130 + 34 * (T - 26.5);
    bg(1.35);
    wave(T * .45, 915, 145, .68, blue, 260);
    shot(pic("ports"), 484, 74, 752, 264, 1290 + 700 * (1 - u) - w * .5, 540 - w * .1755, w, 28);
    eyebrow(S("PORT FORWARDING", "端口映射"), 26.5, 112, 396, blue, 0);
    enter(S("Its ports,", "它的端口，"), 26.53, 106, 520, zh ? 106 : 104, white, 0);
    enter(S("on yours.", "在本机打开。"), 26.66, 106, zh ? 650 : 640, zh ? 92 : 104, blue, 0);
}
static void control(void) {
    double t = T - 29.5, u = out(T, 29.5, 30.05), w = 1120 + 30 * t;
    bg(1.2);
    wave(T * .52, 851, 170, .88, mint, -230);
    shot(take("control", .75 + t), 780, 12, 656, 560, 1290 + 120 * (1 - u) - w * .5, 540 - w * .427, w, 28);
    eyebrow(S("CONTROL CENTER", "控制中心"), 29.5, 112, 396, mint, 0);
    enter(S("Every switch,", "所有开关，"), 29.54, 106, 520, zh ? 106 : 88, white, 0);
    enter(S("one place.", "都在一处。"), 29.67, 106, zh ? 650 : 626, zh ? 106 : 88, white, 0);
}

// The phone, 32.5 to 46.5: PHONE seconds the rest of the film's clock does not count (direct, below).
#define PHONE 14.
static double after(double u, const double (*k)[2], int n) {   // a take's own time at u: straight between these (film, take)
    for (int i = 1; i < n; i++) if (u < k[i][0] || i == n - 1) return k[i - 1][1] + (u - k[i - 1][0]) * (k[i][1] - k[i - 1][1]) / (k[i][0] - k[i - 1][0]);
    return 0;
}
#define AT(u, ...) after(u, (const double[][2]){ __VA_ARGS__ }, sizeof (double[][2]){ __VA_ARGS__ } / sizeof(double[2]))
// The takes' own seconds, by the scene's (site/tools/phone.sh says what is in each).
#define OPEN  AT(t, { 0, .2 }, { 1.55, 1.75 }, { 1.57, 3.2 }, { 3, 4.7 })       // the wait for the picture is cut
#define PAD   AT(u, { 0, .6 }, { 3.6, 5.4 })
#define WIDE  AT(u, { 0, .5 }, { 3.2, 5.5 })
#define FILES AT(u, { 0, 0 }, { 2.2, 2.6 })
#define KEYS  AT(u, { 0, .4 }, { 2.2, 3.8 })
#define TERM  AT(u, { 0, .5 }, { 2.2, 5.5 })
static void phone(void) {
    double t = T - 32.5;
    bg(1.4);
    if (t < 3) {               // taken out of a pocket: the list, a tap, its screen
        double u = out(t, 0, .7), go = ease(t, 2.6, 3.1);
        wave(T * .6, 700, 280, 1.15, mint, -260);
        glow(1370, 560, 760, 620, 0x2f7f74, .26 * u);
        eyebrow("IPHONE  ·  IPAD  ·  ANDROID", 32.5, 112, 396, mint, 0);
        enter(S("In your pocket,", "掏出手机，"), 32.52, 106, 520, zh ? 106 : 92, white, 0);
        enter(S("too.", "也在眼前。"), 32.68, 106, zh ? 650 : 634, zh ? 106 : 92, mint, 0);
        handset(take("phone-open", OPEN), IPHONE, 1370 + 30 * go, 620 + 900 * (1 - u) - 14 * t, 520 + 90 * go, .10 * (1 - u) - .035 + .035 * go, 1);
    } else if (t < 6.6) {      // the picture above, the pad below
        double u = t - 3;
        wave(T * .6, 700, 280, 1.15, blue, 210);
        glow(1400, 560, 800, 640, 0x2b57a8, .3);
        eyebrow(S("ONE HAND", "单手就行"), 35.5, 112, 396, blue, 0);
        enter(S("See it above.", "上面看，"), 35.5, 106, 520, zh ? 110 : 96, white, 0);
        enter(S("Steer below.", "下面划。"), 35.64, 106, zh ? 654 : 638, zh ? 110 : 96, blue, 0);
        handset(take("phone-pad", PAD), IPHONE, 1400, 540, 454 + 6 * u, 0, 1);
    } else if (t < 9.8) {      // turned: all of the screen
        double u = t - 6.6, v = ease(u, .1, 1.0);
        wave(T * .55, 640, 260, 1.1, amber, -200);
        glow(960, 640, 1150, 560, 0x7a4a2c, .3 * v);
        double w = mix(1330, 1500, v) + 14 * u;
        handset(take("phone-wide", WIDE), IPHONE, 960, mix(560, 640, v), w, -1.5708 * (1 - v), out(u, 0, .22));
        eyebrow(S("TURN IT", "横过来"), 39.75, 960, 100, amber, .5);
        const char *s = S("The whole desktop.", "就是整个桌面。");
        enter(s, 39.75, 960, 218, 104, white, .5);
    } else if (t < 12) {       // what else it has
        double u = t - 9.8;
        wave(-T * .55, 640, 260, 1.1, mint, 190);
        const char *s = S("Files, keys, a shell. All of it.", "文件、键盘、终端，一样不少。");
        enter(s, 42.3, 960, 190, fit(s, 112, 1720), white, .5);
        const char *n[] = { "phone-load", "phone-keys", "phone-term" };
        double at[] = { FILES, KEYS, TERM };
        for (int j = 0; j < 3; j++) {
            double a = out(u, .06 + .1 * j, .7 + .1 * j);
            handset(take(n[j], at[j]), IPHONE, 960 + (j - 1) * (505 + 10 * u), (j == 1 ? 760 : 800) + 700 * (1 - a) - 12 * u, 410, (j - 1) * .045 * (2 - a), a);
        }
    } else {                   // each of them
        double u = t - 12, a = out(u, 0, .6), b = out(u, .1, .7), c = out(u, .2, .8);
        wave(T * .6, 700, 280, 1.2, blue, -300);
        glow(960, 600, 1200, 560, 0x335fb4, .3);
        enter(S("iPhone. iPad. Android.", "iPhone、iPad、Android。"), 44.5, 960, 180, 112, white, .5);
        handset(pic("tablet-desk"), IPAD, 960, 610 + 500 * (1 - a), 920 + 22 * u, 0, a);
        handset(pic("phone-pad"), IPHONE, 360 - 14 * u, 640 + 600 * (1 - b), 310, -.05, b);
        handset(pic("android-pad"), ANDROID, 1560 + 14 * u, 640 + 600 * (1 - c), 318, .05, c);
        label(S("Phone and tablet apps are in testing", "手机和平板应用正在测试"), 960, 1040, 26, MED, .4, grey, en(44.9, 45.3), .5);
    }
}

// What the relay sees: words go in at one end and come out at the other; in between, only noise.
static void security(void) {
    double t = T - 32.5, u = out(T, 32.5, 33.1);
    bg(1.1);
    wave(-T * 1.28, 640, 200, .8, blue, -100);
    eyebrow(S("END-TO-END ENCRYPTED", "端到端加密"), 32.5, 960, 206, blue, .5);
    const char *s = S("The relay sees only noise.", "中转只看得到乱码。");
    enter(s, 32.55, 960, 356, fit(s, 124, 1700), white, .5);
    static const char hex[] = "0123456789abcdef";
    double y = 690 + (1 - u) * 160;
    static const double at[] = { 330, 960, 1590 };
    const char *name[] = { S("You", "你"), S("Relay", "中转"), S("Office workstation", "办公室工作站") };
    save(); alpha(u); CGContextBeginTransparencyLayer(g, NULL);
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 27; i++) {
            double x = mix(at[side] + 215, at[side + 1] - 215, fmod(i / 27. + t * .45, 1));
            dot(x, y, 3.4, blue, .85);
        }
    for (int j = 0; j < 3; j++) {
        double x = at[j];
        rounded(R(x - 201.5, y - 116.5, 403, 233), 25, j == 1 ? 0x41506b : 0x6b9ae6, .8);
        rounded(R(x - 200, y - 115, 400, 230), 24, 0x0f1420, 1);
        label(name[j], x, y + 172, 36, MED, 0, j == 1 ? grey : white, 1, .5);
        if (j != 1) {
            label("$ open harbor", x - 160, y - 34, 32, MONO, 0, white, 1, 0);
            label("frame 1024", x - 160, y + 18, 32, MONO, 0, mint, 1, 0);
            label("copied  281 MB", x - 160, y + 70, 32, MONO, 0, amber, 1, 0);
        } else
            for (int r = 0; r < 4; r++) {
                char line[20];
                for (int k = 0; k < 17; k++) line[k] = k % 3 == 2 ? ' ' : hex[(int)(16 * rnd((unsigned)(k + 40 * r + 977 * (int)(T * 14))))];
                line[17] = 0;
                mono(line, x, y - 58 + r * 46, 31, 0x7f8da6, .95, .5);
            }
    }
    CGContextEndTransparencyLayer(g); restore();
}
static void toolkit(void) {
    bg(1.35);
    wave(T * .79, 720, 240, 1.25, blue, -340);
    if (T < 37.5) {
        const char *heads[] = { S("Displays.", "多显示器"), S("Sound.", "声音"), S("Recording.", "截图录像") };
        static const double at[] = { 5.55, 6.75, 9.45 };
        int n = (int)(T - 34.5);
        double t = T - 34.5 - n, u = out(t, 0, .57), w = 1090 + t * 50;
        shot(take("control", at[n] + t * .3), 780, 12, 656, 560, 1290 + 590 * (1 - u) - w * .5, 540 - w * .427, w, 28);
        for (int j = 0; j < 3; j++) title(heads[j], 106, 448 + j * 118, zh ? 98 : 96, j == n ? white : grey, j == n ? 1 : .42, 0);
    } else if (T < 38.65) {
        double u = out(T, 37.5, 38.11), cut = 1920 * (1 - ease(T, 37.56, 38.56)), w = 1480 + 170 * u, x = 960;
        window(pic("home"), x, 559, w, 0);
        save(); CGContextClipToRect(g, R(cut, 0, W, H)); window(pic("home-light"), x, 559, w, 0); restore();
        if (cut > x - w * .5 && cut < x + w * .5) rect(cut - 2, 559 - w * .3125, 4, w * .625, blue, 1);
    } else {
        double u = out(T, 38.65, 39.17);
        window(pic("session"), 960, 541, 1580 + 110 * u, 0);
        rect(0, 0, W, H, 0x050910, .67);
        glow(960, 542, 925, 455, 0x000512, .65);
        enter(S("Native. Built in C.", "原生应用，纯 C 编写。"), 38.65, 960, 590, zh ? 140 : 158, white, .5);
    }
}
static void metrics(void) {
    bg(.71);
    int n = (int)((T - 40) / 2), color = n == 0 ? blue : n == 1 ? mint : amber;
    double at = 40 + 2 * n, v = out(T, at, at + .79), z = ease(T, at + 1.7, at + 2.18), move = (1 - v) * 340 - 255 * z;
    wave(T * .89, 820, 195, .98, color, -390);
    wave(1.13 + T * .63, 261, 175, .44, color, -310);
    glow(960, 565, 880, 522, color, .09);
#include "numbers.h"
    double ws = title(marks[n], 0, 0, 318, white, 0, 0), wu = title(units[n], 0, 0, 201, color, 0, 0);
    save(); shift(960, 540 + move); scale(1 + .046 * (T - at));
    alpha((1 - z) * v); CGContextBeginTransparencyLayer(g, NULL);
    double x = -(ws + 28 + wu) * .5;
    title(marks[n], x, 48, 318, white, 1, 0);
    title(units[n], x + ws + 28, 48, 201, color, 1, 0);
    label(caps[n], 0, 185, zh ? 58 : 60, MED, zh ? 0 : -.8, white, 1, .5);
    CGContextEndTransparencyLayer(g); restore();
    label(S("LAB MEASUREMENTS    /    M4 MAC MINI    /    1080p", "实验室实测    /    M4 Mac mini    /    1080p"), 960, 984, 24, zh ? MED : MONO, 1.5, grey, .86, .5);
}
static void endcard(void) {
    bg(1.14);
    double u = norm(T, 46, 47.57), solid = en(47.12, 47.61), w = 225 + 40 * (1 - solid);
    wave(.52 * T, 721, 286, .62, blue, -450);
    swarm(960, 275, w, u, 1 - solid);
    mark(960, 275, w, white, solid);
    double a = out(T, 46.93, 47.74);
    label("YREMOTE", 960, 469, 51, MONO, 13 + 20 * (1 - a), white, a, .5);
    enter(S("Any computer. Right here.", "任何一台电脑，就在眼前。"), 47.21, 960, 659, zh ? 122 : 117, white, .5);
    double b = out(T, 47.68, 48.29);
    label(S("Free and open source   ·   macOS and Windows   ·   phone apps in testing", "免费开源   ·   macOS、Windows   ·   手机应用测试中"), 960, 753 + 22 * (1 - b), 39, REG, .15, grey, b, .5);
    a = out(T, 48, 48.62);
    double width = mono("github.com/yaibest/yremote", 960, 901, 42, blue, a, .5);
    rect(960 + width * .5 + 9, 865, 19, 41, blue, a * (.6 + .4 * cos(8 * T)));
    rect(0, 0, W, H, ink, en(50.47, 51.05));
}
static void direct(void) {
    double now = T;
    if (T >= 32.5 && T < 32.5 + PHONE) { phone(); return; }
    if (T >= 32.5) { later = PHONE; T -= PHONE; }
    if (T < 5) opening();
    else if (T < 9.5) brand();
    else if (T < 16.6) connect();
    else if (T < 20.4) switching();
    else if (T < 24) files();
    else if (T < 26.5) terminal();
    else if (T < 29.5) ports();
    else if (T < 32.5) control();
    else if (T < 34.5) security();
    else if (T < 40) toolkit();
    else if (T < 46) metrics();
    else endcard();
    later = 0;
    T = now;
}
