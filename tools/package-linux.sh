#!/bin/bash
# Packs a Linux release from a finished build (tools/build.sh): SpyHunter2-<version>-Linux-x64.tar.xz.
#
#   tools/package-linux.sh v0.1.0 [--llvm /usr/lib/llvm-15]
#
# It holds no game data and no recompiled game code: the first start builds SpyHunter2.so from the player's own copy.
# --llvm names an LLVM install (the folder with bin/clang and bin/ld.lld). Its clang and lld go into compiler/llvm with
# the libraries they load, so the player needs no compiler; without it the release uses the player's. Build, and take
# LLVM, on the oldest system the release should run on: the glibc there is the oldest it runs with.
set -euo pipefail
version="${1:?usage: package-linux.sh <version> [--llvm <dir>]}"
llvm=""
if [ "${2:-}" = "--llvm" ]; then llvm="${3:?--llvm needs a folder}"; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
build="${SPY_BUILD_DIR:-$root/out/build/linux-release}"
name="SpyHunter2-$version-Linux-x64"
[ -x "$build/SpyHunter2" ] || { echo "Build first (tools/build.sh)."; exit 1; }

parent="$(mktemp -d)"
trap 'rm -rf "$parent"' EXIT
stage="$parent/$name"
mkdir -p "$stage/assets" "$stage/compiler"
cp "$build/SpyHunter2" "$build/libdxcompiler.so" "$root/README.md" "$root/recomplauncher.json" \
    "$root/sdk/THIRD_PARTY.txt" "$stage/"
# the compiler folder without its work folder, which holds generated game code
for part in xbe_recomp config include xdk; do cp -r "$build/compiler/$part" "$stage/compiler/"; done
strip --strip-debug "$stage/SpyHunter2" "$stage/compiler/xbe_recomp"

if [ -n "$llvm" ]; then
    mkdir -p "$stage/compiler/llvm/bin" "$stage/compiler/llvm/lib"
    cp -L "$llvm/bin/clang" "$llvm/bin/ld.lld" "$stage/compiler/llvm/bin/"
    # every library they load except the C and C++ runtimes, which each system has its own of
    for tool in clang ld.lld; do
        ldd "$stage/compiler/llvm/bin/$tool" | awk '$3 ~ /^\// { print $3 }' | while read -r lib; do
            case "$(basename "$lib")" in
                libc.so.* | libm.so.* | libdl.so.* | libpthread.so.* | librt.so.* | libstdc++.so.* | libgcc_s.so.*) ;;
                *) [ -e "$stage/compiler/llvm/lib/$(basename "$lib")" ] || cp -L "$lib" "$stage/compiler/llvm/lib/" ;;
            esac
        done
        readelf -d "$stage/compiler/llvm/bin/$tool" | grep -q 'ORIGIN/../lib' ||
            { echo "$tool does not look for its libraries in ../lib: this LLVM cannot be bundled as it is."; exit 1; }
    done
    cp "$root/sdk/tools/LLVM-LICENSE.txt" "$stage/compiler/llvm/"
fi
chmod -R u=rwX,go=rX "$stage"
chmod 755 "$stage/SpyHunter2" "$stage/compiler/xbe_recomp"

# nothing derived from the game may be in the package
bad="$(find "$stage" -type f \( -name 'SpyHunter2.so' -o -iname '*.xbe' -o -iname '*.iso' -o -iname '*.dat' \
    -o -name 'x86_recomp*' -o -path '*/work/*' -o -path '*/generated/*' \))"
[ -z "$bad" ] || { echo "Game-derived files in the package: $bad"; exit 1; }

out="$root/$name.tar.xz"
rm -f "$out"
tar -C "$parent" --owner=0 --group=0 -c "$name" | xz -T"${JOBS:-4}" -6 > "$out"
echo "$out  $(du -h "$out" | cut -f1)"
