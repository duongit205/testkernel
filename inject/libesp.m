// inject/libesp.m — libesp.dylib (v3)
//
// Dylib này KHÔNG cài qua Sileo. Nó nằm trong bundle của app (.tipa) và được
// app inject vào process game lúc spawn (DYLD_INSERT_LIBRARIES). Chạy trong
// process game nên cửa sổ của nó nằm TRÊN game — vẽ ESP đè lên game thật.
//
// Nhiệm vụ:
//   1. mmap vùng shm mà app đã mở sẵn (fd truyền qua env ESP_SHM_FD)
//   2. tạo UIWindow trong suốt vẽ line / box / HP / tên / khoảng cách
//   3. tạo menu nổi trong game (kéo được) để bật/tắt, ghi thẳng vào shm
//
// Không đọc kernel ở đây. Việc đọc kernel do ffkerneld làm (process riêng,
// unsandboxed) rồi ghi kết quả vào cùng vùng shm.

#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

#include "esp_ipc.h"

#pragma mark - shared memory

static esp_shared_t *g_sh = NULL;

static esp_shared_t *FFShm(void)
{
    if (g_sh) return g_sh;

    int fd = -1;
    int opened = 0;
    const char *e = getenv(ESP_ENV_FD);
    if (e && *e) fd = atoi(e);

    if (fd < 0) {
        /* fallback: khi test inject bằng tay, app đã tạo file sẵn */
        fd = open(ESP_SHM_PATH, O_RDWR);
        if (fd < 0) return NULL;
        opened = 1;
    }

    void *p = mmap(NULL, sizeof(esp_shared_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (opened) close(fd);
    if (p == MAP_FAILED) return NULL;

    esp_shared_t *sh = (esp_shared_t *)p;
    if (sh->magic != ESP_MAGIC) return NULL;

    g_sh = sh;
    g_sh->inject_ok = 1;
    return g_sh;
}

#pragma mark - ESP view (chỉ vẽ, không bắt chạm)

@interface FFESPView : UIView
@end

@implementation FFESPView
{
    CADisplayLink *_link;
}

- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];
    if (!self) return nil;
    self.backgroundColor = [UIColor clearColor];
    self.opaque = NO;
    self.userInteractionEnabled = NO;
    self.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;

    _link = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick)];
    if ([_link respondsToSelector:@selector(setPreferredFramesPerSecond:)])
        _link.preferredFramesPerSecond = 30;
    [_link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
    return self;
}

- (void)dealloc { [_link invalidate]; }

- (void)tick
{
    esp_shared_t *sh = FFShm();
    if (!sh) return;

    /* báo kích thước màn hình theo hệ toạ độ của chính view này
       -> daemon chiếu NDC sang đúng điểm ảnh đang hiển thị */
    CGSize s = self.bounds.size;
    if (s.width > 1 && s.height > 1) {
        sh->screen_w = (float)s.width;
        sh->screen_h = (float)s.height;
    }
    sh->tick++;
    sh->inject_ok = 1;

    [self setNeedsDisplay];
}

