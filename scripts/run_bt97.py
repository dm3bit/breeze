#!/usr/bin/env python3
"""Compare accepted BT8 with BT9, and characterize optional tracing."""
import argparse, csv, hashlib, json, math, os, shutil, statistics as st, subprocess as sp
from pathlib import Path
from datetime import datetime
ROOT=Path(__file__).resolve().parent.parent
DATA=ROOT/'scripts/bt97'
RUNTIME=['bench_runtime','bench_memory','bench_reactive','bench_parallel']
MODES=['v0','v1','v2','v3','v4']
def hashes(p):
    return {str(f.relative_to(p)):hashlib.sha256(f.read_bytes()).hexdigest() for f in sorted(p.rglob('*')) if f.is_file() and '.git' not in f.relative_to(p).parts}
def prod(p): return {k:v for k,v in hashes(p).items() if k.startswith(('src/','include/')) or k=='CMakeLists.txt'}
def save(p,x): p.write_text(json.dumps(x,indent=2)+'\n')
def run(cmd,log,cwd=None,env=None,timeout=None):
    with log.open('w') as f: sp.run(cmd,cwd=cwd,env=env,stdout=f,stderr=sp.STDOUT,check=True,timeout=timeout)
def spread(x): return 100*(max(x)-min(x))/st.median(x)
def read(p,case):
    with p.with_suffix('.csv').open() as f:
        rows=[{k.strip():v.strip() for k,v in r.items() if k is not None and v is not None} for r in csv.DictReader(f,skipinitialspace=True)]
    layout=[]; scale=4096
    if case[0] in ('bench_agents','bench_trace_agents'):
        fixtures=[x for x in p.with_suffix('.log').read_text().splitlines() if x.startswith('fixture,')]
        if len(fixtures)!=1: raise ValueError('missing fixture')
        layout=list(map(int,fixtures[0].split(',')[1:]))
        if len(layout)!=6 or layout[0]!=int(case[2]) or layout[1]<1 or len(rows)!=1 or rows[0]['name']!='agents.sweep': raise ValueError('invalid fixture')
        scale=layout[0]*layout[1]
    out={}
    for r in rows:
        name=r['name']; divisor=32 if case[0]=='bench_observe' and name.split('.')[-1] in ('text','dot','construct_plain','construct_named') else scale
        value=float(r['mean (ns)'])/divisor; ci=float(r['confidence (%)'])
        if name in out or not math.isfinite(value) or value<=0 or not math.isfinite(ci) or ci<0: raise ValueError('invalid measurement')
        out[name]=(value,ci)
    if not out: raise ValueError('empty result')
    return out,layout

