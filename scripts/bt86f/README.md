# BT8.6f

Extract at repository root after BT8.5 and BT8.6. Apply the selected
BT8.6d V3 dispatcher if not already applied:

    git apply --check scripts/bt86f/v3.patch
    git apply scripts/bt86f/v3.patch

Run the final comparison separately for each compiler:

    python3 scripts/run_bt86f.py --cpu 0 --cc gcc
    python3 scripts/run_bt86f.py --cpu 0 --cc clang

The runner is derived from BT8.6 and adds exact production fingerprint checks
and reversal of the selected dispatcher before the six BT8 patches. The
existing BT8.6 benchmark sources and BT7 Python helpers are required. The
candidate is called v1 in the output. No changes to the working source tree
are made by the runner. Defaults: four repetitions, 10k legacy agents and
allocation population, widths 16 and 4096, advanced populations 1k/10k/100k.

For a diagnostic smoke run:

    python3 scripts/run_bt86f.py --cpu 0 --cc gcc --groups runtime agents --agent-count 100 --advanced-counts 100 --repeats 1

Reanalysis:

    python3 scripts/run_bt86f.py --analyze benchmark-results/bt86f-<timestamp>

For separate candidate LTO checks (toolchain support required):

    CC=gcc cmake -S . -B build/bt86f-lto-gcc -DCMAKE_BUILD_TYPE=Release -DBREEZE_ENABLE_LTO=ON -DBREEZE_BUILD_TESTS=ON -DBREEZE_BUILD_EXAMPLES=ON
    cmake --build build/bt86f-lto-gcc --parallel
    ctest --test-dir build/bt86f-lto-gcc --output-on-failure --no-tests=error

Repeat in a fresh build directory with CC=clang. If IPO configuration fails,
record its diagnostic and distinguish a missing linker plugin from a test
failure. See docs/BT8_FINAL_ACCEPTANCE.md for the release review checklist.
