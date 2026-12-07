#import <UIKit/UIKit.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Vision/Vision.h>
#import <ReplayKit/ReplayKit.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// ============================================================
//  DANUTXX CASINO VIP v5 — SMART POKER/OMAHA AUTO-PLAY BOT
//  REPLAYKIT + 2-FRAME LOCK + EV/DRAW SHARK AI + AUTO-TAP
// ============================================================

typedef struct { int c[5]; } Board5;
typedef struct { int c[4]; } Hole4;
typedef struct { int card; float ux, uy, uw, uh; } DetCard;
typedef struct { BOOL ok; float cx, cy; double val; } BtnInfo;
typedef struct { BtnInfo fold, check, call, raise, allin; } TableBtns;
typedef struct { float cx, cy; double val; } ChipTok;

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
    if (t1 >= 0 && (t2 >= 0 || p1 >= 0))
        return (6u << 20) | ((uint32_t)t1 << 16) | ((uint32_t)(t2 > p1 ? t2 : p1) << 12);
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

// Calculeaza bonus de draw (Flush Draw / Open-Ended Straight Draw) pe Flop/Turn
static float compute_draw_bonus(const int *hole, int hn, const int *board, int bn) {
    if (bn != 3 && bn != 4) return 0.0f;
    float bonus = 0.0f;
    float mult = (bn == 3) ? 1.0f : 0.55f;

    uint8_t hs[4] = {0}, bs[4] = {0};
    uint16_t hm = 0, bm = 0;
    for (int i = 0; i < hn; i++) { hs[hole[i] / 13]++; hm |= (uint16_t)(1u << (hole[i] % 13)); }
    for (int i = 0; i < bn; i++) { bs[board[i] / 13]++; bm |= (uint16_t)(1u << (board[i] % 13)); }

    BOOL hasFlushDraw = NO;
    for (int s = 0; s < 4; s++) {
        if (hn == 2 && hs[s] >= 1 && (hs[s] + bs[s]) == 4) hasFlushDraw = YES;
        if (hn == 4 && hs[s] >= 2 && bs[s] >= 2) hasFlushDraw = YES;
    }
    if (hasFlushDraw) bonus += 8.5f * mult;

    uint16_t allm = hm | bm;
    BOOL hasOESD = NO;
    for (int low = 0; low <= 9; low++) {
        uint16_t win = (uint16_t)(0xF << low);
        if ((allm & win) == win && (hm & win) != 0) { hasOESD = YES; break; }
    }
    if (hasOESD) bonus += 6.5f * mult;
    return bonus;
}

static NSString *hand_name(uint32_t sc) {
    if (sc == 0xFFFFFFFFu) return @"PRE-FLOP";
    uint32_t c = sc >> 20, hi = (sc >> 16) & 0xF;
    switch (c) {
        case 8: return (hi == 12) ? @"CHINTA ROYALA" : @"CHINTA CULOARE";
        case 7: return @"CAREU";
        case 6: return @"FULL HOUSE";
        case 5: return @"CULOARE";
        case 4: return @"CHINTA";
        case 3: return @"SET (3x)";
        case 2: return @"2 PERECHI";
        case 1: return @"PERECHE";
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
    if (a >= 1e9) return [NSString stringWithFormat:@"%@%.2fB", sg, a / 1e9];
    if (a >= 1e6) return [NSString stringWithFormat:@"%@%.2fM", sg, a / 1e6];
    if (a >= 1e3) return [NSString stringWithFormat:@"%@%.1fK", sg, a / 1e3];
    return [NSString stringWithFormat:@"%@%.0f", sg, a];
}

static NSString *norm_ro(NSString *s) {
    if (!s) return @"";
    return [[s stringByFoldingWithOptions:(NSDiacriticInsensitiveSearch | NSCaseInsensitiveSearch) locale:nil] uppercaseString];
}

static double parse_chips_str(NSString *raw) {
    if (!raw || raw.length == 0) return -1.0;
    NSString *u = [raw uppercaseString];
    double mult = 1.0;
    BOOL hasSuffix = NO;
    for (NSUInteger i = 1; i < u.length; i++) {
        unichar p = [u characterAtIndex:i - 1], c = [u characterAtIndex:i];
        if (p >= '0' && p <= '9') {
            if (c == 'B') { mult = 1e9; hasSuffix = YES; }
            else if (c == 'M') { mult = 1e6; hasSuffix = YES; }
            else if (c == 'K') { mult = 1e3; hasSuffix = YES; }
        }
    }
    NSMutableString *num = [NSMutableString string];
    BOOL seenDot = NO;
    for (NSUInteger i = 0; i < u.length; i++) {
        unichar c = [u characterAtIndex:i];
        if (c >= '0' && c <= '9') [num appendFormat:@"%C", c];
        else if ((c == '.' || c == ',') && hasSuffix && !seenDot && num.length > 0) { [num appendString:@"."]; seenDot = YES; }
    }
    if (num.length == 0) return -1.0;
    double val = [num doubleValue] * mult;
    if (!hasSuffix && val < 100.0) return -1.0;
    return (val >= 50.0 && val < 1e13) ? val : -1.0;
}

// --- Pixel sampling (NV12 ReplayKit + BGRA) ---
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
        int cb = (int)uv[0] - 128, cr = (int)uv[1] - 128;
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

    // 1. Verifica fundal alb autentic de carte (respinge butoane/texte colorate)
    int whiteCnt = 0, totalCnt = 0, redCnt = 0, blkCnt = 0;
    int sx0 = rx - rw / 4, sx1 = rx + rw + rw / 3;
    int sy0 = ry - rh / 5, sy1 = ry + rh + rh / 4;
    int step = (rw > 16) ? 2 : 1;
    for (int y = sy0; y <= sy1; y += step) {
        for (int x = sx0; x <= sx1; x += step) {
            int R, G, B;
            sample_rgb(b0, r0, w0, h0, b1, r1, w1, h1, planar, x, y, &R, &G, &B);
            totalCnt++;
            if (R > 168 && G > 168 && B > 168 && abs(R - B) < 36) whiteCnt++;
            else if (R > 125 && (R - G) > 38 && (R - B) > 38) redCnt++;
            else if (R < 100 && G < 100 && B < 100 && abs(R - B) < 35) blkCnt++;
        }
    }
    if (totalCnt == 0 || (whiteCnt * 100 / totalCnt) < 28) return -1;
    if (hintSuit >= 0) return hintSuit;

    // 2. Zona pip-ului de sub cifra
    int px0 = rx - rw / 3, px1 = rx + rw + rw / 3;
    int py0 = ry + (int)(rh * 0.92f), py1 = ry + (int)(rh * 2.25f);
    int pRed = 0, pBlk = 0;
    for (int y = py0; y <= py1; y += step) {
        for (int x = px0; x <= px1; x += step) {
            int R, G, B;
            sample_rgb(b0, r0, w0, h0, b1, r1, w1, h1, planar, x, y, &R, &G, &B);
            if (R > 120 && (R - G) > 34 && (R - B) > 34) pRed++;
            else if (R < 102 && G < 102 && B < 102 && abs(R - B) < 36) pBlk++;
        }
    }
    BOOL isRed = ((redCnt + pRed * 2) > (blkCnt + pBlk * 2));

    // 3. Geometrie simbol (Inima vs Romb / Pica vs Trefla)
    int minX = px1, maxX = px0, minY = py1, maxY = py0, inkPts = 0;
    for (int y = py0; y <= py1; y++) {
        for (int x = px0; x <= px1; x++) {
            int R, G, B;
            sample_rgb(b0, r0, w0, h0, b1, r1, w1, h1, planar, x, y, &R, &G, &B);
            BOOL hit = isRed ? (R > 120 && (R - G) > 32 && (R - B) > 32)
                             : (R < 105 && G < 105 && B < 105 && abs(R - B) < 38);
            if (hit) {
                if (x < minX) minX = x; if (x > maxX) maxX = x;
                if (y < minY) minY = y; if (y > maxY) maxY = y;
                inkPts++;
            }
        }
    }
    int pw = maxX - minX + 1, ph = maxY - minY + 1;
    if (inkPts < 8 || pw < 4 || ph < 4) return isRed ? 1 : 0;

    int topMid = 0, topSides = 0, topW = 0, botW = 0;
    for (int y = minY; y <= maxY; y++) {
        float ny = (float)(y - minY) / (float)ph;
        int rMin = maxX, rMax = minX;
        for (int x = minX; x <= maxX; x++) {
            int R, G, B;
            sample_rgb(b0, r0, w0, h0, b1, r1, w1, h1, planar, x, y, &R, &G, &B);
            BOOL hit = isRed ? (R > 120 && (R - G) > 32 && (R - B) > 32)
                             : (R < 105 && G < 105 && B < 105 && abs(R - B) < 38);
            if (hit) {
                if (x < rMin) rMin = x; if (x > rMax) rMax = x;
                float nx = (float)(x - minX) / (float)pw;
                if (ny < 0.28f) {
                    if (nx >= 0.38f && nx <= 0.62f) topMid++;
                    else if ((nx >= 0.10f && nx < 0.35f) || (nx > 0.65f && nx <= 0.90f)) topSides++;
                }
            }
        }
        int rwRow = (rMax >= rMin) ? (rMax - rMin + 1) : 0;
        if (ny < 0.36f) topW += rwRow; else if (ny > 0.64f) botW += rwRow;
    }
    if (isRed) return (topSides > topMid || topW > (int)(botW * 1.18f)) ? 1 : 2;
    return (topSides > topMid && topW >= (int)(botW * 1.05f)) ? 3 : 0;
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
    if ([s isEqualToString:@"10"] || [s isEqualToString:@"1O"] || [s isEqualToString:@"IO"] || [s isEqualToString:@"T"]) return 8;
    if (s.length != 1) return -1;
    switch ([s characterAtIndex:0]) {
        case '2': return 0; case '3': return 1; case '4': return 2; case '5': return 3;
        case '6': return 4; case '7': return 5; case '8': return 6; case '9': return 7;
        case 'J': return 9; case 'Q': return 10; case 'K': return 11; case 'A': return 12;
        default: return -1;
    }
}

// ============================================================
//  IN-PROCESS SYNTHETIC TAP ENGINE (AUTO-PLAY)
// ============================================================

