// Rounded shapes, SF Symbols and springs for the Paste Last list.
// Functions and plain structs only. A class here would be defined once per file that imports it.
#ifndef HEX_GLASS_KIT_H
#define HEX_GLASS_KIT_H

#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

// ---- Numbers ----
static inline CGFloat hg_inner_r(CGFloat outer_r, CGFloat inset) { return fmax(0.0, outer_r - inset); }
typedef struct { double dur, bounce; } HgCurve; // `dur` is the natural period in seconds (SwiftUI's response), `bounce` is 1 - damping

// ---- Pixels: everything here draws the right way up whichever way y runs in `ctx` ----
// A live layer-backed NSView or NSButton receives an identity CTM (det = +1) even when flipped and on Retina:
// AppKit records the flip on NSGraphicsContext.isFlipped and the scale in the user-to-device transform.
// Raw offscreen CGBitmapContexts have no matching NSGraphicsContext and carry the flip in their CTM.
static inline bool hg_y_down(CGContextRef ctx) {
    NSGraphicsContext *gc = NSGraphicsContext.currentContext;
    if (gc && gc.CGContext == ctx) return gc.isFlipped;
    CGAffineTransform t = CGContextGetCTM(ctx);
    return t.a * t.d - t.b * t.c < 0.0;
}
static inline CGFloat hg_dpp(CGContextRef ctx) { // whole, so a control that shrinks under a click keeps its pixels
    CGAffineTransform t = CGContextGetUserSpaceToDeviceSpaceTransform(ctx);
    return fmax(1.0, round(sqrt(fabs(t.a * t.d - t.b * t.c))));
}
static inline CGFloat hg_snap(CGFloat v, CGFloat dpp) { return round(v * dpp) / dpp; }

// ---- Shapes ----
// Apple's continuous corner. Smoothing eases toward a circular arc as the sides get too short for it, so a
// pill's ends come out perfectly round.
static inline CGPathRef hg_squircle(CGRect r, CGFloat rad) CF_RETURNS_RETAINED;
static inline CGPathRef hg_squircle(CGRect r, CGFloat rad) {
    CGMutablePathRef path = CGPathCreateMutable();
    CGFloat half = MIN(CGRectGetWidth(r), CGRectGetHeight(r)) * 0.5;
    rad = MIN(rad, half);
    if (rad <= 0.0) { CGPathAddRect(path, NULL, r); return path; }
    CGFloat s = MAX(0.0, MIN(0.6, half / rad - 1.0));
    CGFloat p = (1.0 + s) * rad;
    CGFloat inset = M_PI_4 * s;
    CGFloat arc = 2.0 * rad * sin(M_PI_4 - inset) * M_SQRT1_2;
    CGFloat c = rad * tan(inset * 0.5) * cos(inset);
    CGFloat d = c * tan(inset);
    CGFloat b = (p - arc - c - d) / 3.0, a = b * 2.0;
    const CGPoint corner[4] = {
        {CGRectGetMaxX(r), CGRectGetMinY(r)}, {CGRectGetMaxX(r), CGRectGetMaxY(r)},
        {CGRectGetMinX(r), CGRectGetMaxY(r)}, {CGRectGetMinX(r), CGRectGetMinY(r)},
    };
    for (int i = 0; i < 4; i++) {
        CGAffineTransform m = CGAffineTransformRotate(CGAffineTransformMakeTranslation(corner[i].x, corner[i].y), i * M_PI_2);
        if (i == 0) CGPathMoveToPoint(path, &m, -p, 0); else CGPathAddLineToPoint(path, &m, -p, 0);
        CGPathAddCurveToPoint(path, &m, -p + a, 0, -p + a + b, 0, -p + a + b + c, d);
        CGPathAddArc(path, &m, -rad, rad, rad, -M_PI_2 + inset, -inset, false);
        CGPathAddCurveToPoint(path, &m, 0, p - a - b, 0, p - a, 0, p);
    }
    CGPathCloseSubpath(path);
    return path;
}
static inline void hg_add(CGContextRef ctx, CGRect r, CGFloat rad) {
    if (r.size.width <= 0.0 || r.size.height <= 0.0) return;
    CGPathRef p = hg_squircle(r, rad);
    CGContextAddPath(ctx, p);
    CGPathRelease(p);
}
static inline void hg_fill(CGContextRef ctx, CGRect r, CGFloat rad, NSColor *c) {
    CGContextBeginPath(ctx);
    hg_add(ctx, r, rad);
    CGContextSetFillColorWithColor(ctx, c.CGColor);
    CGContextFillPath(ctx);
}
// A line of `lw` wholly inside `r`.
static inline void hg_stroke(CGContextRef ctx, CGRect r, CGFloat rad, CGFloat lw, NSColor *c) {
    CGContextBeginPath(ctx);
    hg_add(ctx, CGRectInset(r, lw * 0.5, lw * 0.5), hg_inner_r(rad, lw * 0.5));
    CGContextSetLineWidth(ctx, lw);
    CGContextSetStrokeColorWithColor(ctx, c.CGColor);
    CGContextStrokePath(ctx);
}

