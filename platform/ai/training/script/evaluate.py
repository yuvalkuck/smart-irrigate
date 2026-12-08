#!/usr/bin/env python3
"""Report MAE, RMSE and bias on the validation set, against a "training mean" guess."""

import argparse
import csv
import math
import sys
from pathlib import Path


def read_column(path, name):
    with path.open(newline="", encoding="utf-8") as source:
        return [float(row[name]) for row in csv.DictReader(source)]


def score(predicted, actual):
    errors = [p - a for p, a in zip(predicted, actual)]
    mae = sum(abs(e) for e in errors) / len(errors)
    rmse = math.sqrt(sum(e * e for e in errors) / len(errors))
    bias = sum(errors) / len(errors)
    return mae, rmse, bias


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("train", type=Path, help="train.csv written by split_time.py")
    parser.add_argument("valid", type=Path, help="valid.csv written by split_time.py")
    parser.add_argument("predictions", type=Path,
                        help="LightGBM prediction file, one value per valid.csv row")
    parser.add_argument("label", help="column the model predicts")
    args = parser.parse_args()

    train = read_column(args.train, args.label)
    actual = read_column(args.valid, args.label)
    predicted = [float(line) for line in args.predictions.read_text().split()]
    if len(predicted) != len(actual):
        sys.exit(f"{len(predicted)} predictions for {len(actual)} validation rows")

    mean = sum(train) / len(train)
    print(f"{'':16}{'MAE':>10}{'RMSE':>10}{'bias':>10}")
    for title, guess in (("model", predicted), ("training mean", [mean] * len(actual))):
        mae, rmse, bias = score(guess, actual)
        print(f"{title:16}{mae:10.4f}{rmse:10.4f}{bias:10.4f}")


if __name__ == "__main__":
    main()
