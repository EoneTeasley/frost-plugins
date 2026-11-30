// FROST WATER HARP's 3D scene (SceneKit), his pick 2026-11-21: "Froze Water harp on a pedestal with water flowing beneath
// it" (concept/frozen-pedestal.png). A frosted-ice waterphone -- a round ice bowl with a little water in it and a ring of
// 37 ice rods round its rim, low to high going round -- on a carved dark-stone pedestal; water pours from under the bowl
// down the pedestal's steps into a pool. A horsehair bow leans on the pedestal until a rod is bowed, then sits against
// that rod and saws. The backdrop is the painted plate (concept/empty-plate.png) drawn behind the 3D, pixel for pixel.
// Everything is made here in code (shapes turned on a lathe, noise textures), no model files.
#pragma once
#import <Cocoa/Cocoa.h>
#import <SceneKit/SceneKit.h>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <vector>

namespace whs {

static const int kRods = 37;
static const float kRimR = 1.42f, kRimY = 2.42f, kRodR = 0.042f;
static const float kCamTip = -0.78f, kCamDist = 7.1f, kCamPivotY = 2.2f;    // the camera looks down 45 deg
// the rod for key C3 + r: 2.0 m down to 0.71 m (a clamped bar's pitch goes as 1 / length squared)
static inline float rodLen(int r) { return 2.0f * std::sqrt(1.0f / std::pow(2.0f, r / 12.0f)); }
static inline float rodAngle(int r) { return 2.0f * (float)M_PI * r / kRods; }
static const char *kNote[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static inline NSString *rodNote(int r) { int n = 48 + r; return [NSString stringWithFormat:@"%s%d", kNote[n % 12], n / 12 - 1]; }

// ---- noise pictures (frost on the ice, grain in the stone)
static inline float hash2(int x, int y, int s) { uint32_t h = (uint32_t)(x * 374761393 + y * 668265263 + s * 2147483647u); h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffffff) / 16777215.0f; }
static inline float vnoise(float x, float y, int s, int period) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y); float fx = x - xi, fy = y - yi;
    auto at = [&](int a, int b) { return hash2(((a % period) + period) % period, ((b % period) + period) % period, s); };
    float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    return (at(xi, yi) * (1 - u) + at(xi + 1, yi) * u) * (1 - v) + (at(xi, yi + 1) * (1 - u) + at(xi + 1, yi + 1) * u) * v;
}
// a tiling height field 0..1, `oct` octaves from `base` cells across
static inline std::vector<float> field(int n, int base, int oct, int seed, float rough = 0.55f) {
    std::vector<float> h(n * n, 0); float amp = 1, sum = 0;
    for (int o = 0; o < oct; o++) {
        int cells = base << o;
        for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) h[y * n + x] += amp * vnoise(x * cells / (float)n, y * cells / (float)n, seed + o * 17, cells);
        sum += amp; amp *= rough;
    }
    for (float &v : h) v /= sum;
    return h;
}
static inline NSImage *picture(int n, const std::function<void(int, int, uint8_t *)> &px) {
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:n pixelsHigh:n bitsPerSample:8 samplesPerPixel:4
                                                                      hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:n * 4 bitsPerPixel:32];
    uint8_t *d = rep.bitmapData;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) px(x, y, d + (y * n + x) * 4);
    NSImage *img = [[NSImage alloc] initWithSize:NSMakeSize(n, n)]; [img addRepresentation:rep]; return img;
}
static inline NSImage *normalMap(const std::vector<float> &h, int n, float strength) {
    return picture(n, [&](int x, int y, uint8_t *p) {
        auto H = [&](int a, int b) { return h[((b + n) % n) * n + ((a + n) % n)]; };
        float dx = (H(x + 1, y) - H(x - 1, y)) * strength, dy = (H(x, y + 1) - H(x, y - 1)) * strength;
        float l = std::sqrt(dx * dx + dy * dy + 1);
        p[0] = (uint8_t)std::lround((-dx / l * 0.5f + 0.5f) * 255); p[1] = (uint8_t)std::lround((-dy / l * 0.5f + 0.5f) * 255);
        p[2] = (uint8_t)std::lround((1 / l * 0.5f + 0.5f) * 255); p[3] = 255;
    });
}
static inline NSImage *softDot(int n) {
    return picture(n, [&](int x, int y, uint8_t *p) {
        float dx = (x + 0.5f) / n * 2 - 1, dy = (y + 0.5f) / n * 2 - 1, r = std::sqrt(dx * dx + dy * dy);
        float a = std::max(0.0f, 1 - r); a = a * a;
        p[0] = p[1] = p[2] = (uint8_t)std::lround(255 * a); p[3] = (uint8_t)std::lround(255 * a);
    });
}

