#import <UIKit/UIKit.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <mach/mach.h>
#import <mach/vm_map.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// ============================================================
//  DANUTXX CPM MEMORY TUNER v1 — REAL HEAP SCANNER (FLOAT/DWORD)
// ============================================================

typedef struct {
    vm_address_t addr;
    uint32_t raw;
} MemHit;

static void apply_led(CALayer *layer, CGFloat rad) {
    [layer removeAnimationForKey:@"cpmB"];
    [layer removeAnimationForKey:@"cpmG"];
    layer.borderWidth = 1.6;
    layer.shadowOffset = CGSizeZero;
    layer.shadowOpacity = 0.95;
    layer.shadowRadius = rad;

    UIColor *c1 = [UIColor colorWithRed:0.55 green:0.10 blue:0.96 alpha:1.0];
    UIColor *c2 = [UIColor colorWithRed:0.93 green:0.32 blue:1.00 alpha:1.0];
    layer.borderColor = c1.CGColor;
    layer.shadowColor = c2.CGColor;

    CABasicAnimation *ba = [CABasicAnimation animationWithKeyPath:@"borderColor"];
    ba.fromValue = (__bridge id)c1.CGColor;
    ba.toValue = (__bridge id)c2.CGColor;
    ba.duration = 1.25;
    ba.autoreverses = YES;
    ba.repeatCount = HUGE_VALF;
    ba.removedOnCompletion = NO;
    [layer addAnimation:ba forKey:@"cpmB"];

    CABasicAnimation *ga = [CABasicAnimation animationWithKeyPath:@"shadowRadius"];
    ga.fromValue = @(rad * 0.45);
    ga.toValue = @(rad * 1.25);
    ga.duration = 1.25;
    ga.autoreverses = YES;
    ga.repeatCount = HUGE_VALF;
    ga.removedOnCompletion = NO;
    [layer addAnimation:ga forKey:@"cpmG"];
}

static uint32_t float_to_raw(float v) {
    uint32_t u = 0;
    memcpy(&u, &v, sizeof(u));
    return u;
}

static BOOL safe_read_u32(vm_address_t addr, uint32_t *outVal) {
    vm_size_t sz = sizeof(uint32_t);
    return (vm_read_overwrite(mach_task_self(), addr, sz, (vm_address_t)outVal, &sz) == KERN_SUCCESS);
}

static BOOL safe_write_u32(vm_address_t addr, uint32_t val) {
    kern_return_t kr = vm_write(mach_task_self(), addr, (vm_offset_t)&val, sizeof(uint32_t));
    if (kr != KERN_SUCCESS) {
        vm_protect(mach_task_self(), addr, sizeof(uint32_t), NO, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY);
        kr = vm_write(mach_task_self(), addr, (vm_offset_t)&val, sizeof(uint32_t));
    }
    return (kr == KERN_SUCCESS);
}

// Scaneaza regiunile RW anonime dupa o valoare Float (cu toleranta) sau Dword exact
static NSInteger scan_memory_values(BOOL isFloat, float targetF, float tolF, uint32_t targetD,
                                    MemHit *outHits, NSInteger maxHits, NSInteger *outRegions) {
    NSInteger hitCount = 0;
    NSInteger regCount = 0;
    vm_address_t addr = 0x100000000ULL;

    while (hitCount < maxHits) {
        vm_size_t size = 0;
        vm_region_basic_info_data_64_t info;
        mach_msg_type_number_t infoCnt = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t objName = MACH_PORT_NULL;

        kern_return_t kr = vm_region_64(mach_task_self(), &addr, &size, VM_REGION_BASIC_INFO_64,
                                        (vm_region_info_t)&info, &infoCnt, &objName);
        if (kr != KERN_SUCCESS) break;

        BOOL readable  = (info.protection & VM_PROT_READ) != 0;
        BOOL writable  = (info.protection & VM_PROT_WRITE) != 0;
        BOOL isHeapish = (size < 128 * 1024 * 1024);

        if (readable && writable && isHeapish && size >= 4) {
            regCount++;
            vm_offset_t mapped = 0;
            mach_msg_type_number_t mappedCnt = 0;
            if (vm_read(mach_task_self(), addr, size, &mapped, &mappedCnt) == KERN_SUCCESS && mappedCnt >= 4) {
                size_t words = mappedCnt / sizeof(uint32_t);
                const uint32_t *arr = (const uint32_t *)mapped;

                for (size_t i = 0; i < words && hitCount < maxHits; i++) {
                    uint32_t w = arr[i];
                    if (isFloat) {
                        float fv = 0.0f;
                        memcpy(&fv, &w, sizeof(fv));
                        if (isfinite(fv) && fabsf(fv - targetF) <= tolF) {
                            outHits[hitCount++] = (MemHit){ addr + i * sizeof(uint32_t), w };
                        }
                    } else {
                        if (w == targetD) {
                            outHits[hitCount++] = (MemHit){ addr + i * sizeof(uint32_t), w };
                        }
                    }
                }
                vm_deallocate(mach_task_self(), mapped, mappedCnt);
            }
        }

        if (addr + size <= addr) break;
        addr += size;
    }

    if (outRegions) *outRegions = regCount;
    return hitCount;
}