static NSString *dispatch_synthetic_tap(UIWindow *win, CGPoint pt) {
    if (!win) return @"NoWin";
    UIView *target = [win hitTest:pt withEvent:nil];
    if (!target) target = win;
    NSString *clsName = NSStringFromClass([target class]) ?: @"View";

    @try {
        UITouch *touch = [[UITouch alloc] init];
        NSTimeInterval ts = [[NSProcessInfo processInfo] systemUptime];
        SEL sTs   = NSSelectorFromString(@"setTimestamp:");
        SEL sTap  = NSSelectorFromString(@"setTapCount:");
        SEL sIsT  = NSSelectorFromString(@"setIsTap:");
        SEL sWin  = NSSelectorFromString(@"setWindow:");
        SEL sView = NSSelectorFromString(@"setView:");
        SEL sLoc  = NSSelectorFromString(@"_setLocationInWindow:resetPrevious:");
        SEL sPh   = NSSelectorFromString(@"setPhase:");

        if ([touch respondsToSelector:sTs])   ((void (*)(id, SEL, NSTimeInterval))objc_msgSend)(touch, sTs, ts);
        if ([touch respondsToSelector:sTap])  ((void (*)(id, SEL, NSUInteger))objc_msgSend)(touch, sTap, 1);
        if ([touch respondsToSelector:sIsT])  ((void (*)(id, SEL, BOOL))objc_msgSend)(touch, sIsT, YES);
        if ([touch respondsToSelector:sWin])  ((void (*)(id, SEL, id))objc_msgSend)(touch, sWin, win);
        if ([touch respondsToSelector:sView]) ((void (*)(id, SEL, id))objc_msgSend)(touch, sView, target);
        if ([touch respondsToSelector:sLoc])  ((void (*)(id, SEL, CGPoint, BOOL))objc_msgSend)(touch, sLoc, pt, YES);
        if ([touch respondsToSelector:sPh])   ((void (*)(id, SEL, UITouchPhase))objc_msgSend)(touch, sPh, UITouchPhaseBegan);

        UIApplication *app = [UIApplication sharedApplication];
        SEL sEv  = NSSelectorFromString(@"_touchesEvent");
        UIEvent *ev = [app respondsToSelector:sEv] ? ((id (*)(id, SEL))objc_msgSend)(app, sEv) : nil;
        SEL sClr = NSSelectorFromString(@"_clearTouches");
        SEL sAdd = NSSelectorFromString(@"_addTouch:forDelayedDelivery:");
        BOOL useEv = (ev && [ev respondsToSelector:sClr] && [ev respondsToSelector:sAdd]);

        if (useEv) {
            ((void (*)(id, SEL))objc_msgSend)(ev, sClr);
            ((void (*)(id, SEL, id, BOOL))objc_msgSend)(ev, sAdd, touch, NO);
            [app sendEvent:ev];
        } else {
            [target touchesBegan:[NSSet setWithObject:touch] withEvent:ev];
        }

        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.075 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            @try {
                NSTimeInterval ts2 = [[NSProcessInfo processInfo] systemUptime];
                if ([touch respondsToSelector:sTs]) ((void (*)(id, SEL, NSTimeInterval))objc_msgSend)(touch, sTs, ts2);
                if ([touch respondsToSelector:sPh]) ((void (*)(id, SEL, UITouchPhase))objc_msgSend)(touch, sPh, UITouchPhaseEnded);
                if (useEv) {
                    [app sendEvent:ev];
                    ((void (*)(id, SEL))objc_msgSend)(ev, sClr);
                } else {
                    [target touchesEnded:[NSSet setWithObject:touch] withEvent:ev];
                }
                if ([target isKindOfClass:[UIControl class]]) {
                    [(UIControl *)target sendActionsForControlEvents:UIControlEventTouchUpInside];
                }
            } @catch (NSException *ex) {}
        });
    } @catch (NSException *ex) {
        return @"Err";
    }
    return clsName;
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
//  MAIN CONTROLLER — v5 SMART AUTO-PLAY BOT
// ============================================================

@interface CasinoVIPMenu : NSObject {
    int _hCards[7], _hSlot, _hPend, _hOpps, _hGen;
    int _oCards[9], _oSlot, _oPend, _oOpps, _oGen;
    int _bjDealer, _bjMode, _bjPlayer, _hiLo;

    // Live Scan & Auto-Play state
    BOOL _liveScanOn;
    BOOL _autoPlayOn;
    BOOL _scanBusy;
    BOOL _tapPending;
    int _autoMode;          // 0=POKER, 1=OMAHA, 2=BJ
    int _botStyle;          // 0=SAFE, 1=PRO(TAG), 2=AGRO
    double _lastScanTime;
    double _lastTapTime;
    int _raisesThisStreet;
    int _lastBoardCount;

    // 2-Frame consensus & hand lock
    int _candHole[4], _candHoleN, _candHoleStreak;
    int _candBoard[5], _candBoardN, _candBoardStreak;
    int _emptyHoleStreak;
    BOOL _handLocked;

    // Money & Buttons
    double _startStack, _detStack, _detPot, _detCall;
    TableBtns _lastBtns;
    float _lastEq, _lastFair, _lastWinPct, _lastDrawB;
    uint32_t _lastCat;
    NSString *_lastCardsStr;

    // Thread-safe overlay rect cache
    CGSize _winSizeCache;
    CGRect _barRectCache, _hudRectCache, _panelRectCache;
    BOOL _panelHiddenCache;
}

@property (nonatomic, assign) int themeIdx, compactBar, activeTab;
@property (nonatomic, assign) float menuAlpha;

@property (nonatomic, strong) UIButton *floatBar;
@property (nonatomic, strong) UIView *liveHud;
@property (nonatomic, strong) UIView *tapRing;
@property (nonatomic, strong) UILabel *hudTopLbl, *hudMidLbl, *hudBotLbl;
@property (nonatomic, strong) UIView *panel;
@property (nonatomic, strong) UILabel *creditLabel;
@property (nonatomic, strong) CAGradientLayer *ledLine;
@property (nonatomic, strong) NSMutableArray<UIButton *> *tabButtons;
@property (nonatomic, strong) NSMutableArray<UIScrollView *> *tabScrolls;

// Tab 0: BOT AI
@property (nonatomic, strong) UISwitch *liveSwitch, *autoPlaySwitch;
@property (nonatomic, strong) UILabel *liveStatusLbl, *autoStatusLbl;
@property (nonatomic, strong) NSMutableArray<UIButton *> *autoModeBtns, *styleBtns;
@property (nonatomic, strong) UILabel *botMoneyLbl, *botCardsLbl, *botBtnsLbl, *botBrainLbl;

// Tab 1: Hold'em
@property (nonatomic, strong) NSMutableArray<UIButton *> *hSlotBtns, *hRankBtns, *hSuitBtns;
@property (nonatomic, strong) UILabel *hOppLbl, *hHandLbl, *hWinLbl, *hActLbl, *hOddsLbl;
@property (nonatomic, strong) UIView *hResBox, *hEqFill;

// Tab 2: Omaha
@property (nonatomic, strong) NSMutableArray<UIButton *> *oSlotBtns, *oRankBtns, *oSuitBtns;
@property (nonatomic, strong) UILabel *oOppLbl, *oHandLbl, *oWinLbl, *oActLbl, *oOddsLbl;
@property (nonatomic, strong) UIView *oResBox, *oEqFill;

// Tab 3: BJ
@property (nonatomic, strong) NSMutableArray<UIButton *> *bjDBtns, *bjMBtns, *bjPBtns;
@property (nonatomic, strong) UIView *bjResBox;
@property (nonatomic, strong) UILabel *bjActLbl, *bjSubLbl, *hiLoLbl;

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
        for (int i = 0; i < 4; i++) _candHole[i] = -1;
        for (int i = 0; i < 5; i++) _candBoard[i] = -1;
        _hSlot = 0; _hPend = -1; _hOpps = 3; _hGen = 0;
        _oSlot = 0; _oPend = -1; _oOpps = 3; _oGen = 0;
        _bjDealer = 10; _bjMode = 0; _bjPlayer = 16; _hiLo = 0;
        _liveScanOn = NO; _autoPlayOn = NO; _scanBusy = NO; _tapPending = NO;
        _autoMode = 0; _botStyle = 1;
        _lastScanTime = 0; _lastTapTime = 0; _raisesThisStreet = 0; _lastBoardCount = 0;
        _candHoleN = 0; _candHoleStreak = 0; _candBoardN = 0; _candBoardStreak = 0;
        _emptyHoleStreak = 0; _handLocked = NO;
        _startStack = 0; _detStack = 0; _detPot = 0; _detCall = 0;
        memset(&_lastBtns, 0, sizeof(_lastBtns));
        _lastEq = 0; _lastFair = 25; _lastWinPct = 0; _lastDrawB = 0; _lastCat = 0;
        _lastCardsStr = @"--"; _panelHiddenCache = YES;

        self.themeIdx = 0; self.menuAlpha = 0.95f; self.compactBar = 1; self.activeTab = 0;
        self.tabButtons = [NSMutableArray array]; self.tabScrolls = [NSMutableArray array];
        self.autoModeBtns = [NSMutableArray array]; self.styleBtns = [NSMutableArray array];
        self.hSlotBtns = [NSMutableArray array]; self.hRankBtns = [NSMutableArray array]; self.hSuitBtns = [NSMutableArray array];
        self.oSlotBtns = [NSMutableArray array]; self.oRankBtns = [NSMutableArray array]; self.oSuitBtns = [NSMutableArray array];
        self.bjDBtns = [NSMutableArray array]; self.bjMBtns = [NSMutableArray array]; self.bjPBtns = [NSMutableArray array];
        self.themeBtns = [NSMutableArray array];

        NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
        if ([ud objectForKey:@"CV5_Th"])  self.themeIdx   = (int)[ud integerForKey:@"CV5_Th"];
        if ([ud objectForKey:@"CV5_Al"])  self.menuAlpha  = [ud floatForKey:@"CV5_Al"];
        if ([ud objectForKey:@"CV5_Min"]) self.compactBar = [ud boolForKey:@"CV5_Min"] ? 1 : 0;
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

