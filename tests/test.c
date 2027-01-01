/*
 * The library's tests. This includes the library, to look inside it. The
 * terminal is a pair of pipes.
 */
#include "../osc508.c"

#include <fcntl.h>
#include <time.h>

#define YES "\033[?2508;2$y\033[?62;c"
#define DEMAND "\033[?508;2y"
#define RESYNC "\033[?508;2;1y"
#define IDLE "\033[?508;3y"
#define FEED(s, text) osc508_feed(s, text, strlen(text))

static int failures, checks;

#define CHECK(condition) check((condition) != 0, #condition, __LINE__)
static void check(int ok, const char *what, int line)
{
	checks++;
	if (!ok) {
		failures++;
		printf("FAIL line %d: %s\n", line, what);
	}
}

static int from_program, to_terminal; /* the terminal's end of the output */
static int from_terminal, to_program; /* and of the input */
static char written[1 << 20], json[1 << 20];
static int messages, longest;
static int demands;
static struct osc508_action action;
static char action_key[64], action_value[64];
static int actions;

static void on_demand(void *user)
{
	(void)user;
	demands++;
}

static void on_action(void *user, const struct osc508_action *a)
{
	(void)user;
	action = *a;
	snprintf(action_key, sizeof action_key, "%s", a->key);
	snprintf(action_value, sizeof action_value, "%s", a->value ? a->value : "");
	actions++;
}

/* What the program wrote since the last call. */
static const char *take_written(void)
{
	ssize_t length, total = 0;
	while ((length = read(from_program, written + total, sizeof written - 1 - (size_t)total)) > 0)
		total += length;
	written[total] = '\0';
	return written;
}

/*
 * The JSON of the messages since the last call, one to a line, with chunks put
 * together and checked.
 */
static const char *sent(void)
{
	char *at = (char *)(uintptr_t)take_written(), *end, *out = json;
	static char payload[1 << 20];
	size_t length = 0, decoded;
	unsigned long expected = 0;
	messages = 0;
	longest = 0;
	*out = '\0';
	while ((at = strstr(at, "\033]508;")) && (end = strstr(at, "\033\\"))) {
		char *params = at + 6, *data = strchr(params, ';'), *index;
		if ((int)(end + 2 - at) > longest)
			longest = (int)(end + 2 - at);
		*end = '\0';
		*data++ = '\0';
		index = strstr(params, ":n=");
		if (index)
			CHECK(strtoul(index + 3, NULL, 10) == expected++);
		strcpy(payload + length, data);
		length += strlen(data);
		if (!strstr(params, ":m=1")) {
			CHECK(decode_base64(payload, &decoded));
			CHECK((strstr(params, ":f=1") != NULL) == (strstr(payload, "\"full\":true") != NULL));
			memcpy(out, payload, decoded);
			out += decoded;
			*out++ = '\n';
			*out = '\0';
			messages++;
			length = 0;
			expected = 0;
		}
		at = end + 2;
	}
	return json;
}

static struct osc508_client *new_client(int text_actions)
{
	struct osc508_options options = { 0 };
	options.name = "x";
	options.on_demand = on_demand;
	options.on_action = on_action;
	options.text_actions = text_actions;
	demands = actions = 0;
	return osc508_new(from_terminal, to_terminal, &options);
}

/* A client that the terminal wants trees from. */
static struct osc508_client *connected(void)
{
	struct osc508_client *s = new_client(1);
	osc508_start(s);
	FEED(s, YES "\033[?508;1;1;1024;256;2000;0y" DEMAND);
	return s;
}

static void finish(struct osc508_client *s)
{
	s->in = -1; /* no draining */
	osc508_close(s);
	take_written();
}

static struct osc508_tree *list(const char *focus, const char *items)
{
	struct osc508_tree *tree = osc508_tree_new();
	struct osc508_element *app = osc508_add(tree, NULL, OSC508_ROLE_GROUP, "app");
	struct osc508_element *box = osc508_add(tree, app, OSC508_ROLE_LISTBOX, "list");
	box->label = "Files";
	for (; *items; items++) {
		const char *item = osc508_text(tree, "%c", *items);
		struct osc508_element *e = osc508_add(tree, box, OSC508_ROLE_OPTION, item);
		e->label = item;
		e->selected = OSC508_BOOL(strcmp(item, focus) == 0);
		e->actions = OSC508_ACTION_CLICK;
	}
	tree->focus = osc508_text(tree, "%s", focus);
	return tree;
}

static enum osc508_error publish(struct osc508_client *s, struct osc508_tree *tree)
{
	enum osc508_error error = osc508_publish(s, tree);
	osc508_tree_free(tree);
	return error;
}

static int count(const char *text, const char *what)
{
	int n = 0;
	while ((text = strstr(text, what))) {
		n++;
		text++;
	}
	return n;
}

