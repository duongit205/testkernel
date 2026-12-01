// app/DaemonCtl.h — tạo vùng nhớ chia sẻ + spawn ffkerneld (binary trong bundle)
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#include "esp_ipc.h"

@interface DaemonCtl : NSObject

@property (nonatomic, readonly) pid_t daemonPid;

+ (instancetype)shared;

- (BOOL)ensureShm;              // tạo/mở + mmap shm, giữ fd để truyền cho con
- (int)shmFD;                   // fd của shm (-1 nếu chưa có)

- (BOOL)startWithGamePid:(pid_t)pid;   // spawn daemon bám pid game
- (BOOL)startIfNeeded;
- (void)stop;
- (void)restartWithGamePid:(pid_t)pid;

- (esp_shared_t *)shm;

- (void)pushEnvOK:(BOOL)ok;
- (void)pushHUD:(BOOL)enabled features:(uint32_t)features;
- (void)pushScreenSize:(CGSize)size;

- (NSString *)bridgeStatus;
- (BOOL)bridgeOK;
- (NSString *)selfTestStatus;
- (BOOL)selfTestOK;
- (NSString *)detail;
- (BOOL)daemonAlive;

@end
