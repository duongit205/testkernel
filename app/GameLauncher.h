// app/GameLauncher.h — tìm Free Fire, spawn kèm libesp.dylib (không cần .deb)
#import <Foundation/Foundation.h>
#import <sys/types.h>

@interface GameLauncher : NSObject

+ (instancetype)shared;

/// @{@"bundle": NSString, @"app": đường dẫn .app, @"exe": đường dẫn binary} — nil nếu không thấy
- (NSDictionary *)findGame;

/// spawn game với dylib inject + fd shm. Trả pid (>0 = ok), kèm err nếu lỗi.
- (pid_t)launchWithShmFD:(int)fd dylib:(NSString *)dylibPath error:(NSString **)err;

- (void)killGame;

@property (nonatomic, readonly) pid_t gamePid;
@property (nonatomic, readonly) NSString *lastError;

@end