// ---- Symbols: SF Symbols as masks at the screen's own scale, tinted as they are drawn ----
// `names` may list older names after a bar, for a system without the first. A name no system knows is a dot.
typedef struct { CGFloat w, h; CGRect ink; } HgMask;
static inline CGImageRef hg_symbol(NSString *names, CGFloat pt, NSFontWeight weight, CGFloat dpp, HgMask *out) {
    static NSMutableDictionary<NSString *, NSArray *> *cache;
    if (!cache) cache = [NSMutableDictionary dictionary];
    NSString *key = [NSString stringWithFormat:@"%@/%.2f/%.2f/%.0f", names, pt, weight, dpp];
    NSArray *hit = cache[key];
    if (!hit) {
        NSImage *img = nil;
        for (NSString *n in [names componentsSeparatedByString:@"|"]) {
            if ((img = [NSImage imageWithSystemSymbolName:n accessibilityDescription:nil])) break;
        }
        img = [img imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:pt weight:weight]] ?: img;
        NSSize s = img ? img.size : NSMakeSize(4.0, 4.0);
        size_t w = (size_t)ceil(s.width * dpp) + 2, h = (size_t)ceil(s.height * dpp) + 2;
        uint8_t *px = (uint8_t *)calloc(w * h, 4), *a = (uint8_t *)calloc(w * h, 1);
        if (!px || !a) { free(px); free(a); return NULL; }
        CGColorSpaceRef rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB), gray = CGColorSpaceCreateDeviceGray();
        CGContextRef ctx = CGBitmapContextCreate(px, w, h, 8, w * 4, rgb, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
        CGContextTranslateCTM(ctx, 1.0, 1.0);
        CGContextScaleCTM(ctx, dpp, dpp);
        [NSGraphicsContext saveGraphicsState];
        NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO];
        if (img) [img drawInRect:NSMakeRect(0.0, 0.0, s.width, s.height)];
        else CGContextFillEllipseInRect(ctx, CGRectMake(0.0, 0.0, 4.0, 4.0));
        [NSGraphicsContext restoreGraphicsState];
        CGContextRelease(ctx);
        size_t x0 = w, y0 = h, x1 = 0, y1 = 0;
        for (size_t y = 0; y < h; y++) for (size_t x = 0; x < w; x++) {
            uint8_t v = a[y * w + x] = px[(y * w + x) * 4 + 3];
            if (v < 40) continue;
            x0 = MIN(x0, x); x1 = MAX(x1, x + 1); y0 = MIN(y0, y); y1 = MAX(y1, y + 1);
        }
        free(px);
        if (x1 <= x0) { x0 = y0 = 0; x1 = w; y1 = h; }
        CFDataRef data = CFDataCreateWithBytesNoCopy(NULL, a, (CFIndex)(w * h), kCFAllocatorMalloc);
        CGDataProviderRef from = CGDataProviderCreateWithCFData(data);
        CGImageRef mask = CGImageCreate(w, h, 8, 8, w, gray, (CGBitmapInfo)kCGImageAlphaNone, from, NULL, true, kCGRenderingIntentDefault);
        CGDataProviderRelease(from);
        CFRelease(data);
        CGColorSpaceRelease(rgb);
        CGColorSpaceRelease(gray);
        NSRect ink = NSMakeRect(x0 / dpp, (h - y1) / dpp, (x1 - x0) / dpp, (y1 - y0) / dpp); // rows run down, y runs up
        hit = @[ (__bridge_transfer id)mask, [NSValue valueWithSize:NSMakeSize(w / dpp, h / dpp)], [NSValue valueWithRect:ink] ];
        if (cache.count > 200) [cache removeAllObjects];
        cache[key] = hit;
    }
    NSSize s = [hit[1] sizeValue];
    *out = (HgMask){ s.width, s.height, [hit[2] rectValue] };
    return (__bridge CGImageRef)hit[0];
}
// Centred on what can be seen of it, not on its line box.
static inline void hg_draw_symbol(CGContextRef ctx, NSString *names, CGFloat pt, NSFontWeight weight, CGFloat cx, CGFloat cy, NSColor *c) {
    CGFloat dpp = hg_dpp(ctx);
    HgMask m;
    CGImageRef mask = hg_symbol(names, pt, weight, dpp, &m);
    if (!mask) return;
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, cx, cy);
    if (hg_y_down(ctx)) CGContextScaleCTM(ctx, 1.0, -1.0);
    CGRect r = CGRectMake(-hg_snap(CGRectGetMidX(m.ink), dpp), -hg_snap(CGRectGetMidY(m.ink), dpp), m.w, m.h);
    CGContextClipToMask(ctx, r, mask);
    CGContextSetFillColorWithColor(ctx, c.CGColor);
    CGContextFillRect(ctx, r);
    CGContextRestoreGState(ctx);
}

