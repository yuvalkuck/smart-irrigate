#!/usr/bin/env python3
"""Train the short and the long model with the LightGBM CLI: folds forward by year, then the final model.

Reads short.csv and long.csv written by make_rows.py (columns time_utc, label, [horizon_days], inputs).
The two models are trained separately; for the long model horizon_days is an input.

Folds (platform/ai/CLAUDE.md, "Validation"): for each of the last 5 UTC calendar years Y of the rows
(a partial last year counts), train on the rows before Y with the 7 days before Y left out, early
stopping on the last 10 % (by time) of those rows, and forecast year Y.
Final model: all rows, num_iterations = mean best iteration of the folds, no early stopping.
Config: training/gen/train.conf.template, filled per run; parameters as in the template, seed = 1.

--scheme loyo (leave one year out, short model only): for each UTC calendar year Y of the rows
(partial first and last years included), train on all rows except the origins from 7 days before
1 January Y to 7 days after 31 December Y, and forecast the origins in Y. No early stopping:
num_iterations = --iterations (required). Used to find the events (find_events.py).

Output folder (outside the repository), --scheme forward:
  <model>/fold_<Y>/model.txt               fold model
  <model>/fold_<Y>/oos_<model>_<Y>.csv     test-year forecasts:
                                           time_utc, horizon_days, label, forecast, et0_past24
  <model>/fold_<Y>/train.conf, train.log, predict.log
  <model>/final/train.conf, train.log
  models/<model>.txt                       final model
  train_summary.csv                        rows per set and best iteration of each fold
--scheme loyo:
  short_loyo/fold_<Y>/model.txt, oos_short_<Y>.csv (same columns), train.conf, train.log,
  predict.log
  short_loyo/loyo_summary.csv              rows per fold
LightGBM: the binary named in the environment variable LIGHTGBM, else lightgbm on PATH.
"""

import argparse
import csv
import os
import re
import shutil
import subprocess
import sys
from datetime import datetime, timedelta
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parents[3]  # training/script -> training -> ai -> platform -> repository
DEFAULT_TEMPLATE = SCRIPT_DIR.parent / "gen" / "train.conf.template"
TIME_FORMAT = "%Y-%m-%d %H:%M"
LABEL = "label"                # label column of make_rows.py (the change of the ET0 sum)
MODELS = {"short": "short.csv", "long": "long.csv"}
FOLD_YEARS = 5
GAP = timedelta(days=7)
STOP_PARTS = 10                # early-stopping set: the last 1/10 of the training rows
SEED = 1
PLACEHOLDER = re.compile(r"@[A-Z]+@")
OOS_COLUMNS = ("time_utc", "horizon_days", "label", "forecast", "et0_past24")
SUMMARY_COLUMNS = ("model", "fold", "fit_from", "fit_to", "fit_rows", "valid_from", "valid_to",
                   "valid_rows", "test_rows", "iterations")
LOYO_DIR = "short_loyo"
LOYO_SUMMARY_COLUMNS = ("fold", "train_rows", "train_from", "train_to", "left_out_from",
                        "left_out_to", "test_rows", "test_from", "test_to", "iterations")


def read_rows(path, needed):
    """A rows file of make_rows.py -> (header, [(origin time, fields)]), sorted by time.
    ASSUMPTION: stable sort, so the horizons of one origin keep their file order."""
    with path.open(newline="", encoding="utf-8") as file:
        reader = csv.reader(file)
        header = next(reader, None)
        if not header:
            sys.exit(f"{path}: empty file")
        absent = [name for name in needed if name not in header]
        if absent:
            sys.exit(f"{path}: columns missing: {absent}")
        time_index = header.index("time_utc")
        rows = []
        for line, fields in enumerate(reader, start=2):
            if len(fields) != len(header):
                sys.exit(f"{path}:{line}: {len(fields)} fields, expected {len(header)}")
            try:
                time = datetime.strptime(fields[time_index], TIME_FORMAT)
            except ValueError:
                sys.exit(f"{path}:{line}: bad time '{fields[time_index]}'")
            rows.append((time, fields))
    if not rows:
        sys.exit(f"{path}: no data rows")
    rows.sort(key=lambda row: row[0])
    return header, rows


