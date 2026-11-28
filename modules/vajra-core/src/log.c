#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "log.h"

static int log_fd = -1;

void log_open(void)
{
	log_fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC | O_NOCTTY);
}

void vlog(int prio, const char *fmt, ...)
{
	char buf[256];
	va_list ap;
	int n = snprintf(buf, sizeof buf, "<%d>vajra-init: ", prio);

	va_start(ap, fmt);
	vsnprintf(buf + n, sizeof buf - n, fmt, ap);
	va_end(ap);

	size_t len = strlen(buf);
	if (len == sizeof buf - 1)
		len--; /* truncated: overwrite the last char with the newline */
	buf[len++] = '\n';

	if (log_fd >= 0 && write(log_fd, buf, len) >= 0)
		return;
	/* stderr fallback: drop the "<prio>" kmsg prefix */
	char *msg = strchr(buf, '>') + 1;
	if (write(STDERR_FILENO, msg, len - (size_t)(msg - buf)) < 0)
		return;
}