// ---- a shape turned on a lathe: profile points (radius, height), traversed so the solid is on the left (outer wall up,
// over the top, inner wall down); normals face out of the solid. Both sides are drawn anyway (an open shape seen from
// its back must never vanish: FrostMilano's backface lesson, 2026-09-23).
static inline SCNGeometry *lathe(const std::vector<CGPoint> &prof, int seg) {
    const int M = (int)prof.size();
    std::vector<SCNVector3> pos, nor; std::vector<CGPoint> uv; std::vector<int32_t> idx;
    std::vector<float> along(M, 0);
    for (int j = 1; j < M; j++) along[j] = along[j - 1] + (float)std::hypot(prof[j].x - prof[j - 1].x, prof[j].y - prof[j - 1].y);
    for (int i = 0; i <= seg; i++) {
        float a = 2 * (float)M_PI * i / seg, s = std::sin(a), c = std::cos(a);
        for (int j = 0; j < M; j++) {
            CGPoint p0 = prof[std::max(0, j - 1)], p1 = prof[std::min(M - 1, j + 1)];
            float tr = (float)(p1.x - p0.x), ty = (float)(p1.y - p0.y), nr = ty, ny = -tr, l = std::sqrt(nr * nr + ny * ny); if (l < 1e-6f) { nr = 1; ny = 0; l = 1; }
            nr /= l; ny /= l;
            pos.push_back(SCNVector3Make(prof[j].x * s, prof[j].y, prof[j].x * c));
            nor.push_back(SCNVector3Make(nr * s, ny, nr * c));
            uv.push_back(CGPointMake((float)i / seg * 4, along[j] / std::max(0.001f, along[M - 1])));
        }
    }
    for (int i = 0; i < seg; i++) for (int j = 0; j < M - 1; j++) {
        int a = i * M + j, b = (i + 1) * M + j;
        idx.insert(idx.end(), {a, a + 1, b, b, a + 1, b + 1});
    }
    SCNGeometrySource *ps = [SCNGeometrySource geometrySourceWithVertices:pos.data() count:(NSInteger)pos.size()];
    SCNGeometrySource *ns = [SCNGeometrySource geometrySourceWithNormals:nor.data() count:(NSInteger)nor.size()];
    SCNGeometrySource *ts = [SCNGeometrySource geometrySourceWithTextureCoordinates:uv.data() count:(NSInteger)uv.size()];
    NSData *d = [NSData dataWithBytes:idx.data() length:idx.size() * sizeof(int32_t)];
    SCNGeometryElement *el = [SCNGeometryElement geometryElementWithData:d primitiveType:SCNGeometryPrimitiveTypeTriangles primitiveCount:(NSInteger)idx.size() / 3 bytesPerIndex:4];
    return [SCNGeometry geometryWithSources:@[ps, ns, ts] elements:@[el]];
}

struct Scene {
    SCNScene *scene; SCNNode *camera, *cameraPivot, *harp, *bow, *water, *bowlLight, *hitRoot;
    SCNNode *rod[kRods]; SCNMaterial *rodMat[kRods]; SCNMaterial *waterMat;
};

