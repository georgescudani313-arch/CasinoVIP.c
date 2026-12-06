#import <UIKit/UIKit.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

// ============================================================
//  DANUTXX CASINO VIP — POKER MONTE CARLO + BLACKJACK ENGINE
// ============================================================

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
    // Chinta mica A-2-3-4-5
    if ((mask & 0x100F) == 0x100F) return 3;
    return -1;
}

// Evaluare rapida si exacta pentru 2..7 carti (Texas Hold'em)
// Card: 0..51 -> rank = c % 13 (0=2 .. 12=A), suit = c / 13 (0..3)
static uint32_t eval_poker_hand(const int *cards, int n) {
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

    // 8: Chinta de Culoare / Royala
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

    // 7: Careu (Four of a Kind)
    if (quad >= 0) {
        int k = 0;
        for (int r = 12; r >= 0; r--) {
            if (rc[r] > 0 && r != quad) { k = r; break; }
        }
        return (7u << 20) | ((uint32_t)quad << 16) | ((uint32_t)k << 12);
    }

    // 6: Full House
    if (trip1 >= 0 && (trip2 >= 0 || pair1 >= 0)) {
        int p = (trip2 > pair1) ? trip2 : pair1;
        return (6u << 20) | ((uint32_t)trip1 << 16) | ((uint32_t)p << 12);
    }

    // 5: Culoare (Flush)
    if (flushSuit >= 0) {
        uint16_t fm = sm[flushSuit];
        uint32_t score = (5u << 20);
        int shift = 16;
        for (int r = 12; r >= 0 && shift >= 0; r--) {
            if (fm & (1u << r)) {
                score |= ((uint32_t)r << shift);
                shift -= 4;
            }
        }
        return score;
    }

    // 4: Chinta (Straight)
    int st = find_straight_high(rm);
    if (st >= 0) return (4u << 20) | ((uint32_t)st << 16);

    // 3: Trei de un fel (Set / Trips)
    if (trip1 >= 0) {
        uint32_t score = (3u << 20) | ((uint32_t)trip1 << 16);
        int shift = 12;
        for (int r = 12; r >= 0 && shift >= 8; r--) {
            if (rc[r] > 0 && r != trip1) {
                score |= ((uint32_t)r << shift);
                shift -= 4;
            }
        }
        return score;
    }

    // 2: Doua Perechi
    if (pair1 >= 0 && pair2 >= 0) {
        int k = 0;
        for (int r = 12; r >= 0; r--) {
            if (rc[r] > 0 && r != pair1 && r != pair2) { k = r; break; }
        }
        return (2u << 20) | ((uint32_t)pair1 << 16) | ((uint32_t)pair2 << 12) | ((uint32_t)k << 8);
    }

    // 1: O Pereche
    if (pair1 >= 0) {
        uint32_t score = (1u << 20) | ((uint32_t)pair1 << 16);
        int shift = 12;
        for (int r = 12; r >= 0 && shift >= 4; r--) {
            if (rc[r] > 0 && r != pair1) {
                score |= ((uint32_t)r << shift);
                shift -= 4;
            }
        }
        return score;
    }

    // 0: Carte Mare (High Card)
    uint32_t score = 0;
    int shift = 16;
    for (int r = 12; r >= 0 && shift >= 0; r--) {
        if (rc[r] > 0) {
            score |= ((uint32_t)r << shift);
            shift -= 4;
        }
    }
    return score;
}

