// app/DaemonCtl.m — v3
//
// App tạo file shm, giữ fd, rồi spawn ffkerneld với fd đó (dup2 -> ESP_FD_NUM).
// Không cần daemon cài qua Sileo: binary nằm ngay trong .app.
#import "DaemonCtl.h"
#import "CrashLog.h"
#import <spawn.h>
#import <sys/mman.h>
#import <sys/stat.h>
#import <fcntl.h>
#import <unistd.h>
#import <signal.h>
#include <string.h>
#include <errno.h>

extern char **environ;

@interface DaemonCtl ()
@property (nonatomic, assign) pid_t daemonPid;
@property (nonatomic, assign) esp_shared_t *shm;
@property (nonatomic, assign) int shmFD;
@property (nonatomic, assign) NSTimeInterval lastSpawnAt;   /* v4.2: chống spawn dồn dập */
@end

@implementation DaemonCtl

+ (instancetype)shared
{
    static DaemonCtl *s;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ s = [[DaemonCtl alloc] init]; });
    return s;
}

#pragma mark - shm

- (BOOL)ensureShm
{
    /* v4.1 FIX: phải đọc ivar _shm, KHÔNG dùng self.shm —
       self.shm đi qua getter bên dưới, getter lại gọi ensureShm => đệ quy vô hạn, tràn stack, app crash ngay khi launch. */
    if (_shm) return YES;

    mkdir("/var/mobile/Library/FFKernel", 0755);

    int fd = open(ESP_SHM_PATH, O_RDWR | O_CREAT, 0666);
    if (fd < 0) return NO;

    if (ftruncate(fd, sizeof(esp_shared_t)) != 0) { close(fd); return NO; }

    void *p = mmap(NULL, sizeof(esp_shared_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) { close(fd); return NO; }

    esp_shared_t *sh = (esp_shared_t *)p;

    if (sh->magic != ESP_MAGIC || sh->version != ESP_VERSION) {
        memset(sh, 0, sizeof(esp_shared_t));
        sh->magic    = ESP_MAGIC;
        sh->version  = ESP_VERSION;
        sh->screen_w = 1170.0f;
        sh->screen_h = 2532.0f;
        sh->features = (F_LINE | F_BOX | F_DIST);
    }

    chmod(ESP_SHM_PATH, 0666);
    _shmFD = fd;
    _shm   = sh;
    return YES;
}

- (int)shmFD
{
    [self ensureShm];
    return _shmFD;
}

- (esp_shared_t *)shm
{
    [self ensureShm];
    return _shm;
}

#pragma mark - daemon

- (BOOL)daemonAlive
{
    if (self.daemonPid <= 0) return NO;
    if (kill(self.daemonPid, 0) == 0) return YES;
    return NO;
}

- (BOOL)startWithGamePid:(pid_t)pid
{
    ZBreadcrumb(@"DaemonCtl: startWithGamePid vao");

    if (![self ensureShm]) {
        ZLog(@"ensureShm FAILED (khong tao duoc shm)");
        return NO;
    }

    if ([self daemonAlive]) {
        /* daemon đang chạy: chỉ cần nó biết pid mới -> khởi động lại cho sạch */
        if (pid > 0 && self.shm->pid != (uint32_t)pid) {
            [self stop];
        } else {
            return YES;
        }
    }

    /* v4.2: nếu daemon chết ngay sau khi spawn, HomeViewController refresh mỗi 1.5s
       sẽ spawn lại liên tục -> bão process, app bị hệ thống giết. Chặn bằng cooldown. */
    NSTimeInterval now = [NSDate timeIntervalSinceReferenceDate];
    if (_lastSpawnAt > 0 && (now - _lastSpawnAt) < 8.0) {
        ZLog(@"spawn bo qua (cooldown %.1fs)", now - _lastSpawnAt);
        return NO;
    }
    _lastSpawnAt = now;

    NSString *bin = [[[NSBundle mainBundle] bundlePath] stringByAppendingPathComponent:@"ffkerneld"];
    if (![[NSFileManager defaultManager] fileExistsAtPath:bin]) {
        ZLog(@"khong thay ffkerneld trong bundle: %@", bin);
        return NO;
    }
    chmod(bin.fileSystemRepresentation, 0755);
    ZBreadcrumb(@"DaemonCtl: chuan bi posix_spawn ffkerneld");

    self.shm->game_pid = (uint32_t)(pid > 0 ? pid : 0);
    self.shm->inject_ok = 0;
    self.shm->tick = 0;
    if (pid <= 0) self.shm->pid = 0;

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);

    /* tạo sẵn file log để addopen không làm spawn thất bại */
    int lf = open("/tmp/ffkerneld.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (lf >= 0) close(lf);

    posix_spawn_file_actions_adddup2(&fa, self.shmFD, ESP_FD_NUM);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/tmp/ffkerneld.log",
                                     O_WRONLY | O_CREAT | O_APPEND, 0644);
    posix_spawn_file_actions_adddup2(&fa, STDOUT_FILENO, STDERR_FILENO);

    setenv(ESP_ENV_FD, [[NSString stringWithFormat:@"%d", ESP_FD_NUM] UTF8String], 1);
    char pidbuf[16];
    snprintf(pidbuf, sizeof(pidbuf), "%d", pid > 0 ? pid : 0);
    setenv(ESP_ENV_GAME_PID, pidbuf, 1);

    const char *path = bin.fileSystemRepresentation;
    char *argv[] = { (char *)path, NULL };
    pid_t p = 0;
    int rc = posix_spawn(&p, path, &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);

    if (rc != 0) {
        ZLog(@"posix_spawn ffkerneld loi %d (%s)", rc, strerror(rc));
        return NO;
    }

    ZLog(@"ffkerneld spawned pid=%d", p);
    self.daemonPid = p;
    return YES;
}

- (BOOL)startIfNeeded
{
    if (![self ensureShm]) return NO;
    if ([self daemonAlive] && self.shm && self.shm->running) return YES;
    return [self startWithGamePid:(pid_t)self.shm->game_pid];
}

- (void)stop
{
    if (self.daemonPid > 0) {
        kill(self.daemonPid, SIGTERM);
        self.daemonPid = 0;
    }
    if (self.shm) {
        self.shm->running = 0;
        self.shm->count   = 0;
        self.shm->pid     = 0;
        self.shm->enabled = 0;
    }
}

- (void)restartWithGamePid:(pid_t)pid
{
    [self stop];
    usleep(300 * 1000);
    [self startWithGamePid:pid];
}

#pragma mark - điều khiển

- (void)pushEnvOK:(BOOL)ok { if (self.shm) self.shm->env_ok = ok ? 1 : 0; }

- (void)pushHUD:(BOOL)en features:(uint32_t)f
{
    if (!self.shm) return;
    self.shm->features = f;
    self.shm->enabled  = en ? 1 : 0;
}

- (void)pushScreenSize:(CGSize)s
{
    if (!self.shm || s.width < 1 || s.height < 1) return;
    self.shm->screen_w = (float)s.width;
    self.shm->screen_h = (float)s.height;
}

#pragma mark - trạng thái

- (BOOL)bridgeOK { return self.shm && self.shm->running && [self selfTestOK]; }

- (NSString *)bridgeStatus
{
    if (!self.shm) return @"Chưa tạo vùng nhớ";
    if (!self.shm->running) return @"Mất kết nối";
    return self.shm->errmsg[0] ? [NSString stringWithUTF8String:self.shm->errmsg]
                               : @"Đã kết nối";
}

- (BOOL)selfTestOK { return self.shm && self.shm->running && self.shm->errmsg[0] == 0; }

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
