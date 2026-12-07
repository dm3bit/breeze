#!/usr/bin/env python3
"""Compare accepted BT9 with BT10 and measure build-time composition."""
import argparse, csv, hashlib, json, math, os, shutil, statistics as st, subprocess as sp
from pathlib import Path
from datetime import datetime
ROOT=Path(__file__).resolve().parent.parent
DATA=ROOT/'scripts/bt106'
RUNTIME=['bench_runtime','bench_memory','bench_reactive','bench_parallel']
MODES=['v0','v1','v2']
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
    if case[0] in ('bench_agents','bench_compose_agents'):
        fixtures=[x for x in p.with_suffix('.log').read_text().splitlines() if x.startswith('fixture,')]
        if len(fixtures)!=1: raise ValueError('missing fixture')
        layout=list(map(int,fixtures[0].split(',')[1:]))
        if len(layout)!=6 or layout[0]!=int(case[2]) or layout[1]<1 or len(rows)!=1 or rows[0]['name']!='agents.sweep': raise ValueError('invalid fixture')
        scale=layout[0]*layout[1]
    out={}
    for r in rows:
        name=r['name']; divisor=32 if case[0]=='bench_compose' else scale
        value=float(r['mean (ns)'])/divisor; ci=float(r['confidence (%)'])
        if name in out or not math.isfinite(value) or value<=0 or not math.isfinite(ci) or ci<0: raise ValueError('invalid measurement')
        out[name]=(value,ci)
    if not out: raise ValueError('empty result')
    return out,layout

def definitions(prefix):
    rows={}
    for line in prefix.with_suffix('.log').read_text().splitlines():
        if line.startswith('definition,'):
            _,label,*fields=line.split(',')
            if label in rows or len(fields)!=9: raise ValueError('invalid definition row')
            rows[label]=list(map(int,fields))
    return rows

