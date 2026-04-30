#!/bin/bash
set -e

if [ -z "$1" ]; then
    echo "Usage: $0 <port>"
    echo "Example: $0 8080"
    exit 1
fi

PORT="$1"
BINARY="$(dirname "$0")/../tcp_server"

if [ ! -x "$BINARY" ]; then
    echo "Error: $BINARY not found. Run 'make' first."
    exit 1
fi

echo "Running: perf record -g $BINARY $PORT"
echo "After the server exits, run: perf report"
exec perf record -g "$BINARY" "$PORT"
