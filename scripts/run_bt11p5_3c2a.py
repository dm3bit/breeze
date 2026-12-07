#!/usr/bin/env python3
"""BT11P.5.3c.2a: grouped recovery correctness, using the existing strict C17 check protocol."""
import argparse
import csv
import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cc', default='gcc')
    p.add_argument('--cpu', type=int)
    p.add_argument('--verify-only', action='store_true')
    p.add_argument('--sanitizers', action='store_true')
    p.add_argument('--out', type=Path)
    a = p.parse_args()
    if a.sanitizers and not a.verify_only:
        p.error('sanitizers require --verify-only')
    if a.cpu is not None:
        if a.cpu not in os.sched_getaffinity(0):
            p.error('CPU unavailable')
        os.sched_setaffinity(0, {a.cpu})
    root = Path(__file__).resolve().parents[1]
    src = root / 'benchmarks'
    manifest = json.loads((root / 'scripts/bt11p5_3c2a-fingerprints.json').read_text())
    for name, digest in manifest.items():
        if hashlib.sha256((root / name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'fingerprint mismatch: {name}')
    out = (a.out or root / 'benchmark-results' / ('bt11p5_3c2a-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
    opts = ['-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-fno-pie', '-no-pie'] if a.sanitizers else ['-O3', '-DNDEBUG']
    flags = [a.cc, '-std=c17', '-Wall', '-Wextra', '-Wpedantic', '-Wconversion', '-Wshadow', '-Werror', *opts]
    def run(cmd, name):
        with (out / name).open('w') as f:
            subprocess.run(list(map(str, cmd)), stdout=f, stderr=subprocess.STDOUT, check=True, env=env, timeout=600)
    (out / 'metadata.json').write_text(json.dumps(dict(options=vars(a), flags=flags, compiler=subprocess.check_output([a.cc,'--version'], text=True), affinity=sorted(os.sched_getaffinity(0)), platform=platform.uname()._asdict(), fingerprints=manifest), default=str, indent=2))
    for command in (['lscpu'], ['powerprofilesctl','get']):
        try:
            run(command, command[0] + '.log')
        except (OSError, subprocess.CalledProcessError):
            pass
    schedules = [src / 'bt11p5_1_schedule.c', src / 'bt11p5_2_schedule.c']
    for name, sources in [('reference-check',[schedules[0],src/'bt11p5_1_check.c']), ('check',[*schedules,src/'bt11p5_2_check.c']), ('phase-check',[*schedules,src/'bt11p5_3_phase.c',src/'bt11p5_3_check.c']), ('weighted-check',[*schedules,src/'bt11p5_3_phase.c',src/'bt11p5_3_weighted.c',src/'bt11p5_3b1_check.c'])]:
        run([*flags,*sources,'-o',out/name],name+'-compile.log')
        run([out/name],name+'.log')
        print((out/(name+'.log')).read_text().strip())
    run([*flags,src/'bt11p5_3_recovery.c',src/'bt11p5_3c1_check.c',schedules[0],src/'bt11p5_3_phase.c','-o',out/'recovery-check'],'recovery-check-compile.log')
    run([out/'recovery-check'],'recovery-check.log')
    print((out/'recovery-check.log').read_text().strip())
    run([*flags,src/'bt11p5_3_recovery_grouped.c',src/'bt11p5_3_recovery.c',src/'bt11p5_3c2a_check.c',*schedules,src/'bt11p5_3_phase.c','-o',out/'grouped-recovery-check'],'grouped-recovery-check-compile.log')
    run([out/'grouped-recovery-check'],'grouped-recovery-check.log')
    print((out/'grouped-recovery-check.log').read_text().strip())
    # Exercise large-population state equivalence in both Release and sanitizer modes.
    run([out/'grouped-recovery-check','--report'],'recovery.csv')
    run([out/'recovery-check','--report'],'reference-recovery.csv')
    if (out/'recovery.csv').read_bytes() != (out/'reference-recovery.csv').read_bytes():
        raise RuntimeError('recovery report differs from reference')
    print('360 large-population recovery collections: exact equivalence PASS')
    if not a.verify_only:
        groups = {}
        with (out/'recovery.csv').open() as f:
            for row in csv.DictReader(f):
                r = {k:int(v) for k,v in row.items()}
                groups.setdefault(r['budget'], []).append(r)
        fields = ['budget','mean_executed','peak_executed','strict_peak','peak_deferred','end_deferred','total_excess','total_violations','max_age','total_executed','strict_total','total_coalesced']
        with (out/'summary.csv').open('w') as f:
            writer = csv.writer(f)
            writer.writerow(fields)
            for budget, rows in groups.items():
                assert len(rows) == 90 and [r['step'] for r in rows] == list(range(90))
                pending = 0
                for r in rows:
                    assert pending + r['arrivals'] - r['coalesced'] == r['executed'] + r['deferred']
                    assert r['budget_excess'] == max(0,r['executed']-budget)
                    assert r['mandatory'] <= r['executed'] <= max(budget,r['mandatory'])
                    assert r['violations'] <= r['mandatory']
                    pending = r['deferred']
                writer.writerow([budget,statistics.mean(r['executed'] for r in rows),max(r['executed'] for r in rows),max(r['strict_due'] for r in rows),max(r['deferred'] for r in rows),pending,sum(r['budget_excess'] for r in rows),sum(r['violations'] for r in rows),max(r['max_age'] for r in rows),sum(r['executed'] for r in rows),sum(r['strict_due'] for r in rows),sum(r['coalesced'] for r in rows)])
        assert set(groups) == {19167,25000,40000,100000}
        assert all(r['executed'] == r['strict_due'] for r in groups[100000])
        print('360 recovery report frames: accounting PASS')
    print(out)


if __name__ == '__main__':
    main()