static void test_updates(void)
{
	struct osc508_client *s = connected();
	CHECK(strcmp(take_written(), QUERY FENCE ENABLE ENABLE_ACTIONS ENABLE_TEXT_ACTIONS) == 0);
	CHECK(demands == 1 && osc508_wanted(s) && osc508_supported(s) == 1);

	CHECK(!publish(s, list("a", "abc")));
	sent();
	CHECK(messages == 1 && count(json, "\"role\"") == 5 && strstr(json, "{\"seq\":1,\"full\":true,\"name\":\"x\",\"root\":1,\"focus\":3,"));
	CHECK(!publish(s, list("a", "abc")));
	sent();
	CHECK(messages == 0);

	/* Only the two options whose selection changed. */
	CHECK(!publish(s, list("b", "abc")));
	sent();
	CHECK(messages == 1 && !strstr(json, "full") && strstr(json, "\"seq\":2") && count(json, "\"role\"") == 2 && strstr(json, "\"focus\":4"));

	/* Removing one changes only its parent, and the others keep their ids. */
	CHECK(!publish(s, list("b", "bc")));
	sent();
	CHECK(messages == 1 && count(json, "\"role\"") == 1 && strstr(json, "\"children\":[4,5]"));

	/* One that comes back is sent again, with the same id. */
	CHECK(!publish(s, list("b", "abc")));
	sent();
	CHECK(count(json, "\"role\"") == 2 && strstr(json, "\"id\":3"));

	/* A demand gets a full tree even though nothing changed. */
	FEED(s, DEMAND);
	CHECK(!publish(s, list("b", "abc")));
	sent();
	CHECK(messages == 1 && strstr(json, "\"full\":true") && strstr(json, "\"seq\":5"));

	FEED(s, IDLE);
	CHECK(!publish(s, list("c", "bc")));
	sent();
	CHECK(messages == 0 && !osc508_wanted(s));
	finish(s);
}

static void test_resyncs(void)
{
	struct osc508_client *s = connected();
	int i;
	for (i = 0; i < RESYNCS_BEFORE_FULL; i++) {
		publish(s, list("a", "abc"));
		publish(s, list("b", "abc"));
		CHECK(count(sent(), "full") == 1);
		FEED(s, DEMAND); /* a consumer attaching doesn't count */
		publish(s, list("a", "abc"));
		publish(s, list("b", "abc"));
		CHECK(count(sent(), "full") == 1);
		FEED(s, RESYNC);
	}
	publish(s, list("a", "abc"));
	publish(s, list("b", "abc"));
	publish(s, list("b", "abc"));
	CHECK(count(sent(), "full") == 2 && messages == 2);
	finish(s);
}

static void test_repeated_demands(void)
{
	/* The terminal can ask again about one update, which counts once. */
	struct osc508_client *s = connected();
	int i;
	publish(s, list("a", "abc"));
	publish(s, list("b", "abc"));
	for (i = 0; i <= RESYNCS_BEFORE_FULL; i++)
		FEED(s, RESYNC);
	publish(s, list("a", "abc"));
	publish(s, list("b", "abc"));
	CHECK(count(sent(), "full") == 2 && messages == 4);
	finish(s);
}

static void test_actions(void)
{
	struct osc508_client *s = connected();
	static const struct osc508_custom_action custom[] = { { 0, "bad" }, { 300, "Stage" } };
	struct osc508_tree *tree = osc508_tree_new();
	struct osc508_element *root = osc508_add(tree, NULL, OSC508_ROLE_GROUP, "root"), *e;
	e = osc508_add(tree, root, OSC508_ROLE_BUTTON, "go");
	e->actions = OSC508_ACTION_CLICK;
	e->custom_actions = custom;
	e->custom_action_count = 2;
	e = osc508_add(tree, root, OSC508_ROLE_SEARCHBOX, "query");
	e->actions = OSC508_ACTION_SET_VALUE | OSC508_ACTION_SET_SELECTION;
	publish(s, tree);
	CHECK(strstr(sent(), "\"custom_actions\":[{\"id\":300,\"label\":\"Stage\"}],\"actions\":[\"click\"]"));
	FEED(s, "\033[?508;4;0;2;1y");
	CHECK(actions == 1 && action.name == OSC508_ACTION_CLICK && strcmp(action_key, "go") == 0);
	FEED(s, "\033[?508;4;0;2;12;300y");
	CHECK(actions == 2 && action.name == OSC508_ACTION_CUSTOM && action.custom_id == 300);
	/* None of these are offered. */
	FEED(s, "\033[?508;4;0;2;3y\033[?508;4;0;2;12;1y\033[?508;4;0;99;1y\033[?508;4;0;3;1y");
	CHECK(actions == 2);
	/* {"value":"h\u00e9\ud83d\ude00j\n"} */
	FEED(s, "\033]508;t=action:node=3:do=set_value;eyJ2YWx1ZSI6ImhcdTAwZTlcdWQ4M2RcdWRlMDBqXG4ifQ==\033\\");
	CHECK(actions == 3 && strcmp(action_value, "h\xc3\xa9\xf0\x9f\x98\x80j") == 0);
	/* {"x":[1,{"y":null}],"anchor":1,"focus":2.0} */
	FEED(s, "\033]508;t=action:node=3:do=set_selection;eyJ4IjpbMSx7InkiOm51bGx9XSwiYW5jaG9yIjoxLCJmb2N1cyI6Mi4wfQ\007");
	CHECK(actions == 4 && action.name == OSC508_ACTION_SET_SELECTION && action.anchor == 1 && action.caret == 2);
	/* {"value":"\ud83d"} */
	FEED(s, "\033]508;t=action:node=3:do=set_value;eyJ2YWx1ZSI6Ilx1ZDgzZCJ9\033\\");
	CHECK(actions == 4);
	finish(s);
}

