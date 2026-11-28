/*
 * vajra-network — LAN/WAN configuration for VAJRA.
 *
 *   vajra-network [-f CONFIG] check          validate the configuration only
 *   vajra-network [-f CONFIG] apply          configure interfaces via rtnetlink
 *   vajra-network [-f CONFIG] dnsmasq-conf   print the DHCP/DNS server config
 *   vajra-dhcp-hook <event>                  udhcpc script (symlink to this binary)
 *
 * The whole configuration is validated before anything is changed.
 * DHCP hook input comes from the network and is treated as untrusted.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <net/if.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../vajra-core/src/config.h"
#include "../../vajra-core/src/validate.h"
#include "nl.h"

#define MAX_PORTS 8
#define MAX_DNS 4
#define RESOLV_WAN "/tmp/resolv.conf.wan"
#define IP_FORWARD "/proc/sys/net/ipv4/ip_forward"

struct netcfg {
	const char *lan_dev, *wan_dev, *lease;
	char portbuf[256];
	const char *ports[MAX_PORTS];
	int nports;
	struct in_addr lan_ip, wan_ip, wan_gw, dns[MAX_DNS];
	unsigned lan_prefix, wan_prefix, dhcp_start, dhcp_limit;
	int wan_static, ndns;
};

static int err(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static int err(const char *fmt, ...)
{
	va_list ap;
	fputs("vajra-network: ", stderr);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	return 1;
}

static const char *get(const struct cfg *c, const char *key, const char *def)
{
	const char *v = cfg_get(c, key);
	return v ? v : def;
}

static unsigned ip_h(struct in_addr a)
{
	return ntohl(a.s_addr);
}

static struct in_addr ip_n(unsigned h)
{
	struct in_addr a = { htonl(h) };
	return a;
}

/* Address must be a usable host address in its subnet (not network/broadcast). */
static int host_ok(struct in_addr a, unsigned prefix)
{
	unsigned m = prefix_mask(prefix), h = ip_h(a);
	return (h & ~m) != 0 && (h & ~m) != (~m & 0xffffffffu);
}

static int parse_dns_list(const char *s, struct in_addr *out, int *n, int strict)
{
	char buf[256], *save;
	int bad = 0;
	snprintf(buf, sizeof buf, "%s", s);
	*n = 0;
	for (char *t = strtok_r(buf, " ", &save); t; t = strtok_r(NULL, " ", &save)) {
		if (*n == MAX_DNS || parse_ipv4(t, &out[*n])) {
			if (strict)
				bad |= err("network.dns: '%s' is not an IPv4 address (max %d)", t, MAX_DNS);
			continue;
		}
		(*n)++;
	}
	return bad;
}

