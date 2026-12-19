/* ScreenCaptureKit (macOS 12.3+). The asynchronous calls are waited for (with a deadline) so the interface is plain. */
#import <CoreMedia/CoreMedia.h>
#import <Foundation/Foundation.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include "os/capture.h"
#include "os/time.h"
#include "base/util.h"

#define WAIT_S 5   /* the system's answers: longer than this, it failed */

/* a still screen sends nothing: the last picture is handed out again after this long (a viewer that joined or lost a
 * frame gets its key frame or refresh) */
#define REPEAT_NS 500000000ull

@interface YRCapture : NSObject <SCStreamOutput, SCStreamDelegate>
@property(nonatomic) yr_capture_fn fn;
@property(nonatomic) void *u;
@property(nonatomic, strong) SCStream *stream;
@property(nonatomic) CVPixelBufferRef last;          /* retained; the capture queue's */
@property(nonatomic) uint64_t last_t;
@property(nonatomic, strong) dispatch_source_t repeat;
@property(nonatomic, strong) dispatch_queue_t q;      /* the capture's queue: frames and the repeat run there */
@end

@implementation YRCapture
- (void)stream:(SCStream *)stream didOutputSampleBuffer:(CMSampleBufferRef)sb ofType:(SCStreamOutputType)type {
    if (type != SCStreamOutputTypeScreen || !CMSampleBufferIsValid(sb)) return;
    CFArrayRef att = CMSampleBufferGetSampleAttachmentsArray(sb, false);
    if (!att || CFArrayGetCount(att) < 1) return;
    NSDictionary *d = (__bridge NSDictionary *)CFArrayGetValueAtIndex(att, 0);
    NSNumber *status = d[SCStreamFrameInfoStatus];
    if (!status || status.integerValue != SCFrameStatusComplete) return;   /* (idle: nothing changed) */
    CVPixelBufferRef pb = CMSampleBufferGetImageBuffer(sb);
    if (!pb) return;
    /* captured: now, less what ScreenCaptureKit held it (its presentation time against the host clock's now) */
    uint64_t t = yr_now_us();
    CMTime pts = CMSampleBufferGetPresentationTimeStamp(sb);
    if (CMTIME_IS_VALID(pts)) {
        double held = CMTimeGetSeconds(CMTimeSubtract(CMClockGetTime(CMClockGetHostTimeClock()), pts));
        if (held > 0 && held < 1) t -= (uint64_t)(held * 1e6);
    }
    if (self.last) CVPixelBufferRelease(self.last);
    self.last = CVPixelBufferRetain(pb);
    self.last_t = yr_now_us();
    self.fn(self.u, pb, t);
}
- (void)repeatTick {
    uint64_t now = yr_now_us();
    if (self.last && now - self.last_t >= REPEAT_NS / 1000) {
        self.last_t = now;
        self.fn(self.u, self.last, now);
    }
}
- (void)stream:(SCStream *)stream didStopWithError:(NSError *)error {
    fprintf(stderr, "yremote capture: stopped: %s\n", error.localizedDescription.UTF8String);
}
@end

struct yr_capture {
    YRCapture *obj;   /* (ARC: kept by this struct through a retained bridge) */
};

static SCShareableContent *content_now(NSError **err) {
    __block SCShareableContent *content = nil;
    __block NSError *e = nil;
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    [SCShareableContent getShareableContentWithCompletionHandler:^(SCShareableContent *c, NSError *x) {
        content = c;
        e = x;
        dispatch_semaphore_signal(sem);
    }];
    if (dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)WAIT_S * NSEC_PER_SEC))) return nil;
    if (err) *err = e;
    return content;
}

/* the displays in CGGetActiveDisplayList's order: the one the injection counts by (inject_mac.c display_point), so a
 * viewer's display index means the same display for the picture and for the input */
static NSArray<SCDisplay *> *in_order(SCShareableContent *c) {
    CGDirectDisplayID ids[16];
    uint32_t n = 0;
    if (CGGetActiveDisplayList(16, ids, &n) != kCGErrorSuccess) return c.displays;
    NSMutableArray<SCDisplay *> *out = [NSMutableArray array];
    for (uint32_t i = 0; i < n; i++)
        for (SCDisplay *d in c.displays) if (d.displayID == ids[i]) [out addObject:d];
    for (SCDisplay *d in c.displays) if (![out containsObject:d]) [out addObject:d];   /* (one CG did not list: last) */
    return out;
}