- (UIButton *)miniBtn:(CGRect)f t:(NSString *)t sel:(SEL)sel {
    UIButton *b = [UIButton buttonWithType:UIButtonTypeSystem];
    b.frame = f; b.backgroundColor = [UIColor colorWithWhite:1 alpha:0.12]; b.layer.cornerRadius = 6;
    [b setTitle:t forState:UIControlStateNormal]; [b setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
    b.titleLabel.font = [UIFont boldSystemFontOfSize:9.8];
    [b addTarget:self action:sel forControlEvents:UIControlEventTouchUpInside];
    return b;
}

- (void)refreshRectCache {
    UIWindow *w = [self activeWindow];
    if (w) _winSizeCache = w.bounds.size;
    _barRectCache = self.floatBar ? self.floatBar.frame : CGRectZero;
    _hudRectCache = (self.liveHud && !self.liveHud.hidden) ? self.liveHud.frame : CGRectZero;
    _panelRectCache = self.panel ? self.panel.frame : CGRectZero;
    _panelHiddenCache = self.panel ? self.panel.hidden : YES;
}

- (void)flashTapRingAt:(CGPoint)pt color:(UIColor *)col {
    UIWindow *w = [self activeWindow];
    if (!w || !self.tapRing) return;
    self.tapRing.center = pt;
    self.tapRing.layer.borderColor = col.CGColor;
    self.tapRing.backgroundColor = [col colorWithAlphaComponent:0.25];
    self.tapRing.hidden = NO;
    self.tapRing.alpha = 1.0;
    self.tapRing.transform = CGAffineTransformMakeScale(0.6, 0.6);
    [UIView animateWithDuration:0.35 animations:^{
        self.tapRing.transform = CGAffineTransformMakeScale(1.35, 1.35);
        self.tapRing.alpha = 0.0;
    } completion:^(BOOL finished) {
        self.tapRing.hidden = YES;
    }];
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

        self.tapRing = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 32, 32)];
        self.tapRing.layer.cornerRadius = 16;
        self.tapRing.layer.borderWidth = 2.5;
        self.tapRing.userInteractionEnabled = NO;
        self.tapRing.hidden = YES;

        self.liveHud = [[UIView alloc] initWithFrame:CGRectMake(14, 90, 226, 56)];
        self.liveHud.backgroundColor = [UIColor colorWithRed:0.05 green:0.03 blue:0.10 alpha:0.92];
        self.liveHud.layer.cornerRadius = 10; self.liveHud.layer.borderWidth = 1.4;
        self.liveHud.hidden = YES;
        [self.liveHud addGestureRecognizer:[[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(handlePan:)]];
        [self.liveHud addGestureRecognizer:[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(hudTapped)]];

        self.hudTopLbl = [self lbl:CGRectMake(7, 3, 212, 14) t:@"BOT v5: Astept carti..." sz:9.3 b:YES c:[UIColor lightGrayColor]];
        self.hudMidLbl = [self lbl:CGRectMake(7, 18, 212, 18) t:@"WIN: --% | BOT: STANDBY" sz:10.8 b:YES c:[UIColor whiteColor]];
        self.hudBotLbl = [self lbl:CGRectMake(7, 37, 212, 14) t:@"Bani: -- | Pot: -- | Btn: --" sz:9.0 b:YES c:[UIColor colorWithRed:0.70 green:0.88 blue:1 alpha:1]];
        [self.liveHud addSubview:self.hudTopLbl]; [self.liveHud addSubview:self.hudMidLbl]; [self.liveHud addSubview:self.hudBotLbl];

        CGFloat pW = 290.0, pH = 304.0;
        self.panel = [[UIView alloc] initWithFrame:CGRectMake(0, 0, pW, pH)];
        self.panel.backgroundColor = [UIColor colorWithRed:0.05 green:0.03 blue:0.09 alpha:0.96];
        self.panel.layer.cornerRadius = 15; self.panel.hidden = YES;

        UIView *inner = [[UIView alloc] initWithFrame:self.panel.bounds];
        inner.layer.cornerRadius = 15; inner.clipsToBounds = YES;
        [self.panel addSubview:inner];

        [inner addSubview:[self lbl:CGRectMake(12, 7, 110, 16) t:@"DANUTXX" sz:13.5 b:YES c:[UIColor whiteColor]]];
        UILabel *badge = [self lbl:CGRectMake(83, 8, 60, 14) t:@"BOT v5" sz:9 b:YES c:[UIColor blackColor]];
        badge.textAlignment = NSTextAlignmentCenter; badge.layer.cornerRadius = 4; badge.clipsToBounds = YES; badge.tag = 9001;
        [inner addSubview:badge];

        self.creditLabel = [self lbl:CGRectMake(12, 23, 235, 13) t:@"made by danutxx • Auto-Play Shark AI" sz:9.2 b:YES c:[UIColor whiteColor]];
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

        NSArray *tNames = @[@"BOT AI", @"POKER", @"OMAHA", @"BJ", @"VIP"];
        CGFloat tPad = 8.0, tGap = 4.0, tW = (pW - tPad * 2 - tGap * 4) / 5.0;
        for (int i = 0; i < 5; i++) {
            UIButton *tb = [UIButton buttonWithType:UIButtonTypeCustom];
            tb.frame = CGRectMake(tPad + i * (tW + tGap), 44, tW, 24);
            tb.layer.cornerRadius = 6.5; tb.layer.borderWidth = 1.0; tb.tag = i;
            [tb setTitle:tNames[i] forState:UIControlStateNormal]; [tb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            tb.titleLabel.font = [UIFont boldSystemFontOfSize:9.3];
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

        // ==================== TAB 0: BOT AI & AUTO-PLAY ====================
        UIScrollView *sBot = self.tabScrolls[0]; CGFloat y = 5.0;

        UIView *c1 = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 40)];
        c1.backgroundColor = [UIColor colorWithWhite:1 alpha:0.07]; c1.layer.cornerRadius = 8;
        c1.layer.borderWidth = 1; c1.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.16].CGColor;
        [sBot addSubview:c1];
        [c1 addSubview:[self lbl:CGRectMake(8, 4, 200, 15) t:@"1. Scanare Ecran LIVE" sz:10.5 b:YES c:[UIColor whiteColor]]];
        self.liveStatusLbl = [self lbl:CGRectMake(8, 20, 200, 14) t:@"Oprit — accepta 'Record Screen'" sz:9.0 b:NO c:[UIColor lightGrayColor]];
        [c1 addSubview:self.liveStatusLbl];
        self.liveSwitch = [[UISwitch alloc] initWithFrame:CGRectMake(fullW - 54, 5, 0, 0)];
        self.liveSwitch.transform = CGAffineTransformMakeScale(0.68, 0.68);
        [self.liveSwitch addTarget:self action:@selector(liveSwitchChanged:) forControlEvents:UIControlEventValueChanged];
        [c1 addSubview:self.liveSwitch];
        y += 45.0;

        UIView *c2 = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 40)];
        c2.backgroundColor = [UIColor colorWithRed:0.55 green:0.10 blue:0.95 alpha:0.16]; c2.layer.cornerRadius = 8;
        c2.layer.borderWidth = 1; c2.layer.borderColor = [UIColor colorWithRed:0.74 green:0.28 blue:1 alpha:0.5].CGColor;
        [sBot addSubview:c2];
        [c2 addSubview:[self lbl:CGRectMake(8, 4, 200, 15) t:@"2. AUTO-PLAY (Joaca Singur)" sz:10.5 b:YES c:[UIColor whiteColor]]];
        self.autoStatusLbl = [self lbl:CGRectMake(8, 20, 200, 14) t:@"Oprit — porneste dupa Scanare" sz:9.0 b:NO c:[UIColor lightGrayColor]];
        [c2 addSubview:self.autoStatusLbl];
        self.autoPlaySwitch = [[UISwitch alloc] initWithFrame:CGRectMake(fullW - 54, 5, 0, 0)];
        self.autoPlaySwitch.transform = CGAffineTransformMakeScale(0.68, 0.68);
        [self.autoPlaySwitch addTarget:self action:@selector(autoPlayChanged:) forControlEvents:UIControlEventValueChanged];
        [c2 addSubview:self.autoPlaySwitch];
        y += 46.0;

        NSArray *amN = @[@"POKER", @"OMAHA", @"BLACKJACK"]; CGFloat amW = (fullW - 8.0) / 3.0;
        for (int i = 0; i < 3; i++) {
            UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
            b.frame = CGRectMake(pad + i * (amW + 4.0), y, amW, 24); b.layer.cornerRadius = 6; b.layer.borderWidth = 1; b.tag = i;
            [b setTitle:amN[i] forState:UIControlStateNormal]; [b setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; b.titleLabel.font = [UIFont boldSystemFontOfSize:9.5];
            [b addTarget:self action:@selector(autoModeTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBot addSubview:b]; [self.autoModeBtns addObject:b];
        }
        y += 29.0;

        NSArray *stN = @[@"SAFE (Tight)", @"PRO (Shark)", @"AGRO"];
        for (int i = 0; i < 3; i++) {
            UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
            b.frame = CGRectMake(pad + i * (amW + 4.0), y, amW, 22); b.layer.cornerRadius = 6; b.layer.borderWidth = 1; b.tag = i;
            [b setTitle:stN[i] forState:UIControlStateNormal]; [b setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; b.titleLabel.font = [UIFont boldSystemFontOfSize:9.2];
            [b addTarget:self action:@selector(styleTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBot addSubview:b]; [self.styleBtns addObject:b];
        }
        y += 28.0;

        UIView *dBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 84)];
        dBox.backgroundColor = [UIColor colorWithWhite:1 alpha:0.06]; dBox.layer.cornerRadius = 8;
        dBox.layer.borderWidth = 1; dBox.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.15].CGColor;
        [sBot addSubview:dBox];
        self.botMoneyLbl = [self lbl:CGRectMake(7, 4, fullW - 14, 14) t:@"Bani: -- | Pot: -- | Call: --" sz:9.3 b:YES c:[UIColor colorWithRed:0.65 green:0.90 blue:1 alpha:1]];
        self.botCardsLbl = [self lbl:CGRectMake(7, 20, fullW - 14, 15) t:@"Carti: Astept scanarea..." sz:9.8 b:YES c:[UIColor whiteColor]];
        self.botBtnsLbl  = [self lbl:CGRectMake(7, 37, fullW - 14, 14) t:@"Butoane detectate: Niciunul" sz:9.2 b:YES c:[UIColor lightGrayColor]];
        self.botBrainLbl = [self lbl:CGRectMake(7, 53, fullW - 14, 27) t:@"AI: Porneste Scanare + Auto-Play, inchide meniul (✕)." sz:9.0 b:NO c:[UIColor lightGrayColor]];
        self.botBrainLbl.numberOfLines = 2;
        [dBox addSubview:self.botMoneyLbl]; [dBox addSubview:self.botCardsLbl]; [dBox addSubview:self.botBtnsLbl]; [dBox addSubview:self.botBrainLbl];
        y += 90.0;

        UIButton *tBtn = [self miniBtn:CGRectMake(pad, y, (fullW - 6) / 2.0, 26) t:@"⚡ TEST TAP" sel:@selector(testTapTapped)];
        tBtn.backgroundColor = [UIColor colorWithRed:0.15 green:0.65 blue:0.95 alpha:0.45];
        UIButton *rBtn = [self miniBtn:CGRectMake(pad + (fullW - 6) / 2.0 + 6, y, (fullW - 6) / 2.0, 26) t:@"Reset Bani/Mana" sel:@selector(resetBotSession)];
        rBtn.backgroundColor = [UIColor colorWithRed:0.85 green:0.18 blue:0.35 alpha:0.40];
        [sBot addSubview:tBtn]; [sBot addSubview:rBtn];
        y += 34.0;
        sBot.contentSize = CGSizeMake(pW, y);

        // ==================== TAB 1: POKER ====================
        UIScrollView *sH = self.tabScrolls[1]; y = 5.0;
        [sH addSubview:[self lbl:CGRectMake(pad, y, fullW, 12) t:@"MANA (2) + MASA (tap pe carte pt corectie rapida)" sz:8.8 b:YES c:[UIColor lightGrayColor]]];
        y += 14.0;
        CGFloat sx = pad;
        for (int i = 0; i < 7; i++) {
            CGFloat w = (i < 2) ? 38.5 : 35.0;
            UIButton *sb = [UIButton buttonWithType:UIButtonTypeCustom];
            sb.frame = CGRectMake(sx, y, w, 27); sb.layer.cornerRadius = 6; sb.layer.borderWidth = 1.2; sb.tag = i;
            sb.titleLabel.font = [UIFont boldSystemFontOfSize:11.5];
            [sb addTarget:self action:@selector(hSlotTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sH addSubview:sb]; [self.hSlotBtns addObject:sb];
            sx += w + ((i == 1) ? 7.0 : 2.5);
        }
        y += 32.0;
        self.hResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 78)];
        self.hResBox.backgroundColor = [UIColor colorWithWhite:1 alpha:0.06]; self.hResBox.layer.cornerRadius = 9; self.hResBox.layer.borderWidth = 1;
        [sH addSubview:self.hResBox];
        self.hHandLbl = [self lbl:CGRectMake(8, 4, fullW - 16, 15) t:@"Alege 2 carti" sz:10 b:YES c:[UIColor lightGrayColor]];
        self.hWinLbl  = [self lbl:CGRectMake(8, 19, fullW - 16, 17) t:@"WIN: --% | EGAL: --%" sz:12 b:YES c:[UIColor whiteColor]];
        UIView *hb = [[UIView alloc] initWithFrame:CGRectMake(8, 38, fullW - 16, 6)];
        hb.backgroundColor = [UIColor colorWithWhite:1 alpha:0.12]; hb.layer.cornerRadius = 3; hb.clipsToBounds = YES;
        self.hEqFill = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 2, 6)]; self.hEqFill.layer.cornerRadius = 3; [hb addSubview:self.hEqFill];
        self.hActLbl  = [self lbl:CGRectMake(8, 47, fullW - 16, 15) t:@"DECIZIE: --" sz:10.3 b:YES c:[UIColor whiteColor]];
        self.hOddsLbl = [self lbl:CGRectMake(8, 62, fullW - 16, 13) t:@"Pot Odds: --" sz:9.0 b:NO c:[UIColor lightGrayColor]];
        [self.hResBox addSubview:self.hHandLbl]; [self.hResBox addSubview:self.hWinLbl]; [self.hResBox addSubview:hb];
        [self.hResBox addSubview:self.hActLbl]; [self.hResBox addSubview:self.hOddsLbl];
        y += 84.0;
        self.hOppLbl = [self lbl:CGRectMake(pad, y, 88, 23) t:@"Adversari: 3" sz:10.5 b:YES c:[UIColor whiteColor]]; [sH addSubview:self.hOppLbl];
        [self addOppBar:sH y:y pad:pad fullW:fullW m:@selector(hOppMinus) p:@selector(hOppPlus) c:@selector(hClearTapped)];
        y += 28.0;
        y = [self addKeyboard:sH y:y pad:pad fullW:fullW rArr:self.hRankBtns sArr:self.hSuitBtns rSel:@selector(hRankTapped:) sSel:@selector(hSuitTapped:)];
        sH.contentSize = CGSizeMake(pW, y);

        // ==================== TAB 2: OMAHA ====================
        UIScrollView *sO = self.tabScrolls[2]; y = 5.0;
        [sO addSubview:[self lbl:CGRectMake(pad, y, fullW, 12) t:@"OMAHA (4 CARTI MANA + 5 MASA)" sz:8.8 b:YES c:[UIColor lightGrayColor]]];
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
        self.oResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 78)];
        self.oResBox.backgroundColor = [UIColor colorWithWhite:1 alpha:0.06]; self.oResBox.layer.cornerRadius = 9; self.oResBox.layer.borderWidth = 1;
        [sO addSubview:self.oResBox];
        self.oHandLbl = [self lbl:CGRectMake(8, 4, fullW - 16, 15) t:@"Alege 4 carti" sz:10 b:YES c:[UIColor lightGrayColor]];
        self.oWinLbl  = [self lbl:CGRectMake(8, 19, fullW - 16, 17) t:@"WIN: --% | EGAL: --%" sz:12 b:YES c:[UIColor whiteColor]];
        UIView *ob = [[UIView alloc] initWithFrame:CGRectMake(8, 38, fullW - 16, 6)];
        ob.backgroundColor = [UIColor colorWithWhite:1 alpha:0.12]; ob.layer.cornerRadius = 3; ob.clipsToBounds = YES;
        self.oEqFill = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 2, 6)]; self.oEqFill.layer.cornerRadius = 3; [ob addSubview:self.oEqFill];
        self.oActLbl  = [self lbl:CGRectMake(8, 47, fullW - 16, 15) t:@"DECIZIE PLO: --" sz:10.3 b:YES c:[UIColor whiteColor]];
        self.oOddsLbl = [self lbl:CGRectMake(8, 62, fullW - 16, 13) t:@"Pot Odds: --" sz:9.0 b:NO c:[UIColor lightGrayColor]];
        [self.oResBox addSubview:self.oHandLbl]; [self.oResBox addSubview:self.oWinLbl]; [self.oResBox addSubview:ob];
        [self.oResBox addSubview:self.oActLbl]; [self.oResBox addSubview:self.oOddsLbl];
        y += 84.0;
        self.oOppLbl = [self lbl:CGRectMake(pad, y, 88, 23) t:@"Adversari: 3" sz:10.5 b:YES c:[UIColor whiteColor]]; [sO addSubview:self.oOppLbl];
        [self addOppBar:sO y:y pad:pad fullW:fullW m:@selector(oOppMinus) p:@selector(oOppPlus) c:@selector(oClearTapped)];
        y += 28.0;
        y = [self addKeyboard:sO y:y pad:pad fullW:fullW rArr:self.oRankBtns sArr:self.oSuitBtns rSel:@selector(oRankTapped:) sSel:@selector(oSuitTapped:)];
        sO.contentSize = CGSizeMake(pW, y);

        // ==================== TAB 3: BLACKJACK ====================
        UIScrollView *sBJ = self.tabScrolls[3]; y = 5.0;
        self.bjResBox = [[UIView alloc] initWithFrame:CGRectMake(pad, y, fullW, 48)];
        self.bjResBox.layer.cornerRadius = 9; self.bjResBox.layer.borderWidth = 1.2;
        [sBJ addSubview:self.bjResBox];
        self.bjActLbl = [self lbl:CGRectMake(8, 4, fullW - 16, 22) t:@"HIT" sz:17 b:YES c:[UIColor whiteColor]];
        self.bjActLbl.textAlignment = NSTextAlignmentCenter; [self.bjResBox addSubview:self.bjActLbl];
        self.bjSubLbl = [self lbl:CGRectMake(8, 27, fullW - 16, 15) t:@"" sz:9.5 b:YES c:[UIColor colorWithWhite:0.92 alpha:1]];
        self.bjSubLbl.textAlignment = NSTextAlignmentCenter; [self.bjResBox addSubview:self.bjSubLbl];
        y += 54.0;

        NSArray *dN = @[@"2",@"3",@"4",@"5",@"6",@"7",@"8",@"9",@"10",@"A"]; int dV[10] = {2,3,4,5,6,7,8,9,10,11};
        CGFloat dW = (fullW - 16.0) / 5.0;
        for (int i = 0; i < 10; i++) {
            UIButton *db = [UIButton buttonWithType:UIButtonTypeCustom];
            db.frame = CGRectMake(pad + (i % 5) * (dW + 4.0), y + (i / 5) * 26.0, dW, 22);
            db.layer.cornerRadius = 5; db.layer.borderWidth = 1; db.tag = dV[i];
            [db setTitle:dN[i] forState:UIControlStateNormal]; [db setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; db.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
            [db addTarget:self action:@selector(bjDealerTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:db]; [self.bjDBtns addObject:db];
        }
        y += 56.0;
        NSArray *mN = @[@"HARD", @"SOFT (As)", @"PERECHE"]; CGFloat mW = (fullW - 10.0) / 3.0;
        for (int i = 0; i < 3; i++) {
            UIButton *mb = [UIButton buttonWithType:UIButtonTypeCustom];
            mb.frame = CGRectMake(pad + i * (mW + 5.0), y, mW, 22); mb.layer.cornerRadius = 5; mb.layer.borderWidth = 1; mb.tag = i;
            [mb setTitle:mN[i] forState:UIControlStateNormal]; [mb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; mb.titleLabel.font = [UIFont boldSystemFontOfSize:9.5];
            [mb addTarget:self action:@selector(bjModeTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:mb]; [self.bjMBtns addObject:mb];
        }
        y += 26.0;
        for (int i = 0; i < 10; i++) {
            UIButton *pb = [UIButton buttonWithType:UIButtonTypeCustom];
            pb.frame = CGRectMake(pad + (i % 5) * (dW + 4.0), y + (i / 5) * 26.0, dW, 22);
            pb.layer.cornerRadius = 5; pb.layer.borderWidth = 1; pb.tag = i;
            [pb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal]; pb.titleLabel.font = [UIFont boldSystemFontOfSize:10];
            [pb addTarget:self action:@selector(bjPlayerTapped:) forControlEvents:UIControlEventTouchUpInside];
            [sBJ addSubview:pb]; [self.bjPBtns addObject:pb];
        }
        y += 56.0;
        self.hiLoLbl = [self lbl:CGRectMake(pad, y, fullW, 14) t:@"Hi-Lo Count: 0" sz:9.8 b:YES c:[UIColor lightGrayColor]]; [sBJ addSubview:self.hiLoLbl];
        y += 16.0;
        NSArray *hlT = @[@"2-6 (+1)", @"7-9 (0)", @"10-A (-1)", @"Reset"]; int hlV[4] = {1, 0, -1, 99};
        CGFloat hlW = (fullW - 12.0) / 4.0;
        for (int i = 0; i < 4; i++) {
            UIButton *hb = [self miniBtn:CGRectMake(pad + i * (hlW + 4.0), y, hlW, 23) t:hlT[i] sel:@selector(hiLoTapped:)];
            hb.tag = hlV[i]; [sBJ addSubview:hb];
        }
        y += 32.0;
        sBJ.contentSize = CGSizeMake(pW, y);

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

        UILabel *ft = [self lbl:CGRectMake(pad, y, fullW, 18) t:@"★ CASINO VIP v5 BOT • made by danutxx ★" sz:10 b:YES c:[UIColor whiteColor]];
        ft.textAlignment = NSTextAlignmentCenter; ft.tag = 9002; [sV addSubview:ft]; y += 26.0;
        sV.contentSize = CGSizeMake(pW, y);

        [self applyThemeVisuals];
        [self updateHoldemUI]; [self updateOmahaUI]; [self updateBlackjackUI];
    }

    if (self.floatBar.superview != win) {
        [win addSubview:self.tapRing];
        [win addSubview:self.liveHud];
        [win addSubview:self.floatBar];
        [win addSubview:self.panel];
    }
    [win bringSubviewToFront:self.tapRing];
    [win bringSubviewToFront:self.liveHud];
    [win bringSubviewToFront:self.floatBar];
    [win bringSubviewToFront:self.panel];
    [self refreshRectCache];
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
//  BOT CONTROLS, TEST TAP & REPLAYKIT FULL-SCREEN ENGINE
// ============================================================

- (void)autoModeTapped:(UIButton *)b { _autoMode = (int)b.tag; [self resetHandLock]; [self applyThemeVisuals]; }
- (void)styleTapped:(UIButton *)b    { _botStyle = (int)b.tag; [self applyThemeVisuals]; }

- (void)resetHandLock {
    _handLocked = NO; _candHoleN = 0; _candHoleStreak = 0;
    _candBoardN = 0; _candBoardStreak = 0; _emptyHoleStreak = 0;
    _raisesThisStreet = 0; _lastBoardCount = 0;
}

- (void)resetBotSession {
    [self resetHandLock];
    _startStack = _detStack;
    for (int i = 0; i < 7; i++) _hCards[i] = -1;
    for (int i = 0; i < 9; i++) _oCards[i] = -1;
    [self updateHoldemUI]; [self updateOmahaUI];
    self.botBrainLbl.text = @"Sesiune resetata! Astept mana noua...";
}

- (void)performGameTapAtNormalizedX:(float)nx y:(float)ny label:(NSString *)lbl color:(UIColor *)col {
    UIWindow *win = [self activeWindow];
    if (!win) return;
    // Mic jitter uman ±5 px
    float jx = ((float)(arc4random_uniform(11)) - 5.0f);
    float jy = ((float)(arc4random_uniform(11)) - 5.0f);
    CGPoint pt = CGPointMake(nx * win.bounds.size.width + jx, ny * win.bounds.size.height + jy);

    // Opreste interactiunea pe overlay-ul nostru 1ms ca hitTest sa prinda jocul
    self.floatBar.userInteractionEnabled = NO;
    self.liveHud.userInteractionEnabled  = NO;
    self.panel.userInteractionEnabled    = NO;
    NSString *hitCls = dispatch_synthetic_tap(win, pt);
    self.floatBar.userInteractionEnabled = YES;
    self.liveHud.userInteractionEnabled  = YES;
    self.panel.userInteractionEnabled    = YES;

    [self flashTapRingAt:pt color:col];
    self.botBrainLbl.text = [NSString stringWithFormat:@"⚡ Apasat %@ pe [%@]", lbl, hitCls];
}

- (void)testTapTapped {
    UIWindow *w = [self activeWindow];
    if (!w) return;
    self.panel.hidden = YES;
    [self refreshRectCache];
    float tx = 0.50f, ty = 0.88f;
    NSString *lbl = @"TEST";
    if (_lastBtns.check.ok) { tx = _lastBtns.check.cx; ty = _lastBtns.check.cy; lbl = @"CHECK"; }
    else if (_lastBtns.call.ok) { tx = _lastBtns.call.cx; ty = _lastBtns.call.cy; lbl = @"CALL"; }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.35 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        [self performGameTapAtNormalizedX:tx y:ty label:lbl color:[UIColor cyanColor]];
    });
}

- (void)autoPlayChanged:(UISwitch *)sw {
    _autoPlayOn = sw.isOn;
    if (_autoPlayOn) {
        if (!_liveScanOn) {
            self.liveSwitch.on = YES;
            [self liveSwitchChanged:self.liveSwitch];
        }
        _startStack = _detStack;
        self.autoStatusLbl.text = @"ACTIV — Joaca singur cand e randul tau!";
        self.autoStatusLbl.textColor = [UIColor colorWithRed:0.25 green:1.0 blue:0.50 alpha:1];
    } else {
        self.autoStatusLbl.text = @"Oprit — doar sfaturi pe ecran";
        self.autoStatusLbl.textColor = [UIColor lightGrayColor];
    }
}

- (void)liveSwitchChanged:(UISwitch *)sw {
    RPScreenRecorder *rec = [RPScreenRecorder sharedRecorder];
    if (sw.isOn) {
        _liveScanOn = YES;
        self.liveHud.hidden = NO;
        [self refreshRectCache];
        self.liveStatusLbl.text = @"Cer permisiune Record Screen...";
        self.liveStatusLbl.textColor = [UIColor systemYellowColor];

        rec.microphoneEnabled = NO;
        rec.cameraEnabled = NO;
        [rec startCaptureWithHandler:^(CMSampleBufferRef sb, RPSampleBufferType type, NSError *err) {
            if (err || type != RPSampleBufferTypeVideo || !self->_liveScanOn) return;
            double now = CFAbsoluteTimeGetCurrent();
            if (self->_scanBusy || (now - self->_lastScanTime) < 0.70) return;
            CVPixelBufferRef pb = CMSampleBufferGetImageBuffer(sb);
            if (!pb) return;
            self->_scanBusy = YES;
            self->_lastScanTime = now;
            [self analyzeFrame:pb];
            self->_scanBusy = NO;
        } completionHandler:^(NSError *err) {
            dispatch_async(dispatch_get_main_queue(), ^{
                if (err) {
                    self->_liveScanOn = NO; self->_autoPlayOn = NO;
                    self.liveSwitch.on = NO; self.autoPlaySwitch.on = NO;
                    self.liveHud.hidden = YES;
                    self.liveStatusLbl.text = @"Anulat — apasa din nou & Record Screen";
                    self.liveStatusLbl.textColor = [UIColor systemRedColor];
                } else {
                    self.liveStatusLbl.text = @"ACTIV LIVE — Scanez masa!";
                    self.liveStatusLbl.textColor = [UIColor colorWithRed:0.25 green:1.0 blue:0.50 alpha:1];
                }
                [self refreshRectCache];
            });
        }];
    } else {
        _liveScanOn = NO; _autoPlayOn = NO;
        self.autoPlaySwitch.on = NO;
        self.liveHud.hidden = YES;
        self.liveStatusLbl.text = @"Oprit"; self.liveStatusLbl.textColor = [UIColor lightGrayColor];
        self.autoStatusLbl.text = @"Oprit"; self.autoStatusLbl.textColor = [UIColor lightGrayColor];
        [rec stopCaptureWithHandler:^(NSError *err) {}];
        [self refreshRectCache];
    }
}

- (BOOL)hitsOurUIX:(float)nx y:(float)ny {
    if (_winSizeCache.width < 10 || _winSizeCache.height < 10) return NO;
    CGPoint pt = CGPointMake(nx * _winSizeCache.width, ny * _winSizeCache.height);
    if (CGRectContainsPoint(CGRectInset(_barRectCache, -6, -6), pt)) return YES;
    if (!CGRectIsEmpty(_hudRectCache) && CGRectContainsPoint(CGRectInset(_hudRectCache, -6, -6), pt)) return YES;
    if (!_panelHiddenCache && CGRectContainsPoint(CGRectInset(_panelRectCache, -4, -4), pt)) return YES;
    return NO;
}

- (void)analyzeFrame:(CVPixelBufferRef)pb {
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

    TableBtns btns; memset(&btns, 0, sizeof(btns));
    ChipTok botNums[16]; int nBotNums = 0;
    double potFound = -1, stackFound = -1;
    BOOL potLabelSeen = NO; float potLx = 0.5f, potLy = 0.30f;

    DetCard holeC[6], boardC[8];
    int nHole = 0, nBoard = 0;
    int bjD = -1, bjPM = 0, bjPV = -1;
    float bestDD = 99.0f, bestPD = 99.0f;

    for (VNRecognizedTextObservation *obs in obsList) {
        VNRecognizedText *top = [obs topCandidates:1].firstObject;
        if (!top || top.string.length == 0) continue;
        CGRect vb = obs.boundingBox;
        float ux = (float)vb.origin.x;
        float uy = (float)(1.0 - (vb.origin.y + vb.size.height));
        float uw = (float)vb.size.width;
        float uh = (float)vb.size.height;
        float cx = ux + uw * 0.5f, cy = uy + uh * 0.5f;

        if ([self hitsOurUIX:cx y:cy]) continue;

        NSString *raw = top.string;
        NSString *up  = norm_ro(raw);
        double chipVal = parse_chips_str(raw);

        // 1. Detectie Butoane Actiune (zona de jos a ecranului)
        if (cy >= 0.72f) {
            if ([up containsString:@"FOLD"] || [up containsString:@"RENUNT"] || [up isEqualToString:@"PAS"] || [up containsString:@"ARUNC"]) {
                btns.fold = (BtnInfo){ YES, cx, cy, 0 };
                continue;
            }
            if ([up containsString:@"CHECK"] || [up containsString:@"VERIF"] || [up containsString:@"TREC"]) {
                btns.check = (BtnInfo){ YES, cx, cy, 0 };
                continue;
            }
            if ([up containsString:@"CALL"] || [up containsString:@"EGAL"] || [up containsString:@"PLAT"] || [up containsString:@"URMEZ"]) {
                btns.call = (BtnInfo){ YES, cx, cy, chipVal > 0 ? chipVal : 0 };
                continue;
            }
            if ([up containsString:@"ALL-IN"] || [up containsString:@"ALL IN"] || [up containsString:@"ALLIN"] || [up containsString:@"TOTUL"]) {
                btns.allin = (BtnInfo){ YES, cx, cy, chipVal > 0 ? chipVal : 0 };
                continue;
            }
            if ([up containsString:@"RAISE"] || [up containsString:@"MAREST"] || [up containsString:@"MARIR"] ||
                [up containsString:@"BET"] || [up containsString:@"PARIA"] || [up containsString:@"RIDIC"] || [up containsString:@"PLUS"]) {
                btns.raise = (BtnInfo){ YES, cx, cy, chipVal > 0 ? chipVal : 0 };
                continue;
            }
            if (chipVal > 0 && nBotNums < 16) {
                botNums[nBotNums++] = (ChipTok){ cx, cy, chipVal };
            }
        }

        // 2. Detectie POT / BANC (doar centrul mesei — ignora turneul din dreapta!)
        if (cy >= 0.16f && cy <= 0.48f && cx >= 0.28f && cx <= 0.72f) {
            if ([up containsString:@"POT"] || [up containsString:@"BANC"]) {
                potLabelSeen = YES; potLx = cx; potLy = cy;
                if (chipVal > 0) potFound = chipVal;
            } else if (chipVal > 0 && (potFound < 0 || (potLabelSeen && fabsf(cx - potLx) < 0.14f && fabsf(cy - potLy) < 0.08f))) {
                potFound = chipVal;
            }
        }

        // 3. Auto BJ
        if (_autoMode == 2) {
            NSString *cl = [up stringByReplacingOccurrencesOfString:@" " withString:@""];
            if (cy >= 0.10f && cy <= 0.45f && cx >= 0.25f && cx <= 0.75f) {
                int dv = -1;
                if ([cl containsString:@"1/11"] || [cl isEqualToString:@"A"] || [cl isEqualToString:@"11"]) dv = 11;
                else if ([cl isEqualToString:@"K"] || [cl isEqualToString:@"Q"] || [cl isEqualToString:@"J"]) dv = 10;
                else { int n = [cl intValue]; if (n >= 2 && n <= 11 && cl.length <= 2) dv = n; }
                if (dv > 0) { float d = fabsf(cx - 0.5f) + fabsf(cy - 0.28f); if (d < bestDD) { bestDD = d; bjD = dv; } }
            } else if (cy >= 0.46f && cy <= 0.84f && cx >= 0.22f && cx <= 0.78f) {
                int pm = -1, pv = -1;
                NSRange sl = [cl rangeOfString:@"/"];
                if (sl.location != NSNotFound) {
                    int lv = [[cl substringToIndex:sl.location] intValue];
                    int rv = [[cl substringFromIndex:sl.location + 1] intValue];
                    if (lv == 2 && rv == 12) { pm = 2; pv = 11; }
                    else if (rv >= 13 && rv <= 20) { pm = 1; pv = rv; }
                    else if (rv == 21) { pm = 0; pv = 17; }
                } else {
                    int n = [cl intValue];
                    if (n >= 4 && n <= 21 && cl.length <= 2) { pm = 0; pv = (n <= 8) ? 8 : ((n >= 17) ? 17 : n); }
                }
                if (pm >= 0) { float d = fabsf(cx - 0.5f) + fabsf(cy - 0.64f); if (d < bestPD) { bestPD = d; bjPM = pm; bjPV = pv; } }
            }
            continue;
        }

        // 4. Detectie Carti Poker/Omaha (strict in zona mesei + fundal alb verificat)
        if (cy < 0.24f || cy > 0.86f || cx < 0.18f || cx > 0.82f) continue;
        NSArray<NSString *> *parts = [raw componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
        int validP = 0; for (NSString *pt in parts) if (pt.length > 0) validP++;
        if (validP == 0 || validP > 3) continue;

        int pIdx = 0;
        for (NSString *pt in parts) {
            if (pt.length == 0) continue;
            int sh = -1;
            int rk = parse_rank_token(pt, &sh);
            if (rk >= 0) {
                float subW = uw / (float)validP;
                float subX = ux + pIdx * subW;
                int su = classify_suit_from_pb(pb, subX, uy, subW, uh, sh);
                if (su >= 0) {
                    int cid = su * 13 + rk;
                    DetCard dc = { cid, subX, uy, subW, uh };
                    if (cy >= 0.56f && cx >= 0.26f && cx <= 0.74f && nHole < 6) {
                        BOOL dup = NO; for (int k = 0; k < nHole; k++) if (holeC[k].card == cid) dup = YES;
                        if (!dup) holeC[nHole++] = dc;
                    } else if (cy < 0.56f && nBoard < 8) {
                        BOOL dup = NO; for (int k = 0; k < nBoard; k++) if (boardC[k].card == cid) dup = YES;
                        if (!dup) boardC[nBoard++] = dc;
                    }
                }
            }
            pIdx++;
        }
    }

    CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);

    // Asociaza sumele de sub butoane cu CALL / RAISE si extrage Stack-ul tau (centru-jos)
    for (int i = 0; i < nBotNums; i++) {
        ChipTok tk = botNums[i];
        BOOL attached = NO;
        if (btns.call.ok && btns.call.val <= 0 && fabsf(tk.cx - btns.call.cx) < 0.11f && fabsf(tk.cy - btns.call.cy) < 0.10f) {
            btns.call.val = tk.val; attached = YES;
        } else if (btns.raise.ok && btns.raise.val <= 0 && fabsf(tk.cx - btns.raise.cx) < 0.11f && fabsf(tk.cy - btns.raise.cy) < 0.10f) {
            btns.raise.val = tk.val; attached = YES;
        }
        if (!attached && tk.cx >= 0.34f && tk.cx <= 0.66f && tk.cy >= 0.78f) {
            if (stackFound < 0 || tk.val > stackFound) stackFound = tk.val;
        }
    }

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
        self->_lastBtns = btns;
        if (stackFound > 0) {
            self->_detStack = stackFound;
            if (self->_startStack <= 0) self->_startStack = stackFound;
        }
        if (potFound > 0) self->_detPot = potFound;
        self->_detCall = btns.call.ok ? btns.call.val : 0;

        NSString *bTag = [NSString stringWithFormat:@"%@%@%@%@",
                          btns.fold.ok  ? @"F " : @"",
                          btns.check.ok ? @"Ch " : @"",
                          btns.call.ok  ? @"Ca " : @"",
                          (btns.raise.ok || btns.allin.ok) ? @"R" : @""];
        if (bTag.length == 0) bTag = @"--";

        NSString *profStr = @"";
        if (self->_startStack > 0 && self->_detStack > 0) {
            double diff = self->_detStack - self->_startStack;
            profStr = [NSString stringWithFormat:@" (%@%@)", diff >= 0 ? @"+" : @"", fmt_chips(diff)];
        }
        self.botMoneyLbl.text = [NSString stringWithFormat:@"Bani:%@%@ | Pot:%@ | Call:%@",
                                 self->_detStack > 0 ? fmt_chips(self->_detStack) : @"--", profStr,
                                 self->_detPot > 0 ? fmt_chips(self->_detPot) : @"--",
                                 self->_detCall > 0 ? fmt_chips(self->_detCall) : @"--"];
        self.botBtnsLbl.text = [NSString stringWithFormat:@"Butoane pe ecran: [ %@ ]", bTag];
        self.hudBotLbl.text  = [NSString stringWithFormat:@"Bani:%@ | Pot:%@ | [%@]",
                                self->_detStack > 0 ? fmt_chips(self->_detStack) : @"--",
                                self->_detPot > 0 ? fmt_chips(self->_detPot) : @"--", bTag];

        if (modeSnap == 2) {
            if (bjD > 0 && bjPV > 0) { self->_bjDealer = bjD; self->_bjMode = bjPM; self->_bjPlayer = bjPV; [self updateBlackjackUI]; }
            return;
        }

        int needHole = (modeSnap == 1) ? 4 : 2;
        if (nHole == 0) {
            self->_emptyHoleStreak++;
            if (self->_emptyHoleStreak >= 3) {
                [self resetHandLock];
                self.hudTopLbl.text = @"BOT v5: Astept mana noua...";
                self.hudMidLbl.text = @"STANDBY (nu sunt carti)";
                self.hudMidLbl.textColor = [UIColor lightGrayColor];
            }
            return;
        }
        self->_emptyHoleStreak = 0;

        // 2-Frame Consensus pt Hole Cards
        BOOL changed = NO;
        if (!self->_handLocked && nHole >= needHole) {
            BOOL same = (self->_candHoleN == needHole);
            for (int i = 0; i < needHole && same; i++) if (self->_candHole[i] != hPack.c[i]) same = NO;
            if (same) {
                self->_candHoleStreak++;
            } else {
                self->_candHoleN = needHole;
                for (int i = 0; i < needHole; i++) self->_candHole[i] = hPack.c[i];
                self->_candHoleStreak = 1;
            }
            if (self->_candHoleStreak >= 2) {
                self->_handLocked = YES;
                self->_lastBoardCount = 0;
                self->_raisesThisStreet = 0;
                if (modeSnap == 0) {
                    self->_hCards[0] = hPack.c[0]; self->_hCards[1] = hPack.c[1];
                    for (int i = 2; i < 7; i++) self->_hCards[i] = -1;
                } else {
                    for (int i = 0; i < 4; i++) self->_oCards[i] = hPack.c[i];
                    for (int i = 4; i < 9; i++) self->_oCards[i] = -1;
                }
                changed = YES;
            }
        }

        // 2-Frame Consensus pt Board (3, 4 sau 5 carti)
        if (self->_handLocked && (nBoard == 3 || nBoard == 4 || nBoard == 5) && nBoard > self->_lastBoardCount) {
            BOOL sameB = (self->_candBoardN == nBoard);
            for (int i = 0; i < nBoard && sameB; i++) if (self->_candBoard[i] != bPack.c[i]) sameB = NO;
            if (sameB) self->_candBoardStreak++;
            else {
                self->_candBoardN = nBoard;
                for (int i = 0; i < nBoard; i++) self->_candBoard[i] = bPack.c[i];
                self->_candBoardStreak = 1;
            }
            if (self->_candBoardStreak >= 2) {
                self->_lastBoardCount = nBoard;
                self->_raisesThisStreet = 0;
                if (modeSnap == 0) { for (int i = 0; i < 5; i++) self->_hCards[2 + i] = (i < nBoard) ? bPack.c[i] : -1; }
                else               { for (int i = 0; i < 5; i++) self->_oCards[4 + i] = (i < nBoard) ? bPack.c[i] : -1; }
                changed = YES;
            }
        }

        if (changed) {
            if (modeSnap == 0) { [self updateHoldemUI]; [self runHoldemSim]; }
            else               { [self updateOmahaUI];  [self runOmahaSim];  }
        } else if (self->_handLocked) {
            // Daca cartile sunt deja blocate si e randul nostru (butoane vizibile), declanseaza creierul Auto-Play
            [self evaluateAutoPlayTurn];
        }
    });
}

