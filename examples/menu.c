/*
 * A menu drawn with ncurses that describes itself with OSC 508.
 * osc508_curses.h tells the terminal's messages from keys.
 */
#include <curses.h>
#include <string.h>

#include "osc508.h"
#include "osc508_curses.h"

static const char *const items[] = { "Apples", "Bananas", "Cherries", "Dates" };
enum { ITEMS = sizeof items / sizeof items[0] };

static struct osc508_client *client;
static int current;

static void draw(void)
{
	int i;
	erase();
	mvaddstr(0, 0, "Fruit");
	for (i = 0; i < ITEMS; i++) {
		if (i == current)
			attron(A_REVERSE);
		mvaddstr(i + 1, 2, items[i]);
		attroff(A_REVERSE);
	}
	move(current + 1, 2);
	refresh();
}

/* Describes what draw drew. */
static void publish(void)
{
	struct osc508_tree *tree;
	struct osc508_element *list;
	int i;
	if (!osc508_wanted(client) || !(tree = osc508_tree_new()))
		return;
	list = osc508_add(tree, NULL, OSC508_ROLE_LISTBOX, "fruit");
	list->label = "Fruit";
	for (i = 0; i < ITEMS; i++) {
		struct osc508_element *item = osc508_add(tree, list, OSC508_ROLE_OPTION, items[i]);
		item->label = items[i];
		item->selected = OSC508_BOOL(i == current);
		item->pos = i + 1;
		item->size = ITEMS;
		item->actions = OSC508_ACTION_CLICK;
		osc508_set_bounds(item, 2, i + 1, (int)strlen(items[i]), 1);
	}
	tree->focus = items[current];
	osc508_publish(client, tree);
	osc508_tree_free(tree);
}

static void on_demand(void *user)
{
	(void)user;
	publish();
}

static void on_action(void *user, const struct osc508_action *action)
{
	int i;
	(void)user;
	for (i = 0; i < ITEMS; i++)
		if (strcmp(items[i], action->key) == 0)
			current = i;
}

int main(void)
{
	struct osc508_options options = { 0 };
	int key = 0;
	options.name = "menu";
	options.on_demand = on_demand;
	options.on_action = on_action;
	options.text_actions = 1;

	initscr();
	cbreak();
	noecho();
	keypad(stdscr, TRUE);
	osc508_curses_start();

	client = osc508_new(0, 1, &options);
	if (!client) {
		endwin();
		return 1;
	}
	osc508_start(client);
	while (key != 'q' && key != '\n') {
		draw();
		publish();
		key = getch();
		if (osc508_curses_key(client, stdscr, key))
			key = ERR;
		if (key == KEY_DOWN && current < ITEMS - 1)
			current++;
		if (key == KEY_UP && current > 0)
			current--;
	}
	osc508_close(client); /* before endwin, while input is still raw */
	endwin();
	if (key == '\n')
		puts(items[current]);
	return 0;
}
