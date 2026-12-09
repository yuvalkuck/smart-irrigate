#!/usr/bin/env python3
"""Tests of et0_hourly.py.

Test 1: FAO-56 Example 19 (hourly Penman-Monteith) with the example's own values. Every value must
match the published one within its printed rounding.
Test 2: fixed, made-up hours (not IMS data) through our method. With --write the inputs, intermediate
values and results are written to the vectors file; without it the file is compared with a new run.
The C++ code on the device must reproduce the vectors file.
Exit code 1 when a test fails.
"""

import argparse
import csv
import math
import sys
from datetime import datetime, timedelta
from pathlib import Path

from et0_hourly import NEEDED, RESULT_KEYS, hourly_et0, station_series
from ims_merge import LATITUDE_DEG, LONGITUDE_DEG

# FAO-56 Example 19: N'Diaye, Senegal, 16°13'N, 16°15'W, 8 m, 1 October.
EXAMPLE_19 = {"lat_rad": math.radians(16 + 13 / 60), "day": 274, "lz": 15.0, "lm": 16.25,
              "z_elev": 8.0, "gamma": 0.0673}
EXAMPLE_19_HOURS = (
    ("02-03 h",
     {"temp_c": 28.0, "rh_pct": 90.0, "u2": 1.9, "rs": 0.0, "t_mid": 2.5, "daytime": False,
      "night_ratio": 0.8},
     {"delta": "0.220", "gamma": "0.0673", "es": "3.780", "ea": "3.402", "phi": "0.2830",
      "dr": "1.0001", "decl": "-0.0753", "b": "3.3315", "sc": "0.1889", "lz": "15", "lm": "16.25",
      "t_mid": "2.5", "omega": "-2.46", "ra": "0", "rso": "0", "rns": "0", "sigma_t4": "1.681",
      "humidity_term": "0.082", "rs_rso": "0.8", "cloud_term": "0.730", "rnl": "0.100",
      "rn": "-0.100", "g": "-0.050", "et0": "0.00"}),
    ("14-15 h",
     {"temp_c": 38.0, "rh_pct": 52.0, "u2": 3.3, "rs": 2.450, "t_mid": 14.5, "daytime": True,
      "night_ratio": None},
     {"delta": "0.358", "gamma": "0.0673", "es": "6.625", "ea": "3.445", "phi": "0.2830",
      "dr": "1.0001", "decl": "-0.0753", "b": "3.3315", "sc": "0.1889", "lz": "15", "lm": "16.25",
      "t_mid": "14.5", "omega": "0.682", "omega1": "0.551", "omega2": "0.813", "ra": "3.543",
      "rso": "2.658", "rns": "1.887", "sigma_t4": "1.915", "humidity_term": "0.080",
      "rs_rso": "0.922", "cloud_term": "0.894", "rnl": "0.137", "rn": "1.749", "g": "0.175",
      "et0": "0.63"}),
)

# Test 2: made-up hours, Beit Dagan location (ims_merge.py). Not IMS data. Each block is a run of
# consecutive UTC hours: (block, first hour, wind height m, rows of T °C, RH %, wind m/s, P hPa, Rg W/m²).
VECTOR_BLOCKS = (
    # Summer night to morning: the hours before the first daytime hour are missing.
    ("summer_morning", "2021-07-15 00:00", 10.0, (
        (24.6, 84.0, 1.2, 1005.8, 0.0),
        (24.1, 86.0, 1.0, 1005.6, 0.0),
        (23.8, 88.0, 0.9, 1005.7, 3.0),
        (24.9, 82.0, 1.1, 1006.0, 120.0),
        (26.7, 74.0, 1.6, 1006.2, 330.0),
        (28.4, 66.0, 2.4, 1006.3, 520.0))),
    # Summer afternoon to night: the night hours take Rs/Rso of the last daytime hour.
    ("summer_evening", "2021-07-15 14:00", 10.0, (
        (30.2, 58.0, 4.8, 1004.9, 780.0),
        (29.6, 61.0, 4.5, 1004.8, 560.0),
        (28.7, 65.0, 3.9, 1004.9, 250.0),
        (27.5, 70.0, 3.1, 1005.1, 15.0),
        (26.6, 75.0, 2.3, 1005.4, 0.0),
        (26.0, 78.0, 1.8, 1005.6, 0.0))),
    # Winter day.
    ("winter_day", "2021-01-15 09:00", 10.0, (
        (16.8, 62.0, 3.2, 1016.4, 520.0),
        (17.5, 58.0, 3.6, 1016.0, 560.0))),
    # Hot, dry east wind (hamsin-like) hour, with a different wind height.
    ("hot_dry", "2021-05-10 11:00", 2.0, (
        (41.0, 8.0, 6.5, 1001.2, 910.0),)),
)
VECTOR_COLUMNS = ("block", "time_utc", "wind_height_m", "latitude_deg", "longitude_deg", *NEEDED,
                  "daytime", *RESULT_KEYS)


def test_example_19():
    failed = 0
    for name, inputs, expected in EXAMPLE_19_HOURS:
        values = hourly_et0(**inputs, **{k: EXAMPLE_19[k] for k in
                                         ("gamma", "lat_rad", "day", "lz", "lm", "z_elev")})
        for key, published in expected.items():
            decimals = len(published.split(".")[1]) if "." in published else 0
            tolerance = 0.5 * 10 ** -decimals + 1e-9
            value = values.get(key)
            ok = value is not None and abs(value - float(published)) <= tolerance
            failed += not ok
            shown = "None" if value is None else f"{value:.6f}"
            print(f"test 1 {name} {key:14} {shown:>12}  published {published:>8}  "
                  f"{'ok' if ok else 'FAIL'}")
    return failed


def vector_rows():
    rows = []
    for block, first, height, data in VECTOR_BLOCKS:
        start = datetime.strptime(first, "%Y-%m-%d %H:%M")
        hours = [(start + timedelta(hours=i), dict(zip(NEEDED, row))) for i, row in enumerate(data)]
        means_of = dict(hours)
        for hour_start, daytime, values, _ in station_series(hours, height):
            values = values or {}
            means = means_of[hour_start]
            rows.append([block, hour_start.strftime("%Y-%m-%d %H:%M"), repr(height),
                         repr(LATITUDE_DEG), repr(LONGITUDE_DEG),
                         *(repr(means[name]) for name in NEEDED), str(int(daytime)),
                         *("" if values.get(key) is None else repr(values[key])
                           for key in RESULT_KEYS)])
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("vectors", type=Path,
                        help="test vectors, CSV layout with | as separator (training/gen/et0_test_vectors.psv)")
    parser.add_argument("--write", action="store_true",
                        help="write the vectors file instead of comparing with it")
    args = parser.parse_args()

    failed = test_example_19()
    print(f"test 1: {'FAIL, ' + str(failed) + ' values' if failed else 'ok'}")

    rows = vector_rows()
    if args.write:
        with args.vectors.open("w", newline="", encoding="utf-8") as out:
            writer = csv.writer(out, delimiter="|")
            writer.writerow(VECTOR_COLUMNS)
            writer.writerows(rows)
        print(f"test 2: {len(rows)} rows written to {args.vectors}")
    else:
        with args.vectors.open(newline="", encoding="utf-8") as file:
            stored = list(csv.reader(file, delimiter="|"))
        if stored[:1] != [list(VECTOR_COLUMNS)] or stored[1:] != rows:
            print("test 2: FAIL, the vectors file differs from a new run")
            failed += 1
        else:
            print(f"test 2: ok, {len(rows)} rows")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
