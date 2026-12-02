// app/HomeViewController.m
#import <UIKit/UIKit.h>
#import "Theme.h"
#import "EnvCheck.h"
#import "DaemonCtl.h"
#import "GameLauncher.h"
#import "CrashLog.h"
#import "FFVersion.h"
#import "Screens.h"
#include <signal.h>
#include <unistd.h>

@implementation HomeViewController
{
    UISwitch    *_hudSwitch;
    UILabel     *_gameStateLabel;
    UILabel     *_envStateLabel;
    UILabel     *_injectLabel;
    UIButton    *_launchBtn;
    UIButton    *_stopBtn;
    UIStackView *_checkStack;
    UILabel     *_noteLabel;
    NSTimer     *_timer;
    UILabel     *_buildLabel;
}

- (void)viewDidLoad
{
    [super viewDidLoad];
    self.view.backgroundColor = COL_BG;
    self.title = @"Home";
    ZBreadcrumb(@"Home: viewDidLoad");
    [self buildUI];
    [self refresh];
    ZBreadcrumb(@"Home: viewDidLoad xong");
    _timer = [NSTimer scheduledTimerWithTimeInterval:1.5 target:self
                                            selector:@selector(refresh) userInfo:nil repeats:YES];
}

#pragma mark - UI helpers

- (UILabel *)label:(NSString *)text size:(CGFloat)s color:(UIColor *)c bold:(BOOL)b
{
    UILabel *l = [[UILabel alloc] init];
    l.text = text;
    l.textColor = c;
    l.numberOfLines = 0;
    l.font = b ? [UIFont systemFontOfSize:s weight:UIFontWeightBold]
               : [UIFont systemFontOfSize:s weight:UIFontWeightRegular];
    return l;
}

- (UIView *)sectionHeader:(NSString *)title
{
    UIStackView *row = [[UIStackView alloc] init];
    row.axis = UILayoutConstraintAxisHorizontal;
    row.alignment = UIStackViewAlignmentCenter;
    row.spacing = 8;

    UIView *bar = [[UIView alloc] init];
    bar.backgroundColor = COL_GREEN;
    bar.layer.cornerRadius = 2;
    [bar.widthAnchor constraintEqualToConstant:4].active = YES;
    [bar.heightAnchor constraintEqualToConstant:13].active = YES;

    [row addArrangedSubview:bar];
    [row addArrangedSubview:[self label:title size:12 color:COL_SUB bold:YES]];
    return row;
}

- (UIView *)statBox:(NSString *)caption value:(UILabel * __strong *)outValue initial:(NSString *)init color:(UIColor *)c
{
    UIView *box = [UIView new];
    box.backgroundColor = COL_CARD2;
    [box ffRound:12 border:nil];

    UIStackView *v = [[UIStackView alloc] init];
    v.axis = UILayoutConstraintAxisVertical;
    v.alignment = UIStackViewAlignmentCenter;
    v.spacing = 4;
    v.translatesAutoresizingMaskIntoConstraints = NO;

    UILabel *cap = [self label:caption size:10 color:COL_SUB bold:YES];
    cap.textAlignment = NSTextAlignmentCenter;
    UILabel *val = [self label:init size:13 color:c bold:YES];
    val.textAlignment = NSTextAlignmentCenter;

    [v addArrangedSubview:cap];
    [v addArrangedSubview:val];
    [box addSubview:v];
    [NSLayoutConstraint activateConstraints:@[
        [v.topAnchor constraintEqualToAnchor:box.topAnchor constant:10],
        [v.bottomAnchor constraintEqualToAnchor:box.bottomAnchor constant:-10],
        [v.leadingAnchor constraintEqualToAnchor:box.leadingAnchor constant:6],
        [v.trailingAnchor constraintEqualToAnchor:box.trailingAnchor constant:-6],
    ]];
    if (outValue) *outValue = val;
    return box;
}

- (UIView *)separator
{
    UIView *s = [UIView new];
    s.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.07];
    [s.heightAnchor constraintEqualToConstant:1].active = YES;
    return s;
}

#pragma mark - Build

