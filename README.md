# OSC 508 for C

[OSC 508](https://osc508.github.io) is a draft escape sequence protocol that
lets a terminal program describe its interface using semantics similar to ARIA
alongside each frame it draws. OSC 508 support gives assistive technology such
as screen readers access to a semantic tree representation of the UI instead of
a grid of characters.

This library adds OSC 508 support to terminal programs written in C. After each
frame, give it an accessibility tree that describes what's on screen. It sends
the terminal only what changed, sends the whole tree again when the terminal
asks, and passes user actions, such as clicks, back to the program. It follows
[draft 0.3.26 of the spec](https://osc508.github.io/specification/0.3.26/).

There's nothing to install. Copy `osc508.h` and `osc508.c` into your program and
compile them with it. They need C99, POSIX and the maths library (`-lm`), and
work with ncurses or without it. `osc508.h` explains every type and function.

The protocol is a draft, so expect breaking changes in 0.x releases.

The [API documentation](https://osc508.github.io/libraries/c/latest/) covers every type.

```c
#include "osc508.h"
```

```c
struct osc508_options options = { 0 };
options.name = "myapp";
options.on_demand = on_demand; /* publish the tree of what's on screen */
options.on_action = on_action; /* the user clicked something */

struct osc508_client *client = osc508_new(STDIN_FILENO, STDOUT_FILENO, &options);
osc508_start(client);

/* For everything the program reads from the terminal: */
osc508_feed(client, input, length);

/* After each frame: */
if (osc508_wanted(client)) {
	struct osc508_tree *tree = osc508_tree_new();
	struct osc508_element *list, *item;

	list = osc508_add(tree, NULL, OSC508_ROLE_LISTBOX, "files");
	list->label = "Files";

	item = osc508_add(tree, list, OSC508_ROLE_OPTION, "file:main.c");
	item->label = "main.c, modified";
	item->selected = OSC508_TRUE;
	item->pos = 1;
	item->size = 1;
	item->actions = OSC508_ACTION_CLICK;

	tree->focus = "file:main.c";
	osc508_publish(client, tree);
	osc508_tree_free(tree);
}

/* Before the program exits: */
osc508_close(client);
```

## Handling input

Pass everything your program reads from the terminal through `osc508_feed`
before you handle it yourself.

OSC 508 is two-way, so the terminal sends messages back to your program. They
arrive mixed in with key presses. The client needs to see them to know when to
send the accessibility tree, and when the user has clicked something.

`osc508_feed` returns `OSC508_INPUT_MESSAGE` when the input was only for the
client, so your own input handling can skip it:

```c
if (osc508_feed(client, input, length) != OSC508_INPUT_MESSAGE) {
	/* Not just OSC 508 messages, so handle it as usual. */
	handle_keys(input, length);
}
```

### With ncurses

ncurses reads the keyboard for you, so your program never sees the terminal's
messages as they arrive. Copy `osc508_curses.h` into your program too. It has
ncurses return each message as a key of its own, and reads the rest of the
message when that key comes:

```c
#include "osc508_curses.h"

keypad(stdscr, TRUE);
osc508_curses_start(); /* before osc508_start */

int key = getch();
if (osc508_curses_key(client, stdscr, key))
	key = ERR; /* it was a message, so there's no key to handle */
```

[`examples/menu.c`](examples/menu.c) is a whole program that does this.

Labels and other text have to be UTF-8. If the text you draw is in the encoding
of the user's locale, `osc508_utf8` makes a copy in UTF-8.

Publish after `refresh`, so that the frame reaches the terminal before the tree
that describes it.

## Opening other programs and exiting

Some programs hand the terminal over to another one for a while, such as when a
mail program opens your editor to write a message. Tell the client before you
do that, and again when you're back:

```c
osc508_suspend(client);
open_editor();
osc508_resume(client);
```

While the client is suspended, the terminal stops showing your program's
accessibility tree and stops sending it messages. Without this, a screen reader
could keep describing your program while the editor is open, and leftover OSC
508 messages could end up in the editor as if the user had typed them.

Before your program exits, call `osc508_close`, which does the same cleanup.

`osc508_suspend` and `osc508_close` wait for the terminal's last messages.
That's usually instant, but can take up to a second. Call them while the
terminal is still in raw mode, which means before `endwin` in an ncurses program.