def analyze(d):
    m=json.loads((d/'manifest.json').read_text()); rows=[]; definition_rows=[]
    for case,vs in m['cases']:
        label='-'.join(case); values={}; layouts=[]; defs={}
        for v in vs:
            values[v]=[]
            for r in range(m['repeats']):
                prefix=d/f'run-{r+1}-{v}-{label}'
                x,l=read(prefix,case); values[v].append(x); layouts.append(l)
                q=definitions(prefix)
                if q:
                    if v in defs and defs[v]!=q: raise ValueError('definition changed between repetitions')
                    defs[v]=q
        expected_counts={'bench_runtime':4,'bench_memory':6,'bench_reactive':7,'bench_parallel':7,'bench_agents':1,'bench_compose_agents':1}
        for v in vs:
            expected= (8 if v=='v0' else 15) if case[0]=='bench_compose' else expected_counts[case[0]]
            names=set(values[v][0])
            if len(names)!=expected or any(set(x)!=names for x in values[v]): raise ValueError('unexpected benchmark set: '+label+' '+v)
            if case[0]=='bench_compose':
                common={'source_borrowed','source_owned','source_named','direct_borrowed','direct_owned','direct_named','library','archetypes_direct'}
                extra={'append_borrowed','append_owned','append_named','append_owned_1','append_owned_64','archetypes_reuse','archetypes_full'}
                if names!={'compose.'+n for n in common|(extra if v=='v1' else set())}: raise ValueError('unexpected construction names')
            elif names!=set(values[vs[0]][0]): raise ValueError('benchmark names mismatch: '+label)
        if any(l!=layouts[0] for l in layouts): raise ValueError('fixture mismatch: '+label)
        if case[0] in ('bench_compose','bench_compose_agents'):
            expected_labels={'borrowed','owned','named'} if case[0]=='bench_compose' else {'guard'}
            for v in vs:
                if set(defs.get(v,{}))!=expected_labels: raise ValueError('missing definition records')
                for k,z in defs[v].items():
                    ref=defs[vs[0]][k]
                    if z[:5]!=ref[:5] or z[7:]!=ref[7:]: raise ValueError('definition/instance layout mismatch')
                    if v=='v2' and z!=defs['v1'][k]: raise ValueError('direct/composed definition layout mismatch')
                    if z[5]-ref[5]!=z[6]-ref[6] or z[6]<ref[6] or (ref[6]==0 and z[6]!=0): raise ValueError('unexpected shared storage change')
                    definition_rows.append(dict(case=label,variant=v,definition=k,nodes=z[0],state_bytes=z[1],state_alignment=z[2],header_bytes=z[3],requested_bytes=z[4],shared_bytes=z[5],owned_bytes=z[6],metadata_bytes=z[7],stateful_nodes=z[8]))
        pairs=[]
        for v in vs[1:]:
            pairs.extend((vs[0],v,n,n) for n in sorted(set(values[vs[0]][0]) & set(values[v][0])))
        if case[0]=='bench_compose_agents' and 'v2' in vs: pairs.append(('v1','v2','agents.sweep','agents.sweep'))
        if case[0]=='bench_compose':
            for name in sorted(values['v1'][0]): pairs.append(('v1','v1',name,name))
            for a,b in [('direct_borrowed','append_borrowed'),('direct_owned','append_owned'),('direct_named','append_named'),('archetypes_direct','archetypes_reuse'),('archetypes_direct','archetypes_full')]:
                pairs.append(('v1','v1','compose.'+a,'compose.'+b))
        for ref,v,an,bn in pairs:
            a=[x[an][0] for x in values[ref]]; b=[x[bn][0] for x in values[v]]; ratios=[y/x for x,y in zip(a,b)]
            ci=max([x[an][1] for x in values[ref]]+[x[bn][1] for x in values[v]])
            delta=100*(st.median(ratios)-1)
            noisy=max(spread(a),spread(b),spread(ratios))>5 or ci>2.5
            flag='SMOKE' if m['repeats']<3 else 'NOISY' if noisy else 'ABSOLUTE' if ref==v and an==bn else 'REGRESSION' if delta>10 else 'IMPROVEMENT' if delta< -10 else 'OK'
            unit='ns/tick+abort' if bn=='parallel.activate_abort_64' else 'ns/agent' if case[0] in ('bench_agents','bench_compose_agents') else 'ns/operation' if case[0]=='bench_compose' else 'ns/root-tick'
            gate=(case[0]!='bench_compose' and ((ref,v) in (('v0','v1'),('v1','v2'))))
            rows.append(dict(case=label,benchmark=bn,reference_benchmark=an,unit=unit,reference=ref,variant=v,ns=st.median(b),reference_ns=st.median(a),paired_delta_pct=delta,spread_pct=spread(b),paired_spread_pct=spread(ratios),max_ci_pct=ci,flag=flag,acceptance_gate=gate))
    for name,data in [('summary.csv',rows),('definitions.csv',definition_rows)]:
        with (d/name).open('w',newline='') as f:
            w=csv.DictWriter(f,fieldnames=list(data[0])); w.writeheader(); w.writerows(data)
    print('Summary:',d/'summary.csv',flush=True)
    print('Acceptance comparisons:', {flag:sum(x['acceptance_gate'] and x['flag']==flag for x in rows) for flag in ('OK','REGRESSION','IMPROVEMENT','NOISY','SMOKE')},flush=True)

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('--cc',default='gcc'); p.add_argument('--cpu',type=int,default=0); p.add_argument('--repeats',type=int,default=4); p.add_argument('--count',type=int,default=10000); p.add_argument('--output',type=Path); p.add_argument('--analyze',type=Path); p.add_argument('--build-only',action='store_true'); p.add_argument('--quick',action='store_true'); p.add_argument('--timeout',type=int,default=180); p.add_argument('--jobs',type=int,default=2); a=p.parse_args()
    if a.analyze: analyze(a.analyze); return
    cc=shutil.which(a.cc)
    if not cc or a.cpu not in os.sched_getaffinity(0) or min(a.repeats,a.jobs,a.timeout,a.count)<1 or a.count>100000: p.error('invalid configuration')
    d=(a.output or ROOT/'benchmark-results'/('bt106-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve(); d.mkdir(parents=True,exist_ok=False); print('Results:',d,flush=True)
    sources={v:d/'sources'/v for v in ('v0','v1')}
    for s in sources.values():
        s.mkdir(parents=True)
        for name in ('src','include','tests','benchmarks','examples','vendors'): shutil.copytree(ROOT/name,s/name,ignore=shutil.ignore_patterns('.git','__pycache__'))
        shutil.copy2(ROOT/'CMakeLists.txt',s/'CMakeLists.txt')
    s=sources['v0']; run(['git','init','--quiet'],d/'git-init.log',s)
    for i in range(5,0,-1):
        patch=DATA/f'{i}.patch'; before=hashes(s)
        run(['git','apply','-R','--check','--exclude=docs/*',str(patch)],d/f'reverse-{i}-check.log',s)
        run(['git','apply','-R','--exclude=docs/*',str(patch)],d/f'reverse-{i}.log',s)
        after=hashes(s); changed={k for k in before.keys()|after.keys() if before.get(k)!=after.get(k)}
        expected={x.split(' b/',1)[1] for x in patch.read_text().splitlines() if x.startswith('diff --git a/') and not x.startswith('diff --git a/docs/')}
        if changed!=expected: raise RuntimeError(f'patch {i}: {changed ^ expected}')
    shutil.rmtree(s/'.git')
    if prod(s)!=json.loads((DATA/'bt9-fingerprints.json').read_text()): raise RuntimeError('BT9 fingerprint mismatch')
    if prod(sources['v1'])!=json.loads((DATA/'bt105-fingerprints.json').read_text()): raise RuntimeError('BT10.5 fingerprint mismatch')
    for target in (*RUNTIME,'bench_agents'):
        k=f'benchmarks/{target}.c'
        if (sources['v0']/k).read_bytes()!=(sources['v1']/k).read_bytes(): raise RuntimeError('legacy benchmark mismatch: '+target)
    for v,s in sources.items():
        for name in ('bench_compose_agents','bench_compose'):
            with (s/'benchmarks/CMakeLists.txt').open('a') as f:
                f.write(f'\nadd_executable({name} {name}.c)\ntarget_link_libraries({name} PRIVATE breeze::breeze breeze_ubench)\ntarget_include_directories({name} PRIVATE "${{PROJECT_SOURCE_DIR}}/src")\nbreeze_configure_target({name})\n')
                if v=='v1': f.write(f'target_compile_definitions({name} PRIVATE BT106_COMPOSITION=1)\n')
    with (sources['v0']/'tests/CMakeLists.txt').open('a') as f: f.write('\nbreeze_add_test(test_trace_order test_trace_order.c)\n')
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
    for v in ('v0','v1','v1trace'):
        s=sources['v0' if v=='v0' else 'v1']
        for san in (False,True):
            label=v+('-san' if san else '-rel'); b=d/'build'/label
            cmd=['cmake','-S',str(s),'-B',str(b),f'-DCMAKE_C_COMPILER={cc}','-DCMAKE_BUILD_TYPE='+('Debug' if san else 'Release'),'-DCMAKE_C_FLAGS=','-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG','-DBREEZE_BUILD_TESTS=ON','-DBREEZE_BUILD_EXAMPLES=ON','-DBREEZE_BUILD_BENCHMARKS='+('OFF' if san else 'ON'),'-DBREEZE_ENABLE_SANITIZERS='+('ON' if san else 'OFF'),'-DBREEZE_ENABLE_LTO=OFF','-DCMAKE_EXPORT_COMPILE_COMMANDS=ON']
            cmd+=['-DBREEZE_ENABLE_TRACE='+('ON' if v=='v1trace' else 'OFF')]
            run(cmd,d/f'{label}-configure.log'); run(['cmake','--build',str(b),'--parallel',str(a.jobs)],d/f'{label}-build.log'); run(['ctest','--test-dir',str(b),'--output-on-failure','--no-tests=error'],d/f'{label}-tests.log',env={**os.environ,'ASAN_OPTIONS':'detect_leaks=1','UBSAN_OPTIONS':'halt_on_error=1'} if san else None)
            n=len(json.loads(sp.check_output(['ctest','--test-dir',str(b),'--show-only=json-v1'],text=True))['tests'])
            if n!=(27 if v=='v0' else 31): raise RuntimeError(f'unexpected test count {n}')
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
        for key in ('nodes','state_bytes','header_bytes','padding_bytes','requested_bytes','tree_requested_bytes'):
            if layouts['v0'][w][key]!=layouts['v1'][w][key]: raise RuntimeError(f'production layout mismatch: {w} {key}')
        for key in ('nodes','state_bytes','tree_requested_bytes'):
            if layouts['v1'][w][key]!=layouts['v1trace'][w][key]: raise RuntimeError(f'trace layout mismatch: {w} {key}')
    codegen={}
    if shutil.which('objcopy'):
        for name in ('runtime','cancel','instance'):
            texts=[]
            for v in ('v0','v1'):
                obj=builds[v]/f'CMakeFiles/breeze.dir/src/{name}.c.o'
                dest=d/f'{v}-{name}.text'
                run(['objcopy','-O','binary','--only-section=.text',str(obj),str(dest)],d/f'{v}-{name}-objcopy.log')
                texts.append(dest.read_bytes())
            if not all(texts): raise RuntimeError(f'empty machine-code section: {name}')
            codegen[name]={'identical':texts[0]==texts[1],'bytes':[len(x) for x in texts]}
    meta['codegen_text']=codegen
    meta['binary_sha256']={v:{f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in (b/'benchmarks').glob('bench_*') if f.is_file() and os.access(f,os.X_OK)} for v,b in builds.items()}
    for v,b in builds.items(): shutil.copy2(b/'compile_commands.json',d/f'{v}-compile_commands.json')
    save(d/'metadata.json',meta)
    if a.build_only: return
    os.sched_setaffinity(0,{a.cpu}); cases=[]
    for target in RUNTIME: cases.append(([target],['v0','v1']))
    if not a.quick:
        for w in ('running','memory','reactive','parallel','guard'):
            for order in ('sequential','shuffled'): cases.append((['bench_agents',w,str(a.count),order],['v0','v1']))
    for order in (('sequential',) if a.quick else ('sequential','shuffled')): cases.append((['bench_compose_agents','advanced',str(a.count),order],MODES))
    cases.append((['bench_compose'],['v0','v1'])); save(d/'manifest.json',{'cases':cases,'repeats':a.repeats,'quick':a.quick})
    orders=[]
    for r in range(a.repeats):
        for case,vs in (cases if r%2==0 else reversed(cases)):
            offset=(r//2)%len(vs); order=vs[offset:]+vs[:offset]
            if r%2: order=order[::-1]
            for v in order:
                label='-'.join(case); prefix=d/f'run-{r+1}-{v}-{label}'; b=builds['v0' if v=='v0' else 'v1']; env=os.environ.copy(); env['BREEZE_BENCH_COMPOSE']='composed' if v=='v2' else 'direct'
                run([str(b/'benchmarks'/case[0]),*case[1:],'--output='+str(prefix.with_suffix('.csv'))],prefix.with_suffix('.log'),env=env,timeout=a.timeout); orders.append([r+1,v,label]); save(d/'order.json',orders); print(r+1,v,label,flush=True)
    analyze(d)
if __name__=='__main__': main()