- (void)buildUI
{
    UIScrollView *scroll = [[UIScrollView alloc] init];
    scroll.translatesAutoresizingMaskIntoConstraints = NO;
    scroll.alwaysBounceVertical = YES;
    [self.view addSubview:scroll];

    UIStackView *root = [[UIStackView alloc] init];
    root.axis = UILayoutConstraintAxisVertical;
    root.spacing = 16;
    root.translatesAutoresizingMaskIntoConstraints = NO;
    [scroll addSubview:root];

    [NSLayoutConstraint activateConstraints:@[
        [scroll.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor],
        [scroll.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor],
        [scroll.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor],
        [scroll.bottomAnchor constraintEqualToAnchor:self.view.bottomAnchor],

        [root.topAnchor constraintEqualToAnchor:scroll.topAnchor constant:12],
        [root.leadingAnchor constraintEqualToAnchor:scroll.leadingAnchor constant:16],
        [root.trailingAnchor constraintEqualToAnchor:scroll.trailingAnchor constant:-16],
        [root.bottomAnchor constraintEqualToAnchor:scroll.bottomAnchor constant:-24],
        [root.widthAnchor constraintEqualToAnchor:scroll.widthAnchor constant:-32],
    ]];

    [root addArrangedSubview:[self label:@"Home" size:34 color:COL_TEXT bold:YES]];

    /* ---- card game ---- */
    UIView *card = [UIView ffCard];
    UIStackView *cv = [[UIStackView alloc] init];
    cv.axis = UILayoutConstraintAxisVertical;
    cv.spacing = 12;
    cv.translatesAutoresizingMaskIntoConstraints = NO;
    [card addSubview:cv];

    UIStackView *topRow = [[UIStackView alloc] init];
    topRow.axis = UILayoutConstraintAxisHorizontal;
    topRow.distribution = UIStackViewDistributionEqualSpacing;
    topRow.alignment = UIStackViewAlignmentCenter;

    UIView *badge = [UIView new];
    badge.backgroundColor = COL_CARD2;
    [badge ffRound:10 border:COL_GREEN_DIM];
    UILabel *badgeL = [self label:@"● FF KERNEL" size:11 color:COL_GREEN bold:YES];
    badgeL.translatesAutoresizingMaskIntoConstraints = NO;
    [badge addSubview:badgeL];
    [NSLayoutConstraint activateConstraints:@[
        [badgeL.topAnchor constraintEqualToAnchor:badge.topAnchor constant:5],
        [badgeL.bottomAnchor constraintEqualToAnchor:badge.bottomAnchor constant:-5],
        [badgeL.leadingAnchor constraintEqualToAnchor:badge.leadingAnchor constant:10],
        [badgeL.trailingAnchor constraintEqualToAnchor:badge.trailingAnchor constant:-10],
    ]];

    UIView *devBadge = [UIView new];
    [devBadge ffRound:10 border:COL_GREEN_DIM];
    UILabel *devL = [self label:@"iOS 16+ • ARM64E" size:11 color:COL_GREEN bold:NO];
    devL.translatesAutoresizingMaskIntoConstraints = NO;
    [devBadge addSubview:devL];
    [NSLayoutConstraint activateConstraints:@[
        [devL.topAnchor constraintEqualToAnchor:devBadge.topAnchor constant:5],
        [devL.bottomAnchor constraintEqualToAnchor:devBadge.bottomAnchor constant:-5],
        [devL.leadingAnchor constraintEqualToAnchor:devBadge.leadingAnchor constant:10],
        [devL.trailingAnchor constraintEqualToAnchor:devBadge.trailingAnchor constant:-10],
    ]];

    [topRow addArrangedSubview:badge];
    [topRow addArrangedSubview:devBadge];
    [cv addArrangedSubview:topRow];

    UILabel *gameName = [self label:@"Free Fire" size:24 color:COL_TEXT bold:YES];
    UILabel *gameSub  = [self label:@"● Sẵn sàng bật HUD ngay" size:13 color:COL_GREEN bold:NO];
    [cv addArrangedSubview:gameName];
    [cv addArrangedSubview:gameSub];

    UIStackView *stats = [[UIStackView alloc] init];
    stats.axis = UILayoutConstraintAxisHorizontal;
    stats.distribution = UIStackViewDistributionFillEqually;
    stats.spacing = 8;
    [stats addArrangedSubview:[self statBox:@"GAME" value:&_gameStateLabel initial:@"CHƯA CHẠY" color:COL_SUB]];
    [stats addArrangedSubview:[self statBox:@"MÔI TRƯỜNG" value:&_envStateLabel initial:@"—" color:COL_GREEN]];
    [stats addArrangedSubview:[self statBox:@"ESP" value:&_injectLabel initial:@"—" color:COL_SUB]];
    [cv addArrangedSubview:stats];

    /* --- nút LAUNCH: spawn game kèm dylib --- */
    _launchBtn = [UIButton buttonWithType:UIButtonTypeSystem];
    [_launchBtn setTitle:@"▶  LAUNCH GAME" forState:UIControlStateNormal];
    [_launchBtn setTitleColor:[UIColor blackColor] forState:UIControlStateNormal];
    _launchBtn.titleLabel.font = [UIFont systemFontOfSize:16 weight:UIFontWeightBold];
    _launchBtn.backgroundColor = COL_GREEN;
    [_launchBtn ffRound:12 border:nil];
    [_launchBtn.heightAnchor constraintEqualToConstant:48].active = YES;
    [_launchBtn addTarget:self action:@selector(launchPressed) forControlEvents:UIControlEventTouchUpInside];

    _stopBtn = [UIButton buttonWithType:UIButtonTypeSystem];
    [_stopBtn setTitle:@"■  Tắt game" forState:UIControlStateNormal];
    [_stopBtn setTitleColor:COL_RED forState:UIControlStateNormal];
    _stopBtn.titleLabel.font = [UIFont systemFontOfSize:14 weight:UIFontWeightSemibold];
    [_stopBtn ffRound:10 border:nil];
    [_stopBtn.heightAnchor constraintEqualToConstant:34].active = YES;
    [_stopBtn addTarget:self action:@selector(stopPressed) forControlEvents:UIControlEventTouchUpInside];

    [cv addArrangedSubview:_launchBtn];
    [cv addArrangedSubview:_stopBtn];

    [NSLayoutConstraint activateConstraints:@[
        [cv.topAnchor constraintEqualToAnchor:card.topAnchor constant:14],
        [cv.bottomAnchor constraintEqualToAnchor:card.bottomAnchor constant:-14],
        [cv.leadingAnchor constraintEqualToAnchor:card.leadingAnchor constant:14],
        [cv.trailingAnchor constraintEqualToAnchor:card.trailingAnchor constant:-14],
    ]];
    [root addArrangedSubview:card];

    /* ---- điều khiển ---- */
    [root addArrangedSubview:[self sectionHeader:@"ĐIỀU KHIỂN"]];

    UIView *ctrl = [UIView ffCard];
    UIStackView *ctrlV = [[UIStackView alloc] init];
    ctrlV.axis = UILayoutConstraintAxisVertical;
    ctrlV.spacing = 12;
    ctrlV.translatesAutoresizingMaskIntoConstraints = NO;
    [ctrl addSubview:ctrlV];

    UIStackView *hudRow = [[UIStackView alloc] init];
    hudRow.axis = UILayoutConstraintAxisHorizontal;
    hudRow.alignment = UIStackViewAlignmentCenter;

    UIStackView *hudText = [[UIStackView alloc] init];
    hudText.axis = UILayoutConstraintAxisVertical;
    hudText.spacing = 2;
    [hudText addArrangedSubview:[self label:@"Enable HUD" size:16 color:COL_TEXT bold:YES]];
    [hudText addArrangedSubview:[self label:@"ESP line + box địch" size:12 color:COL_SUB bold:NO]];

    _hudSwitch = [[UISwitch alloc] init];
    _hudSwitch.onTintColor = COL_GREEN;
    [_hudSwitch addTarget:self action:@selector(hudChanged) forControlEvents:UIControlEventValueChanged];

    [hudRow addArrangedSubview:hudText];
    [hudRow addArrangedSubview:[UIView new]];
    [hudRow addArrangedSubview:_hudSwitch];
    [ctrlV addArrangedSubview:hudRow];
    [ctrlV addArrangedSubview:[self separator]];

    UIButton *tg = [UIButton buttonWithType:UIButtonTypeSystem];
    [tg setTitle:@"✈  Join Telegram Channel" forState:UIControlStateNormal];
    tg.titleLabel.font = [UIFont systemFontOfSize:15 weight:UIFontWeightSemibold];
    [tg setTitleColor:COL_GREEN forState:UIControlStateNormal];
    [tg addTarget:self action:@selector(openTG) forControlEvents:UIControlEventTouchUpInside];
    tg.contentHorizontalAlignment = UIControlContentHorizontalAlignmentLeft;
    [ctrlV addArrangedSubview:tg];

    [NSLayoutConstraint activateConstraints:@[
        [ctrlV.topAnchor constraintEqualToAnchor:ctrl.topAnchor constant:14],
        [ctrlV.bottomAnchor constraintEqualToAnchor:ctrl.bottomAnchor constant:-14],
        [ctrlV.leadingAnchor constraintEqualToAnchor:ctrl.leadingAnchor constant:14],
        [ctrlV.trailingAnchor constraintEqualToAnchor:ctrl.trailingAnchor constant:-14],
    ]];
    [root addArrangedSubview:ctrl];

    /* ---- chẩn đoán ---- */
    [root addArrangedSubview:[self sectionHeader:@"CHẨN ĐOÁN MÔI TRƯỜNG"]];

    UIView *diag = [UIView ffCard];
    UIStackView *dv = [[UIStackView alloc] init];
    dv.axis = UILayoutConstraintAxisVertical;
    dv.spacing = 10;
    dv.translatesAutoresizingMaskIntoConstraints = NO;
    [diag addSubview:dv];

    UIStackView *diagTop = [[UIStackView alloc] init];
    diagTop.axis = UILayoutConstraintAxisHorizontal;
    diagTop.alignment = UIStackViewAlignmentCenter;
    [diagTop addArrangedSubview:[self label:@"Dopamine (RootHide)" size:15 color:COL_TEXT bold:YES]];
    [diagTop addArrangedSubview:[UIView new]];
    UIButton *checkBtn = [UIButton buttonWithType:UIButtonTypeSystem];
    [checkBtn setTitle:@"⟳ Check" forState:UIControlStateNormal];
    [checkBtn setTitleColor:COL_GREEN forState:UIControlStateNormal];
    checkBtn.layer.cornerRadius = 14;
    checkBtn.layer.borderWidth = 1.0;
    checkBtn.layer.borderColor = COL_GREEN_DIM.CGColor;
    checkBtn.contentEdgeInsets = UIEdgeInsetsMake(4, 12, 4, 12);
    [checkBtn addTarget:self action:@selector(checkPressed) forControlEvents:UIControlEventTouchUpInside];
    [diagTop addArrangedSubview:checkBtn];
    [dv addArrangedSubview:diagTop];

    _checkStack = [[UIStackView alloc] init];
    _checkStack.axis = UILayoutConstraintAxisVertical;
    _checkStack.spacing = 8;
    [dv addArrangedSubview:_checkStack];

    _noteLabel = [self label:@"" size:12 color:COL_GREEN bold:NO];
    [dv addArrangedSubview:_noteLabel];

    _buildLabel = [self label:[NSString stringWithFormat:@"build %@ · %@", @FF_BUILD_STR, ZBuildStamp()]
                        size:10 color:COL_SUB bold:NO];
    [dv addArrangedSubview:_buildLabel];

    [NSLayoutConstraint activateConstraints:@[
        [dv.topAnchor constraintEqualToAnchor:diag.topAnchor constant:14],
        [dv.bottomAnchor constraintEqualToAnchor:diag.bottomAnchor constant:-14],
        [dv.leadingAnchor constraintEqualToAnchor:diag.leadingAnchor constant:14],
        [dv.trailingAnchor constraintEqualToAnchor:diag.trailingAnchor constant:-14],
    ]];
    [root addArrangedSubview:diag];
}

