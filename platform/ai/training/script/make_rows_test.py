#!/usr/bin/env python3
"""Tests of make_rows.py with made-up hourly series (not IMS data).

No file of the repository is read or written; the file-reading tests use a temporary directory.
Exit code 1 when a test fails.
"""

import argparse
import math
import sys
import tempfile
from datetime import datetime, timedelta
from pathlib import Path

from make_rows import (INPUTS, LONG_HORIZONS, PAST_HOURS, WEEK_HOURS, Missing, Series, dew_point,
                       filled_et0, inputs_at, make_rows, read_hourly, read_wind)

START = datetime(2021, 1, 1)
HOURS = 400           # enough for the 7-day past and the 7-day long horizon at origin WEEK_HOURS
ORIGIN = WEEK_HOURS   # first origin: 2021-01-08 00:00
TIME = "2021-01-08 00:00"
FAILED = []


def check(name, got, expected, tolerance=1e-9):
    if expected is None or got is None:
        ok = got is expected
    elif isinstance(expected, bool) or isinstance(expected, str):
        ok = got == expected
    else:
        ok = abs(got - expected) <= tolerance
    if not ok:
        FAILED.append(name)
    print(f"{name:52} {got!r:>24}  expected {expected!r:>12}  {'ok' if ok else 'FAIL'}")


def wind_sums(direction_deg, speed=3.0, rows=6):
    """Hourly wind sums of `rows` 10-minute rows with the same direction and speed."""
    angle = math.radians(direction_deg)
    return (rows * speed * math.sin(angle), rows * speed * math.cos(angle), rows * speed)


def series_of(hours=HOURS, start=START, **columns):
    """Constant made-up series; a column given as a list replaces the constant."""
    base = {"temp": 20.0, "rh": 50.0, "u2": 2.0, "pressure": 1010.0, "rad": 100.0, "et0": 0.2,
            "wind": wind_sums(90)}
    base.update(columns)
    values = {name: list(value) if isinstance(value, list) else [value] * hours
              for name, value in base.items()}
    return Series(times=[start + timedelta(hours=k) for k in range(hours)], **values)


def replaced(value, hours, changes):
    """[value] * hours with {index: new value} applied."""
    values = [value] * hours
    for index, new in changes.items():
        values[index] = new
    return values


def missing_of(series, i):
    """The Missing message of inputs_at, or None when the inputs are complete."""
    try:
        inputs_at(series, i)
    except Missing as missing:
        return str(missing)
    return None


def rows_at(rows, time):
    return [row for row in rows if row["time_utc"] == time]


def test_dew_point():
    # Magnus-formula tables: Td(20 °C, 50 %) = 9.3 °C, Td(25 °C, 50 %) = 13.9 °C.
    check("dew point 20 °C 50 %", dew_point(20.0, 50.0), 9.3, 0.05)
    check("dew point 25 °C 50 %", dew_point(25.0, 50.0), 13.9, 0.05)
    check("dew point 20 °C 100 % = T", dew_point(20.0, 100.0), 20.0)


def test_constant():
    series = series_of()
    inputs = inputs_at(series, ORIGIN)
    expected = {"et0_past24": 4.8, "temp_mean24": 20.0, "temp_min24": 20.0, "temp_max24": 20.0,
                "rh_mean24": 50.0, "rh_min24": 50.0, "rh_max24": 50.0, "u2_mean24": 2.0,
                "rad_sum24_mj": 24 * 100 * 0.0036, "pressure_change3": 0.0,
                "pressure_change12": 0.0, "pressure_change24": 0.0,
                "dpd_change6": 0.0, "wind_sin3": 1.0, "wind_cos3": 0.0, "east_wind_hours24": 24.0,
                "temp_mean7d": 20.0, "et0_daily_mean7d": 4.8, "hour_sin": 0.0, "hour_cos": 1.0,
                "doy_sin": math.sin(2 * math.pi * 7 / 365), "doy_cos": math.cos(2 * math.pi * 7 / 365)}
    for name, value in expected.items():
        check(f"constant: {name}", inputs[name], value)
    check("constant: dpd_now", inputs["dpd_now"], 20.0 - 9.3, 0.05)
    check("constant: inputs in INPUTS order", list(inputs) == list(INPUTS), True)

    short, long_rows, dropped_short, dropped_long = make_rows(series)
    check("constant: short rows, one per origin", len(short), HOURS - PAST_HOURS - WEEK_HOURS + 1)
    check("constant: short label 0", max(abs(row["label"]) for row in short), 0.0)
    check("constant: long label 0", max(abs(row["label"]) for row in long_rows), 0.0)
    check("constant: long rows at 00:00", [row["horizon_days"] for row in rows_at(long_rows, TIME)]
          == list(LONG_HORIZONS), True)
    check("constant: no long rows at 01:00", len(rows_at(long_rows, "2021-01-08 01:00")), 0)
    check("constant: long rows at 03:00", len(rows_at(long_rows, "2021-01-08 03:00")), 7)
    check("constant: nothing dropped", sum(dropped_short.values()) + sum(dropped_long.values()), 0)