- (void)drawRect:(CGRect)rect
{
    esp_shared_t *sh = FFShm();
    if (!sh || sh->magic != ESP_MAGIC) return;
    if (!sh->enabled) return;

    CGContextRef ctx = UIGraphicsGetCurrentContext();
    if (!ctx) return;

    uint32_t feat = sh->features;
    uint32_t n = sh->count;
    if (n > ESP_MAX_ENT) n = ESP_MAX_ENT;

    float cx = sh->screen_w * 0.5f;
    float cy = sh->screen_h - 6.0f;

    CGColorRef green = [UIColor colorWithRed:0.24 green:0.95 blue:0.56 alpha:1.0].CGColor;
    CGColorRef white = [UIColor colorWithWhite:1.0 alpha:0.95].CGColor;
    CGColorRef red   = [UIColor colorWithRed:0.95 green:0.30 blue:0.30 alpha:1.0].CGColor;
    CGColorRef dark  = [UIColor colorWithWhite:0.0 alpha:0.45].CGColor;

    UIFont *fBig   = [UIFont boldSystemFontOfSize:11];
    UIFont *fSmall = [UIFont boldSystemFontOfSize:9];

    CGContextSetLineWidth(ctx, 1.0f);

    for (uint32_t i = 0; i < n; i++) {
        esp_ent_t *e = (esp_ent_t *)&sh->ent[i];
        if (!e->visible) continue;

        float x0 = e->box[0], y0 = e->box[1], x1 = e->box[2], y1 = e->box[3];
        if (x1 <= x0 || y1 <= y0) continue;

        if (feat & F_LINE) {
            CGContextSetStrokeColorWithColor(ctx, green);
            CGContextMoveToPoint(ctx, cx, cy);
            CGContextAddLineToPoint(ctx, e->feet[0], e->feet[1]);
            CGContextStrokePath(ctx);
        }

        if (feat & F_BOX) {
            CGContextSetStrokeColorWithColor(ctx, white);
            CGContextSetLineWidth(ctx, 1.2f);
            CGContextStrokeRect(ctx, CGRectMake(x0, y0, x1 - x0, y1 - y0));
            CGContextSetLineWidth(ctx, 1.0f);
        }

        if (feat & F_HP) {
            float hp = e->hp > 0 ? (e->hp > 100 ? 100 : e->hp) / 100.0f : 1.0f;
            CGRect bar = CGRectMake(x0, y0 - 5.0f, x1 - x0, 2.5f);
            CGContextSetFillColorWithColor(ctx, dark);
            CGContextFillRect(ctx, bar);
            CGContextSetFillColorWithColor(ctx, (hp > 0.5f ? green : red));
            CGContextFillRect(ctx, CGRectMake(bar.origin.x, bar.origin.y,
                                              bar.size.width * hp, bar.size.height));
        }

        if ((feat & F_DIST) || (feat & F_NAME)) {
            NSMutableString *s = [NSMutableString string];
            if ((feat & F_NAME) && e->name[0]) [s appendFormat:@"%s", e->name];
            if ((feat & F_DIST) && e->distance > 0) {
                if (s.length) [s appendString:@"  "];
                [s appendFormat:@"%dm", e->distance];
            }
            if (s.length) {
                NSDictionary *at = @{ NSFontAttributeName: (e->distance >= 0 && e->distance < 400 ? fBig : fSmall),
                                      NSForegroundColorAttributeName: [UIColor whiteColor] };
                CGSize ts = [s sizeWithAttributes:at];
                CGFloat tx = (x0 + x1) * 0.5f - ts.width * 0.5f;
                CGFloat ty = y0 - ts.height - 1.0f;
                CGContextSetFillColorWithColor(ctx, dark);
                CGContextFillRect(ctx, CGRectMake(tx - 2, ty - 1, ts.width + 4, ts.height + 2));
                [s drawAtPoint:CGPointMake(tx, ty) withAttributes:at];
            }
        }
    }
}

@end

#pragma mark - view không chặn chạm

/* hitTest trả nil khi chạm ra ngoài control -> touch rơi xuống cửa sổ game bên dưới */
@interface FFPassthroughView : UIView
@end

@implementation FFPassthroughView
- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event
{
    UIView *v = [super hitTest:point withEvent:event];
    return (v == self) ? nil : v;
}
@end

#pragma mark - menu trong game

@interface FFMenuController : UIViewController
@end

@implementation FFMenuController
{
    UIButton  *_ball;
    UIView    *_panel;
    UILabel   *_status;
    NSTimer   *_uiTimer;
    BOOL       _open;
}

- (void)loadView
{
    /* view trong suốt + trả nil khi chạm ra ngoài control -> touch rơi xuống game */
    self.view = [[FFPassthroughView alloc] initWithFrame:[UIScreen mainScreen].bounds];
}

- (void)viewDidLayoutSubviews
{
    [super viewDidLayoutSubviews];
    [self clampBall];
    [self clampPanel];
}

