#!/usr/bin/env python3
"""Training rows: labels as a change of ET0 and the candidate inputs, for the short and the long model.

Reads et0_hourly.csv (et0_hourly.py) and merged.csv (ims_merge.py, only for the wind direction) and
writes two files to out_dir:
  short.csv  one row per hourly forecast origin t;
             label = ET0 sum over (t, t+24 h] - et0_past24
  long.csv   origins every 3 h, one row per horizon H = 1..7 days (input horizon_days);
             label = ET0 sum over (t, t+24*H h] - H * et0_past24
A missing hourly ET0 is filled from the same hour the day before, else the same hour the day after.
After the fill an ET0 window must have no missing hour: a label window or the et0_past24 window with
a missing hour drops the row; et0_daily_mean7d with a missing hour is nan and the row is kept.
Any other input with more than 10 % of its window missing is nan; the row is kept.
Columns: time_utc (the origin t, not an input), label, then the inputs. A missing input is "nan".
Method: platform/ai/CLAUDE.md, sections "Labels" and "Inputs". The ET0 fill and the drop rule
above are the owner's rules and override CLAUDE.md where it differs.
"""

import argparse
import csv
import math
import sys
from collections import Counter
from dataclasses import dataclass, field
from datetime import datetime, timedelta
from pathlib import Path

from et0_hourly import MIN_ROWS

TIME_FORMAT = "%Y-%m-%d %H:%M"
MAX_MISSING = 0.10        # a window with more missing hours than this share drops the row
PAST_HOURS = 24           # et0_past24 and the other past-24 h inputs
WEEK_HOURS = 7 * 24       # 7-day inputs; also the first possible origin
LONG_HORIZONS = range(1, 8)
LONG_EVERY_HOURS = 3      # long model: origins every 3 h
PRESSURE_LAGS = (3, 12, 24)
DEW_POINT_LAG = 6
WIND_HOURS = 3
EAST_FROM_DEG, EAST_TO_DEG = 45.0, 135.0
W_TO_MJ_PER_HOUR = 0.0036  # W/m2 over one hour -> MJ/m2

# Series field -> column of et0_hourly.csv.
HOURLY_COLUMNS = {"temp": "temp_c", "rh": "rh_pct", "u2": "u2_ms", "pressure": "pressure_hpa",
                  "rad": "global_rad_wm2", "et0": "et0_mm"}

# EXPERIMENT (Q35): candidate input set 1, from CLAUDE.md "Inputs". Not a decided set; the training
# step reports these inputs ranked by gain.
INPUTS = (
    "et0_past24",
    "temp_mean24", "temp_min24", "temp_max24",
    "rh_mean24", "rh_min24", "rh_max24",
    "u2_mean24",
    "rad_sum24_mj",
    "pressure_change3", "pressure_change12", "pressure_change24",
    "dpd_now", "dpd_change6",
    "wind_sin3", "wind_cos3",
    "east_wind_hours24",
    "temp_mean7d", "et0_daily_mean7d",
    "hour_sin", "hour_cos", "doy_sin", "doy_cos",
)
SHORT_COLUMNS = ("time_utc", "label", *INPUTS)
LONG_COLUMNS = ("time_utc", "label", "horizon_days", *INPUTS)


@dataclass
class Series:
    """Consecutive UTC hours. A value is None when the hour is missing.
    wind: per hour (sum v*sin(dir), sum v*cos(dir), sum v) of its 10-minute rows, or None.
    et0_filled: et0 after filled_et0(), set on creation."""
    times: list
    temp: list
    rh: list
    u2: list
    pressure: list
    rad: list
    et0: list
    wind: list
    et0_filled: list = field(init=False)

    def __post_init__(self):
        self.et0_filled = filled_et0(self.et0)


def filled_et0(et0):
    """A missing hourly ET0 takes the value of the same hour the day before, else of the same hour
    the day after; if both are missing it stays missing (owner's rule).
    ASSUMPTION: only original values fill a hour; a filled value never fills another hour."""
    filled = list(et0)
    for index, value in enumerate(et0):
        if value is None:
            for source in (index - 24, index + 24):
                if 0 <= source < len(et0) and et0[source] is not None:
                    filled[index] = et0[source]
                    break
    return filled


class Missing(Exception):
    """Too many hours of a window are missing. The message names the window."""


def window(values, start, stop, name, max_missing=MAX_MISSING):
    """The valid values of the hours [start, stop). Raises Missing when more than max_missing
    (a share of the window hours) are missing."""
    if start < 0 or stop > len(values):
        raise Missing(f"{name} (outside the data)")
    valid = [value for value in values[start:stop] if value is not None]
    hours = stop - start
    if hours - len(valid) > max_missing * hours:
        raise Missing(name)
    return valid


