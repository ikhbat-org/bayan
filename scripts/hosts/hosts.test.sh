#!/usr/bin/env bash
# Tests scripts/hosts/ with stubs only (no network, no host, no build): env-check's checks and exit codes; install-zig.sh
# reusing an installed pin, linking it and writing its ~/.profile line once; lib.sh's commands per host (a stub ssh records
# them) and its refusal of a quote; fetch_changes against a local stub host; run.sh's and fan-suite.sh's usage errors and
# argument and clone-name checks; in-clone.sh refusing an unknown step and a bad clone name.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/hosts-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
ec="$root/scripts/hosts/env-check.sh"
pin="$(tr -d ' \r\n' < "$root/.zig-version")"
printf '#!/bin/sh\necho %s\n' "$pin" > "$tmp/pinzig"; printf '#!/bin/sh\necho 0.0.1\n' > "$tmp/oldzig"; chmod +x "$tmp/pinzig" "$tmp/oldzig"

# env-check: the pinned zig passes, another version and a missing one exit 2 naming the pin
out="$(ENV_CHECK_ZIG="$tmp/pinzig" bash "$ec" --zig 2>&1)" || fail "the pinned zig failed: $out"
[ "$out" = "env-check: ok zig=$pin" ] || fail "the ok line: $out"
rc=0; out="$(ENV_CHECK_ZIG="$tmp/oldzig" bash "$ec" --zig 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "is '0.0.1', .zig-version pins $pin" <<<"$out" || fail "another zig version (exit $rc): $out"
rc=0; out="$(ENV_CHECK_ZIG=no-such-zig bash "$ec" --zig 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "zig is not on PATH; zig $pin is pinned" <<<"$out" || fail "a missing zig (exit $rc): $out"
# disk: a floor no disk has fails, 0 passes; every miss is reported, not only the first
rc=0; out="$(ENV_CHECK_ZIG=no-such-zig bash "$ec" --zig --disk-gb 999999 --disk-path "$tmp" 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q '^env-check: disk: ' <<<"$out" && grep -q 'zig is not on PATH' <<<"$out" || fail "two misses not both reported (exit $rc): $out"
bash "$ec" --disk-gb 0 --disk-path "$tmp" >/dev/null || fail "a 0 GB floor failed"
# usage errors exit 2
for a in "--disk-gb x" "--mem-gb" "--bogus"; do
  rc=0; bash "$ec" $a >/dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "env-check $a exited $rc, not 2"
done
# --cap off Linux is a miss, not a pass
if [ "$(uname -s)" != Linux ]; then
  rc=0; out="$(bash "$ec" --cap 2>&1)" || rc=$?
  [ $rc = 2 ] && grep -q -- '--cap needs Linux' <<<"$out" || fail "--cap off Linux (exit $rc): $out"
fi

# install-zig.sh: an installed pin is reused (no download: ZIG_BASE_URL points nowhere), linked into --bin, the ~/.profile
# line written once over two runs
h="$tmp/home"; mkdir -p "$h/z/zig-test-$pin"; cp "$tmp/pinzig" "$h/z/zig-test-$pin/zig"
for i in 1 2; do
  out="$(HOME="$h" ZIG_BASE_URL=http://127.0.0.1:9 bash "$root/scripts/hosts/install-zig.sh" --dir "$h/z" --bin "$h/bin" 2>&1)" \
    || fail "install-zig run $i: $out"
done
[ "$(readlink "$h/bin/zig")" = "$h/z/zig-test-$pin/zig" ] || fail "zig is not linked: $(readlink "$h/bin/zig" || true)"
[ "$(grep -c '# bayan: pinned zig' "$h/.profile")" = 1 ] || fail "the .profile line is not there once: $(cat "$h/.profile")"
grep -q "env-check: ok zig=$pin" <<<"$out" || fail "install-zig did not end with the zig check: $out"
# a home with ~/.bash_profile gets the line there (bash -l skips ~/.profile then)
h2="$tmp/home2"; mkdir -p "$h2"; : > "$h2/.bash_profile"
HOME="$h2" ZIG_BASE_URL=http://127.0.0.1:9 bash "$root/scripts/hosts/install-zig.sh" --dir "$h/z" --bin "$h2/bin" >/dev/null 2>&1 \
  || fail "install-zig with .bash_profile failed"
