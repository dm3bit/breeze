#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
cc=${1:-gcc}
cpu=${2:-0}
[[ $cc == gcc || $cc == clang ]] || { echo 'Use gcc or clang' >&2; exit 2; }
[[ $cpu =~ ^[0-9]+$ ]] || exit 2
for script in run_benchmarks.sh analyze_benchmarks.py run_agents.py run_alloc.py run_cancel.py; do
    [[ -f scripts/$script ]] || { echo "Missing scripts/$script" >&2; exit 2; }
done
stamp=$(date +%Y%m%d-%H%M%S)-$$
out="benchmark-results/bt75b-$cc-$stamp"
mkdir -p "$out"
{
    date -Is
    "$cc" --version
    git rev-parse HEAD
    git status --short
    git submodule status
    find src include benchmarks -type f -print0 | sort -z | xargs -0 sha256sum
} > "$out/source-metadata.txt"
# Distinct runtime build directory avoids reusing another compiler's CMake cache.
CC="$cc" BREEZE_BENCH_BUILD="build/bt75b-$cc-$stamp" BREEZE_BENCH_REPEATS=3 \
    taskset -c "$cpu" bash scripts/run_benchmarks.sh "$out/runtime" 2>&1 | tee "$out/runtime.log"
for group in agents alloc cancel; do
    python3 "scripts/run_$group.py" --cpu "$cpu" --cc "$cc" --repeats 3 2>&1 | tee "$out/$group.log"
done
printf 'Release session index: %s\nSee each runner log for its separate results directory. Review summaries for failures and noise.\n' "$out"