static void test_suspend(void)
{
	struct osc508_client *s = connected();
	publish(s, list("a", "a"));
	take_written();
	s->in = -1;
	osc508_suspend(s);
	CHECK(strcmp(take_written(), DISABLE FENCE) == 0 && !osc508_wanted(s));
	FEED(s, DEMAND);
	publish(s, list("a", "a"));
	CHECK(!osc508_wanted(s) && *take_written() == '\0');
	osc508_resume(s);
	CHECK(strncmp(take_written(), ENABLE, strlen(ENABLE)) == 0);
	FEED(s, DEMAND);
	publish(s, list("a", "a"));
	CHECK(count(sent(), "full") == 1);
	finish(s);
}

static void test_clear(void)
{
	struct osc508_client *s = connected();
	take_written();
	CHECK(!osc508_clear(s) && *take_written() == '\0'); /* there's no tree yet */
	publish(s, list("a", "abc"));
	publish(s, list("b", "abc"));
	take_written();
	FEED(s, DEMAND); /* the terminal still has the old one */
	CHECK(!osc508_clear(s) && strcmp(take_written(), "\033]508;t=clear\033\\") == 0);
	CHECK(!osc508_clear(s) && *take_written() == '\0' && osc508_wanted(s));
	publish(s, list("b", "abc"));
	CHECK(count(sent(), "full") == 1 && messages == 1 && strstr(json, "\"seq\":3"));
	FEED(s, IDLE);
	CHECK(!osc508_clear(s) && *take_written() == '\0'); /* no one wants trees */
	s->in = -1;
	osc508_suspend(s);
	osc508_resume(s);
	FEED(s, DEMAND);
	take_written();
	CHECK(!osc508_clear(s) && *take_written() == '\0'); /* a new session has none */
	finish(s);
}

static void test_announce(void)
{
	struct osc508_client *s = connected();
	osc508_announce(s, "Copied\n2 files", OSC508_PRIORITY_POLITE);
	osc508_announce(s, "Disk full", OSC508_PRIORITY_ASSERTIVE);
	CHECK(strcmp(sent(), "{\"text\":\"Copied 2 files\",\"priority\":\"polite\"}\n"
			     "{\"text\":\"Disk full\",\"priority\":\"assertive\"}\n") == 0);
	FEED(s, IDLE);
	osc508_announce(s, "Copied", OSC508_PRIORITY_POLITE);
	CHECK(*take_written() == '\0');
	finish(s);
}

static void test_limits(void)
{
	struct osc508_client *s = connected();
	struct osc508_tree *tree;
	struct osc508_element *e;
	static char large[MAX_VALUE + 1];
	int i;
	take_written();
	CHECK(publish(s, osc508_tree_new()) == OSC508_ERR_NO_ROOT);
	tree = osc508_tree_new();
	for (e = NULL, i = 0; i <= MAX_DEPTH; i++)
		e = osc508_add(tree, e, OSC508_ROLE_GROUP, NULL);
	CHECK(publish(s, tree) == OSC508_ERR_TOO_DEEP);
	for (i = MAX_CHILDREN; i <= MAX_CHILDREN + 1; i++) {
		int j;
		tree = osc508_tree_new();
		e = osc508_add(tree, NULL, OSC508_ROLE_GROUP, NULL);
		for (j = 0; j < i; j++)
			osc508_add(tree, e, OSC508_ROLE_TEXT, NULL);
		CHECK(publish(s, tree) == (i == MAX_CHILDREN ? OSC508_ERR_TOO_MANY_NODES : OSC508_ERR_TOO_MANY_CHILDREN));
	}
	memset(large, 'x', MAX_VALUE);
	tree = osc508_tree_new();
	e = osc508_add(tree, NULL, OSC508_ROLE_GROUP, NULL);
	for (i = 0; i < 20; i++)
		osc508_add(tree, e, OSC508_ROLE_TEXTBOX, NULL)->value = large;
	CHECK(publish(s, tree) == OSC508_ERR_TOO_LARGE);
	CHECK(*take_written() == '\0');
	/* None of which used up a sequence number. */
	CHECK(publish(s, list("a", "a")) == OSC508_OK);
	CHECK(strstr(sent(), "\"seq\":1,"));
	finish(s);
}

/* The JSON of one element. */
static const char *sent_element(struct osc508_client *s, struct osc508_tree *tree)
{
	publish(s, tree);
	return sent();
}

