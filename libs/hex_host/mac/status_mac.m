#import "hex_host.h"
#include <sys/stat.h>
#import <AppKit/AppKit.h>
#import <dispatch/dispatch.h>
#import <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define STATUS_RING_CAP  16u
#define STATUS_RING_MASK (STATUS_RING_CAP - 1u)

@interface HexStatusCtrl : NSObject <NSMenuDelegate> {
@public
    uint32_t             ring[STATUS_RING_CAP];
    atomic_uint_fast32_t w;
    atomic_uint_fast32_t r;
    uint64_t             last_mode;
}
@property (nonatomic, strong) NSStatusItem *item;
@property (nonatomic, strong) NSImage *idleIcon;
@property (nonatomic, strong) NSImage *recordingIcon;
@property (nonatomic, copy) NSString *lastTitle;
@property (nonatomic, assign) BOOL menuOpen;
@property (nonatomic, strong, nullable) NSMenu *pendingMenu;
- (void)pushCmd:(uint32_t)cmd;
- (void)onMenuItem:(id)sender;
@end

@implementation HexStatusCtrl
- (void)pushCmd:(uint32_t)cmd {
    uint32_t wi = atomic_load_explicit(&w, memory_order_relaxed);
    uint32_t ri = atomic_load_explicit(&r, memory_order_acquire);
    if ((wi - ri) < STATUS_RING_CAP) {
        ring[wi & STATUS_RING_MASK] = cmd;
        atomic_store_explicit(&w, wi + 1u, memory_order_release);
        hex_mac_wake_ui();
    }
}
- (void)onMenuItem:(id)sender {
    if ([sender isKindOfClass:[NSMenuItem class]]) {
        NSInteger tag = [(NSMenuItem *)sender tag];
        if (tag > 0) [self pushCmd:(uint32_t)tag];
    }
}
- (void)menuWillOpen:(NSMenu *)menu { (void)menu; self.menuOpen = YES; }
- (void)menuDidClose:(NSMenu *)menu {
    (void)menu;
    self.menuOpen = NO;
    if (self.pendingMenu && self.item) {
        NSMenu *next = self.pendingMenu;
        self.pendingMenu = nil;
        self.item.menu = next;
    }
}
@end

static void apply_menu_symbol(NSMenuItem *mi, NSString * _Nullable symbol, NSString * _Nullable tint) {
    if (!symbol || symbol.length == 0) { mi.image = nil; return; }
    NSImage *img = [NSImage imageWithSystemSymbolName:symbol accessibilityDescription:nil];
    if (!img) return;
    if (tint && [tint isEqualToString:@"red"]) {
        NSImageSymbolConfiguration *cfg = [NSImageSymbolConfiguration configurationWithHierarchicalColor:[NSColor systemRedColor]];
        NSImage *tinted = [img imageWithSymbolConfiguration:cfg];
        if (tinted) { tinted.template = NO; mi.image = tinted; return; }
    }
    img.template = YES;
    mi.image = img;
}

static NSMenuItem *make_item(HexStatusCtrl *ctrl, NSString *title, NSInteger tag,
                             NSString *keyEq, NSEventModifierFlags mods, BOOL enabled, BOOL checked) {
    NSMenuItem *mi = [[NSMenuItem alloc] initWithTitle:title
                                                action:(enabled && tag > 0 ? @selector(onMenuItem:) : nil)
                                         keyEquivalent:(keyEq ? keyEq : @"")];
    mi.tag = tag;
    if (enabled && tag > 0) mi.target = ctrl;
    mi.enabled = enabled;
    if (keyEq && keyEq.length > 0 && mods != 0) mi.keyEquivalentModifierMask = mods;
    mi.state = checked ? NSControlStateValueOn : NSControlStateValueOff;
    return mi;
}

