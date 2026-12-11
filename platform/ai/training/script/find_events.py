#!/usr/bin/env python3
"""Find the evaporation events in the out-of-sample forecasts of the short model (step 8).

Reads the leave-one-year-out forecasts of train.py --scheme loyo (<loyo_dir>/fold_<Y>/oos_short_<Y>.csv,
columns time_utc, horizon_days, label, forecast, et0_past24) and short.csv of make_rows.py (the
conditions at the event origins).

Per origin: gap g = label - forecast (mm per 24 h). g > 0: more evaporation than forecast (up: heat);
g < 0: less (down: cool-down or rain).
Threshold per season of the origin month (Dec-Feb, Mar-May, Jun-Aug, Sep-Nov), over all years: the
|g| above which lie the --percent % largest |g| of the season. An origin is flagged when
|g| >= its season's threshold.
An event = flagged origins of one direction, joined when they are at most --merge-hours apart. Up
and down events are never joined.

Writes to the output folder (outside the repository):
  events.csv          one row per event, with the conditions at the start and at the peak origin
  events_summary.txt  thresholds, events per year and per season, median length and peak (printed)
"""

import argparse
import csv
import math
import re
import statistics
import sys
from collections import Counter
from dataclasses import dataclass
from datetime import datetime, timedelta
from pathlib import Path

from train import inside_repository

TIME_FORMAT = "%Y-%m-%d %H:%M"
SEASONS = (("Dec-Feb", (12, 1, 2)), ("Mar-May", (3, 4, 5)), ("Jun-Aug", (6, 7, 8)),
           ("Sep-Nov", (9, 10, 11)))
DIRECTIONS = ("up", "down")
FOLD_DIR = re.compile(r"fold_(\d{4})")
CONDITIONS = ("temp_max24", "rh_min24", "u2_mean24", "east_wind_hours24", "pressure_change24",
              "dpd_now", "et0_past24")
EVENT_COLUMNS = ("id", "direction", "start_utc", "end_utc", "length_hours", "flagged_hours",
                 "peak_g_mm", "peak_utc", "season", "threshold_mm",
                 *(f"start_{name}" for name in CONDITIONS), *(f"peak_{name}" for name in CONDITIONS))


@dataclass
class Origin:
    time: datetime
    g: float

    @property
    def direction(self):
        return "up" if self.g > 0 else "down"


def season_of(time):
    for name, months in SEASONS:
        if time.month in months:
            return name
    raise ValueError(time)


def number(path, line, text):
    try:
        value = float(text)
    except ValueError:
        sys.exit(f"{path}:{line}: bad number '{text}'")
    if not math.isfinite(value):
        sys.exit(f"{path}:{line}: value '{text}' is not finite")
    return value


def read_gaps(loyo_dir):
    """[Origin] of all loyo folds, sorted by time. Stops on an origin found twice."""
    origins = {}
    for fold_dir in sorted(loyo_dir.glob("fold_*")):
        match = FOLD_DIR.fullmatch(fold_dir.name)
        if not match or not fold_dir.is_dir():
            continue
        path = fold_dir / f"oos_short_{match.group(1)}.csv"
        if not path.exists():
            sys.exit(f"{path}: not found")
        with path.open(newline="", encoding="utf-8") as file:
            reader = csv.DictReader(file)
            absent = [name for name in ("time_utc", "label", "forecast")
                      if name not in (reader.fieldnames or [])]
            if absent:
                sys.exit(f"{path}: columns missing: {absent}")
            for line, fields in enumerate(reader, start=2):
                try:
                    time = datetime.strptime(fields["time_utc"], TIME_FORMAT)
                except ValueError:
                    sys.exit(f"{path}:{line}: bad time '{fields['time_utc']}'")
                if time in origins:
                    sys.exit(f"{path}:{line}: origin {fields['time_utc']} found twice")
                origins[time] = Origin(time, number(path, line, fields["label"])
                                       - number(path, line, fields["forecast"]))
    if not origins:
        sys.exit(f"{loyo_dir}: no oos_short_<Y>.csv files")
    return [origins[time] for time in sorted(origins)]


