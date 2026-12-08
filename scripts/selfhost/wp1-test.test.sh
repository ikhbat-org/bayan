#!/bin/bash
# wp1-test.sh on a fixture repo under tmp/, with a fake scp and ssh on PATH that record their arguments (never wp1 itself): the bundle
# goes to wp1's tmp/, ssh clones it into the short-sha directory and runs bootstrap-build.sh then scripts/test.sh --only <part>
# (no dotnet); tmp/wp1/<sha>.out holds the header, the output and `exit <code>`; a run without `test: all passed` fails, a remote
# failure keeps its code, and a failed scp skips ssh.
# BAYAN_RESULT_CACHE (spec 020 T16): off (the default) takes and writes no cache file and the gates export it; on and record first run a
# probe (clone, build, the binary's `key`, a stand-in here) and the cache is keyed on its key as well as the tree and part; the file is
# checksummed (a corrupt or altered one is deleted and a miss), only a pass is cached, a hit names the recorded date, a hit in the 5%
# sample (sha256 of commit + part) is rerun with reuse off and a rerun that fails is a SOUNDNESS: line, a host with no key neither
# reuses nor records, and the value is passed on to the remote scripts/test.sh.
# Then pwsh runs the remote command on a local stand-in for wp1's tmp/: a re-run replaces its own clone, never another directory.
set -e
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
root="$(cd "$(dirname "$0")/../.." && pwd)"
r="$root/tmp/wp1-test-test"; aux="$root/tmp/wp1-test-test-aux"
rm -rf "$r" "$aux" && mkdir -p "$r" "$aux/bin" && cd "$r"
git init -q -b base
printf 'tmp/\n' > .gitignore; printf 'x\n' > a.txt; git add -A
eval "$(grep '^in_sample() ' "$root/scripts/selfhost/wp1-test.sh")"
sha256s_f() { { sha256sum 2>/dev/null || shasum -a 256; } | cut -d ' ' -f 1; }
sha256s() { printf '%s' "$1" | { sha256sum 2>/dev/null || shasum -a 256; } | cut -d ' ' -f 1; }
# a base commit outside every part's 5% sample (so a hit is not rerun), and feat/s on the same tree inside golden's
tree0=$(git write-tree); i=0
while :; do
  i=$((i + 1)); c=$(git commit-tree "$tree0" -m "test: base $i"); ok=1
  for p in golden bayan parity scripts repo runtime; do ! in_sample "$(sha256s "$c$p")" || ok=0; done
  [ $ok = 1 ] && break