// ============================================================
//  SHARK AI DECISION BRAIN + AUTO-PLAY SCHEDULER
// ============================================================

- (void)evaluateAutoPlayTurn {
    if (!_handLocked) return;
    TableBtns b = _lastBtns;
    BOOL myTurn = (b.fold.ok || b.check.ok || b.call.ok || b.raise.ok || b.allin.ok);

    float eq = _lastEq, fair = _lastFair, drawB = _lastDrawB, wp = _lastWinPct;
    uint32_t cat = _lastCat;
    double pot = _detPot, call = _detCall, st = _detStack;

    float agg = (_botStyle == 0) ? 1.12f : ((_botStyle == 2) ? 0.88f : 1.00f);
    float effEq = eq + drawB;
    float reqEq = (call > 0 && pot > 0) ? (float)(call / (pot + call) * 100.0) : (fair * 0.90f);

    // 0=FOLD, 1=CHECK, 2=CALL, 3=RAISE, 4=ALLIN
    int chosen = 0;
    NSString *reason = @"Mana slaba";

    if (cat >= 4 || eq >= fmaxf(68.0f * agg, fair * 1.95f * agg)) {
        chosen = (b.raise.ok) ? 3 : ((eq >= 82.0f && b.allin.ok) ? 4 : (b.call.ok ? 2 : 1));
        reason = @"MONSTRU — Value Max";
    } else if (eq >= fmaxf(52.0f * agg, fair * 1.40f * agg) || (cat >= 2 && eq >= fair * 1.15f)) {
        if (st > 0 && call > st * 0.40 && cat <= 1 && eq < 62.0f) {
            chosen = (eq >= reqEq + 5.0f && b.call.ok) ? 2 : 0;
            reason = @"Overbet vs 1 pereche";
        } else if (_raisesThisStreet < 1 && b.raise.ok) {
            chosen = 3;
            reason = @"Mana tare — Raise Value";
        } else {
            chosen = b.check.ok ? 1 : (b.call.ok ? 2 : 0);
            reason = @"Control pot / Call";
        }
    } else if (b.check.ok) {
        if (drawB >= 8.0f && eq >= fair * 1.05f && _botStyle >= 1 && _raisesThisStreet == 0 && b.raise.ok) {
            chosen = 3; reason = @"Semi-Bluff Draw tare";
        } else {
            chosen = 1; reason = @"Check gratis";
        }
    } else if (b.call.ok) {
        if (st > 0 && call > st * 0.30 && eq < 45.0f && drawB < 7.0f) {
            chosen = 0; reason = @"Call prea mare — Protectie";
        } else if (effEq >= reqEq + 3.0f * agg) {
            chosen = 2; reason = (drawB > 0) ? @"Call EV+ (cu Draw)" : @"Call EV+ (Pot Odds)";
        } else {
            chosen = 0; reason = @"Fold — Odds proaste";
        }
    } else {
        chosen = b.check.ok ? 1 : 0;
    }

    NSString *actStr = @"FOLD";
    UIColor *col = [UIColor colorWithRed:1 green:0.32 blue:0.38 alpha:1];
    BtnInfo targetBtn = b.fold;

    if (chosen == 4 && b.allin.ok) { actStr = @"ALL-IN"; targetBtn = b.allin; col = [UIColor colorWithRed:0.25 green:1 blue:0.50 alpha:1]; }
    else if (chosen == 3 && b.raise.ok) { actStr = @"RAISE"; targetBtn = b.raise; col = [UIColor colorWithRed:0.25 green:1 blue:0.50 alpha:1]; }
    else if (chosen == 2 && b.call.ok)  { actStr = @"CALL";  targetBtn = b.call;  col = [UIColor colorWithRed:0.35 green:0.85 blue:1.0 alpha:1]; }
    else if (chosen == 1 && b.check.ok) { actStr = @"CHECK"; targetBtn = b.check; col = [UIColor systemYellowColor]; }
    else if (b.check.ok) { actStr = @"CHECK"; targetBtn = b.check; col = [UIColor systemYellowColor]; chosen = 1; }
    else { actStr = @"FOLD"; targetBtn = b.fold; }

    self.hudTopLbl.text = [NSString stringWithFormat:@"%@ 🔒", _lastCardsStr];
    self.hudMidLbl.text = [NSString stringWithFormat:@"WIN %.0f%% → %@ (%@)", wp, actStr, reason];
    self.hudMidLbl.textColor = col;
    self.liveHud.layer.borderColor = col.CGColor;
    self.botCardsLbl.text = self.hudTopLbl.text;
    self.botBrainLbl.text = [NSString stringWithFormat:@"AI: %@ • %@ (Odds %.0f%%)", actStr, reason, reqEq];
    self.botBrainLbl.textColor = col;

    // Auto-Play Execution + Stop-Loss / Stop-Win Guard
    if (!_autoPlayOn || !myTurn || !targetBtn.ok || _tapPending) return;
    double now = CFAbsoluteTimeGetCurrent();
    if ((now - _lastTapTime) < 3.2) return;

    if (_startStack > 0 && _detStack > 0) {
        if (_detStack <= _startStack * 0.65) {
            _autoPlayOn = NO; self.autoPlaySwitch.on = NO;
            self.autoStatusLbl.text = @"🛑 STOP-LOSS (-35%) — Bot oprit!";
            self.autoStatusLbl.textColor = [UIColor systemRedColor];
            self.hudMidLbl.text = @"🛑 STOP-LOSS ATINS — PAUZA!";
            return;
        }
        if (_detStack >= _startStack * 1.60) {
            _autoPlayOn = NO; self.autoPlaySwitch.on = NO;
            self.autoStatusLbl.text = @"🔒 PROFIT +60% ATINS — Incaseaza!";
            self.autoStatusLbl.textColor = [UIColor colorWithRed:0.25 green:1 blue:0.5 alpha:1];
            self.hudMidLbl.text = @"🔒 PROFIT +60% — BOT OPRIT!";
            return;
        }
    }

    _tapPending = YES;
    double delay = 1.35 + ((double)arc4random_uniform(155) / 100.0); // 1.35s .. 2.90s uman
    self.hudMidLbl.text = [NSString stringWithFormat:@"⏳ %@ in %.1fs (WIN %.0f%%)", actStr, delay, wp];

    float tx = targetBtn.cx, ty = targetBtn.cy;
    int chosenSnap = chosen;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(delay * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        self->_tapPending = NO;
        if (!self->_autoPlayOn || !self->_liveScanOn) return;
        self->_lastTapTime = CFAbsoluteTimeGetCurrent();
        if (chosenSnap == 3 || chosenSnap == 4) self->_raisesThisStreet++;
        [self performGameTapAtNormalizedX:tx y:ty label:actStr color:col];
    });
}