def thresholds(origins, percent):
    """{season: (threshold, origins of the season)}: the |g| of the k-th largest |g| of the season,
    k = ceil(origins * percent / 100).
    ASSUMPTION: k is at least 1; ties at the threshold are all flagged (|g| >= threshold), so a
    season can have a few more than k flagged origins."""
    by_season = {name: [] for name, _ in SEASONS}
    for origin in origins:
        by_season[season_of(origin.time)].append(abs(origin.g))
    result = {}
    for name, values in by_season.items():
        if not values:
            continue
        values.sort(reverse=True)
        count = max(1, math.ceil(len(values) * percent / 100 - 1e-9))
        result[name] = (values[min(count, len(values)) - 1], len(values))
    return result


def flagged(origins, season_thresholds):
    """The origins with |g| >= the threshold of their season.
    ASSUMPTION: g = 0 is never flagged (it has no direction)."""
    return [origin for origin in origins if origin.g != 0
            and abs(origin.g) >= season_thresholds[season_of(origin.time)][0]]


def join_events(flagged_origins, merge_hours):
    """Events: lists of flagged origins of one direction, consecutive ones at most merge_hours
    apart. Sorted by start time, then up before down.
    ASSUMPTION: each direction is joined on its own; a flagged origin of the other direction in
    between does not split an event."""
    events = []
    limit = timedelta(hours=merge_hours)
    for direction in DIRECTIONS:
        current = []
        for origin in sorted((o for o in flagged_origins if o.direction == direction),
                             key=lambda o: o.time):
            if current and origin.time - current[-1].time > limit:
                events.append(current)
                current = []
            current.append(origin)
        if current:
            events.append(current)
    events.sort(key=lambda event: (event[0].time, DIRECTIONS.index(event[0].direction)))
    return events


def peak(event):
    """The origin with the largest |g|. ASSUMPTION: on a tie, the earliest one."""
    return max(event, key=lambda origin: (abs(origin.g), -origin.time.timestamp()))


def read_conditions(path):
    """{origin time: {condition: text}} from short.csv. A missing column stops the script."""
    conditions = {}
    with path.open(newline="", encoding="utf-8") as file:
        reader = csv.DictReader(file)
        absent = [name for name in ("time_utc", *CONDITIONS) if name not in (reader.fieldnames or [])]
        if absent:
            sys.exit(f"{path}: columns missing: {absent}")
        for line, fields in enumerate(reader, start=2):
            try:
                time = datetime.strptime(fields["time_utc"], TIME_FORMAT)
            except ValueError:
                sys.exit(f"{path}:{line}: bad time '{fields['time_utc']}'")
            conditions[time] = {name: fields[name] for name in CONDITIONS}
    return conditions


def condition(conditions, time, name):
    """The input at an origin as text; "nan" when the origin or the value is missing."""
    text = conditions.get(time, {}).get(name, "").strip()
    return text if text else "nan"


def length_hours(event):
    """ASSUMPTION: event length = hours from the start origin to the end origin, plus 1 (the
    origins are hourly, so a single flagged origin is 1 hour long)."""
    return int((event[-1].time - event[0].time) / timedelta(hours=1)) + 1


def event_rows(events, season_thresholds, conditions):
    """One dict of EVENT_COLUMNS per event.
    ASSUMPTION: the season and threshold of an event are those of its start origin."""
    rows = []
    for number_, event in enumerate(events, start=1):
        top = peak(event)
        season = season_of(event[0].time)
        row = {"id": f"E{number_:04d}", "direction": event[0].direction,
               "start_utc": event[0].time.strftime(TIME_FORMAT),
               "end_utc": event[-1].time.strftime(TIME_FORMAT),
               "length_hours": length_hours(event), "flagged_hours": len(event),
               "peak_g_mm": f"{top.g:.4f}", "peak_utc": top.time.strftime(TIME_FORMAT),
               "season": season, "threshold_mm": f"{season_thresholds[season][0]:.4f}"}
        for name in CONDITIONS:
            row[f"start_{name}"] = condition(conditions, event[0].time, name)
            row[f"peak_{name}"] = condition(conditions, top.time, name)
        rows.append(row)
    return rows


