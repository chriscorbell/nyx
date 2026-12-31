// Included exclusively by test_portal_linux.c, after test_portal_mock_dbus.h.
// A mock org.freedesktop.portal.GlobalShortcuts: what the user answers, which keys they settle on,
// and the presses that follow.
#ifndef HEX_TEST_SHORTCUTS_MOCK_DBUS_H
#define HEX_TEST_SHORTCUTS_MOCK_DBUS_H

typedef struct {
    atomic_bool stop, ready;
    atomic_int  answer;     // the Response code to BindShortcuts
    atomic_bool knows_app;  // false = no desktop entry, as GNOME answers
    atomic_int  binds;
    atomic_bool press;      // send a press and a release, then new keys
    char        wanted[HX_KEY_TRIGGER_CAP]; // the preferred trigger for "dictate"
    char        sess[256];
    // The same for the key that cancels, which Orphic asks for as an app of its own.
    atomic_bool knows_cancel, press_cancel;
    atomic_int  cancel_answer, cancel_binds, cancel_closes;
    const char *cancel_keys;
    char        cancel_wanted[HX_KEY_TRIGGER_CAP];
    char        cancel_sess[256];
} MockKeysPortal;

typedef struct {
    atomic_int  downs, ups, readies, cancels, awakes;
    atomic_ullong stamps; // of the last press and release, added up
    atomic_bool stop;
    int         stop_pipe[2];
} KeysSeen;

static void keys_seen_fn(void *ud, uint64_t which, bool down, uint64_t stamp_ms) {
    KeysSeen *k = (KeysSeen *)ud;
    if (which == HX_KEY_CANCEL) {
        assert(down);
        atomic_fetch_add(&k->cancels, 1);
        return;
    }
    if (which == HX_KEY_AWAKE) {
        atomic_fetch_add(&k->awakes, 1);
        return;
    }
    assert(which == HX_KEY_DICTATE);
    atomic_fetch_add(&k->stamps, stamp_ms);
    atomic_fetch_add(down ? &k->downs : &k->ups, 1);
}

static void keys_ready_fn(void *ud, bool ready) { if (ready) atomic_fetch_add(&((KeysSeen *)ud)->readies, 1); }

static void *keys_listener_thread(void *arg) {
    KeysSeen *k = (KeysSeen *)arg;
    hx_keys_run(k->stop_pipe[0], &k->stop, keys_seen_fn, keys_ready_fn, k);
    return NULL;
}

// Appends a(sa{sv}) with one shortcut and the keys it has.
static void mock_put_shortcuts(const HxPortalDbus *db, HxPortalDbusIter *at, const char *id, const char *keys) {
    HxPortalDbusIter list, item, dict;
    assert(db->iter_open(at, HX_DBUS_TYPE_ARRAY, "(sa{sv})", &list));
    assert(db->iter_open(&list, HX_DBUS_TYPE_STRUCT, NULL, &item));
    assert(db->iter_append_basic(&item, HX_DBUS_TYPE_STRING, &id));
    assert(db->iter_open(&item, HX_DBUS_TYPE_ARRAY, "{sv}", &dict));
    assert(hx_portal_dict_put_str(db, &dict, "trigger_description", keys));
    assert(db->iter_close(&item, &dict) && db->iter_close(&list, &item) && db->iter_close(at, &list));
}

static void mock_bind_response(const MockDbus *m, void *conn, const char *req, uint32_t code, const char *id, const char *keys) {
    const HxPortalDbus *db = &m->db;
    HxPortalDbusIter root, dict, entry, var;
    const char *key = "shortcuts";
    void *sig = m->msg_new_sig(req, HX_PORTAL_REQ_IFACE, "Response");
    db->iter_init_append(sig, &root);
    assert(db->iter_append_basic(&root, HX_DBUS_TYPE_UINT32, &code));
    assert(db->iter_open(&root, HX_DBUS_TYPE_ARRAY, "{sv}", &dict));
    if (code == 0) {
        assert(db->iter_open(&dict, HX_DBUS_TYPE_DICT, NULL, &entry));
        assert(db->iter_append_basic(&entry, HX_DBUS_TYPE_STRING, &key));
        assert(db->iter_open(&entry, HX_DBUS_TYPE_VARIANT, "a(sa{sv})", &var));
        mock_put_shortcuts(db, &var, id, keys);
        assert(db->iter_close(&entry, &var) && db->iter_close(&dict, &entry));
    }
    assert(db->iter_close(&root, &dict));
    assert(m->conn_send(conn, sig, NULL));
    db->msg_unref(sig);
    db->conn_flush(conn);
}