static NSString *hand_name_from_score(uint32_t score) {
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
    static NSString *ranks[13] = {@"2",@"3",@"4",@"5",@"6",@"7",@"8",@"9",@"T",@"J",@"Q",@"K",@"A"};
    static NSString *suits[4]  = {@"♠",@"♥",@"♦",@"♣"};
    return [NSString stringWithFormat:@"%@%@", ranks[c % 13], suits[c / 13]];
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
//  OVERLAY CONTROLLER — POKER + BLACKJACK + VIP
// ============================================================

@interface CasinoVIPMenu : NSObject {
    int _cards[7];        // 0,1 = Hole | 2,3,4,5,6 = Board (-1 = gol)
    int _activeSlot;      // 0..6
    int _pendingRank;     // 0..12 sau -1
    int _opponents;       // 1..8
    int _simGen;

    int _bjDealer;        // 2..11 (11 = A)
    int _bjMode;          // 0=Hard, 1=Soft, 2=Pereche
    int _bjPlayerVal;     // Hard: 8..17 | Soft: 13..20 | Pair: 2..11
    int _hiLoCount;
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

// Poker UI
@property (nonatomic, strong) NSMutableArray<UIButton *> *slotButtons;
@property (nonatomic, strong) NSMutableArray<UIButton *> *rankButtons;
@property (nonatomic, strong) NSMutableArray<UIButton *> *suitButtons;
@property (nonatomic, strong) UILabel *oppLabel;
@property (nonatomic, strong) UIView *pokerResBox;
@property (nonatomic, strong) UILabel *pokerHandLabel;
@property (nonatomic, strong) UILabel *pokerWinLabel;
@property (nonatomic, strong) UIView *equityBarFill;
@property (nonatomic, strong) UILabel *pokerActionLabel;
@property (nonatomic, strong) UILabel *pokerOddsLabel;

// Blackjack UI
@property (nonatomic, strong) NSMutableArray<UIButton *> *bjDealerBtns;
@property (nonatomic, strong) NSMutableArray<UIButton *> *bjModeBtns;
@property (nonatomic, strong) NSMutableArray<UIButton *> *bjPlayerBtns;
@property (nonatomic, strong) UIView *bjResBox;
@property (nonatomic, strong) UILabel *bjActionLabel;
@property (nonatomic, strong) UILabel *bjSubLabel;
@property (nonatomic, strong) UILabel *hiLoLabel;

// VIP UI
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
        for (int i = 0; i < 7; i++) _cards[i] = -1;
        _activeSlot = 0;
        _pendingRank = -1;
        _opponents = 2;
        _simGen = 0;

        _bjDealer = 10;
        _bjMode = 0;
        _bjPlayerVal = 16;
        _hiLoCount = 0;

        self.themeIdx = 0;
        self.menuAlpha = 0.95f;
        self.compactBar = 1;
        self.activeTab = 0;

        self.tabButtons   = [NSMutableArray array];
        self.tabScrolls   = [NSMutableArray array];
        self.slotButtons  = [NSMutableArray array];
        self.rankButtons  = [NSMutableArray array];
        self.suitButtons  = [NSMutableArray array];
        self.bjDealerBtns = [NSMutableArray array];
        self.bjModeBtns   = [NSMutableArray array];
        self.bjPlayerBtns = [NSMutableArray array];
        self.themeButtons = [NSMutableArray array];

        NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
        if ([ud objectForKey:@"CVIP_Theme"])   self.themeIdx   = (int)[ud integerForKey:@"CVIP_Theme"];
        if ([ud objectForKey:@"CVIP_Alpha"])   self.menuAlpha  = [ud floatForKey:@"CVIP_Alpha"];
        if ([ud objectForKey:@"CVIP_MiniBar"]) self.compactBar = [ud boolForKey:@"CVIP_MiniBar"] ? 1 : 0;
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

- (void)attachToWindow {
    UIWindow *win = [self activeWindow];
    if (!win) return;

    if (!self.floatBar) {
        // Bara plutitoare compacta
        self.floatBar = [UIButton buttonWithType:UIButtonTypeCustom];
        self.floatBar.frame = CGRectMake(16, 78, 82, 24);
        self.floatBar.layer.cornerRadius = 12;
        self.floatBar.backgroundColor = [UIColor colorWithRed:0.06 green:0.03 blue:0.11 alpha:0.93];
        self.floatBar.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
        [self.floatBar setTitle:@"danutxx" forState:UIControlStateNormal];
        [self.floatBar setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        [self.floatBar addTarget:self action:@selector(togglePanel) forControlEvents:UIControlEventTouchUpInside];

        UIPanGestureRecognizer *pan = [[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(handlePan:)];
        [self.floatBar addGestureRecognizer:pan];

        // Panou principal compact
        CGFloat panelW = 276.0;
        CGFloat panelH = 292.0;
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
        UILabel *badge = [self makeLabel:CGRectMake(83, 8, 52, 14) text:@"CASINO" size:9 bold:YES color:[UIColor blackColor]];
        badge.textAlignment = NSTextAlignmentCenter;
        badge.layer.cornerRadius = 4;
        badge.clipsToBounds = YES;
        badge.tag = 9001;
        [inner addSubview:badge];

        self.creditLabel = [self makeLabel:CGRectMake(12, 23, 215, 13) text:@"made by danutxx • Poker & BJ VIP" size:9.5 bold:YES color:[UIColor whiteColor]];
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

        // 3 Tab-uri: POKER | BLACKJACK | VIP
        NSArray *tNames = @[@"POKER", @"BLACKJACK", @"VIP"];
        CGFloat tabPad = 10.0, tabGap = 6.0;
        CGFloat tabW = (panelW - tabPad * 2 - tabGap * 2) / 3.0;
        for (NSInteger i = 0; i < 3; i++) {
            UIButton *tb = [UIButton buttonWithType:UIButtonTypeCustom];
            tb.frame = CGRectMake(tabPad + i * (tabW + tabGap), 44, tabW, 24);
            tb.layer.cornerRadius = 7;
            tb.layer.borderWidth = 1.0;
            tb.tag = i;
            [tb setTitle:tNames[i] forState:UIControlStateNormal];
            [tb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            tb.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
            [tb addTarget:self action:@selector(tabTapped:) forControlEvents:UIControlEventTouchUpInside];
            [inner addSubview:tb];
            [self.tabButtons addObject:tb];
        }

        CGRect scRect = CGRectMake(0, 72, panelW, panelH - 72);
        for (NSInteger i = 0; i < 3; i++) {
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
        CGFloat fullW = panelW - pad * 2; // 256.0

        // ==================== TAB 0: POKER ====================
        UIScrollView *sPoker = self.tabScrolls[0];
        CGFloat y = 5.0;

        [sPoker addSubview:[self makeLabel:CGRectMake(pad, y, 76, 12) text:@"MANA TA" size:9 bold:YES color:[UIColor lightGrayColor]]];
        [sPoker addSubview:[self makeLabel:CGRectMake(pad + 83, y, 170, 12) text:@"MASA (FLOP • TURN • RIVER)" size:9 bold:YES color:[UIColor lightGrayColor]]];
        y += 14.0;

        // 7 sloturi carti (2 mana + 5 masa)
        CGFloat sx = pad;
        for (int i = 0; i < 7; i++) {
            CGFloat w = (i < 2) ? 36.0 : 33.0;
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(sx, y, w, 28);
            sb.layer.cornerRadius = 6;
            sb.layer.borderWidth = 1.2;
            sb.tag = i;
            sb.titleLabel.font = [UIFont boldSystemFontOfSize:12];
            [sb setTitle:(i < 2 ? @"?" : @"-") forState:UIControlStateNormal];
            [sb addTarget:self action:@selector(slotTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sPoker addSubview:sb];
            [self.slotButtons addObject:sb];
            sx += w + ((i == 1) ? 8.0 : 2.5);
        }
        y += 34.0;

        // Rezultat Live Poker
        self.pokerResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 82)];
        self.pokerResBox.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.06];
        self.pokerResBox.layer.cornerRadius = 9;
        self.pokerResBox.layer.borderWidth = 1.0;
        [sPoker addSubview:self.pokerResBox];

        self.pokerHandLabel = [self makeLabel:CGRectMake(8, 5, fullW - 16, 15) text:@"Alege cele 2 carti ale tale" size:10.5 bold:YES color:[UIColor lightGrayColor]];
        [self.pokerResBox addSubview:self.pokerHandLabel];

        self.pokerWinLabel = [self makeLabel:CGRectMake(8, 21, fullW - 16, 18) text:@"WIN: --%  |  EGAL: --%" size:12.5 bold:YES color:[UIColor whiteColor]];
        [self.pokerResBox addSubview:self.pokerWinLabel];

        UIView *eqBg = [[UIView alloc] initWithFrame:CGRectMake(8, 41, fullW - 16, 7)];
        eqBg.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.12];
        eqBg.layer.cornerRadius = 3.5;
        eqBg.clipsToBounds = YES;
        [self.pokerResBox addSubview:eqBg];

        self.equityBarFill = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 2, 7)];
        self.equityBarFill.layer.cornerRadius = 3.5;
        [eqBg addSubview:self.equityBarFill];

        self.pokerActionLabel = [self makeLabel:CGRectMake(8, 51, fullW - 16, 14) text:@"SFAT: Astept cartile..." size:10.5 bold:YES color:[UIColor whiteColor]];
        [self.pokerResBox addSubview:self.pokerActionLabel];

        self.pokerOddsLabel = [self makeLabel:CGRectMake(8, 65, fullW - 16, 13) text:@"Pot Odds: --" size:9.5 bold:NO color:[UIColor lightGrayColor]];
        [self.pokerResBox addSubview:self.pokerOddsLabel];
        y += 88.0;

        // Adversari + Mana Noua
        self.oppLabel = [self makeLabel:CGRectMake(pad, y, 88, 24) text:@"Adversari: 2" size:11 bold:YES color:[UIColor whiteColor]];
        [sPoker addSubview:self.oppLabel];

        UIButton *oppMinus = [UIButton buttonWithType:UIButtonTypeSystem];
        oppMinus.frame = CGRectMake(pad + 86, y, 26, 24);
        oppMinus.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.12];
        oppMinus.layer.cornerRadius = 6;
        [oppMinus setTitle:@"−" forState:UIControlStateNormal];
        [oppMinus setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        oppMinus.titleLabel.font = [UIFont boldSystemFontOfSize:14];
        [oppMinus addTarget:self action:@selector(oppMinusTapped) forControlEvents:UIControlEventTouchUpInside];
        [sPoker addSubview:oppMinus];

        UIButton *oppPlus = [UIButton buttonWithType:UIButtonTypeSystem];
        oppPlus.frame = CGRectMake(pad + 116, y, 26, 24);
        oppPlus.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.12];
        oppPlus.layer.cornerRadius = 6;
        [oppPlus setTitle:@"+" forState:UIControlStateNormal];
        [oppPlus setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        oppPlus.titleLabel.font = [UIFont boldSystemFontOfSize:14];
        [oppPlus addTarget:self action:@selector(oppPlusTapped) forControlEvents:UIControlEventTouchUpInside];
        [sPoker addSubview:oppPlus];

        UIButton *clearHandBtn = [UIButton buttonWithType:UIButtonTypeSystem];
        clearHandBtn.frame = CGRectMake(pad + 148, y, fullW - 148, 24);
        clearHandBtn.backgroundColor = [UIColor colorWithRed:0.85 green:0.14 blue:0.32 alpha:0.45];
        clearHandBtn.layer.cornerRadius = 6;
        clearHandBtn.layer.borderWidth = 1.0;
        clearHandBtn.layer.borderColor = [UIColor systemRedColor].CGColor;
        [clearHandBtn setTitle:@"MANA NOUA" forState:UIControlStateNormal];
        [clearHandBtn setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        clearHandBtn.titleLabel.font = [UIFont boldSystemFontOfSize:10];
        [clearHandBtn addTarget:self action:@selector(clearPokerTapped) forControlEvents:UIControlEventTouchUpInside];
        [sPoker addSubview:clearHandBtn];
        y += 30.0;

        // Tastatura rapida Carti: 1) Valoare (Rank), 2) Simbol (Suit)
        [sPoker addSubview:[self makeLabel:CGRectMake(pad, y, fullW, 13) text:@"1) Alege Valoarea  →  2) Alege Simbolul:" size:9.5 bold:YES color:[UIColor lightGrayColor]]];
        y += 15.0;

        NSArray *rankTitles = @[@"A",@"K",@"Q",@"J",@"10",@"9",@"8", @"7",@"6",@"5",@"4",@"3",@"2",@"⌫"];
        int rankVals[14]    = { 12,  11,  10,   9,    8,   7,   6,    5,   4,   3,   2,   1,   0,  -2 };
        CGFloat rGap = 3.5;
        CGFloat rW = (fullW - rGap * 6) / 7.0;
        for (int i = 0; i < 14; i++) {
            int row = i / 7, col = i % 7;
            UIButton *rb = [UIButton buttonWithType:UIButtonTypeCustom];
            rb.frame = CGRectMake(pad + col * (rW + rGap), y + row * 29.0, rW, 25);
            rb.layer.cornerRadius = 6;
            rb.layer.borderWidth = 1.0;
            rb.tag = rankVals[i];
            [rb setTitle:rankTitles[i] forState:UIControlStateNormal];
            [rb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            rb.titleLabel.font = [UIFont boldSystemFontOfSize:11];
            [rb addTarget:self action:@selector(rankTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sPoker addSubview:rb];
            [self.rankButtons addObject:rb];
        }
        y += 60.0;

        NSArray *suitTitles = @[@"♠ Pica", @"♥ Inima", @"♦ Romb", @"♣ Trefla"];
        CGFloat suGap = 5.0, suW = (fullW - suGap * 3) / 4.0;
        for (int s = 0; s < 4; s++) {
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(pad + s * (suW + suGap), y, suW, 28);
            sb.layer.cornerRadius = 7;
            sb.layer.borderWidth = 1.0;
            sb.tag = s;
            [sb setTitle:suitTitles[s] forState:UIControlStateNormal];
            UIColor *sc = (s == 1 || s == 2) ? [UIColor colorWithRed:1.0 green:0.35 blue:0.42 alpha:1.0] : [UIColor whiteColor];
            [sb setTitleColor:sc forState:UIControlStateNormal];
            sb.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
            [sb addTarget:self action:@selector(suitTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sPoker addSubview:sb];
            [self.suitButtons addObject:sb];
        }
        y += 38.0;
        sPoker.contentSize = CGSizeMake(panelW, y);

        // ==================== TAB 1: BLACKJACK ====================
        UIScrollView *sBJ = self.tabScrolls[1];
        y = 5.0;

        // Rezultat Blackjack sus
        self.bjResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 52)];
        self.bjResBox.layer.cornerRadius = 9;
        self.bjResBox.layer.borderWidth = 1.2;
        [sBJ addSubview:self.bjResBox];

        self.bjActionLabel = [self makeLabel:CGRectMake(8, 5, fullW - 16, 24) text:@"HIT" size:18 bold:YES color:[UIColor whiteColor]];
        self.bjActionLabel.textAlignment = NSTextAlignmentCenter;
        [self.bjResBox addSubview:self.bjActionLabel];

        self.bjSubLabel = [self makeLabel:CGRectMake(8, 30, fullW - 16, 16) text:@"" size:10 bold:YES color:[UIColor colorWithWhite:0.9 alpha:1.0]];
        self.bjSubLabel.textAlignment = NSTextAlignmentCenter;
        [self.bjResBox addSubview:self.bjSubLabel];
        y += 58.0;

        // Cartea Dealerului
        [sBJ addSubview:[self makeLabel:CGRectMake(pad, y, fullW, 13) text:@"CARTEA DEALERULUI:" size:9.5 bold:YES color:[UIColor lightGrayColor]]];
        y += 15.0;

        NSArray *dNames = @[@"2",@"3",@"4",@"5",@"6",@"7",@"8",@"9",@"10",@"A"];
        int dVals[10]   = { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
        CGFloat dGap = 4.0, dW = (fullW - dGap * 4) / 5.0;
        for (int i = 0; i < 10; i++) {
            int row = i / 5, col = i % 5;
            UIButton *db = [UIButton buttonWithType:UIButtonTypeCustom];
            db.frame = CGRectMake(pad + col * (dW + dGap), y + row * 28.0, dW, 24);
            db.layer.cornerRadius = 6;
            db.layer.borderWidth = 1.0;
            db.tag = dVals[i];
            [db setTitle:dNames[i] forState:UIControlStateNormal];
            [db setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            db.titleLabel.font = [UIFont boldSystemFontOfSize:11];
            [db addTarget:self action:@selector(bjDealerTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:db];
            [self.bjDealerBtns addObject:db];
        }
        y += 60.0;

        // Tip Mana (Hard / Soft / Pereche)
        [sBJ addSubview:[self makeLabel:CGRectMake(pad, y, fullW, 13) text:@"MANA TA:" size:9.5 bold:YES color:[UIColor lightGrayColor]]];
        y += 15.0;

        NSArray *mNames = @[@"HARD", @"SOFT (cu As)", @"PERECHE"];
        CGFloat mGap = 5.0, mW = (fullW - mGap * 2) / 3.0;
        for (int i = 0; i < 3; i++) {
            UIButton *mb = [UIButton buttonWithType:UIButtonTypeCustom];
            mb.frame = CGRectMake(pad + i * (mW + mGap), y, mW, 24);
            mb.layer.cornerRadius = 6;
            mb.layer.borderWidth = 1.0;
            mb.tag = i;
            [mb setTitle:mNames[i] forState:UIControlStateNormal];
            [mb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            mb.titleLabel.font = [UIFont boldSystemFontOfSize:10];
            [mb addTarget:self action:@selector(bjModeTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:mb];
            [self.bjModeBtns addObject:mb];
        }
        y += 29.0;

        // 10 butoane dinamice pt mana jucatorului
        for (int i = 0; i < 10; i++) {
            int row = i / 5, col = i % 5;
            UIButton *pb = [UIButton buttonWithType:UIButtonTypeCustom];
            pb.frame = CGRectMake(pad + col * (dW + dGap), y + row * 28.0, dW, 24);
            pb.layer.cornerRadius = 6;
            pb.layer.borderWidth = 1.0;
            pb.tag = i;
            [pb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            pb.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
            [pb addTarget:self action:@selector(bjPlayerTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:pb];
            [self.bjPlayerBtns addObject:pb];
        }
        y += 62.0;

        // Mini Hi-Lo Card Counter
        self.hiLoLabel = [self makeLabel:CGRectMake(pad, y, fullW, 15) text:@"Hi-Lo Count: 0 (Neutru)" size:10.5 bold:YES color:[UIColor lightGrayColor]];
        [sBJ addSubview:self.hiLoLabel];
        y += 18.0;

        NSArray *hlTitles = @[@"2-6 (+1)", @"7-9 (0)", @"10-A (-1)", @"Reset"];
        int hlTags[4]     = { 1, 0, -1, 99 };
        CGFloat hlW = (fullW - 12.0) / 4.0;
        for (int i = 0; i < 4; i++) {
            UIButton *hb = [UIButton buttonWithType:UIButtonTypeSystem];
            hb.frame = CGRectMake(pad + i * (hlW + 4.0), y, hlW, 25);
            hb.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.10];
            hb.layer.cornerRadius = 6;
            hb.tag = hlTags[i];
            [hb setTitle:hlTitles[i] forState:UIControlStateNormal];
            [hb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            hb.titleLabel.font = [UIFont boldSystemFontOfSize:9.5];
            [hb addTarget:self action:@selector(hiLoTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:hb];
        }
        y += 34.0;
        sBJ.contentSize = CGSizeMake(panelW, y);

        // ==================== TAB 2: VIP SETARI ====================
        UIScrollView *sVip = self.tabScrolls[2];
        y = 8.0;

        [sVip addSubview:[self makeLabel:CGRectMake(pad, y, fullW, 16) text:@"Culoare LED Neon:" size:11.5 bold:YES color:[UIColor whiteColor]]];
        y += 20.0;

        NSArray *thNames = @[@"Mov VIP", @"RGB Neon", @"Rosu", @"Cyan", @"Auriu"];
        CGFloat thW = (fullW - 8.0) / 3.0;
        for (int i = 0; i < 5; i++) {
            int row = i / 3, col = i % 3;
            UIButton *tb = [UIButton buttonWithType:UIButtonTypeCustom];
            tb.frame = CGRectMake(pad + col * (thW + 4.0), y + row * 31.0, thW, 26);
            tb.layer.cornerRadius = 7;
            tb.layer.borderWidth = 1.0;
            tb.tag = i;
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
        self.alphaSlider.minimumValue = 0.50f;
        self.alphaSlider.maximumValue = 1.00f;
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

        UILabel *footer = [self makeLabel:CGRectMake(pad, y, fullW, 20) text:@"★ CASINO VIP • made by danutxx ★" size:10.5 bold:YES color:[UIColor whiteColor]];
        footer.textAlignment = NSTextAlignmentCenter;
        footer.tag = 9002;
        [sVip addSubview:footer];
        y += 28.0;
        sVip.contentSize = CGSizeMake(panelW, y);

        [self applyThemeVisuals];
        [self updatePokerUI];
        [self updateBlackjackUI];
    }

    if (self.floatBar.superview != win) {
        [win addSubview:self.floatBar];
        [win addSubview:self.panel];
    }
    [win bringSubviewToFront:self.floatBar];
    [win bringSubviewToFront:self.panel];
}

// ============================================================
//  POKER LOGIC & MONTE CARLO SIMULATION
// ============================================================

- (BOOL)isCardUsed:(int)c excludingSlot:(int)ex {
    for (int i = 0; i < 7; i++) {
        if (i != ex && _cards[i] == c) return YES;
    }
    return NO;
}

- (void)slotTapped:(UIButton *)btn {
    int idx = (int)btn.tag;
    if (_activeSlot == idx && _cards[idx] >= 0) {
        // Al doilea tap pe slotul activ il goleste
        _cards[idx] = -1;
        [self updatePokerUI];
        [self runPokerSimulation];
        return;
    }
    _activeSlot = idx;
    _pendingRank = -1;
    [self updatePokerUI];
}

- (void)rankTapped:(UIButton *)btn {
    int r = (int)btn.tag;
    if (r == -2) {
        // Backspace / Sterge slotul curent
        if (_cards[_activeSlot] >= 0) {
            _cards[_activeSlot] = -1;
        } else if (_activeSlot > 0) {
            _activeSlot--;
            _cards[_activeSlot] = -1;
        }
        _pendingRank = -1;
        [self updatePokerUI];
        [self runPokerSimulation];
        return;
    }
    _pendingRank = r;
    [self updatePokerUI];
}

- (void)suitTapped:(UIButton *)btn {
    if (_pendingRank < 0) return;
    int suit = (int)btn.tag;
    int card = suit * 13 + _pendingRank;
    if ([self isCardUsed:card excludingSlot:_activeSlot]) {
        return; // Carte deja selectata
    }
    _cards[_activeSlot] = card;
    _pendingRank = -1;

    // Avanseaza automat la urmatorul slot gol
    for (int step = 1; step <= 7; step++) {
        int nxt = (_activeSlot + step) % 7;
        if (_cards[nxt] < 0) { _activeSlot = nxt; break; }
    }
    [self updatePokerUI];
    [self runPokerSimulation];
}

- (void)oppMinusTapped {
    if (_opponents > 1) { _opponents--; [self updatePokerUI]; [self runPokerSimulation]; }
}
- (void)oppPlusTapped {
    if (_opponents < 8) { _opponents++; [self updatePokerUI]; [self runPokerSimulation]; }
}

- (void)clearPokerTapped {
    for (int i = 0; i < 7; i++) _cards[i] = -1;
    _activeSlot = 0;
    _pendingRank = -1;
    _simGen++;
    [self updatePokerUI];
}

- (void)updatePokerUI {
    UIColor *acc = accent_for_theme(self.themeIdx);
    self.oppLabel.text = [NSString stringWithFormat:@"Adversari: %d", _opponents];

    for (int i = 0; i < 7; i++) {
        UIButton *sb = self.slotButtons[i];
        int c = _cards[i];
        BOOL active = (i == _activeSlot);
        if (c >= 0) {
            int suit = c / 13;
            [sb setTitle:card_str(c) forState:UIControlStateNormal];
            UIColor *tc = (suit == 1 || suit == 2) ? [UIColor colorWithRed:1.0 green:0.35 blue:0.42 alpha:1.0] : [UIColor whiteColor];
            [sb setTitleColor:tc forState:UIControlStateNormal];
            sb.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.15];
        } else {
            [sb setTitle:(i < 2 ? @"?" : @"-") forState:UIControlStateNormal];
            [sb setTitleColor:[UIColor grayColor] forState:UIControlStateNormal];
            sb.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.05];
        }
        sb.layer.borderColor = active ? acc.CGColor : [UIColor colorWithWhite:1.0 alpha:0.20].CGColor;
        sb.layer.borderWidth = active ? 2.0 : 1.0;
    }

    for (UIButton *rb in self.rankButtons) {
        BOOL sel = ((int)rb.tag == _pendingRank && _pendingRank >= 0);
        rb.backgroundColor = sel ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1.0 alpha:0.09];
        rb.layer.borderColor = sel ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1.0 alpha:0.18].CGColor;
    }

    for (UIButton *sb in self.suitButtons) {
        int suit = (int)sb.tag;
        BOOL used = (_pendingRank >= 0) && [self isCardUsed:(suit * 13 + _pendingRank) excludingSlot:_activeSlot];
        sb.alpha = (_pendingRank < 0) ? 0.55 : (used ? 0.25 : 1.0);
        sb.backgroundColor = (_pendingRank >= 0 && !used) ? [acc colorWithAlphaComponent:0.30] : [UIColor colorWithWhite:1.0 alpha:0.07];
        sb.layer.borderColor = (_pendingRank >= 0 && !used) ? acc.CGColor : [UIColor colorWithWhite:1.0 alpha:0.16].CGColor;
    }

    if (_cards[0] < 0 || _cards[1] < 0) {
        self.pokerHandLabel.text = @"Alege cele 2 carti ale tale";
        self.pokerWinLabel.text  = @"WIN: --%  |  EGAL: --%";
        self.pokerActionLabel.text = @"SFAT: Selecteaza mana ta";
        self.pokerActionLabel.textColor = [UIColor lightGrayColor];
        self.pokerOddsLabel.text = @"Pot Odds: --";
        CGRect f = self.equityBarFill.frame; f.size.width = 2.0; self.equityBarFill.frame = f;
    }
}

- (void)runPokerSimulation {
    if (_cards[0] < 0 || _cards[1] < 0) return;

    int h0 = _cards[0], h1 = _cards[1];
    int board[5];
    int bCount = 0;
    uint64_t usedMask = (1ULL << h0) | (1ULL << h1);
    for (int i = 2; i < 7; i++) {
        if (_cards[i] >= 0) {
            board[bCount++] = _cards[i];
            usedMask |= (1ULL << _cards[i]);
        }
    }

    int curCards[7];
    curCards[0] = h0; curCards[1] = h1;
    for (int i = 0; i < bCount; i++) curCards[2 + i] = board[i];
    uint32_t curScore = eval_poker_hand(curCards, 2 + bCount);
    NSString *curName = hand_name_from_score(curScore);

    int opps = _opponents;
    int gen = ++_simGen;
    self.pokerHandLabel.text = [NSString stringWithFormat:@"Acum: %@ (calculez...)", curName];

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        int deck[52];
        int dSize = 0;
        for (int c = 0; c < 52; c++) {
            if (!(usedMask & (1ULL << c))) deck[dSize++] = c;
        }

        const int ITERS = 3000;
        int needBoard = 5 - bCount;
        int needTotal = needBoard + opps * 2;
        int wins = 0, ties = 0;
        uint32_t rng = (uint32_t)(0x9E3779B9u ^ (gen * 2654435761u) ^ (h0 << 8) ^ h1);
        if (rng == 0) rng = 0x1337BEEF;

        int simBoard[5];
        for (int i = 0; i < bCount; i++) simBoard[i] = board[i];
        int my7[7], opp7[7];
        my7[0] = h0; my7[1] = h1;

        for (int it = 0; it < ITERS; it++) {
            // Partial Fisher-Yates
            for (int k = 0; k < needTotal; k++) {
                int j = k + (int)(rng_next(&rng) % (uint32_t)(dSize - k));
                int tmp = deck[k]; deck[k] = deck[j]; deck[j] = tmp;
            }
            for (int b = 0; b < needBoard; b++) simBoard[bCount + b] = deck[b];
            for (int b = 0; b < 5; b++) { my7[2 + b] = simBoard[b]; opp7[2 + b] = simBoard[b]; }

            uint32_t myScore = eval_poker_hand(my7, 7);
            uint32_t bestOpp = 0;
            int idx = needBoard;
            for (int o = 0; o < opps; o++) {
                opp7[0] = deck[idx++];
                opp7[1] = deck[idx++];
                uint32_t os = eval_poker_hand(opp7, 7);
                if (os > bestOpp) bestOpp = os;
            }
            if (myScore > bestOpp) wins++;
            else if (myScore == bestOpp) ties++;
        }

        float winPct = ((float)wins / (float)ITERS) * 100.0f;
        float tiePct = ((float)ties / (float)ITERS) * 100.0f;
        float equity = winPct + tiePct * 0.5f;
        float fairShare = 100.0f / (float)(opps + 1);

        dispatch_async(dispatch_get_main_queue(), ^{
            if (gen != self->_simGen) return;

            self.pokerHandLabel.text = [NSString stringWithFormat:@"Mana acum: %@", curName];
            self.pokerWinLabel.text  = [NSString stringWithFormat:@"WIN: %.1f%%  |  EGAL: %.1f%%", winPct, tiePct];

            if (self.equityBarFill.superview) {
                CGFloat maxW = self.equityBarFill.superview.bounds.size.width;
                CGRect bf = self.equityBarFill.frame;
                bf.size.width = fmaxf(2.0f, maxW * (equity / 100.0f));
                self.equityBarFill.frame = bf;
            }

            if (equity >= fmaxf(58.0f, fairShare * 1.85f)) {
                self.pokerActionLabel.text = @"SFAT: RAISE MARE / ALL-IN";
                self.pokerActionLabel.textColor = [UIColor colorWithRed:0.25 green:1.0 blue:0.50 alpha:1.0];
                self.equityBarFill.backgroundColor = [UIColor colorWithRed:0.25 green:1.0 blue:0.50 alpha:1.0];
            } else if (equity >= fairShare * 1.25f) {
                self.pokerActionLabel.text = @"SFAT: RAISE / CALL PUTERNIC";
                self.pokerActionLabel.textColor = [UIColor colorWithRed:0.35 green:0.85 blue:1.0 alpha:1.0];
                self.equityBarFill.backgroundColor = [UIColor colorWithRed:0.35 green:0.85 blue:1.0 alpha:1.0];
            } else if (equity >= fairShare * 0.85f) {
                self.pokerActionLabel.text = @"SFAT: CHECK / CALL IEFTIN";
                self.pokerActionLabel.textColor = [UIColor systemYellowColor];
                self.equityBarFill.backgroundColor = [UIColor systemYellowColor];
            } else {
                self.pokerActionLabel.text = @"SFAT: FOLD (MIZA MARE)";
                self.pokerActionLabel.textColor = [UIColor colorWithRed:1.0 green:0.30 blue:0.38 alpha:1.0];
                self.equityBarFill.backgroundColor = [UIColor colorWithRed:1.0 green:0.30 blue:0.38 alpha:1.0];
            }

            float maxCallPct = equity;
            self.pokerOddsLabel.text = [NSString stringWithFormat:@"Merita Call daca miza e sub %.0f%% din pot", maxCallPct];
        });
    });
}

// ============================================================
//  BLACKJACK BASIC STRATEGY ENGINE
// ============================================================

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
}

- (void)updateBlackjackUI {
    UIColor *acc = accent_for_theme(self.themeIdx);
    int d = _bjDealer; // 2..11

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

    // Populeaza butoanele jucatorului in functie de mod
    NSArray *pTitles;
    int pVals[10];
    int pCount = 10;
    if (_bjMode == 0) {
        pTitles = @[@"≤8",@"9",@"10",@"11",@"12",@"13",@"14",@"15",@"16",@"17+"];
        int tmp[10] = {8,9,10,11,12,13,14,15,16,17};
        memcpy(pVals, tmp, sizeof(tmp));
    } else if (_bjMode == 1) {
        pTitles = @[@"A+2",@"A+3",@"A+4",@"A+5",@"A+6",@"A+7",@"A+8",@"A+9",@"",@""];
        int tmp[10] = {13,14,15,16,17,18,19,20,0,0};
        memcpy(pVals, tmp, sizeof(tmp));
        pCount = 8;
    } else {
        pTitles = @[@"2-2",@"3-3",@"4-4",@"5-5",@"6-6",@"7-7",@"8-8",@"9-9",@"10-10",@"A-A"];
        int tmp[10] = {2,3,4,5,6,7,8,9,10,11};
        memcpy(pVals, tmp, sizeof(tmp));
    }

    for (int i = 0; i < 10; i++) {
        UIButton *pb = self.bjPlayerBtns[i];
        if (i < pCount) {
            pb.hidden = NO;
            pb.tag = pVals[i];
            [pb setTitle:pTitles[i] forState:UIControlStateNormal];
            BOOL sel = (pVals[i] == _bjPlayerVal);
            pb.backgroundColor = sel ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1.0 alpha:0.08];
            pb.layer.borderColor = sel ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1.0 alpha:0.18].CGColor;
        } else {
            pb.hidden = YES;
        }
    }

    // Calcul Basic Strategy (S17, DAS)
    NSString *act = @"HIT";
    NSString *sub = @"Trage carte";
    UIColor *col = [UIColor colorWithRed:0.15 green:0.55 blue:1.0 alpha:0.85];

    int p = _bjPlayerVal;
    if (_bjMode == 2) {
        // PERECHI
        if (p == 11 || p == 8) {
            act = @"SPLIT"; sub = @"Imparte mereu Asii si Optarii";
        } else if (p == 10) {
            act = @"STAND"; sub = @"Nu sparge 20 niciodata";
        } else if (p == 9) {
            if (d == 7 || d == 10 || d == 11) { act = @"STAND"; sub = @"Ramai pe 18"; }
            else { act = @"SPLIT"; sub = @"Imparte contra dealer slab"; }
        } else if (p == 7) {
            if (d <= 7) { act = @"SPLIT"; sub = @"Imparte 7-7 vs 2..7"; }
            else { act = @"HIT"; sub = @"Trage carte (14)"; }
        } else if (p == 6) {
            if (d <= 6) { act = @"SPLIT"; sub = @"Imparte 6-6 vs 2..6"; }
            else { act = @"HIT"; sub = @"Trage carte (12)"; }
        } else if (p == 5) {
            if (d <= 9) { act = @"DOUBLE"; sub = @"Dubleaza pe 10 (nu face Split)"; }
            else { act = @"HIT"; sub = @"Trage carte (10)"; }
        } else if (p == 4) {
            if (d == 5 || d == 6) { act = @"SPLIT"; sub = @"Imparte 4-4 doar vs 5-6"; }
            else { act = @"HIT"; sub = @"Trage carte (8)"; }
        } else { // 2-2, 3-3
            if (d <= 7) { act = @"SPLIT"; sub = @"Imparte vs 2..7"; }
            else { act = @"HIT"; sub = @"Trage carte"; }
        }
    } else if (_bjMode == 1) {
        // SOFT (cu As)
        if (p >= 19) {
            act = @"STAND"; sub = @"Mana puternica, stai";
        } else if (p == 18) {
            if (d >= 3 && d <= 6) { act = @"DOUBLE"; sub = @"Dubleaza (sau Stand daca nu poti)"; }
            else if (d == 2 || d == 7 || d == 8) { act = @"STAND"; sub = @"Ramai pe Soft 18"; }
            else { act = @"HIT"; sub = @"Trage contra 9, 10 sau As"; }
        } else if (p == 17) {
            if (d >= 3 && d <= 6) { act = @"DOUBLE"; sub = @"Dubleaza vs 3..6 (altfel Hit)"; }
            else { act = @"HIT"; sub = @"Trage fara risc de bust"; }
        } else if (p == 15 || p == 16) {
            if (d >= 4 && d <= 6) { act = @"DOUBLE"; sub = @"Dubleaza vs 4..6 (altfel Hit)"; }
            else { act = @"HIT"; sub = @"Trage fara risc de bust"; }
        } else { // 13, 14
            if (d == 5 || d == 6) { act = @"DOUBLE"; sub = @"Dubleaza vs 5..6 (altfel Hit)"; }
            else { act = @"HIT"; sub = @"Trage fara risc de bust"; }
        }
    } else {
        // HARD
        if (p >= 17) {
            act = @"STAND"; sub = @"Stai mereu de la 17 in sus";
        } else if (p >= 13 && p <= 16) {
            if (d <= 6) { act = @"STAND"; sub = @"Lasa dealerul sa faca Bust"; }
            else { act = @"HIT"; sub = @"Dealer puternic, trebuie Hit"; }
        } else if (p == 12) {
            if (d >= 4 && d <= 6) { act = @"STAND"; sub = @"Stai contra 4, 5 sau 6"; }
            else { act = @"HIT"; sub = @"Trage carte (doar 10 te arde)"; }
        } else if (p == 11) {
            if (d <= 10) { act = @"DOUBLE"; sub = @"Dubleaza pe 11 vs 2..10"; }
            else { act = @"HIT"; sub = @"Hit contra As (sau Double)"; }
        } else if (p == 10) {
            if (d <= 9) { act = @"DOUBLE"; sub = @"Dubleaza pe 10 vs 2..9"; }
            else { act = @"HIT"; sub = @"Trage contra 10 sau As"; }
        } else if (p == 9) {
            if (d >= 3 && d <= 6) { act = @"DOUBLE"; sub = @"Dubleaza pe 9 vs 3..6"; }
            else { act = @"HIT"; sub = @"Trage carte"; }
        } else {
            act = @"HIT"; sub = @"Trage carte mereu";
        }
    }

    if ([act isEqualToString:@"STAND"])      col = [UIColor colorWithRed:0.12 green:0.75 blue:0.38 alpha:0.85];
    else if ([act isEqualToString:@"DOUBLE"]) col = [UIColor colorWithRed:0.90 green:0.65 blue:0.10 alpha:0.88];
    else if ([act isEqualToString:@"SPLIT"])  col = [UIColor colorWithRed:0.68 green:0.20 blue:0.98 alpha:0.88];

    self.bjResBox.backgroundColor = [col colorWithAlphaComponent:0.35];
    self.bjResBox.layer.borderColor = col.CGColor;
    self.bjActionLabel.text = act;
    self.bjSubLabel.text = sub;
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
    self.pokerResBox.layer.borderColor = [acc colorWithAlphaComponent:0.45].CGColor;

    UIView *badge = [self.panel viewWithTag:9001];
    if (badge) badge.backgroundColor = acc;
    UILabel *footer = (UILabel *)[self.panel viewWithTag:9002];
    if (footer) footer.textColor = acc;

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

    [self updatePokerUI];
    [self updateBlackjackUI];
}

- (void)togglePanel {
    UIWindow *win = [self activeWindow];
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

- (void)handlePan:(UIPanGestureRecognizer *)pan {
    UIView *sv = self.floatBar.superview;
    if (!sv) return;
    CGPoint t = [pan translationInView:sv];
    CGPoint c = CGPointMake(self.floatBar.center.x + t.x, self.floatBar.center.y + t.y);
    CGFloat hw = self.floatBar.bounds.size.width / 2.0;
    CGFloat hh = self.floatBar.bounds.size.height / 2.0;
    if (c.x < hw) c.x = hw;
    if (c.x > sv.bounds.size.width - hw) c.x = sv.bounds.size.width - hw;
    if (c.y < hh) c.y = hh;
    if (c.y > sv.bounds.size.height - hh) c.y = sv.bounds.size.height - hh;
    self.floatBar.center = c;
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
