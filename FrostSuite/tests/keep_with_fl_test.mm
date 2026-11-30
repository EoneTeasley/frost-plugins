// does the plugin's window call frostKeepWithFL once it is in a window? Opens it as a host does, spins the run loop
// 0.6 s, and reads what was appended to ~/Library/Logs/Frost Plugins/windows.log. usage: keeptest <bundle> <factory> <subtype>
#include "../kit/host_check.h"
int main(int argc, char **argv) { @autoreleasepool {
    [NSApplication sharedApplication];
    NSString *log = [@"~/Library/Logs/Frost Plugins/windows.log" stringByExpandingTildeInPath];
    unsigned long long before = [[[NSFileManager defaultManager] attributesOfItemAtPath:log error:nil] fileSize];
    const char *s = argv[3]; OSType sub = (OSType)s[0] << 24 | (OSType)s[1] << 16 | (OSType)s[2] << 8 | (OSType)s[3];
    AudioComponentDescription d = {kAudioUnitType_Effect, sub, 'FrML', 0, 0};
    AudioComponent c = frost::hostcheck::registerBundle(argv[1], (__bridge CFStringRef)@(argv[2]), d, CFSTR("Frost: keep test"));
    if (!c) { printf("could not load\n"); return 2; }
    AudioUnit u; if (AudioComponentInstanceNew(c, &u)) { printf("no instance\n"); return 2; }
    NSView *v = frost::hostcheck::openWindow(u); if (!v) return 2;
    [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.6]];
    NSFileHandle *h = [NSFileHandle fileHandleForReadingAtPath:log]; [h seekToFileOffset:before];
    NSString *added = [[NSString alloc] initWithData:[h readDataToEndOfFile] encoding:NSUTF8StringEncoding];
    int n = 0; for (NSString *line in [added componentsSeparatedByString:@"\n"]) if ([line containsString:@" opened · FL full screen"]) { n++; printf("  log: %s\n", [[line substringToIndex:MIN(line.length, (NSUInteger)90)] UTF8String]); }
    printf("%s: keep-with-FL ran %d time(s)\n", argv[3], n);
    return n == 1 ? 0 : 1;
}}
