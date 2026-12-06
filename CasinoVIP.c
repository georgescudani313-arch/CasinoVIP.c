#import <UIKit/UIKit.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Vision/Vision.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// ============================================================
//  DANUTXX CASINO VIP v3
//  HOLD'EM + OMAHA (4 CARTI) + BJ AUTO-SCAN OCR + MIZE PROFIT
// ============================================================

typedef struct { int c[5]; } Board5;
typedef struct { int c[4]; } Hole4;

static inline uint32_t rng_next(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static inline int find_straight_high(uint16_t mask) {
    for (int h = 12; h >= 4; h--) {
        uint16_t pattern = (uint16_t)(0x1F << (h - 4));
        if ((mask & pattern) == pattern) return h;
    }
    if ((mask & 0x100F) == 0x100F) return 3; // A-2-3-4-5
    return -1;
}

// --- Evaluator 2..7 carti (Texas Hold'em) ---
static uint32_t eval_holdem_hand(const int *cards, int n) {
    uint8_t rc[13] = {0};
    uint8_t sc[4]  = {0};
    uint16_t sm[4] = {0};
    uint16_t rm    = 0;

    for (int i = 0; i < n; i++) {
        int r = cards[i] % 13;
        int s = cards[i] / 13;
        rc[r]++;
        sc[s]++;
        sm[s] |= (uint16_t)(1u << r);
        rm    |= (uint16_t)(1u << r);
    }

    int flushSuit = -1;
    for (int s = 0; s < 4; s++) {
        if (sc[s] >= 5) { flushSuit = s; break; }
    }

    if (flushSuit >= 0) {
        int sf = find_straight_high(sm[flushSuit]);
        if (sf >= 0) return (8u << 20) | ((uint32_t)sf << 16);
    }

    int quad = -1, trip1 = -1, trip2 = -1, pair1 = -1, pair2 = -1;
    for (int r = 12; r >= 0; r--) {
        if (rc[r] == 4) {
            if (quad < 0) quad = r;
        } else if (rc[r] == 3) {
            if (trip1 < 0) trip1 = r;
            else if (trip2 < 0) trip2 = r;
        } else if (rc[r] == 2) {
            if (pair1 < 0) pair1 = r;
            else if (pair2 < 0) pair2 = r;
        }
    }

    if (quad >= 0) {
        int k = 0;
        for (int r = 12; r >= 0; r--) { if (rc[r] > 0 && r != quad) { k = r; break; } }
        return (7u << 20) | ((uint32_t)quad << 16) | ((uint32_t)k << 12);
    }
    if (trip1 >= 0 && (trip2 >= 0 || pair1 >= 0)) {
        int p = (trip2 > pair1) ? trip2 : pair1;
        return (6u << 20) | ((uint32_t)trip1 << 16) | ((uint32_t)p << 12);
    }
    if (flushSuit >= 0) {
        uint16_t fm = sm[flushSuit];
        uint32_t score = (5u << 20);
        int shift = 16;
        for (int r = 12; r >= 0 && shift >= 0; r--) {
            if (fm & (1u << r)) { score |= ((uint32_t)r << shift); shift -= 4; }
        }
        return score;
    }
    int st = find_straight_high(rm);
    if (st >= 0) return (4u << 20) | ((uint32_t)st << 16);

    if (trip1 >= 0) {
        uint32_t score = (3u << 20) | ((uint32_t)trip1 << 16);
        int shift = 12;
        for (int r = 12; r >= 0 && shift >= 8; r--) {
            if (rc[r] > 0 && r != trip1) { score |= ((uint32_t)r << shift); shift -= 4; }
        }
        return score;
    }
    if (pair1 >= 0 && pair2 >= 0) {
        int k = 0;
        for (int r = 12; r >= 0; r--) { if (rc[r] > 0 && r != pair1 && r != pair2) { k = r; break; } }
        return (2u << 20) | ((uint32_t)pair1 << 16) | ((uint32_t)pair2 << 12) | ((uint32_t)k << 8);
    }
    if (pair1 >= 0) {
        uint32_t score = (1u << 20) | ((uint32_t)pair1 << 16);
        int shift = 12;
        for (int r = 12; r >= 0 && shift >= 4; r--) {
            if (rc[r] > 0 && r != pair1) { score |= ((uint32_t)r << shift); shift -= 4; }
        }
        return score;
    }

    uint32_t score = 0;
    int shift = 16;
    for (int r = 12; r >= 0 && shift >= 0; r--) {
        if (rc[r] > 0) { score |= ((uint32_t)r << shift); shift -= 4; }
    }
    return score;
}

// --- Evaluator ultra-rapid exact de 5 carti (pentru Omaha 2+3) ---
static inline uint32_t eval_5_cards(int c0, int c1, int c2, int c3, int c4) {
    int r0 = c0 % 13, r1 = c1 % 13, r2 = c2 % 13, r3 = c3 % 13, r4 = c4 % 13;
    uint16_t rm = (uint16_t)((1u << r0) | (1u << r1) | (1u << r2) | (1u << r3) | (1u << r4));

    if (__builtin_popcount((unsigned int)rm) == 5) {
        int s0 = c0 / 13;
        int isFlush = (s0 == c1 / 13 && s0 == c2 / 13 && s0 == c3 / 13 && s0 == c4 / 13);
        int st = find_straight_high(rm);
        if (st >= 0) {
            return isFlush ? ((8u << 20) | ((uint32_t)st << 16))
                           : ((4u << 20) | ((uint32_t)st << 16));
        }
        return isFlush ? ((5u << 20) | (uint32_t)rm) : (uint32_t)rm;
    }

    uint8_t rc[13] = {0};
    rc[r0]++; rc[r1]++; rc[r2]++; rc[r3]++; rc[r4]++;

    int quad = -1, trip = -1, p1 = -1, p2 = -1;
    for (int r = 12; r >= 0; r--) {
        uint8_t cnt = rc[r];
        if (cnt == 4) quad = r;
        else if (cnt == 3) trip = r;
        else if (cnt == 2) { if (p1 < 0) p1 = r; else p2 = r; }
    }

    if (quad >= 0) {
        int k = 0;
        for (int r = 12; r >= 0; r--) { if (rc[r] == 1) { k = r; break; } }
        return (7u << 20) | ((uint32_t)quad << 16) | ((uint32_t)k << 12);
    }
    if (trip >= 0 && p1 >= 0) {
        return (6u << 20) | ((uint32_t)trip << 16) | ((uint32_t)p1 << 12);
    }
    if (trip >= 0) {
        uint32_t sc = (3u << 20) | ((uint32_t)trip << 16);
        int sh = 12;
        for (int r = 12; r >= 0 && sh >= 8; r--) {
            if (rc[r] == 1) { sc |= ((uint32_t)r << sh); sh -= 4; }
        }
        return sc;
    }
    if (p1 >= 0 && p2 >= 0) {
        int k = 0;
        for (int r = 12; r >= 0; r--) { if (rc[r] == 1) { k = r; break; } }
        return (2u << 20) | ((uint32_t)p1 << 16) | ((uint32_t)p2 << 12) | ((uint32_t)k << 8);
    }
    uint32_t sc = (1u << 20) | ((uint32_t)p1 << 16);
    int sh = 12;
    for (int r = 12; r >= 0 && sh >= 4; r--) {
        if (rc[r] == 1) { sc |= ((uint32_t)r << sh); sh -= 4; }
    }
    return sc;
}

static const int OMAHA_HP[6][2]  = {{0,1},{0,2},{0,3},{1,2},{1,3},{2,3}};
static const int OMAHA_BT5[10][3] = {{0,1,2},{0,1,3},{0,1,4},{0,2,3},{0,2,4},{0,3,4},{1,2,3},{1,2,4},{1,3,4},{2,3,4}};
static const int OMAHA_BT4[4][3]  = {{0,1,2},{0,1,3},{0,2,3},{1,2,3}};

static inline uint32_t eval_omaha_5board(const int h[4], const int b[5]) {
    uint32_t best = 0;
    for (int i = 0; i < 6; i++) {
        int h0 = h[OMAHA_HP[i][0]], h1 = h[OMAHA_HP[i][1]];
        for (int j = 0; j < 10; j++) {
            uint32_t s = eval_5_cards(h0, h1, b[OMAHA_BT5[j][0]], b[OMAHA_BT5[j][1]], b[OMAHA_BT5[j][2]]);
            if (s > best) best = s;
        }
    }
    return best;
}

static uint32_t eval_omaha_current(const int h[4], const int b[5], int bCount) {
    if (bCount < 3) return 0xFFFFFFFFu;
    if (bCount == 5) return eval_omaha_5board(h, b);
    uint32_t best = 0;
    int tCount = (bCount == 3) ? 1 : 4;
    for (int i = 0; i < 6; i++) {
        int h0 = h[OMAHA_HP[i][0]], h1 = h[OMAHA_HP[i][1]];
        for (int j = 0; j < tCount; j++) {
            int b0 = b[OMAHA_BT4[j][0]], b1 = b[OMAHA_BT4[j][1]], b2 = b[OMAHA_BT4[j][2]];
            uint32_t s = eval_5_cards(h0, h1, b0, b1, b2);
            if (s > best) best = s;
        }
    }
    return best;
}

static NSString *hand_name_from_score(uint32_t score) {
    if (score == 0xFFFFFFFFu) return @"PRE-FLOP (4 CARTI)";
    uint32_t cat = score >> 20;
    uint32_t hi  = (score >> 16) & 0xF;
    switch (cat) {
        case 8: return (hi == 12) ? @"CHINTA ROYALA" : @"CHINTA DE CULOARE";
        case 7: return @"CAREU (4 DE UN FEL)";
        case 6: return @"FULL HOUSE";
        case 5: return @"CULOARE (FLUSH)";
        case 4: return @"CHINTA (STRAIGHT)";
        case 3: return @"TREI DE UN FEL (SET)";
        case 2: return @"DOUA PERECHI";
        case 1: return @"O PERECHE";
        default: return @"CARTE MARE";
    }
}

static NSString *card_str(int c) {
    if (c < 0 || c > 51) return @"--";
    static const char *ranks[13] = {"2","3","4","5","6","7","8","9","T","J","Q","K","A"};
    static const char *suits[4]  = {"♠","♥","♦","♣"};
    return [NSString stringWithFormat:@"%s%s", ranks[c % 13], suits[c / 13]];
}

static NSString *format_chips(double val) {
    double a = fabs(val);
    NSString *sign = (val < 0) ? @"-" : @"";
    if (a >= 1000000.0) return [NSString stringWithFormat:@"%@%.2fM", sign, a / 1000000.0];
    if (a >= 1000.0)    return [NSString stringWithFormat:@"%@%.1fK", sign, a / 1000.0];
    return [NSString stringWithFormat:@"%@%.0f", sign, a];
}

// ============================================================
//  LED NEON ENGINE (MOV VIP + TEME)
// ============================================================

static void apply_led_theme(CALayer *layer, int themeIdx, CGFloat glowRadius) {
    [layer removeAnimationForKey:@"vipBorderLED"];
    [layer removeAnimationForKey:@"vipGlowLED"];
    [layer removeAnimationForKey:@"vipShadowColorLED"];

    layer.borderWidth = 1.7;
    layer.shadowOffset = CGSizeZero;
    layer.shadowOpacity = 0.95;
    layer.shadowRadius = glowRadius;

    if (themeIdx == 1) {
        NSArray *colors = @[
            (__bridge id)[UIColor colorWithRed:0.65 green:0.15 blue:1.0 alpha:1.0].CGColor,
            (__bridge id)[UIColor colorWithRed:1.00 green:0.15 blue:0.55 alpha:1.0].CGColor,
            (__bridge id)[UIColor colorWithRed:1.00 green:0.25 blue:0.20 alpha:1.0].CGColor,
            (__bridge id)[UIColor colorWithRed:0.10 green:0.95 blue:0.85 alpha:1.0].CGColor,
            (__bridge id)[UIColor colorWithRed:0.25 green:1.00 blue:0.45 alpha:1.0].CGColor,
            (__bridge id)[UIColor colorWithRed:0.65 green:0.15 blue:1.0 alpha:1.0].CGColor
        ];
        layer.borderColor = (__bridge CGColorRef)colors[0];
        layer.shadowColor = (__bridge CGColorRef)colors[0];

        CAKeyframeAnimation *bAnim = [CAKeyframeAnimation animationWithKeyPath:@"borderColor"];
        bAnim.values = colors; bAnim.duration = 4.0; bAnim.repeatCount = HUGE_VALF; bAnim.removedOnCompletion = NO;
        [layer addAnimation:bAnim forKey:@"vipBorderLED"];

        CAKeyframeAnimation *sAnim = [CAKeyframeAnimation animationWithKeyPath:@"shadowColor"];
        sAnim.values = colors; sAnim.duration = 4.0; sAnim.repeatCount = HUGE_VALF; sAnim.removedOnCompletion = NO;
        [layer addAnimation:sAnim forKey:@"vipShadowColorLED"];
    } else {
        UIColor *c1, *c2;
        if (themeIdx == 2) {
            c1 = [UIColor colorWithRed:0.85 green:0.08 blue:0.20 alpha:1.0];
            c2 = [UIColor colorWithRed:1.00 green:0.32 blue:0.42 alpha:1.0];
        } else if (themeIdx == 3) {
            c1 = [UIColor colorWithRed:0.05 green:0.65 blue:0.95 alpha:1.0];
            c2 = [UIColor colorWithRed:0.35 green:0.95 blue:1.00 alpha:1.0];
        } else if (themeIdx == 4) {
            c1 = [UIColor colorWithRed:0.88 green:0.65 blue:0.12 alpha:1.0];
            c2 = [UIColor colorWithRed:1.00 green:0.88 blue:0.40 alpha:1.0];
        } else {
            c1 = [UIColor colorWithRed:0.55 green:0.10 blue:0.96 alpha:1.0];
            c2 = [UIColor colorWithRed:0.93 green:0.32 blue:1.00 alpha:1.0];
        }
        layer.borderColor = c1.CGColor;
        layer.shadowColor = c2.CGColor;

        CABasicAnimation *borderAnim = [CABasicAnimation animationWithKeyPath:@"borderColor"];
        borderAnim.fromValue = (__bridge id)c1.CGColor;
        borderAnim.toValue = (__bridge id)c2.CGColor;
        borderAnim.duration = 1.25; borderAnim.autoreverses = YES; borderAnim.repeatCount = HUGE_VALF; borderAnim.removedOnCompletion = NO;
        [layer addAnimation:borderAnim forKey:@"vipBorderLED"];
    }

    CABasicAnimation *glowAnim = [CABasicAnimation animationWithKeyPath:@"shadowRadius"];
    glowAnim.fromValue = @(glowRadius * 0.45);
    glowAnim.toValue = @(glowRadius * 1.28);
    glowAnim.duration = 1.25; glowAnim.autoreverses = YES; glowAnim.repeatCount = HUGE_VALF; glowAnim.removedOnCompletion = NO;
    [layer addAnimation:glowAnim forKey:@"vipGlowLED"];
}

static UIColor *accent_for_theme(int themeIdx) {
    switch (themeIdx) {
        case 1: return [UIColor colorWithRed:0.92 green:0.35 blue:1.00 alpha:1.0];
        case 2: return [UIColor colorWithRed:1.00 green:0.25 blue:0.38 alpha:1.0];
        case 3: return [UIColor colorWithRed:0.20 green:0.88 blue:1.00 alpha:1.0];
        case 4: return [UIColor colorWithRed:1.00 green:0.80 blue:0.25 alpha:1.0];
        default: return [UIColor colorWithRed:0.74 green:0.28 blue:1.00 alpha:1.0];
    }
}

// ============================================================
//  MAIN CONTROLLER — 5 TAB-URI + OCR AUTO-SCAN + MIZE PROFIT
// ============================================================

@interface CasinoVIPMenu : NSObject {
    // Hold'em
    int _hCards[7];
    int _hSlot;
    int _hPendingRank;
    int _hOpps;
    int _hSimGen;

    // Omaha (0..3 = Hole, 4..8 = Board)
    int _oCards[9];
    int _oSlot;
    int _oPendingRank;
    int _oOpps;
    int _oSimGen;

    // Blackjack
    int _bjDealer;       // 2..11
    int _bjMode;         // 0=Hard, 1=Soft, 2=Pair
    int _bjPlayerVal;
    int _hiLoCount;
    BOOL _ocrEnabled;
    BOOL _ocrBusy;

    // Mize & Profit
    int _betStrategy;    // 0=1-3-2-6, 1=Paroli, 2=Martingale, 3=Smart Hi-Lo
    double _baseBet;
    int _stepIdx;
    double _sessionProfit;
    int _winsCount;
    int _lossesCount;
}

@property (nonatomic, assign) int themeIdx;
@property (nonatomic, assign) float menuAlpha;
@property (nonatomic, assign) int compactBar;
@property (nonatomic, assign) int activeTab;

@property (nonatomic, strong) UIButton *floatBar;
@property (nonatomic, strong) UIView *panel;
@property (nonatomic, strong) UILabel *creditLabel;
@property (nonatomic, strong) CAGradientLayer *ledLine;
@property (nonatomic, strong) NSMutableArray<UIButton *> *tabButtons;
@property (nonatomic, strong) NSMutableArray<UIScrollView *> *tabScrolls;

// Tab 0: Hold'em UI
@property (nonatomic, strong) NSMutableArray<UIButton *> *hSlotBtns;
@property (nonatomic, strong) NSMutableArray<UIButton *> *hRankBtns;
@property (nonatomic, strong) NSMutableArray<UIButton *> *hSuitBtns;
@property (nonatomic, strong) UILabel *hOppLabel;
@property (nonatomic, strong) UIView *hResBox;
@property (nonatomic, strong) UILabel *hHandLabel;
@property (nonatomic, strong) UILabel *hWinLabel;
@property (nonatomic, strong) UIView *hEqFill;
@property (nonatomic, strong) UILabel *hActLabel;
@property (nonatomic, strong) UILabel *hOddsLabel;

// Tab 1: Omaha UI
@property (nonatomic, strong) NSMutableArray<UIButton *> *oSlotBtns;
@property (nonatomic, strong) NSMutableArray<UIButton *> *oRankBtns;
@property (nonatomic, strong) NSMutableArray<UIButton *> *oSuitBtns;
@property (nonatomic, strong) UILabel *oOppLabel;
@property (nonatomic, strong) UIView *oResBox;
@property (nonatomic, strong) UILabel *oHandLabel;
@property (nonatomic, strong) UILabel *oWinLabel;
@property (nonatomic, strong) UIView *oEqFill;
@property (nonatomic, strong) UILabel *oActLabel;
@property (nonatomic, strong) UILabel *oOddsLabel;

// Tab 2: Blackjack + OCR UI
@property (nonatomic, strong) NSMutableArray<UIButton *> *bjDealerBtns;
@property (nonatomic, strong) NSMutableArray<UIButton *> *bjModeBtns;
@property (nonatomic, strong) NSMutableArray<UIButton *> *bjPlayerBtns;
@property (nonatomic, strong) UIView *bjResBox;
@property (nonatomic, strong) UILabel *bjActionLabel;
@property (nonatomic, strong) UILabel *bjSubLabel;
@property (nonatomic, strong) UISwitch *ocrSwitch;
@property (nonatomic, strong) UILabel *ocrStatusLabel;
@property (nonatomic, strong) UILabel *hiLoLabel;

// Floating OCR Boxes + Live HUD
@property (nonatomic, strong) UIView *dealerScanBox;
@property (nonatomic, strong) UIView *playerScanBox;
@property (nonatomic, strong) UIView *bjHudView;
@property (nonatomic, strong) UILabel *bjHudLabel;
@property (nonatomic, strong) NSTimer *ocrTimer;

// Tab 3: Mize & Profit UI
@property (nonatomic, strong) NSMutableArray<UIButton *> *stratButtons;
@property (nonatomic, strong) UIView *betResBox;
@property (nonatomic, strong) UILabel *nextBetLabel;
@property (nonatomic, strong) UILabel *stepInfoLabel;
@property (nonatomic, strong) UILabel *profitLabel;
@property (nonatomic, strong) UILabel *alertBannerLabel;
@property (nonatomic, strong) UILabel *baseBetLabel;

// Tab 4: VIP UI
@property (nonatomic, strong) NSMutableArray<UIButton *> *themeButtons;
@property (nonatomic, strong) UILabel *alphaLabel;
@property (nonatomic, strong) UISlider *alphaSlider;
@property (nonatomic, strong) UISwitch *miniBarSwitch;
@end

@implementation CasinoVIPMenu

+ (instancetype)shared {
    static CasinoVIPMenu *inst = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{ inst = [[CasinoVIPMenu alloc] init]; });
    return inst;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        for (int i = 0; i < 7; i++) _hCards[i] = -1;
        _hSlot = 0; _hPendingRank = -1; _hOpps = 2; _hSimGen = 0;

        for (int i = 0; i < 9; i++) _oCards[i] = -1;
        _oSlot = 0; _oPendingRank = -1; _oOpps = 2; _oSimGen = 0;

        _bjDealer = 10; _bjMode = 0; _bjPlayerVal = 16; _hiLoCount = 0;
        _ocrEnabled = NO; _ocrBusy = NO;

        _betStrategy = 0;
        _baseBet = 10000.0;
        _stepIdx = 0;
        _sessionProfit = 0.0;
        _winsCount = 0;
        _lossesCount = 0;

        self.themeIdx = 0;
        self.menuAlpha = 0.95f;
        self.compactBar = 1;
        self.activeTab = 0;

        self.tabButtons   = [NSMutableArray array];
        self.tabScrolls   = [NSMutableArray array];
        self.hSlotBtns    = [NSMutableArray array];
        self.hRankBtns    = [NSMutableArray array];
        self.hSuitBtns    = [NSMutableArray array];
        self.oSlotBtns    = [NSMutableArray array];
        self.oRankBtns    = [NSMutableArray array];
        self.oSuitBtns    = [NSMutableArray array];
        self.bjDealerBtns = [NSMutableArray array];
        self.bjModeBtns   = [NSMutableArray array];
        self.bjPlayerBtns = [NSMutableArray array];
        self.stratButtons = [NSMutableArray array];
        self.themeButtons = [NSMutableArray array];

        NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
        if ([ud objectForKey:@"CVIP_Theme"])   self.themeIdx   = (int)[ud integerForKey:@"CVIP_Theme"];
        if ([ud objectForKey:@"CVIP_Alpha"])   self.menuAlpha  = [ud floatForKey:@"CVIP_Alpha"];
        if ([ud objectForKey:@"CVIP_MiniBar"]) self.compactBar = [ud boolForKey:@"CVIP_MiniBar"] ? 1 : 0;
        if ([ud objectForKey:@"CVIP_BaseBet"]) _baseBet        = [ud doubleForKey:@"CVIP_BaseBet"];
    }
    return self;
}