@interface CPMTunerMenu : NSObject {
    MemHit _hits[2048];
    NSInteger _hitCount;
    BOOL _searchFloat;
}
@property (nonatomic, strong) UIButton *floatBar;
@property (nonatomic, strong) UIView *panel;
@property (nonatomic, strong) UITextField *searchField;
@property (nonatomic, strong) UITextField *editField;
@property (nonatomic, strong) UILabel *statusLbl;
@property (nonatomic, strong) UIButton *typeBtn;
@end

@implementation CPMTunerMenu

+ (instancetype)shared {
    static CPMTunerMenu *inst = nil;
    static dispatch_once_t t;
    dispatch_once(&t, ^{ inst = [[CPMTunerMenu alloc] init]; });
    return inst;
}

- (instancetype)init {
    if ((self = [super init])) {
        _hitCount = 0;
        _searchFloat = YES;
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

- (UIButton *)mkBtn:(CGRect)f t:(NSString *)t sel:(SEL)sel bg:(UIColor *)bg {
    UIButton *b = [UIButton buttonWithType:UIButtonTypeSystem];
    b.frame = f;
    b.backgroundColor = bg;
    b.layer.cornerRadius = 7;
    b.layer.borderWidth = 1.0;
    b.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.20].CGColor;
    [b setTitle:t forState:UIControlStateNormal];
    [b setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
    b.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
    [b addTarget:self action:sel forControlEvents:UIControlEventTouchUpInside];
    return b;
}

- (UITextField *)mkField:(CGRect)f ph:(NSString *)ph {
    UITextField *tf = [[UITextField alloc] initWithFrame:f];
    tf.placeholder = ph;
    tf.textColor = [UIColor whiteColor];
    tf.font = [UIFont boldSystemFontOfSize:11];
    tf.backgroundColor = [UIColor colorWithWhite:1 alpha:0.10];
    tf.layer.cornerRadius = 7;
    tf.layer.borderWidth = 1.0;
    tf.layer.borderColor = [UIColor colorWithRed:0.74 green:0.28 blue:1 alpha:0.5].CGColor;
    tf.keyboardType = UIKeyboardTypeDecimalPad;
    tf.returnKeyType = UIReturnKeyDone;
    tf.leftView = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 8, 1)];
    tf.leftViewMode = UITextFieldViewModeAlways;
    return tf;
}