int yr_capture_displays(yr_capture_display *out, int max) {
    @autoreleasepool {
        SCShareableContent *c = content_now(NULL);
        if (!c) return -1;
        int n = 0;
        CGDirectDisplayID mainid = CGMainDisplayID();
        for (SCDisplay *d in in_order(c)) {
            if (n == max) break;
            CGDisplayModeRef mode = CGDisplayCopyDisplayMode(d.displayID);
            int pw = mode ? (int)CGDisplayModeGetPixelWidth(mode) : (int)d.width;
            int ph = mode ? (int)CGDisplayModeGetPixelHeight(mode) : (int)d.height;
            if (mode) CGDisplayModeRelease(mode);
            CGRect b = CGDisplayBounds(d.displayID);
            out[n].id = d.displayID;
            out[n].x = (int32_t)b.origin.x;
            out[n].y = (int32_t)b.origin.y;
            out[n].w = (uint16_t)pw;
            out[n].h = (uint16_t)ph;
            out[n].scale = d.width ? (float)pw / (float)d.width : 1;
            out[n].main = d.displayID == mainid;
            n++;
        }
        return n;
    }
}

yr_capture *yr_capture_start(int index, uint16_t max_h, uint16_t fps, yr_capture_fn fn, void *u, uint16_t *w, uint16_t *h,
                             char *err, size_t errcap) {
    @autoreleasepool {
        NSError *e = nil;
        SCShareableContent *c = content_now(&e);
        if (!c || (int)in_order(c).count <= index || index < 0) {
            yr_snprintf(err, errcap, "%s", c ? "no such display" : e ? e.localizedDescription.UTF8String
                                                                     : "Screen Recording is not allowed for this app");
            return NULL;
        }
        SCDisplay *d = in_order(c)[(NSUInteger)index];
        CGDisplayModeRef mode = CGDisplayCopyDisplayMode(d.displayID);
        int pw = mode ? (int)CGDisplayModeGetPixelWidth(mode) : (int)d.width * 2;
        int ph = mode ? (int)CGDisplayModeGetPixelHeight(mode) : (int)d.height * 2;
        if (mode) CGDisplayModeRelease(mode);
        if (max_h && ph > max_h) { pw = (int)((long)pw * max_h / ph); ph = max_h; }
        pw &= ~1;
        ph &= ~1;
        SCContentFilter *filter = [[SCContentFilter alloc] initWithDisplay:d excludingWindows:@[]];
        SCStreamConfiguration *cfg = [SCStreamConfiguration new];
        cfg.width = (size_t)pw;
        cfg.height = (size_t)ph;
        cfg.minimumFrameInterval = CMTimeMake(1, fps ? fps : 60);
        cfg.pixelFormat = kCVPixelFormatType_32BGRA;
        cfg.queueDepth = 4;
        cfg.showsCursor = NO;   /* (input.md: the viewer draws the pointer) */
        YRCapture *obj = [YRCapture new];
        obj.fn = fn;
        obj.u = u;
        obj.stream = [[SCStream alloc] initWithFilter:filter configuration:cfg delegate:obj];
        dispatch_queue_t q = dispatch_queue_create("yremote.capture", DISPATCH_QUEUE_SERIAL);
        obj.q = q;
        if (![obj.stream addStreamOutput:obj type:SCStreamOutputTypeScreen sampleHandlerQueue:q error:&e]) {
            yr_snprintf(err, errcap, "%s", e.localizedDescription.UTF8String);
            return NULL;
        }
        __block NSError *se = nil;
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        [obj.stream startCaptureWithCompletionHandler:^(NSError *x) {
            se = x;
            dispatch_semaphore_signal(sem);
        }];
        if (dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)WAIT_S * NSEC_PER_SEC)) || se) {
            yr_snprintf(err, errcap, "%s", se ? se.localizedDescription.UTF8String : "the capture did not start");
            return NULL;
        }
        obj.repeat = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);   /* (on the capture's queue) */
        dispatch_source_set_timer(obj.repeat, dispatch_time(DISPATCH_TIME_NOW, (int64_t)REPEAT_NS), REPEAT_NS / 2, REPEAT_NS / 10);
        __weak YRCapture *wobj = obj;
        dispatch_source_set_event_handler(obj.repeat, ^{ [wobj repeatTick]; });
        dispatch_resume(obj.repeat);
        yr_capture *cap = yr_calloc(1, sizeof *cap);
        cap->obj = obj;
        *w = (uint16_t)pw;
        *h = (uint16_t)ph;
        return cap;
    }
}

void yr_capture_stop(yr_capture *c) {
    if (!c) return;
    @autoreleasepool {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        [c->obj.stream stopCaptureWithCompletionHandler:^(NSError *x) { dispatch_semaphore_signal(sem); }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)WAIT_S * NSEC_PER_SEC));
        YRCapture *obj = c->obj;
        if (obj.repeat) dispatch_source_cancel(obj.repeat);
        if (obj.q) dispatch_sync(obj.q, ^{   /* (after a tick or a frame still running there: none come after) */
            if (obj.last) CVPixelBufferRelease(obj.last);
            obj.last = NULL;
        });
        c->obj = nil;
    }
    free(c);
}

bool yr_capture_allowed(bool ask) {
    if (CGPreflightScreenCaptureAccess()) return true;
    return ask ? CGRequestScreenCaptureAccess() : false;   /* (asking shows the prompt once; after that, System Settings) */
}