def optional_window(values, start, stop, max_missing=MAX_MISSING):
    """The valid values of the hours [start, stop), or None when more than max_missing are missing
    (the input is then nan and the row is kept)."""
    try:
        return window(values, start, stop, "", max_missing)
    except Missing:
        return None


def et0_sum(values, start, stop, name):
    """ET0 sum over the hours [start, stop) of the filled ET0. Raises Missing when any hour is
    still missing after the fill (owner's rule).
    ASSUMPTION: plain float64 sum in time order, so the device can repeat it exactly (Q42)."""
    return sum(window(values, start, stop, name, max_missing=0))


def scaled_sum(valid, hours):
    """Sum of a non-ET0 input window, scaled by window hours / valid hours; None stays None.
    ASSUMPTION (owner's answer): at most 10 % missing, the sum is scaled to the full window."""
    return None if valid is None else sum(valid) * hours / len(valid)


def mean(valid):
    return None if valid is None else sum(valid) / len(valid)


def point(values, index):
    return values[index] if 0 <= index < len(values) else None


def difference(a, b):
    return None if a is None or b is None else a - b


def dew_point(temp_c, rh_pct):
    """Td, °C: the inverse of e°(T) in et0_hourly.py (FAO-56 constants 17.27, 237.3), with
    e°(Td) = e°(T) * RH / 100."""
    alpha = math.log(rh_pct / 100) + 17.27 * temp_c / (temp_c + 237.3)
    return 237.3 * alpha / (17.27 - alpha)


def dew_point_depression(temp_c, rh_pct):
    """T - Td, °C. ASSUMPTION: None (input nan) when T or RH is missing or RH <= 0."""
    if temp_c is None or rh_pct is None or rh_pct <= 0:
        return None
    return temp_c - dew_point(temp_c, rh_pct)


def is_east(sums):
    """True when the speed-weighted mean direction of the hour is east (45°-135°, inclusive).
    ASSUMPTION: an hour counts as an east-wind hour by its speed-weighted vector mean direction
    (meteorological: the direction the wind comes from). Calm (zero vector) is not east."""
    east, north, _ = sums
    if east == 0 and north == 0:
        return False
    direction = math.degrees(math.atan2(east, north)) % 360
    return EAST_FROM_DEG <= direction <= EAST_TO_DEG


def cycle(value, period):
    angle = 2 * math.pi * value / period
    return math.sin(angle), math.cos(angle)


