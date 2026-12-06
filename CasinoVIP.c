#import <UIKit/UIKit.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Vision/Vision.h>
#import <ReplayKit/ReplayKit.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// ============================================================
//  DANUTXX CASINO VIP v4 — FULL-SCREEN REPLAYKIT + AI VISION
//  POKER + OMAHA + BLACKJACK + AUTO BANI/POT/MIZA
// ============================================================

typedef struct { int c[5]; } Board5;
typedef struct { int c[4]; } Hole4;
typedef struct { int card; float ux, uy, uw, uh; } DetCard;

static inline uint32_t rng_next(uint32_t *st) {
    uint32_t x = *st;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *st = x; return x;
}

static inline int find_straight_high(uint16_t m) {
    for (int h = 12; h >= 4; h--) {
        uint16_t p = (uint16_t)(0x1F << (h - 4));
        if ((m & p) == p) return h;
    }
    if ((m & 0x100F) == 0x100F) return 3;
    return -1;
}

static uint32_t eval_holdem(const int *cards, int n) {
    uint8_t rc[13] = {0}, sc[4] = {0};
    uint16_t sm[4] = {0}, rm = 0;
    for (int i = 0; i < n; i++) {
        int r = cards[i] % 13, s = cards[i] / 13;
        rc[r]++; sc[s]++;
        sm[s] |= (uint16_t)(1u << r);
        rm    |= (uint16_t)(1u << r);
    }
    int fs = -1;
    for (int s = 0; s < 4; s++) if (sc[s] >= 5) { fs = s; break; }
    if (fs >= 0) {
        int sf = find_straight_high(sm[fs]);
        if (sf >= 0) return (8u << 20) | ((uint32_t)sf << 16);
    }
    int q = -1, t1 = -1, t2 = -1, p1 = -1, p2 = -1;
    for (int r = 12; r >= 0; r--) {
        if (rc[r] == 4) { if (q < 0) q = r; }
        else if (rc[r] == 3) { if (t1 < 0) t1 = r; else if (t2 < 0) t2 = r; }
        else if (rc[r] == 2) { if (p1 < 0) p1 = r; else if (p2 < 0) p2 = r; }
    }
    if (q >= 0) {
        int k = 0; for (int r = 12; r >= 0; r--) if (rc[r] > 0 && r != q) { k = r; break; }
        return (7u << 20) | ((uint32_t)q << 16) | ((uint32_t)k << 12);
    }
    if (t1 >= 0 && (t2 >= 0 || p1 >= 0)) {
        return (6u << 20) | ((uint32_t)t1 << 16) | ((uint32_t)(t2 > p1 ? t2 : p1) << 12);
    }
    if (fs >= 0) {
        uint32_t scv = (5u << 20); int sh = 16;
        for (int r = 12; r >= 0 && sh >= 0; r--) if (sm[fs] & (1u << r)) { scv |= ((uint32_t)r << sh); sh -= 4; }
        return scv;
    }
    int st = find_straight_high(rm);
    if (st >= 0) return (4u << 20) | ((uint32_t)st << 16);
    if (t1 >= 0) {
        uint32_t scv = (3u << 20) | ((uint32_t)t1 << 16); int sh = 12;
        for (int r = 12; r >= 0 && sh >= 8; r--) if (rc[r] > 0 && r != t1) { scv |= ((uint32_t)r << sh); sh -= 4; }
        return scv;
    }
    if (p1 >= 0 && p2 >= 0) {
        int k = 0; for (int r = 12; r >= 0; r--) if (rc[r] > 0 && r != p1 && r != p2) { k = r; break; }
        return (2u << 20) | ((uint32_t)p1 << 16) | ((uint32_t)p2 << 12) | ((uint32_t)k << 8);
    }
    if (p1 >= 0) {
        uint32_t scv = (1u << 20) | ((uint32_t)p1 << 16); int sh = 12;
        for (int r = 12; r >= 0 && sh >= 4; r--) if (rc[r] > 0 && r != p1) { scv |= ((uint32_t)r << sh); sh -= 4; }
        return scv;
    }
    uint32_t scv = 0; int sh = 16;
    for (int r = 12; r >= 0 && sh >= 0; r--) if (rc[r] > 0) { scv |= ((uint32_t)r << sh); sh -= 4; }
    return scv;
}

static inline uint32_t eval_5(int c0, int c1, int c2, int c3, int c4) {
    int r0 = c0 % 13, r1 = c1 % 13, r2 = c2 % 13, r3 = c3 % 13, r4 = c4 % 13;
    uint16_t rm = (uint16_t)((1u << r0) | (1u << r1) | (1u << r2) | (1u << r3) | (1u << r4));
    if (__builtin_popcount((unsigned int)rm) == 5) {
        int s0 = c0 / 13;
        int fl = (s0 == c1 / 13 && s0 == c2 / 13 && s0 == c3 / 13 && s0 == c4 / 13);
        int st = find_straight_high(rm);
        if (st >= 0) return (fl ? (8u << 20) : (4u << 20)) | ((uint32_t)st << 16);
        return fl ? ((5u << 20) | (uint32_t)rm) : (uint32_t)rm;
    }
    uint8_t rc[13] = {0};
    rc[r0]++; rc[r1]++; rc[r2]++; rc[r3]++; rc[r4]++;
    int q = -1, t = -1, p1 = -1, p2 = -1;
    for (int r = 12; r >= 0; r--) {
        if (rc[r] == 4) q = r; else if (rc[r] == 3) t = r;
        else if (rc[r] == 2) { if (p1 < 0) p1 = r; else p2 = r; }
    }
    if (q >= 0) { int k = 0; for (int r = 12; r >= 0; r--) if (rc[r] == 1) { k = r; break; } return (7u << 20) | ((uint32_t)q << 16) | ((uint32_t)k << 12); }
    if (t >= 0 && p1 >= 0) return (6u << 20) | ((uint32_t)t << 16) | ((uint32_t)p1 << 12);
    if (t >= 0) {
        uint32_t sc = (3u << 20) | ((uint32_t)t << 16); int sh = 12;
        for (int r = 12; r >= 0 && sh >= 8; r--) if (rc[r] == 1) { sc |= ((uint32_t)r << sh); sh -= 4; }
        return sc;
    }
    if (p1 >= 0 && p2 >= 0) {
        int k = 0; for (int r = 12; r >= 0; r--) if (rc[r] == 1) { k = r; break; }
        return (2u << 20) | ((uint32_t)p1 << 16) | ((uint32_t)p2 << 12) | ((uint32_t)k << 8);
    }
    uint32_t sc = (1u << 20) | ((uint32_t)p1 << 16); int sh = 12;
    for (int r = 12; r >= 0 && sh >= 4; r--) if (rc[r] == 1) { sc |= ((uint32_t)r << sh); sh -= 4; }
    return sc;
}

static const int O_HP[6][2]   = {{0,1},{0,2},{0,3},{1,2},{1,3},{2,3}};
static const int O_BT5[10][3] = {{0,1,2},{0,1,3},{0,1,4},{0,2,3},{0,2,4},{0,3,4},{1,2,3},{1,2,4},{1,3,4},{2,3,4}};
static const int O_BT4[4][3]  = {{0,1,2},{0,1,3},{0,2,3},{1,2,3}};

static inline uint32_t eval_omaha_5(const int h[4], const int b[5]) {
    uint32_t best = 0;
    for (int i = 0; i < 6; i++) {
        int h0 = h[O_HP[i][0]], h1 = h[O_HP[i][1]];
        for (int j = 0; j < 10; j++) {
            uint32_t s = eval_5(h0, h1, b[O_BT5[j][0]], b[O_BT5[j][1]], b[O_BT5[j][2]]);
            if (s > best) best = s;
        }
    }
    return best;
}

static uint32_t eval_omaha_cur(const int h[4], const int b[5], int bc) {
    if (bc < 3) return 0xFFFFFFFFu;
    if (bc == 5) return eval_omaha_5(h, b);
    uint32_t best = 0;
    int tc = (bc == 3) ? 1 : 4;
    for (int i = 0; i < 6; i++) {
        int h0 = h[O_HP[i][0]], h1 = h[O_HP[i][1]];
        for (int j = 0; j < tc; j++) {
            uint32_t s = eval_5(h0, h1, b[O_BT4[j][0]], b[O_BT4[j][1]], b[O_BT4[j][2]]);
            if (s > best) best = s;
        }
    }
    return best;
}

static NSString *hand_name(uint32_t sc) {
    if (sc == 0xFFFFFFFFu) return @"PRE-FLOP";
    uint32_t c = sc >> 20, hi = (sc >> 16) & 0xF;
    switch (c) {
        case 8: return (hi == 12) ? @"CHINTA ROYALA" : @"CHINTA CULOARE";
        case 7: return @"CAREU";
        case 6: return @"FULL HOUSE";
        case 5: return @"CULOARE (FLUSH)";
        case 4: return @"CHINTA";
        case 3: return @"SET (3 DE UN FEL)";
        case 2: return @"DOUA PERECHI";
        case 1: return @"O PERECHE";
        default: return @"CARTE MARE";
    }
}

static NSString *card_str(int c) {
    if (c < 0 || c > 51) return @"--";
    static const char *rk[13] = {"2","3","4","5","6","7","8","9","T","J","Q","K","A"};
    static const char *su[4]  = {"♠","♥","♦","♣"};
    return [NSString stringWithFormat:@"%s%s", rk[c % 13], su[c / 13]];
}

static NSString *fmt_chips(double v) {
    double a = fabs(v);
    NSString *sg = (v < 0) ? @"-" : @"";
    if (a >= 1000000000.0) return [NSString stringWithFormat:@"%@%.2fB", sg, a / 1000000000.0];
    if (a >= 1000000.0)    return [NSString stringWithFormat:@"%@%.2fM", sg, a / 1000000.0];
    if (a >= 1000.0)       return [NSString stringWithFormat:@"%@%.1fK", sg, a / 1000.0];
    return [NSString stringWithFormat:@"%@%.0f", sg, a];
}

// --- Pixel sampling compatibil NV12 (420v/420f ReplayKit) + BGRA ---
static inline void sample_rgb(const uint8_t *b0, size_t r0, size_t w0, size_t h0,
                              const uint8_t *b1, size_t r1, size_t w1, size_t h1,
                              BOOL planar, int x, int y, int *outR, int *outG, int *outB) {
    if (x < 0) x = 0; else if (x >= (int)w0) x = (int)w0 - 1;
    if (y < 0) y = 0; else if (y >= (int)h0) y = (int)h0 - 1;
    if (planar && b1) {
        int Y = b0[y * r0 + x];
        int cx = x >> 1, cy = y >> 1;
        if (cx >= (int)w1) cx = (int)w1 - 1;
        if (cy >= (int)h1) cy = (int)h1 - 1;
        const uint8_t *uv = b1 + cy * r1 + cx * 2;
        int cb = (int)uv[0] - 128;
        int cr = (int)uv[1] - 128;
        int r = Y + ((359 * cr) >> 8);
        int g = Y - ((88 * cb + 183 * cr) >> 8);
        int b = Y + ((454 * cb) >> 8);
        *outR = r < 0 ? 0 : (r > 255 ? 255 : r);
        *outG = g < 0 ? 0 : (g > 255 ? 255 : g);
        *outB = b < 0 ? 0 : (b > 255 ? 255 : b);
    } else {
        const uint8_t *p = b0 + y * r0 + x * 4;
        *outB = p[0]; *outG = p[1]; *outR = p[2];
    }
}