/* Parse and validate everything. Returns the number of problems (all reported). */
static int load_netcfg(const struct cfg *c, struct netcfg *n)
{
	int bad = 0;
	const char *v, *proto;
	char *save;

	memset(n, 0, sizeof *n);
	n->lan_dev = get(c, "network.lan.device", "br-lan");
	n->wan_dev = get(c, "network.wan.device", "eth0");
	if (!valid_ifname(n->lan_dev) || !valid_ifname(n->wan_dev) || !strcmp(n->lan_dev, n->wan_dev))
		bad += err("network.lan.device / network.wan.device: invalid or identical");

	snprintf(n->portbuf, sizeof n->portbuf, "%s", get(c, "network.lan.ports", ""));
	for (char *t = strtok_r(n->portbuf, " ", &save); t; t = strtok_r(NULL, " ", &save)) {
		if (n->nports == MAX_PORTS || !valid_ifname(t) || !strcmp(t, n->wan_dev) || !strcmp(t, n->lan_dev)) {
			bad += err("network.lan.ports: invalid port '%s' (max %d, not the WAN or bridge)", t, MAX_PORTS);
			continue;
		}
		n->ports[n->nports++] = t;
	}

	if (parse_ipv4(get(c, "network.lan.ipaddr", "192.168.1.1"), &n->lan_ip) ||
	    parse_uint(get(c, "network.lan.prefix", "24"), 8, 30, &n->lan_prefix) ||
	    !host_ok(n->lan_ip, n->lan_prefix))
		bad += err("network.lan.ipaddr/prefix: need a host address and prefix 8..30");

	proto = get(c, "network.wan.proto", "dhcp");
	if (!strcmp(proto, "static")) {
		n->wan_static = 1;
		if (parse_ipv4(get(c, "network.wan.ipaddr", ""), &n->wan_ip) ||
		    parse_uint(get(c, "network.wan.prefix", ""), 8, 30, &n->wan_prefix) ||
		    !host_ok(n->wan_ip, n->wan_prefix))
			bad += err("network.wan.ipaddr/prefix: required for static WAN (prefix 8..30)");
		else if (parse_ipv4(get(c, "network.wan.gateway", ""), &n->wan_gw) ||
			 ((ip_h(n->wan_gw) ^ ip_h(n->wan_ip)) & prefix_mask(n->wan_prefix)) ||
			 n->wan_gw.s_addr == n->wan_ip.s_addr || !host_ok(n->wan_gw, n->wan_prefix))
			bad += err("network.wan.gateway: required, inside the WAN subnet, not the WAN address");
		else {
			unsigned p = n->lan_prefix < n->wan_prefix ? n->lan_prefix : n->wan_prefix;
			if (!((ip_h(n->lan_ip) ^ ip_h(n->wan_ip)) & prefix_mask(p)))
				bad += err("LAN and WAN subnets overlap");
		}
	} else if (strcmp(proto, "dhcp")) {
		bad += err("network.wan.proto: must be dhcp or static");
	}

	v = cfg_get(c, "network.dns");
	if (v)
		bad += parse_dns_list(v, n->dns, &n->ndns, 1);
	if (n->wan_static && n->ndns == 0)
		bad += err("network.dns: required for static WAN");

	n->lease = get(c, "dhcp.lease", "12h");
	size_t ll = strlen(n->lease), digits = strspn(n->lease, "0123456789");
	if (strcmp(n->lease, "infinite") &&
	    !(digits >= 1 && digits <= 6 && (ll == digits || (ll == digits + 1 && strchr("mh", n->lease[digits])))))
		bad += err("dhcp.lease: expected e.g. 45m, 12h, 3600 or infinite");
	if (parse_uint(get(c, "dhcp.start", "100"), 1, 0xfffffff, &n->dhcp_start) ||
	    parse_uint(get(c, "dhcp.limit", "150"), 1, 0xfffffff, &n->dhcp_limit))
		bad += err("dhcp.start / dhcp.limit: positive integers");
	else if (!bad) {
		unsigned hosts = ~prefix_mask(n->lan_prefix) - 1; /* usable host offsets 1..hosts */
		unsigned router = ip_h(n->lan_ip) & ~prefix_mask(n->lan_prefix);
		unsigned last = n->dhcp_start + n->dhcp_limit - 1;
		if (last > hosts || last < n->dhcp_start)
			bad += err("dhcp range %u..%u does not fit the /%u LAN", n->dhcp_start, last, n->lan_prefix);
		else if (router >= n->dhcp_start && router <= last)
			bad += err("dhcp range %u..%u includes the router address", n->dhcp_start, last);
	}
	return bad;
}

static int step(int e, const char *what, const char *dev)
{
	if (e)
		err("%s %s: %s", what, dev, strerror(-e));
	return e;
}

