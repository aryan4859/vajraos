#ifndef VAJRA_LOG_H
#define VAJRA_LOG_H

#include <syslog.h> /* LOG_ERR, LOG_WARNING, LOG_INFO */

/* Open /dev/kmsg. Until it opens (or if it never does), messages go to stderr. */
void log_open(void);
void vlog(int prio, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

#endif
