#!/usr/bin/env python3
"""Analyse the events of find_events.py: their conditions, and whether the hourly short model catches up.

Reads events.csv (find_events.py), short.csv (make_rows.py) and the loyo folder of train.py --scheme loyo
(<train_out>/short_loyo/fold_<Y>/oos_short_<Y>.csv). g = label - forecast of an origin, as in
find_events.py.

Part 1, conditions: 25th percentile, median and 75th percentile of east_wind_hours24, rh_min24,
temp_max24, u2_mean24, pressure_change24 and dpd_now, for up and down events at the start and at the
peak origin, and for all origins of short.csv as the reference; the same by season (of the start
origin for events, of the origin for all origins). Share with east_wind_hours24 >= 1, 6 and 12 at the
peak origin (all origins: at each origin). Missing values are left out and counted.

Part 2, catch-up: g of every origin from 24 h before an event's start to 48 h after it. Per direction
and hour offset: median g, median |g|, share of events with |g| below their threshold, events with a
value. Per direction: median catch-up time (hours from the start until |g| falls below the threshold
and stays below for 6 hours) and the events that do not catch up within 48 h.

Prints the report and writes it to the output file (outside the repository).
"""

import argparse
import csv
import math
import re
import statistics
import sys
from datetime import datetime, timedelta
from pathlib import Path

from train import inside_repository

TIME_FORMAT = "%Y-%m-%d %H:%M"
SEASONS = (("Dec-Feb", (12, 1, 2)), ("Mar-May", (3, 4, 5)), ("Jun-Aug", (6, 7, 8)),
           ("Sep-Nov", (9, 10, 11)))
DIRECTIONS = ("up", "down")
INPUTS = ("east_wind_hours24", "rh_min24", "temp_max24", "u2_mean24", "pressure_change24", "dpd_now")
EAST_LIMITS = (1, 6, 12)
OFFSETS = range(-24, 49)
CATCH_UP_LIMIT = 48            # hours after the start
CATCH_UP_HOLD = 6              # hours |g| must stay below the threshold
FOLD_DIR = re.compile(r"fold_(\d{4})")
EVENT_NEEDED = ("id", "direction", "start_utc", "peak_utc", "season", "threshold_mm",
                *(f"start_{name}" for name in INPUTS), *(f"peak_{name}" for name in INPUTS))


def season_of(time):
    for name, months in SEASONS:
        if time.month in months:
            return name
    raise ValueError(time)


def parse_time(path, line, text):
    try:
        return datetime.strptime(text, TIME_FORMAT)
    except ValueError:
        sys.exit(f"{path}:{line}: bad time '{text}'")


def value(text):
    """A float, or None for an empty, "nan" or non-numeric field (a missing value)."""
    try:
        number = float(text)
    except (TypeError, ValueError):
        return None
    return number if math.isfinite(number) else None


def open_csv(path, needed):
    file = path.open(newline="", encoding="utf-8")
    reader = csv.DictReader(file)
    absent = [name for name in needed if name not in (reader.fieldnames or [])]
    if absent:
        sys.exit(f"{path}: columns missing: {absent}")
    return file, reader


def read_events(path):
    """events.csv -> list of dicts with parsed start, peak, threshold."""
    events = []
    file, reader = open_csv(path, EVENT_NEEDED)
    with file:
        for line, fields in enumerate(reader, start=2):
            if fields["direction"] not in DIRECTIONS:
                sys.exit(f"{path}:{line}: bad direction '{fields['direction']}'")
            threshold = value(fields["threshold_mm"])
            if threshold is None:
                sys.exit(f"{path}:{line}: bad threshold '{fields['threshold_mm']}'")
            events.append({**fields, "start": parse_time(path, line, fields["start_utc"]),
                           "peak": parse_time(path, line, fields["peak_utc"]),
                           "threshold": threshold})
    return events


