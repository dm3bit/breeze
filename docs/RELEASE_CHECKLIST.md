# 0.1.0 release checklist

Candidate: V3 (stateful index, dense subtree fast path, isolated cancellation). Version 0.1.0 already exists in CMake and the public header. Do not tag until the outstanding gates are resolved.

- [x] Select V3 after BT7.4d.3; all 188 historical CTest executions across four variants and two compilers passed.
- [ ] Confirm BT7.5a on the actual release checkout: Debug/Release, ASan/UBSan, strict warnings, LTO, library-only and external consumer on GCC and Clang. Record toolchain limitations explicitly. Allocation-failure injection, especially the mixed index allocation, remains outstanding unless separately verified.
- [ ] Execute `scripts/run_release_baseline.sh` for GCC and Clang, review process failures and noisy results. Include Parallel population throughput and document remaining regressions. Do not silently discard noisy samples.
- [ ] Review `docs/API.md` and public header; check ownership, alignment, reentry, errors and synchronization contracts. Verify examples.
- [ ] Merge `README.release.md` into README.md after reviewing existing repository content; retain attribution and existing project-specific instructions. Confirm existing MIT LICENSE and copyright holder/year; do not invent attribution. Keep third-party license notices and submodule metadata.
- [ ] Review git status, ignore build directories, benchmark-results and Python caches, preserve intentional benchmark baseline data and development scripts. Do not commit generated builds, result archives, private paths or credentials.
- [ ] Test fresh recursive clone, standalone library build, `add_subdirectory` consumer and examples. Installed-package/find_package support is not implemented by the current CMake configuration; do not advertise it.
- [ ] Review release notes and commit. Once all gates are resolved, tag `v0.1.0` (if unused) and publish manually. No tag or remote publication is performed by this package.

Release notes draft: Initial standalone C17 release; shared immutable tree definitions, independent instance state, action lifecycle callbacks, memory/reactive composites, cooperative Parallel ALL/ANY, decorators, deterministic cancellation and allocation-free library ticking. Includes Unity tests, ubench suites and guard simulation. Known limits: depth 128, fundamental alignment only, no thread scheduler or custom allocator. Performance estimates and remaining GCC Parallel trade-off are in PERFORMANCE.md.