// Clasifica simbolul cartii (fara 4 culori): 0=♠, 1=♥, 2=♦, 3=♣, -1=nu e carte
static int classify_suit_from_pb(CVPixelBufferRef pb, float ux, float uy, float uw, float uh, int hintSuit) {
    if (!pb) return hintSuit;
    size_t w0 = CVPixelBufferGetWidth(pb), h0 = CVPixelBufferGetHeight(pb);
    if (w0 < 32 || h0 < 32) return hintSuit;
    BOOL planar = CVPixelBufferIsPlanar(pb);
    const uint8_t *b0 = planar ? (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0)
                               : (const uint8_t *)CVPixelBufferGetBaseAddress(pb);
    size_t r0 = planar ? CVPixelBufferGetBytesPerRowOfPlane(pb, 0) : CVPixelBufferGetBytesPerRow(pb);
    const uint8_t *b1 = planar ? (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1) : NULL;
    size_t r1 = planar ? CVPixelBufferGetBytesPerRowOfPlane(pb, 1) : 0;
    size_t w1 = planar ? CVPixelBufferGetWidthOfPlane(pb, 1) : 0;
    size_t h1 = planar ? CVPixelBufferGetHeightOfPlane(pb, 1) : 0;
    if (!b0) return hintSuit;

    int rx = (int)(ux * w0), ry = (int)(uy * h0);
    int rw = (int)(uw * w0), rh = (int)(uh * h0);
    if (rw < 4) rw = 4; if (rh < 6) rh = 6;

    // 1. Verifica fundal alb de carte + culoare cerneala (rosu vs negru)
    int whiteCnt = 0, totalCnt = 0, redCnt = 0, blkCnt = 0;
    int sx0 = rx - rw / 4, sx1 = rx + rw + rw / 4;
    int sy0 = ry - rh / 5, sy1 = ry + rh + rh / 5;
    int step = (rw > 18) ? 2 : 1;
    for (int y = sy0; y <= sy1; y += step) {
        for (int x = sx0; x <= sx1; x += step) {
            int R, G, B;
            sample_rgb(b0, r0, w0, h0, b1, r1, w1, h1, planar, x, y, &R, &G, &B);
            totalCnt++;
            if (R > 158 && G > 158 && B > 158 && abs(R - B) < 42) whiteCnt++;
            else if (R > 120 && (R - G) > 36 && (R - B) > 36) redCnt++;
            else if (R < 105 && G < 105 && B < 105 && abs(R - B) < 38) blkCnt++;
        }
    }
    if (totalCnt == 0 || (whiteCnt * 100 / totalCnt) < 20) return -1; // nu e carte alba
    if (hintSuit >= 0) return hintSuit;

    // 2. Zona simbolului (pip) imediat sub cifra
    int px0 = rx - rw / 3, px1 = rx + rw + rw / 3;
    int py0 = ry + (int)(rh * 0.90f), py1 = ry + (int)(rh * 2.30f);
    int pRed = 0, pBlk = 0;
    for (int y = py0; y <= py1; y += step) {
        for (int x = px0; x <= px1; x += step) {
            int R, G, B;
            sample_rgb(b0, r0, w0, h0, b1, r1, w1, h1, planar, x, y, &R, &G, &B);
            if (R > 118 && (R - G) > 34 && (R - B) > 34) pRed++;
            else if (R < 105 && G < 105 && B < 105 && abs(R - B) < 38) pBlk++;
        }
    }
    BOOL isRed = ((redCnt + pRed * 2) > (blkCnt + pBlk * 2));

    // 3. Geometria pip-ului pentru a separa Inima/Romb si Pica/Trefla
    int minX = px1, maxX = px0, minY = py1, maxY = py0, inkPts = 0;
    for (int y = py0; y <= py1; y++) {
        for (int x = px0; x <= px1; x++) {
            int R, G, B;
            sample_rgb(b0, r0, w0, h0, b1, r1, w1, h1, planar, x, y, &R, &G, &B);
            BOOL hit = isRed ? (R > 118 && (R - G) > 32 && (R - B) > 32)
                             : (R < 108 && G < 108 && B < 108 && abs(R - B) < 40);
            if (hit) {
                if (x < minX) minX = x; if (x > maxX) maxX = x;
                if (y < minY) minY = y; if (y > maxY) maxY = y;
                inkPts++;
            }
        }
    }
    int pw = maxX - minX + 1, ph = maxY - minY + 1;
    if (inkPts < 8 || pw < 4 || ph < 4) return isRed ? 1 : 0;

    int topMid = 0, topSides = 0, topW = 0, midW = 0, botW = 0;
    for (int y = minY; y <= maxY; y++) {
        float ny = (float)(y - minY) / (float)ph;
        int rowMin = maxX, rowMax = minX;
        for (int x = minX; x <= maxX; x++) {
            int R, G, B;
            sample_rgb(b0, r0, w0, h0, b1, r1, w1, h1, planar, x, y, &R, &G, &B);
            BOOL hit = isRed ? (R > 118 && (R - G) > 32 && (R - B) > 32)
                             : (R < 108 && G < 108 && B < 108 && abs(R - B) < 40);
            if (hit) {
                if (x < rowMin) rowMin = x;
                if (x > rowMax) rowMax = x;
                float nx = (float)(x - minX) / (float)pw;
                if (ny < 0.28f) {
                    if (nx >= 0.38f && nx <= 0.62f) topMid++;
                    else if ((nx >= 0.10f && nx < 0.35f) || (nx > 0.65f && nx <= 0.90f)) topSides++;
                }
            }
        }
        int rwRow = (rowMax >= rowMin) ? (rowMax - rowMin + 1) : 0;
        if (ny < 0.35f) topW += rwRow;
        else if (ny < 0.68f) midW += rwRow;
        else botW += rwRow;
    }

    if (isRed) {
        // Inima (1): lata sus cu scobitura la mijloc | Romb (2): ascutit sus-mijloc, simetric
        if (topSides > topMid || topW > (int)(botW * 1.18f)) return 1;
        return 2;
    } else {
        // Trefla (3): mai lata in partea de sus/mijloc | Pica (0): ascutita sus, lata jos-mijloc
        if (topSides > topMid && topW >= (int)(botW * 1.05f)) return 3;
        return 0;
    }
}

