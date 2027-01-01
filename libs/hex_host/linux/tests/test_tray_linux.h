// Included exclusively by test_linux_host.c.
// The tray icon and its menu over a caller-supplied private `dbus-daemon --session` (ORPHIC_TEST_SNI_DBUS=1).
#ifndef HEX_TEST_TRAY_LINUX_H
#define HEX_TEST_TRAY_LINUX_H

static bool sni_dbus_call_at(const char *dest, const char *path, const char *method, const char *a1, const char *a2,
                             char *out, size_t cap) {
    char dest_arg[128];
    snprintf(dest_arg, sizeof(dest_arg), "--dest=%s", dest);
    char *argv[10] = {
        "dbus-send", "--session", "--print-reply", dest_arg,
        (char *)path, (char *)method, (char *)a1, (char *)a2, NULL, NULL
    };
    ssize_t n = hx_spawn_capture(argv, out, cap, 2000);
    return n > 0;
}

static bool sni_dbus_call(const char *dest, const char *method, const char *a1, const char *a2,
                          char *out, size_t cap) {
    return sni_dbus_call_at(dest, "/StatusNotifierItem", method, a1, a2, out, cap);
}

// The name of the error a call gets back, or "" when it's answered.
static void sni_error_of(void *lib, void *obs, const char *dest, const char *path, const char *iface,
                         const char *member, const char *arg, char out[96]) {
    void (*err_init)(HxDbusErr *) = dlsym(lib, "dbus_error_init");
    void (*err_free)(HxDbusErr *) = dlsym(lib, "dbus_error_free");
    void *(*msg_call)(const char *, const char *, const char *, const char *) = dlsym(lib, "dbus_message_new_method_call");
    uint32_t (*msg_append)(void *, int, ...) = dlsym(lib, "dbus_message_append_args");
    void *(*ask)(void *, void *, int, HxDbusErr *) = dlsym(lib, "dbus_connection_send_with_reply_and_block");
    void (*msg_unref)(void *) = dlsym(lib, "dbus_message_unref");
    assert(err_init && err_free && msg_call && msg_append && ask && msg_unref);
    void *call = msg_call(dest, path, iface, member);
    assert(call != NULL && (!arg || msg_append(call, 's', &arg, 0)));
    HxDbusErr err;
    err_init(&err);
    void *reply = ask(obs, call, 2000, &err);
    snprintf(out, 96, "%s", reply || !err.name ? "" : err.name);
    if (reply) msg_unref(reply);
    msg_unref(call);
    err_free(&err);
}

