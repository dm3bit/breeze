#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
build=${BREEZE_BENCH_BUILD:-build/benchmark-micro}
out=${1:-benchmark-results/micro-$(date +%Y%m%d-%H%M%S)}
repeats=${BREEZE_BENCH_REPEATS:-3}
[[ $repeats =~ ^[1-9][0-9]*$ ]] || { echo 'Invalid repeat count' >&2; exit 2; }
mkdir -p "$out"
out=$(realpath "$out")
if [[ -e "$out/metadata.txt" ]]; then echo "Output already exists: $out" >&2; exit 2; fi
cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release -DBREEZE_BUILD_TESTS=OFF -DBREEZE_BUILD_EXAMPLES=OFF -DBREEZE_BUILD_BENCHMARKS=ON -DBREEZE_ENABLE_LTO=OFF -DBREEZE_ENABLE_SANITIZERS=OFF -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build "$build" --parallel "$(nproc)" --target bench_runtime bench_memory bench_reactive bench_parallel
{
  date -Is; uname -a; lscpu; git rev-parse HEAD || true; git status --short || true
  git submodule status || true
  taskset -pc $$ || true
  grep -E '^(CMAKE_C_COMPILER|CMAKE_C_FLAGS|CMAKE_BUILD_TYPE|BREEZE_).*=' "$build/CMakeCache.txt" || true
  for f in /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor /sys/devices/system/cpu/intel_pstate/no_turbo; do
    if [[ -r $f ]]; then printf '%s: ' "$f"; cat "$f"; fi
  done
  sha256sum "$build"/benchmarks/bench_{runtime,memory,reactive,parallel}
} > "$out/metadata.txt"
cp "$build/compile_commands.json" "$out/compile_commands.json"
for ((r=1; r<=repeats; ++r)); do
  for suite in runtime memory reactive parallel; do
    base="$out/run-$r-$suite"
    rc=0
    "$build/benchmarks/bench_$suite" --output="$base.csv" > "$base.log" 2>&1 || rc=$?
    printf '%s\n' "$rc" > "$base.exit"
    printf 'Run %s / %s: exit %s\n' "$r" "$suite" "$rc"
  done
done
baseline_args=()
if [[ -n ${BREEZE_BENCH_BASELINE_DIR:-} ]]; then
    baseline_args=(--baseline-dir "$BREEZE_BENCH_BASELINE_DIR")
fi
python3 scripts/analyze_benchmarks.py "$out" "${baseline_args[@]}" --repeats "$repeats" | tee "$out/summary.txt"
printf 'Results: %s\n' "$out"
