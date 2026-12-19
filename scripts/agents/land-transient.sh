# Sourced by scripts/agents/land-branch.sh and land-queue.sh: what a landing retries instead of failing the entry.
#   transient "<output>"           0 when a git command's output shows a lock another process holds for a moment
#                                  (.git/index.lock, a ref lock) or a network failure
#   host_transient <rc> <file>     0 when a run.sh run never got a result line from the host and its output shows a
#                                  transport failure (ssh exit 255, name resolution, a reset or refused connection)
# A test failure, a conflict or an env-check refusal is never transient here (env-check has its own wait in land-branch.sh).
LAND_TRANSIENT_RE='index\.lock|cannot lock ref|unable to (create|lock) .*\.lock|Unable to create .*\.lock|Unable to write (new )?index|Could not resolve host|Could not resolve hostname|Connection reset|Connection refused|Connection timed out|Operation timed out|Connection closed by|kex_exchange_identification|ssh_exchange_identification|Broken pipe|early EOF|the remote end hung up|Network is unreachable|No route to host'
transient() { printf '%s\n' "$1" | grep -aEq "$LAND_TRANSIENT_RE"; }
host_transient() {
  if grep -aq '^result ' "$2"; then grep -aq '^run.sh: fetching ' "$2"; return; fi  # the changes did not come back
  [ "$1" = 255 ] && return 0
  grep -aEq "$LAND_TRANSIENT_RE|transport rc=255|^host_up: .* (does not answer|did not answer)|^run.sh: (sending|fetching) " "$2"
}
