# Baseline reconstruction data

The five numbered patches are the previously delivered BT10.1 through BT10.5
Git patches, in order. They are reversed in a disposable snapshot by
`run_bt106.py`. Docs are excluded; every other changed path is checked.

`bt9-fingerprints.json` is the accepted BT9.6 production manifest from BT9.7.
`bt105-fingerprints.json` records the complete BT10.5 production snapshot
(root CMakeLists.txt, src/, include/). Benchmark fixtures are separate and
shared between reconstructed snapshots. Do not apply these numbered patches to
your current checkout to run the experiment.
