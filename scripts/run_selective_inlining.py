#!/usr/bin/env python3
"""BT7.1e: selective inlining experiments, Linux/GCC or Clang."""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shlex
import shutil
import statistics
import subprocess
from datetime import datetime

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / 'scripts/bt71e'
VARIANTS = ('v0', 'v1', 'v4', 'v5', 'v6', 'v7', 'v8')
FOCUSED = {'runtime': ('condition','immediate_action','running_action','inverter_condition'), 'memory': ('sequence_64','resume_after_64','nested_16'), 'reactive': ('sequence_64','nested_16'), 'parallel': ('running_64',)}
SUITES = ('runtime', 'memory', 'reactive', 'parallel')
FLAGS = ['-O3', '-DNDEBUG', '-std=c17', '-Wall', '-Wextra', '-Wpedantic', '-Wconversion', '-Wshadow', '-fno-lto']


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def run(cmd, log, cwd=None):
    with log.open('a') as f:
        print('$ ' + shlex.join(map(str, cmd)), file=f, flush=True)
        subprocess.run(cmd, cwd=cwd, stdout=f, stderr=subprocess.STDOUT, check=True)


def read_case(base, expected):
    if int(base.with_suffix('.exit').read_text()) != 0:
        raise ValueError('nonzero benchmark suite exit')
    result = {}
    with base.with_suffix('.csv').open(newline='') as f:
        for row in csv.DictReader(f, skipinitialspace=True):
            name = row['name'].strip()
            mean, ci = float(row['mean (ns)']), float(row['confidence (%)'])
            if name in result or not math.isfinite(mean) or mean <= 0 or not math.isfinite(ci) or not 0 <= ci <= 2.5:
                raise ValueError('invalid measurement: ' + name)
            result[name] = mean / 4096
    if set(result) != set(expected):
        raise ValueError('unexpected benchmark set')
    return result


def spread(xs):
    return 100 * (max(xs) - min(xs)) / statistics.median(xs)


