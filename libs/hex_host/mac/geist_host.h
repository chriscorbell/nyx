// Geist for the windows Nyx draws without Blood: the Mac's meeting capsule, and the Paste Last lists on the Mac and on
// Windows. The colors, sizes and corners are those of src/theme.blood and src/design_system.blood;
// src/geist_tests.blood fails when they differ. The fonts are the files in resources/icons/geist.
#ifndef NYX_GEIST_HOST_H
#define NYX_GEIST_HOST_H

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
    [GEIST_LINK] = {0x4f41e1, 0x909afe},
    [GEIST_DONE] = {0x107d32, 0x62c073},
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

// Geist at `size`, or the system font when its file is missing. `tabular` has digits of equal width, for a clock.
static inline NSFont *geist_font(CGFloat size, NSFontWeight weight, BOOL tabular) {
    static NSCache<NSString *, NSFont *> *fonts;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ fonts = [[NSCache alloc] init]; });
    NSString *file = tabular ? @"Geist-Tabular" : (weight >= NSFontWeightSemibold ? @"Geist-SemiBold" : (weight >= NSFontWeightMedium ? @"Geist-Medium" : @"Geist-Regular"));
    NSString *key = [NSString stringWithFormat:@"%@/%.2f", file, size];
    NSFont *hit = [fonts objectForKey:key];
    if (hit) return hit;
    // The app's own folder first, then a source checkout's.
    for (NSString *dir in @[ NSBundle.mainBundle.resourcePath ?: @"", @"resources" ]) {
        NSURL *url = [NSURL fileURLWithPath:[NSString stringWithFormat:@"%@/icons/geist/%@.ttf", dir, file]];
        NSArray *found = CFBridgingRelease(CTFontManagerCreateFontDescriptorsFromURL((__bridge CFURLRef)url));
        if (found.count) hit = CFBridgingRelease(CTFontCreateWithFontDescriptor((__bridge CTFontDescriptorRef)found[0], size, NULL));
        if (hit) break;
    }
    if (!hit) hit = tabular ? [NSFont monospacedDigitSystemFontOfSize:size weight:weight] : [NSFont systemFontOfSize:size weight:weight];
    [fonts setObject:hit forKey:key];
    return hit;
}
#endif

#endif