#pragma mark - Actions

- (void)hudChanged
{
    DaemonCtl *d = [DaemonCtl shared];
    uint32_t f = [d shm] ? [d shm]->features : (F_LINE | F_BOX | F_DIST);
    if (f == 0) f = (F_LINE | F_BOX | F_DIST);
    [d pushHUD:_hudSwitch.isOn features:f];
}

- (void)alert:(NSString *)msg
{
    UIAlertController *a = [UIAlertController alertControllerWithTitle:@"FF Kernel"
                                                             message:msg
                                                      preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]];
    [self presentViewController:a animated:YES completion:nil];
}

- (void)launchPressed
{
    DaemonCtl *d = [DaemonCtl shared];
    [d ensureShm];

    if (![d shm]) { [self alert:@"Chưa tạo được vùng nhớ chia sẻ."]; return; }

    [d pushEnvOK:[EnvCheck allOK]];
    [self hudChanged];

    NSString *dylib = [[NSBundle mainBundle] pathForResource:@"libesp" ofType:@"dylib"];
    if (!dylib.length) { [self alert:@"Không thấy libesp.dylib trong app bundle."]; return; }

    NSString *err = nil;
    pid_t pid = [[GameLauncher shared] launchWithShmFD:[d shmFD] dylib:dylib error:&err];
    if (pid <= 0) { [self alert:err.length ? err : @"Không spawn được game."]; return; }

    [d restartWithGamePid:pid];
    [d pushEnvOK:[EnvCheck allOK]];
    [self hudChanged];

    /* nhường màn hình cho game (app xuống nền, daemon + game vẫn chạy) */
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.2 * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{
        SEL s = NSSelectorFromString(@"suspend");
        UIApplication *app = [UIApplication sharedApplication];
        if ([app respondsToSelector:s]) {
            IMP imp = [app methodForSelector:s];
            if (imp) ((void (*)(id, SEL))imp)(app, s);
        }
    });

    [self refresh];
}

