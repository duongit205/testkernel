// overlay/Tweak.xm — dylib inject vào SpringBoard, CHỈ vẽ (không đụng game)
// Cài qua Dopamine rootless (/var/jb/Library/MobileSubstrate/DynamicLibraries)
#import <UIKit/UIKit.h>
#import <objc/runtime.h>
#import <sys/mman.h>
#import <sys/stat.h>
#import <fcntl.h>
#import <unistd.h>
#include "esp_ipc.h"

#define SHM_PATH ESP_SHM_PATH

@interface FFOverlayView : UIView
@end

@implementation FFOverlayView
{
    esp_shared_t *_sh;
    CADisplayLink *_link;
    NSMutableArray<UILabel *> *_labels;
}

- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];
    if (self) {
        self.backgroundColor = [UIColor clearColor];
        self.userInteractionEnabled = NO;
        self.opaque = NO;
        _sh = NULL;
        _labels = [NSMutableArray array];

        _link = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick)];
        [_link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
    }
    return self;
}

- (BOOL)attach
{
    int fd = open(SHM_PATH, O_RDWR);
    if (fd < 0) return NO;
    void *p = mmap(NULL, sizeof(esp_shared_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) return NO;
    _sh = (esp_shared_t *)p;
    if (_sh->magic != ESP_MAGIC) return NO;
    return YES;
}

- (void)tick
{
    if (!_sh) { if (![self attach]) return; }
    [self setNeedsDisplay];
}

- (UILabel *)labelAt:(NSUInteger)i
{
    while (_labels.count <= i) {
        UILabel *l = [[UILabel alloc] init];
        l.font = [UIFont boldSystemFontOfSize:10];
        l.textColor = [UIColor whiteColor];
        l.backgroundColor = [UIColor colorWithWhite:0 alpha:0.35];
        [self addSubview:l];
        [_labels addObject:l];
    }
    return _labels[i];
}

- (void)drawRect:(CGRect)rect
{
    if (!_sh || _sh->magic != ESP_MAGIC) return;
    if (!_sh->enabled || !_sh->env_ok) { [self hideLabelsFrom:0]; return; }

    CGContextRef ctx = UIGraphicsGetCurrentContext();
    if (!ctx) return;

    uint32_t feat = _sh->features;
    uint32_t n = _sh->count;
    if (n > ESP_MAX_ENT) n = ESP_MAX_ENT;

    float cx = _sh->screen_w * 0.5f;
    float cy = _sh->screen_h - 6.0f;

    CGContextSetLineWidth(ctx, 1.0f);
    CGColorRef green = [UIColor colorWithRed:0.24 green:0.95 blue:0.56 alpha:1.0].CGColor;
    CGColorRef white = [UIColor colorWithWhite:1.0 alpha:0.95].CGColor;
    CGColorRef red   = [UIColor colorWithRed:0.95 green:0.30 blue:0.30 alpha:1.0].CGColor;

    NSUInteger used = 0;
    for (uint32_t i = 0; i < n; i++) {
        esp_ent_t *e = (esp_ent_t *)&_sh->ent[i];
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
            CGContextStrokeRect(ctx, CGRectMake(x0, y0, x1 - x0, y1 - y0));
        }

        if (feat & F_HP) {
            float hp = e->hp > 0 ? (e->hp > 100 ? 100 : e->hp) / 100.0f : 1.0f;
            CGRect bar = CGRectMake(x0, y0 - 4.0f, x1 - x0, 2.0f);
            CGContextSetFillColorWithColor(ctx, [UIColor colorWithWhite:0 alpha:0.45].CGColor);
            CGContextFillRect(ctx, bar);
            CGContextSetFillColorWithColor(ctx, (hp > 0.5f ? green : red));
            CGContextFillRect(ctx, CGRectMake(bar.origin.x, bar.origin.y, bar.size.width * hp, bar.size.height));
        }

        if ((feat & F_DIST) || (feat & F_NAME)) {
            NSMutableString *s = [NSMutableString string];
            if (feat & F_NAME && e->name[0]) [s appendFormat:@"%s", e->name];
            if (feat & F_DIST) {
                if (s.length) [s appendString:@"  "];
                [s appendFormat:@"%dm", e->distance];
            }
            UILabel *l = [self labelAt:used++];
            l.hidden = NO;
            l.text = s;
            l.font = [UIFont boldSystemFontOfSize:(e->distance < 400 ? 10 : 8)];
            [l sizeToFit];
            l.center = CGPointMake((x0 + x1) * 0.5f, y0 - 10.0f);
        }
    }
    [self hideLabelsFrom:used];
}

- (void)hideLabelsFrom:(NSUInteger)idx
{
    for (NSUInteger i = idx; i < _labels.count; i++) _labels[i].hidden = YES;
}

@end

static UIWindow *gWindow = nil;

static void FFSetupOverlay(void)
{
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(2.0 * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{
        if (gWindow) return;
        gWindow = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
        gWindow.windowLevel = UIWindowLevelAlert + 100;
        gWindow.backgroundColor = [UIColor clearColor];
        gWindow.hidden = NO;
        gWindow.userInteractionEnabled = NO;
        FFOverlayView *v = [[FFOverlayView alloc] initWithFrame:gWindow.bounds];
        v.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
        gWindow.rootViewController = [UIViewController new];
        gWindow.rootViewController.view.backgroundColor = [UIColor clearColor];
        [gWindow.rootViewController.view addSubview:v];
    });
}

%ctor {
    FFSetupOverlay();
}
