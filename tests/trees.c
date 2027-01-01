/*
 * Makes trees and says what the library sends for them, for trees.py, which
 * writes the commands below, one to a line. Text is hexadecimal after an x. It
 * includes the library, to read its base64 and names.
 */
#include "../osc508.c"

#define DEPTH 8

static struct osc508_tree *tree;
static struct osc508_element *at[DEPTH], *e;
static struct osc508_custom_action custom[64];
static size_t customs;

/* The next word of the line. */
static const char *word(void)
{
	const char *found = strtok(NULL, " \n");
	if (!found) {
		fprintf(stderr, "a command is too short\n");
		exit(2);
	}
	return found;
}

static long integer(void)
{
	return strtol(word(), NULL, 10);
}

static double real(void)
{
	return strtod(word(), NULL);
}

static const char *text(void)
{
	const char *hex = word() + 1;
	size_t n = strlen(hex) / 2, i;
	char *out = arena_alloc(tree->arena, n + 1);
	for (i = 0; i < n; i++) {
		unsigned byte;
		sscanf(hex + 2 * i, "%2x", &byte);
		out[i] = (char)byte;
	}
	return out;
}

static void print_hex(const char *data, size_t length)
{
	size_t i;
	printf("x");
	for (i = 0; i < length; i++)
		printf("%02x", (unsigned char)data[i]);
}

/* Publishes the tree, and prints the JSON that was sent and the tree written out. */
static void publish(struct osc508_client *s, FILE *out)
{
	static char sent[1 << 20];
	char *format = osc508_format(tree), *payload;
	size_t length;
	enum osc508_error error;
	rewind(out);
	if (ftruncate(fileno(out), 0))
		exit(2);
	error = osc508_publish(s, tree);
	if (error || !format) {
		fprintf(stderr, "%s\n", osc508_strerror(error));
		exit(2);
	}
	rewind(out);
	length = fread(sent, 1, sizeof sent - 1, out);
	sent[length] = '\0';
	payload = strrchr(sent, ';');
	if (payload) {
		sent[length - 2] = '\0'; /* ESC \ */
		if (!decode_base64(++payload, &length))
			exit(2);
	} else {
		length = 0;
	}
	print_hex(payload, length);
	printf(" ");
	print_hex(format, strlen(format));
	printf("\n");
	free(format);
	osc508_tree_free(tree);
	tree = NULL;
	customs = 0;
}

static struct osc508_client *new_client(FILE *out)
{
	struct osc508_options options = { 0 };
	struct osc508_client *s;
	options.name = "t";
	s = osc508_new(-1, fileno(out), &options);
	osc508_start(s);
	osc508_feed(s, "\033[?2508;2$y\033[?62c\033[?508;2y", 26);
	s->chunk = 1 << 20; /* so that it's all in one sequence */
	return s;
}

int main(void)
{
	static char line[1 << 17];
	FILE *out = tmpfile();
	struct osc508_client *s = NULL;
	if (!out)
		return 2;
	while (fgets(line, sizeof line, stdin)) {
		const char *command = strtok(line, " \n");
#define IS(name) (strcmp(command, name) == 0)
#define TEXT_FIELD(name) else if (IS(#name)) e->name = text()
#define NUMBER_FIELD(name) else if (IS(#name)) e->name = integer()
#define FLAG(name) else if (IS(#name)) e->name = 1
#define STATE(name) else if (IS(#name)) e->name = (enum osc508_state)integer()
#define KEYS(name) else if (IS(#name)) { int i = 0; while (e->name[i]) i++; e->name[i] = text(); }
		if (IS("client")) {
			osc508_close(s);
			s = new_client(out);
		} else if (IS("tree")) {
			tree = osc508_tree_new();
		} else if (IS("tree_focus")) {
			tree->focus = text();
		} else if (IS("supplement")) {
			tree->presentation = OSC508_PRESENTATION_SUPPLEMENT;
		} else if (IS("region")) {
			int rows = (int)integer();
			osc508_set_region(tree, rows, (int)integer());
		} else if (IS("add")) {
			long depth = integer();
			const char *role = word(), *key = text();
			size_t i = 0;
			while (i < COUNT(role_names) && strcmp(role_names[i], role) != 0)
				i++;
			if (i == COUNT(role_names) || depth < 0 || depth >= DEPTH)
				return 2;
			e = osc508_add(tree, depth ? at[depth - 1] : NULL, (enum osc508_role)i, key);
			at[depth] = e;
		} else if (IS("action")) {
			const char *name = word();
			unsigned i = 0;
			while (i < COUNT(action_names) && strcmp(action_names[i], name) != 0)
				i++;
			e->actions |= 1u << i;
		} else if (IS("custom_action")) {
			if (customs == COUNT(custom))
				return 2;
			if (!e->custom_actions)
				e->custom_actions = custom + customs;
			custom[customs].id = (int)integer();
			custom[customs++].label = text();
			e->custom_action_count++;
		} else if (IS("number")) {
			double num = real(), min = real(), max = real();
			osc508_set_number(e, num, min, max);
		} else if (IS("step")) {
			osc508_set_step(e, real());
		} else if (IS("cell")) {
			long row = integer(), col = integer();
			osc508_set_cell(e, row, col);
		} else if (IS("selection")) {
			long anchor = integer(), caret = integer();
			osc508_set_selection(e, anchor, caret);
		} else if (IS("bounds")) {
			int col = (int)integer(), row = (int)integer(), cols = (int)integer(), rows = (int)integer();
			osc508_set_bounds(e, col, row, cols, rows);
		} else if (IS("has_popup")) {
			const char *name = word();
			size_t i = 1;
			while (i < COUNT(popup_names) && strcmp(popup_names[i], name) != 0)
				i++;
			e->has_popup = (enum osc508_popup)i;
		} else if (IS("orientation")) {
			const char *name = word();
			size_t i = 1;
			while (i < COUNT(orientation_names) && strcmp(orientation_names[i], name) != 0)
				i++;
			e->orientation = (enum osc508_orientation)i;
		} else if (IS("live")) {
			const char *name = word();
			size_t i = 1;
			while (i < COUNT(live_names) && strcmp(live_names[i], name) != 0)
				i++;
			e->live = (enum osc508_live)i;
		} else if (IS("active_descendant")) {
			e->active_descendant = text();
		} else if (IS("secret")) {
			e->secret = 1;
		} else if (IS("publish")) {
			publish(s, out);
		}
		TEXT_FIELD(label);
		TEXT_FIELD(value);
		TEXT_FIELD(description);
		TEXT_FIELD(placeholder);
		TEXT_FIELD(lang);
		NUMBER_FIELD(pos);
		NUMBER_FIELD(size);
		NUMBER_FIELD(level);
		NUMBER_FIELD(rows);
		NUMBER_FIELD(cols);
		FLAG(busy);
		FLAG(disabled);
		FLAG(required);
		FLAG(invalid);
		FLAG(multiline);
		FLAG(multiselectable);
		FLAG(readonly);
		STATE(selected);
		STATE(checked);
		STATE(expanded);
		STATE(pressed);
		KEYS(labelled_by)
		KEYS(described_by)
		KEYS(controls)
		else {
			fprintf(stderr, "there's no command %s\n", command);
			return 2;
		}
	}
	osc508_close(s);
	fclose(out);
	return 0;
}