static int apply(const struct netcfg *n)
{
	int idx[MAX_PORTS], wan, br, fd;

	/* Every device must exist before anything changes. */
	for (int i = 0; i < n->nports; i++)
		if (!(idx[i] = (int)if_nametoindex(n->ports[i])))
			return err("LAN port %s does not exist", n->ports[i]);
	if (!(wan = (int)if_nametoindex(n->wan_dev)))
		return err("WAN device %s does not exist", n->wan_dev);
	if ((fd = nl_open()) < 0)
		return err("netlink: %s", strerror(-fd));

	if (step(nl_bridge_create(fd, n->lan_dev), "create bridge", n->lan_dev) ||
	    !(br = (int)if_nametoindex(n->lan_dev)))
		return 1;
	for (int i = 0; i < n->nports; i++)
		if (step(nl_set_master(fd, idx[i], br), "add to bridge:", n->ports[i]) ||
		    step(nl_link_up(fd, idx[i]), "link up", n->ports[i]))
			return 1;
	if (step(nl_link_up(fd, br), "link up", n->lan_dev) ||
	    step(nl_addr_flush(fd, br, &n->lan_ip, n->lan_prefix), "flush addresses", n->lan_dev) ||
	    step(nl_addr_add(fd, br, n->lan_ip, n->lan_prefix), "set address", n->lan_dev) ||
	    step(nl_link_up(fd, wan), "link up", n->wan_dev))
		return 1;
	if (n->wan_static &&
	    (step(nl_addr_flush(fd, wan, &n->wan_ip, n->wan_prefix), "flush addresses", n->wan_dev) ||
	     step(nl_addr_add(fd, wan, n->wan_ip, n->wan_prefix), "set address", n->wan_dev) ||
	     step(nl_route_default(fd, wan, n->wan_gw), "default route via", n->wan_dev)))
		return 1;
	close(fd);

	/* Forwarding last: the firewall must already be loaded (rc.boot order). */
	FILE *f = fopen(IP_FORWARD, "w");
	if (!f || fputs("1\n", f) < 0 || fclose(f))
		return err("enable forwarding: %s", strerror(errno));
	return 0;
}

static void dnsmasq_conf(const struct netcfg *n)
{
	unsigned net = ip_h(n->lan_ip) & prefix_mask(n->lan_prefix);
	char lan[INET_ADDRSTRLEN], lo[INET_ADDRSTRLEN], hi[INET_ADDRSTRLEN], mask[INET_ADDRSTRLEN], d[INET_ADDRSTRLEN];

	inet_ntop(AF_INET, &n->lan_ip, lan, sizeof lan);
	inet_ntop(AF_INET, &(struct in_addr){ ip_n(net + n->dhcp_start).s_addr }, lo, sizeof lo);
	inet_ntop(AF_INET, &(struct in_addr){ ip_n(net + n->dhcp_start + n->dhcp_limit - 1).s_addr }, hi, sizeof hi);
	inet_ntop(AF_INET, &(struct in_addr){ ip_n(prefix_mask(n->lan_prefix)).s_addr }, mask, sizeof mask);

	printf("# Generated by vajra-network. Do not edit.\n"
	       "interface=%s\n"
	       "bind-dynamic\n"
	       "domain-needed\n"
	       "bogus-priv\n"
	       "stop-dns-rebind\n"
	       "local=/lan/\n"
	       "domain=lan\n"
	       "cache-size=150\n"
	       "conf-dir=/tmp/dnsmasq.d,*.conf\n", n->lan_dev);
	if (n->ndns) {
		printf("no-resolv\n");
		for (int i = 0; i < n->ndns; i++)
			printf("server=%s\n", inet_ntop(AF_INET, &n->dns[i], d, sizeof d));
	} else {
		printf("resolv-file=" RESOLV_WAN "\n");
	}
	printf("dhcp-range=%s,%s,%s,%s\n"
	       "dhcp-option=option:router,%s\n"
	       "dhcp-option=option:dns-server,%s\n"
	       "dhcp-authoritative\n"
	       "dhcp-leasefile=/tmp/dhcp.leases\n", lo, hi, mask, n->lease, lan, lan);
}

