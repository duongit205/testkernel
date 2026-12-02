// app/CrashLog.m — v4.2
//
// Mục đích: khi app "màn hình đen rồi văng", ta cần biết NÓ CHẾT Ở BƯỚC NÀO.
// - launch.log : mỗi lần mở app ghi lại các mốc (main -> AppDelegate -> tab ...)
// - crash.log  : signal (SIGSEGV/SIGABRT/...) hoặc NSException cuối cùng, kèm
//                breadcrumb cuối + callStackSymbols
// Đọc bằng Filza: /var/mobile/Library/FFKernel/
#import "CrashLog.h"

#include <stdarg.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/time.h>

static int  gLaunchFD = -1;
static char gLastStep[192] = "chua-co";   /* ASCII để signal handler dùng an toàn */

static void zWriteRaw(int fd, const char *s, size_t n)
{
    if (fd < 0 || !s || !n) return;
    ssize_t r = write(fd, s, n);
    (void)r;
}

static void zStamp(char *out, size_t cap)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    struct tm tmv;
    time_t sec = tv.tv_sec;
    localtime_r(&sec, &tmv);
    snprintf(out, cap, "%02d:%02d:%02d.%03d",
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec, (int)(tv.tv_usec / 1000));
}

/* Mở crash.log (async-signal-safe: chỉ open/write/close) rồi ghi 1 khối. */
static void zAppendCrash(const char *text)
{
    int fd = open(ZCRASH_PATH, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) return;
    char ts[32];
    zStamp(ts, sizeof(ts));
    zWriteRaw(fd, "\n", 1);
    zWriteRaw(fd, ts, strlen(ts));
    zWriteRaw(fd, "  ", 2);
    if (text) zWriteRaw(fd, text, strlen(text));
    zWriteRaw(fd, "\n", 1);
    close(fd);
}

static void zSignalHandler(int sig)
{
    char buf[400];
    const char *name = "?";
    switch (sig) {
        case SIGSEGV: name = "SIGSEGV (truy cap bo nho sai)"; break;
        case SIGBUS:  name = "SIGBUS";  break;
        case SIGABRT: name = "SIGABRT (abort / assert)"; break;
        case SIGILL:  name = "SIGILL (lenh sai / arm64e ptrauth?)"; break;
        case SIGFPE:  name = "SIGFPE"; break;
        case SIGTRAP: name = "SIGTRAP"; break;
        case SIGPIPE: name = "SIGPIPE"; break;
        default: break;
    }
    snprintf(buf, sizeof(buf), "SIGNAL %d %s | buoc cuoi: %s", sig, name, gLastStep);
    zAppendCrash(buf);

    /* trả lại handler mặc định để hệ thống vẫn sinh .ips trong CrashReporter */
    signal(sig, SIG_DFL);
    raise(sig);
}

static void zExceptionHandler(NSException *e)
{
    @autoreleasepool {
        char buf[1200];
        snprintf(buf, sizeof(buf),
                 "OBJC EXCEPTION %s: %s | buoc cuoi: %s",
                 e.name ? e.name.UTF8String : "?",
                 e.reason ? e.reason.UTF8String : "?",
                 gLastStep);
        zAppendCrash(buf);

        NSArray<NSString *> *st = e.callStackSymbols;
        NSUInteger n = st.count > 24 ? 24 : st.count;
        for (NSUInteger i = 0; i < n; i++) {
            NSString *line = [NSString stringWithFormat:@"  at %@", st[i]];
            if (line.length < 900) zAppendCrash(line.UTF8String);
        }
    }
}

void ZCrashInstall(void)
{
    mkdir("/var/mobile/Library/FFKernel", 0755);

    /* mỗi lần launch ghi đè launch.log (crash.log thì cộng dồn) */
    gLaunchFD = open(ZLOG_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    chmod(ZLOG_PATH, 0644);
    chmod(ZCRASH_PATH, 0644);

    NSSetUncaughtExceptionHandler(&zExceptionHandler);

    int sigs[] = { SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE, SIGTRAP, SIGPIPE };
    for (size_t i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++) {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = zSignalHandler;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESETHAND;
        sigaction(sigs[i], &sa, NULL);
    }
}

NSString *ZBuildStamp(void)
{
    return [NSString stringWithUTF8String:__DATE__ " " __TIME__];
}

void ZLog(NSString *fmt, ...)
{
    if (!fmt) return;
    va_list ap;
    va_start(ap, fmt);
    NSString *msg = [[NSString alloc] initWithFormat:fmt arguments:ap];
    va_end(ap);
    if (!msg) return;

    NSLog(@"[FFKernel] %@", msg);
    if (gLaunchFD >= 0) {
        char ts[32];
        zStamp(ts, sizeof(ts));
        NSMutableData *d = [NSMutableData data];
        [d appendBytes:ts length:strlen(ts)];
        [d appendBytes:"  " length:2];
        const char *u = msg.UTF8String;
        if (u) [d appendBytes:u length:strlen(u)];
        [d appendBytes:"\n" length:1];
        zWriteRaw(gLaunchFD, (const char *)d.bytes, d.length);
    }
}

void ZBreadcrumb(NSString *step)
{
    if (!step) return;
    /* giữ bản ASCII để signal handler khỏi phải dựng NSString */
    const char *u = step.UTF8String;
    size_t i = 0;
    if (u) {
        for (; u[i] && i < sizeof(gLastStep) - 1; i++) gLastStep[i] = u[i];
    }
    gLastStep[i] = 0;
    ZLog(@"breadcrumb: %@", step);
}

static NSString *zTailOf(NSString *path, NSUInteger maxBytes)
{
    NSData *d = [NSData dataWithContentsOfFile:path];
    if (!d.length) return @"";
    if (d.length > maxBytes) d = [d subdataWithRange:NSMakeRange(d.length - maxBytes, maxBytes)];
    NSString *s = [[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding];
    if (!s) {
        /* có thể cắt giữa ký tự UTF-8 -> bỏ dần byte đầu */
        NSMutableData *m = [d mutableCopy];
        while (m.length > 1) {
            NSString *t = [[NSString alloc] initWithData:m encoding:NSUTF8StringEncoding];
            if (t) return t;
            [m replaceBytesInRange:NSMakeRange(0, 1) withBytes:NULL length:0];
        }
        return @"(khong doc duoc utf8)";
    }
    return s;
}

NSString *ZCrashTail(NSUInteger maxBytes) { return zTailOf(@ZCRASH_PATH, maxBytes); }
NSString *ZLogTail(NSUInteger maxBytes)   { return zTailOf(@ZLOG_PATH,   maxBytes); }