static NSString *hex_status_app_name(void) {
    NSBundle *b = [NSBundle mainBundle];
    id n = [b objectForInfoDictionaryKey:@"CFBundleDisplayName"] ?: [b objectForInfoDictionaryKey:@"CFBundleName"];
    return ([n isKindOfClass:[NSString class]] && ((NSString *)n).length > 0) ? (NSString *)n : @"Nyx";
}

static NSMenu *build_default_menu(HexStatusCtrl *ctrl) {
    NSString *appName = hex_status_app_name();
    NSMenu *menu = [[NSMenu alloc] initWithTitle:appName];
    menu.autoenablesItems = NO;
    menu.delegate = ctrl;
    [menu addItem:make_item(ctrl, @"Toggle Dictation", 1, @"", 0, YES, NO)];
    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItem:make_item(ctrl, @"Paste Last Transcript", 5, @"V", NSEventModifierFlagOption | NSEventModifierFlagShift, YES, NO)];
    [menu addItem:make_item(ctrl, @"Copy Last Transcript", 6, @"", 0, YES, NO)];
    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItem:make_item(ctrl, @"History", 2, @"", 0, YES, NO)];
    [menu addItem:make_item(ctrl, @"Vocabulary", 7, @"", 0, YES, NO)];
    [menu addItem:make_item(ctrl, @"Appearance", 8, @"", 0, YES, NO)];
    [menu addItem:make_item(ctrl, @"Settings…", 3, @",", NSEventModifierFlagCommand, YES, NO)];
    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItem:make_item(ctrl, [@"Quit " stringByAppendingString:appName], 4, @"q", NSEventModifierFlagCommand, YES, NO)];
    return menu;
}

static NSURL *bundled_icon_url(NSString *stem) {
    if (stem.length == 0) return nil;
    NSBundle *b = [NSBundle mainBundle];
    NSURL *bundled = [b URLForResource:stem withExtension:@"png" subdirectory:@"icons"];
    if (bundled || [b.bundlePath hasSuffix:@".app"]) return bundled;
    NSString *exeDir = b.executablePath.stringByDeletingLastPathComponent;
    if (exeDir.length == 0) return nil;
    NSString *fname = [stem stringByAppendingString:@".png"];
    for (NSString *rel in @[ @"../Resources/icons", @"../resources/icons", @"resources/icons" ]) {
        NSString *cand = [[[exeDir stringByAppendingPathComponent:rel] stringByAppendingPathComponent:fname] stringByStandardizingPath];
        const char *cs = cand.fileSystemRepresentation;
        struct stat st;
        if (cs && lstat(cs, &st) == 0 && S_ISREG(st.st_mode)) return [NSURL fileURLWithPath:cand];
    }
    return nil;
}

static NSURL *icon_url(const uint8_t *name, uint64_t len) {
    if (!name || !len || len > 32) return nil;
    for (uint64_t i = 0; i < len; i++) {
        if (name[i] < 'a' || name[i] > 'z') return nil;
    }
    return bundled_icon_url([[NSString alloc] initWithBytes:name length:(NSUInteger)len encoding:NSASCIIStringEncoding]);
}

static NSImage *load_menubar_icon(NSString *stem, NSString *fallbackSym, NSString *desc) {
    NSURL *url = bundled_icon_url(stem);
    if (url) {
        NSData *data = [NSData dataWithContentsOfURL:url options:0 error:nil];
        NSImage *img = data ? [[NSImage alloc] initWithData:data] : nil;
        if (img && img.isValid) {
            // 36x36 Retina template PNG rendered at 18x18 pt (matching Rust Hex status_item.rs).
            img.size = NSMakeSize(18.0, 18.0);
            img.template = YES;
            img.accessibilityDescription = desc;
            return img;
        }
    }
    NSImage *sym = [NSImage imageWithSystemSymbolName:fallbackSym accessibilityDescription:desc];
    if (sym) sym.template = YES;
    return sym;
}

