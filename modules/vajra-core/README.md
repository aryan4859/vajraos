# vajra-core

Two programs:
- `vajra-init`: the PID 1 init process, described below.
- `vajra-config`: the configuration store, described at the end.

## `vajra-init` (PID 1)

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

## `vajra-config` (configuration store)

`/etc/vajra/config` holds `key=value` lines.
- **Keys:** dot-separated `[a-z0-9_]` segments, up to 63 chars, e.g. `network.lan.device`.
- **Values:** printable ASCII, up to 255 chars.
- **Saving:** atomic (temp file, `fsync`, `rename`, `fsync` of the directory), mode `0600`.
- **Loading:** corrupt lines are skipped with a warning; if a key appears twice, the last one wins.

```
vajra-config [-f FILE] show | get KEY | set KEY VALUE | unset KEY
# exit: 0 ok, 1 not found, 2 invalid, 3 I/O error
```

Other modules link `src/config.c` directly (see `modules/vajra-firewall/Makefile`).

## Build and test

```
make CC=musl-gcc               # host build
make CC=mips-linux-musl-gcc    # target build, once the Phase 2 toolchain exists
tests/vajra-core/test-init.sh    # runs vajra-init as real PID 1 in a container
tests/vajra-core/test-config.sh  # vajra-config store and CLI
```