- (BOOL)prefersStatusBarHidden { return YES; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskAll; }
- (BOOL)shouldAutorotate { return YES; }

- (void)viewDidLoad
{
    [super viewDidLoad];
    self.view.backgroundColor = [UIColor clearColor];

    CGFloat base = 46;
    _ball = [UIButton buttonWithType:UIButtonTypeCustom];
    _ball.frame = CGRectMake(10, 120, base, base);
    _ball.backgroundColor = [UIColor colorWithRed:0.06 green:0.09 blue:0.11 alpha:0.88];
    _ball.layer.cornerRadius = base / 2;
    _ball.layer.borderWidth = 1.2;
    _ball.layer.borderColor = [UIColor colorWithRed:0.21 green:0.88 blue:0.48 alpha:1.0].CGColor;
    [_ball setTitle:@"FF" forState:UIControlStateNormal];
    [_ball setTitleColor:[UIColor colorWithRed:0.21 green:0.88 blue:0.48 alpha:1.0]
                forState:UIControlStateNormal];
    _ball.titleLabel.font = [UIFont boldSystemFontOfSize:15];
    [_ball addTarget:self action:@selector(togglePanel) forControlEvents:UIControlEventTouchUpInside];

    UIPanGestureRecognizer *pan = [[UIPanGestureRecognizer alloc] initWithTarget:self
                                                                         action:@selector(dragBall:)];
    [_ball addGestureRecognizer:pan];
    [self.view addSubview:_ball];

    [self buildPanel];

    _uiTimer = [NSTimer scheduledTimerWithTimeInterval:0.4 target:self
                                              selector:@selector(refreshStatus) userInfo:nil repeats:YES];
}

- (UIView *)row:(NSString *)title toggle:(UISwitch *)sw
{
    UIView *r = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 216, 34)];
    [r.heightAnchor constraintEqualToConstant:34].active = YES;

    UILabel *l = [[UILabel alloc] initWithFrame:CGRectMake(10, 7, 150, 20)];
    l.text = title;
    l.textColor = [UIColor colorWithWhite:0.92 alpha:1.0];
    l.font = [UIFont systemFontOfSize:13 weight:UIFontWeightMedium];
    [r addSubview:l];

    sw.frame = CGRectMake(216 - 10 - 51, 4, 51, 31);
    sw.transform = CGAffineTransformMakeScale(0.82, 0.82);
    sw.onTintColor = [UIColor colorWithRed:0.21 green:0.88 blue:0.48 alpha:1.0];
    [r addSubview:sw];
    return r;
}

