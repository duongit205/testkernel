// app/BuildViewController.m — xem trạng thái runtime + log daemon
#import <UIKit/UIKit.h>
#import "Theme.h"
#import "DaemonCtl.h"
#import "Screens.h"

@implementation BuildViewController
{
    UITextView *_log;
    UILabel    *_stat;
    NSTimer    *_timer;
}

- (void)viewDidLoad
{
    [super viewDidLoad];
    self.title = @"Build";
    self.view.backgroundColor = COL_BG;

    _stat = [[UILabel alloc] init];
    _stat.textColor = COL_GREEN;
    _stat.font = [UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular];
    _stat.numberOfLines = 0;
    _stat.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:_stat];

    _log = [[UITextView alloc] init];
    _log.backgroundColor = COL_CARD;
    _log.textColor = COL_TEXT;
    _log.font = [UIFont monospacedSystemFontOfSize:11 weight:UIFontWeightRegular];
    _log.editable = NO;
    _log.layer.cornerRadius = 12;
    _log.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:_log];

    [NSLayoutConstraint activateConstraints:@[
        [_stat.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor constant:12],
        [_stat.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor constant:16],
        [_stat.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-16],
        [_log.topAnchor constraintEqualToAnchor:_stat.bottomAnchor constant:12],
        [_log.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor constant:16],
        [_log.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-16],
        [_log.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor constant:-12],
    ]];

    [self refresh];
    _timer = [NSTimer scheduledTimerWithTimeInterval:1.0 target:self selector:@selector(refresh) userInfo:nil repeats:YES];
}

- (void)refresh
{
    DaemonCtl *d = [DaemonCtl shared];
    esp_shared_t *sh = [d shm];
    if (sh) {
        _stat.text = [NSString stringWithFormat:
                      @"pid(game)  : %u\ninject     : %u\nentities   : %u\nframe      : %u ms\nstatus     : %u\nbridge     : %@",
                      sh->game_pid, sh->inject_ok, sh->count, sh->frame_ms, sh->status, [d bridgeStatus]];
    } else {
        _stat.text = @"daemon chưa map shared memory";
    }

    NSString *log = [NSString stringWithContentsOfFile:@"/tmp/ffkerneld.log"
                                              encoding:NSUTF8StringEncoding error:NULL];
    if (log.length > 4000) log = [log substringFromIndex:log.length - 4000];
    _log.text = log.length ? log : @"(chưa có log)";
}

@end