- (UIWindow *)activeWindow {
    for (UIScene *scene in [UIApplication sharedApplication].connectedScenes) {
        if ([scene isKindOfClass:[UIWindowScene class]]) {
            UIWindowScene *ws = (UIWindowScene *)scene;
            for (UIWindow *w in ws.windows) {
                if (w.isKeyWindow) return w;
            }
            if (ws.windows.firstObject) return ws.windows.firstObject;
        }
    }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    return [UIApplication sharedApplication].keyWindow;
#pragma clang diagnostic pop
}

- (UILabel *)makeLabel:(CGRect)f text:(NSString *)t size:(CGFloat)sz bold:(BOOL)b color:(UIColor *)c {
    UILabel *l = [[UILabel alloc] initWithFrame:f];
    l.text = t;
    l.textColor = c;
    l.font = b ? [UIFont boldSystemFontOfSize:sz] : [UIFont systemFontOfSize:sz];
    return l;
}

- (UIView *)makeScanBoxWithFrame:(CGRect)frame title:(NSString *)title color:(UIColor *)col {
    UIView *box = [[UIView alloc] initWithFrame:frame];
    box.backgroundColor = [col colorWithAlphaComponent:0.08];
    box.layer.borderWidth = 1.6;
    box.layer.borderColor = col.CGColor;
    box.layer.cornerRadius = 6;
    box.hidden = YES;

    UILabel *tag = [[UILabel alloc] initWithFrame:CGRectMake(0, -14, frame.size.width, 13)];
    tag.text = title;
    tag.textAlignment = NSTextAlignmentCenter;
    tag.font = [UIFont boldSystemFontOfSize:8.5];
    tag.textColor = col;
    tag.backgroundColor = [UIColor colorWithWhite:0 alpha:0.65];
    tag.layer.cornerRadius = 3;
    tag.clipsToBounds = YES;
    [box addSubview:tag];

    UIPanGestureRecognizer *p = [[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(handleGenericPan:)];
    [box addGestureRecognizer:p];
    return box;
}

- (void)attachToWindow {
    UIWindow *win = [self activeWindow];
    if (!win) return;

    if (!self.floatBar) {
        // 1. Bara plutitoare compacta
        self.floatBar = [UIButton buttonWithType:UIButtonTypeCustom];
        self.floatBar.frame = CGRectMake(16, 68, 82, 24);
        self.floatBar.layer.cornerRadius = 12;
        self.floatBar.backgroundColor = [UIColor colorWithRed:0.06 green:0.03 blue:0.11 alpha:0.93];
        self.floatBar.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
        [self.floatBar setTitle:@"danutxx" forState:UIControlStateNormal];
        [self.floatBar setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        [self.floatBar addTarget:self action:@selector(togglePanel) forControlEvents:UIControlEventTouchUpInside];
        [self.floatBar addGestureRecognizer:[[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(handleGenericPan:)]];

        // 2. Chenare Auto-Scan OCR + Mini HUD Live (pt Blackjack)
        self.dealerScanBox = [self makeScanBoxWithFrame:CGRectMake(win.bounds.size.width * 0.45, 75, 62, 34)
                                                  title:@"DEALER"
                                                  color:[UIColor colorWithRed:0.20 green:0.90 blue:1.0 alpha:1.0]];
        self.playerScanBox = [self makeScanBoxWithFrame:CGRectMake(win.bounds.size.width * 0.45, 195, 68, 34)
                                                  title:@"EU"
                                                  color:[UIColor colorWithRed:0.86 green:0.38 blue:1.0 alpha:1.0]];

        self.bjHudView = [[UIView alloc] initWithFrame:CGRectMake(16, 102, 168, 28)];
        self.bjHudView.backgroundColor = [UIColor colorWithRed:0.05 green:0.03 blue:0.10 alpha:0.92];
        self.bjHudView.layer.cornerRadius = 9;
        self.bjHudView.layer.borderWidth = 1.4;
        self.bjHudView.layer.borderColor = [UIColor colorWithRed:0.78 green:0.30 blue:1.0 alpha:1.0].CGColor;
        self.bjHudView.hidden = YES;
        [self.bjHudView addGestureRecognizer:[[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(handleGenericPan:)]];

        self.bjHudLabel = [self makeLabel:CGRectMake(6, 2, 156, 24) text:@"SCAN: Astept carti..." size:10.5 bold:YES color:[UIColor whiteColor]];
        self.bjHudLabel.textAlignment = NSTextAlignmentCenter;
        [self.bjHudView addSubview:self.bjHudLabel];

        // 3. Panou Principal VIP v3
        CGFloat panelW = 282.0;
        CGFloat panelH = 296.0;
        self.panel = [[UIView alloc] initWithFrame:CGRectMake(0, 0, panelW, panelH)];
        self.panel.backgroundColor = [UIColor colorWithRed:0.05 green:0.03 blue:0.09 alpha:0.96];
        self.panel.layer.cornerRadius = 15;
        self.panel.clipsToBounds = NO;
        self.panel.hidden = YES;

        UIView *inner = [[UIView alloc] initWithFrame:self.panel.bounds];
        inner.backgroundColor = [UIColor clearColor];
        inner.layer.cornerRadius = 15;
        inner.clipsToBounds = YES;
        [self.panel addSubview:inner];

        // Header
        [inner addSubview:[self makeLabel:CGRectMake(12, 7, 130, 16) text:@"DANUTXX" size:13.5 bold:YES color:[UIColor whiteColor]]];
        UILabel *badge = [self makeLabel:CGRectMake(83, 8, 56, 14) text:@"VIP v3" size:9 bold:YES color:[UIColor blackColor]];
        badge.textAlignment = NSTextAlignmentCenter;
        badge.layer.cornerRadius = 4;
        badge.clipsToBounds = YES;
        badge.tag = 9001;
        [inner addSubview:badge];

        self.creditLabel = [self makeLabel:CGRectMake(12, 23, 225, 13) text:@"made by danutxx • Poker • Omaha • BJ" size:9.2 bold:YES color:[UIColor whiteColor]];
        [inner addSubview:self.creditLabel];

        UIButton *closeBtn = [UIButton buttonWithType:UIButtonTypeSystem];
        closeBtn.frame = CGRectMake(panelW - 34, 6, 28, 28);
        [closeBtn setTitle:@"✕" forState:UIControlStateNormal];
        [closeBtn setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        closeBtn.titleLabel.font = [UIFont boldSystemFontOfSize:14];
        [closeBtn addTarget:self action:@selector(togglePanel) forControlEvents:UIControlEventTouchUpInside];
        [inner addSubview:closeBtn];

        self.ledLine = [CAGradientLayer layer];
        self.ledLine.frame = CGRectMake(0, 39, panelW, 1.5);
        self.ledLine.startPoint = CGPointMake(0, 0.5);
        self.ledLine.endPoint = CGPointMake(1, 0.5);
        [inner.layer addSublayer:self.ledLine];

        // 5 Tab-uri: POKER | OMAHA | BJ | MIZE | VIP
        NSArray *tNames = @[@"POKER", @"OMAHA", @"BJ", @"MIZE", @"VIP"];
        CGFloat tabPad = 8.0, tabGap = 4.0;
        CGFloat tabW = (panelW - tabPad * 2 - tabGap * 4) / 5.0;
        for (NSInteger i = 0; i < 5; i++) {
            UIButton *tb = [UIButton buttonWithType:UIButtonTypeCustom];
            tb.frame = CGRectMake(tabPad + i * (tabW + tabGap), 44, tabW, 24);
            tb.layer.cornerRadius = 6.5;
            tb.layer.borderWidth = 1.0;
            tb.tag = i;
            [tb setTitle:tNames[i] forState:UIControlStateNormal];
            [tb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            tb.titleLabel.font = [UIFont boldSystemFontOfSize:9.5];
            [tb addTarget:self action:@selector(tabTapped:) forControlEvents:UIControlEventTouchUpInside];
            [inner addSubview:tb];
            [self.tabButtons addObject:tb];
        }

        CGRect scRect = CGRectMake(0, 72, panelW, panelH - 72);
        for (NSInteger i = 0; i < 5; i++) {
            UIScrollView *sv = [[UIScrollView alloc] initWithFrame:scRect];
            sv.showsVerticalScrollIndicator = YES;
            sv.indicatorStyle = UIScrollViewIndicatorStyleWhite;
            sv.alwaysBounceVertical = YES;
            sv.delaysContentTouches = NO;
            sv.hidden = (i != 0);
            [inner addSubview:sv];
            [self.tabScrolls addObject:sv];
        }

        CGFloat pad = 10.0;
        CGFloat fullW = panelW - pad * 2; // 262.0

        // ==================== TAB 0: HOLD'EM POKER ====================
        UIScrollView *sPoker = self.tabScrolls[0];
        CGFloat y = 5.0;

        [sPoker addSubview:[self makeLabel:CGRectMake(pad, y, 78, 12) text:@"MANA (2)" size:9 bold:YES color:[UIColor lightGrayColor]]];
        [sPoker addSubview:[self makeLabel:CGRectMake(pad + 85, y, 175, 12) text:@"MASA (FLOP • TURN • RIVER)" size:9 bold:YES color:[UIColor lightGrayColor]]];
        y += 14.0;

        CGFloat sx = pad;
        for (int i = 0; i < 7; i++) {
            CGFloat w = (i < 2) ? 37.0 : 34.0;
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(sx, y, w, 28);
            sb.layer.cornerRadius = 6;
            sb.layer.borderWidth = 1.2;
            sb.tag = i;
            sb.titleLabel.font = [UIFont boldSystemFontOfSize:12];
            [sb setTitle:(i < 2 ? @"?" : @"-") forState:UIControlStateNormal];
            [sb addTarget:self action:@selector(hSlotTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sPoker addSubview:sb];
            [self.hSlotBtns addObject:sb];
            sx += w + ((i == 1) ? 8.0 : 2.5);
        }
        y += 33.0;

        self.hResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 82)];
        self.hResBox.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.06];
        self.hResBox.layer.cornerRadius = 9;
        self.hResBox.layer.borderWidth = 1.0;
        [sPoker addSubview:self.hResBox];

        self.hHandLabel = [self makeLabel:CGRectMake(8, 4, fullW - 16, 15) text:@"Alege cele 2 carti ale tale" size:10.5 bold:YES color:[UIColor lightGrayColor]];
        [self.hResBox addSubview:self.hHandLabel];
        self.hWinLabel = [self makeLabel:CGRectMake(8, 20, fullW - 16, 18) text:@"WIN: --%  |  EGAL: --%" size:12.5 bold:YES color:[UIColor whiteColor]];
        [self.hResBox addSubview:self.hWinLabel];

        UIView *hEqBg = [[UIView alloc] initWithFrame:CGRectMake(8, 40, fullW - 16, 7)];
        hEqBg.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.12];
        hEqBg.layer.cornerRadius = 3.5; hEqBg.clipsToBounds = YES;
        [self.hResBox addSubview:hEqBg];
        self.hEqFill = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 2, 7)];
        self.hEqFill.layer.cornerRadius = 3.5;
        [hEqBg addSubview:self.hEqFill];

        self.hActLabel  = [self makeLabel:CGRectMake(8, 50, fullW - 16, 14) text:@"MIZA: Astept cartile..." size:10.5 bold:YES color:[UIColor whiteColor]];
        [self.hResBox addSubview:self.hActLabel];
        self.hOddsLabel = [self makeLabel:CGRectMake(8, 65, fullW - 16, 13) text:@"Pot Odds: --" size:9.5 bold:NO color:[UIColor lightGrayColor]];
        [self.hResBox addSubview:self.hOddsLabel];
        y += 88.0;

        self.hOppLabel = [self makeLabel:CGRectMake(pad, y, 88, 24) text:@"Adversari: 2" size:11 bold:YES color:[UIColor whiteColor]];
        [sPoker addSubview:self.hOppLabel];
        [self addOppControlsTo:sPoker y:y pad:pad fullW:fullW minusSel:@selector(hOppMinus) plusSel:@selector(hOppPlus) clearSel:@selector(hClearTapped)];
        y += 30.0;

        y = [self addCardKeyboardTo:sPoker y:y pad:pad fullW:fullW rankArr:self.hRankBtns suitArr:self.hSuitBtns rankSel:@selector(hRankTapped:) suitSel:@selector(hSuitTapped:)];
        sPoker.contentSize = CGSizeMake(panelW, y);

        // ==================== TAB 1: OMAHA (4 CARTI) ====================
        UIScrollView *sOmaha = self.tabScrolls[1];
        y = 5.0;

        [sOmaha addSubview:[self makeLabel:CGRectMake(pad, y, fullW, 12) text:@"MANA OMAHA (4 CARTI) — exact 2 din mana + 3 masa" size:8.8 bold:YES color:[UIColor lightGrayColor]]];
        y += 14.0;

        // Rand 1: 4 sloturi Hole Omaha
        CGFloat ohGap = 5.0, ohW = (fullW - ohGap * 3) / 4.0;
        for (int i = 0; i < 4; i++) {
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(pad + i * (ohW + ohGap), y, ohW, 27);
            sb.layer.cornerRadius = 6;
            sb.layer.borderWidth = 1.2;
            sb.tag = i;
            sb.titleLabel.font = [UIFont boldSystemFontOfSize:12];
            [sb setTitle:@"?" forState:UIControlStateNormal];
            [sb addTarget:self action:@selector(oSlotTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sOmaha addSubview:sb];
            [self.oSlotBtns addObject:sb];
        }
        y += 31.0;

        // Rand 2: 5 sloturi Board Omaha
        CGFloat obGap = 4.0, obW = (fullW - obGap * 4) / 5.0;
        for (int i = 0; i < 5; i++) {
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(pad + i * (obW + obGap), y, obW, 26);
            sb.layer.cornerRadius = 6;
            sb.layer.borderWidth = 1.1;
            sb.tag = 4 + i;
            sb.titleLabel.font = [UIFont boldSystemFontOfSize:11.5];
            [sb setTitle:@"-" forState:UIControlStateNormal];
            [sb addTarget:self action:@selector(oSlotTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sOmaha addSubview:sb];
            [self.oSlotBtns addObject:sb];
        }
        y += 32.0;

        self.oResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 82)];
        self.oResBox.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.06];
        self.oResBox.layer.cornerRadius = 9;
        self.oResBox.layer.borderWidth = 1.0;
        [sOmaha addSubview:self.oResBox];

        self.oHandLabel = [self makeLabel:CGRectMake(8, 4, fullW - 16, 15) text:@"Alege cele 4 carti din mana" size:10.5 bold:YES color:[UIColor lightGrayColor]];
        [self.oResBox addSubview:self.oHandLabel];
        self.oWinLabel = [self makeLabel:CGRectMake(8, 20, fullW - 16, 18) text:@"WIN: --%  |  EGAL: --%" size:12.5 bold:YES color:[UIColor whiteColor]];
        [self.oResBox addSubview:self.oWinLabel];

        UIView *oEqBg = [[UIView alloc] initWithFrame:CGRectMake(8, 40, fullW - 16, 7)];
        oEqBg.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.12];
        oEqBg.layer.cornerRadius = 3.5; oEqBg.clipsToBounds = YES;
        [self.oResBox addSubview:oEqBg];
        self.oEqFill = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 2, 7)];
        self.oEqFill.layer.cornerRadius = 3.5;
        [oEqBg addSubview:self.oEqFill];

        self.oActLabel  = [self makeLabel:CGRectMake(8, 50, fullW - 16, 14) text:@"MIZA PLO: Astept 4 carti..." size:10.5 bold:YES color:[UIColor whiteColor]];
        [self.oResBox addSubview:self.oActLabel];
        self.oOddsLabel = [self makeLabel:CGRectMake(8, 65, fullW - 16, 13) text:@"Pot Odds: --" size:9.5 bold:NO color:[UIColor lightGrayColor]];
        [self.oResBox addSubview:self.oOddsLabel];
        y += 88.0;

        self.oOppLabel = [self makeLabel:CGRectMake(pad, y, 88, 24) text:@"Adversari: 2" size:11 bold:YES color:[UIColor whiteColor]];
        [sOmaha addSubview:self.oOppLabel];
        [self addOppControlsTo:sOmaha y:y pad:pad fullW:fullW minusSel:@selector(oOppMinus) plusSel:@selector(oOppPlus) clearSel:@selector(oClearTapped)];
        y += 30.0;

        y = [self addCardKeyboardTo:sOmaha y:y pad:pad fullW:fullW rankArr:self.oRankBtns suitArr:self.oSuitBtns rankSel:@selector(oRankTapped:) suitSel:@selector(oSuitTapped:)];
        sOmaha.contentSize = CGSizeMake(panelW, y);

        // ==================== TAB 2: BLACKJACK + AUTO-SCAN ====================
        UIScrollView *sBJ = self.tabScrolls[2];
        y = 5.0;

        self.bjResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 50)];
        self.bjResBox.layer.cornerRadius = 9;
        self.bjResBox.layer.borderWidth = 1.2;
        [sBJ addSubview:self.bjResBox];

        self.bjActionLabel = [self makeLabel:CGRectMake(8, 4, fullW - 16, 23) text:@"HIT" size:18 bold:YES color:[UIColor whiteColor]];
        self.bjActionLabel.textAlignment = NSTextAlignmentCenter;
        [self.bjResBox addSubview:self.bjActionLabel];

        self.bjSubLabel = [self makeLabel:CGRectMake(8, 28, fullW - 16, 16) text:@"" size:9.8 bold:YES color:[UIColor colorWithWhite:0.92 alpha:1.0]];
        self.bjSubLabel.textAlignment = NSTextAlignmentCenter;
        [self.bjResBox addSubview:self.bjSubLabel];
        y += 56.0;

        // Bloc Auto-Scan OCR
        UIView *ocrCard = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 46)];
        ocrCard.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.06];
        ocrCard.layer.cornerRadius = 8;
        ocrCard.layer.borderWidth = 1.0;
        ocrCard.layer.borderColor = [UIColor colorWithWhite:1.0 alpha:0.15].CGColor;
        [sBJ addSubview:ocrCard];

        [ocrCard addSubview:[self makeLabel:CGRectMake(8, 5, 185, 16) text:@"Auto-Scan Ecran (Citeste Singur)" size:10.5 bold:YES color:[UIColor whiteColor]]];
        self.ocrStatusLabel = [self makeLabel:CGRectMake(8, 23, 195, 16) text:@"Trage [DEALER] si [EU] peste scor" size:9.2 bold:NO color:[UIColor lightGrayColor]];
        [ocrCard addSubview:self.ocrStatusLabel];

        self.ocrSwitch = [[UISwitch alloc] initWithFrame:CGRectMake(fullW - 54, 8, 0, 0)];
        self.ocrSwitch.transform = CGAffineTransformMakeScale(0.70, 0.70);
        self.ocrSwitch.on = NO;
        [self.ocrSwitch addTarget:self action:@selector(ocrSwitchChanged:) forControlEvents:UIControlEventValueChanged];
        [ocrCard addSubview:self.ocrSwitch];
        y += 52.0;

        [sBJ addSubview:[self makeLabel:CGRectMake(pad, y, fullW, 13) text:@"MANUAL — CARTEA DEALERULUI:" size:9.2 bold:YES color:[UIColor lightGrayColor]]];
        y += 15.0;

        NSArray *dNames = @[@"2",@"3",@"4",@"5",@"6",@"7",@"8",@"9",@"10",@"A"];
        int dVals[10]   = { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
        CGFloat dGap = 4.0, dW = (fullW - dGap * 4) / 5.0;
        for (int i = 0; i < 10; i++) {
            int row = i / 5, col = i % 5;
            UIButton *db = [UIButton buttonWithType:UIButtonTypeCustom];
            db.frame = CGRectMake(pad + col * (dW + dGap), y + row * 27.0, dW, 23);
            db.layer.cornerRadius = 6; db.layer.borderWidth = 1.0; db.tag = dVals[i];
            [db setTitle:dNames[i] forState:UIControlStateNormal];
            [db setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            db.titleLabel.font = [UIFont boldSystemFontOfSize:11];
            [db addTarget:self action:@selector(bjDealerTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:db];
            [self.bjDealerBtns addObject:db];
        }
        y += 58.0;

        NSArray *mNames = @[@"HARD", @"SOFT (As)", @"PERECHE"];
        CGFloat mGap = 5.0, mW = (fullW - mGap * 2) / 3.0;
        for (int i = 0; i < 3; i++) {
            UIButton *mb = [UIButton buttonWithType:UIButtonTypeCustom];
            mb.frame = CGRectMake(pad + i * (mW + mGap), y, mW, 23);
            mb.layer.cornerRadius = 6; mb.layer.borderWidth = 1.0; mb.tag = i;
            [mb setTitle:mNames[i] forState:UIControlStateNormal];
            [mb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            mb.titleLabel.font = [UIFont boldSystemFontOfSize:10];
            [mb addTarget:self action:@selector(bjModeTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:mb];
            [self.bjModeBtns addObject:mb];
        }
        y += 28.0;

        for (int i = 0; i < 10; i++) {
            int row = i / 5, col = i % 5;
            UIButton *pb = [UIButton buttonWithType:UIButtonTypeCustom];
            pb.frame = CGRectMake(pad + col * (dW + dGap), y + row * 27.0, dW, 23);
            pb.layer.cornerRadius = 6; pb.layer.borderWidth = 1.0; pb.tag = i;
            [pb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            pb.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
            [pb addTarget:self action:@selector(bjPlayerTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:pb];
            [self.bjPlayerBtns addObject:pb];
        }
        y += 58.0;

        self.hiLoLabel = [self makeLabel:CGRectMake(pad, y, fullW, 15) text:@"Hi-Lo Count: 0 (Neutru)" size:10 bold:YES color:[UIColor lightGrayColor]];
        [sBJ addSubview:self.hiLoLabel];
        y += 17.0;

        NSArray *hlTitles = @[@"2-6 (+1)", @"7-9 (0)", @"10-A (-1)", @"Reset"];
        int hlTags[4]     = { 1, 0, -1, 99 };
        CGFloat hlW = (fullW - 12.0) / 4.0;
        for (int i = 0; i < 4; i++) {
            UIButton *hb = [UIButton buttonWithType:UIButtonTypeSystem];
            hb.frame = CGRectMake(pad + i * (hlW + 4.0), y, hlW, 24);
            hb.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.10];
            hb.layer.cornerRadius = 6; hb.tag = hlTags[i];
            [hb setTitle:hlTitles[i] forState:UIControlStateNormal];
            [hb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            hb.titleLabel.font = [UIFont boldSystemFontOfSize:9.5];
            [hb addTarget:self action:@selector(hiLoTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:hb];
        }
        y += 32.0;
        sBJ.contentSize = CGSizeMake(panelW, y);

        // ==================== TAB 3: MIZE & PROFIT ====================
        UIScrollView *sBet = self.tabScrolls[3];
        y = 5.0;

        self.betResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 74)];
        self.betResBox.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.06];
        self.betResBox.layer.cornerRadius = 9;
        self.betResBox.layer.borderWidth = 1.2;
        [sBet addSubview:self.betResBox];

        self.nextBetLabel = [self makeLabel:CGRectMake(8, 5, fullW - 16, 22) text:@"MIZA ACUM: 10.0K" size:15.5 bold:YES color:[UIColor whiteColor]];
        self.nextBetLabel.textAlignment = NSTextAlignmentCenter;
        [self.betResBox addSubview:self.nextBetLabel];

        self.stepInfoLabel = [self makeLabel:CGRectMake(8, 28, fullW - 16, 14) text:@"Strategie 1-3-2-6 • Pasul 1/4 (1x)" size:9.8 bold:YES color:[UIColor lightGrayColor]];
        self.stepInfoLabel.textAlignment = NSTextAlignmentCenter;
        [self.betResBox addSubview:self.stepInfoLabel];

        self.profitLabel = [self makeLabel:CGRectMake(8, 43, fullW - 16, 14) text:@"Profit Sesiune: 0  |  W:0 / L:0" size:10 bold:YES color:[UIColor whiteColor]];
        self.profitLabel.textAlignment = NSTextAlignmentCenter;
        [self.betResBox addSubview:self.profitLabel];

        self.alertBannerLabel = [self makeLabel:CGRectMake(8, 58, fullW - 16, 13) text:@"Tinta Profit (Stop-Win): +60.0K" size:9.3 bold:YES color:[UIColor colorWithRed:0.45 green:0.95 blue:0.65 alpha:1.0]];
        self.alertBannerLabel.textAlignment = NSTextAlignmentCenter;
        [self.betResBox addSubview:self.alertBannerLabel];
        y += 80.0;

        // 4 Butoane rezultat mana (WIN | BJ 3:2 | EGAL | LOSS)
        NSArray *resNames = @[@"+ WIN", @"★ BJ 3:2", @"= EGAL", @"- LOSS"];
        NSArray *resCols  = @[
            [UIColor colorWithRed:0.12 green:0.75 blue:0.38 alpha:0.85],
            [UIColor colorWithRed:0.90 green:0.68 blue:0.10 alpha:0.88],
            [UIColor colorWithWhite:1.0 alpha:0.18],
            [UIColor colorWithRed:0.92 green:0.18 blue:0.28 alpha:0.85]
        ];
        CGFloat rbGap = 4.0, rbW = (fullW - rbGap * 3) / 4.0;
        for (int i = 0; i < 4; i++) {
            UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
            b.frame = CGRectMake(pad + i * (rbW + rbGap), y, rbW, 29);
            b.backgroundColor = resCols[i];
            b.layer.cornerRadius = 7;
            b.tag = i;
            [b setTitle:resNames[i] forState:UIControlStateNormal];
            [b setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            b.titleLabel.font = [UIFont boldSystemFontOfSize:10];
            [b addTarget:self action:@selector(betOutcomeTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBet addSubview:b];
        }
        y += 35.0;

        // Strategie de mizare
        [sBet addSubview:[self makeLabel:CGRectMake(pad, y, fullW, 13) text:@"STRATEGIE CRESTERE MIZA:" size:9.2 bold:YES color:[UIColor lightGrayColor]]];
        y += 15.0;

        NSArray *stNames = @[@"1-3-2-6 (Recomandat)", @"Paroli (1-2-4x)", @"Martingale (Max 4x)", @"Smart Hi-Lo"];
        CGFloat stGap = 5.0, stW = (fullW - stGap) / 2.0;
        for (int i = 0; i < 4; i++) {
            int row = i / 2, col = i % 2;
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(pad + col * (stW + stGap), y + row * 28.0, stW, 24);
            sb.layer.cornerRadius = 6; sb.layer.borderWidth = 1.0; sb.tag = i;
            [sb setTitle:stNames[i] forState:UIControlStateNormal];
            [sb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            sb.titleLabel.font = [UIFont boldSystemFontOfSize:9.8];
            [sb addTarget:self action:@selector(strategyTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBet addSubview:sb];
            [self.stratButtons addObject:sb];
        }
        y += 60.0;

        // Miza de baza
        self.baseBetLabel = [self makeLabel:CGRectMake(pad, y, 145, 22) text:@"Miza de Baza: 10.0K" size:10.5 bold:YES color:[UIColor whiteColor]];
        [sBet addSubview:self.baseBetLabel];

        UIButton *divBtn = [UIButton buttonWithType:UIButtonTypeSystem];
        divBtn.frame = CGRectMake(pad + 148, y, 34, 22);
        divBtn.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.12];
        divBtn.layer.cornerRadius = 6;
        [divBtn setTitle:@"÷2" forState:UIControlStateNormal];
        [divBtn setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        divBtn.titleLabel.font = [UIFont boldSystemFontOfSize:11];
        [divBtn addTarget:self action:@selector(baseBetHalf) forControlEvents:UIControlEventTouchUpInside];
        [sBet addSubview:divBtn];

        UIButton *mulBtn = [UIButton buttonWithType:UIButtonTypeSystem];
        mulBtn.frame = CGRectMake(pad + 186, y, 34, 22);
        mulBtn.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.12];
        mulBtn.layer.cornerRadius = 6;
        [mulBtn setTitle:@"×2" forState:UIControlStateNormal];
        [mulBtn setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        mulBtn.titleLabel.font = [UIFont boldSystemFontOfSize:11];
        [mulBtn addTarget:self action:@selector(baseBetDouble) forControlEvents:UIControlEventTouchUpInside];
        [sBet addSubview:mulBtn];

        UIButton *rstBet = [UIButton buttonWithType:UIButtonTypeSystem];
        rstBet.frame = CGRectMake(pad + 224, y, fullW - 224, 22);
        rstBet.backgroundColor = [UIColor colorWithRed:0.85 green:0.15 blue:0.30 alpha:0.40];
        rstBet.layer.cornerRadius = 6;
        [rstBet setTitle:@"Rst" forState:UIControlStateNormal];
        [rstBet setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        rstBet.titleLabel.font = [UIFont boldSystemFontOfSize:10];
        [rstBet addTarget:self action:@selector(resetSessionTapped) forControlEvents:UIControlEventTouchUpInside];
        [sBet addSubview:rstBet];
        y += 28.0;

        NSArray *bPresets = @[@"1K", @"10K", @"50K", @"250K", @"1M"];
        double bVals[5]   = { 1000.0, 10000.0, 50000.0, 250000.0, 1000000.0 };
        CGFloat bpGap = 4.0, bpW = (fullW - bpGap * 4) / 5.0;
        for (int i = 0; i < 5; i++) {
            UIButton *pb = [UIButton buttonWithType:UIButtonTypeSystem];
            pb.frame = CGRectMake(pad + i * (bpW + bpGap), y, bpW, 23);
            pb.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.09];
            pb.layer.cornerRadius = 6; pb.tag = (NSInteger)bVals[i];
            [pb setTitle:bPresets[i] forState:UIControlStateNormal];
            [pb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            pb.titleLabel.font = [UIFont boldSystemFontOfSize:10];
            [pb addTarget:self action:@selector(baseBetPresetTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBet addSubview:pb];
        }
        y += 32.0;
        sBet.contentSize = CGSizeMake(panelW, y);

        // ==================== TAB 4: VIP SETARI ====================
        UIScrollView *sVip = self.tabScrolls[4];
        y = 8.0;

        [sVip addSubview:[self makeLabel:CGRectMake(pad, y, fullW, 16) text:@"Culoare LED Neon:" size:11.5 bold:YES color:[UIColor whiteColor]]];
        y += 20.0;

        NSArray *thNames = @[@"Mov VIP", @"RGB Neon", @"Rosu", @"Cyan", @"Auriu"];
        CGFloat thW = (fullW - 8.0) / 3.0;
        for (int i = 0; i < 5; i++) {
            int row = i / 3, col = i % 3;
            UIButton *tb = [UIButton buttonWithType:UIButtonTypeCustom];
            tb.frame = CGRectMake(pad + col * (thW + 4.0), y + row * 31.0, thW, 26);
            tb.layer.cornerRadius = 7; tb.layer.borderWidth = 1.0; tb.tag = i;
            [tb setTitle:thNames[i] forState:UIControlStateNormal];
            [tb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            tb.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
            [tb addTarget:self action:@selector(themeTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sVip addSubview:tb];
            [self.themeButtons addObject:tb];
        }
        y += 68.0;

        self.alphaLabel = [self makeLabel:CGRectMake(pad, y, fullW, 16) text:@"Opacitate Meniu: 95%" size:11 bold:YES color:[UIColor whiteColor]];
        [sVip addSubview:self.alphaLabel];
        y += 18.0;

        self.alphaSlider = [[UISlider alloc] initWithFrame:CGRectMake(pad, y, fullW, 24)];
        self.alphaSlider.minimumValue = 0.50f; self.alphaSlider.maximumValue = 1.00f;
        self.alphaSlider.value = self.menuAlpha;
        [self.alphaSlider addTarget:self action:@selector(alphaChanged:) forControlEvents:UIControlEventValueChanged];
        [sVip addSubview:self.alphaSlider];
        y += 30.0;

        [sVip addSubview:[self makeLabel:CGRectMake(pad, y, 180, 24) text:@"Bara Plutitoare Mini" size:11.5 bold:YES color:[UIColor whiteColor]]];
        self.miniBarSwitch = [[UISwitch alloc] initWithFrame:CGRectMake(panelW - 56, y - 3, 0, 0)];
        self.miniBarSwitch.transform = CGAffineTransformMakeScale(0.72, 0.72);
        self.miniBarSwitch.on = (self.compactBar != 0);
        [self.miniBarSwitch addTarget:self action:@selector(miniBarChanged:) forControlEvents:UIControlEventValueChanged];
        [sVip addSubview:self.miniBarSwitch];
        y += 38.0;

        UILabel *footer = [self makeLabel:CGRectMake(pad, y, fullW, 20) text:@"★ CASINO VIP v3 • made by danutxx ★" size:10.5 bold:YES color:[UIColor whiteColor]];
        footer.textAlignment = NSTextAlignmentCenter;
        footer.tag = 9002;
        [sVip addSubview:footer];
        y += 28.0;
        sVip.contentSize = CGSizeMake(panelW, y);

        [self applyThemeVisuals];
        [self updateHoldemUI];
        [self updateOmahaUI];
        [self updateBlackjackUI];
        [self updateBetUI];
    }

    if (self.floatBar.superview != win) {
        [win addSubview:self.dealerScanBox];
        [win addSubview:self.playerScanBox];
        [win addSubview:self.bjHudView];
        [win addSubview:self.floatBar];
        [win addSubview:self.panel];
    }
    [win bringSubviewToFront:self.dealerScanBox];
    [win bringSubviewToFront:self.playerScanBox];
    [win bringSubviewToFront:self.bjHudView];
    [win bringSubviewToFront:self.floatBar];
    [win bringSubviewToFront:self.panel];
}

- (void)addOppControlsTo:(UIScrollView *)sv y:(CGFloat)y pad:(CGFloat)pad fullW:(CGFloat)fullW
                minusSel:(SEL)mSel plusSel:(SEL)pSel clearSel:(SEL)cSel {
    UIButton *oppMinus = [UIButton buttonWithType:UIButtonTypeSystem];
    oppMinus.frame = CGRectMake(pad + 86, y, 26, 24);
    oppMinus.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.12];
    oppMinus.layer.cornerRadius = 6;
    [oppMinus setTitle:@"−" forState:UIControlStateNormal];
    [oppMinus setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
    oppMinus.titleLabel.font = [UIFont boldSystemFontOfSize:14];
    [oppMinus addTarget:self action:mSel forControlEvents:UIControlEventTouchUpInside];
    [sv addSubview:oppMinus];

    UIButton *oppPlus = [UIButton buttonWithType:UIButtonTypeSystem];
    oppPlus.frame = CGRectMake(pad + 116, y, 26, 24);
    oppPlus.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.12];
    oppPlus.layer.cornerRadius = 6;
    [oppPlus setTitle:@"+" forState:UIControlStateNormal];
    [oppPlus setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
    oppPlus.titleLabel.font = [UIFont boldSystemFontOfSize:14];
    [oppPlus addTarget:self action:pSel forControlEvents:UIControlEventTouchUpInside];
    [sv addSubview:oppPlus];

    UIButton *clr = [UIButton buttonWithType:UIButtonTypeSystem];
    clr.frame = CGRectMake(pad + 148, y, fullW - 148, 24);
    clr.backgroundColor = [UIColor colorWithRed:0.85 green:0.14 blue:0.32 alpha:0.45];
    clr.layer.cornerRadius = 6; clr.layer.borderWidth = 1.0;
    clr.layer.borderColor = [UIColor systemRedColor].CGColor;
    [clr setTitle:@"MANA NOUA" forState:UIControlStateNormal];
    [clr setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
    clr.titleLabel.font = [UIFont boldSystemFontOfSize:10];
    [clr addTarget:self action:cSel forControlEvents:UIControlEventTouchUpInside];
    [sv addSubview:clr];
}

- (CGFloat)addCardKeyboardTo:(UIScrollView *)sv y:(CGFloat)y pad:(CGFloat)pad fullW:(CGFloat)fullW
                     rankArr:(NSMutableArray *)rArr suitArr:(NSMutableArray *)sArr
                     rankSel:(SEL)rSel suitSel:(SEL)sSel {
    [sv addSubview:[self makeLabel:CGRectMake(pad, y, fullW, 13) text:@"1) Alege Valoarea  →  2) Alege Simbolul:" size:9.3 bold:YES color:[UIColor lightGrayColor]]];
    y += 15.0;

    NSArray *rankTitles = @[@"A",@"K",@"Q",@"J",@"10",@"9",@"8", @"7",@"6",@"5",@"4",@"3",@"2",@"⌫"];
    int rankVals[14]    = { 12,  11,  10,   9,    8,   7,   6,    5,   4,   3,   2,   1,   0,  -2 };
    CGFloat rGap = 3.5, rW = (fullW - rGap * 6) / 7.0;
    for (int i = 0; i < 14; i++) {
        int row = i / 7, col = i % 7;
        UIButton *rb = [UIButton buttonWithType:UIButtonTypeCustom];
        rb.frame = CGRectMake(pad + col * (rW + rGap), y + row * 28.0, rW, 24);
        rb.layer.cornerRadius = 6; rb.layer.borderWidth = 1.0; rb.tag = rankVals[i];
        [rb setTitle:rankTitles[i] forState:UIControlStateNormal];
        [rb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        rb.titleLabel.font = [UIFont boldSystemFontOfSize:11];
        [rb addTarget:self action:rSel forControlEvents:UIControlEventTouchUpInside];
        [sv addSubview:rb];
        [rArr addObject:rb];
    }
    y += 58.0;

    NSArray *suitTitles = @[@"♠ Pica", @"♥ Inima", @"♦ Romb", @"♣ Trefla"];
    CGFloat suGap = 5.0, suW = (fullW - suGap * 3) / 4.0;
    for (int s = 0; s < 4; s++) {
        UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
        sb.frame = CGRectMake(pad + s * (suW + suGap), y, suW, 27);
        sb.layer.cornerRadius = 7; sb.layer.borderWidth = 1.0; sb.tag = s;
        [sb setTitle:suitTitles[s] forState:UIControlStateNormal];
        UIColor *sc = (s == 1 || s == 2) ? [UIColor colorWithRed:1.0 green:0.35 blue:0.42 alpha:1.0] : [UIColor whiteColor];
        [sb setTitleColor:sc forState:UIControlStateNormal];
        sb.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
        [sb addTarget:self action:sSel forControlEvents:UIControlEventTouchUpInside];
        [sv addSubview:sb];
        [sArr addObject:sb];
    }
    return y + 36.0;
}

// ============================================================
//  TAB 0: HOLD'EM LOGIC & BET SIZING
// ============================================================

- (BOOL)hCardUsed:(int)c ex:(int)ex {
    for (int i = 0; i < 7; i++) if (i != ex && _hCards[i] == c) return YES;
    return NO;
}
- (void)hSlotTapped:(UIButton *)b {
    int idx = (int)b.tag;
    if (_hSlot == idx && _hCards[idx] >= 0) { _hCards[idx] = -1; [self updateHoldemUI]; [self runHoldemSim]; return; }
    _hSlot = idx; _hPendingRank = -1; [self updateHoldemUI];
}
- (void)hRankTapped:(UIButton *)b {
    int r = (int)b.tag;
    if (r == -2) {
        if (_hCards[_hSlot] >= 0) _hCards[_hSlot] = -1;
        else if (_hSlot > 0) { _hSlot--; _hCards[_hSlot] = -1; }
        _hPendingRank = -1; [self updateHoldemUI]; [self runHoldemSim]; return;
    }
    _hPendingRank = r; [self updateHoldemUI];
}
- (void)hSuitTapped:(UIButton *)b {
    if (_hPendingRank < 0) return;
    int card = ((int)b.tag) * 13 + _hPendingRank;
    if ([self hCardUsed:card ex:_hSlot]) return;
    _hCards[_hSlot] = card; _hPendingRank = -1;
    for (int s = 1; s <= 7; s++) { int nxt = (_hSlot + s) % 7; if (_hCards[nxt] < 0) { _hSlot = nxt; break; } }
    [self updateHoldemUI]; [self runHoldemSim];
}
- (void)hOppMinus { if (_hOpps > 1) { _hOpps--; [self updateHoldemUI]; [self runHoldemSim]; } }
- (void)hOppPlus  { if (_hOpps < 8) { _hOpps++; [self updateHoldemUI]; [self runHoldemSim]; } }
- (void)hClearTapped { for (int i = 0; i < 7; i++) _hCards[i] = -1; _hSlot = 0; _hPendingRank = -1; _hSimGen++; [self updateHoldemUI]; }

- (void)updateHoldemUI {
    UIColor *acc = accent_for_theme(self.themeIdx);
    self.hOppLabel.text = [NSString stringWithFormat:@"Adversari: %d", _hOpps];
    for (int i = 0; i < 7; i++) {
        UIButton *sb = self.hSlotBtns[i];
        int c = _hCards[i]; BOOL act = (i == _hSlot);
        if (c >= 0) {
            int su = c / 13;
            [sb setTitle:card_str(c) forState:UIControlStateNormal];
            [sb setTitleColor:((su==1||su==2)?[UIColor colorWithRed:1 green:0.35 blue:0.42 alpha:1]:[UIColor whiteColor]) forState:UIControlStateNormal];
            sb.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.15];
        } else {
            [sb setTitle:(i<2?@"?":@"-") forState:UIControlStateNormal];
            [sb setTitleColor:[UIColor grayColor] forState:UIControlStateNormal];
            sb.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.05];
        }
        sb.layer.borderColor = act ? acc.CGColor : [UIColor colorWithWhite:1.0 alpha:0.20].CGColor;
        sb.layer.borderWidth = act ? 2.0 : 1.0;
    }
    for (UIButton *rb in self.hRankBtns) {
        BOOL sel = ((int)rb.tag == _hPendingRank && _hPendingRank >= 0);
        rb.backgroundColor = sel ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1.0 alpha:0.09];
        rb.layer.borderColor = sel ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1.0 alpha:0.18].CGColor;
    }
    for (UIButton *sb in self.hSuitBtns) {
        BOOL used = (_hPendingRank >= 0) && [self hCardUsed:((int)sb.tag * 13 + _hPendingRank) ex:_hSlot];
        sb.alpha = (_hPendingRank < 0) ? 0.55 : (used ? 0.25 : 1.0);
        sb.backgroundColor = (_hPendingRank >= 0 && !used) ? [acc colorWithAlphaComponent:0.30] : [UIColor colorWithWhite:1.0 alpha:0.07];
        sb.layer.borderColor = (_hPendingRank >= 0 && !used) ? acc.CGColor : [UIColor colorWithWhite:1.0 alpha:0.16].CGColor;
    }
    if (_hCards[0] < 0 || _hCards[1] < 0) {
        self.hHandLabel.text = @"Alege cele 2 carti ale tale";
        self.hWinLabel.text  = @"WIN: --%  |  EGAL: --%";
        self.hActLabel.text  = @"MIZA: Selecteaza mana ta";
        self.hActLabel.textColor = [UIColor lightGrayColor];
        self.hOddsLabel.text = @"Pot Odds: --";
        CGRect f = self.hEqFill.frame; f.size.width = 2.0; self.hEqFill.frame = f;
    }
}

- (void)runHoldemSim {
    if (_hCards[0] < 0 || _hCards[1] < 0) return;
    int h0 = _hCards[0], h1 = _hCards[1];
    Board5 bCopy; memset(&bCopy, 0, sizeof(bCopy));
    int bCount = 0;
    uint64_t usedMask = (1ULL << h0) | (1ULL << h1);
    for (int i = 2; i < 7; i++) if (_hCards[i] >= 0) { bCopy.c[bCount++] = _hCards[i]; usedMask |= (1ULL << _hCards[i]); }

    int curC[7] = {h0, h1, 0, 0, 0, 0, 0};
    for (int i = 0; i < bCount; i++) curC[2 + i] = bCopy.c[i];
    NSString *curName = hand_name_from_score(eval_holdem_hand(curC, 2 + bCount));
    int opps = _hOpps, gen = ++_hSimGen;
    self.hHandLabel.text = [NSString stringWithFormat:@"Acum: %@ (...)", curName];

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        int deck[52], dSize = 0;
        for (int c = 0; c < 52; c++) if (!(usedMask & (1ULL << c))) deck[dSize++] = c;
        const int ITERS = 3000;
        int needBoard = 5 - bCount, needTotal = needBoard + opps * 2;
        int wins = 0, ties = 0;
        uint32_t rng = (uint32_t)(0x9E3779B9u ^ ((uint32_t)gen * 2654435761u) ^ ((uint32_t)h0 << 8) ^ (uint32_t)h1);
        if (rng == 0) rng = 0x1337BEEF;

        int simB[5], my7[7], opp7[7];
        for (int i = 0; i < bCount; i++) simB[i] = bCopy.c[i];
        my7[0] = h0; my7[1] = h1;

        for (int it = 0; it < ITERS; it++) {
            for (int k = 0; k < needTotal; k++) {
                int j = k + (int)(rng_next(&rng) % (uint32_t)(dSize - k));
                int tmp = deck[k]; deck[k] = deck[j]; deck[j] = tmp;
            }
            for (int b = 0; b < needBoard; b++) simB[bCount + b] = deck[b];
            for (int b = 0; b < 5; b++) { my7[2 + b] = simB[b]; opp7[2 + b] = simB[b]; }
            uint32_t myS = eval_holdem_hand(my7, 7), bestOpp = 0;
            int idx = needBoard;
            for (int o = 0; o < opps; o++) {
                opp7[0] = deck[idx++]; opp7[1] = deck[idx++];
                uint32_t os = eval_holdem_hand(opp7, 7);
                if (os > bestOpp) bestOpp = os;
            }
            if (myS > bestOpp) wins++; else if (myS == bestOpp) ties++;
        }

        float winPct = ((float)wins / (float)ITERS) * 100.0f;
        float tiePct = ((float)ties / (float)ITERS) * 100.0f;
        float eq = winPct + tiePct * 0.5f;
        float fair = 100.0f / (float)(opps + 1);

        dispatch_async(dispatch_get_main_queue(), ^{
            if (gen != self->_hSimGen) return;
            self.hHandLabel.text = [NSString stringWithFormat:@"Mana: %@", curName];
            self.hWinLabel.text  = [NSString stringWithFormat:@"WIN: %.1f%%  |  EGAL: %.1f%%", winPct, tiePct];
            if (self.hEqFill.superview) {
                CGRect bf = self.hEqFill.frame;
                bf.size.width = fmaxf(2.0f, self.hEqFill.superview.bounds.size.width * (eq / 100.0f));
                self.hEqFill.frame = bf;
            }
            [self applyPokerAdviceToActLabel:self.hActLabel eqBar:self.hEqFill oddsLabel:self.hOddsLabel equity:eq fairShare:fair isOmaha:NO];
        });
    });
}

// ============================================================
//  TAB 1: OMAHA (4 CARTI) LOGIC & MONTE CARLO
// ============================================================

- (BOOL)oCardUsed:(int)c ex:(int)ex {
    for (int i = 0; i < 9; i++) if (i != ex && _oCards[i] == c) return YES;
    return NO;
}
- (void)oSlotTapped:(UIButton *)b {
    int idx = (int)b.tag;
    if (_oSlot == idx && _oCards[idx] >= 0) { _oCards[idx] = -1; [self updateOmahaUI]; [self runOmahaSim]; return; }
    _oSlot = idx; _oPendingRank = -1; [self updateOmahaUI];
}
- (void)oRankTapped:(UIButton *)b {
    int r = (int)b.tag;
    if (r == -2) {
        if (_oCards[_oSlot] >= 0) _oCards[_oSlot] = -1;
        else if (_oSlot > 0) { _oSlot--; _oCards[_oSlot] = -1; }
        _oPendingRank = -1; [self updateOmahaUI]; [self runOmahaSim]; return;
    }
    _oPendingRank = r; [self updateOmahaUI];
}
- (void)oSuitTapped:(UIButton *)b {
    if (_oPendingRank < 0) return;
    int card = ((int)b.tag) * 13 + _oPendingRank;
    if ([self oCardUsed:card ex:_oSlot]) return;
    _oCards[_oSlot] = card; _oPendingRank = -1;
    for (int s = 1; s <= 9; s++) { int nxt = (_oSlot + s) % 9; if (_oCards[nxt] < 0) { _oSlot = nxt; break; } }
    [self updateOmahaUI]; [self runOmahaSim];
}
- (void)oOppMinus { if (_oOpps > 1) { _oOpps--; [self updateOmahaUI]; [self runOmahaSim]; } }
- (void)oOppPlus  { if (_oOpps < 8) { _oOpps++; [self updateOmahaUI]; [self runOmahaSim]; } }
- (void)oClearTapped { for (int i = 0; i < 9; i++) _oCards[i] = -1; _oSlot = 0; _oPendingRank = -1; _oSimGen++; [self updateOmahaUI]; }

- (void)updateOmahaUI {
    UIColor *acc = accent_for_theme(self.themeIdx);
    self.oOppLabel.text = [NSString stringWithFormat:@"Adversari: %d", _oOpps];
    for (int i = 0; i < 9; i++) {
        UIButton *sb = self.oSlotBtns[i];
        int c = _oCards[i]; BOOL act = (i == _oSlot);
        if (c >= 0) {
            int su = c / 13;
            [sb setTitle:card_str(c) forState:UIControlStateNormal];
            [sb setTitleColor:((su==1||su==2)?[UIColor colorWithRed:1 green:0.35 blue:0.42 alpha:1]:[UIColor whiteColor]) forState:UIControlStateNormal];
            sb.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.15];
        } else {
            [sb setTitle:(i<4?@"?":@"-") forState:UIControlStateNormal];
            [sb setTitleColor:[UIColor grayColor] forState:UIControlStateNormal];
            sb.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.05];
        }
        sb.layer.borderColor = act ? acc.CGColor : [UIColor colorWithWhite:1.0 alpha:0.20].CGColor;
        sb.layer.borderWidth = act ? 2.0 : 1.0;
    }
    for (UIButton *rb in self.oRankBtns) {
        BOOL sel = ((int)rb.tag == _oPendingRank && _oPendingRank >= 0);
        rb.backgroundColor = sel ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1.0 alpha:0.09];
        rb.layer.borderColor = sel ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1.0 alpha:0.18].CGColor;
    }
    for (UIButton *sb in self.oSuitBtns) {
        BOOL used = (_oPendingRank >= 0) && [self oCardUsed:((int)sb.tag * 13 + _oPendingRank) ex:_oSlot];
        sb.alpha = (_oPendingRank < 0) ? 0.55 : (used ? 0.25 : 1.0);
        sb.backgroundColor = (_oPendingRank >= 0 && !used) ? [acc colorWithAlphaComponent:0.30] : [UIColor colorWithWhite:1.0 alpha:0.07];
        sb.layer.borderColor = (_oPendingRank >= 0 && !used) ? acc.CGColor : [UIColor colorWithWhite:1.0 alpha:0.16].CGColor;
    }
    if (_oCards[0] < 0 || _oCards[1] < 0 || _oCards[2] < 0 || _oCards[3] < 0) {
        self.oHandLabel.text = @"Alege cele 4 carti din mana";
        self.oWinLabel.text  = @"WIN: --%  |  EGAL: --%";
        self.oActLabel.text  = @"MIZA PLO: Astept 4 carti...";
        self.oActLabel.textColor = [UIColor lightGrayColor];
        self.oOddsLabel.text = @"Pot Odds: --";
        CGRect f = self.oEqFill.frame; f.size.width = 2.0; self.oEqFill.frame = f;
    }
}

- (void)runOmahaSim {
    if (_oCards[0] < 0 || _oCards[1] < 0 || _oCards[2] < 0 || _oCards[3] < 0) return;

    Hole4 hCopy;
    uint64_t usedMask = 0;
    for (int i = 0; i < 4; i++) { hCopy.c[i] = _oCards[i]; usedMask |= (1ULL << _oCards[i]); }
    Board5 bCopy; memset(&bCopy, 0, sizeof(bCopy));
    int bCount = 0;
    for (int i = 4; i < 9; i++) if (_oCards[i] >= 0) { bCopy.c[bCount++] = _oCards[i]; usedMask |= (1ULL << _oCards[i]); }

    NSString *curName = hand_name_from_score(eval_omaha_current(hCopy.c, bCopy.c, bCount));
    int opps = _oOpps, gen = ++_oSimGen;
    self.oHandLabel.text = [NSString stringWithFormat:@"Acum: %@ (...)", curName];

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        int deck[52], dSize = 0;
        for (int c = 0; c < 52; c++) if (!(usedMask & (1ULL << c))) deck[dSize++] = c;

        const int ITERS = 1400;
        int needBoard = 5 - bCount;
        int needTotal = needBoard + opps * 4;
        if (needTotal > dSize) return;

        int wins = 0, ties = 0;
        uint32_t rng = (uint32_t)(0x517CC1B7u ^ ((uint32_t)gen * 2654435761u) ^ ((uint32_t)hCopy.c[0] << 12) ^ (uint32_t)hCopy.c[3]);
        if (rng == 0) rng = 0xCAFEBABE;

        int simB[5], oppH[4];
        for (int i = 0; i < bCount; i++) simB[i] = bCopy.c[i];

        for (int it = 0; it < ITERS; it++) {
            for (int k = 0; k < needTotal; k++) {
                int j = k + (int)(rng_next(&rng) % (uint32_t)(dSize - k));
                int tmp = deck[k]; deck[k] = deck[j]; deck[j] = tmp;
            }
            for (int b = 0; b < needBoard; b++) simB[bCount + b] = deck[b];
            uint32_t myS = eval_omaha_5board(hCopy.c, simB);
            uint32_t bestOpp = 0;
            int idx = needBoard;
            for (int o = 0; o < opps; o++) {
                oppH[0] = deck[idx++]; oppH[1] = deck[idx++];
                oppH[2] = deck[idx++]; oppH[3] = deck[idx++];
                uint32_t os = eval_omaha_5board(oppH, simB);
                if (os > bestOpp) bestOpp = os;
            }
            if (myS > bestOpp) wins++; else if (myS == bestOpp) ties++;
        }

        float winPct = ((float)wins / (float)ITERS) * 100.0f;
        float tiePct = ((float)ties / (float)ITERS) * 100.0f;
        float eq = winPct + tiePct * 0.5f;
        float fair = 100.0f / (float)(opps + 1);

        dispatch_async(dispatch_get_main_queue(), ^{
            if (gen != self->_oSimGen) return;
            self.oHandLabel.text = [NSString stringWithFormat:@"Omaha: %@", curName];
            self.oWinLabel.text  = [NSString stringWithFormat:@"WIN: %.1f%%  |  EGAL: %.1f%%", winPct, tiePct];
            if (self.oEqFill.superview) {
                CGRect bf = self.oEqFill.frame;
                bf.size.width = fmaxf(2.0f, self.oEqFill.superview.bounds.size.width * (eq / 100.0f));
                self.oEqFill.frame = bf;
            }
            [self applyPokerAdviceToActLabel:self.oActLabel eqBar:self.oEqFill oddsLabel:self.oOddsLabel equity:eq fairShare:fair isOmaha:YES];
        });
    });
}

- (void)applyPokerAdviceToActLabel:(UILabel *)actLbl eqBar:(UIView *)bar oddsLabel:(UILabel *)oddsLbl
                            equity:(float)eq fairShare:(float)fair isOmaha:(BOOL)isOmaha {
    if (eq >= fmaxf(62.0f, fair * 1.90f)) {
        actLbl.text = isOmaha ? @"MIZA: POT BET / ALL-IN (MONSTRU)" : @"MIZA: RAISE MARE / ALL-IN";
        actLbl.textColor = [UIColor colorWithRed:0.25 green:1.0 blue:0.50 alpha:1.0];
        bar.backgroundColor = [UIColor colorWithRed:0.25 green:1.0 blue:0.50 alpha:1.0];
    } else if (eq >= fair * 1.30f) {
        actLbl.text = isOmaha ? @"MIZA: BET 65%–75% DIN POT" : @"MIZA: MARESTE 60%–75% POT";
        actLbl.textColor = [UIColor colorWithRed:0.35 green:0.85 blue:1.0 alpha:1.0];
        bar.backgroundColor = [UIColor colorWithRed:0.35 green:0.85 blue:1.0 alpha:1.0];
    } else if (eq >= fair * 0.90f) {
        actLbl.text = @"MIZA: CHECK / CALL MIC (30% POT)";
        actLbl.textColor = [UIColor systemYellowColor];
        bar.backgroundColor = [UIColor systemYellowColor];
    } else {
        actLbl.text = @"MIZA: FOLD LA RAISE (NU MERITA)";
        actLbl.textColor = [UIColor colorWithRed:1.0 green:0.30 blue:0.38 alpha:1.0];
        bar.backgroundColor = [UIColor colorWithRed:1.0 green:0.30 blue:0.38 alpha:1.0];
    }
    oddsLbl.text = [NSString stringWithFormat:@"Profitabil Call doar sub %.0f%% din pot", eq];
}

// ============================================================
//  TAB 2: BLACKJACK BASIC STRATEGY + AUTO-SCAN OCR
// ============================================================

- (void)ocrSwitchChanged:(UISwitch *)sw {
    _ocrEnabled = sw.isOn;
    self.dealerScanBox.hidden = !_ocrEnabled;
    self.playerScanBox.hidden = !_ocrEnabled;
    self.bjHudView.hidden     = !_ocrEnabled;

    if (_ocrEnabled) {
        self.ocrStatusLabel.text = @"ACTIV: Trage chenarele pe scor!";
        self.ocrStatusLabel.textColor = [UIColor colorWithRed:0.35 green:1.0 blue:0.60 alpha:1.0];
        if (!self.ocrTimer) {
            self.ocrTimer = [NSTimer scheduledTimerWithTimeInterval:0.65 target:self selector:@selector(runOcrTick) userInfo:nil repeats:YES];
        }
    } else {
        self.ocrStatusLabel.text = @"Oprit — folosesti butoanele manuale";
        self.ocrStatusLabel.textColor = [UIColor lightGrayColor];
        if (self.ocrTimer) { [self.ocrTimer invalidate]; self.ocrTimer = nil; }
    }
}

- (void)parseOcrText:(NSString *)raw isDealer:(BOOL)isDealer outMode:(int *)oMode outVal:(int *)oVal outOk:(BOOL *)oOk {
    *oOk = NO;
    if (!raw || raw.length == 0) return;
    NSString *s = [[raw uppercaseString] stringByReplacingOccurrencesOfString:@" " withString:@""];

    if (isDealer) {
        if ([s containsString:@"1/11"] || [s isEqualToString:@"A"] || [s containsString:@"11"]) {
            *oVal = 11; *oOk = YES; return;
        }
        if ([s isEqualToString:@"K"] || [s isEqualToString:@"Q"] || [s isEqualToString:@"J"]) {
            *oVal = 10; *oOk = YES; return;
        }
        int num = [s intValue];
        if (num >= 2 && num <= 11) { *oVal = num; *oOk = YES; return; }
        return;
    }

    // Player: verifica daca e Soft gen "7/17" sau "2/12"
    NSRange slash = [s rangeOfString:@"/"];
    if (slash.location != NSNotFound) {
        NSString *left  = [s substringToIndex:slash.location];
        NSString *right = [s substringFromIndex:slash.location + 1];
        int lVal = [left intValue];
        int rVal = [right intValue];
        if (lVal == 2 && rVal == 12) { *oMode = 2; *oVal = 11; *oOk = YES; return; } // A-A
        if (rVal >= 13 && rVal <= 20) { *oMode = 1; *oVal = rVal; *oOk = YES; return; }
        if (rVal == 21) { *oMode = 0; *oVal = 17; *oOk = YES; return; }
        if (rVal == 11) { *oMode = 0; *oVal = 11; *oOk = YES; return; }
    }

    int num = [s intValue];
    if (num >= 4 && num <= 21) {
        *oMode = 0;
        if (num <= 8) *oVal = 8;
        else if (num >= 17) *oVal = 17;
        else *oVal = num;
        *oOk = YES;
    }
}

- (NSString *)recognizeTextInCGImage:(CGImageRef)img {
    if (!img) return nil;
    __block NSString *found = nil;
    if (@available(iOS 13.0, *)) {
        VNRecognizeTextRequest *req = [[VNRecognizeTextRequest alloc] initWithCompletionHandler:^(VNRequest *request, NSError *error) {
            if (error || request.results.count == 0) return;
            NSMutableString *joined = [NSMutableString string];
            for (VNRecognizedTextObservation *obs in request.results) {
                VNRecognizedText *top = [obs topCandidates:1].firstObject;
                if (top.string) [joined appendString:top.string];
            }
            found = [joined copy];
        }];
        req.recognitionLevel = VNRequestTextRecognitionLevelFast;
        req.usesLanguageCorrection = NO;
        VNImageRequestHandler *handler = [[VNImageRequestHandler alloc] initWithCGImage:img options:@{}];
        [handler performRequests:@[req] error:nil];
    }
    return found;
}

- (void)runOcrTick {
    if (!_ocrEnabled || _ocrBusy) return;
    UIWindow *win = [self activeWindow];
    if (!win) return;

    CGRect dRect = CGRectInset(self.dealerScanBox.frame, 2.0, 2.0);
    CGRect pRect = CGRectInset(self.playerScanBox.frame, 2.0, 2.0);
    if (dRect.size.width < 8 || pRect.size.width < 8) return;

    _ocrBusy = YES;
    CGFloat sc = 2.0;
    UIGraphicsImageRendererFormat *fmt = [UIGraphicsImageRendererFormat defaultFormat];
    fmt.scale = sc;
    fmt.opaque = YES;

    UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc] initWithBounds:win.bounds format:fmt];
    UIImage *snap = [renderer imageWithActions:^(UIGraphicsImageRendererContext *ctx) {
        [win drawViewHierarchyInRect:win.bounds afterScreenUpdates:NO];
    }];

    CGImageRef fullCG = snap.CGImage;
    if (!fullCG) { _ocrBusy = NO; return; }

    CGRect fullBounds = CGRectMake(0, 0, CGImageGetWidth(fullCG), CGImageGetHeight(fullCG));
    CGRect dCrop = CGRectIntersection(CGRectMake(dRect.origin.x * sc, dRect.origin.y * sc, dRect.size.width * sc, dRect.size.height * sc), fullBounds);
    CGRect pCrop = CGRectIntersection(CGRectMake(pRect.origin.x * sc, pRect.origin.y * sc, pRect.size.width * sc, pRect.size.height * sc), fullBounds);

    CGImageRef dCG = (!CGRectIsEmpty(dCrop)) ? CGImageCreateWithImageInRect(fullCG, dCrop) : NULL;
    CGImageRef pCG = (!CGRectIsEmpty(pCrop)) ? CGImageCreateWithImageInRect(fullCG, pCrop) : NULL;

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        NSString *dTxt = [self recognizeTextInCGImage:dCG];
        NSString *pTxt = [self recognizeTextInCGImage:pCG];
        if (dCG) CGImageRelease(dCG);
        if (pCG) CGImageRelease(pCG);

        int newD = 0, newMode = 0, newP = 0;
        BOOL dOk = NO, pOk = NO;
        [self parseOcrText:dTxt isDealer:YES outMode:&newMode outVal:&newD outOk:&dOk];
        [self parseOcrText:pTxt isDealer:NO  outMode:&newMode outVal:&newP outOk:&pOk];

        dispatch_async(dispatch_get_main_queue(), ^{
            self->_ocrBusy = NO;
            if (!self->_ocrEnabled) return;
            if (dOk && pOk) {
                self->_bjDealer = newD;
                self->_bjMode = newMode;
                self->_bjPlayerVal = newP;
                [self updateBlackjackUI];
                self.ocrStatusLabel.text = [NSString stringWithFormat:@"CITIT: D=%@ vs EU=%@", dTxt ?: @"?", pTxt ?: @"?"];
            } else {
                self.bjHudLabel.text = [NSString stringWithFormat:@"SCAN D:%@ EU:%@", dTxt.length ? dTxt : @"--", pTxt.length ? pTxt : @"--"];
            }
        });
    });
}

