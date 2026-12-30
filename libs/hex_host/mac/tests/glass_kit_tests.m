// Headless tests for geist_host.h: icons land where they are asked to, and drawing reads the real flip of a live view.
// No window opens, no display wakes and no sound plays.
#include <assert.h>
#include <stdio.h>
#import "geist_host.h"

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
static void test_icons(void) {
    const UniChar icons[] = { GEIST_ICON_ARROW_OUT, GEIST_ICON_OPEN, GEIST_ICON_CHECK, GEIST_ICON_COPY, GEIST_ICON_GLOBE, GEIST_ICON_SEARCH, GEIST_ICON_MIC, GEIST_ICON_MIC_OFF,
                              GEIST_ICON_PAUSE, GEIST_ICON_PLAY, GEIST_ICON_STOP, GEIST_ICON_TERMINAL, GEIST_ICON_QUOTE, GEIST_ICON_CLOSE, GEIST_ICON_CLEAR };
    const NSRect box = NSMakeRect(40.0, 30.0, 20.0, 40.0);
    for (int i = 0; i < 15; i++) for (int down = 0; down < 2; down++) {
        UniChar icon = icons[i];
        CGRect r = inked(down, ^(CGContextRef c) { geist_draw_icon(c, icon, 16.0, box, NSColor.whiteColor); });
        assert(!CGRectIsNull(r) && fabs(CGRectGetMidX(r) - 50.0) <= 1.5 && fabs(CGRectGetMidY(r) - 50.0) <= 1.5); // in the middle
        assert(r.size.width > 7.0 && r.size.width <= 16.0 && r.size.height > 7.0 && r.size.height <= 16.0);
    }
    assert(CGRectIsNull(inked(YES, ^(CGContextRef c) { geist_draw_icon(c, 'A', 16.0, box, NSColor.whiteColor); })));
    // Upright both ways: a check ends at the top right and turns at the bottom left.
    for (int down = 0; down < 2; down++) {
        CGRect top = inked(down, ^(CGContextRef c) {
            CGContextClipToRect(c, down ? CGRectMake(0, 0, 100, 46) : CGRectMake(0, 54, 100, 46));
            geist_draw_icon(c, GEIST_ICON_CHECK, 24.0, box, NSColor.whiteColor);
        });
        CGRect low = inked(down, ^(CGContextRef c) {
            CGContextClipToRect(c, down ? CGRectMake(0, 54, 100, 46) : CGRectMake(0, 0, 100, 46));
            geist_draw_icon(c, GEIST_ICON_CHECK, 24.0, box, NSColor.whiteColor);
        });
        assert(CGRectGetMinX(top) > 52.0 && CGRectGetMaxX(low) < 52.0);
    }
}
@interface HgFlipProbeBtn : NSButton { @public BOOL drew, down; } @end
@implementation HgFlipProbeBtn
- (void)drawRect:(NSRect)r {
    (void)r;
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    drew = YES; down = geist_y_down(ctx);
}
@end
@interface HgFlipProbeView : NSView { @public BOOL flip, drew, down; } @end
@implementation HgFlipProbeView
- (BOOL)isFlipped { return flip; }
- (void)drawRect:(NSRect)r {
    (void)r;
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    drew = YES; down = geist_y_down(ctx);
}
@end
// Live layer-backed views get an identity CTM during [layer display]; icons must not draw upside down there.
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
    assert(b->drew && b->down == b.isFlipped);
    assert(vf->drew && vf->down == YES);
    assert(vu->drew && vu->down == NO);
}
int main(void) {
    @autoreleasepool {
        test_icons();
        test_layer_backed_flip();
        printf("ok: glass_kit_tests (icons, flip)\n");
    }
    return 0;
}
