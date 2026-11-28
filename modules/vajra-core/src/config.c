#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config.h"

#define KEY_MAX 63
#define VALUE_MAX 255

int cfg_key_valid(const char *k)
{
	size_t n = strlen(k);
	if (n == 0 || n > KEY_MAX || k[0] == '.' || k[n - 1] == '.')
		return 0;
	for (size_t i = 0; i < n; i++) {
		char ch = k[i];
		if (ch == '.' && k[i + 1] == '.')
			return 0;
		if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '.'))
			return 0;
	}
	return 1;
}

int cfg_value_valid(const char *v)
{
	size_t n = strlen(v);
	if (n > VALUE_MAX)
		return 0;
	for (size_t i = 0; i < n; i++)
		if (v[i] < 0x20 || v[i] > 0x7e)
			return 0;
	return 1;
}

static struct cfg_entry *find(const struct cfg *c, const char *key)
{
	for (size_t i = 0; i < c->n; i++)
		if (!strcmp(c->e[i].key, key))
			return &c->e[i];
	return NULL;
}

const char *cfg_get(const struct cfg *c, const char *key)
{
	struct cfg_entry *e = find(c, key);
	return e ? e->value : NULL;
}

int cfg_set(struct cfg *c, const char *key, const char *value)
{
	if (!cfg_key_valid(key) || !cfg_value_valid(value)) {
		errno = EINVAL;
		return -1;
	}
	char *v = strdup(value);
	if (!v)
		return -1;
	struct cfg_entry *e = find(c, key);
	if (e) {
		free(e->value);
		e->value = v;
		return 0;
	}
	if (c->n == c->cap) {
		size_t cap = c->cap ? c->cap * 2 : 32;
		struct cfg_entry *ne = realloc(c->e, cap * sizeof *ne);
		if (!ne) {
			free(v);
			return -1;
		}
		c->e = ne;
		c->cap = cap;
	}
	char *k = strdup(key);
	if (!k) {
		free(v);
		return -1;
	}
	c->e[c->n].key = k;
	c->e[c->n].value = v;
	c->n++;
	return 0;
}

int cfg_unset(struct cfg *c, const char *key)
{
	struct cfg_entry *e = find(c, key);
	if (!e)
		return 1;
	free(e->key);
	free(e->value);
	memmove(e, e + 1, (size_t)(c->e + c->n - e - 1) * sizeof *e);
	c->n--;
	return 0;
}

int cfg_load(struct cfg *c, const char *path)
{
	FILE *f = fopen(path, "re");
	char line[KEY_MAX + VALUE_MAX + 4];
	int lineno = 0;

	if (!f)
		return errno == ENOENT ? 0 : -1;
	while (fgets(line, sizeof line, f)) {
		lineno++;
		size_t len = strcspn(line, "\n");
		if (line[len] != '\n' && !feof(f)) {
			fprintf(stderr, "vajra-config: %s:%d: line too long, skipped\n", path, lineno);
			int ch;
			while ((ch = fgetc(f)) != '\n' && ch != EOF)
				;
			continue;
		}
		line[len] = '\0';
		if (line[0] == '#' || line[0] == '\0')
			continue;
		char *eq = strchr(line, '=');
		if (eq)
			*eq = '\0';
		if (!eq || cfg_set(c, line, eq + 1)) {
			fprintf(stderr, "vajra-config: %s:%d: invalid entry, skipped\n", path, lineno);
			continue;
		}
	}
	int err = ferror(f);
	fclose(f);
	return err ? -1 : 0;
}

int cfg_save(const struct cfg *c, const char *path)
{
	char tmp[4096], dir[4096];

	if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) {
		errno = ENAMETOOLONG;
		return -1;
	}
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	if (fd < 0)
		return -1;
	FILE *f = fdopen(fd, "w");
	if (!f) {
		close(fd);
		unlink(tmp);
		return -1;
	}
	fputs("# VAJRA configuration (managed by vajra-config)\n", f);
	for (size_t i = 0; i < c->n; i++)
		fprintf(f, "%s=%s\n", c->e[i].key, c->e[i].value);
	/* Data must be on flash before the rename makes it visible. */
	if (fflush(f) || fsync(fd) || fclose(f)) {
		unlink(tmp);
		return -1;
	}
	if (rename(tmp, path)) {
		unlink(tmp);
		return -1;
	}
	/* Persist the rename itself. */
	strcpy(dir, tmp);
	int dfd = open(dirname(dir), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (dfd >= 0) {
		fsync(dfd);
		close(dfd);
	}
	return 0;
}

void cfg_free(struct cfg *c)
{
	for (size_t i = 0; i < c->n; i++) {
		free(c->e[i].key);
		free(c->e[i].value);
	}
	free(c->e);
	c->e = NULL;
	c->n = c->cap = 0;
}
