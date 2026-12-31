// Geist for the windows Orphic draws without Blood: the Mac's meeting capsule, and the Paste Last lists on the Mac and on
// Windows. The colors, sizes and corners are those of src/theme.blood and src/design_system.blood;
// src/geist_tests.blood fails when they differ. The fonts are the files in resources/icons/geist and resources/icons/lucide.
#ifndef ORPHIC_GEIST_HOST_H
#define ORPHIC_GEIST_HOST_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    GEIST_PAGE, GEIST_CARD, GEIST_HOVER, GEIST_PRESS, GEIST_LINE, GEIST_TEXT, GEIST_MUTED, GEIST_FAINT,
    GEIST_LINK, GEIST_DONE, GEIST_WARNING, GEIST_FOCUS, GEIST_FOCUS_RING, GEIST_SOLID_HOVER, GEIST_SOLID_PRESS, GEIST_COLORS
} GeistColor;

// Light, dark. What is picked in a list has the color of something held, and the thumb of a switch that of a hover.
static const uint32_t GEIST_RGB[GEIST_COLORS][2] = {
    [GEIST_PAGE] = {0xfafafa, 0x000000},
    [GEIST_CARD] = {0xffffff, 0x0a0a0a},
    [GEIST_HOVER] = {0xf2f2f2, 0x1a1a1a},
    [GEIST_PRESS] = {0xebebeb, 0x1f1f1f},
    [GEIST_LINE] = {0xebebeb, 0x2e2e2e},
    [GEIST_TEXT] = {0x171717, 0xededed},
    [GEIST_MUTED] = {0x4d4d4d, 0xa1a1a1},
    [GEIST_FAINT] = {0x666666, 0x888888},
    [GEIST_LINK] = {0x171717, 0xededed},
    [GEIST_DONE] = {0x171717, 0xededed},
    [GEIST_WARNING] = {0xaa4d00, 0xf2a20d},
    [GEIST_FOCUS] = {0xa8a8a8, 0x878787},
    [GEIST_FOCUS_RING] = {0xdbdbdb, 0x333333},
    // The solid button, which is the color of text at rest.
    [GEIST_SOLID_HOVER] = {0x313131, 0xdfdfdf},
    [GEIST_SOLID_PRESS] = {0x414141, 0xd0d0d0},
};
// The waveform's dots, on the dark capsule only.
#define GEIST_WAVE 0xd4d4d4
#define GEIST_WAVE_BRIGHT 0xf5f5f5

// Points: corners of a window, of what sits in it and of the smallest marks; then the
// headline of an empty list, body, label and caption text.
#define GEIST_R_WINDOW 12
#define GEIST_R_CONTROL 6
#define GEIST_R_BADGE 4
#define GEIST_PT_EMPTY 16
#define GEIST_PT_BODY 14
#define GEIST_PT_SUB 13
#define GEIST_PT_CAPTION 12

// The icons these windows have: characters of Orphic-Icons.ttf, under the names of src/icon_table.blood.
#define GEIST_ICON_ARROW_OUT 0xE008 // arrow.up.right
#define GEIST_ICON_OPEN 0xE009 // arrow.up.right.square
#define GEIST_ICON_CHECK 0xE00E // checkmark
#define GEIST_ICON_COPY 0xE018 // doc.on.doc
#define GEIST_ICON_GLOBE 0xE01F // globe
#define GEIST_ICON_SEARCH 0xE024 // magnifyingglass
#define GEIST_ICON_MIC 0xE026 // mic
#define GEIST_ICON_MIC_OFF 0xE027 // mic.slash
#define GEIST_ICON_PAUSE 0xE029 // pause.fill
#define GEIST_ICON_PLAY 0xE02C // play.fill
#define GEIST_ICON_STOP 0xE038 // stop.fill
#define GEIST_ICON_TERMINAL 0xE03A // terminal
#define GEIST_ICON_QUOTE 0xE03E // text.quote
#define GEIST_ICON_CLOSE 0xE044 // xmark
#define GEIST_ICON_CLEAR 0xE046 // xmark.circle.fill

