// app/Theme.m
#import "Theme.h"

@implementation UIView (FFK)

+ (instancetype)ffCard
{
    UIView *v = [[self alloc] initWithFrame:CGRectZero];
    v.backgroundColor = COL_CARD;
    v.layer.cornerRadius = 16;
    v.layer.borderWidth = 1.0;
    v.layer.borderColor = [COL_GREEN colorWithAlphaComponent:0.18].CGColor;
    return v;
}

- (void)ffRound:(CGFloat)r border:(UIColor *)c
{
    self.layer.cornerRadius = r;
    self.layer.borderWidth = c ? 1.0 : 0.0;
    self.layer.borderColor = c.CGColor;
    self.clipsToBounds = YES;
}

@end