def data_years(rows):
    """The UTC calendar years of the origins, sorted."""
    return sorted({time.year for time, _ in rows})


def fold_split(rows, year):
    """(train, test) of the fold that tests year Y: train = origins before 1 January Y minus 7 days,
    test = origins in year Y.
    ASSUMPTION: an origin exactly 7 days before 1 January Y is left out (the gap is the 7 days
    [Y - 7 d, Y)). With it the long labels (up to 7 days ahead) of the training rows end at Y."""
    start = datetime(year, 1, 1)
    train = [row for row in rows if row[0] < start - GAP]
    test = [row for row in rows if row[0].year == year]
    return train, test


def loyo_window(year):
    """[from, to) of the origins left out of the training of the loyo fold Y.
    ASSUMPTION: "7 days after 31 December Y" is counted from the end of 31 December, so the window is
    [1 January Y - 7 d, 1 January Y+1 + 7 d). A training origin after Y then has no 7-day input
    window that overlaps year Y, and one before Y has no label window that reaches into Y."""
    return datetime(year, 1, 1) - GAP, datetime(year + 1, 1, 1) + GAP


def loyo_split(rows, year):
    """(train, test) of the loyo fold Y: test = origins in Y, train = origins outside loyo_window."""
    start, stop = loyo_window(year)
    train = [row for row in rows if row[0] < start or row[0] >= stop]
    test = [row for row in rows if row[0].year == year]
    return train, test


