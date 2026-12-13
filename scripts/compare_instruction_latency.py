"""Compare OpenSM dependent issue intervals with published GPU measurements."""

import argparse
import csv
import hashlib
import json
import operator
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
CONFIG = {"sm_count": 1, "warp_size": 8, "resident_warps_per_sm": 1,
          "block_count": 1, "warps_per_block": 1,
          "timing": {"scheduler": "round_robin"}}
# Jia et al., arXiv:1903.07486, Table 4.1. The multiply comparison uses
# IMAD with a zero addend as a semantic analogue.
OPERATIONS = (
    ("ADD", operator.add, 3, 1, "IADD3", 4, 4),
    ("XOR", operator.xor, 3, 1, "LOP3", 4, 4),
    ("SHL", operator.lshift, 1, 1, "SHF", 4, 4),
    ("MUL", operator.mul, 3, 3, "IMAD", 5, 5),
)
CHAIN_LENGTH = 16


def measure(exe, directory, opcode, operation, operand):
    program = f"MOVI r0, 1\nMOVI r1, {operand}\n"
    program += f"{opcode} r0, r0, r1\n" * CHAIN_LENGTH + "HALT\n"
    source = directory / f"{opcode.lower()}.osm"
    source.write_text(program, encoding="ascii", newline="\n")
    config = directory / "launch.json"
    command = [str(exe), "simulate", str(source), "--config", str(config),
               "--trace", "--json"]
    report = json.loads(subprocess.check_output(command, text=True, timeout=30))
    if report["schema_version"] != 1 or report["model"] != "scheduled":
        raise RuntimeError("Expected version 1 scheduled trace")
    if report["issued"] != CHAIN_LENGTH + 3 or report["retired"] != report["issued"]:
        raise RuntimeError(f"{opcode}: unexpected instruction counts")

    expected = 1
    for _ in range(CHAIN_LENGTH):
        expected = operation(expected, operand) & 0xffffffff
    if report["blocks"][0]["r0"] != [[expected] * CONFIG["warp_size"]]:
        raise RuntimeError(f"{opcode}: incorrect final lane results")

    chain = [event for event in report["trace"]
             if event["kind"] == "issue" and 2 <= event["pc"] < CHAIN_LENGTH + 2]
    if [event["pc"] for event in chain] != list(range(2, CHAIN_LENGTH + 2)):
        raise RuntimeError(f"{opcode}: incomplete or out-of-order issue trace")
    issues = [event["cycle"] for event in chain]
    gaps = [later - earlier for earlier, later in zip(issues, issues[1:])]
    if len(set(gaps)) != 1 or gaps[0] <= 0:
        raise RuntimeError(f"{opcode}: unexpected dependent issue gaps {gaps}")
    return issues, hashlib.sha256(program.encode("ascii")).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--output", type=Path, default=ROOT / "results" / "m8")
    args = parser.parse_args()
    executable = args.exe.resolve(strict=True)

    rows = []
    traces = {}
    with tempfile.TemporaryDirectory() as path:
        directory = Path(path)
        (directory / "launch.json").write_text(json.dumps(CONFIG), encoding="ascii")
        for opcode, operation, operand, default_latency, reference, v100, t4 in OPERATIONS:
            issues, digest = measure(executable, directory, opcode, operation, operand)
            latency = issues[1] - issues[0]
            if latency != default_latency:
                raise RuntimeError(f"{opcode}: expected gap {default_latency}, measured {latency}")
            rows.append({"opensm_opcode": opcode, "reference_opcode": reference,
                         "opensm_cycles": latency, "v100_cycles": v100, "t4_cycles": t4,
                         "opensm_minus_v100": latency - v100, "opensm_minus_t4": latency - t4})
            traces[opcode] = {"issue_cycles": issues, "assembly_sha256": digest}

    result = {"schema_version": 1, "unit": "cycles per dependent issue interval",
              "reference": {"url": "https://arxiv.org/abs/1903.07486",
                            "table": "4.1", "kind": "published hardware measurement"},
              "opensm_version": subprocess.check_output(
                  [str(executable), "--version"], text=True, timeout=30).strip(),
              "binary_sha256": hashlib.sha256(executable.read_bytes()).hexdigest(),
              "config": CONFIG, "chain_length": CHAIN_LENGTH, "rows": rows, "traces": traces}
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output / "latency.json").write_text(
        json.dumps(result, indent=2) + "\n", encoding="utf-8")
    with (args.output / "latency.csv").open("w", newline="", encoding="utf-8") as output:
        writer = csv.DictWriter(output, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    for row in rows:
        print(f"{row['opensm_opcode']}: OpenSM {row['opensm_cycles']}, "
              f"V100 {row['v100_cycles']}, T4 {row['t4_cycles']}")


if __name__ == "__main__":
    main()
