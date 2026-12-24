/* yremote-lab keycheck on macOS: keys injected as a host injects them (os/inject_mac.c), read back as an application gets
 * them, in a small panel that takes the keyboard for about two seconds without coming to the front. Not run by
 * tests/run.sh: it needs Accessibility and a desktop, and takes the keys of whoever types; it refuses when somebody did
 * in the last 5 s. What it checks is what a person saw go wrong (docs/lab.md "键盘"). */
#import <Cocoa/Cocoa.h>
#include "yremote/os/inject.h"

#include <stdio.h>
#include <string.h>

int lab_keycheck(void);

static NSMutableString *got;
static CGEventFlags last;
static int repeats;
static bool composing;   /* the view takes text as an application does, through this computer's input method */

@interface KeyView : NSTextView
@end
@implementation KeyView
- (void)keyDown:(NSEvent *)e {
    if (composing) { [super keyDown:e]; return; }
    [got appendString:e.characters.length ? e.characters : @"?"];
    last = (CGEventFlags)e.modifierFlags;
    repeats += e.isARepeat;
}
- (BOOL)performKeyEquivalent:(NSEvent *)e { if (e.type == NSEventTypeKeyDown) [self keyDown:e]; return YES; }
@end
@interface KeyPanel : NSPanel
@end
@implementation KeyPanel
- (BOOL)canBecomeKeyWindow { return YES; }
@end

static void pump(double s) {
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:s];
    NSEvent *e;
    while ((e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:end inMode:NSDefaultRunLoopMode dequeue:YES])) [NSApp sendEvent:e];
}

/* until n characters came, or 2 s; then a little more, for one too many */
static void wait_for(NSUInteger n) {
    for (int i = 0; i < 100 && got.length < n; i++) pump(0.02);
    pump(0.03);
}

static KeyPanel *panel;
static bool key(uint16_t usage, bool down, int caps) {   /* caps: -1 not said */
    if (!panel.isKeyWindow) return false;   /* (somebody clicked elsewhere: nothing more is typed) */
    yr_inj e = { .kind = YR_INJ_KEY, .usage = usage, .down = down, .locked = caps >= 0, .caps = (int8_t)caps, .num = -1 };
    return yr_inject(&e) == 0;
}

static bool has_flag(CGEventFlags f) { return (last & f) != 0; }

static int said(const char *what, const char *want, bool also) {
    bool ok = also && !strcmp(got.UTF8String, want);
    printf("keycheck: %s: %s (got \"%s\", wanted \"%s\")\n", what, ok ? "ok" : "FAIL", got.UTF8String, want);
    [got setString:@""];
    return !ok;
}

int lab_keycheck(void) {
    @autoreleasepool {
        if (!yr_inject_allowed(false)) { printf("keycheck: no Accessibility permission: not run\n"); return 2; }
        if (CGEventSourceSecondsSinceLastEventType(kCGEventSourceStateHIDSystemState, kCGAnyInputEventType) < 5) {
            printf("keycheck: somebody is using this computer: not run\n");
            return 2;
        }
        bool caps_was = (CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState) & kCGEventFlagMaskAlphaShift) != 0;
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        panel = [[KeyPanel alloc] initWithContentRect:NSMakeRect(40, 40, 220, 40)
                                            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskNonactivatingPanel
                                              backing:NSBackingStoreBuffered defer:NO];
        panel.level = NSFloatingWindowLevel;
        got = [NSMutableString new];
        KeyView *v = [[KeyView alloc] initWithFrame:NSMakeRect(0, 0, 220, 40)];
        panel.contentView = v;
        [panel makeKeyAndOrderFront:nil];
        [panel makeFirstResponder:v];
        pump(0.3);
        int bad = 0;
        if (!panel.isKeyWindow) { printf("keycheck: the panel did not get the keyboard: nothing typed\n"); return 2; }
        for (int i = 0; i < 10; i++) {   /* Shift+A, then a, all at once: what a relay or a lost packet makes of typing */
            key(0xe1, true, 0); key(0x04, true, 0); key(0x04, false, 0); key(0xe1, false, 0);
            key(0x04, true, 0); key(0x04, false, 0);
        }
        wait_for(20);
        bad += said("Shift with no gaps", "AaAaAaAaAaAaAaAaAaAa", true);
        key(0xe3, true, 0); key(0x06, true, 0); key(0x06, false, 0); key(0xe3, false, 0);
        wait_for(1);
        bad += said("Command+C with no gaps", "c", has_flag(kCGEventFlagMaskCommand));
        key(0x50, true, 0); key(0x50, false, 0);
        wait_for(1);
        [got setString:@""];
        key(0x04, true, 0); key(0x04, false, 0);
        wait_for(1);
        bad += said("a letter after an arrow has no Fn", "a", !has_flag(kCGEventFlagMaskSecondaryFn));
        key(0x04, true, 1); key(0x04, false, 1); key(0x04, true, 0); key(0x04, false, 0);   /* the viewer's Caps Lock on, then off */
        wait_for(2);
        bad += said("Caps Lock as the viewer says", "Aa", true);
        key(0x39, true, -1); key(0x39, false, -1); key(0x04, true, -1); key(0x04, false, -1);   /* an older viewer's: turned at its press */
        key(0x39, true, -1); key(0x39, false, -1); key(0x04, true, -1); key(0x04, false, -1);
        wait_for(2);
        bad += said("Caps Lock pressed twice", "Aa", true);
        repeats = 0;
        key(0x04, true, 0); key(0x04, true, 0); key(0x04, false, 0);
        wait_for(2);
        bad += said("a key held repeats", "aa", repeats == 1);
        key(0xe1, true, 0);
        yr_inject_release_all();
        key(0x04, true, 0); key(0x04, false, 0);
        wait_for(1);
        bad += said("everything let go", "a", true);
        /* text (YR_INJ_TEXT) lands as it is, whatever input method is on here */
        static const char *const texts[] = { "\xe4\xbd\xa0\xe5\xa5\xbd\xef\xbc\x8c", "ni hao", "\xf0\x9f\x98\x80 0123456789 0123456789 \xe4\xb8\xad\xe6\x96\x87" };
        composing = true;
        v.automaticTextReplacementEnabled = v.automaticSpellingCorrectionEnabled = NO;
        for (int i = 0; i < 3 && panel.isKeyWindow; i++) {
            v.string = @"";
            yr_inj e = { .kind = YR_INJ_TEXT, .text = texts[i], .len = (int)strlen(texts[i]) };
            yr_inject(&e);
            for (int k = 0; k < 50 && (strcmp(v.string.UTF8String, texts[i]) || v.hasMarkedText); k++) pump(0.02);
            [got setString:v.string];
            bad += said("text", texts[i], !v.hasMarkedText);
        }
        composing = false;
        key(0x04, true, caps_was); key(0x04, false, caps_was);   /* (Caps Lock as it was) */
        pump(0.05);
        yr_inject_release_all();
        [panel close];
        pump(0.05);
        return bad ? 1 : 0;
    }
}
