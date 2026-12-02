// app/SettingsViewController.m — sửa offsets.conf ngay trên máy + restart daemon
#import <UIKit/UIKit.h>
#import <sys/stat.h>
#import "Theme.h"
#import "DaemonCtl.h"
#import "Screens.h"
#include "esp_ipc.h"

@implementation SettingsViewController
{
    UITextView *_tv;
    UILabel    *_hint;
}

- (void)viewDidLoad
{
    [super viewDidLoad];
    self.title = @"Settings";
    self.view.backgroundColor = COL_BG;

    _hint = [[UILabel alloc] init];
    _hint.text = @"offsets.conf — calibrate theo build iOS + phiên bản game. Lưu xong bấm Restart.";
    _hint.textColor = COL_SUB;
    _hint.font = [UIFont systemFontOfSize:12];
    _hint.numberOfLines = 0;
    _hint.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:_hint];

    _tv = [[UITextView alloc] init];
    _tv.backgroundColor = COL_CARD;
    _tv.textColor = COL_TEXT;
    _tv.font = [UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular];
    _tv.autocorrectionType = UITextAutocorrectionTypeNo;
    _tv.autocapitalizationType = UITextAutocapitalizationTypeNone;
    _tv.layer.cornerRadius = 12;
    _tv.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:_tv];

    UIStackView *bar = [[UIStackView alloc] init];
    bar.axis = UILayoutConstraintAxisHorizontal;
    bar.distribution = UIStackViewDistributionFillEqually;
    bar.spacing = 10;
    bar.translatesAutoresizingMaskIntoConstraints = NO;

    UIButton *save = [UIButton buttonWithType:UIButtonTypeSystem];
    [save setTitle:@"Lưu" forState:UIControlStateNormal];
    save.backgroundColor = COL_GREEN;
    [save setTitleColor:[UIColor blackColor] forState:UIControlStateNormal];
    save.titleLabel.font = [UIFont systemFontOfSize:15 weight:UIFontWeightBold];
    [save ffRound:12 border:nil];
    [save addTarget:self action:@selector(saveConf) forControlEvents:UIControlEventTouchUpInside];

    UIButton *restart = [UIButton buttonWithType:UIButtonTypeSystem];
    [restart setTitle:@"Restart daemon" forState:UIControlStateNormal];
    [restart setTitleColor:COL_GREEN forState:UIControlStateNormal];
    restart.titleLabel.font = [UIFont systemFontOfSize:15 weight:UIFontWeightBold];
    [restart ffRound:12 border:COL_GREEN_DIM];
    [restart addTarget:self action:@selector(restartDaemon) forControlEvents:UIControlEventTouchUpInside];

    [bar addArrangedSubview:save];
    [bar addArrangedSubview:restart];
    [self.view addSubview:bar];

    [NSLayoutConstraint activateConstraints:@[
        [_hint.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor constant:12],
        [_hint.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor constant:16],
        [_hint.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-16],

        [_tv.topAnchor constraintEqualToAnchor:_hint.bottomAnchor constant:10],
        [_tv.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor constant:16],
        [_tv.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-16],
        [_tv.bottomAnchor constraintEqualToAnchor:bar.topAnchor constant:-12],

        [bar.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor constant:16],
        [bar.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-16],
        [bar.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor constant:-12],
        [bar.heightAnchor constraintEqualToConstant:46],
    ]];

    [self loadConf];
}

- (void)loadConf
{
    mkdir("/var/mobile/Library/FFKernel", 0755);
    NSString *path = @"/var/mobile/Library/FFKernel/offsets.conf";
    NSString *s = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL];
    if (!s.length) {
        NSString *tpl = [[NSBundle mainBundle] pathForResource:@"offsets" ofType:@"conf"];
        s = tpl ? [NSString stringWithContentsOfFile:tpl encoding:NSUTF8StringEncoding error:NULL] : nil;
    }
    _tv.text = s.length ? s : @"# chưa có offsets.conf trong bundle";
}

- (void)saveConf
{
    NSString *path = @"/var/mobile/Library/FFKernel/offsets.conf";
    NSError *e = nil;
    [_tv.text writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:&e];
    chmod(path.fileSystemRepresentation, 0644);
    UIAlertController *a = [UIAlertController alertControllerWithTitle:nil
                                                             message:(e ? e.localizedDescription : @"Đã lưu offsets.conf")
                                                      preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]];
    [self presentViewController:a animated:YES completion:nil];
}

- (void)restartDaemon
{
    DaemonCtl *d = [DaemonCtl shared];
    [d stop];
    sleep(1);
    [d startIfNeeded];
}

@end