// One color `t` of the way from `a` to `b`, 0 to 255.
static inline uint32_t geist_mix(uint32_t a, uint32_t b, uint32_t t) {
    uint32_t out = 0;
    for (int s = 0; s < 24; s += 8) out |= ((((a >> s) & 255u) * (255u - t) + ((b >> s) & 255u) * t + 127u) / 255u) << s;
    return out;
}
typedef struct { uint32_t fill, line, ink; } GeistButton; // `line` equals `fill` where there is no border
// The two buttons there are, resting, under the pointer and held: a quiet one with a border and a solid one.
static inline GeistButton geist_button(bool solid, bool dark, bool hovered, bool pressed) {
    if (!solid) return (GeistButton){ GEIST_RGB[pressed ? GEIST_PRESS : (hovered ? GEIST_HOVER : GEIST_CARD)][dark], GEIST_RGB[GEIST_LINE][dark], GEIST_RGB[GEIST_TEXT][dark] };
    uint32_t fill = GEIST_RGB[pressed ? GEIST_SOLID_PRESS : (hovered ? GEIST_SOLID_HOVER : GEIST_TEXT)][dark];
    return (GeistButton){ fill, fill, GEIST_RGB[GEIST_CARD][dark] };
}

#ifdef __OBJC__
#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>

static inline NSColor *geist_rgb(uint32_t hex, CGFloat a) {
    return [NSColor colorWithSRGBRed:((hex >> 16) & 255u) / 255.0 green:((hex >> 8) & 255u) / 255.0 blue:(hex & 255u) / 255.0 alpha:a];
}
static inline NSColor *geist_color(GeistColor c, BOOL dark) { return geist_rgb(GEIST_RGB[c][dark ? 1 : 0], 1.0); }

// The font in `file` under the icons folder at `size`, or nil when it is missing.
static inline NSFont *geist_file(NSString *file, CGFloat size) {
    // The app's own folder first, then a source checkout's.
    for (NSString *dir in @[ NSBundle.mainBundle.resourcePath ?: @"", @"resources" ]) {
        NSURL *url = [NSURL fileURLWithPath:[NSString stringWithFormat:@"%@/icons/%@.ttf", dir, file]];
        NSArray *found = CFBridgingRelease(CTFontManagerCreateFontDescriptorsFromURL((__bridge CFURLRef)url));
        if (found.count) return CFBridgingRelease(CTFontCreateWithFontDescriptor((__bridge CTFontDescriptorRef)found[0], size, NULL));
    }
    return nil;
}
// Geist at `size`, or the system font when its file is missing. `tabular` has digits of equal width, for a clock.
static inline NSFont *geist_font(CGFloat size, NSFontWeight weight, BOOL tabular) {
    static NSCache<NSString *, NSFont *> *fonts;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ fonts = [[NSCache alloc] init]; });
    NSString *file = tabular ? @"geist/Geist-Tabular" : (weight >= NSFontWeightSemibold ? @"geist/Geist-SemiBold" : (weight >= NSFontWeightMedium ? @"geist/Geist-Medium" : @"geist/Geist-Regular"));
    NSString *key = [NSString stringWithFormat:@"%@/%.2f", file, size];
    NSFont *hit = [fonts objectForKey:key];
    if (hit) return hit;
    hit = geist_file(file, size) ?: (tabular ? [NSFont monospacedDigitSystemFontOfSize:size weight:weight] : [NSFont systemFontOfSize:size weight:weight]);
    [fonts setObject:hit forKey:key];
    return hit;
}

// Whether y runs down in `ctx`. A live view has an identity CTM even when it is flipped: AppKit notes the flip on the
// NSGraphicsContext. A bitmap has no such context, and carries the flip in its CTM.
static inline bool geist_y_down(CGContextRef ctx) {
    NSGraphicsContext *gc = NSGraphicsContext.currentContext;
    if (gc && gc.CGContext == ctx) return gc.isFlipped;
    CGAffineTransform t = CGContextGetCTM(ctx);
    return t.a * t.d - t.b * t.c < 0.0;
}
// Draws one of the icons above with sides of `side` in the middle of `box`, the right way up whichever way y runs.
static inline void geist_draw_icon(CGContextRef ctx, UniChar icon, CGFloat side, NSRect box, NSColor *c) {
    static NSCache<NSNumber *, NSFont *> *fonts;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ fonts = [[NSCache alloc] init]; });
    NSFont *font = [fonts objectForKey:@(side)];
    if (!font) {
        if (!(font = geist_file(@"lucide/Orphic-Icons", side))) return;
        [fonts setObject:font forKey:@(side)];
    }
    CGGlyph glyph = 0;
    if (!CTFontGetGlyphsForCharacters((__bridge CTFontRef)font, &icon, &glyph, 1)) return;
    bool down = geist_y_down(ctx);
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, NSMidX(box) - side * 0.5, NSMidY(box) + (down ? side : -side) * 0.5); // the lower left corner
    if (down) CGContextScaleCTM(ctx, 1.0, -1.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
    CGContextSetFillColorWithColor(ctx, c.CGColor);
    CTFontDrawGlyphs((__bridge CTFontRef)font, &glyph, &CGPointZero, 1, ctx);
    CGContextRestoreGState(ctx);
}
#endif

#endif
