#!/usr/bin/env bash
set -euo pipefail

src=${1:?usage: ${BASH_SOURCE[0]##*/} <file>}
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
out=$root/build/a.out
checker=$root/scripts/checker.py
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
"$cxx" -O2 -std=c++14 -pedantic-errors -Wall -Wextra -Werror \
	"$src" -o "$out"

# fmt <value> <int_width> <dec_width> [divisor]
# value / divisor; overflow -> ######.
fmt() {
	awk -v x="$1" -v iw="$2" -v d="$3" -v s="${4:-1}" 'BEGIN {
        w = iw + 1 + d
        x = sprintf("%0*.*f", w, d, x / s)
        if (length(x) > w) print "######"
        else print x
    }'
}

tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT

total=0
for i in {1..10}; do
	input=$root/data/in/$i.in
	scoring=$root/data/scoring/$i.out
	t=0 m=0

	if ! "$time_bin" -f '%e %M' -o "$tmp/stat" "$out" <"$input" >"$tmp/output"; then
		printf 'Test #%02d: Runtime error.\n' "$i"
		continue
	fi

	read -r t m <"$tmp/stat" || true

	if ! python3 "$checker" "$input" "$tmp/output" "$scoring" >"$tmp/eval" 2>"$tmp/err" || ! read -r value score <"$tmp/eval"; then
		{
			printf 'Test #%02d: checker error:\n' "$i"
			cat -- "$tmp/err"
		} >&2
		continue
	fi

	printf 'Test #%02d: %02d/10  time=%ss  mem=%sMiB  value=%d\n' \
		"$i" "$score" "$(fmt "$t" 2 3)" "$(fmt "$m" 3 2 1024)" "$value"
	total=$((total + score))
done

echo "Total score: $total/100"