- (void)bjDealerTapped:(UIButton *)btn { _bjDealer = (int)btn.tag; [self updateBlackjackUI]; }
- (void)bjModeTapped:(UIButton *)btn {
    _bjMode = (int)btn.tag;
    if (_bjMode == 0) _bjPlayerVal = 16;
    else if (_bjMode == 1) _bjPlayerVal = 18;
    else _bjPlayerVal = 8;
    [self updateBlackjackUI];
}
- (void)bjPlayerTapped:(UIButton *)btn { _bjPlayerVal = (int)btn.tag; [self updateBlackjackUI]; }

- (void)hiLoTapped:(UIButton *)btn {
    int v = (int)btn.tag;
    if (v == 99) _hiLoCount = 0;
    else _hiLoCount += v;
    NSString *hint = (_hiLoCount >= 4) ? @"Avantaj Jucator" : ((_hiLoCount <= -4) ? @"Avantaj Casa" : @"Neutru");
    self.hiLoLabel.text = [NSString stringWithFormat:@"Hi-Lo Count: %+d (%@)", _hiLoCount, hint];
    self.hiLoLabel.textColor = (_hiLoCount >= 4) ? [UIColor systemGreenColor] : ((_hiLoCount <= -4) ? [UIColor systemRedColor] : [UIColor lightGrayColor]);
    [self updateBetUI];
}

