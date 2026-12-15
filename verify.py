"""Replay integer programs against fixed inputs without importing the solver."""
import argparse
import hashlib
import json
from itertools import zip_longest
from pathlib import Path

ROOT = Path(__file__).resolve().parent
INPUTS = ROOT / "inputs.jsonl"
DIGEST = "487737a7b8aaaa4c673980d6fd5f52047b5a25bcd675d5c0e0981c761b1e4e0d"


def replay(task, row):
    if not isinstance(row, dict) or not isinstance(row.get("program"), list):
        raise ValueError("missing program")
    for key in ("start", "targets", "limit"):
        if json.dumps(task[key]) != json.dumps(row.get(key)):
            raise ValueError(f"input mismatch in {key}")
    if row.get("registers", 48) != 48:
        raise ValueError("expected 48 registers")
    if len(row["program"]) > 4096:
        raise ValueError("too many instructions")
    regs = task["start"] + [None] * (48 - len(task["start"]))
    missing = set(task["targets"]).difference(task["start"])
    for step, instruction in enumerate(row["program"], 1):
        if not isinstance(instruction, list) or len(instruction) != 4:
            raise ValueError(f"step {step}: malformed instruction")
        op, i, j, dest = instruction
        if not all(type(x) is int and 0 <= x < 48 for x in (i, j, dest)):
            raise ValueError(f"step {step}: invalid register")
        a, b = regs[i], regs[j]
        if a is None or b is None:
            raise ValueError(f"step {step}: uninitialized operand")
        if op == "+":
            result = a + b
        elif op == "-":
            result = a - b
        elif op == "*":
            result = a * b
        elif op == "/" and a % b == 0:
            result = a // b
        else:
            raise ValueError(f"step {step}: invalid operation or inexact division")
        if not 1 <= result <= task["limit"]:
            raise ValueError(f"step {step}: result out of bounds")
        regs[dest] = result
        missing.discard(result)
    if missing:
        raise ValueError(f"missing {len(missing)} targets")
    return len(row["program"])


def check(inputs, output, expected=None):
    if inputs.resolve() == INPUTS and hashlib.sha256(inputs.read_bytes()).hexdigest() != DIGEST:
        raise ValueError("input checksum mismatch")
    count = total = 0
    with inputs.open(encoding="utf8") as a, output.open(encoding="utf8") as b:
        for count, (task, row) in enumerate(zip_longest(a, b), 1):
            if task is None or row is None:
                raise ValueError(f"row {count}: different number of rows")
            try:
                total += replay(json.loads(task), json.loads(row))
            except (ValueError, TypeError, KeyError) as error:
                raise ValueError(f"row {count}: {error}") from error
    if not count or (expected is not None and total != expected):
        raise ValueError(f"got {count} rows, {total} operations, expected {expected}")
    print(f"OK  {output.name}  {count} programs  {total} operations")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", nargs="?", type=Path)
    parser.add_argument("--inputs", type=Path, default=INPUTS)
    parser.add_argument("--expect", type=int)
    args = parser.parse_args()
    try:
        if args.output:
            check(args.inputs, args.output, args.expect)
        elif args.inputs == INPUTS and args.expect is None:
            check(INPUTS, ROOT / "reference.jsonl", 124492)
            check(INPUTS, ROOT / "constructed.jsonl", 143248)
        else:
            parser.error("specify an output file")
    except (ValueError, OSError) as error:
        parser.exit(1, f"FAIL  {error}\n")
