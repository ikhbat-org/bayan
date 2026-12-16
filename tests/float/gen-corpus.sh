#!/bin/sh
# Builds the float parse corpus from inputs and the exact oracle (tests/float/oracle/exact-parse.sh, bc).
#   sh tests/float/gen-corpus.sh            rewrites tests/float/corpus/{curated,generated}.tsv (checked in)
#   sh tests/float/gen-corpus.sh --long DIR writes DIR/long.tsv: the 10^4..10^5-byte inputs (not checked in)
# Every long decimal is computed by bc from an exact integer formula, never typed. Lines: <type> <input> <bits> [rule].
set -eu
LC_ALL=C; export LC_ALL
here="$(cd "$(dirname "$0")" && pwd)"
oracle="$here/oracle/exact-parse.sh"
tab="$(printf '\t')"

# exact decimal of A * 2^k as `<int>e-<n>` (k < 0) or `<int>` (k >= 0); bc does integers only.
exact() { # $1 = bc expression for A, $2 = k, $3 = bc expression added to the integer (a last-digit nudge)
  BC_LINE_LENGTH=0 bc <<BC | awk -v k="$2" '{ printf "%s%s\n", $0, (k < 0 ? "e-" (-k) : "") }'
k=$2
if (k >= 0) { ($1) * 2^k + ($3) } else { ($1) * 5^(-k) + ($3) }
BC
}

if [ "${1:-}" = "--long" ]; then
  out="${2:?--long DIR}"; mkdir -p "$out"
  z4=$(awk 'BEGIN { s = "0"; while (length(s) < 10000) s = s s; print substr(s, 1, 10000) }')
  z5=$(awk 'BEGIN { s = "0"; while (length(s) < 100000) s = s s; print substr(s, 1, 100000) }')
  {
    printf 'f64\t1.%s1\n' "$z4"                 # long but irrelevant past the cutoff (handoff F1.7)
    printf 'f64\t0.%s1e100000\n' "$z5"          # exponent wraparound: 10^-100001 * 10^100000
    printf 'f64\t1%se-100000\n' "$z5"           # exponent wraparound: 10^100000 * 10^-100000
    printf 'f32\t1.%s1\n' "$z4"
    printf 'f32\t1%se-100000\n' "$z5"
  } | sh "$oracle" > "$out/long.tsv"
  exit 0
fi

# curated: inputs typed in curated.in, bits from the oracle, source kept as the last column
grep -v '^#' "$here/corpus/curated.in" | grep -v '^$' > "$here/corpus/.curated.$$"
cut -f1,2 "$here/corpus/.curated.$$" | sh "$oracle" | paste - "$here/corpus/.curated.$$" | awk -F '\t' -v OFS='\t' '{
  print $1, $2, $3, ($4 == "" ? "" : $4), $NF }' | awk -F '\t' -v OFS='\t' '{ src = $5; r = $4; print $1, $2, $3, (r == "rule" ? "rule; " : "") src }' \
  > "$here/corpus/curated.tsv"
rm -f "$here/corpus/.curated.$$"

# generated: powers of two, exact midpoints and their last-digit neighbours, f64 and f32
{
  # f64 powers of two, every 13th exponent plus the ends
  for k in -1074 -1073 -1023 -1022 -1 0 1 52 53 1023 $(seq -1061 13 1020); do
    printf 'f64\t%s\tpower of two 2^%s\n' "$(exact 1 "$k" 0)" "$k"
  done
  # f64 midpoints (2M+1)*2^(E-1) between M*2^E and (M+1)*2^E, then the same text -1 and +1 in the last digit
  for M in 4503599627370496 4503599627370497 9007199254740991 4503599627382841 6755399441055744; do
    for E in -1074 -1000 -700 -400 -100 -60 -30 -1 0 1 5 30 60 100 400 700 971 $(seq -1037 97 940); do
      for d in 0 -1 1; do printf 'f64\t%s\tmidpoint (2*%s+1)*2^(%s-1) %+d\n' "$(exact "2*$M+1" $((E - 1)) "$d")" "$M" "$E" "$d"; done
    done
  done
  # f64 subnormal midpoints, incl. half the min subnormal and the max subnormal / min normal midpoint
  for M in 0 1 2 3 4503599627370495; do
    for d in 0 -1 1; do printf 'f64\t%s\tsubnormal midpoint (2*%s+1)*2^-1075 %+d\n' "$(exact "2*$M+1" -1075 "$d")" "$M" "$d"; done
  done
  # f32 powers of two and midpoints
  for k in -149 -148 -127 -126 -1 0 1 23 24 127 $(seq -140 9 120); do
    printf 'f32\t%s\tpower of two 2^%s\n' "$(exact 1 "$k" 0)" "$k"
  done
  for M in 8388608 8388609 16777215 8388619 12582912; do
    for E in -149 -120 -100 -60 -30 -1 0 1 5 30 60 104 $(seq -143 23 90); do
      for d in 0 -1 1; do printf 'f32\t%s\tmidpoint (2*%s+1)*2^(%s-1) %+d\n' "$(exact "2*$M+1" $((E - 1)) "$d")" "$M" "$E" "$d"; done
    done
  done
  for M in 0 1 2 3 8388607; do
    for d in 0 -1 1; do printf 'f32\t%s\tsubnormal midpoint (2*%s+1)*2^-150 %+d\n' "$(exact "2*$M+1" -150 "$d")" "$M" "$d"; done
  done
  # exact midpoints, then zeros and a 1 past 850 significant digits: the parser keeps 800 (docs/float.md F2.8), so the
  # rounding up rests on its truncation flag; and the midpoint minus 1 in its last digit, then 9s to the same length
  for spec in f64:0:-1075 f64:4503599627370495:-1075 f64:4503599627370497:-1001 f64:6755399441055744:-700 \
              f32:0:-150 f32:8388607:-150 f32:8388609:-101; do
    t=${spec%%:*}; rest=${spec#*:}; M=${rest%%:*}; k=${rest#*:}
    for d in 0 -1; do
      exact "2*$M+1" "$k" "$d" | awk -v t="$t" -v M="$M" -v k="$k" -v d="$d" '{
        D = $0; N = 0; if (index(D, "e-")) { N = substr(D, index(D, "e-") + 2) + 0; D = substr(D, 1, index(D, "e-") - 1) }
        z = 850 - length(D); fill = (d == 0 ? "0" : "9"); s = ""; while (length(s) < z) s = s fill
        printf "%s\t%s%s%se-%d\tmidpoint (2*%s+1)*2^%s %s past 800 digits\n", t, D, s, (d == 0 ? "1" : "9"), N + z + 1, M, k,
          (d == 0 ? "+ a 1" : "- 1, then 9s") }'
    done
  done
} | grep -v "${tab}-" > "$here/corpus/.gen.$$" || true
# a -1 nudge on 0*... would give a negative integer; grep above drops any such line (none expected)
cut -f1,2 "$here/corpus/.gen.$$" | sh "$oracle" | cut -f3,4 | paste "$here/corpus/.gen.$$" - | awk -F '\t' -v OFS='\t' '{
  print $1, $2, $4, ($5 == "rule" ? "rule; " : "") $3 }' > "$here/corpus/generated.tsv"
rm -f "$here/corpus/.gen.$$"
echo "curated: $(wc -l < "$here/corpus/curated.tsv") lines; generated: $(wc -l < "$here/corpus/generated.tsv") lines"
