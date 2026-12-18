#import <Cocoa/Cocoa.h>
#include "os/cursor.h"
#include "base/codec.h"

/* the system's cursor told apart from the standard ones by its picture and hot spot */
static NSData *png_of(NSCursor *c) {
    NSImage *img = c.image;
    CGImageRef cg = [img CGImageForProposedRect:NULL context:nil hints:nil];
    if (!cg) return nil;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithCGImage:cg];
    return [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
}

int yr_cursor_kind(void) {
    @autoreleasepool {
        static NSArray *stds;
        static NSArray *pngs;
        static const int kinds[] = { YR_CK_ARROW, YR_CK_HAND, YR_CK_TEXT, YR_CK_RESIZE_EW, YR_CK_RESIZE_NS, YR_CK_MOVE, YR_CK_NOT_ALLOWED };
        if (!stds) {
            stds = @[ [NSCursor arrowCursor], [NSCursor pointingHandCursor], [NSCursor IBeamCursor], [NSCursor resizeLeftRightCursor],
                      [NSCursor resizeUpDownCursor], [NSCursor openHandCursor], [NSCursor operationNotAllowedCursor] ];
            NSMutableArray *p = [NSMutableArray array];
            for (NSCursor *c in stds) [p addObject:png_of(c) ?: [NSData data]];
            pngs = p;
        }
        NSCursor *cur = [NSCursor currentSystemCursor];
        if (!cur) return YR_CK_ARROW;
        NSData *d = png_of(cur);
        for (NSUInteger i = 0; i < stds.count; i++) {
            NSCursor *s = stds[i];
            if (NSEqualPoints(s.hotSpot, cur.hotSpot) && d && [d isEqualToData:pngs[i]]) return kinds[i];
        }
        return YR_CK_ARROW;
    }
}
