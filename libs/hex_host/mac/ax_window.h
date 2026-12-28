// Reads the text of the window someone is typing in, so names in the conversation around the text box can be
// spelled right. Runs off the main thread within one deadline, and stops as soon as `current` says no.
#ifndef HEX_AX_WINDOW_H
#define HEX_AX_WINDOW_H

#import <ApplicationServices/ApplicationServices.h>
#import <Foundation/Foundation.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

// Characters to keep, most of them from above the text box.
#define HEX_PAGE_ABOVE 9000u
#define HEX_PAGE_BELOW 3000u
#define HEX_PAGE_TEXTS 500
#define HEX_PAGE_VISITS 1500u
#define HEX_PAGE_DEPTH 40u
// One piece of text can be a whole document.
#define HEX_PAGE_PIECE 4000u

typedef bool (^HexPageCurrent)(void);

typedef struct {
    uint64_t       deadline;
    uint32_t       visits;
    HexPageCurrent __unsafe_unretained current;
} HexPageRun;

// False once time is up, the dictation moved on, or a password box took the keyboard.
static bool page_ready(const HexPageRun *run, AXUIElementRef el) {
    if (!run->current()) return false;
    uint64_t now = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    if (now + 1000000ULL >= run->deadline) return false;
    float left = (float)(run->deadline - now) / 1e9f;
    return AXUIElementSetMessagingTimeout(el, left > 0.1f ? 0.1f : left) == kAXErrorSuccess;
}

static id page_copy(const HexPageRun *run, AXUIElementRef el, CFStringRef name) {
    CFTypeRef value = NULL;
    if (!page_ready(run, el) || AXUIElementCopyAttributeValue(el, name, &value) != kAXErrorSuccess) return nil;
    return CFBridgingRelease(value);
}

static bool page_is_element(id value) {
    return value && CFGetTypeID((__bridge CFTypeRef)value) == AXUIElementGetTypeID();
}

