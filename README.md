# dbus

D-Bus for Nox programs: the way the programs of a Linux desktop, and the
services below it, call each other and tell what happened. Written in Nox
alone, without libdbus or any other C library.

| Where | State |
|---|---|
| Linux | works (tested on x86-64 and AArch64 with `dbus-daemon`, and held against `busctl`, `gdbus` and `dbus-send`) |
| macOS | works with a bus from Homebrew (`brew install dbus`; tested on Apple silicon) |
| Windows, web pages | builds; there is no bus, so connecting gives `.no_bus` |

## Getting started

You need [Nox](https://github.com/Neperion/nox) (its README says how to
install it or build it from source). In your program's folder:

```sh
nox fetch --save dbus https://github.com/Neperion/dbus/archive/COMMIT.tar.gz
```

COMMIT is the newest one of [dbus's page](https://github.com/Neperion/dbus/commits/main).
This downloads dbus and writes it into the program's `build.nox`. Then, in
`names.nox`:

```nox
std := import("std.nox");
using std.prelude;
dbus := import("dbus");

BUS := dbus.Object{ "org.freedesktop.DBus"&, "/org/freedesktop/DBus"&, "org.freedesktop.DBus"& };

// Prints the names of all programs on the user's bus.
main := proc() -> Result(dbus.Error) {
    bus := try dbus.Bus.session(std.heap.allocator, std.Stream.blocking());
    defer bus mut&.drop();

    answer := try bus mut&.call(BUS, "ListNames"&, (), .{ });
    defer answer mut&.drop();
    (names:,) = try answer&.read((dbus.Array(*str),));
    while names mut&.next()? => name: { println(f"{name}") }
    return .ok;
};
```

`nox run names.nox` prints them. `examples/` has a notification with a
button (`notify.nox`), what music is playing (`playing.nox`) and a program
others can call (`counter.nox`).

## Calling a method

```nox
LOGIN := dbus.Object{ "org.freedesktop.login1"&, "/org/freedesktop/login1"&, "org.freedesktop.login1.Manager"& };

answer := try bus mut&.call(LOGIN, "GetSession"&, ("2"&,), .{ });
defer answer mut&.drop();
(session:,) = try answer&.read((dbus.Path,));
```

An object is a program's name, a path in it and an interface. The values go
in as a tuple, or as a struct with a field for each, and their types are the
types D-Bus sends: nothing says `"s"`, `"a{sv}"` or `append_basic`.

What comes out is read as the type you ask for, all at once. `read` gives
the error `.wrong_type` when the message holds something else, and takes no
memory: texts, arrays and numbers point into the message, until its `drop`.

`call` waits for the answer (25 seconds unless `.ns` says otherwise).
`ask` doesn't: it gives a number, and the answer comes with `next` or from
`answer(number, ns)`. Several calls at once take as long as the slowest.
`tell` is for a call whose answer nobody needs.

### When it is refused

The error is `.refused`, with the usual reasons as names (`.nobody` has the
name, `.unknown` method, `.denied`, `.bad_arguments`, `.timed_out`,
`.other`), and `bus&.refusal()` has the error's own name and its text:

```nox
r := bus mut&.call(LOGIN, "PowerOff"&, (false,), .{ });
if r.err => e: { println(f"{e.describe()}: {bus&.refusal().text}") }
```

### Types

| D-Bus | sent from | read as |
|---|---|---|
| `y` `n` `q` `i` `u` `x` `t` `d` `b` | `u8` `i16` `u16` `i32` `u32` `i64` `u64` `f64` `bool` | the same |
| `s` | `*str` | `*str` |
| `o`, `g`, `h` | `dbus.Path`, `dbus.Signature`, `dbus.Fd` | the same |
| `a…` | a slice, an array, `dbus.each(T, iterator)` | `dbus.Array(T)`, a slice of numbers |
| `a{…}` | `*[]dbus.Entry(K, V)` | `dbus.Dict(K, V)` |
| `a{sv}` | `dbus.fields(.{ .title = title })` | `dbus.Fields(Options)`, `dbus.Dict(*str, dbus.Any)` |
| `v` | `dbus.variant(x)`, a union | `dbus.Any`, a union |
| `(…)` | a struct, a tuple | the same |

`dbus.Fields(Options)` is a struct as a dictionary of options, which is what
most methods of a desktop take and give. Fields that are null aren't sent;
on the way in, what didn't come keeps its default. So does what came
with another type, except whole numbers that fit.

## Following what happens

```nox
_ = try bus mut&.listen(.{ .from = LOGIN.name, .member = "PrepareForSleep"& });
while (try bus mut&.next(null))? => m: {
    defer m mut&.drop();
    if m&.is_signal(LOGIN.interface, "PrepareForSleep"&) {
        (soon:,) = try m&.read((bool,));
        println("going to sleep"& if soon else "awake again"&);
    }
}
```

With `.from`, only signals of the program that has that name get through.
Any other program can send one that looks the same; it is dropped, and so is
what the program before it sends when the name goes to a new one.

Signals that come while a `call` waits are kept for `next`, as many as there
are. So a program that listens must also call `next`.

To follow a property, listen for `PropertiesChanged` of
`org.freedesktop.DBus.Properties` first and then read it with
`bus mut&.get(object, "Name"&)`. `examples/playing.nox` does.

## Being called

An interface is a type: the calls it takes, its properties, its signals.

```nox
Counter := dbus.Interface("org.example.Counter",
    union {
        Add: dbus.Method(struct { times: u32 }, struct { total: u32 }),
        Step: dbus.Change(u32),             // others may set this property
    },
    struct { Count: u32, Step: u32 },
    union { Full: struct { total: u32 } });

if try bus mut&.own("org.example.Counter"&, .{ }) != .ours { return .ok }
while (try bus mut&.next(null))? => m: {
    defer m mut&.drop();
    asked := bus mut&.asked(m&);
    if (try asked mut&.at("/org/example/Counter"&, Counter, .{ .Count = count, .Step = step }))? => wish: {
        switch wish {
            .Add => add: do {
                count += add.args.times * step;
                try add.reply(.{ .total = count });
                try Counter.changed(bus mut&, "/org/example/Counter"&, .{ .Count = count });
            }
            .Step => new: do {
                step = new.value;
                try new.done();
            }
        }
    }
    try asked mut&.done();
}
```

There is nothing to register: for each call the program says which objects
it has right now, and their properties as they are. `at` answers questions
for properties, checks what a method is given and gives the call as a value;
`done` answers everything else, with an error that says what is missing, or
with the introspection data that `busctl introspect` and D-Spy show. When
its properties take long to find out, ask `asked mut&.wants(path, Counter)`
before.

An object's program can say `wish.refuse("org.example.Error.Full"&, "why"&)`
instead, or `wish.later()` for an answer that takes a while.

## Beside other things

A bus waits through a `std.Stream`, so with `std.stream.Evented` a call that
waits leaves the thread to the program's other work.

A program with a loop of its own (a window, a server) waits until
`bus&.handle()` can be read, along with whatever else it waits for, and then
takes what came:

```nox
while (try bus mut&.next(0))? => m: { ... }
```

Do that once before the first wait too, and after each `call`: messages can
have come along with its answer, and `bus&.ready()` says whether any have.

One thread at a time may use a `Bus`; another one opens its own.

## Tests

In dbus's folder, with `dbus-daemon` on the machine (each test starts its
own; the user's bus is left alone):

```sh
nox test tests/bus_test.nox                     # calls, signals, objects, over a real bus
nox test tests/wire_test.nox                    # values and messages, byte by byte
nox test tests/wire_fuzz.nox --fuzz=30s         # messages nobody should send
nox run tests/others.nox                        # called by busctl, gdbus and dbus-send
dbus-run-session -- nox run tests/readme.nox    # the program above
```

## Speed

On one core of a cloud machine (Xeon, 2.3 GHz) with `dbus-daemon`, `-O
fast`; `benchmarks/` has both programs. sd-bus is systemd's library, 255;
libdbus is the reference one, 1.14.

| | dbus | sd-bus | libdbus |
|---|---|---|---|
| A call and its answer | 44 µs | 45 µs | 51 µs |
| A signal with a dictionary of five, sent and read | 7.8 µs | 7.5 µs | 9.7 µs |
| A connection opened and closed | 163 µs | 142 µs | 170 µs |

Nearly all of that is the bus passing messages on: writing that signal takes
0.33 µs of it, checking and reading it 0.54 µs. A program that shows a
notification is 58 KB (`-O small`), needs no library beside it, not
even the C library, and takes one allocation for each message that comes.

## Limits

- Only sockets of this machine (`unix:path`, `abstract` and `runtime`): no
  `tcp:`, `launchd:` or `unixexec:` addresses. On a Mac, give the bus's
  address: `DBUS_SESSION_BUS_ADDRESS=unix:path=$(launchctl getenv DBUS_LAUNCHD_SESSION_BUS_SOCKET)`.
- It is a program on a bus, not the bus itself, and doesn't speak to another
  program without a bus in between.
- `org.freedesktop.DBus.ObjectManager` can be called like any interface, but
  isn't answered by itself.
- D-Bus sets the sizes: a message has at most 128 MiB (`bus.most` lowers
  that for messages that come), an array 64 MiB, a type 255 letters, arrays
  and structs 32 levels each. A message that breaks a rule is dropped, and
  the connection goes on.
- Signals and calls that nobody takes with `next` stay in memory.

## License

MIT (see [LICENSE](LICENSE)). [docs/design.md](docs/design.md) says what was
chosen and why, [CONTRIBUTING.md](CONTRIBUTING.md) how to help.