- (void)updateBlackjackUI {
    UIColor *acc = accent_for_theme(self.themeIdx);
    int d = _bjDealer;

    for (UIButton *db in self.bjDealerBtns) {
        BOOL sel = ((int)db.tag == d);
        db.backgroundColor = sel ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1.0 alpha:0.08];
        db.layer.borderColor = sel ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1.0 alpha:0.18].CGColor;
    }
    for (UIButton *mb in self.bjModeBtns) {
        BOOL sel = ((int)mb.tag == _bjMode);
        mb.backgroundColor = sel ? [acc colorWithAlphaComponent:0.80] : [UIColor colorWithWhite:1.0 alpha:0.08];
        mb.layer.borderColor = sel ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1.0 alpha:0.18].CGColor;
    }

    NSArray *pTitles;
    int pVals[10]; int pCount = 10;
    if (_bjMode == 0) {
        pTitles = @[@"≤8",@"9",@"10",@"11",@"12",@"13",@"14",@"15",@"16",@"17+"];
        int tmp[10] = {8,9,10,11,12,13,14,15,16,17}; memcpy(pVals, tmp, sizeof(tmp));
    } else if (_bjMode == 1) {
        pTitles = @[@"A+2",@"A+3",@"A+4",@"A+5",@"A+6",@"A+7",@"A+8",@"A+9",@"",@""];
        int tmp[10] = {13,14,15,16,17,18,19,20,0,0}; memcpy(pVals, tmp, sizeof(tmp)); pCount = 8;
    } else {
        pTitles = @[@"2-2",@"3-3",@"4-4",@"5-5",@"6-6",@"7-7",@"8-8",@"9-9",@"10-10",@"A-A"];
        int tmp[10] = {2,3,4,5,6,7,8,9,10,11}; memcpy(pVals, tmp, sizeof(tmp));
    }

    for (int i = 0; i < 10; i++) {
        UIButton *pb = self.bjPlayerBtns[i];
        if (i < pCount) {
            pb.hidden = NO; pb.tag = pVals[i];
            [pb setTitle:pTitles[i] forState:UIControlStateNormal];
            BOOL sel = (pVals[i] == _bjPlayerVal);
            pb.backgroundColor = sel ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1.0 alpha:0.08];
            pb.layer.borderColor = sel ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1.0 alpha:0.18].CGColor;
        } else { pb.hidden = YES; }
    }

    NSString *act = @"HIT", *sub = @"Trage carte";
    UIColor *col = [UIColor colorWithRed:0.15 green:0.55 blue:1.0 alpha:0.85];
    int p = _bjPlayerVal;

    if (_bjMode == 2) {
        if (p == 11 || p == 8) { act = @"SPLIT"; sub = @"Imparte mereu Asii si Optarii"; }
        else if (p == 10) { act = @"STAND"; sub = @"Nu sparge 20 niciodata"; }
        else if (p == 9) { if (d==7||d==10||d==11) { act=@"STAND"; sub=@"Ramai pe 18"; } else { act=@"SPLIT"; sub=@"Imparte contra dealer slab"; } }
        else if (p == 7) { if (d<=7) { act=@"SPLIT"; sub=@"Imparte 7-7 vs 2..7"; } else { act=@"HIT"; sub=@"Trage carte (14)"; } }
        else if (p == 6) { if (d<=6) { act=@"SPLIT"; sub=@"Imparte 6-6 vs 2..6"; } else { act=@"HIT"; sub=@"Trage carte (12)"; } }
        else if (p == 5) { if (d<=9) { act=@"DOUBLE"; sub=@"Dubleaza pe 10"; } else { act=@"HIT"; sub=@"Trage carte (10)"; } }
        else if (p == 4) { if (d==5||d==6) { act=@"SPLIT"; sub=@"Imparte 4-4 doar vs 5-6"; } else { act=@"HIT"; sub=@"Trage carte (8)"; } }
        else { if (d<=7) { act=@"SPLIT"; sub=@"Imparte vs 2..7"; } else { act=@"HIT"; sub=@"Trage carte"; } }
    } else if (_bjMode == 1) {
        if (p >= 19) { act = @"STAND"; sub = @"Mana puternica, stai"; }
        else if (p == 18) {
            if (d>=3&&d<=6) { act=@"DOUBLE"; sub=@"Dubleaza (sau Stand)"; }
            else if (d==2||d==7||d==8) { act=@"STAND"; sub=@"Ramai pe Soft 18"; }
            else { act=@"HIT"; sub=@"Trage contra 9, 10 sau As"; }
        } else if (p == 17) {
            if (d>=3&&d<=6) { act=@"DOUBLE"; sub=@"Dubleaza vs 3..6 (altfel Hit)"; }
            else { act=@"HIT"; sub=@"Trage fara risc de bust"; }
        } else if (p == 15 || p == 16) {
            if (d>=4&&d<=6) { act=@"DOUBLE"; sub=@"Dubleaza vs 4..6 (altfel Hit)"; }
            else { act=@"HIT"; sub=@"Trage fara risc de bust"; }
        } else {
            if (d==5||d==6) { act=@"DOUBLE"; sub=@"Dubleaza vs 5..6 (altfel Hit)"; }
            else { act=@"HIT"; sub=@"Trage fara risc de bust"; }
        }
    } else {
        if (p >= 17) { act = @"STAND"; sub = @"Stai mereu de la 17 in sus"; }
        else if (p >= 13 && p <= 16) {
            if (d<=6) { act=@"STAND"; sub=@"Lasa dealerul sa faca Bust"; }
            else { act=@"HIT"; sub=@"Dealer tare, trebuie Hit"; }
        } else if (p == 12) {
            if (d>=4&&d<=6) { act=@"STAND"; sub=@"Stai contra 4, 5 sau 6"; }
            else { act=@"HIT"; sub=@"Trage carte"; }
        } else if (p == 11) {
            if (d<=10) { act=@"DOUBLE"; sub=@"Dubleaza pe 11 vs 2..10"; }
            else { act=@"HIT"; sub=@"Hit contra As"; }
        } else if (p == 10) {
            if (d<=9) { act=@"DOUBLE"; sub=@"Dubleaza pe 10 vs 2..9"; }
            else { act=@"HIT"; sub=@"Trage contra 10 sau As"; }
        } else if (p == 9) {
            if (d>=3&&d<=6) { act=@"DOUBLE"; sub=@"Dubleaza pe 9 vs 3..6"; }
            else { act=@"HIT"; sub=@"Trage carte"; }
        } else { act = @"HIT"; sub = @"Trage carte mereu"; }
    }

    if ([act isEqualToString:@"STAND"])      col = [UIColor colorWithRed:0.12 green:0.75 blue:0.38 alpha:0.85];
    else if ([act isEqualToString:@"DOUBLE"]) col = [UIColor colorWithRed:0.90 green:0.65 blue:0.10 alpha:0.88];
    else if ([act isEqualToString:@"SPLIT"])  col = [UIColor colorWithRed:0.68 green:0.20 blue:0.98 alpha:0.88];

    self.bjResBox.backgroundColor = [col colorWithAlphaComponent:0.35];
    self.bjResBox.layer.borderColor = col.CGColor;
    self.bjActionLabel.text = act;
    self.bjSubLabel.text = sub;

    // Update live HUD pt Auto-Scan
    NSString *dStr = (d == 11) ? @"A" : [NSString stringWithFormat:@"%d", d];
    NSString *pStr = (_bjMode == 1) ? [NSString stringWithFormat:@"S%d", p] : [NSString stringWithFormat:@"%d", p];
    self.bjHudLabel.text = [NSString stringWithFormat:@"BJ: %@ (D:%@ vs %@)", act, dStr, pStr];
    self.bjHudView.layer.borderColor = col.CGColor;
    self.bjHudLabel.textColor = [UIColor whiteColor];
}