def inputs_at(series, i):
    """Candidate inputs for the forecast origin t = start of hour i.
    ASSUMPTION: the origin t is the start of hour i, so the past 24 h, (t-24 h, t], are the hours
    i-24 .. i-1 and the next 24 h, (t, t+24 h], are the hours i .. i+23 (hour HH of et0_hourly.csv
    covers HH:00 to HH+1:00). A point value "now" is the last complete hour, i-1.
    Only the et0_past24 window drops the row (owner's rule). Any other input window with more than
    10 % missing gives the input nan. A missing point value (pressure, T, RH of one hour) is nan.
    Raises Missing (et0_past24 only)."""
    past = (i - PAST_HOURS, i)
    week = (i - WEEK_HOURS, i)
    now = i - 1
    values = {"et0_past24": et0_sum(series.et0_filled, *past, "et0 past 24 h")}

    # ASSUMPTION: min/max over the hourly means, not over the 10-minute values (the device keeps
    # the same hourly means). Mean, min and max over the valid hours of the window.
    for name, column in (("temp", series.temp), ("rh", series.rh)):
        valid = optional_window(column, *past)
        values[f"{name}_mean24"] = mean(valid)
        values[f"{name}_min24"] = None if valid is None else min(valid)
        values[f"{name}_max24"] = None if valid is None else max(valid)

    # ASSUMPTION: wind speed as u2 (2 m height, from et0_hourly.csv), not the speed at the sensor
    # height, so the input does not depend on the installation height.
    values["u2_mean24"] = mean(optional_window(series.u2, *past))
    # ASSUMPTION: radiation sum in MJ/m2 (FAO-56 unit), hourly mean W/m2 * 0.0036.
    rad = scaled_sum(optional_window(series.rad, *past), PAST_HOURS)
    values["rad_sum24_mj"] = None if rad is None else rad * W_TO_MJ_PER_HOUR

    # ASSUMPTION: pressure change over k hours = P(hour i-1) - P(hour i-1-k), hourly means, hPa.
    for lag in PRESSURE_LAGS:
        values[f"pressure_change{lag}"] = difference(point(series.pressure, now),
                                                     point(series.pressure, now - lag))

    # ASSUMPTION: change over 6 h = DPD(hour i-1) - DPD(hour i-7), from hourly means.
    dpd_now = dew_point_depression(point(series.temp, now), point(series.rh, now))
    values["dpd_now"] = dpd_now
    values["dpd_change6"] = difference(
        dpd_now, dew_point_depression(point(series.temp, now - DEW_POINT_LAG),
                                      point(series.rh, now - DEW_POINT_LAG)))

    # ASSUMPTION: speed-weighted mean of the unit direction vectors of the 10-minute rows of the
    # last 3 hours: sum(v*sin) / sum(v), sum(v*cos) / sum(v). Not normalised to length 1, so a
    # variable wind gives a short vector. All calm: 0, 0. With 3 hours, one missing hour is more
    # than 10 %, so the inputs are nan.
    wind = optional_window(series.wind, i - WIND_HOURS, i)
    if wind is None:
        values["wind_sin3"] = values["wind_cos3"] = None
    else:
        speed = sum(sums[2] for sums in wind)
        values["wind_sin3"] = sum(sums[0] for sums in wind) / speed if speed > 0 else 0.0
        values["wind_cos3"] = sum(sums[1] for sums in wind) / speed if speed > 0 else 0.0

    # ASSUMPTION (owner's answer): missing hours scaled: east hours * 24 / valid hours.
    wind24 = optional_window(series.wind, *past)
    values["east_wind_hours24"] = scaled_sum(
        None if wind24 is None else [float(is_east(sums)) for sums in wind24], PAST_HOURS)

    values["temp_mean7d"] = mean(optional_window(series.temp, *week))
    # ASSUMPTION: 7-day mean of daily ET0 = filled ET0 sum over the past 168 hours / 7 (mm/day).
    # Any hour still missing after the fill: nan (owner's rule).
    week_et0 = optional_window(series.et0_filled, *week, max_missing=0)
    values["et0_daily_mean7d"] = None if week_et0 is None else sum(week_et0) / 7

    # ASSUMPTION: hour of day of the origin t (UTC) over 24; day of year as (day - 1) over the
    # number of days of that year (365 or 366).
    origin = series.times[i]
    values["hour_sin"], values["hour_cos"] = cycle(origin.hour, 24)
    year_days = (datetime(origin.year + 1, 1, 1) - datetime(origin.year, 1, 1)).days
    values["doy_sin"], values["doy_cos"] = cycle(origin.timetuple().tm_yday - 1, year_days)
    return {name: values[name] for name in INPUTS}


def future_sum(series, i, hours):
    return et0_sum(series.et0_filled, i, i + hours, f"et0 next {hours} h")


def make_rows(series):
    """Returns (short rows, long rows, dropped short, dropped long). A row is a dict of
    SHORT_COLUMNS / LONG_COLUMNS. dropped short: Counter {window name: rows};
    dropped long: Counter {(horizon_days, window name): rows}.
    ASSUMPTION: origins start at the hour that has a full 7-day past inside the data and end where
    the next 24 h (short) / 24*H h (long) end inside the data. Origins outside are not made and are
    not counted as dropped.
    ASSUMPTION: long origins are the hours whose UTC hour is a multiple of 3."""
    short, long_rows = [], []
    dropped_short, dropped_long = Counter(), Counter()
    count = len(series.times)
    for i in range(WEEK_HOURS, count - PAST_HOURS + 1):
        origin = series.times[i]
        horizons = []
        if origin.hour % LONG_EVERY_HOURS == 0:
            horizons = [days for days in LONG_HORIZONS if i + 24 * days <= count]
        try:
            inputs = inputs_at(series, i)
        except Missing as missing:
            dropped_short[str(missing)] += 1
            for days in horizons:
                dropped_long[(days, str(missing))] += 1
            continue
        time = origin.strftime(TIME_FORMAT)
        past = inputs["et0_past24"]
        try:
            short.append({"time_utc": time, "label": future_sum(series, i, 24) - past, **inputs})
        except Missing as missing:
            dropped_short[str(missing)] += 1
        for days in horizons:
            try:
                label = future_sum(series, i, 24 * days) - days * past
            except Missing as missing:
                dropped_long[(days, str(missing))] += 1
                continue
            long_rows.append({"time_utc": time, "label": label, "horizon_days": days, **inputs})
    return short, long_rows, dropped_short, dropped_long


def number(text):
    """A float, or None for an empty or non-finite field."""
    text = text.strip()
    if not text:
        return None
    value = float(text)
    return value if math.isfinite(value) else None


def parse_time(path, line, text):
    try:
        return datetime.strptime(text, TIME_FORMAT)
    except ValueError:
        sys.exit(f"{path}:{line}: bad time '{text}'")


