#!/usr/bin/env bash
# package.sh on a fixture repo: tag check, archive names and layout per rid (docs under share/doc/bayan/), the docs
# archive (every release doc), SHA256SUMS, CHANGELOG notes, refusals.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
t="$root/tmp/release-package-test"
rm -rf "$t" && mkdir -p "$t/repo/scripts/release" "$t/repo/docs"
trap 'rm -rf "$t"' EXIT
cp "$root/scripts/release/package.sh" "$root/scripts/release/version.sh" "$t/repo/scripts/release/"
s="$t/repo/scripts/release/package.sh"
fail() { echo "FAIL: $1" >&2; exit 1; }
setv() { printf '%s\n' "$1" > "$t/repo/VERSION"; }
setv 1.2.3
echo readme > "$t/repo/README.md"
for d in bayan-spec bayan-grammar bayan-style DIAGNOSTICS STATUS; do echo "$d" > "$t/repo/docs/$d.md"; done
. "$t/repo/scripts/release/version.sh"
# The other release docs, each holding its path; the docs archive ships them under share/doc/bayan/<path below docs/>.
extra=""
for d in $bayan_release_docs; do
  case " $bayan_header_docs " in *" $d "*) continue ;; esac
  mkdir -p "$t/repo/$(dirname "$d")"; echo "$d" > "$t/repo/$d"; extra="$extra share/doc/bayan/${d#docs/}"
done
docs=" share/ share/doc/ share/doc/bayan/ share/doc/bayan/CHANGELOG.md share/doc/bayan/DIAGNOSTICS.md share/doc/bayan/GRAMMAR.md"
docs="$docs share/doc/bayan/SPEC.md share/doc/bayan/STATUS.md share/doc/bayan/STYLE.md"
printf '# Changelog\n\n## [Unreleased]\n\n## [1.2.3] - 2026-11-02\n\n### Added\n- one\n\n## [1.2.2]\n- old\n' > "$t/repo/CHANGELOG.md"

[ "$(bash "$s" check-tag v1.2.3)" = 1.2.3 ] || fail "matching tag refused"
out="$(bash "$s" check-tag v1.2.4 2>&1)" && fail "wrong tag accepted"
grep -q "does not match VERSION 1.2.3" <<<"$out" || fail "no mismatch message: $out"
setv 1.3.0-dev
out="$(bash "$s" check-tag v1.3.0-dev 2>&1)" && fail "prerelease version accepted"
grep -q "is a prerelease" <<<"$out" || fail "no prerelease message: $out"
setv x
out="$(bash "$s" check-tag v1.2.3 2>&1)" && fail "malformed VERSION accepted"
grep -q "VERSION holds 'x'" <<<"$out" || fail "no malformed-VERSION message: $out"
setv 1.2.3
[ "$(bash "$s" release-flags 0.3.0)" = --prerelease ] || fail "0.x release not marked prerelease"
[ -z "$(bash "$s" release-flags 1.2.3)" ] || fail "1.x release marked prerelease"
# check-dry-run-tag: v<VERSION without -dev>-rc.<N>, for a dispatch only.
[ "$(bash "$s" check-dry-run-tag v1.2.3-rc.1)" = 1.2.3 ] || fail "dry-run tag refused for VERSION 1.2.3"
setv 1.2.3-dev
[ "$(bash "$s" check-dry-run-tag v1.2.3-rc.12)" = 1.2.3 ] || fail "dry-run tag refused for VERSION 1.2.3-dev"
for bad in v1.2.4-rc.1 v1.2.3 v1.2.3-dev v1.2.3-rc v1.2.3-rc. v1.2.3-rc.x v1.2.3-rc.1x v1.2.3-rc.1.2 1.2.3-rc.1 v1.2.30-rc.1 v1x2y3-rc.1; do
  out="$(bash "$s" check-dry-run-tag "$bad" 2>&1)" && fail "dry-run tag $bad accepted"
  grep -q "is not v1.2.3-rc.N" <<<"$out" || fail "no dry-run message for $bad: $out"
done
setv 1.3.0-beta
bash "$s" check-dry-run-tag v1.3.0-rc.1 2>/dev/null && fail "dry-run tag accepted for a non-dev suffix"
setv 1.2.3