static void test_text(void)
{
	struct osc508_client *s = connected();
	struct osc508_tree *tree = osc508_tree_new();
	struct osc508_element *e = osc508_add(tree, NULL, OSC508_ROLE_TEXTBOX, "e");
	static char large[2001];
	char *label, *text;
	int i;
	take_written();
	e->label = "a\033[31mb\nc\xc2\x9b" "d \"\\ \xff \xed\xa0\x80";
	e->value = "x\ny";
	osc508_set_selection(e, -1, 9);
	sent_element(s, tree);
	CHECK(strstr(json, "\"label\":\"a [31mb c d \\\"\\\\ \xef\xbf\xbd "));
	CHECK(strstr(json, "\"value\":\"x y\",\"selection\":{\"anchor\":0,\"focus\":3}"));

	tree = osc508_tree_new();
	e = osc508_add(tree, NULL, OSC508_ROLE_TEXTBOX, "e");
	e->multiline = 1;
	e->value = "x\n\ty\r";
	CHECK(strstr(sent_element(s, tree), "\"value\":\"x\\n\\ty \""));

	tree = osc508_tree_new();
	e = osc508_add(tree, NULL, OSC508_ROLE_TEXTBOX, "e");
	for (i = 0; i < 2000; i += 2)
		memcpy(large + i, "\xc3\xa9", 2);
	e->label = large;
	sent_element(s, tree);
	label = strstr(json, "\"label\":\"") + 9;
	CHECK(strchr(label, '"') - label == 1 + 1022); /* 510 of é, then … */
	CHECK(strstr(label, "\xc3\xa9\xe2\x80\xa6\"") != NULL && strstr(json, "\"value\":\"\""));

	tree = osc508_tree_new();
	e = osc508_add(tree, NULL, OSC508_ROLE_TEXTBOX, "e");
	e->secret = 1;
	e->value = "hunter2";
	osc508_set_selection(e, 7, 7);
	sent_element(s, tree);
	CHECK(strstr(json, "\"secret\":true") && !strstr(json, "hunter2") && !strstr(json, "selection") && !strstr(json, "value"));

	tree = osc508_tree_new();
	osc508_add(tree, NULL, OSC508_ROLE_COMBOBOX, "e");
	CHECK(!strstr(sent_element(s, tree), "value"));

	tree = osc508_tree_new();
	osc508_add(tree, NULL, OSC508_ROLE_STATUS, "e")->value = "";
	text = osc508_format(tree);
	CHECK(text && !strcmp(text, "status value=\"\""));
	free(text);
	CHECK(strstr(sent_element(s, tree), "\"value\":\"\""));

	tree = osc508_tree_new();
	osc508_add(tree, NULL, OSC508_ROLE_STATUS, "e")->label = "3 results";
	CHECK(!strstr(sent_element(s, tree), "value"));
	finish(s);
}

static void test_fields(void)
{
	struct osc508_client *s = connected();
	struct osc508_tree *tree = osc508_tree_new();
	struct osc508_element *root = osc508_add(tree, NULL, OSC508_ROLE_GROUP, "root"), *e;
	take_written();
	osc508_set_region(tree, 5, 0);
	e = osc508_add(tree, root, OSC508_ROLE_PROGRESSBAR, "a");
	osc508_set_number(e, 0.1, -2, HUGE_VAL);
	osc508_set_step(e, 1e21);
	osc508_set_bounds(e, -1, 2, 3, 1);
	e->labelled_by[0] = "missing";
	e->labelled_by[1] = "b";
	e = osc508_add(tree, root, OSC508_ROLE_OPTION, "b");
	osc508_set_cell(e, 0, 3);
	e->selected = OSC508_FALSE;
	e->checked = OSC508_MIXED;
	e->live = OSC508_LIVE_POLITE;
	e->pos = -1;
	/* A comparison that is true doesn't say the opposite. */
	e = osc508_add(tree, root, OSC508_ROLE_OPTION, "c");
	e->selected = e->pos == 0;
	e->expanded = e->pos != 0;
	/* A second one with the same key gets another name. */
	osc508_add(tree, root, OSC508_ROLE_TEXT, "b");
	sent_element(s, tree);
	CHECK(strstr(json, "\"region\":{\"rows\":5,\"cursor\":0}"));
	CHECK(strstr(json, "{\"id\":2,\"role\":\"progressbar\",\"num\":0.1,\"min\":-2,\"step\":1e+21,\"labelled_by\":[3],\"bounds\":[0,2,2,1]}"));
	CHECK(strstr(json, "{\"id\":3,\"role\":\"option\",\"selected\":false,\"checked\":\"mixed\",\"row\":0,\"col\":3,\"live\":\"polite\"}"));
	CHECK(strstr(json, "{\"id\":4,\"role\":\"option\",\"selected\":true}"));
	CHECK(strstr(json, "\"children\":[2,3,4,5]"));

	/* More rows than a terminal can have is no region. */
	tree = osc508_tree_new();
	osc508_add(tree, NULL, OSC508_ROLE_GROUP, "root");
	osc508_set_region(tree, 65536, 0);
	sent_element(s, tree);
	CHECK(strstr(json, "\"region\":null"));
	finish(s);
}

