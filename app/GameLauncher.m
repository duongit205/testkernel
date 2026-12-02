// app/GameLauncher.m — spawn game + inject dylib
//
// Cơ chế: app (TrollStore, unsandboxed) gọi posix_spawn trên binary của game với
//   DYLD_INSERT_LIBRARIES = <bundle app>/libesp.dylib
//   ESP_SHM_FD            = 3   (fd vùng nhớ chia sẻ, dup2 sẵn trong file actions)
// Nhờ vậy dylib chạy NGAY TRONG process game -> cửa sổ của nó nằm trên game,
// vẽ ESP đè lên màn hình game thật. Không cần tweak, không cần .deb.
#import "GameLauncher.h"
#import <spawn.h>
#import <signal.h>
#import <errno.h>
#import <fcntl.h>
#import <unistd.h>
#import <string.h>
#include <glob.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include "esp_ipc.h"

extern char **environ;

/* Free Fire: VN / global / TH / ID */
static NSArray<NSString *> *FFBundlePrefixes(void)
{
    return @[ @"com.garena.game.kgvn",
              @"com.dts.freefireth",
              @"com.dts.freefiremax",
              @"com.garena.game.kgth",
              @"com.garena.game.kgid",
              @"com.garena.game.kg" ];
}

static NSArray<NSString *> *FFAppNames(void)
{
    return @[ @"FreeFire.app", @"Free Fire.app", @"FreeFireMax.app" ];
}

@interface GameLauncher ()
@property (nonatomic, assign) pid_t gamePid;
@property (nonatomic, copy)   NSString *lastError;
@end

@implementation GameLauncher

+ (instancetype)shared
{
    static GameLauncher *s;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ s = [[GameLauncher alloc] init]; });
    return s;
}

#pragma mark - tìm game

- (NSDictionary *)dictForAppPath:(NSString *)appPath
{
    if (!appPath.length) return nil;
    NSString *plist = [appPath stringByAppendingPathComponent:@"Info.plist"];
    NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plist];
    if (!info) return nil;

    NSString *exe = info[@"CFBundleExecutable"];
    if (!exe.length) return nil;

    NSString *exePath = [appPath stringByAppendingPathComponent:exe];
    if (![[NSFileManager defaultManager] fileExistsAtPath:exePath]) return nil;

    return @{ @"bundle": info[@"CFBundleIdentifier"] ?: @"",
              @"app":    appPath,
              @"exe":    exePath };
}

/* 1) LSApplicationWorkspace — nhanh và đúng nhất */
- (NSDictionary *)findViaLS
{
    Class wsClass = NSClassFromString(@"LSApplicationWorkspace");
    if (!wsClass) return nil;

    id ws = nil;
    @try {
        ws = [wsClass performSelector:@selector(defaultWorkspace)];
    } @catch (__unused NSException *e) { return nil; }
    if (!ws) return nil;

    NSArray *apps = nil;
    @try {
        apps = [ws performSelector:@selector(allInstalledApplications)];
    } @catch (__unused NSException *e) { return nil; }

    for (id proxy in apps) {
        NSString *bid = nil;
        NSURL    *url = nil;
        @try {
            bid = [proxy performSelector:@selector(bundleIdentifier)];
            if ([proxy respondsToSelector:@selector(bundleURL)])
                url = [proxy performSelector:@selector(bundleURL)];
        } @catch (__unused NSException *e) { continue; }

        if (!bid.length || !url) continue;

        BOOL hit = NO;
        for (NSString *p in FFBundlePrefixes())
            if ([bid hasPrefix:p]) { hit = YES; break; }
        if (!hit) continue;

        NSDictionary *d = [self dictForAppPath:url.path];
        if (d) return d;
    }
    return nil;
}

/* 2) quét thẳng thư mục app — không phụ thuộc private API */
- (NSDictionary *)findViaScan
{
    for (NSString *base in @[ @"/var/containers/Bundle/Application",
                              @"/private/var/containers/Bundle/Application" ]) {
        for (NSString *appName in FFAppNames()) {
            NSString *pattern = [NSString stringWithFormat:@"%@/*/%@", base, appName];
            glob_t g = {0};
            if (glob(pattern.fileSystemRepresentation, 0, NULL, &g) == 0) {
                for (size_t i = 0; i < g.gl_pathc; i++) {
                    NSString *p = [NSString stringWithUTF8String:g.gl_pathv[i]];
                    NSDictionary *d = [self dictForAppPath:p];
                    if (d) { globfree(&g); return d; }
                }
            }
            globfree(&g);
        }
    }
    return nil;
}

- (NSDictionary *)findGame
{
    NSDictionary *d = [self findViaLS];
    if (!d) d = [self findViaScan];
    return d;
}

#pragma mark - env

/* copy environ, bỏ các key mình sẽ ghi đè, thêm key mới */
static char **BuildEnv(NSDictionary<NSString *, NSString *> *add)
{
    size_t cap = 64, n = 0;
    char **env = calloc(cap, sizeof(char *));
    if (!env) return NULL;

    NSArray<NSString *> *keys = add.allKeys;

    for (char **e = environ; e && *e; e++) {
        BOOL skip = NO;
        for (NSString *k in keys) {
            NSString *prefix = [k stringByAppendingString:@"="];
            if (strncmp(*e, prefix.UTF8String, prefix.length) == 0) { skip = YES; break; }
        }
        if (skip) continue;
        if (n + 1 >= cap) { cap *= 2; env = realloc(env, cap * sizeof(char *)); }
        env[n++] = *e;
    }

    for (NSString *k in keys) {
        if (n + 1 >= cap) { cap *= 2; env = realloc(env, cap * sizeof(char *)); }
        NSString *kv = [NSString stringWithFormat:@"%@=%@", k, add[k]];
        env[n++] = strdup(kv.UTF8String);
    }
    env[n] = NULL;
    return env;
}

