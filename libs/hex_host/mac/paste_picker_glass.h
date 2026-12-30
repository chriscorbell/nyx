// The Paste Picker's stage: room round the card for its shadow, and the spring entrance / fast exit.
#pragma once

#import "geist_host.h"
#import "hex_glass_kit.h"

static const CGFloat PP_OUT_X = 40.0;
static const CGFloat PP_OUT_TOP = 30.0;
static const CGFloat PP_OUT_BOT = 52.0;

static inline void pp_fill(NSRect r, CGFloat rad, NSColor *c) { hg_fill(NSGraphicsContext.currentContext.CGContext, r, rad, c); }
static inline void pp_stroke(NSRect r, CGFloat rad, CGFloat lw, NSColor *c) { hg_stroke(NSGraphicsContext.currentContext.CGContext, r, rad, lw, c); }

/// Non-flipped transparent stage hosting the card and its shadow.
@interface HexPPStage : NSView
@property (nonatomic, strong, readonly) NSView *shell;
@property (nonatomic, strong, readonly) CALayer *shade;
@property (nonatomic, copy) void (^onOutsideClick)(void);
- (instancetype)initWithCard:(NSView *)card radius:(CGFloat)radius dark:(BOOL)dark;
- (void)animateOpen;
- (void)animateOpen:(BOOL)reduceMotion;
- (void)animateClose:(void (^)(void))completion;
- (void)resetTransform;
@end

@implementation HexPPStage {
    CGSize _cardSize;
}

- (instancetype)initWithCard:(NSView *)card radius:(CGFloat)radius dark:(BOOL)dark {
    CGSize sz = card.frame.size;
    NSRect outer = NSMakeRect(0, 0, sz.width + PP_OUT_X * 2.0, sz.height + PP_OUT_TOP + PP_OUT_BOT);
    if (!(self = [super initWithFrame:outer])) return nil;
    _cardSize = sz;
    self.wantsLayer = YES;
    self.layer.masksToBounds = NO;

    NSRect cb = NSMakeRect(0, 0, sz.width, sz.height);
    _shell = [[NSView alloc] initWithFrame:NSMakeRect(PP_OUT_X, PP_OUT_BOT, sz.width, sz.height)];
    _shell.wantsLayer = YES;
    _shell.layer.masksToBounds = NO;

    // The same shadow the settings window puts under its sheets. AppKit resets one set on a view's own layer.
    _shade = hg_still([CALayer layer]);
    CGPathRef edge = hg_squircle(cb, radius);
    _shade.shadowPath = edge;
    CGPathRelease(edge);
    _shade.shadowColor = NSColor.blackColor.CGColor;
    _shade.shadowOffset = CGSizeMake(0.0, -12.0);
    _shade.shadowRadius = 14.0;
    _shade.shadowOpacity = dark ? 0.62f : 0.16f;
    _shade.zPosition = -1.0;
    [_shell.layer addSublayer:_shade];
    card.frame = cb;
    [_shell addSubview:card];
    [self addSubview:_shell];
    return self;
}
- (BOOL)isFlipped { return NO; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { (void)e; return YES; }

- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (!NSPointInRect(p, _shell.frame) && _onOutsideClick) {
        _onOutsideClick();
        return;
    }
    [super mouseDown:e];
}

- (void)resetTransform {
    [_shell.layer removeAnimationForKey:@"pp_move"];
    [_shell.layer removeAnimationForKey:@"pp_fade"];
}

- (void)fadeFrom:(float)from to:(float)to duration:(CFTimeInterval)dur hold:(BOOL)hold {
    CABasicAnimation *op = [CABasicAnimation animationWithKeyPath:@"opacity"];
    op.fromValue = @(from);
    op.toValue = @(to);
    op.duration = dur;
    op.timingFunction = [CAMediaTimingFunction functionWithName:hold ? kCAMediaTimingFunctionEaseIn : kCAMediaTimingFunctionEaseOut];
    if (hold) { op.fillMode = kCAFillModeForwards; op.removedOnCompletion = NO; }
    [_shell.layer addAnimation:op forKey:@"pp_fade"];
}

- (void)animateOpen { [self animateOpen:hg_reduce_motion()]; }

- (void)animateOpen:(BOOL)reduceMotion {
    [self resetTransform];
    [self fadeFrom:0.0f to:1.0f duration:0.12 hold:NO];
    if (reduceMotion) return;
    CASpringAnimation *sp = hg_spring_to(@"transform", (HgCurve){ 0.25, 0.20 }, [NSValue valueWithCATransform3D:hg_scale_about(_cardSize, 0.95, -8.0)], [NSValue valueWithCATransform3D:CATransform3DIdentity]);
    [_shell.layer addAnimation:sp forKey:@"pp_move"];
}

- (void)animateClose:(void (^)(void))completion {
    // Start from what is on screen, so closing mid-entrance never jumps.
    CATransform3D from = _shell.layer.presentationLayer ? _shell.layer.presentationLayer.transform : CATransform3DIdentity;
    float alpha = _shell.layer.presentationLayer ? _shell.layer.presentationLayer.opacity : 1.0f;
    [CATransaction begin];
    [CATransaction setCompletionBlock:completion];
    [self resetTransform];
    [self fadeFrom:alpha to:0.0f duration:0.09 hold:YES];
    if (!hg_reduce_motion()) {
        CABasicAnimation *sc = [CABasicAnimation animationWithKeyPath:@"transform"];
        sc.fromValue = [NSValue valueWithCATransform3D:from];
        sc.toValue = [NSValue valueWithCATransform3D:hg_scale_about(_cardSize, 0.98, 0.0)];
        sc.duration = 0.09;
        sc.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseIn];
        sc.fillMode = kCAFillModeForwards;
        sc.removedOnCompletion = NO;
        [_shell.layer addAnimation:sc forKey:@"pp_move"];
    }
    [CATransaction commit];
}

@end
