#!/usr/bin/env bash
# Host tests for the PS3 port groundwork. Run from the repository root:  bash sdk/harness/run_ps3_tests.sh
cd "$(dirname "$0")/../.." || exit 1
T=$(mktemp -d); fail=0
run() {
    local name="$1"; shift
    if g++ -std=c++20 -O2 -Wall -pthread "$@" -o "$T/t" 2> "$T/log" && "$T/t" > "$T/out"; then
        echo "ok    $name"
    else
        echo "FAIL  $name"; head -8 "$T/log" "$T/out" 2>/dev/null; fail=1
    fi
}
H=sdk/harness/ps3tests; R=sdk/runtime
run "memoria nativa"          -I $R $H/test_mem_swap.cpp
run "memoria com swap"        -DXBE_FORCE_SWAP -I $R $H/test_mem_swap.cpp
run "atomicos nativos"        -I $R $H/test_atomics.cpp
run "atomicos com swap"       -DXBE_FORCE_SWAP -I $R $H/test_atomics.cpp
run "sse/mmx nativo"          -I $R $H/test_sse_mmx.cpp
run "sse/mmx com swap"        -DXBE_FORCE_SWAP -I $R $H/test_sse_mmx.cpp
run "enderecos compactos"     -DXBE_COMPACT_MEM -I $R $H/test_compact_mem.cpp $R/kernel/memory.cpp
run "compactos + swap (PS3)"  -DXBE_COMPACT_MEM -DXBE_FORCE_SWAP -I $R $H/test_compact_mem.cpp $R/kernel/memory.cpp
run "acesso do kernel (PS3)"  -DXBE_COMPACT_MEM -DXBE_FORCE_SWAP -I $R $H/test_guest_access.cpp $R/kernel/memory.cpp
rm -rf "$T"
[ $fail -eq 0 ] && echo "tudo ok" || echo "ha falhas"
exit $fail
