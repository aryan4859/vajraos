#ifndef VAJRA_NL_H
#define VAJRA_NL_H

/* Minimal rtnetlink client (IPv4). All functions return 0 or -errno. */
#include <netinet/in.h>

int nl_open(void);
int nl_bridge_create(int fd, const char *name);          /* ok if it already exists */
int nl_set_master(int fd, int ifindex, int master_index);
int nl_link_up(int fd, int ifindex);
/* Remove the interface's IPv4 addresses except keep/keep_prefix (keep NULL: remove all). */
int nl_addr_flush(int fd, int ifindex, const struct in_addr *keep, unsigned keep_prefix);
int nl_addr_add(int fd, int ifindex, struct in_addr addr, unsigned prefix);
int nl_route_default(int fd, int ifindex, struct in_addr gateway); /* create or replace */

#endif
