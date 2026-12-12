#!/bin/sh
# Verifies the float engine's power-of-ten table (docs/float.md F2.4) in POSIX sh + awk + bc, independently of
# gen-pow10.sh: it reads the table out of the C and checks each entry by inequalities, not by regenerating it.
#   sh tools/float/verify-pow10.sh [FILE]     (default runtime/bayan-rt.c)
# Entries: the rows are p = BYN_POW10_MIN..BYN_POW10_MAX in order, and for each, with pm = pmHi * 2^64 - pmLo and the
# row's comment `1e<p> * 2^<be>`: 2^127 <= pm < 2^128 and pm - 1 < 10^p * 2^be <= pm (pm is the ceiling).
# Proof condition (the fp-proof post's modmin search over every input x): not yet built; it prints so and does not
# fail. Exit 0 when every entry holds, 1 naming the first that does not, 2 when the table cannot be read.
set -eu
LC_ALL=C; export LC_ALL
root="$(cd "$(dirname "$0")/../.." && pwd)"
f="${1:-$root/runtime/bayan-rt.c}"
rows="${TMPDIR:-/tmp}/verify-pow10.$$"; trap 'rm -f "$rows"' EXIT
min=$(sed -n 's/^#define BYN_POW10_MIN (\(-*[0-9]*\))$/\1/p' "$f")
max=$(sed -n 's/^#define BYN_POW10_MAX \(-*[0-9]*\)$/\1/p' "$f")
[ -n "$min" ] && [ -n "$max" ] || { echo "verify-pow10: no BYN_POW10_MIN/MAX in $f" >&2; exit 2; }
awk '/^\/\* BYN_POW10 begin/ { on = 1; next } /^\/\* BYN_POW10 end/ { on = 0 }
  on && /^    \{0x/ { gsub(/[{},*\/]/, " "); sub(/1e/, "", $3); sub(/2\^/, "", $4)
    print toupper(substr($1, 3)), toupper(substr($2, 3)), $3, $4 }' "$f" > "$rows"
n=$(wc -l < "$rows" | tr -d ' ')
[ "$n" -eq $((max - min + 1)) ] || { echo "verify-pow10: $n rows, want $((max - min + 1)) for [$min, $max]" >&2; exit 1; }
# One bc block per row: the hex words read under ibase 16, then back to decimal (A) for the checks.
bad=$(awk -v min="$min" '{
  printf "ibase = 16; h = %s; l = %s; ibase = A\n", $1, $2
  printf "p = %s; be = %s; pm = h * 2^64 - l\n", $3, $4
  printf "if (p != %d) print \"row %d: p is \", p, \"\\n\"\n", min + NR - 1, NR
  print "if (pm < 2^127 || pm >= 2^128) print \"1e\", p, \": pm outside [2^127, 2^128)\\n\""
  print "if (p >= 0 && be >= 0) { v = 10^p * 2^be; if (!(pm - 1 < v && v <= pm)) print \"1e\", p, \": not the ceiling\\n\" }"
  print "if (p >= 0 && be < 0) { v = 10^p; b = 2^(-be); if (!((pm - 1) * b < v && v <= pm * b)) print \"1e\", p, \": not the ceiling\\n\" }"
  print "if (p < 0) { v = 2^be; q = 10^(-p); if (!((pm - 1) * q < v && v <= pm * q)) print \"1e\", p, \": not the ceiling\\n\" }" }' "$rows" \
  | BC_LINE_LENGTH=0 bc)
if [ -n "$bad" ]; then echo "verify-pow10: $(echo "$bad" | head -n 1)" >&2; exit 1; fi
echo "verify-pow10: entries: $n verified for p in [$min, $max] ($f)"
echo "verify-pow10: proof condition: not yet built (docs/float.md F2.4)"
