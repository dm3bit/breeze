#!/usr/bin/env python3
"""BT8.6f final acceptance. Run from BT8.5 with the selected V3 patch applied."""
import argparse
import csv
import json
import math
import os
from pathlib import Path
import shutil
import statistics as st
import subprocess as sp
from datetime import datetime
import run_alloc as alloc
import run_cancel as cancel
import run_agents as agents

ROOT = Path(__file__).resolve().parent.parent
PATCHES = ROOT/'scripts/bt86'
VS = ('v0','v1')
PAIRS = [('v0','v1')]
ORDERS = [('v0','v1'),('v1','v0'),('v1','v0'),('v0','v1')]
FINAL = ROOT/'scripts/bt86f'
PATCH_ORDER = ('../bt86f/v3.patch','5.patch','4.patch','3b.patch','3a.patch','2.patch','01.patch')
SUITES = {'runtime':4,'memory':6,'reactive':7,'parallel':7}
STD_NAMES = {'std.'+n for n in ('wait_until','wait_while','wait_time','random_chance','random_wait_time','timeout_running','timeout_expire','timeout_time_running','timeout_time_expire_cycle','cooldown_blocked','cooldown_time_blocked','repeat_forever','repeat_until_failure','retry_until_success','random_wait_cycle')}

def save(p,x):
    p.write_text(json.dumps(x,indent=2)+'\n')

def run(cmd,log,cwd=None):
    with log.open('w') as f:
        sp.run(cmd,cwd=cwd,stdout=f,stderr=sp.STDOUT,check=True)

