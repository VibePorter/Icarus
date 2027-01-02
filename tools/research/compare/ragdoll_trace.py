"""Compare two captured ragdoll body-center trajectories.

Both CSV files need sample, body, center_x, center_y and center_z columns.
The optional instance column separates people in one capture. A retail debugger
capture can use the AnimRagdollNode address as its instance value. Captures and
the retail executable belong in the private research workspace, not this repo.

This compares positions only. Matching samples must also have the same initial
pose, selected variant, impulse, world, and time steps before an error means
anything about the solver.
"""

import argparse
import csv
import math
from pathlib import Path


def read(path: Path, instance: str | None) -> dict[tuple[int, int], tuple[float, float, float]]:
    result = {}
    with path.open(newline="", encoding="utf-8-sig") as stream:
        rows = csv.DictReader(stream)
        required = {"sample", "body", "center_x", "center_y", "center_z"}
        if not rows.fieldnames or not required.issubset(rows.fieldnames):
            raise ValueError(f"{path}: missing columns {', '.join(sorted(required - set(rows.fieldnames or [])))}")
        for line, row in enumerate(rows, 2):
            if instance is not None and row.get("instance") != instance:
                continue
            key = (int(row["sample"]), int(row["body"]))
            point = tuple(float(row[name]) for name in ("center_x", "center_y", "center_z"))
            if key in result or not all(math.isfinite(value) for value in point):
                raise ValueError(f"{path}:{line}: duplicate sample/body or nonfinite center")
            result[key] = point
    if not result:
        raise ValueError(f"{path}: no body centers for the chosen instance")
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ours", type=Path)
    parser.add_argument("retail", type=Path)
    parser.add_argument("--ours-instance", help="instance value in the Icarus CSV")
    parser.add_argument("--retail-instance", help="instance value in the retail CSV")
    args = parser.parse_args()
    ours = read(args.ours, args.ours_instance)
    retail = read(args.retail, args.retail_instance)
    shared = sorted(ours.keys() & retail.keys())
    if not shared:
        raise ValueError("no matching sample/body pairs")
    errors = []
    for key in shared:
        a, b = ours[key], retail[key]
        errors.append((math.dist(a, b), key))
    worst, key = max(errors)
    root_mean_square = math.sqrt(sum(error * error for error, _ in errors) / len(errors))
    initial = [error for error, (sample, _) in errors if sample == shared[0][0]]
    print(f"matched {len(shared)} body samples, missing from Icarus {len(retail.keys() - ours.keys())}, "
          f"missing from retail {len(ours.keys() - retail.keys())}")
    print(f"initial maximum {max(initial):.6g}, RMS {root_mean_square:.6g}, "
          f"maximum {worst:.6g} at sample {key[0]} body {key[1]} (game units)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
