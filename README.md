# hak-chat

An instant chatting system for multi user POSIX environments
(only for the coolest of coders XD).

---

## Installation

All you have to do to install hak-chat to your system is run `make all`.
Note that hak-chat only works on POSIX systems.

```bash
make all
```

## Try the room

Build with `make all`. Run `./build/hakd` in one terminal, then run
`./build/hak-chat` in another. The draft wraps as you type. ctrl-e does newline stuff,
Enter sends, and Ctrl-Q quits. `/42` sends the answer to the room.

Read the room log or send a line without opening the editor:

```sh
./build/hak-chat-cli --history
./build/hak-chat-cli --send "hello"
```

The default room is private to your account. Use `HAK_CHAT_ROOM` to point
the daemon and clients at the same room directory. For a shared room, the
daemon's account should own the directory. Set the directory group to the
chat users' group and its permissions to `2750`, then start
`./build/hakd --shared` with `HAK_CHAT_ROOM` set to that directory.