static void mock_key_signal(const MockDbus *m, void *conn, const char *sess, const char *id, const char *name, uint64_t stamp_ms) {
    const HxPortalDbus *db = &m->db;
    HxPortalDbusIter it;
    void *sig = m->msg_new_sig(HX_PORTAL_OBJ_PATH, HX_PORTAL_KEYS_IFACE, name);
    db->iter_init_append(sig, &it);
    assert(db->iter_append_basic(&it, HX_DBUS_TYPE_OBJPATH, &sess));
    if (strcmp(name, "ShortcutsChanged") == 0) mock_put_shortcuts(db, &it, id, "Super+C");
    else assert(db->iter_append_basic(&it, HX_DBUS_TYPE_STRING, &id));
    if (stamp_ms) assert(db->iter_append_basic(&it, HX_DBUS_TYPE_UINT64, &stamp_ms));
    assert(m->conn_send(conn, sig, NULL));
    db->msg_unref(sig);
    db->conn_flush(conn);
}

// Reads the keys Orphic suggests for its first shortcut out of BindShortcuts' a(sa{sv}), and returns its id.
static const char *mock_read_wanted(const HxPortalDbus *db, HxPortalDbusIter *at, char *out, size_t cap) {
    HxPortalDbusIter list, item, dict;
    const char *id = NULL;
    db->iter_recurse(at, &list);
    db->iter_recurse(&list, &item);
    db->iter_get_basic(&item, &id);
    assert(db->iter_next(&item));
    db->iter_recurse(&item, &dict);
    for (; db->iter_arg_type(&dict) == HX_DBUS_TYPE_DICT; (void)db->iter_next(&dict)) {
        HxPortalDbusIter entry, var;
        const char *key = NULL, *val = NULL;
        db->iter_recurse(&dict, &entry);
        db->iter_get_basic(&entry, &key);
        assert(db->iter_next(&entry));
        db->iter_recurse(&entry, &var);
        db->iter_get_basic(&var, &val);
        if (strcmp(key, "preferred_trigger") == 0) hx_strlcpy(out, val, cap);
    }
    return id;
}

// Whether the desktop has an entry for the app that Register names.
static bool mock_knows(MockKeysPortal *mp, const MockDbus *m, void *msg) {
    const char *app = NULL;
    HxPortalDbusIter it;
    assert(m->db.iter_init(msg, &it));
    m->db.iter_get_basic(&it, &app);
    return atomic_load(strcmp(app, HX_CANCEL_APP_ID) == 0 ? &mp->knows_cancel : &mp->knows_app);
}