done
git update-ref refs/heads/base "$c"; git branch feat/x
i=0; while :; do i=$((i + 1)); c=$(git commit-tree "$tree0" -m "test: sampled $i"); in_sample "$(sha256s "${c}golden")" && break; done
git branch feat/s "$c"
printf '#!/bin/bash\necho "$*" > "$AUX/scp-args"; [ -f "$AUX/scp-fail" ] && { echo "scp: lost"; exit 3; }; exit 0\n' > "$aux/bin/scp"
printf '#!/bin/bash\ncase "$2" in powercfg*) echo "$*" >> "$AUX/ssh-power"; exit 0;; esac\ncase "$*" in *result-cache.byn*) echo "$*" > "$AUX/ssh-probe-args"; cat "$AUX/ssh-probe"; exit 0;; esac\necho "$*" > "$AUX/ssh-args"; cat "$AUX/ssh-out"; exit "$(cat "$AUX/ssh-rc")"\n' > "$aux/bin/ssh"
chmod +x "$aux/bin/scp" "$aux/bin/ssh"; export AUX=$aux
w() { [ -n "${CACHE_KEEP:-}" ] || rm -rf tmp/wp1/cache; BAYAN_RESULT_CACHE=${RC:-off} PATH="$aux/bin:$PATH" /bin/bash "$root/scripts/selfhost/wp1-test.sh" "$@" 2>&1 && echo "rc=0" || echo "rc=$?"; }
sha=$(git rev-parse feat/x); tree=$(git rev-parse 'feat/x^{tree}'); s=${sha:0:8}; R=C:/home/code/extrode.com/bayan/tmp
F=golden
printf 'test: all passed\n' > "$aux/ssh-out"; echo 0 > "$aux/ssh-rc"
good=$(w feat/x "$F"); gout=$(cat "tmp/wp1/$sha.out"); scpa=$(cat "$aux/scp-args"); ssha=$(cat "$aux/ssh-args")
bundled=$(git bundle list-heads "tmp/wp1/$s.bundle")
# off (the default) writes no cache file. on: a probe (the key), the run and a cache file; the same tree, part and key again reuses it
# (the probe only, the tests not started), another part or a failed run does not; a run with no `test: all passed` is not cached
K1=$(printf '%064d' 0 | tr 0 a); K2=$(printf '%064d' 0 | tr 0 b); printf 'wp1-test-exe: bin/bayan\nkey: %s\n' "$K1" > "$aux/ssh-probe"
[ -z "$(ls tmp/wp1/cache)" ] && offnc=1 || offnc=0
on1=$(RC=on w feat/x "$F"); ono=$(cat "$aux/ssh-args"); onp=$(cat "$aux/ssh-probe-args"); onout=$(cat "tmp/wp1/$sha.out")
cres="tmp/wp1/cache/$tree-$(printf '%s' "$F" | shasum | cut -c1-16).out"; rdate=$(sed -n 's/^recorded: //p' "$cres"); cp "$cres" "$aux/good.cache"; gcache=$(cat "$cres")
rm "$aux/ssh-args"; rm -f "tmp/wp1/$sha.$F.out"; hit=$(CACHE_KEEP=1 RC=on w feat/x "$F"); hout=$(cat "tmp/wp1/$sha.out"); [ ! -f "$aux/ssh-args" ] && nossh2=1 || nossh2=0
[ "$(cat "tmp/wp1/$sha.$F.out" 2>/dev/null)" = "$hout" ] && hitpart=1 || hitpart=0
git branch feat/y feat/x; hity=$(CACHE_KEEP=1 RC=on w feat/y "$F")
rm -f "$aux/ssh-args"; CACHE_KEEP=1 RC=on w feat/x bayan > /dev/null; [ -f "$aux/ssh-args" ] && other=1 || other=0
: > "$aux/ssh-out"; none=$(RC=on w feat/x "$F"); nout=$(cat "tmp/wp1/$sha.out"); [ -z "$(ls tmp/wp1/cache)" ] && nonenc=1 || nonenc=0
printf 'test: FAILED golden\n' > "$aux/ssh-out"; echo 1 > "$aux/ssh-rc"; red=$(RC=on w feat/x "$F"); rout=$(cat "tmp/wp1/$sha.out"); [ -z "$(ls tmp/wp1/cache)" ] && rednc=1 || rednc=0
# a later part on the same commit rewrites <sha>.out but leaves the failed part's own <sha>.<part>.out
printf 'test: all passed\n' > "$aux/ssh-out"; echo 0 > "$aux/ssh-rc"; w feat/x bayan > /dev/null
grep -qx 'test: FAILED golden' "tmp/wp1/$sha.golden.out" && grep -qx 'test: all passed' "tmp/wp1/$sha.bayan.out" && ! grep -q FAILED "tmp/wp1/$sha.out" && keep=1 || keep=0
grep -qxF "wp1-test: full record tmp/wp1/$sha.golden.out" <<< "$red" && redpath=1 || redpath=0
rm "$aux/ssh-args"; touch "$aux/scp-fail"; lost=$(w feat/x "$F"); lout=$(cat "tmp/wp1/$sha.out"); [ ! -f "$aux/ssh-args" ] && noss=1 || noss=0
usage=$(w feat/x); nobr=$(w feat/none "$F"); quote=$(w feat/x "A'B")
# WIN_HOST=wlt1 writes only under tmp/wlt1/ and puts zig on PATH first; WIN_THREADS adds --jobs; a bad WIN_THREADS is refused
rm -f "$aux/scp-fail"; printf 'test: all passed\n' > "$aux/ssh-out"; echo 0 > "$aux/ssh-rc"
w1=$(cat "tmp/wp1/$sha.out"); wl=$(WIN_HOST=wlt1 WIN_THREADS=2 RC=on w feat/x "$F"); wla=$(cat "$aux/ssh-args")
[ "$(cat "tmp/wp1/$sha.out")" = "$w1" ] && [ -f "tmp/wlt1/$sha.out" ] && [ -f "tmp/wlt1/$s.bundle" ] && [ -n "$(ls tmp/wlt1/cache)" ] && wlown=1 || wlown=0
badth=$(WIN_THREADS=x w feat/x "$F")
RC=on w feat/x "$F" > /dev/null; rm -f "$aux/ssh-args"; tmo=$(CACHE_KEEP=1 RC=on BAYAN_TEST_TIMEOUT_MS=90000 w feat/x "$F"); tmoa=$(cat "$aux/ssh-args" 2>/dev/null || true)
badtmo=$(BAYAN_TEST_TIMEOUT_MS=9s w feat/x "$F")
# script:<path> [arg...] runs that script in place of scripts/test.sh and passes on its exit code, with no `test: all passed` line;
# a bad path or argument, or an argument after a test.sh part, is refused
tout0=$(cat "tmp/wp1/$sha.out")
printf 'preflight: memory-gate PASS 1s\n' > "$aux/ssh-out"; scr=$(w feat/x script:scripts/release/preflight.sh --host local); scra=$(cat "$aux/ssh-args")
[ "$(cat "tmp/wp1/$sha.out")" = "$tout0" ] && grep -qx 'preflight: memory-gate PASS 1s' "tmp/wp1/$sha.script.out" && sown=1 || sown=0
badsp=$(w feat/x script:scripts/../x.sh); badsa=$(w feat/x script:scripts/a.sh "a'b"); argpart=$(w feat/x "$F" --host)
printf 'test: all passed\n' > "$aux/ssh-out"
rp=$(w feat/x repo); rpa=$(cat "$aux/ssh-args")
# wlt1 runs under its Performance plan and goes back to Balanced after; wp1 and an empty WIN_PERF_SCHEME never switch; a live holder
# keeps the plan (no switch back); a scheme with a quote is refused
rm -f "$aux/ssh-power"; WIN_HOST=wlt1 w feat/x scripts > /dev/null; pwl=$(cat "$aux/ssh-power" 2>/dev/null || true)
rm -f "$aux/ssh-power"; nr1=$(w feat/x runtime); nr2=$(WIN_HOST=wlt1 WIN_PERF_SCHEME= w feat/x parity); pwnone=$(cat "$aux/ssh-power" 2>/dev/null || true)
rm -f "$aux/ssh-power"; mkdir -p tmp/wlt1/perf-holders; : > "tmp/wlt1/perf-holders/$$"; : > tmp/wlt1/perf-holders/999999
rm -rf tmp/wlt1/cache; WIN_HOST=wlt1 w feat/x scripts > /dev/null; pwheld=$(cat "$aux/ssh-power" 2>/dev/null || true); [ ! -e tmp/wlt1/perf-holders/999999 ] && pruned=1 || pruned=0
rm -rf tmp/wlt1/perf-holders tmp/wlt1/cache; badps=$(WIN_PERF_SCHEME="a'b" w feat/x "$F")
# a holder past 12 h is dropped even with a live pid, a dotfile is no holder; a run from a linked worktree sees the main checkout's holders
rm -f "$aux/ssh-power"; mkdir -p tmp/wlt1/perf-holders; : > tmp/wlt1/perf-holders/.DS_Store; : > "tmp/wlt1/perf-holders/$$"; touch -t 202001010000 "tmp/wlt1/perf-holders/$$"
rm -rf tmp/wlt1/cache; WIN_HOST=wlt1 RC=on w feat/x scripts > /dev/null; pwstale=$(cat "$aux/ssh-power" 2>/dev/null || true)
rm -f "$aux/ssh-power"; : > "tmp/wlt1/perf-holders/$$"; git worktree add -q "$aux/wt" -b feat/wt feat/x; cd "$aux/wt"
WIN_HOST=wlt1 w feat/wt scripts > /dev/null; pwwt=$(cat "$aux/ssh-power" 2>/dev/null || true); cd "$r"
rm -rf tmp/wlt1/perf-holders; [ -n "$(ls tmp/wlt1/cache)" ] && seeded=1 || seeded=0; badpsc=$(CACHE_KEEP=1 WIN_HOST=wlt1 WIN_PERF_SCHEME="a'b" w feat/x scripts)
# the cache file: checksummed lines (wp1-cache: 1, tree, part, key, recorded, the run, checksum); an altered or unparsable one is deleted
# and a miss (R17), one of another key is a miss that the next pass replaces; no key (R12) neither reuses nor records
printf 'test: all passed\n' > "$aux/ssh-out"; echo 0 > "$aux/ssh-rc"; mkdir -p tmp/wp1/cache
cp "$aux/good.cache" "$cres"; echo 1 > "$aux/ssh-rc"; printf 'test: FAILED golden\n' > "$aux/ssh-out"
sed 's/^branch: feat\/x$/branch: feat\/z/' "$aux/good.cache" > "$cres"; rm -f "$aux/ssh-args"; alt=$(CACHE_KEEP=1 RC=on w feat/x "$F"); [ ! -e "$cres" ] && [ -f "$aux/ssh-args" ] && altgone=1 || altgone=0
printf 'test: all passed\nexit 0\n' > "$cres"; rm -f "$aux/ssh-args"; junk=$(CACHE_KEEP=1 RC=on w feat/x "$F"); [ ! -e "$cres" ] && [ -f "$aux/ssh-args" ] && junkgone=1 || junkgone=0
cp "$aux/good.cache" "$cres"; printf 'wp1-test-exe: bin/bayan\nkey: %s\n' "$K2" > "$aux/ssh-probe"; rm -f "$aux/ssh-args"; other2=$(CACHE_KEEP=1 RC=on w feat/x "$F")
[ -f "$aux/ssh-args" ] && cmp -s "$cres" "$aux/good.cache" && keymiss=1 || keymiss=0
echo 0 > "$aux/ssh-rc"; printf 'test: all passed\n' > "$aux/ssh-out"; rm -f "$aux/ssh-args"; CACHE_KEEP=1 RC=on w feat/x "$F" > /dev/null
[ -f "$aux/ssh-args" ] && [ "$(sed -n 4p "$cres")" = "key: $K2" ] && [ "$(tail -n 1 "$cres")" = "checksum: $(sed '$d' "$cres" | sha256s_f)" ] && rekey=1 || rekey=0
cp "$aux/good.cache" "$cres"; printf 'result cache: key unavailable: no zig on wp1\n' > "$aux/ssh-probe"; rm -f "$aux/ssh-args"; nokey=$(CACHE_KEEP=1 RC=on w feat/x "$F")
[ -f "$aux/ssh-args" ] && cmp -s "$cres" "$aux/good.cache" && nokeyok=1 || nokeyok=0; nokeyc=$(cat "$aux/ssh-args")
rm -f "$cres"; nokeyr=$(RC=record w feat/x "$F"); [ -z "$(ls tmp/wp1/cache)" ] && nokeyrec=0 || nokeyrec=1
printf 'wp1-test-exe: bin/bayan\nkey: %s\n' "$K1" > "$aux/ssh-probe"
# off and unset take no cached result and record none, with a valid file present (R13); the gates export off; a bad value exits 2
cp "$aux/good.cache" "$cres"; rm -f "$aux/ssh-args" "$aux/ssh-probe-args"; offrun=$(CACHE_KEEP=1 RC=off w feat/x "$F"); unsetrun=$(CACHE_KEEP=1 w feat/x "$F")
[ -f "$aux/ssh-args" ] && [ ! -f "$aux/ssh-probe-args" ] && cmp -s "$cres" "$aux/good.cache" && offtook=0 || offtook=1; offc=$(cat "$aux/ssh-args")
pe=$(grep -n '^export BAYAN_RESULT_CACHE=off' "$root/scripts/release/preflight.sh" | head -1 | cut -d: -f1); pr=$(grep -n '\$run "\$br" script:' "$root/scripts/release/preflight.sh" | head -1 | cut -d: -f1)
badrc=$(CACHE_KEEP=1 RC=yes w feat/x "$F")
# record never looks up, and records; on and record pass their value to the remote scripts/test.sh
rm -f "$aux/ssh-args"; recr=$(CACHE_KEEP=1 RC=record w feat/x "$F"); recc=$(cat "$aux/ssh-args"); [ "$(tail -n 1 "$cres" | cut -c1-10)" = "checksum: " ] && recok=1 || recok=0
# the 5% sample: feat/s is the same tree on a commit in golden's sample: its hit is rerun with reuse off, rewritten when it passes;
# a rerun that fails is SOUNDNESS: with its bar row and the file is deleted
RC=on w feat/s "$F" > /dev/null; scres=$(cat "$cres" | head -1); rm -f "$aux/ssh-args"; smp=$(CACHE_KEEP=1 RC=on w feat/s "$F"); smpc=$(cat "$aux/ssh-args"); smpout=$(cat "tmp/wp1/$(git rev-parse feat/s).out")
[ -f "$cres" ] && smpkept=1 || smpkept=0
printf 'test: FAILED golden\n' > "$aux/ssh-out"; echo 1 > "$aux/ssh-rc"; smpf=$(CACHE_KEEP=1 RC=on w feat/s "$F"); [ ! -e "$cres" ] && smpgone=1 || smpgone=0
# a sampled rerun that never reached the tests (ssh 255) keeps the cached pass and prints no SOUNDNESS
echo 0 > "$aux/ssh-rc"; printf 'test: all passed\n' > "$aux/ssh-out"; RC=on w feat/s "$F" > /dev/null; echo 255 > "$aux/ssh-rc"; : > "$aux/ssh-out"; smp255=$(CACHE_KEEP=1 RC=on w feat/s "$F"); [ -f "$cres" ] && smp255kept=1 || smp255kept=0
echo 0 > "$aux/ssh-rc"; printf 'test: all passed\n' > "$aux/ssh-out"
# the remote command itself, run by pwsh with wp1's tmp/ at $aux/remote and a fake Git Bash (WIN_BASH): a re-run replaces the clone it made,
# a directory it did not make is left alone (exit 3)
rm -f "$aux/scp-fail"; mkdir "$aux/remote"; printf 'test: all passed\n' > "$aux/ssh-out"
cat > "$aux/bin/scp" <<'EOF'
#!/bin/bash
cp "$2" "$AUX/remote/"
EOF
cat > "$aux/bin/ssh" <<'EOF'
#!/bin/bash
case "$1" in powercfg*) exit 0;; esac; case "$2" in powercfg*) exit 0;; esac
R=C:/home/code/extrode.com/bayan/tmp; c=${2//"$R"/$AUX/remote}
exec pwsh -NoProfile -NonInteractive -Command "$c"
EOF
cat > "$aux/bin/fakebash" <<'EOF'
#!/bin/bash
printf '%s\n' "$@" > "$AUX/bash-args"; cat "$AUX/ssh-out"
EOF
chmod +x "$aux/bin/fakebash"; export WIN_BASH=$aux/bin/fakebash
first=$(w feat/x "$F"); [ -f "$aux/remote/$s/a.txt" ] && [ -f "$aux/remote/$s.wp1-test" ] && cloned=1 || cloned=0
touch "$aux/remote/$s/stale"; again=$(w feat/x "$F"); [ -f "$aux/remote/$s/a.txt" ] && [ ! -e "$aux/remote/$s/stale" ] && replaced=1 || replaced=0
# pwsh hands the bash script to Git Bash as one -c argument, after the zig PATH line ran
pw=$(WIN_HOST=wlt1 WIN_THREADS=3 w feat/x bayan); dargs=$(tr '\n' ' ' < "$aux/bash-args")
# WIN_CC sets CC in Git Bash (quoted through PowerShell); unset, CC is unset there; a WIN_CC with a quote or ; is refused
pwc=$(WIN_CC='zig cc' w feat/x runtime); dargsc=$(tr '\n' ' ' < "$aux/bash-args"); badcc=$(WIN_CC='a;b' w feat/x "$F")
rm "$aux/remote/$s.wp1-test"; touch "$aux/remote/$s/stale"; foreign=$(w feat/x "$F"); [ -e "$aux/remote/$s/stale" ] && kept=1 || kept=0
# a commit landing on the branch between the sha lookup and the bundle: the remote clone is not the sha, so the run exits 4
realgit=$(command -v git)
printf '#!/bin/bash\nif [ "$1" = bundle ]; then n=$(%s commit-tree -p feat/x -m moved "feat/x^{tree}"); %s update-ref refs/heads/feat/x "$n"; fi\nexec %s "$@"\n' "$realgit" "$realgit" "$realgit" > "$aux/bin/git"; chmod +x "$aux/bin/git"
rm -rf "$aux/remote/$s"; moved=$(w feat/x "$F"); mout=$(cat "tmp/wp1/$sha.out")
cd "$root"; rm -rf "$r" "$aux"
fail() { echo "FAIL: $1"; echo "$2"; exit 1; }
has() { grep -qxF -- "$2" <<< "$1"; }
[ "$scpa" = "-q tmp/wp1/$s.bundle wp1:/$R/" ] || fail "scp ran '$scpa'" "$good"
CMD=${ssha#wp1 }
for p in "Set-Location '$R';" "git clone -q -b feat/x $s.bundle $s;" "Set-Location '$s'; if ((git rev-parse HEAD) -ne '$sha') { Write-Output 'wp1-test: feat/x moved after $sha was resolved; the clone is not $sha'; exit 4 }; \$env:BAYAN_TEST_TIME_SCALE = '3'; \$env:BAYAN_TEST_TIMEOUT_MS = '300000'; & 'C:\\home\\apps\\Git\\bin\\bash.exe' -c 'unset CC; export PINNED_BAYAN_REF=HEAD; export BAYAN_RESULT_CACHE=off; exe=\$(bash scripts/bootstrap-build.sh) || exit 1; BAYAN_EXE=\$exe bash scripts/test.sh --only $F'; exit \$LASTEXITCODE"; do
  [[ $ssha == "wp1 "*"$p"* ]] || fail "ssh ran '$ssha', without '$p'" "$good"; done
grep -q "^$sha refs/heads/feat/x$" <<< "$bundled" || fail "the bundle does not hold feat/x" "$bundled"
[ "$(head -4 <<< "$gout")" = "$(printf 'branch: feat/x\nsha: %s\nfilter: %s\ncommand: ssh wp1 "%s"' "$sha" "$F" "$CMD")" ] || fail "the .out header is wrong" "$gout"
[ "$(tail -2 <<< "$gout")" = "$(printf 'test: all passed\nexit 0')" ] || fail "the .out does not end in the output and 'exit 0'" "$gout"
has "$good" "rc=0" || fail "a passing run failed" "$good"
[ $offnc = 1 ] || fail "an off run wrote a cache file" "$good"
has "$on1" "rc=0" && [[ $onp == *"bash.exe' -c "*"export PINNED_BAYAN_REF=HEAD; exe=\$(bash scripts/bootstrap-build.sh) || exit 1; echo wp1-test-exe: \$exe; BAYAN_EXE=\$exe \$exe run tools/selfhost/result-cache.byn -- key \$PWD'"* ]] \
  && [[ $ono == *"Set-Location '$s'; "*"export BAYAN_RESULT_CACHE=on; BAYAN_EXE=bin/bayan bash scripts/test.sh --only $F'; exit"* && $ono != *git\ clone* ]] \
  && grep -qx "result cache key: $K1" <<< "$onout" || fail "on did not probe for the key and run the tests with it ('$onp' / '$ono')" "$on1"
[ "$(head -4 <<< "$gcache")" = "$(printf 'wp1-cache: 1\ntree: %s\npart: %s\nkey: %s' "$tree" "$F" "$K1")" ] && grep -qE '^recorded: 20[0-9]{2}-[0-9]{2}-[0-9]{2}T[0-9:]{8}Z$' <<< "$gcache" \
  && [ "$(tail -n 1 <<< "$gcache")" = "checksum: $(sed '$d' <<< "$gcache" | sha256s_f)" ] || fail "the cache file is not wp1-cache: 1, tree, part, key, recorded, the run and its checksum" "$gcache"
has "$hit" "rc=0" && [ $nossh2 = 1 ] && grep -qF "reusing the cached result $cres (run for $sha, recorded $rdate), the wp1 tests not started" <<< "$hit" && [ "$(head -1 <<< "$hout")" = "cached: $cres recorded $rdate" ] && [ "$(tail -1 <<< "$hout")" = "exit 0" ] || fail "a passing run was not reused for the same tree, filter and key" "$hit"
grep -qF "reusing the cached result $cres" <<< "$hity" || fail "the same tree on another branch did not hit the cache" "$hity"
[ $other = 1 ] || fail "a different filter reused the cache" "$hit"
[ $rednc = 1 ] || fail "a failed run was cached" "$red"
has "$none" "wp1-test: the run did not report 'test: all passed' (tmp/wp1/$sha.out)" && has "$none" "rc=1" && [ "$(tail -1 <<< "$nout")" = "exit 0" ] && [ $nonenc = 1 ] || fail "a run without 'test: all passed' passed" "$none"
has "$red" "rc=1" && [ "$(tail -1 <<< "$rout")" = "exit 1" ] || fail "a remote failure did not keep its code" "$red"
[ $hitpart = 1 ] || fail "a cached part wrote no <sha>.<part>.out" "$hit"
[ $keep = 1 ] || fail "a later part replaced an earlier part's record" "$(ls "$r/tmp/wp1")"
[ $redpath = 1 ] || fail "a failed part did not name its full record" "$red"
has "$lost" "rc=3" && [ "$(tail -2 <<< "$lout")" = "$(printf 'scp: lost\nexit 3')" ] && [ $noss = 1 ] || fail "a failed scp did not stop before ssh" "$lost"
has "$usage" "usage: wp1-test.sh <branch> <part>" && has "$usage" "rc=2" || fail "one argument did not print the usage" "$usage"
has "$nobr" "wp1-test: no branch feat/none" && has "$nobr" "rc=2" || fail "an unknown branch did not fail" "$nobr"
has "$quote" "wp1-test: bad part A'B (golden, bayan, parity, scripts, repo, runtime)" && has "$quote" "rc=2" || fail "a bad part was not refused" "$quote"
has "$rp" "rc=0" && [[ $rpa == *"scripts/test.sh --only repo"* ]] || fail "the repo part was refused or not passed on as --only repo ('$rpa')" "$rp"
[[ $wla == "wlt1 \$env:PATH = 'C:\\home\\lang\\zig\\zig-x86_64-windows-0.17.0;' + \$env:PATH; Set-Location '$R';"* ]] \
  || fail "wlt1 did not get zig on PATH first ('$wla')" "$wl"
[[ $wla == *"bash scripts/test.sh --only $F --jobs 2'; exit"* ]] || fail "WIN_THREADS not in '$wla'" "$wl"
has "$wl" "rc=0" || fail "a wlt1 run failed" "$wl"
[ $wlown = 1 ] || fail "WIN_HOST=wlt1 did not keep to tmp/wlt1/" "$wl"
[[ $ssha != *zig* && $ssha != *--jobs* ]] || fail "wp1 by default got zig or --jobs ('$ssha')" "$good"
# R28: no dotnet in the remote command, which builds with bootstrap-build.sh and then runs scripts/test.sh
[[ $ssha != *dotnet* && $ssha == *scripts/bootstrap-build.sh*BAYAN_EXE=*scripts/test.sh* ]] || fail "the remote command has dotnet, or lacks bootstrap-build.sh then scripts/test.sh ('$ssha')" "$good"
has "$badth" "wp1-test: bad WIN_THREADS x (a positive integer)" && has "$badth" "rc=2" || fail "a bad WIN_THREADS was not refused" "$badth"
has "$tmo" "rc=0" && [[ $tmoa == *"\$env:BAYAN_TEST_TIMEOUT_MS = '90000';"* ]] || fail "a non-default BAYAN_TEST_TIMEOUT_MS hit the default's cache or did not reach the remote env ('$tmoa')" "$tmo"
has "$badtmo" "wp1-test: bad BAYAN_TEST_TIMEOUT_MS 9s (milliseconds)" && has "$badtmo" "rc=2" || fail "a bad BAYAN_TEST_TIMEOUT_MS was not refused" "$badtmo"
has "$scr" "rc=0" && [[ $scra == *"BAYAN_EXE=\$exe bash scripts/release/preflight.sh --host local'; exit"* && $scra != *scripts/test.sh* ]] \
  || fail "a script:<path> part did not run the script with its arguments in place of scripts/test.sh ('$scra')" "$scr"
[ $sown = 1 ] || fail "a script: run replaced tmp/wp1/<sha>.out or wrote no <sha>.script.out" "$scr"
has "$badsp" "wp1-test: bad script path scripts/../x.sh (a .sh under scripts/)" && has "$badsp" "rc=2" || fail "a script path with .. was not refused" "$badsp"
has "$badsa" "wp1-test: bad script argument 'a'b' (letters, digits and ._/=:- only)" && has "$badsa" "rc=2" || fail "a script argument with a quote was not refused" "$badsa"
has "$argpart" "wp1-test: arguments follow only a script:<path> part" && has "$argpart" "rc=2" || fail "an argument after a test.sh part was not refused" "$argpart"
[ "$pwl" = "$(printf 'wlt1 powercfg /setactive ae098e76-5b05-4954-be35-3c535b591fce\nwlt1 powercfg /setactive SCHEME_BALANCED')" ] || fail "wlt1 did not run under Performance and go back to Balanced ('$pwl')" "$wl"
[ -z "$pwnone" ] || fail "wp1 or an empty WIN_PERF_SCHEME switched the power plan ('$pwnone')" "$good"
[ "$pwheld" = "wlt1 powercfg /setactive ae098e76-5b05-4954-be35-3c535b591fce" ] && [ $pruned = 1 ] || fail "a live holder did not keep the plan, or a dead holder was not pruned ('$pwheld')" "$wl"
has "$badps" "wp1-test: bad power scheme a'b" && has "$badps" "rc=2" || fail "a bad WIN_PERF_SCHEME was not refused" "$badps"
has "$nr1" "rc=0" && has "$nr2" "rc=0" || fail "the runs behind the no-switch check did not reach the remote run" "$nr1 $nr2"
[ "$pwstale" = "$(printf 'wlt1 powercfg /setactive ae098e76-5b05-4954-be35-3c535b591fce\nwlt1 powercfg /setactive SCHEME_BALANCED')" ] || fail "a 12 h old holder or a dotfile kept wlt1 on Performance ('$pwstale')" "$wl"
[ "$pwwt" = "wlt1 powercfg /setactive ae098e76-5b05-4954-be35-3c535b591fce" ] || fail "a run from a linked worktree ignored the main checkout's holder ('$pwwt')" "$wl"
[ $seeded = 1 ] && has "$badpsc" "wp1-test: bad power scheme a'b" && has "$badpsc" "rc=2" || fail "a bad WIN_PERF_SCHEME was not refused on a cache hit" "$badpsc"
has "$pw" "rc=0" && [[ $dargs == "-c unset CC; export PINNED_BAYAN_REF=HEAD; export BAYAN_RESULT_CACHE=off; exe=\$(bash scripts/bootstrap-build.sh) || exit 1; BAYAN_EXE=\$exe bash scripts/test.sh --only bayan --jobs 3 " ]] || fail "pwsh did not pass the build and test script to Git Bash ('$dargs')" "$pw"
has "$pwc" "rc=0" && [[ $dargsc == "-c export CC='zig cc'; export PINNED_BAYAN_REF=HEAD; export BAYAN_RESULT_CACHE=off; exe=\$(bash scripts/bootstrap-build.sh) || exit 1; BAYAN_EXE=\$exe bash scripts/test.sh --only runtime " ]] || fail "WIN_CC did not reach Git Bash as CC ('$dargsc')" "$pwc"
has "$badcc" "wp1-test: bad WIN_CC a;b" && has "$badcc" "rc=2" || fail "a bad WIN_CC was not refused" "$badcc"
has "$first" "rc=0" && [ $cloned = 1 ] || fail "the remote command did not clone into the short-sha directory with its marker" "$first"
has "$again" "rc=0" && [ $replaced = 1 ] || fail "a re-run for the same sha did not replace the clone it made" "$again"
has "$foreign" "wp1-test: $aux/remote/$s exists and wp1-test.sh did not create it" && has "$foreign" "rc=3" && [ $kept = 1 ] \
  || fail "a directory wp1-test.sh did not make was not left alone" "$foreign"
has "$moved" "rc=4" && [ "$(tail -1 <<< "$mout")" = "exit 4" ] && grep -q "moved after $sha was resolved" <<< "$mout" || fail "a branch that moved after the sha lookup was tested as the sha" "$moved"
has "$alt" "wp1-test: cache file $cres is altered or unreadable; deleted, counted as a miss" && [ $altgone = 1 ] || fail "an altered cache file was not deleted and counted as a miss" "$alt"
has "$junk" "wp1-test: cache file $cres is altered or unreadable; deleted, counted as a miss" && [ $junkgone = 1 ] || fail "an unparsable cache file was not deleted and counted as a miss" "$junk"
[ $keymiss = 1 ] && ! grep -q 'reusing the cached' <<< "$other2" || fail "a cache file of another key was reused or deleted" "$other2"
[ $rekey = 1 ] || fail "a pass under a new key did not replace the file of the old one" "$other2"
grep -qF "wp1-test: result cache unavailable on wp1: no zig on wp1; no lookup, nothing recorded" <<< "$nokey" && has "$nokey" "rc=0" && [ $nokeyok = 1 ] && [[ $nokeyc == *"export BAYAN_RESULT_CACHE=on;"* ]] \
  && [ $nokeyrec = 0 ] || fail "a host with no key reused, recorded or did not say why" "$nokey $nokeyr"
has "$offrun" "rc=0" && has "$unsetrun" "rc=0" && [ $offtook = 0 ] && [[ $offc == *"export BAYAN_RESULT_CACHE=off;"* ]] || fail "off or unset took a cached result, probed, or touched the file (R13)" "$offrun $unsetrun"
[ -n "$pe" ] && [ -n "$pr" ] && [ "$pe" -lt "$pr" ] || fail "scripts/release/preflight.sh does not export BAYAN_RESULT_CACHE=off before it runs wp1-test.sh (R13)"
has "$badrc" "wp1-test: BAYAN_RESULT_CACHE must be off, on or record, got 'yes'" && has "$badrc" "rc=2" || fail "a bad BAYAN_RESULT_CACHE was not refused" "$badrc"
! grep -q 'reusing the cached' <<< "$recr" && [[ $recc == *"export BAYAN_RESULT_CACHE=record;"* ]] && [ $recok = 1 ] || fail "record reused a cached result or did not pass its value on" "$recr"
[ "$scres" = "wp1-cache: 1" ] && grep -qF "is in the 5% sample (R16); running it with no reuse" <<< "$smp" && ! grep -q 'reusing the cached' <<< "$smp" && [[ $smpc == *"export BAYAN_RESULT_CACHE=off; BAYAN_EXE=bin/bayan bash scripts/test.sh --only $F'"* ]] \
  && [ "$(head -1 <<< "$smpout")" != "cached: $cres" ] && [ $smpkept = 1 ] || fail "a hit in the 5% sample was not rerun with reuse off" "$smp"
[ $smp255kept = 1 ] && has "$smp255" "rc=255" && ! grep -qE '^(SOUNDNESS|bar)' <<< "$smp255" || fail "a sampled rerun that hit ssh 255 lost the cache file or printed SOUNDNESS" "$smp255"
grep -q '^SOUNDNESS: golden: the cached pass of tree ' <<< "$smpf" && grep -q "^bar	golden	" <<< "$smpf" && has "$smpf" "rc=1" && [ $smpgone = 1 ] || fail "a sampled rerun that failed was not a SOUNDNESS: line with its bar row and a deleted file" "$smpf"
for c in 00000000:0 0ccccccc:0 0ccccccd:1 ffffffff:1; do
  in_sample "${c%%:*}" && got=0 || got=1; [ $got = "${c#*:}" ] || fail "in_sample ${c%%:*} is $got (0 in), not ${c#*:}"
done
echo PASS
