/*
 * Reads what a terminal sends and says what the library found, for replies.py.
 * Each line of input is a node's id, 1 if it's multiline, and one or more reads
 * as hexadecimal. It includes the library, to give the node that id.
 */
#include "../osc508.c"

#include <fcntl.h>

static int found;

static void on_demand(void *user)
{
	(void)user;
	found++;
}

static void on_action(void *user, const struct osc508_action *a)
{
	unsigned long id = *(const unsigned long *)user;
	int bit = 0;
	while (1u << bit != a->name)
		bit++;
	printf("action %lu %s", id, action_names[bit]);
	if (a->name == OSC508_ACTION_CUSTOM)
		printf(" %d", a->custom_id);
	if (a->name == OSC508_ACTION_SET_SELECTION)
		printf(" %ld %ld", a->anchor, a->caret);
	if (a->name == OSC508_ACTION_SET_VALUE && !a->value)
		printf(" %g", a->num);
	if (a->name == OSC508_ACTION_SET_VALUE && a->value) {
		const char *c;
		printf(" ");
		for (c = a->value; *c; c++)
			printf("%02x", (unsigned char)*c);
	}
	printf("|");
}

int main(void)
{
	static char line[1 << 16];
	int null = open("/dev/null", O_WRONLY);
	while (fgets(line, sizeof line, stdin)) {
		static const struct osc508_custom_action custom[] = { { 3, "three" } };
		unsigned long id;
		struct osc508_options options = { 0 };
		struct osc508_client *s;
		struct osc508_tree *tree = osc508_tree_new();
		struct osc508_element *e = osc508_add(tree, NULL, OSC508_ROLE_TEXTBOX, "node");
		char *word = strtok(line, " \n");
		id = strtoul(word, NULL, 10);
		e->actions = ~0u;
		e->custom_actions = custom;
		e->custom_action_count = 1;
		e->multiline = strtok(NULL, " \n")[0] == '1';
		options.user = &id;
		options.on_demand = on_demand;
		options.on_action = on_action;
		options.text_actions = 1;
		s = osc508_new(-1, null, &options);
		osc508_start(s);
		osc508_feed(s, "\033[?2508;2$y\033[?62c", 17);
		s->wanted = 1;
		s->next_id = (uint32_t)(id - 1);
		osc508_publish(s, tree);
		s->since_full = 1;
		s->chunk = 0; /* so that a message about it shows */
		while ((word = strtok(NULL, " \n"))) {
			size_t n = strlen(word) / 2, i;
			char *read = malloc(n);
			for (i = 0; i < n; i++) {
				unsigned byte;
				sscanf(word + 2 * i, "%2x", &byte);
				read[i] = (char)byte;
			}
			found = 0;
			osc508_feed(s, read, n);
			free(read);
			if (found)
				printf("demand %d|", s->resyncs);
			if (s->chunk)
				printf("capabilities %lu %lu %lu%s%s|", (unsigned long)s->chunk,
				       (unsigned long)s->message, (unsigned long)s->nodes,
				       s->key[0] ? " " : "", s->key);
			if (!s->wanted)
				printf("idle|");
			s->chunk = 0;
		}
		printf("\n");
		osc508_close(s);
		osc508_tree_free(tree);
	}
	close(null);
	return 0;
}
