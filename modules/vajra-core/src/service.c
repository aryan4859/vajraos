#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "log.h"
#include "service.h"

#define SVC_MAX 32
#define SVC_MAXARGS 16
#define SVC_LINE 256
#define SVC_STABLE_SECS 5 /* ran at least this long: reset backoff */
#define SVC_MAX_DELAY 60

struct service {
	char name[32];
	char cmd[SVC_LINE]; /* tokenised in place; argv points into it */
	char *argv[SVC_MAXARGS];
	pid_t pid;          /* 0 when not running */
	time_t started;
	time_t restart_at;  /* 0 when no restart is scheduled */
	unsigned delay;     /* next restart delay in seconds */
};

static struct service svcs[SVC_MAX];
static int nsvcs;
static int stopping;

time_t mono_now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec;
}

pid_t spawn(char *const argv[])
{
	pid_t pid = fork();
	if (pid == 0) {
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL); /* PID 1 blocks signals; children must not inherit that */
		setsid();
		execv(argv[0], argv);
		vlog(LOG_ERR, "exec %s: %s", argv[0], strerror(errno));
		_exit(127);
	}
	if (pid < 0)
		vlog(LOG_ERR, "fork: %s", strerror(errno));
	return pid;
}

void log_status(const char *name, pid_t pid, int st)
{
	if (WIFEXITED(st))
		vlog(LOG_INFO, "%s (pid %d) exited with status %d", name, (int)pid, WEXITSTATUS(st));
	else if (WIFSIGNALED(st))
		vlog(LOG_INFO, "%s (pid %d) killed by signal %d", name, (int)pid, WTERMSIG(st));
}

int svc_load(const char *path)
{
	FILE *f = fopen(path, "re");
	char line[SVC_LINE];
	int lineno = 0;

	if (!f) {
		vlog(LOG_WARNING, "%s: %s", path, strerror(errno));
		return 0;
	}
	while (fgets(line, sizeof line, f)) {
		lineno++;
		if (!strchr(line, '\n') && !feof(f)) {
			vlog(LOG_WARNING, "%s line %d: too long, skipped", path, lineno);
			int c;
			while ((c = fgetc(f)) != '\n' && c != EOF)
				;
			continue;
		}
		if (nsvcs == SVC_MAX) {
			vlog(LOG_WARNING, "%s: more than %d services, rest ignored", path, SVC_MAX);
			break;
		}
		struct service *s = &svcs[nsvcs];
		char *save, *tok;
		int argc = 0;

		memcpy(s->cmd, line, strlen(line) + 1);
		tok = strtok_r(s->cmd, " \t\r\n", &save);
		if (!tok || tok[0] == '#')
			continue;
		if (strlen(tok) >= sizeof s->name) {
			vlog(LOG_WARNING, "%s line %d: name too long", path, lineno);
			continue;
		}
		strcpy(s->name, tok);
		while ((tok = strtok_r(NULL, " \t\r\n", &save)) && argc < SVC_MAXARGS - 1)
			s->argv[argc++] = tok;
		if (tok) {
			vlog(LOG_WARNING, "%s line %d: more than %d arguments", path, lineno, SVC_MAXARGS - 1);
			continue;
		}
		s->argv[argc] = NULL;
		/* No PATH search: what runs is exactly what the config names. */
		if (argc == 0 || s->argv[0][0] != '/') {
			vlog(LOG_WARNING, "%s line %d: command must be an absolute path", path, lineno);
			continue;
		}
		s->pid = 0;
		s->restart_at = 0;
		s->delay = 1;
		nsvcs++;
	}
	fclose(f);
	return nsvcs;
}

static void svc_start(struct service *s)
{
	pid_t pid = spawn(s->argv);
	s->restart_at = 0;
	if (pid < 0) {
		s->restart_at = mono_now() + s->delay;
		return;
	}
	s->pid = pid;
	s->started = mono_now();
	vlog(LOG_INFO, "started %s (pid %d)", s->name, (int)pid);
}

void svc_start_all(void)
{
	for (int i = 0; i < nsvcs; i++)
		svc_start(&svcs[i]);
}

int svc_reap(pid_t pid, int status)
{
	for (int i = 0; i < nsvcs; i++) {
		struct service *s = &svcs[i];
		if (s->pid != pid)
			continue;
		log_status(s->name, pid, status);
		s->pid = 0;
		if (stopping)
			return 1;
		time_t now = mono_now();
		if (now - s->started >= SVC_STABLE_SECS)
			s->delay = 1;
		s->restart_at = now + s->delay;
		vlog(LOG_INFO, "restarting %s in %u s", s->name, s->delay);
		s->delay = s->delay * 2 > SVC_MAX_DELAY ? SVC_MAX_DELAY : s->delay * 2;
		return 1;
	}
	return 0; /* orphan re-parented to PID 1: reaped, nothing to do */
}

long svc_next_timeout(void)
{
	long best = -1;
	time_t now = mono_now();
	for (int i = 0; i < nsvcs; i++) {
		if (!svcs[i].restart_at)
			continue;
		long t = svcs[i].restart_at - now;
		if (t < 0)
			t = 0;
		if (best < 0 || t < best)
			best = t;
	}
	return best;
}

void svc_run_due(void)
{
	time_t now = mono_now();
	if (stopping)
		return;
	for (int i = 0; i < nsvcs; i++)
		if (svcs[i].restart_at && svcs[i].restart_at <= now)
			svc_start(&svcs[i]);
}

void svc_stop(void)
{
	stopping = 1;
}
