#!/usr/bin/env python3
"""Clang unoptimized LLVM-IR field-access profiler, not a timing benchmark."""
import argparse,csv,datetime,hashlib,json,os,pathlib,re,subprocess,struct
ROOT=pathlib.Path(__file__).resolve().parents[1]
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def run(args,log=None):
    args=list(map(str,args)); print(' '.join(args),flush=True)
    if log:
        with open(log,'w') as f: subprocess.run(args,stdout=f,stderr=subprocess.STDOUT,check=True)
    else: subprocess.run(args,check=True)

def instrument(source,dest):
    # Fail closed on unexpected load/store types or memory intrinsics.
    widths={'i1':1,'i8':1,'i16':2,'i32':4,'i64':8,'double':8,'float':4,'ptr':8}
    result=[]; cancel=False; hooks=0; counts={'read':0,'write':0,'bulk':0}
    def access(addr,size,write):
        counts['write' if write else 'read']+=1
        result.append(f'  call void @profile_access(ptr {addr}, i64 {size}, i32 {int(write)})')
    for line in source.read_text().splitlines():
        if line.startswith('define '):
            cancel=bool(re.search(r'@abort_range\(',line))
            result.append(line)
            if cancel: result.append('  call void @profile_cancel_enter()'); hooks+=1
            continue
        if cancel and re.match(r'  ret ',line): result.append('  call void @profile_cancel_leave()'); hooks+=1
        if line.startswith('}'): cancel=False
        if re.match(r'  (?:%\S+ = load |store )',line):
            m=re.match(r'  (?:%\S+ = (load)|(?:(store))) (?:volatile )?(\w+)(?: [^,]+)?, ptr ([%@][\w.]+), align \d+',line)
            if not m or m[3] not in widths: raise RuntimeError('unsupported memory operation: '+line)
            access(m[4],widths[m[3]],bool(m[2]))
        elif 'call void @llvm.mem' in line:
            m=re.search(r'@llvm\.(memcpy|memmove)\.p0\.p0\.i64\(ptr align \d+ ([%@][\w.]+), ptr align \d+ ([%@][\w.]+), i64 (\d+|%[\w.]+), i1 false\)',line)
            if m: access(m[3],m[4],False); access(m[2],m[4],True)
            else:
                m=re.search(r'@llvm\.memset\.p0\.i64\(ptr align \d+ ([%@][\w.]+), i8 \d+, i64 (\d+|%[\w.]+), i1 false\)',line)
                if not m: raise RuntimeError('unsupported bulk operation: '+line)
                access(m[1],m[2],True)
            counts['bulk']+=1
        elif re.search(r'\b(atomicrmw|cmpxchg)\b',line): raise RuntimeError('unsupported atomic: '+line)
        result.append(line)
    # declarations are inserted only when absent in original TU
    for name,signature in [('profile_access','ptr, i64, i32'),('profile_cancel_enter',''),('profile_cancel_leave','')]:
        if not any(x.startswith('declare ') and '@'+name+'(' in x for x in result): result.append(f'declare void @{name}({signature})')
    dest.write_text('\n'.join(result)+'\n'); return dict(counts,cancel_hooks=hooks)

