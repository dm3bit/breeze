#!/usr/bin/env python3
"""BT7.3 phased allocation timing and Linux RSS measurement."""
import argparse
import csv
import io
import json
import math
import os
from pathlib import Path
import shutil
import statistics
import subprocess
from datetime import datetime
from run_agents import ROOT, capture, digest, read_optional

WORKLOADS = ("stateless", "action", "wide", "parallel", "payload")
MODES = ("tree", "create", "destroy_inactive", "destroy_active", "churn", "footprint")
COUNTS = (1000, 10000, 100000)


def parse(path, mode, workload, count):
    lines = path.read_text().splitlines()
    if len(lines) < 4:
        raise ValueError("missing measurement")
    meta = next(csv.DictReader(io.StringIO("\n".join(lines[:2]))))
    if (meta['mode'], meta['workload'], int(meta['count'])) != (mode, workload, count):
        raise ValueError("fixture mismatch")
    layout = {k: int(v) for k, v in meta.items() if k not in ('mode', 'workload', 'count')}
    if layout['requested_bytes'] != sum(layout[k] for k in ('header_bytes', 'padding_bytes', 'state_bytes')):
        raise ValueError("allocation size mismatch")
    rows = list(csv.DictReader(io.StringIO("\n".join(lines[2:]))))
    if mode == 'footprint':
        if len(rows) != 1:
            raise ValueError("expected one memory record")
        values = {k: int(v) for k, v in rows[0].items()}
        if any(values[k] < 0 for k in ('rss_before_kib', 'rss_created_kib', 'rss_active_kib', 'rss_freed_kib')):
            raise ValueError("RSS unavailable")
        if values['usable_total_bytes'] < count * layout['requested_bytes']:
            raise ValueError("invalid usable size")
        for phase in ('created', 'active', 'freed'):
            values[f'rss_{phase}_delta_bytes'] = (values[f'rss_{phase}_kib'] - values['rss_before_kib']) * 1024
        return layout, values
    if len(rows) != 7:
        raise ValueError("expected seven timed samples")
    times = []
    for index, row in enumerate(rows, 1):
        elapsed = float(row['elapsed_ns'])
        if int(row['sample']) != index or int(row['operations']) != count or not math.isfinite(elapsed) or elapsed <= 0:
            raise ValueError("invalid timing record")
        times.append(elapsed / count)
    median = statistics.median(times)
    return layout, {'ns_per_operation': median, 'within_spread_pct': (max(times)-min(times))/median*100}


