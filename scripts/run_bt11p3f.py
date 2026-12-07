#!/usr/bin/env python3
"""Final population-layout comparison. Linux GCC, no LTO."""
import argparse,csv,datetime,hashlib,json,os,random,statistics,subprocess
from pathlib import Path
from run_bt11p3d2 import read_result, write_csv


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cc',default='gcc'); p.add_argument('--cpu',type=int,default=0)
    p.add_argument('--counts',nargs='+',type=int,default=[100000]); p.add_argument('--repeats',type=int,default=3)
    p.add_argument('--counter-repeats',type=int,default=3); p.add_argument('--quick',action='store_true'); p.add_argument('--no-counters',action='store_true')
    p.add_argument('--sanitizers',action='store_true'); p.add_argument('--verify-only',action='store_true'); p.add_argument('--out',type=Path)
    a=p.parse_args()
    if a.cpu not in os.sched_getaffinity(0): p.error('CPU not allowed')
    if min(a.repeats,a.counter_repeats,*a.counts)<1 or max(a.counts)>1000000: p.error('invalid counts/repetitions')
    os.sched_setaffinity(0,{a.cpu})
    root=Path(__file__).resolve().parents[1]; src=root/'benchmarks'
    fingerprints=json.loads((root/'scripts/bt11p3f-fingerprints.json').read_text())
    for name,digest in fingerprints.items():
        if hashlib.sha256((root/name).read_bytes()).hexdigest()!=digest: raise RuntimeError(f'fingerprint mismatch: {name}')
    out=(a.out or root/'benchmark-results'/('bt11p3f-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve(); out.mkdir(parents=True)
    env=dict(os.environ,ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',UBSAN_OPTIONS='halt_on_error=1')
    def run(cmd,name,extra=None):
        with (out/(name+'.log')).open('w') as f:
            subprocess.run(list(map(str,cmd)),stdout=f,stderr=subprocess.STDOUT,check=True,env=dict(env,**(extra or {})))
    (out/'metadata.json').write_text(json.dumps(dict(compiler=subprocess.check_output([a.cc,'--version'],text=True),options=vars(a),fingerprints=fingerprints),default=str,indent=2))
    flags=[a.cc,'-D_GNU_SOURCE','-std=c17','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror','-I',root/'include','-I',root/'src','-DBT11P3C_LAYOUT=2','-include',src/'bt11p3c_model.h']
    variants={'v6b':'','v9a':'bt11p3e2b_'}; exes={}
    for san in ([False,True] if a.sanitizers else [False]):
        for trace in (False,True):
            label=('san-' if san else '')+('trace-' if trace else '')
            build=out/(label+'build')
            opts=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'] if san else ['-O3','-DNDEBUG']
            run(['cmake','-S',root,'-B',build,f'-DCMAKE_C_COMPILER={a.cc}',f'-DCMAKE_BUILD_TYPE={"Debug" if san else "Release"}','-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_ENABLE_LTO=OFF',f'-DBREEZE_ENABLE_TRACE={"ON" if trace else "OFF"}',f'-DBREEZE_ENABLE_SANITIZERS={"ON" if san else "OFF"}'],label+'configure')
            run(['cmake','--build',build,'--parallel','4'],label+'build')
            digests=set(); san_digests={}
            for variant,prefix in variants.items():
                common=[*flags,*opts,*(['-DBREEZE_ENABLE_TRACE=1'] if trace else [])]
                storage='bt11p3a_storage.c' if not prefix else prefix+'storage.c'
                core=[src/'bt11p2_specialized.c',src/'bt11p2c.c',src/storage,build/'libbreeze.a','-lm']
                for check in ('bt11p3c_check','bt11p3a_check'):
                    name=label+variant+'-'+check
                    run([*common,src/(prefix+check+'.c'),*core,'-o',out/name],name+'-compile'); run([out/name],name)
                    if check=='bt11p3c_check':
                        d=[x for x in (out/(name+'.log')).read_text().splitlines() if x.startswith('transcript,')]
                        if len(d)!=1: raise RuntimeError('missing transcript')
                        digests.add(d[0])
                if not trace:
                    name=label+variant+'-bench'; exe=out/name
                    run([*common,*(['-DBT11P3E2B_SPLIT=1'] if variant=='v9a' else []),src/'bench_population_f.c',*core,'-o',exe],name+'-compile')
                    if not san: exes[variant]=exe
                    else:
                        for phase in ('correlated','decorrelated'):
                            for mode,order in [('narrow_linear','sequential'),('narrow_index','shuffled'),('narrow_index','blocks-256'),('narrow_index','shuffled@lines-32')]:
                                for n in (1,32,33,257):
                                    test=name+f'-{n}-'+phase+'-'+order
                                    run([exe,mode,n,order,32,'timing'],test,{'BREEZE_PHASE':phase})
                                    row,_=read_result(out/(test+'.log'))
                                    d=tuple(row[k] for k in ('checksum','application_checksum','destruction_checksum'))
                                    if san_digests.setdefault((n,phase),d)!=d: raise RuntimeError('sanitizer workload checksum mismatch')
            if digests!={'transcript,eda41eb3c1c2b1db'}: raise RuntimeError('transcript mismatch')
            print(f'{label or "release-"} differential and reuse checks passed',flush=True)
    if a.verify_only: return
    rows=[]; counters=[]; digests={}; rng=random.Random(0x9e3779b9)
    for kind,reps in [('timing',a.repeats),('counters',0 if a.no_counters else (1 if a.quick else a.counter_repeats))]:
        for count in ([1000] if a.quick else a.counts):
            sweeps=32 if a.quick else min(65000,max(20,2000000//count))
            for rep in range(reps):
                pairs=[(phase,mode,order) for phase in ('correlated','decorrelated') for mode,order in [('narrow_linear','sequential'),('narrow_index','shuffled'),('narrow_index','blocks-256'),('narrow_index','shuffled@lines-32')]]; rng.shuffle(pairs)
                for phase,mode,order in pairs:
                    for variant in (list(variants)[rep%2:]+list(variants)[:rep%2]):
                        name=f'{kind}-{count}-{rep}-{variant}-{phase}-{order}'
                        run([exes[variant],mode,count,order,sweeps,kind],name,{'BREEZE_PHASE':phase})
                        row,events=read_result(out/(name+'.log'))
                        if row['instance_bytes']!={'v6b':'192','v9a':'152'}[variant] or row['state_bytes']!='160' or row['context_bytes']!='120': raise RuntimeError('unexpected layout')
                        cold_lines=[x.split(',')[1:] for x in (out/(name+'.log')).read_text().splitlines() if x.startswith('split,')]
                        cs=48 if variant=='v9a' else 0
                        if cold_lines!=[[str(cs),str(cs*count)]]: raise RuntimeError('unexpected cold storage')
                        row.update(cold_stride=cs,cold_bytes=cs*count,primary_bytes=count*(int(row['instance_bytes'])+120),total_bytes=count*(int(row['instance_bytes'])+120+cs+(8 if mode=='narrow_index' else 0)))
                        d=tuple(row[k] for k in ('checksum','application_checksum','destruction_checksum'))
                        if digests.setdefault((count,sweeps,phase),d)!=d: raise RuntimeError('checksum mismatch: '+name)
                        if kind=='timing': rows.append(dict(variant=variant,phase=phase,repeat=rep,**row))
                        else:
                            for event,value,enabled,running,per_agent in events:
                                counters.append(dict(variant=variant,phase=phase,count=count,workload=mode,order=order,repeat=rep,event=event,raw=value,time_enabled=enabled,time_running=running,running_fraction=int(running)/int(enabled),scaled_per_agent=per_agent))
    write_csv(out/'raw.csv',list(rows[0]),rows)
    write_csv(out/'counters.csv',['variant','phase','count','workload','order','repeat','event','raw','time_enabled','time_running','running_fraction','scaled_per_agent'],counters)
    groups={}
    for r in rows:
        key=tuple(r[k] for k in ('count','phase','workload','order')); groups.setdefault(key,{}).setdefault(r['variant'],{})[r['repeat']]=float(r['ns_per_agent'])
    summary=[]
    for key,v in groups.items():
        for baseline,candidate in [('v6b','v9a')]:
            base=v[baseline]; comparison=v[candidate]; ratios=[comparison[k]/base[k] for k in base]; med=statistics.median(ratios); spread=100*(max(ratios)-min(ratios))/med
            summary.append(dict(zip(('count','phase','workload','order'),key),baseline=baseline,candidate=candidate,repetitions=len(ratios),baseline_ns=statistics.median(base.values()),candidate_ns=statistics.median(comparison.values()),median_paired_ratio=med,spread_pct=spread,classification='SMOKE' if len(ratios)<3 else 'NOISY' if spread>5 else 'STABLE'))
    for key, v in groups.items():
        if key[-1] != 'shuffled': continue
        prefetched = groups[(*key[:-1], 'shuffled@lines-32')]
        for variant in variants:
            base = v[variant]; comparison = prefetched[variant]
            ratios = [comparison[k]/base[k] for k in base]
            med = statistics.median(ratios); spread = 100*(max(ratios)-min(ratios))/med
            summary.append(dict(zip(('count','phase','workload','order'),key),baseline=variant,candidate=variant+'@lines-32',repetitions=len(ratios),baseline_ns=statistics.median(base.values()),candidate_ns=statistics.median(comparison.values()),median_paired_ratio=med,spread_pct=spread,classification='SMOKE' if len(ratios)<3 else 'NOISY' if spread>5 else 'STABLE'))
    write_csv(out/'summary.csv',list(summary[0]),summary)
    cg={}
    for r in counters:
        key=tuple(r[k] for k in ('variant','phase','count','workload','order','event')); cg.setdefault(key,[]).append(float(r['scaled_per_agent']))
    csrows=[dict(zip(('variant','phase','count','workload','order','event'),k),repetitions=len(v),median_per_agent=statistics.median(v),min_per_agent=min(v),max_per_agent=max(v)) for k,v in cg.items()]
    write_csv(out/'counter_summary.csv',['variant','phase','count','workload','order','event','repetitions','median_per_agent','min_per_agent','max_per_agent'],csrows)
    print(f'{len(rows)} timings, {len(counters)} counter records; checksums matched: {out}',flush=True)

if __name__=='__main__': main()
