// Renders Frost Distortion's window for a list of control states, at 2x, to PNG.
// Usage: render_concept <art-dir> <out-dir>
#import <Cocoa/Cocoa.h>
#import <ImageIO/ImageIO.h>
#include "../au/DistScene.h"

static CGImageRef load(NSString *path) {
    CGImageSourceRef src = CGImageSourceCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:path], nullptr);
    if (!src) { printf("cannot read %s\n", path.UTF8String); exit(1); }
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, nullptr); CFRelease(src); return img;
}

static void save(const fdscene::Pictures &P, const fdscene::State &s, NSString *path) {
    int px = 2, W = (int)fdscene::kW * px, H = (int)fdscene::kH * px;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(nullptr, W, H, 8, 0, cs, kCGImageAlphaPremultipliedLast);
    CGContextTranslateCTM(c, 0, H); CGContextScaleCTM(c, px, -px);   // y down, in points
    fdscene::Buf bw;
    fdscene::drawWindow(c, P, s, bw, px);
    CGImageRef img = CGBitmapContextCreateImage(c);
    CGImageDestinationRef dst = CGImageDestinationCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:path], CFSTR("public.png"), 1, nullptr);
    CGImageDestinationAddImage(dst, img, nullptr); CGImageDestinationFinalize(dst);
    CFRelease(dst); CGImageRelease(img); CGContextRelease(c); CGColorSpaceRelease(cs);
    printf("wrote %s\n", path.UTF8String);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) return 2;
        NSString *art = @(argv[1]), *dir = @(argv[2]);
        using namespace fdscene;
        Pictures P{load([art stringByAppendingPathComponent:@"stage-calm.png"]), load([art stringByAppendingPathComponent:@"stage-hot.png"]),
                   load([art stringByAppendingPathComponent:@"stage-hell.png"])};
        struct Shot { const char *name; float drive, tone, wet, dry; int mode; };
        Shot shots[] = {
            {"clay-01-soft-low", 0.1f, 0.5f, 1.0f, 0.0f, kSoft},
            {"clay-02-tube-half", 0.5f, 0.5f, 1.0f, 0.0f, kTube},
            {"clay-03-fuzz-hell", 1.0f, 0.6f, 1.0f, 0.0f, kFuzz},
            {"clay-04-clip", 0.7f, 0.5f, 1.0f, 0.0f, kClip},
            {"clay-05-tape", 0.6f, 0.5f, 1.0f, 0.0f, kTape},
            {"clay-06-flip", 0.6f, 0.5f, 1.0f, 0.0f, kFlip},
            {"clay-07-bits", 0.7f, 0.5f, 1.0f, 0.0f, kBits},
            {"clay-08-rate", 0.6f, 0.5f, 1.0f, 0.0f, kRate},
            {"clay-10-split-clean-and-wrecked", 0.9f, 0.5f, 0.7f, 0.8f, kSoft},
            {"clay-11-tone-dark", 0.5f, 0.1f, 1.0f, 0.0f, kSoft},
            {"clay-12-tone-bright", 0.5f, 0.9f, 1.0f, 0.0f, kSoft},
        };
        for (auto &sh : shots) {
            State s; s.drive = sh.drive; s.tone = sh.tone; s.wet = sh.wet; s.dry = sh.dry; s.mode = sh.mode;
            s.level = 0.6f; s.t = 1.3f;
            save(P, s, [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"%s.png", sh.name]]);
        }
    }
    return 0;
}
