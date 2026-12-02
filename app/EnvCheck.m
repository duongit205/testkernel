// app/EnvCheck.m
#import "EnvCheck.h"
#import "DaemonCtl.h"
#import "CrashLog.h"
#import <sys/utsname.h>
#include <glob.h>

@implementation EnvRow
@end

@implementation EnvCheck

+ (NSString *)deviceLine
{
    UIDevice *d = [UIDevice currentDevice];
    struct utsname u; uname(&u);
    NSString *cpu = [NSString stringWithUTF8String:u.machine];
    /* sysctl hw.cputype để phân biệt arm64e: dùng PTRAUTH check */
#if __has_feature(ptrauth_calls)
    NSString *arch = @"arm64e";
#else
    NSString *arch = @"arm64";
#endif
    return [NSString stringWithFormat:@"iOS %@ • %@ • %@", d.systemVersion, arch, cpu];
}

+ (BOOL)pathExists:(NSString *)p
{
    return [[NSFileManager defaultManager] fileExistsAtPath:p];
}

+ (BOOL)hasRootHide
{
    glob_t g = {0};
    int found = 0;
    if (glob("/var/containers/Bundle/Application/.jbroot-*", 0, NULL, &g) == 0 && g.gl_pathc > 0) found = 1;
    globfree(&g);
    if (!found) {
        glob_t g2 = {0};
        if (glob("/private/preboot/*/procursus/.jbroot-*", 0, NULL, &g2) == 0 && g2.gl_pathc > 0) found = 1;
        globfree(&g2);
    }
    const char *jb = getenv("JBROOT");
    if (jb && *jb) found = 1;
    return found;
}

+ (NSString *)jbType
{
    BOOL rootless = [self pathExists:@"/var/jb"];
    BOOL rootHide = [self hasRootHide];
    if (!rootless && !rootHide) return @"Không phát hiện jailbreak";

    NSString *ver = nil;
    NSArray *paths = @[
        @"/var/jb/var/lib/dpkg/info/dopamine.list",
        @"/var/jb/Library/dpkg/info/dopamine.list",
        @"/var/jb/usr/share/dopamine/version"
    ];
    for (NSString *p in paths) {
        NSString *s = [NSString stringWithContentsOfFile:p encoding:NSUTF8StringEncoding error:NULL];
        if (s.length && s.length < 200) { ver = [s componentsSeparatedByString:@"\n"].firstObject; break; }
    }
    NSString *base = rootHide ? @"Dopamine (RootHide)" : @"Dopamine (rootless)";
    return ver.length ? [NSString stringWithFormat:@"%@ %@", base, ver] : base;
}

+ (void)refreshBridge
{
    [[DaemonCtl shared] startIfNeeded];
}

+ (NSArray<EnvRow *> *)rows
{
    DaemonCtl *d = [DaemonCtl shared];
    /* v4.2: KHONG goi startIfNeeded o day nua.
       Ham nay duoc HomeViewController goi moi 1.5 giay, nen neu daemon chet
       ngay sau khi spawn thi app se spawn lien tuc -> bao process -> bi he thong giet. */

    NSMutableArray *a = [NSMutableArray array];

    EnvRow *r1 = [EnvRow new];
    r1.name = @"iOS & Thiết bị";
    r1.value = [self deviceLine];
    r1.ok = YES;
    [a addObject:r1];

    EnvRow *r2 = [EnvRow new];
    r2.name = @"Môi trường";
    r2.value = [self jbType];
    r2.ok = ![[self jbType] hasPrefix:@"Không"];
    [a addObject:r2];

    EnvRow *r3 = [EnvRow new];
    r3.name = @"Kernel Bridge";
    r3.value = [d daemonAlive] ? [d bridgeStatus] : @"Chưa bật — bấm ⟳ Check";
    r3.ok = [d bridgeOK] || ([d shm] && [d shm]->running);
    [a addObject:r3];

    EnvRow *r4 = [EnvRow new];
    r4.name = @"Self-Test R/W";
    r4.value = [d selfTestStatus];
    r4.ok = [d selfTestOK];
    [a addObject:r4];

    return a;
}

+ (BOOL)allOK
{
    for (EnvRow *r in [self rows]) if (!r.ok) return NO;
    return YES;
}

@end
