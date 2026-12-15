# Sourced by scripts/hosts/run.sh on the working machine: how each test host is reached. bash 3.2.
#   host_up <host>                  starts the host when it is a VM; 0 when it answers
#   host_sh <host> <command>        runs <command> in a login bash as the host's test user; stdin passes through
#   host_put <host> <file> <path>   copies a local file to an absolute path on the host (over stdin: no Windows-side copy)
#   host_conf <host>                prints the host's hosts.conf line (name mem jobs disk-gb args...), exit 1 when unknown
# A <command> must hold no single quote: it rides inside one on the remote side. The host's own ssh config names wp1, wlt1
# and ghosthive; bayan-test01 is an incus VM on ghosthive, user bt.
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
    (wlt1)         "$hosts_ssh" "${hosts_opts[@]}" wlt1 "wsl -- bash -lc '$2'" ;;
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
