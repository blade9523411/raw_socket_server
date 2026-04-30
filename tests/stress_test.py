#!/usr/bin/env python3
"""TCP server stress test — stdlib only."""

import argparse
import socket
import statistics
import time
from concurrent.futures import ThreadPoolExecutor, as_completed


def run_client(host, port, num_requests, message):
    payload  = message.encode()
    expected = b"PONG\n" if message == "PING" else payload

    latencies = []
    errors    = 0

    try:
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.settimeout(10.0)
        sock.connect((host, port))
    except OSError as exc:
        return latencies, num_requests  # all requests failed

    try:
        for _ in range(num_requests):
            t0 = time.perf_counter()
            try:
                sock.sendall(payload)
                data = b""
                while len(data) < len(expected):
                    chunk = sock.recv(4096)
                    if not chunk:
                        raise ConnectionError("server closed connection")
                    data += chunk
                t1 = time.perf_counter()
                if data == expected:
                    latencies.append((t1 - t0) * 1000.0)
                else:
                    errors += 1
            except (socket.timeout, ConnectionError, OSError):
                errors += 1
                break
    finally:
        sock.close()

    return latencies, errors


def percentile(sorted_data, p):
    if not sorted_data:
        return 0.0
    idx = min(int(len(sorted_data) * p / 100.0), len(sorted_data) - 1)
    return sorted_data[idx]


def main():
    parser = argparse.ArgumentParser(description="Stress test for tcp_server")
    parser.add_argument("--host",     default="127.0.0.1",  help="Server host")
    parser.add_argument("--port",     type=int, required=True, help="Server port")
    parser.add_argument("--clients",  type=int, default=10,    help="Concurrent clients")
    parser.add_argument("--requests", type=int, default=100,   help="Requests per client")
    parser.add_argument("--message",  default="PING",          help="Message to send")
    args = parser.parse_args()

    total_expected = args.clients * args.requests
    print(f"Target   : {args.host}:{args.port}")
    print(f"Clients  : {args.clients}")
    print(f"Requests : {args.requests} per client  ({total_expected} total)")
    print(f"Message  : {args.message!r}")
    print()

    all_latencies = []
    total_errors  = 0

    wall_start = time.perf_counter()

    with ThreadPoolExecutor(max_workers=args.clients) as pool:
        futures = [
            pool.submit(run_client, args.host, args.port,
                        args.requests, args.message)
            for _ in range(args.clients)
        ]
        for fut in as_completed(futures):
            latencies, errors = fut.result()
            all_latencies.extend(latencies)
            total_errors += errors

    wall_elapsed = time.perf_counter() - wall_start

    successful = len(all_latencies)
    failed     = total_errors

    print(f"Total requests   : {total_expected}")
    print(f"Successful       : {successful}")
    print(f"Failed           : {failed}")

    if all_latencies:
        all_latencies.sort()
        avg  = statistics.mean(all_latencies)
        med  = statistics.median(all_latencies)
        p95  = percentile(all_latencies, 95)
        p99  = percentile(all_latencies, 99)
        tput = successful / wall_elapsed if wall_elapsed > 0 else 0.0

        print()
        print(f"Avg RTT          : {avg:.3f} ms")
        print(f"Median RTT       : {med:.3f} ms")
        print(f"p95 RTT          : {p95:.3f} ms")
        print(f"p99 RTT          : {p99:.3f} ms")
        print(f"Throughput       : {tput:.1f} req/s")
    else:
        print("\nNo successful responses — is the server running?")


if __name__ == "__main__":
    main()
