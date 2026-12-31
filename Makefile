# The library is only osc508.h and osc508.c, and osc508_curses.h for ncurses. This builds its tests and example.
CFLAGS ?= -g -O1
WARNINGS = -std=c99 -Wall -Wextra -Wpedantic -Wshadow -Wconversion
SANITIZE = -fsanitize=address,undefined -fno-sanitize-recover=all
CURSES ?= -lncurses

all: build/menu

build/osc508.o: osc508.c osc508.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(WARNINGS) -c osc508.c -o $@

build/menu: examples/menu.c osc508_curses.h build/osc508.o
	$(CC) $(CFLAGS) $(WARNINGS) -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE -I. examples/menu.c build/osc508.o -o $@ $(CURSES) -lm

build/test: tests/test.c osc508.c osc508.h
	@mkdir -p build
	$(CC) -g -std=c99 -Wall -Wextra $(SANITIZE) tests/test.c -o $@ -lm

build/replies: tests/replies.c osc508.c osc508.h
	@mkdir -p build
	$(CC) -g -std=c99 -Wall -Wextra $(SANITIZE) tests/replies.c -o $@ -lm

build/trees: tests/trees.c osc508.c osc508.h
	@mkdir -p build
	$(CC) -g -std=c99 -Wall -Wextra $(SANITIZE) tests/trees.c -o $@ -lm

test: build/osc508.o build/menu build/test build/replies build/trees
	build/test
	python3 tests/replies.py build/replies
	python3 tests/trees.py build/trees
	python3 tests/menu.py build/menu

clean:
	rm -rf build

.PHONY: all test clean