- (void)stopPressed
{
    [[GameLauncher shared] killGame];
    DaemonCtl *d = [DaemonCtl shared];
    [d stop];
    _hudSwitch.on = NO;
    [self refresh];
}

- (void)openTG
{
    [[UIApplication sharedApplication] openURL:[NSURL URLWithString:@"https://t.me/hackgameioschannel"]
                                       options:@{} completionHandler:nil];
}

- (void)checkPressed
{
    DaemonCtl *d = [DaemonCtl shared];
    [d stop];
    ZBreadcrumb(@"Home: nguoi dung bam Check -> bat daemon");
    /* chạy ở queue nền: nếu daemon/kernel chậm hay lỗi, UI không bị treo */
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        [d startIfNeeded];
        dispatch_async(dispatch_get_main_queue(), ^{
            [self refresh];
        });
    });
}

- (void)refresh
{
    DaemonCtl *d = [DaemonCtl shared];
    [d pushScreenSize:self.view.window.bounds.size];

    NSArray<EnvRow *> *rows = [EnvCheck rows];
    for (UIView *v in _checkStack.arrangedSubviews) [v removeFromSuperview];

    BOOL all = YES;
    for (EnvRow *r in rows) {
        if (!r.ok) all = NO;
        UIStackView *row = [[UIStackView alloc] init];
        row.axis = UILayoutConstraintAxisHorizontal;
        row.spacing = 8;
        [row addArrangedSubview:[self label:(r.ok ? @"✓" : @"✗") size:15
                                       color:(r.ok ? COL_GREEN : COL_RED) bold:YES]];
        UILabel *n = [self label:r.name size:13 color:COL_SUB bold:NO];
        [n.widthAnchor constraintEqualToConstant:110].active = YES;
        [row addArrangedSubview:n];
        [row addArrangedSubview:[self label:r.value size:13 color:COL_TEXT bold:YES]];
        [_checkStack addArrangedSubview:row];
    }

    [d pushEnvOK:all];
    _noteLabel.text = all ? @"Tất cả kiểm tra đều đạt (iOS, môi trường, Kernel Bridge và Self-Test R/W)."
                          : ([d detail].length ? [d detail]
                             : @"Chưa đạt — mở Settings để nạp offsets.conf rồi Check lại.");
    _noteLabel.textColor = all ? COL_GREEN : COL_RED;

    _envStateLabel.text = [[EnvCheck jbType] hasPrefix:@"Không"] ? @"KHÔNG JB" : @"ROOTHIDE";

    BOOL gameOn = d.shm && d.shm->game_pid && kill((pid_t)d.shm->game_pid, 0) == 0;
    _gameStateLabel.text = gameOn ? @"ĐANG CHẠY" : @"CHƯA CHẠY";
    _gameStateLabel.textColor = gameOn ? COL_GREEN : COL_SUB;

    BOOL inj = gameOn && d.shm->inject_ok;
    _injectLabel.text = inj ? @"ĐÃ INJECT" : (gameOn ? @"CHỜ..." : @"—");
    _injectLabel.textColor = inj ? COL_GREEN : COL_SUB;

    _hudSwitch.enabled = all;
    if (!all && _hudSwitch.isOn) { _hudSwitch.on = NO; [self hudChanged]; }
}

@end
