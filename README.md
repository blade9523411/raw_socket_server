# tcp-server

A concurrent TCP server written in C11 using raw POSIX sockets and a
single-threaded `select()`-based event loop. Built as a portfolio-quality
systems programming project demonstrating low-level Linux networking,
non-blocking I/O, and syscall-level profiling.

## Why this project exists

Most networking tutorials reach for libuv, libevent, or Boost.Asio before
the reader has seen a raw `select()` loop. This project deliberately avoids
every abstraction layer so that socket lifecycle, `fd_set` management, and
syscall overhead are fully visible and measurable.

## Features

- IPv4 TCP server using `socket()`, `bind()`, `listen()`, `accept()`
- Non-blocking I/O via `fcntl(O_NONBLOCK)`
- Single-process, single-thread concurrency with `select()`
- Handles multiple simultaneous clients up to `FD_SETSIZE` (1024)
- PING/PONG protocol; arbitrary data is echoed back
- Clean SIGINT shutdown — drains all client sockets before exit
- Python stress tester (stdlib only): latency percentiles + throughput
- `strace -c` and `perf record` wrapper scripts

## Build

```
make
```

Requires `gcc` and standard POSIX/Linux headers. No external libraries.

## Run

```
./tcp_server <port>
./tcp_server 8080
```

Or:

```
make run PORT=8080
```

## Stress test

```
python3 tests/stress_test.py --host 127.0.0.1 --port 8080 \
    --clients 100 --requests 1000 --message PING
```

Options:

| Flag | Default | Description |
|---|---|---|
| `--host` | `127.0.0.1` | Server address |
| `--port` | *(required)* | Server port |
| `--clients` | `10` | Concurrent client threads |
| `--requests` | `100` | Requests per client |
| `--message` | `PING` | Payload (`PING` expects `PONG\n`; anything else is echoed) |

## strace

```
scripts/run_strace.sh 8080
```

Runs `strace -c` to print a per-syscall summary after the server exits.
Useful for measuring `select()`, `recv()`, and `send()` call counts.

## perf

```
scripts/run_perf.sh 8080
# after Ctrl+C:
perf report
```

Records a call-graph profile. Requires `linux-perf` and
`CONFIG_PERF_EVENTS` in the running kernel.

## Expected local test workflow

```bash
# Terminal 1
make && ./tcp_server 8080

# Terminal 2
python3 tests/stress_test.py --host 127.0.0.1 --port 8080 \
    --clients 10 --requests 100 --message PING
# All 1000 requests should succeed

# Ctrl+C in Terminal 1 — clean shutdown message printed
```

Quick smoke test with netcat:

```bash
echo -n "PING" | nc 127.0.0.1 8080
# → PONG
```

## Benchmark results

Fill in after running the stress test locally:

| Metric | Baseline | Optimized |
|---|---:|---:|
| Avg RTT | TBD | TBD |
| Median RTT | TBD | TBD |
| p95 RTT | TBD | TBD |
| p99 RTT | TBD | TBD |
| Throughput | TBD | TBD |
| Failed requests | TBD | TBD |
| Total syscalls | TBD | TBD |

## Limitations

- `select()` scales to `FD_SETSIZE` (typically 1024) file descriptors.
  Beyond that, `epoll()` is required.
- No request framing — the protocol relies on messages fitting in a single
  `recv()` call. A production server needs a length-prefix or delimiter.
- Single-threaded; CPU-bound workloads would saturate one core.
- No TLS, authentication, or application-layer protocol.

## Next steps

- Replace `select()` with `epoll()` and measure the `strace` delta
- Add a length-prefixed binary framing layer
- Add per-client read buffers for correct stream reassembly
- Benchmark with `wrk` or `hey` for HTTP-shaped traffic
