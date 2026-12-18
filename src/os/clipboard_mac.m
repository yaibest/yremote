#import <Cocoa/Cocoa.h>
#include "os/clipboard.h"
#include "base/util.h"

int64_t yr_clip_count(void) { return (int64_t)[NSPasteboard generalPasteboard].changeCount; }

int yr_clip_text(char *out, size_t cap) {
    @autoreleasepool {
        NSPasteboard *pb = [NSPasteboard generalPasteboard];
        /* (nspasteboard.org: marked concealed or transient by password managers) */
        for (NSString *t in pb.types)
            if ([t isEqualToString:@"org.nspasteboard.ConcealedType"] || [t isEqualToString:@"org.nspasteboard.TransientType"]) return -1;
        NSString *s = [pb stringForType:NSPasteboardTypeString];
        if (!s || !cap) return -1;
        const char *u = s.UTF8String;
        size_t n = strlen(u), k = yr_utf8_cut(u, n, cap - 1);
        memcpy(out, u, k);
        out[k] = 0;
        return (int)k;
    }
}

int64_t yr_clip_set_text(const char *text, size_t len) {
    @autoreleasepool {
        NSString *s = [[NSString alloc] initWithBytes:text length:len encoding:NSUTF8StringEncoding];
        if (!s) return yr_clip_count();
        NSPasteboard *pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        [pb setString:s forType:NSPasteboardTypeString];
        return (int64_t)pb.changeCount;
    }
}
