#ifndef VAJRA_SERVICE_H
#define VAJRA_SERVICE_H

#include <sys/types.h>
#include <time.h>

/* Monotonic clock in seconds (immune to wall-clock changes, e.g. NTP). */
time_t mono_now(void);

/* fork + exec argv[0] (absolute path) in a new session with signals unblocked.
 * Returns the child pid, or -1 on fork failure. */
pid_t spawn(char *const argv[]);

void log_status(const char *name, pid_t pid, int status);

/* Load services from `path`: one per line, "<name> <absolute-path> [args...]".
 * '#' starts a comment line. Fields split on whitespace; no quoting, no shell.
 * Returns the number of services loaded. */
int svc_load(const char *path);
void svc_start_all(void);
/* Record that `pid` exited. Returns 1 if it was a service (restart scheduled). */
int svc_reap(pid_t pid, int status);
/* Seconds until the next scheduled restart, or -1 if none. */
long svc_next_timeout(void);
void svc_run_due(void);
/* Stop scheduling restarts (shutdown in progress). */
void svc_stop(void);

#endif
