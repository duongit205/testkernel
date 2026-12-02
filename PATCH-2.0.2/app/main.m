// app/main.m — v4.2
//
// Nguyên tắc: mọi thứ có thể chết đều phải để lại dấu vết TRƯỚC khi chết.
// ZCrashInstall() là dòng đầu tiên, trước cả UIApplicationMain.
#import <UIKit/UIKit.h>
#import <sys/stat.h>
#import <unistd.h>
#import "AppDelegate.h"
#import "DaemonCtl.h"
#import "CrashLog.h"
#import "FFVersion.h"

int main(int argc, char *argv[])
{
    @autoreleasepool {
        /* TrollStore app chạy unsandboxed -> đảm bảo thư mục dữ liệu tồn tại */
        mkdir("/var/mobile/Library/FFKernel", 0755);

        ZCrashInstall();
        ZLog(@"==============================================");
        ZLog(@"%@ | compile: %@", @FF_VERSION_LINE, ZBuildStamp());
        ZLog(@"start pid=%d argv0=%s", getpid(), (argc > 0 && argv[0]) ? argv[0] : "?");

        ZBreadcrumb(@"main: truoc UIApplicationMain");

        int ret = UIApplicationMain(argc, argv, nil, @"AppDelegate");

        ZLog(@"UIApplicationMain tra ve %d (thoat binh thuong)", ret);
        [[DaemonCtl shared] stop];
        return ret;
    }
}
