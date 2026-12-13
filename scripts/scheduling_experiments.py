"""Run verified OpenSM scheduler sweeps and regenerate experiment plots."""

import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
POLICIES = ("round_robin", "greedy_then_oldest", "oldest_ready", "two_level", "adaptive_memory_aware")
MASK = 0xFFFFFFFF


def digest(data):
    return hashlib.sha256(data).hexdigest()


def json_bytes(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":")).encode("utf-8")


def oracle(name, block, warp, lane):
    global_lane = block * 32 + warp * 8 + lane
    match name:
        case "vector_add":
            return (global_lane + 1) + (2 * global_lane + 3)
        case "vector_multiply":
            return (global_lane + 1) * (2 * global_lane + 3)
        case "dot_product":
            return sum((i + 1) * (i + warp + 1) for i in range(8))
        case "reduction":
            return sum(block * 32 + warp * 8 + i + 1 for i in range(8))
        case "matrix_multiply":
            a = ((1 + block, 2), (3, 4 + block))
            b = ((5, 6), (7, 8))
            row, column = divmod(lane % 4, 2)
            return sum(a[row][i] * b[i][column] for i in range(2))
        case "prefix_sum":
            return sum(i + block + 1 for i in range(lane + 1))
        case "histogram":
            return sum(((i * i + block + warp) % 4) == lane % 4 for i in range(8))
        case "softmax_shift":
            logits = [16 * (i + block) for i in range(8)]
            return (logits[lane] - max(logits)) & MASK
        case "memory_bandwidth":
            return global_lane + 5
        case "divergent_control":
            return global_lane * 3 if lane % 2 else global_lane + 11
        case _:
            raise ValueError(f"missing oracle for {name}")


def verify(name, report, config):
    if report["schema_version"] != 1 or report["model"] != "scheduled":
        raise ValueError("expected a schema-v1 scheduled simulator report")
    expected = [
        [[oracle(name, block, warp, lane) for lane in range(config["warp_size"])]
         for warp in range(config["warps_per_block"])]
        for block in range(config["block_count"])
    ]
    blocks = report["blocks"]
    if len(blocks) != len(expected):
        raise ValueError(f"{name}: expected {len(expected)} blocks, received {len(blocks)}")
    for block, (actual, lanes) in enumerate(zip(blocks, expected, strict=True)):
        if actual["id"] != block or actual["r0"] != lanes:
            raise ValueError(f"{name} block {block}: expected {lanes}, received {actual}")
    if report["issued"] != report["retired"] or report["cycles"] <= 0 or report["trace"]:
        raise ValueError(f"{name}: incomplete or unexpectedly traced run")
    work_units = sum(len(lanes) for block in expected for lanes in block)
    return work_units, digest(json_bytes(expected))


def ratio(numerator, denominator):
    return numerator / denominator if denominator else None


def metrics(report, config, work_units):
    cycles = report["cycles"]
    execution = report["execution"]
    memory = report["memory"]
    sm_capacity_cycles = cycles * config["sm_count"]
    return {
        "cycles": cycles,
        "issued": report["issued"],
        "retired": report["retired"],
        **{f"stall_{name}": value for name, value in report["stalls"].items()},
        **memory,
        "barrier_releases": report["barrier_releases"],
        **{name: value for name, value in execution.items() if name != "unit_busy_sm_cycles"},
        **{f"{name}_busy_sm_cycles": value for name, value in execution["unit_busy_sm_cycles"].items()},
        "work_units": work_units,
        "ipc": ratio(report["issued"], cycles),
        "throughput": ratio(work_units, cycles),
        "active_lane_utilization": ratio(execution["active_lane_instructions"],
                                         execution["lane_instruction_slots"]),
        "resident_warp_occupancy": ratio(execution["resident_warp_cycles"],
                                         sm_capacity_cycles * config["resident_warps_per_sm"]),
        **{f"{name}_utilization": ratio(value, sm_capacity_cycles)
           for name, value in execution["unit_busy_sm_cycles"].items()},
        "l1_hit_rate": ratio(memory["l1_hits"], memory["l1_hits"] + memory["l1_misses"]),
        "l2_hit_rate": ratio(memory["l2_hits"], memory["l2_hits"] + memory["l2_misses"]),
    }


