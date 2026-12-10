#!/usr/bin/env python3
"""Tests of train.py with made-up rows and a fake lightgbm script (no real training).

Checks the year folds and the 7-day gap, the 10 % early-stopping split, the config filling, reading
the LightGBM prediction output, and one end-to-end run with the fake binary. Everything is written
to a temporary directory outside the repository.
Exit code 1 when a test fails.
"""

import argparse
import ast
import csv
import os
import sys
import tempfile
from datetime import datetime, timedelta
from pathlib import Path

from train import (DEFAULT_TEMPLATE, OOS_COLUMNS, REPO_ROOT, data_years, early_stopping_split,
                   fill_config, fold_split, inside_repository, mean_iteration, read_predictions,
                   run, tree_count)

FAILED = []
TIME_FORMAT = "%Y-%m-%d %H:%M"

# Fake LightGBM CLI. Training: writes a model whose tree count is 5, 6, 7, ... for successive runs
# with a validation set (a counter in FAKE_LIGHTGBM_STATE) and num_iterations without one; logs
# each config. Prediction: writes 0.25 for each data row and logs the arguments.
FAKE_LIGHTGBM = '''
import os
import sys
from pathlib import Path

args = dict(item.split("=", 1) for item in sys.argv[1:])
state = Path(os.environ["FAKE_LIGHTGBM_STATE"])
if "config" in args:
    conf = {}
    for line in Path(args["config"]).read_text().splitlines():
        if "=" in line and not line.lstrip().startswith("#"):
            key, value = line.split("=", 1)
            conf[key.strip()] = value.strip()
    counter = state / "count"
    count = int(counter.read_text()) if counter.exists() else 0
    if "valid" in conf:
        trees = 5 + count
        counter.write_text(str(count + 1))
    else:
        trees = int(conf["num_iterations"])
    with (state / "configs.log").open("a") as log:
        log.write(repr(conf) + "\\n")
    Path(conf["output_model"]).write_text(
        "tree\\nversion=v4\\n" + "".join(f"Tree={k}\\nnum_leaves=2\\n" for k in range(trees)))
elif args.get("task") == "predict":
    rows = len(Path(args["data"]).read_text().splitlines()) - 1
    Path(args["output_result"]).write_text("0.25\\n" * rows)
    with (state / "predict.log").open("a") as log:
        log.write(repr(args) + "\\n")
else:
    sys.exit(2)
'''


def check(name, got, expected):
    ok = got == expected
    if not ok:
        FAILED.append(name)
    print(f"{name:60} {str(got)[:40]:>40}  expected {str(expected)[:30]:>30}  "
          f"{'ok' if ok else 'FAIL'}")


def stops(function, *args):
    try:
        function(*args)
    except SystemExit:
        return True
    return False


def times(first, last, step_hours):
    time, end, result = datetime.strptime(first, TIME_FORMAT), datetime.strptime(last, TIME_FORMAT), []
    while time <= end:
        result.append(time)
        time += timedelta(hours=step_hours)
    return result


def rows_of(origin_times, horizons=None):
    """(time, fields) rows; fields = time_utc, label, [horizon_days] (values unused here)."""
    rows = []
    for time in origin_times:
        for horizon in horizons or (None,):
            fields = [time.strftime(TIME_FORMAT), "0.1"]
            rows.append((time, fields if horizon is None else fields + [str(horizon)]))
    return rows


def parse_config(text):
    conf = {}
    for line in text.splitlines():
        if "=" in line and not line.lstrip().startswith("#"):
            key, value = line.split("=", 1)
            conf[key.strip()] = value.strip()
    return conf


def test_folds():
    rows = rows_of(times("2015-01-01 00:00", "2024-06-30 12:00", 12))
    years = data_years(rows)
    check("years: 2015..2024, partial last year counts", years, list(range(2015, 2025)))
    check("folds: last 5 years", years[-5:], [2020, 2021, 2022, 2023, 2024])
    train, test = fold_split(rows, 2020)
    train_times = {time for time, _ in train}
    check("gap: 2019-12-24 12:00 in train", datetime(2019, 12, 24, 12) in train_times, True)
    check("gap: 2019-12-25 00:00 (Y - 7 d) left out", datetime(2019, 12, 25) in train_times, False)
    check("gap: last train origin", max(train_times), datetime(2019, 12, 24, 12))
    check("gap: first train origin", min(train_times), datetime(2015, 1, 1))
    check("test: only year 2020", {time.year for time, _ in test}, {2020})
    check("test: whole year 2020 (2 a day)", len(test), 2 * 366)
    check("test: first origin", test[0][0], datetime(2020, 1, 1))
    train, test = fold_split(rows, 2024)
    check("partial year 2024: test rows to 30 June", len(test), 2 * 182)
    check("fold 2024: train includes 2023", max(time for time, _ in train), datetime(2023, 12, 24, 12))


