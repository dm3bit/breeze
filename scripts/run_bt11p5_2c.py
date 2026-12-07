#!/usr/bin/env python3
"""BT11P.5.2c combined generic runtime timings; follows the BT11P.5.1 runner protocol."""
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
    a = p.parse_args()
    if not 1 <= a.frames <= 65000 or not 0 <= a.warmup <= 65000 or not 1 <= min(a.counts) or max(a.counts) > 1000000 or a.repeats < 1 or len(set(a.counts)) != len(a.counts):
        p.error('invalid frames/counts/repeats/warmup')
    if a.sanitizers and not a.verify_only: p.error('sanitizers require --verify-only')
    if a.cpu is not None:
        if a.cpu not in os.sched_getaffinity(0): p.error('CPU unavailable')
        os.sched_setaffinity(0, {a.cpu})
    root = Path(__file__).resolve().parents[1]
    src = root/'benchmarks'
    fingerprints = json.loads((root/'scripts/bt11p5_2c-fingerprints.json').read_text())
    for name, digest in fingerprints.items():
        if hashlib.sha256((root/name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'fingerprint mismatch: {name}')
    out = (a.out or root/'benchmark-results'/('bt11p5_2c-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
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
    for stage, sources in [('reference-check',[schedules[0],src/'bt11p5_1_check.c']), ('check',[*schedules,src/'bt11p5_2_check.c'])]:
        run([*flags,*sources,'-o',out/stage],stage+'-compile')
        print(run([out/stage],stage))
    build = out/'build'
    run(['cmake','-S',root,'-B',build,f'-DCMAKE_C_COMPILER={a.cc}',f'-DCMAKE_BUILD_TYPE={"Debug" if a.sanitizers else "Release"}', '-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_TRACE=OFF',f'-DBREEZE_ENABLE_SANITIZERS={"ON" if a.sanitizers else "OFF"}'],'configure')
    run(['cmake','--build',build,'--parallel','4'],'build')
    exe = out/'bench'
    run([*flags,'-DBT11P3C_LAYOUT=2','-I',root/'include',*schedules,src/'bench_population_5_2.c',build/'libbreeze.a','-lm','-o',exe],'bench-compile')
    fields = 'instance_bytes context_bytes evaluations min_due max_due status_hash order_hash application_hash destruction_hash'.split()
    modes = ['full','reference','grouped_ordered','grouped_direct']
    rows = []
    samples_rows = []
    counts = [19,257] if a.verify_only else [1000] if a.quick else a.counts
    frames = 31 if a.verify_only else 30 if a.quick else a.frames
    repeats = 1 if a.verify_only or a.quick else a.repeats
    (out/'effective-options.json').write_text(json.dumps(dict(counts=counts,frames=frames,warmup=a.warmup,repeats=repeats,modes=modes),indent=2))
    for count in counts:
        for dist in ('mixed','full','low'):
            for progression in ('consecutive','skipped'):
                for rep in range(repeats):
                    result = {}
                    # Rotate the starting mode; compare only matched workloads.
                    order = modes[rep%len(modes):] + modes[:rep%len(modes)]
                    for mode in order:
                        label = f'{count}-{dist}-{progression}-{rep}-{mode}'
                        lines = run([exe,count,frames,a.warmup,dist,progression,mode],label).splitlines()
                        values = list(map(int,lines[0].split(',')))
                        samples = list(map(int,lines[1:]))
                        if len(values) != len(fields) or len(samples) != frames: raise RuntimeError('invalid output')
                        row = dict(count=count,distribution=dist,progression=progression,repeat=rep,mode=mode,frames=frames,**dict(zip(fields,values)))
                        ordered = sorted(samples)
                        row.update(mean_ns=statistics.mean(samples),p50_ns=statistics.median(samples),p95_ns=ordered[math.ceil(.95*frames)-1],p99_ns=ordered[math.ceil(.99*frames)-1],max_ns=max(samples),ns_per_due=sum(samples)/row['evaluations'] if row['evaluations'] else None)
                        result[mode] = row
                        samples_rows.extend(dict(count=count,distribution=dist,progression=progression,repeat=rep,mode=mode,sample=i,elapsed_ns=v) for i,v in enumerate(samples))
                    ref = result['reference']
                    for mode,row in result.items():
                        for k in ('instance_bytes','context_bytes','evaluations','min_due','max_due','status_hash','application_hash','destruction_hash') + (() if mode == 'grouped_direct' else ('order_hash',)):
                            if mode == 'full' and dist != 'full':
                                if row['evaluations'] != count*frames or row['min_due'] != count or row['max_due'] != count: raise RuntimeError('full coverage mismatch')
                                break
                            if row[k] != ref[k]: raise RuntimeError(f'oracle mismatch: {mode} {k}')
                        row['speedup_vs_full'] = result['full']['mean_ns']/row['mean_ns'] if row['mean_ns'] else None
                        row['evaluation_fraction'] = row['evaluations']/(count*frames)
                        row['frame_budget_percent'] = row['mean_ns']*60/1e7
                        row['speedup'] = ref['mean_ns']/row['mean_ns'] if row['mean_ns'] else None
                        rows.append(row)
    def write_csv(name, data):
        with (out/name).open('w',newline='') as f:
            w = csv.DictWriter(f,fieldnames=list(data[0])); w.writeheader(); w.writerows(data)
    write_csv('raw.csv',rows)
    write_csv('samples.csv',samples_rows)
    summary = []
    for count in counts:
        for dist in ('mixed','full','low'):
            for progression in ('consecutive','skipped'):
                for mode in modes:
                    subset = [r for r in rows if (r['count'],r['distribution'],r['progression'],r['mode']) == (count,dist,progression,mode)]
                    summary.append(dict(count=count,distribution=dist,progression=progression,mode=mode,**{k:statistics.median([r[k] for r in subset if r[k] is not None]) if any(r[k] is not None for r in subset) else None for k in ('mean_ns','p50_ns','p95_ns','p99_ns','speedup','speedup_vs_full','evaluation_fraction','frame_budget_percent','ns_per_due')}))
    write_csv('summary.csv',summary)
    print(f'{len(rows)} runs: oracle digests PASS; {out}')


if __name__ == '__main__': main()
