CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2
CPPFLAGS += -D_XOPEN_SOURCE=700 -D_DARWIN_C_SOURCE -Isrc
ifeq ($(shell uname -s),Darwin)
  CURSES_LIBS ?= -lncurses
else
  CURSES_LIBS ?= -lncursesw
  CPPFLAGS += $(shell pkg-config --cflags-only-I ncursesw 2>/dev/null)
endif

.PHONY: all clean run
all: build/hak-chat

build/hak-chat: src/hak-chat.c src/wstring.c src/wstring.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) src/hak-chat.c src/wstring.c $(CURSES_LIBS) -o $@

build:
	mkdir -p $@

run: all
	./build/hak-chat

clean:
	rm -rf build