def test_early_stopping_split():
    for count, expected in ((20, 2), (21, 3), (10, 1), (9, 1)):
        fit, valid = early_stopping_split(rows_of(times("2020-01-01 00:00", "2030-01-01 00:00", 1)[:count]))
        check(f"split {count} rows: valid = ceil(10 %)", len(valid), expected)
        check(f"split {count} rows: fit before valid", fit[-1][0] < valid[0][0], True)
    # 11 origins x 3 horizons = 33 rows: 4 rows would cut origin 9; the whole origin goes to valid.
    rows = rows_of(times("2020-01-01 00:00", "2020-01-01 10:00", 1), horizons=(1, 2, 3))
    fit, valid = early_stopping_split(rows)
    check("split by origin: valid rows", len(valid), 6)
    check("split by origin: valid origins", sorted({time.hour for time, _ in valid}), [9, 10])
    check("split by origin: fit rows", len(fit), 27)


def test_fill_config():
    template = ("# fields @LIKE@ this in a comment are fine\n"
                "task = train\ndata = @TRAIN@\nvalid = @VALID@\nlabel_column = name:@LABEL@\n"
                "output_model = @MODEL@\nnum_threads = 10\nnum_iterations = 500\n"
                "early_stopping_round = 50\n")
    fields = {"TRAIN": "/w/fit.csv", "VALID": "/w/valid.csv", "LABEL": "label", "MODEL": "/w/m.txt"}
    conf = parse_config(fill_config(template, fields, {"num_threads": 3, "seed": 1}))
    check("fold config: data", conf["data"], "/w/fit.csv")
    check("fold config: valid", conf["valid"], "/w/valid.csv")
    check("fold config: label_column", conf["label_column"], "name:label")
    check("fold config: output_model", conf["output_model"], "/w/m.txt")
    check("fold config: num_threads replaced", conf["num_threads"], "3")
    check("fold config: seed appended", conf["seed"], "1")
    check("fold config: num_iterations as in template", conf["num_iterations"], "500")
    check("fold config: early_stopping_round as in template", conf["early_stopping_round"], "50")

    final = parse_config(fill_config(template, {"TRAIN": "/w/all.csv", "LABEL": "label",
                                                "MODEL": "/w/final.txt"},
                                     {"num_iterations": 7, "num_threads": 3, "seed": 1},
                                     remove=("valid", "early_stopping_round")))
    check("final config: no valid", "valid" in final, False)
    check("final config: no early_stopping_round", "early_stopping_round" in final, False)
    check("final config: num_iterations", final["num_iterations"], "7")
    check("final config: data", final["data"], "/w/all.csv")
    check("unfilled field stops", stops(fill_config, template, {"TRAIN": "x"}), True)

    real = DEFAULT_TEMPLATE.read_text(encoding="utf-8")
    conf = parse_config(fill_config(real, fields, {"num_threads": 3, "seed": 1}))
    check("real template: no field left", any("@" in value for value in conf.values()), False)
    check("real template: label_column", conf.get("label_column"), "name:label")
    check("real template: early_stopping_round kept", "early_stopping_round" in conf, True)
    final = parse_config(fill_config(real, {"TRAIN": "x", "LABEL": "label", "MODEL": "m"},
                                     {"num_iterations": 7}, remove=("valid", "early_stopping_round")))
    check("real template final: no valid, no early stopping",
          ("valid" in final, "early_stopping_round" in final), (False, False))


def test_lightgbm_output(folder):
    predictions = folder / "predict.txt"
    predictions.write_text("0.5\n-1.25e-03\n\n2\n", encoding="utf-8")
    check("predictions: values", read_predictions(predictions, 3), [0.5, -0.00125, 2.0])
    check("predictions: wrong count stops", stops(read_predictions, predictions, 4), True)
    predictions.write_text("1.5\t0.2\n", encoding="utf-8")
    check("predictions: first field of a tab line", read_predictions(predictions, 1), [1.5])

    model = folder / "model.txt"
    model.write_text("tree\nversion=v4\nTree=0\nnum_leaves=2\nTree=1\nTree=2\nend of trees\n",
                     encoding="utf-8")
    check("model: tree count", tree_count(model), 3)
    check("mean iteration 5..9", mean_iteration([5, 6, 7, 8, 9]), 7)
    check("mean iteration 1.5 rounds half up", mean_iteration([1, 2]), 2)
    check("mean iteration 1.33", mean_iteration([1, 1, 2]), 1)
    check("output inside the repository refused", inside_repository(REPO_ROOT / "x"), True)
    check("output in a temporary folder allowed", inside_repository(folder), False)


def write_rows(path, header, rows):
    with path.open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow(header)
        writer.writerows(rows)


def read_csv(path):
    with path.open(newline="", encoding="utf-8") as file:
        return list(csv.DictReader(file))