static int parse_rank_token(NSString *raw, int *outSuitHint) {
    *outSuitHint = -1;
    if (!raw || raw.length == 0 || raw.length > 4) return -1;
    NSString *s = [[raw uppercaseString] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if ([s containsString:@"♠"]) *outSuitHint = 0;
    else if ([s containsString:@"♥"]) *outSuitHint = 1;
    else if ([s containsString:@"♦"]) *outSuitHint = 2;
    else if ([s containsString:@"♣"]) *outSuitHint = 3;
    s = [[s componentsSeparatedByCharactersInSet:[[NSCharacterSet alphanumericCharacterSet] invertedSet]] componentsJoinedByString:@""];
    if ([s isEqualToString:@"1O"] || [s isEqualToString:@"IO"] || [s isEqualToString:@"10"] || [s isEqualToString:@"T"]) return 8;
    if (s.length != 1) return -1;
    unichar ch = [s characterAtIndex:0];
    switch (ch) {
        case '2': return 0; case '3': return 1; case '4': return 2; case '5': return 3;
        case '6': return 4; case '7': return 5; case '8': return 6; case '9': return 7;
        case 'J': return 9; case 'Q': return 10; case 'K': return 11; case 'A': return 12;
        default: return -1;
    }
}

static double parse_chips_str(NSString *raw) {
    if (!raw || raw.length == 0) return -1.0;
    NSString *u = [raw uppercaseString];
    double mult = 1.0;
    if ([u containsString:@"B"]) mult = 1000000000.0;
    else if ([u containsString:@"M"]) mult = 1000000.0;
    else if ([u containsString:@"K"]) mult = 1000.0;

    NSMutableString *num = [NSMutableString string];
    BOOL seenDot = NO;
    for (NSUInteger i = 0; i < u.length; i++) {
        unichar c = [u characterAtIndex:i];
        if (c >= '0' && c <= '9') [num appendFormat:@"%C", c];
        else if ((c == '.' || c == ',') && mult > 1.0 && !seenDot) { [num appendString:@"."]; seenDot = YES; }
    }
    if (num.length == 0) return -1.0;
    double val = [num doubleValue] * mult;
    return (val >= 50.0) ? val : -1.0;
}

// ============================================================
//  LED NEON ENGINE
// ============================================================

static void apply_led(CALayer *layer, int th, CGFloat rad) {
    [layer removeAnimationForKey:@"vB"]; [layer removeAnimationForKey:@"vG"]; [layer removeAnimationForKey:@"vS"];
    layer.borderWidth = 1.6; layer.shadowOffset = CGSizeZero; layer.shadowOpacity = 0.95; layer.shadowRadius = rad;
    if (th == 1) {
        NSArray *cols = @[
            (__bridge id)[UIColor colorWithRed:0.65 green:0.15 blue:1.0 alpha:1].CGColor,
            (__bridge id)[UIColor colorWithRed:1.00 green:0.15 blue:0.55 alpha:1].CGColor,
            (__bridge id)[UIColor colorWithRed:0.10 green:0.95 blue:0.85 alpha:1].CGColor,
            (__bridge id)[UIColor colorWithRed:0.25 green:1.00 blue:0.45 alpha:1].CGColor,
            (__bridge id)[UIColor colorWithRed:0.65 green:0.15 blue:1.0 alpha:1].CGColor
        ];
        layer.borderColor = (__bridge CGColorRef)cols[0]; layer.shadowColor = (__bridge CGColorRef)cols[0];
        CAKeyframeAnimation *a1 = [CAKeyframeAnimation animationWithKeyPath:@"borderColor"];
        a1.values = cols; a1.duration = 4.0; a1.repeatCount = HUGE_VALF; a1.removedOnCompletion = NO; [layer addAnimation:a1 forKey:@"vB"];
        CAKeyframeAnimation *a2 = [CAKeyframeAnimation animationWithKeyPath:@"shadowColor"];
        a2.values = cols; a2.duration = 4.0; a2.repeatCount = HUGE_VALF; a2.removedOnCompletion = NO; [layer addAnimation:a2 forKey:@"vS"];
    } else {
        UIColor *c1, *c2;
        if (th == 2)      { c1 = [UIColor colorWithRed:0.85 green:0.08 blue:0.20 alpha:1]; c2 = [UIColor colorWithRed:1.00 green:0.32 blue:0.42 alpha:1]; }
        else if (th == 3) { c1 = [UIColor colorWithRed:0.05 green:0.65 blue:0.95 alpha:1]; c2 = [UIColor colorWithRed:0.35 green:0.95 blue:1.00 alpha:1]; }
        else if (th == 4) { c1 = [UIColor colorWithRed:0.88 green:0.65 blue:0.12 alpha:1]; c2 = [UIColor colorWithRed:1.00 green:0.88 blue:0.40 alpha:1]; }
        else              { c1 = [UIColor colorWithRed:0.55 green:0.10 blue:0.96 alpha:1]; c2 = [UIColor colorWithRed:0.93 green:0.32 blue:1.00 alpha:1]; }
        layer.borderColor = c1.CGColor; layer.shadowColor = c2.CGColor;
        CABasicAnimation *ba = [CABasicAnimation animationWithKeyPath:@"borderColor"];
        ba.fromValue = (__bridge id)c1.CGColor; ba.toValue = (__bridge id)c2.CGColor;
        ba.duration = 1.25; ba.autoreverses = YES; ba.repeatCount = HUGE_VALF; ba.removedOnCompletion = NO; [layer addAnimation:ba forKey:@"vB"];
    }
    CABasicAnimation *ga = [CABasicAnimation animationWithKeyPath:@"shadowRadius"];
    ga.fromValue = @(rad * 0.45); ga.toValue = @(rad * 1.25);
    ga.duration = 1.25; ga.autoreverses = YES; ga.repeatCount = HUGE_VALF; ga.removedOnCompletion = NO; [layer addAnimation:ga forKey:@"vG"];
}

static UIColor *theme_acc(int th) {
    switch (th) {
        case 1: return [UIColor colorWithRed:0.92 green:0.35 blue:1.00 alpha:1];
        case 2: return [UIColor colorWithRed:1.00 green:0.25 blue:0.38 alpha:1];
        case 3: return [UIColor colorWithRed:0.20 green:0.88 blue:1.00 alpha:1];
        case 4: return [UIColor colorWithRed:1.00 green:0.80 blue:0.25 alpha:1];
        default: return [UIColor colorWithRed:0.74 green:0.28 blue:1.00 alpha:1];
    }
}

// ============================================================
//  MAIN CONTROLLER — FULL-SCREEN AI SCANNER + 5 TAB-URI
// ============================================================

@interface CasinoVIPMenu : NSObject {
    int _hCards[7], _hSlot, _hPend, _hOpps, _hGen;
    int _oCards[9], _oSlot, _oPend, _oOpps, _oGen;
    int _bjDealer, _bjMode, _bjPlayer, _hiLo;

    int _betStrat, _stepIdx, _wins, _losses;
    double _baseBet, _profit;

    // Live Full-Screen Scanner state
    BOOL _liveScanOn;
    BOOL _scanBusy;
    int _autoMode;          // 0=POKER, 1=OMAHA, 2=BJ
    double _lastScanTime;
    uint64_t _lastCardsHash;
    double _detStack;
    double _detPot;
    double _detCall;

    // Cached overlay rects (thread-safe pt ReplayKit)
    CGSize _winSizeCache;
    CGRect _barRectCache;
    CGRect _hudRectCache;
    CGRect _panelRectCache;
    BOOL _panelHiddenCache;
}

@property (nonatomic, assign) int themeIdx, compactBar, activeTab;
@property (nonatomic, assign) float menuAlpha;

@property (nonatomic, strong) UIButton *floatBar;
@property (nonatomic, strong) UIView *liveHud;
@property (nonatomic, strong) UILabel *hudTopLbl;
@property (nonatomic, strong) UILabel *hudMidLbl;
@property (nonatomic, strong) UILabel *hudBotLbl;
@property (nonatomic, strong) UIView *panel;
@property (nonatomic, strong) UILabel *creditLabel;
@property (nonatomic, strong) CAGradientLayer *ledLine;
@property (nonatomic, strong) NSMutableArray<UIButton *> *tabButtons;
@property (nonatomic, strong) NSMutableArray<UIScrollView *> *tabScrolls;

// Tab 0: LIVE AI SCAN
@property (nonatomic, strong) UISwitch *liveSwitch;
@property (nonatomic, strong) UILabel *liveStatusLbl;
@property (nonatomic, strong) NSMutableArray<UIButton *> *autoModeBtns;
@property (nonatomic, strong) UILabel *liveMoneyLbl;
@property (nonatomic, strong) UILabel *liveCardsLbl;
@property (nonatomic, strong) UILabel *liveAdviceLbl;

// Tab 1: Hold'em
@property (nonatomic, strong) NSMutableArray<UIButton *> *hSlotBtns, *hRankBtns, *hSuitBtns;
@property (nonatomic, strong) UILabel *hOppLbl, *hHandLbl, *hWinLbl, *hActLbl, *hOddsLbl;
@property (nonatomic, strong) UIView *hResBox, *hEqFill;

// Tab 2: Omaha
@property (nonatomic, strong) NSMutableArray<UIButton *> *oSlotBtns, *oRankBtns, *oSuitBtns;
@property (nonatomic, strong) UILabel *oOppLbl, *oHandLbl, *oWinLbl, *oActLbl, *oOddsLbl;
@property (nonatomic, strong) UIView *oResBox, *oEqFill;

// Tab 3: BJ + Mize
@property (nonatomic, strong) NSMutableArray<UIButton *> *bjDBtns, *bjMBtns, *bjPBtns, *stratBtns;
@property (nonatomic, strong) UIView *bjResBox, *betResBox;
@property (nonatomic, strong) UILabel *bjActLbl, *bjSubLbl, *hiLoLbl;
@property (nonatomic, strong) UILabel *nextBetLbl, *stepLbl, *profitLbl, *alertLbl, *baseBetLbl;

// Tab 4: VIP
@property (nonatomic, strong) NSMutableArray<UIButton *> *themeBtns;
@property (nonatomic, strong) UILabel *alphaLbl;
@property (nonatomic, strong) UISlider *alphaSlider;
@property (nonatomic, strong) UISwitch *miniSwitch;
@end

@implementation CasinoVIPMenu

+ (instancetype)shared {
    static CasinoVIPMenu *inst = nil;
    static dispatch_once_t t;
    dispatch_once(&t, ^{ inst = [[CasinoVIPMenu alloc] init]; });
    return inst;
}

- (instancetype)init {
    if ((self = [super init])) {
        for (int i = 0; i < 7; i++) _hCards[i] = -1;
        for (int i = 0; i < 9; i++) _oCards[i] = -1;
        _hSlot = 0; _hPend = -1; _hOpps = 2; _hGen = 0;
        _oSlot = 0; _oPend = -1; _oOpps = 2; _oGen = 0;
        _bjDealer = 10; _bjMode = 0; _bjPlayer = 16; _hiLo = 0;
        _betStrat = 0; _baseBet = 1000.0; _stepIdx = 0; _profit = 0; _wins = 0; _losses = 0;
        _liveScanOn = NO; _scanBusy = NO; _autoMode = 0; _lastScanTime = 0; _lastCardsHash = 0;
        _detStack = 0; _detPot = 0; _detCall = 0; _panelHiddenCache = YES;

        self.themeIdx = 0; self.menuAlpha = 0.95f; self.compactBar = 1; self.activeTab = 0;
        self.tabButtons = [NSMutableArray array]; self.tabScrolls = [NSMutableArray array];
        self.autoModeBtns = [NSMutableArray array];
        self.hSlotBtns = [NSMutableArray array]; self.hRankBtns = [NSMutableArray array]; self.hSuitBtns = [NSMutableArray array];
        self.oSlotBtns = [NSMutableArray array]; self.oRankBtns = [NSMutableArray array]; self.oSuitBtns = [NSMutableArray array];
        self.bjDBtns = [NSMutableArray array]; self.bjMBtns = [NSMutableArray array]; self.bjPBtns = [NSMutableArray array];
        self.stratBtns = [NSMutableArray array]; self.themeBtns = [NSMutableArray array];

        NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
        if ([ud objectForKey:@"CV4_Th"])  self.themeIdx = (int)[ud integerForKey:@"CV4_Th"];
        if ([ud objectForKey:@"CV4_Al"])  self.menuAlpha = [ud floatForKey:@"CV4_Al"];
        if ([ud objectForKey:@"CV4_Min"]) self.compactBar = [ud boolForKey:@"CV4_Min"] ? 1 : 0;
        if ([ud objectForKey:@"CV4_Bet"]) _baseBet = [ud doubleForKey:@"CV4_Bet"];
    }
    return self;
}

- (UIWindow *)activeWindow {
    for (UIScene *s in [UIApplication sharedApplication].connectedScenes) {
        if ([s isKindOfClass:[UIWindowScene class]]) {
            UIWindowScene *ws = (UIWindowScene *)s;
            for (UIWindow *w in ws.windows) if (w.isKeyWindow) return w;
            if (ws.windows.firstObject) return ws.windows.firstObject;
        }
    }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    return [UIApplication sharedApplication].keyWindow;
#pragma clang diagnostic pop
}

- (UILabel *)lbl:(CGRect)f t:(NSString *)t sz:(CGFloat)sz b:(BOOL)b c:(UIColor *)c {
    UILabel *l = [[UILabel alloc] initWithFrame:f];
    l.text = t; l.textColor = c;
    l.font = b ? [UIFont boldSystemFontOfSize:sz] : [UIFont systemFontOfSize:sz];
    return l;
}

- (void)refreshOverlayRectCache {
    UIWindow *w = [self activeWindow];
    if (w) _winSizeCache = w.bounds.size;
    _barRectCache = self.floatBar ? self.floatBar.frame : CGRectZero;
    _hudRectCache = (self.liveHud && !self.liveHud.hidden) ? self.liveHud.frame : CGRectZero;
    _panelRectCache = self.panel ? self.panel.frame : CGRectZero;
    _panelHiddenCache = self.panel ? self.panel.hidden : YES;
}

- (void)attachToWindow {
    UIWindow *win = [self activeWindow];
    if (!win) return;

    if (!self.floatBar) {
        self.floatBar = [UIButton buttonWithType:UIButtonTypeCustom];
        self.floatBar.frame = CGRectMake(14, 62, 76, 22);
        self.floatBar.layer.cornerRadius = 11;
        self.floatBar.backgroundColor = [UIColor colorWithRed:0.06 green:0.03 blue:0.11 alpha:0.93];
        self.floatBar.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
        [self.floatBar setTitle:@"danutxx" forState:UIControlStateNormal];
        [self.floatBar setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        [self.floatBar addTarget:self action:@selector(togglePanel) forControlEvents:UIControlEventTouchUpInside];
        [self.floatBar addGestureRecognizer:[[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(handlePan:)]];

        // Live HUD compact (stanga sus, nu acopera cartile)
        self.liveHud = [[UIView alloc] initWithFrame:CGRectMake(14, 90, 212, 54)];
        self.liveHud.backgroundColor = [UIColor colorWithRed:0.05 green:0.03 blue:0.10 alpha:0.92];
        self.liveHud.layer.cornerRadius = 10;
        self.liveHud.layer.borderWidth = 1.4;
        self.liveHud.hidden = YES;
        [self.liveHud addGestureRecognizer:[[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(handlePan:)]];
        [self.liveHud addGestureRecognizer:[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(hudTapped)]];

        self.hudTopLbl = [self lbl:CGRectMake(7, 3, 198, 14) t:@"LIVE SCAN: Astept carti..." sz:9.5 b:YES c:[UIColor lightGrayColor]];
        self.hudMidLbl = [self lbl:CGRectMake(7, 18, 198, 17) t:@"WIN: --% | SFAT: --" sz:11.0 b:YES c:[UIColor whiteColor]];
        self.hudBotLbl = [self lbl:CGRectMake(7, 36, 198, 14) t:@"Bani: -- | Pot: --" sz:9.2 b:YES c:[UIColor colorWithRed:0.75 green:0.85 blue:1 alpha:1]];
        [self.liveHud addSubview:self.hudTopLbl];
        [self.liveHud addSubview:self.hudMidLbl];
        [self.liveHud addSubview:self.hudBotLbl];

        // Panou principal
        CGFloat pW = 286.0, pH = 300.0;
        self.panel = [[UIView alloc] initWithFrame:CGRectMake(0, 0, pW, pH)];
        self.panel.backgroundColor = [UIColor colorWithRed:0.05 green:0.03 blue:0.09 alpha:0.96];
        self.panel.layer.cornerRadius = 15;
        self.panel.hidden = YES;

        UIView *inner = [[UIView alloc] initWithFrame:self.panel.bounds];
        inner.layer.cornerRadius = 15; inner.clipsToBounds = YES;
        [self.panel addSubview:inner];

        [inner addSubview:[self lbl:CGRectMake(12, 7, 110, 16) t:@"DANUTXX" sz:13.5 b:YES c:[UIColor whiteColor]]];
        UILabel *badge = [self lbl:CGRectMake(83, 8, 56, 14) t:@"AI v4" sz:9 b:YES c:[UIColor blackColor]];
        badge.textAlignment = NSTextAlignmentCenter; badge.layer.cornerRadius = 4; badge.clipsToBounds = YES; badge.tag = 9001;
        [inner addSubview:badge];

        self.creditLabel = [self lbl:CGRectMake(12, 23, 230, 13) t:@"made by danutxx • Full-Screen Vision AI" sz:9.2 b:YES c:[UIColor whiteColor]];
        [inner addSubview:self.creditLabel];

        UIButton *xBtn = [UIButton buttonWithType:UIButtonTypeSystem];
        xBtn.frame = CGRectMake(pW - 34, 6, 28, 28);
        [xBtn setTitle:@"✕" forState:UIControlStateNormal]; [xBtn setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        xBtn.titleLabel.font = [UIFont boldSystemFontOfSize:14];
        [xBtn addTarget:self action:@selector(togglePanel) forControlEvents:UIControlEventTouchUpInside];
        [inner addSubview:xBtn];

        self.ledLine = [CAGradientLayer layer];
        self.ledLine.frame = CGRectMake(0, 39, pW, 1.5);
        self.ledLine.startPoint = CGPointMake(0, 0.5); self.ledLine.endPoint = CGPointMake(1, 0.5);
        [inner.layer addSublayer:self.ledLine];

        NSArray *tNames = @[@"LIVE AI", @"POKER", @"OMAHA", @"BJ/MIZE", @"VIP"];
        CGFloat tPad = 8.0, tGap = 4.0, tW = (pW - tPad * 2 - tGap * 4) / 5.0;
        for (int i = 0; i < 5; i++) {
            UIButton *tb = [UIButton buttonWithType:UIButtonTypeCustom];
            tb.frame = CGRectMake(tPad + i * (tW + tGap), 44, tW, 24);
            tb.layer.cornerRadius = 6.5; tb.layer.borderWidth = 1.0; tb.tag = i;
            [tb setTitle:tNames[i] forState:UIControlStateNormal]; [tb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            tb.titleLabel.font = [UIFont boldSystemFontOfSize:9.0];
            [tb addTarget:self action:@selector(tabTapped:) forControlEvents:UIControlEventTouchUpInside];
            [inner addSubview:tb]; [self.tabButtons addObject:tb];
        }

        CGRect scR = CGRectMake(0, 72, pW, pH - 72);
        for (int i = 0; i < 5; i++) {
            UIScrollView *sv = [[UIScrollView alloc] initWithFrame:scR];
            sv.showsVerticalScrollIndicator = YES; sv.indicatorStyle = UIScrollViewIndicatorStyleWhite;
            sv.alwaysBounceVertical = YES; sv.delaysContentTouches = NO; sv.hidden = (i != 0);
            [inner addSubview:sv]; [self.tabScrolls addObject:sv];
        }

        CGFloat pad = 10.0, fullW = pW - pad * 2;

        // ==================== TAB 0: LIVE AI FULL-SCREEN ====================
        UIScrollView *sLive = self.tabScrolls[0];
        CGFloat y = 6.0;

        UIView *swCard = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 48)];
        swCard.backgroundColor = [UIColor colorWithWhite:1 alpha:0.07];
        swCard.layer.cornerRadius = 9; swCard.layer.borderWidth = 1.0;
        swCard.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.18].CGColor;
        [sLive addSubview:swCard];

        [swCard addSubview:[self lbl:CGRectMake(9, 6, 195, 16) t:@"Auto-Scan Tot Ecranul (Live)" sz:11.0 b:YES c:[UIColor whiteColor]]];
        self.liveStatusLbl = [self lbl:CGRectMake(9, 24, 195, 16) t:@"Oprit — accepta 'Record Screen'" sz:9.3 b:NO c:[UIColor lightGrayColor]];
        [swCard addSubview:self.liveStatusLbl];

        self.liveSwitch = [[UISwitch alloc] initWithFrame:CGRectMake(fullW - 55, 9, 0, 0)];
        self.liveSwitch.transform = CGAffineTransformMakeScale(0.72, 0.72);
        [self.liveSwitch addTarget:self action:@selector(liveSwitchChanged:) forControlEvents:UIControlEventValueChanged];
        [swCard addSubview:self.liveSwitch];
        y += 55.0;

        [sLive addSubview:[self lbl:CGRectMake(pad, y, fullW, 13) t:@"JOCUL ACTIV PE MASA:" sz:9.2 b:YES c:[UIColor lightGrayColor]]];
        y += 15.0;

        NSArray *amNames = @[@"AUTO POKER", @"AUTO OMAHA", @"AUTO BJ"];
        CGFloat amW = (fullW - 10.0) / 3.0;
        for (int i = 0; i < 3; i++) {
            UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
            b.frame = CGRectMake(pad + i * (amW + 5.0), y, amW, 27);
            b.layer.cornerRadius = 7; b.layer.borderWidth = 1.0; b.tag = i;
            [b setTitle:amNames[i] forState:UIControlStateNormal]; [b setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            b.titleLabel.font = [UIFont boldSystemFontOfSize:9.8];
            [b addTarget:self action:@selector(autoModeTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sLive addSubview:b]; [self.autoModeBtns addObject:b];
        }
        y += 34.0;

        UIView *detBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 92)];
        detBox.backgroundColor = [UIColor colorWithWhite:1 alpha:0.06];
        detBox.layer.cornerRadius = 9; detBox.layer.borderWidth = 1.0;
        detBox.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.16].CGColor;
        [sLive addSubview:detBox];

        self.liveMoneyLbl  = [self lbl:CGRectMake(8, 6, fullW - 16, 15) t:@"Bani cititi: --  |  Pot: --  |  Call: --" sz:9.8 b:YES c:[UIColor colorWithRed:0.65 green:0.90 blue:1 alpha:1]];
        self.liveCardsLbl  = [self lbl:CGRectMake(8, 25, fullW - 16, 17) t:@"Carti: Astept pornirea scanerului..." sz:10.5 b:YES c:[UIColor whiteColor]];
        self.liveAdviceLbl = [self lbl:CGRectMake(8, 46, fullW - 16, 38) t:@"Porneste switch-ul de sus, alege jocul si inchide meniul (✕). Bara live iti arata sansele + suma exact de mizat." sz:9.5 b:NO c:[UIColor lightGrayColor]];
        self.liveAdviceLbl.numberOfLines = 3;
        [detBox addSubview:self.liveMoneyLbl];
        [detBox addSubview:self.liveCardsLbl];
        [detBox addSubview:self.liveAdviceLbl];
        y += 100.0;
        sLive.contentSize = CGSizeMake(pW, y);

        // ==================== TAB 1: HOLD'EM ====================
        UIScrollView *sH = self.tabScrolls[1]; y = 5.0;
        [sH addSubview:[self lbl:CGRectMake(pad, y, fullW, 12) t:@"MANA (2)  +  MASA (FLOP • TURN • RIVER)" sz:9 b:YES c:[UIColor lightGrayColor]]];
        y += 14.0;
        CGFloat sx = pad;
        for (int i = 0; i < 7; i++) {
            CGFloat w = (i < 2) ? 38.0 : 34.5;
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(sx, y, w, 27); sb.layer.cornerRadius = 6; sb.layer.borderWidth = 1.2; sb.tag = i;
            sb.titleLabel.font = [UIFont boldSystemFontOfSize:11.5];
            [sb addTarget:self action:@selector(hSlotTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sH addSubview:sb]; [self.hSlotBtns addObject:sb];
            sx += w + ((i == 1) ? 7.0 : 2.5);
        }
        y += 32.0;
        self.hResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 80)];
        self.hResBox.backgroundColor = [UIColor colorWithWhite:1 alpha:0.06]; self.hResBox.layer.cornerRadius = 9; self.hResBox.layer.borderWidth = 1;
        [sH addSubview:self.hResBox];
        self.hHandLbl = [self lbl:CGRectMake(8, 4, fullW - 16, 15) t:@"Alege 2 carti" sz:10 b:YES c:[UIColor lightGrayColor]];
        self.hWinLbl  = [self lbl:CGRectMake(8, 19, fullW - 16, 17) t:@"WIN: --% | EGAL: --%" sz:12 b:YES c:[UIColor whiteColor]];
        UIView *hb = [[UIView alloc] initWithFrame:CGRectMake(8, 38, fullW - 16, 6)];
        hb.backgroundColor = [UIColor colorWithWhite:1 alpha:0.12]; hb.layer.cornerRadius = 3; hb.clipsToBounds = YES;
        self.hEqFill = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 2, 6)]; self.hEqFill.layer.cornerRadius = 3; [hb addSubview:self.hEqFill];
        self.hActLbl  = [self lbl:CGRectMake(8, 47, fullW - 16, 15) t:@"MIZA: --" sz:10.5 b:YES c:[UIColor whiteColor]];
        self.hOddsLbl = [self lbl:CGRectMake(8, 63, fullW - 16, 13) t:@"Pot Odds: --" sz:9.2 b:NO c:[UIColor lightGrayColor]];
        [self.hResBox addSubview:self.hHandLbl]; [self.hResBox addSubview:self.hWinLbl]; [self.hResBox addSubview:hb];
        [self.hResBox addSubview:self.hActLbl]; [self.hResBox addSubview:self.hOddsLbl];
        y += 86.0;
        self.hOppLbl = [self lbl:CGRectMake(pad, y, 88, 24) t:@"Adversari: 2" sz:10.5 b:YES c:[UIColor whiteColor]]; [sH addSubview:self.hOppLbl];
        [self addOppBar:sH y:y pad:pad fullW:fullW m:@selector(hOppMinus) p:@selector(hOppPlus) c:@selector(hClearTapped)];
        y += 29.0;
        y = [self addKeyboard:sH y:y pad:pad fullW:fullW rArr:self.hRankBtns sArr:self.hSuitBtns rSel:@selector(hRankTapped:) sSel:@selector(hSuitTapped:)];
        sH.contentSize = CGSizeMake(pW, y);

        // ==================== TAB 2: OMAHA ====================
        UIScrollView *sO = self.tabScrolls[2]; y = 5.0;
        [sO addSubview:[self lbl:CGRectMake(pad, y, fullW, 12) t:@"OMAHA: 4 CARTI MANA + 5 MASA (2+3)" sz:9 b:YES c:[UIColor lightGrayColor]]];
        y += 14.0;
        CGFloat ohW = (fullW - 15.0) / 4.0;
        for (int i = 0; i < 4; i++) {
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(pad + i * (ohW + 5.0), y, ohW, 26); sb.layer.cornerRadius = 6; sb.layer.borderWidth = 1.2; sb.tag = i;
            sb.titleLabel.font = [UIFont boldSystemFontOfSize:11.5];
            [sb addTarget:self action:@selector(oSlotTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sO addSubview:sb]; [self.oSlotBtns addObject:sb];
        }
        y += 30.0;
        CGFloat obW = (fullW - 16.0) / 5.0;
        for (int i = 0; i < 5; i++) {
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(pad + i * (obW + 4.0), y, obW, 25); sb.layer.cornerRadius = 6; sb.layer.borderWidth = 1.1; sb.tag = 4 + i;
            sb.titleLabel.font = [UIFont boldSystemFontOfSize:11];
            [sb addTarget:self action:@selector(oSlotTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sO addSubview:sb]; [self.oSlotBtns addObject:sb];
        }
        y += 31.0;
        self.oResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 80)];
        self.oResBox.backgroundColor = [UIColor colorWithWhite:1 alpha:0.06]; self.oResBox.layer.cornerRadius = 9; self.oResBox.layer.borderWidth = 1;
        [sO addSubview:self.oResBox];
        self.oHandLbl = [self lbl:CGRectMake(8, 4, fullW - 16, 15) t:@"Alege 4 carti" sz:10 b:YES c:[UIColor lightGrayColor]];
        self.oWinLbl  = [self lbl:CGRectMake(8, 19, fullW - 16, 17) t:@"WIN: --% | EGAL: --%" sz:12 b:YES c:[UIColor whiteColor]];
        UIView *ob = [[UIView alloc] initWithFrame:CGRectMake(8, 38, fullW - 16, 6)];
        ob.backgroundColor = [UIColor colorWithWhite:1 alpha:0.12]; ob.layer.cornerRadius = 3; ob.clipsToBounds = YES;
        self.oEqFill = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 2, 6)]; self.oEqFill.layer.cornerRadius = 3; [ob addSubview:self.oEqFill];
        self.oActLbl  = [self lbl:CGRectMake(8, 47, fullW - 16, 15) t:@"MIZA PLO: --" sz:10.5 b:YES c:[UIColor whiteColor]];
        self.oOddsLbl = [self lbl:CGRectMake(8, 63, fullW - 16, 13) t:@"Pot Odds: --" sz:9.2 b:NO c:[UIColor lightGrayColor]];
        [self.oResBox addSubview:self.oHandLbl]; [self.oResBox addSubview:self.oWinLbl]; [self.oResBox addSubview:ob];
        [self.oResBox addSubview:self.oActLbl]; [self.oResBox addSubview:self.oOddsLbl];
        y += 86.0;
        self.oOppLbl = [self lbl:CGRectMake(pad, y, 88, 24) t:@"Adversari: 2" sz:10.5 b:YES c:[UIColor whiteColor]]; [sO addSubview:self.oOppLbl];
        [self addOppBar:sO y:y pad:pad fullW:fullW m:@selector(oOppMinus) p:@selector(oOppPlus) c:@selector(oClearTapped)];
        y += 29.0;
        y = [self addKeyboard:sO y:y pad:pad fullW:fullW rArr:self.oRankBtns sArr:self.oSuitBtns rSel:@selector(oRankTapped:) sSel:@selector(oSuitTapped:)];
        sO.contentSize = CGSizeMake(pW, y);

        // ==================== TAB 3: BLACKJACK + MIZE PROFIT ====================
        UIScrollView *sBM = self.tabScrolls[3]; y = 5.0;
        self.bjResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 46)];
        self.bjResBox.layer.cornerRadius = 9; self.bjResBox.layer.borderWidth = 1.2;
        [sBM addSubview:self.bjResBox];
        self.bjActLbl = [self lbl:CGRectMake(8, 3, fullW - 16, 22) t:@"HIT" sz:17 b:YES c:[UIColor whiteColor]];
        self.bjActLbl.textAlignment = NSTextAlignmentCenter; [self.bjResBox addSubview:self.bjActLbl];
        self.bjSubLbl = [self lbl:CGRectMake(8, 26, fullW - 16, 15) t:@"" sz:9.5 b:YES c:[UIColor colorWithWhite:0.92 alpha:1]];
        self.bjSubLbl.textAlignment = NSTextAlignmentCenter; [self.bjResBox addSubview:self.bjSubLbl];
        y += 52.0;

        // Mize & Profit Box
        self.betResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 68)];
        self.betResBox.backgroundColor = [UIColor colorWithWhite:1 alpha:0.06]; self.betResBox.layer.cornerRadius = 9; self.betResBox.layer.borderWidth = 1.2;
        [sBM addSubview:self.betResBox];
        self.nextBetLbl = [self lbl:CGRectMake(6, 4, fullW - 12, 20) t:@"PUNE MIZA: 1.0K" sz:14.5 b:YES c:[UIColor whiteColor]]; self.nextBetLbl.textAlignment = NSTextAlignmentCenter;
        self.stepLbl    = [self lbl:CGRectMake(6, 25, fullW - 12, 13) t:@"" sz:9.3 b:YES c:[UIColor lightGrayColor]]; self.stepLbl.textAlignment = NSTextAlignmentCenter;
        self.profitLbl  = [self lbl:CGRectMake(6, 39, fullW - 12, 13) t:@"" sz:9.6 b:YES c:[UIColor whiteColor]]; self.profitLbl.textAlignment = NSTextAlignmentCenter;
        self.alertLbl   = [self lbl:CGRectMake(6, 53, fullW - 12, 12) t:@"" sz:8.8 b:YES c:[UIColor lightGrayColor]]; self.alertLbl.textAlignment = NSTextAlignmentCenter;
        [self.betResBox addSubview:self.nextBetLbl]; [self.betResBox addSubview:self.stepLbl]; [self.betResBox addSubview:self.profitLbl]; [self.betResBox addSubview:self.alertLbl];
        y += 74.0;

        NSArray *rN = @[@"+ WIN", @"★ BJ", @"= EGAL", @"- LOSS"];
        NSArray *rC = @[[UIColor colorWithRed:0.12 green:0.75 blue:0.38 alpha:0.85], [UIColor colorWithRed:0.90 green:0.68 blue:0.10 alpha:0.88], [UIColor colorWithWhite:1 alpha:0.18], [UIColor colorWithRed:0.92 green:0.18 blue:0.28 alpha:0.85]];
        CGFloat rbW = (fullW - 12.0) / 4.0;
        for (int i = 0; i < 4; i++) {
            UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
            b.frame = CGRectMake(pad + i * (rbW + 4.0), y, rbW, 26); b.backgroundColor = rC[i]; b.layer.cornerRadius = 6; b.tag = i;
            [b setTitle:rN[i] forState:UIControlStateNormal]; [b setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; b.titleLabel.font = [UIFont boldSystemFontOfSize:9.8];
            [b addTarget:self action:@selector(betOutcomeTapped:) forControlEvents:UIControlEventTouchUpInside]; [sBM addSubview:b];
        }
        y += 31.0;

        NSArray *stN = @[@"1-3-2-6 (Safe)", @"Paroli (1-2-4x)", @"Martingale 4x", @"Smart Hi-Lo"];
        CGFloat stW = (fullW - 5.0) / 2.0;
        for (int i = 0; i < 4; i++) {
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(pad + (i % 2) * (stW + 5.0), y + (i / 2) * 26.0, stW, 22);
            sb.layer.cornerRadius = 6; sb.layer.borderWidth = 1; sb.tag = i;
            [sb setTitle:stN[i] forState:UIControlStateNormal]; [sb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; sb.titleLabel.font = [UIFont boldSystemFontOfSize:9.5];
            [sb addTarget:self action:@selector(strategyTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBM addSubview:sb]; [self.stratBtns addObject:sb];
        }
        y += 56.0;

        self.baseBetLbl = [self lbl:CGRectMake(pad, y, 142, 22) t:@"Baza: 1.0K" sz:10 b:YES c:[UIColor whiteColor]]; [sBM addSubview:self.baseBetLbl];
        UIButton *bHalf = [self miniBtn:CGRectMake(pad + 144, y, 34, 22) t:@"÷2" sel:@selector(baseBetHalf)];
        UIButton *bDbl  = [self miniBtn:CGRectMake(pad + 182, y, 34, 22) t:@"×2" sel:@selector(baseBetDouble)];
        UIButton *bRst  = [self miniBtn:CGRectMake(pad + 220, y, fullW - 220, 22) t:@"Rst" sel:@selector(resetSessionTapped)];
        bRst.backgroundColor = [UIColor colorWithRed:0.85 green:0.15 blue:0.30 alpha:0.40];
        [sBM addSubview:bHalf]; [sBM addSubview:bDbl]; [sBM addSubview:bRst];
        y += 28.0;

        [sBM addSubview:[self lbl:CGRectMake(pad, y, fullW, 12) t:@"MANUAL BJ — DEALER / MANA TA:" sz:9 b:YES c:[UIColor lightGrayColor]]];
        y += 14.0;
        NSArray *dN = @[@"2",@"3",@"4",@"5",@"6",@"7",@"8",@"9",@"10",@"A"]; int dV[10] = {2,3,4,5,6,7,8,9,10,11};
        CGFloat dW = (fullW - 16.0) / 5.0;
        for (int i = 0; i < 10; i++) {
            UIButton *db = [UIButton buttonWithType:UIButtonTypeCustom];
            db.frame = CGRectMake(pad + (i % 5) * (dW + 4.0), y + (i / 5) * 25.0, dW, 21);
            db.layer.cornerRadius = 5; db.layer.borderWidth = 1; db.tag = dV[i];
            [db setTitle:dN[i] forState:UIControlStateNormal]; [db setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; db.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
            [db addTarget:self action:@selector(bjDealerTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBM addSubview:db]; [self.bjDBtns addObject:db];
        }
        y += 54.0;
        NSArray *mN = @[@"HARD", @"SOFT (As)", @"PERECHE"]; CGFloat mW = (fullW - 10.0) / 3.0;
        for (int i = 0; i < 3; i++) {
            UIButton *mb = [UIButton buttonWithType:UIButtonTypeCustom];
            mb.frame = CGRectMake(pad + i * (mW + 5.0), y, mW, 21); mb.layer.cornerRadius = 5; mb.layer.borderWidth = 1; mb.tag = i;
            [mb setTitle:mN[i] forState:UIControlStateNormal]; [mb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; mb.titleLabel.font = [UIFont boldSystemFontOfSize:9.5];
            [mb addTarget:self action:@selector(bjModeTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBM addSubview:mb]; [self.bjMBtns addObject:mb];
        }
        y += 25.0;
        for (int i = 0; i < 10; i++) {
            UIButton *pb = [UIButton buttonWithType:UIButtonTypeCustom];
            pb.frame = CGRectMake(pad + (i % 5) * (dW + 4.0), y + (i / 5) * 25.0, dW, 21);
            pb.layer.cornerRadius = 5; pb.layer.borderWidth = 1; pb.tag = i;
            [pb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; pb.titleLabel.font = [UIFont boldSystemFontOfSize:10];
            [pb addTarget:self action:@selector(bjPlayerTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBM addSubview:pb]; [self.bjPBtns addObject:pb];
        }
        y += 54.0;
        self.hiLoLbl = [self lbl:CGRectMake(pad, y, fullW, 14) t:@"Hi-Lo Count: 0" sz:9.8 b:YES c:[UIColor lightGrayColor]]; [sBM addSubview:self.hiLoLbl];
        y += 16.0;
        NSArray *hlT = @[@"2-6 (+1)", @"7-9 (0)", @"10-A (-1)", @"Reset"]; int hlV[4] = {1, 0, -1, 99};
        for (int i = 0; i < 4; i++) {
            UIButton *hb = [self miniBtn:CGRectMake(pad + i * (rbW + 4.0), y, rbW, 22) t:hlT[i] sel:@selector(hiLoTapped:)];
            hb.tag = hlV[i]; [sBM addSubview:hb];
        }
        y += 30.0;
        sBM.contentSize = CGSizeMake(pW, y);

        // ==================== TAB 4: VIP ====================
        UIScrollView *sV = self.tabScrolls[4]; y = 8.0;
        [sV addSubview:[self lbl:CGRectMake(pad, y, fullW, 16) t:@"Culoare LED Neon:" sz:11 b:YES c:[UIColor whiteColor]]]; y += 20.0;
        NSArray *thN = @[@"Mov VIP", @"RGB Neon", @"Rosu", @"Cyan", @"Auriu"]; CGFloat thW = (fullW - 8.0) / 3.0;
        for (int i = 0; i < 5; i++) {
            UIButton *tb = [UIButton buttonWithType:UIButtonTypeCustom];
            tb.frame = CGRectMake(pad + (i % 3) * (thW + 4.0), y + (i / 3) * 30.0, thW, 25);
            tb.layer.cornerRadius = 7; tb.layer.borderWidth = 1; tb.tag = i;
            [tb setTitle:thN[i] forState:UIControlStateNormal]; [tb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; tb.titleLabel.font = [UIFont boldSystemFontOfSize:10];
            [tb addTarget:self action:@selector(themeTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sV addSubview:tb]; [self.themeBtns addObject:tb];
        }
        y += 66.0;
        self.alphaLbl = [self lbl:CGRectMake(pad, y, fullW, 15) t:@"Opacitate: 95%" sz:10.5 b:YES c:[UIColor whiteColor]]; [sV addSubview:self.alphaLbl]; y += 17.0;
        self.alphaSlider = [[UISlider alloc] initWithFrame:CGRectMake(pad, y, fullW, 24)];
        self.alphaSlider.minimumValue = 0.50f; self.alphaSlider.maximumValue = 1.00f; self.alphaSlider.value = self.menuAlpha;
        [self.alphaSlider addTarget:self action:@selector(alphaChanged:) forControlEvents:UIControlEventValueChanged]; [sV addSubview:self.alphaSlider]; y += 30.0;

        [sV addSubview:[self lbl:CGRectMake(pad, y, 180, 22) t:@"Bara Plutitoare Mini" sz:11 b:YES c:[UIColor whiteColor]]];
        self.miniSwitch = [[UISwitch alloc] initWithFrame:CGRectMake(pW - 56, y - 3, 0, 0)];
        self.miniSwitch.transform = CGAffineTransformMakeScale(0.72, 0.72); self.miniSwitch.on = (self.compactBar != 0);
        [self.miniSwitch addTarget:self action:@selector(miniBarChanged:) forControlEvents:UIControlEventValueChanged]; [sV addSubview:self.miniSwitch]; y += 36.0;

        UILabel *ft = [self lbl:CGRectMake(pad, y, fullW, 18) t:@"★ CASINO VIP v4 AI • made by danutxx ★" sz:10 b:YES c:[UIColor whiteColor]];
        ft.textAlignment = NSTextAlignmentCenter; ft.tag = 9002; [sV addSubview:ft]; y += 26.0;
        sV.contentSize = CGSizeMake(pW, y);

        [self applyThemeVisuals];
        [self updateHoldemUI]; [self updateOmahaUI]; [self updateBlackjackUI]; [self updateBetUI];
    }

    if (self.floatBar.superview != win) {
        [win addSubview:self.liveHud];
        [win addSubview:self.floatBar];
        [win addSubview:self.panel];
    }
    [win bringSubviewToFront:self.liveHud];
    [win bringSubviewToFront:self.floatBar];
    [win bringSubviewToFront:self.panel];
    [self refreshOverlayRectCache];
}

- (UIButton *)miniBtn:(CGRect)f t:(NSString *)t sel:(SEL)sel {
    UIButton *b = [UIButton buttonWithType:UIButtonTypeSystem];
    b.frame = f; b.backgroundColor = [UIColor colorWithWhite:1 alpha:0.11]; b.layer.cornerRadius = 6;
    [b setTitle:t forState:UIControlStateNormal]; [b setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
    b.titleLabel.font = [UIFont boldSystemFontOfSize:9.8];
    [b addTarget:self action:sel forControlEvents:UIControlEventTouchUpInside];
    return b;
}

- (void)addOppBar:(UIScrollView *)sv y:(CGFloat)y pad:(CGFloat)pad fullW:(CGFloat)fullW m:(SEL)m p:(SEL)p c:(SEL)c {
    [sv addSubview:[self miniBtn:CGRectMake(pad + 86, y, 26, 23) t:@"−" sel:m]];
    [sv addSubview:[self miniBtn:CGRectMake(pad + 116, y, 26, 23) t:@"+" sel:p]];
    UIButton *clr = [self miniBtn:CGRectMake(pad + 148, y, fullW - 148, 23) t:@"MANA NOUA" sel:c];
    clr.backgroundColor = [UIColor colorWithRed:0.85 green:0.14 blue:0.32 alpha:0.45];
    clr.layer.borderWidth = 1; clr.layer.borderColor = [UIColor systemRedColor].CGColor;
    [sv addSubview:clr];
}

- (CGFloat)addKeyboard:(UIScrollView *)sv y:(CGFloat)y pad:(CGFloat)pad fullW:(CGFloat)fullW
                  rArr:(NSMutableArray *)rArr sArr:(NSMutableArray *)sArr rSel:(SEL)rSel sSel:(SEL)sSel {
    NSArray *rkT = @[@"A",@"K",@"Q",@"J",@"10",@"9",@"8", @"7",@"6",@"5",@"4",@"3",@"2",@"⌫"];
    int rkV[14]  = {12,11,10,9,8,7,6, 5,4,3,2,1,0,-2};
    CGFloat rW = (fullW - 21.0) / 7.0;
    for (int i = 0; i < 14; i++) {
        UIButton *rb = [UIButton buttonWithType:UIButtonTypeCustom];
        rb.frame = CGRectMake(pad + (i % 7) * (rW + 3.5), y + (i / 7) * 27.0, rW, 23);
        rb.layer.cornerRadius = 5.5; rb.layer.borderWidth = 1; rb.tag = rkV[i];
        [rb setTitle:rkT[i] forState:UIControlStateNormal]; [rb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        rb.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
        [rb addTarget:self action:rSel forControlEvents:UIControlEventTouchUpInside];
        [sv addSubview:rb]; [rArr addObject:rb];
    }
    y += 56.0;
    NSArray *suT = @[@"♠ Pica", @"♥ Inima", @"♦ Romb", @"♣ Trefla"];
    CGFloat suW = (fullW - 15.0) / 4.0;
    for (int s = 0; s < 4; s++) {
        UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
        sb.frame = CGRectMake(pad + s * (suW + 5.0), y, suW, 26);
        sb.layer.cornerRadius = 6.5; sb.layer.borderWidth = 1; sb.tag = s;
        [sb setTitle:suT[s] forState:UIControlStateNormal];
        [sb setTitleColor:((s==1||s==2)?[UIColor colorWithRed:1 green:0.35 blue:0.42 alpha:1]:[UIColor whiteColor]) forState:UIControlStateNormal];
        sb.titleLabel.font = [UIFont boldSystemFontOfSize:10];
        [sb addTarget:self action:sSel forControlEvents:UIControlEventTouchUpInside];
        [sv addSubview:sb]; [sArr addObject:sb];
    }
    return y + 34.0;
}

// ============================================================
//  FULL-SCREEN REPLAYKIT + VISION AI ENGINE
// ============================================================

- (void)autoModeTapped:(UIButton *)b {
    _autoMode = (int)b.tag;
    _lastCardsHash = 0;
    [self applyThemeVisuals];
}

- (void)liveSwitchChanged:(UISwitch *)sw {
    RPScreenRecorder *rec = [RPScreenRecorder sharedRecorder];
    if (sw.isOn) {
        _liveScanOn = YES;
        self.liveHud.hidden = NO;
        [self refreshOverlayRectCache];
        self.liveStatusLbl.text = @"Cer permisiune Record Screen...";
        self.liveStatusLbl.textColor = [UIColor systemYellowColor];

        rec.microphoneEnabled = NO;
        rec.cameraEnabled = NO;
        [rec startCaptureWithHandler:^(CMSampleBufferRef sb, RPSampleBufferType type, NSError *err) {
            if (err || type != RPSampleBufferTypeVideo || !self->_liveScanOn) return;
            double now = CFAbsoluteTimeGetCurrent();
            if (self->_scanBusy || (now - self->_lastScanTime) < 0.75) return;
            CVPixelBufferRef pb = CMSampleBufferGetImageBuffer(sb);
            if (!pb) return;
            self->_scanBusy = YES;
            self->_lastScanTime = now;
            [self analyzeFullScreenPixelBuffer:pb];
            self->_scanBusy = NO;
        } completionHandler:^(NSError *err) {
            dispatch_async(dispatch_get_main_queue(), ^{
                if (err) {
                    self->_liveScanOn = NO;
                    self.liveSwitch.on = NO;
                    self.liveHud.hidden = YES;
                    self.liveStatusLbl.text = @"Anulat — apasa din nou & Record Screen";
                    self.liveStatusLbl.textColor = [UIColor systemRedColor];
                } else {
                    self.liveStatusLbl.text = @"ACTIV LIVE — Citeste tot ecranul!";
                    self.liveStatusLbl.textColor = [UIColor colorWithRed:0.25 green:1.0 blue:0.50 alpha:1];
                    self.hudTopLbl.text = @"LIVE AI: Scanez masa...";
                }
                [self refreshOverlayRectCache];
            });
        }];
    } else {
        _liveScanOn = NO;
        self.liveHud.hidden = YES;
        self.liveStatusLbl.text = @"Oprit";
        self.liveStatusLbl.textColor = [UIColor lightGrayColor];
        [rec stopCaptureWithHandler:^(NSError *err) {}];
        [self refreshOverlayRectCache];
    }
}

- (BOOL)pointHitsOurOverlayNormalizedX:(float)nx y:(float)ny {
    if (_winSizeCache.width < 10 || _winSizeCache.height < 10) return NO;
    CGPoint pt = CGPointMake(nx * _winSizeCache.width, ny * _winSizeCache.height);
    if (CGRectContainsPoint(CGRectInset(_barRectCache, -6, -6), pt)) return YES;
    if (!CGRectIsEmpty(_hudRectCache) && CGRectContainsPoint(CGRectInset(_hudRectCache, -6, -6), pt)) return YES;
    if (!_panelHiddenCache && CGRectContainsPoint(CGRectInset(_panelRectCache, -4, -4), pt)) return YES;
    return NO;
}

- (void)analyzeFullScreenPixelBuffer:(CVPixelBufferRef)pb {
    __block NSArray<VNRecognizedTextObservation *> *obsList = nil;
    VNRecognizeTextRequest *req = [[VNRecognizeTextRequest alloc] initWithCompletionHandler:^(VNRequest *r, NSError *e) {
        if (!e && r.results.count > 0) obsList = (NSArray<VNRecognizedTextObservation *> *)r.results;
    }];
    req.recognitionLevel = VNRequestTextRecognitionLevelAccurate;
    req.usesLanguageCorrection = NO;
    req.minimumTextHeight = 0.015f;

    VNImageRequestHandler *handler = [[VNImageRequestHandler alloc] initWithCVPixelBuffer:pb options:@{}];
    [handler performRequests:@[req] error:nil];
    if (!obsList || obsList.count == 0) return;

    CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);

    double stackFound = -1, potFound = -1, callFound = -1;
    DetCard holeC[6], boardC[8];
    int nHole = 0, nBoard = 0;

    int bjD = -1, bjPM = 0, bjPV = -1;
    float bestDDist = 99.0f, bestPDist = 99.0f;

    for (VNRecognizedTextObservation *obs in obsList) {
        VNRecognizedText *top = [obs topCandidates:1].firstObject;
        if (!top || top.string.length == 0) continue;
        CGRect vb = obs.boundingBox;
        float ux = (float)vb.origin.x;
        float uy = (float)(1.0 - (vb.origin.y + vb.size.height));
        float uw = (float)vb.size.width;
        float uh = (float)vb.size.height;
        float cx = ux + uw * 0.5f, cy = uy + uh * 0.5f;

        if ([self pointHitsOurOverlayNormalizedX:cx y:cy]) continue;

        NSString *txt = top.string;
        NSString *up  = [txt uppercaseString];

        // 1. Citire Bani (Stack / Pot / Call)
        double val = parse_chips_str(txt);
        if (val > 0) {
            if (cy > 0.78f && cx > 0.32f && cx < 0.68f && ![up containsString:@"CALL"] && ![up containsString:@"RAISE"] && ![up containsString:@"DUBLU"]) {
                if (stackFound < 0 || val > stackFound) stackFound = val;
            } else if ((cy > 0.18f && cy < 0.52f && cx > 0.28f && cx < 0.72f) && ([up containsString:@"POT"] || [up containsString:@"BANC"] || val >= 100.0)) {
                if (potFound < 0 || [up containsString:@"POT"] || val > potFound) potFound = val;
            } else if (cy > 0.78f && cx > 0.52f && ([up containsString:@"CALL"] || [up containsString:@"RAISE"] || [up containsString:@"EGAL"] || [up containsString:@"PLUS"] || [up containsString:@"MIZ"])) {
                callFound = val;
            }
        }

        // 2. Modul AUTO BLACKJACK
        if (_autoMode == 2) {
            NSString *clean = [up stringByReplacingOccurrencesOfString:@" " withString:@""];
            if (cy >= 0.10f && cy <= 0.46f && cx >= 0.25f && cx <= 0.75f) {
                int dv = -1;
                if ([clean containsString:@"1/11"] || [clean isEqualToString:@"A"] || [clean isEqualToString:@"11"]) dv = 11;
                else if ([clean isEqualToString:@"K"] || [clean isEqualToString:@"Q"] || [clean isEqualToString:@"J"]) dv = 10;
                else { int n = [clean intValue]; if (n >= 2 && n <= 11 && clean.length <= 2) dv = n; }
                if (dv > 0) {
                    float d = fabsf(cx - 0.5f) + fabsf(cy - 0.28f);
                    if (d < bestDDist) { bestDDist = d; bjD = dv; }
                }
            } else if (cy >= 0.47f && cy <= 0.84f && cx >= 0.22f && cx <= 0.78f) {
                int pm = -1, pv = -1;
                NSRange sl = [clean rangeOfString:@"/"];
                if (sl.location != NSNotFound) {
                    int lv = [[clean substringToIndex:sl.location] intValue];
                    int rv = [[clean substringFromIndex:sl.location + 1] intValue];
                    if (lv == 2 && rv == 12) { pm = 2; pv = 11; }
                    else if (rv >= 13 && rv <= 20) { pm = 1; pv = rv; }
                    else if (rv == 21) { pm = 0; pv = 17; }
                } else {
                    int n = [clean intValue];
                    if (n >= 4 && n <= 21 && clean.length <= 2) {
                        pm = 0; pv = (n <= 8) ? 8 : ((n >= 17) ? 17 : n);
                    }
                }
                if (pm >= 0) {
                    float d = fabsf(cx - 0.5f) + fabsf(cy - 0.64f);
                    if (d < bestPDist) { bestPDist = d; bjPM = pm; bjPV = pv; }
                }
            }
            continue;
        }

        // 3. Modul AUTO POKER / OMAHA — detectie carti din colturi albe
        if (cy < 0.22f || cy > 0.90f || cx < 0.16f || cx > 0.84f) continue;
        NSArray<NSString *> *parts = [txt componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
        int validParts = 0;
        for (NSString *pt in parts) if (pt.length > 0) validParts++;
        if (validParts == 0 || validParts > 3) continue;

        int pIdx = 0;
        for (NSString *pt in parts) {
            if (pt.length == 0) continue;
            int suitHint = -1;
            int rk = parse_rank_token(pt, &suitHint);
            if (rk >= 0) {
                float subW = uw / (float)validParts;
                float subX = ux + pIdx * subW;
                int su = classify_suit_from_pb(pb, subX, uy, subW, uh, suitHint);
                if (su >= 0) {
                    int cardId = su * 13 + rk;
                    DetCard dc = { cardId, subX, uy, subW, uh };
                    if (cy >= 0.58f && nHole < 6) {
                        BOOL dup = NO;
                        for (int k = 0; k < nHole; k++) if (holeC[k].card == cardId) dup = YES;
                        if (!dup) holeC[nHole++] = dc;
                    } else if (cy < 0.58f && nBoard < 8) {
                        BOOL dup = NO;
                        for (int k = 0; k < nBoard; k++) if (boardC[k].card == cardId) dup = YES;
                        if (!dup) boardC[nBoard++] = dc;
                    }
                }
            }
            pIdx++;
        }
    }

    CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);

    // Sortare stanga -> dreapta
    for (int i = 0; i < nHole - 1; i++)
        for (int j = i + 1; j < nHole; j++)
            if (holeC[j].ux < holeC[i].ux) { DetCard tmp = holeC[i]; holeC[i] = holeC[j]; holeC[j] = tmp; }
    for (int i = 0; i < nBoard - 1; i++)
        for (int j = i + 1; j < nBoard; j++)
            if (boardC[j].ux < boardC[i].ux) { DetCard tmp = boardC[i]; boardC[i] = boardC[j]; boardC[j] = tmp; }

    Hole4 hPack; for (int i = 0; i < 4; i++) hPack.c[i] = (i < nHole) ? holeC[i].card : -1;
    Board5 bPack; for (int i = 0; i < 5; i++) bPack.c[i] = (i < nBoard) ? boardC[i].card : -1;
    int modeSnap = _autoMode;

    dispatch_async(dispatch_get_main_queue(), ^{
        if (!self->_liveScanOn) return;
        if (stackFound > 0) {
            self->_detStack = stackFound;
            // Auto-ajusteaza baza sigura (2% din bani) daca baza e default
            double autoUnit = fmax(100.0, floor((stackFound * 0.02) / 100.0) * 100.0);
            if (autoUnit >= 100.0 && self->_wins == 0 && self->_losses == 0) {
                self->_baseBet = autoUnit;
            }
        }
        if (potFound > 0) self->_detPot = potFound;
        if (callFound > 0) self->_detCall = callFound;

        NSString *mStr = [NSString stringWithFormat:@"Bani: %@ | Pot: %@ | Call: %@",
                          self->_detStack > 0 ? fmt_chips(self->_detStack) : @"--",
                          self->_detPot > 0 ? fmt_chips(self->_detPot) : @"--",
                          self->_detCall > 0 ? fmt_chips(self->_detCall) : @"--"];
        self.liveMoneyLbl.text = mStr;
        self.hudBotLbl.text = [NSString stringWithFormat:@"Bani: %@ | Pot: %@",
                               self->_detStack > 0 ? fmt_chips(self->_detStack) : @"--",
                               self->_detPot > 0 ? fmt_chips(self->_detPot) : @"--"];

        if (modeSnap == 2) {
            if (bjD > 0 && bjPV > 0) {
                self->_bjDealer = bjD; self->_bjMode = bjPM; self->_bjPlayer = bjPV;
                [self updateBlackjackUI];
                [self updateBetUI];
            } else {
                self.hudTopLbl.text = [NSString stringWithFormat:@"AUTO BJ: D=%@ EU=%@", bjD > 0 ? @(bjD) : @"--", bjPV > 0 ? @(bjPV) : @"--"];
            }
            return;
        }

        if (modeSnap == 0 && nHole >= 2) {
            uint64_t hsh = (uint64_t)(hPack.c[0] + 2) | ((uint64_t)(hPack.c[1] + 2) << 8);
            for (int i = 0; i < 5; i++) hsh |= ((uint64_t)(bPack.c[i] + 2) << (16 + i * 8));
            if (hsh != self->_lastCardsHash) {
                self->_lastCardsHash = hsh;
                self->_hCards[0] = hPack.c[0]; self->_hCards[1] = hPack.c[1];
                for (int i = 0; i < 5; i++) self->_hCards[2 + i] = bPack.c[i];
                [self updateHoldemUI];
                [self runHoldemSim];
            }
        } else if (modeSnap == 1 && nHole >= 4) {
            uint64_t hsh = 1;
            for (int i = 0; i < 4; i++) hsh = hsh * 131 + (uint64_t)(hPack.c[i] + 3);
            for (int i = 0; i < 5; i++) hsh = hsh * 131 + (uint64_t)(bPack.c[i] + 3);
            if (hsh != self->_lastCardsHash) {
                self->_lastCardsHash = hsh;
                for (int i = 0; i < 4; i++) self->_oCards[i] = hPack.c[i];
                for (int i = 0; i < 5; i++) self->_oCards[4 + i] = bPack.c[i];
                [self updateOmahaUI];
                [self runOmahaSim];
            }
        } else {
            NSMutableString *found = [NSMutableString stringWithFormat:@"%@: ", modeSnap == 1 ? @"OMAHA" : @"POKER"];
            for (int i = 0; i < nHole && i < 4; i++) [found appendFormat:@"%@ ", card_str(hPack.c[i])];
            if (nHole == 0) [found appendString:@"Astept carti..."];
            self.hudTopLbl.text = found;
            self.liveCardsLbl.text = found;
        }
    });
}

// ============================================================
//  ADVICE + EXACT BET SIZING (FOLOSIND BANI + POT)
// ============================================================

- (void)applyAdviceToAct:(UILabel *)actLbl bar:(UIView *)bar odds:(UILabel *)oddsLbl
                  equity:(float)eq fair:(float)fair winPct:(float)wp isOmaha:(BOOL)isOmaha cardsSummary:(NSString *)cSum {
    double pot = _detPot, st = _detStack, call = _detCall;
    NSString *hudCmd = @"";
    NSString *panelCmd = @"";
    UIColor *col = [UIColor systemYellowColor];

    if (eq >= fmaxf(60.0f, fair * 1.85f)) {
        col = [UIColor colorWithRed:0.25 green:1.0 blue:0.50 alpha:1];
        if (pot > 0) {
            double amt = (st > 0 && pot >= st * 0.65) ? st : (st > 0 ? fmin(st, pot) : pot);
            hudCmd   = [NSString stringWithFormat:@"WIN %.0f%% → RAISE %@!", wp, fmt_chips(amt)];
            panelCmd = [NSString stringWithFormat:@"MIZA: RAISE %@ (POT / ALL-IN)", fmt_chips(amt)];
        } else if (st > 0) {
            double amt = fmax(100.0, st * 0.08);
            hudCmd   = [NSString stringWithFormat:@"WIN %.0f%% → RAISE %@!", wp, fmt_chips(amt)];
            panelCmd = [NSString stringWithFormat:@"MIZA: RAISE MARE ~%@", fmt_chips(amt)];
        } else {
            hudCmd   = [NSString stringWithFormat:@"WIN %.0f%% → RAISE MARE / ALL-IN", wp];
            panelCmd = @"MIZA: RAISE MARE / POT BET";
        }
    } else if (eq >= fair * 1.28f) {
        col = [UIColor colorWithRed:0.35 green:0.85 blue:1.0 alpha:1];
        if (pot > 0) {
            double amt = fmax(pot * 0.65, call * 2.5);
            if (st > 0) amt = fmin(st, amt);
            hudCmd   = [NSString stringWithFormat:@"WIN %.0f%% → RAISE %@", wp, fmt_chips(amt)];
            panelCmd = [NSString stringWithFormat:@"MIZA: MARESTE %@ (65%% POT)", fmt_chips(amt)];
        } else {
            hudCmd   = [NSString stringWithFormat:@"WIN %.0f%% → RAISE 65%% POT", wp];
            panelCmd = @"MIZA: RAISE 65% DIN POT";
        }
    } else if (eq >= fair * 0.88f) {
        col = [UIColor systemYellowColor];
        if (call > 0 && pot > 0) {
            float req = (float)(call / (pot + call) * 100.0);
            if (eq >= req) {
                hudCmd   = [NSString stringWithFormat:@"WIN %.0f%% → CALL %@", wp, fmt_chips(call)];
                panelCmd = [NSString stringWithFormat:@"MIZA: CALL %@ (MERITA)", fmt_chips(call)];
            } else {
                hudCmd   = [NSString stringWithFormat:@"WIN %.0f%% → FOLD (SCUMP)", wp];
                panelCmd = @"MIZA: FOLD (CALL PREA SCUMP)";
                col = [UIColor colorWithRed:1 green:0.32 blue:0.38 alpha:1];
            }
        } else {
            hudCmd   = [NSString stringWithFormat:@"WIN %.0f%% → CHECK / CALL MIC", wp];
            panelCmd = @"MIZA: CHECK / CALL IEFTIN";
        }
    } else {
        col = [UIColor colorWithRed:1.0 green:0.30 blue:0.38 alpha:1];
        hudCmd   = [NSString stringWithFormat:@"WIN %.0f%% → FOLD / CHECK", wp];
        panelCmd = @"MIZA: FOLD LA RAISE";
    }

    actLbl.text = panelCmd; actLbl.textColor = col; bar.backgroundColor = col;
    oddsLbl.text = [NSString stringWithFormat:@"Call profitabil sub %.0f%% din pot", eq];

    self.hudTopLbl.text = cSum;
    self.hudMidLbl.text = hudCmd;
    self.hudMidLbl.textColor = col;
    self.liveHud.layer.borderColor = col.CGColor;
    self.liveCardsLbl.text = cSum;
    self.liveAdviceLbl.text = [NSString stringWithFormat:@"%@ (%@)", panelCmd, oddsLbl.text];
    self.liveAdviceLbl.textColor = col;
}

// ============================================================
//  HOLD'EM + OMAHA CONTROLLERS
// ============================================================

- (BOOL)hUsed:(int)c ex:(int)ex { for (int i = 0; i < 7; i++) if (i != ex && _hCards[i] == c) return YES; return NO; }
- (void)hSlotTapped:(UIButton *)b { int i = (int)b.tag; if (_hSlot == i && _hCards[i] >= 0) { _hCards[i] = -1; [self updateHoldemUI]; [self runHoldemSim]; return; } _hSlot = i; _hPend = -1; [self updateHoldemUI]; }
- (void)hRankTapped:(UIButton *)b { int r = (int)b.tag; if (r == -2) { if (_hCards[_hSlot] >= 0) _hCards[_hSlot] = -1; else if (_hSlot > 0) _hCards[--_hSlot] = -1; _hPend = -1; [self updateHoldemUI]; [self runHoldemSim]; return; } _hPend = r; [self updateHoldemUI]; }
- (void)hSuitTapped:(UIButton *)b { if (_hPend < 0) return; int c = (int)b.tag * 13 + _hPend; if ([self hUsed:c ex:_hSlot]) return; _hCards[_hSlot] = c; _hPend = -1; for (int s = 1; s <= 7; s++) { int n = (_hSlot + s) % 7; if (_hCards[n] < 0) { _hSlot = n; break; } } [self updateHoldemUI]; [self runHoldemSim]; }
- (void)hOppMinus { if (_hOpps > 1) { _hOpps--; [self updateHoldemUI]; [self runHoldemSim]; } }
- (void)hOppPlus  { if (_hOpps < 8) { _hOpps++; [self updateHoldemUI]; [self runHoldemSim]; } }
- (void)hClearTapped { for (int i = 0; i < 7; i++) _hCards[i] = -1; _hSlot = 0; _hPend = -1; _hGen++; _lastCardsHash = 0; [self updateHoldemUI]; }

- (void)updateHoldemUI {
    UIColor *acc = theme_acc(self.themeIdx);
    self.hOppLbl.text = [NSString stringWithFormat:@"Adversari: %d", _hOpps];
    for (int i = 0; i < 7; i++) {
        UIButton *sb = self.hSlotBtns[i]; int c = _hCards[i]; BOOL a = (i == _hSlot);
        if (c >= 0) { [sb setTitle:card_str(c) forState:UIControlStateNormal]; [sb setTitleColor:((c/13==1||c/13==2)?[UIColor colorWithRed:1 green:0.35 blue:0.42 alpha:1]:[UIColor whiteColor]) forState:UIControlStateNormal]; sb.backgroundColor = [UIColor colorWithWhite:1 alpha:0.15]; }
        else { [sb setTitle:(i<2?@"?":@"-") forState:UIControlStateNormal]; [sb setTitleColor:[UIColor grayColor] forState:UIControlStateNormal]; sb.backgroundColor = [UIColor colorWithWhite:1 alpha:0.05]; }
        sb.layer.borderColor = a ? acc.CGColor : [UIColor colorWithWhite:1 alpha:0.2].CGColor; sb.layer.borderWidth = a ? 2 : 1;
    }
    for (UIButton *rb in self.hRankBtns) { BOOL s = ((int)rb.tag == _hPend && _hPend >= 0); rb.backgroundColor = s ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1 alpha:0.09]; rb.layer.borderColor = s ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1 alpha:0.18].CGColor; }
    for (UIButton *sb in self.hSuitBtns) { BOOL u = (_hPend >= 0) && [self hUsed:((int)sb.tag * 13 + _hPend) ex:_hSlot]; sb.alpha = (_hPend < 0) ? 0.55 : (u ? 0.25 : 1.0); sb.backgroundColor = (_hPend >= 0 && !u) ? [acc colorWithAlphaComponent:0.3] : [UIColor colorWithWhite:1 alpha:0.07]; sb.layer.borderColor = (_hPend >= 0 && !u) ? acc.CGColor : [UIColor colorWithWhite:1 alpha:0.16].CGColor; }
}

- (void)runHoldemSim {
    if (_hCards[0] < 0 || _hCards[1] < 0) return;
    int h0 = _hCards[0], h1 = _hCards[1];
    Board5 bC; memset(&bC, 0, sizeof(bC)); int bc = 0;
    uint64_t um = (1ULL << h0) | (1ULL << h1);
    for (int i = 2; i < 7; i++) if (_hCards[i] >= 0) { bC.c[bc++] = _hCards[i]; um |= (1ULL << _hCards[i]); }
    int cur[7] = {h0, h1, 0, 0, 0, 0, 0}; for (int i = 0; i < bc; i++) cur[2 + i] = bC.c[i];
    NSString *cName = hand_name(eval_holdem(cur, 2 + bc));
    NSMutableString *cSum = [NSMutableString stringWithFormat:@"%@ %@", card_str(h0), card_str(h1)];
    if (bc > 0) { [cSum appendString:@" |"]; for (int i = 0; i < bc; i++) [cSum appendFormat:@" %@", card_str(bC.c[i])]; }
    int opps = _hOpps, gen = ++_hGen;

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        int dk[52], ds = 0; for (int c = 0; c < 52; c++) if (!(um & (1ULL << c))) dk[ds++] = c;
        const int IT = 2500; int nb = 5 - bc, nt = nb + opps * 2, w = 0, ti = 0;
        uint32_t rng = (uint32_t)(0x9E3779B9u ^ ((uint32_t)gen * 2654435761u) ^ ((uint32_t)h0 << 8) ^ (uint32_t)h1);
        if (!rng) rng = 0x1337BEEF;
        int sb[5], m7[7], o7[7]; for (int i = 0; i < bc; i++) sb[i] = bC.c[i]; m7[0] = h0; m7[1] = h1;
        for (int it = 0; it < IT; it++) {
            for (int k = 0; k < nt; k++) { int j = k + (int)(rng_next(&rng) % (uint32_t)(ds - k)); int tmp = dk[k]; dk[k] = dk[j]; dk[j] = tmp; }
            for (int b = 0; b < nb; b++) sb[bc + b] = dk[b];
            for (int b = 0; b < 5; b++) { m7[2 + b] = sb[b]; o7[2 + b] = sb[b]; }
            uint32_t ms = eval_holdem(m7, 7), bo = 0; int ix = nb;
            for (int o = 0; o < opps; o++) { o7[0] = dk[ix++]; o7[1] = dk[ix++]; uint32_t os = eval_holdem(o7, 7); if (os > bo) bo = os; }
            if (ms > bo) w++; else if (ms == bo) ti++;
        }
        float wp = ((float)w / IT) * 100.0f, tp = ((float)ti / IT) * 100.0f, eq = wp + tp * 0.5f, fair = 100.0f / (opps + 1);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (gen != self->_hGen) return;
            self.hHandLbl.text = [NSString stringWithFormat:@"Mana: %@", cName];
            self.hWinLbl.text  = [NSString stringWithFormat:@"WIN: %.1f%% | EGAL: %.1f%%", wp, tp];
            if (self.hEqFill.superview) { CGRect f = self.hEqFill.frame; f.size.width = fmaxf(2, self.hEqFill.superview.bounds.size.width * (eq / 100.0f)); self.hEqFill.frame = f; }
            [self applyAdviceToAct:self.hActLbl bar:self.hEqFill odds:self.hOddsLbl equity:eq fair:fair winPct:wp isOmaha:NO cardsSummary:cSum];
        });
    });
}

- (BOOL)oUsed:(int)c ex:(int)ex { for (int i = 0; i < 9; i++) if (i != ex && _oCards[i] == c) return YES; return NO; }
- (void)oSlotTapped:(UIButton *)b { int i = (int)b.tag; if (_oSlot == i && _oCards[i] >= 0) { _oCards[i] = -1; [self updateOmahaUI]; [self runOmahaSim]; return; } _oSlot = i; _oPend = -1; [self updateOmahaUI]; }
- (void)oRankTapped:(UIButton *)b { int r = (int)b.tag; if (r == -2) { if (_oCards[_oSlot] >= 0) _oCards[_oSlot] = -1; else if (_oSlot > 0) _oCards[--_oSlot] = -1; _oPend = -1; [self updateOmahaUI]; [self runOmahaSim]; return; } _oPend = r; [self updateOmahaUI]; }
- (void)oSuitTapped:(UIButton *)b { if (_oPend < 0) return; int c = (int)b.tag * 13 + _oPend; if ([self oUsed:c ex:_oSlot]) return; _oCards[_oSlot] = c; _oPend = -1; for (int s = 1; s <= 9; s++) { int n = (_oSlot + s) % 9; if (_oCards[n] < 0) { _oSlot = n; break; } } [self updateOmahaUI]; [self runOmahaSim]; }
- (void)oOppMinus { if (_oOpps > 1) { _oOpps--; [self updateOmahaUI]; [self runOmahaSim]; } }
- (void)oOppPlus  { if (_oOpps < 8) { _oOpps++; [self updateOmahaUI]; [self runOmahaSim]; } }
- (void)oClearTapped { for (int i = 0; i < 9; i++) _oCards[i] = -1; _oSlot = 0; _oPend = -1; _oGen++; _lastCardsHash = 0; [self updateOmahaUI]; }

- (void)updateOmahaUI {
    UIColor *acc = theme_acc(self.themeIdx);
    self.oOppLbl.text = [NSString stringWithFormat:@"Adversari: %d", _oOpps];
    for (int i = 0; i < 9; i++) {
        UIButton *sb = self.oSlotBtns[i]; int c = _oCards[i]; BOOL a = (i == _oSlot);
        if (c >= 0) { [sb setTitle:card_str(c) forState:UIControlStateNormal]; [sb setTitleColor:((c/13==1||c/13==2)?[UIColor colorWithRed:1 green:0.35 blue:0.42 alpha:1]:[UIColor whiteColor]) forState:UIControlStateNormal]; sb.backgroundColor = [UIColor colorWithWhite:1 alpha:0.15]; }
        else { [sb setTitle:(i<4?@"?":@"-") forState:UIControlStateNormal]; [sb setTitleColor:[UIColor grayColor] forState:UIControlStateNormal]; sb.backgroundColor = [UIColor colorWithWhite:1 alpha:0.05]; }
        sb.layer.borderColor = a ? acc.CGColor : [UIColor colorWithWhite:1 alpha:0.2].CGColor; sb.layer.borderWidth = a ? 2 : 1;
    }
    for (UIButton *rb in self.oRankBtns) { BOOL s = ((int)rb.tag == _oPend && _oPend >= 0); rb.backgroundColor = s ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1 alpha:0.09]; rb.layer.borderColor = s ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1 alpha:0.18].CGColor; }
    for (UIButton *sb in self.oSuitBtns) { BOOL u = (_oPend >= 0) && [self oUsed:((int)sb.tag * 13 + _oPend) ex:_oSlot]; sb.alpha = (_oPend < 0) ? 0.55 : (u ? 0.25 : 1.0); sb.backgroundColor = (_oPend >= 0 && !u) ? [acc colorWithAlphaComponent:0.3] : [UIColor colorWithWhite:1 alpha:0.07]; sb.layer.borderColor = (_oPend >= 0 && !u) ? acc.CGColor : [UIColor colorWithWhite:1 alpha:0.16].CGColor; }
}

- (void)runOmahaSim {
    if (_oCards[0] < 0 || _oCards[1] < 0 || _oCards[2] < 0 || _oCards[3] < 0) return;
    Hole4 hC; uint64_t um = 0; for (int i = 0; i < 4; i++) { hC.c[i] = _oCards[i]; um |= (1ULL << _oCards[i]); }
    Board5 bC; memset(&bC, 0, sizeof(bC)); int bc = 0;
    for (int i = 4; i < 9; i++) if (_oCards[i] >= 0) { bC.c[bc++] = _oCards[i]; um |= (1ULL << _oCards[i]); }
    NSString *cName = hand_name(eval_omaha_cur(hC.c, bC.c, bc));
    NSMutableString *cSum = [NSMutableString stringWithFormat:@"%@%@%@%@", card_str(hC.c[0]), card_str(hC.c[1]), card_str(hC.c[2]), card_str(hC.c[3])];
    if (bc > 0) { [cSum appendString:@"|"]; for (int i = 0; i < bc; i++) [cSum appendFormat:@" %@", card_str(bC.c[i])]; }
    int opps = _oOpps, gen = ++_oGen;

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        int dk[52], ds = 0; for (int c = 0; c < 52; c++) if (!(um & (1ULL << c))) dk[ds++] = c;
        const int IT = 1200; int nb = 5 - bc, nt = nb + opps * 4, w = 0, ti = 0;
        if (nt > ds) return;
        uint32_t rng = (uint32_t)(0x517CC1B7u ^ ((uint32_t)gen * 2654435761u) ^ ((uint32_t)hC.c[0] << 12));
        if (!rng) rng = 0xCAFEBABE;
        int sb[5], oh[4]; for (int i = 0; i < bc; i++) sb[i] = bC.c[i];
        for (int it = 0; it < IT; it++) {
            for (int k = 0; k < nt; k++) { int j = k + (int)(rng_next(&rng) % (uint32_t)(ds - k)); int tmp = dk[k]; dk[k] = dk[j]; dk[j] = tmp; }
            for (int b = 0; b < nb; b++) sb[bc + b] = dk[b];
            uint32_t ms = eval_omaha_5(hC.c, sb), bo = 0; int ix = nb;
            for (int o = 0; o < opps; o++) { oh[0]=dk[ix++]; oh[1]=dk[ix++]; oh[2]=dk[ix++]; oh[3]=dk[ix++]; uint32_t os = eval_omaha_5(oh, sb); if (os > bo) bo = os; }
            if (ms > bo) w++; else if (ms == bo) ti++;
        }
        float wp = ((float)w / IT) * 100.0f, tp = ((float)ti / IT) * 100.0f, eq = wp + tp * 0.5f, fair = 100.0f / (opps + 1);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (gen != self->_oGen) return;
            self.oHandLbl.text = [NSString stringWithFormat:@"Omaha: %@", cName];
            self.oWinLbl.text  = [NSString stringWithFormat:@"WIN: %.1f%% | EGAL: %.1f%%", wp, tp];
            if (self.oEqFill.superview) { CGRect f = self.oEqFill.frame; f.size.width = fmaxf(2, self.oEqFill.superview.bounds.size.width * (eq / 100.0f)); self.oEqFill.frame = f; }
            [self applyAdviceToAct:self.oActLbl bar:self.oEqFill odds:self.oOddsLbl equity:eq fair:fair winPct:wp isOmaha:YES cardsSummary:cSum];
        });
    });
}

