# BT7.1b — Cross-version isolation

From the repository root, run `python3 scripts/run_cross_version.py --cpu 0`.
Requires Linux, Python 3, GCC or Clang, ar, objdump, nm, and the initialized
vendors/ubench submodule. Use the performance power profile and the same CPU
as BT7.1a. No checkout, Git history mutation or production source edits occur.

Snapshots derive from source(7).zip and the supplied BT4.3, BT4.4, BT4.5,
BT5 and BT6 patches. BT5 and BT6 production files were byte-identical, so bt5
represents both. current is copied from the local src/include directories.
The benchmark source is the BT4.2 source with the validated batching patch.
All targets use that source and one copied ubench header. Separate compilation
and static archives mirror the previous CMake flags, with explicit -fno-lto.
Only the five known production translation units are compiled; this assumes
no new translation units were added locally after BT6.

One warm-up round is excluded; three measured rounds alternate/rotate version
order. Each suite contains four 4096-tick benchmarks. Raw CSV, logs, exit codes,
source and binary hashes, compiler commands, environment and complete object
and linked disassemblies are recorded. A nonzero suite exit or invalid row
excludes that round for that version. Adjacent-version deltas are medians of
same-round percentage changes. Spread >5% or delta >10% is an investigation
flag, not a statistical proof. One-repeat runs are smoke checks only.

Options: --repeats 6 for more balanced order, --cc /usr/bin/gcc, --build-only,
--output PATH (must not exist). Reanalyze with --analyze PATH --repeats N.
The runner returns nonzero for missing/invalid/noisy results; artifacts remain.
No actual measurements are included. The build directory contains copies of
all measured sources and binaries, and may be omitted when sharing the result
archive if size is a concern; retain metadata, manifest, disassembly and logs.