/* udhcpc script: argv[1] = event; lease data in the environment (untrusted). */
static int dhcp_hook(const char *event)
{
	const char *ifn = getenv("interface");
	struct in_addr ip, mask, gw, dns[MAX_DNS];
	int idx, fd, prefix, ndns = 0, have_gw = 0;

	if (!strcmp(event, "leasefail") || !strcmp(event, "nak"))
		return 0;
	if (strcmp(event, "deconfig") && strcmp(event, "bound") && strcmp(event, "renew"))
		return err("dhcp-hook: unknown event '%s'", event);
	if (!ifn || !valid_ifname(ifn) || !(idx = (int)if_nametoindex(ifn)))
		return err("dhcp-hook: invalid interface");
	if ((fd = nl_open()) < 0)
		return err("netlink: %s", strerror(-fd));

	if (!strcmp(event, "deconfig")) {
		unlink(RESOLV_WAN);
		return step(nl_addr_flush(fd, idx, NULL, 0), "flush addresses", ifn) ||
		       step(nl_link_up(fd, idx), "link up", ifn);
	}

	const char *s_ip = getenv("ip"), *s_mask = getenv("subnet"), *s_gw = getenv("router"), *s_dns = getenv("dns");
	if (!s_ip || !s_mask || parse_ipv4(s_ip, &ip) || parse_ipv4(s_mask, &mask) ||
	    (prefix = mask_to_prefix(mask)) < 1)
		return err("dhcp-hook: invalid lease address/subnet, ignored");
	if (s_gw) {
		char first[INET_ADDRSTRLEN + 1] = "";
		sscanf(s_gw, "%16s", first); /* udhcpc passes a space-separated list */
		if (parse_ipv4(first, &gw) == 0)
			have_gw = 1;
		else
			err("dhcp-hook: invalid router '%s', ignored", first);
	}
	if (s_dns)
		parse_dns_list(s_dns, dns, &ndns, 0); /* invalid entries dropped */

	if (step(nl_addr_flush(fd, idx, &ip, (unsigned)prefix), "flush addresses", ifn) ||
	    step(nl_addr_add(fd, idx, ip, (unsigned)prefix), "set address", ifn) ||
	    (have_gw && step(nl_route_default(fd, idx, gw), "default route via", ifn)))
		return 1;
	close(fd);

	FILE *f = fopen(RESOLV_WAN ".tmp", "w");
	if (!f)
		return err("%s: %s", RESOLV_WAN, strerror(errno));
	for (int i = 0; i < ndns; i++) {
		char d[INET_ADDRSTRLEN];
		fprintf(f, "nameserver %s\n", inet_ntop(AF_INET, &dns[i], d, sizeof d));
	}
	if (fclose(f) || rename(RESOLV_WAN ".tmp", RESOLV_WAN))
		return err("%s: %s", RESOLV_WAN, strerror(errno));
	return 0;
}

int main(int argc, char **argv)
{
	const char *path = CFG_DEFAULT_PATH, *base = strrchr(argv[0], '/');
	struct cfg c = { 0 };
	struct netcfg n;
	int opt, rc;

	base = base ? base + 1 : argv[0];
	if (!strcmp(base, "vajra-dhcp-hook"))
		return argc == 2 ? dhcp_hook(argv[1]) : err("usage: vajra-dhcp-hook <event>");

	while ((opt = getopt(argc, argv, "f:")) != -1) {
		if (opt != 'f')
			return 2;
		path = optarg;
	}
	if (optind != argc - 1) {
		fprintf(stderr, "usage: vajra-network [-f CONFIG] check|apply|dnsmasq-conf\n");
		return 2;
	}
	const char *cmd = argv[optind];
	if (cfg_load(&c, path))
		return err("%s: %s", path, strerror(errno));
	if (load_netcfg(&c, &n)) {
		cfg_free(&c);
		return 1; /* nothing changed, nothing printed */
	}
	if (!strcmp(cmd, "check"))
		rc = 0;
	else if (!strcmp(cmd, "apply"))
		rc = apply(&n);
	else if (!strcmp(cmd, "dnsmasq-conf")) {
		dnsmasq_conf(&n);
		rc = fflush(stdout) ? 1 : 0;
	} else
		rc = err("unknown command '%s'", cmd);
	cfg_free(&c);
	return rc;
}