// ============================================================
//  BLACKJACK + MIZE PROFIT CONTROLLERS
// ============================================================

- (void)bjDealerTapped:(UIButton *)b { _bjDealer = (int)b.tag; [self updateBlackjackUI]; }
- (void)bjModeTapped:(UIButton *)b   { _bjMode = (int)b.tag; _bjPlayer = (_bjMode==0)?16:((_bjMode==1)?18:8); [self updateBlackjackUI]; }
- (void)bjPlayerTapped:(UIButton *)b { _bjPlayer = (int)b.tag; [self updateBlackjackUI]; }
- (void)hiLoTapped:(UIButton *)b {
    int v = (int)b.tag; _hiLo = (v == 99) ? 0 : (_hiLo + v);
    self.hiLoLbl.text = [NSString stringWithFormat:@"Hi-Lo Count: %+d (%@)", _hiLo, _hiLo>=4?@"Avantaj":(_hiLo<=-4?@"Casa":@"Neutru")];
    self.hiLoLbl.textColor = (_hiLo>=4)?[UIColor systemGreenColor]:((_hiLo<=-4)?[UIColor systemRedColor]:[UIColor lightGrayColor]);
    [self updateBetUI];
}

- (double)betMult {
    if (_betStrat == 0) { static const double s[4] = {1,3,2,6}; return s[_stepIdx % 4]; }
    if (_betStrat == 1) { static const double s[3] = {1,2,4}; return s[_stepIdx % 3]; }
    if (_betStrat == 2) { static const double s[4] = {1,2,4,8}; return s[_stepIdx > 3 ? 3 : _stepIdx]; }
    return (_hiLo >= 7) ? 6.0 : ((_hiLo >= 5) ? 4.0 : ((_hiLo >= 3) ? 2.0 : 1.0));
}

