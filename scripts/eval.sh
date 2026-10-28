#!/usr/bin/env bash
set -euo pipefail

algorithm=${1:?usage: ${BASH_SOURCE[0]##*/} <algorithm>}
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build=$root/build
bin=$build/$algorithm
out=$root/data/out
checker=$root/scripts/checker.py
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
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --target "$algorithm" --parallel "$(nproc)"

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

rm -rf -- "$out"
mkdir -p -- "$out"

total=0
for i in {1..10}; do
	input=$root/data/in/$i.in
	scoring=$root/data/scoring/$i.out
	t=0 m=0

	if ! "$time_bin" -f '%e %M' -o "$tmp/stat" "$bin" <"$input" >"$out/$i.out"; then
		printf 'Test #%02d: Runtime error.\n' "$i"
		continue
	fi

	read -r t m <"$tmp/stat" || true

	if ! python3 "$checker" "$input" "$out/$i.out" "$scoring" >"$tmp/eval" 2>"$tmp/err" || ! read -r value score <"$tmp/eval"; then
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
