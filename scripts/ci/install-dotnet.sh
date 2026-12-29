#!/usr/bin/env bash
# Installs the pinned .NET SDK into DEST and prints DEST (the dotnet root); checks the archive's sha512 first.
# Replaces actions/setup-dotnet (spec 015 handoff, T4), which resolved the newest 10.0 SDK on each run.
# Usage: install-dotnet.sh DEST   (DOTNET_RID picks the SDK rid; tests only: DOTNET_BASE_URL replaces https://builds.dotnet.microsoft.com/dotnet/Sdk, DOTNET_SHA512 the pinned sum)
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
version=10.0.404  # the SDK the sums below belong to
wanted="$(sed -nE 's/.*"version": *"([0-9]+\.[0-9]+)\..*/\1/p' "$root/global.json")"
if [ "${version%.*}" != "$wanted" ]; then
  echo "install-dotnet: global.json asks for $wanted.x but the sums here are for $version; copy a $wanted SDK's from https://builds.dotnet.microsoft.com/dotnet/release-metadata/$wanted/releases.json" >&2
  exit 1
fi
dest="${1:?usage: install-dotnet.sh DEST}"
base="${DOTNET_BASE_URL:-https://builds.dotnet.microsoft.com/dotnet/Sdk}"

# From https://builds.dotnet.microsoft.com/dotnet/release-metadata/10.0/releases.json, SDK 10.0.404.
# The host picks the SDK; DOTNET_RID names one instead (release.yml: Git Bash on windows-11-arm is x64 under
# emulation, so uname there does not say arm64).
case "$(uname -s)-$(uname -m)" in
  Linux-x86_64) host=linux-x64 ;;
  Linux-aarch64) host=linux-arm64 ;;
  Darwin-arm64) host=osx-arm64 ;;
  Darwin-x86_64) host=osx-x64 ;;
  MINGW*-x86_64|MSYS*-x86_64) host=win-x64 ;;
  MINGW*-aarch64|MSYS*-aarch64) host=win-arm64 ;;
  *) host="" ;;
esac
rid="${DOTNET_RID:-$host}"
case "$rid" in
  linux-x64)   ext=tar.gz; sum=577d0eb17fec33d029104c5c63a1ab0accc3e28776274abef2218dbac5af18d2109b5406d26b31d76f5c245215e3ba0926a94c20246c672c41847c9e1eb1dc50 ;;
  linux-arm64) ext=tar.gz; sum=3533a3869da219cac45c567aadac3d8e96cdf1c6a04fe1c1d5fdeefea5d45af8424488f0144730d11b4a751f7ad546fb11e4c2b2725cd8401efee726711f8f11 ;;
  osx-arm64)   ext=tar.gz; sum=1c9a13f625d0c08f08ef5a53597bababe3d2473527e98db2199210940c69dd5fc599a39a4d7c30ebf297ca2334a81b2f64b9bf05ff99585de9af4a5d85215e96 ;;
  osx-x64)     ext=tar.gz; sum=88ca5dac50562b619f852b1b9845f85243f00434be52d2149db18ab4dc05f527f3fca8e1dac82e87b9eeb46a98de1ba4a6d612714caf2222f37b95aeebb611b6 ;;
  win-x64)     ext=zip;    sum=330ddd2665b43cd2e428216a0d8ea1ac7bb19b5434fdc530e62010dc3b52823a620bf95489d628e1ed6f5122401793ee4887cca4a019122361a1231497f632ee ;;
  win-arm64)   ext=zip;    sum=55c041098c709c898d416eaea9a56ab1d17ee884167b2093a5b3d68935a283d15ea796a880b9cf281baccdab56eae1537fae91627f480a68dec081734f535cf5 ;;
  *) echo "install-dotnet: no pinned SDK $version for ${DOTNET_RID:-$(uname -s)-$(uname -m)}" >&2; exit 1 ;;
esac
name="dotnet-sdk-$version-$rid"
sum="${DOTNET_SHA512:-$sum}"

# Skip download if the pinned version is already present (e.g. restored from CI cache).
dotnet_bin=""
if [ -x "$dest/dotnet" ]; then dotnet_bin="$dest/dotnet"
elif [ -x "$dest/dotnet.exe" ]; then dotnet_bin="$dest/dotnet.exe"; fi
if [ -n "$dotnet_bin" ] && [ "$("$dotnet_bin" --version 2>/dev/null || true)" = "$version" ]; then
  echo "$version" >&2
  echo "$dest"
  exit 0
fi

mkdir -p "$dest"
archive="$dest/$name.$ext"
curl -fsSL --retry 3 -o "$archive" "$base/$version/$name.$ext"
if command -v sha512sum >/dev/null; then got="$(sha512sum < "$archive" | cut -d' ' -f1)"; else got="$(shasum -a 512 < "$archive" | cut -d' ' -f1)"; fi # stdin: see install-zig.sh
if [ "$got" != "$sum" ]; then
  echo "install-dotnet: sha512 mismatch for $name.$ext: got $got, want $sum" >&2
  rm -f "$archive"; exit 1
fi
case "$ext" in
  zip) unzip -q -o "$archive" -d "$dest" ;;
  *)   tar -xzf "$archive" -C "$dest" ;;
esac
rm -f "$archive"
"$dest/dotnet" --version >&2
echo "$dest"