- (void)betOutcomeTapped:(UIButton *)b {
    int o = (int)b.tag; double cur = _baseBet * [self betMult];
    if (o == 0 || o == 1) {
        _wins++; _profit += (o == 1) ? cur * 1.5 : cur;
        if (_betStrat == 0) _stepIdx = (_stepIdx + 1) % 4; else if (_betStrat == 1) _stepIdx = (_stepIdx + 1) % 3; else if (_betStrat == 2) _stepIdx = 0;
    } else if (o == 3) {
        _losses++; _profit -= cur;
        if (_betStrat == 0 || _betStrat == 1) _stepIdx = 0; else if (_betStrat == 2) _stepIdx = (_stepIdx >= 3) ? 0 : (_stepIdx + 1);
    }
    [self updateBetUI];
}
- (void)strategyTapped:(UIButton *)b { _betStrat = (int)b.tag; _stepIdx = 0; [self updateBetUI]; }
- (void)baseBetHalf   { if (_baseBet >= 200) _baseBet *= 0.5; [[NSUserDefaults standardUserDefaults] setDouble:_baseBet forKey:@"CV4_Bet"]; [self updateBetUI]; }
- (void)baseBetDouble { if (_baseBet <= 5e7) _baseBet *= 2.0; [[NSUserDefaults standardUserDefaults] setDouble:_baseBet forKey:@"CV4_Bet"]; [self updateBetUI]; }
- (void)resetSessionTapped { _stepIdx = 0; _profit = 0; _wins = 0; _losses = 0; [self updateBetUI]; }

