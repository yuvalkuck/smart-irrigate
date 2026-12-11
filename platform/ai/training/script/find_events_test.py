#!/usr/bin/env python3
"""Tests of find_events.py with synthetic origins (not IMS data).

Checks the season threshold, the sign of g, joining within --merge-hours, no joining across
directions, and the start and peak of an event; then one run over made-up loyo files in a temporary
directory outside the repository.
Exit code 1 when a test fails.
"""

import argparse
import csv
import sys
import tempfile
from datetime import datetime, timedelta
from pathlib import Path

from find_events import (CONDITIONS, Origin, event_rows, flagged, join_events, peak, run,
                         season_of, thresholds)

FAILED = []
TIME_FORMAT = "%Y-%m-%d %H:%M"


def check(name, got, expected, tolerance=1e-9):
    if isinstance(expected, float) and isinstance(got, float):
        ok = abs(got - expected) <= tolerance
    else:
        ok = got == expected
    if not ok:
        FAILED.append(name)
    print(f"{name:58} {str(got)[:36]:>36}  expected {str(expected)[:28]:>28}  "
          f"{'ok' if ok else 'FAIL'}")


def at(text):
    return datetime.strptime(text, TIME_FORMAT)


def hours_from(start, gaps):
    """Origins one hour apart from start with the given g values."""
    return [Origin(at(start) + timedelta(hours=k), g) for k, g in enumerate(gaps)]


def test_season_threshold():
    check("season: December is Dec-Feb", season_of(at("2020-12-31 23:00")), "Dec-Feb")
    check("season: March is Mar-May", season_of(at("2020-03-01 00:00")), "Mar-May")
    check("season: August is Jun-Aug", season_of(at("2020-08-31 23:00")), "Jun-Aug")
    check("season: November is Sep-Nov", season_of(at("2020-11-15 12:00")), "Sep-Nov")

    # July: |g| 0.01 .. 1.00 (100 origins, signs alternate); January: |g| 0.1 .. 5.0 (50 origins).
    summer = [Origin(at("2020-07-01 00:00") + timedelta(hours=k), (k + 1) / 100 * (-1) ** k)
              for k in range(100)]
    winter = [Origin(at("2021-01-01 00:00") + timedelta(hours=k), (k + 1) / 10)
              for k in range(50)]
    found = thresholds(summer + winter, 2)
    check("threshold Jun-Aug: 2 % of 100 = 2nd largest |g|", found["Jun-Aug"], (0.99, 100))
    check("threshold Dec-Feb: 2 % of 50 = largest |g|", found["Dec-Feb"], (5.0, 50))
    check("threshold: seasons without origins left out", sorted(found), ["Dec-Feb", "Jun-Aug"])
    picked = flagged(summer + winter, found)
    check("flagged: |g| >= the own season threshold",
          sorted(round(abs(o.g), 2) for o in picked), [0.99, 1.0, 5.0])
    check("flagged: 4.9 in Dec-Feb not flagged, though above Jun-Aug threshold",
          any(round(o.g, 2) == 4.9 for o in picked), False)
    found = thresholds(summer, 5)
    check("threshold Jun-Aug at 5 %: 5th largest", found["Jun-Aug"][0], 0.96)
    found = thresholds(summer[:10], 2)
    check("threshold: at least 1 origin (2 % of 10)", found["Jun-Aug"][0], 0.1)


def test_sign():
    check("sign: label above forecast is up", Origin(at("2020-07-01 00:00"), 5.0 - 3.0).direction,
          "up")
    check("sign: label below forecast is down",
          Origin(at("2020-07-01 00:00"), 1.0 - 3.0).direction, "down")
    zero = [Origin(at("2020-07-01 00:00"), 0.0)]
    check("sign: g = 0 never flagged", flagged(zero, {"Jun-Aug": (0.0, 1)}), [])


def test_joining():
    start = at("2020-07-01 00:00")
    up = [Origin(start + timedelta(hours=h), 2.0) for h in (0, 4, 10, 17, 23)]
    events = join_events(up, 6)
    check("join: 0, 4, 10 within 6 h; 17 is 7 h after 10; 23 is 6 h after 17",
          [[int((o.time - start) / timedelta(hours=1)) for o in e] for e in events],
          [[0, 4, 10], [17, 23]])
    check("join: merge 3 h splits 0 | 4 | 10 | 17 | 23", len(join_events(up, 3)), 5)

    mixed = [Origin(start, 2.0), Origin(start + timedelta(hours=2), -2.0),
             Origin(start + timedelta(hours=4), 2.0)]
    events = join_events(mixed, 6)
    check("directions: up and down never joined",
          [(e[0].direction, len(e)) for e in events], [("up", 2), ("down", 1)])
    check("directions: each event one direction",
          all(len({o.direction for o in e}) == 1 for e in events), True)