static void test_locale(void)
{
	static const char *const names[] = { "de_DE.UTF-8", "fr_FR.UTF-8", "nb_NO.UTF-8" };
	size_t i;
	for (i = 0; i < COUNT(names); i++) {
		if (setlocale(LC_ALL, names[i])) {
			struct buffer b = { 0 };
			struct json j;
			double number;
			put_number(&b, 0.25);
			CHECK(strcmp(b.data, "0.25") == 0);
			j.at = b.data;
			j.end = b.data + b.length;
			CHECK(read_number(&j, &number) && number == 0.25);
			buffer_free(&b);
			setlocale(LC_ALL, "C");
			return;
		}
	}
	printf("no locale with a decimal comma, so that wasn't tested\n");
}

static void test_chunks(void)
{
	struct osc508_client *s = connected();
	struct osc508_tree *tree = osc508_tree_new();
	struct osc508_element *e = osc508_add(tree, NULL, OSC508_ROLE_TEXTBOX, "e");
	static char large[MAX_VALUE + 1];
	s->chunk = MIN_CHUNK;
	memset(large, 'y', MAX_VALUE);
	e->value = large;
	publish(s, tree);
	sent();
	CHECK(messages == 1 && longest <= MIN_CHUNK && longest > MIN_CHUNK - 40 && strstr(json, large));
	finish(s);
}

static void test_session_key(void)
{
	struct osc508_client *s = connected();
	const char *written;
	take_written();
	FEED(s, "\033[?508;1;1;4;1024;10000;7;12345;54321;33333y" DEMAND);
	publish(s, list("a", "a"));
	CHECK(strstr(take_written(), "t=update:f=1:k=12345.54321.33333;"));
	publish(s, list("b", "b"));
	CHECK(strstr(take_written(), ":k=12345.54321.33333;"));
	osc508_announce(s, "hi", OSC508_PRIORITY_POLITE);
	CHECK(strstr(take_written(), "t=announce:k=12345.54321.33333;"));
	osc508_clear(s);
	CHECK(strcmp(take_written(), "\033]508;t=clear:k=12345.54321.33333\033\\") == 0);
	/* The terminal starts a session over if the mode is set again. */
	FEED(s, "\033[?508;1;1;4;1024;10000;7;65535;65535;65535y" DEMAND);
	s->chunk = 100;
	publish(s, list("a", "a"));
	written = take_written();
	CHECK(count(written, "\033]508;") > 1);
	CHECK(count(written, "\033]508;") == count(written, ":k=65535.65535.65535:i="));
	CHECK(strcspn(written, "\\") < 100);
	/* The next session has its own. */
	osc508_suspend(s);
	osc508_resume(s);
	FEED(s, DEMAND);
	take_written();
	publish(s, list("a", "a"));
	CHECK(strstr(take_written(), "t=update:f=1;"));
	finish(s);
}

static void test_feed(void)
{
	struct osc508_client *s = new_client(0);
	const char *all = "j\033[A" YES "\033[?508;1;1;8;1024;10000;3y" DEMAND "\033[<0;3;4M";
	size_t i;
	osc508_start(s);
	for (i = 0; all[i]; i++)
		osc508_feed(s, all + i, 1);
	CHECK(osc508_wanted(s) && s->chunk == 8192 && s->message == 1048576 && s->nodes == 10000);
	CHECK(FEED(s, "j") == OSC508_INPUT_OTHER);
	CHECK(FEED(s, "\033[A") == OSC508_INPUT_OTHER);
	CHECK(FEED(s, "") == OSC508_INPUT_OTHER);
	CHECK(FEED(s, IDLE) == OSC508_INPUT_MESSAGE);
	CHECK(FEED(s, IDLE DEMAND) == OSC508_INPUT_MESSAGE);
	CHECK(FEED(s, IDLE "j") == OSC508_INPUT_OTHER);
	CHECK(FEED(s, "j" IDLE) == OSC508_INPUT_OTHER);
	CHECK(FEED(s, "\033[?2508;1$y") == OSC508_INPUT_MESSAGE);
	CHECK(FEED(s, "\033[?50") == OSC508_INPUT_PARTIAL);
	CHECK(FEED(s, "8;3y") == OSC508_INPUT_MESSAGE);
	CHECK(!osc508_wanted(s));
	finish(s);
}

static void test_unsupported(void)
{
	struct osc508_client *s = new_client(0);
	osc508_start(s);
	take_written();
	CHECK(osc508_supported(s) == -1);
	FEED(s, "\033[?62;c");
	CHECK(osc508_supported(s) == 0);
	/* That answer was to someone else's question. */
	FEED(s, "\033[?2508;2$y\033[?62;c");
	CHECK(osc508_supported(s) == 1 && strncmp(take_written(), ENABLE, strlen(ENABLE)) == 0);
	finish(s);

	s = new_client(0);
	osc508_start(s);
	take_written();
	FEED(s, "\033[?2508;0$y\033[?62;c" DEMAND);
	publish(s, list("a", "a"));
	osc508_close(s);
	CHECK(*take_written() == '\0');
	osc508_close(NULL);
}

