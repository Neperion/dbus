# Contributing to dbus

Thanks for looking. dbus is one of the libraries of the
[Nox](https://github.com/Neperion/nox) project and follows the same rules:
[Nox's CONTRIBUTING.md](https://github.com/Neperion/nox/blob/main/CONTRIBUTING.md)
says how changes get in, and what we ask of those written with AI tools.
[What a Nox library promises](https://github.com/Neperion/nox/blob/main/docs/reference/libraries.md)
is the quality bar a change is held to.

## What helps most

1. **A program it can't talk to.** Say which one and its version, and send
   what `busctl monitor` (or `dbus-monitor`) shows of the call.
2. **Buses and systems nobody tried**: `dbus-broker`, BSDs, Macs with a
   service of their own.
3. **A call that is harder to write than with `busctl`.**

Before a large change, open an issue: [docs/design.md](docs/design.md) says
what was chosen and why.

## Testing

In dbus's folder, with `nox` on the `PATH` and `dbus-daemon` on the machine:

```sh
nox test tests/bus_test.nox            # and the others: the README's Tests lists them
nox run ../nox/tools/library.nox       # comments, format, warnings, files (a clone of Nox beside dbus)
```

A change to `bus/check.nox` or `bus/decode.nox` needs a longer run of the
fuzz test (`--fuzz=5m`). A fix needs a test that fails without it.

GitHub runs the tests on Linux (x86-64 and ARM) and macOS for each pull
request, and the fuzz test for longer each week.
