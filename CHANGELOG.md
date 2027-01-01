# Changelog

The protocol is a draft, so expect breaking changes in 0.x releases.

## [0.5.1](https://github.com/osc508/c/releases/tag/v0.5.1) - 2027-01-01

- `orientation` on an element says that it runs another way than is usual for its role, such as `OSC508_ORIENTATION_VERTICAL` on a slider that goes up and down. It tells people which arrow keys to press. `osc508_format` writes it as `orientation=vertical`. It needs a terminal that follows draft 0.3.28, and others ignore it.
- Programs on Linux don't need `-lm` any more. Without it, linking could fail with "undefined reference to `floor`".

## [0.5.0](https://github.com/osc508/c/releases/tag/v0.5.0) - 2026-12-31

- **Breaking:** `hidden` on an element is gone, and the spec no longer has it. Leave the element out of the tree instead, which does the same and sends less.
- `osc508_connect_list` connects a text field to the list that it filters, and says where the focus belongs: on the field while the user types, and on an item once they've gone to it. Programs did this by hand before, and it's easy to get wrong.
- `has_popup` on an element says that it opens a menu, listbox, tree, grid or dialog, such as `OSC508_POPUP_MENU` on a button that opens a menu. Without it, screen readers don't say that there's a menu. `osc508_format` writes it as `has_popup=menu`. It needs a terminal that follows the next draft of the spec, and others ignore it.
- `osc508_one_line` makes text one line for a label: it takes out colors and other escape sequences, box drawing, spinners and the spaces that line things up. `osc508_next_part` splits text that's too long for one label or announcement, at line ends or spaces, where it would be cut off otherwise. Neither happens by itself, because indentation means something in code.
- `osc508_code_points` and `osc508_byte_index` convert between code points, which the protocol counts carets and selections in, and bytes.
- `osc508_curses.h` is a new, optional file for programs that read the keyboard with ncurses. `osc508_curses_start` has ncurses return the terminal's messages as keys of their own, and `osc508_curses_key` reads the rest of a message when one comes. Programs did this by hand before.
- `osc508_utf8` makes a copy of text in UTF-8, from the encoding of the user's locale.
- The documentation says which roles can be required and disabled, and that "mixed" is only for check boxes and menu items that work like them.

## [0.4.1](https://github.com/osc508/c/releases/tag/v0.4.1) - 2026-12-31

- `hidden` on an element keeps it, and everything inside it, from screen readers. Leaving the element out does the same and sends less, so use it only where that's hard.
- `osc508_clip_bounds` cuts an element's bounds to the screen or a window, and takes them away if nothing of them is left. `osc508_union_bounds` makes them the smallest rectangle around them and another. Programs did this by hand before.
- A status whose `value` is `""` now sends an empty value, as the other libraries do. One whose `value` is `NULL` still sends none. Tests that compare `osc508_format`'s output may need updating.

## [0.4.0](https://github.com/osc508/c/releases/tag/v0.4.0) - 2026-12-29

- **Update this together with your terminal.** The terminal now gives each session a key, and ignores sequences that don't repeat it. The library does that for you, and your code doesn't change. Programs built with earlier versions are read as plain text in terminals that follow this draft, and this version still works in terminals from before it.
- **Security:** Text printed in the terminal could give a screen reader a false description of the screen. It couldn't run commands. Update Ectoplasm, and update fzf, lazygit and OpenCode at the same time, or they'll be read as plain text.

It follows [draft 0.3.25 of the spec](https://osc508.github.io/specification/0.3.25/).

## [0.3.0](https://github.com/osc508/c/releases/tag/v0.3.0) - 2026-12-29

- **Breaking:** a secret element is sent with the field `secret` instead of `protected`, and the written-out tree says `secret` too. The name in C hasn't changed. A terminal that only knows `protected` presents the field as an ordinary one, but its value still isn't sent.
- **Breaking:** the active descendant is sent as `active_descendant` instead of `active`, and the selection as `selection` instead of `sel`. Your code doesn't change, but a terminal that only knows the old names ignores the new ones.
- `item->selected = (i == current)` said that the current item was *not* selected, because `OSC508_FALSE` was 1. `OSC508_TRUE` is 1 now. It's still best to write `OSC508_BOOL(i == current)`, which also says that the other items aren't selected. If your code uses the names, only compile it again.
- **Breaking:** an element's `num`, `min`, `max`, `step`, `row`, `col`, `anchor`, `caret`, `bounds` and `has` are private. Setting them did nothing, unless you also set `has`. Use `osc508_set_number`, `osc508_set_step`, `osc508_set_cell`, `osc508_set_selection` and `osc508_set_bounds`.

It follows [draft 0.3.22 of the spec](https://osc508.github.io/specification/0.3.22/).

## [0.2.0](https://github.com/osc508/c/releases/tag/v0.2.0) - 2026-12-26

- **Breaking:** roles start with `OSC508_ROLE_`, actions with `OSC508_ACTION_`, and what `osc508_feed` returns with `OSC508_INPUT_`. For example, `OSC508_BUTTON` is now `OSC508_ROLE_BUTTON`.
- **Breaking:** `struct osc508` is `struct osc508_client`.
- **Breaking:** set an inline program's region with `osc508_set_region(tree, rows, cursor)`, not the tree's fields. The cursor's row counts from 0 instead of 1, and -1 is the last one.
- **Breaking:** the tree's `supplement` is now `presentation`. Set it to `OSC508_PRESENTATION_SUPPLEMENT` instead of 1.
- **Breaking:** `osc508_announce` takes `OSC508_PRIORITY_POLITE` or `OSC508_PRIORITY_ASSERTIVE` instead of 0 or 1.
- A region of more than 65535 rows isn't sent, because terminals ignore it. It used to be sent as 65535 rows.
- `osc508_strerror` has the same wording as the other libraries.

It follows [draft 0.3.19 of the spec](https://osc508.github.io/specification/0.3.19/).

## [0.1.0](https://github.com/osc508/c/releases/tag/v0.1.0) - 2026-12-23

The first release of OSC 508 for C. There's nothing to install: copy `osc508.h` and `osc508.c` into your program. They need C99, POSIX and the maths library, and work with ncurses or without it.

It follows [draft 0.3.18 of the spec](https://osc508.github.io/specification/0.3.18/).
