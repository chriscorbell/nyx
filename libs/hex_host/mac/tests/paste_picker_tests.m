#import <assert.h>
#import <stdint.h>
#import <stdio.h>

static uint64_t g_wake_count = 0;
void hex_mac_wake_ui(void) { g_wake_count++; }

#define HEX_PARITY_SNAPSHOT 1
#import "paste_picker_mac.m"

static void test_filtered_orig_idx_and_empty_guard(void) {
    @autoreleasepool {
        NSString *tsv =
            @"1\tFirst dictation\tjust now\tFirst dictation\tToday\t\tNotes\t\t1000\n"
            @"2\tSecond one\t1m ago\tSecond one\tToday\t\t\t\t900\n"
            @"3\tRead the clip\t2m ago\tRead the clip\tToday\t\t\t\t800\n"
            @"4\tFix glass rim\t3m ago\tFix glass rim\tToday\t\tRune\t4.0 s\t700\n";
        NSData *data = [tsv dataUsingEncoding:NSUTF8StringEncoding];
        NSArray<HexPPRow *> *rows = pp_parse(data, YES);
        assert(rows.count == 4);
        assert(rows[0].origIdx == 0 && [rows[0].rowId isEqualToString:@"1"]);
        assert(rows[3].origIdx == 3 && [rows[3].stats isEqualToString:@"4.0 s"]);

        HexPPCtrl *ctrl = [[HexPPCtrl alloc] init];
        HexPPCard *card = [ctrl buildCard];
        assert(card != nil);
        [ctrl populate:rows sel:0];

        // Filtering by app: visual row 0 must emit unfiltered origIdx 3.
        ctrl.query = @"rune";
        [ctrl refilterKeep:-1 top:YES];
        assert(ctrl.filt.count == 1 && ctrl.sel == 0);
        pthread_mutex_lock(&g_lock); g_open = 1; g_gen = 42; g_act = 0; g_act_idx = 0; pthread_mutex_unlock(&g_lock);
        ctrl.activeGen = 42;
        ctrl.uiOpen = YES;
        [ctrl emit:1u close:YES];
        uint64_t out[2] = {0, 0};
        assert(hex_mac_paste_picker_poll(out, 2) == 1u);
        assert(out[0] == 1u && out[1] == 3u);

        // Query filter matching one line of text: visual row 0 must emit unfiltered origIdx 2.
        ctrl.query = @"clip";
        [ctrl refilterKeep:-1 top:YES];
        assert(ctrl.filt.count == 1 && ctrl.filt[0].origIdx == 2);
        pthread_mutex_lock(&g_lock); g_open = 1; g_gen = 43; g_act = 0; g_act_idx = 0; pthread_mutex_unlock(&g_lock);
        ctrl.activeGen = 43;
        ctrl.uiOpen = YES;
        [ctrl emit:2u close:NO];
        assert(hex_mac_paste_picker_poll(out, 2) == 2u);
        assert(out[0] == 2u && out[1] == 2u);

        // Empty query result: paste action must NOT emit origIdx 0.
        ctrl.query = @"zzzz-no-match";
        [ctrl refilterKeep:-1 top:YES];
        assert(ctrl.filt.count == 0);
        [ctrl emit:1u close:YES];
        assert(hex_mac_paste_picker_poll(out, 2) == 0u);
        assert(ctrl.uiOpen == YES);

        // Cancel (act 4) on empty filter emits UINT64_MAX and closes.
        [ctrl emit:4u close:YES];
        assert(hex_mac_paste_picker_poll(out, 2) == 4u);
        assert(out[1] == UINT64_MAX);
        assert(g_wake_count >= 3);
    }
}

static void test_geometry(void) {
    @autoreleasepool {
        NSString *tsv =
            @"1\tHello\tjust now\tHello there\tToday\thello um there\tNotes\t\t1000\n"
            @"7\tFix rim\t3m ago\tFix rim\tToday\t\tSafari\t4.0 s\t700\n";
        HexPPCtrl *ctrl = [[HexPPCtrl alloc] init];
        HexPPCard *card = [ctrl buildCard];
        [ctrl populate:pp_parse([tsv dataUsingEncoding:NSUTF8StringEncoding], YES) sel:0];

        // Search field, rows and preview pane share one inset from the panel edge.
        NSRect f = card.fieldRect, pane = card.insp.frame, row = [card.rail rectForRow:0];
        assert(NSMinX(f) == PP_IN && NSMinY(f) == PP_IN && NSMaxX(f) == PP_W - PP_IN);
        assert(PP_W - NSMaxX(pane) == PP_IN && PP_H - NSMaxY(pane) == PP_IN);
        assert(NSMinX(row) == PP_IN && NSMaxX(row) + PP_IN == NSMinX(pane));

        // Buttons in the preview pane, and the Cleaned / Raw halves inside their track.
        NSUInteger seen = 0;
        for (NSView *v in card.insp.subviews) {
            if (![v isKindOfClass:[HexPPBtn class]] || v.hidden) continue;
            HexPPBtn *b = (HexPPBtn *)v;
            CGFloat below = NSHeight(pane) - NSMaxY(b.frame);
            assert(b.rad == (b.tag >= 10 ? GEIST_R_BADGE : GEIST_R_CONTROL));
            if (b.tag == 1) assert(NSWidth(pane) - NSMaxX(b.frame) == below);
            if (b.tag == 10) assert(NSMinX(b.frame) == below);
            seen++;
        }
        assert(seen == 4);
    }
}

