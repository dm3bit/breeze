#!/usr/bin/env python3
"""BT11P.5.3c.2b.1 isolated recovery scheduler timings."""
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
    p.add_argument('--distributions', nargs='+', choices=['mixed','full','low'], default=['mixed','full','low'])
    p.add_argument('--scenarios', nargs='+', choices=['steady','short_gap','long_gap','repeated_gaps','overload','unrestricted'], default=['steady','short_gap','long_gap','repeated_gaps','overload','unrestricted'])
    a = p.parse_args()
    if not 1 <= a.frames <= 65000 or not 0 <= a.warmup <= 65000 or not 1 <= min(a.counts) or max(a.counts) > 1000000 or a.repeats < 1 or len(set(a.counts)) != len(a.counts):
        p.error('invalid frames/counts/repeats/warmup')
    if a.sanitizers and not a.verify_only: p.error('sanitizers require --verify-only')
    if a.cpu is not None:
        if a.cpu not in os.sched_getaffinity(0): p.error('CPU unavailable')
        os.sched_setaffinity(0, {a.cpu})
    root = Path(__file__).resolve().parents[1]
    src = root/'benchmarks'
    fingerprints = json.loads((root/'scripts/bt11p5_3c2b1-fingerprints.json').read_text())
    for name, digest in fingerprints.items():
        if hashlib.sha256((root/name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'fingerprint mismatch: {name}')
    out = (a.out or root/'benchmark-results'/('bt11p5_3c2b1-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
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
    import sys
    check = [sys.executable,root/'scripts/run_bt11p5_3c2a.py','--cc',a.cc,'--verify-only','--out',out/'correctness']
    if a.sanitizers: check.append('--sanitizers')
    print(run(check,'correctness'),flush=True)
    sources = [src/(name+'.c') for name in ('bench_recovery_5_3c2b1','bt11p5_3_recovery_refined','bt11p5_3_recovery_grouped','bt11p5_3_recovery','bt11p5_3_phase','bt11p5_1_schedule','bt11p5_2_schedule')]
    verify = out/'refinement-check'
    run([*flags,src/'bt11p5_3c2b1_check.c',*sources[1:],'-o',verify],'refinement-compile')
    print(run([verify],'refinement-check'),flush=True)
    exe = out/'bench'
    run([*flags,*sources,'-o',exe],'bench-compile')
    counts = [19,257] if a.verify_only else [1000] if a.quick else a.counts
    frames = 31 if a.verify_only else 30 if a.quick else a.frames
    warmup = 5 if a.verify_only else a.warmup
    repeats = 1 if a.verify_only or a.quick else a.repeats
    modes = ['strict_grouped','recovery_reference','recovery_grouped','recovery_bypass','recovery_bitmap','recovery_bulk']
    (out/'effective-options.json').write_text(json.dumps(dict(counts=counts,frames=frames,warmup=warmup,repeats=repeats,distributions=a.distributions,scenarios=a.scenarios,modes=modes),indent=2))
    fields = 'construction_ns object_bytes borrowed_bytes arrival_bytes state_bytes workspace_bytes temporary_explicit_bytes output_bytes budget ordinary_peak'.split()
    sample_fields = 'step frame gap budget previous fast_path elapsed_ns order_hash arrivals coalesced mandatory executed deferred budget_excess violations max_age'.split()
    rows, sample_rows = [], []
    def stats(values):
        if not values: return dict(mean_ns=None,p50_ns=None,p95_ns=None,p99_ns=None,max_ns=None)
        ordered=sorted(values)
        return dict(mean_ns=statistics.mean(values),p50_ns=statistics.median(values),p95_ns=ordered[math.ceil(.95*len(values))-1],p99_ns=ordered[math.ceil(.99*len(values))-1],max_ns=max(values))
    for count in counts:
        for dist in a.distributions:
            for scenario in a.scenarios:
                for rep in range(repeats):
                    result,traces={},{}
                    for mode in modes[rep%len(modes):]+modes[:rep%len(modes)]:
                        label=f'{count}-{dist}-{scenario}-{rep}-{mode}'
                        lines=run([exe,count,frames,warmup,dist,scenario,mode],label).splitlines()
                        values=list(map(int,lines[0].split(',')))
                        if len(values)!=len(fields) or len(lines)!=frames+warmup+1: raise RuntimeError('invalid output')
                        trace=[]
                        for line in lines[1:]:
                            vals=list(map(int,line.split(',')))
                            if len(vals)!=len(sample_fields): raise RuntimeError('invalid sample')
                            trace.append(dict(zip(sample_fields,vals)))
                        traces[mode]=trace
                        base=dict(count=count,distribution=dist,scenario=scenario,repeat=rep,mode=mode)
                        samples=trace[warmup:]
                        row=dict(**base,frames=frames,**dict(zip(fields,values)),**stats([s['elapsed_ns'] for s in samples]))
                        row['persistent_bytes']=sum(row[k] for k in ('object_bytes','borrowed_bytes','arrival_bytes','state_bytes','workspace_bytes'))
                        row['total_bytes']=row['persistent_bytes']+row['output_bytes']
                        row['peak_construction_bytes']=max(row['total_bytes'],row['object_bytes']+row['borrowed_bytes']+row['arrival_bytes']+row['temporary_explicit_bytes']+row['output_bytes']+(count*12 if mode=='strict_grouped' else 0))
                        recovery=mode!='strict_grouped'
                        row.update(evaluations=sum(s['executed'] for s in samples),peak_executed=max(s['executed'] for s in samples),peak_backlog=max(s['deferred'] for s in samples) if recovery else None,end_backlog=samples[-1]['deferred'] if recovery else None,total_excess=sum(s['budget_excess'] for s in samples) if recovery else None,total_violations=sum(s['violations'] for s in samples) if recovery else None,fast_fraction=sum(s['fast_path'] for s in samples)/frames if mode not in ('strict_grouped','recovery_reference') else None)
                        categories=[('gap',[s for s in samples if s['gap']>1]),('ordinary',[s for s in samples if s['gap']==1]),('backlog',[s for s in samples if s['previous']>0] if recovery else []),('clean',[s for s in samples if s['gap']==1 and not s['previous'] and not s['deferred']]),('slow',[s for s in samples if not s['fast_path']] if mode not in ('strict_grouped','recovery_reference') else [])]
                        for category,selected in categories:
                            row[category+'_frames']=len(selected)
                            row.update({category+'_'+k:v for k,v in stats([s['elapsed_ns'] for s in selected]).items()})
                        result[mode]=row
                        sample_rows.extend(dict(**base,**s,warmup=int(s['step']<warmup)) for s in trace)
                    ref,grouped,strict=(traces[m] for m in ('recovery_reference','recovery_grouped','strict_grouped'))
                    for x,y,z in zip(ref,grouped,strict):
                        if any(x[k]!=y[k] for k in sample_fields if k!='elapsed_ns'): raise RuntimeError(f'recovery mismatch {count} {dist} {scenario} frame {x["frame"]}')
                        if any(x[k]!=z[k] for k in ('step','frame','gap','budget')): raise RuntimeError('control frame mismatch')
                        if x['arrivals']!=z['executed']: raise RuntimeError('strict arrival count mismatch')
                        if scenario in ('steady','unrestricted') or x['step']<warmup:
                            if x['executed']!=z['executed'] or x['order_hash']!=z['order_hash']: raise RuntimeError('strict equivalence mismatch')
                    for mode in modes[3:]:
                        for x,y in zip(ref,traces[mode]):
                            if any(x[k]!=y[k] for k in sample_fields if k!='elapsed_ns'): raise RuntimeError(f'{mode} mismatch {count} {dist} {scenario} frame {x["frame"]}')
                    for row in result.values():
                        row['speedup_vs_grouped']=result['recovery_grouped']['mean_ns']/row['mean_ns'] if row['mean_ns'] else None
                        row['speedup_vs_reference']=result['recovery_reference']['mean_ns']/row['mean_ns'] if row['mean_ns'] else None
                        row['ratio_vs_strict']=row['mean_ns']/result['strict_grouped']['mean_ns'] if result['strict_grouped']['mean_ns'] else None
                        rows.append(row)
    def write_csv(name,data):
        with (out/name).open('w',newline='') as f:
            w=csv.DictWriter(f,fieldnames=list(data[0])); w.writeheader(); w.writerows(data)
    write_csv('raw.csv',rows)
    write_csv('samples.csv',sample_rows)
    summary=[]
    for count in counts:
        for dist in a.distributions:
            for scenario in a.scenarios:
                for mode in modes:
                    subset=[r for r in rows if (r['count'],r['distribution'],r['scenario'],r['mode'])==(count,dist,scenario,mode)]
                    metrics={k:statistics.median(v) if (v:=[r[k] for r in subset if r[k] is not None]) else None for k in rows[0] if k not in ('count','distribution','scenario','mode','repeat')}
                    summary.append(dict(count=count,distribution=dist,scenario=scenario,mode=mode,**metrics))
    write_csv('summary.csv',summary)
    print(f'{len(rows)} runs: recovery statistics and ordered digests PASS; {out}')

if __name__ == '__main__': main()
