# Why dbus is the way it is

What was chosen, which mistakes of other libraries it avoids, and the test
that shows it. A change to one of these belongs in this page too.

The libraries it learned from: libdbus (the reference one, whose own page
says that who uses it directly is "signing up for some pain"), GDBus (GNOME's), sd-bus (systemd's),
QtDBus, zbus (Rust's), and the reader and writer that media had before.

## Nox's types are D-Bus's types

`bus.call(object, "Notify"&, (name, 0, icon), .{ })`, and
`answer.read((u32,))`.

- **The mistakes elsewhere**: libdbus appends and reads one value at a
  time through nested iterators, two dozen lines for a dictionary of five
  (`benchmarks/bench.c` has them).
  sd-bus and GDBus have format strings (`"sa{sv}"`) next to C's `...`: one
  letter wrong, and the program reads a pointer where there is a number,
  without a word from the compiler.
- **Here**: the signature is worked out from the type when the program is
  built, so it can't disagree with the values. A type that D-Bus has nothing
  for doesn't compile, and the error names it. A message that holds something
  else than was asked for gives `.wrong_type`, once, for all of its values,
  before any is read.
- **Shown by**: `test_signatures`, `test_specification` (the bytes of the
  specification's own examples) and the reader's half of `test_calls`.

## Options are a struct

Most methods of a desktop take and give an `a{sv}`, a dictionary of names
and values of any type. `dbus.fields(.{ .title = title })` writes a struct
as one and `dbus.Fields(Options)` reads one.

- **The mistake elsewhere**: a loop over the entries with a comparison for
  each name and a switch over each type, written again in every program.
- **Here**: a field that didn't come keeps its default, and so does one that
  came with a type the standard doesn't give it. One wrong field
  doesn't cost the program the others. Whole numbers may come as another
  type when they fit: the length of a song is an `x` in the standard, and a
  `t` from some players.
- **Shown by**: `test_fields`, and `examples/playing.nox` against a player
  that sends a wrong album.

## Types cost a program little

- **The mistake elsewhere**: a library made of generic code is in the program
  once for each type it is used with. This one was too, at first: sending took
  4 KB for every kind of call, and media's programs grew by 68 KB.
- **Here**: how a call's values are written is the only part made for their
  type; checking the names, the header and sending are there once
  (`encode.Values`). What an object says of itself when others ask, the
  introspection data, is a text made while the program is built. media's
  programs grew by 38 KB, for a whole library in place of what media needed.
- **Shown by**: `ls -l` of `nox build -O small examples/notify.nox`: 58 KB.

## A message is checked once, then read where it lies

One pass goes over all of a message (lengths, texts, signatures, how deep
it nests) and turns the numbers of the other byte order around in place.
After it, reading is a walk without any check that could fail, and texts,
arrays and numbers point into the message.

- **The mistakes elsewhere**: checks in between the reading are easily
  forgotten in one place (CVE-2022-42010, 42011 and 42012 in libdbus:
  brackets in a signature, the length of an array, the other byte order).
  media's old reader ended the connection when one message with the big end
  first came.
- **Here**: a message that is damaged is dropped, its caller told, and the
  connection goes on. Sizes are held against their limits before there is
  memory for them.
- **It costs** one allocation for each message, and 0.54 µs to check and
  read a signal with a dictionary of five.
- **Shown by**: `tests/wire_fuzz.nox`, which had 42 million damaged
  messages, values and addresses without a crash before the first release,
  and `test_damaged_messages`, `test_in_pieces`.

## A signal is from who it says

`listen(.{ .from = "org.freedesktop.login1"& })` gives only what the program
with that name sends.

- **The mistake elsewhere**: the bus checks the sender of what it passes to
  everybody, but any program can send a signal straight to another one, and
  that one gets it whatever it listens to. GDBus took such signals for the
  real ones until 2024 (CVE-2024-34397): another user of the computer could
  tell a program that the system's services had said something.
- **Here**: the library follows who has each name that is listened to, and
  holds every signal against the rules itself.
- **The second mistake**: GDBus's fix broke input methods at first, as
  IBus has a bus of its own, whose signals are signed with a full name and
  not a number. Such a sender counts as the name's owner here too.
- **Shown by**: `test_somebody_elses_name`: lies before the name has an
  owner, after it got one, after it went to another one, and to a program
  that listens only then. `test_rules` has the bus of an input method.

## Nothing is lost, and nothing waits for the program

- **The mistakes elsewhere**: zbus hands every message to every stream of
  the connection: one that isn't read fills up after 64, and then all of the
  connection stands still, calls included. media's old code kept sixteen
  signals during a call and threw the rest away.
- **Here**: what comes while a call waits is kept, all of it, and `next`
  gives it afterwards in the order it came. The price is memory when a
  program listens and never calls `next`, which the README says.
- An answer that comes after its call has given up is dropped, and never
  taken for another call's.
- **Shown by**: `test_signals` (a hundred during one call),
  `test_files_in_signals` (a hundred with a file each), `test_waiting`,
  `test_answers`.

## No threads, no main loop, no callbacks

A `Bus` is a value that one thread uses. `next` gives the next message.

- **The mistakes elsewhere**: GDBus starts a thread of its own and needs
  GLib's main loop; libdbus takes eight callbacks for watches, timeouts and
  waking up before it works with a program's loop; both call the program back
  at times it doesn't choose. With callbacks a reader can't see from the
  code what runs when.
- **Here**: waiting goes through the program's `std.Stream`, so the same
  code blocks a thread or only a fiber. A loop of another kind waits on
  `bus.handle()` and calls `next(0)`; `bus.ready()` says what a file handle
  can't: that messages have been read already. media's old code had no such
  thing: a message could lie in the buffer until the next one came.
- **Shown by**: `test_fibers`, `test_waiting`.

## An object is an answer, not something registered

An interface is a type made from the types of its calls, properties and
signals. For each call the program says which objects it has.

- **The mistakes elsewhere**: a table of functions, one of properties, one
  of user data, and an XML text that must agree with them (GDBus, libdbus).
  An object that is registered has to be taken back when its data goes; the
  forgotten one is called after that.
- **Here**: `asked.at(path, Counter, .{ .Count = count })` is asked anew
  each time, with the program's data as it is, so nothing can be stale. The
  call comes as one variant of a union, so the compiler says which one isn't
  handled. Introspection comes from the types.
- **The cost** is a comparison of paths for each object a program has.
  `asked.wants(path, Counter)` tells beforehand whether the call is for one,
  so that its properties are found out only then.
- **Shown by**: `test_objects`, `test_introspection`, and by hand with
  `busctl`, `gdbus` and `dbus-send`.

## Small things others trip over

- **In a container** a program can have another user number than outside,
  and the bus refuses the one it is told. Then the library asks again and
  leaves the bus to look for itself, as sd-bus does; the number is sent
  first because old servers of GDBus's take nothing else.
- **`NEGOTIATE_UNIX_FD` and `BEGIN` go out together**: a connection costs
  two round trips and not three.
- **Files that come with a message** belong to it and are closed with it,
  unless they are taken out. Forgotten ones can't fill the program's table.
- **The inbox grows** to the message that is coming, once, and shrinks
  again. media's moved all of it for each message.
- **A call is 25 seconds** by default, as everywhere; `null` waits for as
  long as it takes, for questions a person answers.
- **No C library**: the only C procedure is `geteuid` on a Mac.

## Not chosen

- **Code made from introspection XML** (`gdbus-codegen`, `zbus_xmlgen`): a
  type of a few lines says the same, only what the program needs, and can be
  read.
- **A proxy object that keeps all properties up to date** (GDBus's): it
  reads everything there is at the start, and then tells a value that may be
  old by the time it is used. `get` and `listen` are the two halves, each
  visible.
- **Talking to one program without a bus**: nothing on a desktop needs it.