static void mock_keys_msg(MockKeysPortal *mp, const MockDbus *m, void *conn, void *msg) {
    const HxPortalDbus *db = &m->db;
    char sender[HX_PORTAL_SENDER_CAP], htok[64], req[HX_PORTAL_OBJPATH_CAP];
    HxPortalDbusIter it;
    bool create = m->msg_is_call(msg, HX_PORTAL_KEYS_IFACE, "CreateSession") != 0;
    bool named = m->msg_is_call(msg, HX_PORTAL_HOST_IFACE, "Register") != 0;
    if (m->msg_is_call(msg, HX_PORTAL_PROPS_IFACE, "Get")) {
        HxPortalDbusIter r, v;
        const uint32_t version = 1;
        void *ret = m->msg_new_ret(msg);
        db->iter_init_append(ret, &r);
        assert(db->iter_open(&r, HX_DBUS_TYPE_VARIANT, "u", &v));
        assert(db->iter_append_basic(&v, HX_DBUS_TYPE_UINT32, &version));
        assert(db->iter_close(&r, &v) && m->conn_send(conn, ret, NULL));
        db->msg_unref(ret);
        db->conn_flush(conn);
    } else if (m->msg_is_call(msg, HX_PORTAL_SESS_IFACE, "Close")) {
        if (strcmp(db->msg_get_path(msg), mp->cancel_sess) == 0) atomic_fetch_add(&mp->cancel_closes, 1);
    } else if (named || (create && !atomic_load(&mp->knows_app))) {
        void *ret = named && mock_knows(mp, m, msg) ? m->msg_new_ret(msg)
                                                : m->msg_new_err(msg, "org.freedesktop.portal.Error.NotAllowed", "no entry");
        assert(m->conn_send(conn, ret, NULL));
        db->msg_unref(ret);
        db->conn_flush(conn);
    } else if (create) {
        assert(db->iter_init(msg, &it));
        mock_read_opts(db, &it, htok, sizeof(htok), NULL, NULL, NULL, NULL, 0, NULL);
        assert(hx_portal_sanitize_sender(m->msg_get_sender(msg), sender, sizeof(sender)));
        assert(hx_portal_request_path(sender, htok, req, sizeof(req)));
        char sess[256];
        snprintf(sess, sizeof(sess), "/org/freedesktop/portal/desktop/session/%s/k", sender);
        mock_reply_objpath(m, conn, msg, req);
        mock_send_response(m, conn, req, 0, sess, false, false, 0, NULL);
    } else if (m->msg_is_call(msg, HX_PORTAL_KEYS_IFACE, "BindShortcuts")) {
        const char *sess = NULL;
        char wanted[HX_KEY_TRIGGER_CAP] = { 0 };
        assert(db->iter_init(msg, &it));
        db->iter_get_basic(&it, &sess);
        assert(db->iter_next(&it));
        const char *id = mock_read_wanted(db, &it, wanted, sizeof(wanted));
        bool cancel = strcmp(id, "cancel") == 0;
        hx_strlcpy(cancel ? mp->cancel_sess : mp->sess, sess, sizeof(mp->sess));
        hx_strlcpy(cancel ? mp->cancel_wanted : mp->wanted, wanted, sizeof(mp->wanted));
        assert(db->iter_next(&it) && db->iter_next(&it));
        mock_read_opts(db, &it, htok, sizeof(htok), NULL, NULL, NULL, NULL, 0, NULL);
        assert(hx_portal_sanitize_sender(m->msg_get_sender(msg), sender, sizeof(sender)));
        assert(hx_portal_request_path(sender, htok, req, sizeof(req)));
        mock_reply_objpath(m, conn, msg, req);
        int code = atomic_load(cancel ? &mp->cancel_answer : &mp->answer);
        mock_bind_response(m, conn, req, (uint32_t)code, id, cancel ? mp->cancel_keys : "Super+X");
        atomic_fetch_add(cancel ? &mp->cancel_binds : &mp->binds, 1);
    }
}

static void *mock_keys_thread(void *arg) {
    MockKeysPortal *mp = (MockKeysPortal *)arg;
    MockDbus m;
    void *lib = mock_dbus_load(&m);
    void *conn = mock_portal_conn(&m);
    atomic_store(&mp->ready, true);
    while (!atomic_load(&mp->stop) && m.db.conn_rw(conn, 10)) {
        void *msg;
        while ((msg = m.db.conn_pop(conn)) != NULL) {
            mock_keys_msg(mp, &m, conn, msg);
            m.db.msg_unref(msg);
        }
        if (atomic_exchange(&mp->press, false)) {
            mock_key_signal(&m, conn, "/org/freedesktop/portal/desktop/session/other/k", "dictate", "Activated", 5);
            mock_key_signal(&m, conn, mp->sess, "dictate", "Activated", 7000000000ull);
            mock_key_signal(&m, conn, mp->sess, "dictate", "Deactivated", 40);
            mock_key_signal(&m, conn, mp->sess, "dictate", "ShortcutsChanged", 0);
        }
        if (atomic_exchange(&mp->press_cancel, false)) {
            mock_key_signal(&m, conn, mp->cancel_sess, "cancel", "Activated", 0);
            mock_key_signal(&m, conn, mp->cancel_sess, "cancel", "Deactivated", 0);
        }
    }
    m.db.conn_close(conn);
    m.db.conn_unref(conn);
    dlclose(lib);
    return NULL;
}

static void wait_for_state(uint64_t want) {
    for (int i = 0; i < 400 && hex_mac_linux_shortcuts_state() != want; i++) mock_sleep_ms(5);
    assert(hex_mac_linux_shortcuts_state() == want);
}