static bool rect_near(CGRect a, CGRect b) {
    return fabs(a.origin.x - b.origin.x) < 0.01 && fabs(a.origin.y - b.origin.y) < 0.01 &&
           fabs(a.size.width - b.size.width) < 0.01 && fabs(a.size.height - b.size.height) < 0.01;
}

static void test_squircle_path(void) {
    CGRect r = CGRectMake(3, 5, 120, 80);
    CGPathRef p = hg_squircle(r, 22);
    assert(rect_near(CGPathGetPathBoundingBox(p), r));
    // Symmetric across both axes, and it cuts the corner like a radius does.
    for (int i = 0; i < 40; i++) {
        CGFloat x = i * 0.7 + 0.1, y = (i * 7 % 40) * 0.7 + 0.1;
        bool in = CGPathContainsPoint(p, NULL, CGPointMake(3 + x, 5 + y), false);
        assert(in == CGPathContainsPoint(p, NULL, CGPointMake(123 - x, 5 + y), false));
        assert(in == CGPathContainsPoint(p, NULL, CGPointMake(3 + x, 85 - y), false));
        assert(in == CGPathContainsPoint(p, NULL, CGPointMake(3 + y, 5 + x), false));
    }
    CGFloat edge = 22.0 * (1.0 - M_SQRT1_2);
    assert(!CGPathContainsPoint(p, NULL, CGPointMake(3 + edge - 0.6, 5 + edge - 0.6), false));
    assert(CGPathContainsPoint(p, NULL, CGPointMake(3 + edge + 0.6, 5 + edge + 0.6), false));
    CGPathRelease(p);
    // A radius past half the height becomes a capsule instead of folding over.
    p = hg_squircle(CGRectMake(0, 0, 60, 26), 40);
    assert(rect_near(CGPathGetPathBoundingBox(p), CGRectMake(0, 0, 60, 26)));
    CGPathRelease(p);
}

// In Orphic's own font and in the theme picked in Settings, whatever the Mac's own is.
static void test_theme(void) {
    @autoreleasepool {
        for (int dark = 0; dark < 2; dark++) {
            HexPPCard *card = (HexPPCard *)hex_snap_paste_picker(@"1\tHello\tjust now\tHello there\n", 0, dark);
            assert([card.appearance.name isEqualToString:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua]);
            assert([card.search.textColor isEqual:geist_rgb(dark ? 0xededed : 0x171717, 1)]);
            assert([card.search.font.familyName hasPrefix:@"Geist"]);
        }
        const NSFontWeight w[] = { NSFontWeightRegular, NSFontWeightMedium, NSFontWeightSemibold };
        NSMutableSet<NSString *> *faces = [NSMutableSet set];
        for (int i = 0; i < 3; i++) [faces addObject:geist_font(13, w[i], NO).fontName];
        [faces addObject:geist_font(13, NSFontWeightMedium, YES).fontName];
        assert(faces.count == 4);
    }
}

static void check_stage(BOOL dark) {
    @autoreleasepool {
        NSView *card = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, PP_W, PP_H)];
        card.wantsLayer = YES;
        HexPPStage *stage = [[HexPPStage alloc] initWithCard:card radius:GEIST_R_WINDOW dark:dark];
        assert(NSWidth(stage.frame) == PP_W + PP_OUT_X * 2.0);
        assert(NSHeight(stage.frame) == PP_H + PP_OUT_TOP + PP_OUT_BOT);
        [stage layoutSubtreeIfNeeded];
        // The shadow lies under the card and is softer in a light theme.
        assert(stage.shade.superlayer == stage.shell.layer && stage.shade.zPosition < card.layer.zPosition);
        assert(stage.shade.shadowOpacity == (dark ? 0.62f : 0.16f) && stage.shade.shadowPath != NULL);

        CALayer *move = stage.shell.layer;
        [stage animateOpen:NO];
        assert([[move animationForKey:@"pp_move"] isKindOfClass:[CASpringAnimation class]]);
        assert([move animationForKey:@"pp_fade"]);
        [stage animateOpen:YES];
        assert(![move animationForKey:@"pp_move"] && [move animationForKey:@"pp_fade"]);
        [stage animateClose:^{}];
        assert([move animationForKey:@"pp_fade"].duration <= 0.1);
        [stage resetTransform];
        assert(![move animationForKey:@"pp_move"] && ![move animationForKey:@"pp_fade"]);
        assert(move.opacity == 1.0f && CATransform3DIsIdentity(move.transform));
    }
}

int main(void) {
    test_filtered_orig_idx_and_empty_guard();
    test_geometry();
    test_theme();
    test_squircle_path();
    check_stage(YES);
    check_stage(NO);
    printf("ok: paste_picker_tests\n");
    return 0;
}
