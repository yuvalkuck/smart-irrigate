#!/usr/bin/env python3
"""Sanity check of et0_hourly.csv: mean ET0 per month (mm/day) and total per year (mm).

Expected for the Israeli coastal plain: winter about 1.5-2 mm/day, summer about 6-7 mm/day,
a full year about 1300-1600 mm. The first and last years may be partial.
"""

import argparse
import collections
import csv
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("et0_csv", help="et0_hourly.csv written by et0_hourly.py")
    parser.add_argument("--time-col", default="time_utc", help="time column (default time_utc)")
    parser.add_argument("--et0-col", default="et0_mm", help="ET0 column, mm per hour (default et0_mm)")
    args = parser.parse_args()

    month_sum = collections.defaultdict(float)
    month_hours = collections.defaultdict(int)
    year_sum = collections.defaultdict(float)
    year_hours = collections.defaultdict(int)

    with open(args.et0_csv, newline="", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        for col in (args.time_col, args.et0_col):
            if col not in reader.fieldnames:
                sys.exit(f"column '{col}' not found; columns: {reader.fieldnames}")
        for row in reader:
            value = row[args.et0_col].strip()
            if not value:
                continue
            et0 = float(value)
            time = row[args.time_col]
            month_sum[time[5:7]] += et0
            month_hours[time[5:7]] += 1
            year_sum[time[:4]] += et0
            year_hours[time[:4]] += 1

    print("month  mm/day  (mean over the hours with ET0)")
    for month in sorted(month_sum):
        print(f"{month}     {24 * month_sum[month] / month_hours[month]:5.2f}")
    print()
    print("year   mm      hours with ET0  (8760 = full year)")
    for year in sorted(year_sum):
        print(f"{year}   {year_sum[year]:6.0f}  {year_hours[year]:5d}")


if __name__ == "__main__":
    main()