// ---- Motion ----
static inline BOOL hg_reduce_motion(void) { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion; }
// This layer goes only where it is put. Left to itself it would slide, and cross-fade
// whenever a sublayer came or went.
static inline id hg_still(CALayer *l) {
    static NSDictionary<NSString *, id<CAAction>> *none;
    if (!none) {
        NSMutableDictionary *d = [NSMutableDictionary dictionary];
        for (NSString *k in @[ @"bounds", @"position", @"transform", @"opacity", @"hidden", @"contents", @"contentsScale", @"sublayers", @"mask", @"path",
                               @"backgroundColor", @"borderColor", @"borderWidth", @"cornerRadius", @"shadowPath", @"shadowOpacity", @"zPosition",
                               @"colors", @"locations", @"strokeEnd", @"fillColor", @"strokeColor", @"lineWidth", @"shadowRadius", @"shadowOffset", @"shadowColor", @"onOrderIn", @"onOrderOut" ]) d[k] = NSNull.null;
        none = d;
    }
    l.actions = none;
    return l;
}
static inline CASpringAnimation *hg_spring_to(NSString *key, HgCurve c, id from, id to) {
    CASpringAnimation *s = [CASpringAnimation animationWithKeyPath:key];
    s.mass = 1.0;
    s.stiffness = (2.0 * M_PI / c.dur) * (2.0 * M_PI / c.dur);
    s.damping = 4.0 * M_PI * (1.0 - c.bounce) / c.dur;
    s.fromValue = from;
    s.toValue = to;
    s.duration = fmin(s.settlingDuration, 1.2);
    return s;
}
// Scale about the middle and a drop, for a layer anchored at its corner as AppKit's are.
static inline CATransform3D hg_scale_about(CGSize sz, CGFloat s, CGFloat dy) {
    CATransform3D t = CATransform3DMakeTranslation(sz.width * 0.5, sz.height * 0.5 + dy, 0.0);
    t = CATransform3DScale(t, s, s, 1.0);
    return CATransform3DTranslate(t, -sz.width * 0.5, -sz.height * 0.5, 0.0);
}
#endif
