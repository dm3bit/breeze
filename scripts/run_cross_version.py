#!/usr/bin/env python3
"""BT7.1b: build and compare isolated historical Breeze snapshots."""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import statistics
import subprocess
from datetime import datetime
import shlex

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / 'scripts/bt71b'
VERSIONS = ('bt42', 'bt43', 'bt44', 'bt45', 'bt5', 'current')
CASES = tuple('runtime.' + x for x in ('condition', 'immediate_action', 'running_action', 'inverter_condition'))
SOURCES = ('breeze', 'tree', 'builder', 'instance', 'runtime')
FLAGS = ['-O3', '-DNDEBUG', '-std=c17', '-Wall', '-Wextra', '-Wpedantic', '-Wconversion', '-Wshadow', '-fno-lto']


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(cmd, log):
    with log.open('a') as f:
        print('$ ' + shlex.join(map(str, cmd)), file=f, flush=True)
        subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, check=True)


def read_measurement(base):
    if int(base.with_suffix('.exit').read_text()) != 0:
        raise ValueError('nonzero suite exit')
    values = {}
    with base.with_suffix('.csv').open(newline='') as f:
        for row in csv.DictReader(f, skipinitialspace=True):
            name = row['name'].strip()
            mean, ci = float(row['mean (ns)']), float(row['confidence (%)'])
            if name in values or not math.isfinite(mean) or mean <= 0 or not math.isfinite(ci) or not 0 <= ci <= 2.5:
                raise ValueError('invalid measurement: ' + name)
            values[name] = mean / 4096
    if set(values) != set(CASES):
        raise ValueError('missing or unexpected benchmarks')
    return values


def spread(xs):
    return 100 * (max(xs) - min(xs)) / statistics.median(xs)


