#!/usr/bin/env bash
# Syntax check, in the PS3 layout (compact memory, swapped), of the generated code and the sources that read guest data.
# From the repo root, after the recompiler has written generated/game:   bash sdk/harness/check_generated.sh
cd "$(dirname "$0")/../.." || exit 1
T=$(mktemp -d)
F="-std=c++20 -fsyntax-only -w -DXBE_COMPACT_MEM -DXBE_FORCE_SWAP -I sdk/runtime -I src -I generated/game"
check() {
    if ${CXX:-g++} $F "$1" > /dev/null 2> "$T/$(basename "$1").log"; then echo "ok    $1"
    else echo "FAIL  $1"; head -6 "$T/$(basename "$1").log"; fi
}
export -f check; export F T CXX
FILES=${FILES:-$(ls generated/game/x86_recomp.*.cpp generated/game/x86_func_mapping.cpp sdk/runtime/xdk/d3d8.cpp src/d3d/d3d8.cpp src/game/cheats.cpp)}
echo "$FILES" | tr ' ' '\n' | xargs -P"${JOBS:-2}" -I{} bash -c 'check {}' | tee "$T/all"
n=$(grep -c '^FAIL' "$T/all"); echo "$(grep -c '^ok' "$T/all") ok, $n com erro"
rm -rf "$T"; [ "$n" -eq 0 ]