def read_origins(path):
    """short.csv -> [(time, {input: float or None})]."""
    origins = []
    file, reader = open_csv(path, ("time_utc", *INPUTS))
    with file:
        for line, fields in enumerate(reader, start=2):
            origins.append((parse_time(path, line, fields["time_utc"]),
                            {name: value(fields[name]) for name in INPUTS}))
    return origins


def read_gaps(loyo_dir):
    """{origin time: g} from all loyo oos files."""
    gaps = {}
    for fold_dir in sorted(loyo_dir.glob("fold_*")):
        match = FOLD_DIR.fullmatch(fold_dir.name)
        if not match or not fold_dir.is_dir():
            continue
        path = fold_dir / f"oos_short_{match.group(1)}.csv"
        if not path.exists():
            sys.exit(f"{path}: not found")
        file, reader = open_csv(path, ("time_utc", "label", "forecast"))
        with file:
            for line, fields in enumerate(reader, start=2):
                label, forecast = value(fields["label"]), value(fields["forecast"])
                if label is None or forecast is None:
                    sys.exit(f"{path}:{line}: bad label or forecast")
                gaps[parse_time(path, line, fields["time_utc"])] = label - forecast
    if not gaps:
        sys.exit(f"{loyo_dir}: no oos_short_<Y>.csv files")
    return gaps


def quantile(ordered, q):
    """ASSUMPTION: linear interpolation between the closest ranks (inclusive method, as numpy's
    default and statistics.quantiles(method='inclusive'))."""
    position = (len(ordered) - 1) * q
    low = math.floor(position)
    high = min(low + 1, len(ordered) - 1)
    return ordered[low] + (ordered[high] - ordered[low]) * (position - low)


def describe(values):
    """'p25 median p75 n missing' of a list with None for missing values."""
    present = sorted(v for v in values if v is not None)
    missing = len(values) - len(present)
    if not present:
        return f"{'-':>9}{'-':>9}{'-':>9}{0:>8}{missing:>8}"
    return (f"{quantile(present, 0.25):9.2f}{quantile(present, 0.5):9.2f}"
            f"{quantile(present, 0.75):9.2f}{len(present):>8}{missing:>8}")


def condition_groups(events, origins, season=None):
    """[(group name, {input: [values]})] for up/down start/peak and all origins, optionally one
    season only."""
    groups = []
    for direction in DIRECTIONS:
        chosen = [e for e in events if e["direction"] == direction
                  and (season is None or e["season"] == season)]
        for where in ("start", "peak"):
            groups.append((f"{direction} {where}",
                           {name: [value(e[f"{where}_{name}"]) for e in chosen] for name in INPUTS}))
    chosen = [inputs for time, inputs in origins if season is None or season_of(time) == season]
    groups.append(("all origins", {name: [inputs[name] for inputs in chosen] for name in INPUTS}))
    return groups


def part1(events, origins, lines):
    lines += ["", "=" * 78, "PART 1: conditions (p25, median, p75; n = values, missing = left out)",
              "=" * 78]
    for season in (None, *(name for name, _ in SEASONS)):
        groups = condition_groups(events, origins, season)
        title = "all seasons" if season is None else f"season {season}"
        lines += ["", f"--- {title} (events by the season of their start origin) ---"]
        for name in INPUTS:
            lines.append(f"{name}:")
            lines.append(f"  {'group':14}{'p25':>9}{'median':>9}{'p75':>9}{'n':>8}{'missing':>8}")
            for group, values in groups:
                lines.append(f"  {group:14}{describe(values[name])}")

    lines += ["", "--- share with east_wind_hours24 >= 1, 6, 12 h "
                  "(events: at the peak origin; all origins: at each origin) ---",
              f"  {'group':14}" + "".join(f"{'>= ' + str(limit):>9}" for limit in EAST_LIMITS)
              + f"{'n':>8}{'missing':>8}"]
    groups = [(direction, [value(e["peak_east_wind_hours24"]) for e in events
                           if e["direction"] == direction]) for direction in DIRECTIONS]
    groups.append(("all origins", [inputs["east_wind_hours24"] for _, inputs in origins]))
    for group, values in groups:
        present = [v for v in values if v is not None]
        shares = "".join(f"{100 * sum(v >= limit for v in present) / len(present):8.1f}%"
                         if present else f"{'-':>9}" for limit in EAST_LIMITS)
        lines.append(f"  {group:14}{shares}{len(present):>8}{len(values) - len(present):>8}")