grep -q '# bayan: pinned zig' "$h2/.bash_profile" && [ ! -e "$h2/.profile" ] || fail "the line is not in .bash_profile alone"

# in-clone.sh asks env-check for MemAvailable of the cap less 2 GB (stub env-check prints its arguments)
k="$tmp/kit"; mkdir -p "$k"; cp "$root/scripts/hosts/in-clone.sh" "$k/"
printf '#!/bin/sh\necho "args: $*"\n' > "$k/env-check.sh"
out="$(bash "$k/in-clone.sh" --mem 14G check 2>&1)"
grep -q -- '--mem-gb 12$' <<<"$out" && grep -q '^result check rc=0 ' <<<"$out" || fail "in-clone memory floor: $out"
# golden runs every selector in one invocation with --jobs; the zig cache is shared and capped; the disk auto-prune exists
grep -q -- '"\$BAYAN_EXE" test tests/cases --jobs "\$jobs" "\${sel\[@\]}"' "$root/scripts/hosts/in-clone.sh" || fail "golden is not one --jobs run"
grep -q 'zcache=\$HOME/code/.hosts/zig-cache' "$root/scripts/hosts/in-clone.sh" && grep -q 'IN_CLONE_ZIG_CAP_MB:-4096' "$root/scripts/hosts/in-clone.sh" || fail "zig cache not shared and LRU-capped"
grep -q 'IN_CLONE_ZIG_LOCAL_CAP_MB:-8192' "$root/scripts/hosts/in-clone.sh" || fail "the clone's local zig cache is not LRU-capped"
grep -q 'BAYAN_PINNED_CACHE=\$HOME/code/.hosts/pinned-bayan' "$root/scripts/hosts/in-clone.sh" || fail "BAYAN_PINNED_CACHE not wired in in-clone.sh"
grep -q -- '--all-idle --idle-hours 24' "$root/scripts/hosts/in-clone.sh" || fail "no disk auto-prune"
grep -q -- '"\${gmb:-0}" -gt 12288' "$root/scripts/hosts/in-clone.sh" || fail "the golden program cache is not capped"
rc=0; bash "$root/scripts/cleanup/remote-test-clones.sh" --host local --root "$tmp" --all-idle >/dev/null 2>&1 || rc=$?
[ $rc = 2 ] || fail "--all-idle without --idle-hours 24 exited $rc"

# in-clone.sh prune: deletes finished clones, keeps warm and the current clone (and locked clones)
ph="$tmp/prune-home"; pp="$tmp/prune-proc"
mkdir -p "$ph/code/warm" "$ph/code/cur-clone" "$ph/code/old-clone" "$pp/999"
echo x > "$ph/code/old-clone/f"
out="$(HOME="$ph" RTC_PROC_ROOT="$pp" bash "$root/scripts/hosts/in-clone.sh" --clone cur-clone prune 2>&1)" || fail "in-clone prune failed: $out"
grep -q '^in-clone: prune: deleted: old-clone ' <<<"$out" && grep -q '^result prune rc=0 ' <<<"$out" || fail "in-clone prune output: $out"
[ -d "$ph/code/warm" ] && [ -d "$ph/code/cur-clone" ] && [ ! -e "$ph/code/old-clone" ] || fail "in-clone prune kept/deleted wrong clones"

# lib.sh: each host's transport (stub ssh prints its argv), a quote refused, an unknown host refused
printf '#!/bin/sh\nfor a in "$@"; do printf "[%%s]" "$a"; done; echo\n' > "$tmp/ssh"; chmod +x "$tmp/ssh"
cat > "$tmp/lib-probe.sh" <<EOF
HOSTS_SSH="$tmp/ssh" . "$root/scripts/hosts/lib.sh"
host_sh wp1 "echo hi"; host_sh wlt1 "echo hi"; host_sh bayan-test01 "echo hi"
host_sh wp1 "echo 'x'" 2>&1 || echo "rc=\$?"
host_sh nowhere true 2>&1 || echo "rc=\$?"
host_conf wp1; host_conf nowhere || echo "conf rc=\$?"
EOF
out="$(bash "$tmp/lib-probe.sh")"
grep -qF "[wp1][wsl -d Debian -- bash -lc 'echo hi']" <<<"$out" || fail "wp1 transport: $out"
grep -qF "[wlt1][wsl -u sy -- bash -lc 'echo hi']" <<<"$out" || fail "wlt1 transport: $out"
grep -qF "[ghosthive][incus exec bayan-test01 -- su - bt -c 'echo hi']" <<<"$out" || fail "bayan-test01 transport: $out"
grep -q 'a command with a single quote cannot be sent' <<<"$out" && grep -q '^rc=2$' <<<"$out" || fail "a quote was not refused: $out"
grep -q "unknown host 'nowhere'" <<<"$out" || fail "an unknown host was not refused: $out"
grep -qE '^wp1 +[0-9]+G +[0-9]+ +[0-9]+ ' <<<"$out" && grep -q '^conf rc=1$' <<<"$out" || fail "host_conf: $out"

