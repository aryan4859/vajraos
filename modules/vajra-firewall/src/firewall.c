/*
 * vajra-firewall — generate the IPv4 netfilter ruleset (iptables-restore format)
 * from the VAJRA configuration.
 *
 *   vajra-firewall [-f CONFIG]          # ruleset on stdout; apply with iptables-restore
 *
 * Policy: default-deny inbound and forwarded traffic, stateful, NAT on WAN.
 * Fail closed: if any config entry is invalid, nothing is printed and the
 * exit status is 1, so a broken config can never produce a half-open ruleset.
 *
 * Config keys:
 *   network.lan.device        LAN interface (default br-lan)
 *   network.wan.device        WAN interface (default eth0)
 *   firewall.wan_ping         1 = answer ICMP echo on WAN (rate limited), default 0
 *   firewall.forward.<name>   port forward: <tcp|udp>,<wan-port>,<lan-ipv4>,<lan-port>
 *   firewall.block.<name>     block a LAN device from the internet by MAC address
 */
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../vajra-core/src/config.h"
#include "../../vajra-core/src/validate.h"

#define FWD_PREFIX "firewall.forward."
#define BLOCK_PREFIX "firewall.block."

struct forward {
	const char *name;
	char proto[4];
	unsigned wan_port, lan_port;
	char ip[INET_ADDRSTRLEN];
};

