#!/usr/bin/env python3
"""BT7.4a phased cancellation benchmark (Linux)."""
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

WORKLOADS = ('conditions', 'actions', 'parallel_sparse', 'parallel_dense', 'nested')
MODES = ('abort_idle', 'abort_running', 'preempt')
WIDTHS = (16, 128, 1024, 4096)


def parse(path, case):
    mode, workload, width, count = case
    lines = path.read_text().splitlines()
    if len(lines) != 10:
        raise ValueError('expected metadata and seven samples')
    meta = next(csv.DictReader(io.StringIO('\n'.join(lines[:2]))))
    if (meta['mode'], meta['workload'], int(meta['width']), int(meta['count'])) != tuple(case):
        raise ValueError('fixture mismatch')
    layout = {k: int(meta[k]) for k in ('nodes', 'stateful_nodes', 'active_actions', 'state_bytes')}
    expected_nodes = width + (8 if workload == 'nested' else 1)
    expected_stateful = 2 if workload == 'conditions' else expected_nodes
    expected_active = 0 if mode == 'abort_idle' else width if workload == 'parallel_dense' else 1
    if (layout['nodes'], layout['stateful_nodes'], layout['active_actions']) != (expected_nodes, expected_stateful, expected_active) or layout['state_bytes'] < 1:
        raise ValueError('unexpected topology or activation')
    times = []
    for index, row in enumerate(csv.DictReader(io.StringIO('\n'.join(lines[2:]))), 1):
        elapsed = float(row['elapsed_ns'])
        if int(row['sample']) != index or int(row['operations']) != count or not math.isfinite(elapsed) or elapsed <= 0:
            raise ValueError('invalid timing record')
        times.append(elapsed / count)
    if len(times) != 7:
        raise ValueError('expected seven samples')
    median = statistics.median(times)
    return layout, median, (max(times) - min(times)) / median * 100