static void test_drain(void)
{
	struct osc508_client *s = connected();
	clock_t before = clock();
	char left[16];
	CHECK(write(to_program, "x" DEMAND "\033[?62;c", 14 + 3) > 0);
	take_written();
	osc508_close(s);
	CHECK(strcmp(take_written(), DISABLE FENCE) == 0);
	CHECK(read(from_terminal, left, sizeof left) < 0 && errno == EAGAIN);
	CHECK((double)(clock() - before) / CLOCKS_PER_SEC < 0.5);
	s = connected();
	osc508_close(s); /* waits for a second, and then gives up */
	take_written();
}

static void test_many(void)
{
	/* Scrolling through a long list doesn't keep all of it. */
	struct osc508_client *s = connected();
	int i;
	for (i = 0; i < 20000; i++) {
		struct osc508_tree *tree = osc508_tree_new();
		osc508_add(tree, NULL, OSC508_ROLE_TEXT, osc508_text(tree, "row %d", i));
		if (publish(s, tree))
			CHECK(0);
		if (i % 100 == 0)
			take_written();
	}
	CHECK(s->name_count < 4200 && s->next_id == 20000);
	finish(s);
}

static void test_random(void)
{
	/* Nothing a terminal sends can break it. */
	static const char *const parts[] = {
		"\033", "[", "]", "?", "508;", "2508;", "4;0;2;1", "4;0;3;12;3", "y", "$", "c", "\\", "\007", "a", ";", ":",
		"t=action:node=1:do=set_value;", "eyJ2YWx1ZSI6ImhpIn0=", "eyJ2YWx1ZSI6", "9999999999999", "\033]508;", "\033[?508;",
		"\xff", "2y", "3y", "1;1;4;256;2000;7y", "\033\\", "bnVsbA", "W1tbW1tb", "e30", "=",
	};
	struct osc508_client *s = connected();
	unsigned seed = 508;
	int i;
	for (i = 0; i < 300000; i++) {
		seed = seed * 1103515245u + 12345u;
		FEED(s, parts[(seed >> 16) % COUNT(parts)]);
		if (i % 50 == 0) {
			publish(s, list("a", i % 100 ? "ab" : "abc"));
			take_written();
		}
	}
	CHECK(1);
	finish(s);
}

static void test_format(void)
{
	struct osc508_tree *tree = list("b", "ab");
	char *text = osc508_format(tree);
	CHECK(strcmp(text, "group\n  listbox \"Files\"\n    option \"a\" [click]\n    option \"b\" selected [click] *") == 0);
	free(text);
	osc508_tree_free(tree);
	osc508_tree_free(NULL);
}

static void test_popups(void)
{
	static const char *const names[] = { "menu", "listbox", "tree", "grid", "dialog", NULL };
	int popup;
	for (popup = OSC508_POPUP_UNSET; popup <= OSC508_POPUP_DIALOG + 1; popup++) {
		struct osc508_tree *tree = osc508_tree_new();
		const char *name = popup == OSC508_POPUP_UNSET ? NULL : names[popup - 1];
		char *text, want[64];
		osc508_add(tree, NULL, OSC508_ROLE_BUTTON, "e")->has_popup = (enum osc508_popup)popup;
		text = osc508_format(tree);
		snprintf(want, sizeof want, name ? "button has_popup=%s" : "button", name);
		CHECK(strcmp(text, want) == 0);
		free(text);
		osc508_tree_free(tree);
	}
}

static void test_orientations(void)
{
	static const char *const want[] = {
		"radiogroup", "radiogroup orientation=horizontal", "radiogroup orientation=vertical", "radiogroup"
	};
	int i;
	for (i = OSC508_ORIENTATION_UNSET; i <= OSC508_ORIENTATION_VERTICAL + 1; i++) {
		struct osc508_tree *tree = osc508_tree_new();
		char *text;
		osc508_add(tree, NULL, OSC508_ROLE_RADIOGROUP, "e")->orientation = (enum osc508_orientation)i;
		text = osc508_format(tree);
		CHECK(strcmp(text, want[i]) == 0);
		free(text);
		osc508_tree_free(tree);
	}
}

/* Whether the element has these bounds. Without cells, it means none at all. */
static int has_bounds(const struct osc508_element *e, int col, int row, int cols, int rows)
{
	const int *b = e->priv.bounds;
	if (cols == 0)
		return !(e->priv.has & HAS_BOUNDS);
	return (e->priv.has & HAS_BOUNDS) && b[0] == col && b[1] == row && b[2] == cols && b[3] == rows;
}