// ============================================================
//  TAB 3: MIZE & PROFIT ENGINE
// ============================================================

- (double)currentBetMultiplier {
    if (_betStrategy == 0) {
        static const double seq[4] = {1.0, 3.0, 2.0, 6.0};
        return seq[_stepIdx % 4];
    } else if (_betStrategy == 1) {
        static const double seq[3] = {1.0, 2.0, 4.0};
        return seq[_stepIdx % 3];
    } else if (_betStrategy == 2) {
        static const double seq[4] = {1.0, 2.0, 4.0, 8.0};
        int idx = (_stepIdx > 3) ? 3 : _stepIdx;
        return seq[idx];
    } else {
        if (_hiLoCount >= 7) return 6.0;
        if (_hiLoCount >= 5) return 4.0;
        if (_hiLoCount >= 3) return 2.0;
        return 1.0;
    }
}

- (void)betOutcomeTapped:(UIButton *)btn {
    int outc = (int)btn.tag; // 0=WIN, 1=BJ 3:2, 2=PUSH, 3=LOSS
    double curBet = _baseBet * [self currentBetMultiplier];

    if (outc == 0 || outc == 1) {
        _winsCount++;
        _sessionProfit += (outc == 1) ? (curBet * 1.5) : curBet;
        if (_betStrategy == 0) _stepIdx = (_stepIdx + 1) % 4;
        else if (_betStrategy == 1) _stepIdx = (_stepIdx + 1) % 3;
        else if (_betStrategy == 2) _stepIdx = 0;
    } else if (outc == 3) {
        _lossesCount++;
        _sessionProfit -= curBet;
        if (_betStrategy == 0 || _betStrategy == 1) _stepIdx = 0;
        else if (_betStrategy == 2) _stepIdx = (_stepIdx >= 3) ? 0 : (_stepIdx + 1);
    }
    [self updateBetUI];
}