def driver(out):
    s=(ROOT/'benchmarks/bench_prefetch_d2.c').read_text()
    s='#include "bt11p3e1_profile.h"\n'+s
    s=s.replace('static size_t count;', 'static size_t count;\nstatic bool collecting;')
    s=s.replace('    update_guard(context); \\\n','    if(collecting) profile_begin((instance),context,0); \\\n    update_guard(context); \\\n    if(collecting) profile_phase(1); \\\n')
    s=s.replace('    sum += status==BREEZE_SUCCESS; \\\n','    sum += status==BREEZE_SUCCESS; \\\n    if(collecting) profile_end(); \\\n')
    s=s.replace('    const uint64_t start=now_ns();','    collecting=true;\n    const uint64_t start=now_ns();')
    s=s.replace('    const uint64_t elapsed=','    collecting=false;\n    const uint64_t elapsed=')
    s=s.replace('        if(bt11p3a_fini(', '        profile_begin(backing+i*stride,&guards[i],3);\n        if(bt11p3a_fini(')
    s=s.replace('        if(guard_at(i)->lifecycle_error) abort();','        profile_end();\n        if(guard_at(i)->lifecycle_error) abort();')
    s=s.replace('    breeze_tree_destroy(tree);','    profile_report();\n    breeze_tree_destroy(tree);')
    # Separate optional phase decorrelation, preserving all operations.
    s=s.replace('g->time=(double)(i%128u)*.25;', 'g->time=(double)(getenv("BREEZE_PROFILE_DECORRELATED") ? (((uint32_t)i*UINT32_C(2654435761)) >> 25) : i%128u)*.25;')
    assert 'profile_begin((instance)' in s and 'if(collecting) profile_end();' in s
    out.write_text(s)

def parse(log,out):
    lines=log.read_text().splitlines(); idx=next(i for i,x in enumerate(lines) if x.startswith('field,region,'))
    group_idx=next(i for i,x in enumerate(lines) if x.startswith('group,bytes,'))
    for rows,path in [(list(csv.DictReader(lines[idx:group_idx])),out),(list(csv.DictReader(lines[group_idx:])),out.with_name(out.stem+'-groups.csv'))]:
        with path.open('w') as f:
            w=csv.DictWriter(f,fieldnames=list(rows[0])+['reads_per_visit','writes_per_visit','touched_percent','classification']);w.writeheader()
            for r in rows:
                n=int(r['visits']); t=int(r['touched_visits']); pct=100*t/n if n else 0
                if t>n: raise RuntimeError('invalid touch count')
                w.writerow(dict(r,reads_per_visit=int(r['reads'])/n if n else 0,writes_per_visit=int(r['writes'])/n if n else 0,touched_percent=pct,classification='hot' if pct>=50 else 'warm' if pct>=10 else 'cold' if pct>0 else 'untouched'))
    return next(x for x in lines if x.startswith('result,')).split(',')