def catch_up_time(event, gaps):
    """Hours from the start until |g| falls below the threshold and stays below for 6 hours, or None.
    ASSUMPTION: the catch-up hour h is the first h in 0..48 with origins at h .. h+5 that all have
    |g| < threshold; a missing origin in those 6 hours does not confirm the catch-up. The 6 hours
    may reach past +48 h (up to +53 h)."""
    for hour in range(0, CATCH_UP_LIMIT + 1):
        window = [gaps.get(event["start"] + timedelta(hours=hour + k)) for k in range(CATCH_UP_HOLD)]
        if all(g is not None and abs(g) < event["threshold"] for g in window):
            return hour
    return None


def part2(events, gaps, lines):
    lines += ["", "=" * 78, "PART 2: does the hourly short model catch up? (g in mm per 24 h)",
              "=" * 78]
    for direction in DIRECTIONS:
        chosen = [e for e in events if e["direction"] == direction]
        lines += ["", f"--- {direction} events: {len(chosen)} ---",
                  f"  {'hour':>5}{'median g':>10}{'median |g|':>12}{'below thr':>11}{'events':>8}"]
        for offset in OFFSETS:
            found = [(gaps[t], e["threshold"]) for e in chosen
                     if (t := e["start"] + timedelta(hours=offset)) in gaps]
            if not found:
                lines.append(f"  {offset:>+5}{'-':>10}{'-':>12}{'-':>11}{0:>8}")
                continue
            below = 100 * sum(abs(g) < threshold for g, threshold in found) / len(found)
            lines.append(f"  {offset:>+5}{statistics.median(g for g, _ in found):10.3f}"
                         f"{statistics.median(abs(g) for g, _ in found):12.3f}"
                         f"{below:10.1f}%{len(found):>8}")
        times = [catch_up_time(e, gaps) for e in chosen]
        caught = [t for t in times if t is not None]
        median = f"{statistics.median(caught):.1f} h" if caught else "-"
        lines.append(f"  catch-up time ({CATCH_UP_HOLD} h below the threshold): median {median} "
                     f"over {len(caught)} events; not caught up within {CATCH_UP_LIMIT} h: "
                     f"{len(times) - len(caught)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("events_csv", type=Path, help="events.csv written by find_events.py")
    parser.add_argument("short_csv", type=Path, help="short.csv written by make_rows.py")
    parser.add_argument("loyo_dir", type=Path,
                        help="loyo folder of train.py --scheme loyo (<train_out>/short_loyo)")
    parser.add_argument("output", type=Path, help="report file to write (outside the repository)")
    args = parser.parse_args()
    if inside_repository(args.output):
        sys.exit(f"the output file must be outside the repository: {args.output}")

    events = read_events(args.events_csv)
    origins = read_origins(args.short_csv)
    gaps = read_gaps(args.loyo_dir)
    counts = {d: sum(e["direction"] == d for e in events) for d in DIRECTIONS}
    lines = ["Event analysis. g = label - forecast (mm per 24 h).",
             f"events: {len(events)} (up {counts['up']}, down {counts['down']}); "
             f"origins in short.csv: {len(origins)}; origins with g: {len(gaps)}"]
    part1(events, origins, lines)
    part2(events, gaps, lines)
    text = "\n".join(lines) + "\n"
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(text, encoding="utf-8")
    print(text, end="")


if __name__ == "__main__":
    main()