/* "<tcp|udp>,<wan-port>,<lan-ipv4>,<lan-port>" */
static int parse_forward(const char *name, const char *value, struct forward *f)
{
	char buf[256], *save, *field[4];
	int n = 0;
	struct in_addr a;

	snprintf(buf, sizeof buf, "%s", value);
	for (char *tok = strtok_r(buf, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
		if (n == 4)
			return -1;
		field[n++] = tok;
	}
	if (n != 4 || (strcmp(field[0], "tcp") && strcmp(field[0], "udp")))
		return -1;
	if (parse_uint(field[1], 1, 65535, &f->wan_port) || parse_uint(field[3], 1, 65535, &f->lan_port))
		return -1;
	/* Canonical dotted-quad only: no hostnames, no shell or rule metacharacters. */
	if (parse_ipv4(field[2], &a))
		return -1;
	f->name = name;
	strcpy(f->proto, field[0]);
	inet_ntop(AF_INET, &a, f->ip, sizeof f->ip);
	return 0;
}

static const char *get_or(const struct cfg *c, const char *key, const char *def)
{
	const char *v = cfg_get(c, key);
	return v ? v : def;
}

int main(int argc, char **argv)
{
	const char *path = CFG_DEFAULT_PATH;
	struct cfg c = { 0 };
	int opt, bad = 0;

	while ((opt = getopt(argc, argv, "f:")) != -1) {
		if (opt != 'f') {
			fprintf(stderr, "usage: vajra-firewall [-f CONFIG]\n");
			return 2;
		}
		path = optarg;
	}
	if (cfg_load(&c, path)) {
		perror(path);
		return 1;
	}

	const char *lan = get_or(&c, "network.lan.device", "br-lan");
	const char *wan = get_or(&c, "network.wan.device", "eth0");
	const char *ping = get_or(&c, "firewall.wan_ping", "0");
	if (!valid_ifname(lan) || !valid_ifname(wan) || !strcmp(lan, wan)) {
		fprintf(stderr, "vajra-firewall: invalid or identical LAN/WAN device names\n");
		bad = 1;
	}
	if (strcmp(ping, "0") && strcmp(ping, "1")) {
		fprintf(stderr, "vajra-firewall: firewall.wan_ping must be 0 or 1\n");
		bad = 1;
	}

	struct forward *fw = calloc(c.n ? c.n : 1, sizeof *fw);
	size_t nfw = 0;
	if (!fw)
		return 1;
	for (size_t i = 0; i < c.n; i++) {
		if (strncmp(c.e[i].key, FWD_PREFIX, strlen(FWD_PREFIX)))
			continue;
		if (parse_forward(c.e[i].key + strlen(FWD_PREFIX), c.e[i].value, &fw[nfw])) {
			fprintf(stderr, "vajra-firewall: %s: expected <tcp|udp>,<wan-port>,<lan-ipv4>,<lan-port>\n", c.e[i].key);
			bad = 1;
			continue;
		}
		for (size_t j = 0; j < nfw; j++)
			if (fw[j].wan_port == fw[nfw].wan_port && !strcmp(fw[j].proto, fw[nfw].proto)) {
				fprintf(stderr, "vajra-firewall: %s: %s port %u already forwarded\n",
					c.e[i].key, fw[nfw].proto, fw[nfw].wan_port);
				bad = 1;
			}
		nfw++;
	}

	char (*macs)[18] = calloc(c.n ? c.n : 1, sizeof *macs);
	size_t nmac = 0;
	if (!macs)
		return 1;
	for (size_t i = 0; i < c.n; i++) {
		if (strncmp(c.e[i].key, BLOCK_PREFIX, strlen(BLOCK_PREFIX)))
			continue;
		if (parse_mac(c.e[i].value, macs[nmac])) {
			fprintf(stderr, "vajra-firewall: %s: expected a MAC address aa:bb:cc:dd:ee:ff\n", c.e[i].key);
			bad = 1;
			continue;
		}
		nmac++;
	}
	if (bad)
		return 1; /* fail closed: print nothing */

	printf("*filter\n"
	       ":INPUT DROP [0:0]\n"
	       ":FORWARD DROP [0:0]\n"
	       ":OUTPUT ACCEPT [0:0]\n"
	       "-A INPUT -i lo -j ACCEPT\n"
	       "-A INPUT -m conntrack --ctstate INVALID -j DROP\n"
	       "-A INPUT -m conntrack --ctstate RELATED,ESTABLISHED -j ACCEPT\n"
	       "-A INPUT -i %s -j ACCEPT\n"
	       "-A INPUT -i %s -p udp --sport 67 --dport 68 -j ACCEPT\n", lan, wan);
	if (!strcmp(ping, "1"))
		printf("-A INPUT -i %s -p icmp --icmp-type echo-request -m limit --limit 5/second -j ACCEPT\n", wan);
	printf("-A FORWARD -m conntrack --ctstate INVALID -j DROP\n");
	/* Before ESTABLISHED so a newly blocked device loses existing connections too. */
	for (size_t i = 0; i < nmac; i++)
		printf("-A FORWARD -i %s -m mac --mac-source %s -j DROP\n", lan, macs[i]);
	printf("-A FORWARD -m conntrack --ctstate RELATED,ESTABLISHED -j ACCEPT\n"
	       "-A FORWARD -i %s -o %s -j ACCEPT\n", lan, wan);
	for (size_t i = 0; i < nfw; i++)
		printf("-A FORWARD -i %s -o %s -p %s -d %s --dport %u -m conntrack --ctstate DNAT -j ACCEPT\n",
		       wan, lan, fw[i].proto, fw[i].ip, fw[i].lan_port);
	printf("COMMIT\n"
	       "*nat\n"
	       ":PREROUTING ACCEPT [0:0]\n"
	       ":INPUT ACCEPT [0:0]\n"
	       ":OUTPUT ACCEPT [0:0]\n"
	       ":POSTROUTING ACCEPT [0:0]\n");
	for (size_t i = 0; i < nfw; i++)
		printf("-A PREROUTING -i %s -p %s --dport %u -j DNAT --to-destination %s:%u\n",
		       wan, fw[i].proto, fw[i].wan_port, fw[i].ip, fw[i].lan_port);
	printf("-A POSTROUTING -o %s -j MASQUERADE\n"
	       "COMMIT\n", wan);

	free(fw);
	free(macs);
	cfg_free(&c);
	return fflush(stdout) ? 1 : 0;
}
