#!/usr/bin/env python3
"""BT7.2 multi-agent benchmark runner (Linux, Python standard library only)."""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import time
from datetime import datetime

ROOT = Path(__file__).resolve().parent.parent
WORKLOADS = ("running", "memory", "reactive", "parallel", "guard")
COUNTS = (1, 100, 1000, 10000, 100000)
ORDERS = ("sequential", "shuffled")


def capture(cmd):
    try:
        return subprocess.run(cmd, cwd=ROOT, text=True, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, check=False).stdout.strip()
    except OSError as exc:
        return str(exc)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def read_optional(path):
    try:
        return Path(path).read_text().strip()
    except OSError:
        return None


def parse_result(csv_path, log_path, count, code):
    if code != 0:
        return None, f"exit={code}"
    try:
        fixtures = [line for line in log_path.read_text().splitlines()
                    if line.startswith("fixture,")]
        if len(fixtures) != 1:
            raise ValueError("missing/duplicate fixture metadata")
        actual, sweeps, nodes, state, context, harness = map(int, fixtures[0].split(",")[1:])
        if actual != count or sweeps < 1 or nodes < 1 or min(state, context, harness) < 0:
            raise ValueError("invalid fixture metadata")
        with csv_path.open(newline="") as file:
            rows = [{key.strip(): value.strip() for key, value in row.items() if key is not None and value is not None}
                    for row in csv.DictReader(file, skipinitialspace=True)]
        if len(rows) != 1 or rows[0]["name"] != "agents.sweep":
            raise ValueError("unexpected CSV rows")
        mean = float(rows[0]["mean (ns)"])
        confidence = float(rows[0]["confidence (%)"])
        if not math.isfinite(mean) or mean <= 0 or not math.isfinite(confidence) or not 0 <= confidence <= 2.5:
            raise ValueError("invalid mean or confidence")
        return dict(ns_per_agent=mean / (count * sweeps), batch_ns=mean,
                    confidence_pct=confidence, sweeps=sweeps, nodes=nodes,
                    state_bytes=state, context_bytes=context, harness_bytes=harness), ""
    except (OSError, ValueError, KeyError, TypeError) as exc:
        return None, str(exc)


