// app/EnvCheck.h — kiểm tra môi trường kiểu màn hình "KIỂM TRA HỆ THỐNG"
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>

@interface EnvRow : NSObject
@property (nonatomic, copy) NSString *name;
@property (nonatomic, copy) NSString *value;
@property (nonatomic, assign) BOOL ok;
@end

@interface EnvCheck : NSObject
+ (NSArray<EnvRow *> *)rows;
+ (BOOL)allOK;
+ (NSString *)jbType;          // "Dopamine 3.0.13 (RootHide)" | "Không phát hiện"
+ (NSString *)deviceLine;      // "iOS 16.1.1 (20B101) • arm64e"
+ (void)refreshBridge;         // spawn daemon + map shm
@end