// The icon is at one path and its menu at another. Anywhere else there's nothing, so a tray that
// tries other paths first goes on to the right one, and a click sent there does nothing.
static void check_tray_paths(void *lib, void *obs, uint64_t tray, const char *dest) {
    static const char item[] = "org.kde.StatusNotifierItem", props[] = "org.freedesktop.DBus.Properties";
    static const char intro[] = "org.freedesktop.DBus.Introspectable";
    static const char *const empty[] = { "/org/ayatana/NotificationItem", "/any/other/path", "/" };
    static const char unknown[] = "org.freedesktop.DBus.Error.UnknownObject";
    char buf[8192], name[96];
    for (size_t i = 0; i < sizeof(empty) / sizeof(empty[0]); i++) {
        sni_error_of(lib, obs, dest, empty[i], props, "GetAll", item, name);
        assert(strcmp(name, unknown) == 0);
        sni_error_of(lib, obs, dest, empty[i], props, "Get", item, name);
        assert(strcmp(name, unknown) == 0);
        sni_error_of(lib, obs, dest, empty[i], item, "Activate", NULL, name);
        assert(strcmp(name, unknown) == 0);
        sni_error_of(lib, obs, dest, empty[i], item, "ContextMenu", NULL, name);
        assert(strcmp(name, unknown) == 0);
        sni_error_of(lib, obs, dest, empty[i], intro, "Introspect", NULL, name);
        assert(strcmp(name, strcmp(empty[i], "/") == 0 ? "" : unknown) == 0);
    }
    // The menu isn't an icon either, and says what it is.
    sni_error_of(lib, obs, dest, "/MenuBar", item, "Activate", NULL, name);
    assert(strcmp(name, "org.freedesktop.DBus.Error.UnknownMethod") == 0);
    assert(hex_mac_status_poll(tray) == 0);
    assert(sni_dbus_call_at(dest, "/MenuBar", "org.freedesktop.DBus.Introspectable.Introspect", NULL, NULL, buf, sizeof(buf)));
    assert(strstr(buf, "com.canonical.dbusmenu") && !strstr(buf, item));
    assert(sni_dbus_call_at(dest, "/MenuBar", "org.freedesktop.DBus.Properties.GetAll",
                            "string:com.canonical.dbusmenu", NULL, buf, sizeof(buf)));
    assert(strstr(buf, "\"Version\"") && strstr(buf, "\"normal\""));
    assert(sni_dbus_call_at(dest, "/", "org.freedesktop.DBus.Introspectable.Introspect", NULL, NULL, buf, sizeof(buf)));
    assert(strstr(buf, "StatusNotifierItem") && strstr(buf, "MenuBar") && !strstr(buf, "NewIcon"));
    assert(sni_dbus_call_at(dest, "/any/other/path", "org.freedesktop.DBus.Peer.Ping", NULL, NULL, buf, sizeof(buf)));
    sni_error_of(lib, obs, dest, "/StatusNotifierItem", item, "Activate", NULL, name);
    assert(name[0] == '\0' && hex_mac_status_poll(tray) == 3u);
}

static bool menu_dbus_call(const char *dest, const char *method, const char *a1, const char *a2, const char *a3,
                           char *out, size_t cap) {
    char dest_arg[128], full[96];
    snprintf(dest_arg, sizeof(dest_arg), "--dest=%s", dest);
    snprintf(full, sizeof(full), "com.canonical.dbusmenu.%s", method);
    char *argv[] = { "dbus-send", "--session", "--print-reply", dest_arg, "/MenuBar", full,
                     (char *)a1, (char *)a2, (char *)a3, NULL };
    return hx_spawn_capture(argv, out, cap, 2000) > 0;
}

// The menu a tray draws, and what comes back when something in it is clicked.
static void check_tray_menu(uint64_t tray, const char *dest) {
    static const char spec[] =
        "H\tReady\nS\nI\t1\t0\t1\t\t\tStart Dictation\thold Right_Alt\n"
        "B\tMicrophone\nI\t301\t1\t1\t\t\tDesk_mic\nI\t302\t0\t1\t\t\tHeadset\nE\n"
        "I\t5\t0\t0\tv\tos\tPaste Last Dictation\nI\t4\t0\t1\tq\tc\tQuit Orphic\n";
    char buf[16384];
    assert(hex_mac_status_set_menu(tray, (const uint8_t *)spec, sizeof(spec) - 1) == 1u);
    assert(menu_dbus_call(dest, "GetLayout", "int32:0", "int32:-1", "array:string:", buf, sizeof(buf)));
    assert(strstr(buf, "\"Ready\"") && strstr(buf, "\"Start Dictation (hold Right__Alt)\"") && strstr(buf, "\"separator\""));
    assert(strstr(buf, "\"Desk__mic\"") && strstr(buf, "\"checkmark\"") && strstr(buf, "\"submenu\""));
    // One level down has the submenu, but not what's in it.
    assert(menu_dbus_call(dest, "GetLayout", "int32:0", "int32:1", "array:string:", buf, sizeof(buf)));
    assert(strstr(buf, "\"Microphone\"") && !strstr(buf, "\"Headset\""));
    assert(menu_dbus_call(dest, "GetGroupProperties", "array:int32:302", "array:string:", NULL, buf, sizeof(buf)));
    assert(strstr(buf, "\"Headset\"") && !strstr(buf, "\"Quit Orphic\""));

    assert(hex_mac_status_poll(tray) == 0);
    assert(menu_dbus_call(dest, "Event", "int32:302", "string:hovered", "variant:int32:0", buf, sizeof(buf)));
    assert(menu_dbus_call(dest, "Event", "int32:5", "string:clicked", "variant:int32:0", buf, sizeof(buf)));
    assert(hex_mac_status_poll(tray) == 0);
    assert(menu_dbus_call(dest, "Event", "int32:302", "string:clicked", "variant:int32:0", buf, sizeof(buf)));
    assert(hex_mac_status_poll(tray) == 302u && hex_mac_status_poll(tray) == 0);
}