# mkexe <fmt> <machine hex, big-endian as printed by od> <path>: a header-only fake executable.
mkexe() {
  mkdir -p "$(dirname "$3")"
  case "$1" in
    elf) printf '\177ELF\002\001\001\000\000\000\000\000\000\000\000\000\002\000' > "$3"; printf "\\x${2:2:2}\\x${2:0:2}" >> "$3" ;;
    macho) printf '\317\372\355\376' > "$3"; printf "\\x${2:6:2}\\x${2:4:2}\\x${2:2:2}\\x${2:0:2}" >> "$3" ;;
    pe) { printf 'MZ'; head -c 58 /dev/zero; printf '\100\000\000\000'; printf "PE\\0\\0\\x${2:2:2}\\x${2:0:2}"; } > "$3" ;;
    junk) printf 'bin' > "$3" ;;
  esac
}
mkexe macho 0100000c "$t/pub/unix/bayan"; mkexe pe aa64 "$t/pub/win/bayan.exe"
mkexe elf 003e "$t/pub/linux/bayan"
mkexe macho 0100000c "$t/pub/unix/bayan-lsp"; mkexe pe aa64 "$t/pub/win/bayan-lsp.exe"; mkexe elf 003e "$t/pub/linux/bayan-lsp"
mkexe macho 0100000c "$t/pub/unix/bayan-mcp"; mkexe pe aa64 "$t/pub/win/bayan-mcp.exe"; mkexe elf 003e "$t/pub/linux/bayan-mcp"
bash "$s" pack osx-arm64 "$t/pub/unix" "$t/out" >/dev/null 2>"$t/warn"
grep -q "::warning::package: the repo has no LICENSE.md" "$t/warn" || fail "no missing-LICENSE warning: $(cat "$t/warn")"
echo license > "$t/repo/LICENSE.md"; echo notice > "$t/repo/NOTICE.md"
bash "$s" pack osx-arm64 "$t/pub/unix" "$t/out-lic" >/dev/null 2>"$t/warn"
[ ! -s "$t/warn" ] || fail "a warning with LICENSE.md present: $(cat "$t/warn")"
[ "$(tar -xzOf "$t/out-lic/bayan-1.2.3-macos-arm64.tar.gz" bayan-1.2.3-macos-arm64/LICENSE.md)" = license ] || fail "archive lacks LICENSE.md"
[ "$(tar -xzOf "$t/out-lic/bayan-1.2.3-macos-arm64.tar.gz" bayan-1.2.3-macos-arm64/NOTICE.md)" = notice ] || fail "archive lacks NOTICE.md"
rm "$t/repo/LICENSE.md" "$t/repo/NOTICE.md"
bash "$s" pack linux-x64 "$t/pub/linux" "$t/out" >/dev/null 2>>"$t/warn"
bash "$s" pack win-arm64 "$t/pub/win" "$t/out" >/dev/null 2>>"$t/warn"
[ -f "$t/out/bayan-1.2.3-macos-arm64.tar.gz" ] && [ -f "$t/out/bayan-1.2.3-linux-x64.tar.gz" ] || fail "tar.gz names wrong: $(ls "$t/out")"
[ -f "$t/out/bayan-1.2.3-windows-arm64.zip" ] || fail "zip name wrong: $(ls "$t/out")"
layout() { local p="$1" e w=""; shift; for e in "" "$@"; do w="$w$p/$e "; done; printf '%s' "$w"; }
[ "$(tar -tzf "$t/out/bayan-1.2.3-macos-arm64.tar.gz" | LC_ALL=C sort | tr '\n' ' ')" = "$(layout bayan-1.2.3-macos-arm64 README.md bayan bayan-lsp bayan-mcp $docs)" ] \
  || fail "tar layout: $(tar -tzf "$t/out/bayan-1.2.3-macos-arm64.tar.gz")"