def summarize(directory, manifest):
    rows = []
    for mode, workload, count in manifest['cases']:
        values, errors = [], []
        layout = None
        for i in range(1, manifest['repeats']+1):
            stem = directory / f'run-{i}-{mode}-{workload}-{count}'
            try:
                if int(stem.with_suffix('.exit').read_text()) != 0:
                    raise ValueError('process failed')
                current, sample = parse(stem.with_suffix('.csv'), mode, workload, count)
                if layout is not None and current != layout:
                    raise ValueError('layout changed between repetitions')
                layout = current
                values.append(sample)
            except (OSError, ValueError, KeyError, TypeError, StopIteration) as exc:
                errors.append(f'run {i}: {exc}')
        row = dict(mode=mode, workload=workload, count=count, valid=len(values), expected=manifest['repeats'], errors='; '.join(errors), flag='INCOMPLETE')
        if values:
            row.update(layout)
            row.update({k: statistics.median(v[k] for v in values) for k in values[0]})
            if mode == 'footprint':
                row['population_requested_bytes'] = count * layout['requested_bytes']
                row['pointer_array_bytes'] = count * manifest['pointer_bytes']
                row['usable_slack_bytes'] = row['usable_total_bytes'] - row['population_requested_bytes']
                row['rss_created_range_bytes'] = max(v['rss_created_delta_bytes'] for v in values) - min(v['rss_created_delta_bytes'] for v in values)
                row['rss_active_range_bytes'] = max(v['rss_active_delta_bytes'] for v in values) - min(v['rss_active_delta_bytes'] for v in values)
            else:
                times = [v['ns_per_operation'] for v in values]
                row['between_spread_pct'] = (max(times)-min(times))/row['ns_per_operation']*100
                row['batch_ms'] = row['ns_per_operation']*count/1e6
            if not errors:
                row['flag'] = 'SMOKE' if manifest['repeats'] < 3 else 'OK'
                if mode != 'footprint' and row['flag'] == 'OK' and (row['between_spread_pct'] > 5 or max(v['within_spread_pct'] for v in values) > 10):
                    row['flag'] = 'NOISY'
        rows.append(row)
    fields = list(dict.fromkeys(k for row in rows for k in row))
    with (directory/'summary.csv').open('w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)
    text = '\n'.join(f"{r['mode']:18} {r['workload']:10} {r['count']:6} {r['flag']:10} " + (f"{r['ns_per_operation']:.2f} ns/op" if 'ns_per_operation' in r else f"RSS active delta {r['rss_active_delta_bytes']/1024:.0f} KiB" if 'rss_active_delta_bytes' in r else r['errors']) for r in rows)+'\n'
    (directory/'summary.txt').write_text(text)
    print(text, end='')
    return int(any(r['flag']=='INCOMPLETE' for r in rows))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cpu', type=int, default=0)
    parser.add_argument('--cc', default='gcc')
    parser.add_argument('--counts', nargs='+', type=int, choices=COUNTS, default=list(COUNTS))
    parser.add_argument('--workloads', nargs='+', choices=WORKLOADS, default=list(WORKLOADS))
    parser.add_argument('--modes', nargs='+', choices=MODES, default=list(MODES))
    parser.add_argument('--repeats', type=int, default=3)
    parser.add_argument('--timeout', type=int, default=60)
    parser.add_argument('--analyze', type=Path)
    args = parser.parse_args()
    if args.analyze:
        return summarize(args.analyze, json.loads((args.analyze/'manifest.json').read_text()))
    if args.cpu not in os.sched_getaffinity(0) or args.repeats < 1 or args.timeout < 1:
        parser.error('invalid CPU, repeats or timeout')
    compiler = shutil.which(args.cc)
    if not compiler:
        parser.error('compiler unavailable')
    os.sched_setaffinity(0, {args.cpu})
    directory = ROOT/'benchmark-results'/('bt73-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
    directory.mkdir(parents=True)
    build = directory/'build'
    # Tree construction uses a fixed 1000 operations; avoid >400 MB payload populations by default.
    cases = [(m,w,n) for m in dict.fromkeys(args.modes) for w in dict.fromkeys(args.workloads)
             for n in ([1000] if m=='tree' else sorted(set(args.counts)))
             if not (w=='stateless' and m=='destroy_active') and not (w=='payload' and n>10000)]
    if not cases:
        parser.error('no eligible cases')
    import struct
    manifest = dict(cases=cases, repeats=args.repeats, cpu=args.cpu, compiler=compiler, pointer_bytes=struct.calcsize('P'))
    (directory/'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n')
    cpu = f'/sys/devices/system/cpu/cpu{args.cpu}/cpufreq'
    metadata = dict(compiler=capture([compiler,'--version']), cpu_info=capture(['lscpu']),
                    power_profile=capture(['powerprofilesctl','get']), governor=read_optional(cpu+'/scaling_governor'),
                    epp=read_optional(cpu+'/energy_performance_preference'), no_turbo=read_optional('/sys/devices/system/cpu/intel_pstate/no_turbo'),
                    affinity=sorted(os.sched_getaffinity(0)), git_revision=capture(['git','rev-parse','HEAD']),
                    git_status=capture(['git','status','--short']), libc=capture(['ldd','--version']))
    sources = sorted((ROOT/'src').glob('*.[ch]')) + sorted((ROOT/'include').glob('*.h')) + [ROOT/'benchmarks/bench_alloc.c', ROOT/'benchmarks/CMakeLists.txt', ROOT/'CMakeLists.txt', ROOT/'scripts/run_agents.py', Path(__file__)]
    metadata['source_sha256'] = {str(p.relative_to(ROOT)):digest(p) for p in sources}
    print(f'Results: {directory}', flush=True)
    with (directory/'build.log').open('w') as log:
        subprocess.run(['cmake','-S',str(ROOT),'-B',str(build),f'-DCMAKE_C_COMPILER={compiler}', '-DCMAKE_BUILD_TYPE=Release','-DCMAKE_C_FLAGS=','-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG','-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=ON','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_SANITIZERS=OFF','-DCMAKE_EXPORT_COMPILE_COMMANDS=ON'], stdout=log,stderr=subprocess.STDOUT,check=True)
        subprocess.run(['cmake','--build',str(build),'--target','bench_alloc','--parallel','1'],stdout=log,stderr=subprocess.STDOUT,check=True)
    executable = build/'benchmarks/bench_alloc'
    metadata['binary_sha256'] = digest(executable)
    (directory/'metadata.json').write_text(json.dumps(metadata,indent=2)+'\n')
    shutil.copyfile(build/'compile_commands.json', directory/'compile_commands.json')
    orders = []
    for i in range(1,args.repeats+1):
        shift = (i-1)%len(cases)
        ordered = cases[shift:]+cases[:shift]
        if i%2==0:
            ordered.reverse()
        orders.append(ordered)
        for mode,workload,count in ordered:
            stem=directory/f'run-{i}-{mode}-{workload}-{count}'
            with stem.with_suffix('.csv').open('w') as output, stem.with_suffix('.log').open('w') as log:
                try:
                    code=subprocess.run([str(executable),mode,workload,str(count)],stdout=output,stderr=log,timeout=args.timeout).returncode
                except subprocess.TimeoutExpired:
                    code=124
                    log.write('timeout\n')
            stem.with_suffix('.exit').write_text(f'{code}\n')
            print(f'[{i}/{args.repeats}] {mode} {workload} {count}: exit={code}',flush=True)
    (directory/'order.json').write_text(json.dumps(orders,indent=2)+'\n')
    return summarize(directory,manifest)


if __name__=='__main__':
    raise SystemExit(main())
