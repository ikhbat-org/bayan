#!/usr/bin/env bash
# Compiler release packaging, run by .github/workflows/release.yml (decision 2026-11-02: GitHub Release per v* tag).
#   package.sh check-tag <tag>                  exit 0 when <tag> is v + VERSION
#   package.sh release-flags <version>          the extra `gh release create` flags: --prerelease while the major is 0
#   package.sh check-dry-run-tag <tag>          exit 0 when <tag> is v<VERSION without -dev>-rc.<N> (workflow_dispatch only)
#   package.sh pack <rid> <publish-dir> <out>   <out>/bayan-<version>-<target>.tar.gz (.zip for Windows), bayan,
#                                               bayan-lsp (spec 019 R37) and bayan-mcp (Wave 3.1; .exe on Windows) inside a bayan-<version>-<target>/ folder with README.md, the docs
#                                               under share/doc/bayan/ (and LICENSE.md, warning when the repo has none, and NOTICE.md)
#   package.sh docs <out>                       <out>/bayan-<version>-docs.tar.gz, the docs and every other release doc
#                                               (version.sh `bayan_release_docs`) under bayan-<version>-docs/share/doc/bayan/
#   package.sh sums <dir>                       <dir>/SHA256SUMS over every archive in <dir>
#   package.sh notes <version>                  the CHANGELOG.md section `## [<version>]`, heading excluded, then the known limit (1.69 GB stage-2 build)
# Targets use bayan's own names (bayan dist): osx-arm64 -> macos-arm64, win-x64 -> windows-x64.
# The docs (docs/RELEASING.md): SPEC, GRAMMAR, STYLE, DIAGNOSTICS, STATUS and CHANGELOG, as <NAME>.md.
set -euo pipefail
# R13 (spec 020): a release never reuses a test result and records nothing; an inherited `on` is overridden.
export BAYAN_RESULT_CACHE=off

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
. "$root/scripts/release/version.sh"
limit='Known limit: the stage-2 build of `src/driver` peaks at 1.69 GB of memory.'
die() { echo "package: $*" >&2; exit 1; }
version() { bayan_version "$root"; }
# tar flags that drop the owner: bsdtar and GNU tar spell them differently.
if grep -q bsdtar <<<"$(tar --version 2>/dev/null)"; then own=(--uid 0 --gid 0 --uname "" --gname ""); else own=(--owner=0 --group=0 --numeric-owner); fi

# hexat <file> <offset> <n>: n bytes from offset as lowercase hex, in file order; le <hex>: the bytes reversed (a little-endian field).
hexat() { od -An -v -tx1 -j "$2" -N "$3" "$1" | tr -d ' \n'; }
le() { local h="$1" r=""; while [ -n "$h" ]; do r="${h:0:2}$r"; h="${h:2}"; done; printf '%s' "$r"; }

# check-machine <file> <rid>: the executable's header must name the machine of <rid> (the zig installed on a runner builds for
# its own host, so a wrong-arch bayan would still pass the smoke test on an emulated one).
check_machine() {
  local f="$1" rid="$2" want got magic pe
  case "$rid" in
    linux-x64) want=elf:003e ;; linux-arm64) want=elf:00b7 ;;
    osx-x64) want=macho:01000007 ;; osx-arm64) want=macho:0100000c ;;
    win-x64) want=pe:8664 ;; win-arm64) want=pe:aa64 ;;
  esac
  magic="$(hexat "$f" 0 4)"
  case "$magic" in
    7f454c46) got="elf:$(le "$(hexat "$f" 18 2)")" ;;
    cffaedfe) got="macho:$(le "$(hexat "$f" 4 4)")" ;;
    4d5a*)
      pe=$((16#$(le "$(hexat "$f" 60 4)")))
      [ "$(hexat "$f" "$pe" 4)" = 50450000 ] || die "$f has no PE signature at $pe"
      got="pe:$(le "$(hexat "$f" $((pe + 4)) 2)")" ;;
    *) die "$f is not an ELF, 64-bit Mach-O or PE executable (starts with $magic)" ;;
  esac
  [ "$got" = "$want" ] || die "$f is $got but $rid needs $want"
}

# docs <dir> [all]: the shipped docs into <dir>/share/doc/bayan/; with `all`, also every other release doc
# (version.sh `bayan_release_docs`) under its path below docs/.
docs() {
  local d="$1/share/doc/bayan" pair doc
  mkdir -p "$d"
  for pair in SPEC:docs/bayan-spec.md GRAMMAR:docs/bayan-grammar.md STYLE:docs/bayan-style.md \
    DIAGNOSTICS:docs/DIAGNOSTICS.md STATUS:docs/STATUS.md CHANGELOG:CHANGELOG.md; do
    [ -f "$root/${pair#*:}" ] || die "${pair#*:} not found"
    cp "$root/${pair#*:}" "$d/${pair%%:*}.md"
  done
  [ "${2:-}" = all ] || return 0
  for doc in $bayan_release_docs; do
    case " $bayan_header_docs " in *" $doc "*) continue ;; esac
    [ -f "$root/$doc" ] || die "$doc not found"
    mkdir -p "$d/$(dirname "${doc#docs/}")"
    cp "$root/$doc" "$d/${doc#docs/}"
  done
}