// ============================================================
//  HOLD'EM + OMAHA MONTE CARLO CONTROLLERS
// ============================================================

- (BOOL)hUsed:(int)c ex:(int)ex { for (int i = 0; i < 7; i++) if (i != ex && _hCards[i] == c) return YES; return NO; }
- (void)hSlotTapped:(UIButton *)b { int i = (int)b.tag; if (_hSlot == i && _hCards[i] >= 0) { _hCards[i] = -1; [self updateHoldemUI]; [self runHoldemSim]; return; } _hSlot = i; _hPend = -1; [self updateHoldemUI]; }
- (void)hRankTapped:(UIButton *)b { int r = (int)b.tag; if (r == -2) { if (_hCards[_hSlot] >= 0) _hCards[_hSlot] = -1; else if (_hSlot > 0) _hCards[--_hSlot] = -1; _hPend = -1; [self updateHoldemUI]; [self runHoldemSim]; return; } _hPend = r; [self updateHoldemUI]; }
- (void)hSuitTapped:(UIButton *)b { if (_hPend < 0) return; int c = (int)b.tag * 13 + _hPend; if ([self hUsed:c ex:_hSlot]) return; _hCards[_hSlot] = c; _hPend = -1; for (int s = 1; s <= 7; s++) { int n = (_hSlot + s) % 7; if (_hCards[n] < 0) { _hSlot = n; break; } } [self updateHoldemUI]; [self runHoldemSim]; }
- (void)hOppMinus { if (_hOpps > 1) { _hOpps--; [self updateHoldemUI]; [self runHoldemSim]; } }
- (void)hOppPlus  { if (_hOpps < 8) { _hOpps++; [self updateHoldemUI]; [self runHoldemSim]; } }
- (void)hClearTapped { for (int i = 0; i < 7; i++) _hCards[i] = -1; _hSlot = 0; _hPend = -1; _hGen++; [self resetHandLock]; [self updateHoldemUI]; }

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
    uint32_t curSc = eval_holdem(cur, 2 + bc);
    uint32_t curCat = (bc >= 3) ? (curSc >> 20) : 0;
    int hArr[2] = {h0, h1};
    float drawB = compute_draw_bonus(hArr, 2, bC.c, bc);
    NSString *cName = hand_name(curSc);
    NSMutableString *cSum = [NSMutableString stringWithFormat:@"%@ %@", card_str(h0), card_str(h1)];
    if (bc > 0) { [cSum appendString:@" |"]; for (int i = 0; i < bc; i++) [cSum appendFormat:@" %@", card_str(bC.c[i])]; }
    int opps = _hOpps, gen = ++_hGen;

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        int dk[52], ds = 0; for (int c = 0; c < 52; c++) if (!(um & (1ULL << c))) dk[ds++] = c;
        const int IT = 2400; int nb = 5 - bc, nt = nb + opps * 2, w = 0, ti = 0;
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
            self->_lastEq = eq; self->_lastFair = fair; self->_lastWinPct = wp;
            self->_lastDrawB = drawB; self->_lastCat = curCat; self->_lastCardsStr = cSum;

            self.hHandLbl.text = [NSString stringWithFormat:@"Mana: %@%@", cName, drawB > 0 ? @" (+DRAW)" : @""];
            self.hWinLbl.text  = [NSString stringWithFormat:@"WIN: %.1f%% | EGAL: %.1f%%", wp, tp];
            if (self.hEqFill.superview) { CGRect f = self.hEqFill.frame; f.size.width = fmaxf(2, self.hEqFill.superview.bounds.size.width * (eq / 100.0f)); self.hEqFill.frame = f; }
            self.hActLbl.text  = (eq >= fair * 1.45f) ? @"DECIZIE: RAISE / VALUE BET" : ((eq >= fair * 0.90f) ? @"DECIZIE: CHECK / CALL EV+" : @"DECIZIE: FOLD LA RAISE");
            self.hActLbl.textColor = (eq >= fair * 1.45f) ? [UIColor colorWithRed:0.25 green:1 blue:0.5 alpha:1] : ((eq >= fair * 0.90f) ? [UIColor systemYellowColor] : [UIColor colorWithRed:1 green:0.32 blue:0.38 alpha:1]);
            self.hEqFill.backgroundColor = self.hActLbl.textColor;
            self.hOddsLbl.text = [NSString stringWithFormat:@"Call profitabil sub %.0f%% pot (Draw +%.0f%%)", eq, drawB];

            if (self->_autoMode == 0) [self evaluateAutoPlayTurn];
        });
    });
}