static void wait_for_count(atomic_int *n, int want) {
    for (int i = 0; i < 400 && atomic_load(n) != want; i++) mock_sleep_ms(5);
    assert(atomic_load(n) == want);
}

static void ask_cancel(HxKeysState want) {
    assert(hex_mac_linux_cancel_key(2) == 1);
    for (int i = 0; i < 400 && (hex_mac_linux_cancel_state() & 0xF) == HX_KEYS_ASKING; i++) mock_sleep_ms(5);
    assert((hex_mac_linux_cancel_state() & 0xF) == (uint64_t)want);
}

// The key that cancels: asked for once, then taken for each dictation and given back after it.
static void test_cancel_key(MockKeysPortal *mp, KeysSeen *seen) {
    char keys[HX_KEY_TRIGGER_CAP];
    // Never without the user's yes, and never in the place of the other shortcuts.
    hx_cancel_hold(true);
    ask_cancel(HX_KEYS_NO_ENTRY);
    atomic_store(&mp->knows_cancel, true);
    assert(atomic_load(&mp->cancel_binds) == 0);
    atomic_store(&mp->cancel_answer, 1);
    ask_cancel(HX_KEYS_REFUSED);
    hx_cancel_hold(false);
    hx_cancel_hold(true);
    mock_sleep_ms(30);
    assert(atomic_load(&mp->cancel_binds) == 1);
    hx_cancel_hold(false);
    atomic_store(&mp->cancel_answer, 0);
    mp->cancel_keys = "";
    ask_cancel(HX_KEYS_NO_KEYS);
    mp->cancel_keys = "Press Escape";
    ask_cancel(HX_KEYS_BOUND);
    assert(strcmp(mp->cancel_wanted, "Escape") == 0 && atomic_load(&mp->cancel_binds) == 3);
    assert(hex_mac_linux_shortcuts_keys(HX_KEY_CANCEL, (uint8_t *)keys, sizeof(keys)) == strlen("Press Escape"));

    // Between dictations every other app has the key.
    int closes = 1 + atomic_load(&mp->cancel_closes);
    for (int i = 0; i < 400 && atomic_load(&mp->cancel_closes) < closes; i++) mock_sleep_ms(5);
    closes = atomic_load(&mp->cancel_closes);
    for (int i = 1; i <= 2; i++) {
        hx_cancel_hold(true);
        wait_for_count(&mp->cancel_binds, 3 + i);
        mock_sleep_ms(20);
        atomic_store(&mp->press_cancel, true);
        wait_for_count(&seen->cancels, i);
        hx_cancel_hold(false);
        wait_for_count(&mp->cancel_closes, closes + i);
    }
    assert(atomic_load(&seen->downs) == 0 && hex_mac_linux_shortcuts_state() == HX_KEYS_BOUND);

    // Switched off, it's left alone.
    assert(hex_mac_linux_cancel_key(0) == 1);
    hx_cancel_hold(true);
    mock_sleep_ms(30);
    assert(atomic_load(&mp->cancel_binds) == 5);
    hx_cancel_hold(false);
}