def summarize(directory, manifest):
    rows = []
    for workload, count, order in manifest["cases"]:
        results = []
        errors = []
        for round_id in range(1, manifest["repeats"] + 1):
            stem = directory / f"run-{round_id}-{workload}-{count}-{order}"
            try:
                code = int(stem.with_suffix(".exit").read_text())
                result, error = parse_result(stem.with_suffix(".csv"), stem.with_suffix(".log"), count, code)
            except (OSError, ValueError) as exc:
                result, error = None, str(exc)
            if result is not None:
                results.append(result)
            else:
                errors.append(f"run {round_id}: {error}")
        row = dict(workload=workload, agents=count, order=order, valid=len(results),
                   expected=manifest["repeats"], flag="INCOMPLETE", errors="; ".join(errors))
        if results:
            values = [r["ns_per_agent"] for r in results]
            median = statistics.median(values)
            spread = (max(values) - min(values)) / median * 100
            fixture_keys = ("sweeps", "nodes", "state_bytes", "context_bytes", "harness_bytes")
            consistent = all(tuple(r[k] for k in fixture_keys) == tuple(results[0][k] for k in fixture_keys)
                             for r in results)
            row.update({k: results[0][k] for k in fixture_keys})
            row.update(ns_per_agent=median, sweep_ms=median * count / 1e6,
                       agents_per_second=1e9 / median, spread_pct=spread,
                       max_confidence_pct=max(r["confidence_pct"] for r in results),
                       state_total_bytes=count * results[0]["state_bytes"],
                       context_total_bytes=count * results[0]["context_bytes"],
                       harness_total_bytes=count * results[0]["harness_bytes"])
            if not consistent:
                row["errors"] += "; inconsistent fixture metadata"
            elif len(results) == manifest["repeats"]:
                row["flag"] = "SMOKE" if len(results) < 3 else "NOISY" if spread > 5 else "OK"
        rows.append(row)
    index = {(r["workload"], r["agents"], r["order"]): r for r in rows}
    for row in rows:
        baseline = index.get((row["workload"], 1, "sequential"))
        sequential = index.get((row["workload"], row["agents"], "sequential"))
        # Only ratios between stable, complete measurements are reported.
        if row["flag"] == "OK" and baseline and baseline["flag"] == "OK":
            row["vs_single_x"] = row["ns_per_agent"] / baseline["ns_per_agent"]
        if row["order"] == "shuffled" and row["flag"] == "OK" and sequential and sequential["flag"] == "OK":
            row["shuffle_vs_sequential_pct"] = (row["ns_per_agent"] / sequential["ns_per_agent"] - 1) * 100
    fields = ["workload", "agents", "order", "valid", "expected", "flag", "ns_per_agent",
              "sweep_ms", "agents_per_second", "spread_pct", "max_confidence_pct", "vs_single_x",
              "shuffle_vs_sequential_pct", "sweeps", "nodes", "state_bytes", "context_bytes",
              "harness_bytes", "state_total_bytes", "context_total_bytes", "harness_total_bytes", "errors"]
    with (directory / "summary.csv").open("w", newline="") as file:
        writer = csv.DictWriter(file, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)
    lines = [f"{'workload':10} {'agents':>7} {'order':10} {'ns/agent':>10} {'sweep ms':>10} {'spread %':>9} flag"]
    for row in rows:
        nums = [f"{row[key]:.{6 if key == 'sweep_ms' else 3}f}" if key in row else "-" for key in ("ns_per_agent", "sweep_ms", "spread_pct")]
        lines.append(f"{row['workload']:10} {row['agents']:7} {row['order']:10} {nums[0]:>10} {nums[1]:>10} {nums[2]:>9} {row['flag']}")
    text = "\n".join(lines) + "\n"
    (directory / "summary.txt").write_text(text)
    print(text, end="")
    return all(row["flag"] != "INCOMPLETE" for row in rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cpu", type=int, default=0)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--counts", type=int, nargs="+", choices=COUNTS, default=list(COUNTS))
    parser.add_argument("--workloads", nargs="+", choices=WORKLOADS, default=list(WORKLOADS))
    parser.add_argument("--orders", nargs="+", choices=ORDERS, default=list(ORDERS))
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--timeout", type=int, default=60, help="seconds per benchmark process")
    parser.add_argument("--build-only", action="store_true")
    parser.add_argument("--analyze", type=Path)
    args = parser.parse_args()
    if args.analyze:
        directory = args.analyze.resolve()
        return 0 if summarize(directory, json.loads((directory / "manifest.json").read_text())) else 1
    if args.repeats < 1 or args.timeout < 1:
        parser.error("positive repeats and timeout required")
    if not hasattr(os, "sched_getaffinity") or args.cpu not in os.sched_getaffinity(0):
        parser.error("requested CPU is not available to this Linux process")
    compiler = shutil.which(args.cc)
    if not compiler:
        parser.error("compiler not found")
    os.sched_setaffinity(0, {args.cpu})
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    directory = ROOT / "benchmark-results" / f"bt72-{stamp}"
    directory.mkdir(parents=True)
    build = directory / "build"
    cases = [(w, n, o) for w in dict.fromkeys(args.workloads) for n in sorted(set(args.counts))
             for o in dict.fromkeys(args.orders) if n != 1 or o != "shuffled" or "sequential" not in args.orders]
    manifest = {"repeats": args.repeats, "cases": cases, "timeout": args.timeout,
                "compiler": compiler, "cpu": args.cpu}
    (directory / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    cpu_path = f"/sys/devices/system/cpu/cpu{args.cpu}/cpufreq"
    metadata = {"platform": platform.platform(), "compiler": capture([compiler, "--version"]),
                "cpu_info": capture(["lscpu"]), "affinity": sorted(os.sched_getaffinity(0)),
                "power_profile": capture(["powerprofilesctl", "get"]),
                "governor": read_optional(cpu_path + "/scaling_governor"),
                "epp": read_optional(cpu_path + "/energy_performance_preference"),
                "no_turbo": read_optional("/sys/devices/system/cpu/intel_pstate/no_turbo"),
                "git_revision": capture(["git", "rev-parse", "HEAD"]),
                "git_status": capture(["git", "status", "--short"])}
    sources = sorted((ROOT / "src").glob("*.[ch]")) + sorted((ROOT / "include").glob("*.h"))
    sources += [ROOT / name for name in ("CMakeLists.txt", "benchmarks/CMakeLists.txt",
                 "benchmarks/bench_agents.c", "vendors/ubench/ubench.h", "scripts/run_agents.py")]
    metadata["source_sha256"] = {str(p.relative_to(ROOT)): digest(p) for p in sources if p.is_file()}
    (directory / "metadata.json").write_text(json.dumps(metadata, indent=2) + "\n")
    print(f"Results: {directory}", flush=True)
    configure = ["cmake", "-S", str(ROOT), "-B", str(build), f"-DCMAKE_C_COMPILER={compiler}",
                 "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_C_FLAGS=", "-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG",
                 "-DBREEZE_BUILD_TESTS=OFF", "-DBREEZE_BUILD_EXAMPLES=OFF",
                 "-DBREEZE_BUILD_BENCHMARKS=ON", "-DBREEZE_ENABLE_LTO=OFF", "-DBREEZE_ENABLE_SANITIZERS=OFF",
                 "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"]
    with (directory / "build.log").open("w") as log:
        subprocess.run(configure, stdout=log, stderr=subprocess.STDOUT, check=True)
        subprocess.run(["cmake", "--build", str(build), "--target", "bench_agents", "--parallel", "1"],
                       stdout=log, stderr=subprocess.STDOUT, check=True)
    executable = build / "benchmarks" / "bench_agents"
    metadata["binary_sha256"] = digest(executable)
    (directory / "metadata.json").write_text(json.dumps(metadata, indent=2) + "\n")
    shutil.copyfile(build / "compile_commands.json", directory / "compile_commands.json")
    if args.build_only:
        return 0
    # Alternate/reverse order across rounds, keeping locality pairs adjacent.
    groups = list(dict.fromkeys((w, n) for w, n, _ in cases))
    execution_order = []
    for round_id in range(1, args.repeats + 1):
        shift = (round_id - 1) % len(groups)
        rotated = groups[shift:] + groups[:shift]
        if round_id % 2 == 0:
            rotated.reverse()
        round_cases = []
        for w, n in rotated:
            pair = [case for case in cases if case[:2] == (w, n)]
            if round_id % 2 == 0:
                pair.reverse()
            round_cases.extend(pair)
        execution_order.append(round_cases)
    (directory / "order.json").write_text(json.dumps(execution_order, indent=2) + "\n")
    for round_id, round_cases in enumerate(execution_order, 1):
        for workload, count, order in round_cases:
            stem = directory / f"run-{round_id}-{workload}-{count}-{order}"
            cmd = [str(executable), workload, str(count), order, f"--output={stem.with_suffix('.csv')}"]
            started = time.monotonic()
            with stem.with_suffix(".log").open("w") as log:
                try:
                    code = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, timeout=args.timeout).returncode
                except subprocess.TimeoutExpired:
                    code = 124
                    log.write("\nBenchmark process timed out\n")
            stem.with_suffix(".exit").write_text(f"{code}\n")
            print(f"[{round_id}/{args.repeats}] {workload} {count} {order}: exit={code}, {time.monotonic()-started:.2f}s", flush=True)
    return 0 if summarize(directory, manifest) else 1


if __name__ == "__main__":
    raise SystemExit(main())