- (void)updateBetUI {
    UIColor *acc = theme_acc(self.themeIdx);
    double m = [self betMult], nxt = _baseBet * m;
    self.nextBetLbl.text = [NSString stringWithFormat:@"PUNE MIZA: %@", fmt_chips(nxt)];
    self.baseBetLbl.text = [NSString stringWithFormat:@"Baza: %@", fmt_chips(_baseBet)];
    self.stepLbl.text = [NSString stringWithFormat:@"Pas %d • %.0fx miza", _stepIdx + 1, m];
    self.profitLbl.text = [NSString stringWithFormat:@"Profit: %@%@ | W:%d L:%d", _profit>0?@"+":@"", fmt_chips(_profit), _wins, _losses];
    self.profitLbl.textColor = (_profit>0)?[UIColor colorWithRed:0.3 green:1 blue:0.55 alpha:1]:((_profit<0)?[UIColor colorWithRed:1 green:0.35 blue:0.42 alpha:1]:[UIColor whiteColor]);
    double tw = _baseBet * 6.0, sl = -_baseBet * 8.0;
    if (_profit >= tw) { self.alertLbl.text = @"🔒 INCASEAZA PROFITUL!"; self.alertLbl.textColor = [UIColor colorWithRed:0.25 green:1 blue:0.5 alpha:1]; self.betResBox.layer.borderColor = self.alertLbl.textColor.CGColor; }
    else if (_profit <= sl) { self.alertLbl.text = @"🛑 STOP-LOSS — SCHIMBA MASA!"; self.alertLbl.textColor = [UIColor systemRedColor]; self.betResBox.layer.borderColor = [UIColor systemRedColor].CGColor; }
    else { self.alertLbl.text = [NSString stringWithFormat:@"Stop-Win: +%@ | Stop-Loss: %@", fmt_chips(tw), fmt_chips(sl)]; self.alertLbl.textColor = [UIColor lightGrayColor]; self.betResBox.layer.borderColor = [acc colorWithAlphaComponent:0.5].CGColor; }
    for (UIButton *sb in self.stratBtns) { BOOL s = ((int)sb.tag == _betStrat); sb.backgroundColor = s ? [acc colorWithAlphaComponent:0.82] : [UIColor colorWithWhite:1 alpha:0.08]; sb.layer.borderColor = s ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1 alpha:0.18].CGColor; }
}

