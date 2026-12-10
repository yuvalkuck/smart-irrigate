#!/usr/bin/env python3
"""Evaluate the out-of-sample forecasts of train.py and rank the inputs of the final models by gain.

Reads the fold files <train_dir>/<model>/fold_<Y>/oos_<model>_<Y>.csv (columns time_utc, horizon_days,
label, forecast, et0_past24), <train_dir>/models/short.txt and long.txt, and et0_hourly.csv
(et0_hourly.py; columns time_utc, et0_mm) for the yearly trend line.
Writes <train_dir>/evaluation.txt and prints it.

Per row, with H = horizon_days (1 for the short model):
  real sum     = H * et0_past24 + label
  model sum    = H * et0_past24 + forecast
  baseline sum = H * et0_past24                    (change = 0)
  trend sum    = model sum + b * H * (H + 1) / 2 / 365.25
b: least-squares slope (mm/day per year) of the mean daily ET0 of the full calendar years before the
fold year Y.
Metrics in mm (MAE, RMSE, bias = forecast - real, rows), per fold and the mean over the folds, for
the short model and each horizon H = 1..7 of the long model: all rows, the 2 % largest |label| of
each fold, and each season of the origin month.
Method: platform/ai/CLAUDE.md, sections "Evaluation" and "Yearly trend line".
"""

import argparse
import csv
import math
import re
import sys
from collections import defaultdict
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path

TIME_FORMAT = "%Y-%m-%d %H:%M"
MODELS = ("short", "long")
LONG_HORIZONS = range(1, 8)
EXTREME_PERCENT = 2
SEASONS = (("Dec-Feb", (12, 1, 2)), ("Mar-May", (3, 4, 5)), ("Jun-Aug", (6, 7, 8)),
           ("Sep-Nov", (9, 10, 11)))
DAYS_PER_YEAR = 365.25
MAX_MISSING = 0.10        # a year with more missing hours than this share has no trend point
TOP_INPUTS = 10
OOS_COLUMNS = ("time_utc", "horizon_days", "label", "forecast", "et0_past24")
FOLD_DIR = re.compile(r"fold_(\d{4})")
FORECASTS = ("model", "trend", "baseline")


@dataclass
class Row:
    time: datetime
    horizon: int
    real: float
    model: float
    baseline: float
    label: float


def number(path, line, text):
    try:
        value = float(text)
    except ValueError:
        sys.exit(f"{path}:{line}: bad number '{text}'")
    if not math.isfinite(value):
        sys.exit(f"{path}:{line}: value '{text}' is not finite")
    return value


def read_oos(path, model):
    """One oos file -> [Row].
    ASSUMPTION: H = 1 for every short-model row, whatever its horizon_days column holds."""
    rows = []
    with path.open(newline="", encoding="utf-8") as file:
        reader = csv.DictReader(file)
        absent = [name for name in OOS_COLUMNS if name not in (reader.fieldnames or [])]
        if absent:
            sys.exit(f"{path}: columns missing: {absent}")
        for line, fields in enumerate(reader, start=2):
            try:
                time = datetime.strptime(fields["time_utc"], TIME_FORMAT)
            except ValueError:
                sys.exit(f"{path}:{line}: bad time '{fields['time_utc']}'")
            horizon = 1 if model == "short" else int(number(path, line, fields["horizon_days"]))
            label = number(path, line, fields["label"])
            forecast = number(path, line, fields["forecast"])
            baseline = horizon * number(path, line, fields["et0_past24"])
            rows.append(Row(time, horizon, baseline + label, baseline + forecast, baseline, label))
    return rows


def read_folds(train_dir, model):
    """{fold year: [Row]} of one model, from <train_dir>/<model>/fold_<Y>/oos_<model>_<Y>.csv."""
    folds = {}
    for fold_dir in sorted((train_dir / model).glob("fold_*")):
        match = FOLD_DIR.fullmatch(fold_dir.name)
        if not match or not fold_dir.is_dir():
            continue
        year = int(match.group(1))
        path = fold_dir / f"oos_{model}_{year}.csv"
        if not path.exists():
            sys.exit(f"{path}: not found")
        folds[year] = read_oos(path, model)
    return folds


