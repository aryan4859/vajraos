#include <errno.h>
#include <linux/if_link.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "nl.h"

struct req {
	struct nlmsghdr h;
	union {
		struct ifinfomsg ifi;
		struct ifaddrmsg ifa;
		struct rtmsg rt;
	};
	char attrs[256];
};

static void req_init(struct req *r, unsigned short type, unsigned short flags, size_t body)
{
	memset(r, 0, sizeof *r);
	r->h.nlmsg_len = NLMSG_LENGTH(body);
	r->h.nlmsg_type = type;
	r->h.nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK | flags;
}

static struct rtattr *attr(struct req *r, unsigned short type, const void *data, size_t len)
{
	struct rtattr *a = (struct rtattr *)((char *)&r->h + NLMSG_ALIGN(r->h.nlmsg_len));
	a->rta_type = type;
	a->rta_len = RTA_LENGTH(len);
	if (len)
		memcpy(RTA_DATA(a), data, len);
	r->h.nlmsg_len = NLMSG_ALIGN(r->h.nlmsg_len) + RTA_ALIGN(a->rta_len);
	return a;
}

static void attr_nest_end(struct req *r, struct rtattr *nest)
{
	nest->rta_len = (unsigned short)((char *)&r->h + r->h.nlmsg_len - (char *)nest);
}

static unsigned seq;

/* Send one request and wait for its ACK. */
static int talk(int fd, struct req *r)
{
	struct sockaddr_nl sa = { .nl_family = AF_NETLINK };
	char buf[8192];

	r->h.nlmsg_seq = ++seq;
	if (sendto(fd, &r->h, r->h.nlmsg_len, 0, (struct sockaddr *)&sa, sizeof sa) < 0)
		return -errno;
	for (;;) {
		ssize_t n = recv(fd, buf, sizeof buf, 0);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return -errno;
		}
		int len = (int)n;
		for (struct nlmsghdr *m = (struct nlmsghdr *)buf; NLMSG_OK(m, len); m = NLMSG_NEXT(m, len)) {
			if (m->nlmsg_seq != r->h.nlmsg_seq || m->nlmsg_type != NLMSG_ERROR)
				continue;
			return ((struct nlmsgerr *)NLMSG_DATA(m))->error; /* 0 = ACK */
		}
	}
}

int nl_open(void)
{
	int fd = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);
	return fd < 0 ? -errno : fd;
}

int nl_bridge_create(int fd, const char *name)
{
	struct req r;
	req_init(&r, RTM_NEWLINK, NLM_F_CREATE | NLM_F_EXCL, sizeof r.ifi);
	attr(&r, IFLA_IFNAME, name, strlen(name) + 1);
	struct rtattr *li = attr(&r, IFLA_LINKINFO, NULL, 0);
	attr(&r, IFLA_INFO_KIND, "bridge", 6);
	attr_nest_end(&r, li);
	int e = talk(fd, &r);
	return e == -EEXIST ? 0 : e;
}

int nl_set_master(int fd, int ifindex, int master)
{
	struct req r;
	unsigned m = (unsigned)master;
	req_init(&r, RTM_NEWLINK, 0, sizeof r.ifi);
	r.ifi.ifi_index = ifindex;
	attr(&r, IFLA_MASTER, &m, sizeof m);
	return talk(fd, &r);
}

int nl_link_up(int fd, int ifindex)
{
	struct req r;
	req_init(&r, RTM_NEWLINK, 0, sizeof r.ifi);
	r.ifi.ifi_index = ifindex;
	r.ifi.ifi_flags = IFF_UP;
	r.ifi.ifi_change = IFF_UP;
	return talk(fd, &r);
}

