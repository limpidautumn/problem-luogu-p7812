#!/usr/bin/env bash
set -euo pipefail

src=${1:?usage: ${BASH_SOURCE[0]##*/} <src> <input>}
input=${2:?usage: ${BASH_SOURCE[0]##*/} <src> <input>}
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
out=$root/build/a.out
time_bin="/usr/bin/time"

# Select compiler
if command -v clang++ >/dev/null 2>&1; then
	cxx=clang++
elif command -v g++ >/dev/null 2>&1; then
	cxx=g++
else
	echo 'no C++ compiler found' >&2
	exit 1
fi

# Check GNU time
"$time_bin" --version 2>/dev/null | grep -q 'GNU Time' || {
	echo 'GNU time not found' >&2
	exit 1
}

# Compile
mkdir -p -- "$(dirname -- "$out")"
"$cxx" -std=c++17 -O2 -g -fno-omit-frame-pointer \
	-pedantic-errors -Wall -Wextra -Werror -pthread -D_GLIBCXX_ASSERTIONS \
	-fsanitize=undefined,address -fno-sanitize-recover=all "$src" -o "$out"

# Run
"$time_bin" -f "\n---\ntime=%es mem=%MKiB exit=%x" "$out" <"$input"
