#ifndef VAJRA_CONFIG_H
#define VAJRA_CONFIG_H

/*
 * VAJRA configuration store: a flat list of "key=value" lines.
 *   key:   dot-separated segments of [a-z0-9_], 1..63 chars   e.g. network.lan.device
 *   value: printable ASCII (0x20..0x7e), at most 255 chars
 * Saving is atomic (temp file + fsync + rename), mode 0600 (holds secrets).
 */
#include <stddef.h>

#define CFG_DEFAULT_PATH "/etc/vajra/config"

struct cfg_entry {
	char *key;
	char *value;
};

struct cfg {
	struct cfg_entry *e;
	size_t n, cap;
};

int cfg_key_valid(const char *key);
int cfg_value_valid(const char *value);

/* Missing file = empty config (returns 0). Invalid lines are skipped with a
 * warning on stderr; duplicate keys: last one wins. Returns -1 on I/O error. */
int cfg_load(struct cfg *c, const char *path);
const char *cfg_get(const struct cfg *c, const char *key);
/* Returns -1 if key/value is invalid or memory runs out. */
int cfg_set(struct cfg *c, const char *key, const char *value);
/* Returns 0 if removed, 1 if the key did not exist. */
int cfg_unset(struct cfg *c, const char *key);
int cfg_save(const struct cfg *c, const char *path);
void cfg_free(struct cfg *c);

#endif