def summarize(directory, manifest):
    rows = []
    for case in manifest['cases']:
        mode, workload, width, count = case
        values, spreads, errors = [], [], []
        layout = None
        for i in range(1, manifest['repeats'] + 1):
            stem = directory / f'run-{i}-{mode}-{workload}-{width}'
            try:
                if int(stem.with_suffix('.exit').read_text()) != 0:
                    raise ValueError('process failed')
                current, median, spread = parse(stem.with_suffix('.csv'), case)
                if layout is not None and layout != current:
                    raise ValueError('layout mismatch between runs')
                layout = current
                values.append(median)
                spreads.append(spread)
            except (OSError, ValueError, KeyError, TypeError, StopIteration) as exc:
                errors.append(f'run {i}: {exc}')
        row = dict(mode=mode, workload=workload, width=width, count=count,
                   valid=len(values), expected=manifest['repeats'], flag='INCOMPLETE', errors='; '.join(errors))
        if values:
            median = statistics.median(values)
            between = (max(values)-min(values))/median*100
            row.update(layout, ns_per_operation=median, batch_ms=median*count/1e6,
                       between_spread_pct=between, within_spread_pct=statistics.median(spreads),
                       max_within_spread_pct=max(spreads))
            if not errors:
                row['flag'] = 'SMOKE' if manifest['repeats'] < 3 else 'NOISY' if between > 5 or max(spreads) > 10 else 'OK'
        rows.append(row)
    fields = list(dict.fromkeys(k for row in rows for k in row))
    with (directory/'summary.csv').open('w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)
    report = '\n'.join(f"{r['mode']:14} {r['workload']:16} {r['width']:5} {r['flag']:10} " +
                       (f"{r['ns_per_operation']:10.2f} ns/op" if 'ns_per_operation' in r else r['errors']) for r in rows)+'\n'
    (directory/'summary.txt').write_text(report)
    print(report, end='')
    return int(any(r['flag'] == 'INCOMPLETE' for r in rows))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cpu', type=int, default=0)
    parser.add_argument('--cc', default='gcc')
    parser.add_argument('--widths', nargs='+', type=int, choices=WIDTHS, default=list(WIDTHS))
    parser.add_argument('--workloads', nargs='+', choices=WORKLOADS, default=list(WORKLOADS))
    parser.add_argument('--modes', nargs='+', choices=MODES, default=list(MODES))
    parser.add_argument('--count', type=int, help='override adaptive number of instances per batch (1..16384)')
    parser.add_argument('--repeats', type=int, default=3)
    parser.add_argument('--timeout', type=int, default=60)
    parser.add_argument('--analyze', type=Path)
    args = parser.parse_args()
    if args.analyze:
        return summarize(args.analyze, json.loads((args.analyze/'manifest.json').read_text()))
    if args.cpu not in os.sched_getaffinity(0) or args.repeats < 1 or args.timeout < 1 or (args.count is not None and not 1 <= args.count <= 16384):
        parser.error('invalid CPU, repeats, timeout or count')
    compiler = shutil.which(args.cc)
    if not compiler:
        parser.error('compiler unavailable')
    os.sched_setaffinity(0, {args.cpu})
    directory = ROOT/'benchmark-results'/('bt74a-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
    directory.mkdir(parents=True)
    build = directory/'build'
    cases = [(m,w,n,args.count if args.count is not None else max(256,min(4096,1048576//n)))
             for m in dict.fromkeys(args.modes) for w in dict.fromkeys(args.workloads)
             for n in sorted(set(args.widths))]
    manifest = dict(cases=cases, repeats=args.repeats, cpu=args.cpu, compiler=compiler)
    (directory/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    cpu = f'/sys/devices/system/cpu/cpu{args.cpu}/cpufreq'
    metadata = dict(compiler=capture([compiler,'--version']), cpu_info=capture(['lscpu']),
                    power_profile=capture(['powerprofilesctl','get']), governor=read_optional(cpu+'/scaling_governor'),
                    epp=read_optional(cpu+'/energy_performance_preference'), no_turbo=read_optional('/sys/devices/system/cpu/intel_pstate/no_turbo'),
                    affinity=sorted(os.sched_getaffinity(0)), git_revision=capture(['git','rev-parse','HEAD']),
                    git_status=capture(['git','status','--short']))
    sources = sorted((ROOT/'src').glob('*.[ch]')) + sorted((ROOT/'include').glob('*.h')) + [ROOT/'benchmarks/bench_cancel.c', ROOT/'benchmarks/CMakeLists.txt', ROOT/'CMakeLists.txt', ROOT/'scripts/run_agents.py', Path(__file__).resolve()]
    metadata['source_sha256'] = {str(p.relative_to(ROOT)):digest(p) for p in sources}
    print(f'Results: {directory}', flush=True)
    with (directory/'build.log').open('w') as log:
        subprocess.run(['cmake','-S',str(ROOT),'-B',str(build),f'-DCMAKE_C_COMPILER={compiler}', '-DCMAKE_BUILD_TYPE=Release','-DCMAKE_C_FLAGS=','-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG','-DBREEZE_BUILD_TESTS=OFF','-DBREEZE_BUILD_EXAMPLES=OFF','-DBREEZE_BUILD_BENCHMARKS=ON','-DBREEZE_ENABLE_LTO=OFF','-DBREEZE_ENABLE_SANITIZERS=OFF','-DCMAKE_EXPORT_COMPILE_COMMANDS=ON'], stdout=log,stderr=subprocess.STDOUT,check=True)
        subprocess.run(['cmake','--build',str(build),'--target','bench_cancel','--parallel','1'],stdout=log,stderr=subprocess.STDOUT,check=True)
    executable = build/'benchmarks/bench_cancel'
    metadata['binary_sha256'] = digest(executable)
    (directory/'metadata.json').write_text(json.dumps(metadata,indent=2)+'\n')
    shutil.copyfile(build/'compile_commands.json',directory/'compile_commands.json')
    orders = []
    for i in range(1,args.repeats+1):
        shift = (i-1)%len(cases)
        ordered = cases[shift:]+cases[:shift]
        if i%2==0:
            ordered.reverse()
        orders.append(ordered)
        for mode,workload,width,count in ordered:
            stem = directory/f'run-{i}-{mode}-{workload}-{width}'
            with stem.with_suffix('.csv').open('w') as output, stem.with_suffix('.log').open('w') as log:
                try:
                    code = subprocess.run([str(executable),mode,workload,str(width),str(count)],stdout=output,stderr=log,timeout=args.timeout).returncode
                except subprocess.TimeoutExpired:
                    code = 124
                    log.write('timeout\n')
            stem.with_suffix('.exit').write_text(f'{code}\n')
            print(f'[{i}/{args.repeats}] {mode} {workload} {width}: exit={code}',flush=True)
    (directory/'order.json').write_text(json.dumps(orders,indent=2)+'\n')
    return summarize(directory,manifest)


if __name__ == '__main__':
    raise SystemExit(main())