def analyze(out, repeats):
    values = {}
    warnings = []
    for v in VERSIONS:
        for r in range(1, repeats + 1):
            try:
                values[v, r] = read_measurement(out / f'run-{r}-{v}')
            except (OSError, ValueError, KeyError, TypeError) as e:
                warnings.append(f'{v} round {r}: {e}')
    rows = []
    for i, v in enumerate(VERSIONS):
        previous = VERSIONS[i-1] if i else None
        for name in CASES:
            xs = [values[v,r][name] for r in range(1,repeats+1) if (v,r) in values]
            ratios = [100 * (values[v,r][name] / values[previous,r][name] - 1) for r in range(1,repeats+1) if previous and (v,r) in values and (previous,r) in values]
            med = statistics.median(xs) if xs else None
            variability = spread(xs) if xs else None
            paired = statistics.median(ratios) if ratios else None
            old_xs = [values[previous,r][name] for r in range(1,repeats+1) if previous and (previous,r) in values]
            if len(xs) != repeats or (previous and len(ratios) != repeats): flag = 'INCOMPLETE'
            elif repeats < 3: flag = 'SMOKE'
            elif variability > 5 or (previous and spread(old_xs) > 5): flag = 'NOISY'
            elif paired is not None and paired > 10: flag = 'CHECK REGRESSION'
            elif paired is not None and paired < -10: flag = 'CHECK IMPROVEMENT'
            else: flag = 'BASELINE' if not previous else 'OK'
            rows.append((v,name,len(xs),med,variability,previous,paired,flag))
    def fmt(x): return '-' if x is None else f'{x:.3f}'
    lines = ['Times: ns/tick. Delta: median of paired round percentage changes vs previous version.', f'{"Version":8} {"Benchmark":30} {"Valid":5} {"Median":>10} {"Spread%":>9} {"Delta%":>9} Flag']
    for v,n,c,m,s,p,d,f in rows:
        lines.append(f'{v:8} {n:30} {c:5} {fmt(m):>10} {fmt(s):>9} {fmt(d):>9} {f}')
    lines.extend('WARNING: '+w for w in warnings)
    report = '\n'.join(lines)+'\n'
    (out/'summary.txt').write_text(report)
    print(report, end='')
    with (out/'summary.csv').open('w',newline='') as f:
        writer=csv.writer(f); writer.writerow(('version','benchmark','valid_runs','median_ns','spread_pct','previous_version','paired_delta_pct','flag')); writer.writerows(rows)
    return int(bool(warnings or any(r[-1] in ('NOISY','INCOMPLETE') for r in rows)))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--repeats',type=int,default=3)
    p.add_argument('--cpu',type=int,default=0)
    p.add_argument('--cc',default=os.environ.get('CC','cc'))
    p.add_argument('--output',type=Path)
    p.add_argument('--build-only',action='store_true')
    p.add_argument('--analyze',type=Path)
    a=p.parse_args()
    if a.repeats < 1: p.error('repeats must be positive')
    if a.analyze: return analyze(a.analyze,a.repeats)
    if a.cpu not in os.sched_getaffinity(0): p.error('CPU not available in current affinity mask')
    os.sched_setaffinity(0,{a.cpu})
    vendor=ROOT/'vendors/ubench/ubench.h'
    if not vendor.is_file(): p.error('Missing vendors/ubench/ubench.h; initialize submodules first')
    cc=shutil.which(a.cc)
    if not cc: p.error('Compiler not found (use a single executable path)')
    out=(a.output or ROOT/'benchmark-results'/datetime.now().strftime('bt71b-%Y%m%d-%H%M%S')).resolve()
    out.mkdir(parents=True,exist_ok=False)
    build=out/'build'; build.mkdir()
    common=build/'common'; common.mkdir()
    shutil.copy2(vendor,common/'ubench.h'); shutil.copy2(DATA/'bench_runtime.c',common/'bench_runtime.c')
    meta={'compiler':subprocess.check_output([cc,'--version'],text=True),'flags':FLAGS,'cpu':a.cpu,'repeats':a.repeats,'benchmark_sha256':digest(common/'bench_runtime.c'),'ubench_sha256':digest(common/'ubench.h'),'versions':list(VERSIONS),'environment':{}}
    for file in (f'/sys/devices/system/cpu/cpu{a.cpu}/cpufreq/scaling_governor',f'/sys/devices/system/cpu/cpu{a.cpu}/cpufreq/energy_performance_preference','/sys/devices/system/cpu/intel_pstate/status','/sys/devices/system/cpu/intel_pstate/no_turbo'):
        try: meta['environment'][file]=Path(file).read_text().strip()
        except OSError: pass
    for cmd in (['lscpu'],['uname','-a'],['powerprofilesctl','get'],['git','-C',str(ROOT),'rev-parse','HEAD'],['git','-C',str(ROOT),'status','--short']):
        try: meta['environment'][' '.join(cmd)]=subprocess.check_output(cmd,text=True,stderr=subprocess.STDOUT).strip()
        except (OSError,subprocess.CalledProcessError): pass
    (out/'metadata.json').write_text(json.dumps(meta,indent=2)+'\n')
    manifest={}
    for v in VERSIONS:
        print('Building',v,flush=True)
        dest=build/v; dest.mkdir()
        origin=ROOT if v=='current' else DATA/'snapshots'/v
        for sub in ('src','include'): shutil.copytree(origin/sub,dest/sub)
        manifest[v]={str(f.relative_to(dest)):digest(f) for sub in ('src','include') for f in sorted((dest/sub).rglob('*')) if f.is_file()}
        log=out/f'{v}-build.log'
        objects=[]
        for unit in SOURCES:
            obj=dest/(unit+'.o'); objects.append(str(obj))
            run([cc,*FLAGS,'-I'+str(dest/'include'),'-I'+str(dest/'src'),'-c',str(dest/'src'/f'{unit}.c'),'-o',str(obj)],log)
        lib=dest/'libbreeze.a'; run(['ar','rcs',str(lib),*objects],log)
        binary=dest/'bench_runtime'
        run([cc,*FLAGS,'-D_POSIX_C_SOURCE=200809L','-I'+str(dest/'include'),'-isystem',str(common),str(common/'bench_runtime.c'),str(lib),'-lm','-o',str(binary)],log)
        manifest[v]['binary_sha256']=digest(binary)
        for label,cmd in [('runtime-object',['objdump','-drwC',str(dest/'runtime.o')]),('linked',['objdump','-dwC',str(binary)]),('symbols',['nm','-S','--size-sort',str(binary)])]:
            with (out/f'{v}-{label}.txt').open('w') as f: subprocess.run(cmd,stdout=f,check=True)
    (out/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    if a.build_only: print('Build-only results:',out); return 0
    # Warm each binary once; record but do not include the warm-up in statistics.
    order=[]
    for r in range(a.repeats+1):
        seq=list(VERSIONS) if r%2 else list(reversed(VERSIONS))
        if r: shift=(r-1)//2 % len(seq); seq=seq[shift:]+seq[:shift]
        for v in seq:
            base=out/(f'run-{r}-{v}' if r else f'warmup-{v}')
            print(f'Round {r} / {v}',flush=True)
            with base.with_suffix('.log').open('w') as f:
                rc=subprocess.run([str(build/v/'bench_runtime'),'--output='+str(base.with_suffix('.csv'))],stdout=f,stderr=subprocess.STDOUT).returncode
            base.with_suffix('.exit').write_text(str(rc)+'\n'); order.append((r,v,rc))
            (out/'order.json').write_text(json.dumps(order,indent=2)+'\n')
    print('Results:',out,flush=True)
    return analyze(out,a.repeats)

if __name__=='__main__': raise SystemExit(main())