def main():
    p=argparse.ArgumentParser();p.add_argument('--cc',default='clang');p.add_argument('--count',type=int,default=1024);p.add_argument('--sweeps',type=int,default=256);p.add_argument('--out',type=pathlib.Path);p.add_argument('--cpu',type=int);p.add_argument('--layout',choices=['narrow','original'],default='narrow');a=p.parse_args()
    if not 1<=a.count<=1000000 or not 1<=a.sweeps<=65000: p.error('invalid count/sweeps')
    if struct.calcsize('P')!=8: p.error('this profiler requires a 64-bit host ABI')
    out=(a.out or ROOT/'benchmark-results'/('bt11p3e1-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve();out.mkdir(parents=True,exist_ok=False)
    fingerprints={}
    for f in sorted((ROOT/'scripts').glob('bt11p*-fingerprints.json')):
        # historical BT11P.2b is superseded by corrected dependencies; use accepted chain
        if f.stem not in {'bt11p2-fingerprints','bt11p2c-fingerprints','bt11p2d-fingerprints','bt11p3a-fingerprints','bt11p3b-fingerprints','bt11p3c-fingerprints','bt11p3d1-fingerprints','bt11p3d2-fingerprints','bt11p3e1-fingerprints'}: continue
        for name,h in json.loads(f.read_text()).items():
            if sha(ROOT/name)!=h: raise RuntimeError('fingerprint mismatch: '+name)
            fingerprints[name]=h
    b=out/'build'; run(['cmake','-S',ROOT,'-B',b,'-DCMAKE_BUILD_TYPE=Release',f'-DCMAKE_C_COMPILER={a.cc}','-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=OFF','-DBREEZE_ENABLE_TRACE=OFF','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_SANITIZERS=OFF'],out/'configure.log');run(['cmake','--build',b,'--parallel','4'],out/'build.log')
    gen=out/'profile_driver.c';driver(gen)
    flags=[a.cc,'-D_GNU_SOURCE','-std=c17','-Wall','-Wextra','-Wpedantic','-Wconversion','-Wshadow','-Werror','-DBT11P3C_LAYOUT='+('2' if a.layout=='narrow' else '0'),'-include',ROOT/'benchmarks/bt11p3c_model.h','-I',ROOT/'benchmarks','-I',ROOT/'include','-I',ROOT/'src']
    srcs=[gen,ROOT/'benchmarks/bt11p3e1_fields.c',ROOT/'benchmarks/bt11p2c.c',ROOT/'benchmarks/bt11p2_specialized.c']
    objects=[]; audit={}
    for i,src in enumerate(srcs):
        ir=out/f'{i}.ll'; inst=out/f'{i}-profile.ll';obj=out/f'{i}.o'
        run([*flags,'-O0','-S','-emit-llvm',src,'-o',ir]);audit[src.name]=instrument(ir,inst);run([a.cc,'-O0','-c',inst,'-o',obj]);objects.append(obj)
    if not audit['bt11p3e1_fields.c']['cancel_hooks']: raise RuntimeError('cancellation hooks missing')
    runtime=ROOT/'benchmarks/bt11p3e1_profile.c';exe=out/'profile';control=out/'control'
    run([a.cc,'-O2',runtime,*objects,b/'libbreeze.a','-lm','-o',exe]);run([*flags,'-O3',runtime,*srcs,b/'libbreeze.a','-lm','-o',control])
    (out/'metadata.json').write_text(json.dumps(dict(compiler=subprocess.check_output([a.cc,'--version'],text=True),layout=a.layout,count=a.count,sweeps=a.sweeps,fingerprints=fingerprints,audit=audit),indent=2))
    prefix=['taskset','-c',str(a.cpu)] if a.cpu is not None else []
    for workload in ['correlated','decorrelated']:
        env=os.environ.copy();env.pop('BREEZE_PROFILE_DECORRELATED',None)
        if workload=='decorrelated': env['BREEZE_PROFILE_DECORRELATED']='1'
        results=[]
        for traversal in ['sequential','shuffled']:
            for variant,binary in [('profile',exe),('control',control)]:
                log=out/f'{workload}-{traversal}-{variant}.log'
                with log.open('w') as f: subprocess.run([*prefix,str(binary),a.layout+'_index',str(a.count),traversal,str(a.sweeps),'timing'],env=env,stdout=f,stderr=subprocess.STDOUT,check=True)
                row=parse(log,out/f'{workload}-{traversal}-{variant}.csv');results.append((row[8],row[-2],row[-1]))
        if len(set(results))!=1: raise RuntimeError('semantic checksum mismatch '+workload)
        # Counts should be order invariant for independent agents.
        for t in ['sequential','shuffled']:
            rows=list(csv.DictReader((out/f'{workload}-{t}-profile.csv').open()));
            if not any(int(r['reads']) for r in rows): raise RuntimeError('empty access profile')
        indexed={(r['field'],r['phase']):r for r in rows}
        expected=a.count*a.sweeps
        if not all(int(r['visits'])==(a.count if r['phase']=='finalize' else expected) for r in rows): raise RuntimeError('visit count mismatch')
        for field,phase,metric,value in [('context.time','input','writes',expected),('header.busy','tick','reads',expected),('header.busy','tick','writes',2*expected),('header.busy','finalize','writes',2*a.count)]:
            if int(indexed[field,phase][metric])!=value: raise RuntimeError('known-count validation failed: '+field+' '+phase+' '+metric)
        for suffix in ['profile.csv','profile-groups.csv']:
            if (out/f'{workload}-sequential-{suffix}').read_bytes()!=(out/f'{workload}-shuffled-{suffix}').read_bytes(): raise RuntimeError('order-dependent access profile')
    (out/'verification.txt').write_text('PASS: instrumented vs control semantic checksums; sequential vs shuffled field profiles; exact visit counts and known input/header operation counts.\n')
    print('PASS: matched semantic checksums and order-invariant field profiles',flush=True)
if __name__=='__main__': main()