unzip -l "$t/out/bayan-1.2.3-windows-arm64.zip" > "$t/zip-list"
grep -q "bayan-1.2.3-windows-arm64/bayan.exe" "$t/zip-list" || fail "zip lacks the exe"
grep -q "bayan-1.2.3-windows-arm64/bayan-lsp.exe" "$t/zip-list" || fail "zip lacks bayan-lsp.exe"
grep -q "bayan-1.2.3-windows-arm64/bayan-mcp.exe" "$t/zip-list" || fail "zip lacks bayan-mcp.exe"
grep -q "bayan-1.2.3-windows-arm64/share/doc/bayan/STATUS.md" "$t/zip-list" || fail "zip lacks the docs"
[ "$(tar -xzOf "$t/out/bayan-1.2.3-linux-x64.tar.gz" bayan-1.2.3-linux-x64/share/doc/bayan/SPEC.md)" = bayan-spec ] || fail "SPEC.md is not docs/bayan-spec.md"
bash "$s" docs "$t/out" >/dev/null
want="$(for f in $docs $extra; do case "$f" in (*/) ;; (*) echo "bayan-1.2.3-docs/$f" ;; esac; done | LC_ALL=C sort | tr '\n' ' ')"
[ "$(tar -tzf "$t/out/bayan-1.2.3-docs.tar.gz" | grep -v '/$' | LC_ALL=C sort | tr '\n' ' ')" = "$want" ] \
  || fail "docs archive files: $(tar -tzf "$t/out/bayan-1.2.3-docs.tar.gz")"