// The id of the item whose label contains `label`, or 0. `buf` holds a printed GetGroupProperties.
static int menu_id_of(const char *buf, const char *label) {
    const char *at = strstr(buf, label), *id = NULL;
    for (const char *p = buf; at && (p = strstr(p, "struct {")) != NULL && p < at; p++) id = strstr(p, "int32 ");
    return id ? atoi(id + 6) : 0;
}

// A tray remembers items by id, so a line that comes and goes can't move the ids of the others.
static void check_menu_ids(uint64_t tray, const char *dest) {
    static const char idle[] =
        "I\t1\t0\t1\t\t\tStart Dictation\nS\nB\tRecent\nI\t1000\t0\t1\t\t\tHello\nE\nS\n"
        "B\tMicrophone\nI\t301\t1\t1\t\t\tDesk mic\nE\nI\t5\t0\t0\t\t\tPaste Last Dictation\n";
    static const char busy[] =
        "H\tRecording meeting\nS\nI\t1\t0\t1\t\t\tStart Dictation\nS\nB\tRecent\nI\t1000\t0\t1\t\t\tHello\nE\nS\n"
        "B\tMicrophone\nI\t301\t0\t1\t\t\tDesk mic\nE\nI\t5\t0\t1\t\t\tPaste Last Dictation\n";
    static const char *const rows[] = { "\"Start Dictation\"", "\"Recent\"", "\"Hello\"", "\"Microphone\"", "\"Paste Last Dictation\"" };
    char before[16384], after[16384];
    assert(hex_mac_status_set_menu(tray, (const uint8_t *)idle, sizeof(idle) - 1) == 1u);
    assert(menu_dbus_call(dest, "GetGroupProperties", "array:int32:", "array:string:", NULL, before, sizeof(before)));
    assert(hex_mac_status_set_menu(tray, (const uint8_t *)busy, sizeof(busy) - 1) == 1u);
    assert(menu_dbus_call(dest, "GetGroupProperties", "array:int32:", "array:string:", NULL, after, sizeof(after)));
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        int id = menu_id_of(before, rows[i]);
        assert(id != 0 && id == menu_id_of(after, rows[i]));
    }
    assert(menu_id_of(before, "\"Paste Last Dictation\"") == 5 && menu_id_of(before, "\"Recording meeting\"") == 0);
    assert(strstr(before, "\"checkmark\"") && !strstr(after, "\"checkmark\""));
    assert(menu_dbus_call(dest, "GetGroupProperties", "array:int32:301", "array:string:", NULL, after, sizeof(after)));
    // A mark that's gone is said to be gone.
    assert(strstr(after, "\"toggle-state\"") && strstr(after, "int32 0"));
}