static void test_shortcuts_mock_live_dbus(void) {
    MockKeysPortal mp = { .knows_app = true, .cancel_keys = "Press Escape" };
    KeysSeen seen = { 0 };
    pthread_t portal, listener;
    char keys[HX_KEY_TRIGGER_CAP];
    assert(setenv("WAYLAND_DISPLAY", "wayland-mock-0", 1) == 0 && setenv("XDG_SESSION_TYPE", "wayland", 1) == 0);
    assert(pipe(seen.stop_pipe) == 0);
    assert(pthread_create(&portal, NULL, mock_keys_thread, &mp) == 0);
    for (int i = 0; i < 200 && !atomic_load(&mp.ready); i++) mock_sleep_ms(5);
    hx_keys_test_reset();

    // Nothing happens until Orphic asks, so no dialog ever comes up by itself.
    keys_listener_thread(&seen);
    assert(atomic_load(&mp.binds) == 0 && hex_mac_linux_shortcuts_state() == HX_KEYS_OFF);

    // An app the desktop has no entry for, and a user who says no: said once, never asked again.
    const uint8_t want[] = "LOGO+x";
    atomic_store(&mp.knows_app, false);
    assert(hex_mac_linux_shortcuts_ask(want, sizeof(want) - 1u, NULL, 0) == 1);
    keys_listener_thread(&seen);
    assert(hex_mac_linux_shortcuts_state() == HX_KEYS_NO_ENTRY);
    atomic_store(&mp.knows_app, true);
    atomic_store(&mp.answer, 1);
    assert(hex_mac_linux_shortcuts_ask(want, sizeof(want) - 1u, NULL, 0) == 1);
    keys_listener_thread(&seen);
    assert(hex_mac_linux_shortcuts_state() == HX_KEYS_REFUSED && atomic_load(&mp.binds) == 1);
    keys_listener_thread(&seen);
    assert(atomic_load(&mp.binds) == 1 && atomic_load(&seen.readies) == 0);

    // A yes: Orphic hears its own presses only, and knows the keys, also after the user changes them.
    atomic_store(&mp.answer, 0);
    assert(hex_mac_linux_shortcuts_ask(want, sizeof(want) - 1u, NULL, 0) == 1);
    assert(pthread_create(&listener, NULL, keys_listener_thread, &seen) == 0);
    wait_for_state(HX_KEYS_BOUND);
    assert(strcmp(mp.wanted, "LOGO+x") == 0 && atomic_load(&seen.readies) == 1);
    assert(hex_mac_linux_shortcuts_keys(HX_KEY_DICTATE, (uint8_t *)keys, sizeof(keys)) == strlen("Super+X"));
    assert(memcmp(keys, "Super+X", strlen("Super+X")) == 0);
    uint64_t changes = hex_mac_linux_shortcuts_changes();
    test_cancel_key(&mp, &seen);
    assert(hex_mac_linux_shortcuts_changes() == changes);
    atomic_store(&mp.press, true);
    for (int i = 0; i < 400 && hex_mac_linux_shortcuts_changes() == changes; i++) mock_sleep_ms(5);
    assert(atomic_load(&seen.downs) == 1 && atomic_load(&seen.ups) == 1);
    assert(atomic_load(&seen.stamps) == 7000000040ull);
    assert(hex_mac_linux_shortcuts_keys(HX_KEY_DICTATE, (uint8_t *)keys, sizeof(keys)) == strlen("Super+C"));
    assert(memcmp(keys, "Super+C", strlen("Super+C")) == 0);

    // Here the bus answers that there's no GNOME Shell. One question, one answer.
    for (int n = 1; n <= 2; n++) {
        assert(hex_mac_linux_shortcuts_ping() == 1);
        for (int i = 0; i < 400 && atomic_load(&seen.awakes) < n; i++) mock_sleep_ms(5);
        assert(atomic_load(&seen.awakes) == n);
    }

    atomic_store(&seen.stop, true);
    assert(write(seen.stop_pipe[1], "x", 1) == 1);
    assert(pthread_join(listener, NULL) == 0 && hex_mac_linux_shortcuts_state() == HX_KEYS_OFF);
    atomic_store(&mp.stop, true);
    assert(pthread_join(portal, NULL) == 0);

    // At login Orphic can be there before the portal is. It waits, and the shortcuts work once it's up.
    char x;
    assert(read(seen.stop_pipe[0], &x, 1) == 1);
    atomic_store(&seen.stop, false);
    assert(pthread_create(&listener, NULL, keys_listener_thread, &seen) == 0);
    mock_sleep_ms(100);
    assert(hex_mac_linux_shortcuts_state() == HX_KEYS_ASKING && atomic_load(&seen.readies) == 1);
    atomic_store(&mp.stop, false);
    assert(pthread_create(&portal, NULL, mock_keys_thread, &mp) == 0);
    wait_for_state(HX_KEYS_BOUND);
    assert(atomic_load(&seen.readies) == 2);
    atomic_store(&seen.stop, true);
    assert(write(seen.stop_pipe[1], "x", 1) == 1);
    assert(pthread_join(listener, NULL) == 0);
    atomic_store(&mp.stop, true);
    assert(pthread_join(portal, NULL) == 0);
    close(seen.stop_pipe[0]);
    close(seen.stop_pipe[1]);
    hx_keys_test_reset();
    printf("ok: live dbus-daemon mock GlobalShortcuts suite passed\n");
}

#endif