- (void)attachToWindow {
    UIWindow *win = [self activeWindow];
    if (!win) return;

    if (!self.floatBar) {
        self.floatBar = [UIButton buttonWithType:UIButtonTypeCustom];
        self.floatBar.frame = CGRectMake(16, 68, 82, 24);
        self.floatBar.layer.cornerRadius = 12;
        self.floatBar.backgroundColor = [UIColor colorWithRed:0.06 green:0.03 blue:0.11 alpha:0.94];
        self.floatBar.titleLabel.font = [UIFont boldSystemFontOfSize:10.5];
        [self.floatBar setTitle:@"danutxx" forState:UIControlStateNormal];
        [self.floatBar setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        [self.floatBar addTarget:self action:@selector(togglePanel) forControlEvents:UIControlEventTouchUpInside];
        [self.floatBar addGestureRecognizer:[[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(handlePan:)]];
        apply_led(self.floatBar.layer, 7.5);

        CGFloat pW = 286.0, pH = 264.0;
        self.panel = [[UIView alloc] initWithFrame:CGRectMake(0, 0, pW, pH)];
        self.panel.backgroundColor = [UIColor colorWithRed:0.05 green:0.03 blue:0.09 alpha:0.96];
        self.panel.layer.cornerRadius = 15;
        self.panel.hidden = YES;
        apply_led(self.panel.layer, 11.0);

        UILabel *title = [[UILabel alloc] initWithFrame:CGRectMake(12, 8, 210, 18)];
        title.text = @"DANUTXX • CPM RAM TUNER";
        title.textColor = [UIColor whiteColor];
        title.font = [UIFont boldSystemFontOfSize:12.5];
        [self.panel addSubview:title];

        UIButton *xBtn = [self mkBtn:CGRectMake(pW - 36, 7, 26, 24) t:@"✕" sel:@selector(togglePanel) bg:[UIColor colorWithWhite:1 alpha:0.10]];
        [self.panel addSubview:xBtn];

        CGFloat pad = 10.0, fullW = pW - pad * 2;
        CGFloat y = 34.0;

        self.statusLbl = [[UILabel alloc] initWithFrame:CGRectMake(pad, y, fullW, 32)];
        self.statusLbl.text = @"Introduceti valoarea curenta (ex. CP/HP) si apasati Cauta.";
        self.statusLbl.textColor = [UIColor colorWithRed:0.80 green:0.85 blue:1 alpha:1];
        self.statusLbl.font = [UIFont boldSystemFontOfSize:9.8];
        self.statusLbl.numberOfLines = 2;
        [self.panel addSubview:self.statusLbl];
        y += 36.0;

        self.typeBtn = [self mkBtn:CGRectMake(pad, y, 76, 28) t:@"TIP: FLOAT" sel:@selector(toggleType) bg:[UIColor colorWithRed:0.55 green:0.12 blue:0.95 alpha:0.45]];
        [self.panel addSubview:self.typeBtn];

        self.searchField = [self mkField:CGRectMake(pad + 82, y, fullW - 82, 28) ph:@"Valoare cautata (ex: 320)"];
        [self.panel addSubview:self.searchField];
        y += 34.0;

        UIButton *findBtn = [self mkBtn:CGRectMake(pad, y, (fullW - 6) * 0.58, 28) t:@"🔍 CAUTA IN RAM" sel:@selector(searchTapped) bg:[UIColor colorWithRed:0.15 green:0.55 blue:0.95 alpha:0.55]];
        UIButton *refBtn  = [self mkBtn:CGRectMake(pad + (fullW - 6) * 0.58 + 6, y, (fullW - 6) * 0.42, 28) t:@"🔄 FILTREAZA" sel:@selector(refineTapped) bg:[UIColor colorWithRed:0.65 green:0.20 blue:0.95 alpha:0.45]];
        [self.panel addSubview:findBtn];
        [self.panel addSubview:refBtn];
        y += 34.0;

        self.editField = [self mkField:CGRectMake(pad, y, (fullW - 6) * 0.56, 28) ph:@"Valoare noua (ex: 1695)"];
        UIButton *modBtn = [self mkBtn:CGRectMake(pad + (fullW - 6) * 0.56 + 6, y, (fullW - 6) * 0.44, 28) t:@"⚡ MODIFICA" sel:@selector(editTapped) bg:[UIColor colorWithRed:0.12 green:0.75 blue:0.40 alpha:0.55]];
        [self.panel addSubview:self.editField];
        [self.panel addSubview:modBtn];
        y += 34.0;

        UIButton *hpBtn  = [self mkBtn:CGRectMake(pad, y, (fullW - 12) / 3.0, 26) t:@"Set 1695 (Float)" sel:@selector(preset1695) bg:[UIColor colorWithWhite:1 alpha:0.10]];
        UIButton *maxBtn = [self mkBtn:CGRectMake(pad + (fullW - 12) / 3.0 + 6, y, (fullW - 12) / 3.0, 26) t:@"Set 2500 (Float)" sel:@selector(preset2500) bg:[UIColor colorWithWhite:1 alpha:0.10]];
        UIButton *clrBtn = [self mkBtn:CGRectMake(pad + 2 * ((fullW - 12) / 3.0 + 6), y, (fullW - 12) / 3.0, 26) t:@"Reset Lista" sel:@selector(clearHits) bg:[UIColor colorWithRed:0.85 green:0.16 blue:0.30 alpha:0.40]];
        [self.panel addSubview:hpBtn];
        [self.panel addSubview:maxBtn];
        [self.panel addSubview:clrBtn];
    }

    if (self.floatBar.superview != win) {
        [win addSubview:self.floatBar];
        [win addSubview:self.panel];
    }
    [win bringSubviewToFront:self.floatBar];
    [win bringSubviewToFront:self.panel];
}

- (void)togglePanel {
    [self.panel endEditing:YES];
    UIWindow *w = [self activeWindow];
    if (w) {
        self.panel.center = CGPointMake(w.bounds.size.width / 2.0, w.bounds.size.height / 2.0);
        [w bringSubviewToFront:self.panel];
        [w bringSubviewToFront:self.floatBar];
    }
    self.panel.hidden = !self.panel.hidden;
}

- (void)toggleType {
    _searchFloat = !_searchFloat;
    [self.typeBtn setTitle:(_searchFloat ? @"TIP: FLOAT" : @"TIP: DWORD") forState:UIControlStateNormal];
}

- (void)searchTapped {
    [self.panel endEditing:YES];
    NSString *txt = [[self.searchField.text stringByReplacingOccurrencesOfString:@"," withString:@"."] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (txt.length == 0) { self.statusLbl.text = @"Scrie o valoare de cautat intai."; return; }

    BOOL isF = _searchFloat;
    float tf = [txt floatValue];
    uint32_t td = (uint32_t)[txt longLongValue];
    self.statusLbl.text = @"Scanez memoria...";

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        NSInteger regs = 0;
        NSInteger cnt = scan_memory_values(isF, tf, 0.5f, td, self->_hits, 2048, &regs);
        dispatch_async(dispatch_get_main_queue(), ^{
            self->_hitCount = cnt;
            self.statusLbl.text = [NSString stringWithFormat:@"Gasite: %ld adrese (%ld regiuni scanate).", (long)cnt, (long)regs];
        });
    });
}

- (void)refineTapped {
    [self.panel endEditing:YES];
    if (_hitCount <= 0) { self.statusLbl.text = @"Nu ai rezultate de filtrat."; return; }
    NSString *txt = [[self.searchField.text stringByReplacingOccurrencesOfString:@"," withString:@"."] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (txt.length == 0) return;

    BOOL isF = _searchFloat;
    float tf = [txt floatValue];
    uint32_t td = (uint32_t)[txt longLongValue];
    NSInteger kept = 0;

    for (NSInteger i = 0; i < _hitCount; i++) {
        uint32_t cur = 0;
        if (!safe_read_u32(_hits[i].addr, &cur)) continue;
        BOOL match = NO;
        if (isF) {
            float fv = 0.0f; memcpy(&fv, &cur, sizeof(fv));
            if (isfinite(fv) && fabsf(fv - tf) <= 0.5f) match = YES;
        } else {
            if (cur == td) match = YES;
        }
        if (match) _hits[kept++] = (MemHit){ _hits[i].addr, cur };
    }
    _hitCount = kept;
    self.statusLbl.text = [NSString stringWithFormat:@"Filtrat: %ld adrese ramase.", (long)kept];
}

- (void)editTapped {
    [self.panel endEditing:YES];
    if (_hitCount <= 0) { self.statusLbl.text = @"Cauta intai o valoare in RAM."; return; }
    NSString *txt = [[self.editField.text stringByReplacingOccurrencesOfString:@"," withString:@"."] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (txt.length == 0) { self.statusLbl.text = @"Introdu valoarea noua."; return; }

    uint32_t newRaw = _searchFloat ? float_to_raw([txt floatValue]) : (uint32_t)[txt longLongValue];
    NSInteger ok = 0;
    for (NSInteger i = 0; i < _hitCount; i++) {
        if (safe_write_u32(_hits[i].addr, newRaw)) ok++;
    }
    self.statusLbl.text = [NSString stringWithFormat:@"Scris pe %ld / %ld adrese.", (long)ok, (long)_hitCount];
}

- (void)preset1695 { self.editField.text = @"1695"; _searchFloat = YES; [self.typeBtn setTitle:@"TIP: FLOAT" forState:UIControlStateNormal]; [self editTapped]; }
- (void)preset2500 { self.editField.text = @"2500"; _searchFloat = YES; [self.typeBtn setTitle:@"TIP: FLOAT" forState:UIControlStateNormal]; [self editTapped]; }
- (void)clearHits  { _hitCount = 0; self.statusLbl.text = @"Lista resetata."; }

- (void)handlePan:(UIPanGestureRecognizer *)pan {
    UIView *v = pan.view, *sv = v.superview;
    if (!v || !sv) return;
    CGPoint t = [pan translationInView:sv];
    CGPoint c = CGPointMake(v.center.x + t.x, v.center.y + t.y);
    CGFloat hw = v.bounds.size.width / 2.0, hh = v.bounds.size.height / 2.0;
    if (c.x < hw) c.x = hw; if (c.x > sv.bounds.size.width - hw) c.x = sv.bounds.size.width - hw;
    if (c.y < hh) c.y = hh; if (c.y > sv.bounds.size.height - hh) c.y = sv.bounds.size.height - hh;
    v.center = c; [pan setTranslation:CGPointZero inView:sv];
}

@end

__attribute__((constructor))
static void init_cpm_tuner(void) {
    [[NSNotificationCenter defaultCenter] addObserverForName:UIApplicationDidBecomeActiveNotification
                                                      object:nil
                                                       queue:[NSOperationQueue mainQueue]
                                                  usingBlock:^(NSNotification *note) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.5 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            [[CPMTunerMenu shared] attachToWindow];
        });
    }];
}
// END_CPM_MEM_V1