def test_change_label():
    # Past 24 h 0.1 mm/h, next 24 h 0.3, the 24 h after 0.5.
    et0 = replaced(0.1, HOURS, {ORIGIN + k: 0.3 for k in range(24)})
    et0 = [0.5 if ORIGIN + 24 <= k < ORIGIN + 48 else value for k, value in enumerate(et0)]
    short, long_rows, _, _ = make_rows(series_of(et0=et0))
    row = rows_at(short, TIME)[0]
    check("change: et0_past24", row["et0_past24"], 2.4)
    check("change: short label = 7.2 - 2.4", row["label"], 4.8)
    by_days = {row["horizon_days"]: row["label"] for row in rows_at(long_rows, TIME)}
    check("change: long H=1 label = 7.2 - 2.4", by_days[1], 4.8)
    check("change: long H=2 label = 7.2 + 12 - 2*2.4", by_days[2], 14.4)
    check("change: long H=3 label = 7.2 + 12 + 2.4 - 3*2.4", by_days[3], 14.4)


def test_et0_fill():
    et0 = [float(k) for k in range(72)]
    et0[30] = None                 # day before (6) present
    et0[10] = None                 # no day before; day after (34) present
    et0[50] = et0[26] = None       # 50: day before (26) missing, no day after: stays missing
    filled = filled_et0(et0)
    check("fill: from the day before", filled[30], 6.0)
    check("fill: from the day after", filled[10], 34.0)
    check("fill: 26 from the day before", filled[26], 2.0)
    check("fill: filled value not used to fill (50 stays missing)", filled[50], None)
    check("fill: original list unchanged", et0[30], None)

    # Past window: hour i-1 missing, filled from i-25 (0.5).
    before = replaced(0.2, HOURS, {ORIGIN - 1: None, ORIGIN - 25: 0.5})
    check("fill: et0_past24 from the day before",
          inputs_at(series_of(et0=before), ORIGIN)["et0_past24"], 23 * 0.2 + 0.5)
    after = replaced(0.2, HOURS, {ORIGIN - 1: None, ORIGIN - 25: None, ORIGIN + 23: 0.7})
    check("fill: et0_past24 from the day after",
          inputs_at(series_of(et0=after), ORIGIN)["et0_past24"], 23 * 0.2 + 0.7)


def unfillable(hours, value, indexes):
    """[value] * hours with each index and its day before and day after missing."""
    return replaced(value, hours, {k + shift: None for k in indexes for shift in (-24, 0, 24)})


