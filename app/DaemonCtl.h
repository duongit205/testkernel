// app/DaemonCtl.h — spawn ffkerneld (binary nhúng trong .app) + map shared memory
#import <Foundation/Foundation.h>
#include "esp_ipc.h"

@interface DaemonCtl : NSObject
@property (nonatomic, readonly) pid_t daemonPid;

+ (instancetype)shared;

- (BOOL)startIfNeeded;
- (void)stop;
- (esp_shared_t *)shm;
- (BOOL)mapShared;

- (void)pushEnvOK:(BOOL)ok;
- (void)pushHUD:(BOOL)enabled features:(uint32_t)features;
- (void)pushScreenSize:(CGSize)size;

- (NSString *)bridgeStatus;      // "Đã kết nối" / lỗi
- (BOOL)bridgeOK;
- (NSString *)selfTestStatus;
- (BOOL)selfTestOK;
- (NSString *)detail;            // errmsg từ daemon
@end
