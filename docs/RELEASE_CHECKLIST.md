# Release checklist

The production library after BT12 is the integration candidate. The current
version is 0.1.0 in CMake and the public header; do not imply a published stable
API or change the version without a release decision.

- [ ] Review the current public headers, API documentation and examples.
- [ ] Run Debug/Release with strict warnings on GCC and Clang, ASan/UBSan,
  trace-enabled/disabled builds and supported LTO configurations.
- [ ] Run library-only and external `add_subdirectory` consumer builds from a
  fresh checkout. Test a fresh recursive clone and preserve third-party notices.
- [ ] Verify relevant production regressions against the accepted BT12 checkpoint;
  see PERFORMANCE.md. Record machine conditions and unresolved limitations.
- [ ] Verify the public build on supported target platforms. Linux-only benchmark
  runners do not establish Windows/macOS validation.
- [ ] Review git status and ignore build directories, benchmark-results, caches,
  generated result archives and private machine data. Keep intentional source
  fixtures and development dependencies; no generated binaries.
- [ ] Review license and attribution, prepare release notes, commit and tag when
  release gates are satisfied. Installation/package-discovery support is not
  implemented; do not advertise `find_package` integration.

Current feature scope: shared immutable C17 trees; independent instance state;
priority, random, weighted and utility selection; cooperative Parallel;
decorators and standard behaviors; cancellation; owned parameters and subtree
composition; custom allocators and external storage; batches and periodic
scheduling with sleep/wake; optional tracing, inspection and visualization.
Known limits include depth 128, fundamental alignment only, caller-managed
threads/synchronization and application-owned event discovery. No automatic
serialization, asynchronous action executor or engine integration is promised.