def test_missing():
    # After the fill an ET0 window must have no missing hour.
    one = unfillable(HOURS, 0.2, (ORIGIN - 1,))
    check("et0 past: 1 of 24 unfillable: dropped", missing_of(series_of(et0=one), ORIGIN),
          "et0 past 24 h")
    short, long_rows, dropped_short, dropped_long = make_rows(series_of(et0=one))
    check("et0 past: 1 unfillable: no short row", len(rows_at(short, TIME)), 0)
    check("et0 past: 1 unfillable: no long rows", len(rows_at(long_rows, TIME)), 0)
    check("et0 past: 1 unfillable: short counted", dropped_short["et0 past 24 h"] >= 1, True)
    check("et0 past: 1 unfillable: long H=7 counted", dropped_long[(7, "et0 past 24 h")] >= 1, True)

    # Hour i+30 unfillable: its day before (i+6) is filled from i-18, its day after (i+54) from
    # i+78. It is in every long window but not in the short one.
    future = unfillable(HOURS, 0.2, (ORIGIN + 30,))
    short, long_rows, dropped_short, dropped_long = make_rows(series_of(et0=future))
    check("et0 next: hour 30 unfillable: short row kept", len(rows_at(short, TIME)), 1)
    check("et0 next: hour 30 unfillable: long H=1 kept",
          [row["horizon_days"] for row in rows_at(long_rows, TIME)] == [1], True)
    for days in range(2, 8):
        check(f"et0 next: hour 30 unfillable: long H={days} counted",
              dropped_long[(days, f"et0 next {24 * days} h")] >= 1, True)
    future = unfillable(HOURS, 0.2, (ORIGIN + 5,))
    short, _, dropped_short, _ = make_rows(series_of(et0=future))
    check("et0 next: 1 of 24 unfillable: no short row", len(rows_at(short, TIME)), 0)
    check("et0 next: 1 of 24 unfillable: counted", dropped_short["et0 next 24 h"] >= 1, True)

    # Other inputs: more than 10 % missing gives nan and the row is kept.
    week = series_of(temp=replaced(20.0, HOURS, {k: None for k in range(17)}))
    check("temp 17 of 168 missing: row kept", missing_of(week, ORIGIN), None)
    check("temp 17 of 168 missing: temp_mean7d nan", inputs_at(week, ORIGIN)["temp_mean7d"], None)
    week = series_of(temp=replaced(20.0, HOURS, {k: None for k in range(16)}))
    check("temp 16 of 168 missing: temp_mean7d", inputs_at(week, ORIGIN)["temp_mean7d"], 20.0)

    day = series_of(temp=replaced(20.0, HOURS, {ORIGIN - k: None for k in (2, 3, 4)}))
    inputs = inputs_at(day, ORIGIN)
    for name in ("temp_mean24", "temp_min24", "temp_max24"):
        check(f"temp 3 of 24 missing: {name} nan", inputs[name], None)
    check("temp 3 of 24 missing: dpd_now kept", inputs["dpd_now"] is not None, True)

    rad = series_of(rad=replaced(100.0, HOURS, {ORIGIN - 1: None, ORIGIN - 2: None}))
    check("radiation 2 of 24 missing: sum scaled",
          inputs_at(rad, ORIGIN)["rad_sum24_mj"], 24 * 100 * 0.0036)
    rad = series_of(rad=replaced(100.0, HOURS, {ORIGIN - k: None for k in (1, 2, 3)}))
    check("radiation 3 of 24 missing: nan", inputs_at(rad, ORIGIN)["rad_sum24_mj"], None)

    # Hour 48 unfillable (its day before 24 is filled from 0, its day after 72 from 96):
    # exactly 1 of 168 missing, outside the past 24 h.
    week_et0 = series_of(et0=unfillable(HOURS, 0.2, (48,)))
    check("et0 1 of 168 unfillable: row kept", missing_of(week_et0, ORIGIN), None)
    check("et0 1 of 168 unfillable: et0_daily_mean7d nan",
          inputs_at(week_et0, ORIGIN)["et0_daily_mean7d"], None)
    week_et0 = series_of(et0=replaced(0.2, HOURS, {48: None}))
    check("et0 1 of 168 filled: et0_daily_mean7d",
          inputs_at(week_et0, ORIGIN)["et0_daily_mean7d"], 4.8)

    wind = series_of(wind=replaced(wind_sums(90), HOURS, {ORIGIN - 1: None}))
    inputs = inputs_at(wind, ORIGIN)
    check("wind 1 of 3 missing: row kept", missing_of(wind, ORIGIN), None)
    check("wind 1 of 3 missing: wind_sin3 nan", inputs["wind_sin3"], None)
    check("wind 1 of 3 missing: wind_cos3 nan", inputs["wind_cos3"], None)
    check("wind 1 of 24 missing: east hours scaled", inputs["east_wind_hours24"], 24.0)

    point = series_of(temp=replaced(20.0, HOURS, {ORIGIN - 1: None}),
                      pressure=replaced(1010.0, HOURS, {ORIGIN - 4: None}))
    inputs = inputs_at(point, ORIGIN)
    check("missing T now: dpd_now nan", inputs["dpd_now"], None)
    check("missing T now: dpd_change6 nan", inputs["dpd_change6"], None)
    check("missing P 3 h ago: pressure_change3 nan", inputs["pressure_change3"], None)
    check("missing P 3 h ago: pressure_change12 kept", inputs["pressure_change12"], 0.0)


def test_pressure_and_dew_point_change():
    pressure = [1000.0 + k for k in range(HOURS)]
    temp = replaced(20.0, HOURS, {ORIGIN - 1: 25.0})
    inputs = inputs_at(series_of(pressure=pressure, temp=temp), ORIGIN)
    for lag in (3, 12, 24):
        check(f"rising 1 hPa/h: pressure_change{lag}", inputs[f"pressure_change{lag}"], float(lag))
    expected = (25.0 - dew_point(25.0, 50.0)) - (20.0 - dew_point(20.0, 50.0))
    check("dpd_change6 = DPD(25 °C) - DPD(20 °C)", inputs["dpd_change6"], expected)