# fetch_changes: a stub ssh runs the command here, the host's home being $rh. A missing count, a tar that disagrees with the
# count and a worktree changed during the run fail; 0 is "no changed files"; a good tar lands in the worktree.
rh="$tmp/rh"; mkdir -p "$rh/code/.hosts" "$tmp/sbin"
printf '#!/bin/sh\nwhile [ "$1" != -- ]; do shift; done; shift; exec "$@"\n' > "$tmp/sbin/wsl"
printf '#!/bin/bash\nexport HOME="%s" PATH="%s/sbin:$PATH"; exec bash -c "${@: -1}"\n' "$rh" "$tmp" > "$tmp/rssh"
chmod +x "$tmp/sbin/wsl" "$tmp/rssh"
w="$tmp/wt"; mkdir -p "$w"; git -C "$w" init -q; echo x > "$w/x"; git -C "$w" add x
git -C "$w" -c user.name=t -c user.email=t@example.com -c core.hooksPath=/dev/null commit -qm one; wsha=$(git -C "$w" rev-parse HEAD)
rt="$rh/code/.hosts/c-changes.tar"
fc() { HOSTS_SSH="$tmp/rssh" bash -c ". '$root/scripts/hosts/lib.sh'; fetch_changes wp1 '~/code/.hosts/c-changes.tar' '$tmp/got.tar' '$w' $wsha" 2>&1; }
rc=0; out="$(fc)" || rc=$?
[ $rc = 1 ] && grep -q 'fetching the change count from wp1 failed' <<<"$out" || fail "fetch_changes, no count (exit $rc): $out"
echo 0 > "$rt.n"; rc=0; out="$(fc)" || rc=$?
[ $rc = 0 ] && grep -q 'no changed files' <<<"$out" || fail "fetch_changes, count 0 (exit $rc): $out"
mkdir -p "$tmp/src"; echo new > "$tmp/src/a.txt"; tar -cf "$rt" -C "$tmp/src" a.txt
echo 2 > "$rt.n"; rc=0; out="$(fc)" || rc=$?
[ $rc = 1 ] && grep -q 'lists 1 files, pack counted 2' <<<"$out" && [ ! -e "$w/a.txt" ] || fail "fetch_changes, short tar (exit $rc): $out"
echo 1 > "$rt.n"; echo edit >> "$w/x"; rc=0; out="$(fc)" || rc=$?
[ $rc = 1 ] && grep -q 'moved or changed during the run' <<<"$out" && [ ! -e "$w/a.txt" ] || fail "fetch_changes, dirty worktree (exit $rc): $out"
git -C "$w" checkout -q -- x; rc=0; out="$(fc)" || rc=$?
[ $rc = 0 ] && grep -q '1 files into' <<<"$out" && [ "$(cat "$w/a.txt")" = new ] || fail "fetch_changes, one file (exit $rc): $out"

# run.sh and fan-suite.sh refuse bad arguments with exit 2 before reaching a host (HOSTS_SSH would fail the test if called)
cd "$root"
for a in "--host wp1" "--host nowhere check" "--host wp1 bogus" "--host wp1 --commit x regen" "--host wp1 golden a'b" "--host wp1 --ref no-such-ref-zz suite"; do
  rc=0; out="$(HOSTS_SSH=false bash scripts/hosts/run.sh $a 2>&1)" || rc=$?
  [ $rc = 2 ] || fail "run.sh $a exited $rc, not 2: $out"
