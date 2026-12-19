#import <Cocoa/Cocoa.h>
#include "os/wake.h"
#include "base/util.h"

void yr_wake_window(void *native) { (void)native; }

void yr_wake_ui(void) {
    @autoreleasepool {
        NSEvent *e = [NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0
                                       timestamp:0 windowNumber:0 context:nil subtype:0x7972 data1:0 data2:0];
        [NSApp postEvent:e atStart:NO];
    }
}

void yr_attention(void) {
    [NSApp requestUserAttention:NSCriticalRequest];
}

void yr_locale(char *out, int cap) {
    @autoreleasepool {
        NSString *l = [NSLocale preferredLanguages].firstObject ?: @"en-US";
        yr_snprintf(out, (size_t)cap, "%s", l.UTF8String);
    }
}

void yr_keep_awake(bool on) {
    static id activity;   /* (the UI thread's) */
    if (on && !activity)
        activity = [[NSProcessInfo processInfo] beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical
                                                                  reason:@"remote control"];
    else if (!on && activity) {
        [[NSProcessInfo processInfo] endActivity:activity];
        activity = nil;
    }
}
