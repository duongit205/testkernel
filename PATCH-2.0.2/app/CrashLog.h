// app/CrashLog.h — ghi log khởi động + bắt crash ngay từ main()
#ifndef CRASHLOG_H
#define CRASHLOG_H

#import <Foundation/Foundation.h>

/* Gọi NGAY ĐẦU main(): tạo thư mục, mở log, gắn handler signal + exception. */
void ZCrashInstall(void);

/* Ghi 1 dòng vào launch.log (kèm mốc thời gian) và ra NSLog. */
void ZLog(NSString *fmt, ...) NS_FORMAT_FUNCTION(1, 2);

/* Ghi "đang ở bước nào" — nếu crash, dòng cuối cùng này vào crash.log. */
void ZBreadcrumb(NSString *step);

/* "Dec  2 2026 07:41:03" — lúc binary được compile (__DATE__ __TIME__). */
NSString *ZBuildStamp(void);

/* Nội dung cuối của crash.log / launch.log (cắt còn maxBytes). */
NSString *ZCrashTail(NSUInteger maxBytes);
NSString *ZLogTail(NSUInteger maxBytes);

#define ZLOG_PATH   "/var/mobile/Library/FFKernel/launch.log"
#define ZCRASH_PATH "/var/mobile/Library/FFKernel/crash.log"

#endif