def git_metadata():
    def git(*args):
        return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()

    try:
        return {"revision": git("rev-parse", "HEAD"), "dirty": bool(git("status", "--porcelain"))}
    except (FileNotFoundError, subprocess.CalledProcessError):
        return {"revision": None, "dirty": None}


def build_metadata(exe):
    for directory in (exe.parent, exe.parent.parent):
        cache = directory / "CMakeCache.txt"
        if not cache.exists():
            continue
        entries = dict(re.findall(r"^(CMAKE_CXX_COMPILER|CMAKE_BUILD_TYPE):[^=]+=(.*)$",
                                  cache.read_text(encoding="utf-8"), re.MULTILINE))
        configurations = list((directory / "CMakeFiles").glob("*/CMakeCXXCompiler.cmake"))
        if configurations:
            compiler_config = max(configurations, key=lambda path: path.stat().st_mtime_ns)
            entries.update(dict(re.findall(
                r'^set\((CMAKE_CXX_COMPILER(?:_ID|_VERSION)?) "([^"]*)"\)',
                compiler_config.read_text(encoding="utf-8"), re.MULTILINE)))
        multi_config = exe.parent.name if exe.parent != directory else None
        return {"compiler": entries.get("CMAKE_CXX_COMPILER"),
                "compiler_id": entries.get("CMAKE_CXX_COMPILER_ID"),
                "compiler_version": entries.get("CMAKE_CXX_COMPILER_VERSION"),
                "build_type": entries.get("CMAKE_BUILD_TYPE") or multi_config}
    return {"compiler": None, "compiler_id": None, "compiler_version": None, "build_type": None}


def choose(items, names):
    if not names:
        return items
    known = {item["name"] for item in items}
    if unknown := set(names) - known:
        raise ValueError(f"unknown selection: {', '.join(sorted(unknown))}")
    return [item for item in items if item["name"] in names]


def scenario(launch, overrides):
    config = {**launch, **overrides}
    config["memory"] = {**launch["memory"], **overrides.get("memory", {})}
    if config["warp_size"] != 8 or config["warps_per_block"] != 4:
        raise ValueError("M7 workloads require eight lanes and four warps per block")
    if not 1 <= config["block_count"] <= 8:
        raise ValueError("M7 address regions support one to eight blocks")
    return config


def invoke(exe, program, config_path):
    command = [str(exe), "simulate", str(program), "--config", str(config_path), "--json"]
    completed = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=60)
    if completed.returncode:
        raise RuntimeError(f"{program.stem}: simulator exited {completed.returncode}: "
                           f"{completed.stderr.strip()}")
    return json.loads(completed.stdout)


def sweep(args):
    exe = args.exe.resolve(strict=True)
    experiment_bytes = args.experiment.read_bytes()
    manifest = json.loads(experiment_bytes)
    if manifest["schema_version"] != 1:
        raise ValueError("unsupported experiment schema")
    provenance = {
        **git_metadata(),
        **build_metadata(exe),
        "simulator": subprocess.check_output([str(exe), "--version"], text=True).strip(),
        "executable_sha256": digest(exe.read_bytes()),
        "experiment_sha256": digest(experiment_bytes),
        "cache_initial_state": "cold",
        "warmup_runs": 0,
        "measurement": "full launch including workload initialization",
        "seed": None,
        "repetitions": args.repeat,
        "adaptive_deferral_limit": 4,
    }
    rows = []
    with TemporaryDirectory(prefix="opensm-m7-") as temporary:
        config_path = Path(temporary) / "launch.json"
        for profile in choose(manifest["profiles"], args.profile):
            base = scenario(manifest["launch"], profile["overrides"])
            for workload in choose(manifest["workloads"], args.workload):
                name = workload["name"]
                program = ROOT / workload["program"]
                workload_hash = digest(program.read_bytes())
                for policy in POLICIES:
                    config = {**base, "timing": {**base.get("timing", {}), "scheduler": policy}}
                    config_bytes = json_bytes(config)
                    config_path.write_bytes(config_bytes)
                    report = invoke(exe, program, config_path)
                    work_units, output_hash = verify(name, report, config)
                    for _ in range(1, args.repeat):
                        if invoke(exe, program, config_path) != report:
                            raise ValueError(f"{profile['name']}/{name}/{policy}: nondeterministic run")
                    rows.append({
                        "profile": profile["name"],
                        "split": profile["split"],
                        "workload": name,
                        "policy": policy,
                        "config": config,
                        "config_sha256": digest(config_bytes),
                        "workload_sha256": workload_hash,
                        "output_sha256": output_hash,
                        **metrics(report, config, work_units),
                    })
            print(f"Verified {profile['name']}", flush=True)
    args.output.mkdir(parents=True, exist_ok=True)
    report = {"schema_version": 1, "provenance": provenance, "runs": rows}
    (args.output / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    fields = ["schema_version", *(key for key in rows[0] if key != "config")]
    with (args.output / "summary.csv").open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, extrasaction="ignore")
        writer.writeheader()
        writer.writerows({"schema_version": 1, **row} for row in rows)
    print(f"Exported {len(rows)} cases to {args.output}")