def analyze(out):
    meta = json.loads((out/'metadata.json').read_text())
    repeats = meta['repeats']; suites = meta['cases']; data = {}; warnings = []
    for v in meta['variants']:
        for s, cases in suites.items():
            for r in range(1, repeats+1):
                base=out/f'run-{r}-{s}-{v}'
                if meta['full']:
                    try:
                        data[v,s,r]=read_case(base,cases)
                    except (OSError,ValueError,KeyError,TypeError) as e:
                        warnings.append(f'{v} {s} round {r}: {e}')
                else:
                    data[v,s,r]={}
                    for n in cases:
                        try:
                            raw=base.with_name(base.name+'-'+n.replace('.','_'))
                            data[v,s,r].update(read_case(raw,[n]))
                        except (OSError,ValueError,KeyError,TypeError) as e:
                            warnings.append(f'{v} {n} round {r}: {e}')
    rows = []
    for s, cases in suites.items():
        for n in cases:
            for v in meta['variants']:
                xs = [data[v,s,r][n] for r in range(1,repeats+1) if n in data.get((v,s,r),{})]
                controls = [data['v0',s,r][n] for r in range(1,repeats+1) if n in data.get(('v0',s,r),{})]
                ratios = [100*(data[v,s,r][n]/data['v0',s,r][n]-1) for r in range(1,repeats+1) if n in data.get((v,s,r),{}) and n in data.get(('v0',s,r),{})]
                med = statistics.median(xs) if xs else None
                sp = spread(xs) if xs else None
                delta = statistics.median(ratios) if ratios else None
                if len(xs)!=repeats or len(ratios)!=repeats: flag='INCOMPLETE'
                elif repeats<3: flag='SMOKE'
                elif sp>5 or spread(controls)>5: flag='NOISY'
                elif v=='v0': flag='BASELINE'
                elif delta>10: flag='CHECK REGRESSION'
                elif delta<-10: flag='CHECK IMPROVEMENT'
                else: flag='OK'
                rows.append((v,n,len(xs),med,sp,delta,flag))
    def fmt(x): return '-' if x is None else f'{x:.3f}'
    lines=['Correctness gates: '+('SKIPPED (diagnostic only; not eligible for acceptance)' if meta['skip_tests'] else 'Release and sanitizer CTest required before measurement.'),'ns per operation; activate_abort_64 is tick + abort. Delta = median paired change vs V0.',f'{"Variant":8} {"Benchmark":34} {"Valid":5} {"Median":>10} {"Spread%":>9} {"Delta%":>9} Flag']
    for v,n,c,m,s,d,f in rows:
        lines.append(f'{v:8} {n:34} {c:5} {fmt(m):>10} {fmt(s):>9} {fmt(d):>9} {f}')
    lines.extend('WARNING: '+w for w in warnings)
    report='\n'.join(lines)+'\n'; (out/'summary.txt').write_text(report); print(report,end='')
    with (out/'summary.csv').open('w',newline='') as f:
        w=csv.writer(f); w.writerow(('variant','benchmark','valid_runs','median_ns','spread_pct','paired_delta_pct','flag')); w.writerows(rows)
    return int(bool(warnings or any(r[-1] in ('NOISY','INCOMPLETE') for r in rows)))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cpu',type=int,default=0); p.add_argument('--cc',default=os.environ.get('CC','cc'))
    p.add_argument('--repeats',type=int,default=3); p.add_argument('--suite',choices=(*SUITES,'all'),default='all')
    p.add_argument('--output',type=Path); p.add_argument('--build-only',action='store_true')
    p.add_argument('--skip-tests',action='store_true',help='diagnostic only: not eligible for acceptance')
    p.add_argument('--analyze',type=Path)
    p.add_argument('--full',action='store_true',help='run complete suites, not focused cases')
    p.add_argument('--variants',nargs='+',choices=VARIANTS,default=list(VARIANTS))
    a=p.parse_args()
    if a.analyze: return analyze(a.analyze)
    variants=tuple(dict.fromkeys(a.variants))
    if 'v0' not in variants: p.error('v0 control is required')
    if a.repeats<1: p.error('repeats must be positive')
    if a.cpu not in os.sched_getaffinity(0): p.error('CPU unavailable')
    os.sched_setaffinity(0,{a.cpu})
    cc=shutil.which(a.cc)
    if not cc: p.error('compiler not found')
    vendor=ROOT/'vendors/ubench/ubench.h'
    if not vendor.is_file(): p.error('initialize ubench submodule')
    if not a.skip_tests and not (ROOT/'vendors/unity/CMakeLists.txt').is_file(): p.error('initialize Unity submodule')
    if sha(ROOT/'src/runtime.c') != (DATA/'runtime.sha256').read_text().strip(): p.error('runtime.c differs from BT5/BT6 experiment baseline; do not apply variants blindly')
    suites=SUITES if a.suite=='all' else (a.suite,)
    out=(a.output or ROOT/'benchmark-results'/datetime.now().strftime('bt71e-%Y%m%d-%H%M%S')).resolve()
    out.mkdir(parents=True,exist_ok=False); build=out/'build'; build.mkdir(); common=build/'common'; common.mkdir()
    shutil.copy2(vendor,common/'ubench.h')
    cases={}
    for s in suites:
        source=ROOT/'benchmarks'/f'bench_{s}.c'; shutil.copy2(source,common/source.name)
        text=source.read_text()
        if not re.search(r'^#define BREEZE_BENCH_TICKS 4096u$',text,re.M): p.error('unexpected benchmark batch size: '+s)
        cases[s]=[f'{x}.{y}' for x,y in re.findall(r'\bUBENCH\(\s*(\w+)\s*,\s*(\w+)\s*\)',text)]
        if not cases[s]: p.error('no benchmark cases: '+s)
        if not a.full:
            selected=[s+'.'+n for n in FOCUSED[s]]
            if not set(selected)<=set(cases[s]): p.error('missing focused case: '+s)
            cases[s]=selected
    meta={'variants':variants,'full':a.full,'compiler':subprocess.check_output([cc,'--version'],text=True),'flags':FLAGS,'cpu':a.cpu,'repeats':a.repeats,'cases':cases,'skip_tests':a.skip_tests,'environment':{},'benchmark_hashes':{f.name:sha(f) for f in common.iterdir()}}
    for f in (f'/sys/devices/system/cpu/cpu{a.cpu}/cpufreq/scaling_governor',f'/sys/devices/system/cpu/cpu{a.cpu}/cpufreq/energy_performance_preference','/sys/devices/system/cpu/intel_pstate/status','/sys/devices/system/cpu/intel_pstate/no_turbo'):
        try: meta['environment'][f]=Path(f).read_text().strip()
        except OSError: pass
    for cmd in (['lscpu'],['uname','-a'],['powerprofilesctl','get'],['git','-C',str(ROOT),'rev-parse','HEAD'],['git','-C',str(ROOT),'status','--short']):
        try: meta['environment'][' '.join(cmd)]=subprocess.check_output(cmd,text=True,stderr=subprocess.STDOUT).strip()
        except (OSError,subprocess.CalledProcessError): pass
    (out/'metadata.json').write_text(json.dumps(meta,indent=2)+'\n')
    manifest={}
    for v in variants:
        print('Building',v,flush=True); dest=build/v; dest.mkdir(); log=out/f'{v}-build.log'
        for sub in ('src','include','tests','examples'): shutil.copytree(ROOT/sub,dest/sub)
        shutil.copy2(ROOT/'CMakeLists.txt',dest/'CMakeLists.txt')
        if v!='v0':
            run(['patch','--batch','--forward','--dry-run','-p1','-i',str(DATA/f'{v}.patch')],log,cwd=dest)
            run(['patch','--batch','--forward','-p1','-i',str(DATA/f'{v}.patch')],log,cwd=dest)
        manifest[v]={str(f.relative_to(dest)):sha(f) for sub in ('src','include','tests','examples') for f in sorted((dest/sub).rglob('*')) if f.is_file()}
        objects=[]
        for source in sorted((dest/'src').glob('*.c')):
            obj=dest/(source.stem+'.o'); objects.append(str(obj))
            run([cc,*FLAGS,'-I'+str(dest/'include'),'-I'+str(dest/'src'),'-c',str(source),'-o',str(obj)],log)
        lib=dest/'libbreeze.a'; run(['ar','rcs',str(lib),*objects],log)
        run(['objdump','-drwC',str(dest/'runtime.o')],out/f'{v}-runtime-object.txt')
        for s in suites:
            binary=dest/f'bench_{s}'
            run([cc,*FLAGS,'-D_POSIX_C_SOURCE=200809L','-I'+str(dest/'include'),'-isystem',str(common),str(common/f'bench_{s}.c'),str(lib),'-lm','-o',str(binary)],log)
            manifest[v][binary.name]=sha(binary)
            if s==suites[0]:
                run(['objdump','-dwC',str(binary)],out/f'{v}-linked.txt')
                run(['nm','-S','--size-sort',str(binary)],out/f'{v}-symbols.txt')
        if not a.skip_tests:
            (dest/'vendors').symlink_to(ROOT/'vendors',target_is_directory=True)
            for mode in ('release','sanitizers'):
                testbuild=dest/f'test-{mode}'; testlog=out/f'{v}-{mode}-tests.log'
                run(['cmake','-S',str(dest),'-B',str(testbuild),'-DCMAKE_C_COMPILER='+cc,'-DCMAKE_BUILD_TYPE='+('Release' if mode=='release' else 'Debug'),'-DBREEZE_BUILD_TESTS=ON','-DBREEZE_BUILD_EXAMPLES=ON','-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_SANITIZERS='+('ON' if mode=='sanitizers' else 'OFF')],testlog)
                run(['cmake','--build',str(testbuild),'--parallel','2'],testlog)
                run(['ctest','--test-dir',str(testbuild),'--output-on-failure'],testlog)
            (dest/'vendors').unlink()
        (out/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    if a.build_only: print('Build-only results:',out); return 0
    order=[]
    # Rotate each case independently; full mode preserves original suite invocation.
    for r in range(a.repeats+1):
        for j,s in enumerate(suites):
            for k,case in enumerate([None] if a.full else cases[s]):
                seq=list(variants if r%2 else reversed(variants)); shift=(r+j+k)%len(seq); seq=seq[shift:]+seq[:shift]
                for v in seq:
                    base=out/(f'run-{r}-{s}-{v}' if r else f'warmup-{s}-{v}')
                    raw=base if case is None else base.with_name(base.name+'-'+case.replace('.','_'))
                    print(f'Round {r} / {case or s} / {v}',flush=True)
                    cmd=[str(build/v/f'bench_{s}'),'--output='+str(raw.with_suffix('.csv'))]
                    if case is not None: cmd.append('--filter='+case)
                    with raw.with_suffix('.log').open('w') as f:
                        rc=subprocess.run(cmd,stdout=f,stderr=subprocess.STDOUT).returncode
                    raw.with_suffix('.exit').write_text(str(rc)+'\n'); order.append((r,s,case,v,rc))
                    (out/'order.json').write_text(json.dumps(order,indent=2)+'\n')
    print('Results:',out,flush=True); return analyze(out)

if __name__=='__main__': raise SystemExit(main())