uint64_t hex_mac_icon_rgba(const uint8_t *name, uint64_t len, uint64_t side, uint8_t *out, uint64_t cap) {
    if (!out || side == 0 || side > 1024 || cap < 4 * side * side) return 0;
    @autoreleasepool {
        NSURL *url = icon_url(name, len);
        if (!url) return 0;
        NSImage *image = [[NSImage alloc] initWithContentsOfURL:url];
        CGImageRef cg = [image CGImageForProposedRect:NULL context:nil hints:nil];
        if (!cg) return 0;
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef ctx = CGBitmapContextCreate(out, side, side, 8, side * 4, cs,
                                                 kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
        CGColorSpaceRelease(cs);
        if (!ctx) return 0;
        CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
        CGContextSetBlendMode(ctx, kCGBlendModeCopy);
        CGContextDrawImage(ctx, CGRectMake(0, 0, side, side), cg);
        CGContextRelease(ctx);
        // Core Graphics premultiplies alpha. The shared UI uploader takes straight RGBA.
        for (uint64_t j = 0; j < 4 * side * side; j += 4) {
            unsigned a = out[j + 3];
            if (a && a < 255) {
                for (int k = 0; k < 3; k++) out[j + k] = (uint8_t)MIN(255u, (255u * out[j + k] + a / 2) / a);
            }
        }
        return 1;
    }
}

uint64_t hex_mac_status_set_icon(uint64_t handle, const uint8_t *name, uint64_t len) {
    if (!handle || ![NSThread isMainThread]) return 0;
    @autoreleasepool {
        NSURL *url = icon_url(name, len);
        if (!url) return 0;
        NSImage *image = [[NSImage alloc] initWithContentsOfURL:url];
        if (!image.isValid) return 0;
        NSBundle *b = [NSBundle mainBundle];
        BOOL isDefaultRuby = (len == 4 && memcmp(name, "ruby", 4) == 0);
        BOOL hasCompiledIcon = [b.bundlePath hasSuffix:@".app"] && [b URLForResource:@"Assets" withExtension:@"car"] != nil;
        // Preserve the native compiled Liquid Glass bundle icon for the default finish;
        // keep the idle menu bar item as the crisp monochrome Nyx mark.
        NSApp.applicationIconImage = (isDefaultRuby && hasCompiledIcon) ? nil : image;
        return 1;
    }
}

uint64_t hex_mac_status_open(void) {
    if (![NSThread isMainThread]) return 0;
    @autoreleasepool {
        HexStatusCtrl *ctrl = [[HexStatusCtrl alloc] init];
        atomic_init(&ctrl->w, 0u);
        atomic_init(&ctrl->r, 0u);
        ctrl->last_mode = UINT64_MAX;
        ctrl.lastTitle = @"";
        NSStatusItem *item = [[NSStatusBar systemStatusBar] statusItemWithLength:NSVariableStatusItemLength];
        ctrl.idleIcon = load_menubar_icon(@"menubar-idle@2x", @"waveform", @"Nyx");
        ctrl.recordingIcon = load_menubar_icon(@"menubar-recording@2x", @"record.circle.fill", @"Nyx is recording");
        item.button.font = [NSFont monospacedDigitSystemFontOfSize:13.0 weight:NSFontWeightRegular];
        if (ctrl.idleIcon) {
            item.button.image = ctrl.idleIcon;
            item.button.imagePosition = NSImageLeading;
        } else {
            item.button.title = @"Nyx";
        }
        item.menu = build_default_menu(ctrl);
        ctrl.item = item;
        return (uint64_t)(uintptr_t)CFBridgingRetain(ctrl);
    }
}

uint64_t hex_mac_status_set_mode(uint64_t handle, uint64_t mode) {
    if (!handle || ![NSThread isMainThread]) return 0;
    HexStatusCtrl *ctrl = (__bridge HexStatusCtrl *)(void *)(uintptr_t)handle;
    if (ctrl->last_mode == mode) return 1u;
    ctrl->last_mode = mode;
    @autoreleasepool {
        NSStatusBarButton *btn = ctrl.item.button;
        if (mode == 4u || mode == 1u) {
            btn.image = ctrl.recordingIcon ?: ctrl.idleIcon;
            btn.contentTintColor = nil;
            return 1u;
        }
        if (mode == 5u) {
            NSImage *sym = [NSImage imageWithSystemSymbolName:@"phone.fill" accessibilityDescription:@"Call detected"];
            if (sym) { sym.template = YES; btn.image = sym; }
            btn.contentTintColor = NSColor.controlAccentColor;
            return 1u;
        }
        if (mode == 3u) {
            NSImage *img = [NSImage imageWithSystemSymbolName:@"exclamationmark.triangle" accessibilityDescription:[hex_status_app_name() stringByAppendingString:@" error"]];
            if (img) { img.template = YES; btn.image = img; }
            btn.contentTintColor = [NSColor systemRedColor];
            return 1u;
        }
        if (ctrl.idleIcon) btn.image = ctrl.idleIcon;
        btn.contentTintColor = nil;
        return 1u;
    }
}

uint64_t hex_mac_status_set_visible(uint64_t handle, uint64_t visible) {
    if (!handle || ![NSThread isMainThread]) return 0;
    HexStatusCtrl *ctrl = (__bridge HexStatusCtrl *)(void *)(uintptr_t)handle;
    @autoreleasepool {
        BOOL want = (visible != 0) ? YES : NO;
        if (ctrl.item.visible != want) ctrl.item.visible = want;
        return 1u;
    }
}

uint64_t hex_mac_status_set_title(uint64_t handle, const uint8_t *title, uint64_t len) {
    if (!handle || (len > 0 && !title) || ![NSThread isMainThread]) return 0;
    HexStatusCtrl *ctrl = (__bridge HexStatusCtrl *)(void *)(uintptr_t)handle;
    @autoreleasepool {
        NSString *next = (len == 0) ? @"" : [[NSString alloc] initWithBytes:title length:(NSUInteger)len encoding:NSUTF8StringEncoding];
        if (!next) return 0;
        if ([ctrl.lastTitle isEqualToString:next]) return 1u;
        ctrl.lastTitle = next;
        NSStatusBarButton *btn = ctrl.item.button;
        if (next.length > 0) btn.font = [NSFont monospacedDigitSystemFontOfSize:13.0 weight:NSFontWeightRegular];
        btn.title = next;
        return 1u;
    }
}

// Declarative TSV menu protocol from pure Blood:
//   S                                                                -> separator
//   H\ttitle                                                         -> disabled status header
//   I\ttag\tchecked\tenabled\tkey\tmods\ttitle[\tsym[\ttint]]        -> action item (mods: c/o/s, tint: ""|"red")
//   B\ttitle[\tsym[\ttint]]                                          -> begin submenu
//   E                                                                -> end submenu
uint64_t hex_mac_status_set_menu(uint64_t handle, const uint8_t *spec, uint64_t len) {
    if (!handle || !spec || len == 0 || memchr(spec, 0, (size_t)len) != NULL || ![NSThread isMainThread]) return 0;
    HexStatusCtrl *ctrl = (__bridge HexStatusCtrl *)(void *)(uintptr_t)handle;
    @autoreleasepool {
        NSString *text = [[NSString alloc] initWithBytes:spec length:(NSUInteger)len encoding:NSUTF8StringEncoding];
        if (!text) return 0;
        NSMenu *root = [[NSMenu alloc] initWithTitle:hex_status_app_name()];
        root.autoenablesItems = NO;
        root.delegate = ctrl;
        NSMenu *cur = root;

        for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
            if (line.length == 0) continue;
            NSArray<NSString *> *cols = [line componentsSeparatedByString:@"\t"];
            NSString *kind = cols[0];
            if ([kind isEqualToString:@"S"]) {
                [cur addItem:[NSMenuItem separatorItem]];
            } else if ([kind isEqualToString:@"H"] && cols.count >= 2) {
                [cur addItem:make_item(ctrl, cols[1], 0, @"", 0, NO, NO)];
            } else if ([kind isEqualToString:@"B"] && cols.count >= 2) {
                NSMenuItem *parent = [[NSMenuItem alloc] initWithTitle:cols[1] action:nil keyEquivalent:@""];
                if (cols.count >= 3) apply_menu_symbol(parent, cols[2], cols.count >= 4 ? cols[3] : nil);
                NSMenu *sub = [[NSMenu alloc] initWithTitle:cols[1]];
                sub.autoenablesItems = NO;
                parent.submenu = sub;
                [cur addItem:parent];
                cur = sub;
            } else if ([kind isEqualToString:@"E"]) {
                cur = root;
            } else if ([kind isEqualToString:@"I"] && cols.count >= 7) {
                NSInteger tag = (NSInteger)strtoll(cols[1].UTF8String, NULL, 10);
                NSEventModifierFlags mods = 0;
                if ([cols[5] containsString:@"c"]) mods |= NSEventModifierFlagCommand;
                if ([cols[5] containsString:@"o"]) mods |= NSEventModifierFlagOption;
                if ([cols[5] containsString:@"s"]) mods |= NSEventModifierFlagShift;
                NSMenuItem *mi = make_item(ctrl, cols[6], tag, cols[4], mods, [cols[3] isEqualToString:@"1"], [cols[2] isEqualToString:@"1"]);
                if (cols.count >= 8) apply_menu_symbol(mi, cols[7], cols.count >= 9 ? cols[8] : nil);
                [cur addItem:mi];
            }
        }
        if (ctrl.menuOpen && ctrl.item.menu) {
            NSMenu *live = ctrl.item.menu;
            if (live.numberOfItems > 0 && root.numberOfItems > 0) {
                NSMenuItem *a = [live itemAtIndex:0], *b = [root itemAtIndex:0];
                if (!a.isSeparatorItem && !b.isSeparatorItem && !a.enabled && !b.enabled && a.tag == 0 && b.tag == 0) {
                    a.title = b.title;
                }
            }
            ctrl.pendingMenu = root;
        } else {
            ctrl.pendingMenu = nil;
            ctrl.item.menu = root;
        }
        return 1u;
    }
}