- (void)strategyTapped:(UIButton *)btn {
    _betStrategy = (int)btn.tag;
    _stepIdx = 0;
    [self updateBetUI];
}

- (void)baseBetHalf {
    if (_baseBet >= 200.0) _baseBet *= 0.5;
    [[NSUserDefaults standardUserDefaults] setDouble:_baseBet forKey:@"CVIP_BaseBet"];
    [self updateBetUI];
}
- (void)baseBetDouble {
    if (_baseBet <= 50000000.0) _baseBet *= 2.0;
    [[NSUserDefaults standardUserDefaults] setDouble:_baseBet forKey:@"CVIP_BaseBet"];
    [self updateBetUI];
}
- (void)baseBetPresetTapped:(UIButton *)btn {
    _baseBet = (double)btn.tag;
    [[NSUserDefaults standardUserDefaults] setDouble:_baseBet forKey:@"CVIP_BaseBet"];
    [self updateBetUI];
}
- (void)resetSessionTapped {
    _stepIdx = 0; _sessionProfit = 0.0; _winsCount = 0; _lossesCount = 0;
    [self updateBetUI];
}

- (void)updateBetUI {
    UIColor *acc = accent_for_theme(self.themeIdx);
    double mult = [self currentBetMultiplier];
    double nextBet = _baseBet * mult;

    self.nextBetLabel.text = [NSString stringWithFormat:@"PUNE MIZA: %@", format_chips(nextBet)];
    self.baseBetLabel.text = [NSString stringWithFormat:@"Miza de Baza: %@", format_chips(_baseBet)];

    if (_betStrategy == 0)
        self.stepInfoLabel.text = [NSString stringWithFormat:@"1-3-2-6 • Pasul %d/4 (%.0fx miza)", (_stepIdx % 4) + 1, mult];
    else if (_betStrategy == 1)
        self.stepInfoLabel.text = [NSString stringWithFormat:@"Paroli • Pasul %d/3 (%.0fx miza)", (_stepIdx % 3) + 1, mult];
    else if (_betStrategy == 2)
        self.stepInfoLabel.text = [NSString stringWithFormat:@"Martingale • Pasul %d/4 (%.0fx — max 8x)", _stepIdx + 1, mult];
    else
        self.stepInfoLabel.text = [NSString stringWithFormat:@"Smart Hi-Lo (Count %+d) → %.0fx miza", _hiLoCount, mult];

    NSString *pSign = (_sessionProfit > 0) ? @"+" : @"";
    self.profitLabel.text = [NSString stringWithFormat:@"Profit: %@%@  |  W:%d  L:%d", pSign, format_chips(_sessionProfit), _winsCount, _lossesCount];
    self.profitLabel.textColor = (_sessionProfit > 0) ? [UIColor colorWithRed:0.30 green:1.0 blue:0.55 alpha:1.0]
                                : ((_sessionProfit < 0) ? [UIColor colorWithRed:1.0 green:0.35 blue:0.42 alpha:1.0] : [UIColor whiteColor]);

    double targetWin = _baseBet * 6.0;
    double stopLoss  = -_baseBet * 8.0;
    if (_sessionProfit >= targetWin) {
        self.alertBannerLabel.text = @"🔒 TINTA ATINSA — INCASEAZA PROFITUL!";
        self.alertBannerLabel.textColor = [UIColor colorWithRed:0.25 green:1.0 blue:0.50 alpha:1.0];
        self.betResBox.layer.borderColor = [UIColor colorWithRed:0.25 green:1.0 blue:0.50 alpha:1.0].CGColor;
    } else if (_sessionProfit <= stopLoss) {
        self.alertBannerLabel.text = @"🛑 STOP-LOSS — IA PAUZA / SCHIMBA MASA!";
        self.alertBannerLabel.textColor = [UIColor systemRedColor];
        self.betResBox.layer.borderColor = [UIColor systemRedColor].CGColor;
    } else {
        self.alertBannerLabel.text = [NSString stringWithFormat:@"Tinta Stop-Win: +%@ | Stop-Loss: %@", format_chips(targetWin), format_chips(stopLoss)];
        self.alertBannerLabel.textColor = [UIColor lightGrayColor];
        self.betResBox.layer.borderColor = [acc colorWithAlphaComponent:0.50].CGColor;
    }

    for (UIButton *sb in self.stratButtons) {
        BOOL sel = ((int)sb.tag == _betStrategy);
        sb.backgroundColor = sel ? [acc colorWithAlphaComponent:0.82] : [UIColor colorWithWhite:1.0 alpha:0.08];
        sb.layer.borderColor = sel ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1.0 alpha:0.18].CGColor;
    }
}