- (void)buildPanel
{
    CGFloat w = 216, h = 288;
    _panel = [[UIView alloc] initWithFrame:CGRectMake(10, 120 + 54, w, h)];
    _panel.backgroundColor = [UIColor colorWithRed:0.04 green:0.06 blue:0.08 alpha:0.94];
    _panel.layer.cornerRadius = 12;
    _panel.layer.borderWidth = 1.0;
    _panel.layer.borderColor = [UIColor colorWithRed:0.21 green:0.88 blue:0.48 alpha:0.35].CGColor;
    _panel.hidden = YES;

    UIStackView *v = [[UIStackView alloc] initWithFrame:CGRectMake(0, 0, w, h)];
    v.axis = UILayoutConstraintAxisVertical;
    v.spacing = 2;
    v.layoutMargins = UIEdgeInsetsMake(8, 0, 8, 0);
    v.layoutMarginsRelativeArrangement = YES;

    UILabel *title = [[UILabel alloc] initWithFrame:CGRectMake(0, 0, w, 22)];
    title.text = @"  FF KERNEL";
    title.textColor = [UIColor colorWithRed:0.21 green:0.88 blue:0.48 alpha:1.0];
    title.font = [UIFont boldSystemFontOfSize:13];
    [v addArrangedSubview:title];

    _status = [[UILabel alloc] initWithFrame:CGRectMake(0, 0, w, 16)];
    _status.text = @"  ...";
    _status.textColor = [UIColor colorWithWhite:0.55 alpha:1.0];
    _status.font = [UIFont monospacedSystemFontOfSize:10 weight:UIFontWeightRegular];
    [v addArrangedSubview:_status];

    UISwitch *sHud  = [UISwitch new];
    UISwitch *sLine = [UISwitch new];
    UISwitch *sBox  = [UISwitch new];
    UISwitch *sHp   = [UISwitch new];
    UISwitch *sName = [UISwitch new];
    UISwitch *sDist = [UISwitch new];

    sHud.tag = 1; sLine.tag = 2; sBox.tag = 3; sHp.tag = 4; sName.tag = 5; sDist.tag = 6;
    for (UISwitch *s in @[sHud, sLine, sBox, sHp, sName, sDist])
        [s addTarget:self action:@selector(swChanged:) forControlEvents:UIControlEventValueChanged];

    [v addArrangedSubview:[self row:@"Bật ESP"   toggle:sHud]];
    [v addArrangedSubview:[self row:@"Line"      toggle:sLine]];
    [v addArrangedSubview:[self row:@"Box"       toggle:sBox]];
    [v addArrangedSubview:[self row:@"Máu"       toggle:sHp]];
    [v addArrangedSubview:[self row:@"Tên"       toggle:sName]];
    [v addArrangedSubview:[self row:@"Khoảng cách" toggle:sDist]];

    [_panel addSubview:v];
    [self.view addSubview:_panel];

    /* nạp trạng thái hiện tại từ shm */
    esp_shared_t *sh = FFShm();
    if (sh) {
        sHud.on  = sh->enabled != 0;
        if (sh->features == 0) sh->features = (F_LINE | F_BOX | F_DIST);
        sLine.on = (sh->features & F_LINE) != 0;
        sBox.on  = (sh->features & F_BOX)  != 0;
        sHp.on   = (sh->features & F_HP)   != 0;
        sName.on = (sh->features & F_NAME) != 0;
        sDist.on = (sh->features & F_DIST) != 0;
    }
}

- (void)swChanged:(UISwitch *)s
{
    esp_shared_t *sh = FFShm();
    if (!sh) return;

    uint32_t f = sh->features;
    switch (s.tag) {
        case 1: sh->enabled = s.isOn ? 1 : 0; return;
        case 2: f = s.isOn ? (f | F_LINE) : (f & ~F_LINE); break;
        case 3: f = s.isOn ? (f | F_BOX)  : (f & ~F_BOX);  break;
        case 4: f = s.isOn ? (f | F_HP)   : (f & ~F_HP);   break;
        case 5: f = s.isOn ? (f | F_NAME) : (f & ~F_NAME); break;
        case 6: f = s.isOn ? (f | F_DIST) : (f & ~F_DIST); break;
    }
    sh->features = f;
}

- (void)togglePanel
{
    _open = !_open;
    _panel.hidden = !_open;
    [self clampPanel];
}

- (void)clampBall
{
    CGRect b = self.view.bounds;
    if (b.size.width < 1 || b.size.height < 1) return;
    CGFloat r = _ball.bounds.size.width / 2;
    CGPoint c = _ball.center;
    c.x = MAX(r + 2, MIN(b.size.width  - r - 2, c.x));
    c.y = MAX(r + 2, MIN(b.size.height - r - 2, c.y));
    _ball.center = c;
}

- (void)dragBall:(UIPanGestureRecognizer *)g
{
    CGPoint t = [g translationInView:self.view];
    CGPoint c = _ball.center;
    c.x += t.x;
    c.y += t.y;
    [g setTranslation:CGPointZero inView:self.view];

    _ball.center = c;
    [self clampBall];

    CGPoint cc = _ball.center;
    CGFloat r  = _ball.bounds.size.width / 2;
    _panel.frame = CGRectMake(cc.x, cc.y + r + 4, _panel.bounds.size.width, _panel.bounds.size.height);
    [self clampPanel];
}