def test_end_to_end(folder):
    fake = folder / "bin" / "lightgbm"
    fake.parent.mkdir()
    fake.write_text(f"#!{sys.executable}\n{FAKE_LIGHTGBM}", encoding="utf-8")
    fake.chmod(0o755)
    state = folder / "state"
    state.mkdir()
    os.environ["FAKE_LIGHTGBM_STATE"] = str(state)

    rows_dir = folder / "rows"
    rows_dir.mkdir()
    origins = times("2015-01-01 00:00", "2021-06-30 18:00", 6)
    short = [[time.strftime(TIME_FORMAT), "0.1", "4.0", "nan" if k % 5 == 0 else "20.5"]
             for k, time in enumerate(origins)]
    write_rows(rows_dir / "short.csv", ("time_utc", "label", "et0_past24", "temp_mean24"), short)
    long_rows = [[time.strftime(TIME_FORMAT), "0.2", str(days), "4.0", "20.5"]
                 for time in origins for days in (1, 2)]
    write_rows(rows_dir / "long.csv",
               ("time_utc", "label", "horizon_days", "et0_past24", "temp_mean24"), long_rows)

    out = folder / "out"
    summary = run(rows_dir, out, str(fake), DEFAULT_TEMPLATE, 3, ("short", "long"), False)
    folds = [row for row in summary if row["fold"] != "final"]
    check("folds: short years", [row["fold"] for row in folds if row["model"] == "short"],
          [2017, 2018, 2019, 2020, 2021])
    check("folds: short best iterations", [row["iterations"] for row in folds
                                          if row["model"] == "short"], [5, 6, 7, 8, 9])
    check("folds: long best iterations", [row["iterations"] for row in folds
                                         if row["model"] == "long"], [10, 11, 12, 13, 14])
    check("final short: num_iterations = mean 7", tree_count(out / "models" / "short.txt"), 7)
    check("final long: num_iterations = mean 12", tree_count(out / "models" / "long.txt"), 12)
    check("summary file rows", len(read_csv(out / "train_summary.csv")), 12)

    fold_dir = out / "short" / "fold_2021"
    oos = read_csv(fold_dir / "oos_short_2021.csv")
    check("oos short: columns", list(oos[0]), list(OOS_COLUMNS))
    check("oos short: rows of 2021 (181 days, 4 a day)", len(oos), 181 * 4)
    check("oos short: first time", oos[0]["time_utc"], "2021-01-01 00:00")
    check("oos short: horizon 1, forecast, et0_past24",
          (oos[0]["horizon_days"], oos[0]["forecast"], oos[0]["et0_past24"]), ("1", "0.25", "4.0"))
    check("fold model kept", (fold_dir / "model.txt").exists(), True)
    check("fold data deleted", (fold_dir / "fit.csv").exists(), False)
    oos = read_csv(out / "long" / "fold_2020" / "oos_long_2020.csv")
    check("oos long: horizons", sorted({row["horizon_days"] for row in oos}), ["1", "2"])
    check("oos long: rows of 2020", len(oos), 366 * 4 * 2)

    configs = [ast.literal_eval(line) for line in
               (state / "configs.log").read_text(encoding="utf-8").splitlines()]
    folds_conf = [conf for conf in configs if "valid" in conf]
    finals = [conf for conf in configs if "valid" not in conf]
    check("configs: 10 fold runs, 2 final runs", (len(folds_conf), len(finals)), (10, 2))
    check("configs: seed 1, num_threads 3",
          {(conf.get("seed"), conf.get("num_threads")) for conf in configs}, {("1", "3")})
    check("configs: folds keep early stopping",
          all("early_stopping_round" in conf for conf in folds_conf), True)
    check("configs: final without early stopping",
          any("early_stopping_round" in conf for conf in finals), False)
    check("configs: final num_iterations", [conf["num_iterations"] for conf in finals], ["7", "12"])
    predicts = [ast.literal_eval(line) for line in
                (state / "predict.log").read_text(encoding="utf-8").splitlines()]
    check("predict: label column and header",
          {(args["label_column"], args["header"]) for args in predicts}, {("name:label", "true")})

    # Fit set of fold 2017 (fake run 1 of short): train before 2016-12-25, its last 10 % is valid.
    first = parse_config((out / "short" / "fold_2017" / "train.conf").read_text(encoding="utf-8"))
    check("fold 2017 config: fit file", Path(first["data"]).name, "fit.csv")

    state_keep = folder / "state_keep"
    state_keep.mkdir()
    os.environ["FAKE_LIGHTGBM_STATE"] = str(state_keep)
    run(rows_dir, folder / "out_keep", str(fake), DEFAULT_TEMPLATE, 3, ("short",), True)
    fit = folder / "out_keep" / "short" / "fold_2017" / "fit.csv"
    check("keep data: fit file kept", fit.exists(), True)
    header = fit.read_text(encoding="utf-8").splitlines()[0]
    check("data file: no time_utc column", header, "label,et0_past24,temp_mean24")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.parse_args()
    test_folds()
    test_early_stopping_split()
    test_fill_config()
    with tempfile.TemporaryDirectory() as folder:
        test_lightgbm_output(Path(folder))
        test_end_to_end(Path(folder))
    print(f"train tests: {'FAIL, ' + ', '.join(FAILED) if FAILED else 'ok'}")
    sys.exit(1 if FAILED else 0)


if __name__ == "__main__":
    main()
