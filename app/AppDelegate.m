// app/AppDelegate.m
#import <UIKit/UIKit.h>
#import "Theme.h"
#import "DaemonCtl.h"
#import "EnvCheck.h"
#import "AppDelegate.h"

/* tab Account đơn giản (TrollStore / build info) */
@interface AccountViewController : UIViewController
@end
@implementation AccountViewController
- (void)viewDidLoad
{
    [super viewDidLoad];
    self.title = @"Account";
    self.view.backgroundColor = COL_BG;

    UILabel *l = [[UILabel alloc] init];
    l.numberOfLines = 0;
    l.textColor = COL_TEXT;
    l.font = [UIFont monospacedSystemFontOfSize:13 weight:UIFontWeightRegular];
    l.text = [NSString stringWithFormat:
              @"FF Kernel 1.0.0\nBundle: com.ff.kernel\n\n%@\n\nKernel-only build:\nkhông inject vào game,\nkhông hook anti-cheat.",
              [EnvCheck deviceLine]];
    l.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:l];
    [NSLayoutConstraint activateConstraints:@[
        [l.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor constant:20],
        [l.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor constant:20],
        [l.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-20],
    ]];
}
@end

#import "Screens.h"

@implementation AppDelegate

- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)launchOptions
{
    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];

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

    [[DaemonCtl shared] startIfNeeded];
    return YES;
}

- (void)applicationDidEnterBackground:(UIApplication *)application
{
    /* giữ daemon chạy để overlay vẫn có dữ liệu */
}

@end