// ============================================================
//  THEME & NAVIGATION
// ============================================================

- (void)applyThemeVisuals {
    UIColor *acc = accent_for_theme(self.themeIdx);
    apply_led_theme(self.floatBar.layer, self.themeIdx, 7.5);
    apply_led_theme(self.panel.layer, self.themeIdx, 12.0);

    self.creditLabel.textColor = acc;
    self.ledLine.colors = @[
        (__bridge id)[acc colorWithAlphaComponent:0.15].CGColor,
        (__bridge id)acc.CGColor,
        (__bridge id)[acc colorWithAlphaComponent:0.15].CGColor
    ];
    self.hResBox.layer.borderColor = [acc colorWithAlphaComponent:0.45].CGColor;
    self.oResBox.layer.borderColor = [acc colorWithAlphaComponent:0.45].CGColor;

    UIView *badge = [self.panel viewWithTag:9001];
    if (badge) badge.backgroundColor = acc;
    UILabel *footer = (UILabel *)[self.panel viewWithTag:9002];
    if (footer) footer.textColor = acc;

    self.ocrSwitch.onTintColor = acc;
    self.alphaSlider.minimumTrackTintColor = acc;
    self.miniBarSwitch.onTintColor = acc;
    self.panel.alpha = self.menuAlpha;

    CGFloat bw = self.compactBar ? 74.0 : 94.0;
    CGFloat bh = self.compactBar ? 22.0 : 28.0;
    CGRect bf = self.floatBar.frame; bf.size = CGSizeMake(bw, bh);
    self.floatBar.frame = bf;
    self.floatBar.layer.cornerRadius = bh / 2.0;
    [self.floatBar setTitle:(self.compactBar ? @"danutxx" : @"danutxx VIP") forState:UIControlStateNormal];

    for (UIButton *tb in self.tabButtons) {
        BOOL sel = (tb.tag == self.activeTab);
        tb.backgroundColor = sel ? [acc colorWithAlphaComponent:0.78] : [UIColor colorWithWhite:1.0 alpha:0.07];
        tb.layer.borderColor = sel ? acc.CGColor : [UIColor colorWithWhite:1.0 alpha:0.15].CGColor;
        self.tabScrolls[tb.tag].hidden = !sel;
    }

    for (UIButton *tb in self.themeButtons) {
        BOOL sel = (tb.tag == self.themeIdx);
        UIColor *tc = accent_for_theme((int)tb.tag);
        tb.backgroundColor = sel ? [tc colorWithAlphaComponent:0.80] : [UIColor colorWithWhite:1.0 alpha:0.07];
        tb.layer.borderColor = sel ? [UIColor whiteColor].CGColor : [tc colorWithAlphaComponent:0.55].CGColor;
    }
    self.alphaLabel.text = [NSString stringWithFormat:@"Opacitate Meniu: %.0f%%", self.menuAlpha * 100.0f];

    [self updateHoldemUI];
    [self updateOmahaUI];
    [self updateBlackjackUI];
    [self updateBetUI];
}

