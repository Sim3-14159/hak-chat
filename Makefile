CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2
# wide-char functions need the feature flags, and our headers live in two folders.
CPPFLAGS += -D_XOPEN_SOURCE=700 -D_DARWIN_C_SOURCE -Isrc -Iwriter
# macOS ships ncurses under a different library name from the wide build on Linux.
ifeq ($(shell uname -s),Darwin)
  CURSES_LIBS ?= -lncurses
else
  CURSES_LIBS ?= -lncursesw
  CPPFLAGS += $(shell pkg-config --cflags-only-I ncursesw 2>/dev/null)
endif

.PHONY: all clean run
# make all builds the editor, the daemon, and the little room CLI.
all: build/hak-chat build/hakd build/hak-chat-cli

# the editor and CLI share command parsing and room code. the editor also
# needs curses. hakd just needs the room code so it can save msgs.
EDITOR_SOURCES = src/hak-chat.c src/wstring.c src/mwstring.c src/render.c
WRITER_SOURCES = writer/hak_writer.c src/room.c
EDITOR_HEADERS = src/wstring.h src/mwstring.h src/render.h
WRITER_HEADERS = writer/hak_writer.h src/room.h

# headers are dependencies too. the pipe makes build/ exist first without
# making its timestamp trigger a recompile.
build/hak-chat: $(EDITOR_SOURCES) $(WRITER_SOURCES) $(EDITOR_HEADERS) $(WRITER_HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $(EDITOR_SOURCES) $(WRITER_SOURCES) $(CURSES_LIBS) -o $@

# linux hides struct ucred unless we ask for it before the headers.
build/hakd: src/hakd.c src/room.c src/room.h Makefile | build
	$(CC) $(CPPFLAGS) -D_GNU_SOURCE $(CFLAGS) $(LDFLAGS) src/hakd.c src/room.c -o $@

build/hak-chat-cli: src/hak-chat-cli.c $(WRITER_SOURCES) $(WRITER_HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) src/hak-chat-cli.c $(WRITER_SOURCES) -o $@

build:
	mkdir -p $@

run: all
	./build/hak-chat

clean:
	rm -rf build
