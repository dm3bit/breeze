# Breeze documentation

## Current guides

- [API overview](API.md): ownership, execution, memory and scheduling.
- [Allocation](ALLOCATION.md), [owned parameters](OWNED_PARAMETERS.md),
  [subtree composition](COMPOSITION.md).
- [Standard behaviors](STANDARD_BEHAVIORS.md), [timeouts](TIMEOUTS.md),
  [cooldowns](COOLDOWNS.md), [unbounded repetition](UNBOUNDED_REPETITION.md).
- [Inspection](INSPECTION.md), [tracing](TRACING.md),
  [visualization](VISUALIZATION.md).
- [Performance](PERFORMANCE.md), [maintained benchmarks](../benchmarks/README.md),
  [examples](../examples/README.md), [release checklist](RELEASE_CHECKLIST.md).

## Production integration records

- [Contiguous storage](BT11I3_POPULATION_STORAGE.md),
  [batch execution](BT11I4_BATCH_EXECUTION.md),
  [periodic scheduling](BT11I5_PERIODIC_SCHEDULING.md),
  [sleep/wake](BT11I6_EXPLICIT_WAKE.md).
- [Random Selector](BT12_2_RANDOM_SELECTOR.md),
  [Weighted Selector](BT12_3_WEIGHTED_SELECTOR.md),
  [Memory Utility](BT12_4_MEMORY_UTILITY_SELECTOR.md),
  [Reactive Utility](BT12_5_REACTIVE_UTILITY_SELECTOR.md).
- [Ordinary-tree combined acceptance](BT11I7_COMBINED_ACCEPTANCE.md),
  [advanced NPC combined acceptance](BT12_6_COMBINED_ACCEPTANCE.md).

BT11I and BT12 records preserve their original implementation details and local
measurement status. Their earlier "pending" statements are not the current
project status; the final hardware acceptance is summarized in PERFORMANCE.md.
Retired research code, older reconstruction scripts, legacy baseline CSVs and
experiment reports belong to the pre-cleanup checkpoint and optional research
archive. They are not maintained against the current library.