done
# these exit 2 from the stub transport too, so the message is what shows the check ran
rc=0; out="$(HOSTS_SSH=false bash scripts/hosts/run.sh --host wp1 --update suite 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q -- '--update is for golden' <<<"$out" || fail "run.sh --update suite (exit $rc): $out"
rc=0; out="$(HOSTS_SSH=false bash scripts/hosts/run.sh --host wp1 --mem "4'G" check 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "holds a character other than" <<<"$out" || fail "run.sh --mem with a quote (exit $rc): $out"
rc=0; out="$(HOSTS_SSH=false bash scripts/hosts/run.sh --host wp1 golden 'a;b' 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "'a;b' holds a character other than" <<<"$out" || fail "run.sh golden 'a;b' (exit $rc): $out"
rc=0; out="$(HOSTS_SSH=false bash scripts/hosts/run.sh --host wp1 --clone ../code check 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "bad clone name '../code'" <<<"$out" || fail "run.sh --clone ../code (exit $rc): $out"
rc=0; out="$(bash scripts/hosts/in-clone.sh --clone .. check 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "bad clone name '..'" <<<"$out" || fail "in-clone --clone .. (exit $rc): $out"
for c in .hosts .x; do
  rc=0; out="$(HOSTS_SSH=false bash scripts/hosts/run.sh --host wp1 --clone "$c" check 2>&1)" || rc=$?
  [ $rc = 2 ] && grep -q "bad clone name '$c'" <<<"$out" || fail "run.sh --clone $c (exit $rc): $out"
  rc=0; out="$(bash scripts/hosts/in-clone.sh --clone "$c" check 2>&1)" || rc=$?
  [ $rc = 2 ] && grep -q "bad clone name '$c'" <<<"$out" || fail "in-clone --clone $c (exit $rc): $out"
done
rc=0; out="$(HOSTS_SSH=false bash scripts/hosts/fan-suite.sh --hosts nowhere 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "'nowhere' is not in hosts.conf" <<<"$out" || fail "fan-suite unknown host (exit $rc): $out"
rc=0; bash scripts/hosts/in-clone.sh bogus >/dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "in-clone unknown step exited $rc"
# two run.sh bundle steps at once (own repo with a stub host): each bundles its own commit under its own ref, none is left behind
cr="$tmp/crepo"; mkdir -p "$cr"; cp -R "$root/scripts" "$cr/scripts"; cp "$root/.zig-version" "$cr/"
git -C "$cr" init -q -b dev; git -C "$cr" -c user.name=t -c user.email=t@t add -A >/dev/null
git -C "$cr" -c user.name=t -c user.email=t@t -c core.hooksPath=/dev/null commit -q -m one
git -C "$cr" -c user.name=t -c user.email=t@t -c core.hooksPath=/dev/null commit -q --allow-empty -m two
ca=$(git -C "$cr" rev-parse HEAD~1); cb=$(git -C "$cr" rev-parse HEAD)
mkdir -p "$tmp/cgot"
cat > "$tmp/cssh" <<EOS
#!/bin/bash
cmd="\${*: -1}"
case "\$cmd" in
  *"cat > "*.bundle.part*) sleep 1; cat > "$tmp/cgot/\$\$.bundle" ;;
  *in-clone.sh*) cat >/dev/null; echo "result suite rc=0 1s" ;;
  *) cat >/dev/null ;;
esac
EOS
chmod +x "$tmp/cssh"
for c in $ca $cb; do
  (cd "$cr" && HOSTS_SSH="$tmp/cssh" bash scripts/hosts/run.sh --host wp1 --ref "$c" --clone "cc$c" --log "$tmp/cl-$c.log" suite >"$tmp/co-$c" 2>&1 && echo 0 > "$tmp/crc-$c" || echo 1 > "$tmp/crc-$c") &
