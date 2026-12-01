// app/DaemonCtl.m
#import "DaemonCtl.h"
#import <spawn.h>
#import <sys/mman.h>
#import <sys/stat.h>
#import <fcntl.h>
#import <unistd.h>
#include <string.h>
#include <signal.h>

extern char **environ;

@interface DaemonCtl ()
@property (nonatomic, assign) pid_t daemonPid;
@property (nonatomic, assign) esp_shared_t *shm;
@property (nonatomic, assign) int shmFD;
@end

@implementation DaemonCtl

+ (instancetype)shared
{
    static DaemonCtl *s;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ s = [[DaemonCtl alloc] init]; });
    return s;
}

- (BOOL)mapShared
{
    if (self.shm) return YES;
    mkdir("/var/mobile/Library/FFKernel", 0755);
    for (int i = 0; i < 20; i++) {
        int fd = open(ESP_SHM_PATH, O_RDWR, 0666);
        if (fd < 0) { usleep(100 * 1000); continue; }
        void *p = mmap(NULL, sizeof(esp_shared_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED) { close(fd); continue; }
        esp_shared_t *sh = (esp_shared_t *)p;
        if (sh->magic == ESP_MAGIC) {
            self.shmFD = fd;
            self.shm   = sh;
            return YES;
        }
        munmap(p, sizeof(esp_shared_t));
        close(fd);
        usleep(100 * 1000);
    }
    return NO;
}

- (BOOL)startIfNeeded
{
    if (self.daemonPid > 0 && kill(self.daemonPid, 0) == 0 && [self mapShared] && self.shm->running)
        return YES;

    NSString *bin = [[[NSBundle mainBundle] bundlePath] stringByAppendingPathComponent:@"ffkerneld"];
    if (![[NSFileManager defaultManager] fileExistsAtPath:bin]) return NO;
    chmod(bin.fileSystemRepresentation, 0755);

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/tmp/ffkerneld.log",
                                     O_WRONLY | O_CREAT | O_APPEND, 0644);
    posix_spawn_file_actions_adddup2(&fa, STDOUT_FILENO, STDERR_FILENO);

    const char *path = bin.fileSystemRepresentation;
    char *argv[] = { (char *)path, NULL };
    pid_t pid = 0;
    int rc = posix_spawn(&pid, path, &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0) return NO;

    self.daemonPid = pid;
    return [self mapShared];
}

- (void)stop
{
    if (self.daemonPid > 0) { kill(self.daemonPid, SIGTERM); self.daemonPid = 0; }
    if (self.shm) { self.shm->running = 0; self.shm->enabled = 0; }
}

- (esp_shared_t *)shm { return self.shm; }

- (void)pushEnvOK:(BOOL)ok     { if (self.shm) self.shm->env_ok = ok ? 1 : 0; }
- (void)pushHUD:(BOOL)en features:(uint32_t)f
{
    if (!self.shm) return;
    self.shm->features = f;
    self.shm->enabled  = en ? 1 : 0;
}
- (void)pushScreenSize:(CGSize)s
{
    if (!self.shm) return;
    self.shm->screen_w = (float)s.width;
    self.shm->screen_h = (float)s.height;
}

- (BOOL)bridgeOK
{
    return self.shm && self.shm->running && [self selfTestOK];
}

- (NSString *)bridgeStatus
{
    if (!self.shm) return @"Chưa kết nối";
    if (!self.shm->running) return @"Mất kết nối";
    return self.shm->errmsg[0] ? [NSString stringWithUTF8String:self.shm->errmsg] : @"Đã kết nối";
}

- (BOOL)selfTestOK
{
    return self.shm && self.shm->running && self.shm->errmsg[0] == 0;
}

- (NSString *)selfTestStatus
{
    if (!self.shm) return @"N/A";
    return [self selfTestOK] ? @"PASS" : @"FAIL";
}

- (NSString *)detail
{
    if (!self.shm || !self.shm->errmsg[0]) return @"";
    return [NSString stringWithUTF8String:self.shm->errmsg];
}

@end