def early_stopping_split(rows):
    """(fit, valid): valid = the last 10 % of the rows by time.
    ASSUMPTION: 10 % = ceil(rows / 10), and the cut is moved back to the start of its origin time,
    so all horizons of one origin are in the same set. No gap between fit and valid."""
    if len(rows) < 2:
        return rows, []
    stop_count = -(-len(rows) // STOP_PARTS)
    cut = rows[len(rows) - stop_count][0]
    return ([row for row in rows if row[0] < cut], [row for row in rows if row[0] >= cut])


def fill_config(template, fields, overrides=None, remove=()):
    """Fill the @NAME@ fields of the template. overrides: {key: value} replaces the value of a
    'key = value' line, or is appended when the key is not in the template. remove: keys whose
    lines are dropped. Stops when a key line still holds an @NAME@ field."""
    overrides = overrides or {}
    for name, value in fields.items():
        template = template.replace(f"@{name}@", str(value))
    lines, seen = [], set()
    for line in template.splitlines():
        key = None
        if "=" in line and not line.lstrip().startswith("#"):
            key = line.split("=", 1)[0].strip()
        if key in remove:
            continue
        if key in overrides:
            line = f"{key} = {overrides[key]}"
            seen.add(key)
        if key is not None and PLACEHOLDER.search(line):
            sys.exit(f"config template: field not filled: {line}")
        lines.append(line)
    lines += [f"{key} = {value}" for key, value in overrides.items() if key not in seen]
    return "\n".join(lines) + "\n"


def tree_count(model_path):
    """Number of trees in a LightGBM text model = its best iteration (regression: one tree per
    iteration). LightGBM removes the trees after the best iteration when early stopping ends the
    training (src/boosting/gbdt.cpp, GBDT::EvalAndCheckEarlyStopping).
    ASSUMPTION: when early stopping does not end the training, the best iteration is the last one."""
    with model_path.open(encoding="utf-8") as file:
        return sum(line.startswith("Tree=") for line in file)


def mean_iteration(iterations):
    """ASSUMPTION: the mean of the fold best iterations, rounded half up, at least 1."""
    return max(1, (2 * sum(iterations) + len(iterations)) // (2 * len(iterations)))


def read_predictions(path, count):
    """LightGBM prediction output: one value per line (regression).
    ASSUMPTION: only the first tab-separated field of a line is read; empty lines are skipped."""
    values = []
    with path.open(encoding="utf-8") as file:
        for line in file:
            if line.strip():
                values.append(float(line.split("\t")[0]))
    if len(values) != count:
        sys.exit(f"{path}: {len(values)} predictions, expected {count}")
    return values


def write_data(path, header, rows):
    """LightGBM data file: the rows without time_utc (label, [horizon_days], inputs; nan stays nan)."""
    keep = [index for index, name in enumerate(header) if name != "time_utc"]
    with path.open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow([header[index] for index in keep])
        for _, fields in rows:
            writer.writerow([fields[index] for index in keep])


def write_oos(path, header, rows, forecasts):
    """Test-year forecasts. ASSUMPTION: horizon_days = 1 for the short model."""
    index = {name: header.index(name) for name in ("time_utc", LABEL, "et0_past24")}
    horizon = header.index("horizon_days") if "horizon_days" in header else None
    with path.open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow(OOS_COLUMNS)
        for (_, fields), forecast in zip(rows, forecasts):
            writer.writerow([fields[index["time_utc"]],
                             "1" if horizon is None else fields[horizon],
                             fields[index[LABEL]], repr(forecast), fields[index["et0_past24"]]])


def find_lightgbm():
    binary = os.environ.get("LIGHTGBM") or shutil.which("lightgbm")
    if not binary or not os.path.isfile(binary) or not os.access(binary, os.X_OK):
        sys.exit("LightGBM binary not found: set LIGHTGBM or put lightgbm on PATH")
    return binary


def run_lightgbm(binary, arguments, log_path):
    with log_path.open("w", encoding="utf-8") as log:
        result = subprocess.run([binary, *arguments], stdout=log, stderr=subprocess.STDOUT,
                                check=False)
    if result.returncode != 0:
        sys.exit(f"LightGBM failed (exit {result.returncode}), see {log_path}")


def span(rows):
    return (rows[0][0].strftime(TIME_FORMAT), rows[-1][0].strftime(TIME_FORMAT)) if rows else ("", "")


def train_model(name, header, rows, folds, out_dir, binary, template, threads, keep_data):
    """Folds, then the final model. Returns the summary rows (dicts of SUMMARY_COLUMNS)."""
    summary, iterations = [], []
    for year in folds:
        fold_dir = out_dir / name / f"fold_{year}"
        fold_dir.mkdir(parents=True, exist_ok=True)
        train, test = fold_split(rows, year)
        fit, valid = early_stopping_split(train)
        if not fit or not valid or not test:
            sys.exit(f"{name} fold {year}: empty set (fit {len(fit)}, valid {len(valid)}, "
                     f"test {len(test)})")
        data = {part: fold_dir / f"{part}.csv" for part in ("fit", "valid", "test")}
        for part, part_rows in (("fit", fit), ("valid", valid), ("test", test)):
            write_data(data[part], header, part_rows)
        model = fold_dir / "model.txt"
        conf = fold_dir / "train.conf"
        conf.write_text(fill_config(template, {"TRAIN": data["fit"], "VALID": data["valid"],
                                               "LABEL": LABEL, "MODEL": model},
                                    {"num_threads": threads, "seed": SEED}), encoding="utf-8")
        run_lightgbm(binary, [f"config={conf}"], fold_dir / "train.log")
        best = tree_count(model)
        if best == 0:
            sys.exit(f"{model}: no trees")
        prediction = fold_dir / "predict.txt"
        run_lightgbm(binary, ["task=predict", f"data={data['test']}", "header=true",
                              f"label_column=name:{LABEL}", f"input_model={model}",
                              f"output_result={prediction}", f"num_threads={threads}"],
                     fold_dir / "predict.log")
        write_oos(fold_dir / f"oos_{name}_{year}.csv", header, test,
                  read_predictions(prediction, len(test)))
        # ASSUMPTION: the data files and the raw prediction file are deleted after the fold (the
        # oos file holds the forecasts) unless --keep-data is given.
        if not keep_data:
            for path in (*data.values(), prediction):
                path.unlink()
        iterations.append(best)
        summary.append(dict(zip(SUMMARY_COLUMNS, (
            name, year, *span(fit), len(fit), *span(valid), len(valid), len(test), best))))
        print(f"{name} fold {year}: fit {len(fit)}, valid {len(valid)}, test {len(test)}, "
              f"best iteration {best}")

    rounds = mean_iteration(iterations)
    final_dir = out_dir / name / "final"
    final_dir.mkdir(parents=True, exist_ok=True)
    models_dir = out_dir / "models"
    models_dir.mkdir(parents=True, exist_ok=True)
    data = final_dir / "all.csv"
    write_data(data, header, rows)
    conf = final_dir / "train.conf"
    conf.write_text(fill_config(template, {"TRAIN": data, "LABEL": LABEL,
                                           "MODEL": models_dir / f"{name}.txt"},
                                {"num_iterations": rounds, "num_threads": threads, "seed": SEED},
                                remove=("valid", "early_stopping_round")), encoding="utf-8")
    run_lightgbm(binary, [f"config={conf}"], final_dir / "train.log")
    if not keep_data:
        data.unlink()
    summary.append(dict(zip(SUMMARY_COLUMNS, (
        name, "final", *span(rows), len(rows), "", "", 0, 0, rounds))))
    print(f"{name} final: rows {len(rows)}, num_iterations {rounds} "
          f"(mean of {', '.join(map(str, iterations))})")
    return summary


def train_loyo(header, rows, out_dir, binary, template, threads, iterations, keep_data):
    """Leave-one-year-out folds of the short model, a fixed number of iterations, no early stopping.
    Returns the summary rows (dicts of LOYO_SUMMARY_COLUMNS)."""
    summary = []
    for year in data_years(rows):
        fold_dir = out_dir / LOYO_DIR / f"fold_{year}"
        fold_dir.mkdir(parents=True, exist_ok=True)
        train, test = loyo_split(rows, year)
        if not train or not test:
            sys.exit(f"loyo fold {year}: empty set (train {len(train)}, test {len(test)})")
        data = {part: fold_dir / f"{part}.csv" for part in ("train", "test")}
        write_data(data["train"], header, train)
        write_data(data["test"], header, test)
        model = fold_dir / "model.txt"
        conf = fold_dir / "train.conf"
        conf.write_text(fill_config(template, {"TRAIN": data["train"], "LABEL": LABEL, "MODEL": model},
                                    {"num_iterations": iterations, "num_threads": threads,
                                     "seed": SEED},
                                    remove=("valid", "early_stopping_round")), encoding="utf-8")
        run_lightgbm(binary, [f"config={conf}"], fold_dir / "train.log")
        prediction = fold_dir / "predict.txt"
        run_lightgbm(binary, ["task=predict", f"data={data['test']}", "header=true",
                              f"label_column=name:{LABEL}", f"input_model={model}",
                              f"output_result={prediction}", f"num_threads={threads}"],
                     fold_dir / "predict.log")
        write_oos(fold_dir / f"oos_short_{year}.csv", header, test,
                  read_predictions(prediction, len(test)))
        # ASSUMPTION: same as the forward folds: data files and raw predictions deleted unless
        # --keep-data.
        if not keep_data:
            for path in (*data.values(), prediction):
                path.unlink()
        start, stop = loyo_window(year)
        summary.append(dict(zip(LOYO_SUMMARY_COLUMNS, (
            year, len(train), *span(train), start.strftime(TIME_FORMAT),
            stop.strftime(TIME_FORMAT), len(test), *span(test), iterations))))
        print(f"short loyo fold {year}: train {len(train)}, test {len(test)}, "
              f"iterations {iterations}")
    return summary


def run_loyo(rows_dir, out_dir, binary, template_path, threads, iterations, keep_data):
    """Loyo folds of the short model; write short_loyo/loyo_summary.csv. Returns the summary rows."""
    if inside_repository(out_dir):
        sys.exit(f"the output folder must be outside the repository: {out_dir}")
    out_dir.mkdir(parents=True, exist_ok=True)
    template = template_path.read_text(encoding="utf-8")
    header, rows = read_rows(rows_dir / MODELS["short"], ("time_utc", LABEL, "et0_past24"))
    if len(data_years(rows)) < 2:
        sys.exit("loyo needs at least 2 years of rows")
    summary = train_loyo(header, rows, out_dir, binary, template, threads, iterations, keep_data)
    # ASSUMPTION: loyo_summary.csv goes into the loyo folder, next to the folds.
    with (out_dir / LOYO_DIR / "loyo_summary.csv").open("w", newline="", encoding="utf-8") as out:
        writer = csv.DictWriter(out, LOYO_SUMMARY_COLUMNS, lineterminator="\n")
        writer.writeheader()
        writer.writerows(summary)
    return summary


def inside_repository(path):
    try:
        path.resolve().relative_to(REPO_ROOT)
    except ValueError:
        return False
    return True


def run(rows_dir, out_dir, binary, template_path, threads, models, keep_data):
    """Train the given models; write train_summary.csv. Returns the summary rows."""
    if inside_repository(out_dir):
        sys.exit(f"the output folder must be outside the repository: {out_dir}")
    out_dir.mkdir(parents=True, exist_ok=True)
    template = template_path.read_text(encoding="utf-8")
    summary = []
    for name in models:
        needed = ("time_utc", LABEL, "et0_past24", *(("horizon_days",) if name == "long" else ()))
        header, rows = read_rows(rows_dir / MODELS[name], needed)
        years = data_years(rows)
        if len(years) <= FOLD_YEARS:
            sys.exit(f"{name}: years {years}, need more than {FOLD_YEARS} for {FOLD_YEARS} folds")
        summary += train_model(name, header, rows, years[-FOLD_YEARS:], out_dir, binary, template,
                               threads, keep_data)
    with (out_dir / "train_summary.csv").open("w", newline="", encoding="utf-8") as out:
        writer = csv.DictWriter(out, SUMMARY_COLUMNS, lineterminator="\n")
        writer.writeheader()
        writer.writerows(summary)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("rows_dir", type=Path,
                        help="folder with short.csv and long.csv written by make_rows.py")
    parser.add_argument("out_dir", type=Path, help="output folder (outside the repository)")
    parser.add_argument("--threads", type=int, default=10,
                        help="LightGBM num_threads (default 10)")
    parser.add_argument("--model", choices=("short", "long", "both"), default="both",
                        help="which model to train (default both; loyo trains the short model only)")
    parser.add_argument("--scheme", choices=("forward", "loyo"), default="forward",
                        help="forward: folds forward by year and the final model (default); "
                             "loyo: leave one year out, short model only")
    parser.add_argument("--iterations", type=int, metavar="N",
                        help="loyo only, required: num_iterations of every loyo fold")
    parser.add_argument("--template", type=Path, default=DEFAULT_TEMPLATE,
                        help="LightGBM config template (default training/gen/train.conf.template)")
    parser.add_argument("--keep-data", action="store_true",
                        help="keep the LightGBM data files and raw predictions of each run")
    args = parser.parse_args()
    if args.threads < 1:
        sys.exit("--threads must be at least 1")
    if args.scheme == "loyo":
        # ASSUMPTION: --model long with loyo is an error; "both" (the default) and "short" train
        # the short model.
        if args.model == "long":
            sys.exit("--scheme loyo trains the short model only")
        if args.iterations is None or args.iterations < 1:
            sys.exit("--scheme loyo needs --iterations N (N >= 1)")
        run_loyo(args.rows_dir, args.out_dir, find_lightgbm(), args.template, args.threads,
                 args.iterations, args.keep_data)
        return
    # ASSUMPTION: --iterations with the forward scheme is an error (the forward folds use early
    # stopping and the final model the mean best iteration).
    if args.iterations is not None:
        sys.exit("--iterations is used with --scheme loyo only")
    models = ("short", "long") if args.model == "both" else (args.model,)
    run(args.rows_dir, args.out_dir, find_lightgbm(), args.template, args.threads, models,
        args.keep_data)


if __name__ == "__main__":
    main()