def cases_for(a):
    cases=[]
    if 'cancel' in a.groups:
        cases += [['cancel',m,w,n,min(16384,max(256,min(4096,1048576//n))*a.cancel_multiplier)] for m in cancel.MODES for w in cancel.WORKLOADS for n in sorted(set(a.widths))]
    if 'alloc' in a.groups:
        cases += [['alloc',m,w,1000 if m=='tree' else min(a.alloc_count,10000) if w=='payload' else a.alloc_count] for m in alloc.MODES for w in alloc.WORKLOADS if not (m=='destroy_active' and w=='stateless')]
    if 'runtime' in a.groups:
        cases += [['runtime',s] for s in SUITES]
    if 'agents' in a.groups:
        cases += [['agents',w,a.agent_count,o] for w in ('running','memory','reactive','parallel','guard') for o in ('sequential','shuffled') if a.agent_count>1 or o=='sequential']
    return cases

def stem(d,r,v,c):
    return d/('run-'+str(r)+'-'+v+'-'+'-'.join(map(str,c)))

def target(c):
    return 'bench_'+(c[1] if c[0]=='runtime' else c[0])

def measure(d,b,r,v,c,timeout):
    p=stem(d,r,v,c); group,*args=c
    raw=p.with_suffix('.csv')
    cmd=[str(b/'benchmarks'/target(c))]
    if group!='runtime': cmd+=list(map(str,args))
    if group in ('runtime','agents'): cmd+=['--output='+str(raw)]
    with p.with_suffix('.log').open('w') as log:
        try:
            if group in ('runtime','agents'):
                code=sp.run(cmd,stdout=log,stderr=sp.STDOUT,timeout=timeout).returncode
            else:
                with raw.open('w') as f:
                    code=sp.run(cmd,stdout=f,stderr=log,timeout=timeout).returncode
        except sp.TimeoutExpired:
            code=124; log.write('timeout\n')
    p.with_suffix('.exit').write_text(str(code)+'\n')
    print(r,v,*c,'exit=',code,flush=True)

def read(p,c):
    if int(p.with_suffix('.exit').read_text())!=0: raise ValueError('process failed')
    raw=p.with_suffix('.csv'); group,*args=c
    if group=='cancel':
        layout,ns,s=cancel.parse(raw,args)
        return {'value':(layout,{'ns':ns,'spread':s})}
    if group=='alloc':
        layout,x=alloc.parse(raw,*args)
        return {'value':(layout,x if args[0]=='footprint' else {'ns':x['ns_per_operation'],'spread':x['within_spread_pct']})}
    if group=='agents':
        x,error=agents.parse_result(raw,p.with_suffix('.log'),args[1],0)
        if x is None: raise ValueError(error)
        return {'value':({k:x[k] for k in ('sweeps','nodes','state_bytes','context_bytes','harness_bytes')},{'ns':x['ns_per_agent'],'ci':x['confidence_pct']})}
    result={}
    with raw.open(newline='') as f:
        for row in csv.DictReader(f,skipinitialspace=True):
            row={k.strip():v.strip() for k,v in row.items() if k is not None and v is not None}
            name=row['name']; mean=float(row['mean (ns)']); ci=float(row['confidence (%)'])
            if name in result or not name.startswith(args[0]+'.') or not math.isfinite(mean) or mean<=0 or not math.isfinite(ci) or ci<0: raise ValueError('invalid runtime record')
            result[name]=({}, {'ns':mean/4096,'ci':ci})
    if len(result)!=SUITES[args[0]]: raise ValueError('unexpected runtime case count')
    return result

def spread(x): return (max(x)-min(x))/st.median(x)*100

def compare_pair(d,m,vs):
    rows=[]
    for c in m['cases']:
        data={}; errors=[]
        for r in range(1,m['repeats']+1):
            for v in vs:
                try: data[r,v]=read(stem(d,r,v,c),c)
                except (OSError,ValueError,KeyError,TypeError,StopIteration) as e: errors.append(f'{r}/{v}: {e}')
        names=sorted(set().union(*(x.keys() for x in data.values()))) or ['value']
        for name in names:
            pairs=[tuple(data[r,v][name] for v in vs) for r in range(1,m['repeats']+1) if all(name in data.get((r,v),{}) for v in vs)]
            row=dict(baseline=vs[0],candidate=vs[1],case=' '.join(map(str,c)),benchmark=name,pairs=len(pairs),flag='INCOMPLETE',errors='; '.join(errors))
            rows.append(row)
            if not pairs: continue
            layouts=[pairs[0][j][0] for j in range(2)]
            comparable=lambda x:{k:v for k,v in x.items() if k!='tree_requested_bytes'}
            if comparable(layouts[0])!=comparable(layouts[1]) or any(p[j][0]!=layouts[j] for p in pairs for j in range(2)):
                row.update(flag='LAYOUT_MISMATCH',errors='instance or fixture layout changed'); continue
            for j,v in enumerate(vs):
                row.update({v+'_'+k:x for k,x in layouts[j].items()})
            if 'tree_requested_bytes' in layouts[0]: row['shared_delta_bytes']=layouts[1]['tree_requested_bytes']-layouts[0]['tree_requested_bytes']
            complete=len(pairs)==m['repeats'] and not errors
            if c[:2]==['alloc','footprint']:
                for j,v in enumerate(vs):
                    for k in pairs[0][j][1]:
                        values=[p[j][1][k] for p in pairs]; row[v+'_'+k]=st.median(values)
                        if k.startswith('rss_') and k.endswith('_delta_bytes'): row[v+'_'+k+'_range']=max(values)-min(values)
                if complete: row['flag']='OK' if m['repeats']>=3 and not m['skip_tests'] else 'SMOKE'
                continue
            times=[[p[j][1]['ns'] for p in pairs] for j in range(2)]
            ratios=[b/a for a,b in zip(*times)]
            for j,v in enumerate(vs):
                row[v+'_ns']=st.median(times[j]); row[v+'_between_pct']=spread(times[j])
                row[v+'_max_within_pct']=max(p[j][1].get('spread',0) for p in pairs)
                row[v+'_max_ci_pct']=max(p[j][1].get('ci',0) for p in pairs)
            delta=(st.median(ratios)-1)*100
            row.update(paired_delta_pct=delta,speedup=1/st.median(ratios),paired_spread_pct=spread(ratios))
            if complete:
                noisy=row['paired_spread_pct']>5 or any(row[v+'_between_pct']>5 or row[v+'_max_within_pct']>10 or row[v+'_max_ci_pct']>2.5 for v in vs)
                row['flag']='SMOKE' if m['repeats']<3 or m['skip_tests'] else 'NOISY' if noisy else 'REGRESSION' if delta>10 else 'IMPROVEMENT' if delta< -10 else 'OK'
    with (d/('summary-'+vs[0]+'-'+vs[1]+'.csv')).open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=list(dict.fromkeys(k for r in rows for k in r))); writer.writeheader(); writer.writerows(rows)
    report='\n'.join(f"{r['case']:48} {r['benchmark']:32} {r['flag']:16} "+(f"{r[vs[0]+'_ns']:.2f} -> {r[vs[1]+'_ns']:.2f} ns ({r['paired_delta_pct']:+.2f}%)" if 'paired_delta_pct' in r else f"shared delta {r.get('shared_delta_bytes','?')} bytes") for r in rows)+'\n'
    (d/('summary-'+vs[0]+'-'+vs[1]+'.txt')).write_text(report); print(report,end='')
    return int(any(r['flag'] in ('INCOMPLETE','LAYOUT_MISMATCH') for r in rows))

def compare(d,m):
    rows=[]; failed=False
    for pair in PAIRS:
        if not all(v in m['variants'] for v in pair): continue
        failed=bool(compare_pair(d,m,pair)) or failed
        with (d/('summary-'+pair[0]+'-'+pair[1]+'.csv')).open(newline='') as f:
            rows.extend(csv.DictReader(f))
    with (d/'summary.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=list(dict.fromkeys(k for r in rows for k in r))); writer.writeheader(); writer.writerows(rows)
    (d/'summary.txt').write_text(''.join(f'{a}->{b}\n'+(d/('summary-'+a+'-'+b+'.txt')).read_text() for a,b in PAIRS if a in m['variants'] and b in m['variants']))
    return int(failed)

def configure(s,b,cc,tests,san,log):
    run(['cmake','-S',str(s),'-B',str(b),f'-DCMAKE_C_COMPILER={cc}','-DCMAKE_BUILD_TYPE='+('Debug' if san else 'Release'),'-DCMAKE_C_FLAGS=','-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG','-DBREEZE_BUILD_TESTS='+('ON' if tests else 'OFF'),'-DBREEZE_BUILD_EXAMPLES='+('ON' if tests else 'OFF'),'-DBREEZE_BUILD_BENCHMARKS='+('OFF' if tests else 'ON'),'-DBREEZE_ENABLE_SANITIZERS='+('ON' if san else 'OFF'),'-DBREEZE_ENABLE_LTO=OFF','-DCMAKE_EXPORT_COMPILE_COMMANDS=ON'],log)

def analyze_new(d):
    m=json.loads((d/'new-manifest.json').read_text()); rows=[]
    for c in m['cases']:
        values={}; errors=[]; layouts=[]
        for r in range(1,m['repeats']+1):
            p=stem(d,r,'v1',c)
            try:
                if int(p.with_suffix('.exit').read_text())!=0: raise ValueError('process failed')
                if c[0]=='advanced':
                    x,e=agents.parse_result(p.with_suffix('.csv'),p.with_suffix('.log'),c[1],0)
                    if x is None: raise ValueError(e)
                    records={'agents.sweep':(x['ns_per_agent'],x['confidence_pct'])}
                    layouts.append({k:x[k] for k in ('sweeps','nodes','state_bytes','context_bytes','harness_bytes')})
                else:
                    records={}
                    with p.with_suffix('.csv').open() as f:
                        for row in csv.DictReader(f,skipinitialspace=True):
                            row={k.strip():v.strip() for k,v in row.items() if k is not None and v is not None}
                            name=row['name']; ns=float(row['mean (ns)'])/4096; ci=float(row['confidence (%)'])
                            if name in records or not name.startswith('std.') or not math.isfinite(ns) or ns<=0 or not math.isfinite(ci) or ci<0: raise ValueError('bad record')
                            records[name]=(ns,ci)
                    if set(records)!=STD_NAMES: raise ValueError('unexpected standard benchmark names')
                for name,x in records.items(): values.setdefault(name,[]).append(x)
            except (OSError,ValueError,KeyError,TypeError) as e: errors.append(f'{r}: {e}')
        for name,x in list(values.items()) or [('missing',[])]:
            ns=[v[0] for v in x]; ci=[v[1] for v in x]
            flag='LAYOUT_MISMATCH' if layouts and any(y!=layouts[0] for y in layouts) else 'INCOMPLETE' if errors or len(ns)!=m['repeats'] else 'SMOKE' if m['repeats']<3 or m['skip_tests'] else 'NOISY' if spread(ns)>5 or max(ci)>2.5 else 'OK'
            rows.append(dict(case=' '.join(map(str,c)),benchmark=name,ns_per_tick=st.median(ns) if ns else '',spread_pct=spread(ns) if ns else '',max_ci_pct=max(ci) if ci else '',flag=flag,errors='; '.join(errors),**{k:layouts[0].get(k,'') if layouts else '' for k in ('sweeps','nodes','state_bytes','context_bytes','harness_bytes')}))
    with (d/'summary-new.csv').open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0])); w.writeheader(); w.writerows(rows)
    return int(any(x['flag'] in ('INCOMPLETE','LAYOUT_MISMATCH') for x in rows))

def new_benchmarks(d,b,a):
    cases=[['std']]+[['advanced',n,o] for n in sorted(set(a.advanced_counts)) for o in ('sequential','shuffled') if n>1 or o=='sequential']
    save(d/'new-manifest.json',dict(cases=cases,repeats=a.repeats,skip_tests=a.skip_tests))
    for r in range(1,a.repeats+1):
        for c in (cases if r%2 else list(reversed(cases))):
            p=stem(d,r,'v1',c)
            cmd=[str(b/'benchmarks'/('bench_std' if c[0]=='std' else 'bench_advanced_agents'))]
            if c[0]=='advanced': cmd+=['advanced',*map(str,c[1:])]
            cmd+=['--output='+str(p.with_suffix('.csv'))]
            with p.with_suffix('.log').open('w') as f:
                try: code=sp.run(cmd,stdout=f,stderr=sp.STDOUT,timeout=a.timeout).returncode
                except sp.TimeoutExpired: code=124
            p.with_suffix('.exit').write_text(str(code)+'\n'); print(r,*c,'exit=',code,flush=True)
    return analyze_new(d)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cpu',type=int,default=0); p.add_argument('--cc',default='gcc')
    p.add_argument('--groups',nargs='+',choices=('alloc','cancel','runtime','agents'),default=['alloc','cancel','runtime','agents'])
    p.add_argument('--widths',nargs='+',type=int,choices=cancel.WIDTHS,default=[16,4096])
    p.add_argument('--cancel-multiplier',type=int,default=4)
    p.add_argument('--alloc-count',type=int,choices=alloc.COUNTS,default=10000)
    p.add_argument('--agent-count',type=int,choices=agents.COUNTS,default=10000)
    p.add_argument('--repeats',type=int,default=4); p.add_argument('--timeout',type=int,default=120)
    p.add_argument('--variants',nargs='+',choices=VS,default=list(VS)); p.add_argument('--output',type=Path); p.add_argument('--analyze',type=Path)
    p.add_argument('--build-only',action='store_true'); p.add_argument('--skip-tests',action='store_true',help='diagnostic only')
    p.add_argument('--advanced-counts',nargs='+',type=int,choices=agents.COUNTS,default=[1000,10000,100000])
    p.add_argument('--skip-new',action='store_true')
    a=p.parse_args()
    if a.analyze:
        result=compare(a.analyze,json.loads((a.analyze/'manifest.json').read_text()))
        if (a.analyze/'new-manifest.json').exists(): result=max(result, analyze_new(a.analyze))
        return result
    cc=shutil.which(a.cc)
    if not cc or a.cpu not in os.sched_getaffinity(0) or min(a.repeats,a.timeout,a.cancel_multiplier)<1: p.error('invalid compiler, CPU or numeric option')
    os.sched_setaffinity(0,{a.cpu})
    d=(a.output or ROOT/'benchmark-results'/('bt86f-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve(); d.mkdir(parents=True,exist_ok=False)
    print('Results:',d,flush=True)
    cases=cases_for(a); variants=tuple(v for v in VS if v in a.variants)
    if not any(x in variants and y in variants for x,y in PAIRS): p.error('choose at least one supported comparison pair')
    manifest=dict(variants=variants,cases=cases,repeats=a.repeats,cpu=a.cpu,compiler=cc,skip_tests=a.skip_tests,cancel_multiplier=a.cancel_multiplier)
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
    expected_hashes=json.loads((FINAL/'production-fingerprints.json').read_text())
    def verify_production(v, expected):
        actual={k:x for k,x in h[v].items() if k.startswith(('src/','include/')) or k=='CMakeLists.txt'}
        if actual != expected:
            differences=sorted(k for k in actual.keys()|expected.keys() if actual.get(k)!=expected.get(k))
            raise RuntimeError(f'{v}: production fingerprint mismatch: {differences}. Apply the selected V3 patch to BT8.5 first.')
    verify_production('v1',expected_hashes['v3'])
    shutil.copytree(sources['v1'],sources['v0'])
    run(['git','init','--quiet',str(sources['v0'])],d/'snapshot-git-init.log')
    for patch in PATCH_ORDER:
        before=fingerprint(sources['v0'])
        run(['git','apply','-R','--check','--verbose','--exclude=docs/*',str(PATCHES/patch)],d/(Path(patch).name+'-check.log'),sources['v0'])
        run(['git','apply','-R','--verbose','--exclude=docs/*',str(PATCHES/patch)],d/(Path(patch).name+'-reverse.log'),sources['v0'])
        after=fingerprint(sources['v0'])
        actual={k for k in before.keys()|after.keys() if before.get(k)!=after.get(k) and not k.startswith('.git/')}
        expected={line.split(' b/',1)[1] for line in (PATCHES/patch).read_text().splitlines() if line.startswith('diff --git a/') and not line.startswith('diff --git a/docs/')}
        if actual!=expected: raise RuntimeError(f'{patch}: unexpected differences: {actual ^ expected}')
        changed[patch]=sorted(actual)
    shutil.rmtree(sources['v0']/'.git')
    h['v0']=fingerprint(sources['v0'])
    verify_production('v0',expected_hashes['v0'])
    for name in ('bench_runtime.c','bench_memory.c','bench_reactive.c','bench_parallel.c','bench_agents.c','bench_cancel.c'):
        key='benchmarks/'+name
        if h['v0'][key]!=h['v1'][key]: raise RuntimeError('benchmark mismatch: '+key)
    # New benchmarks are already copied into both snapshots, but only registered in BT8.
    cmake=sources['v1']/'benchmarks/CMakeLists.txt'
    if 'include(bt86.cmake)' not in cmake.read_text():
        with cmake.open('a') as f: f.write('\ninclude(bt86.cmake)\n')
    h['v1']=fingerprint(sources['v1'])
    cpu=f'/sys/devices/system/cpu/cpu{a.cpu}/cpufreq'
    meta=dict(runner_sha256={f.name:agents.digest(f) for f in [Path(__file__),Path(cancel.__file__),Path(agents.__file__),Path(alloc.__file__)]}, uname=agents.capture(['uname','-a']),libc=agents.capture(['ldd','--version']),source_sha256=h,changed_files=changed,patch_sha256={p:agents.digest(PATCHES/p) for p in PATCH_ORDER},compiler=agents.capture([cc,'--version']),cpu_info=agents.capture(['lscpu']),power_profile=agents.capture(['powerprofilesctl','get']),governor=agents.read_optional(cpu+'/scaling_governor'),epp=agents.read_optional(cpu+'/energy_performance_preference'),no_turbo=agents.read_optional('/sys/devices/system/cpu/intel_pstate/no_turbo'),affinity=sorted(os.sched_getaffinity(0)),git_revision=agents.capture(['git','rev-parse','HEAD']),git_status=agents.capture(['git','status','--short']),test_gates={},binary_sha256={})
    save(d/'metadata.json',meta)
    targets=sorted(set(map(target,cases)))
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
        run(['cmake','--build',str(b),'--target',*(targets+(['bench_std','bench_advanced_agents'] if v=='v1' else [])),'--parallel','1'],d/(v+'-build.log'))
        shutil.copy2(b/'compile_commands.json',d/(v+'-compile_commands.json'))
        meta['binary_sha256'][v]={t:agents.digest(b/'benchmarks'/t) for t in targets+(['bench_std','bench_advanced_agents'] if v=='v1' else [])}; save(d/'metadata.json',meta)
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
        for i,c in enumerate(ordered):
            for v in (v for v in ORDERS[(cases.index(c)+r-1)%4] if v in variants):
                order.append([r,v,c]); save(d/'order.json',order)
                measure(d,builds[v],r,v,c,a.timeout)
    result=compare(d,manifest)
    if 'v1' in variants and not a.skip_new:
        result=max(result, new_benchmarks(d,builds['v1'],a))
    return result

if __name__=='__main__': raise SystemExit(main())