- (void)updateBlackjackUI {
    UIColor *acc = theme_acc(self.themeIdx); int d = _bjDealer, p = _bjPlayer;
    for (UIButton *db in self.bjDBtns) { BOOL s = ((int)db.tag == d); db.backgroundColor = s ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1 alpha:0.08]; db.layer.borderColor = s ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1 alpha:0.18].CGColor; }
    for (UIButton *mb in self.bjMBtns) { BOOL s = ((int)mb.tag == _bjMode); mb.backgroundColor = s ? [acc colorWithAlphaComponent:0.80] : [UIColor colorWithWhite:1 alpha:0.08]; mb.layer.borderColor = s ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1 alpha:0.18].CGColor; }
    NSArray *pT; int pV[10]; int pC = 10;
    if (_bjMode == 0) { pT = @[@"≤8",@"9",@"10",@"11",@"12",@"13",@"14",@"15",@"16",@"17+"]; int t[10]={8,9,10,11,12,13,14,15,16,17}; memcpy(pV,t,sizeof(t)); }
    else if (_bjMode == 1) { pT = @[@"A+2",@"A+3",@"A+4",@"A+5",@"A+6",@"A+7",@"A+8",@"A+9",@"",@""]; int t[10]={13,14,15,16,17,18,19,20,0,0}; memcpy(pV,t,sizeof(t)); pC=8; }
    else { pT = @[@"2-2",@"3-3",@"4-4",@"5-5",@"6-6",@"7-7",@"8-8",@"9-9",@"10-10",@"A-A"]; int t[10]={2,3,4,5,6,7,8,9,10,11}; memcpy(pV,t,sizeof(t)); }
    for (int i = 0; i < 10; i++) {
        UIButton *pb = self.bjPBtns[i]; pb.hidden = (i >= pC);
        if (i < pC) { pb.tag = pV[i]; [pb setTitle:pT[i] forState:UIControlStateNormal]; BOOL s = (pV[i] == p); pb.backgroundColor = s ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1 alpha:0.08]; pb.layer.borderColor = s ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1 alpha:0.18].CGColor; }
    }
    NSString *act = @"HIT", *sub = @"Trage carte";
    UIColor *col = [UIColor colorWithRed:0.15 green:0.55 blue:1.0 alpha:0.85];
    if (_bjMode == 2) {
        if (p==11||p==8) { act=@"SPLIT"; sub=@"Imparte mereu A-A / 8-8"; }
        else if (p==10) { act=@"STAND"; sub=@"Nu sparge 20"; }
        else if (p==9) { if (d==7||d==10||d==11){act=@"STAND";sub=@"Ramai pe 18";} else{act=@"SPLIT";sub=@"Imparte vs dealer slab";} }
        else if (p==5) { if (d<=9){act=@"DOUBLE";sub=@"Dubleaza pe 10";} else{act=@"HIT";sub=@"Trage carte";} }
        else if ((p==7&&d<=7)||(p==6&&d<=6)||(p==4&&(d==5||d==6))||(p<=3&&d<=7)) { act=@"SPLIT"; sub=@"Imparte perechea"; }
    } else if (_bjMode == 1) {
        if (p>=19) { act=@"STAND"; sub=@"Stai pe mana mare"; }
        else if (p==18) { if (d>=3&&d<=6){act=@"DOUBLE";sub=@"Dubleaza (sau Stand)";} else if (d==2||d==7||d==8){act=@"STAND";sub=@"Stai pe Soft 18";} else{act=@"HIT";sub=@"Trage vs 9/10/A";} }
        else if ((p==17&&d>=3&&d<=6)||((p==15||p==16)&&d>=4&&d<=6)||(p<=14&&(d==5||d==6))) { act=@"DOUBLE"; sub=@"Dubleaza (altfel Hit)"; }
    } else {
        if (p>=17) { act=@"STAND"; sub=@"Stai de la 17+"; }
        else if (p>=13&&p<=16&&d<=6) { act=@"STAND"; sub=@"Lasa dealerul sa faca Bust"; }
        else if (p==12&&d>=4&&d<=6) { act=@"STAND"; sub=@"Stai vs 4, 5, 6"; }
        else if ((p==11&&d<=10)||(p==10&&d<=9)||(p==9&&d>=3&&d<=6)) { act=@"DOUBLE"; sub=@"Dubleaza acum!"; }
    }
    if ([act isEqualToString:@"STAND"]) col = [UIColor colorWithRed:0.12 green:0.75 blue:0.38 alpha:0.85];
    else if ([act isEqualToString:@"DOUBLE"]) col = [UIColor colorWithRed:0.90 green:0.65 blue:0.10 alpha:0.88];
    else if ([act isEqualToString:@"SPLIT"]) col = [UIColor colorWithRed:0.68 green:0.20 blue:0.98 alpha:0.88];

    self.bjResBox.backgroundColor = [col colorWithAlphaComponent:0.35]; self.bjResBox.layer.borderColor = col.CGColor;
    self.bjActLbl.text = act; self.bjSubLbl.text = sub;
    if (_liveScanOn && _autoMode == 2) {
        self.hudTopLbl.text = [NSString stringWithFormat:@"AUTO BJ: Dealer %@ vs Eu %d", d==11?@"A":@(d), p];
        self.hudMidLbl.text = [NSString stringWithFormat:@"FA: %@ • Miza %@", act, fmt_chips(_baseBet * [self betMult])];
        self.hudMidLbl.textColor = col; self.liveHud.layer.borderColor = col.CGColor;
        self.liveCardsLbl.text = self.hudTopLbl.text; self.liveAdviceLbl.text = self.hudMidLbl.text; self.liveAdviceLbl.textColor = col;
    }
}

