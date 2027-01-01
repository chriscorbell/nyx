#pragma once
#import <CoreAudio/AudioHardware.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#include <stdlib.h>
#include <unistd.h>

// Single source of truth for Orphic's own bundle identifiers (desktop, Live, dev).
static inline NSArray<NSString *> *hex_own_bundle_ids(void) {
    return @[
        @"anomaly.hex",
        @"anomaly.blood-hex",
        @"anomaly.blood-hex.live",
        @"com.chriscorbell.orphic",
        @"com.chriscorbell.orphic.dev",
    ];
}

// VoiceProcessingIO can expose a quiet microphone monitor as running *output*.
// Never count it as media or route it through the global tap, even with other media playing.
static inline bool hex_recorder_bundle(NSString *bundle) {
    if (!bundle) return false;
    for (NSString *identifier in hex_own_bundle_ids()) {
        if ([bundle isEqualToString:identifier]) return true;
    }
    return [bundle hasPrefix:@"com.chriscorbell.orphic"] || [bundle hasPrefix:@"anomaly.blood-hex."];
}

static inline AudioObjectID hex_self_audio_process_object(void) {
    pid_t pid = getpid();
    AudioObjectID proc_obj = kAudioObjectUnknown;
    UInt32 sz = sizeof(proc_obj);
    AudioObjectPropertyAddress addr = {
        kAudioHardwarePropertyTranslatePIDToProcessObject,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain,
    };
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, sizeof(pid), &pid, &sz, &proc_obj) != noErr) {
        return kAudioObjectUnknown;
    }
    return proc_obj;
}

static const AudioObjectPropertyAddress kHexProcessList = {
    kAudioHardwarePropertyProcessObjectList, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain,
};

// False when Core Audio wouldn't say. An empty list is an answer too: true, with no objects.
static inline bool hex_read_process_list(AudioObjectID **objects, size_t *count) {
    *objects = NULL;
    *count = 0;
    // A process may start or exit between the two HAL calls. Re-size on growth;
    // on shrink use only the IDs actually returned.
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        UInt32 capacity = 0;
        if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &kHexProcessList, 0, NULL, &capacity) != noErr) return false;
        if (capacity < sizeof(AudioObjectID)) return capacity == 0;
        AudioObjectID *list = malloc(capacity);
        if (!list) return false;
        UInt32 bytes = capacity;
        OSStatus status = AudioObjectGetPropertyData(kAudioObjectSystemObject, &kHexProcessList, 0, NULL, &bytes, list);
        if (status == noErr && bytes <= capacity && bytes % sizeof(*list) == 0) {
            *count = bytes / sizeof(*list);
            if (*count > 0) *objects = list;
            else free(list);
            return true;
        }
        free(list);
        if (bytes <= capacity && status != kAudioHardwareBadPropertySizeError) break;
    }
    return false;
}

// NULL when the list is empty or couldn't be read.
static inline AudioObjectID *hex_copy_process_list(size_t *count) {
    AudioObjectID *objects = NULL;
    (void)hex_read_process_list(&objects, count);
    return objects;
}

static inline bool hex_exclude_audio_process(AudioObjectID object) {
    AudioObjectPropertyAddress addr = {
        kAudioProcessPropertyPID, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain,
    };
    pid_t pid = 0;
    UInt32 bytes = sizeof(pid);
    if (AudioObjectGetPropertyData(object, &addr, 0, NULL, &bytes, &pid) != noErr || bytes != sizeof(pid) || pid == getpid()) return true;
    addr.mSelector = kAudioProcessPropertyBundleID;
    CFStringRef bundle = NULL;
    bytes = sizeof(bundle);
    if (AudioObjectGetPropertyData(object, &addr, 0, NULL, &bytes, &bundle) != noErr) return true;
    NSString *identifier = CFBridgingRelease(bundle);
    return !identifier || hex_recorder_bundle(identifier);
}

static inline bool hex_audio_proc_running(AudioObjectID obj, AudioObjectPropertySelector sel) {
    const AudioObjectPropertyAddress addr = { sel, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    UInt32 running = 0, bytes = sizeof(running);
    return AudioObjectGetPropertyData(obj, &addr, 0, NULL, &bytes, &running) == noErr && running != 0;
}

// True when the GUI session is locked or off-console (browsers can keep output open past a call while locked).
static inline bool hex_audio_session_is_locked(void) {
    CFDictionaryRef dict = CGSessionCopyCurrentDictionary();
    if (!dict) return false;
    CFTypeRef locked = CFDictionaryGetValue(dict, CFSTR("CGSSessionScreenIsLocked"));
    CFTypeRef on_console = CFDictionaryGetValue(dict, kCGSessionOnConsoleKey);
    bool is_locked = (locked && CFGetTypeID(locked) == CFBooleanGetTypeID() && CFBooleanGetValue((CFBooleanRef)locked))
        || (on_console && CFGetTypeID(on_console) == CFBooleanGetTypeID() && !CFBooleanGetValue((CFBooleanRef)on_console));
    CFRelease(dict);
    return is_locked;
}