static void test_bounds(void)
{
	/* What the bounds are, and what's left of them in a pane at 10, 5 of 20 by 10. */
	static const int clips[][8] = {
		{ 12, 6, 3, 1, 12, 6, 3, 1 },
		{ -5, -5, 80, 24, 10, 5, 20, 10 },
		{ 5, 14, 10, 4, 10, 14, 5, 1 },
		{ 25, 3, 10, 4, 25, 5, 5, 2 },
		{ 30, 5, 5, 1, 0, 0, 0, 0 },
		{ 10, 0, 5, 5, 0, 0, 0, 0 },
		{ 12, 6, 0, 1, 0, 0, 0, 0 },
		{ 12, 6, 3, -1, 0, 0, 0, 0 },
		{ 12, 6, INT_MAX, 1, 12, 6, 18, 1 }
	};
	/* What's joined to 2, 3 of 6 by 1, and the bounds around both. */
	static const int unions[][8] = {
		{ 10, 3, 20, 1, 2, 3, 28, 1 },
		{ -1, 5, 4, 2, -1, 3, 9, 4 },
		{ 3, 3, 1, 1, 2, 3, 6, 1 },
		{ 50, 50, 0, 1, 2, 3, 6, 1 },
		{ 1, 3, INT_MAX, 1, 1, 3, INT_MAX, 1 },
		{ -1, 3, INT_MAX, 1, -1, 3, INT_MAX, 1 }
	};
	struct osc508_tree *tree = osc508_tree_new();
	struct osc508_element *e = osc508_add(tree, NULL, OSC508_ROLE_GROUP, "root");
	size_t i;

	osc508_clip_bounds(e, 0, 0, 80, 24);
	CHECK(has_bounds(e, 0, 0, 0, 0));
	for (i = 0; i < COUNT(clips); i++) {
		const int *c = clips[i];
		osc508_set_bounds(e, c[0], c[1], c[2], c[3]);
		osc508_clip_bounds(e, 10, 5, 20, 10);
		CHECK(has_bounds(e, c[4], c[5], c[6], c[7]));
		osc508_set_bounds(e, 10, 5, 20, 10);
		osc508_clip_bounds(e, c[0], c[1], c[2], c[3]);
		CHECK(has_bounds(e, c[4], c[5], c[6], c[7]));
	}
	for (i = 0; i < COUNT(unions); i++) {
		const int *u = unions[i];
		osc508_set_bounds(e, 2, 3, 6, 1);
		osc508_union_bounds(e, u[0], u[1], u[2], u[3]);
		CHECK(has_bounds(e, u[4], u[5], u[6], u[7]));
		osc508_set_bounds(e, u[0], u[1], u[2], u[3]);
		osc508_union_bounds(e, 2, 3, 6, 1);
		CHECK(has_bounds(e, u[4], u[5], u[6], u[7]));
	}
	osc508_set_bounds(e, 0, 0, 1, 1);
	osc508_clip_bounds(e, 5, 5, 1, 1);
	osc508_union_bounds(e, 2, 3, 6, 1);
	CHECK(has_bounds(e, 2, 3, 6, 1));
	osc508_tree_free(tree);
}

static int same(const char *a, const char *b)
{
	return a && b ? strcmp(a, b) == 0 : a == b;
}

static void test_connect_list(void)
{
	static const struct {
		int shown;
		const char *current;
		int at_item;
		const char *focus, *active;
	} cases[] = {
		{ 1, "a", 0, "field", "a" },
		{ 1, "a", 1, "a", NULL },
		{ 1, "b", 1, "b", NULL },
		{ 1, "gone", 1, "field", NULL },
		{ 1, NULL, 1, "field", NULL },
		{ 0, "a", 1, "field", NULL }
	};
	struct osc508_tree *tree = osc508_tree_new();
	struct osc508_element *root = osc508_add(tree, NULL, OSC508_ROLE_GROUP, "root");
	struct osc508_element *field = osc508_add(tree, root, OSC508_ROLE_COMBOBOX, "field");
	struct osc508_element *list = osc508_add(tree, root, OSC508_ROLE_LISTBOX, "list");
	struct osc508_element *group;
	size_t i;

	osc508_add(tree, list, OSC508_ROLE_OPTION, "a");
	group = osc508_add(tree, list, OSC508_ROLE_GROUP, "more");
	osc508_add(tree, group, OSC508_ROLE_OPTION, "b");
	for (i = 0; i < COUNT(cases); i++) {
		const char *focus = osc508_connect_list(field, cases[i].shown ? list : NULL,
							cases[i].current, cases[i].at_item);
		CHECK(same(focus, cases[i].focus));
		CHECK(same(field->active_descendant, cases[i].active));
		CHECK(same(field->controls[0], cases[i].shown ? "list" : NULL));
		CHECK(field->expanded == OSC508_BOOL(cases[i].shown));
	}
	field = osc508_add(tree, root, OSC508_ROLE_TEXTBOX, "message");
	CHECK(same(osc508_connect_list(field, list, "a", 0), "message"));
	CHECK(field->expanded == 0);
	osc508_tree_free(tree);
}

static void repeat(char *to, const char *text, int count)
{
	to += strlen(to);
	while (count-- > 0) {
		strcpy(to, text);
		to += strlen(text);
	}
}