// Text collected from the text box outward. `up` pieces come nearest first and are turned around at the end.
static bool page_keep(NSMutableArray<NSString *> *out, NSUInteger *used, NSUInteger most, id value, bool up) {
    if (![value isKindOfClass:NSString.class]) return *used < most;
    NSString *text = [value stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (text.length < 2) return *used < most;
    NSUInteger room = MIN((NSUInteger)HEX_PAGE_PIECE, most - *used);
    if (text.length > room) {
        NSRange part = NSMakeRange(up ? text.length - room : 0, room);
        text = [text substringWithRange:[text rangeOfComposedCharacterSequencesForRange:part]];
    }
    [out addObject:text];
    *used += text.length + 1;
    return *used < most;
}

// Web pages, and apps built from them, list their pieces of text in reading order in a single question.
static void page_read_web(
    const HexPageRun *run, AXUIElementRef page, AXUIElementRef from, bool up,
    NSMutableArray<NSString *> *out, NSUInteger *used, NSUInteger most
) {
    if (!page_ready(run, page)) return;
    NSDictionary *question = @{
        @"AXSearchKey": @"AXStaticTextSearchKey",
        @"AXDirection": up ? @"AXDirectionPrevious" : @"AXDirectionNext",
        @"AXResultsLimit": @(HEX_PAGE_TEXTS),
        @"AXStartElement": (__bridge id)from,
        @"AXVisibleOnly": @NO,
        @"AXImmediateDescendantsOnly": @NO,
    };
    CFTypeRef answer = NULL;
    AXError err = AXUIElementCopyParameterizedAttributeValue(
        page, CFSTR("AXUIElementsForSearchPredicate"), (__bridge CFTypeRef)question, &answer);
    NSArray *found = err == kAXErrorSuccess ? CFBridgingRelease(answer) : nil;
    if (![found isKindOfClass:NSArray.class]) return;
    for (id piece in found) {
        if (!page_is_element(piece)) continue;
        AXUIElementRef el = (__bridge AXUIElementRef)piece;
        if (!page_ready(run, el) || !page_keep(out, used, most, page_copy(run, el, kAXValueAttribute), up)) return;
    }
}

// Other apps are read one element at a time, starting with whatever is closest to the text box.
static bool page_read_tree(
    HexPageRun *run, AXUIElementRef el, bool up, uint32_t depth,
    NSMutableArray<NSString *> *out, NSUInteger *used, NSUInteger most
) {
    if (depth > HEX_PAGE_DEPTH) return true;
    if (run->visits >= HEX_PAGE_VISITS || !page_ready(run, el)) return false;
    run->visits++;
    NSArray *names = @[
        (__bridge id)kAXRoleAttribute, (__bridge id)kAXSubroleAttribute, (__bridge id)kAXValueAttribute,
        (__bridge id)kAXTitleAttribute, (__bridge id)kAXDescriptionAttribute, (__bridge id)kAXChildrenAttribute,
    ];
    CFArrayRef raw = NULL;
    if (AXUIElementCopyMultipleAttributeValues(el, (__bridge CFArrayRef)names, 0, &raw) != kAXErrorSuccess) return true;
    NSArray *got = CFBridgingRelease(raw);
    if (![got isKindOfClass:NSArray.class] || got.count != names.count) return true;
    if ([got[1] isEqual:(__bridge id)kAXSecureTextFieldSubrole]) return true;
    if ([got[0] isEqual:(__bridge id)kAXMenuBarRole] || [got[0] isEqual:(__bridge id)kAXScrollBarRole]) return true;
    NSArray *children = [got[5] isKindOfClass:NSArray.class] ? got[5] : @[];
    // A label repeats what its children say, so it only counts at the end of a branch.
    id text = [got[2] isKindOfClass:NSString.class] && [got[2] length] > 0 ? got[2] : nil;
    if (!text && children.count == 0) {
        text = [got[3] isKindOfClass:NSString.class] && [got[3] length] > 0 ? got[3] : got[4];
    }
    if (!up && !page_keep(out, used, most, text, up)) return false;
    for (id child in up ? children.reverseObjectEnumerator : children.objectEnumerator) {
        if (!page_is_element(child)) continue;
        if (!page_read_tree(run, (__bridge AXUIElementRef)child, up, depth + 1, out, used, most)) return false;
    }
    return !up || page_keep(out, used, most, text, up);
}

static NSString *page_join(NSMutableArray<NSString *> *above, NSMutableArray<NSString *> *below) {
    NSMutableArray<NSString *> *all = below;
    // What is below the text box counts less, so it goes first, and the closest text above it goes last.
    [all addObjectsFromArray:above.reverseObjectEnumerator.allObjects];
    return all.count > 0 ? [all componentsJoinedByString:@"\n"] : nil;
}

static NSString *copy_window_text(AXUIElementRef box, uint64_t deadline, HexPageCurrent current) {
    HexPageRun run = { .deadline = deadline, .visits = 0, .current = current };
    NSMutableArray<NSString *> *above = [NSMutableArray array], *below = [NSMutableArray array];
    NSUInteger used_above = 0, used_below = 0;
    // From the text box up to the window, remembering the way.
    NSMutableArray *path = [NSMutableArray arrayWithObject:(__bridge id)box];
    id page = nil;
    while (path.count < 80) {
        AXUIElementRef at = (__bridge AXUIElementRef)path.lastObject;
        id role = page_copy(&run, at, kAXRoleAttribute);
        if (!role) return nil;
        if ([role isEqual:@"AXWebArea"]) page = path.lastObject;
        if ([role isEqual:(__bridge id)kAXWindowRole] || [role isEqual:(__bridge id)kAXApplicationRole]) break;
        id parent = page_copy(&run, at, kAXParentAttribute);
        if (!page_is_element(parent) || [parent isEqual:path.lastObject]) break;
        [path addObject:parent];
    }
    if (page) {
        AXUIElementRef web = (__bridge AXUIElementRef)page;
        page_read_web(&run, web, box, true, above, &used_above, HEX_PAGE_ABOVE);
        page_read_web(&run, web, box, false, below, &used_below, HEX_PAGE_BELOW);
        if (above.count + below.count > 0) return page_join(above, below);
    }
    for (NSUInteger i = 1; i < path.count; i++) {
        NSArray *children = page_copy(&run, (__bridge AXUIElementRef)path[i], kAXChildrenAttribute);
        if (![children isKindOfClass:NSArray.class]) continue;
        NSUInteger mine = [children indexOfObject:path[i - 1]];
        NSUInteger split = mine == NSNotFound ? children.count : mine;
        for (NSUInteger k = split; k > 0; k--) {
            if (!page_is_element(children[k - 1])) continue;
            if (!page_read_tree(&run, (__bridge AXUIElementRef)children[k - 1], true, 0, above, &used_above, HEX_PAGE_ABOVE)) break;
        }
        for (NSUInteger k = split + 1; k < children.count; k++) {
            if (!page_is_element(children[k])) continue;
            if (!page_read_tree(&run, (__bridge AXUIElementRef)children[k], false, 0, below, &used_below, HEX_PAGE_BELOW)) break;
        }
    }
    return page_join(above, below);
}

#endif
