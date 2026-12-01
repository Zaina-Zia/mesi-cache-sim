#!/usr/bin/env bash
# Workload regression runner (owner: Hiba).
set -e

usage() {
    printf 'Usage: bash scripts/run_all.sh [mesi|msi|both] [2|4|all]\n' >&2
}

if (( $# > 2 )); then usage; exit 2; fi
case "${1:-mesi}" in
    mesi|msi) protocols=("${1:-mesi}") ;;
    both) protocols=(mesi msi) ;;
    *) usage; exit 2 ;;
esac
case "${2:-2}" in
    2|4) core_counts=("${2:-2}") ;;
    all) core_counts=(2 4) ;;
    *) usage; exit 2 ;;
esac

repo_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
sim_bin=
for candidate in \
    "$repo_root/build/Debug/mesi_sim.exe" \
    "$repo_root/build/mesi_sim.exe" \
    "$repo_root/build/mesi_sim" \
    "$repo_root/mesi_sim.exe" \
    "$repo_root/mesi_sim"; do
    if [[ -f "$candidate" && -x "$candidate" ]]; then
        sim_bin=$candidate
        break
    fi
done
if [[ -z "$sim_bin" ]]; then
    printf 'Simulator not found. Build with cmake -S . -B build and cmake --build build --config Debug.\n' >&2
    exit 1
fi

mkdir -p "$repo_root/build"
output=$(mktemp -d "$repo_root/build/regression-XXXXXXXX")
printf 'Simulator: %s\nOutput directory: %s\n' "$sim_bin" "$output"
tests_2c=(private_data read_sharing shared_counter producer_consumer eviction_writeback
          upgrade_race false_sharing false_sharing_padded counter_nonatomic)
tests_4c=(shared_counter_4c false_sharing_4c)
passed=0
failed=0

for protocol in "${protocols[@]}"; do
    for cores in "${core_counts[@]}"; do
        if [[ $cores == 2 ]]; then workloads=("${tests_2c[@]}"); else workloads=("${tests_4c[@]}"); fi
        csv="$output/$protocol-${cores}c.csv"
        printf '\n%s / %s cores (CSV: %s)\n' "$protocol" "$cores" "$csv"
        for workload in "${workloads[@]}"; do
            trace_dir="$repo_root/traces/$workload"
            log="$output/$protocol-$workload.log"
            if [[ ! -d "$trace_dir" ]]; then
                printf 'Missing workload directory: %s\n' "$trace_dir" > "$log"
            elif "$sim_bin" --trace-dir "$trace_dir" --cores "$cores" --protocol "$protocol" --out "$csv" > "$log" 2>&1 \
                    && grep -Fq "RESULT: PASS $workload" "$log"; then
                cycles=$(awk '/Total Cycles:/ { sub(/\r$/, ""); print $NF; exit }' "$log")
                printf 'PASS %-24s %s cycles\n' "$workload" "$cycles"
                passed=$((passed + 1))
                continue
            fi
            printf 'FAIL %-24s %s\n' "$workload" "$log" >&2
            failed=$((failed + 1))
        done
    done
done

printf '\n%d passed, %d failed. Output directory: %s\n' "$passed" "$failed" "$output"
(( failed == 0 ))