static void test_utf8(void)
{
	static const struct {
		const char *locale, *text, *utf8;
	} cases[] = {
		{"C", "plain", "plain"},
		{"C.UTF-8", "caf\303\251 \360\237\230\200", "caf\303\251 \360\237\230\200"},
		{"C.UTF-8", "a\351b\303", "a\357\277\275b\357\277\275"},
		{"de_DE.ISO-8859-1", "caf\351", "caf\303\251"},
	};
	size_t i;
	for (i = 0; i < COUNT(cases); i++) {
		if (setlocale(LC_ALL, cases[i].locale)) {
			char *copy = osc508_utf8(cases[i].text);
			CHECK(same(copy, cases[i].utf8));
			free(copy);
		} else {
			printf("no locale %s, so that wasn't tested\n", cases[i].locale);
		}
	}
	setlocale(LC_ALL, "C");
}

static void test_one_line(void)
{
	static const char *const cases[][2] = {
		{"", ""},
		{"  a \n\t b  ", "a b"},
		{"\033[1;31mred\033[0m text", "red text"},
		{"\033]8;;https://example.com\033\\link\033]8;;\a", "link"},
		{"\033(Bx", "x"},
		{"\033]never ends", "never ends"},
		{"a\033", "a"},
		{"│ a ──── b │", "a b"},
		{"█████░░ 50%", "50%"},
		{"⠋ Loading ⠙⠥ x", "Loading ⠙⠥ x"},
		{"a\302\240\343\200\200b\ac", "a b c"},
		{"● on ✓", "● on ✓"},
	};
	size_t i;
	for (i = 0; i < COUNT(cases); i++) {
		char text[100];
		strcpy(text, cases[i][0]);
		CHECK(same(osc508_one_line(text), cases[i][1]));
	}
}

static void test_parts(void)
{
	/* Each text, and each of its parts, is up to three strings and how many of each. */
	struct run {
		const char *text;
		int count;
	};
	static const struct {
		struct run text[3], parts[2][3];
	} cases[] = {
		{{{"", 0}}, {{{"", 0}}, {{"", 0}}}},
		{{{" kept  ", 1}}, {{{" kept  ", 1}}, {{"", 0}}}},
		{{{"word ", 300}}, {{{"word ", 204}, {"word", 1}}, {{"word ", 95}}}},
		{{{"a", 600}, {"\n", 1}, {"b b", 200}}, {{{"a", 600}}, {{"b b", 200}}}},
		{{{"a\n", 1}, {"bb ", 400}}, {{{"a\n", 1}, {"bb ", 340}, {"bb", 1}}, {{"bb ", 59}}}},
		{{{"a", 1}, {"\n", 2000}}, {{{"a", 1}}, {{"", 0}}}},
		{{{"é", 1000}}, {{{"é", 512}}, {{"é", 488}}}},
		{{{"x", 1}, {"é", 600}}, {{{"x", 1}, {"é", 511}}, {{"é", 89}}}},
		{{{"😀", 300}}, {{{"😀", 256}}, {{"😀", 44}}}},
	};
	size_t i;
	int j, k;
	for (i = 0; i < COUNT(cases); i++) {
		static char text[4096], want[4096];
		char part[OSC508_PART_SIZE];
		const char *rest = text;
		text[0] = '\0';
		for (k = 0; k < 3 && cases[i].text[k].text; k++)
			repeat(text, cases[i].text[k].text, cases[i].text[k].count);
		for (j = 0; j < 2; j++) {
			want[0] = '\0';
			for (k = 0; k < 3 && cases[i].parts[j][k].text; k++)
				repeat(want, cases[i].parts[j][k].text, cases[i].parts[j][k].count);
			if (*want)
				CHECK(osc508_next_part(&rest, part) && same(part, want));
		}
		CHECK(!osc508_next_part(&rest, part));
	}
}

static void test_code_points(void)
{
	const char *text = "a😀b";
	CHECK(osc508_code_points(text, 0) == 0);
	CHECK(osc508_code_points(text, 5) == 2);
	CHECK(osc508_code_points(text, 99) == 3);
	CHECK(osc508_byte_index(text, -1) == 0);
	CHECK(osc508_byte_index(text, 2) == 5);
	CHECK(osc508_byte_index(text, 99) == 6);
}

int main(void)
{
	int output[2], input[2];
	if (pipe(output) || pipe(input))
		return 2;
	from_program = output[0];
	to_terminal = output[1];
	from_terminal = input[0];
	to_program = input[1];
	fcntl(from_program, F_SETFL, O_NONBLOCK);
	fcntl(from_terminal, F_SETFL, O_NONBLOCK);
	CHECK(COUNT(role_names) == OSC508_ROLE_TOOLTIP + 1);
	test_updates();
	test_resyncs();
	test_repeated_demands();
	test_actions();
	test_suspend();
	test_clear();
	test_announce();
	test_limits();
	test_text();
	test_fields();
	test_locale();
	test_chunks();
	test_session_key();
	test_feed();
	test_unsupported();
	test_drain();
	test_many();
	test_random();
	test_format();
	test_popups();
	test_orientations();
	test_bounds();
	test_connect_list();
	test_utf8();
	test_one_line();
	test_parts();
	test_code_points();
	printf("tests: %d of %d checks passed\n", checks - failures, checks);
	return failures > 0;
}
