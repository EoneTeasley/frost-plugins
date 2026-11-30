// Render the 3D scene alone (no plugin) to a PNG, for working on its look:  scene_shot <out.png> [glow 0..1] [turn 0..1]
#import <Cocoa/Cocoa.h>
#import <SceneKit/SceneKit.h>
#import <Metal/Metal.h>
#include "../au/WaterHarpScene.h"
int main(int argc, char **argv) { @autoreleasepool {
    NSString *art = [[@(argv[0]) stringByDeletingLastPathComponent] stringByAppendingPathComponent:@"../au/art"];
    NSImage *bd = [[NSImage alloc] initWithContentsOfFile:[art stringByAppendingPathComponent:@"backdrop.jpg"]];
    NSImage *env = [[NSImage alloc] initWithContentsOfFile:[art stringByAppendingPathComponent:@"env.jpg"]];
    whs::Scene S = whs::build(bd, env);
    float glow = argc > 2 ? atof(argv[2]) : 0, turn = argc > 3 ? atof(argv[3]) : 0;
    S.harp.eulerAngles = SCNVector3Make(0, turn * 2 * M_PI, 0);
    for (int i = 0; i < whs::kRods; i++) S.rodMat[i].emission.intensity = 0.12 + 2.4 * (i % 5 == 0 ? glow : 0);
    S.bowlLight.light.intensity = 300 + 2600 * glow;
    SCNRenderer *r = [SCNRenderer rendererWithDevice:MTLCreateSystemDefaultDevice() options:nil];
    r.scene = S.scene; r.pointOfView = S.camera;
    for (double t = 0; t < 2.0; t += 1.0 / 30) [r updateAtTime:t];   // let the waterfalls fill in
    NSImage *img = [r snapshotAtTime:2.0 withSize:CGSizeMake(1764, 1016) antialiasingMode:SCNAntialiasingModeMultisampling4X];
    CGImageRef cg = [img CGImageForProposedRect:nil context:nil hints:nil];
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithCGImage:cg];
    [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[1]) atomically:YES];
    printf("wrote %s\n", argv[1]);
}}