uint64_t hex_mac_status_poll(uint64_t handle) {
    if (!handle) return 0;
    HexStatusCtrl *ctrl = (__bridge HexStatusCtrl *)(void *)(uintptr_t)handle;
    uint32_t ri = atomic_load_explicit(&ctrl->r, memory_order_relaxed);
    uint32_t wi = atomic_load_explicit(&ctrl->w, memory_order_acquire);
    if (ri == wi) return 0;
    uint32_t cmd = ctrl->ring[ri & STATUS_RING_MASK];
    atomic_store_explicit(&ctrl->r, ri + 1u, memory_order_release);
    return (uint64_t)cmd;
}

static void hex_status_release_on_main(uint64_t handle) {
    @autoreleasepool {
        HexStatusCtrl *ctrl = (__bridge_transfer HexStatusCtrl *)(void *)(uintptr_t)handle;
        ctrl.pendingMenu = nil;
        if (ctrl.item) {
            ctrl.item.menu.delegate = nil;
            [[NSStatusBar systemStatusBar] removeStatusItem:ctrl.item];
            ctrl.item = nil;
        }
    }
}

uint64_t hex_mac_status_close(uint64_t handle) {
    if (!handle) return 0;
    if ([NSThread isMainThread]) hex_status_release_on_main(handle);
    else dispatch_async(dispatch_get_main_queue(), ^{ hex_status_release_on_main(handle); });
    return 1;
}