- (void)togglePanel {    UIWindow *win = [self activeWindow];
    if (win) {
        self.panel.center = CGPointMake(win.bounds.size.width / 2.0, win.bounds.size.height / 2.0);
        [win bringSubviewToFront:self.panel];
        [win bringSubviewToFront:self.floatBar];
    }
    self.panel.hidden = !self.panel.hidden;
}

- (void)tabTapped:(UIButton *)btn { self.activeTab = (int)btn.tag; [self applyThemeVisuals]; }
- (void)themeTapped:(UIButton *)btn {
    self.themeIdx = (int)btn.tag;
    [[NSUserDefaults standardUserDefaults] setInteger:self.themeIdx forKey:@"CVIP_Theme"];
    [self applyThemeVisuals];
}
- (void)alphaChanged:(UISlider *)sl {
    self.menuAlpha = sl.value;
    [[NSUserDefaults standardUserDefaults] setFloat:self.menuAlpha forKey:@"CVIP_Alpha"];
    [self applyThemeVisuals];
}
- (void)miniBarChanged:(UISwitch *)sw {
    self.compactBar = sw.isOn ? 1 : 0;
    [[NSUserDefaults standardUserDefaults] setBool:(self.compactBar != 0) forKey:@"CVIP_MiniBar"];
    [self applyThemeVisuals];
}

- (void)handleGenericPan:(UIPanGestureRecognizer *)pan {
    UIView *v = pan.view;
    UIView *sv = v.superview;
    if (!v || !sv) return;
    CGPoint t = [pan translationInView:sv];
    CGPoint c = CGPointMake(v.center.x + t.x, v.center.y + t.y);
    CGFloat hw = v.bounds.size.width / 2.0;
    CGFloat hh = v.bounds.size.height / 2.0;
    if (c.x < hw) c.x = hw;
    if (c.x > sv.bounds.size.width - hw) c.x = sv.bounds.size.width - hw;
    if (c.y < hh) c.y = hh;
    if (c.y > sv.bounds.size.height - hh) c.y = sv.bounds.size.height - hh;
    v.center = c;
    [pan setTranslation:CGPointZero inView:sv];
}

@end

__attribute__((constructor))
static void init_casino_vip(void) {
    [[NSNotificationCenter defaultCenter] addObserverForName:UIApplicationDidBecomeActiveNotification
                                                      object:nil
                                                       queue:[NSOperationQueue mainQueue]
                                                  usingBlock:^(NSNotification *note) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.5 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            [[CasinoVIPMenu shared] attachToWindow];
        });
    }];
}
