// app/Theme.h — bảng màu / helper UI dùng chung
#import <UIKit/UIKit.h>

#define COL_BG        [UIColor colorWithRed:0.027 green:0.043 blue:0.059 alpha:1.0]  // #070B0F
#define COL_CARD      [UIColor colorWithRed:0.047 green:0.071 blue:0.094 alpha:1.0]  // #0C1218
#define COL_CARD2     [UIColor colorWithRed:0.071 green:0.102 blue:0.133 alpha:1.0]  // #121A22
#define COL_GREEN     [UIColor colorWithRed:0.208 green:0.878 blue:0.478 alpha:1.0]  // #35E07A
#define COL_GREEN_DIM [UIColor colorWithRed:0.129 green:0.478 blue:0.290 alpha:1.0]
#define COL_TEXT      [UIColor colorWithRed:0.910 green:0.937 blue:0.961 alpha:1.0]
#define COL_SUB       [UIColor colorWithRed:0.529 green:0.588 blue:0.639 alpha:1.0]
#define COL_RED       [UIColor colorWithRed:0.941 green:0.353 blue:0.353 alpha:1.0]

@interface UIView (FFK)
+ (instancetype)ffCard;
- (void)ffRound:(CGFloat)r border:(UIColor *)c;
@end