def analyze(d):
    m=json.loads((d/'manifest.json').read_text()); rows=[]
    for case,vs in m['cases']:
        label='-'.join(case); values={}; layouts=[]
        for v in vs:
            values[v]=[]
            for r in range(m['repeats']):
                prefix=d/f'run-{r+1}-{v}-{label}'
                x,l=read(prefix,case); values[v].append(x); layouts.append(l)
                if case[0]=='bench_trace_agents':
                    events=[line for line in prefix.with_suffix('.log').read_text().splitlines() if line.startswith('events,')]
                    if v in ('v3','v4'):
                        if len(events)!=1 or int(events[0].split(',')[1])<=0: raise ValueError('missing trace deliveries')
                    elif events: raise ValueError('unexpected attached trace sink')
        names=set(values[vs[0]][0])
        expected_counts={'bench_runtime':4,'bench_memory':6,'bench_reactive':7,'bench_parallel':7,'bench_observe':7,'bench_agents':1,'bench_trace_agents':1}
        if len(names)!=expected_counts[case[0]]: raise ValueError('unexpected benchmark count: '+label)
        if any(set(x)!=names for v in vs for x in values[v]) or any(l!=layouts[0] for l in layouts): raise ValueError('fixture mismatch: '+label)
        pairs=[(vs[0],v) for v in vs]
        if 'v0' in vs and 'v2' in vs: pairs.append(('v1','v2'))
        if 'v2' in vs: pairs += [('v2',v) for v in ('v3','v4') if v in vs]
        for ref,v in pairs:
            for name in sorted(names):
                a=[x[name][0] for x in values[ref]]; b=[x[name][0] for x in values[v]]; ratios=[y/x for x,y in zip(a,b)]
                ci=max(x[name][1] for w in (ref,v) for x in values[w]); delta=100*(st.median(ratios)-1)
                noisy=max(spread(a),spread(b),spread(ratios))>5 or ci>2.5
                flag='ABSOLUTE' if ref==v and m['repeats']>=3 and not noisy else 'SMOKE' if m['repeats']<3 else 'NOISY' if noisy else 'REGRESSION' if delta>10 else 'IMPROVEMENT' if delta< -10 else 'OK'
                unit='ns/tick+abort' if name=='parallel.activate_abort_64' else 'ns/agent' if case[0] in ('bench_agents','bench_trace_agents') else 'ns/tree' if case[0]=='bench_observe' and name.split('.')[-1] in ('text','dot','construct_plain','construct_named') else 'ns/lookup' if case[0]=='bench_observe' else 'ns/root-tick'
                rows.append(dict(case=label,benchmark=name,unit=unit,reference=ref,variant=v,ns=st.median(b),reference_ns=st.median(a),paired_delta_pct=delta,spread_pct=spread(b),paired_spread_pct=spread(ratios),max_ci_pct=ci,flag=flag,acceptance_gate=(ref=='v0' and v=='v1')))
    with (d/'summary.csv').open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0])); w.writeheader(); w.writerows(rows)
    print('Summary:',d/'summary.csv',flush=True)
    print('Production comparison:', {flag:sum(x['acceptance_gate'] and x['flag']==flag for x in rows) for flag in ('OK','REGRESSION','IMPROVEMENT','NOISY','SMOKE')},flush=True)

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('--cc',default='gcc'); p.add_argument('--cpu',type=int,default=0); p.add_argument('--repeats',type=int,default=4); p.add_argument('--count',type=int,default=10000); p.add_argument('--output',type=Path); p.add_argument('--analyze',type=Path); p.add_argument('--build-only',action='store_true'); p.add_argument('--quick',action='store_true'); p.add_argument('--timeout',type=int,default=180); p.add_argument('--jobs',type=int,default=2); a=p.parse_args()
    if a.analyze: analyze(a.analyze); return
    cc=shutil.which(a.cc)
    if not cc or a.cpu not in os.sched_getaffinity(0) or min(a.repeats,a.jobs,a.timeout,a.count)<1 or a.count>100000: p.error('invalid configuration')
    d=(a.output or ROOT/'benchmark-results'/('bt97-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve(); d.mkdir(parents=True,exist_ok=False); print('Results:',d,flush=True)
    sources={v:d/'sources'/v for v in ('v0','v1')}
    for s in sources.values():
        s.mkdir(parents=True)
        for name in ('src','include','tests','benchmarks','examples','vendors'): shutil.copytree(ROOT/name,s/name,ignore=shutil.ignore_patterns('.git','__pycache__'))
        shutil.copy2(ROOT/'CMakeLists.txt',s/'CMakeLists.txt')
    s=sources['v0']; run(['git','init','--quiet'],d/'git-init.log',s)
    for i in range(6,0,-1):
        patch=DATA/f'{i}.patch'; before=hashes(s)
        run(['git','apply','-R','--check','--exclude=docs/*',str(patch)],d/f'reverse-{i}-check.log',s)
        run(['git','apply','-R','--exclude=docs/*',str(patch)],d/f'reverse-{i}.log',s)
        after=hashes(s); changed={k for k in before.keys()|after.keys() if before.get(k)!=after.get(k)}
        expected={x.split(' b/',1)[1] for x in patch.read_text().splitlines() if x.startswith('diff --git a/') and not x.startswith('diff --git a/docs/')}
        if changed!=expected: raise RuntimeError(f'patch {i}: {changed ^ expected}')
    shutil.rmtree(s/'.git')
    if prod(s)!=json.loads((DATA/'bt8-fingerprints.json').read_text())['v3']: raise RuntimeError('BT8 fingerprint mismatch')
    if prod(sources['v1'])!=json.loads((DATA/'bt96-fingerprints.json').read_text()): raise RuntimeError('BT9.6 fingerprint mismatch')
    for target in (*RUNTIME,'bench_agents'):
        k=f'benchmarks/{target}.c'
        if (sources['v0']/k).read_bytes()!=(sources['v1']/k).read_bytes(): raise RuntimeError('legacy benchmark mismatch: '+target)
    for v,s in sources.items():
        for name in ('bench_trace_agents','bench_observe'):
            if v=='v0' and name=='bench_observe': continue
            with (s/'benchmarks/CMakeLists.txt').open('a') as f: f.write(f'\nadd_executable({name} {name}.c)\ntarget_link_libraries({name} PRIVATE breeze::breeze breeze_ubench)\nbreeze_configure_target({name})\n')
    with (sources['v1']/'tests/CMakeLists.txt').open('a') as f: f.write('\nbreeze_add_test(test_trace_order test_trace_order.c)\n')
    meta={'compiler':sp.check_output([cc,'--version'],text=True),'cpu':a.cpu,'source_sha256':{v:hashes(s) for v,s in sources.items()},'tests':{},'platform':os.uname()._asdict() if hasattr(os.uname(),'_asdict') else list(os.uname()),'affinity':sorted(os.sched_getaffinity(0))}; save(d/'metadata.json',meta)
    def capture(cmd):
        try: return sp.check_output(cmd,stderr=sp.STDOUT,text=True)
        except (OSError,sp.CalledProcessError): return None
    meta['lscpu']=capture(['lscpu']); meta['git_revision']=capture(['git','-C',str(ROOT),'rev-parse','HEAD']); meta['git_status']=capture(['git','-C',str(ROOT),'status','--short']); meta['power_profile']=capture(['powerprofilesctl','get'])
    cpu=Path(f'/sys/devices/system/cpu/cpu{a.cpu}/cpufreq')
    for name in ('scaling_governor','energy_performance_preference'):
        try: meta[name]=(cpu/name).read_text().strip()
        except OSError: meta[name]=None
    save(d/'metadata.json',meta)
    builds={}
    for v in ('v0','v1','v2'):
        s=sources['v0' if v=='v0' else 'v1']
        for san in (False,True):
            label=v+('-san' if san else '-rel'); b=d/'build'/label
            cmd=['cmake','-S',str(s),'-B',str(b),f'-DCMAKE_C_COMPILER={cc}','-DCMAKE_BUILD_TYPE='+('Debug' if san else 'Release'),'-DCMAKE_C_FLAGS=','-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG','-DBREEZE_BUILD_TESTS=ON','-DBREEZE_BUILD_EXAMPLES=ON','-DBREEZE_BUILD_BENCHMARKS='+('OFF' if san else 'ON'),'-DBREEZE_ENABLE_SANITIZERS='+('ON' if san else 'OFF'),'-DBREEZE_ENABLE_LTO=OFF','-DCMAKE_EXPORT_COMPILE_COMMANDS=ON']
            if v!='v0': cmd+=['-DBREEZE_ENABLE_TRACE='+('ON' if v=='v2' else 'OFF')]
            run(cmd,d/f'{label}-configure.log'); run(['cmake','--build',str(b),'--parallel',str(a.jobs)],d/f'{label}-build.log'); run(['ctest','--test-dir',str(b),'--output-on-failure','--no-tests=error'],d/f'{label}-tests.log')
            n=len(json.loads(sp.check_output(['ctest','--test-dir',str(b),'--show-only=json-v1'],text=True))['tests'])
            if n!=(19 if v=='v0' else 27): raise RuntimeError(f'unexpected test count {n}')
            meta['tests'][label]=n; save(d/'metadata.json',meta); print(label,n,'tests passed',flush=True)
            if not san: builds[v]=b
        for name in ('runtime','cancel','instance'):
            obj=builds[v]/f'CMakeFiles/breeze.dir/src/{name}.c.o'
            if shutil.which('objdump'): run(['objdump','-drwC',str(obj)],d/f'{v}-{name}-object.txt')
    # Memory-layout verification is untimed. Existing Linux/glibc allocation probe.
    layouts={}
    for v,b in builds.items():
        layouts[v]={}
        for workload in ('stateless','action','wide','parallel','payload'):
            log=d/f'{v}-layout-{workload}.txt'
            run([str(b/'benchmarks/bench_alloc'),'footprint',workload,'1'],log)
            lines=log.read_text().splitlines()
            record=next(csv.DictReader(lines[:2]))
            if record['workload']!=workload: raise ValueError('wrong layout workload')
            layouts[v][workload]={k:int(record[k]) for k in ('nodes','state_bytes','header_bytes','padding_bytes','requested_bytes','tree_requested_bytes')}
    save(d/'layout.json',layouts)
    for w in layouts['v0']:
        for key in ('nodes','state_bytes','header_bytes','padding_bytes','requested_bytes'):
            if layouts['v0'][w][key]!=layouts['v1'][w][key]: raise RuntimeError(f'production layout mismatch: {w} {key}')
        for key in ('nodes','state_bytes','tree_requested_bytes'):
            if layouts['v1'][w][key]!=layouts['v2'][w][key]: raise RuntimeError(f'trace layout mismatch: {w} {key}')
    codegen={}
    if shutil.which('objcopy'):
        for name in ('runtime','cancel','instance'):
            texts=[]
            for v in ('v0','v1'):
                obj=builds[v]/f'CMakeFiles/breeze.dir/src/{name}.c.o'
                dest=d/f'{v}-{name}.text'
                run(['objcopy','-O','binary','--only-section=.text',str(obj),str(dest)],d/f'{v}-{name}-objcopy.log')
                texts.append(dest.read_bytes())
            codegen[name]={'identical':texts[0]==texts[1],'bytes':[len(x) for x in texts]}
    meta['codegen_text']=codegen
    meta['binary_sha256']={v:{f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in (b/'benchmarks').glob('bench_*') if f.is_file() and os.access(f,os.X_OK)} for v,b in builds.items()}
    for v,b in builds.items(): shutil.copy2(b/'compile_commands.json',d/f'{v}-compile_commands.json')
    save(d/'metadata.json',meta)
    if a.build_only: return
    os.sched_setaffinity(0,{a.cpu}); cases=[]
    for target in RUNTIME: cases.append(([target],['v0','v1','v2']))
    if not a.quick:
        for w in ('running','memory','reactive','parallel','guard'):
            for order in ('sequential','shuffled'): cases.append((['bench_agents',w,str(a.count),order],['v0','v1','v2']))
    for order in (('sequential',) if a.quick else ('sequential','shuffled')): cases.append((['bench_trace_agents','advanced',str(a.count),order],MODES))
    cases.append((['bench_observe'],['v1','v2'])); save(d/'manifest.json',{'cases':cases,'repeats':a.repeats,'quick':a.quick})
    orders=[]
    for r in range(a.repeats):
        for case,vs in (cases if r%2==0 else reversed(cases)):
            offset=(r//2)%len(vs); order=vs[offset:]+vs[:offset]
            if r%2: order=order[::-1]
            for v in order:
                label='-'.join(case); prefix=d/f'run-{r+1}-{v}-{label}'; b=builds[v if v in builds else 'v2']; env=os.environ.copy(); env['BREEZE_BENCH_TRACE']={'v3':'all','v4':'one'}.get(v,'none')
                run([str(b/'benchmarks'/case[0]),*case[1:],'--output='+str(prefix.with_suffix('.csv'))],prefix.with_suffix('.log'),env=env,timeout=a.timeout); orders.append([r+1,v,label]); save(d/'order.json',orders); print(r+1,v,label,flush=True)
    analyze(d)
if __name__=='__main__': main()
