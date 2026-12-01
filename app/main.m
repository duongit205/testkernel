// app/main.m
#import <UIKit/UIKit.h>
#import <sys/stat.h>
#import "AppDelegate.h"
#import "DaemonCtl.h"

int main(int argc, char *argv[])
{
    @autoreleasepool {
        /* TrollStore app chạy unsandboxed -> đảm bảo thư mục dữ liệu tồn tại */
        mkdir("/var/mobile/Library/FFKernel", 0755);

        int ret = UIApplicationMain(argc, argv, nil, @"AppDelegate");

        [[DaemonCtl shared] stop];
        return ret;
    }
}