def plot(args):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    report = json.loads(args.report.read_text(encoding="utf-8"))
    if report["schema_version"] != 1:
        raise ValueError("unsupported results schema")
    rows = report["runs"]
    profiles = list(dict.fromkeys(row["profile"] for row in rows))
    labels = ("Round-robin", "Greedy then oldest", "Oldest ready", "Two-level", "Adaptive")
    figure, axes = plt.subplots(len(profiles), 1, squeeze=False, figsize=(13, 3.7 * len(profiles)))
    for axis, profile in zip(axes[:, 0], profiles, strict=True):
        counts = {(row["workload"], row["policy"]): row["cycles"]
                  for row in rows if row["profile"] == profile}
        workloads = list(dict.fromkeys(workload for workload, _ in counts))
        for offset, (policy, label) in enumerate(zip(POLICIES, labels, strict=True)):
            baseline = [counts[(workload, "round_robin")] for workload in workloads]
            axis.bar([index + .16 * (offset - 2) for index in range(len(workloads))],
                     [counts[(workload, policy)] / cycles
                      for workload, cycles in zip(workloads, baseline, strict=True)],
                     width=.15, label=label)
        axis.axhline(1, color="#464e59", linestyle="--", linewidth=1)
        axis.set_xticks(range(len(workloads)), [name.replace("_", " ") for name in workloads],
                        rotation=24, ha="right")
        axis.set_ylabel("Cycles / round-robin")
        axis.set_title(profile.replace("_", " "))
        axis.grid(axis="y", alpha=.2)
    axes[0, 0].legend(ncol=5, loc="upper center", bbox_to_anchor=(.5, 1.34))
    figure.suptitle("OpenSM M7 scheduling experiments", fontweight="bold")
    figure.tight_layout()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    figure.savefig(args.output, dpi=160, bbox_inches="tight")
    plt.close(figure)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True)
    run = commands.add_parser("run")
    run.add_argument("--exe", type=Path, required=True)
    run.add_argument("--experiment", type=Path, default=ROOT / "experiments/m7.json")
    run.add_argument("--output", type=Path, default=ROOT / "results/m7")
    run.add_argument("--profile", action="append")
    run.add_argument("--workload", action="append")
    run.add_argument("--repeat", type=int, default=2)
    run.set_defaults(action=sweep)
    chart = commands.add_parser("plot")
    chart.add_argument("--report", type=Path, default=ROOT / "results/m7/summary.json")
    chart.add_argument("--output", type=Path, default=ROOT / "results/m7/scheduling.png")
    chart.set_defaults(action=plot)
    args = parser.parse_args()
    if getattr(args, "repeat", 1) < 1:
        parser.error("--repeat must be at least one")
    try:
        args.action(args)
    except (OSError, KeyError, ValueError, RuntimeError, ImportError, subprocess.SubprocessError) as error:
        parser.exit(1, f"OpenSM M7: {error}\n")


if __name__ == "__main__":
    main()