def open_csv(path, needed):
    file = path.open(newline="", encoding="utf-8")
    reader = csv.DictReader(file)
    absent = [name for name in needed if name not in (reader.fieldnames or [])]
    if absent:
        sys.exit(f"{path}: columns missing: {absent}")
    return file, reader


def read_hourly(path):
    """et0_hourly.csv -> (times, {series field: values}). The hours must be consecutive."""
    times = []
    columns = {key: [] for key in HOURLY_COLUMNS}
    file, reader = open_csv(path, ("time_utc", *HOURLY_COLUMNS.values()))
    with file:
        for line, row in enumerate(reader, start=2):
            time = parse_time(path, line, row["time_utc"])
            if times and time != times[-1] + timedelta(hours=1):
                sys.exit(f"{path}:{line}: hours not consecutive after {times[-1]:{TIME_FORMAT}}")
            times.append(time)
            for key, name in HOURLY_COLUMNS.items():
                columns[key].append(number(row[name]))
    if not times:
        sys.exit(f"{path}: no data rows")
    return times, columns


def read_wind(path):
    """merged.csv -> {hour_start: (sum v*sin(dir), sum v*cos(dir), sum v)}. Same hour rule as
    et0_hourly.read_hours: the rows HH:10 to (HH+1):00 make hour HH. An hour with fewer than
    MIN_ROWS rows that have both speed and direction is left out (missing).
    ASSUMPTION: same MIN_ROWS rule as the other hourly values."""
    sums = {}
    file, reader = open_csv(path, ("time_utc", "wind_dir_deg", "wind_speed_ms"))
    with file:
        for line, row in enumerate(reader, start=2):
            time = parse_time(path, line, row["time_utc"])
            hour_start = (time - timedelta(minutes=10)).replace(minute=0)
            speed, direction = number(row["wind_speed_ms"]), number(row["wind_dir_deg"])
            if speed is None or direction is None:
                continue
            angle = math.radians(direction)
            acc = sums.setdefault(hour_start, [0.0, 0.0, 0.0, 0])
            acc[0] += speed * math.sin(angle)
            acc[1] += speed * math.cos(angle)
            acc[2] += speed
            acc[3] += 1
    return {hour: (east, north, speed) for hour, (east, north, speed, rows) in sums.items()
            if rows >= MIN_ROWS}


def text(value):
    if value is None:
        return "nan"
    return str(value) if isinstance(value, int) else repr(value)


def write_rows(path, columns, rows):
    with path.open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow(columns)
        for row in rows:
            writer.writerow([row["time_utc"], *(text(row[name]) for name in columns[1:])])


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("et0_hourly", type=Path, help="et0_hourly.csv written by et0_hourly.py")
    parser.add_argument("merged", type=Path,
                        help="merged.csv written by ims_merge.py (read for the wind direction)")
    parser.add_argument("out_dir", type=Path,
                        help="directory for short.csv and long.csv (outside the repository)")
    args = parser.parse_args()

    times, columns = read_hourly(args.et0_hourly)
    if len(times) < WEEK_HOURS + PAST_HOURS:
        sys.exit(f"{args.et0_hourly}: {len(times)} hours, at least {WEEK_HOURS + PAST_HOURS} needed")
    wind = read_wind(args.merged)
    series = Series(times=times, wind=[wind.get(time) for time in times], **columns)
    short, long_rows, dropped_short, dropped_long = make_rows(series)

    args.out_dir.mkdir(parents=True, exist_ok=True)
    write_rows(args.out_dir / "short.csv", SHORT_COLUMNS, short)
    write_rows(args.out_dir / "long.csv", LONG_COLUMNS, long_rows)

    print(f"hours: {len(times)}, {times[0]:{TIME_FORMAT}} to {times[-1]:{TIME_FORMAT}} UTC")
    print(f"inputs (EXPERIMENT, Q35, candidate set 1): {', '.join(INPUTS)}")
    total = len(short) + sum(dropped_short.values())
    print(f"short: origins {total}, rows {len(short)}, dropped for missing data "
          f"{sum(dropped_short.values())}")
    for reason, count in sorted(dropped_short.items()):
        print(f"  dropped, {reason}: {count}")
    for days in LONG_HORIZONS:
        rows = sum(row["horizon_days"] == days for row in long_rows)
        dropped = sum(count for (d, _), count in dropped_long.items() if d == days)
        print(f"long H={days}: rows {rows}, dropped for missing data {dropped}")
    reasons = Counter()
    for (_, reason), count in dropped_long.items():
        reasons[reason] += count
    for reason, count in sorted(reasons.items()):
        print(f"  long dropped, {reason}: {count}")


if __name__ == "__main__":
    main()