def yearly_daily_means(path):
    """{year: mean daily ET0 (mm/day)} from et0_hourly.csv: mean of the valid hours * 24.
    A year with more than 10 % of its hours (8760 or 8784) missing is left out.
    ASSUMPTION: an hour absent from the file counts as missing, so a year only partly in the data
    is left out; this is how a "full calendar year" is found."""
    values = defaultdict(list)
    with path.open(newline="", encoding="utf-8") as file:
        reader = csv.DictReader(file)
        absent = [name for name in ("time_utc", "et0_mm") if name not in (reader.fieldnames or [])]
        if absent:
            sys.exit(f"{path}: columns missing: {absent}")
        for line, fields in enumerate(reader, start=2):
            text = fields["et0_mm"].strip()
            if not text:
                continue
            value = number(path, line, text)
            values[int(fields["time_utc"][:4])].append(value)
    means = {}
    for year, hours_values in values.items():
        hours = (datetime(year + 1, 1, 1) - datetime(year, 1, 1)).days * 24
        if hours - len(hours_values) <= MAX_MISSING * hours:
            means[year] = sum(hours_values) / len(hours_values) * 24
    return means


def slope(points):
    """Least-squares slope of [(x, y)]; None with fewer than 2 points."""
    if len(points) < 2:
        return None
    mean_x = sum(x for x, _ in points) / len(points)
    mean_y = sum(y for _, y in points) / len(points)
    return (sum((x - mean_x) * (y - mean_y) for x, y in points)
            / sum((x - mean_x) ** 2 for x, _ in points))


def trend_slopes(years, means):
    """{fold year Y: (b or None, years used)}: the slope over the full years before Y."""
    result = {}
    for year in years:
        points = sorted((y, mean) for y, mean in means.items() if y < year)
        result[year] = (slope(points), [y for y, _ in points])
    return result


def trend_sum(row, b):
    """Model sum corrected by the trend line (owner's formula).
    ASSUMPTION: no trend (fewer than 2 years) leaves the model sum unchanged."""
    if b is None:
        return row.model
    return row.model + b * row.horizon * (row.horizon + 1) / 2 / DAYS_PER_YEAR


def metrics(forecasts, real):
    """(rows, MAE, RMSE, bias) of forecasts against real; bias = mean(forecast - real)."""
    errors = [f - r for f, r in zip(forecasts, real)]
    count = len(errors)
    return (count, sum(abs(e) for e in errors) / count,
            math.sqrt(sum(e * e for e in errors) / count), sum(errors) / count)


