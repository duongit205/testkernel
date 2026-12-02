// app/AppDelegate.m — v4.2
//
// THAY DOI QUAN TRONG so voi 2.0.1:
//   didFinishLaunchingWithOptions KHONG con dong vao DaemonCtl.
//   Khởi động chỉ dựng UI. Daemon chỉ được spawn khi người dùng bấm
//   "⟳ Check" hoặc "▶ LAUNCH GAME" — nên dù daemon/kernel có chết thế nào,
//   app vẫn mở được và ta đọc được log.
#import <UIKit/UIKit.h>
#import "Theme.h"
#import "DaemonCtl.h"
#import "EnvCheck.h"
#import "AppDelegate.h"
#import "CrashLog.h"
#import "FFVersion.h"

/* tab Account: build info + log/crash tail (đọc trực tiếp trên máy) */
@interface AccountViewController : UIViewController
@end

@implementation AccountViewController
{
    UITextView *_tv;
}

- (void)viewDidLoad
{
    [super viewDidLoad];
    self.title = @"Account";
    self.view.backgroundColor = COL_BG;

    UILabel *head = [[UILabel alloc] init];
    head.numberOfLines = 0;
    head.textColor = COL_TEXT;
    head.font = [UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular];
    head.translatesAutoresizingMaskIntoConstraints = NO;
    head.text = [NSString stringWithFormat:
                 @"%@\nBundle: com.ff.kernel\nCompile: %@\n\n%@\n\n"
                 @"Log tren may (Filza):\n/var/mobile/Library/FFKernel/\n"
                 @"  launch.log  — cac buoc khoi dong\n"
                 @"  crash.log   — ly do vang (neu co)",
                 @FF_VERSION_LINE, ZBuildStamp(), [EnvCheck deviceLine]];
    [self.view addSubview:head];

    _tv = [[UITextView alloc] init];
    _tv.backgroundColor = COL_CARD;
    _tv.textColor = COL_TEXT;
    _tv.font = [UIFont monospacedSystemFontOfSize:10 weight:UIFontWeightRegular];
    _tv.editable = NO;
    _tv.layer.cornerRadius = 12;
    _tv.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:_tv];

    [NSLayoutConstraint activateConstraints:@[
        [head.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor constant:14],
        [head.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor constant:16],
        [head.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-16],

        [_tv.topAnchor constraintEqualToAnchor:head.bottomAnchor constant:12],
        [_tv.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor constant:16],
        [_tv.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-16],
        [_tv.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor constant:-12],
    ]];
}

- (void)viewWillAppear:(BOOL)animated
{
    [super viewWillAppear:animated];
    [self reload];
}

- (void)reload
{
    NSString *crash = ZCrashTail(2600);
    NSString *logt  = ZLogTail(2600);
    NSMutableString *s = [NSMutableString string];
    [s appendString:@"===== CRASH (moi nhat o cuoi) =====\n"];
    [s appendString:crash.length ? crash : @"(chua co crash nao)"];
    [s appendString:@"\n\n===== LAUNCH LOG =====\n"];
    [s appendString:logt.length ? logt : @"(chua co)"];
    _tv.text = s;
    _tv.layoutManager.allowsNonContiguousLayout = YES;
}
@end

#import "Screens.h"

@implementation AppDelegate

- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)launchOptions
{
    ZBreadcrumb(@"AppDelegate: bat dau dung UI");

    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];

    ZBreadcrumb(@"AppDelegate: tao 4 view controller");
    UIViewController *home  = [[HomeViewController alloc] init];
    UIViewController *build = [[BuildViewController alloc] init];
    UIViewController *acct  = [[AccountViewController alloc] init];
    UIViewController *set   = [[SettingsViewController alloc] init];

    UITabBarController *tb = [[UITabBarController alloc] init];
    tb.viewControllers = @[home, build, acct, set];
    tb.tabBar.barTintColor = COL_CARD;
    tb.tabBar.tintColor = COL_GREEN;

    self.window.rootViewController = tb;
    self.window.backgroundColor = COL_BG;
    [self.window makeKeyAndVisible];

    /* KHONG goi DaemonCtl o day nua (v4.2) — xem dau file */
    ZBreadcrumb(@"AppDelegate: UI da hien, ket thuc didFinishLaunching");
    return YES;
}

- (void)applicationDidEnterBackground:(UIApplication *)application
{
    /* daemon là process riêng -> app xuống nền vẫn chạy */
    ZLog(@"vao background");
}

@end