- (BOOL)oUsed:(int)c ex:(int)ex { for (int i = 0; i < 9; i++) if (i != ex && _oCards[i] == c) return YES; return NO; }
- (void)oSlotTapped:(UIButton *)b { int i = (int)b.tag; if (_oSlot == i && _oCards[i] >= 0) { _oCards[i] = -1; [self updateOmahaUI]; [self runOmahaSim]; return; } _oSlot = i; _oPend = -1; [self updateOmahaUI]; }
- (void)oRankTapped:(UIButton *)b { int r = (int)b.tag; if (r == -2) { if (_oCards[_oSlot] >= 0) _oCards[_oSlot] = -1; else if (_oSlot > 0) _oCards[--_oSlot] = -1; _oPend = -1; [self updateOmahaUI]; [self runOmahaSim]; return; } _oPend = r; [self updateOmahaUI]; }
- (void)oSuitTapped:(UIButton *)b { if (_oPend < 0) return; int c = (int)b.tag * 13 + _oPend; if ([self oUsed:c ex:_oSlot]) return; _oCards[_oSlot] = c; _oPend = -1; for (int s = 1; s <= 9; s++) { int n = (_oSlot + s) % 9; if (_oCards[n] < 0) { _oSlot = n; break; } } [self updateOmahaUI]; [self runOmahaSim]; }
- (void)oOppMinus { if (_oOpps > 1) { _oOpps--; [self updateOmahaUI]; [self runOmahaSim]; } }
- (void)oOppPlus  { if (_oOpps < 8) { _oOpps++; [self updateOmahaUI]; [self runOmahaSim]; } }
- (void)oClearTapped { for (int i = 0; i < 9; i++) _oCards[i] = -1; _oSlot = 0; _oPend = -1; _oGen++; [self resetHandLock]; [self updateOmahaUI]; }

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
    uint32_t curSc = eval_omaha_cur(hC.c, bC.c, bc);
    uint32_t curCat = (curSc == 0xFFFFFFFFu) ? 0 : (curSc >> 20);
    float drawB = compute_draw_bonus(hC.c, 4, bC.c, bc);
    NSString *cName = hand_name(curSc);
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
            self->_lastEq = eq; self->_lastFair = fair; self->_lastWinPct = wp;
            self->_lastDrawB = drawB; self->_lastCat = curCat; self->_lastCardsStr = cSum;

            self.oHandLbl.text = [NSString stringWithFormat:@"Omaha: %@%@", cName, drawB > 0 ? @" (+DRAW)" : @""];
            self.oWinLbl.text  = [NSString stringWithFormat:@"WIN: %.1f%% | EGAL: %.1f%%", wp, tp];
            if (self.oEqFill.superview) { CGRect f = self.oEqFill.frame; f.size.width = fmaxf(2, self.oEqFill.superview.bounds.size.width * (eq / 100.0f)); self.oEqFill.frame = f; }
            self.oActLbl.text  = (eq >= fair * 1.45f) ? @"DECIZIE PLO: POT / RAISE" : ((eq >= fair * 0.90f) ? @"DECIZIE PLO: CHECK / CALL" : @"DECIZIE PLO: FOLD");
            self.oActLbl.textColor = (eq >= fair * 1.45f) ? [UIColor colorWithRed:0.25 green:1 blue:0.5 alpha:1] : ((eq >= fair * 0.90f) ? [UIColor systemYellowColor] : [UIColor colorWithRed:1 green:0.32 blue:0.38 alpha:1]);
            self.oEqFill.backgroundColor = self.oActLbl.textColor;
            self.oOddsLbl.text = [NSString stringWithFormat:@"Call profitabil sub %.0f%% pot (Draw +%.0f%%)", eq, drawB];

            if (self->_autoMode == 1) [self evaluateAutoPlayTurn];
        });
    });
}

