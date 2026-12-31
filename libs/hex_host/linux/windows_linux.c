// Chooses how Orphic's windows reach the screen on a Wayland desktop.
//
// The recording pill has to sit at the edge of the screen, stay on top and leave the keyboard to
// the app being typed in. On Wayland only the layer shell can do that, and GNOME doesn't have it.
// Its X11 support can: an override-redirect window goes where it's put and never takes the focus.
// So without a layer shell, Orphic opens its windows through X11. Shortcuts and paste still go through
// the desktop's portals, which have nothing to do with the windows.
#include "linux_util.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

// The first X11 connection of a session starts the X server.
#define HX_X11_ANSWER_MS 4000

// Reads the number of a local display: ":0" and "unix:1.0" are 0 and 1, "host:0" isn't local.
int hx_x11_local_display(const char *display) {
    if (!display) return -1;
    const char *colon = strrchr(display, ':');
    if (!colon || (colon != display && strncmp(display, "unix:", 5) != 0)) return -1;
    char *end = NULL;
    errno = 0;
    long n = strtol(colon + 1, &end, 10);
    if (errno != 0 || end == colon + 1 || n < 0 || n > 65535 || (*end != '\0' && *end != '.')) return -1;
    return (int)n;
}

// Whether an X server answers. Asked over a plain socket, because a server that never starts would
// hang any X11 library for good.
static bool hx_x11_answers(const char *display) {
    int n = hx_x11_local_display(display);
    if (n < 0) return false;
    struct sockaddr_un at = { .sun_family = AF_UNIX };
    snprintf(at.sun_path, sizeof(at.sun_path), "/tmp/.X11-unix/X%d", n);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) return false;
    // Little-endian, protocol 11.0, no credentials. A refusal is an answer too.
    static const uint8_t hello[12] = { 'l', 0, 11, 0 };
    bool ok = connect(fd, (const struct sockaddr *)&at, sizeof(at)) == 0
        && send(fd, hello, sizeof(hello), MSG_NOSIGNAL) == (ssize_t)sizeof(hello);
    if (ok) {
        struct pollfd p = { .fd = fd, .events = POLLIN };
        int r;
        do { r = poll(&p, 1, HX_X11_ANSWER_MS); } while (r < 0 && errno == EINTR);
        uint8_t first;
        ok = r > 0 && (p.revents & POLLIN) != 0 && read(fd, &first, 1) == 1;
    }
    close(fd);
    return ok;
}

uint64_t hex_mac_linux_choose_windows(void) {
    const char *wd = getenv("WAYLAND_DISPLAY");
    if (!wd || !wd[0]) return hx_is_x11() ? 1u : 0u;
    // Unknown counts as having one: Wayland windows are the normal case.
    if (hx_wl_layer_shell() != HX_LAYER_SHELL_MISSING || !hx_x11_answers(getenv("DISPLAY"))) return 0;
    // The window code picks X11 when there's no WAYLAND_DISPLAY. This runs before any other thread.
    if (setenv(HX_WAYLAND_BEHIND_X11, wd, 1) != 0 || unsetenv("WAYLAND_DISPLAY") != 0) return 0;
    return 1;
}
