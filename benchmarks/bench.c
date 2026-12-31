// The same as bench.nox with sd-bus (systemd's) and libdbus:
//
//   cc -O2 benchmarks/bench.c -o /tmp/bench $(pkg-config --cflags --libs dbus-1 libsystemd)
//   dbus-run-session -- /tmp/bench
#include <dbus/dbus.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <systemd/sd-bus.h>
#include <time.h>

enum { ROUNDS = 20000, MESSAGES = 50000 };
static uint64_t sum;

static int64_t now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void sd_calls(sd_bus *bus) {
    for (int i = 0; i < ROUNDS; i++) {
        sd_bus_message *answer = NULL;
        if (sd_bus_call_method(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "GetId", NULL, &answer, "") < 0) return;
        sd_bus_message_unref(answer);
    }
}

static int sd_read(sd_bus_message *m, void *data, sd_bus_error *error) {
    const char *text, *key, *inner;
    char type;
    (void)error;
    sd_bus_message_read(m, "s", &text);
    sd_bus_message_enter_container(m, 'a', "{sv}");
    while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
        sd_bus_message_read(m, "s", &key);
        sd_bus_message_peek_type(m, &type, &inner);
        sd_bus_message_enter_container(m, 'v', inner);
        if (inner[0] == 'u') { uint32_t v; sd_bus_message_read(m, "u", &v); sum += v; }
        if (inner[0] == 's') { const char *v; sd_bus_message_read(m, "s", &v); sum += strlen(v); }
        if (inner[0] == 'd') { double v; sd_bus_message_read(m, "d", &v); sum += (uint64_t)v; }
        if (inner[0] == 'b') { int v; sd_bus_message_read(m, "b", &v); sum += v; }
        sd_bus_message_exit_container(m);
        sd_bus_message_exit_container(m);
    }
    sd_bus_message_exit_container(m);
    ++*(int *)data;
    return 0;
}

static int sd_got;
static void sd_signals(sd_bus *bus) {
    for (int k = 0; k < MESSAGES / 100; k++) {
        for (uint32_t i = 0; i < 100; i++)
            sd_bus_emit_signal(bus, "/org/example/Player", "org.example.Player", "Changed", "sa{sv}", "song", 5, "title", "s", "A song's title", "artist", "s", "Somebody", "length", "u", i, "volume", "d", 0.5, "playing", "b", 1);
        for (sd_got = 0; sd_got < 100;)
            if (sd_bus_process(bus, NULL) == 0) sd_bus_wait(bus, UINT64_MAX);
    }
}

static void lib_calls(DBusConnection *bus) {
    for (int i = 0; i < ROUNDS; i++) {
        DBusMessage *m = dbus_message_new_method_call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "GetId");
        DBusMessage *answer = dbus_connection_send_with_reply_and_block(bus, m, 25000, NULL);
        dbus_message_unref(m);
        if (answer) dbus_message_unref(answer);
    }
}

static void add(DBusMessageIter *dict, const char *key, const char *type, const void *value) {
    DBusMessageIter entry, variant;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, type, &variant);
    dbus_message_iter_append_basic(&variant, type[0], value);
    dbus_message_iter_close_container(&entry, &variant);
    dbus_message_iter_close_container(dict, &entry);
}

static int lib_read(DBusMessage *m) {
    DBusMessageIter args, dict, entry, variant;
    if (!dbus_message_is_signal(m, "org.example.Player", "Changed")) return 0;
    dbus_message_iter_init(m, &args);
    dbus_message_iter_next(&args);
    dbus_message_iter_recurse(&args, &dict);
    while (dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_DICT_ENTRY) {
        const char *key;
        dbus_message_iter_recurse(&dict, &entry);
        dbus_message_iter_get_basic(&entry, &key);
        dbus_message_iter_next(&entry);
        dbus_message_iter_recurse(&entry, &variant);
        switch (dbus_message_iter_get_arg_type(&variant)) {
        case 'u': { uint32_t v; dbus_message_iter_get_basic(&variant, &v); sum += v; break; }
        case 's': { const char *v; dbus_message_iter_get_basic(&variant, &v); sum += strlen(v); break; }
        case 'd': { double v; dbus_message_iter_get_basic(&variant, &v); sum += (uint64_t)v; break; }
        case 'b': { dbus_bool_t v; dbus_message_iter_get_basic(&variant, &v); sum += v; break; }
        }
        dbus_message_iter_next(&dict);
    }
    return 1;
}

static void lib_signals(DBusConnection *bus) {
    for (int k = 0; k < MESSAGES / 100; k++) {
        for (uint32_t i = 0; i < 100; i++) {
            DBusMessage *m = dbus_message_new_signal("/org/example/Player", "org.example.Player", "Changed");
            DBusMessageIter args, dict;
            const char *song = "song", *title = "A song's title", *artist = "Somebody";
            double volume = 0.5;
            dbus_bool_t playing = 1;
            dbus_message_iter_init_append(m, &args);
            dbus_message_iter_append_basic(&args, 's', &song);
            dbus_message_iter_open_container(&args, 'a', "{sv}", &dict);
            add(&dict, "title", "s", &title);
            add(&dict, "artist", "s", &artist);
            add(&dict, "length", "u", &i);
            add(&dict, "volume", "d", &volume);
            add(&dict, "playing", "b", &playing);
            dbus_message_iter_close_container(&args, &dict);
            dbus_connection_send(bus, m, NULL);
            dbus_message_unref(m);
        }
        for (int got = 0; got < 100;) {
            DBusMessage *m;
            dbus_connection_read_write(bus, -1);
            while ((m = dbus_connection_pop_message(bus))) {
                got += lib_read(m);
                dbus_message_unref(m);
            }
        }
    }
}

#define TIME(name, what, n)                                                    \
    do {                                                                       \
        int64_t best = INT64_MAX;                                              \
        for (int r = 0; r < 5; r++) {                                          \
            int64_t from = now();                                              \
            what;                                                              \
            if (now() - from < best) best = now() - from;                      \
        }                                                                      \
        printf("%s: %lld ns\n", name, (long long)(best / (n)));                \
    } while (0)

int main(void) {
    sd_bus *sd = NULL;
    int64_t from = now();
    for (int i = 0; i < 200; i++) {
        const char *name;
        sd_bus_open_user(&sd);
        sd_bus_get_unique_name(sd, &name);
        sd = sd_bus_flush_close_unref(sd);
    }
    printf("sd-bus, a connection: %lld ns\n", (long long)((now() - from) / 200));
    sd_bus_open_user(&sd);
    TIME("sd-bus, a call and its answer", sd_calls(sd), ROUNDS);
    sd_bus_match_signal(sd, NULL, NULL, NULL, "org.example.Player", NULL, sd_read, &sd_got);
    TIME("sd-bus, a signal sent and read", sd_signals(sd), MESSAGES);
    from = now();
    for (int i = 0; i < 200; i++) {
        DBusConnection *c = dbus_bus_get_private(DBUS_BUS_SESSION, NULL);
        dbus_connection_close(c);
        dbus_connection_unref(c);
    }
    printf("libdbus, a connection: %lld ns\n", (long long)((now() - from) / 200));
    DBusConnection *lib = dbus_bus_get_private(DBUS_BUS_SESSION, NULL);
    TIME("libdbus, a call and its answer", lib_calls(lib), ROUNDS);
    dbus_bus_add_match(lib, "type='signal',interface='org.example.Player'", NULL);
    TIME("libdbus, a signal sent and read", lib_signals(lib), MESSAGES);
    return sum == 0;
}