int nl_addr_add(int fd, int ifindex, struct in_addr a, unsigned prefix)
{
	struct req r;
	struct in_addr bcast = a;
	if (prefix < 31)
		bcast.s_addr |= htonl(~(prefix ? 0xffffffffu << (32 - prefix) : 0));
	req_init(&r, RTM_NEWADDR, NLM_F_CREATE | NLM_F_REPLACE, sizeof r.ifa);
	r.ifa.ifa_family = AF_INET;
	r.ifa.ifa_prefixlen = (unsigned char)prefix;
	r.ifa.ifa_scope = RT_SCOPE_UNIVERSE;
	r.ifa.ifa_index = (unsigned)ifindex;
	attr(&r, IFA_LOCAL, &a, sizeof a);
	attr(&r, IFA_ADDRESS, &a, sizeof a);
	if (prefix < 31)
		attr(&r, IFA_BROADCAST, &bcast, sizeof bcast);
	return talk(fd, &r);
}

int nl_addr_flush(int fd, int ifindex, const struct in_addr *keep, unsigned keep_prefix)
{
	struct { struct in_addr a; unsigned char prefix; } found[32];
	int nfound = 0, done = 0;
	struct req r;
	struct sockaddr_nl sa = { .nl_family = AF_NETLINK };
	char buf[8192];

	/* 1. Dump the interface's IPv4 addresses. */
	memset(&r, 0, sizeof r);
	r.h.nlmsg_len = NLMSG_LENGTH(sizeof r.ifa);
	r.h.nlmsg_type = RTM_GETADDR;
	r.h.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
	r.h.nlmsg_seq = ++seq;
	r.ifa.ifa_family = AF_INET;
	if (sendto(fd, &r.h, r.h.nlmsg_len, 0, (struct sockaddr *)&sa, sizeof sa) < 0)
		return -errno;
	while (!done) {
		ssize_t n = recv(fd, buf, sizeof buf, 0);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return -errno;
		}
		int len = (int)n;
		for (struct nlmsghdr *m = (struct nlmsghdr *)buf; NLMSG_OK(m, len); m = NLMSG_NEXT(m, len)) {
			if (m->nlmsg_seq != r.h.nlmsg_seq)
				continue;
			if (m->nlmsg_type == NLMSG_DONE) {
				done = 1;
				break;
			}
			if (m->nlmsg_type == NLMSG_ERROR)
				return ((struct nlmsgerr *)NLMSG_DATA(m))->error;
			struct ifaddrmsg *ifa = NLMSG_DATA(m);
			if ((int)ifa->ifa_index != ifindex || nfound == 32)
				continue;
			int alen = (int)IFA_PAYLOAD(m);
			for (struct rtattr *a = IFA_RTA(ifa); RTA_OK(a, alen); a = RTA_NEXT(a, alen))
				if (a->rta_type == IFA_LOCAL) {
					memcpy(&found[nfound].a, RTA_DATA(a), sizeof found[0].a);
					found[nfound++].prefix = ifa->ifa_prefixlen;
				}
		}
	}
	/* 2. Delete them. */
	for (int i = 0; i < nfound; i++) {
		if (keep && found[i].a.s_addr == keep->s_addr && found[i].prefix == keep_prefix)
			continue;
		req_init(&r, RTM_DELADDR, 0, sizeof r.ifa);
		r.ifa.ifa_family = AF_INET;
		r.ifa.ifa_prefixlen = found[i].prefix;
		r.ifa.ifa_index = (unsigned)ifindex;
		attr(&r, IFA_LOCAL, &found[i].a, sizeof found[i].a);
		int e = talk(fd, &r);
		if (e && e != -EADDRNOTAVAIL)
			return e;
	}
	return 0;
}

int nl_route_default(int fd, int ifindex, struct in_addr gw)
{
	struct req r;
	unsigned oif = (unsigned)ifindex;
	req_init(&r, RTM_NEWROUTE, NLM_F_CREATE | NLM_F_REPLACE, sizeof r.rt);
	r.rt.rtm_family = AF_INET;
	r.rt.rtm_table = RT_TABLE_MAIN;
	r.rt.rtm_protocol = RTPROT_STATIC;
	r.rt.rtm_scope = RT_SCOPE_UNIVERSE;
	r.rt.rtm_type = RTN_UNICAST;
	attr(&r, RTA_GATEWAY, &gw, sizeof gw);
	attr(&r, RTA_OIF, &oif, sizeof oif);
	return talk(fd, &r);
}
