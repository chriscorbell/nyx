// Rounded shapes and springs for the Paste Last list.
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