- (void)clampPanel
{
    CGRect b = self.view.bounds;
    if (b.size.width < 1 || b.size.height < 1) return;
    CGRect f = _panel.frame;
    if (f.origin.x + f.size.width > b.size.width - 4)
        f.origin.x = b.size.width - f.size.width - 4;
    if (f.origin.y + f.size.height > b.size.height - 4)
        f.origin.y = _ball.center.y - f.size.height - _ball.bounds.size.height / 2 - 4;
    if (f.origin.x < 4) f.origin.x = 4;
    if (f.origin.y < 4) f.origin.y = 4;
    _panel.frame = f;
}

- (void)refreshStatus
{
    esp_shared_t *sh = FFShm();
    if (!sh) { _status.text = @"  shm: chưa map"; return; }

    const char *st = sh->status == ST_RUN ? "RUN" : (sh->status == ST_ERR ? "ERR" : "IDLE");
    _status.text = [NSString stringWithFormat:@"  %s • %u ent • %ums", st, sh->count, sh->frame_ms];
}

@end

#pragma mark - setup

static UIWindow *gESPWindow = nil;
static UIWindow *gMenuWindow = nil;

/* iOS 13+: game thường chạy theo UIScene -> phải gắn window vào scene đang active,
   nếu không window tạo kiểu cũ có thể không hiện. */
static UIWindowScene *FFActiveScene(void)
{
    if (@available(iOS 13.0, *)) {
        for (UIScene *sc in [UIApplication sharedApplication].connectedScenes) {
            if (![sc isKindOfClass:[UIWindowScene class]]) continue;
            if (sc.activationState == UISceneActivationStateForegroundActive ||
                sc.activationState == UISceneActivationStateForegroundInactive)
                return (UIWindowScene *)sc;
        }
    }
    return nil;
}

static UIWindow *FFMakeWindow(CGFloat level)
{
    UIWindow *w = nil;
    if (@available(iOS 13.0, *)) {
        UIWindowScene *sc = FFActiveScene();
        if (sc) {
            w = [[UIWindow alloc] initWithWindowScene:sc];
            w.frame = sc.coordinateSpace.bounds;
        }
    }
    if (!w) w = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];

    w.windowLevel  = level;
    w.backgroundColor = [UIColor clearColor];
    w.opaque = NO;
    w.hidden = NO;
    return w;
}

static void FFSetup(void)
{
    if (gESPWindow) return;

    gESPWindow = FFMakeWindow(UIWindowLevelAlert + 100);
    gESPWindow.userInteractionEnabled = NO;

    UIViewController *vc = [UIViewController new];
    vc.view.backgroundColor = [UIColor clearColor];
    gESPWindow.rootViewController = vc;

    FFESPView *v = [[FFESPView alloc] initWithFrame:gESPWindow.bounds];
    [vc.view addSubview:v];

    gMenuWindow = FFMakeWindow(UIWindowLevelAlert + 200);
    gMenuWindow.rootViewController = [FFMenuController new];
}

static void FFTrySetup(int attempt);

static void FFScheduleRetry(int attempt)
{
    if (attempt > 40) return;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.4 * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{
        FFTrySetup(attempt + 1);
    });
}

static void FFTrySetup(int attempt)
{
    if (gESPWindow) return;

    /* shm do app tạo — có thể chưa kịp, chờ vài nhịp */
    if (!FFShm()) { FFScheduleRetry(attempt); return; }

    /* chờ game dựng UIScene xong (tối đa ~8 giây) */
    if (@available(iOS 13.0, *)) {
        if (!FFActiveScene() && attempt < 20) { FFScheduleRetry(attempt); return; }
    }

    @try {
        FFSetup();
    } @catch (NSException *e) {
        NSLog(@"[libesp] setup fail: %@", e);
    }
}

__attribute__((constructor))
static void FFESPInit(void)
{
    /* chỉ chạy khi thật sự được app inject (có fd shm trong env) */
    const char *fd = getenv(ESP_ENV_FD);
    if (!fd || !*fd) return;

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.0 * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{
        FFTrySetup(0);
    });
}
