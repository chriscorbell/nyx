#ifndef HEX_LINUX_TRAY_H
#define HEX_LINUX_TRAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// What the tray icon (runtime_linux.c) and its menu (menu_linux.c) use of libdbus-1.

typedef struct { const char *name; const char *message; unsigned flags; void *pad[5]; } HxDbusErr;
// Oversized, pointer-aligned mirror of libdbus-1's DBusMessageIter (72 bytes on LP64).
typedef struct { void *d1; void *d2; uint32_t d3; int d4[9]; void *pad[4]; } HxDbusIter;

typedef struct {
    void        (*err_init)(HxDbusErr *);
    void        (*err_free)(HxDbusErr *);
    void       *(*bus_get)(int, HxDbusErr *);
    int         (*req_name)(void *, const char *, unsigned, HxDbusErr *);
    void       *(*msg_call)(const char *, const char *, const char *, const char *);
    void       *(*msg_ret)(void *);
    void       *(*msg_err)(void *, const char *, const char *);
    void       *(*msg_sig)(const char *, const char *, const char *);
    uint32_t    (*msg_append)(void *, int, ...);
    uint32_t    (*msg_get_args)(void *, HxDbusErr *, int, ...);
    uint32_t    (*msg_is_call)(void *, const char *, const char *);
    int         (*msg_get_type)(void *);
    const char *(*msg_get_path)(void *);
    void        (*msg_unref)(void *);
    void        (*iter_init_append)(void *, HxDbusIter *);
    uint32_t    (*iter_append)(HxDbusIter *, int, const void *);
    uint32_t    (*iter_open)(HxDbusIter *, int, const char *, HxDbusIter *);
    uint32_t    (*iter_close)(HxDbusIter *, HxDbusIter *);
    void        (*iter_abandon)(HxDbusIter *, HxDbusIter *);
    uint32_t    (*iter_init)(void *, HxDbusIter *);
    uint32_t    (*iter_next)(HxDbusIter *);
    int         (*iter_type)(HxDbusIter *);
    void        (*iter_get)(HxDbusIter *, void *);
    void        (*iter_recurse)(HxDbusIter *, HxDbusIter *);
    uint32_t    (*conn_send)(void *, void *, uint32_t *);
    void        (*conn_flush)(void *);
    uint32_t    (*conn_rw)(void *, int);
    void       *(*conn_pop)(void *);
    void        (*conn_close)(void *);
    void        (*conn_unref)(void *);
} HxDbusApi;

// Appends a value in a variant, and a "{sv}" entry.
bool hx_dbus_variant(const HxDbusApi *db, HxDbusIter *it, int type, const char *sig, const void *val);
bool hx_dbus_entry(const HxDbusApi *db, HxDbusIter *arr, const char *key, int type, const char *sig, const void *val);

#define HX_PROPS_IFACE "org.freedesktop.DBus.Properties"
#define HX_INTRO_IFACE "org.freedesktop.DBus.Introspectable"
#define HX_MENU_PATH  "/MenuBar"
#define HX_MENU_IFACE "com.canonical.dbusmenu"

typedef struct HxMenu HxMenu;

// Reads the menu `build_status_menu_spec` describes. NULL when out of memory.
HxMenu *hx_menu_parse(const uint8_t *spec, uint64_t len);
void    hx_menu_free(HxMenu *menu);
// Answers one call to the menu. Returns the reply to send, or NULL when it isn't a call the menu
// knows. `clicked` gets the tag of an item the user chose.
void   *hx_menu_answer(const HxDbusApi *db, const HxMenu *menu, uint32_t revision, void *msg, uint32_t *clicked);
// The signal that says what every item looks like now. NULL when it can't be made.
void   *hx_menu_changed(const HxDbusApi *db, const HxMenu *menu);

#endif
