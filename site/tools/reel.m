// A simulator's recording (simctl io recordVideo) read by its own clock, which ffmpeg gets wrong: its times go back once
// after a long rest. For site/tools/phone.sh.
//   reel <file.mov> flash                     when the screen is magenta (apps/ios/YRemote/Fingers.swift), in seconds
//   reel <file.mov> <from> <seconds> [size]   raw BGRA at a steady 60 pictures a second on stdout; size: only "WxH", printed
#import <AVFoundation/AVFoundation.h>

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    @autoreleasepool {
        AVURLAsset *a = [AVURLAsset assetWithURL:[NSURL fileURLWithPath:@(argv[1])]];
        AVAssetTrack *t = [a tracksWithMediaType:AVMediaTypeVideo].firstObject;
        if (!t) { fprintf(stderr, "reel: no pictures in %s\n", argv[1]); return 1; }
        bool flash = !strcmp(argv[2], "flash");
        double from = flash ? 0 : atof(argv[2]), len = flash ? 120 : argc > 3 ? atof(argv[3]) : 1;
        if (argc > 4) { printf("%dx%d\n", (int)t.naturalSize.width, (int)t.naturalSize.height); return 0; }
        NSError *e = nil;
        AVAssetReader *r = [AVAssetReader assetReaderWithAsset:a error:&e];
        AVAssetReaderTrackOutput *o = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:t outputSettings:@{ (id)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA) }];
        o.alwaysCopiesSampleData = NO;
        [r addOutput:o];
        double early = fmax(0, from - 20);      // (the picture that stands at the beginning may be an old one)
        r.timeRange = CMTimeRangeMake(CMTimeMakeWithSeconds(early, 600), CMTimeMakeWithSeconds(from - early + len, 600));
        if (![r startReading]) { fprintf(stderr, "reel: %s\n", r.error.localizedDescription.UTF8String); return 1; }
        long n = 0, all = lround(len * 60);
        CVPixelBufferRef now = NULL;
        while (n < all) {
            CMSampleBufferRef s = [o copyNextSampleBuffer];
            double at = s ? CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(s)) : 1e9;
            CVPixelBufferRef p = s ? CMSampleBufferGetImageBuffer(s) : NULL;
            if (s && !p) { CFRelease(s); continue; }
            if (flash) {
                if (!s) { fprintf(stderr, "reel: no flash\n"); return 1; }
                CVPixelBufferLockBaseAddress(p, kCVPixelBufferLock_ReadOnly);
                size_t w = CVPixelBufferGetWidth(p), h = CVPixelBufferGetHeight(p), row = CVPixelBufferGetBytesPerRow(p);
                const uint8_t *b = CVPixelBufferGetBaseAddress(p);
                int hits = 0;
                for (int i = 1; i < 8; i++) { const uint8_t *q = b + h * i / 8 * row + w * i / 8 * 4; hits += q[0] > 180 && q[2] > 180 && q[1] < 80; }
                CVPixelBufferUnlockBaseAddress(p, kCVPixelBufferLock_ReadOnly);
                CFRelease(s);
                if (hits == 7) { printf("%.3f\n", at); return 0; }
                continue;
            }
            for (; now && n < all && from + n / 60. < at; n++) {      // (each picture stands until the next one's time)
                CVPixelBufferLockBaseAddress(now, kCVPixelBufferLock_ReadOnly);
                size_t w = CVPixelBufferGetWidth(now), h = CVPixelBufferGetHeight(now), row = CVPixelBufferGetBytesPerRow(now);
                const uint8_t *b = CVPixelBufferGetBaseAddress(now);
                for (size_t y = 0; y < h; y++) if (fwrite(b + y * row, 4, w, stdout) != w) return 1;
                CVPixelBufferUnlockBaseAddress(now, kCVPixelBufferLock_ReadOnly);
            }
            if (!s) break;
            if (now) CVPixelBufferRelease(now);
            now = CVPixelBufferRetain(p);
            CFRelease(s);
        }
        if (n < all) { fprintf(stderr, "reel: %ld pictures of %ld\n", n, all); return 1; }
    }
    return 0;
}
