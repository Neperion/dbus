# Security

dbus reads what other programs send, some of them of other users or with
more rights, so a security problem is usually one of these:

- a message that crashes the program that gets it, or makes it read or write
  outside of the message;
- one that takes far more memory than it has bytes;
- a signal that gets through `listen(.{ .from = name })` although another
  program than the name's owner sent it.

Please report those privately through GitHub's
[private vulnerability reporting](https://github.com/Neperion/dbus/security/advisories/new)
rather than in a public issue. You'll get an answer within a week.

A program that offers objects decides itself who may call them: every
program on the bus can, unless the bus's own rules say otherwise. `sender`
of a message is given by the bus and can't be faked.