done
wait
for c in $ca $cb; do [ "$(cat "$tmp/crc-$c")" = 0 ] || fail "concurrent run.sh $c exited $(cat "$tmp/crc-$c"): $(cat "$tmp/co-$c" 2>&1)"; done
[ "$(ls "$tmp/cgot" | wc -l | tr -d ' ')" = 2 ] || fail "concurrent run.sh sent $(ls "$tmp/cgot" | wc -l) bundles"
for c in $ca $cb; do
  hit=0; for b in "$tmp"/cgot/*.bundle; do git bundle list-heads "$b" | grep -q "^$c refs/hosts/run-" && hit=1; done
  [ $hit = 1 ] || fail "no bundle holds $c under refs/hosts/run-<pid>"
done
[ -z "$(git -C "$cr" for-each-ref refs/hosts)" ] || fail "run.sh left a ref: $(git -C "$cr" for-each-ref refs/hosts)"
[ -z "$(ls "$cr/tmp/hosts"/*.bundle 2>/dev/null)" ] || fail "run.sh left a bundle file"

# Spec 039 R16: incremental bundle, zero-change no-bundle, fresh-clone fallback, and prepush --have-origin-refs
ir="$tmp/irepo"; mkdir -p "$ir"; cp -R "$root/scripts" "$ir/scripts"; cp "$root/.zig-version" "$ir/"
git -C "$ir" init -q -b dev
git -C "$ir" -c user.name=t -c user.email=t@example.com add -A >/dev/null
git -C "$ir" -c user.name=t -c user.email=t@example.com -c core.hooksPath=/dev/null commit -q -m c1
c1=$(git -C "$ir" rev-parse HEAD)
git -C "$ir" update-ref refs/remotes/origin/dev "$c1"
git -C "$ir" update-ref refs/remotes/origin/main "$c1"

# Fake remote home with a stub ssh that runs probe/put/in-clone commands locally against $ih
ih="$tmp/ihome"; mkdir -p "$ih/code/.hosts" "$tmp/igot"
cat > "$tmp/issh" <<EOS
#!/bin/bash
cmd="\${*: -1}"
case "\$cmd" in
  *"cat > "*.bundle.part*)
    cat > "$tmp/igot/last.bundle"
    echo sent >> "$tmp/igot/bundles.log" ;;
  *"cat > "*)
    cat >/dev/null ;;
  *"REMOTE_HEAD="*)
    if [ -d "$ih/code/warm/.git" ]; then
      git -C "$ih/code/warm" rev-parse -q --verify HEAD 2>/dev/null | sed 's/^/REMOTE_HEAD=/'
      git -C "$ih/code/warm" rev-parse -q --verify refs/heads/dev 2>/dev/null | sed 's/^/REMOTE_DEV=/'
      git -C "$ih/code/warm" rev-parse -q --verify refs/remotes/origin/dev 2>/dev/null | sed 's/^/REMOTE_ODEV=/'
      git -C "$ih/code/warm" rev-parse -q --verify refs/remotes/origin/main 2>/dev/null | sed 's/^/REMOTE_OMAIN=/'
    fi ;;
  *in-clone.sh*)
    echo "\$cmd" >> "$tmp/igot/inclone.log"
    echo "result suite rc=0 1s" ;;
  *) : ;;
esac
EOS
chmod +x "$tmp/issh"

# 1. Fresh clone: remote has no repo -> full bundle (no prerequisite)
(cd "$ir" && HOSTS_SSH="$tmp/issh" bash scripts/hosts/run.sh --host wp1 --ref "$c1" --log "$tmp/i1.log" suite >/dev/null 2>&1) || fail "fresh-clone run.sh failed"
[ "$(wc -l < "$tmp/igot/bundles.log" | tr -d ' ')" = 1 ] || fail "fresh clone did not send 1 bundle"
# Verify the bundle has no prerequisites (full bundle) and works to populate remote clone
git -C "$ir" bundle verify "$tmp/igot/last.bundle" >/dev/null 2>&1 || fail "fresh bundle failed verify"
git init -q "$ih/code/warm"
git -C "$ih/code/warm" fetch -q -f "$tmp/igot/last.bundle" '+refs/heads/*:refs/heads/*' '+refs/hosts/*:refs/hosts/*'
git -C "$ih/code/warm" checkout -q -f --detach "$c1"
git -C "$ih/code/warm" update-ref refs/heads/dev "$c1"

# 2. Incremental: remote is at c1 (HEAD & dev), local advances to c2 -> incremental bundle with prerequisite c1
echo change2 > "$ir/f2.txt"; git -C "$ir" add f2.txt
git -C "$ir" -c user.name=t -c user.email=t@example.com -c core.hooksPath=/dev/null commit -q -m c2
c2=$(git -C "$ir" rev-parse HEAD)
(cd "$ir" && HOSTS_SSH="$tmp/issh" bash scripts/hosts/run.sh --host wp1 --ref "$c2" --log "$tmp/i2.log" suite >/dev/null 2>&1) || fail "incremental run.sh failed"
[ "$(wc -l < "$tmp/igot/bundles.log" | tr -d ' ')" = 2 ] || fail "incremental did not send bundle"
# Remote clone at c1 can fetch incremental bundle and reach c2!
git -C "$ih/code/warm" fetch -q -f "$tmp/igot/last.bundle" '+refs/heads/*:refs/heads/*' '+refs/hosts/*:refs/hosts/*' || fail "remote clone could not fetch incremental bundle"
git -C "$ih/code/warm" checkout -q -f --detach "$c2"
[ "$(git -C "$ih/code/warm" rev-parse HEAD)" = "$c2" ] || fail "remote clone did not reach c2"
# An empty repo CANNOT verify the incremental bundle (proving it truly excluded c1)
git init -q "$tmp/empty-verify"
if git -C "$tmp/empty-verify" bundle verify "$tmp/igot/last.bundle" >/dev/null 2>&1; then
  fail "incremental bundle verified on an empty repo (was not incremental)"
fi

# 3. Zero-change: remote already has HEAD=c2 and dev=c2 -> no bundle sent, --bundle none passed
(cd "$ir" && HOSTS_SSH="$tmp/issh" bash scripts/hosts/run.sh --host wp1 --ref "$c2" --log "$tmp/i3.log" suite >/dev/null 2>&1) || fail "zero-change run.sh failed"
[ "$(wc -l < "$tmp/igot/bundles.log" | tr -d ' ')" = 2 ] || fail "zero-change sent a redundant bundle"
tail -n 1 "$tmp/igot/inclone.log" | grep -q -- '--bundle none' || fail "zero-change did not pass --bundle none: $(tail -n 1 "$tmp/igot/inclone.log")"

# 4. Prepush: bundles origin/dev and origin/main and passes --have-origin-refs
(cd "$ir" && HOSTS_SSH="$tmp/issh" bash scripts/hosts/run.sh --host wp1 --ref "$c2" --log "$tmp/i4.log" prepush >/dev/null 2>&1) || fail "prepush run.sh failed"
tail -n 1 "$tmp/igot/inclone.log" | grep -q -- '--have-origin-refs' || fail "prepush did not pass --have-origin-refs: $(tail -n 1 "$tmp/igot/inclone.log")"
git bundle list-heads "$tmp/igot/last.bundle" | grep -q 'refs/remotes/origin/dev' || fail "prepush bundle missing refs/remotes/origin/dev"
git bundle list-heads "$tmp/igot/last.bundle" | grep -q 'refs/remotes/origin/main' || fail "prepush bundle missing refs/remotes/origin/main"

# Spec 039 R17: LRU zig cache trim evicts oldest entries down to 75% watermark while keeping newest
lh="$tmp/lru-home"; mkdir -p "$lh/code/.hosts/zig-cache/o"
for i in 1 2 3 4 5 6; do
  mkdir -p "$lh/code/.hosts/zig-cache/o/e$i"
  dd if=/dev/zero of="$lh/code/.hosts/zig-cache/o/e$i/data" bs=1048576 count=1 2>/dev/null
  touch -t "20200101000$i" "$lh/code/.hosts/zig-cache/o/e$i"
done
# Extract and run lru_trim_dir from in-clone.sh against our 6 MB dir with cap=4 MB -> target=3 MB
lru_out=$(HOME="$lh" bash -c "
  eval \"\$(sed -n '/^lru_trim_dir()/,/^}/p' '$root/scripts/hosts/in-clone.sh')\"
  lru_trim_dir '$lh/code/.hosts/zig-cache' 4 3 '$lh/code/.hosts/zig-cache.lock' 'zig cache'
")
grep -q 'LRU-trimming to 3 MB' <<<"$lru_out" || fail "lru_trim_dir did not trim: $lru_out"
[ ! -e "$lh/code/.hosts/zig-cache/o/e1" ] && [ ! -e "$lh/code/.hosts/zig-cache/o/e2" ] || fail "oldest entries were not evicted"
[ -e "$lh/code/.hosts/zig-cache/o/e5" ] && [ -e "$lh/code/.hosts/zig-cache/o/e6" ] || fail "newest entries did not survive LRU trim"
after_mb=$(du -sm "$lh/code/.hosts/zig-cache" | awk '{print $1}')
[ "${after_mb:-99}" -le 3 ] || fail "zig-cache after trim is $after_mb MB, want <= 3 MB"

echo "hosts tests passed"
