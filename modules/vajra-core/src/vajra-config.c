/*
 * vajra-config — read and change the VAJRA configuration.
 *
 *   vajra-config [-f FILE] show
 *   vajra-config [-f FILE] get KEY
 *   vajra-config [-f FILE] set KEY VALUE
 *   vajra-config [-f FILE] unset KEY
 *
 * Exit: 0 ok, 1 key not found, 2 usage or invalid key/value, 3 I/O error.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "config.h"

static int usage(void)
{
	fprintf(stderr, "usage: vajra-config [-f FILE] show | get KEY | set KEY VALUE | unset KEY\n");
	return 2;
}

int main(int argc, char **argv)
{
	const char *path = CFG_DEFAULT_PATH;
	struct cfg c = { 0 };
	int opt, rc = 0;

	while ((opt = getopt(argc, argv, "f:")) != -1) {
		if (opt != 'f')
			return usage();
		path = optarg;
	}
	argc -= optind;
	argv += optind;
	if (argc < 1)
		return usage();
	const char *cmd = argv[0];

	if (cfg_load(&c, path)) {
		fprintf(stderr, "vajra-config: %s: %s\n", path, strerror(errno));
		return 3;
	}
	if (!strcmp(cmd, "show") && argc == 1) {
		for (size_t i = 0; i < c.n; i++)
			printf("%s=%s\n", c.e[i].key, c.e[i].value);
	} else if (!strcmp(cmd, "get") && argc == 2) {
		const char *v = cfg_get(&c, argv[1]);
		if (v)
			puts(v);
		else
			rc = 1;
	} else if ((!strcmp(cmd, "set") && argc == 3) || (!strcmp(cmd, "unset") && argc == 2)) {
		if (cmd[0] == 's' && cfg_set(&c, argv[1], argv[2])) {
			fprintf(stderr, "vajra-config: invalid key or value\n");
			rc = 2;
		} else if (cmd[0] == 'u' && cfg_unset(&c, argv[1])) {
			rc = 1;
		} else if (cfg_save(&c, path)) {
			fprintf(stderr, "vajra-config: save %s: %s\n", path, strerror(errno));
			rc = 3;
		}
	} else {
		rc = usage();
	}
	cfg_free(&c);
	return rc;
}
