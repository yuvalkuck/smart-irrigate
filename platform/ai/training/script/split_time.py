#!/usr/bin/env python3
"""Split the merged CSV into train.csv and valid.csv by date (never randomly)."""

import argparse
import csv
import sys
from datetime import date
from pathlib import Path

# Not numeric features.
TEXT_COLUMNS = ("time_utc",)
# The device cannot measure these, so they are never model inputs.
NOT_INPUTS = ("rain_mm", "direct_rad_wm2")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("merged", type=Path, help="CSV file written by ims_merge.py")
    parser.add_argument("out_dir", type=Path, help="directory for train.csv and valid.csv")
    parser.add_argument("label", help="column the model predicts")
    parser.add_argument("valid_from", type=date.fromisoformat,
                        help="first UTC date of the validation set, YYYY-MM-DD")
    args = parser.parse_args()

    with args.merged.open(newline="", encoding="utf-8") as source:
        reader = csv.DictReader(source)
        names = reader.fieldnames or []
        if args.label not in names or args.label in TEXT_COLUMNS:
            sys.exit(f"label '{args.label}' is not a numeric column of {args.merged}")
        features = [name for name in names
                    if name not in (*TEXT_COLUMNS, *NOT_INPUTS, args.label)]
        columns = [args.label, *features]
        sets = {"train": [], "valid": []}
        unlabeled = 0
        for row in reader:
            if not row[args.label]:
                unlabeled += 1
                continue
            day = date.fromisoformat(row["time_utc"][:10])
            part = "train" if day < args.valid_from else "valid"
            sets[part].append([row[name] or "nan" for name in columns])

    args.out_dir.mkdir(parents=True, exist_ok=True)
    for part, rows in sets.items():
        if not rows:
            sys.exit(f"the {part} set is empty, check valid_from")
        with (args.out_dir / f"{part}.csv").open("w", newline="", encoding="utf-8") as out:
            writer = csv.writer(out, lineterminator="\n")
            writer.writerow(columns)
            writer.writerows(rows)

    print(f"label: {args.label}")
    print(f"features: {', '.join(features)}")
    print(f"train rows: {len(sets['train'])}")
    print(f"valid rows: {len(sets['valid'])}")
    print(f"rows without a label, dropped: {unlabeled}")


if __name__ == "__main__":
    main()
