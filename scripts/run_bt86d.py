#!/usr/bin/env python3
"""BT8.6d: isolated dispatcher recovery experiment (requires BT8.6)."""
from run_bt86 import *
import run_bt86 as base

VS=('v0','v1','v2','v3','v4')
PAIRS=[('v0',v) for v in VS[1:]]+[('v1',v) for v in VS[2:]]

def balanced_order(vs,offset):
    # Williams design: even n uses n rows; odd n adds reversed rows.
    n=len(vs)
    if not n: return []
    row=[0]+[(i+1)//2 if i%2 else n-i//2 for i in range(1,n)]
    k=offset%(n if n%2==0 else 2*n)
    result=[vs[(i+k%n)%n] for i in row]
    return result[::-1] if k>=n else result

def measure(d,b,r,v,c,timeout):
    if c[0] not in ('std','advanced'): return base.measure(d,b,r,v,c,timeout)
    p=stem(d,r,v,c)
    cmd=[str(b/'benchmarks'/('bench_std' if c[0]=='std' else 'bench_advanced_agents'))]
    if c[0]=='advanced': cmd+=['advanced',*map(str,c[1:])]
    cmd+=['--output='+str(p.with_suffix('.csv'))]
    with p.with_suffix('.log').open('w') as f:
        try: code=sp.run(cmd,stdout=f,stderr=sp.STDOUT,timeout=timeout).returncode
        except sp.TimeoutExpired: code=124
    p.with_suffix('.exit').write_text(str(code)+'\n')
    print(r,v,*c,'exit=',code,flush=True)

def read(p,c):
    if c[0] not in ('std','advanced'): return legacy_read(p,c)
    if int(p.with_suffix('.exit').read_text())!=0: raise ValueError('process failed')
    if c[0]=='advanced':
        x,e=agents.parse_result(p.with_suffix('.csv'),p.with_suffix('.log'),c[1],0)
        if x is None: raise ValueError(e)
        return {'agents.sweep':({k:x[k] for k in ('sweeps','nodes','state_bytes','context_bytes','harness_bytes')},{'ns':x['ns_per_agent'],'ci':x['confidence_pct']})}
    records={}
    with p.with_suffix('.csv').open() as f:
        for row in csv.DictReader(f,skipinitialspace=True):
            row={k.strip():v.strip() for k,v in row.items() if k is not None and v is not None}
            name=row['name']; ns=float(row['mean (ns)'])/4096; ci=float(row['confidence (%)'])
            if name in records or not math.isfinite(ns) or ns<=0 or not math.isfinite(ci) or ci<0: raise ValueError('invalid record')
            records[name]=({}, {'ns':ns,'ci':ci})
    if set(records)!=STD_NAMES: raise ValueError('unexpected standard benchmark names')
    return records

legacy_read=base.read
base.read=read

def compare(d,m):
    rows=[]; failed=False
    for pair in PAIRS:
        if not all(v in m['variants'] for v in pair): continue
        cases=[c for c in m['cases'] if 'v0' not in pair or c[0] not in ('std','advanced')]
        if not cases: continue
        failed=bool(base.compare_pair(d,dict(m,cases=cases),pair)) or failed
        with (d/('summary-'+pair[0]+'-'+pair[1]+'.csv')).open(newline='') as f: rows.extend(csv.DictReader(f))
    if not rows: raise RuntimeError('no comparison rows')
    with (d/'summary.csv').open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(dict.fromkeys(k for r in rows for k in r))); w.writeheader(); w.writerows(rows)
    return int(failed)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cpu',type=int,default=0); p.add_argument('--cc',default='gcc')
    p.add_argument('--groups',nargs='+',choices=('runtime','agents'),default=['runtime','agents'])
    p.add_argument('--agent-count',type=int,choices=agents.COUNTS,default=10000)
    p.add_argument('--repeats',type=int,default=10); p.add_argument('--timeout',type=int,default=120)
    p.add_argument('--variants',nargs='+',choices=VS,default=list(VS)); p.add_argument('--output',type=Path); p.add_argument('--analyze',type=Path)
    p.add_argument('--build-only',action='store_true'); p.add_argument('--skip-tests',action='store_true',help='diagnostic only')
    p.add_argument('--advanced-counts',nargs='+',type=int,choices=agents.COUNTS,default=[10000])
    p.add_argument('--skip-new',action='store_true')
    a=p.parse_args()
    if a.analyze:
        return compare(a.analyze,json.loads((a.analyze/'manifest.json').read_text()))
    cc=shutil.which(a.cc)
    if not cc or a.cpu not in os.sched_getaffinity(0) or min(a.repeats,a.timeout)<1: p.error('invalid compiler, CPU or numeric option')
    os.sched_setaffinity(0,{a.cpu})
    d=(a.output or ROOT/'benchmark-results'/('bt86d-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve(); d.mkdir(parents=True,exist_ok=False)
    print('Results:',d,flush=True)
    cases=cases_for(a); variants=tuple(v for v in VS if v in a.variants)
    if not any(x in variants and y in variants for x,y in PAIRS): p.error('choose at least one supported comparison pair')
    if not a.skip_new: cases += [['std']]+[['advanced',n,o] for n in sorted(set(a.advanced_counts)) for o in ('sequential','shuffled') if n>1 or o=='sequential']
    manifest=dict(variants=variants,cases=cases,repeats=a.repeats,cpu=a.cpu,compiler=cc,skip_tests=a.skip_tests)
    save(d/'manifest.json',manifest)
    (d/'sources').mkdir(); (d/'build').mkdir()
    sources={v:d/'sources'/v for v in VS}; builds={v:d/'build'/v for v in VS}
    sources['v1'].mkdir()
    for name in ('src','include','tests','benchmarks','examples','vendors'):
        shutil.copytree(ROOT/name,sources['v1']/name,ignore=shutil.ignore_patterns('.git','__pycache__'))
    shutil.copy2(ROOT/'CMakeLists.txt',sources['v1']/'CMakeLists.txt')
    def fingerprint(path):
        return {str(f.relative_to(path)):agents.digest(f) for f in sorted(path.rglob('*')) if f.is_file() and '.git' not in f.relative_to(path).parts}
    h={'v1':fingerprint(sources['v1'])}; changed={}
    shutil.copytree(sources['v1'],sources['v0'])
    run(['git','init','--quiet',str(sources['v0'])],d/'snapshot-git-init.log')
    for patch in PATCH_ORDER:
        before=fingerprint(sources['v0'])
        run(['git','apply','-R','--check','--verbose','--exclude=docs/*',str(PATCHES/patch)],d/(patch+'-check.log'),sources['v0'])
        run(['git','apply','-R','--verbose','--exclude=docs/*',str(PATCHES/patch)],d/(patch+'-reverse.log'),sources['v0'])
        after=fingerprint(sources['v0'])
        actual={k for k in before.keys()|after.keys() if before.get(k)!=after.get(k) and not k.startswith('.git/')}
        expected={line.split(' b/',1)[1] for line in (PATCHES/patch).read_text().splitlines() if line.startswith('diff --git a/') and not line.startswith('diff --git a/docs/')}
        if actual!=expected: raise RuntimeError(f'{patch}: unexpected differences: {actual ^ expected}')
        changed[patch]=sorted(actual)
    shutil.rmtree(sources['v0']/'.git')
    h['v0']=fingerprint(sources['v0'])
    expected_runtime={'v0':'09aee3a133e2e077aef84299e698314bbd75c9b7af04d8ac1c2144b68847e2ad','v1':'19e4754f6af34df718bcaba520514b05e8b8c7db1d1f342e2a625045eb758e76'}
    for v,digest in expected_runtime.items():
        if h[v]['src/runtime.c']!=digest: raise RuntimeError(f'{v}: runtime differs from measured BT8.6 baseline')
    for name in ('bench_runtime.c','bench_memory.c','bench_reactive.c','bench_parallel.c','bench_agents.c','bench_cancel.c'):
        key='benchmarks/'+name
        if h['v0'][key]!=h['v1'][key]: raise RuntimeError('benchmark mismatch: '+key)
    # New benchmarks are already copied into both snapshots, but only registered in BT8.
    with (sources['v1']/'benchmarks/CMakeLists.txt').open('a') as f: f.write('\ninclude(bt86.cmake)\n')
    h['v1']=fingerprint(sources['v1'])
    for v in variants:
        if v in ('v0','v1'): continue
        shutil.copytree(sources['v1'], sources[v])
        run(['git','init','--quiet',str(sources[v])],d/(v+'-git-init.log'))
        patch=ROOT/'scripts/bt86d'/(v+'.patch')
        run(['git','apply','--check',str(patch)],d/(v+'-patch-check.log'),sources[v])
        run(['git','apply',str(patch)],d/(v+'-patch.log'),sources[v])
        shutil.rmtree(sources[v]/'.git')
        h[v]=fingerprint(sources[v])
        diff={k for k in h[v].keys()|h['v1'].keys() if h[v].get(k)!=h['v1'].get(k)}
        if diff!={'src/runtime.c'}: raise RuntimeError(f'{v}: unexpected changes {diff}')
        changed[v]=sorted(diff)
    cpu=f'/sys/devices/system/cpu/cpu{a.cpu}/cpufreq'
    meta=dict(runner_sha256={f.name:agents.digest(f) for f in [Path(__file__),Path(base.__file__),Path(cancel.__file__),Path(agents.__file__),Path(alloc.__file__)]}, uname=agents.capture(['uname','-a']),libc=agents.capture(['ldd','--version']),source_sha256=h,changed_files=changed,patch_sha256={p:agents.digest(PATCHES/p) for p in PATCH_ORDER},compiler=agents.capture([cc,'--version']),cpu_info=agents.capture(['lscpu']),power_profile=agents.capture(['powerprofilesctl','get']),governor=agents.read_optional(cpu+'/scaling_governor'),epp=agents.read_optional(cpu+'/energy_performance_preference'),no_turbo=agents.read_optional('/sys/devices/system/cpu/intel_pstate/no_turbo'),affinity=sorted(os.sched_getaffinity(0)),git_revision=agents.capture(['git','rev-parse','HEAD']),git_status=agents.capture(['git','status','--short']),test_gates={},binary_sha256={})
    meta['dispatcher_patch_sha256']={v:agents.digest(ROOT/'scripts/bt86d'/(v+'.patch')) for v in variants if v not in ('v0','v1')}
    save(d/'metadata.json',meta)
    targets=sorted(set(target(c) for c in cases if c[0] not in ('std','advanced')))
    for v in variants:
        if not a.skip_tests:
            for san in (False,True):
                label=v+('-sanitizers' if san else '-release'); b=d/'build'/label
                configure(sources[v],b,cc,True,san,d/(label+'-configure.log'))
                run(['cmake','--build',str(b),'--parallel','1'],d/(label+'-build.log'))
                run(['ctest','--test-dir',str(b),'--output-on-failure','--no-tests=error'],d/(label+'-tests.log'))
                registered=json.loads(sp.check_output(['ctest','--test-dir',str(b),'--show-only=json-v1'],text=True))['tests']
                expected_count=12 if v=='v0' else 19
                if len(registered)!=expected_count: raise RuntimeError(f'{label}: expected {expected_count} CTest targets, got {len(registered)}')
                meta['test_gates'][label]={'status':'PASS','targets':len(registered)}; save(d/'metadata.json',meta)
        b=builds[v]; configure(sources[v],b,cc,False,False,d/(v+'-configure.log'))
        run(['cmake','--build',str(b),'--target',*(targets+(['bench_std','bench_advanced_agents'] if v!='v0' and not a.skip_new else [])),'--parallel','1'],d/(v+'-build.log'))
        shutil.copy2(b/'compile_commands.json',d/(v+'-compile_commands.json'))
        meta['binary_sha256'][v]={t:agents.digest(b/'benchmarks'/t) for t in targets+(['bench_std','bench_advanced_agents'] if v!='v0' and not a.skip_new else [])}; save(d/'metadata.json',meta)
        for module in ('runtime','cancel'):
            obj=b/f'CMakeFiles/breeze.dir/src/{module}.c.o'
            if obj.is_file() and shutil.which('objdump'):
                run(['objdump','-drwC',str(obj)],d/(v+'-'+module+'-object.txt'))
            if obj.is_file() and shutil.which('nm'):
                run(['nm','-S','--size-sort',str(obj)],d/(v+'-'+module+'-symbols.txt'))
    if a.build_only: return 0
    order=[]
    for r in range(1,a.repeats+1):
        shift=(r-1)%len(cases); ordered=cases[shift:]+cases[:shift]
        if r%2==0: ordered.reverse()
        for c in ordered:
            eligible=[v for v in variants if v!='v0' or c[0] not in ('std','advanced')]
            for v in balanced_order(eligible,r-1+cases.index(c)):
                order.append([r,v,c]); save(d/'order.json',order)
                measure(d,builds[v],r,v,c,a.timeout)
    return compare(d,manifest)

if __name__=='__main__': raise SystemExit(main())
