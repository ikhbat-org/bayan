# Sourced by scripts/hosts/run.sh on the working machine: how each test host is reached. bash 3.2.
#   host_up <host>                  starts the host when it is a VM; 0 when it answers
#   host_sh <host> <command>        runs <command> in a login bash as the host's test user; stdin passes through
#   host_put <host> <file> <path>   copies a local file to an absolute path on the host (over stdin: no Windows-side copy)
#   host_conf <host>                prints the host's hosts.conf line (name mem jobs disk-gb args...), exit 1 when unknown
# A <command> must hold no single quote: it rides inside one on the remote side. The host's own ssh config names wp1, wlt1
# and ghosthive; wlt1 runs WSL as non-root user sy (matching wp1), bayan-test01 is an incus VM on ghosthive, user bt.
# HOSTS_SSH (tests) replaces ssh.
hosts_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
hosts_ssh=${HOSTS_SSH:-ssh}
hosts_opts=(-o ConnectTimeout=30 -o ServerAliveInterval=60 -o LogLevel=ERROR)

host_conf() {
  awk -v h="$1" '$1 == h && $1 !~ /^#/ { print; found = 1 } END { exit !found }' "${HOSTS_CONF:-$hosts_dir/hosts.conf}"
}

host_sh() {
  case "$2" in (*"'"*) echo "host_sh: a command with a single quote cannot be sent: $2" >&2; return 2 ;; esac
  case "$1" in
    (wp1)          "$hosts_ssh" "${hosts_opts[@]}" wp1 "wsl -d Debian -- bash -lc '$2'" ;;
    (wlt1)         "$hosts_ssh" "${hosts_opts[@]}" wlt1 "wsl -u sy -- bash -lc '$2'" ;;
    (bayan-test01) "$hosts_ssh" "${hosts_opts[@]}" ghosthive "incus exec bayan-test01 -- su - bt -c '$2'" ;;
    (*) echo "host_sh: unknown host '$1' (wp1, wlt1, bayan-test01)" >&2; return 2 ;;
  esac
}

host_up() {
  case "$1" in
    (bayan-test01)
      "$hosts_ssh" "${hosts_opts[@]}" ghosthive "incus start bayan-test01 2>/dev/null; for i in \$(seq 60); do incus exec bayan-test01 -- true 2>/dev/null && exit 0; sleep 2; done; exit 1" \
        || { echo "host_up: bayan-test01 did not answer within 120 s" >&2; return 1; } ;;
  esac
  host_sh "$1" true || { echo "host_up: $1 does not answer" >&2; return 1; }
}

host_put() {
  host_sh "$1" "mkdir -p ${3%/*} && cat > $3.part && mv $3.part $3" < "$2"
}

# fetch_changes <host> <remote tar> <local tar> <worktree> <sha>: unpacks what in-clone.sh's pack left (<tar>.n holds the file
# count, the tar exists when it is above 0) into <worktree>, which must still be clean at <sha>. A failed fetch, a bad count or
# a tar that disagrees with the count returns 1: never read as "no changes".
fetch_changes() {
  local n got
  n=$(host_sh "$1" "cat $2.n" 2>/dev/null) || { echo "run.sh: fetching the change count from $1 failed" >&2; return 1; }
  case "$n" in (""|*[!0-9]*) echo "run.sh: bad change count '$n' from $1" >&2; return 1 ;; esac
  # the worktree was checked before the run, which takes minutes: check it again before writing into it
  [ "$(git -C "$4" rev-parse HEAD 2>/dev/null)" = "$5" ] && [ -z "$(git -C "$4" status --porcelain)" ] \
    || { echo "run.sh: $4 moved or changed during the run; the changes stay on $1 in $2" >&2; return 1; }
  if [ "$n" -gt 0 ]; then
    host_sh "$1" "cat $2" > "$3" 2>/dev/null || { echo "run.sh: fetching the changes from $1 failed" >&2; return 1; }
    got=$(tar -tf "$3" 2>/dev/null | wc -l | tr -d ' ')
    [ "$got" = "$n" ] || { echo "run.sh: the changes tar from $1 lists $got files, pack counted $n" >&2; return 1; }
    tar -xf "$3" -C "$4" || { echo "run.sh: unpacking the changes into $4 failed" >&2; return 1; }
    echo "run.sh: $n files into $4"
  else echo "run.sh: no changed files"; fi
}