for d in $bayan_release_docs; do
  case " $bayan_header_docs " in *" $d "*) continue ;; esac
  [ "$(tar -xzOf "$t/out/bayan-1.2.3-docs.tar.gz" "bayan-1.2.3-docs/share/doc/bayan/${d#docs/}")" = "$d" ] || fail "docs archive ${d#docs/}"
done
[ "$(tar -xzOf "$t/out/bayan-1.2.3-docs.tar.gz" bayan-1.2.3-docs/share/doc/bayan/CHANGELOG.md)" = "$(cat "$t/repo/CHANGELOG.md")" ] || fail "docs archive CHANGELOG.md"
[ -z "$(ls -A "$t/out" | grep '^\.stage' || true)" ] || fail "staging left behind"
# The tar.gz archives are byte-reproducible: a second run, later, makes the same bytes (the zip is not yet: work/todo.md, 0.4.0 audit 15 #5).
sleep 2
bash "$s" pack osx-arm64 "$t/pub/unix" "$t/rep" >/dev/null 2>&1
bash "$s" docs "$t/rep" >/dev/null
for f in bayan-1.2.3-macos-arm64.tar.gz bayan-1.2.3-docs.tar.gz; do
  cmp -s "$t/out/$f" "$t/rep/$f" || fail "$f is not reproducible"
done
mv "$t/repo/docs/STATUS.md" "$t/STATUS.md"
out="$(bash "$s" docs "$t/out2" 2>&1)" && fail "missing doc accepted"
grep -q "docs/STATUS.md not found" <<<"$out" || fail "no missing-doc message: $out"
mv "$t/STATUS.md" "$t/repo/docs/STATUS.md"
mv "$t/repo/docs/laws/README.md" "$t/laws-README.md"
out="$(bash "$s" docs "$t/out2" 2>&1)" && fail "missing release doc accepted"
grep -q "docs/laws/README.md not found" <<<"$out" || fail "no missing-release-doc message: $out"
bash "$s" pack linux-x64 "$t/pub/linux" "$t/out3" >/dev/null 2>&1 || fail "pack needs a release doc outside the six"
mv "$t/laws-README.md" "$t/repo/docs/laws/README.md"
out="$(bash "$s" pack win-x64 "$t/pub/unix" "$t/out" 2>&1)" && fail "missing exe accepted"
grep -q "bayan.exe not found" <<<"$out" || fail "no missing-exe message: $out"
# R37 & Wave 3.1: every archive holds bayan-lsp and bayan-mcp beside bayan, of the same machine.
mkdir -p "$t/nolsp"; cp "$t/pub/linux/bayan" "$t/pub/linux/bayan-mcp" "$t/nolsp/"
out="$(bash "$s" pack linux-x64 "$t/nolsp" "$t/out4" 2>&1)" && fail "missing bayan-lsp accepted"
grep -q "bayan-lsp not found" <<<"$out" || fail "no missing-bayan-lsp message: $out"
mkexe elf 00b7 "$t/nolsp/bayan-lsp"
out="$(bash "$s" pack linux-x64 "$t/nolsp" "$t/out4" 2>&1)" && fail "a wrong-arch bayan-lsp accepted"
grep -q "bayan-lsp is elf:00b7 but linux-x64 needs" <<<"$out" || fail "no bayan-lsp machine message: $out"
mkdir -p "$t/nomcp"; cp "$t/pub/linux/bayan" "$t/pub/linux/bayan-lsp" "$t/nomcp/"
out="$(bash "$s" pack linux-x64 "$t/nomcp" "$t/out4" 2>&1)" && fail "missing bayan-mcp accepted"
grep -q "bayan-mcp not found" <<<"$out" || fail "no missing-bayan-mcp message: $out"
mkexe elf 00b7 "$t/nomcp/bayan-mcp"
out="$(bash "$s" pack linux-x64 "$t/nomcp" "$t/out4" 2>&1)" && fail "a wrong-arch bayan-mcp accepted"
grep -q "bayan-mcp is elf:00b7 but linux-x64 needs" <<<"$out" || fail "no bayan-mcp machine message: $out"
# The machine guard: each format matching and mismatching, and an unknown format.
for row in "elf 003e linux-x64 linux-arm64" "elf 00b7 linux-arm64 linux-x64" "macho 01000007 osx-x64 osx-arm64" "macho 0100000c osx-arm64 osx-x64" \
  "pe 8664 win-x64 win-arm64" "pe aa64 win-arm64 win-x64"; do
  set -- $row; fmt=$1; mach=$2; good=$3; bad=$4; exe=bayan; case "$fmt" in pe) exe=bayan.exe ;; esac
  mkexe "$fmt" "$mach" "$t/g-$good/$exe"; mkexe "$fmt" "$mach" "$t/g-$good/bayan-lsp${exe#bayan}"; mkexe "$fmt" "$mach" "$t/g-$good/bayan-mcp${exe#bayan}"
  bash "$s" pack "$good" "$t/g-$good" "$t/gout" >/dev/null 2>&1 || fail "$good header refused for $good"
  out="$(bash "$s" pack "$bad" "$t/g-$good" "$t/gout" 2>&1)" && fail "$good header accepted for $bad"
  grep -q "needs" <<<"$out" || fail "no machine message for $good header as $bad: $out"
done
mkexe junk x "$t/g-junk/bayan"; mkexe junk x "$t/g-junk/bayan-lsp"; mkexe junk x "$t/g-junk/bayan-mcp"
out="$(bash "$s" pack linux-x64 "$t/g-junk" "$t/gout" 2>&1)" && fail "an unknown executable format accepted"
grep -q "is not an ELF, 64-bit Mach-O or PE executable" <<<"$out" || fail "no unknown-format message: $out"
out="$(bash "$s" pack freebsd-x64 "$t/pub/unix" "$t/out" 2>&1)" && fail "unknown rid accepted"

bash "$s" sums "$t/out" >/dev/null
[ "$(wc -l < "$t/out/SHA256SUMS" | tr -d ' ')" = 4 ] || fail "SHA256SUMS lines: $(cat "$t/out/SHA256SUMS")"
grep -q " bayan-1.2.3-docs.tar.gz$" "$t/out/SHA256SUMS" || fail "SHA256SUMS lacks the docs archive"
(cd "$t/out" && if command -v sha256sum >/dev/null; then sha256sum -c --quiet SHA256SUMS; else shasum -a 256 -c --quiet SHA256SUMS; fi) || fail "sums do not verify"
mkdir -p "$t/empty"; bash "$s" sums "$t/empty" 2>/dev/null && fail "sums over no archives accepted"

[ "$(bash "$s" notes 1.2.3)" = "$(printf '\n### Added\n- one\n\nKnown limit: the stage-2 build of `src/driver` peaks at 1.69 GB of memory.')" ] || fail "notes: $(bash "$s" notes 1.2.3)"
bash "$s" notes 9.9.9 2>/dev/null && fail "missing CHANGELOG section accepted"

# release.yml builds the shipped bayan as stage 2 from the bootstrap (stage 0 by bootstrap-build.sh, no .NET) and smoke-tests the exact `bayan <VERSION>` version line (spec 017 R5).
y="$root/.github/workflows/release.yml"
yline() { grep -nxF -m1 -- "$1" "$y" | cut -d: -f1 || true; } # the line number of a whole line, with its indent; empty when absent
l_build="$(yline '  build:')"; l_mg="$(yline '  memory-gate:')"
bline() { awk -v s="$l_build" -v e="$l_mg" 'NR>s && NR<e' "$y" | grep -nxF -m1 -- "$1" | cut -d: -f1 || true; }
l_pkg="$(bline '      - name: Package')"
l_zig="$(bline '        run: bash scripts/ci/install-zig.sh "$RUNNER_TEMP/zig" >> "$GITHUB_PATH"')"
l_s1="$(bline '          s1="$(bash scripts/bootstrap-build.sh)" || { tail -n 40 tmp/bootstrap-build/stage*.log; exit 1; }')"
l_s2="$(bline '          "$STAGE1" build --mode safe --package src -o publish/${{ matrix.exe }} src/driver')"
l_sm="$(bline '        run: ./publish/${{ matrix.exe }} --version | grep -Fx "bayan $(cat VERSION)"')"
[ -n "$l_build" ] && [ -n "$l_pkg" ] && [ -n "$l_mg" ] || fail "release.yml lacks the Package step or the memory-gate job"
[ -n "$l_zig" ] || fail "release.yml: no Install zig run in the build job"
[ -n "$l_s1" ] || fail "release.yml lacks the stage 1 build"
[ -n "$l_s2" ] || fail "release.yml lacks the stage 2 build"
[ -n "$l_sm" ] || fail "release.yml smoke test does not check the exact bayan <VERSION> line"
[ "$l_zig" -lt "$l_s1" ] && [ "$l_s1" -lt "$l_s2" ] && [ "$l_s2" -lt "$l_sm" ] && [ "$l_sm" -lt "$l_pkg" ] || fail "release.yml: zig, stage 1, stage 2, smoke test and Package are out of order"
grep -qxF -- '    needs: [version-check, gates-reuse, stage1-linux-x64]' "$y" || fail "build-linux-x64 job does not need [version-check, gates-reuse, stage1-linux-x64]"
grep -qxF -- '    needs: [version-check, gates-reuse, stage1-macos-arm64]' "$y" || fail "build job does not need [version-check, gates-reuse, stage1-macos-arm64]"
l_build_if="$(grep -nF -m1 -- "!cancelled() && needs.version-check.result == 'success' && needs.stage1-macos-arm64.result == 'success' && (github.event_name != 'push' || needs.gates-reuse.result == 'success')" "$y" | cut -d: -f1 || true)"
[ -n "$l_build" ] && [ -n "$l_build_if" ] && [ "$l_build_if" -gt "$l_build" ] && [ "$l_build_if" -lt "$l_mg" ] \
  || fail "build job does not gate on gates-reuse on tag push and stage1-macos-arm64 without blocking dry-run"
grep -qxF -- '    needs: [version-check, build-linux-x64, build, memory-gate, leak-check, filc, editor-gate, coverage, laws, gates-reuse, ddc, docs]' "$y" || fail "release job no longer needs version-check, build-linux-x64, build, memory-gate, leak-check, filc, editor-gate, coverage, laws, gates-reuse, ddc and docs"
# The dry run: workflow_dispatch with a version input, one tag value per job, the release job only on a tag push or a non-dry dispatch (which refuse-draft.sh stops).
for line in '  workflow_dispatch:' "      version: { description: 'Dry-run version (e.g. 0.3.0-rc.1)', required: true }" \
  "      RELEASE_TAG: \${{ github.event_name == 'workflow_dispatch' && format('v{0}', inputs.version) || github.ref_name }}" \
  '        run: bash scripts/release/package.sh check-tag "$RELEASE_TAG"' '        run: bash scripts/release/package.sh check-dry-run-tag "$RELEASE_TAG"'; do
  [ -n "$(yline "$line")" ] || fail "release.yml lacks the line: $line"
done
# The release job's condition (gates-reuse on a tag push, all seven verification gates on a non-dry dispatch) still restricts to push or non-dry dispatch.
grep -qF -- "((github.event_name == 'push' && needs.gates-reuse.result == 'success') || (github.event_name == 'workflow_dispatch' && !inputs.dry_run && needs.memory-gate.result == 'success' && needs.leak-check.result == 'success' && needs.filc.result == 'success' && needs.editor-gate.result == 'success' && needs.coverage.result == 'success' && needs.laws.result == 'success' && needs.ddc.result == 'success'))" "$y" || fail "release job runs on something other than a tag push with gates-reuse or a non-dry dispatch with all verification gates"
[ "$(grep -nF -m1 -- "github.event_name == 'push' && needs.gates-reuse.result == 'success'" "$y" | cut -d: -f1)" -gt "$(yline '  release:')" ] 2>/dev/null || fail "the dry-run-aware if: is not in the release job"
! grep -q 'inputs.version' <(grep -v '^      RELEASE_TAG:' "$y" | grep -v 'description:') || fail "release.yml reads inputs.version outside the RELEASE_TAG env"
echo PASS