def test_wind():
    check("north wind: sin", inputs_at(series_of(wind=wind_sums(0)), ORIGIN)["wind_sin3"], 0.0)
    check("north wind: cos", inputs_at(series_of(wind=wind_sums(0)), ORIGIN)["wind_cos3"], 1.0)
    for direction, east in ((44, 0.0), (46, 24.0), (134, 24.0), (136, 0.0), (270, 0.0)):
        inputs = inputs_at(series_of(wind=wind_sums(direction)), ORIGIN)
        check(f"wind from {direction}°: east_wind_hours24", inputs["east_wind_hours24"], east)
    check("calm: east hours", inputs_at(series_of(wind=(0.0, 0.0, 0.0)), ORIGIN)["east_wind_hours24"],
          0.0)
    check("calm: sin", inputs_at(series_of(wind=(0.0, 0.0, 0.0)), ORIGIN)["wind_sin3"], 0.0)

    half = [wind_sums(90) if k % 2 else wind_sums(270) for k in range(HOURS)]
    check("half east, half west: 12 east hours",
          inputs_at(series_of(wind=half), ORIGIN)["east_wind_hours24"], 12.0)
    # Last 3 h: two hours from the east, the last from the north, same speed.
    mixed = replaced(wind_sums(90), HOURS, {ORIGIN - 1: wind_sums(0)})
    inputs = inputs_at(series_of(wind=mixed), ORIGIN)
    check("2 h east + 1 h north: wind_sin3", inputs["wind_sin3"], 2 / 3)
    check("2 h east + 1 h north: wind_cos3", inputs["wind_cos3"], 1 / 3)
    # Speed weighting: the last hour three times as fast.
    weighted = replaced(wind_sums(90, 1.0), HOURS, {ORIGIN - 1: wind_sums(0, 3.0)})
    check("speed-weighted: wind_cos3 = 3/5",
          inputs_at(series_of(wind=weighted), ORIGIN)["wind_cos3"], 3 / 5)


def test_time_inputs():
    inputs = inputs_at(series_of(), ORIGIN + 6)
    check("06:00: hour_sin", inputs["hour_sin"], 1.0)
    check("06:00: hour_cos", inputs["hour_cos"], 0.0)
    leap = series_of(start=datetime(2024, 12, 23))  # origin 2024-12-30 00:00, day 365 of 366
    inputs = inputs_at(leap, ORIGIN)
    check("leap year day 365: doy_sin", inputs["doy_sin"], math.sin(2 * math.pi * 364 / 366))


def test_read_files():
    with tempfile.TemporaryDirectory() as folder:
        merged = Path(folder) / "merged.csv"
        lines = ["time_utc,wind_dir_deg,wind_speed_ms"]
        # Hour 00: rows 00:10 to 01:00, from the east at 2 m/s.
        lines += [f"2021-01-01 {(k * 10) // 60:02d}:{(k * 10) % 60:02d},90,2"
                  for k in range(1, 7)]
        # Hour 01: 3 rows with both values and one without direction: fewer than 4.
        lines += ["2021-01-01 01:10,90,2", "2021-01-01 01:20,90,2", "2021-01-01 01:30,90,2",
                  "2021-01-01 01:40,,2"]
        merged.write_text("\n".join(lines) + "\n", encoding="utf-8")
        wind = read_wind(merged)
        hour = wind.get(datetime(2021, 1, 1, 0))
        check("read_wind: 01:00 row belongs to hour 00", hour is not None and hour[2], 12.0)
        check("read_wind: hour 00 east sum", hour and hour[0], 12.0)
        check("read_wind: 3 valid rows, hour 01 missing", datetime(2021, 1, 1, 1) in wind, False)

        hourly = Path(folder) / "et0_hourly.csv"
        header = ("time_utc,daytime,temp_c,rh_pct,wind_speed_ms,pressure_hpa,global_rad_wm2,"
                  "u2_ms,rs_rso,et0_mm")
        hourly.write_text(header + "\n"
                          "2021-01-01 00:00,0,12.5,80,2,1015,0,1.5,0.8,0.01\n"
                          "2021-01-01 01:00,0,12.0,82,2,1015,0,1.5,,\n", encoding="utf-8")
        times, columns = read_hourly(hourly)
        check("read_hourly: 2 hours", len(times), 2)
        check("read_hourly: temp", columns["temp"][0], 12.5)
        check("read_hourly: empty et0 is missing", columns["et0"][1], None)

        gap = Path(folder) / "gap.csv"
        gap.write_text(header + "\n"
                       "2021-01-01 00:00,0,12.5,80,2,1015,0,1.5,0.8,0.01\n"
                       "2021-01-01 02:00,0,12.0,82,2,1015,0,1.5,0.8,0.01\n", encoding="utf-8")
        try:
            read_hourly(gap)
            stopped = False
        except SystemExit:
            stopped = True
        check("read_hourly: a gap in the hours stops", stopped, True)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.parse_args()
    for test in (test_dew_point, test_constant, test_change_label, test_et0_fill, test_missing,
                 test_pressure_and_dew_point_change, test_wind, test_time_inputs, test_read_files):
        test()
    print(f"make_rows tests: {'FAIL, ' + ', '.join(FAILED) if FAILED else 'ok'}")
    sys.exit(1 if FAILED else 0)


if __name__ == "__main__":
    main()
