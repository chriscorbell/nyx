// Headless tests for hex_glass_kit.h: symbols land where they are asked to, and drawing reads the real flip and scale of
// a live view.
// No window opens, no display wakes and no sound plays.
#include <assert.h>
#include <stdio.h>
#import "hex_glass_kit.h"

// A picture of what `paint` draws in 100 x 100 points at 2x, with y down or up, and where its ink is.
static CGRect inked(BOOL down, void (^paint)(CGContextRef)) {
    enum { N = 200 };
    static uint8_t px[N * N * 4];
    memset(px, 0, sizeof px);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate(px, N, N, 8, N * 4, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    if (down) { CGContextTranslateCTM(c, 0.0, N); CGContextScaleCTM(c, 2.0, -2.0); }
    else CGContextScaleCTM(c, 2.0, 2.0);
    paint(c);
    CGContextRelease(c);
    int x0 = N, y0 = N, x1 = -1, y1 = -1;
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) if (px[(y * N + x) * 4 + 3] > 40) { x0 = MIN(x0, x); x1 = MAX(x1, x); y0 = MIN(y0, y); y1 = MAX(y1, y); }
    return x1 < 0 ? CGRectNull : CGRectMake(x0 * 0.5, y0 * 0.5, (x1 + 1 - x0) * 0.5, (y1 + 1 - y0) * 0.5); // from the top left
}
static void test_symbols(void) {
    NSString *const names[] = { @"pencil", @"stop.fill", @"xmark", @"doc.on.doc", @"checkmark", @"chevron.down", @"magnifyingglass",
                                @"arrow.uturn.backward", @"exclamationmark.triangle.fill", @"no.such.symbol|xmark", @"no.such.symbol" };
    for (int i = 0; i < 11; i++) for (int down = 0; down < 2; down++) {
        NSString *name = names[i];
        CGRect r = inked(down, ^(CGContextRef c) { hg_draw_symbol(c, name, 13.0, NSFontWeightMedium, 50.0, 50.0, NSColor.whiteColor); });
        assert(!CGRectIsNull(r) && fabs(CGRectGetMidX(r) - 50.0) <= 0.5 && fabs(CGRectGetMidY(r) - 50.0) <= 0.5); // optically centred
        assert(r.size.width > 3.0 && r.size.width < 22.0 && r.size.height > 3.0 && r.size.height < 22.0);
    }
    // Upright both ways: a chevron.down is wide at the top and comes to a point at the bottom.
    for (int down = 0; down < 2; down++) {
        CGRect top = inked(down, ^(CGContextRef c) {
            CGContextClipToRect(c, down ? CGRectMake(0, 0, 100, 48) : CGRectMake(0, 52, 100, 48));
            hg_draw_symbol(c, @"chevron.down", 24.0, NSFontWeightMedium, 50.0, 50.0, NSColor.whiteColor);
        });
        CGRect low = inked(down, ^(CGContextRef c) {
            CGContextClipToRect(c, down ? CGRectMake(0, 54, 100, 46) : CGRectMake(0, 0, 100, 46));
            hg_draw_symbol(c, @"chevron.down", 24.0, NSFontWeightMedium, 50.0, 50.0, NSColor.whiteColor);
        });
        assert(top.size.width > low.size.width * 1.5);
    }
}
@interface HgFlipProbeBtn : NSButton { @public BOOL drew, down; CGFloat dpp; } @end
@implementation HgFlipProbeBtn
- (void)drawRect:(NSRect)r {
    (void)r;
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    drew = YES; down = hg_y_down(ctx); dpp = hg_dpp(ctx);
}
@end
@interface HgFlipProbeView : NSView { @public BOOL flip, drew, down; CGFloat dpp; } @end
@implementation HgFlipProbeView
- (BOOL)isFlipped { return flip; }
- (void)drawRect:(NSRect)r {
    (void)r;
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    drew = YES; down = hg_y_down(ctx); dpp = hg_dpp(ctx);
}
@end
// Live layer-backed views get an identity CTM during [layer display]; make sure text/symbols still read
// the real flip and Retina scale instead of drawing upside down at 1x.
static void test_layer_backed_flip(void) {
    [NSApplication sharedApplication];
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 200, 100)
                                              styleMask:NSWindowStyleMaskBorderless
                                                backing:NSBackingStoreBuffered defer:NO];
    w.contentView.wantsLayer = YES;
    HgFlipProbeBtn *b = [[HgFlipProbeBtn alloc] initWithFrame:NSMakeRect(0, 0, 80, 32)];
    b.wantsLayer = YES;
    HgFlipProbeView *vf = [[HgFlipProbeView alloc] initWithFrame:NSMakeRect(0, 40, 80, 32)];
    vf->flip = YES; vf.wantsLayer = YES;
    HgFlipProbeView *vu = [[HgFlipProbeView alloc] initWithFrame:NSMakeRect(90, 40, 80, 32)];
    vu->flip = NO; vu.wantsLayer = YES;
    [w.contentView addSubview:b];
    [w.contentView addSubview:vf];
    [w.contentView addSubview:vu];
    [b.layer display];
    [vf.layer display];
    [vu.layer display];
    CGFloat wantScale = fmax(1.0, round(w.backingScaleFactor));
    assert(b->drew && b->down == b.isFlipped && b->dpp == wantScale);
    assert(vf->drew && vf->down == YES && vf->dpp == wantScale);
    assert(vu->drew && vu->down == NO && vu->dpp == wantScale);
}
int main(void) {
    @autoreleasepool {
        test_symbols();
        test_layer_backed_flip();
        printf("ok: glass_kit_tests (symbols, flip)\n");
    }
    return 0;
}