def test_start_and_peak():
    up = hours_from("2020-07-01 10:00", [1.0, 3.0, 2.0])
    down = hours_from("2020-07-03 05:00", [-1.0, -4.0, -2.0, -4.0])
    events = join_events(up + down, 6)
    check("start: first origin of the up event", events[0][0].time, at("2020-07-01 10:00"))
    check("end: last origin of the up event", events[0][-1].time, at("2020-07-01 12:00"))
    check("peak up: largest g", (peak(events[0]).time, peak(events[0]).g),
          (at("2020-07-01 11:00"), 3.0))
    check("peak down: most negative g, earliest of a tie", (peak(events[1]).time, peak(events[1]).g),
          (at("2020-07-03 06:00"), -4.0))

    conditions = {at("2020-07-01 10:00"): {name: "1.5" for name in CONDITIONS},
                  at("2020-07-01 11:00"): {**{name: "2.5" for name in CONDITIONS}, "dpd_now": "nan"}}
    rows = event_rows(events, {"Jun-Aug": (1.0, 100)}, conditions)
    check("row: id, direction, length, flagged hours",
          (rows[0]["id"], rows[0]["direction"], rows[0]["length_hours"], rows[0]["flagged_hours"]),
          ("E0001", "up", 3, 3))
    check("row: start and peak conditions",
          (rows[0]["start_temp_max24"], rows[0]["peak_temp_max24"]), ("1.5", "2.5"))
    check("row: nan in short.csv stays nan", rows[0]["peak_dpd_now"], "nan")
    check("row: origin not in short.csv gives nan", rows[1]["start_temp_max24"], "nan")
    check("row: peak g and threshold", (rows[1]["peak_g_mm"], rows[1]["threshold_mm"]),
          ("-4.0000", "1.0000"))


def write_csv(path, header, rows):
    with path.open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow(header)
        writer.writerows(rows)


def test_run(folder):
    """Two loyo years of hourly origins, 10 July to 2 August only (one season, 1152 origins: the
    2 % threshold is the 24th largest |g| = 3.0); g = 0.1 except a hot spell and a rain spell
    (13 special origins a year)."""
    loyo = folder / "short_loyo"
    shorts = []
    for year in (2020, 2021):
        fold = loyo / f"fold_{year}"
        fold.mkdir(parents=True)
        rows = []
        time = datetime(year, 7, 10)
        while time <= datetime(year, 8, 2, 23):
            g = 0.1
            if datetime(year, 7, 10, 12) <= time <= datetime(year, 7, 10, 20):
                g = 3.0                    # hot spell, 9 hours
            if time == datetime(year, 7, 10, 15):
                g = 4.0                    # its peak
            if datetime(year, 8, 2, 0) <= time <= datetime(year, 8, 2, 3):
                g = -3.5                   # rain, 4 hours
            stamp = time.strftime(TIME_FORMAT)
            rows.append([stamp, "1", f"{1.0 + g}", "1.0", "4.0"])
            shorts.append([stamp, "0.0", *("20.0" for _ in CONDITIONS)])
            time += timedelta(hours=1)
        write_csv(fold / f"oos_short_{year}.csv",
                  ("time_utc", "horizon_days", "label", "forecast", "et0_past24"), rows)
    short_csv = folder / "short.csv"
    write_csv(short_csv, ("time_utc", "label", *CONDITIONS), shorts)

    out = folder / "events"
    rows, text = run(loyo, short_csv, out, 2.0, 6.0)
    check("run: 2 events per year (hot up, rain down)",
          [(r["start_utc"][:4], r["direction"]) for r in rows],
          [("2020", "up"), ("2020", "down"), ("2021", "up"), ("2021", "down")])
    check("run: hot spell start, end, peak",
          (rows[0]["start_utc"], rows[0]["end_utc"], rows[0]["peak_utc"], rows[0]["peak_g_mm"]),
          ("2020-07-10 12:00", "2020-07-10 20:00", "2020-07-10 15:00", "4.0000"))
    check("run: rain event length", (rows[1]["length_hours"], rows[1]["peak_g_mm"]), (4, "-3.5000"))
    check("run: conditions read", rows[0]["start_temp_max24"], "20.0")
    check("run: files written",
          ((out / "events.csv").exists(), (out / "events_summary.txt").exists()), (True, True))
    check("run: summary has the seasons", all(name in text for name in
                                              ("Dec-Feb", "Mar-May", "Jun-Aug", "Sep-Nov")), True)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.parse_args()
    test_season_threshold()
    test_sign()
    test_joining()
    test_start_and_peak()
    with tempfile.TemporaryDirectory() as folder:
        test_run(Path(folder))
    print(f"find_events tests: {'FAIL, ' + ', '.join(FAILED) if FAILED else 'ok'}")
    sys.exit(1 if FAILED else 0)


if __name__ == "__main__":
    main()