def extreme(rows):
    """The rows with the 2 % largest |label|.
    ASSUMPTION: 2 % = ceil(rows * 2 / 100); ties broken by time order (stable sort)."""
    count = -(-len(rows) * EXTREME_PERCENT // 100)
    return sorted(rows, key=lambda row: -abs(row.label))[:count]


CUTS = (("all rows", lambda rows: rows),
        (f"extreme {EXTREME_PERCENT} % of |label|", extreme),
        *((f"season {name}", lambda rows, months=months: [r for r in rows if r.time.month in months])
          for name, months in SEASONS))


def fold_metrics(rows, b):
    """{forecast name: (rows, MAE, RMSE, bias)} or None when there are no rows."""
    if not rows:
        return None
    real = [row.real for row in rows]
    return {"model": metrics([row.model for row in rows], real),
            "trend": metrics([trend_sum(row, b) for row in rows], real),
            "baseline": metrics([row.baseline for row in rows], real)}


def mean_metrics(per_fold):
    """Mean over the folds with rows of each metric; rows = total.
    ASSUMPTION: plain (unweighted) mean of the fold metrics; folds without rows are left out."""
    present = [values for values in per_fold.values() if values is not None]
    if not present:
        return None
    result = {}
    for name in FORECASTS:
        rows = sum(values[name][0] for values in present)
        result[name] = (rows, *(sum(values[name][k] for values in present) / len(present)
                                for k in (1, 2, 3)))
    return result


HEADER = (f"{'fold':>6} {'rows':>7} |{'model MAE':>10}{'RMSE':>8}{'bias':>8} |"
          f"{'trend MAE':>10}{'RMSE':>8}{'bias':>8} |{'base MAE':>10}{'RMSE':>8}{'bias':>8}")


def table_line(title, values):
    if values is None:
        return f"{title:>6} {0:>7} |" + " |".join([f"{'-':>10}{'-':>8}{'-':>8}"] * 3)
    parts = [f"{values[name][1]:10.3f}{values[name][2]:8.3f}{values[name][3]:8.3f}"
             for name in FORECASTS]
    return f"{title:>6} {values['model'][0]:>7} |" + " |".join(parts)


def evaluate_group(title, folds, slopes, lines):
    """Tables of one group (short model or one long horizon). Returns the mean of all rows."""
    lines.append("")
    lines.append(f"=== {title} ===")
    all_mean = None
    for cut_name, cut in CUTS:
        per_fold = {year: fold_metrics(cut(rows), slopes[year][0]) for year, rows in folds.items()}
        mean = mean_metrics(per_fold)
        if cut_name == "all rows":
            all_mean = mean
        lines.append(f"-- {cut_name}")
        lines.append(HEADER)
        lines.extend(table_line(str(year), values) for year, values in per_fold.items())
        lines.append(table_line("mean", mean))
    return all_mean


def gain_by_input(path):
    """{input name: sum of split_gain over all trees} of a LightGBM text model.
    split_feature holds indices into the feature_names line (LightGBM src/io/tree.cpp,
    Tree::ToString: split_feature= then split_gain=, one value per split)."""
    names, features = None, None
    gains = defaultdict(float)
    with path.open(encoding="utf-8") as file:
        for line in file:
            line = line.rstrip("\n")
            if line == "end of trees":
                break
            if line.startswith("feature_names=") and names is None:
                names = line[len("feature_names="):].split()
            elif line.startswith("split_feature="):
                features = [int(text) for text in line[len("split_feature="):].split()]
            elif line.startswith("split_gain="):
                values = [float(text) for text in line[len("split_gain="):].split()]
                if names is None or features is None or len(features) != len(values):
                    sys.exit(f"{path}: split_feature and split_gain do not match")
                for feature, gain in zip(features, values):
                    gains[names[feature]] += gain
                features = None
    if names is None:
        sys.exit(f"{path}: no feature_names line")
    return gains


def gain_lines(model, path, lines):
    lines.append("")
    lines.append(f"=== inputs by gain, final {model} model ({path.name}) ===")
    if not path.exists():
        # ASSUMPTION: a missing final model file is reported, not an error (one model may not
        # have been trained).
        lines.append("model file not found")
        return
    gains = gain_by_input(path)
    total = sum(gains.values())
    ranked = sorted(gains.items(), key=lambda item: -item[1])[:TOP_INPUTS]
    lines.append(f"{'rank':>4}  {'input':24}{'gain':>14}{'share':>9}")
    for rank, (name, gain) in enumerate(ranked, start=1):
        share = 100 * gain / total if total > 0 else 0.0
        lines.append(f"{rank:>4}  {name:24}{gain:14.1f}{share:8.1f}%")


def summary_line(title, mean):
    """ASSUMPTION: "beats the baseline" and "the trend improves" are judged by the mean MAE over the
    folds, all rows."""
    if mean is None:
        return f"{title:12} no rows"
    model, trend, base = mean["model"][1], mean["trend"][1], mean["baseline"][1]
    return (f"{title:12}{model:10.3f}{trend:10.3f}{base:10.3f}   "
            f"{'yes' if model < base else 'no':>14}{'yes' if trend < model else 'no':>16}")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("train_dir", type=Path, help="output folder of train.py")
    parser.add_argument("et0_hourly", type=Path,
                        help="et0_hourly.csv written by et0_hourly.py (for the trend line)")
    args = parser.parse_args()

    means = yearly_daily_means(args.et0_hourly)
    lines = ["Evaluation of the out-of-sample forecasts (mm). bias = forecast - real.",
             "model = past + forecast change; trend = model + trend line; "
             "base = baseline, change = 0.",
             "", "mean daily ET0 of the full years (mm/day): "
             + ", ".join(f"{year} {mean:.3f}" for year, mean in sorted(means.items()))]
    groups = []  # (title, folds, slopes)
    for model in MODELS:
        folds = read_folds(args.train_dir, model)
        if not folds:
            # ASSUMPTION: a model without fold files is reported and skipped.
            lines.append(f"{model}: no fold files")
            continue
        slopes = trend_slopes(folds, means)
        lines.append("")
        lines.append(f"trend line, {model} model (b in mm/day per year, years used):")
        for year, (b, years) in slopes.items():
            lines.append(f"  fold {year}: " + ("no trend (fewer than 2 years)" if b is None
                                               else f"b = {b:+.4f}") + f", years {years}")
        if model == "short":
            groups.append(("short model", folds, slopes))
        else:
            for horizon in LONG_HORIZONS:
                groups.append((f"long model, H = {horizon}",
                               {year: [row for row in rows if row.horizon == horizon]
                                for year, rows in folds.items()}, slopes))

    summary = []
    for title, folds, slopes in groups:
        summary.append((title, evaluate_group(title, folds, slopes, lines)))

    head = ["", "=== summary: mean over the folds, all rows, MAE (mm) ===",
            f"{'':12}{'model':>10}{'trend':>10}{'base':>10}   {'beats baseline':>14}"
            f"{'trend improves':>16}"]
    head += [summary_line(title.replace(" model", "").replace(", ", " "), mean)
             for title, mean in summary]
    lines[4:4] = head

    for model in MODELS:
        gain_lines(model, args.train_dir / "models" / f"{model}.txt", lines)

    text = "\n".join(lines) + "\n"
    (args.train_dir / "evaluation.txt").write_text(text, encoding="utf-8")
    print(text, end="")


if __name__ == "__main__":
    main()