def summary_text(origins, season_thresholds, events, percent, merge_hours):
    lines = [f"Events: |g| >= the season threshold (top {percent:g} % of |g| per season), "
             f"joined within {merge_hours:g} h. g = label - forecast, mm per 24 h.",
             f"origins: {len(origins)}, {origins[0].time:{TIME_FORMAT}} to "
             f"{origins[-1].time:{TIME_FORMAT}} UTC", "", "threshold per season:",
             f"  {'season':8}{'origins':>9}{'threshold mm':>14}"]
    for name, _ in SEASONS:
        if name in season_thresholds:
            value, count = season_thresholds[name]
            lines.append(f"  {name:8}{count:>9}{value:14.3f}")
    by_year = Counter((event[0].time.year, event[0].direction) for event in events)
    lines += ["", "events per year (by start origin):", f"  {'year':6}{'up':>6}{'down':>6}"]
    for year in sorted({year for year, _ in by_year}):
        lines.append(f"  {year:<6}{by_year[(year, 'up')]:>6}{by_year[(year, 'down')]:>6}")
    by_season = Counter((season_of(event[0].time), event[0].direction) for event in events)
    lines += ["", "events per season (by start origin):", f"  {'season':8}{'up':>6}{'down':>6}"]
    for name, _ in SEASONS:
        lines.append(f"  {name:8}{by_season[(name, 'up')]:>6}{by_season[(name, 'down')]:>6}")
    lines += ["", "per direction:",
              f"  {'':6}{'events':>8}{'median length h':>17}{'median peak g mm':>18}"]
    for direction in DIRECTIONS:
        chosen = [event for event in events if event[0].direction == direction]
        if not chosen:
            lines.append(f"  {direction:6}{0:>8}{'-':>17}{'-':>18}")
            continue
        lines.append(f"  {direction:6}{len(chosen):>8}"
                     f"{statistics.median(length_hours(e) for e in chosen):17.1f}"
                     f"{statistics.median(peak(e).g for e in chosen):18.3f}")
    return "\n".join(lines) + "\n"


def run(loyo_dir, short_csv, out_dir, percent, merge_hours):
    """Find the events; write events.csv and events_summary.txt. Returns (event rows, summary)."""
    if inside_repository(out_dir):
        sys.exit(f"the output folder must be outside the repository: {out_dir}")
    origins = read_gaps(loyo_dir)
    season_thresholds = thresholds(origins, percent)
    events = join_events(flagged(origins, season_thresholds), merge_hours)
    rows = event_rows(events, season_thresholds, read_conditions(short_csv))
    out_dir.mkdir(parents=True, exist_ok=True)
    with (out_dir / "events.csv").open("w", newline="", encoding="utf-8") as out:
        writer = csv.DictWriter(out, EVENT_COLUMNS, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    text = summary_text(origins, season_thresholds, events, percent, merge_hours)
    (out_dir / "events_summary.txt").write_text(text, encoding="utf-8")
    return rows, text


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("loyo_dir", type=Path,
                        help="loyo folder of train.py --scheme loyo (<out>/short_loyo)")
    parser.add_argument("short_csv", type=Path, help="short.csv written by make_rows.py")
    parser.add_argument("out_dir", type=Path, help="output folder (outside the repository)")
    parser.add_argument("--percent", type=float, default=2.0,
                        help="share of the largest |g| per season that is flagged, in %% (default 2)")
    parser.add_argument("--merge-hours", type=float, default=6.0,
                        help="flagged origins of one direction at most this many hours apart "
                             "form one event (default 6)")
    args = parser.parse_args()
    if not 0 < args.percent <= 100:
        sys.exit("--percent must be above 0 and at most 100")
    if args.merge_hours < 0:
        sys.exit("--merge-hours must not be negative")
    _, text = run(args.loyo_dir, args.short_csv, args.out_dir, args.percent, args.merge_hours)
    print(text, end="")


if __name__ == "__main__":
    main()
