#!/bin/sh
# Exact float parse oracle in POSIX sh + awk + bc (arbitrary-precision integers; no libc float on any step).
# Reads `<f64|f32><TAB><decimal>` lines on stdin, the decimal in the tryParse form (`-`? digits (`.` digits)?
# ([eE] [+-]? digits)?), and prints `<type><TAB><decimal><TAB><bits hex>`: the value rounded once to nearest, ties to
# even, with IEEE 754 binary64/binary32 overflow to inf and gradual underflow, the sign kept on zero.
# An exponent beyond +-100000 is folded by rule before bc (zero stays zero; else the value is inf or 0); every such
# line is marked `rule` in a fourth column so the corpus says which expectation is not computed.
# Usage: sh tests/float/oracle/exact-parse.sh < in.tsv > out.tsv
set -eu
LC_ALL=C; export LC_ALL
awk -F '\t' '
function digitsof(s) { gsub(/[^0-9]/, "", s); return s }
{
  t = $1; s = $2; neg = 0; x = s
  if (substr(x, 1, 1) == "-") { neg = 1; x = substr(x, 2) }
  e = 0; p = index(tolower(x), "e")
  if (p > 0) { es = substr(x, p + 1); x = substr(x, 1, p - 1); esg = 1
    if (substr(es, 1, 1) == "+") es = substr(es, 2); else if (substr(es, 1, 1) == "-") { esg = -1; es = substr(es, 2) }
    sub(/^0+/, "", es); if (es == "") es = "0"
    big = length(es) > 7
    e = big ? 0 : esg * (es + 0) }
  else { big = 0 }
  q = index(x, "."); ip = x; fp = ""
  if (q > 0) { ip = substr(x, 1, q - 1); fp = substr(x, q + 1) }
  n = ip fp; sub(/^0+/, "", n)
  e = e - length(fp)
  # trailing zeros move to the exponent
  if (match(n, /0+$/)) { e += RLENGTH; n = substr(n, 1, RSTART - 1) }
  rule = ""
  if (n == "") { n = "0"; e = 0 }
  else if (big) { rule = esg > 0 ? "inf" : "zero" }
  else if (e + length(n) > 400) rule = "inf"
  else if (e + length(n) < -400) rule = "zero"
  printf "%s\t%s\t%d\t%s\t%s\t%s\n", t, s, neg, n, e, rule
}' | while IFS="$(printf '\t')" read -r t s neg n e rule; do
  if [ "$t" = f64 ]; then p=53; emin=1074; emax=1023; bias=1023; inf=7ff0000000000000; sb=8000000000000000; w=16
  else p=24; emin=149; emax=127; bias=127; inf=7f800000; sb=80000000; w=8; fi
  if [ -n "$rule" ]; then
    case "$rule" in (inf) h=$inf ;; (zero) h=0 ;; esac
    mark="	rule"
  else
    h=$(BC_LINE_LENGTH=0 bc <<BC
scale=0
n=$n; e=$e; p=$p; emin=$emin; emax=$emax; bias=$bias
if (n == 0) { r=0 } else {
  if (e >= 0) { num = n * 10^e; den = 1 } else { num = n; den = 10^(-e) }
  /* s: value * 2^s has p bits before rounding, s capped at emin (subnormal scale) */
  s = p - 1 - (length(num) - length(den)) * 3 - (length(num) - length(den)) / 3
  while (1) { if (s >= 0) { a = num * 2^s; b = den } else { a = num; b = den * 2^(-s) }
    q = a / b; if (q >= 2^p) { s = s - 1; continue }; if (q < 2^(p-1) && s < emin) { s = s + 1; continue }; break }
  if (s > emin) { s = emin; if (s >= 0) { a = num * 2^s; b = den } else { a = num; b = den * 2^(-s) }; q = a / b }
  m = a - q * b
  if (2 * m > b || (2 * m == b && q % 2 == 1)) q = q + 1
  if (q == 2^p) { q = 2^(p-1); s = s - 1 }
  k = p - 1 - s
  if (k > emax) { r = -1 } else if (q < 2^(p-1)) { r = q } else { r = (k + bias) * 2^(p-1) + (q - 2^(p-1)) }
}
obase=16
r
BC
)
    [ "$h" = "-1" ] && h=$inf
    mark=""
  fi
  h=$(printf '%s' "$h" | tr 'A-F' 'a-f')
  # zero-pad to the word width; a negative value gets the sign bit
  h=$(printf '%s' "$h" | awk -v w=$w -v neg="$neg" '{ s = $0; while (length(s) < w) s = "0" s
    if (neg == 1) { d = index("0123456789abcdef", substr(s, 1, 1)) - 1; s = substr("0123456789abcdef", d + 9, 1) substr(s, 2) }
    printf "%s", s }')
  printf '%s\t%s\t%s%s\n' "$t" "$s" "$h" "$mark"
done