static void test_sni_mode_mapping_and_dbus(void) {
    assert(strcmp(hx_sni_mode_icon(0), "orphic-symbolic") == 0);
    assert(strcmp(hx_sni_mode_icon(1), "orphic-active-symbolic") == 0);
    assert(strcmp(hx_sni_mode_icon(2), "orphic-symbolic") == 0);
    assert(strcmp(hx_sni_mode_icon(3), "dialog-error-symbolic") == 0);
    assert(strcmp(hx_sni_mode_icon(4), "orphic-active-symbolic") == 0);
    assert(strcmp(hx_sni_mode_icon(5), "call-start-symbolic") == 0);
    assert(strcmp(hx_sni_mode_icon(99), "orphic-symbolic") == 0);

    assert(strcmp(hx_sni_mode_title(0), "Orphic") == 0);
    assert(strcmp(hx_sni_mode_title(1), "Orphic (Listening)") == 0);
    assert(strcmp(hx_sni_mode_title(2), "Orphic (Processing)") == 0);
    assert(strcmp(hx_sni_mode_title(3), "Orphic (Error)") == 0);
    assert(strcmp(hx_sni_mode_title(4), "Orphic (Recording)") == 0);
    assert(strcmp(hx_sni_mode_title(5), "Orphic (Call Detected)") == 0);
    assert(strcmp(hx_sni_mode_title(99), "Orphic") == 0);

    // Optional live smoke test against a caller-supplied private dbus-daemon --session.
    const char *run_dbus = getenv("ORPHIC_TEST_SNI_DBUS");
    if (!run_dbus || strcmp(run_dbus, "1") != 0) return;
    assert(getenv("DBUS_SESSION_BUS_ADDRESS") != NULL);

    typedef struct { const char *name; const char *message; unsigned flags; void *pad[5]; } DbErr;
    void *lib = dlopen("libdbus-1.so.3", RTLD_LAZY | RTLD_LOCAL | RTLD_NODELETE);
    assert(lib != NULL);
    void (*err_init)(DbErr *) = dlsym(lib, "dbus_error_init");
    uint32_t (*err_is_set)(const DbErr *) = dlsym(lib, "dbus_error_is_set");
    void (*err_free)(DbErr *) = dlsym(lib, "dbus_error_free");
    void *(*bus_get)(int, DbErr *) = dlsym(lib, "dbus_bus_get_private");
    void (*set_exit)(void *, uint32_t) = dlsym(lib, "dbus_connection_set_exit_on_disconnect");
    void (*add_match)(void *, const char *, DbErr *) = dlsym(lib, "dbus_bus_add_match");
    void (*conn_flush)(void *) = dlsym(lib, "dbus_connection_flush");
    uint32_t (*conn_rw)(void *, int) = dlsym(lib, "dbus_connection_read_write");
    void *(*conn_pop)(void *) = dlsym(lib, "dbus_connection_pop_message");
    uint32_t (*is_sig)(void *, const char *, const char *) = dlsym(lib, "dbus_message_is_signal");
    void (*msg_unref)(void *) = dlsym(lib, "dbus_message_unref");
    void (*conn_close)(void *) = dlsym(lib, "dbus_connection_close");
    void (*conn_unref)(void *) = dlsym(lib, "dbus_connection_unref");
    assert(err_init && err_is_set && err_free && bus_get && add_match && conn_flush &&
           conn_rw && conn_pop && is_sig && msg_unref && conn_close && conn_unref);

    DbErr err;
    err_init(&err);
    void *obs = bus_get(0, &err);
    assert(obs != NULL && !err_is_set(&err));
    if (set_exit) set_exit(obs, 0u);
    add_match(obs, "type='signal',interface='org.kde.StatusNotifierItem',path='/StatusNotifierItem'", &err);
    assert(!err_is_set(&err));
    conn_flush(obs);

    uint64_t tray = hex_mac_status_open();
    assert(tray != 0);
    char dest[96], buf[4096];
    snprintf(dest, sizeof(dest), "org.kde.StatusNotifierItem-%d-1", (int)getpid());
    bool ready = false;
    for (int i = 0; i < 40 && !ready; i++) {
        if (sni_dbus_call(dest, "org.freedesktop.DBus.Introspectable.Introspect", NULL, NULL, buf, sizeof(buf)) &&
            strstr(buf, "NewIcon") && strstr(buf, "NewTitle")) {
            ready = true;
        } else {
            hex_mac_sleep_ms(25);
        }
    }
    assert(ready);
    assert(sni_dbus_call(dest, "org.freedesktop.DBus.Properties.Get",
                         "string:org.kde.StatusNotifierItem", "string:IconName", buf, sizeof(buf)));
    assert(strstr(buf, "\"orphic-symbolic\"") != NULL);
    check_tray_paths(lib, obs, tray, dest);

    int new_icon = 0, new_title = 0;
    // 0 -> 1 (Listening): both IconName and Title change.
    assert(hex_mac_status_set_mode(tray, 1u) == 1u);
    for (int i = 0; i < 40 && (new_icon < 1 || new_title < 1); i++) {
        assert(conn_rw(obs, 50));
        void *m;
        while ((m = conn_pop(obs)) != NULL) {
            if (is_sig(m, "org.kde.StatusNotifierItem", "NewIcon")) new_icon++;
            if (is_sig(m, "org.kde.StatusNotifierItem", "NewTitle")) new_title++;
            msg_unref(m);
        }
    }
    assert(new_icon == 1 && new_title == 1);
    assert(sni_dbus_call(dest, "org.freedesktop.DBus.Properties.GetAll",
                         "string:org.kde.StatusNotifierItem", NULL, buf, sizeof(buf)));
    assert(strstr(buf, "orphic-active-symbolic") != NULL && strstr(buf, "Orphic (Listening)") != NULL);
    assert(strstr(buf, "IconThemePath") != NULL && strstr(buf, "/MenuBar") != NULL);
    check_tray_menu(tray, dest);
    add_match(obs, "type='signal',interface='com.canonical.dbusmenu',path='/MenuBar'", &err);
    assert(!err_is_set(&err));
    conn_flush(obs);
    check_menu_ids(tray, dest);
    int layout = 0, props = 0;
    for (int i = 0; i < 40 && (!layout || !props); i++) {
        assert(conn_rw(obs, 50));
        void *m;
        while ((m = conn_pop(obs)) != NULL) {
            layout += is_sig(m, "com.canonical.dbusmenu", "LayoutUpdated") != 0;
            props += is_sig(m, "com.canonical.dbusmenu", "ItemsPropertiesUpdated") != 0;
            msg_unref(m);
        }
    }
    assert(layout > 0 && props > 0);

    // 1 -> 4 (Recording): same IconName, new Title -> only NewTitle fires.
    assert(hex_mac_status_set_mode(tray, 4u) == 1u);
    for (int i = 0; i < 40 && new_title < 2; i++) {
        assert(conn_rw(obs, 50));
        void *m;
        while ((m = conn_pop(obs)) != NULL) {
            if (is_sig(m, "org.kde.StatusNotifierItem", "NewIcon")) new_icon++;
            if (is_sig(m, "org.kde.StatusNotifierItem", "NewTitle")) new_title++;
            msg_unref(m);
        }
    }
    assert(new_icon == 1 && new_title == 2);
    assert(sni_dbus_call(dest, "org.freedesktop.DBus.Properties.Get",
                         "string:org.kde.StatusNotifierItem", "string:Title", buf, sizeof(buf)));
    assert(strstr(buf, "Orphic (Recording)") != NULL);

    // 4 -> 0 (Idle): both IconName and Title change back.
    assert(hex_mac_status_set_mode(tray, 0u) == 1u);
    for (int i = 0; i < 40 && (new_icon < 2 || new_title < 3); i++) {
        assert(conn_rw(obs, 50));
        void *m;
        while ((m = conn_pop(obs)) != NULL) {
            if (is_sig(m, "org.kde.StatusNotifierItem", "NewIcon")) new_icon++;
            if (is_sig(m, "org.kde.StatusNotifierItem", "NewTitle")) new_title++;
            msg_unref(m);
        }
    }
    assert(new_icon == 2 && new_title == 3);

    assert(hex_mac_status_close(tray) == 1u);
    conn_close(obs);
    conn_unref(obs);
    err_free(&err);
    dlclose(lib);
    printf("ok: SNI live D-Bus signals verified (NewIcon=%d, NewTitle=%d)\n", new_icon, new_title);
}

#endif