// ============================================================
//  THEME, NAVIGATION & GESTURES
// ============================================================

- (void)applyThemeVisuals {
    UIColor *acc = theme_acc(self.themeIdx);
    apply_led(self.floatBar.layer, self.themeIdx, 7.5);
    apply_led(self.panel.layer, self.themeIdx, 12.0);
    self.creditLabel.textColor = acc;
    self.ledLine.colors = @[(__bridge id)[acc colorWithAlphaComponent:0.15].CGColor, (__bridge id)acc.CGColor, (__bridge id)[acc colorWithAlphaComponent:0.15].CGColor];
    self.hResBox.layer.borderColor = [acc colorWithAlphaComponent:0.45].CGColor;
    self.oResBox.layer.borderColor = [acc colorWithAlphaComponent:0.45].CGColor;
    UIView *bdg = [self.panel viewWithTag:9001]; if (bdg) bdg.backgroundColor = acc;
    UILabel *ft = (UILabel *)[self.panel viewWithTag:9002]; if (ft) ft.textColor = acc;
    self.liveSwitch.onTintColor = acc; self.alphaSlider.minimumTrackTintColor = acc; self.miniSwitch.onTintColor = acc;
    self.panel.alpha = self.menuAlpha;

    CGRect bf = self.floatBar.frame; bf.size = CGSizeMake(self.compactBar ? 74 : 94, self.compactBar ? 22 : 28);
    self.floatBar.frame = bf; self.floatBar.layer.cornerRadius = bf.size.height / 2.0;
    [self.floatBar setTitle:(self.compactBar ? @"danutxx" : @"danutxx AI") forState:UIControlStateNormal];

    for (UIButton *tb in self.tabButtons) { BOOL s = (tb.tag == self.activeTab); tb.backgroundColor = s ? [acc colorWithAlphaComponent:0.78] : [UIColor colorWithWhite:1 alpha:0.07]; tb.layer.borderColor = s ? acc.CGColor : [UIColor colorWithWhite:1 alpha:0.15].CGColor; self.tabScrolls[tb.tag].hidden = !s; }
    for (UIButton *ab in self.autoModeBtns) { BOOL s = ((int)ab.tag == _autoMode); ab.backgroundColor = s ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1 alpha:0.08]; ab.layer.borderColor = s ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1 alpha:0.18].CGColor; }
    for (UIButton *tb in self.themeBtns) { BOOL s = (tb.tag == self.themeIdx); UIColor *tc = theme_acc((int)tb.tag); tb.backgroundColor = s ? [tc colorWithAlphaComponent:0.80] : [UIColor colorWithWhite:1 alpha:0.07]; tb.layer.borderColor = s ? [UIColor whiteColor].CGColor : [tc colorWithAlphaComponent:0.55].CGColor; }
    self.alphaLbl.text = [NSString stringWithFormat:@"Opacitate: %.0f%%", self.menuAlpha * 100.0f];
    [self updateHoldemUI]; [self updateOmahaUI]; [self updateBlackjackUI]; [self updateBetUI];
    [self refreshOverlayRectCache];
}

- (void)togglePanel {
    UIWindow *w = [self activeWindow];
    if (w) { self.panel.center = CGPointMake(w.bounds.size.width / 2.0, w.bounds.size.height / 2.0); [w bringSubviewToFront:self.panel]; [w bringSubviewToFront:self.floatBar]; }
    self.panel.hidden = !self.panel.hidden;
    [self refreshOverlayRectCache];
}

- (void)hudTapped {
    self.activeTab = (_autoMode == 0) ? 1 : ((_autoMode == 1) ? 2 : 3);
    [self applyThemeVisuals];
    if (self.panel.hidden) [self togglePanel];
}

- (void)tabTapped:(UIButton *)b   { self.activeTab = (int)b.tag; [self applyThemeVisuals]; }
- (void)themeTapped:(UIButton *)b { self.themeIdx = (int)b.tag; [[NSUserDefaults standardUserDefaults] setInteger:self.themeIdx forKey:@"CV4_Th"]; [self applyThemeVisuals]; }
- (void)alphaChanged:(UISlider *)s { self.menuAlpha = s.value; [[NSUserDefaults standardUserDefaults] setFloat:self.menuAlpha forKey:@"CV4_Al"]; [self applyThemeVisuals]; }
- (void)miniBarChanged:(UISwitch *)s { self.compactBar = s.isOn ? 1 : 0; [[NSUserDefaults standardUserDefaults] setBool:(self.compactBar != 0) forKey:@"CV4_Min"]; [self applyThemeVisuals]; }

- (void)handlePan:(UIPanGestureRecognizer *)pan {
    UIView *v = pan.view, *sv = v.superview; if (!v || !sv) return;
    CGPoint t = [pan translationInView:sv];
    CGPoint c = CGPointMake(v.center.x + t.x, v.center.y + t.y);
    CGFloat hw = v.bounds.size.width / 2.0, hh = v.bounds.size.height / 2.0;
    if (c.x < hw) c.x = hw; if (c.x > sv.bounds.size.width - hw) c.x = sv.bounds.size.width - hw;
    if (c.y < hh) c.y = hh; if (c.y > sv.bounds.size.height - hh) c.y = sv.bounds.size.height - hh;
    v.center = c; [pan setTranslation:CGPointZero inView:sv];
    [self refreshOverlayRectCache];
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
// END_CASINOVIP_V4
