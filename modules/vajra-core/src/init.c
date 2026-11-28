/*
 * vajra-init — VAJRA Core PID 1.
 *
 * Boot:     mount kernel filesystems, set hostname, run /etc/vajra/rc.boot,
 *           start the services listed in /etc/vajra/services.
 * Run:      restart services that exit (exponential backoff), reap orphans.
 * Shutdown: SIGTERM = reboot, SIGUSR1 = halt, SIGUSR2 = poweroff.
 *           Runs /etc/vajra/rc.shutdown, then TERM/KILL everything, sync,
 *           remount / read-only and call reboot(2).
 *
 * All signals are handled synchronously with sigtimedwait(): no async handlers.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "log.h"
#include "service.h"

#define ETC "/etc/vajra/"
#define BOOT_TIMEOUT 60
#define SHUTDOWN_TIMEOUT 10
#define TERM_GRACE 3

static void early_mounts(void)
{
	static const struct {
		const char *src, *dst, *type;
		unsigned long flags;
		const char *data;
	} m[] = {
		{ "proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL },
		{ "sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL },
		{ "devtmpfs", "/dev", "devtmpfs", MS_NOSUID, "mode=0755" },
		/* 32 MB RAM: cap /tmp so a runaway writer cannot exhaust memory. */
		{ "tmpfs", "/tmp", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777,size=25%" },
	};

	for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) {
		mkdir(m[i].dst, 0755);
		if (mount(m[i].src, m[i].dst, m[i].type, m[i].flags, m[i].data) && errno != EBUSY)
			vlog(LOG_WARNING, "mount %s: %s", m[i].dst, strerror(errno));
	}
}

static void setup_console(void)
{
	int fd = open("/dev/console", O_RDWR | O_NOCTTY);
	if (fd < 0)
		return; /* keep inherited stdio */
	dup2(fd, 0);
	dup2(fd, 1);
	dup2(fd, 2);
	if (fd > 2)
		close(fd);
}

static int valid_hostname(const char *s)
{
	size_t n = strlen(s);
	if (n == 0 || n > 63 || s[0] == '-' || s[n - 1] == '-')
		return 0;
	for (; *s; s++)
		if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '-'))
			return 0;
	return 1;
}

static void set_hostname(void)
{
	char name[64] = "vajra";
	FILE *f = fopen(ETC "hostname", "re");

	if (f) {
		char buf[64];
		if (fgets(buf, sizeof buf, f)) {
			buf[strcspn(buf, "\r\n")] = '\0';
			if (valid_hostname(buf))
				strcpy(name, buf);
			else
				vlog(LOG_WARNING, "invalid hostname in " ETC "hostname, using '%s'", name);
		}
		fclose(f);
	}
	vlog(LOG_INFO, "hostname: %s", name);
	if (sethostname(name, strlen(name)))
		vlog(LOG_WARNING, "sethostname: %s", strerror(errno));
}

/* Reap children until `pid` exits (pid -1: until no children remain) or
 * `timeout` seconds pass. Services and orphans reaped meanwhile are recorded.
 * Returns 1 when done (target status stored in *status), 0 on timeout. */
static int reap_until(pid_t pid, int timeout, int *status)
{
	sigset_t chld;
	time_t deadline = mono_now() + timeout;

	sigemptyset(&chld);
	sigaddset(&chld, SIGCHLD);
	for (;;) {
		int st;
		pid_t r;
		while ((r = waitpid(-1, &st, WNOHANG)) > 0) {
			if (r == pid) {
				if (status)
					*status = st;
				return 1;
			}
			svc_reap(r, st);
		}
		if (r < 0 && errno == ECHILD)
			return 1;
		time_t left = deadline - mono_now();
		if (left <= 0)
			return 0;
		struct timespec ts = { left, 0 };
		sigtimedwait(&chld, NULL, &ts);
	}
}

static void run_script(const char *path, int timeout)
{
	char *argv[] = { (char *)path, NULL };
	int st;

	if (access(path, X_OK))
		return;
	pid_t pid = spawn(argv);
	if (pid < 0)
		return;
	if (reap_until(pid, timeout, &st)) {
		log_status(path, pid, st);
		return;
	}
	vlog(LOG_ERR, "%s: timed out after %d s, killing", path, timeout);
	kill(-pid, SIGKILL);
	reap_until(pid, 1, NULL);
}

/* Supervise until a shutdown signal arrives; returns the reboot(2) command. */
static int supervise(const sigset_t *set)
{
	for (;;) {
		int st;
		pid_t r;
		while ((r = waitpid(-1, &st, WNOHANG)) > 0)
			svc_reap(r, st);
		svc_run_due();

		long t = svc_next_timeout();
		struct timespec ts = { t < 0 ? 3600 : t, 0 };
		switch (sigtimedwait(set, NULL, &ts)) {
		case SIGTERM: return RB_AUTOBOOT;
		case SIGUSR1: return RB_HALT_SYSTEM;
		case SIGUSR2: return RB_POWER_OFF;
		}
	}
}

static void shutdown_system(int cmd)
{
	const char *what = cmd == RB_AUTOBOOT ? "reboot" : cmd == RB_POWER_OFF ? "poweroff" : "halt";

	vlog(LOG_INFO, "shutting down (%s)", what);
	svc_stop();
	run_script(ETC "rc.shutdown", SHUTDOWN_TIMEOUT);
	kill(-1, SIGTERM);
	if (!reap_until(-1, TERM_GRACE, NULL)) {
		vlog(LOG_WARNING, "processes still running, sending SIGKILL");
		kill(-1, SIGKILL);
		reap_until(-1, 1, NULL);
	}
	sync();
	if (mount(NULL, "/", NULL, MS_REMOUNT | MS_RDONLY, NULL))
		vlog(LOG_WARNING, "remount / read-only: %s", strerror(errno));
	reboot(cmd);
	/* Only reached where reboot() is not permitted, e.g. in a container PID namespace. */
	vlog(LOG_ERR, "reboot: %s", strerror(errno));
	_exit(0);
}

int main(void)
{
	sigset_t set;

	/* Refuse to run elsewhere: shutdown does kill(-1), which would hit every process of the user. */
	if (getpid() != 1) {
		vlog(LOG_ERR, "must run as PID 1");
		return 1;
	}
	sigemptyset(&set);
	sigaddset(&set, SIGCHLD);
	sigaddset(&set, SIGTERM);
	sigaddset(&set, SIGUSR1);
	sigaddset(&set, SIGUSR2);
	sigprocmask(SIG_BLOCK, &set, NULL);

	early_mounts();
	setup_console();
	log_open();
	vlog(LOG_INFO, "VAJRA init starting");
	set_hostname();
	run_script(ETC "rc.boot", BOOT_TIMEOUT);
	svc_load(ETC "services");
	svc_start_all();
	shutdown_system(supervise(&set));
	return 0;
}