static inline SCNMaterial *iceMaterial(NSImage *frostN, NSImage *env, float alpha, float frost = 0.45f) {
    SCNMaterial *m = [SCNMaterial material];
    m.lightingModelName = SCNLightingModelBlinn;                 // clear ice: little colour of its own, the sky in its skin
    m.diffuse.contents = [NSColor colorWithSRGBRed:0.66 green:0.77 blue:0.88 alpha:1];
    m.specular.contents = [NSColor colorWithWhite:0.95 alpha:1]; m.shininess = 0.85;
    m.reflective.contents = env; m.reflective.intensity = 0.75; m.fresnelExponent = 1.6;
    m.normal.contents = frostN; m.normal.intensity = frost;
    m.normal.wrapS = m.normal.wrapT = SCNWrapModeRepeat;
    m.transparency = alpha; m.transparencyMode = SCNTransparencyModeDualLayer; m.blendMode = SCNBlendModeAlpha;
    m.emission.contents = [NSColor colorWithSRGBRed:0.40 green:0.62 blue:0.90 alpha:1]; m.emission.intensity = 0.08;
    m.doubleSided = YES;
    return m;
}

// frame: the scene's backdrop (the plate cut to the opening). Returns the scene and the parts the window moves.
static inline Scene build(NSImage *backdrop, NSImage *envImage) {
    Scene S{};
    SCNScene *sc = [SCNScene scene]; S.scene = sc;
    sc.background.contents = backdrop;
    sc.lightingEnvironment.contents = envImage; sc.lightingEnvironment.intensity = 1.4;
    SCNNode *root = sc.rootNode;

    // textures
    const int TN = 256;
    std::vector<float> frost = field(TN, 6, 5, 11, 0.6f), rock = field(TN, 5, 6, 29, 0.62f);
    NSImage *frostN = normalMap(frost, TN, 9.0f), *rockN = normalMap(rock, TN, 5.0f);
    NSImage *rockD = picture(TN, [&](int x, int y, uint8_t *p) { float v = 0.08f + 0.34f * rock[y * TN + x] * rock[y * TN + x] * 1.6f; uint8_t g = (uint8_t)std::lround(std::min(1.0f, v) * 255); p[0] = g; p[1] = g; p[2] = (uint8_t)std::min(255, g + 6); p[3] = 255; });

    // the camera: a pivot that tilts (drag up/down), looking at the harp's middle
    // owner 2026-11-22: "i ahsould be at a better angle": seen nearly level (7 deg) the 37 rods stood in one row 8 px
    // apart; from 45 deg above, closer, they stand round a ring and the mouse picks one by its direction (kCamTip)
    S.cameraPivot = [SCNNode node]; S.cameraPivot.position = SCNVector3Make(0, kCamPivotY, 0); [root addChildNode:S.cameraPivot];
    S.camera = [SCNNode node]; S.camera.camera = [SCNCamera camera];
    S.camera.camera.fieldOfView = 30; S.camera.camera.zNear = 0.1; S.camera.camera.zFar = 100;
    S.camera.camera.wantsHDR = NO;
    S.camera.position = SCNVector3Make(0, 0.15, kCamDist);
    [S.cameraPivot addChildNode:S.camera];
    S.cameraPivot.eulerAngles = SCNVector3Make(kCamTip, 0, 0);

    // light: a cold moon behind and right (the plate's moon), a soft fill from the front, the glow inside the bowl
    SCNNode *moon = [SCNNode node]; moon.light = [SCNLight light]; moon.light.type = SCNLightTypeDirectional;
    moon.light.intensity = 900; moon.light.color = [NSColor colorWithSRGBRed:0.78 green:0.86 blue:1 alpha:1];
    moon.eulerAngles = SCNVector3Make(-0.55, 2.6, 0); [root addChildNode:moon];
    SCNNode *fill = [SCNNode node]; fill.light = [SCNLight light]; fill.light.type = SCNLightTypeDirectional;
    fill.light.intensity = 300; fill.light.color = [NSColor colorWithSRGBRed:0.62 green:0.70 blue:0.86 alpha:1];
    fill.eulerAngles = SCNVector3Make(-0.35, -0.45, 0); [root addChildNode:fill];
    SCNNode *amb = [SCNNode node]; amb.light = [SCNLight light]; amb.light.type = SCNLightTypeAmbient;
    amb.light.intensity = 160; amb.light.color = [NSColor colorWithSRGBRed:0.45 green:0.52 blue:0.66 alpha:1]; [root addChildNode:amb];
    S.bowlLight = [SCNNode node]; S.bowlLight.light = [SCNLight light]; S.bowlLight.light.type = SCNLightTypeOmni;
    S.bowlLight.light.color = [NSColor colorWithSRGBRed:0.55 green:0.78 blue:1 alpha:1]; S.bowlLight.light.intensity = 120; S.bowlLight.light.categoryBitMask = 4;
    S.bowlLight.light.attenuationStartDistance = 0.5; S.bowlLight.light.attenuationEndDistance = 2.6;
    S.bowlLight.position = SCNVector3Make(0, 2.05, 0); [root addChildNode:S.bowlLight];

    // the pedestal: three carved stone steps and a column (it does not turn: it is round)
    SCNMaterial *stone = [SCNMaterial material]; stone.lightingModelName = SCNLightingModelBlinn;   // dark, dull, carved: no sky in it
    stone.diffuse.contents = rockD; stone.normal.contents = rockN; stone.normal.intensity = 0.7;
    stone.specular.contents = [NSColor colorWithWhite:0.12 alpha:1]; stone.shininess = 0.2;
    for (SCNMaterialProperty *p in @[stone.diffuse, stone.normal]) { p.wrapS = p.wrapT = SCNWrapModeRepeat; }
    stone.doubleSided = YES;
    std::vector<CGPoint> ped = {{0, 0}, {1.72, 0}, {1.76, 0.06}, {1.74, 0.24}, {1.66, 0.27}, {1.38, 0.29}, {1.40, 0.34}, {1.38, 0.50},
                                {1.30, 0.53}, {0.98, 0.55}, {0.94, 0.62}, {0.90, 1.0}, {0.92, 1.38}, {1.0, 1.44}, {1.12, 1.48}, {1.14, 1.56}, {1.08, 1.60}, {0, 1.60}};
    SCNNode *pedestal = [SCNNode nodeWithGeometry:lathe(ped, 72)]; pedestal.geometry.firstMaterial = stone; [root addChildNode:pedestal];

    // the pool the water falls into: a dark disc that fades out at its edge onto the painted rocks
    NSImage *poolA = picture(128, [&](int x, int y, uint8_t *p) { float dx = (x + 0.5f) / 64 - 1, dy = (y + 0.5f) / 64 - 1, r = std::sqrt(dx * dx + dy * dy); float a = 0.3f * std::max(0.0f, std::min(1.0f, (1 - r) * 2.2f)); /* fainter: from above it read as a black hole */ uint8_t v = (uint8_t)std::lround(255 * a); p[0] = p[1] = p[2] = v; p[3] = v; });
    SCNMaterial *poolM = [SCNMaterial material]; poolM.lightingModelName = SCNLightingModelPhysicallyBased;
    poolM.diffuse.contents = [NSColor colorWithSRGBRed:0.03 green:0.04 blue:0.06 alpha:1]; poolM.roughness.contents = @0.08; poolM.metalness.contents = @0.3;
    poolM.normal.contents = frostN; poolM.normal.intensity = 0.25; poolM.transparent.contents = poolA; poolM.transparencyMode = SCNTransparencyModeAOne;
    poolM.emission.contents = [NSColor colorWithSRGBRed:0.18 green:0.3 blue:0.45 alpha:1]; poolM.emission.intensity = 0.08;
    SCNPlane *poolG = [SCNPlane planeWithWidth:5.6 height:5.6]; poolG.firstMaterial = poolM;
    SCNNode *pool = [SCNNode nodeWithGeometry:poolG]; pool.eulerAngles = SCNVector3Make(-M_PI / 2, 0, 0); pool.position = SCNVector3Make(0, -0.02, 0); [root addChildNode:pool];

    // the harp: everything that turns when you spin it
    S.harp = [SCNNode node]; [root addChildNode:S.harp];
    std::vector<CGPoint> bowlP;                          // outer wall up from the foot, over the lip, inner wall back down
    for (int k = 0; k <= 14; k++) { float t = k / 14.0f, a = t * (float)M_PI / 2; bowlP.push_back(CGPointMake(0.55f + 0.98f * std::sin(a), 1.60f + 0.84f * (1 - std::cos(a)) * 0.98f)); }
    bowlP.push_back(CGPointMake(1.56f, 2.47f)); bowlP.push_back(CGPointMake(1.48f, 2.49f)); bowlP.push_back(CGPointMake(1.44f, 2.44f));
    for (int k = 14; k >= 0; k--) { float t = k / 14.0f, a = t * (float)M_PI / 2; bowlP.push_back(CGPointMake(0.5f + 0.92f * std::sin(a), 1.70f + 0.74f * (1 - std::cos(a)))); }
    bowlP.push_back(CGPointMake(0, 1.70f));
    SCNNode *bowl = [SCNNode nodeWithGeometry:lathe(bowlP, 96)];
    bowl.geometry.firstMaterial = iceMaterial(frostN, envImage, 0.5f, 0.95f); bowl.renderingOrder = 10; bowl.categoryBitMask = 1 | 4;
    [S.harp addChildNode:bowl];

    // the water inside (it leans with the slosh the sound is using; it does not turn with the harp: water stays level)
    S.waterMat = [SCNMaterial material]; S.waterMat.lightingModelName = SCNLightingModelPhysicallyBased;
    // seen from above now, so dark and deep (it was a bright flat disc with white blotches, 2026-11-22)
    S.waterMat.diffuse.contents = [NSColor colorWithSRGBRed:0.08 green:0.15 blue:0.24 alpha:1]; S.waterMat.roughness.contents = @0.18;
    S.waterMat.normal.contents = frostN; S.waterMat.normal.intensity = 0.12; S.waterMat.transparency = 0.8;
    S.waterMat.emission.contents = [NSColor colorWithSRGBRed:0.4 green:0.7 blue:1 alpha:1]; S.waterMat.emission.intensity = 0.06;
    S.waterMat.doubleSided = YES;
    SCNCylinder *wg = [SCNCylinder cylinderWithRadius:1.18 height:0.02]; wg.radialSegmentCount = 72; wg.firstMaterial = S.waterMat;
    S.water = [SCNNode nodeWithGeometry:wg]; S.water.position = SCNVector3Make(0, 2.12, 0); S.water.renderingOrder = 5; S.water.categoryBitMask = 1 | 4; [root addChildNode:S.water];

    // the rods: round the rim, low to high; each its own material so it can glow while it sings
    S.hitRoot = [SCNNode node]; [S.harp addChildNode:S.hitRoot];
    SCNMaterial *hitM = [SCNMaterial material]; hitM.colorBufferWriteMask = SCNColorMaskNone; hitM.writesToDepthBuffer = NO;
    for (int r = 0; r < kRods; r++) {
        float L = rodLen(r), a = rodAngle(r);
        SCNCylinder *cg = [SCNCylinder cylinderWithRadius:kRodR height:L]; cg.radialSegmentCount = 16;
        S.rodMat[r] = iceMaterial(frostN, envImage, 0.78f);
        cg.firstMaterial = S.rodMat[r];
        SCNNode *base = [SCNNode node]; base.position = SCNVector3Make(kRimR * std::sin(a), kRimY - 0.1f, kRimR * std::cos(a));
        SCNNode *rod = [SCNNode nodeWithGeometry:cg]; rod.categoryBitMask = 1 | 4; rod.position = SCNVector3Make(0, L / 2, 0); rod.name = [NSString stringWithFormat:@"rod%d", r];
        SCNSphere *capG = [SCNSphere sphereWithRadius:kRodR * 1.25]; capG.segmentCount = 12; capG.firstMaterial = S.rodMat[r];
        SCNNode *cap = [SCNNode nodeWithGeometry:capG]; cap.categoryBitMask = 1 | 4; cap.position = SCNVector3Make(0, L / 2, 0); [rod addChildNode:cap];
        [base addChildNode:rod]; [S.harp addChildNode:base]; S.rod[r] = base;
        // a fatter, invisible stand-in the mouse finds (a 6-pixel rod is hard to hit)
        SCNCylinder *hg = [SCNCylinder cylinderWithRadius:0.13 height:L]; hg.firstMaterial = hitM;
        SCNNode *hit = [SCNNode nodeWithGeometry:hg]; hit.position = SCNVector3Make(0, L / 2, 0); hit.name = [NSString stringWithFormat:@"hit%d", r]; hit.categoryBitMask = 2;
        [base addChildNode:hit];
    }

    // the bow: a dark wooden stick over a ribbon of pale horsehair, a frog at one end (its own node; the window moves it)
    S.bow = [SCNNode node]; S.bow.name = @"bow"; [root addChildNode:S.bow];
    SCNMaterial *wood = [SCNMaterial material]; wood.lightingModelName = SCNLightingModelPhysicallyBased;
    wood.diffuse.contents = [NSColor colorWithSRGBRed:0.20 green:0.12 blue:0.08 alpha:1]; wood.roughness.contents = @0.35; wood.metalness.contents = @0.1;
    SCNMaterial *hair = [SCNMaterial material]; hair.lightingModelName = SCNLightingModelPhysicallyBased;
    hair.diffuse.contents = [NSColor colorWithSRGBRed:0.92 green:0.90 blue:0.84 alpha:1]; hair.roughness.contents = @0.6; hair.doubleSided = YES;
    SCNMaterial *silver = [SCNMaterial material]; silver.lightingModelName = SCNLightingModelPhysicallyBased;
    silver.diffuse.contents = [NSColor colorWithSRGBRed:0.75 green:0.78 blue:0.82 alpha:1]; silver.metalness.contents = @0.9; silver.roughness.contents = @0.25;
    SCNBox *stickG = [SCNBox boxWithWidth:1.75 height:0.04 length:0.04 chamferRadius:0.015]; stickG.firstMaterial = wood;
    SCNNode *stick = [SCNNode nodeWithGeometry:stickG]; stick.position = SCNVector3Make(0, 0.11, 0); [S.bow addChildNode:stick];
    SCNBox *hairG = [SCNBox boxWithWidth:1.55 height:0.012 length:0.055 chamferRadius:0]; hairG.firstMaterial = hair;
    SCNNode *hairN = [SCNNode nodeWithGeometry:hairG]; hairN.position = SCNVector3Make(0.03, 0, 0); hairN.eulerAngles = SCNVector3Make(M_PI / 2, 0, 0); [S.bow addChildNode:hairN];
    SCNBox *frogG = [SCNBox boxWithWidth:0.16 height:0.13 length:0.06 chamferRadius:0.02]; frogG.firstMaterial = wood;
    SCNNode *frog = [SCNNode nodeWithGeometry:frogG]; frog.position = SCNVector3Make(-0.76, 0.06, 0); [S.bow addChildNode:frog];
    SCNBox *tipG = [SCNBox boxWithWidth:0.07 height:0.12 length:0.045 chamferRadius:0.015]; tipG.firstMaterial = silver;
    SCNNode *tip = [SCNNode nodeWithGeometry:tipG]; tip.position = SCNVector3Make(0.85, 0.06, 0); [S.bow addChildNode:tip];

    // the waterfalls: from under the bowl's foot over each step, and spray where they land
    NSImage *dot = softDot(32);
    // streams spill from under the bowl at a few places round the lip and step down the pedestal (a few, not a curtain:
    // the carved stone must show between them, as in the concept)
    auto stream = [&](float ang, float r, float y, float rate, float life, float width) {
        SCNParticleSystem *ps = [SCNParticleSystem particleSystem];
        ps.emitterShape = [SCNBox boxWithWidth:width height:0.01 length:0.02 chamferRadius:0]; ps.birthLocation = SCNParticleBirthLocationVolume;
        ps.birthDirection = SCNParticleBirthDirectionConstant; ps.emittingDirection = SCNVector3Make(0, -1, 0.25); ps.spreadingAngle = 5;
        ps.birthRate = rate; ps.particleLifeSpan = life; ps.particleLifeSpanVariation = life * 0.1;
        ps.particleVelocity = 0.3; ps.particleVelocityVariation = 0.1; ps.acceleration = SCNVector3Make(0, -5.2, 0);
        ps.particleImage = dot; ps.particleSize = 0.03; ps.particleSizeVariation = 0.012; ps.stretchFactor = 0.06;
        ps.particleColor = [NSColor colorWithSRGBRed:0.62 green:0.82 blue:1 alpha:0.32]; ps.particleColorVariation = SCNVector4Make(0, 0, 0.1, 0.15);
        ps.blendMode = SCNParticleBlendModeAdditive; ps.sortingMode = SCNParticleSortingModeNone; ps.lightingEnabled = NO;
        ps.warmupDuration = 1.0;                                  // already pouring on the first frame
        SCNNode *n = [SCNNode node]; n.position = SCNVector3Make(r * std::sin(ang), y, r * std::cos(ang)); n.eulerAngles = SCNVector3Make(0, ang, 0);
        [n addParticleSystem:ps]; [root addChildNode:n];
    };
    auto spray = [&](float ang, float r, float y) {
        SCNParticleSystem *ps = [SCNParticleSystem particleSystem];
        ps.emitterShape = [SCNSphere sphereWithRadius:0.08]; ps.birthLocation = SCNParticleBirthLocationVolume;
        ps.birthDirection = SCNParticleBirthDirectionRandom; ps.birthRate = 30; ps.particleLifeSpan = 1.2;
        ps.particleVelocity = 0.1; ps.acceleration = SCNVector3Make(0, 0.06, 0);
        ps.particleImage = dot; ps.particleSize = 0.18; ps.particleSizeVariation = 0.08;
        ps.particleColor = [NSColor colorWithSRGBRed:0.7 green:0.8 blue:0.92 alpha:0.025];
        ps.blendMode = SCNParticleBlendModeAdditive; ps.lightingEnabled = NO; ps.warmupDuration = 1.2;
        SCNNode *n = [SCNNode node]; n.position = SCNVector3Make(r * std::sin(ang), y, r * std::cos(ang)); [n addParticleSystem:ps]; [root addChildNode:n];
    };
    if (!getenv("FWH_NO_WATERFALLS")) {
        const float spots[6] = {-0.55f, 0.5f, 1.9f, 2.9f, 3.9f, 5.0f};
        for (int k = 0; k < 6; k++) {
            const float a = spots[k], w = k < 2 ? 0.22f : 0.15f, rate = k < 2 ? 420 : 260;
            stream(a, 1.13f, 1.56f, rate, 0.62f, w);                 // off the top lip onto the second step
            stream(a + 0.06f, 1.40f, 0.52f, rate * 0.9f, 0.30f, w * 1.3f);   // over the second step
            stream(a + 0.12f, 1.76f, 0.26f, rate * 0.9f, 0.34f, w * 1.6f);   // off the base into the pool
            spray(a, 1.3f, 0.55f); spray(a + 0.12f, 1.9f, 0.04f);
        }
    }
    return S;
}

} // namespace whs
