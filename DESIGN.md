# Design Notes

## Language and dependency choices

**Why C?**
C gives direct access to POSIX syscalls with no runtime overhead or
abstraction penalty. Every `socket()`, `recv()`, and `select()` call maps
1:1 to a kernel syscall, which makes profiling with `strace` and `perf`
straightforward to interpret.

**Why raw POSIX sockets?**
Frameworks like libevent, libuv, and Boost.Asio hide the `fd_set` rebuild
loop, the `EAGAIN` handling, and the `accept()`-until-`EAGAIN` drain
pattern. Implementing these manually makes the mechanics legible and
interview-defensible.

**Why non-blocking I/O?**
A blocking `recv()` would stall the event loop for the duration of one
client's read, starving every other connected client. Setting sockets to
`O_NONBLOCK` via `fcntl()` ensures `recv()` and `send()` return
immediately with `EAGAIN` when no data is available, keeping the loop
responsive.

**Why `select()`?**
`select()` is the original POSIX multiplexer. It has known limitations
(linear fd scan, `FD_SETSIZE` cap) that make an `epoll()` comparison
concrete and measurable — the primary teaching goal of this project.

---

## Server lifecycle

1. Parse port from `argv[1]`.
2. Register `SIGINT` handler to set the global `g_running` flag to 0.
3. Call `server_init()`: `socket()` → `setsockopt(SO_REUSEADDR)` →
   `bind()` → `listen(BACKLOG=128)` → `fcntl(O_NONBLOCK)`.
4. Enter `server_run()` event loop.
5. On `g_running = 0`, exit loop and call `server_shutdown()`:
   close all active client fds, close the listening fd.

## Client lifecycle

1. `accept()` returns a new fd when the listening socket is readable.
2. `fcntl(O_NONBLOCK)` is set on the new fd immediately.
3. `client_add()` stores the fd in `clients[fd]` (fd-indexed array) and
   updates `max_fd`.
4. On each iteration the client fd is included in the `readfds` set.
5. When `recv()` returns 0 (EOF) or a fatal error, `client_remove()`
   calls `close(fd)` and marks the slot inactive.

## `fd_set` management

The `fd_set` is rebuilt from scratch on every `select()` iteration.
This is intentional: a stale set would include removed fds and miss
newly added ones. The cost is O(max_fd) bit-clears per loop iteration —
visible in `strace -c` output as `select()` call overhead.

`max_fd` is maintained explicitly. When a client with the current `max_fd`
is removed, the server walks downward to find the new maximum, stopping at
`listen_fd` as the floor.

## Connection acceptance path

After `select()` reports the listening socket readable, `accept()` is
called in a tight loop until it returns `EAGAIN`/`EWOULDBLOCK`. This
drains the kernel accept queue in a single event-loop iteration, avoiding
the case where one `accept()` per iteration causes accept-queue buildup
under high connection rate.

## Request handling path

```
recv() returns n bytes
  n == 0          → EOF, remove client
  n < 0, EAGAIN   → no data yet, continue
  n < 0, other    → error, remove client
  n > 0, "PING"*  → send "PONG\n"
  n > 0, other    → echo n bytes back
```

\* Matched by checking the first 4 bytes equal `PING` and that byte 5 is
absent, `\n`, or `\r`.

## Disconnect handling

`client_remove()` is the single path for all disconnect cases (EOF, recv
error, send error). It calls `close(fd)`, zeroes the slot, and
recalculates `max_fd`. Centralizing this avoids double-close bugs.

## Error handling

- Setup errors (`socket`, `bind`, `listen`) are fatal — the server prints
  the error and exits.
- Per-client errors (`recv`, `send`) remove the offending client and
  continue the loop; one bad client does not crash the server.
- `EINTR` from `select()` is handled by continuing the loop — this is the
  signal-safe way to handle `SIGINT` without races.

## Profiling strategy

**`strace -c`** (`scripts/run_strace.sh`): Counts syscalls by type. The
expected hot syscalls are `select`, `recv`/`recvfrom`, `send`/`sendto`.
A high `select` call count relative to `recv` indicates an idle server
spinning; this should flip under load.

**`perf record -g`** (`scripts/run_perf.sh`): Samples the call graph.
Under load, `server_run` → `select` → `handle_client` → `recv`/`send`
should dominate. The `-g` flag captures the full stack so hot paths in
the kernel are visible.

## Limitations of `select()`

- **`FD_SETSIZE`**: The `fd_set` bitmap is fixed at 1024 bits on most
  Linux systems. Fds above 1023 cause undefined behaviour.
- **O(n) scan**: The kernel iterates every fd from 0 to `max_fd` on each
  call, regardless of how many are actually ready.
- **Set copy overhead**: The entire `fd_set` is copied into the kernel on
  every call.
- **No edge information**: `select()` reports which fds are ready but not
  how many bytes are available or why they became ready.

## Future `epoll()` comparison

Replacing `select()` with `epoll()` eliminates the O(n) scan and the
`FD_SETSIZE` limit. The expected observable change in `strace -c` output:
fewer total syscalls (no `select` loop overhead), replaced by `epoll_wait`
calls that only return fds with events. The `perf` flamegraph would show
the kernel side shrinking proportionally. This delta is the concrete
measurement this project is designed to enable.
