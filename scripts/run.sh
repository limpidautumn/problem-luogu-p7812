#!/usr/bin/env bash
set -euo pipefail

algorithm=${1:?usage: ${BASH_SOURCE[0]##*/} <algorithm> <input>}
input=${2:?usage: ${BASH_SOURCE[0]##*/} <algorithm> <input>}
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build=$root/build
out=$build/$algorithm
time_bin="/usr/bin/time"

# Check CMake
command -v cmake >/dev/null 2>&1 || {
	echo 'cmake not found' >&2
	exit 1
}

# Check GNU time
"$time_bin" --version 2>/dev/null | grep -q 'GNU Time' || {
	echo 'GNU time not found' >&2
	exit 1
}

# Compile via CMake
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug
cmake --build "$build" --target "$algorithm" --parallel "$(nproc)"

# Run
"$time_bin" -f "\n---\ntime=%es mem=%MKiB exit=%x" "$out" <"$input"
