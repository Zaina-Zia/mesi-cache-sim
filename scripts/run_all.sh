#!/usr/bin/env bash
# run_all.sh - Automated regression test runner (owner: Hiba).
# Reference: MESI Master Plan v2, Task H2A.1 / Section 6.
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

# Locate simulator executable
SIM_BIN=""
for candidate in \
    "$REPO_ROOT/build/mesi_sim.exe" \
    "$REPO_ROOT/build/mesi_sim" \
    "$REPO_ROOT/mesi_sim.exe" \
    "$REPO_ROOT/mesi_sim"; do
    if [ -f "$candidate" ]; then
        SIM_BIN="$candidate"
        break
    fi
done

if [ -z "$SIM_BIN" ]; then
    echo "Error: Simulator executable not found. Please build with:"
    echo "  cmake -B build -G \"MinGW Makefiles\" && cmake --build build"
    exit 1
fi

TRACES_DIR="$REPO_ROOT/traces"
RESULTS_DIR="$REPO_ROOT/results"
STATS_CSV="$RESULTS_DIR/stats.csv"

mkdir -p "$RESULTS_DIR"
rm -f "$STATS_CSV"

echo "=========================================================="
echo " MESI Simulator Regression Suite"
echo " Executable: $SIM_BIN"
echo "=========================================================="
printf "%-26s %-12s %-10s\n" "Test Suite" "Status" "Cycles"
echo "----------------------------------------------------------"

TOTAL=0
PASSED=0
FAILED=0

# Ordered list of benchmark tests (T1 to T8)
TEST_LIST=(
    "private_data"
    "read_sharing"
    "shared_counter"
    "producer_consumer"
    "eviction_writeback"
    "upgrade_race"
    "false_sharing"
    "false_sharing_padded"
    "counter_nonatomic"
)

for test_name in "${TEST_LIST[@]}"; do
    test_dir="$TRACES_DIR/$test_name"
    if [ ! -d "$test_dir" ]; then
        continue
    fi

    TOTAL=$((TOTAL + 1))
    log_file="$RESULTS_DIR/${test_name}.log"

    # Execute simulator
    if "$SIM_BIN" --trace-dir "$test_dir" --out "$STATS_CSV" > "$log_file" 2>&1; then
        # Extract cycle count from log
        cycles=$(grep -i "Total Cycles:" "$log_file" | awk '{print $NF}' || echo "-")
        printf "%-26s \033[32m%-12s\033[0m %-10s\n" "$test_name" "PASS" "$cycles"
        PASSED=$((PASSED + 1))
    else
        printf "%-26s \033[31m%-12s\033[0m %-10s\n" "$test_name" "FAIL" "-"
        echo "  --> See log: $log_file"
        FAILED=$((FAILED + 1))
    fi
done

echo "=========================================================="
echo " Regression Summary: $PASSED / $TOTAL passed ($FAILED failed)"
echo " Results written to: $STATS_CSV"
echo "=========================================================="

if [ $FAILED -ne 0 ]; then
    exit 1
fi
exit 0