case "${1:-}" in
  check-tag)
    tag="${2:?usage: package.sh check-tag <tag>}"; v="$(version)"
    [ "$tag" = "v$v" ] || die "tag $tag does not match VERSION $v (expected v$v)"
    case "$v" in *-*) die "VERSION $v is a prerelease; set the release version before tagging" ;; esac
    echo "$v" ;;
  release-flags)
    v="${2:?usage: package.sh release-flags <version>}"
    case "$v" in 0.*) echo --prerelease ;; esac ;;
  check-dry-run-tag)
    # A dispatch dry run: v<VERSION without -dev>-rc.<N> is accepted; a pushed tag keeps the exact check-tag.
    tag="${2:?usage: package.sh check-dry-run-tag <tag>}"; base="$(version)"; base="${base%-dev}"
    grep -Eqx "v$(printf '%s' "$base" | sed 's/\./\\./g')-rc\.[0-9]+" <<<"$tag" \
      || die "dry-run tag $tag is not v$base-rc.N (VERSION $(version))"
    echo "$base" ;;
  pack)
    rid="${2:?usage: package.sh pack <rid> <publish-dir> <out>}"; pub="${3:?}"; out="${4:?}"
    case "$rid" in
      linux-x64|linux-arm64) target="$rid"; exe=bayan; lsp=bayan-lsp; mcp=bayan-mcp; ext=tar.gz ;;
      osx-x64|osx-arm64) target="macos-${rid#osx-}"; exe=bayan; lsp=bayan-lsp; mcp=bayan-mcp; ext=tar.gz ;;
      win-x64|win-arm64) target="windows-${rid#win-}"; exe=bayan.exe; lsp=bayan-lsp.exe; mcp=bayan-mcp.exe; ext=zip ;;
      *) die "unknown rid $rid" ;;
    esac
    for f in "$exe" "$lsp" "$mcp"; do
      [ -f "$pub/$f" ] || die "$pub/$f not found"
      check_machine "$pub/$f" "$rid"
    done
    v="$(version)"; name="bayan-$v-$target"
    mkdir -p "$out"; out="$(cd "$out" && pwd)"
    stage="$out/.stage-$target"; rm -rf "$stage"; mkdir -p "$stage/$name"
    cp "$pub/$exe" "$pub/$lsp" "$pub/$mcp" "$stage/$name/"
    cp "$root/README.md" "$stage/$name/"
    if [ -f "$root/LICENSE.md" ]; then cp "$root/LICENSE.md" "$stage/$name/"; else echo "::warning::package: the repo has no LICENSE.md; $name ships without one" >&2; fi
    if [ -f "$root/NOTICE.md" ]; then cp "$root/NOTICE.md" "$stage/$name/"; fi
    docs "$stage/$name"
    # Reproducible tar.gz: fixed mtimes (UTC), sorted members, no owner ids, no gzip header time. The zip is not
    # reproducible yet (member order and extra fields are the archiver's; 0.4.0 audit 15 #5, work/todo.md).
    TZ=UTC find "$stage" -exec touch -t 198001010000 {} +
    if [ "$ext" = zip ]; then
      # bsdtar writes zip: System32's on Windows runners, the system tar on macOS; else Info-ZIP.
      if [ -n "${SYSTEMROOT:-}" ] && [ -x "$SYSTEMROOT/System32/tar.exe" ]; then (cd "$stage" && "$SYSTEMROOT/System32/tar.exe" -a -cf "$out/$name.zip" "$name")
      elif grep -q bsdtar <<<"$(tar --version 2>/dev/null)"; then (cd "$stage" && tar -a -cf "$out/$name.zip" "$name")
      else (cd "$stage" && zip -qr "$out/$name.zip" "$name"); fi
    else
      (cd "$stage" && find "$name" | LC_ALL=C sort | COPYFILE_DISABLE=1 tar -cf - --no-recursion -T - "${own[@]}" | gzip -n > "$out/$name.tar.gz")
    fi
    rm -rf "$stage"
    echo "$out/$name.$ext" ;;
  docs)
    out="${2:?usage: package.sh docs <out>}"
    v="$(version)"; name="bayan-$v-docs"
    mkdir -p "$out"; out="$(cd "$out" && pwd)"
    stage="$out/.stage-docs"; rm -rf "$stage"; mkdir -p "$stage/$name"
    docs "$stage/$name" all
    TZ=UTC find "$stage" -exec touch -t 198001010000 {} +
    (cd "$stage" && find "$name" | LC_ALL=C sort | COPYFILE_DISABLE=1 tar -cf - --no-recursion -T - "${own[@]}" | gzip -n > "$out/$name.tar.gz")
    rm -rf "$stage"
    echo "$out/$name.tar.gz" ;;
  sums)
    dir="${2:?usage: package.sh sums <dir>}"
    ( cd "$dir"
      set -- bayan-*.tar.gz bayan-*.zip
      files=(); for f in "$@"; do [ -f "$f" ] && files+=("$f"); done
      [ ${#files[@]} -gt 0 ] || die "no archives in $dir"
      if command -v sha256sum >/dev/null; then sha256sum "${files[@]}"; else shasum -a 256 "${files[@]}"; fi > SHA256SUMS )
    echo "$dir/SHA256SUMS" ;;
  notes)
    v="${2:?usage: package.sh notes <version>}"
    notes="$(awk -v h="## [$v]" 'index($0, h) == 1 { on = 1; next } on && /^## \[/ { exit } on' "$root/CHANGELOG.md")"
    [ -n "$(printf '%s' "$notes" | tr -d '[:space:]')" ] || die "CHANGELOG.md has no ## [$v] section"
    printf '%s\n' "$notes"
    # Known limit (Q31) until the per-phase arenas land after 0.3.0; docs/RELEASING.md states it too.
    printf '\n%s\n' "$limit" ;;
  *) die "usage: package.sh check-tag|check-dry-run-tag|pack|docs|sums|notes …" ;;
esac