// ============================================================
//  BLACKJACK CONTROLLER
// ============================================================

- (void)bjDealerTapped:(UIButton *)b { _bjDealer = (int)b.tag; [self updateBlackjackUI]; }
- (void)bjModeTapped:(UIButton *)b   { _bjMode = (int)b.tag; _bjPlayer = (_bjMode==0)?16:((_bjMode==1)?18:8); [self updateBlackjackUI]; }
- (void)bjPlayerTapped:(UIButton *)b { _bjPlayer = (int)b.tag; [self updateBlackjackUI]; }
- (void)hiLoTapped:(UIButton *)b {
    int v = (int)b.tag; _hiLo = (v == 99) ? 0 : (_hiLo + v);
    self.hiLoLbl.text = [NSString stringWithFormat:@"Hi-Lo Count: %+d (%@)", _hiLo, _hiLo>=4?@"Avantaj":(_hiLo<=-4?@"Casa":@"Neutru")];
    self.hiLoLbl.textColor = (_hiLo>=4)?[UIColor systemGreenColor]:((_hiLo<=-4)?[UIColor systemRedColor]:[UIColor lightGrayColor]);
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
        self.hudMidLbl.text = [NSString stringWithFormat:@"BJ: %@", act];
        self.hudMidLbl.textColor = col; self.liveHud.layer.borderColor = col.CGColor;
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
    self.liveSwitch.onTintColor = acc; self.autoPlaySwitch.onTintColor = acc;
    self.alphaSlider.minimumTrackTintColor = acc; self.miniSwitch.onTintColor = acc;
    self.panel.alpha = self.menuAlpha;

    CGRect bf = self.floatBar.frame; bf.size = CGSizeMake(self.compactBar ? 74 : 94, self.compactBar ? 22 : 28);
    self.floatBar.frame = bf; self.floatBar.layer.cornerRadius = bf.size.height / 2.0;
    [self.floatBar setTitle:(self.compactBar ? @"danutxx" : @"danutxx BOT") forState:UIControlStateNormal];

    for (UIButton *tb in self.tabButtons) { BOOL s = (tb.tag == self.activeTab); tb.backgroundColor = s ? [acc colorWithAlphaComponent:0.78] : [UIColor colorWithWhite:1 alpha:0.07]; tb.layer.borderColor = s ? acc.CGColor : [UIColor colorWithWhite:1 alpha:0.15].CGColor; self.tabScrolls[tb.tag].hidden = !s; }
    for (UIButton *ab in self.autoModeBtns) { BOOL s = ((int)ab.tag == _autoMode); ab.backgroundColor = s ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1 alpha:0.08]; ab.layer.borderColor = s ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1 alpha:0.18].CGColor; }
    for (UIButton *sb in self.styleBtns) { BOOL s = ((int)sb.tag == _botStyle); sb.backgroundColor = s ? [acc colorWithAlphaComponent:0.85] : [UIColor colorWithWhite:1 alpha:0.08]; sb.layer.borderColor = s ? [UIColor whiteColor].CGColor : [UIColor colorWithWhite:1 alpha:0.18].CGColor; }
    for (UIButton *tb in self.themeBtns) { BOOL s = (tb.tag == self.themeIdx); UIColor *tc = theme_acc((int)tb.tag); tb.backgroundColor = s ? [tc colorWithAlphaComponent:0.80] : [UIColor colorWithWhite:1 alpha:0.07]; tb.layer.borderColor = s ? [UIColor whiteColor].CGColor : [tc colorWithAlphaComponent:0.55].CGColor; }
    self.alphaLbl.text = [NSString stringWithFormat:@"Opacitate: %.0f%%", self.menuAlpha * 100.0f];
    [self updateHoldemUI]; [self updateOmahaUI]; [self updateBlackjackUI];
    [self refreshRectCache];
}

