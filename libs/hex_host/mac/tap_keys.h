// What macOS lets our event taps hear.
//
// A refused Input Monitoring entry makes macOS strip ordinary keys (Esc, letters) from every tap
// the app creates, even with Accessibility on. Modifiers still arrive, so dictation starts and then
// can't be canceled. The tap list shows what is left of a tap's mask.
#pragma once

#import <ApplicationServices/ApplicationServices.h>
#import <stdbool.h>
#import <stdint.h>
#import <unistd.h>

#define TAP_KEYS_MAX 128u

static inline bool tap_list_hears_keys(const CGEventTapInformation *taps, uint32_t n, pid_t pid) {
    bool mine = false;
    for (uint32_t i = 0; i < n && i < TAP_KEYS_MAX; i++) {
        if (taps[i].tappingProcess != pid) continue;
        if (taps[i].eventsOfInterest & CGEventMaskBit(kCGEventKeyDown)) return true;
        mine = true;
    }
    return !mine;
}

// True when it can't be told.
static inline bool tap_hears_keys(void) {
    CGEventTapInformation taps[TAP_KEYS_MAX];
    uint32_t n = 0;
    if (CGGetEventTapList(TAP_KEYS_MAX, taps, &n) != kCGErrorSuccess) return true;
    return tap_list_hears_keys(taps, n, getpid());
}
