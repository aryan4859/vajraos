# vajra-core: `vajra-init` (PID 1)

VAJRA's init process. Written in C11, no dependencies beyond libc (musl).

| Stage | What it does |
|---|---|
| Boot | Mounts `/proc`, `/sys`, `/dev` (devtmpfs), `/tmp` (tmpfs, capped at 25% of RAM). Sets the hostname from `/etc/vajra/hostname` (default `vajra`). Runs `/etc/vajra/rc.boot` (60 s timeout). |
| Run | Starts every service in `/etc/vajra/services` and restarts any that exit. Restart delay is 1, 2, 4 … 60 s, and resets to 1 s once a service has run for 5 s. Reaps orphaned processes. |
| Shutdown | `SIGTERM` = reboot, `SIGUSR1` = halt, `SIGUSR2` = poweroff. Runs `/etc/vajra/rc.shutdown` (10 s timeout), sends TERM to all processes and then KILL after 3 s, syncs, remounts `/` read-only, calls `reboot(2)`. |

`/etc/vajra/services` format, one service per line:

```
# name   absolute-path [args...]
dropbear /usr/sbin/dropbear -F -R
```

There is no shell, no quoting and no `PATH` lookup. Lines that are invalid are logged and skipped.

Logs go to `/dev/kmsg` (read with `dmesg`), or to stderr when `/dev/kmsg` is unavailable. Signals are handled synchronously with `sigtimedwait()`; there are no async signal handlers.

Build and test:

```
make CC=musl-gcc               # host build
make CC=mips-linux-musl-gcc    # target build, once the Phase 2 toolchain exists
tests/vajra-core/test-init.sh  # runs it as real PID 1 in a container
```
