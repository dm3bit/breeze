#!/usr/bin/env python3
"""BT11P.5.3a static phase assignment; follows the BT11P.5.2c runner protocol."""
import argparse
import csv
import datetime
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cc', default='gcc')
    p.add_argument('--cpu', type=int)
    p.add_argument('--counts', nargs='+', type=int, default=[1000, 10000, 100000])
    p.add_argument('--frames', type=int, default=120)
    p.add_argument('--warmup', type=int, default=30)
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--quick', action='store_true')
    p.add_argument('--verify-only', action='store_true')
    p.add_argument('--sanitizers', action='store_true')
    p.add_argument('--out', type=Path)
    p.add_argument('--seed', type=int, default=42)
    p.add_argument('--distributions', nargs='+', choices=['mixed','full','low'], default=['mixed','low'])
    a = p.parse_args()
    if not 1 <= a.frames <= 65000 or not 0 <= a.warmup <= 65000 or not 1 <= min(a.counts) or max(a.counts) > 1000000 or a.repeats < 1 or len(set(a.counts)) != len(a.counts):
        p.error('invalid frames/counts/repeats/warmup')
    if not 1 <= a.seed <= 2**32-1 or len(set(a.distributions)) != len(a.distributions): p.error('invalid seed or distributions')
    if a.sanitizers and not a.verify_only: p.error('sanitizers require --verify-only')
    if a.cpu is not None:
        if a.cpu not in os.sched_getaffinity(0): p.error('CPU unavailable')
        os.sched_setaffinity(0, {a.cpu})
    root = Path(__file__).resolve().parents[1]
    src = root/'benchmarks'
    fingerprints = json.loads((root/'scripts/bt11p5_3a-fingerprints.json').read_text())
    for name, digest in fingerprints.items():
        if hashlib.sha256((root/name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'fingerprint mismatch: {name}')
    out = (a.out or root/'benchmark-results'/('bt11p5_3a-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
    opts = ['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'] if a.sanitizers else ['-O3','-DNDEBUG']
    flags = [a.cc,'-std=c17','-D_POSIX_C_SOURCE=200809L','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror',*opts]
    def run(cmd, name):
        with (out/(name+'.log')).open('w') as f:
            subprocess.run(list(map(str, cmd)), stdout=f, stderr=subprocess.STDOUT, check=True, env=env, timeout=600)
        return (out/(name+'.log')).read_text().strip()
    (out/'metadata.json').write_text(json.dumps(dict(options=vars(a), flags=flags, compiler=subprocess.check_output([a.cc,'--version'], text=True), affinity=sorted(os.sched_getaffinity(0)), platform=platform.uname()._asdict(), fingerprints=fingerprints), default=str, indent=2))
    for command in (['lscpu'], ['powerprofilesctl','get']):
        try: run(command, command[0])
        except (OSError, subprocess.CalledProcessError): pass
    schedules = [src/'bt11p5_1_schedule.c',src/'bt11p5_2_schedule.c']
    for stage, sources in [('reference-check',[schedules[0],src/'bt11p5_1_check.c']), ('check',[*schedules,src/'bt11p5_2_check.c']), ('phase-check',[*schedules,src/'bt11p5_3_phase.c',src/'bt11p5_3_check.c'])]:
        run([*flags,*sources,'-o',out/stage],stage+'-compile')
        print(run([out/stage],stage))
    build = out/'build'
    run(['cmake','-S',root,'-B',build,f'-DCMAKE_C_COMPILER={a.cc}',f'-DCMAKE_BUILD_TYPE={"Debug" if a.sanitizers else "Release"}', '-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_TRACE=OFF',f'-DBREEZE_ENABLE_SANITIZERS={"ON" if a.sanitizers else "OFF"}'],'configure')
    run(['cmake','--build',build,'--parallel','4'],'build')
    exe = out/'bench'
    run([*flags,'-DBT11P3C_LAYOUT=2','-I',root/'include',*schedules,src/'bench_population_5_3.c',src/'bt11p5_3_phase.c',build/'libbreeze.a','-lm','-o',exe],'bench-compile')
    fields = 'instance_bytes context_bytes evaluations min_due max_due status_hash order_hash application_hash destruction_hash'.split()
    modes = ['reference','grouped_ordered','grouped_direct']
    policies = ['synchronized','randomized','balanced_ordinal','load_aware']
    distributions = ['mixed','full','low'] if a.verify_only else ['mixed'] if a.quick else a.distributions
    rows = []
    samples_rows = []
    counts = [1,19,257] if a.verify_only else [1000] if a.quick else a.counts
    frames = 31 if a.verify_only else 30 if a.quick else a.frames
    repeats = 1 if a.verify_only or a.quick else a.repeats
    (out/'effective-options.json').write_text(json.dumps(dict(counts=counts,frames=frames,warmup=a.warmup,repeats=repeats,modes=modes,policies=policies,distributions=distributions,seed=a.seed),indent=2))
    # Independent count oracle: each period/phase appears exactly 30/period
    # times in a complete cycle. Phase changes intentionally alter tick history.
    hist_rows = []
    seen = {}
    for count in counts:
        for dist in distributions:
            periods = [1 if dist == 'full' else 30 if dist == 'low' else
                       1 if i%20 == 0 else 2 if i%20 < 4 else 6 if i%20 < 10 else 30
                       for i in range(count)]
            cycle_total = sum(30//p for p in periods)
            group_counts = {p:periods.count(p) for p in (1,2,6,30)}
            sync_hist = [sum(n for p,n in group_counts.items() if f%p == 0) for f in range(30)]
            for rep in range(repeats):
                policy_order = policies[rep%len(policies):] + policies[:rep%len(policies)]
                for policy in policy_order:
                    result = {}
                    order = modes[rep%len(modes):] + modes[:rep%len(modes)]
                    for mode in order:
                        label = f'{count}-{dist}-{policy}-{rep}-{mode}'
                        lines = run([exe,count,frames,a.warmup,dist,'consecutive',mode,policy,a.seed],label).splitlines()
                        values = list(map(int,lines[0].split(',')))
                        phase_ns, phase_hash = map(int,lines[1].split(','))
                        histogram = list(map(int,lines[2].split(',')))
                        pairs = [tuple(map(int,line.split(','))) for line in lines[3:]]
                        if len(values) != len(fields) or len(pairs) != frames or len(histogram) != 30: raise RuntimeError('invalid output')
                        if sum(histogram) != cycle_total or any(not 0 <= x <= count for x in histogram): raise RuntimeError('cycle coverage mismatch')
                        if policy == 'synchronized' and histogram != sync_hist: raise RuntimeError('synchronized mismatch')
                        key = (count,dist,policy)
                        if seen.setdefault(key,(phase_hash,histogram)) != (phase_hash,histogram): raise RuntimeError('non-deterministic assignment')
                        samples = [p[0] for p in pairs]
                        due = [p[1] for p in pairs]
                        if due != [histogram[(a.warmup+i)%30] for i in range(frames)]: raise RuntimeError('frame coverage mismatch')
                        row = dict(count=count,distribution=dist,policy=policy,repeat=rep,mode=mode,frames=frames,phase_ns=phase_ns,phase_hash=phase_hash,**dict(zip(fields,values)))
                        if (sum(due),min(due),max(due)) != (row['evaluations'],row['min_due'],row['max_due']): raise RuntimeError('count mismatch')
                        ordered = sorted(samples)
                        mean_due = statistics.mean(histogram)
                        row.update(mean_ns=statistics.mean(samples),p50_ns=statistics.median(samples),p95_ns=ordered[math.ceil(.95*frames)-1],p99_ns=ordered[math.ceil(.99*frames)-1],max_ns=max(samples),ns_per_due=sum(samples)/row['evaluations'] if row['evaluations'] else None,cycle_mean_due=mean_due,cycle_min_due=min(histogram),cycle_max_due=max(histogram),cycle_stddev_due=statistics.pstdev(histogram),peak_to_mean=max(histogram)/mean_due,phase_persistent_extra_bytes=0)
                        result[mode] = row
                        samples_rows.extend(dict(count=count,distribution=dist,policy=policy,repeat=rep,mode=mode,sample=i,frame=a.warmup+i,elapsed_ns=v,due=due[i]) for i,v in enumerate(samples))
                    ref = result['reference']
                    for mode,row in result.items():
                        for k in ('instance_bytes','context_bytes','evaluations','min_due','max_due','status_hash','application_hash','destruction_hash','phase_hash') + (() if mode == 'grouped_direct' else ('order_hash',)):
                            if row[k] != ref[k]: raise RuntimeError(f'oracle mismatch: {mode} {k}')
                        row['evaluation_fraction'] = row['evaluations']/(count*frames)
                        row['frame_budget_percent'] = row['mean_ns']*60/1e7
                        row['speedup'] = ref['mean_ns']/row['mean_ns'] if row['mean_ns'] else None
                        rows.append(row)
            for policy in policies:
                phase_hash,histogram = seen[count,dist,policy]
                hist_rows.extend(dict(count=count,distribution=dist,policy=policy,phase_hash=phase_hash,frame=f,due=n) for f,n in enumerate(histogram))
    def write_csv(name, data):
        with (out/name).open('w',newline='') as f:
            w = csv.DictWriter(f,fieldnames=list(data[0])); w.writeheader(); w.writerows(data)
    write_csv('raw.csv',rows)
    write_csv('samples.csv',samples_rows)
    write_csv('cycle.csv',hist_rows)
    summary = []
    metrics = ('mean_ns','p50_ns','p95_ns','p99_ns','max_ns','speedup','evaluation_fraction','frame_budget_percent','ns_per_due','phase_ns','cycle_mean_due','cycle_min_due','cycle_max_due','cycle_stddev_due','peak_to_mean','phase_persistent_extra_bytes')
    for count in counts:
        for dist in distributions:
            for policy in policies:
                for mode in modes:
                    subset = [r for r in rows if (r['count'],r['distribution'],r['policy'],r['mode']) == (count,dist,policy,mode)]
                    summary.append(dict(count=count,distribution=dist,policy=policy,mode=mode,**{k:statistics.median([r[k] for r in subset if r[k] is not None]) if any(r[k] is not None for r in subset) else None for k in metrics}))
    write_csv('summary.csv',summary)
    print(f'{len(rows)} runs: oracle digests PASS; {out}')


if __name__ == '__main__': main()