- (void)togglePanel {
    UIWindow *w = [self activeWindow];
    if (w) { self.panel.center = CGPointMake(w.bounds.size.width / 2.0, w.bounds.size.height / 2.0); [w bringSubviewToFront:self.panel]; [w bringSubviewToFront:self.floatBar]; }
    self.panel.hidden = !self.panel.hidden;
    [self refreshRectCache];
}

- (void)hudTapped {
    self.activeTab = (_autoMode == 0) ? 1 : ((_autoMode == 1) ? 2 : 3);
    [self applyThemeVisuals];
    if (self.panel.hidden) [self togglePanel];
}

- (void)tabTapped:(UIButton *)b   { self.activeTab = (int)b.tag; [self applyThemeVisuals]; }
- (void)themeTapped:(UIButton *)b { self.themeIdx = (int)b.tag; [[NSUserDefaults standardUserDefaults] setInteger:self.themeIdx forKey:@"CV5_Th"]; [self applyThemeVisuals]; }
- (void)alphaChanged:(UISlider *)s { self.menuAlpha = s.value; [[NSUserDefaults standardUserDefaults] setFloat:self.menuAlpha forKey:@"CV5_Al"]; [self applyThemeVisuals]; }
- (void)miniBarChanged:(UISwitch *)s { self.compactBar = s.isOn ? 1 : 0; [[NSUserDefaults standardUserDefaults] setBool:(self.compactBar != 0) forKey:@"CV5_Min"]; [self applyThemeVisuals]; }

- (void)handlePan:(UIPanGestureRecognizer *)pan {
    UIView *v = pan.view, *sv = v.superview; if (!v || !sv) return;
    CGPoint t = [pan translationInView:sv];
    CGPoint c = CGPointMake(v.center.x + t.x, v.center.y + t.y);
    CGFloat hw = v.bounds.size.width / 2.0, hh = v.bounds.size.height / 2.0;
    if (c.x < hw) c.x = hw; if (c.x > sv.bounds.size.width - hw) c.x = sv.bounds.size.width - hw;
    if (c.y < hh) c.y = hh; if (c.y > sv.bounds.size.height - hh) c.y = sv.bounds.size.height - hh;
    v.center = c; [pan setTranslation:CGPointZero inView:sv];
    [self refreshRectCache];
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
// END_CASINOVIP_V5