static void FreeEnv(char **env)
{
    if (!env) return;
    for (char **e = env; *e; e++) {
        /* chỉ free chuỗi mình strdup — nhận diện qua không nằm trong environ */
        BOOL inOrig = NO;
        for (char **o = environ; o && *o; o++) if (*o == *e) { inOrig = YES; break; }
        if (!inOrig) free(*e);
    }
    free(env);
}

#pragma mark - spawn

- (pid_t)launchWithShmFD:(int)fd dylib:(NSString *)dylibPath error:(NSString **)err
{
    self.lastError = nil;

    NSDictionary *g = [self findGame];
    if (!g) {
        self.lastError = @"Không tìm thấy Free Fire trên máy (đã cài bằng App Store chưa?)";
        if (err) *err = self.lastError;
        return -1;
    }
    if (!dylibPath.length || ![[NSFileManager defaultManager] fileExistsAtPath:dylibPath]) {
        self.lastError = @"Thiếu libesp.dylib trong app bundle";
        if (err) *err = self.lastError;
        return -1;
    }
    if (fd < 0) {
        self.lastError = @"Chưa map được shared memory";
        if (err) *err = self.lastError;
        return -1;
    }

    /* nếu đang có bản game cũ chạy (không có ESP) -> tắt trước */
    [self killGame];
    usleep(250 * 1000);

    NSString *exe = g[@"exe"];

    int lf = open("/tmp/ffgame.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (lf >= 0) close(lf);

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);

    /* fd shm -> số cố định */
    posix_spawn_file_actions_adddup2(&fa, fd, ESP_FD_NUM);

    /* log của game ra file (không đè stderr của app) */
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/tmp/ffgame.log",
                                     O_WRONLY | O_CREAT | O_APPEND, 0644);
    posix_spawn_file_actions_adddup2(&fa, STDOUT_FILENO, STDERR_FILENO);

    NSMutableDictionary *envAdd = [NSMutableDictionary dictionary];
    envAdd[@"DYLD_INSERT_LIBRARIES"] = dylibPath;
    envAdd[@(ESP_ENV_FD)]      = [NSString stringWithFormat:@"%d", ESP_FD_NUM];
    envAdd[@(ESP_ENV_GAME_NAME)] = [[exe lastPathComponent] copy];
    envAdd[@(ESP_ENV_DYLIB)]   = dylibPath;

    char **envp = BuildEnv(envAdd);
    if (!envp) {
        posix_spawn_file_actions_destroy(&fa);
        self.lastError = @"Không dựng được môi trường spawn (hết bộ nhớ)";
        if (err) *err = self.lastError;
        return -1;
    }

    char *argv[] = { (char *)exe.fileSystemRepresentation, NULL };
    pid_t pid = 0;
    int rc = posix_spawn(&pid, exe.fileSystemRepresentation, &fa, NULL, argv, envp);

    if (rc != 0) {
        /* lần 2: bỏ redirect log, chỉ giữ dup2 fd shm */
        posix_spawn_file_actions_destroy(&fa);
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_adddup2(&fa, fd, ESP_FD_NUM);
        rc = posix_spawn(&pid, exe.fileSystemRepresentation, &fa, NULL, argv, envp);
        NSLog(@"[FFKernel] retry spawn (không log) rc=%d", rc);
    }

    FreeEnv(envp);
    posix_spawn_file_actions_destroy(&fa);

    if (rc != 0) {
        self.lastError = [NSString stringWithFormat:@"posix_spawn lỗi %d (%s)", rc, strerror(rc)];
        if (err) *err = self.lastError;
        return -1;
    }

    self.gamePid = pid;
    NSLog(@"[FFKernel] spawned %@ pid=%d dylib=%@", g[@"bundle"], pid, dylibPath);
    return pid;
}

- (void)killGame
{
    if (self.gamePid > 0) {
        kill(self.gamePid, SIGKILL);
        self.gamePid = 0;
    }
    /* dọn bản chạy ngoài (nếu có) để không có 2 instance */
    NSDictionary *g = [self findGame];
    NSString *exeName = [g[@"exe"] lastPathComponent];
    if (!exeName.length) return;

    /* quét qua sysctl KERN_PROC_ALL cho chắc, không dùng ps */
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) != 0 || sz == 0) return;

    struct kinfo_proc *buf = malloc(sz);
    if (!buf) return;
    if (sysctl(mib, 4, buf, &sz, NULL, 0) == 0) {
        int cnt = (int)(sz / sizeof(struct kinfo_proc));
        for (int i = 0; i < cnt; i++) {
            const char *name = buf[i].kp_proc.p_comm;
            if (name && strncmp(name, exeName.UTF8String, strlen(exeName.UTF8String)) == 0) {
                pid_t p = buf[i].kp_proc.p_pid;
                if (p > 1 && p != getpid()) kill(p, SIGKILL);
            }
        }
    }
    free(buf);
}

@end
