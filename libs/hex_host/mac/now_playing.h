#pragma once
#import <Foundation/Foundation.h>
#include <sys/types.h>

// What macOS says is playing, in any app: browsers, Music, Spotify, VLC and anything else that shows
// up in Control Center. An open audio stream isn't enough to go on, because apps keep theirs open for a
// while after you pause.
//
// Only Apple's own programs may read this since macOS 15.4, so the scripts run in /usr/bin/osascript.
// They read whether something is playing and its process, never what it is. Commands are the separate
// pause and play, never the toggle.

typedef enum {
    HEX_NOW_PLAYING_UNKNOWN = 0, // macOS didn't say. Ask the players themselves.
    HEX_NOW_PLAYING_IDLE,        // Nothing was playing, so nothing was touched.
    HEX_NOW_PLAYING_PAUSED,      // Something was playing and was told to pause.
} HexNowPlaying;

static NSString *hex_now_playing_script(NSString *body) {
    return [NSString stringWithFormat:
        @"function run() {\n"
        @"  try {\n"
        @"    $.NSBundle.bundleWithPath('/System/Library/PrivateFrameworks/MediaRemote.framework').load;\n"
        @"    ObjC.bindFunction('MRMediaRemoteSendCommand', ['bool', ['int', 'id']]);\n"
        @"    const now = $.NSClassFromString('MRNowPlayingRequest');\n"
        @"    const player = () => now.localNowPlayingPlayerPath.client.processIdentifier;\n"
        @"%@"
        @"  } catch (e) { return 'unknown'; }\n"
        @"}\n", body];
}

/// Pauses what is playing and waits up to a second for it to stop, so a resume right after sees it paused.
static NSString *hex_now_playing_pause_script(void) {
    return hex_now_playing_script(
        @"    if (now.localIsPlaying === false) return 'idle';\n"
        @"    if (now.localIsPlaying !== true) return 'unknown';\n"
        @"    const pid = player();\n"
        @"    if (!$.MRMediaRemoteSendCommand(1, $())) return 'unknown';\n"
        @"    for (let i = 0; i < 200 && now.localIsPlaying; i++) $.NSThread.sleepForTimeInterval(0.005);\n"
        @"    return 'paused ' + pid;\n");
}

/// Resumes `pid` if it is still the current player and still paused.
static NSString *hex_now_playing_resume_script(pid_t pid) {
    return hex_now_playing_script([NSString stringWithFormat:
        @"    if (player() !== %d || now.localIsPlaying !== false) return 'idle';\n"
        @"    $.MRMediaRemoteSendCommand(0, $());\n"
        @"    for (let i = 0; i < 50 && !now.localIsPlaying; i++) $.NSThread.sleepForTimeInterval(0.01);\n"
        @"    return 'resumed';\n", (int)pid]);
}

static HexNowPlaying hex_now_playing_parse(NSString *said, pid_t *pid) {
    *pid = 0;
    NSString *line = [said stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if ([line isEqualToString:@"idle"]) return HEX_NOW_PLAYING_IDLE;
    if (![line hasPrefix:@"paused "]) return HEX_NOW_PLAYING_UNKNOWN;
    *pid = (pid_t)[line substringFromIndex:7].intValue;
    return HEX_NOW_PLAYING_PAUSED;
}
